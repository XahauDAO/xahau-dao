//**************************************************************
// Xahau DAO v0.1 - Slot 2: Propose (create and fund proposals)
// Author: @Handy_4ndy
//
// Create: Payment with TASK (no ID) creates a new proposal.
// Fund:   Payment with ID adds XAH weight to an open proposal.
// Every contributor stake is tracked and becomes vote weight.
// Threshold (THR_), claim window (CLW_) and cancel flag (CNC_) are
// locked in at creation. Every stake must be at least DAO_MIN_STK
// (default 1 XAH).
// v0.1: create order is pause check, per-creator cap, slot allocator,
// then the amount, duration and flag checks. The allocator visits
// every slot below DAO_SLOTMAX once (one loop, bound 64), prefers an
// empty free slot, else an empty retired slot. A slot is only used
// when its namespace directory is proven absent (probe slot 12).
// Proposal id = (DAO_COUNT + 1) << 6 | slot. All proposal keys live in
// the slot namespace PRPnn.
// Create keeps a non-refundable state deposit of 13 state entries
// (9 proposal fields, the creator S, SLOT, CRT: and IDX0), each one reserve
// increment times HookStateScale. A first co-fund stake keeps 1.
// Top-ups by an existing staker keep nothing.
// DUR >= DAO_MIN_DUR (default 1 hour) and the claim window >=
// DAO_MIN_CLW (default 1 day).
// Funding stays open until voted weight (VOTW) reaches 10 percent of
// AMT_. An account that already voted can not add stake. A claimant
// can never fund the proposal they claim. Funding is allowed while the
// DAO is paused.
//
// HookOn: Payment
// Payment params:
//   TASK      1..256B task reference (create)
//   DUR       8B seconds until deadline, DAO_MIN_DUR..1y (create,
//             required)
//   CANCEL    1B 0 or 1, creator may cancel (create, default 0)
//   OPEN      1B 0 or 1, open to outside funding (create, default 1)
//   THRESH    1B 10..100 pass threshold (create, default DAO_THRESH or 51)
//   CLAIM_WIN 8B seconds claim window, DAO_MIN_CLW..1y (create,
//             default DAO_CLMWIN or 7 days)
//   ID        8B proposal id (fund)
//
// v0.1: every new funder joins the funder index (IDX0 to IDX2, 12
// accounts per page). A proposal takes at most 30 funders. Existing
// funders can still top up.
//**************************************************************

#include "dao_common.h"

// The create accept message echoes the two flags. Bytes 29 and
// 37 are patched in place before accept.
static uint8_t created_msg[] = "Proposal created. Cancelable 0. Open 1";

int64_t hook(uint32_t reserved)
{
    _g(1, 1);

    uint8_t hook_acc[20];
    if (hook_account(SBUF(hook_acc)) != 20)
        NO("Could not read hook account");

    uint8_t sender[20];
    if (otxn_field(SBUF(sender), sfAccount) != 20)
        NO("Could not read sender");

    if (otxn_type() != ttPAYMENT)
        NO("Unsupported tx type");

    if (EQ20(sender, hook_acc))
        OK("Outgoing allowed");

    CHECK_DEST_IS_DAO(hook_acc);
    READ_NATIVE_DROPS(drops);
    if (drops == 0)
        NO("Amount must be above zero");

    // Minimum stake (also stops dust that can never be paid out)
    uint64_t min_stk = sget64(K_DAO_MIN_STK, hook_acc);
    if (min_stk < MIN_STK_FLOOR)
        min_stk = DEFAULT_MIN_STK;
    if (drops < min_stk)
        NO("Amount below DAO minimum stake");

    // Live reserve, balance and HookStateScale (state deposit and REQUIRE_RESERVE)
    RESERVE_CTX(hook_acc);
    uint64_t rinc = ri_, scale = sc_;

    uint64_t now = (uint64_t)ledger_last_time() + UNIX_OFFSET;
    uint64_t locked = sget64(K_DAO_LOCKED, hook_acc);
    uint64_t dtotal = sget64(K_DAO_TOTAL, hook_acc);
    if (locked + drops < locked || dtotal + drops < dtotal)
        NO("Amount overflow");

    uint8_t ibuf[8], tprobe[1];
    int64_t ilen = OPARAM(ibuf, "ID");
    if (ilen != DOESNT_EXIST && OPARAM(tprobe, "TASK") != DOESNT_EXIST)
        NO("Pass TASK or ID, not both");

    if (ilen == DOESNT_EXIST)
    {
        // ---- Create proposal ----
        // 1. Pause gate (6.2)
        if (sexists(K_DAO_PAUSED, hook_acc))
            NO("New proposals are paused by the admin");

        // 2. Per-creator cap on live proposals (4.12)
        CRTKEY(k_crt, sender);
        uint8_t cb[1];
        uint64_t crt = SGET(cb, k_crt, hook_acc) == 1 ? cb[0] : 0;
        uint64_t maxcre = SGET(cb, K_DAO_MAXCRE, hook_acc) == 1 ? cb[0] : 0;
        if (maxcre < 1 || maxcre > HARD_MAX_SLOTS)
            maxcre = DEFAULT_MAXCRE;
        if (crt >= maxcre)
            NO("You already have the maximum number of live proposals. Wait for one of them to finish");

        // 3. Slot table and cap
        uint8_t sb[16];
        int has_slots = SGET(sb, K_DAO_SLOTS, hook_acc) == 16;
        uint64_t used = has_slots ? be64(sb) : 0;
        uint64_t retd = has_slots ? be64(sb + 8) : 0;
        uint64_t smax = SGET(cb, K_DAO_SLOTMAX, hook_acc) == 1 ? cb[0] : 0;
        if (smax < 1 || smax > HARD_MAX_SLOTS)
            smax = DEFAULT_SLOTS;

        // 4. Allocator: one loop over every slot below the cap. Remember
        // the first empty free slot and the first empty retired slot.
        int fr = -1, rt = -1;
        PROPOSAL_NS(cns, 0);
        uint8_t dk[34];
        for (int i = 0; _g(12, 65), i < HARD_MAX_SLOTS; i++)
        {
            if ((uint64_t)i >= smax)
                break;
            cns[3] = (uint8_t)('0' + i / 10);
            cns[4] = (uint8_t)('0' + i % 10);
            uint64_t bit = 1ULL << i;
            int is_free = !(used & bit);
            if (!is_free && (!(retd & bit) || rt >= 0))
                continue;
            // A keylet error leaves dk unusable and slot_set fails, so
            // the candidate is skipped (fail closed)
            util_keylet(SBUF(dk), KEYLET_HOOK_STATE_DIR, (uint32_t)hook_acc, 20, (uint32_t)cns, 32, 0, 0);
            if (slot_set(SBUF(dk), PROBE_SLOT) != DOESNT_EXIST)
                continue;
            if (is_free)
            {
                fr = i;
                break;
            }
            rt = i;
        }
        if (fr < 0) fr = rt;
        if (fr < 0)
            NO("All proposal slots are in use or waiting for cleanup. Run PRUNE on a finished proposal to free one");
        uint8_t pslot = (uint8_t)fr;
        uint64_t sbit = 1ULL << pslot;

        uint8_t task[256];
        int64_t tlen = OPARAM(task, "TASK");
        if (tlen < 1 || tlen > 256)
            NO("TASK must be 1 to 256 bytes");

        uint8_t db[8];
        if (OPARAM(db, "DUR") != 8)
            NO("DUR param is missing or is not 8 bytes");
        uint64_t dur = be64(db);
        if (dur == 0 || dur > MAX_DUR)
            NO("DUR must be 8 bytes from 1 second to 1 year");
        // v0.1: duration floor
        uint64_t min_dur = sget64(K_DAO_MIN_DUR, hook_acc);
        if (min_dur < WINDOW_FLOOR || min_dur > MAX_DUR)
            min_dur = DEFAULT_MIN_DUR;
        if (dur < min_dur)
            NO("DUR is below the DAO minimum duration (DAO_MIN_DUR)");

        uint8_t canc = 0, open = 1, fb[1];
        int64_t r = OPARAM(fb, "CANCEL");
        if (r != DOESNT_EXIST)
        {
            if (r != 1 || fb[0] > 1) NO("CANCEL must be 0 or 1");
            canc = fb[0];
        }
        r = OPARAM(fb, "OPEN");
        if (r != DOESNT_EXIST)
        {
            if (r != 1 || fb[0] > 1) NO("OPEN must be 0 or 1");
            open = fb[0];
        }

        // Pass threshold: THRESH param, else DAO_THRESH, else 51
        uint8_t thr[1];
        r = OPARAM(thr, "THRESH");
        if (r != DOESNT_EXIST)
        {
            if (r != 1 || thr[0] < THRESH_MIN || thr[0] > THRESH_MAX) NO("THRESH must be 1 byte from 10 to 100");
        }
        else if (SGET(thr, K_DAO_THRESH, hook_acc) != 1 || thr[0] < THRESH_MIN || thr[0] > THRESH_MAX)
            thr[0] = (uint8_t)DEFAULT_THRESH;

        // Claim window: CLAIM_WIN param, else DAO_CLMWIN, else 7 days
        uint64_t clw = DEFAULT_CLAIM_WIN;
        uint8_t cw[8];
        r = OPARAM(cw, "CLAIM_WIN");
        if (r != DOESNT_EXIST)
        {
            if (r != 8 || be64(cw) == 0 || be64(cw) > MAX_WINDOW) NO("CLAIM_WIN must be 8 bytes from 1 second to 1 year");
            clw = be64(cw);
        }
        else
        {
            uint64_t g = sget64(K_DAO_CLMWIN, hook_acc);
            if (g > 0 && g <= MAX_WINDOW) clw = g;
        }
        // v0.1: claim window floor
        uint64_t min_clw = sget64(K_DAO_MIN_CLW, hook_acc);
        if (min_clw < WINDOW_FLOOR || min_clw > MAX_CLMWIN)
            min_clw = DEFAULT_MIN_CLW;
        if (clw < min_clw)
            NO("Claim window is below the DAO minimum (DAO_MIN_CLW)");

        // 5. Non-refundable state deposit for 13 state entries (4.13)
        uint64_t state_dep = CREATE_DEP_KEYS * scale * rinc;
        if (drops <= state_dep || drops - state_dep < min_stk)
            NO("Create needs DAO minimum stake plus a state deposit of 13 state entries");
        uint64_t stake = drops - state_dep;

        // 6. id = n << 6 | slot, n = DAO_COUNT after increment
        uint64_t n = sget64(K_DAO_COUNT, hook_acc) + 1;
        uint64_t id = (n << 6) | pslot;
        SLOTKEY(k_slot, pslot);

        // 9 proposal fields + 1 stake + index page 0 + SLOT, CRT:,
        // DAO_SLOTS and any missing counter. The deposit backs it.
        REQUIRE_RESERVE(hook_acc, 11 + (sexists(k_slot, hook_acc) ? 0 : 1) + (crt ? 0 : 1) + (has_slots ? 0 : 1) +
            (sexists(K_DAO_COUNT, hook_acc) ? 0 : 1) + (sexists(K_DAO_TOTAL, hook_acc) ? 0 : 1) +
            (sexists(K_DAO_LOCKED, hook_acc) ? 0 : 1), state_dep);

        // 7. Write the slot record, the slot table and the creator count
        uint8_t srec[28];
        put64(srec, id);
        COPY20(srec + 8, sender);
        put64(sb, used | sbit);
        put64(sb + 8, retd & ~sbit);
        cb[0] = (uint8_t)(crt + 1);
        PROPOSAL_NS(pns, pslot);

        PKEY(k_amt, id, 'A', 'M', 'T', '_');
        PKEY(k_cre, id, 'C', 'R', 'E', '_');
        PKEY(k_tsk, id, 'T', 'S', 'K', '_');
        PKEY(k_dln, id, 'D', 'L', 'N', '_');
        PKEY(k_cnc, id, 'C', 'N', 'C', '_');
        PKEY(k_opn, id, 'O', 'P', 'N', '_');
        PKEY(k_st,  id, 'S', 'T', '_', '_');
        PKEY(k_thr, id, 'T', 'H', 'R', '_');
        PKEY(k_clw, id, 'C', 'L', 'W', '_');
        AKEY(k_stk, 'S', id, sender);
        PKEY(k_ix0, id, 'I', 'D', 'X', '0');
        uint8_t st = 0;

        if (SSET(srec, 28, k_slot, hook_acc) != 28 ||
            SSET(sb, 16, K_DAO_SLOTS, hook_acc) != 16 ||
            SSET(cb, 1, k_crt, hook_acc) != 1 ||
            sset64(K_DAO_COUNT, hook_acc, n) != 8 ||
            pset64(k_amt, pns, hook_acc, stake) != 8 ||
            PSET(sender, 20, k_cre, pns, hook_acc) != 20 ||
            PSET(task, (uint32_t)tlen, k_tsk, pns, hook_acc) != tlen ||
            pset64(k_dln, pns, hook_acc, now + dur) != 8 ||
            PSET(&canc, 1, k_cnc, pns, hook_acc) != 1 ||
            PSET(&open, 1, k_opn, pns, hook_acc) != 1 ||
            PSET(&st, 1, k_st, pns, hook_acc) != 1 ||
            PSET(thr, 1, k_thr, pns, hook_acc) != 1 ||
            pset64(k_clw, pns, hook_acc, clw) != 8 ||
            pset64(k_stk, pns, hook_acc, stake) != 8 ||
            PSET(sender, 20, k_ix0, pns, hook_acc) != 20 ||
            sset64(K_DAO_TOTAL, hook_acc, dtotal + stake) != 8 ||
            sset64(K_DAO_LOCKED, hook_acc, locked + stake) != 8)
            NO("Could not save proposal state");

        // Return code carries the new proposal id. Echo the flags.
        created_msg[29] = (uint8_t)('0' + canc);
        created_msg[37] = (uint8_t)('0' + open);
        accept((uint32_t)created_msg, sizeof(created_msg) - 1, (int64_t)id);
    }

    // ---- Add weight to an existing proposal ----
    if (ilen != 8)
        NO("ID param is missing or is not 8 bytes");
    uint64_t id = be64(ibuf);
    if (id == 0)
        NO("ID must be greater than zero");
    RESOLVE_PROPOSAL(id, pslot, pns, srec, hook_acc);

    PKEY(k_amt, id, 'A', 'M', 'T', '_');
    PKEY(k_cre, id, 'C', 'R', 'E', '_');
    PKEY(k_st,  id, 'S', 'T', '_', '_');
    PKEY(k_dln, id, 'D', 'L', 'N', '_');
    PKEY(k_opn, id, 'O', 'P', 'N', '_');
    PKEY(k_votw, id, 'V', 'O', 'T', 'W');

    uint8_t cre[20];
    uint64_t total = pget64(k_amt, pns, hook_acc);
    if (PGET(cre, k_cre, pns, hook_acc) != 20 || total == 0)
        NO("Proposal not found");

    uint8_t st[1], opn[1];
    if (PGET(st, k_st, pns, hook_acc) != 1 || PGET(opn, k_opn, pns, hook_acc) != 1)
        NO("Proposal record is incomplete");
    if (st[0] != 0)
        NO("Proposal is not open");
    if (now >= pget64(k_dln, pns, hook_acc))
        NO("Proposal deadline has passed");
    if (opn[0] != 1 && !EQ20(sender, cre))
        NO("Proposal is closed to outside funding");

    // v0.1: weight is frozen once voted weight reaches 10
    // percent of AMT_. votw <= total <= 1e17, so votw * 100 < 2^64.
    uint64_t votw = pget64(k_votw, pns, hook_acc);
    if (votw > 0 && votw * 100 >= total * FREEZE_PCT)
        NO("Funding closed once votes reach 10 percent of the proposal funding");
    AKEY(k_clm, 'C', id, sender);
    if (pexists(k_clm, pns, hook_acc))
        NO("Claimants cannot fund this proposal");
    // A voter's B weight must always equal their stake (Option A)
    AKEY(k_vby, 'B', id, sender);
    if (pexists(k_vby, pns, hook_acc))
        NO("Voters cannot add stake after voting");

    AKEY(k_stk, 'S', id, sender);
    int stk_new = !pexists(k_stk, pns, hook_acc);
    uint64_t stake = pget64(k_stk, pns, hook_acc);

    // v0.1: a new funder joins the funder index, capped at 30
    uint8_t idx[720];
    uint64_t nidx = stk_new ? idx_read(id, pns, hook_acc, idx) : 0;
    if (stk_new && nidx >= MAX_FUNDERS)
        NO("This proposal already has 30 funders. Existing funders can still add to their stake");
    uint64_t npg = stk_new && nidx % IDX_PAGE == 0 ? 1 : 0;

    // A first stake adds 1 S key (and a new index page when one is
    // full) and keeps a deposit per new key times HookStateScale.
    // Top-ups add no key and keep nothing.
    uint64_t fund_dep = stk_new ? (FUND_DEP_KEYS + npg) * scale * rinc : 0;
    if ((drops <= fund_dep || drops - fund_dep < min_stk) && npg)
        NO("First stake needs DAO minimum stake plus a state deposit of 2 state entries");
    if (drops <= fund_dep || drops - fund_dep < min_stk)
        NO("First stake needs DAO minimum stake plus a state deposit of 1 state entry");
    uint64_t add = drops - fund_dep;
    if (total + add < total || stake + add < stake)
        NO("Amount overflow");

    REQUIRE_RESERVE(hook_acc, stk_new ? 1 + npg : 0, fund_dep);

    if (stk_new)
    {
        uint64_t pg = nidx / IDX_PAGE;
        COPY20(idx + nidx * 20, sender);
        PKEY(k_ix, id, 'I', 'D', 'X', '0');
        k_ix[12] = (uint8_t)('0' + pg);
        uint32_t plen = (uint32_t)((nidx % IDX_PAGE + 1) * 20);
        if (PSET(idx + pg * 240, plen, k_ix, pns, hook_acc) != plen)
            NO("Could not save the funder list");
    }

    if (pset64(k_amt, pns, hook_acc, total + add) != 8 ||
        pset64(k_stk, pns, hook_acc, stake + add) != 8 ||
        sset64(K_DAO_TOTAL, hook_acc, dtotal + add) != 8 ||
        sset64(K_DAO_LOCKED, hook_acc, locked + add) != 8)
        NO("Could not save proposal state");

    OKC("Funding added to proposal", (int64_t)id);
    return 0;
}
