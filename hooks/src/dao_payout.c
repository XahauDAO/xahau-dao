//**************************************************************
// Xahau DAO v0.1 - Slot 4: Payout (claim, refund, admin refund,
//                escrow, owed pull, sweep, recover, prune, slot
//                repair) + cbak
// Author: @Handy_4ndy
//
// v0.1: slot 5 Refund refunds every listed funder of a finished
// proposal on its own. REFUND and ADMREF stay as the fallback and say
// when a stake was already refunded. A paid claim cbak cleans the
// S and B keys of the stakes that backed the winner.
//
// CLAIM:    the approved winner pulls PAY_ (only the stakes that
//           voted for them) before CDL_.
// REFUND:   a contributor pulls their stake back when the proposal is
//           canceled, admin refunding, expired without passing, or
//           approved but the winner missed CDL_. On an approved or paid
//           proposal, anyone who did NOT vote for the winner can refund
//           at once. S and B are deleted on refund.
// ADMREF:   v0.1. The admin refunds ONE staker of ONE proposal (SLOT, ID,
//           ACC). Same refund core as REFUND. An unpayable owner or a
//           stake below the emit fee is escrowed to the owed ledger.
// ESCROW:   v0.1. Anyone moves one stake of a finished proposal to the
//           owed ledger (OWE:) once DAO_GRACE has passed.
// OWED:     v0.1. The owner pulls the full OWE: balance to himself.
// WITHDRAW: the admin takes surplus XAH. At most 20 percent of FREE per call,
// once every 30 days, and a float of twice the live reserve stays free.
//           Locked and pending XAH, the live reserve and spare state are
//           always left behind too.
// RECOVER:  anyone settles a stranded pending emit once its
//           LastLedgerSequence + 2 has passed and the emitted tx is
//           gone. The full gross goes back to where it came from.
// PRUNE:    P1 ACC: expired SUB entry. P2 ID + ACC or ACCS: S B C V of
//           up to 12 accounts on a finished proposal. P3 ID: retire the
//           proposal. P4 ID: free the slot of a retired proposal once its
//           namespace is empty. P5 (admin) ID or SLOT + KEYS: raw keys.
// SLOTFIX:  v0.1. The admin frees a USED slot whose namespace is empty.
// The emit fee is taken out of the amount paid. Receivers must be
// payable and must not have hooks installed.
//
// Every emit moves its amount into DAO_PENDING, bumps the proposal
// in-flight counter PND_ (kinds 1, 2, 4) and stores a 50B record in
// main under 'E' + emitted tx hash: kind 1B, id 8B, receiver 20B,
// gross 8B, fee 8B, LLS 4B, slot 1B (0xFF for kinds 3 and 5).
// cbak() runs for every applied result and for expiry:
//   tesSUCCESS: settle, then retire a finished empty proposal (fail soft).
//   tec*:       the fee was burned, restore gross - fee. CDL_ is not
//               extended. A CLAIM tec adds 1 to FAIL, the 3rd one
//               closes the claim window. v0.1 spec: a CLAIM tec restores
//               the full gross and the DAO pays the fee while FREE
//               stays >= FEE_FLOOR after it.
//   expired:    restore gross, a restored CLAIM gets CDL_ >= now + 1h.
//   No slot match: the amount that did not leave goes to OWE:.
// Retire: RETIRED bit and creator release first, then the 16 fields
// that exist, ST__ first and CRE_ last.
//
// HookOn: Invoke
// Install param: ADMIN (20B). Missing or equal to the hook account
//   disables every admin action.
// Invoke params:
//   ACT=CLAIM or REFUND, ID 8B
//   ACT=ADMREF, SLOT 1B, ID 8B, ACC 20B (admin)
//   ACT=ESCROW, ID 8B, ACC 20B
//   ACT=OWED (no params)
//   ACT=WITHDRAW, DEST 20B (optional, default ADMIN), AMOUNT 8B drops
//                 (optional, default the most allowed now)
//   ACT=RECOVER, EHASH 32B emitted tx hash
//   ACT=PRUNE, ACC 20B, or ID 8B with ACC 20B or ACCS 20..240B,
//              or ID or SLOT 1B with KEYS 32..256B (admin)
//   ACT=SLOTFIX, SLOT 1B, ID 8B (admin)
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

// A failed or stranded WITHDRAW puts the last withdraw time back.
// prev is 0 when it was the first WITHDRAW.
static inline __attribute__((always_inline)) void wd_restore(uint8_t* hook_acc, uint64_t prev)
{
    if (prev == 0)
    {
        if (SDEL(K_DAO_WDLAST, hook_acc) < 0)
            NO("Could not restore withdraw time");
    }
    else if (sset64(K_DAO_WDLAST, hook_acc, prev) != 8)
        NO("Could not restore withdraw time");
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

// v0.1: after a paid claim, delete the S and B keys of the stakes that
// backed the winner. They were paid through PAY_. Fail soft.
static inline __attribute__((always_inline)) void clean_winvotes(uint8_t* hook_acc, uint8_t* pns, uint64_t id)
{
    uint8_t idx[720], win[20], vb[29];
    PKEY(k_win, id, 'W', 'I', 'N', '_');
    if (PGET(win, k_win, pns, hook_acc) != 20)
        return;
    uint64_t n = idx_read(id, pns, hook_acc, idx);
    PKEY(kb, id, 0, 0, 0, 0);
    for (int i = 0; GUARD(MAX_FUNDERS), i < MAX_FUNDERS; i++)
    {
        if ((uint64_t)i >= n)
            break;
        AKEY(k_b, 'B', id, idx + i * 20);
        if (pread_B(k_b, pns, hook_acc, vb) == 1 && EQ20(vb, win))
            clean_acc(hook_acc, pns, kb, idx + i * 20, TAG_S | TAG_B);
    }
}

int64_t cbak(uint32_t reserved)
{
    _g(1, 1);

    uint8_t hook_acc[20];
    if (hook_account(SBUF(hook_acc)) != 20)
        NO("Could not read hook account");

    // Hash of the emitted payment (also on emit failure, flag 0)
    uint8_t txh[32];
    if (otxn_id(SBUF(txh), 0) != 32)
        NO("Could not read emitted tx id");

    EKEY(ek, txh);
    uint8_t rec[EREC_SIZE];
    if (SGET(rec, ek, hook_acc) != EREC_SIZE)
        OK("No pending record for this emit");

    // reserved 1 = emit failure (expired, never applied, no fee burned).
    // Otherwise the emitted payment was applied: read its result.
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
    // tec: the emit fee was burned, only gross - fee is left
    uint64_t back = expired ? gross : (gross > fee ? gross - fee : 0);

    // Free reserve units, read before any write
    READ_FEES(rb, ri);
    READ_DAO_ACCOUNT(hook_acc, balance, owners);
    READ_SCALE(scale);
    // v0.1: URIToken cost in flight is never free (read once, it loops)
    uint64_t bif = read_bif(hook_acc);
    uint64_t need = rb + owners * ri + bif;
    uint64_t avail = balance > need ? (balance - need) / ri : 0;

    int slot_ok = rec_slot_ok(hook_acc, rec);
    settle_main(hook_acc, ek, gross);

    // Kinds without a proposal: WITHDRAW (3) and the OWED pull (5)
    if (kind == KIND_WITHDRAW)
    {
        if (!failed)
            OK("Emitted payment settled");
        wd_restore(hook_acc, id);
        OK("Withdraw failed. Pending XAH released");
    }
    if (!slot_ok)
    {
        if (!failed)
        {
            if (kind == KIND_OWED)
                OK("Emitted payment settled");
            OK("Emitted payment settled. Its proposal slot was not found");
        }
        // Refund leg and kind 5: the amount that did not leave stays owed
        owe_add(hook_acc, acc, back, 1);
        if (kind == KIND_OWED)
            OK("Owed payout failed. Amount kept as owed");
        OK("Emit record points to a proposal that is not in its slot. Amount kept as owed");
    }

    PROPOSAL_NS(pns, id & 63);
    uint64_t pnd = settle_pnd(hook_acc, pns, id);

    if (!failed)
    {
        if (kind == KIND_CLAIM)
            clean_winvotes(hook_acc, pns, id);
        // A finished proposal with nothing owed and nothing in flight is
        // retired. Skipped (left for PRUNE) if free reserve can not
        // cover it, so this path never rolls back.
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
            // Fail soft. A skipped delete never rolls back the settle
            // above. PRUNE can finish the rest.
            if (retire(hook_acc, id, pns) < 0)
                OK("Emitted payment settled. Proposal clean skipped, use PRUNE");
            OK("Emitted payment settled. Proposal cleaned");
        }
        OK("Emitted payment settled");
    }

    // v0.1: on a CLAIM tec the DAO free funds pay the
    // burned fee and the full gross goes back, only while FREE stays
    // >= FEE_FLOOR with the gross back in LOCKED. Else gross - fee.
    // PENDING and INFLIGHT are already settled here. owners still holds
    // E and PND_, whose deletes pay for PAY_ and FAIL. No new keys.
    int covered = 0;
    if (kind == KIND_CLAIM && !expired && back < gross)
    {
        uint64_t pd = sget64(K_DAO_PENDING, hook_acc);
        uint64_t inf = pd == 0 ? 0 : sget64(K_DAO_INFLIGHT, hook_acc);
        if (FREE_X(balance, sget64(K_DAO_LOCKED, hook_acc) + gross, pd, bif, rb, owners, scale, ri, inf, 0, 0) >= FEE_FLOOR)
        {
            back = gross;
            covered = 1;
        }
    }

    // Only an expiry extends CDL_, never a tec
    restore_payout(hook_acc, pns, kind, id, acc, back, now, expired ? 1 : 0);

    // Count receiver caused CLAIM tec failures. An expiry is not the
    // receiver's fault. On the 3rd tec the claim window closes now.
    if (kind == KIND_CLAIM && !expired)
    {
        PKEY(k_fail, id, 'F', 'A', 'I', 'L');
        uint64_t fails = pget64(k_fail, pns, hook_acc) + 1;
        if (pset64(k_fail, pns, hook_acc, fails) != 8)
            NO("Could not save claim fail count");
        if (fails >= MAX_CLAIM_FAILS)
        {
            PKEY(k_cdl, id, 'C', 'D', 'L', '_');
            if (pget64(k_cdl, pns, hook_acc) > now && pset64(k_cdl, pns, hook_acc, now) != 8)
                NO("Could not close claim window");
            if (covered)
                OK("Payout failed 3 times. Claim window closed, funders can refund. Fee covered by the DAO");
            OK("Payout failed 3 times. Claim window closed, funders can refund");
        }
    }

    if (kind == KIND_CLAIM)
    {
        if (covered)
            OK("Payout failed. Proposal restored, fee covered by the DAO");
        OK("Payout failed. Proposal restored");
    }
    OK("Refund failed. Stake restored");
    return 0;
}

int64_t hook(uint32_t reserved)
{
    _g(1, 1);

    uint8_t hook_acc[20];
    if (hook_account(SBUF(hook_acc)) != 20)
        NO("Could not read hook account");

    uint8_t sender[20];
    if (otxn_field(SBUF(sender), sfAccount) != 20)
        NO("Could not read sender");

    if (otxn_type() != ttINVOKE)
        NO("Unsupported tx type");

    READ_ACT(act);
    if (act != ACT_CLAIM && act != ACT_REFUND && act != ACT_WITHDRAW &&
        act != ACT_RECOVER && act != ACT_PRUNE && act != ACT_ADMREF &&
        act != ACT_ESCROW && act != ACT_OWED && act != ACT_SLOTFIX)
        NO("Unknown DAO action");

    READ_ADMIN(admin, has_admin, hook_acc);

    uint64_t now = (uint64_t)ledger_last_time() + UNIX_OFFSET;
    uint64_t seq = (uint64_t)ledger_seq();

    // Shared tail state (emit, escrow, retire and free tails)
    uint32_t msg = 0, mlen = 0;
    uint64_t id = 0, gross = 0, total = 0, pnd = 0, new_entries = 0, wdprev = 0;
    uint8_t pslot = NO_SLOT, kind = 0, st0 = 0;
    uint8_t to[20];
    uint8_t pns[32];
    int strict = 0, p4 = 0, repaired = 0, slotfix = 0, release = 0, terminal = 0, cdl_new = 0;
    // Tail to run after the action branch: 1 emit, 2 escrow, 3 retire, 4 free
    int tail = 0;
    uint8_t srec[28];

    // ---- RECOVER: settle a stranded pending emit ----
    if (act == ACT_RECOVER)
    {
        uint8_t eh[33];
        if (OPARAM(eh, "EHASH") != 32)
            NO("EHASH param is missing or is not 32 bytes");
        EKEY(rk, eh);
        uint8_t rr[EREC_SIZE];
        if (SGET(rr, rk, hook_acc) != EREC_SIZE)
            NO("Pending emit not found");
        if (seq <= (uint64_t)be32(rr + 45) + RECOVER_MARGIN)
            NO("Emit not expired yet");
        // The emitted tx must be gone from the ledger for good
        uint8_t ekl[34];
        if (util_keylet(SBUF(ekl), KEYLET_EMITTED, (uint32_t)eh, 32, 0, 0, 0, 0) != 34)
            NO("Could not build emitted keylet");
        if (slot_set(SBUF(ekl), 1) != DOESNT_EXIST)
            NO("Emitted payment still in ledger");
        uint8_t rkind = rr[0];
        uint64_t rid = be64(rr + 1);
        uint64_t rgross = be64(rr + 29);
        int rok = rec_slot_ok(hook_acc, rr);
        settle_main(hook_acc, rk, rgross);
        // Past LLS + 2 the emit expired and burned no fee, so the full
        // gross goes back. An expiry may extend CDL_.
        if (rkind == KIND_WITHDRAW)
        {
            wd_restore(hook_acc, rid);
            OK("Stranded emit recovered");
        }
        if (!rok)
        {
            owe_add(hook_acc, rr + 9, rgross, 1);
            if (rkind == KIND_OWED)
                OK("Stranded emit recovered");
            OK("Emit record points to a proposal that is not in its slot. Amount kept as owed");
        }
        PROPOSAL_NS(rns, rid & 63);
        settle_pnd(hook_acc, rns, rid);
        restore_payout(hook_acc, rns, rkind, rid, rr + 9, rgross, now, 1);
        OK("Stranded emit recovered");
    }

    // Live reserve, balance and HookStateScale for every other action
    READ_FEES(rb, ri);
    READ_DAO_ACCOUNT(hook_acc, balance, owners);
    READ_SCALE(scale);
    uint64_t locked = sget64(K_DAO_LOCKED, hook_acc);
    uint64_t pending = sget64(K_DAO_PENDING, hook_acc);
    // Payouts in flight, read before this payout is counted
    uint64_t infe = pending == 0 ? 0 : sget64(K_DAO_INFLIGHT, hook_acc);
    uint64_t inf_new = sexists(K_DAO_INFLIGHT, hook_acc) ? 0 : 1;
    // v0.1: URIToken cost in flight
    uint64_t bif = read_bif(hook_acc);

    // ---- SLOTFIX: admin repair of a USED slot with an empty namespace ----
    if (act == ACT_SLOTFIX)
    {
        REQUIRE_ADMIN(has_admin, admin, sender);
        uint8_t sl[2];
        if (OPARAM(sl, "SLOT") != 1 || sl[0] >= HARD_MAX_SLOTS)
            NO("SLOT must be 1 byte from 0 to 63");
        READ_ID(fid);
        if ((fid & 63) != sl[0])
            NO("SLOT does not match the proposal ID");
        uint8_t sb[16];
        if (SGET(sb, K_DAO_SLOTS, hook_acc) != 16 || !(be64(sb) & (1ULL << sl[0])))
            NO("Slot is not in use");
        SLOTKEY(sk, sl[0]);
        int64_t sl_len = SGET(srec, sk, hook_acc);
        if (sl_len == 28 && be64(srec) != fid)
            NO("Proposal ID does not match the slot");
        id = fid;
        pslot = sl[0];
        slotfix = 1;
        release = sl_len == 28 && !(be64(sb + 8) & (1ULL << sl[0]));
        SETMSG("Slot repaired and freed");
        tail = 4;
    }

    // ---- PRUNE: delete dead state ----
    if (act == ACT_PRUNE)
    {
        uint8_t pa[21], pi[9], accs[240], keys[256], sl[2];
        int64_t alen = OPARAM(pa, "ACC");
        int64_t aslen = OPARAM(accs, "ACCS");
        int64_t ilen = OPARAM(pi, "ID");
        int64_t klen = OPARAM(keys, "KEYS");
        int64_t slen = OPARAM(sl, "SLOT");
        if (alen != DOESNT_EXIST && alen != 20)
            NO("ACC param is missing or is not 20 bytes");
        if (ilen != DOESNT_EXIST && ilen != 8)
            NO("ID param is missing or is not 8 bytes");
        if (alen == 20 && aslen != DOESNT_EXIST)
            NO("Pass ACC or ACCS, not both");
        if (aslen != DOESNT_EXIST && (aslen < 20 || aslen > 240 || aslen % 20 != 0))
            NO("ACCS must hold 1 to 12 accounts of 20 bytes");

        if (klen != DOESNT_EXIST)
        {
            // P5: raw keys, admin only
            if (!has_admin)
                NO("No admin account is set. Admin actions are disabled");
            if (!EQ20(sender, admin))
                NO("Only the DAO admin can delete raw keys");
            if (klen < 32 || klen > 256 || klen % 32 != 0)
                NO("KEYS must hold 1 to 8 keys of 32 bytes");
            uint64_t kid = 0;
            if (ilen == 8)
            {
                kid = be64(pi);
                if (kid == 0)
                    NO("ID must be greater than zero");
                pslot = (uint8_t)(kid & 63);
                SLOTKEY(sk5, pslot);
                if (SGET(srec, sk5, hook_acc) != 28)
                    NO("Proposal not found");
                if (be64(srec) != kid)
                    NO("Proposal ID does not match the slot");
                // The proposal must be retired (bit set or derived)
                uint8_t sb5[16];
                PROPOSAL_NS(ns5, pslot);
                PKEY(c5, kid, 'C', 'R', 'E', '_');
                PKEY(t5, kid, 'S', 'T', '_', '_');
                int bit5 = SGET(sb5, K_DAO_SLOTS, hook_acc) == 16 && (be64(sb5 + 8) & (1ULL << pslot));
                if (!bit5 && (pexists(c5, ns5, hook_acc) || pexists(t5, ns5, hook_acc)))
                    NO("Proposal is still active");
            }
            else if (slen != DOESNT_EXIST)
            {
                if (slen != 1 || sl[0] >= HARD_MAX_SLOTS)
                    NO("SLOT must be 1 byte from 0 to 63");
                pslot = sl[0];
                SLOTKEY(sk6, pslot);
                uint8_t sb6[16];
                if ((SGET(sb6, K_DAO_SLOTS, hook_acc) == 16 && (be64(sb6) & (1ULL << pslot))) ||
                    SGET(srec, sk6, hook_acc) != DOESNT_EXIST)
                    NO("Slot is in use. Pass the proposal ID instead");
            }
            else
                NO("Pass ID or SLOT with KEYS");
            PROPOSAL_NS(kns, pslot);
            int64_t kn = 0;
            // Raw big-endian id prefix, compared as 8 bytes
            uint8_t kpx[8];
            put64(kpx, kid);
            for (int i = 0; GUARD(8), i < 8; i++)
            {
                if (i * 32 >= klen)
                    break;
                uint8_t* kp = keys + i * 32;
                if (ilen == 8 && *(uint64_t*)kp != *(uint64_t*)kpx)
                    NO("Every key must start with the proposal ID");
                if (pexists(kp, kns, hook_acc))
                {
                    if (PDEL(kp, kns, hook_acc) < 0)
                        NO("Could not prune proposal keys");
                    kn++;
                }
            }
            if (kn == 0)
                NO("Nothing to prune");
            OK("Raw keys pruned");
        }

        if (ilen == DOESNT_EXIST)
        {
            // P1 removed in v0.1: UNLIST keeps the subscriber list in step
            if (alen != 20)
                NO("Pass ACC, ACCS or ID");
            NO("Use UNLIST to remove an expired subscription");
        }

        id = be64(pi);
        if (id == 0)
            NO("ID must be greater than zero");
        pslot = (uint8_t)(id & 63);
        {
            SLOTKEY(skp, pslot);
            if (SGET(srec, skp, hook_acc) != 28)
                NO("Proposal not found");
            if (be64(srec) != id)
                NO("Proposal ID does not match the slot");
        }
        PROPOSAL_NS(qns, pslot);
        COPY20(pns, qns);
        *(uint64_t*)(pns + 20) = 0; *(uint32_t*)(pns + 28) = 0;
        PKEY(p_amt, id, 'A', 'M', 'T', '_');
        PKEY(p_cre, id, 'C', 'R', 'E', '_');
        PKEY(p_st,  id, 'S', 'T', '_', '_');
        PKEY(p_dln, id, 'D', 'L', 'N', '_');
        PKEY(p_cdl, id, 'C', 'D', 'L', '_');
        PKEY(p_pnd, id, 'P', 'N', 'D', '_');
        int has_cre = (int)pexists(p_cre, pns, hook_acc);
        uint8_t pst[1];
        pst[0] = 0;
        int has_st = PGET(pst, p_st, pns, hook_acc) == 1;
        uint64_t ppnd = pget64(p_pnd, pns, hook_acc);
        int lists = alen == 20 || aslen != DOESNT_EXIST;

        if (!has_cre && !lists)
        {
            // P4: free the slot of a retired proposal
            if (ppnd > 0)
                NO("A payout is still in flight. Wait for it to settle or run RECOVER");
            if (has_st)
                NO("Proposal is still active");
            uint8_t sb4[16];
            SETMSG("Proposal slot freed");
            tail = 4;
            if (!(SGET(sb4, K_DAO_SLOTS, hook_acc) == 16 && (be64(sb4 + 8) & (1ULL << pslot))))
            {
                // Derived retired state: repair it first, then try to free
                p4 = 1;
                repaired = 1;
                tail = 3;
            }
        }
        else
        {

        // Finished: nothing owed, nothing in flight, and terminal (or
        // already cleaned). Active proposals are never touched.
        if (pget64(p_amt, pns, hook_acc) != 0 || ppnd != 0 ||
            (has_st && !is_terminal(pst[0], now, pget64(p_dln, pns, hook_acc), pget64(p_cdl, pns, hook_acc))))
            NO("Proposal is still active");

        if (lists)
        {
            // P2: S B C V of up to 12 accounts on a finished proposal
            if (alen == 20)
            {
                COPY20(accs, pa);
                aslen = 20;
            }
            int64_t pn = 0;
            PKEY(kb2, id, 0, 0, 0, 0);
            for (int i = 0; GUARD(12), i < 12; i++)
            {
                if (i * 20 >= aslen)
                    break;
                int64_t r = clean_acc(hook_acc, pns, kb2, accs + i * 20, TAG_S | TAG_B | TAG_C | TAG_V);
                if (r < 0)
                    NO("Could not prune proposal keys");
                pn += r;
            }
            if (pn == 0)
                NO("Nothing to prune");
            OK("Proposal account keys pruned");
        }

        // P3: retire the proposal (strict, rejects on a failed write)
        strict = 1;
        SETMSG("Proposal metadata pruned");
        tail = 3;
        }
    }

    // ---- OWED: pull the sender's owed balance ----
    if (act == ACT_OWED)
    {
        OWEKEY(k_owe, sender);
        gross = sget64(k_owe, hook_acc);
        if (gross == 0)
            NO("Nothing is owed to this account");
        kind = KIND_OWED;
        COPY20(to, sender);
        new_entries = 1 + (sexists(K_DAO_PENDING, hook_acc) ? 0 : 1);
        tail = 1;
    }

    // ---- WITHDRAW: admin takes surplus, 20 percent of FREE once per 30 days ----
    if (act == ACT_WITHDRAW)
    {
        REQUIRE_ADMIN(has_admin, admin, sender);
        kind = KIND_WITHDRAW;
        int64_t dr = OPARAM(to, "DEST");
        if (dr == DOESNT_EXIST)
        {
            COPY20(to, admin);
        }
        else if (dr != 20)
            NO("DEST param is missing or is not 20 bytes");
        new_entries = 1 + (sexists(K_DAO_WDLAST, hook_acc) ? 0 : 1) + (sexists(K_DAO_PENDING, hook_acc) ? 0 : 1);
        // Pending payouts still sit in the balance: never surplus
        // float = 2 x the reserve FREE already holds back, at least FEE_FLOOR
        // surplus = sat(FREE(new + CBAK_SLACK, 0) - float)
        uint64_t wnw = new_entries + inf_new + CBAK_SLACK;
        uint64_t wfree = FREE_X(balance, locked, pending, bif, rb, owners, scale, ri, infe, wnw, 0);
        uint64_t wfloat = 2 * FREE_NEED(0, 0, 0, rb, owners, scale, ri, infe, wnw);
        if (wfloat < FEE_FLOOR)
            wfloat = FEE_FLOOR;
        if (wfree <= wfloat)
            NO("No withdrawable surplus");
        uint64_t surplus = wfree - wfloat;
        // v0.1: once per WD_PERIOD, counted from the last successful WITHDRAW
        wdprev = sget64(K_DAO_WDLAST, hook_acc);
        if (wdprev != 0 && now < wdprev + WD_PERIOD)
            NO("Only one withdraw is allowed every 30 days");
        // v0.1: at most WD_PCT percent of FREE less the reward share
        // Reward share fence: RND bytes 124 (high) and 140 (low), set by slot 6
        uint8_t rnd[RND_SIZE];
        uint64_t rsh = PGET(rnd, K_RRND, RWD_NS, hook_acc) == RND_SIZE ?
            ((uint64_t)*(uint32_t*)(rnd + 124) << 32 | *(uint32_t*)(rnd + 140)) : 0;
        uint64_t wb = wfree > rsh ? wfree - rsh : 0;
        uint64_t cap = (wb / 100) * WD_PCT + ((wb % 100) * WD_PCT) / 100;
        uint64_t most = surplus < cap ? surplus : cap;
        if (most == 0)
            NO("No withdrawable surplus");

        uint8_t ab[8];
        int64_t ar = OPARAM(ab, "AMOUNT");
        if (ar == DOESNT_EXIST)
            gross = most;
        else
        {
            if (ar != 8 || be64(ab) == 0)
                NO("AMOUNT must be 8 bytes and above zero");
            if (be64(ab) > surplus)
                NO("Requested amount exceeds surplus");
            if (be64(ab) > cap)
                NO("Withdraw is limited to 20 percent of the free balance");
            gross = be64(ab);
        }
        tail = 1;
    }

    // ---- CLAIM, REFUND, ADMREF, ESCROW: one proposal ----
    if (tail == 0)
    {
        int is_admref = act == ACT_ADMREF;
        int is_escrow = act == ACT_ESCROW;
        uint8_t who[20];
        COPY20(who, sender);
        uint8_t sl[2];
        if (is_admref)
        {
            REQUIRE_ADMIN(has_admin, admin, sender);
            if (OPARAM(sl, "SLOT") != 1 || sl[0] >= HARD_MAX_SLOTS)
                NO("SLOT must be 1 byte from 0 to 63");
        }
        READ_ID(pid);
        id = pid;
        if (is_admref || is_escrow)
        {
            uint8_t ab[21];
            if (OPARAM(ab, "ACC") != 20)
                NO("ACC param is missing or is not 20 bytes");
            COPY20(who, ab);
        }
        if (is_admref && sl[0] != (uint8_t)(id & 63))
            NO("SLOT does not match the proposal ID");
        RESOLVE_PROPOSAL(id, rslot, rns, rrec, hook_acc);
        pslot = rslot;
        COPY20(pns, rns);
        *(uint64_t*)(pns + 20) = 0; *(uint32_t*)(pns + 28) = 0;
        COPY20(to, who);

        PKEY(k_amt, id, 'A', 'M', 'T', '_');
        PKEY(k_cre, id, 'C', 'R', 'E', '_');
        PKEY(k_st,  id, 'S', 'T', '_', '_');
        PKEY(k_dln, id, 'D', 'L', 'N', '_');
        PKEY(k_win, id, 'W', 'I', 'N', '_');
        PKEY(k_cdl, id, 'C', 'D', 'L', '_');
        PKEY(k_pay, id, 'P', 'A', 'Y', '_');
        PKEY(k_pnd, id, 'P', 'N', 'D', '_');
        AKEY(k_stk, 'S', id, who);
        AKEY(k_vby, 'B', id, who);

        uint8_t cre[20], st[1], win[20];
        if (PGET(cre, k_cre, pns, hook_acc) != 20 || PGET(st, k_st, pns, hook_acc) != 1)
            NO("Proposal not found");
        st0 = st[0];
        total = pget64(k_amt, pns, hook_acc);
        pnd = pget64(k_pnd, pns, hook_acc);
        uint64_t dln = pget64(k_dln, pns, hook_acc);
        // Claim deadline. 0 means not set (no window).
        uint64_t cdl = pget64(k_cdl, pns, hook_acc);
        int claim_expired = (cdl > 0 && now >= cdl);
        int has_win = PGET(win, k_win, pns, hook_acc) == 20;
        terminal = is_terminal(st0, now, dln, cdl);
        if ((is_admref || is_escrow) && pnd > 0)
            NO("A payout is still in flight. Wait for it to settle or run RECOVER");

        // v0.1: a funder with no stake left was refunded or settled
        int listed = 0;
        uint8_t lix[720];
        uint64_t ln = act != ACT_CLAIM && pget64(k_stk, pns, hook_acc) == 0 ? idx_read(id, pns, hook_acc, lix) : 0;
        for (int i = 0; GUARD(MAX_FUNDERS), i < MAX_FUNDERS; i++)
        {
            if ((uint64_t)i >= ln)
                break;
            listed |= EQ20(lix + i * 20, who) ? 1 : 0;
        }

        if (act == ACT_CLAIM)
        {
            if (st0 != 1)
                NO("Proposal is not approved for payout");
            if (!has_win || !EQ20(win, sender))
                NO("Only the approved winner can claim");
            if (claim_expired)
                NO("Claim window expired. Proposal is refundable");
            // Option A: only the stakes that voted for the winner
            gross = pget64(k_pay, pns, hook_acc);
            if (gross > total)
                gross = total;
            if (gross == 0)
                NO("Nothing left to claim");
            kind = KIND_CLAIM;
            new_entries = 1 + (pnd ? 0 : 1) + (sexists(K_DAO_PENDING, hook_acc) ? 0 : 1);
            tail = 1;
        }
        else
        {
        // Refund core shared by REFUND, ADMREF and ESCROW
        uint64_t stake = pget64(k_stk, pns, hook_acc);
        uint8_t vby[29];
        int rcpt = pread_B(k_vby, pns, hook_acc, vby);
        if (rcpt < 0)
            NO("Vote receipt has a bad length");
        int backed = rcpt == 1 && has_win && EQ20(vby, win);

        if (act == ACT_REFUND)
        {
            if (stake == 0)
            {
                OWEKEY(k_owe, sender);
                if (sget64(k_owe, hook_acc) > 0)
                    NO("Your stake was moved to the owed balance. Use OWED to withdraw it");
                if (listed && st0 == 2)
                    NO("Your stake was already settled when the proposal was claimed");
                if (listed)
                    NO("Your stake was already refunded");
                NO("No refundable stake found");
            }
            int refundable = st0 == 3 || st0 == 4 || (st0 == 0 && now >= dln) || (st0 == 1 && claim_expired);
            if (!refundable && (st0 == 1 || st0 == 2))
            {
                // Option A: a stake that did not back the winner was
                // never part of PAY_ and is refundable at once
                if (backed && st0 == 2)
                    NO("Your stake went to the winning claim");
                if (backed)
                    NO("Your stake backs the approved claim");
                refundable = 1;
            }
            if (!refundable)
                NO("Proposal is not refundable yet");
        }
        else
        {
            if (is_admref && st0 == 0 && now < dln && !sexists(K_DAO_PAUSED, hook_acc))
                NO("An open proposal can only be refunded early while the DAO is paused");
            if (is_admref && st0 == 1 && !claim_expired)
                NO("Proposal is approved. The winner can claim until the claim window ends");
            if (is_escrow)
            {
                if (!terminal)
                    NO("Proposal is not finished yet");
                // Terminal time T, then the grace period
                uint64_t t = (st0 == 1 || ((st0 == 3 || st0 == 4) && cdl > 0)) ? cdl : dln;
                uint64_t grace = sget64(K_DAO_GRACE, hook_acc);
                if (grace < GRACE_MIN || grace > GRACE_MAX)
                    grace = DEFAULT_GRACE;
                if (now < t + grace)
                    NO("The grace period for this proposal has not ended");
            }
            AKEY(k_clm, 'C', id, who);
            AKEY(k_vot, 'V', id, who);
            if (stake == 0 && rcpt != 1 && !pexists(k_clm, pns, hook_acc) && !pexists(k_vot, pns, hook_acc))
            {
                if (listed)
                    NO("This stake was already refunded");
                NO("None of the listed accounts hold a stake in this proposal");
            }
        }

        // A winner-funder of a paid proposal was paid through PAY_.
        // Never pay out more than the proposal still holds.
        gross = (st0 == 2 && backed) ? 0 : (stake < total ? stake : total);

        if (is_admref)
        {
            // First call freezes the proposal: ST__ 4 (not on a paid
            // proposal) and CDL_ = now when absent
            cdl_new = cdl == 0;
            if (cdl_new && pset64(k_cdl, pns, hook_acc, now) != 8)
                NO("Could not save proposal state");
            uint8_t s4 = 4;
            if (st0 != 2 && st0 != 4 && PSET(&s4, 1, k_st, pns, hook_acc) != 1)
                NO("Could not save proposal state");
            terminal = 1;
        }
        kind = is_admref ? KIND_ADMREF : KIND_REFUND;
        new_entries = 1 + cdl_new + (pnd ? 0 : 1) + (sexists(K_DAO_PENDING, hook_acc) ? 0 : 1);
        tail = (is_escrow || gross == 0) ? 2 : 1;
        }
    }

    if (tail == 1)
    {
        // One emit site for CLAIM, REFUND, ADMREF, WITHDRAW and OWED.
        // Flags and hooks may have changed since the claim was submitted.
        int prc;
        PAYABLE_RC(to, prc);

        if (etxn_reserve(1) != 1)
            NO("Could not reserve emit");
        // Price the payment, then rebuild it with the fee taken out
        uint8_t tx[DAO_PAY_SIZE];
        int tx_len = 0;
        DAO_PAYMENT(tx, gross, to, tx_len);
        int64_t fee = etxn_fee_base((uint32_t)tx, tx_len);
        if (fee <= 0)
            NO("Could not price emit fee");
        if (kind == KIND_ADMREF && (prc != 0 || gross <= (uint64_t)fee))
            tail = 2;
        else
        {
        if (prc == 1) NO("Could not load account");
        if (prc == 2) NO("Account has DepositAuth set. Payout would fail");
        if (prc == 3) NO("Account has RequireDestTag set. Payout would fail");
        if (prc == 4) NO("Account has hooks installed. Payout could fail");
        if (gross <= (uint64_t)fee)
        {
            if (kind == KIND_WITHDRAW) NO("Surplus too small for emit fee");
            if (kind == KIND_OWED) NO("Owed amount is below the emit fee");
            NO("Amount too small to cover emit fee");
        }

        // Locked + pending is unchanged by this payout (it only moves
        // from locked to pending), so the books must still cover the
        // reserve plus CBAK_SLACK spare entries for the cbak.
        // v0.1: callback slack per payout in flight, the
        // emit fee and PAYOUT_CUSHION stay covered
        if (balance < locked + pending + bif + rb + (owners + (new_entries + inf_new + CBAK_SLACK * (1 + infe)) * scale) * ri +
            (uint64_t)fee + PAYOUT_CUSHION)
            NO("DAO reserve too low. Send a TOPUP payment");

        DAO_PAYMENT(tx, gross - (uint64_t)fee, to, tx_len);

        // Update state before emit. A failed emit rolls it all back.
        int has_proposal = kind == KIND_CLAIM || kind == KIND_REFUND || kind == KIND_ADMREF;
        if (has_proposal)
        {
            PKEY(k_amt, id, 'A', 'M', 'T', '_');
            PKEY(k_pnd, id, 'P', 'N', 'D', '_');
            if (kind == KIND_CLAIM)
            {
                PKEY(k_st, id, 'S', 'T', '_', '_');
                PKEY(k_pay, id, 'P', 'A', 'Y', '_');
                uint8_t s2 = 2;
                if (PSET(&s2, 1, k_st, pns, hook_acc) != 1 || PDEL(k_pay, pns, hook_acc) < 0)
                    NO("Could not save proposal state");
            }
            // Winner claim data is no longer needed. A refund clears the
            // stake and ballot, an admin refund also C and V.
            int tags = kind == KIND_CLAIM ? (TAG_C | TAG_V) :
                (kind == KIND_REFUND ? (TAG_S | TAG_B) : (TAG_S | TAG_B | TAG_C | TAG_V));
            PKEY(kb1, id, 0, 0, 0, 0);
            if (clean_acc(hook_acc, pns, kb1, to, tags) < 0)
                NO("Could not clear stake");
            if (pset64(k_amt, pns, hook_acc, total > gross ? total - gross : 0) != 8 ||
                sset64(K_DAO_LOCKED, hook_acc, locked > gross ? locked - gross : 0) != 8 ||
                pset64(k_pnd, pns, hook_acc, pnd + 1) != 8)
                NO("Could not save proposal state");
        }
        else
            pslot = NO_SLOT;
        if (sset64(K_DAO_PENDING, hook_acc, pending + gross) != 8 ||
            sset64(K_DAO_INFLIGHT, hook_acc, infe + 1) != 8)
            NO("Could not save pending payout");
        if (kind == KIND_WITHDRAW)
        {
            if (sset64(K_DAO_WDLAST, hook_acc, now) != 8)
                NO("Could not save withdraw time");
        }
        if (kind == KIND_OWED)
        {
            OWEKEY(k_owe, to);
            uint64_t owed = sget64(K_DAO_OWED, hook_acc);
            if (SDEL(k_owe, hook_acc) < 0 ||
                sset64(K_DAO_OWED, hook_acc, owed > gross ? owed - gross : 0) != 8 ||
                sset64(K_DAO_LOCKED, hook_acc, locked > gross ? locked - gross : 0) != 8)
                NO("Could not save owed balance");
            id = 0;
        }

        uint8_t eh[32];
        if (emit(SBUF(eh), (uint32_t)tx, tx_len) != 32)
            NO("Payout emit failed");

        // Pending record for cbak / RECOVER: kind, id, receiver, gross,
        // fee, LastLedgerSequence, slot
        uint8_t rec[EREC_SIZE];
        uint32_t lls = (uint32_t)seq + DAO_LLS_OFFSET;
        rec[0] = kind;
        put64(rec + 1, kind == KIND_WITHDRAW ? wdprev : id);
        COPY20(rec + 9, to);
        put64(rec + 29, gross);
        put64(rec + 37, (uint64_t)fee);
        rec[45] = (uint8_t)(lls >> 24); rec[46] = (uint8_t)(lls >> 16);
        rec[47] = (uint8_t)(lls >> 8);  rec[48] = (uint8_t)lls;
        rec[49] = pslot;
        EKEY(ek, eh);
        if (SSET(rec, EREC_SIZE, ek, hook_acc) != EREC_SIZE)
            NO("Could not save pending record");
#ifdef TEST_EMIT_FAIL
        // Test build only: act as if the emit failed after the writes
        NO("Payout emit failed");
#endif

        if (kind == KIND_WITHDRAW)
            OK("Surplus withdrawn");
        if (kind == KIND_CLAIM)
            OK("Proposal payout emitted");
        if (kind == KIND_ADMREF)
            OK("Admin refund emitted");
        if (kind == KIND_OWED)
            OK("Owed amount emitted");
        OK("Refund emitted");
        }
    }

    if (tail == 2)
    {
        // One account on one proposal, nothing emitted: delete its keys,
        // move gross from AMT_ to its owed balance (LOCKED unchanged)
        OWEKEY(k_owe, to);
        new_entries = cdl_new + (gross > 0 && !sexists(k_owe, hook_acc) ? 1 : 0) +
            (gross > 0 && !sexists(K_DAO_OWED, hook_acc) ? 1 : 0);
        if (balance < locked + pending + bif + rb + (owners + (new_entries + STATE_SLACK + CBAK_SLACK * infe) * scale) * ri +
            PAYOUT_CUSHION)
            NO("DAO reserve too low for new state. Send a TOPUP payment");
        PKEY(kb3, id, 0, 0, 0, 0);
        if (clean_acc(hook_acc, pns, kb3, to, TAG_S | TAG_B | TAG_C | TAG_V) < 0)
            NO("Could not clear stake");
        total = total > gross ? total - gross : 0;
        if (gross > 0)
        {
            PKEY(k_amt, id, 'A', 'M', 'T', '_');
            if (pset64(k_amt, pns, hook_acc, total) != 8)
                NO("Could not save proposal state");
            owe_add(hook_acc, to, gross, 0);
            SETMSG("Stake moved to the owed balance. The owner can withdraw it with OWED");
        }
        else
            SETMSG("Account keys cleaned. No refund was due");
        // Inline retire only here, where nothing was emitted
        if (total != 0 || pnd != 0 || !terminal)
            accept(msg, mlen, __LINE__);
        tail = 3;
    }

    if (tail == 3)
    {
        // One retire site in hook(): P3, P4 repair and inline retire
        int64_t rr = retire(hook_acc, id, pns);
        if (strict && rr < 0)
            NO("Could not prune proposal");
        if (!p4)
            accept(msg, mlen, __LINE__);
    }

    // tail 4, or tail 3 after a P4 repair
    {
        // P4 and SLOTFIX: free a slot whose namespace is proven empty
        PROPOSAL_NS(fns, pslot);
        uint8_t dk[34];
        if (util_keylet(SBUF(dk), KEYLET_HOOK_STATE_DIR, (uint32_t)hook_acc, 20, (uint32_t)fns, 32, 0, 0) != 34)
            NO("Could not build namespace keylet");
        if (slot_set(SBUF(dk), PROBE_SLOT) != DOESNT_EXIST)
        {
            if (slotfix)
                NO("Slot namespace is not empty. Run PRUNE first");
            if (repaired)
                OK("This proposal slot still holds old keys. Ask anyone to run PRUNE to clean it");
            NO("This proposal slot still holds old keys. Prune the listed accounts first");
        }
        uint8_t sb[16];
        SLOTKEY(sk, pslot);
        uint64_t bit = 1ULL << pslot;
        if (SGET(sb, K_DAO_SLOTS, hook_acc) != 16)
            NO("Slot is not in use");
        put64(sb, be64(sb) & ~bit);
        put64(sb + 8, be64(sb + 8) & ~bit);
        if (SSET(sb, 16, K_DAO_SLOTS, hook_acc) != 16 ||
            (release && crt_release(hook_acc, srec + 8) < 0) ||
            (sexists(sk, hook_acc) && SDEL(sk, hook_acc) < 0))
            NO("Could not free proposal slot");
        accept(msg, mlen, __LINE__);
    }
    return 0;
}
