//**************************************************************
// Xahau DAO v0.1 - Slot 5: Refund (automatic refunds) + cbak
// Author: @Handy_4ndy
//
// Runs on every Invoke after slot 4. It picks one finished proposal
// that still has a funder list: the ID param first, else the proposal
// in slot (ledger sequence mod 64). It then refunds every listed
// funder in one go, up to 30.
//   CLAIM:  the claimed proposal. Stakes that did not back the winner
//           are refunded. Winner voter keys are cleaned by the slot 4 cbak.
//   CANCEL: the canceled proposal.
//   REFALL: anyone. ID 8B. Only this hook runs (router skips 1 to 4).
//   Other:  soft touch, never rejects the transaction.
// A payable stake above the emit fee is emitted. An unpayable stake
// (DepositAuth, RequireDestTag, hooks, no account) or a dust stake is
// moved to the owed ledger. When the reserve is short the rest wait
// for the next touch. Manual REFUND stays as the fallback.
//
// Install: HookOn Invoke only, Flags 1, HookCanEmit Payment.
//**************************************************************

#include "dao_common.h"

// Proposal fields in retire order: ST__ first, CRE_ last
static uint8_t RET_FIELDS[] = "ST__TSK_DLN_CNC_OPN_THR_CLW_CLMCVOTWWIN_CDL_PAY_PND_FAILIDX0IDX1IDX2AMT_CRE_";
// Account tags cleaned per account
#define TAG_S 1
#define TAG_B 2
#define TAG_C 4
#define TAG_V 8

#define SETMSG(s) { msg = (uint32_t)(s); mlen = sizeof(s) - 1; }

// be32 now lives in dao_common.h

// A proposal is terminal when nothing more can be voted or claimed.
// v0.1: ST__ 4 (admin refunding) is terminal.
static inline __attribute__((always_inline)) int is_terminal(uint8_t st, uint64_t now, uint64_t dln, uint64_t cdl)
{
    return st == 2 || st == 3 || st == 4 || (st == 0 && now >= dln) || (st == 1 && cdl > 0 && now >= cdl);
}

// Payable test that does not reject. 0 ok, 1 no account, 2 DepositAuth,
// 3 RequireDestTag, 4 hooks installed.
#define PAYABLE_RC(acc, rc) {\
    uint8_t kl_[34], hk_[34];\
    rc = 0;\
    if (util_keylet(SBUF(kl_), KEYLET_ACCOUNT, (uint32_t)(acc), 20, 0, 0, 0, 0) != 34 ||\
        slot_set(SBUF(kl_), 1) != 1 || slot_subfield(1, sfFlags, 2) != 2)\
        rc = 1;\
    else {\
        int64_t fl_ = slot(0, 0, 2);\
        if (fl_ < 0) rc = 1;\
        else if ((uint64_t)fl_ & LSF_DEPOSIT_AUTH) rc = 2;\
        else if ((uint64_t)fl_ & LSF_REQUIRE_DEST_TAG) rc = 3;\
        else if (util_keylet(SBUF(hk_), KEYLET_HOOK, (uint32_t)(acc), 20, 0, 0, 0, 0) != 34 ||\
                 slot_set(SBUF(hk_), 3) != DOESNT_EXIST)\
            rc = 4; } }

// Creator live count minus 1, deleted at 0. Absent saturates at 0.
static inline __attribute__((always_inline)) int64_t crt_release(uint8_t* hook_acc, uint8_t* creator)
{
    CRTKEY(ck, creator);
    uint8_t cb[1];
    if (SGET(cb, ck, hook_acc) != 1 || cb[0] == 0)
        return 0;
    cb[0]--;
    return cb[0] == 0 ? SDEL(ck, hook_acc) : SSET(cb, 1, ck, hook_acc);
}

// Retire (4.3). Reads DAO_SLOTS and SLOT first. When the RETIRED bit
// goes 0 -> 1: write the bit, then release the creator. Then delete
// the fields that exist (read first, so every delete is cached).
// Returns 0 done, -1 a write failed, -2 the slot does not hold id.
static inline __attribute__((always_inline)) int64_t retire(uint8_t* hook_acc, uint64_t id, uint8_t* pns)
{
    uint8_t sb[16], sr[28];
    SLOTKEY(sk, id & 63);
    if (SGET(sb, K_DAO_SLOTS, hook_acc) != 16 || SGET(sr, sk, hook_acc) != 28 || be64(sr) != id)
        return -2;
    uint64_t bit = 1ULL << (id & 63);
    uint64_t retd = be64(sb + 8);
    if (!(retd & bit))
    {
        put64(sb + 8, retd | bit);
        if (SSET(sb, 16, K_DAO_SLOTS, hook_acc) != 16 || crt_release(hook_acc, sr + 8) < 0)
            return -1;
    }
    // One key buffer, only the 4 field bytes change per pass
    PKEY(k, id, 0, 0, 0, 0);
    for (int i = 0; GUARD(19), i < 19; i++)
    {
        *(uint32_t*)(k + 9) = *(uint32_t*)(RET_FIELDS + i * 4);
        if (pexists(k, pns, hook_acc) && PDEL(k, pns, hook_acc) < 0)
            return -1;
    }
    return 0;
}

// Delete the listed account keys that exist (read first). kb is a
// 32 byte key buffer that already holds the 8 byte id and zero tail.
// Returns the number deleted, or -1 if a delete failed.
static inline __attribute__((always_inline)) int64_t clean_acc(uint8_t* hook_acc, uint8_t* pns, uint8_t* kb, uint8_t* acc, int tags)
{
    int64_t n = 0;
    COPY20(kb + 9, acc);
    kb[8] = 'S';
    if ((tags & TAG_S) && pexists(kb, pns, hook_acc)) { if (PDEL(kb, pns, hook_acc) < 0) return -1; n++; }
    kb[8] = 'B';
    if ((tags & TAG_B) && pexists(kb, pns, hook_acc)) { if (PDEL(kb, pns, hook_acc) < 0) return -1; n++; }
    kb[8] = 'C';
    if ((tags & TAG_C) && pexists(kb, pns, hook_acc)) { if (PDEL(kb, pns, hook_acc) < 0) return -1; n++; }
    kb[8] = 'V';
    if ((tags & TAG_V) && pexists(kb, pns, hook_acc)) { if (PDEL(kb, pns, hook_acc) < 0) return -1; n++; }
    return n;
}

// Credit the owed ledger: OWE:<acc> and DAO_OWED up by amt. lock = 1
// also raises DAO_LOCKED (the amount had left LOCKED for an emit).
static inline __attribute__((always_inline)) void owe_add(uint8_t* hook_acc, uint8_t* acc, uint64_t amt, int lock)
{
    if (amt == 0)
        return;
    OWEKEY(ok, acc);
    if (sset64(ok, hook_acc, sget64(ok, hook_acc) + amt) != 8 ||
        sset64(K_DAO_OWED, hook_acc, sget64(K_DAO_OWED, hook_acc) + amt) != 8 ||
        (lock && sset64(K_DAO_LOCKED, hook_acc, sget64(K_DAO_LOCKED, hook_acc) + amt) != 8))
        NO("Could not save owed balance");
}

// Settle the main part of an emit record: release DAO_PENDING, delete E
static inline __attribute__((always_inline)) void settle_main(uint8_t* hook_acc, uint8_t* ek, uint64_t gross)
{
    uint64_t pending = sget64(K_DAO_PENDING, hook_acc);
    uint64_t inf = sget64(K_DAO_INFLIGHT, hook_acc);
    if (sset64(K_DAO_PENDING, hook_acc, pending > gross ? pending - gross : 0) != 8 ||
        SDEL(ek, hook_acc) < 0 ||
        (inf > 0 && sset64(K_DAO_INFLIGHT, hook_acc, inf - 1) != 8))
        NO("Could not settle pending payout");
}

// Drop the proposal in-flight count. Returns the new PND_ count.
static inline __attribute__((always_inline)) uint64_t settle_pnd(uint8_t* hook_acc, uint8_t* pns, uint64_t id)
{
    PKEY(k_pnd, id, 'P', 'N', 'D', '_');
    uint64_t pnd = pget64(k_pnd, pns, hook_acc);
    pnd = pnd > 0 ? pnd - 1 : 0;
    if ((pnd == 0 ? PDEL(k_pnd, pns, hook_acc) : pset64(k_pnd, pns, hook_acc, pnd)) < 0)
        NO("Could not settle pending payout");
    return pnd;
}

// Put a failed or stranded payout back on the books. extend_cdl is 1
// only for an emit expiry. Kind 4 (ADMREF) restores like a REFUND.
static inline __attribute__((always_inline)) void restore_payout(uint8_t* hook_acc, uint8_t* pns, uint8_t kind, uint64_t id, uint8_t* acc, uint64_t amt, uint64_t now, int extend_cdl)
{
    if (amt == 0)
        return;
    PKEY(k_amt, id, 'A', 'M', 'T', '_');
    if (pset64(k_amt, pns, hook_acc, pget64(k_amt, pns, hook_acc) + amt) != 8 ||
        sset64(K_DAO_LOCKED, hook_acc, sget64(K_DAO_LOCKED, hook_acc) + amt) != 8)
        NO("Could not restore proposal");
    if (kind == KIND_CLAIM)
    {
        PKEY(k_st, id, 'S', 'T', '_', '_');
        PKEY(k_pay, id, 'P', 'A', 'Y', '_');
        uint8_t s1 = 1, sc[1];
        // Read first so the rewrite is a cached (free) write
        PGET(sc, k_st, pns, hook_acc);
        if (PSET(&s1, 1, k_st, pns, hook_acc) != 1 ||
            pset64(k_pay, pns, hook_acc, pget64(k_pay, pns, hook_acc) + amt) != 8)
            NO("Could not restore proposal");
        if (extend_cdl)
        {
            PKEY(k_cdl, id, 'C', 'D', 'L', '_');
            uint64_t cdl = pget64(k_cdl, pns, hook_acc);
            if (cdl < now + CLAIM_GRACE)
            {
                if (pset64(k_cdl, pns, hook_acc, now + CLAIM_GRACE) != 8)
                    NO("Could not restore proposal");
            }
        }
        return;
    }
    AKEY(k_stk, 'S', id, acc);
    if (pset64(k_stk, pns, hook_acc, pget64(k_stk, pns, hook_acc) + amt) != 8)
        NO("Could not restore stake");
}

// 1 when an E record of a proposal kind names a proposal that still sits
// in its slot and the slot byte is consistent, else 0.
static inline __attribute__((always_inline)) int rec_slot_ok(uint8_t* hook_acc, uint8_t* rec)
{
    uint8_t kind = rec[0];
    if (kind != KIND_CLAIM && kind != KIND_REFUND && kind != KIND_ADMREF)
        return 0;
    uint64_t id = be64(rec + 1);
    if (rec[49] != (uint8_t)(id & 63))
        return 0;
    uint8_t sr[28];
    SLOTKEY(sk, id & 63);
    return SGET(sr, sk, hook_acc) == 28 && be64(sr) == id;
}

int64_t cbak(uint32_t reserved)
{
    _g(1, 1);

    uint8_t hook_acc[20];
    if (hook_account(SBUF(hook_acc)) != 20)
        NO("Could not read hook account");
    uint8_t txh[32];
    if (otxn_id(SBUF(txh), 0) != 32)
        NO("Could not read emitted tx id");
    EKEY(ek, txh);
    uint8_t rec[EREC_SIZE];
    if (SGET(rec, ek, hook_acc) != EREC_SIZE)
        OK("No pending record for this emit");

    int expired = reserved != 0;
    int failed = expired;
    if (!failed)
    {
        if (meta_slot(10) == 10 && slot_subfield(10, sfTransactionResult, 11) == 11)
        {
            int64_t res = slot(0, 0, 11);
            if (res != 0) failed = 1;
        }
    }
    uint8_t kind = rec[0];
    uint64_t id = be64(rec + 1);
    uint8_t* acc = rec + 9;
    uint64_t gross = be64(rec + 29);
    uint64_t fee = be64(rec + 37);
    uint64_t now = (uint64_t)ledger_last_time() + UNIX_OFFSET;
    uint64_t back = expired ? gross : (gross > fee ? gross - fee : 0);

    READ_FEES(rb, ri);
    READ_DAO_ACCOUNT(hook_acc, balance, owners);
    READ_SCALE(scale);
    // v0.1: URIToken cost in flight is never free
    uint64_t need = rb + owners * ri + read_bif(hook_acc);
    uint64_t avail = balance > need ? (balance - need) / ri : 0;

    int slot_ok = rec_slot_ok(hook_acc, rec);
    settle_main(hook_acc, ek, gross);
    if (!slot_ok)
    {
        if (!failed)
            OK("Refund settled. Its proposal slot was not found");
        owe_add(hook_acc, acc, back, 1);
        OK("Emit record points to a proposal that is not in its slot. Amount kept as owed");
    }

    PROPOSAL_NS(pns, id & 63);
    uint64_t pnd = settle_pnd(hook_acc, pns, id);
    if (!failed)
    {
        PKEY(k_amt, id, 'A', 'M', 'T', '_');
        PKEY(k_cre, id, 'C', 'R', 'E', '_');
        PKEY(k_st,  id, 'S', 'T', '_', '_');
        PKEY(k_dln, id, 'D', 'L', 'N', '_');
        PKEY(k_cdl, id, 'C', 'D', 'L', '_');
        uint8_t st[1];
        if (pnd == 0 && avail >= (PROPOSAL_KEYS + 2 + CBAK_SLACK) * scale &&
            pget64(k_amt, pns, hook_acc) == 0 && pexists(k_cre, pns, hook_acc) &&
            PGET(st, k_st, pns, hook_acc) == 1 &&
            is_terminal(st[0], now, pget64(k_dln, pns, hook_acc), pget64(k_cdl, pns, hook_acc)))
        {
            if (retire(hook_acc, id, pns) < 0)
                OK("Refund settled. Proposal clean skipped, use PRUNE");
            OK("Refund settled. Proposal cleaned");
        }
        OK("Refund settled");
    }
    restore_payout(hook_acc, pns, kind, id, acc, back, now, 0);
    OK("Refund failed. Stake restored");
    return 0;
}

int64_t hook(uint32_t reserved)
{
    _g(1, 1);

    uint8_t hook_acc[20], sender[20];
    if (hook_account(SBUF(hook_acc)) != 20 || otxn_field(SBUF(sender), sfAccount) != 20 ||
        otxn_type() != ttINVOKE || EQ20(sender, hook_acc))
        OK("Refund: nothing to do");
    READ_ACT(act);
    int all = act == ACT_REFALL;
    uint64_t now = (uint64_t)ledger_last_time() + UNIX_OFFSET;
    uint64_t seq = (uint64_t)ledger_seq();
    uint8_t ib[8];
    int has_id = OPARAM(ib, "ID") == 8;
    if (all && !has_id)
        NO("ID param is missing or is not 8 bytes");

    // Pick one proposal: the ID param first, then this ledger's slot
    PROPOSAL_NS(ns, 0);
    uint64_t id = 0;
    uint8_t s0 = 0, pslot = 0;
    int found = 0;
    for (int c = 0; GUARD(2), c < 2; c++)
    {
        if (c == 0 && !has_id)
            continue;
        if (c == 1 && all)
            break;
        uint8_t cs = c == 0 ? (uint8_t)(be64(ib) & 63) : (uint8_t)(seq & 63);
        SLOTKEY(sk, cs);
        uint8_t sr[28];
        if (SGET(sr, sk, hook_acc) != 28 || (c == 0 && be64(sr) != be64(ib)))
            continue;
        uint64_t cid = be64(sr);
        ns[3] = (uint8_t)('0' + cs / 10);
        ns[4] = (uint8_t)('0' + cs % 10);
        PKEY(k_st,  cid, 'S', 'T', '_', '_');
        PKEY(k_dln, cid, 'D', 'L', 'N', '_');
        PKEY(k_cdl, cid, 'C', 'D', 'L', '_');
        PKEY(k_ix0, cid, 'I', 'D', 'X', '0');
        uint8_t st[1];
        if (PGET(st, k_st, ns, hook_acc) != 1 ||
            !is_terminal(st[0], now, pget64(k_dln, ns, hook_acc), pget64(k_cdl, ns, hook_acc)) ||
            !pexists(k_ix0, ns, hook_acc))
            continue;
        id = cid; s0 = st[0]; pslot = cs; found = 1;
        break;
    }
    if (!found)
    {
        if (all)
            NO("This proposal is not finished or has no funder list. Nothing to refund");
        OK("Refund: nothing to do");
    }

    READ_FEES(rb, ri);
    READ_DAO_ACCOUNT(hook_acc, balance, owners);
    READ_SCALE(scale);
    uint64_t locked = sget64(K_DAO_LOCKED, hook_acc);
    uint64_t pending = sget64(K_DAO_PENDING, hook_acc);
    uint64_t infe = pending == 0 ? 0 : sget64(K_DAO_INFLIGHT, hook_acc);
    PKEY(k_amt, id, 'A', 'M', 'T', '_');
    PKEY(k_pnd, id, 'P', 'N', 'D', '_');
    PKEY(k_win, id, 'W', 'I', 'N', '_');
    uint64_t total = pget64(k_amt, ns, hook_acc);
    uint64_t pnd = pget64(k_pnd, ns, hook_acc);
    uint8_t win[20];
    int has_win = PGET(win, k_win, ns, hook_acc) == 20;
    uint8_t idx[720];
    uint64_t nent = idx_read(id, ns, hook_acc, idx);

    // Legs the reserve can carry now: an E record or owed entry plus
    // CBAK_SLACK each, one leg kept back for new counters
    uint64_t bif5 = read_bif(hook_acc), sfree = FREE_X(balance, locked, pending, bif5, rb, owners, scale, ri, infe, 0, 0); // read once, FREE_X uses bf twice
    uint64_t units = sfree > PAYOUT_CUSHION + FEE_FLOOR ?
        (sfree - PAYOUT_CUSHION - FEE_FLOOR) / (ri * scale * (1 + CBAK_SLACK)) : 0;
    uint64_t spare = units > 1 ? units - 1 : 0;
    uint64_t rn = spare < nent ? spare : nent;
    if (rn > MAX_FUNDERS)
        rn = MAX_FUNDERS;

    uint8_t tx[DAO_PAY_SIZE];
    int tx_len = 0;
    int64_t fee = 0;
    int can_emit = rn > 0 && etxn_reserve(rn) == (int64_t)rn;
    if (can_emit)
    {
        uint8_t one[20] = {0};
        one[19] = 1;
        DAO_PAYMENT(tx, 1, one, tx_len);
        fee = etxn_fee_base((uint32_t)tx, tx_len);
        // Fixed layout: Amount at 25, Destination field at 100, details at 122
        if (fee <= 0 || tx_len <= 122 || tx[25] != 0x61 || tx[100] != 0x83 || tx[101] != 0x14)
            can_emit = 0;
    }

    uint64_t used = 0, nemit = 0, nwait = 0, sumg = 0, left = total;
    PKEY(kb, id, 0, 0, 0, 0);
    for (int i = 0; GUARD(MAX_FUNDERS), i < MAX_FUNDERS; i++)
    {
        if ((uint64_t)i >= nent)
            break;
        uint8_t to[20];
        COPY20(to, idx + i * 20);
        AKEY(k_s, 'S', id, to);
        AKEY(k_b, 'B', id, to);
        uint64_t stk = pget64(k_s, ns, hook_acc);
        uint8_t vb[29];
        int rbk = pread_B(k_b, ns, hook_acc, vb);
        // A bad B record: skip this funder and wait
        if (rbk < 0) { nwait++; continue; }
        int bk = rbk == 1 && has_win && EQ20(vb, win);
        // 0 skip, 1 emit, 2 owed, 3 clean only
        int mode = 0;
        uint64_t g = 0;
        if (stk > 0 && s0 == 2 && bk)
        {
            // Paid through PAY_. Cleaned once no payout is in flight.
            mode = pnd == 0 ? 3 : 0;
        }
        else if (stk > 0)
        {
            g = stk < left ? stk : left;
            int prc;
            PAYABLE_RC(to, prc);
            if (g == 0)
                mode = 3;
            else if (used >= spare)
                mode = 0;
            else if (prc == 0 && g > (uint64_t)fee)
                mode = can_emit ? 1 : 0;
            else
                mode = 2;
        }
        if (mode == 1)
        {
            { uint8_t* pp = tx + 25; ENCODE_DROPS_AMOUNT(pp, g - (uint64_t)fee); }
            COPY20(tx + 102, to);
            uint8_t eh[32];
            if (etxn_details((uint32_t)(tx + 122), (uint32_t)tx_len - 122) != (int64_t)tx_len - 122 ||
                emit(SBUF(eh), (uint32_t)tx, tx_len) != 32)
                mode = 0;
            else
            {
                uint8_t rec[EREC_SIZE];
                uint32_t lls = (uint32_t)seq + DAO_LLS_OFFSET;
                rec[0] = KIND_REFUND;
                put64(rec + 1, id);
                COPY20(rec + 9, to);
                put64(rec + 29, g);
                put64(rec + 37, (uint64_t)fee);
                rec[45] = (uint8_t)(lls >> 24); rec[46] = (uint8_t)(lls >> 16);
                rec[47] = (uint8_t)(lls >> 8);  rec[48] = (uint8_t)lls;
                rec[49] = pslot;
                EKEY(ek, eh);
                if (SSET(rec, EREC_SIZE, ek, hook_acc) != EREC_SIZE)
                    NO("Could not save pending record");
                nemit++; used++; sumg += g; left -= g;
            }
        }
        if (mode == 2)
        {
            owe_add(hook_acc, to, g, 0);
            used++; left -= g;
        }
        if (mode == 0)
        {
            if (stk > 0 && !(s0 == 2 && bk)) nwait++;
            continue;
        }
        if (clean_acc(hook_acc, ns, kb, to, mode == 1 ? (TAG_S | TAG_B) : (TAG_S | TAG_B | TAG_C | TAG_V)) < 0)
            NO("Could not clear stake");
    }

    if (left != total || nemit > 0)
    {
        if (pset64(k_amt, ns, hook_acc, left) != 8 ||
            sset64(K_DAO_LOCKED, hook_acc, locked > sumg ? locked - sumg : 0) != 8 ||
            (nemit > 0 && (pset64(k_pnd, ns, hook_acc, pnd + nemit) != 8 ||
              sset64(K_DAO_PENDING, hook_acc, pending + sumg) != 8 ||
              sset64(K_DAO_INFLIGHT, hook_acc, infe + nemit) != 8)))
            NO("Could not save proposal state");
    }
    if (nwait > 0)
        OKC("Some refunds are waiting for reserve. They run on a later DAO action", (int64_t)nwait);
    if (nemit == 0 && pnd == 0 && left == 0)
    {
        if (retire(hook_acc, id, ns) < 0)
            OK("Refunds done. Proposal clean skipped, use PRUNE");
        OK("Refunds done. Proposal cleaned");
    }
    OKC("Refunds done", (int64_t)nemit);
    return 0;
}
