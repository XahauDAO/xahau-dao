#ifndef DAO_COMMON_INCLUDED
#define DAO_COMMON_INCLUDED 1
// Xahau DAO v0.1 shared helpers. Author: @Handy_4ndy
// Spec: specs/V0_1_PROPOSALS_REWARDS_SPEC.md v0.1
#include "hookapi.h"

// Ripple epoch to Unix epoch
#define UNIX_OFFSET 946684800ULL

// Defaults and bounds
#define DEFAULT_THRESH 51ULL
#define DEFAULT_CLAIM_WIN 604800ULL
// v0.1: windows, durations and subscription expiry capped at 1 year
#define MAX_WINDOW 31536000ULL
#define MAX_DUR MAX_WINDOW
// v0.1: pass threshold range 10..100 percent
#define THRESH_MIN 10
#define THRESH_MAX 100
// v0.1: window floors. Admin can lower them with SET_CFG
// MIN_DUR / MIN_CLW down to WINDOW_FLOOR seconds.
#define DEFAULT_MIN_DUR 3600ULL
#define DEFAULT_MIN_CLW 86400ULL
#define WINDOW_FLOOR 10ULL
#define MAX_CLMWIN MAX_WINDOW
// v0.1: funding and CANCEL freeze once voted weight reaches
// FREEZE_PCT percent of AMT_
#define FREEZE_PCT 10ULL
// v0.1: state deposit on create (9 proposal fields + 1 S + SLOT + CRT:)
// and on a first co-fund stake (1 S), in state entries. Each entry
// costs one reserve increment times HookStateScale.
// v0.1: 13 keys, the funder index page 0 included
#define CREATE_DEP_KEYS 13ULL
#define FUND_DEP_KEYS 1ULL
// v0.1: cap on claims per proposal
#define MAX_CLAIMS_PER_PROPOSAL 32ULL
#define DEFAULT_MIN_STK 1000000ULL
#define MIN_STK_FLOOR 100000ULL

// v0.1: proposal slots
#define HARD_MAX_SLOTS 64
#define DEFAULT_SLOTS 50
#define DEFAULT_MAXCRE 3
// v0.1: grace before anyone may ESCROW a stake (default 30 days)
#define DEFAULT_GRACE 2592000ULL
#define GRACE_MIN 86400ULL
#define GRACE_MAX 31536000ULL
// v0.1: no slot (WITHDRAW and OWED pull E records)
#define NO_SLOT 0xFF
// v0.1: hook API slot used for every namespace probe. Slots 1..11
// are used by the macros below and in the hooks.
#define PROBE_SLOT 12
// v0.1: keylet code 25, not in the upstream hookapi.h
#ifndef KEYLET_HOOK_STATE_DIR
#define KEYLET_HOOK_STATE_DIR 25
#endif
// v0.1: sfHookStateScale UINT16 field 21 on the account root
#ifndef sfHookStateScale
#define sfHookStateScale ((1U << 16U) + 21U)
#endif

// Fallback reserve if FeeSettings can not be read
#define RESERVE_BASE 1000000ULL
#define RESERVE_INC 200000ULL
// Spare state entries kept for payouts (E records, counters)
#define STATE_SLACK 5ULL
// WITHDRAW keeps a float of 2 times the live reserve free (at least FEE_FLOOR)
// v0.1: one WITHDRAW may take at most WD_PCT percent of FREE, and only once per WD_PERIOD seconds
#define WD_PCT 20ULL
#define WD_PERIOD 2592000ULL
// Free state entries every emit leaves for its own cbak. v0.1: 4, one
// more for a possible OWE: create in cbak
#ifdef CBAK_SLACK_TEST
// Test build only: smaller callback slack
#define CBAK_SLACK 0x2ULL
#else
#define CBAK_SLACK 4ULL
#endif
// v0.1: proposal fields deleted at retire (v0.1: 16 with FAIL)
#define PROPOSAL_KEYS 19ULL
// v0.1: receiver caused CLAIM tec failures before CDL_ expires
#define MAX_CLAIM_FAILS 3ULL
// v0.1: grace a restored CLAIM always gets
#define CLAIM_GRACE 3600ULL
// v0.1: ledgers past LastLedgerSequence before RECOVER
#define RECOVER_MARGIN 2ULL
// v0.1: pending emit record size (v0.1 49 + 1B slot)
#define EREC_SIZE 50
// Emitted payments carry LastLedgerSequence = ledger_seq + 5
#define DAO_LLS_OFFSET 5U

// Emitted payment buffer. cbak is exported, so EmitDetails carries
// sfEmitCallback (138 bytes). 122 + 138 = 260 <= 272.
#define DAO_PAY_SIZE 272U

// Pending emit record kinds
#define KIND_CLAIM 1
#define KIND_REFUND 2
#define KIND_WITHDRAW 3
#define KIND_ADMREF 4
#define KIND_OWED 5

// AccountRoot flags that would make a payout emit fail
#define LSF_REQUIRE_DEST_TAG 0x00020000ULL
#define LSF_DEPOSIT_AUTH 0x01000000ULL
// Payment flag
#define TF_PARTIAL_PAYMENT 0x00020000UL

#ifndef sfReserveBaseDrops
#define sfReserveBaseDrops ((6U << 16U) + 23U)
#endif
#ifndef sfReserveIncrementDrops
#define sfReserveIncrementDrops ((6U << 16U) + 24U)
#endif

// Accept / rollback with a plain string (no trailing NUL)
#define OK(s) accept((uint32_t)(s), sizeof(s) - 1, __LINE__)
#define OKC(s, c) accept((uint32_t)(s), sizeof(s) - 1, (c))
#define NO(s) rollback((uint32_t)(s), sizeof(s) - 1, __LINE__)

// Read an otxn / hook param by ASCII name
#define OPARAM(buf, name) otxn_param(SBUF(buf), (uint32_t)(name), sizeof(name) - 1)
#define HPARAM(buf, name) hook_param(SBUF(buf), (uint32_t)(name), sizeof(name) - 1)

// ACT values packed into a big-endian uint64 (zero padded)
#define ACT_CLAIM   0x434C41494D000000ULL
#define ACT_REFUND  0x524546554E440000ULL
#define ACT_SUBMIT  0x5355424D49540000ULL
#define ACT_VOTE    0x564F544500000000ULL
#define ACT_CANCEL  0x43414E43454C0000ULL
#define ACT_CHECK   0x434845434B000000ULL
#define ACT_SET_SUB 0x5345545F53554200ULL
#define ACT_SET_CFG 0x5345545F43464700ULL
#define ACT_ISSUE   0x4953535545000000ULL
#define ACT_REVOKE  0x5245564F4B450000ULL
#define ACT_WITHDRAW 0x5749544844524157ULL
#define ACT_RECOVER 0x5245434F56455200ULL
#define ACT_PRUNE   0x5052554E45000000ULL
// v0.1: creator strikes a zero-vote claim
#define ACT_STRIKE  0x535452494B450000ULL
// v0.1: admin pause, admin refund, escrow, owed pull, slot repair
#define ACT_PAUSE   0x5041555345000000ULL
#define ACT_UNPAUSE 0x554E504155534500ULL
#define ACT_ADMREF  0x41444D5245460000ULL
#define ACT_ESCROW  0x455343524F570000ULL
#define ACT_OWED    0x4F57454400000000ULL
#define ACT_SLOTFIX 0x534C4F5446495800ULL
// v0.1: refund every funder of one finished proposal (slot 5 only)
#define ACT_REFALL  0x524546414C4C0000ULL
// Rewards: remove one expired subscriber, restart the schedule
#define ACT_UNLIST  0x554E4C4953540000ULL
#define ACT_KICK    0x4B49434B00000000ULL
// v0.1: buyer claims a URIToken that is due
#define ACT_URICLAIM 0x555249434C41494DULL

// ---- Rewards ----
#define CLAIM_PERIOD 2600000ULL
#define RETRY_GAP 10800ULL
#define RETRY_LONG 86400ULL
#define EMIT_COOLDOWN 600ULL
#define BATCH_BOUND 50
#define GM_BOUND 24
#define MIN_START 120ULL
#define ROUND_DELAY 600ULL
#define REP_SHORT 2ULL
#define REP_LONG 12ULL
#define SETTLE_WAIT 120ULL
#define WAIT_LONG 3600ULL
#define WAIT_MAX 5
#define SETTLE_LEDGERS 7ULL
// v0.1: RUN_FEE_EST and FEE_FLOOR follow the 28,500 slot 5 gate (25 percent headroom)
#define RUN_FEE_EST 28500ULL
#define CBAK_EST 100ULL
#define FEE_FLOOR 150000ULL
#define UNSET_FEE_EST (10ULL * 1ULL * 1ULL + 9ULL)
#define PAYOUT_CUSHION (RUN_FEE_EST + UNSET_FEE_EST)
#define KICK_FEE_EST 76ULL
#define KICK_IDLE_NEED (KICK_FEE_EST + 3ULL * RUN_FEE_EST)
#define KICK_OPEN_NEED (KICK_FEE_EST + FEE_FLOOR)
#define KICK_RATE 3600ULL
#define KICK_DEAD_SLACK 1800ULL
#define R_LIMIT 0x4000000000000000ULL
#define HOLDMAX_DEF 7776000ULL
#define MINAGE_DEF 604800ULL
#ifdef RWD_TEST_GRACE
#define RENEW_GRACE 600ULL
#else
#define RENEW_GRACE 259200ULL
#endif
// CFG defaults
#define KEEP_DEF 20
#define BATCH_DEF 50
#define GAP_DEF 10ULL
#define BUFFER_DEF 21600ULL
#define MIN_DEF 10000ULL
// RND states
#define ST_IDLE 0
#define ST_OPEN 1
#define ST_CLOSING 2
#define ST_COUNTING 3
#define RND_SIZE 144
#define CFG_SIZE 32

// Static asserts, negative array size trick
#define SASSERT(name, c) typedef char name[(c) ? 1 : -1];
SASSERT(sa_floor, FEE_FLOOR >= (uint64_t)BATCH_BOUND * (10ULL * (BATCH_BOUND + 1) + CBAK_EST) +
    (10ULL * (BATCH_BOUND + 1) + CBAK_EST) * (2ULL + REP_SHORT) + 4ULL * RUN_FEE_EST)
// the WITHDRAW messages say 20 percent and 30 days
SASSERT(sa_wdpct, WD_PCT == 20ULL)
SASSERT(sa_wdper, WD_PERIOD == 2592000ULL)
SASSERT(sa_slack, STATE_SLACK >= CBAK_SLACK)
// v0.1: funder index, 3 pages of 12 accounts, cap of 30 funders
#define MAX_FUNDERS 30ULL
#define IDX_PAGE 12ULL
#define IDX_PAGES 3
SASSERT(sa_funders, MAX_FUNDERS <= IDX_PAGE * IDX_PAGES)
// Refund run state writes stay well under the 256 per tx limit
SASSERT(sa_mods, MAX_FUNDERS * 5ULL + 40ULL < 256ULL)
SASSERT(sa_cushion, PAYOUT_CUSHION == RUN_FEE_EST + UNSET_FEE_EST)
SASSERT(sa_kick_open, KICK_OPEN_NEED == 76ULL + FEE_FLOOR)

// Global keys, zero padded on the right
#define KEY(name, str) static uint8_t name[32] = str;
KEY(K_SUB_PRICE,    "SUB_PRICE")
KEY(K_SUB_DUR,      "SUB_DUR")
KEY(K_SUB_COUNT,    "SUB_COUNT")
KEY(K_DAO_THRESH,   "DAO_THRESH")
KEY(K_DAO_CLMWIN,   "DAO_CLMWIN")
KEY(K_DAO_MIN_STK,  "DAO_MIN_STK")
KEY(K_DAO_COUNT,    "DAO_COUNT")
KEY(K_DAO_TOTAL,    "DAO_TOTAL")
KEY(K_DAO_LOCKED,   "DAO_LOCKED")
KEY(K_DAO_PENDING,  "DAO_PENDING")
KEY(K_DAO_MIN_DUR,  "DAO_MIN_DUR")
KEY(K_DAO_MIN_CLW,  "DAO_MIN_CLW")
// v0.1: time of the last successful WITHDRAW (8B BE unix seconds), absent before the first
KEY(K_DAO_WDLAST,   "DAO_WDLAST")
// v0.1: pause flag, slot table, caps, grace and the owed total
KEY(K_DAO_PAUSED,   "DAO_PAUSED")
KEY(K_DAO_SLOTS,    "DAO_SLOTS")
KEY(K_DAO_SLOTMAX,  "DAO_SLOTMAX")
KEY(K_DAO_MAXCRE,   "DAO_MAXCRE")
KEY(K_DAO_GRACE,    "DAO_GRACE")
KEY(K_DAO_OWED,     "DAO_OWED")
// Payouts in flight (8B BE), written only by slot 4
KEY(K_DAO_INFLIGHT, "DAO_INFLIGHT")
// In-flight ring: 8 buckets of seq 4B, u = rb + ri 8B, cost 8B
#define URI_RING 8
#define URI_BKT 20
#define URI_BIF_SIZE 160
#define URI_LIVE (DAO_LLS_OFFSET + RECOVER_MARGIN)
// v0.1: URITokens in flight, ring of URI_RING buckets, written by slot 1
KEY(K_SUB_BIF,      "SUB_BIF")

// The main namespace: 32 zero bytes
static uint8_t ZERO_NS[32];

// Copy 20 bytes without a loop
#define COPY20(d, s) {\
    *(uint64_t*)((d) + 0) = *(uint64_t*)((s) + 0);\
    *(uint64_t*)((d) + 8) = *(uint64_t*)((s) + 8);\
    *(uint32_t*)((d) + 16) = *(uint32_t*)((s) + 16); }

#define EQ20(a, b) BUFFER_EQUAL_20((a), (b))

// 32 byte compare without a loop
#define EQ32(a, b) (\
    *(uint64_t*)((a) + 0) == *(uint64_t*)((b) + 0) &&\
    *(uint64_t*)((a) + 8) == *(uint64_t*)((b) + 8) &&\
    *(uint64_t*)((a) + 16) == *(uint64_t*)((b) + 16) &&\
    *(uint64_t*)((a) + 24) == *(uint64_t*)((b) + 24))

static inline __attribute__((always_inline)) uint64_t be64(uint8_t* b)
{
    return ((uint64_t)b[0] << 56) | ((uint64_t)b[1] << 48) |
           ((uint64_t)b[2] << 40) | ((uint64_t)b[3] << 32) |
           ((uint64_t)b[4] << 24) | ((uint64_t)b[5] << 16) |
           ((uint64_t)b[6] << 8) | (uint64_t)b[7];
}

static inline __attribute__((always_inline)) uint32_t be32(uint8_t* b)
{
    return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | (uint32_t)b[3];
}

static inline __attribute__((always_inline)) void put32(uint8_t* b, uint32_t v)
{
    b[0] = (uint8_t)(v >> 24); b[1] = (uint8_t)(v >> 16); b[2] = (uint8_t)(v >> 8); b[3] = (uint8_t)v;
}

static inline __attribute__((always_inline)) void put64(uint8_t* b, uint64_t v)
{
    b[0] = (uint8_t)(v >> 56); b[1] = (uint8_t)(v >> 48);
    b[2] = (uint8_t)(v >> 40); b[3] = (uint8_t)(v >> 32);
    b[4] = (uint8_t)(v >> 24); b[5] = (uint8_t)(v >> 16);
    b[6] = (uint8_t)(v >> 8);  b[7] = (uint8_t)v;
}

// Raw state access. Plain accessors always use the main namespace.
// p-accessors take the slot namespace of the proposal (pns).
#define SGET(buf, key, acc) state_foreign(SBUF(buf), (uint32_t)(key), 32, (uint32_t)ZERO_NS, 32, (uint32_t)(acc), 20)
#define SSET(ptr, len, key, acc) state_foreign_set((uint32_t)(ptr), (len), (uint32_t)(key), 32, (uint32_t)ZERO_NS, 32, (uint32_t)(acc), 20)
#define SDEL(key, acc) state_foreign_set(0, 0, (uint32_t)(key), 32, (uint32_t)ZERO_NS, 32, (uint32_t)(acc), 20)
#define PGET(buf, key, ns, acc) state_foreign(SBUF(buf), (uint32_t)(key), 32, (uint32_t)(ns), 32, (uint32_t)(acc), 20)
#define PSET(ptr, len, key, ns, acc) state_foreign_set((uint32_t)(ptr), (len), (uint32_t)(key), 32, (uint32_t)(ns), 32, (uint32_t)(acc), 20)
#define PDEL(key, ns, acc) state_foreign_set(0, 0, (uint32_t)(key), 32, (uint32_t)(ns), 32, (uint32_t)(acc), 20)

// Read an 8-byte uint64 from state. Missing = 0.
static inline __attribute__((always_inline)) uint64_t pget64(uint8_t* key, uint8_t* ns, uint8_t* acc)
{
    uint8_t b[8];
    if (state_foreign((uint32_t)b, 8, (uint32_t)key, 32, (uint32_t)ns, 32, (uint32_t)acc, 20) != 8)
        return 0;
    return be64(b);
}
#define sget64(key, acc) pget64((key), ZERO_NS, (acc))

// Write an 8-byte uint64 to state. Returns state_foreign_set result.
static inline __attribute__((always_inline)) int64_t pset64(uint8_t* key, uint8_t* ns, uint8_t* acc, uint64_t v)
{
    uint8_t b[8];
    put64(b, v);
    return state_foreign_set((uint32_t)b, 8, (uint32_t)key, 32, (uint32_t)ns, 32, (uint32_t)acc, 20);
}
#define sset64(key, acc, v) pset64((key), ZERO_NS, (acc), (v))

// 1 if a state entry exists, else 0. A found key is cached, so a
// later rewrite or delete of it needs no free reserve position.
static inline __attribute__((always_inline)) uint64_t pexists(uint8_t* key, uint8_t* ns, uint8_t* acc)
{
    uint8_t b[1];
    int64_t r = state_foreign((uint32_t)b, 1, (uint32_t)key, 32, (uint32_t)ns, 32, (uint32_t)acc, 20);
    return (r >= 0 || r == TOO_SMALL) ? 1 : 0;
}
#define sexists(key, acc) pexists((key), ZERO_NS, (acc))

// v0.1: the ONE reader for a 'B' ballot receipt. Layout is
// 20B claimant + 8B weight + optional 1B changed flag. Only the exact
// lengths 28 (legacy, flag 0) and 29 are valid.
// Returns 1 valid, 0 no receipt, -1 malformed (callers must refuse).
// out must hold 29 bytes. A malformed length is never "no vote".
static inline __attribute__((always_inline)) int pread_B(uint8_t* key, uint8_t* ns, uint8_t* acc, uint8_t* out)
{
    out[28] = 0;
    int64_t r = state_foreign((uint32_t)out, 29, (uint32_t)key, 32, (uint32_t)ns, 32, (uint32_t)acc, 20);
    if (r == DOESNT_EXIST || r == 0)
        return 0;
    if (r == 28)
    {
        out[28] = 0;
        return 1;
    }
    if (r == 29 && out[28] <= 1)
        return 1;
    return -1;
}

// Subscription key: 'SUB:' + 20B account + 8 zero
#define SUBKEY(k, acc) uint8_t k[32] = {'S', 'U', 'B', ':'}; COPY20((k) + 4, (acc));
// v0.1: live proposal counter of a creator: 'CRT:' + 20B + 8 zero
#define CRTKEY(k, acc) uint8_t k[32] = {'C', 'R', 'T', ':'}; COPY20((k) + 4, (acc));
// v0.1: owed balance of an account: 'OWE:' + 20B + 8 zero
#define OWEKEY(k, acc) uint8_t k[32] = {'O', 'W', 'E', ':'}; COPY20((k) + 4, (acc));
// v0.1: slot record: 'SLOT' + 1B slot + 27 zero
#define SLOTKEY(k, s) uint8_t k[32] = {'S', 'L', 'O', 'T'}; (k)[4] = (uint8_t)(s);
// Rewards namespace "RWD" + 29 zero, and its fixed keys
static uint8_t RWD_NS[32] = {'R', 'W', 'D'};
static uint8_t K_RCFG[32] = {'C', 'F', 'G'};
static uint8_t K_RLIST[32] = {'L', 'I', 'S', 'T'};
static uint8_t K_RRND[32] = {'R', 'N', 'D'};
// List entry 'I' + 4B position + 27 zero, account index 'A' + 20B + 11 zero
#define IKEY(k, p) uint8_t k[32] = {'I'}; (k)[1] = (uint8_t)((p) >> 24); (k)[2] = (uint8_t)((p) >> 16);\
    (k)[3] = (uint8_t)((p) >> 8); (k)[4] = (uint8_t)(p);
#define AIKEY(k, acc) uint8_t k[32] = {'A'}; COPY20((k) + 1, (acc));

// v0.1: slot namespace "PRPnn" + 27 zero
#define PROPOSAL_NS(ns, s) uint8_t ns[32] = {'P', 'R', 'P'};\
    (ns)[3] = (uint8_t)('0' + (s) / 10); (ns)[4] = (uint8_t)('0' + (s) % 10);

// Proposal field key (slot namespace): 8B id + 'P' + 4B field + 19 zero
#define PKEY(k, id, a, b, c, d) uint8_t k[32] = {0, 0, 0, 0, 0, 0, 0, 0, 'P', a, b, c, d}; put64((k), (id));

// Per-account proposal key (slot namespace): 8B id + tag + 20B account + 3 zero
#define AKEY(k, tag, id, acc) uint8_t k[32] = {0, 0, 0, 0, 0, 0, 0, 0, tag}; put64((k), (id)); COPY20((k) + 9, (acc));

// v0.1: read the funder index pages into out (720 bytes). Returns the
// number of accounts. Pages are full except the last one.
static inline __attribute__((always_inline)) uint64_t idx_read(uint64_t id, uint8_t* ns, uint8_t* acc, uint8_t* out)
{
    uint64_t n = 0;
    PKEY(ik, id, 'I', 'D', 'X', '0');
    for (int p = 0; GUARD(IDX_PAGES), p < IDX_PAGES; p++)
    {
        ik[12] = (uint8_t)('0' + p);
        int64_t l = state_foreign((uint32_t)(out + n * 20), 240, (uint32_t)ik, 32, (uint32_t)ns, 32, (uint32_t)acc, 20);
        if (l <= 0 || l % 20 != 0)
            break;
        n += (uint64_t)l / 20;
        if (l < 240)
            break;
    }
    return n;
}

// Pending emit key: 'E' + first 31 bytes of the emitted tx hash
#define EKEY(k, h) uint8_t k[32] = {'E'}; COPY20((k) + 1, (h));\
    *(uint64_t*)((k) + 21) = *(uint64_t*)((h) + 20);\
    (k)[29] = (h)[28]; (k)[30] = (h)[29]; (k)[31] = (h)[30];

// Read the 8B ID otxn param
#define READ_ID(id) uint64_t id = 0; {\
    uint8_t ib[8];\
    if (OPARAM(ib, "ID") != 8) NO("ID param is missing or is not 8 bytes");\
    id = be64(ib);\
    if (id == 0) NO("ID must be greater than zero"); }

// v0.1: find the slot of a proposal id and check the slot record names
// it. Builds pns (slot namespace) and srec (28B: id + creator).
#define RESOLVE_PROPOSAL(id, slotv, pns, srec, hook_acc) uint8_t slotv = (uint8_t)((id) & 63);\
    PROPOSAL_NS(pns, slotv);\
    uint8_t srec[28]; {\
    SLOTKEY(sk_, slotv);\
    if (SGET(srec, sk_, (hook_acc)) != 28) NO("Proposal not found");\
    if (be64(srec) != (id)) NO("Proposal ID does not match the slot"); }

// Read ACT as a packed uint64. Exact length match: the last byte
// sent must not be NUL, so "CLAIM" and "CLAIM\0" never alias.
// Missing, too long or NUL padded = 0 (unknown).
#define READ_ACT(act) uint64_t act = 0; {\
    uint8_t ab[8] = {0};\
    int64_t al = OPARAM(ab, "ACT");\
    if (al >= 1 && al <= 8 && ab[al - 1] != 0) act = be64(ab); }

// v0.1 (6.1): ADMIN install param. Missing, all zero or equal to the
// hook account means no admin, and every admin action is refused.
// Present with the wrong length is a hard error.
// hook_param truncates long values, so read into 21 bytes.
#define READ_ADMIN(admin, has_admin, hook_acc) uint8_t admin[20]; int has_admin = 0; {\
    uint8_t ap_[21];\
    int64_t ar = HPARAM(ap_, "ADMIN");\
    if (ar != DOESNT_EXIST) {\
        if (ar != 20) NO("ADMIN install param must be 20 bytes");\
        COPY20(admin, ap_);\
        uint64_t az_ = *(uint64_t*)ap_ | *(uint64_t*)(ap_ + 8) | *(uint32_t*)(ap_ + 16);\
        has_admin = az_ != 0 && !EQ20(admin, (hook_acc)); } }

#define REQUIRE_ADMIN(has_admin, admin, sender) {\
    if (!(has_admin)) NO("No admin account is set. Admin actions are disabled");\
    if (!EQ20((sender), (admin))) NO("Only the DAO admin can do this"); }

// Incoming payments must be addressed to the DAO account
#define CHECK_DEST_IS_DAO(hook_acc) {\
    uint8_t pd[20];\
    if (otxn_field(SBUF(pd), sfDestination) != 20 || !EQ20(pd, (hook_acc)))\
        NO("Payment is not addressed to the DAO"); }

// Check an account can receive a plain native payment
#define CHECK_PAYABLE(acc, slot_root, slot_flags) {\
    uint8_t kl[34];\
    if (util_keylet(SBUF(kl), KEYLET_ACCOUNT, (uint32_t)(acc), 20, 0, 0, 0, 0) != 34)\
        NO("Could not build account keylet");\
    if (slot_set(SBUF(kl), (slot_root)) != (slot_root))\
        NO("Could not load account");\
    if (slot_subfield((slot_root), sfFlags, (slot_flags)) != (slot_flags))\
        NO("Could not read account flags");\
    int64_t fl = slot(0, 0, (slot_flags));\
    if (fl < 0) NO("Could not read account flags");\
    if ((uint64_t)fl & LSF_DEPOSIT_AUTH) NO("Account has DepositAuth set. Payout would fail");\
    if ((uint64_t)fl & LSF_REQUIRE_DEST_TAG) NO("Account has RequireDestTag set. Payout would fail"); }

// Payout receivers must not run hooks (a hook could reject the payment)
#define CHECK_NO_HOOKS(acc, s) {\
    uint8_t hk[34];\
    if (util_keylet(SBUF(hk), KEYLET_HOOK, (uint32_t)(acc), 20, 0, 0, 0, 0) != 34)\
        NO("Could not build hook keylet");\
    if (slot_set(SBUF(hk), (s)) != DOESNT_EXIST)\
        NO("Account has hooks installed. Payout could fail"); }

// Parse a plain native XAH payment into drops. Rejects IOUs,
// partial payments, SendMax and DeliverMin (cross-currency paths
// can deliver far less than sfAmount).
#define READ_NATIVE_DROPS(drops) uint64_t drops = 0; {\
    uint8_t fb[4];\
    if (otxn_field(SBUF(fb), sfFlags) == 4 &&\
        ((((uint32_t)fb[0] << 24) | ((uint32_t)fb[1] << 16) |\
          ((uint32_t)fb[2] << 8) | (uint32_t)fb[3]) & TF_PARTIAL_PAYMENT))\
        NO("Partial payments not accepted");\
    uint8_t amt[48];\
    if (otxn_field(SBUF(amt), sfSendMax) != DOESNT_EXIST)\
        NO("SendMax not accepted. Send plain XAH");\
    if (otxn_field(SBUF(amt), sfDeliverMin) != DOESNT_EXIST)\
        NO("DeliverMin not accepted");\
    if (otxn_field(SBUF(amt), sfAmount) != 8 || (amt[0] & 0xC0) != 0x40)\
        NO("Native XAH only");\
    drops = (((uint64_t)amt[0] & 0x3FULL) << 56) | ((uint64_t)amt[1] << 48) |\
            ((uint64_t)amt[2] << 40) | ((uint64_t)amt[3] << 32) |\
            ((uint64_t)amt[4] << 24) | ((uint64_t)amt[5] << 16) |\
            ((uint64_t)amt[6] << 8) | (uint64_t)amt[7]; }

// Live network reserve from FeeSettings (slots 7..9).
// UInt32 fields first, then the *Drops amount fields, else fallback.
#define READ_FEES(rbase, rinc) uint64_t rbase = RESERVE_BASE, rinc = RESERVE_INC; {\
    uint8_t fk[34], fa[8];\
    if (util_keylet(SBUF(fk), KEYLET_FEES, 0, 0, 0, 0, 0, 0) == 34 && slot_set(SBUF(fk), 7) == 7)\
    {\
        if (slot_subfield(7, sfReserveBase, 8) == 8)\
        { int64_t v = slot(0, 0, 8); if (v > 0) rbase = (uint64_t)v; }\
        else if (slot_subfield(7, sfReserveBaseDrops, 8) == 8 && slot(SBUF(fa), 8) == 8 && (fa[0] & 0xC0) == 0x40)\
        { fa[0] &= 0x3F; rbase = be64(fa); }\
        if (slot_subfield(7, sfReserveIncrement, 9) == 9)\
        { int64_t v = slot(0, 0, 9); if (v > 0) rinc = (uint64_t)v; }\
        else if (slot_subfield(7, sfReserveIncrementDrops, 9) == 9 && slot(SBUF(fa), 9) == 9 && (fa[0] & 0xC0) == 0x40)\
        { fa[0] &= 0x3F; rinc = be64(fa); }\
    } }

// DAO account balance and owner count (slots 4..6)
#define READ_DAO_ACCOUNT(hook_acc, balance, owners) uint64_t balance = 0, owners = 0; {\
    uint8_t ka[34], bb[8];\
    if (util_keylet(SBUF(ka), KEYLET_ACCOUNT, (uint32_t)(hook_acc), 20, 0, 0, 0, 0) != 34 ||\
        slot_set(SBUF(ka), 4) != 4 ||\
        slot_subfield(4, sfBalance, 5) != 5 ||\
        slot(SBUF(bb), 5) != 8 ||\
        slot_subfield(4, sfOwnerCount, 6) != 6)\
        NO("Could not read DAO account");\
    if ((bb[0] & 0xC0) != 0x40) NO("Could not read DAO account");\
    bb[0] &= 0x3F;\
    balance = be64(bb);\
    int64_t ocv = slot(0, 0, 6);\
    if (ocv < 0) NO("Could not read DAO account");\
    owners = (uint64_t)ocv; }

// v0.1 (4.13): HookStateScale of the DAO account, read from slot 4
// after READ_DAO_ACCOUNT. Absent = 1.
#define READ_SCALE(scale) uint64_t scale = 1; {\
    if (slot_subfield(4, sfHookStateScale, 5) == 5) {\
        int64_t sv_ = slot(0, 0, 5);\
        if (sv_ > 1) scale = (uint64_t)sv_; } }

// v0.1: live cost of URITokens in flight. A bucket counts from its
// emit ledger L through L + URI_LIVE, in 64 bits. Absent = 0.
static inline __attribute__((always_inline)) uint64_t read_bif(uint8_t* acc)
{
    uint8_t rb[URI_BIF_SIZE];
    if (state_foreign((uint32_t)rb, URI_BIF_SIZE, (uint32_t)K_SUB_BIF, 32, (uint32_t)ZERO_NS, 32, (uint32_t)acc, 20) != URI_BIF_SIZE)
        return 0;
    uint64_t cur = (uint64_t)ledger_seq(), s = 0;
    for (int i = 0; GUARD(URI_RING), i < URI_RING; ++i)
    {
        uint64_t q = be32(rb + URI_BKT * i);
        if (q != 0 && cur >= q && cur <= q + URI_LIVE)
            s += be64(rb + URI_BKT * i + 12);
    }
    return s;
}

// Solvency guard for every hook that creates state: unlocked XAH
// (balance + incoming - DAO_LOCKED - DAO_PENDING) must cover the live
// reserve for the current entries, the new ones and STATE_SLACK.
// v0.1: each entry costs HookStateScale reserve units. RESERVE_CTX
// reads fees, balance, owner count and scale once per run, and
// REQUIRE_RESERVE uses them, so each extra call site stays small.
// Locked and pending XAH never back reserve.
// v0.1: RESERVE_CTX also reads DAO_LOCKED, DAO_PENDING and
// DAO_INFLIGHT once. infe_ is the number of slot 4 payouts in flight,
// 0 whenever nothing is pending.
// v0.1: bif_ is the live cost of URITokens in flight (READ_BIF).
#define RESERVE_CTX(hook_acc) READ_FEES(rb_, ri_); READ_DAO_ACCOUNT((hook_acc), bal_, oc_); READ_SCALE(sc_);\
    uint64_t lk_ = sget64(K_DAO_LOCKED, (hook_acc)), pd_ = sget64(K_DAO_PENDING, (hook_acc));\
    uint64_t infe_ = pd_ == 0 ? 0 : sget64(K_DAO_INFLIGHT, (hook_acc));\
    uint64_t bif_ = read_bif(hook_acc);

// FREE: XAH not locked, not pending and not needed as reserve
// for the owner count, new entries, STATE_SLACK and CBAK_SLACK per
// payout in flight. Saturates at 0. The one free-balance definition.
// v0.1: bf is the URIToken cost in flight, never free.
#define FREE_NEED(lk, pd, bf, rb, oc, sc, ri, infe, nw) ((lk) + (pd) + (bf) + (rb) +\
    ((oc) + ((uint64_t)(nw) + STATE_SLACK + CBAK_SLACK * (infe)) * (sc)) * (ri))
#define FREE_X(bal, lk, pd, bf, rb, oc, sc, ri, infe, nw, in) (((bal) + (uint64_t)(in) > FREE_NEED(lk, pd, bf, rb, oc, sc, ri, infe, nw)) ?\
    (bal) + (uint64_t)(in) - FREE_NEED(lk, pd, bf, rb, oc, sc, ri, infe, nw) : 0)
#define FREE(nw, in) FREE_X(bal_, lk_, pd_, bif_, rb_, oc_, sc_, ri_, infe_, (nw), (in))

// Every path that takes free money keeps FEE_FLOOR free
#define REQUIRE_RESERVE(hook_acc, new_entries, incoming) {\
    if (FREE((new_entries), (incoming)) < FEE_FLOOR)\
        NO("DAO reserve too low for new state. Send a TOPUP payment"); }

// Zero a 272-byte buffer with 34 volatile word stores (no memset import)
#define ZERO_PAY(b) {\
    volatile uint64_t* z = (volatile uint64_t*)(b);\
    z[0]=0; z[1]=0; z[2]=0; z[3]=0; z[4]=0; z[5]=0; z[6]=0; z[7]=0; z[8]=0; z[9]=0;\
    z[10]=0; z[11]=0; z[12]=0; z[13]=0; z[14]=0; z[15]=0; z[16]=0; z[17]=0; z[18]=0; z[19]=0;\
    z[20]=0; z[21]=0; z[22]=0; z[23]=0; z[24]=0; z[25]=0; z[26]=0; z[27]=0; z[28]=0; z[29]=0;\
    z[30]=0; z[31]=0; z[32]=0; z[33]=0; }

// Native XAH payment from the hook account, no tags. The whole
// buffer is zeroed first so no SigningPubKey byte is left unset.
#define DAO_PAYMENT(buf_out_master, drops_amount_raw, to_address, sizeout) {\
    ZERO_PAY(buf_out_master);\
    uint8_t* buf_out = (buf_out_master);\
    uint8_t acc[20];\
    uint64_t drops_amount = (drops_amount_raw);\
    uint32_t cls = (uint32_t)ledger_seq();\
    hook_account(SBUF(acc));\
    _01_02_ENCODE_TT(buf_out, ttPAYMENT);\
    _02_02_ENCODE_FLAGS(buf_out, tfCANONICAL);\
    _02_04_ENCODE_SEQUENCE(buf_out, 0);\
    _02_26_ENCODE_FLS(buf_out, cls + 1);\
    _02_27_ENCODE_LLS(buf_out, cls + DAO_LLS_OFFSET);\
    _06_01_ENCODE_DROPS_AMOUNT(buf_out, drops_amount);\
    uint8_t* fee_ptr = buf_out;\
    _06_08_ENCODE_DROPS_FEE(buf_out, 0);\
    _07_03_ENCODE_SIGNING_PUBKEY_NULL(buf_out);\
    _08_01_ENCODE_ACCOUNT_SRC(buf_out, acc);\
    _08_03_ENCODE_ACCOUNT_DST(buf_out, (to_address));\
    uint32_t remaining = DAO_PAY_SIZE - (uint32_t)(buf_out - (buf_out_master));\
    int64_t edlen = etxn_details((uint32_t)buf_out, remaining);\
    if (edlen <= 0) NO("Could not build emit details");\
    buf_out += edlen;\
    sizeout = (int)(buf_out - (buf_out_master));\
    int64_t pfee = etxn_fee_base((uint32_t)(buf_out_master), (uint32_t)sizeout);\
    if (pfee <= 0) NO("Could not price emit fee");\
    _06_08_ENCODE_DROPS_FEE(fee_ptr, pfee); }

// v0.1: subscription tiers and URITokens
#define YEAR_SECS 31536000ULL
#define SUB_CAP (2ULL * MAX_WINDOW)
#define SUB_PRICE_MAX 1844674407370955161ULL
#ifdef RWD_TEST_DUR_MIN
#define SUB_DUR_MIN 1ULL
#else
#define SUB_DUR_MIN 3600ULL
#endif
#define SUB_URI_MAX 233
#define URI_FEE_MAX 10000ULL
#define URI_TX_SIZE 600U
#define LSF_DISALLOW_REMIT 0x80000000ULL
#define URI_SKIP_MASK (LSF_DISALLOW_REMIT | LSF_DEPOSIT_AUTH | LSF_REQUIRE_DEST_TAG)
// Claim cooldown in ledgers, doubled per failed claim up to the shift cap
#ifdef RWD_TEST_DUE_WAIT
#define URI_DUE_WAIT 2ULL
#else
#define URI_DUE_WAIT 100ULL
#endif
#define URI_DUE_SHIFT_MAX 6
#define URI_DUE_SIZE 14
// Margin kept free above the reserve when the cbak writes a due record
#define URI_DUE_MARGIN FEE_FLOOR
SASSERT(sa_ring, URI_RING > URI_LIVE)
SASSERT(sa_bif, URI_BIF_SIZE == URI_RING * URI_BKT)
SASSERT(sa_year, YEAR_SECS == MAX_WINDOW)
SASSERT(sa_subcap, SUB_CAP == 63072000ULL)
SASSERT(sa_uribudget, SUB_URI_MAX + 23 <= 256)
SASSERT(sa_urifee, URI_FEE_MAX > 0)
SASSERT(sa_urimask, URI_SKIP_MASK == 0x81020000ULL)
SASSERT(sa_pricemax, SUB_PRICE_MAX == 0xFFFFFFFFFFFFFFFFULL / 10)
#ifdef RWD_TEST_DUR_MIN
#else
SASSERT(sa_durfloor, SUB_DUR_MIN >= 3600ULL && SUB_DUR_MIN <= MAX_DUR)
#endif

#endif
