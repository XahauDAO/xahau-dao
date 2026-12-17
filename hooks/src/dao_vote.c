//**************************************************************
// Xahau DAO v0.1 - Slot 3: Vote (claims, weighted votes, cancel, strike)
// Author: @Handy_4ndy
//
// SUBMIT: a subscribed builder submits a claim on an open proposal.
//         Accounts with a stake can not claim, the claimant must be
//         payable and hook free, and a claim can not change once it
//         has votes. At most 32 claims per proposal.
// VOTE:   a contributor backs one other claimant with their full
//         stake (no subscription needed). Self votes are refused.
//         Every vote adds its weight to VOTW. Funding and CANCEL
//         freeze once VOTW reaches 10 percent of AMT_.
//         Crossing the proposal THRESH marks it approved, starts the
//         claim window and records PAY_ = the stakes that voted for
//         the winner (Option A). Only PAY_ is paid to the winner.
//         Every other stake stays refundable.
//         ACT=VOTE with CHG=1 moves the voter's full weight to
//         another claimant. One change per voter per proposal (flag in
//         the 29B receipt), only while the proposal is open and before
//         the deadline. VOTW does not change. A switch that reaches
//         THRESH approves the proposal at once.
// CANCEL: the creator cancels a cancellable (CNC_ = 1) open proposal
//         while voted weight is under 10 percent of AMT_. v0.1: also
//         writes CDL_ = now when absent (start of the escrow grace).
// STRIKE: the creator deletes a claim with zero votes on an open
//         proposal and frees its claim place (CLMC - 1).
// v0.1: the proposal is resolved through its slot (id & 63) and every
// proposal key is read and written in the slot namespace PRPnn.
//
// HookOn: Invoke
// Install params: none
// Invoke params: ACT (SUBMIT, VOTE, CANCEL, STRIKE), ID 8B,
//   PROOF 1..256B (SUBMIT, optional), DEST 20B (VOTE),
//   CHG 1B = 1 (VOTE, optional, switch an earlier vote once),
//   TARGET 20B (STRIKE)
//**************************************************************

#include "dao_common.h"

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
    if (act != ACT_SUBMIT && act != ACT_VOTE && act != ACT_CANCEL && act != ACT_STRIKE)
        NO("Unknown DAO action");
    READ_ID(id);
    RESOLVE_PROPOSAL(id, pslot, pns, srec, hook_acc);
    // Live reserve, balance and HookStateScale for REQUIRE_RESERVE
    RESERVE_CTX(hook_acc);

    uint64_t now = (uint64_t)ledger_last_time() + UNIX_OFFSET;

    PKEY(k_amt, id, 'A', 'M', 'T', '_');
    PKEY(k_cre, id, 'C', 'R', 'E', '_');
    PKEY(k_st,  id, 'S', 'T', '_', '_');
    PKEY(k_dln, id, 'D', 'L', 'N', '_');
    PKEY(k_cnc, id, 'C', 'N', 'C', '_');
    PKEY(k_clmc, id, 'C', 'L', 'M', 'C');
    PKEY(k_votw, id, 'V', 'O', 'T', 'W');

    uint8_t cre[20];
    uint64_t total = pget64(k_amt, pns, hook_acc);
    if (PGET(cre, k_cre, pns, hook_acc) != 20 || total == 0)
        NO("Proposal not found");

    uint8_t st[1];
    if (PGET(st, k_st, pns, hook_acc) != 1)
        NO("Proposal record is incomplete");
    if (st[0] != 0)
        NO("Proposal is not open");

    uint64_t clmc = pget64(k_clmc, pns, hook_acc);
    // v0.1: total voted weight. votw <= total <= 1e17, so
    // votw * 100 <= 1e19 < 2^64.
    uint64_t votw = pget64(k_votw, pns, hook_acc);
    int frozen = votw > 0 && votw * 100 >= total * FREEZE_PCT;

    if (act == ACT_CANCEL)
    {
        uint8_t cnc[1];
        if (PGET(cnc, k_cnc, pns, hook_acc) != 1 || cnc[0] != 1)
            NO("Proposal is not cancellable");
        if (!EQ20(sender, cre))
            NO("Only the proposal creator can cancel");
        if (frozen)
            NO("Cannot cancel once votes reach 10 percent of the proposal funding");
        // v0.1 (6.7): CDL_ = now when absent, the escrow grace start
        PKEY(k_cdl0, id, 'C', 'D', 'L', '_');
        int cdl_new = !pexists(k_cdl0, pns, hook_acc);
        if (cdl_new)
            REQUIRE_RESERVE(hook_acc, 1, 0);
        uint8_t s3 = 3;
        if (PSET(&s3, 1, k_st, pns, hook_acc) != 1 ||
            (cdl_new && pset64(k_cdl0, pns, hook_acc, now) != 8))
            NO("Could not save proposal state");
        OK("Proposal canceled. Contributors can refund");
    }

    // v0.1: creator strikes a zero-vote claim
    if (act == ACT_STRIKE)
    {
        if (!EQ20(sender, cre))
            NO("Only the proposal creator can strike a claim");
        uint8_t tgt[21];
        if (OPARAM(tgt, "TARGET") != 20)
            NO("TARGET param is missing or is not 20 bytes");
        AKEY(k_sc, 'C', id, tgt);
        if (!pexists(k_sc, pns, hook_acc))
            NO("Claim not found");
        AKEY(k_sv, 'V', id, tgt);
        if (pget64(k_sv, pns, hook_acc) > 0)
            NO("Cannot strike a claim that already has votes");
        // Deletes only, no new state
        if (PDEL(k_sc, pns, hook_acc) < 0)
            NO("Could not strike claim");
        if ((clmc > 1 ? pset64(k_clmc, pns, hook_acc, clmc - 1) : PDEL(k_clmc, pns, hook_acc)) < 0)
            NO("Could not save claim count");
        OK("Zero-vote claim struck");
    }

    if (now >= pget64(k_dln, pns, hook_acc))
        NO("Proposal deadline has passed");

    if (act == ACT_SUBMIT)
    {
        // Contributors (incl. the creator) can not claim their own pot
        AKEY(k_stk, 'S', id, sender);
        if (pget64(k_stk, pns, hook_acc) > 0)
            NO("Contributors cannot claim this proposal");

        // Claimant must be able to receive the payout later
        CHECK_PAYABLE(sender, 1, 2);
        CHECK_NO_HOOKS(sender, 3);

        // No bait and switch after votes arrived
        AKEY(k_vot, 'V', id, sender);
        if (pget64(k_vot, pns, hook_acc) > 0)
            NO("Cannot edit claim after votes exist");

        uint8_t proof[256];
        int64_t plen = OPARAM(proof, "PROOF");
        if (plen == DOESNT_EXIST)
        {
            proof[0] = 0x01;
            plen = 1;
        }
        else if (plen < 1 || plen > 256)
            NO("PROOF must be 1 to 256 bytes");

        AKEY(k_clm, 'C', id, sender);
        int is_new = !pexists(k_clm, pns, hook_acc);
        // v0.1: bound the claim keys one proposal can add
        if (is_new && clmc >= MAX_CLAIMS_PER_PROPOSAL)
            NO("Claim limit reached for this proposal (max 32 claims)");
        REQUIRE_RESERVE(hook_acc, (is_new ? 1 : 0) + (pexists(k_clmc, pns, hook_acc) ? 0 : 1), 0);

        if (PSET(proof, (uint32_t)plen, k_clm, pns, hook_acc) != plen)
            NO("Could not save claim");
        if (is_new && pset64(k_clmc, pns, hook_acc, clmc + 1) != 8)
            NO("Could not save claim count");
        OK("Claim submitted");
    }

    // ---- VOTE ----
    uint8_t dest[20];
    if (OPARAM(dest, "DEST") != 20)
        NO("DEST param is missing or is not 20 bytes");
    if (EQ20(dest, sender))
        NO("Cannot vote for your own claim");

    AKEY(k_clm, 'C', id, dest);
    if (!pexists(k_clm, pns, hook_acc))
        NO("No claim found for candidate");

    AKEY(k_stk, 'S', id, sender);
    uint64_t stake = pget64(k_stk, pns, hook_acc);
    if (stake == 0)
        NO("No XAH stake on this proposal");

    // v0.1: optional CHG param. Missing = normal vote. Present must be
    // exactly one byte equal to 1.
    int chg = 0;
    {
        uint8_t cb[2];
        int64_t cl = OPARAM(cb, "CHG");
        if (cl != DOESNT_EXIST)
        {
            if (cl != 1 || cb[0] != 1)
                NO("CHG param must be 1 byte equal to 1");
            chg = 1;
        }
    }

    // B: 20B claimant voted for + 8B weight + 1B changed flag. The
    // shared reader accepts only 28B (legacy) or 29B. dao_propose
    // refuses any top-up from an account with B, so B weight equals S.
    AKEY(k_vby, 'B', id, sender);
    uint8_t vby[29];
    int rcpt = pread_B(k_vby, pns, hook_acc, vby);
    if (rcpt < 0)
        NO("Vote receipt has a bad length");

    uint8_t old[20];
    uint64_t oldv = 0;
    if (chg)
    {
        if (rcpt != 1)
            NO("No earlier vote to change. Vote first");
        if (vby[28] != 0)
            NO("You have already changed your vote on this proposal");
        if (EQ20(vby, dest))
            NO("Already voting for this claimant");
        if (be64(vby + 20) != stake)
            NO("Vote receipt does not match your stake");
        COPY20(old, vby);
        AKEY(k_ov, 'V', id, old);
        oldv = pget64(k_ov, pns, hook_acc);
        if (oldv < stake)
            NO("Vote totals out of balance");
    }
    else if (rcpt == 1)
    {
        if (!EQ20(vby, dest))
            NO("Already voted for another claimant");
        NO("Already voted with full stake");
    }

    // Value read, a V key never holds zero
    AKEY(k_vot, 'V', id, dest);
    uint64_t prev = pget64(k_vot, pns, hook_acc);
    int vot_new = prev == 0;
    uint64_t votes = prev + stake;

    // Threshold: proposal THRESH, else DAO_THRESH, else 51
    PKEY(k_thr, id, 'T', 'H', 'R', '_');
    uint64_t thresh = DEFAULT_THRESH;
    uint8_t tb[1];
    if (PGET(tb, k_thr, pns, hook_acc) == 1 && tb[0] >= THRESH_MIN && tb[0] <= THRESH_MAX)
        thresh = tb[0];
    else if (SGET(tb, K_DAO_THRESH, hook_acc) == 1 && tb[0] >= THRESH_MIN && tb[0] <= THRESH_MAX)
        thresh = tb[0];

    int passed = votes * 100 >= total * thresh;
    PKEY(k_win, id, 'W', 'I', 'N', '_');
    PKEY(k_cdl, id, 'C', 'D', 'L', '_');
    PKEY(k_pay, id, 'P', 'A', 'Y', '_');

    // A switch adds no B and no VOTW key. The old V delete is not
    // netted, the new V key is counted in full.
    REQUIRE_RESERVE(hook_acc, (chg ? 0 : 1) + (vot_new ? 1 : 0) +
        (chg ? 0 : (pget64(k_votw, pns, hook_acc) == 0 ? 1 : 0)) +
        (passed ? (pexists(k_win, pns, hook_acc) ? 0 : 1) + (pexists(k_cdl, pns, hook_acc) ? 0 : 1) +
                  (pexists(k_pay, pns, hook_acc) ? 0 : 1) : 0), 0);

    COPY20(vby, dest);
    put64(vby + 20, stake);
    vby[28] = chg ? 1 : 0;
    if (pset64(k_vot, pns, hook_acc, votes) != 8 ||
        PSET(vby, 29, k_vby, pns, hook_acc) != 29)
        NO("Could not save vote");
    if (chg)
    {
        // Move the weight: old V down (deleted at zero), VOTW unchanged
        AKEY(k_ov2, 'V', id, old);
        if ((oldv == stake ? PDEL(k_ov2, pns, hook_acc) : pset64(k_ov2, pns, hook_acc, oldv - stake)) < 0)
            NO("Could not save vote");
    }
    else if (pset64(k_votw, pns, hook_acc, votw + stake) != 8)
        NO("Could not save vote");

    if (passed)
    {
        // Claim window: proposal CLAIM_WIN, else DAO_CLMWIN, else 7 days
        PKEY(k_clw, id, 'C', 'L', 'W', '_');
        uint64_t clw = pget64(k_clw, pns, hook_acc);
        if (clw == 0 || clw > MAX_WINDOW)
            clw = sget64(K_DAO_CLMWIN, hook_acc);
        if (clw == 0 || clw > MAX_WINDOW)
            clw = DEFAULT_CLAIM_WIN;
        // Option A: the winner is owed only the stakes that voted for them
        uint8_t s1 = 1;
        if (PSET(&s1, 1, k_st, pns, hook_acc) != 1 ||
            PSET(dest, 20, k_win, pns, hook_acc) != 20 ||
            pset64(k_cdl, pns, hook_acc, now + clw) != 8 ||
            pset64(k_pay, pns, hook_acc, votes) != 8)
            NO("Could not save vote result");
        if (chg)
            OK("Vote changed. Winner can now claim");
        OK("Vote passed. Winner can now claim");
    }

    if (chg)
        OK("Vote changed");
    OK("Vote recorded");
    return 0;
}
