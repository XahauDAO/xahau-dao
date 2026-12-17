//**************************************************************
// Xahau DAO v0.1 - Slot 1: Subscription (subscriptions, URITokens, settings)
// Author: @Handy_4ndy
//
// Sells timed DAO subscriptions. SUB_PRICE buys SUB_DUR, 10 x SUB_PRICE
// buys one year. Paying again while active renews early. Expiry never
// goes past now + 2 years, a sale or ISSUE that would is refused.
// v0.1: with a base URI set, a paid sale also sends a URIToken by
// Remit (URI base/m/N or base/y/N), or the sale is refused. NOURI skips it.
// Its cost sits in SUB_BIF until the cbak clears it or it expires.
// A failed URIToken Remit leaves a SUBDUE record the buyer can claim.
//
//
// SET_SUB and SET_CFG check every param, then reserve, then write.
// v0.1: ADMIN missing or equal to the hook account disables every
// admin action. PAUSE / UNPAUSE set and clear DAO_PAUSED.
//
// HookOn: Payment + Invoke
// Install param: ADMIN (20B, required for admin actions)
// Payment (no params): buy or renew, SUB_PRICE or 10 x SUB_PRICE
// Payment with TOPUP (any value): anyone adds XAH to the DAO reserve
// Payment with NOURI (1B, value 1): subscribe without a URIToken
// Invoke ACT:
//   CHECK   ACC 20B                       anyone
//   SET_SUB PRICE 8B, DUR 8B 1h..1y, URI  admin, at least one
//   ISSUE   ACC 20B, YEAR 1B optional    admin, SUB_DUR or 1 year
//   REVOKE  ACC 20B                       admin
//   SET_CFG THRESH 1B 10..100,            admin, at least one
//           CLAIM_WIN 8B s 1s..1y,
//           MIN_STAKE 8B drops (>= 0.1 XAH),
//           MIN_DUR 8B s 10s..1y, MIN_CLW 8B s 10s..1y,
//           MAX_SLOTS 1B 1..64, MAX_PER_CREATOR 1B 1..64,
//           GRACE 8B s 1d..1y
//           RWD_KEEP 1B, RWD_BATCH 1B, RWD_HOLD 1B, RWD_GAP 8B,
//           RWD_BUFFER 8B, RWD_MIN 8B, RWD_HOLDMAX 8B, RWD_MINAGE 8B
//   PAUSE, UNPAUSE                        admin, no params
//   UNLIST  ACC 20B   anyone, removes one expired subscriber
//   KICK    no params anyone, restarts a dead rewards schedule
//   URICLAIM no params  buyer, sends a URIToken that is due
// v0.1: every subscriber is kept in the RWD list (I, A, LIST) that
// slot 6 pays from. REVOKE writes 1 instead of deleting.
//**************************************************************

#include "dao_common.h"

#define ttCRON_SET 93
#define ttREMIT 95
#define sfCron ((5U << 16U) + 95U)
#define sfStartTime ((2U << 16U) + 93U)
#define FC_START_TIME 93U
#define FC_REPEAT_COUNT 94U
#define FC_DELAY_SECONDS 95U

// v0.1: tier counters and the URIToken base URI
KEY(K_SUB_URI, "SUB_URI")
KEY(K_SUB_M_CNT, "SUB_M_CNT")
KEY(K_SUB_Y_CNT, "SUB_Y_CNT")
// URIToken due record: "SUBDUE:" + account, 14B tier, serial, ledger, tries
#define DUEKEY(k, a) uint8_t k[32] = {'S', 'U', 'B', 'D', 'U', 'E', ':'}; COPY20((k) + 7, (a));
#define TEC_DUPLICATE 149
#define M_PREP "Could not prepare the subscription URIToken. Payment refused"

// 1 if the account can take a Remit, 0 if a flag blocks it, -1 unreadable
static inline __attribute__((always_inline)) int uri_ok(uint8_t* who)
{
    uint8_t kb[34];
    if (util_keylet(SBUF(kb), KEYLET_ACCOUNT, (uint32_t)who, 20, 0, 0, 0, 0) != 34 ||
        slot_set(SBUF(kb), 10) != 10 || slot_subfield(10, sfFlags, 11) != 11)
        return -1;
    int64_t fl = slot(0, 0, 11);
    if (fl < 0) return -1;
    return ((uint64_t)fl & URI_SKIP_MASK) ? 0 : 1;
}

// Build the URIToken Remit in bx (URI base/tier/cnt). dtag 0 means no tag.
// Returns the fee, or -1.
static inline __attribute__((always_inline)) int64_t build_uri(uint8_t* bx, uint32_t* blen, uint8_t* hook_acc, uint8_t* who,
    uint8_t* ub, int64_t ul, uint8_t tier, uint64_t cnt, uint32_t dtag, uint32_t bseq)
{
    if (etxn_reserve(1) != 1) return -1;
    for (int i = 0; GUARD(15), i < 15; ++i)
    {
        volatile uint64_t* z = (volatile uint64_t*)(bx + 40 * i);
        z[0] = 0; z[1] = 0; z[2] = 0; z[3] = 0; z[4] = 0;
    }
    uint8_t* b_ = bx;
    _01_02_ENCODE_TT(b_, ttREMIT);
    _02_02_ENCODE_FLAGS(b_, tfCANONICAL);
    _02_04_ENCODE_SEQUENCE(b_, 0);
    if (dtag) _02_14_ENCODE_TAG_DST(b_, dtag);
    _02_26_ENCODE_FLS(b_, bseq + 1);
    _02_27_ENCODE_LLS(b_, bseq + DAO_LLS_OFFSET);
    uint8_t* fp = b_;
    _06_08_ENCODE_DROPS_FEE(b_, 0);
    _07_03_ENCODE_SIGNING_PUBKEY_NULL(b_);
    _08_01_ENCODE_ACCOUNT_SRC(b_, hook_acc);
    _08_03_ENCODE_ACCOUNT_DST(b_, who);
    // EmitDetails (14, 13) sorts before MintURIToken (14, 92)
    int64_t ed = etxn_details((uint32_t)b_, URI_TX_SIZE - 270 - (uint32_t)(b_ - bx));
    if (ed <= 0) return -1;
    b_ += ed;
    uint8_t dg[20];
    uint32_t nd = 0;
    uint64_t v = cnt;
    do { dg[nd++] = (uint8_t)('0' + v % 10); v /= 10; } while (GUARD(20), v > 0 && nd < 20);
    uint32_t tl = (uint32_t)ul + 3 + nd;
    *b_++ = 0xE0U; *b_++ = 0x5CU; *b_++ = 0x75U;
    if (tl <= 192) *b_++ = (uint8_t)tl;
    else { *b_++ = (uint8_t)(193 + ((tl - 193) >> 8)); *b_++ = (uint8_t)((tl - 193) & 0xFFU); }
    // Word copy, the bytes past the base are overwritten next
    for (int i = 0; GUARD(30), i < 30 && 8 * i < ul; ++i)
        *(uint64_t*)(b_ + 8 * i) = *(uint64_t*)(ub + 8 * i);
    b_ += ul;
    *b_++ = '/'; *b_++ = tier; *b_++ = '/';
    for (int i = 0; GUARD(20), i < (int)nd; ++i)
        *b_++ = dg[nd - 1 - i];
    *b_++ = 0xE1U;
    *blen = (uint32_t)(b_ - bx);
    int64_t cfee = etxn_fee_base((uint32_t)bx, *blen);
    if (cfee <= 0) return -1;
    _06_08_ENCODE_DROPS_FEE(fp, cfee);
    return cfee;
}

// Add cost c to the SUB_BIF bucket of ledger L (u = rb + ri). 1 = saved.
static inline __attribute__((always_inline)) int bif_add(uint8_t* hook_acc, uint32_t L, uint64_t u, uint64_t c)
{
    uint8_t rb[URI_BIF_SIZE];
    if (SGET(rb, K_SUB_BIF, hook_acc) != URI_BIF_SIZE)
        for (int i = 0; GUARD(20), i < 20; ++i)
            *(uint64_t*)(rb + 8 * i) = 0;
    uint8_t* q = rb + URI_BKT * (L % URI_RING);
    if (be32(q) != L) { put32(q, L); put64(q + 4, u); put64(q + 12, 0); }
    put64(q + 12, be64(q + 12) + c);
    return SSET(rb, URI_BIF_SIZE, K_SUB_BIF, hook_acc) == URI_BIF_SIZE;
}

// cbak: acts only on this hook's URIToken Remits (the KICK CronSet is
// ignored). Clears the cost from SUB_BIF. On a failure other than a
// duplicate it writes a SUBDUE record, if FREE covers it. Never emits.
int64_t cbak(uint32_t reserved)
{
    _g(1, 1);
    if (otxn_type() != ttREMIT) return accept(0, 0, 0);
    uint8_t hook_acc[20], src[20];
    if (hook_account(SBUF(hook_acc)) != 20 || otxn_field(SBUF(src), sfAccount) != 20 || !EQ20(src, hook_acc))
        return accept(0, 0, 0);
    if (otxn_slot(1) != 1 || slot_subfield(1, sfMintURIToken, 2) != 2)
        return accept(0, 0, 0);
    // reserved 1 = dropped, never applied. Else read the result from meta
    int failed = reserved != 0;
    int64_t res = 0;
    if (!failed && meta_slot(10) == 10 && slot_subfield(10, sfTransactionResult, 11) == 11)
    {
        res = slot(0, 0, 11);
        if (res != 0) failed = 1;
    }
#ifdef RWD_TEST_URI_NOCLEAR
    // Test build only: the cbak never clears SUB_BIF (lost cbak test)
#else
    uint8_t lb[4], fb[8];
    if (otxn_field(SBUF(lb), sfLastLedgerSequence) == 4 && otxn_field(SBUF(fb), sfFee) == 8 && (fb[0] & 0xC0) == 0x40)
    {
        fb[0] &= 0x3F;
        uint32_t L = be32(lb) - DAO_LLS_OFFSET;
        uint8_t rb[URI_BIF_SIZE];
        if (SGET(rb, K_SUB_BIF, hook_acc) == URI_BIF_SIZE)
        {
            uint8_t* q = rb + URI_BKT * (L % URI_RING);
            if (be32(q) == L)
            {
                uint64_t d = be64(q + 4) + be64(fb), s = be64(q + 12);
                put64(q + 12, s > d ? s - d : 0);
                SSET(rb, URI_BIF_SIZE, K_SUB_BIF, hook_acc);
            }
        }
    }
#endif
#line 175
    if (!failed || res == TEC_DUPLICATE) return accept(0, 0, 0);
    uint8_t dst[20];
    if (otxn_field(SBUF(dst), sfDestination) != 20) return accept(0, 0, 0);
    DUEKEY(kd, dst);
    if (sexists(kd, hook_acc)) return accept(0, 0, 0);
    // URI ends with "/" tier "/" serial
    uint8_t u[264];
    if (slot_subfield(2, sfURI, 3) != 3) return accept(0, 0, 0);
    int64_t n = slot(SBUF(u), 3);
    if (n < 5 || n > 264) return accept(0, 0, 0);
    int64_t i = n - 1;
    uint64_t sv = 0, m = 1;
    int nd = 0;
    while (GUARD(21), i > 2 && nd < 20 && u[i] >= '0' && u[i] <= '9')
    {
        sv += (uint64_t)(u[i] - '0') * m;
        m *= 10;
        --i;
        ++nd;
    }
    if (nd == 0 || u[i] != '/' || u[i - 2] != '/' || (u[i - 1] != 'm' && u[i - 1] != 'y'))
        return accept(0, 0, 0);
    uint8_t tb[4];
    uint64_t tr = otxn_field(SBUF(tb), sfDestinationTag) == 4 ? be32(tb) : 0;
    if (tr > 255) tr = 255;
    // Light check: balance must cover the reserve for one more
    // entry plus a margin. Only ever skips the record.
    READ_FEES(rb_, ri_);
    uint8_t ka[34], bb[8];
    if (util_keylet(SBUF(ka), KEYLET_ACCOUNT, (uint32_t)hook_acc, 20, 0, 0, 0, 0) != 34 ||
        slot_set(SBUF(ka), 4) != 4 || slot_subfield(4, sfBalance, 5) != 5 ||
        slot(SBUF(bb), 5) != 8 || (bb[0] & 0xC0) != 0x40 || slot_subfield(4, sfOwnerCount, 6) != 6)
        return accept(0, 0, 0);
    bb[0] &= 0x3F;
    int64_t oc = slot(0, 0, 6);
    READ_SCALE(sc_);
    if (oc < 0 || be64(bb) < rb_ + ((uint64_t)oc + sc_) * ri_ + URI_DUE_MARGIN) return accept(0, 0, 0);
    uint8_t dr[URI_DUE_SIZE];
    dr[0] = u[i - 1];
    put64(dr + 1, sv);
    put32(dr + 9, (uint32_t)ledger_seq());
    dr[13] = (uint8_t)tr;
    SSET(dr, URI_DUE_SIZE, kd, hook_acc);
    return accept(0, 0, 0);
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

    READ_ADMIN(admin, has_admin, hook_acc);
    // Live reserve, balance and HookStateScale for REQUIRE_RESERVE
    RESERVE_CTX(hook_acc);

    uint64_t now_r = (uint64_t)ledger_last_time();
    uint64_t now = now_r + UNIX_OFFSET;
    uint64_t cap = now + SUB_CAP;
    uint64_t price = sget64(K_SUB_PRICE, hook_acc);
    uint64_t dur = sget64(K_SUB_DUR, hook_acc);

    int64_t tt = otxn_type();

    // Round state and list header (absent or not 144 B = IDLE)
    uint8_t rnd[RND_SIZE];
    int rbusy = PGET(rnd, K_RRND, RWD_NS, hook_acc) == RND_SIZE && rnd[0] != ST_IDLE;
    uint64_t rnd_t = rbusy ? be64(rnd + 16) : 0;
    uint8_t lst[8] = {0};
    int has_list = PGET(lst, K_RLIST, RWD_NS, hook_acc) == 8;
    uint64_t len = be32(lst);

    uint8_t who[20];
    int issue = 0;
    int annual = 0;
    uint64_t drops = 0;
    if (tt == ttINVOKE)
    {
        READ_ACT(act);

        uint8_t acc[20];
        int has_acc = OPARAM(acc, "ACC") == 20;

        // Anyone can check a subscription
        if (act == ACT_CHECK)
        {
            if (!has_acc) NO("ACC param is missing or is not 20 bytes");
            SUBKEY(kc, acc);
            if (sget64(kc, hook_acc) > now)
                OK("Subscription active");
            OK("Subscription inactive");
        }

        // Anyone can remove one expired subscriber
        if (act == ACT_UNLIST)
        {
            if (!has_acc) NO("ACC param is missing or is not 20 bytes");
            if (rbusy) NO("A rewards round is in progress. Try again when it ends");
            SUBKEY(ks, acc);
            uint64_t ue = sget64(ks, hook_acc);
            if (ue == 0) NO("Account is not on the subscriber list");
            if (ue > now) NO("Subscription still active");
            if (now <= ue + RENEW_GRACE) NO("Subscription is in its renewal grace period");
            AIKEY(ka, acc);
            uint8_t pb[4], ir[28], il[28];
            uint64_t p = PGET(pb, ka, RWD_NS, hook_acc) == 4 ? be32(pb) : len;
            IKEY(kp, p);
            if (p >= len || PGET(ir, kp, RWD_NS, hook_acc) != 28 || !EQ20(ir, acc))
                NO("Subscriber list is out of step. Contact the DAO admin");
            uint64_t last = len - 1;
            IKEY(kz, last);
            if (p != last && PGET(il, kz, RWD_NS, hook_acc) != 28)
                NO("Subscriber list is out of step. Contact the DAO admin");
            AIKEY(kb, il);
            if (p != last && (PSET(il, 28, kp, RWD_NS, hook_acc) != 28 || PSET(pb, 4, kb, RWD_NS, hook_acc) != 4))
                NO("Could not save subscriber list");
            put32(lst, (uint32_t)last);
            if (PDEL(kz, RWD_NS, hook_acc) < 0 || PDEL(ka, RWD_NS, hook_acc) < 0 || SDEL(ks, hook_acc) < 0 ||
                PSET(lst, 8, K_RLIST, RWD_NS, hook_acc) != 8)
                NO("Could not save subscriber list");
            OK("Subscriber removed from the list");
        }

        // Anyone can restart a dead rewards schedule
        if (act == ACT_KICK)
        {
            uint8_t ck[34] = {0x00U, 0x41U};
            uint64_t ce = (uint64_t)-1;
            uint64_t gp = GAP_DEF;
            uint8_t cf[CFG_SIZE];
            if (PGET(cf, K_RCFG, RWD_NS, hook_acc) == CFG_SIZE) gp = be32(cf + 4);
            int live = slot_subfield(4, sfCron, 12) == 12 && slot((uint32_t)(ck + 2), 32, 12) == 32 &&
                slot_set(SBUF(ck), 13) == 13 && slot_subfield(13, sfStartTime, 14) == 14;
            int64_t sv = live ? slot(0, 0, 14) : -1;
            if (sv >= 0) ce = (uint64_t)sv + gp + KICK_DEAD_SLACK;
            if (sv >= 0 && ce >= now_r) NO("Rewards schedule is running. Nothing to restart");
            if (now_r < be32(lst + 4) + KICK_RATE)
                NO("Rewards schedule was restarted recently. Try again later");
            if (etxn_reserve(1) != 1) NO("Could not restart the rewards schedule");
            uint8_t cx[272];
            ZERO_PAY(cx);
            uint8_t* b_ = cx;
            uint32_t cls = (uint32_t)ledger_seq();
            _01_02_ENCODE_TT(b_, ttCRON_SET);
            _02_02_ENCODE_FLAGS(b_, 0);
            _02_04_ENCODE_SEQUENCE(b_, 0);
            _02_26_ENCODE_FLS(b_, cls + 1);
            _02_27_ENCODE_LLS(b_, cls + DAO_LLS_OFFSET);
            ENCODE_UINT32_UNCOMMON(b_, 0, FC_START_TIME);
            ENCODE_UINT32_UNCOMMON(b_, REP_SHORT, FC_REPEAT_COUNT);
            ENCODE_UINT32_UNCOMMON(b_, ROUND_DELAY, FC_DELAY_SECONDS);
            uint8_t* fp = b_;
            _06_08_ENCODE_DROPS_FEE(b_, 0);
            _07_03_ENCODE_SIGNING_PUBKEY_NULL(b_);
            _08_01_ENCODE_ACCOUNT_SRC(b_, hook_acc);
            int64_t ed = etxn_details((uint32_t)b_, 272 - (uint32_t)(b_ - cx));
            if (ed <= 0) NO("Could not restart the rewards schedule");
            b_ += ed;
            uint32_t cl = (uint32_t)(b_ - cx);
            int64_t cfee = etxn_fee_base((uint32_t)cx, cl);
            if (cfee <= 0) NO("Could not restart the rewards schedule");
            _06_08_ENCODE_DROPS_FEE(fp, cfee);
            // Solvency, measured with the shared FREE macro
            uint64_t fk = FREE(has_list ? 0 : 1, 0);
            if (rbusy && fk < (uint64_t)cfee + FEE_FLOOR)
                NO("DAO balance too low to restart the open rewards round. Send a TOPUP payment");
            if (fk < (uint64_t)cfee + 3 * RUN_FEE_EST)
                NO("DAO balance too low to restart the rewards schedule");
            put32(lst + 4, (uint32_t)now_r);
            if (PSET(lst, 8, K_RLIST, RWD_NS, hook_acc) != 8)
                NO("Could not restart the rewards schedule");
            uint8_t eh[32];
            if (emit(SBUF(eh), (uint32_t)cx, cl) != 32)
                NO("Could not restart the rewards schedule");
            OK("Rewards schedule restarted");
        }

        // v0.1: the buyer claims a URIToken that is due (4.13)
        if (act == ACT_URICLAIM)
        {
            DUEKEY(kd, sender);
            uint8_t dr[URI_DUE_SIZE];
            if (SGET(dr, kd, hook_acc) != URI_DUE_SIZE)
                NO("No URIToken is due for this account");
            uint64_t tr = dr[13];
            uint64_t sh = tr < URI_DUE_SHIFT_MAX ? tr : URI_DUE_SHIFT_MAX;
            uint32_t cl = (uint32_t)ledger_seq();
            if ((uint64_t)cl < (uint64_t)be32(dr + 9) + (URI_DUE_WAIT << sh))
                NO("Wait a little before claiming again");
            if (dr[0] != 'm' && dr[0] != 'y')
                NO("Due URIToken record is malformed. Contact the DAO admin");
            uint8_t ub[240];
            int64_t ul = SGET(ub, K_SUB_URI, hook_acc);
            if (ul < 1 || ul > SUB_URI_MAX)
                NO("No URIToken base is set. Contact the DAO admin");
            int ok = uri_ok(sender);
            if (ok < 0) NO("Could not prepare the URIToken. Claim refused");
            if (ok == 0) NO("This account is not eligible for a URIToken. Clear the flag and claim again");
            uint8_t bx[URI_TX_SIZE];
            uint32_t bl = 0;
            int64_t cfee = build_uri(bx, &bl, hook_acc, sender, ub, ul, dr[0], be64(dr + 1),
                (uint32_t)(tr < 255 ? tr + 1 : 255), cl);
            if (cfee <= 0) NO("Could not prepare the URIToken. Claim refused");
            if ((uint64_t)cfee > URI_FEE_MAX) NO("URIToken fee for this account is above the limit. Claim refused");
            uint64_t uc = rb_ + ri_ + (uint64_t)cfee;
            if (FREE(sexists(K_SUB_BIF, hook_acc) ? 0 : 1, 0) < FEE_FLOOR + uc)
                NO("DAO balance too low to send the URIToken. Try again later");
            // Clear first, so a second claim finds no record
            uint8_t eh[32];
            if (SDEL(kd, hook_acc) < 0) NO("Could not clear the due URIToken record");
            if (!bif_add(hook_acc, cl, rb_ + ri_, uc)) NO("Could not save URIToken in flight. Claim refused");
            if (emit(SBUF(eh), (uint32_t)bx, bl) != 32) NO("Could not send the URIToken. Claim refused");
            OK("URIToken claimed. It will arrive in a few ledgers");
        }

        if (act != ACT_SET_SUB && act != ACT_ISSUE && act != ACT_REVOKE && act != ACT_SET_CFG &&
            act != ACT_PAUSE && act != ACT_UNPAUSE)
            NO("Unknown DAO action");

        REQUIRE_ADMIN(has_admin, admin, sender);

        int64_t r1, r2, r3, r4, r5, r6, r7, r8;

        // v0.1: pause and resume new proposals (slot 2 reads the flag)
        if (act == ACT_PAUSE || act == ACT_UNPAUSE)
        {
            int paused = sexists(K_DAO_PAUSED, hook_acc);
            if (act == ACT_UNPAUSE)
            {
                if (!paused) NO("DAO is not paused");
                if (SDEL(K_DAO_PAUSED, hook_acc) < 0) NO("Could not save pause flag");
                OK("DAO resumed");
            }
            if (paused) NO("DAO is already paused");
            REQUIRE_RESERVE(hook_acc, 1, 0);
            uint8_t one[1] = {1};
            if (SSET(one, 1, K_DAO_PAUSED, hook_acc) != 1) NO("Could not save pause flag");
            OK("DAO paused. New proposals are blocked");
        }

        if (act == ACT_SET_SUB)
        {
            // v0.1: validate both params before any write
            uint8_t vp[8], vu[8], vr[240];
            r1 = OPARAM(vp, "PRICE");
            if (r1 != DOESNT_EXIST && (r1 != 8 || be64(vp) == 0))
                NO("PRICE must be 8 bytes and above zero");
            if (r1 != DOESNT_EXIST && be64(vp) > SUB_PRICE_MAX)
                NO("PRICE is too large for the annual price");
            r2 = OPARAM(vu, "DUR");
            if (r2 != DOESNT_EXIST && (r2 != 8 || be64(vu) == 0))
                NO("DUR must be 8 bytes and above zero");
            if (r2 != DOESNT_EXIST && be64(vu) > MAX_DUR)
                NO("DUR must be at most 1 year");
            if (r2 != DOESNT_EXIST && be64(vu) < SUB_DUR_MIN)
                NO("DUR must be at least 1 hour");
            // v0.1: URIToken base URI, or one zero byte to clear it
            // Pad with 'A' so the word check below sees printable bytes
            for (int i = 0; GUARD(30), i < 30; ++i)
                *(uint64_t*)(vr + 8 * i) = 0x4141414141414141ULL;
            r3 = OPARAM(vr, "URI");
            int clr = r3 == 1 && vr[0] == 0;
            if (r3 != DOESNT_EXIST && !clr)
            {
                if (r3 < 1 || r3 > SUB_URI_MAX)
                    NO("URI must be 1 to 233 bytes of printable ASCII or one zero byte to clear");
                // 8 bytes at a time: any byte below 0x21 or above 0x7E fails
                uint64_t bad = 0;
                for (int i = 0; GUARD(30), i < 30; ++i)
                {
                    uint64_t w = *(uint64_t*)(vr + 8 * i);
                    bad |= ((w - 0x2121212121212121ULL) & ~w) | ((w + 0x0101010101010101ULL) | w);
                }
                if (bad & 0x8080808080808080ULL)
                    NO("URI must be 1 to 233 bytes of printable ASCII or one zero byte to clear");
                if (vr[r3 - 1] == '/')
                    NO("Base URI must not end with a slash");
            }
            if (r1 == DOESNT_EXIST && r2 == DOESNT_EXIST && r3 == DOESNT_EXIST)
                NO("Pass PRICE, DUR or URI");

            // v0.1: reserve for any subscription key written the
            // first time (at most 2), same rule as SET_CFG
            // v0.1: with a base URI, PRICE must cover 2 x (rb + ri) + URI_FEE_MAX
            int uex = sexists(K_SUB_URI, hook_acc);
            int uset = r3 != DOESNT_EXIST && !clr;
            uint64_t np = r1 != DOESNT_EXIST ? be64(vp) : price;
            if ((r1 != DOESNT_EXIST || uset) && (uset || (uex && !clr)) && np != 0 &&
                np < 2 * (rb_ + ri_) + URI_FEE_MAX)
                NO("PRICE must cover the account reserve, URIToken reserve and fee");
            uint64_t ne = 0;
            if (r1 != DOESNT_EXIST && !sexists(K_SUB_PRICE, hook_acc)) ne++;
            if (r2 != DOESNT_EXIST && !sexists(K_SUB_DUR, hook_acc)) ne++;
            if (r3 != DOESNT_EXIST && !clr && !uex) ne++;
            if (ne > 0)
                REQUIRE_RESERVE(hook_acc, ne, 0);

            if (r1 != DOESNT_EXIST && sset64(K_SUB_PRICE, hook_acc, be64(vp)) != 8)
                NO("Could not save price");
            if (r2 != DOESNT_EXIST && sset64(K_SUB_DUR, hook_acc, be64(vu)) != 8)
                NO("Could not save duration");
            if (clr && uex && SDEL(K_SUB_URI, hook_acc) < 0)
                NO("Could not clear base URI");
            if (r3 != DOESNT_EXIST && !clr && SSET(vr, r3, K_SUB_URI, hook_acc) != r3)
                NO("Could not save base URI");
            OK("Subscription settings updated");
        }

        if (act == ACT_SET_CFG)
        {
            // v0.1: validate every param before any write
            uint8_t tb[1], vc[8], vs[8], vd[8], vm[8], xs[1], xc[1], vg[8];
            r1 = OPARAM(tb, "THRESH");
            if (r1 != DOESNT_EXIST && (r1 != 1 || tb[0] < THRESH_MIN || tb[0] > THRESH_MAX))
                NO("THRESH must be 1 byte from 10 to 100");
            r2 = OPARAM(vc, "CLAIM_WIN");
            if (r2 != DOESNT_EXIST && (r2 != 8 || be64(vc) == 0 || be64(vc) > MAX_WINDOW))
                NO("CLAIM_WIN must be 8 bytes from 1 second to 1 year");
            r3 = OPARAM(vs, "MIN_STAKE");
            if (r3 != DOESNT_EXIST && (r3 != 8 || be64(vs) < MIN_STK_FLOOR))
                NO("MIN_STAKE must be 8 bytes and at least 0.1 XAH");
            // v0.1: floors for DUR and CLAIM_WIN at create
            r4 = OPARAM(vd, "MIN_DUR");
            if (r4 != DOESNT_EXIST && (r4 != 8 || be64(vd) < WINDOW_FLOOR || be64(vd) > MAX_DUR))
                NO("MIN_DUR must be 10 seconds to 1 year");
            r5 = OPARAM(vm, "MIN_CLW");
            if (r5 != DOESNT_EXIST && (r5 != 8 || be64(vm) < WINDOW_FLOOR || be64(vm) > MAX_CLMWIN))
                NO("MIN_CLW must be 10 seconds to 1 year");
            // v0.1: slot cap, per-creator cap and escrow grace
            r6 = OPARAM(xs, "MAX_SLOTS");
            if (r6 != DOESNT_EXIST && (r6 != 1 || xs[0] < 1 || xs[0] > HARD_MAX_SLOTS))
                NO("MAX_SLOTS must be 1 byte from 1 to 64");
            r7 = OPARAM(xc, "MAX_PER_CREATOR");
            if (r7 != DOESNT_EXIST && (r7 != 1 || xc[0] < 1 || xc[0] > HARD_MAX_SLOTS))
                NO("MAX_PER_CREATOR must be 1 byte from 1 to 64");
            r8 = OPARAM(vg, "GRACE");
            if (r8 != DOESNT_EXIST && (r8 != 8 || be64(vg) < GRACE_MIN || be64(vg) > GRACE_MAX))
                NO("GRACE must be 8 bytes from 1 day to 1 year");
            // v0.1: reward settings
            uint8_t wk[1], wb[1], wh[1], wg[8], wf[8], wm[8], wx[8], wa[8];
            int64_t q1 = OPARAM(wk, "RWD_KEEP");
            if (q1 != DOESNT_EXIST && (q1 != 1 || wk[0] < 5 || wk[0] > 50))
                NO("RWD_KEEP must be 1 byte from 5 to 50");
            int64_t q2 = OPARAM(wb, "RWD_BATCH");
            if (q2 != DOESNT_EXIST && (q2 != 1 || wb[0] < 10 || wb[0] > 50))
                NO("RWD_BATCH must be 1 byte from 10 to 50");
            int64_t q3 = OPARAM(wh, "RWD_HOLD");
            if (q3 != DOESNT_EXIST && (q3 != 1 || wh[0] > 1))
                NO("RWD_HOLD must be 1 byte, 0 or 1");
            int64_t q4 = OPARAM(wg, "RWD_GAP");
            if (q4 != DOESNT_EXIST && (q4 != 8 || be64(wg) > 3600))
                NO("RWD_GAP must be 8 bytes from 0 to 3600 seconds");
            int64_t q5 = OPARAM(wf, "RWD_BUFFER");
            if (q5 != DOESNT_EXIST && (q5 != 8 || be64(wf) < 3600 || be64(wf) > 604800))
                NO("RWD_BUFFER must be 8 bytes from 1 hour to 7 days");
            int64_t q6 = OPARAM(wm, "RWD_MIN");
            if (q6 != DOESNT_EXIST && (q6 != 8 || be64(wm) < 1000 || be64(wm) > 1000000000ULL))
                NO("RWD_MIN must be 8 bytes from 1000 drops to 1000 XAH");
            int64_t q7 = OPARAM(wx, "RWD_HOLDMAX");
            if (q7 != DOESNT_EXIST && (q7 != 8 || be64(wx) < 86400 || be64(wx) > 31536000))
                NO("RWD_HOLDMAX must be 8 bytes from 1 day to 365 days");
            int64_t q8 = OPARAM(wa, "RWD_MINAGE");
            if (q8 != DOESNT_EXIST && (q8 != 8 || be64(wa) > 2592000))
                NO("RWD_MINAGE must be 8 bytes from 0 to 30 days");
            int rwd = q1 != DOESNT_EXIST || q2 != DOESNT_EXIST || q3 != DOESNT_EXIST || q4 != DOESNT_EXIST ||
                q5 != DOESNT_EXIST || q6 != DOESNT_EXIST || q7 != DOESNT_EXIST || q8 != DOESNT_EXIST;
            if (r1 == DOESNT_EXIST && r2 == DOESNT_EXIST && r3 == DOESNT_EXIST &&
                r4 == DOESNT_EXIST && r5 == DOESNT_EXIST && r6 == DOESNT_EXIST &&
                r7 == DOESNT_EXIST && r8 == DOESNT_EXIST && !rwd)
                NO("Pass THRESH, CLAIM_WIN, MIN_STAKE, MIN_DUR, MIN_CLW, MAX_SLOTS, MAX_PER_CREATOR, GRACE or a RWD_ setting");

            // v0.1: effective default claim window must not be
            // below the effective minimum claim window
            uint64_t new_clw = r2 != DOESNT_EXIST ? be64(vc) : sget64(K_DAO_CLMWIN, hook_acc);
            if (new_clw == 0) new_clw = DEFAULT_CLAIM_WIN;
            uint64_t new_min_clw = r5 != DOESNT_EXIST ? be64(vm) : sget64(K_DAO_MIN_CLW, hook_acc);
            if (new_min_clw == 0) new_min_clw = DEFAULT_MIN_CLW;
            if (new_clw < new_min_clw)
                NO("Default claim window cannot be below minimum claim window");

            // v0.1: reserve for any config key written the first time
            uint64_t ne = 0;
            if (r1 != DOESNT_EXIST && !sexists(K_DAO_THRESH, hook_acc)) ne++;
            if (r2 != DOESNT_EXIST && !sexists(K_DAO_CLMWIN, hook_acc)) ne++;
            if (r3 != DOESNT_EXIST && !sexists(K_DAO_MIN_STK, hook_acc)) ne++;
            if (r4 != DOESNT_EXIST && !sexists(K_DAO_MIN_DUR, hook_acc)) ne++;
            if (r5 != DOESNT_EXIST && !sexists(K_DAO_MIN_CLW, hook_acc)) ne++;
            if (r6 != DOESNT_EXIST && !sexists(K_DAO_SLOTMAX, hook_acc)) ne++;
            if (r7 != DOESNT_EXIST && !sexists(K_DAO_MAXCRE, hook_acc)) ne++;
            if (r8 != DOESNT_EXIST && !sexists(K_DAO_GRACE, hook_acc)) ne++;
            // CFG: read (defaults if absent or not 32 B), patch, write whole
            uint8_t cf[CFG_SIZE] = {KEEP_DEF, BATCH_DEF, 0, 0, 0, 0, 0, GAP_DEF,
                0, 0, (uint8_t)(BUFFER_DEF >> 8), (uint8_t)BUFFER_DEF, 0, 0, 0, 0,
                0, 0, 0, 0, 0, 0, (uint8_t)(MIN_DEF >> 8), (uint8_t)MIN_DEF,
                0, (uint8_t)(HOLDMAX_DEF >> 16), (uint8_t)(HOLDMAX_DEF >> 8), (uint8_t)HOLDMAX_DEF,
                0, (uint8_t)(MINAGE_DEF >> 16), (uint8_t)(MINAGE_DEF >> 8), (uint8_t)MINAGE_DEF};
            int cfg_new = rwd && PGET(cf, K_RCFG, RWD_NS, hook_acc) != CFG_SIZE;
            ne += cfg_new;
            if (ne > 0)
                REQUIRE_RESERVE(hook_acc, ne, 0);

            if (r1 != DOESNT_EXIST && SSET(tb, 1, K_DAO_THRESH, hook_acc) != 1)
                NO("Could not save threshold");
            if (r2 != DOESNT_EXIST && sset64(K_DAO_CLMWIN, hook_acc, be64(vc)) != 8)
                NO("Could not save claim window");
            if (r3 != DOESNT_EXIST && sset64(K_DAO_MIN_STK, hook_acc, be64(vs)) != 8)
                NO("Could not save minimum stake");
            if (r4 != DOESNT_EXIST && sset64(K_DAO_MIN_DUR, hook_acc, be64(vd)) != 8)
                NO("Could not save minimum duration");
            if (r5 != DOESNT_EXIST && sset64(K_DAO_MIN_CLW, hook_acc, be64(vm)) != 8)
                NO("Could not save minimum claim window");
            if (r6 != DOESNT_EXIST && SSET(xs, 1, K_DAO_SLOTMAX, hook_acc) != 1)
                NO("Could not save slot cap");
            if (r7 != DOESNT_EXIST && SSET(xc, 1, K_DAO_MAXCRE, hook_acc) != 1)
                NO("Could not save creator cap");
            if (r8 != DOESNT_EXIST && sset64(K_DAO_GRACE, hook_acc, be64(vg)) != 8)
                NO("Could not save grace period");
            if (q1 != DOESNT_EXIST) cf[0] = wk[0];
            if (q2 != DOESNT_EXIST) cf[1] = wb[0];
            if (q3 != DOESNT_EXIST) { cf[2] = wh[0]; put32(cf + 12, wh[0] ? (uint32_t)now_r : 0); }
            cf[3] = 0;
            if (q4 != DOESNT_EXIST) put32(cf + 4, (uint32_t)be64(wg));
            if (q5 != DOESNT_EXIST) put32(cf + 8, (uint32_t)be64(wf));
            if (q6 != DOESNT_EXIST) put64(cf + 16, be64(wm));
            if (q7 != DOESNT_EXIST) put32(cf + 24, (uint32_t)be64(wx));
            if (q8 != DOESNT_EXIST) put32(cf + 28, (uint32_t)be64(wa));
            if (rwd && PSET(cf, CFG_SIZE, K_RCFG, RWD_NS, hook_acc) != CFG_SIZE)
                NO("Could not save reward settings");
            OK("DAO settings updated");
        }

        // ISSUE and REVOKE need a target account
        if (!has_acc) NO("ACC param is missing or is not 20 bytes");
        SUBKEY(kl, acc);
        uint64_t ox = sget64(kl, hook_acc);

        // REVOKE writes 1 (expired), so the list entry stays in step
        if (act == ACT_REVOKE)
        {
            if (ox == 0) NO("No subscription to revoke");
            if (sset64(kl, hook_acc, 1) != 8) NO("Could not revoke subscription");
            OK("Subscription revoked");
        }
        // v0.1: YEAR (1 byte, value 1) issues one year instead of SUB_DUR
        uint8_t yb[2];
        int64_t yr = OPARAM(yb, "YEAR");
        if (yr != DOESNT_EXIST && (yr != 1 || yb[0] != 1))
            NO("YEAR must be 1 byte with value 1");
        annual = yr != DOESNT_EXIST;
        if (dur == 0) NO("Subscription duration not set");
        COPY20(who, acc);
        issue = 1;
    }
    else
    {
        if (tt != ttPAYMENT)
            NO("Unsupported tx type");

        if (EQ20(sender, hook_acc))
            OK("Outgoing allowed");

        CHECK_DEST_IS_DAO(hook_acc);
        READ_NATIVE_DROPS(dp);

        // Reserve top-up (keeps payouts and new state payable)
        uint8_t tmp[1];
        if (OPARAM(tmp, "TOPUP") != DOESNT_EXIST)
        {
            if (dp == 0) NO("Amount must be above zero");
            OK("DAO topped up");
        }

        if (price == 0 || dur == 0)
            NO("Subscription sales are not set up");

        // v0.1: exact price buys SUB_DUR, 10 x price buys one year
        if (dp != price)
        {
            if (price > SUB_PRICE_MAX || dp != 10 * price)
                NO("Payment must match subscription price");
            annual = 1;
        }
        COPY20(who, sender);
        drops = dp;
    }

    // ---- Shared tail of ISSUE and Payment, with touch_list ----
    SUBKEY(ku, who);
    uint64_t exp = sget64(ku, hook_acc);
    int renew = exp > now;
    int lapsed = exp != 0 && !renew;
    // v0.1: annual adds one year, monthly adds SUB_DUR
    uint64_t add = annual ? YEAR_SECS : dur;
    // Grace decision g1 g2 g3, hoisted above the expiry (v0.1)
    int keep = lapsed && now <= exp + RENEW_GRACE && !(rbusy && exp <= rnd_t) && exp + add > now;
    uint64_t ne = (renew || keep ? exp : now) + add;
    // v0.1: refuse past now + 2 years, never trim
    if (ne > cap)
        NO("Subscription would go past the 2 year cap");
    if (ne < exp) ne = exp;

    uint64_t nl = exp == 0 ? 2 + (has_list ? 0 : 1) : 0;
    uint64_t nw = (exp == 0 ? 1 : 0) + nl + (sexists(K_SUB_COUNT, hook_acc) ? 0 : 1);

    // v0.1: paid sales count per tier, the URIToken number is the new count
    uint8_t* kt = annual ? K_SUB_Y_CNT : K_SUB_M_CNT;
    uint64_t cnt = 0;
    if (!issue)
    {
        if (!sexists(kt, hook_acc)) nw++;
        cnt = sget64(kt, hook_acc) + 1;
    }

    // v0.1: URIToken. 0 none, 1 send, 2 none as requested (NOURI).
    // If it cannot be sent the sale is refused.
    int ust = 0;
    uint8_t bx[URI_TX_SIZE];
    uint32_t bl = 0, bseq = (uint32_t)ledger_seq();
    uint64_t uc = 0;
    if (!issue)
    {
        uint8_t nb[2];
        int64_t nr = OPARAM(nb, "NOURI");
        if (nr != DOESNT_EXIST && (nr != 1 || nb[0] != 1))
            NO("NOURI must be 1 byte with value 1");
        uint8_t ub[240];
        int64_t ul = SGET(ub, K_SUB_URI, hook_acc);
        if (ul >= 1 && ul <= SUB_URI_MAX && nr != DOESNT_EXIST)
            ust = 2;
        else if (ul >= 1 && ul <= SUB_URI_MAX)
        {
            DUEKEY(kd, who);
            if (sexists(kd, hook_acc))
                NO("A URIToken is due for this account. Claim it with URICLAIM or add NOURI");
            int ok = uri_ok(who);
            if (ok < 0) NO(M_PREP);
            if (ok == 0)
                NO("This account is not eligible for a URIToken. Clear the flag or add NOURI to subscribe without one");
            int64_t cfee = build_uri(bx, &bl, hook_acc, who, ub, ul, annual ? 'y' : 'm', cnt, 0, bseq);
            if (cfee <= 0) NO(M_PREP);
            // Fee cap first, then the buyer pays rb + ri + fee
            if ((uint64_t)cfee > URI_FEE_MAX)
                NO("URIToken fee for this account is above the limit. Payment refused");
            uc = rb_ + ri_ + (uint64_t)cfee;
            if (drops < uc)
                NO("Subscription price does not cover the URIToken cost. Contact the DAO admin");
            if (!sexists(K_SUB_BIF, hook_acc)) nw++;
            if (FREE(nw, drops) < FEE_FLOOR + uc)
                NO("DAO balance too low to send the subscription URIToken. Send a TOPUP payment");
            ust = 1;
        }
    }

    REQUIRE_RESERVE(hook_acc, nw, drops);

    // touch_list: APPEND, check, or RESET SINCE
    uint8_t ir[28], pb[4];
    AIKEY(ka, who);
    int64_t ar = PGET(pb, ka, RWD_NS, hook_acc);
    if (exp == 0 && ar != DOESNT_EXIST)
        NO("Subscriber list is out of step. Contact the DAO admin");
    if (lapsed && ar != 4)
        NO("Subscriber list record is missing. Contact the DAO admin");
    uint64_t p = exp == 0 ? len : be32(pb);
    IKEY(kp, p);
    if (lapsed && (PGET(ir, kp, RWD_NS, hook_acc) != 28 || !EQ20(ir, who)))
        NO("Subscriber list is out of step. Contact the DAO admin");
    COPY20(ir, who);
    put64(ir + 20, now);
    put32(pb, (uint32_t)p);
    put32(lst, (uint32_t)(len + 1));
    if ((exp == 0 || (lapsed && !keep)) && PSET(ir, 28, kp, RWD_NS, hook_acc) != 28)
        NO("Could not save subscriber list");
    if (exp == 0 && (PSET(pb, 4, ka, RWD_NS, hook_acc) != 4 || PSET(lst, 8, K_RLIST, RWD_NS, hook_acc) != 8))
        NO("Could not save subscriber list");

    if (sset64(ku, hook_acc, ne) != 8)
        NO("Could not save subscription");
    if (sset64(K_SUB_COUNT, hook_acc, sget64(K_SUB_COUNT, hook_acc) + 1) != 8)
        NO("Could not save subscription count");
    if (!issue && sset64(kt, hook_acc, cnt) != 8)
        NO("Could not save subscription counter");

    if (issue)
        OK("Subscription issued");

    // Commit the cost, then emit. A failure refuses the whole sale.
    if (ust == 1)
    {
        uint8_t eh[32];
        if (!bif_add(hook_acc, bseq, rb_ + ri_, uc))
            NO("Could not save URIToken in flight. Payment refused");
        if (emit(SBUF(eh), (uint32_t)bx, bl) != 32)
            NO("Could not send the subscription URIToken. Payment refused");
    }

    if (ust == 2 && renew)
        OK("DAO subscription renewed. No URIToken sent as requested");
    if (ust == 2)
        OK("DAO subscription activated. No URIToken sent as requested");
    if (renew)
        OK("DAO subscription renewed");
    OK("DAO subscription activated");
    return 0;
}
