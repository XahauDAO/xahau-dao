# Xahau DAO state reference (v0.1 build)

Author: @Handy_4ndy

Every value the seven hooks keep on the DAO host account, and how to read it from a client. The ABI manifests in `abi/` describe the same records in the XahauWin format. This file is the human version.

## 1. Where state lives

Hook state is stored under the host account in namespaces. The DAO uses up to 66 of the 256 the ledger allows:

| Namespace | Namespace ID (32 bytes, hex) | Holds |
|---|---|---|
| Main | `00` x 32 (64 zeros) | DAO settings, subscriptions, counters, locks, owed ledger, pending emit records, slot table |
| `RWD` | `525744` + 58 zeros (ASCII "RWD") | rewards settings, subscriber list, round record |
| `PRP00` to `PRP63` | ASCII "PRP" + two digits, zero padded, for example `PRP00` = `5052503030` + 54 zeros | one proposal per slot, all of its keys |

A proposal slot namespace exists only while it holds keys. The proposal with ID `n` lives in `PRP` + two digit (ID & 63).

Key layout: every key is 32 bytes, the name or tag first, zero padded on the right. Numbers are big endian. Accounts are the 20 byte AccountID.

## 2. How to read it

Two XRPL style requests work on Xahau:

```json
{ "command": "ledger_entry", "hook_state": { "account": "<host>", "key": "<64 hex>", "namespace_id": "<64 hex>" }, "ledger_index": "validated" }
```
Result: `node.HookStateData` (hex). A missing key returns `entryNotFound`.

```json
{ "command": "account_namespace", "account": "<host>", "namespace_id": "<64 hex>", "ledger_index": "validated" }
```
Result: `namespace_entries` (each with `HookStateKey` and `HookStateData`), follow `marker` for more. A namespace with no keys returns `namespaceNotFound`, which means empty.

Key builders (JavaScript, as used by the test suite):

```js
const hex = (s) => Buffer.from(s, 'latin1').toString('hex').toUpperCase();
const pad64 = (h) => (h + '0'.repeat(64)).slice(0, 64);
const u64 = (n) => BigInt(n).toString(16).toUpperCase().padStart(16, '0');
const acc = (a) => Buffer.from(decodeAccountID(a)).toString('hex').toUpperCase();
const MAIN = '0'.repeat(64);
const RWD_NS = pad64(hex('RWD'));
const nsOfId = (id) => pad64(hex('PRP' + String(Number(BigInt(id) & 63n)).padStart(2, '0')));
const mainKey = (name) => pad64(hex(name));              // DAO_LOCKED, SUB_PRICE ...
const subKey = (a) => pad64(hex('SUB:') + acc(a));        // subscription expiry
const propField = (id, tag) => pad64(u64(id) + '50' + hex(tag)); // tag AMT_ ST__ ... ('50' is 'P')
const propAcct = (t, id, a) => pad64(u64(id) + hex(t) + acc(a)); // t = S C V B
```

Decode numbers with `BigInt('0x' + data)`. Unix time to a date: `new Date(Number(v) * 1000)`.

## 3. Main namespace

| Key (ASCII name, zero padded) | Size | Meaning | Written by |
|---|---|---|---|
| `SUB_PRICE` | 8 | subscription price in drops | slot 1 SET_SUB |
| `SUB_DUR` | 8 | subscription length in seconds | slot 1 SET_SUB |
| `SUB_COUNT` | 8 | number of buys, renewals and issues (never decremented, not an active count) | slot 1 |
| `SUB_URI` | 1 to 233 | base URI of the URITokens sold (printable ASCII, no trailing slash). Absent = no URIToken with a sale | slot 1 SET_SUB |
| `SUB_M_CNT` | 8 | paid monthly sales (also NOURI sales). The URIToken serial is this value after the sale | slot 1 |
| `SUB_Y_CNT` | 8 | paid annual sales (also NOURI sales) | slot 1 |
| `SUB_BIF` | 160 | cost of URITokens in flight: 8 buckets of 20 bytes, bucket = ledger mod 8. Each bucket is ledger (4, big-endian), reserve base + reserve increment (8), cost still in flight in drops (8). Live from its ledger through ledger + 7. Every slot counts the live total as not free | slot 1 (sale and cbak) |
| `SUBDUE:` + 20 byte account + 5 zeros | 14 | a URIToken whose Remit failed: tier byte (109 m or 121 y), serial (8, big-endian), ledger written (4), failed claims so far (1). One per account. Deleted by URICLAIM | slot 1 cbak |
| `SUB:` + 20 byte account + 8 zeros | 8 | subscription expiry, Unix seconds. Value 1 = revoked. Active when greater than now | slot 1 |
| `DAO_THRESH` | 1 | default pass threshold | slot 1 SET_CFG |
| `DAO_CLMWIN` | 8 | default claim window, seconds | slot 1 SET_CFG |
| `DAO_MIN_STK` | 8 | minimum stake, drops | slot 1 SET_CFG |
| `DAO_MIN_DUR` | 8 | minimum proposal duration, seconds | slot 1 SET_CFG |
| `DAO_MIN_CLW` | 8 | minimum claim window, seconds | slot 1 SET_CFG |
| `DAO_SLOTMAX` | 1 | slots in use cap | slot 1 SET_CFG |
| `DAO_MAXCRE` | 1 | live proposals per creator cap | slot 1 SET_CFG |
| `DAO_GRACE` | 8 | escrow grace, seconds | slot 1 SET_CFG |
| `DAO_PAUSED` | 1 | present = new proposals are blocked | slot 1 PAUSE and UNPAUSE |
| `DAO_COUNT` | 8 | proposals created so far. New ID = (count + 1) << 6 + slot | slot 2 |
| `DAO_TOTAL` | 8 | lifetime XAH paid into proposals | slot 2 |
| `DAO_LOCKED` | 8 | XAH that is promised to someone: proposal pots, owed balances and the reward pool (`LEFT` + in-flight + `CARRY`) | slots 2, 4, 5, 6 |
| `DAO_PENDING` | 8 | gross amount of payouts emitted and not yet settled | slots 4, 5 |
| `DAO_INFLIGHT` | 8 | number of payouts in flight (slot 4 and slot 5 legs) | slots 4, 5 |
| `DAO_WDLAST` | 8 | time of the last successful admin WITHDRAW, unix seconds. Absent before the first. The next one is allowed at this time + 2592000 (`WD_PERIOD`). Written in the same tx as the WITHDRAW emit. A failed or stranded WITHDRAW restores the old value (kept in the E record id field, `wd_restore` in the cbak and RECOVER). Counted as a new entry by the reserve check | slot 4 |
| `DAO_OWED` | 8 | sum of all `OWE:` balances (part of `DAO_LOCKED`) | slots 4, 5 |
| `OWE:` + 20 byte account + 8 zeros | 8 | owed balance of one account | slots 4, 5 |
| `DAO_SLOTS` | 16 | bitmap of used slots (8 bytes) then retired slots (8 bytes), bit n = slot n | slots 2, 4, 5 |
| `SLOT` + 1 byte slot | 28 | proposal ID (8) + creator (20) of the proposal holding that slot | slot 2 |
| `CRT:` + 20 byte account + 8 zeros | 1 | live proposals of that creator | slots 2, 4, 5 |
| `E` + first 31 bytes of the emitted tx hash | 50 | pending payout record: kind (1), proposal ID (8), receiver (20), gross (8), fee (8), LastLedgerSequence (4), slot (1, `FF` for withdraw and owed pull). Kinds: 1 CLAIM, 2 REFUND, 3 WITHDRAW, 4 ADMREF, 5 OWED pull. For kind 3 the id field holds the previous `DAO_WDLAST` | slots 4, 5 (slot 5 writes kind 2 only) |

Missing numeric keys read as zero, and a missing setting means its default (section 6 of `ABI_REFERENCE.md`).

## 4. RWD namespace (rewards)

| Key | Size | Meaning | Written by |
|---|---|---|---|
| `CFG` | 32 | reward settings (below) | slot 1 SET_CFG |
| `LIST` | 8 | list length (4) + time of the last KICK (4, Ripple time) | slot 1 |
| `RND` | 144 | round and schedule record (below) | slot 6 only |
| `I` + 4 byte position + 27 zeros | 28 | subscriber account (20) + `SINCE` (8, Unix seconds the current unbroken subscription started) | slot 1 |
| `A` + 20 byte account + 11 zeros | 4 | the account's position in `I` | slot 1 |

An absent `CFG` means all defaults. A `CFG` or `RND` of any other length is treated as absent.

### CFG (32 bytes)

| Offset | Size | Field | Default |
|---|---|---|---|
| 0 | 1 | `KEEP`, percent kept by the DAO | 20 |
| 1 | 1 | `BATCH` | 50 |
| 2 | 1 | `HOLD` raw flag (1 = set, may have expired) | 0 |
| 3 | 1 | reserved, 0 | 0 |
| 4 | 4 | `GAP`, seconds | 10 |
| 8 | 4 | `BUFFER`, seconds | 21,600 |
| 12 | 4 | `HOLDAT`, Ripple time `HOLD` was set | 0 |
| 16 | 8 | `MIN`, minimum share in drops | 10,000 |
| 24 | 4 | `HOLDMAX`, seconds | 7,776,000 |
| 28 | 4 | `MINAGE`, seconds | 604,800 |

Effective hold (show this, not the raw byte): a hold is in force only while `HOLD` is 1 and `HOLDAT` is not 0 and now (Ripple time) is before `HOLDAT + HOLDMAX`. After that the byte still reads 1 and the hold is over.

### RND (144 bytes)

| Offset | Size | Field | Meaning |
|---|---|---|---|
| 0 | 1 | `ST` | 0 IDLE, 1 OPEN, 2 CLOSING, 3 COUNTING |
| 1 | 1 | `WAITS` | waits for money in a row |
| 2 | 1 | `TRIES` | claim emits since the reward time last moved |
| 3 | 1 | `CLST` | 0 nothing expected, 1 claim sent and a mint is expected, 2 opt-in claim sent |
| 4 | 4 | `RID` | rounds started |
| 8 | 4 | `N` | list length at the snapshot |
| 12 | 4 | `CUR` | cursor (count cursor while COUNTING, pay cursor while OPEN) |
| 16 | 8 | `T` | snapshot time, Unix |
| 24 | 8 | `SHARE` | drops per paid subscriber (0 until the count ends) |
| 32 | 8 | `POOL` | subscriber pool of this round (including carry) |
| 40 | 8 | `LEFT` | pool not yet handed to a payment (locked) |
| 48 | 8 | `INFA` | older in-flight bucket (locked) |
| 56 | 4 | `SEQA` | ledger of bucket A |
| 60 | 4 | `LASTRUN` | Ripple time of the last slot 6 run |
| 64 | 8 | `CARRY` | pool carried to the next round (locked) |
| 72 | 8 | `BUDGET` | cost allowance counter (not locked) |
| 80 | 4 | `PAID` | payments emitted this round |
| 84 | 4 | `SKIPN` | positions not active at pay time |
| 88 | 4 | `SKIPD` | counted subscribers whose share went to the DAO |
| 92 | 4 | `ACLAST` | Ripple time of the last ClaimReward emit |
| 96 | 8 | `INFB` | newer in-flight bucket (locked) |
| 104 | 4 | `SEQB` | ledger of bucket B |
| 108 | 4 | `ACTIVE` | positions active at the snapshot (the count result) |
| 112 | 8 | `CLFEE` | fee of the last ClaimReward, kept by the DAO |
| 120 | 4 | `MISSED` | rewards that landed but could not be split |
| 124 | 4 | reward share fence, high word (v0.1) | little-endian u32, grows by the DAO share of each good mint |
| 128 | 8 | `TA` | eligibility cut-off: snapshot time minus `MINAGE`, Unix |
| 136 | 4 | `RTCL` | RewardTime seen when the last claim was emitted |
| 140 | 4 | reward share fence, low word (v0.1) | little-endian u32. Fence = high << 32 + low, drops |

Reward money held by slot 6 in `DAO_LOCKED` = `LEFT + INFA + INFB + CARRY`.

## 5. Proposal namespace `PRPnn`

Proposal field keys: `ID (8) + 'P' + tag (4 ASCII) + 19 zeros`. Account keys: `ID (8) + tag (1 ASCII) + account (20) + 3 zeros`.

| Tag | Size | Meaning | Written by |
|---|---|---|---|
| `AMT_` | 8 | XAH left in the proposal pot | slots 2, 4, 5 |
| `CRE_` | 20 | creator | slot 2 |
| `TSK_` | 1 to 256 | task text | slot 2 |
| `DLN_` | 8 | deadline, Unix | slot 2 |
| `CLW_` | 8 | claim window, seconds (locked at creation) | slot 2 |
| `THR_` | 1 | pass threshold (locked at creation) | slot 2 |
| `OPN_` | 1 | open to outside funding | slot 2 |
| `CNC_` | 1 | creator may cancel | slot 2 |
| `IDX0` | 20 to 240 | v0.1 funder index page 0: up to 12 funder AccountIDs, 20 bytes each, in join order. Written at create (the creator) | slots 2, deleted by 4, 5 |
| `IDX1` | 20 to 240 | funder index page 1 (13th to 24th funder). Written when the 13th funder joins | slot 2, deleted by 4, 5 |
| `IDX2` | 20 to 120 | funder index page 2 (25th to 30th funder). Written when the 25th funder joins | slot 2, deleted by 4, 5 |
| `ST__` | 1 | status: 0 open, 1 approved, 2 paid, 3 canceled, 4 frozen by an admin refund | slots 2, 3, 4 |
| `CLMC` | 8 | claim count | slot 3 |
| `VOTW` | 8 | total voted weight, drops | slot 3 |
| `WIN_` | 20 | approved winner | slot 3 |
| `CDL_` | 8 | claim deadline, Unix | slots 3, 4 |
| `PAY_` | 8 | amount the winner may claim (the stakes that voted for the winner) | slots 3, 4 |
| `PND_` | 8 | payouts in flight for this proposal | slots 4, 5 |
| `FAIL` | 8 | receiver-caused failed claim payouts | slot 4 |
| `S` + account | 8 | a funder's stake (this is also the vote weight) | slots 2, 4, 5 |
| `C` + account | 1 to 256 | a claimant's proof text | slot 3 |
| `V` + account | 8 | vote weight on that claimant | slot 3 |
| `B` + account | 29 | voter receipt: claimant (20) + weight (8) + changed flag (1). A 28 byte receipt (no flag) is read as flag 0 | slots 3, 4, 5 (deleted) |

Deposit and reserve counts (`dao_common.h` 32-33, `dao_propose.c` 219-258): a create writes 13 keys (9 proposal fields `AMT_ CRE_ TSK_ DLN_ CLW_ THR_ OPN_ CNC_ ST__`, the creator `S`, `SLOT`, `CRT:` and `IDX0`) and keeps a deposit of `CREATE_DEP_KEYS` = 13 entries x scale x reserve increment. A first co-fund writes `S` (1 entry, `FUND_DEP_KEYS`) plus a new index page for the 13th and 25th funder (2 entries). The retire sequence deletes up to 19 proposal fields (`PROPOSAL_KEYS` 19: `ST__ TSK_ DLN_ CNC_ OPN_ THR_ CLW_ CLMC VOTW WIN_ CDL_ PAY_ PND_ FAIL IDX0 IDX1 IDX2 AMT_ CRE_`). Funder index pages are plain concatenated AccountIDs, so a client can read them with one `ledger_entry` per page.

Status guide for a UI:

| `ST__` | Meaning | What members can do |
|---|---|---|
| 0, before `DLN_` | open | fund, submit, vote, cancel (if allowed) |
| 0, after `DLN_` | expired without passing | funders REFUND |
| 1, before `CDL_` | approved | the winner CLAIMs. Funders who did not back the winner REFUND |
| 1, after `CDL_` | winner missed the window | everyone REFUNDs |
| 2 | paid | funders who did not back the winner REFUND |
| 3 | canceled | funders REFUND |
| 4 | admin refund in progress | funders get refunds from the admin or by REFUND |

## 6. Listing everything for a front end

1. Read `DAO_SLOTS` (main). The first 8 bytes are the used bitmap, the next 8 the retired bitmap. Slots with the used bit set and the retired bit clear hold live proposals.
2. For each such slot n, call `account_namespace` for `PRPnn`. Group the entries by the first 8 bytes of the key (the proposal ID).
3. Read `DAO_COUNT`, `DAO_LOCKED` and the settings for the dashboard.
4. For rewards, read `CFG`, `LIST` and `RND` from the `RWD` namespace.
5. For a member, read `SUB:<account>` (main), `OWE:<account>` (main) and `S`/`V`/`B` keys of each proposal.


