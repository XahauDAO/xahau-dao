//**************************************************************
// Xahau DAO v0.1 - Slot 6: AutoClaim and reward split
// Author: @Handy_4ndy
//
// Claims the Xahau Balance Adjustment for the DAO host on a Cron and
// splits each reward: 80 percent (100 - KEEP) goes in equal shares
// to the subscribers active at the snapshot and at least MINAGE old,
// the rest stays with the DAO. v0.1 spec, section B5.
//
// Runs (always weak, chosen by RND.ST):
//   GenesisMint: read the reward, lock the pool, start counting
//   Cron COUNTING: count active positions, then open the round
//   Cron OPEN: pay one batch of equal shares
//   Cron CLOSING: wait for legs, settle, then the claim step
//   Cron IDLE: claim step (claim when due, else arm the monthly run)
// Every CronSet goes through one money gate (ARM). Fees are paid only
// from FREE, never from locked or pending money.
//
// HookOn: Cron (92) + GenesisMint (96). Flags 5 (override, collect)
// HookCanEmit: Payment + CronSet + ClaimReward
// Install params: none (test build only: TEST_SRC, TEST_WEAK)
// Namespaces: RWD (CFG, LIST, I, A read, RND written), main (locks)
//**************************************************************

#include "dao_common.h"

#define ttCRON 92
#define ttCRON_SET 93
#define ttGENESIS_MINT 96
#define sfGenesisMints ((15U << 16U) + 96U)
#define sfBaseFeeDrops ((6U << 16U) + 22U)
#define FC_START_TIME 93U
#define FC_REPEAT_COUNT 94U
#define FC_DELAY_SECONDS 95U
#define AC_TX_SIZE 272U

#ifdef RWD_TEST_PERIOD
#undef CLAIM_PERIOD
#define CLAIM_PERIOD ((uint64_t)RWD_TEST_PERIOD)
#undef RETRY_GAP
#define RETRY_GAP 120ULL
#endif
#ifdef RWD_TEST_TRIGGER
#undef WAIT_LONG
#define WAIT_LONG 60ULL
static uint8_t K_TGM[32] = {'T', 'G', 'M'};
#endif

// Genesis account rHb9CJAWyB4rj91VRWn96DkukG4bwdtyTh
static uint8_t GENESIS[20] = {
    0xB5U, 0xF7U, 0x62U, 0x79U, 0x8AU, 0x53U, 0xD5U, 0x43U, 0xA0U, 0x14U,
    0xCAU, 0xF8U, 0xB2U, 0x97U, 0xCFU, 0xF8U, 0xF2U, 0xF9U, 0x37U, 0xE8U};

// Result messages (data only, one accept call)
static uint8_t m0[] = "AutoClaim: pass";
static uint8_t m1[] = "Rewards: mint not from genesis. Ignored";
static uint8_t m2[] = "Rewards: reward amount could not be read. Reward kept by the DAO";
static uint8_t m3[] = "Rewards: a round is still open. Reward carried to the next round";
static uint8_t m4[] = "Rewards are on hold. Reward carried to the next round";
static uint8_t m5[] = "Rewards: no subscribers. Reward carried to the next round";
static uint8_t m6[] = "Rewards: share is below the minimum. Reward carried to the next round";
static uint8_t m7[] = "Rewards: the DAO part does not cover the round costs. Reward carried to the next round";
static uint8_t m8[] = "Rewards: reward received. Counting active subscribers";
static uint8_t m9[] = "Rewards: counting subscribers";
static uint8_t m10[] = "Rewards: no active subscribers. Reward carried to the next round";
static uint8_t m11[] = "Rewards round opened";
static uint8_t m12[] = "Rewards are on hold. The open round was carried to the next round";
static uint8_t m13[] = "Rewards: DAO balance too low for this batch. Waiting";
static uint8_t m14[] = "Rewards: the round could not pay its fees. Round carried to the next round";
static uint8_t m15[] = "Rewards batch paid";
static uint8_t m16[] = "Rewards: waiting for the last batch to settle";
static uint8_t m17[] = "Rewards: DAO balance too low. Schedule stopped. Top up the DAO and send KICK";
static uint8_t m18[] = "AutoClaim: reward not due yet, next run armed";
static uint8_t m19[] = "AutoClaim: cooldown active";
static uint8_t m20[] = "AutoClaim: DAO balance too low to claim. Waiting";
static uint8_t m21[] = "AutoClaim: reward claimed, next run armed";
static uint8_t m22[] = "Rewards: DAO balance too low. Schedule stopped. Top up the DAO and send KICK";
static uint8_t m23[] = "Rewards round closed. AutoClaim: reward not due yet, next run armed";
static uint8_t m24[] = "Rewards round closed. AutoClaim: cooldown active";
static uint8_t m25[] = "Rewards round closed. AutoClaim: DAO balance too low to claim. Waiting";
static uint8_t m26[] = "Rewards round closed. AutoClaim: reward claimed, next run armed";
static uint8_t m27[] = "Rewards round closed. Rewards: DAO balance too low. Schedule stopped. Top up the DAO and send KICK";
static uint8_t m28[] = "Rewards: the last reward was not seen. Kept by the DAO. AutoClaim: reward not due yet, next run armed";
static uint8_t m29[] = "Rewards: the last reward was not seen. Kept by the DAO. AutoClaim: cooldown active";
static uint8_t m30[] = "Rewards: the last reward was not seen. Kept by the DAO. AutoClaim: DAO balance too low to claim. Waiting";
static uint8_t m31[] = "Rewards: the last reward was not seen. Kept by the DAO. AutoClaim: reward claimed, next run armed";
static uint8_t m32[] = "Rewards: the last reward was not seen. Kept by the DAO. Rewards: DAO balance too low. Schedule stopped. Top up the DAO and send KICK";
static uint8_t m33[] = "AutoClaim: ClaimReward emit failed";
static uint8_t m34[] = "AutoClaim: CronSet emit failed";
static uint8_t m35[] = "AutoClaim: could not save last run";
#ifdef RWD_TEST_TRIGGER
static uint8_t m36[] = "AutoClaim: test build ignores own payment";
#endif
static uint8_t* MP[] = {m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10, m11, m12, m13, m14, m15, m16,
    m17, m18, m19, m20, m21, m22, m23, m24, m25, m26, m27, m28, m29, m30, m31, m32, m33, m34, m35};
#define ML(m) (uint32_t)(sizeof(m) - 1)
static uint32_t MLEN[] = {ML(m0), ML(m1), ML(m2), ML(m3), ML(m4), ML(m5), ML(m6), ML(m7), ML(m8),
    ML(m9), ML(m10), ML(m11), ML(m12), ML(m13), ML(m14), ML(m15), ML(m16), ML(m17), ML(m18), ML(m19),
    ML(m20), ML(m21), ML(m22), ML(m23), ML(m24), ML(m25), ML(m26), ML(m27), ML(m28), ML(m29), ML(m30),
    ML(m31), ML(m32), ML(m33), ML(m34), ML(m35)};
// Claim step messages: 18 + 5 x prefix + k
#define CK_NOTDUE 0
#define CK_COOL 1
#define CK_POOR 2
#define CK_CLAIMED 3
#define CK_STOP 4

// ARM kinds
#define AK_NONE 0
#define AK_ARM 1
#define AK_STOP 2

int64_t cbak(uint32_t reserved)
{
    _g(1, 1);
    return OK("AutoClaim: cbak");
}

int64_t hook(uint32_t reserved)
{
    _g(1, 1);

    uint8_t hook_acc[20];
    if (hook_account(SBUF(hook_acc)) != 20)
        NO("AutoClaim: could not read hook account");
    int64_t tt = otxn_type();
    int gm = (tt == ttGENESIS_MINT);
    uint64_t r_in = 0, t_in = 0;
#ifdef RWD_TEST_TRIGGER
    // Test build only: own txs first, then a TEST_SRC Payment acts as a mint
    int t_weak = 0;
    if (tt == ttPAYMENT)
    {
        uint8_t oa[20], ts[21], tw[2];
        if (otxn_field(SBUF(oa), sfAccount) != 20 || EQ20(oa, hook_acc))
            return accept((uint32_t)m36, ML(m36), __LINE__);
        if (hook_param(SBUF(ts), (uint32_t)"TEST_SRC", 8) != 20 || !EQ20(oa, ts))
            return accept((uint32_t)m0, ML(m0), __LINE__);
        uint8_t am[8];
        if (otxn_field(SBUF(am), sfAmount) != 8 || (am[0] & 0xC0) != 0x40)
            return accept((uint32_t)m0, ML(m0), __LINE__);
        am[0] &= 0x3F;
        if (hook_param(SBUF(tw), (uint32_t)"TEST_WEAK", 9) == 1 && tw[0] == 1)
        {
            if (sset64(K_TGM, hook_acc, be64(am)) != 8) NO("AutoClaim: could not save last run");
            return accept((uint32_t)m0, ML(m0), __LINE__);
        }
        gm = 2;
        r_in = be64(am);
        t_in = r_in;
    }
    else if (tt == ttCRON)
    {
        uint64_t tg = sget64(K_TGM, hook_acc);
        if (tg > 0)
        {
            gm = 2;
            r_in = tg;
            if (SDEL(K_TGM, hook_acc) < 0) NO("AutoClaim: could not save last run");
        }
    }
#endif
    if (!gm && tt != ttCRON)
        return accept((uint32_t)m0, ML(m0), __LINE__);

    int64_t lt = ledger_last_time();
    if (lt <= 0) NO("AutoClaim: could not read ledger time");
    uint64_t now_r = (uint64_t)lt;
    uint64_t now_u = now_r + UNIX_OFFSET;
    uint64_t seq = (uint64_t)ledger_seq();

    // Fees, balance, owners, scale (slots 4..9), base fee b
    READ_FEES(rb, ri);
    READ_DAO_ACCOUNT(hook_acc, bal, oc);
    READ_SCALE(sc);
    // v0.1: legacy BaseFee, else the XRPFees BaseFeeDrops amount
    uint64_t b = 10;
    uint8_t bf[8];
    if (slot_subfield(7, sfBaseFee, 10) == 10)
    { int64_t v = slot(0, 0, 10); if (v > 0) b = (uint64_t)v; }
    else if (slot_subfield(7, sfBaseFeeDrops, 10) == 10 && slot(SBUF(bf), 10) == 8 && (bf[0] & 0xC0) == 0x40)
    { bf[0] &= 0x3F; uint64_t v = be64(bf); if (v > 0) b = v; }
    uint64_t rt = 0;
    if (slot_subfield(4, sfRewardTime, 11) == 11)
    { int64_t v = slot(0, 0, 11); if (v > 0) rt = (uint64_t)v; }
    uint64_t burden = (uint64_t)otxn_burden();
    if (burden < 1) burden = 1;

    // CFG (defaults if absent or not 32 B)
    uint8_t cf[CFG_SIZE];
    uint64_t keep = KEEP_DEF, batch = BATCH_DEF, hold = 0, gap = GAP_DEF, buffer = BUFFER_DEF;
    uint64_t holdat = 0, minshare = MIN_DEF, holdmax = HOLDMAX_DEF, minage = MINAGE_DEF;
    if (PGET(cf, K_RCFG, RWD_NS, hook_acc) == CFG_SIZE)
    {
        keep = cf[0]; batch = cf[1]; hold = cf[2];
        gap = be32(cf + 4); buffer = be32(cf + 8); holdat = be32(cf + 12);
        minshare = be64(cf + 16); holdmax = be32(cf + 24); minage = be32(cf + 28);
    }
    if (batch < 10) batch = 10;
    if (batch > BATCH_BOUND) batch = BATCH_BOUND;
    int hold_eff = hold == 1 && holdat != 0 && now_r < holdat + holdmax;

    uint8_t lb[8];
    uint64_t len = PGET(lb, K_RLIST, RWD_NS, hook_acc) == 8 ? be32(lb) : 0;

    // RND (all zero = IDLE if absent or not 144 B)
    uint8_t r[RND_SIZE];
    int rnd_new = 0;
    if (PGET(r, K_RRND, RWD_NS, hook_acc) != RND_SIZE)
    {
        rnd_new = 1;
        volatile uint64_t* z = (volatile uint64_t*)r;
        z[0] = 0; z[1] = 0; z[2] = 0; z[3] = 0; z[4] = 0; z[5] = 0; z[6] = 0; z[7] = 0; z[8] = 0;
        z[9] = 0; z[10] = 0; z[11] = 0; z[12] = 0; z[13] = 0; z[14] = 0; z[15] = 0; z[16] = 0; z[17] = 0;
    }
    uint64_t st = r[0], waits = r[1], tries = r[2], clst = r[3];
    uint64_t rid = be32(r + 4), nn = be32(r + 8), cur = be32(r + 12), tt0 = be64(r + 16);
    uint64_t share = be64(r + 24), pool = be64(r + 32), left = be64(r + 40), infa = be64(r + 48);
    uint64_t seqa = be32(r + 56), carry = be64(r + 64), budget = be64(r + 72);
    uint64_t paid = be32(r + 80), skipn = be32(r + 84), skipd = be32(r + 88), aclast = be32(r + 92);
    uint64_t infb = be64(r + 96), seqb = be32(r + 104), active = be32(r + 108), clfee = be64(r + 112);
    uint64_t missed = be32(r + 120), ta = be64(r + 128), rtcl = be32(r + 136);

    uint64_t lk = sget64(K_DAO_LOCKED, hook_acc), pd = sget64(K_DAO_PENDING, hook_acc);
    uint64_t infe = pd == 0 ? 0 : sget64(K_DAO_INFLIGHT, hook_acc);
    // v0.1: URIToken cost in flight
    uint64_t bif = read_bif(hook_acc);
    uint64_t lk0 = lk;
    uint64_t lk_new = sexists(K_DAO_LOCKED, hook_acc) ? 0 : 1;
#define FREE5(nw) FREE_X(bal, lk, pd, bif, rb, oc, sc, ri, infe, (nw), t_in)
    // v0.1: release in-flight buckets past SEQ + 7 before free0
    if (!gm && infa > 0 && seq > seqa + SETTLE_LEDGERS && (st == ST_OPEN || st == ST_CLOSING))
    { lk = lk > infa ? lk - infa : 0; infa = 0; }
    if (!gm && infb > 0 && seq > seqb + SETTLE_LEDGERS && (st == ST_OPEN || st == ST_CLOSING))
    { lk = lk > infb ? lk - infb : 0; infb = 0; }
    // v0.1: a bucket still inside its window may already be paid out
    uint64_t inb = (!gm && (st == ST_OPEN || st == ST_CLOSING)) ? infa + infb : 0;
    uint64_t free0 = FREE5(rnd_new + lk_new);

    // Plan of this run
    int msg = 0, pre = 0, ak = AK_NONE, wr = 1, claimstep = 0;
    uint64_t a_start = 0, a_rep = 0, a_delay = ROUND_DELAY, g = 0, nres = 0, legs = 0;
    uint64_t m_start = rt + CLAIM_PERIOD + buffer;
    if (m_start < now_r + MIN_START) m_start = now_r + MIN_START;
    uint64_t q_start = gap < 120 ? 0 : now_r + gap;
    uint64_t leg_est = 0, f_est = 0;

    // ---- GenesisMint run ----
    uint64_t rr = r_in;
    int ok = gm == 2;
    uint8_t oa[20], am[8], dd[20];
    if (gm == 1 && (otxn_field(SBUF(oa), sfAccount) != 20 || !EQ20(oa, GENESIS)))
        return accept((uint32_t)m1, ML(m1), __LINE__);
    int gms = gm == 1 && otxn_slot(20) == 20 && slot_subfield(20, sfGenesisMints, 21) == 21;
    for (int i = 0; GUARD(GM_BOUND), gms && i < GM_BOUND; i++)
    {
        if (slot_subarray(21, i, 22) != 22) break;
        if (slot_subfield(22, sfDestination, 23) != 23 || slot(SBUF(dd), 23) != 20 || !EQ20(dd, hook_acc))
            continue;
        ok = slot_subfield(22, sfAmount, 24) == 24 && slot(SBUF(am), 24) == 8 && (am[0] & 0xC0) == 0x40;
        break;
    }
    if (ok && gm == 1) { am[0] &= 0x3F; rr = be64(am); }
    uint64_t rnet = (gm == 1 && rr > clfee) ? rr - clfee : (gm == 1 ? 0 : rr);
    uint64_t dd5 = (rnet / 100) * (100 - keep) + ((rnet % 100) * (100 - keep)) / 100;
    uint64_t kret = rr - dd5;
    int bad = gm && (!ok || rr == 0 || rr >= R_LIMIT || dd5 > free0);
    int good = gm && !bad;
    if (bad) { missed++; msg = 2; }
    if (gm) { clst = 0; clfee = 0; }
    uint64_t p5 = dd5 + carry;
    if (good)
    {
        budget += kret;
        msg = st != ST_IDLE ? 3 : hold_eff ? 4 : len == 0 ? 5 : p5 < minshare ? 6 : 0;
        uint64_t nb = (len + batch - 1) / batch;
        uint64_t lg = b * (batch + 1) + CBAK_EST;
        uint64_t cest = (2 * nb + 2) * (RUN_FEE_EST + lg * (2 + REP_SHORT)) + len * lg;
        if (msg == 0 && cest > budget) msg = 7;
        lk += dd5;
        // Ring-fence the DAO share (grow only, round fees are not deducted)
        // Kept in RND bytes 124 (high) and 140 (low), native order
        uint64_t fz = ((uint64_t)*(uint32_t*)(r + 124) << 32 | *(uint32_t*)(r + 140)) + rnet - dd5;
        *(uint32_t*)(r + 124) = (uint32_t)(fz >> 32); *(uint32_t*)(r + 140) = (uint32_t)fz;
    }
    if (good && msg != 0) carry += dd5;
    if (good && msg == 0)
    {
        st = ST_COUNTING; rid++; nn = len; cur = 0; active = 0; tt0 = now_u;
        ta = now_u > minage ? now_u - minage : 0;
        share = 0; pool = p5; left = p5; carry = 0; paid = 0; skipn = 0; skipd = 0; waits = 0;
        msg = 8;
        ak = AK_ARM; a_start = q_start; a_rep = REP_SHORT;
    }
    if (gm && msg != 8 && msg != 3 && st == ST_IDLE)
    { ak = AK_ARM; a_start = m_start; a_rep = REP_LONG; a_delay = RETRY_GAP; }
    if (gm && ak) nres = 1;

    // ---- Cron run ----
    int cron = !gm;
    if (cron && free0 < RUN_FEE_EST && inb > 0)
    {
        // v0.1: settle wait instead of a hard stop
        msg = 16; ak = AK_ARM; a_start = now_r + SETTLE_WAIT; a_rep = REP_SHORT; nres = 1; wr = 0; cron = 0;
    }
    if (cron && free0 < RUN_FEE_EST)
    {
        // Hard stop at the start of a Cron run
        ak = AK_STOP; wr = 0; msg = 17; nres = 1; cron = 0;
    }
    if (cron && (st == ST_COUNTING || st == ST_OPEN) && hold_eff)
    {
        // HOLD aborts the round to CARRY
        carry += left; left = 0;
        st = (st == ST_OPEN && infa + infb > 0) ? ST_CLOSING : ST_IDLE;
        msg = 12;
    }
    if (cron && st == ST_OPEN && cur >= nn) st = ST_CLOSING;
    uint64_t n = nn > cur ? nn - cur : 0;
    if (n > batch) n = batch;
    leg_est = b * (n + 1) + CBAK_EST;
    f_est = n * leg_est + leg_est * (2 + REP_SHORT);
    if (cron && msg == 0 && st == ST_OPEN && inb > 0 && FREE5(rnd_new) < f_est + RUN_FEE_EST * (1 + REP_SHORT))
    {
        // v0.1: settle wait instead of the money gate wait
        msg = 16; ak = AK_ARM; a_start = now_r + SETTLE_WAIT; a_rep = REP_SHORT; nres = 1;
    }
    if (cron && msg == 0 && st == ST_OPEN && FREE5(rnd_new) < f_est + RUN_FEE_EST * (1 + REP_SHORT))
    {
        // Batch money gate
        waits++;
        msg = 13;
        ak = AK_ARM; a_start = now_r + (WAIT_LONG << (waits - 1)); a_rep = REP_SHORT;
        nres = 1;
    }
    if (msg == 13 && waits > WAIT_MAX)
    {
        carry += left; left = 0;
        st = infa + infb > 0 ? ST_CLOSING : ST_IDLE;
        msg = 14;
    }
    if (cron && msg == 0 && (st == ST_COUNTING || st == ST_OPEN))
    { legs = n; nres = st == ST_OPEN ? n + 1 : 1; }
    if (cron && (msg == 12 || msg == 14))
    {
        ak = AK_ARM; nres = 1;
        a_start = st == ST_CLOSING ? now_r + SETTLE_WAIT : m_start;
        a_rep = st == ST_CLOSING ? REP_SHORT : REP_LONG;
        a_delay = st == ST_CLOSING ? ROUND_DELAY : RETRY_GAP;
    }
    if (cron && msg == 0 && st == ST_CLOSING && infa + infb > 0)
    {
        // Close step waits for the last legs
        msg = 16; ak = AK_ARM; a_start = now_r + SETTLE_WAIT; a_rep = REP_SHORT; nres = 1;
    }
    if (cron && msg == 0 && st == ST_CLOSING)
    {
        // Settle the round
        uint64_t x = active > paid + skipd ? active - paid - skipd : 0;
        uint64_t cx5 = x * share;
        if (cx5 > left) cx5 = left;
        carry += cx5;
        uint64_t dust = left - cx5;
        lk = lk > dust ? lk - dust : 0;
        left = 0;
        st = ST_IDLE;
        pre = 1;
    }
    if (cron && st == ST_IDLE && msg == 0)
        claimstep = 1;

    // ---- Claim step ----
    uint8_t tx[AC_TX_SIZE];
    uint32_t tlen = 0;
    int64_t clr_fee = 0;
    int claim = 0;
    uint8_t* b_ = 0;
    uint8_t* fp = 0;
    if (claimstep)
    {
        int moved = rt != 0 && rt != rtcl;
        if (clst == 1 && moved && now_r >= aclast + EMIT_COOLDOWN)
        { missed++; clst = 0; clfee = 0; pre = 2; }
        if (clst == 2 && rt != 0) clst = 0;
        int due = rt == 0 || now_r >= rt + CLAIM_PERIOD + buffer;
        if (!due)
        {
            tries = 0;
            msg = 18 + 5 * pre + CK_NOTDUE;
            ak = AK_ARM; a_start = m_start; a_rep = REP_LONG; a_delay = RETRY_GAP;
            nres = 1;
        }
        else if (now_r < aclast + EMIT_COOLDOWN)
            msg = 18 + 5 * pre + CK_COOL;
        else
        {
            tries = (aclast != 0 && !moved) ? tries + 1 : 1;
            nres = 2;
            claim = 1;
            ak = AK_ARM;
            a_start = now_r + (tries <= 8 ? RETRY_GAP : RETRY_LONG);
            a_rep = REP_LONG;
            a_delay = RETRY_GAP;
            msg = 18 + 5 * pre + CK_CLAIMED;
        }
    }

    // One reserve call per run, before any fee is priced
    if (nres > 0 && etxn_reserve(nres) != (int64_t)nres)
        NO("AutoClaim: could not reserve emits");
    uint32_t cls = (uint32_t)seq;

    if (claim)
    {
        ZERO_PAY(tx);
        b_ = tx;
        _01_02_ENCODE_TT(b_, ttCLAIM_REWARD);
        _02_02_ENCODE_FLAGS(b_, 0);
        _02_04_ENCODE_SEQUENCE(b_, 0);
        _02_26_ENCODE_FLS(b_, cls + 1);
        _02_27_ENCODE_LLS(b_, cls + DAO_LLS_OFFSET);
        fp = b_;
        _06_08_ENCODE_DROPS_FEE(b_, 0);
        _07_03_ENCODE_SIGNING_PUBKEY_NULL(b_);
        _08_01_ENCODE_ACCOUNT_SRC(b_, hook_acc);
        ENCODE_ACCOUNT(b_, GENESIS, 4U);
        int64_t ed = etxn_details((uint32_t)b_, AC_TX_SIZE - (uint32_t)(b_ - tx));
        if (ed <= 0) NO("AutoClaim: could not build emit details");
        b_ += ed;
        tlen = (uint32_t)(b_ - tx);
        clr_fee = etxn_fee_base((uint32_t)tx, tlen);
        if (clr_fee <= 0) NO("AutoClaim: could not price emit fee");
        _06_08_ENCODE_DROPS_FEE(fp, clr_fee);
        // Claim money gate: the mint run plus one more firing
        uint64_t csc = (b * burden * 2 + CBAK_EST) * (2 + REP_LONG);
        uint64_t fr = FREE5(rnd_new);
        uint64_t aft = fr > (uint64_t)clr_fee + csc ? fr - (uint64_t)clr_fee - csc : 0;
        if (aft < 2 * RUN_FEE_EST)
        {
            claim = 0;
            msg = 18 + 5 * pre + CK_POOR;
        }
        else
        {
            aclast = now_r;
            rtcl = rt;
            clst = rt == 0 ? 2 : 1;
            clfee = (uint64_t)clr_fee;
            g = 1;
        }
    }

    // Leg template, priced once
    uint8_t lt_[AC_TX_SIZE];
    uint8_t* dst = 0;
    uint8_t* edp = 0;
    uint32_t llen = 0, edl = 0;
    int64_t leg_fee = 0;
    if (legs && st == ST_OPEN)
    {
        ZERO_PAY(lt_);
        b_ = lt_;
        _01_02_ENCODE_TT(b_, ttPAYMENT);
        _02_02_ENCODE_FLAGS(b_, tfCANONICAL);
        _02_04_ENCODE_SEQUENCE(b_, 0);
        _02_26_ENCODE_FLS(b_, cls + 1);
        _02_27_ENCODE_LLS(b_, cls + DAO_LLS_OFFSET);
        _06_01_ENCODE_DROPS_AMOUNT(b_, share);
        fp = b_;
        _06_08_ENCODE_DROPS_FEE(b_, 0);
        _07_03_ENCODE_SIGNING_PUBKEY_NULL(b_);
        _08_01_ENCODE_ACCOUNT_SRC(b_, hook_acc);
        dst = b_ + 2;
        uint8_t one[20] = {0};
        one[19] = 1;
        _08_03_ENCODE_ACCOUNT_DST(b_, one);
        edp = b_;
        int64_t ed = etxn_details((uint32_t)b_, AC_TX_SIZE - (uint32_t)(b_ - lt_));
        if (ed <= 0) NO("AutoClaim: could not build emit details");
        edl = (uint32_t)ed;
        b_ += ed;
        llen = (uint32_t)(b_ - lt_);
        leg_fee = etxn_fee_base((uint32_t)lt_, llen);
        if (leg_fee <= 0) NO("AutoClaim: could not price emit fee");
        _06_08_ENCODE_DROPS_FEE(fp, leg_fee);
    }

    // ---- Pre-write of a batch ----
    int pay = st == ST_OPEN && legs > 0;
    uint64_t cur_old = cur, a_amt = legs * share;
    if (a_amt > left) a_amt = left;
    if (!pay) a_amt = 0;
    if (legs) { ak = AK_ARM; a_start = q_start; a_rep = REP_SHORT; a_delay = ROUND_DELAY; }
    if (pay)
    {
        cur += legs;
        left -= a_amt;
        if (infb != 0 && infa == 0) { infa = infb; seqa = seqb; infb = 0; }
        infb += a_amt;
        seqb = seq;
        waits = 0;
        msg = 15;
    }
    if (pay && cur >= nn) { st = ST_CLOSING; a_start = now_r + SETTLE_WAIT; }

    // ---- One RND encode block, written before any emit ----
    if (wr)
    {
        r[0] = (uint8_t)st; r[1] = (uint8_t)waits; r[2] = (uint8_t)tries; r[3] = (uint8_t)clst;
        put32(r + 4, (uint32_t)rid); put32(r + 8, (uint32_t)nn); put32(r + 12, (uint32_t)cur);
        put64(r + 16, tt0); put64(r + 24, share); put64(r + 32, pool); put64(r + 40, left);
        put64(r + 48, infa); put32(r + 56, (uint32_t)seqa); put32(r + 60, (uint32_t)now_r);
        put64(r + 64, carry); put64(r + 72, budget); put32(r + 80, (uint32_t)paid);
        put32(r + 84, (uint32_t)skipn); put32(r + 88, (uint32_t)skipd); put32(r + 92, (uint32_t)aclast);
        put64(r + 96, infb); put32(r + 104, (uint32_t)seqb); put32(r + 108, (uint32_t)active);
        put64(r + 112, clfee); put32(r + 120, (uint32_t)missed);
        put64(r + 128, ta); put32(r + 136, (uint32_t)rtcl);
    }
    if (wr && PSET(r, RND_SIZE, K_RRND, RWD_NS, hook_acc) != RND_SIZE)
        NO("AutoClaim: could not save last run");
    if (wr && lk != lk0 && sset64(K_DAO_LOCKED, hook_acc, lk) != 8)
        return accept((uint32_t)m35, ML(m35), __LINE__);

    // ---- One count and pay loop ----
    uint64_t cnt = 0, c_ = 0, d_ = 0, p_ = 0;
    // margin: the two per-leg limits (active and amount left) as one limit on legs sent so far
    uint64_t used0 = paid + skipd, lim = active > used0 ? active - used0 : 0;
    uint64_t lim2 = share ? a_amt / share : ~0ULL;
    if (lim2 < lim) lim = lim2;
    uint8_t eh[32];
    IKEY(ik, 0);
    // sb = 'SUB:' + I record (28 B), so sb is the SUB key once SINCE is cleared
    uint8_t sb[36] = {'S', 'U', 'B', ':'};
    for (uint64_t i = 0; GUARD(BATCH_BOUND), i < legs; i++)
    {
        uint64_t pos = cur_old + i;
        *(uint32_t*)(ik + 1) = __builtin_bswap32((uint32_t)pos);
        int ia = state_foreign((uint32_t)(sb + 4), 28, (uint32_t)ik, 32, (uint32_t)RWD_NS, 32, (uint32_t)hook_acc, 20) == 28;
        ia = ia && be64(sb + 24) <= ta;
        *(uint64_t*)(sb + 24) = 0;
        uint64_t ex = ia ? sget64(sb, hook_acc) : 0;
        ia = ia && ex > tt0;
        cnt += ia;
        int skip = !pay || !ia || p_ + d_ >= lim;
        c_ += pay && skip;
        if (skip) continue;
        COPY20(dst, sb + 4);
        int sent = ex > now_u && etxn_details((uint32_t)edp, edl) == (int64_t)edl;
        sent = sent && emit(SBUF(eh), (uint32_t)lt_, llen) == 32;
        p_ += sent;
        d_ += !sent;
    }

    // ---- Results of the loop, then the second RND write ----
    int cend = legs && !pay && cur + legs >= nn;
    if (legs && !pay) { cur += legs; active += cnt; msg = 9; }
    int none = cend && (active == 0 || left / active < minshare);
    uint64_t sub = ((nn + batch - 1) / batch + 1) * (RUN_FEE_EST + (b + CBAK_EST) * (2 + REP_SHORT));
    if (none)
    {
        msg = active == 0 ? 10 : 6;
        carry += left; left = 0; st = ST_IDLE;
        budget = budget > sub ? budget - sub : 0;
        a_start = m_start; a_rep = REP_LONG; a_delay = RETRY_GAP;
    }
    if (cend && !none) { st = ST_OPEN; share = left / active; cur = 0; budget = 0; msg = 11; }
    uint64_t back = a_amt - p_ * share;
    infb = infb > back ? infb - back : 0;
    left += a_amt - (p_ + d_) * share;
    paid += p_; skipn += c_; skipd += d_;
    uint64_t rel = d_ * share;
    lk = lk > rel ? lk - rel : 0;
    if (legs)
    {
        r[0] = (uint8_t)st; put32(r + 12, (uint32_t)cur); put32(r + 108, (uint32_t)active);
        put64(r + 24, share); put64(r + 40, left); put64(r + 64, carry); put64(r + 72, budget);
        put64(r + 96, infb); put32(r + 80, (uint32_t)paid); put32(r + 84, (uint32_t)skipn);
        put32(r + 88, (uint32_t)skipd);
    }
    if (legs && PSET(r, RND_SIZE, K_RRND, RWD_NS, hook_acc) != RND_SIZE)
        return accept((uint32_t)m35, ML(m35), __LINE__);
    if (legs && lk != lk0 && sset64(K_DAO_LOCKED, hook_acc, lk) != 8)
        return accept((uint32_t)m35, ML(m35), __LINE__);

    // ---- Money gate and ARM, one CronSet builder ----
    uint8_t cx[AC_TX_SIZE];
    uint32_t clen = 0;
    int cok = 1;
    if (ak)
    {
        uint64_t nd = FREE_NEED(lk, pd, bif, rb, oc, sc, ri, infe, 0), hv = bal + (uint64_t)t_in;
        uint64_t fr = hv > nd ? hv - nd : 0;
        // v0.1: a settle wait may count a bucket that is past its first ledger as paid
        if (msg == 16 && inb > 0 && fr < RUN_FEE_EST * (2 + a_rep) &&
            (infa == 0 || seq > seqa + 1) && (infb == 0 || seq > seqb + 1))
            fr = hv + inb > nd ? hv + inb - nd : 0;
        uint64_t other = (pay ? legs * (uint64_t)leg_fee : 0) + (claim ? (uint64_t)clr_fee : 0);
        uint64_t cse = (b * burden * nres + CBAK_EST) * (2 + a_rep);
        uint64_t aft = fr > other + cse ? fr - other - cse : 0;
        uint64_t cap = aft / RUN_FEE_EST;
        if (ak == AK_ARM && cap < 1 + a_rep + g) a_rep = cap >= 2 + g ? cap - 1 - g : 0;
        if (ak == AK_ARM && cap <= g)
        {
            ak = AK_STOP;
            claim = 0;
            msg = claimstep ? 18 + 5 * pre + CK_STOP : 17;
        }
        ZERO_PAY(cx);
        b_ = cx;
        _01_02_ENCODE_TT(b_, ttCRON_SET);
        _02_02_ENCODE_FLAGS(b_, ak == AK_STOP ? 1 : 0);
        _02_04_ENCODE_SEQUENCE(b_, 0);
        _02_26_ENCODE_FLS(b_, cls + 1);
        _02_27_ENCODE_LLS(b_, cls + DAO_LLS_OFFSET);
        if (ak == AK_ARM)
            ENCODE_UINT32_UNCOMMON(b_, (uint32_t)a_start, FC_START_TIME);
        if (ak == AK_ARM && a_rep > 0)
        {
            ENCODE_UINT32_UNCOMMON(b_, (uint32_t)a_rep, FC_REPEAT_COUNT);
            ENCODE_UINT32_UNCOMMON(b_, (uint32_t)a_delay, FC_DELAY_SECONDS);
        }
        fp = b_;
        _06_08_ENCODE_DROPS_FEE(b_, 0);
        _07_03_ENCODE_SIGNING_PUBKEY_NULL(b_);
        _08_01_ENCODE_ACCOUNT_SRC(b_, hook_acc);
        int64_t ed = etxn_details((uint32_t)b_, AC_TX_SIZE - (uint32_t)(b_ - cx));
        b_ += ed > 0 ? ed : 0;
        clen = (uint32_t)(b_ - cx);
        int64_t cfee = etxn_fee_base((uint32_t)cx, clen);
        cok = ed > 0 && cfee > 0;
        _06_08_ENCODE_DROPS_FEE(fp, cfee);
    }

    // ---- Emits: claim, then the CronSet ----
    uint8_t eh2[32];
    if (claim && emit(SBUF(eh2), (uint32_t)tx, tlen) != 32)
        return accept((uint32_t)m33, ML(m33), __LINE__);
    if (ak && (!cok || emit(SBUF(eh2), (uint32_t)cx, clen) != 32))
        return accept((uint32_t)m34, ML(m34), __LINE__);

    // ---- One accept tail ----
    return accept((uint32_t)MP[msg], MLEN[msg], __LINE__);
}
