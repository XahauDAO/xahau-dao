# Cron and rewards lifecycle (slot 6, v0.1 build)

Author: @Handy_4ndy

Slot 6 (`dao_autoclaim`) claims the Xahau Balance Adjustment reward for the DAO host every month and shares it. The DAO keeps 20 percent by default (`RWD_KEEP`) and 80 percent goes to subscribers in equal shares. The subscriber list is kept by slot 1 and has no cap. This file explains the full cycle so a front end can show it and a bystander knows when to send `KICK` or `UNLIST`.

## 1. The parts

| Part | Job |
|---|---|
| Slot 1 | keeps the subscriber list (`RWD` namespace: `LIST`, `I`, `A`) and the reward settings (`CFG`). Handles `UNLIST` and `KICK` |
| Slot 6 | runs only on two pseudo transactions: `Cron` (type 92) and `GenesisMint` (type 96). It never sees a member Payment or Invoke. It writes the round record `RND` |
| Cron object | one per account. Every `CronSet` replaces it, so slot 6 is state driven: whatever fires, it reads `RND` and does the next step |
| Genesis account | `rHb9CJAWyB4rj91VRWn96DkukG4bwdtyTh` sends the reward as a `GenesisMint` after a `ClaimReward` |
| Host flag | the host needs `lsfTshCollect` (AccountSet `SetFlag` 11) so the weak GenesisMint call reaches slot 6. Without it no reward is seen |

Slot 6 is installed with `Flags` 5 (override + collect). The router never runs on Cron.

## 2. One month

Round states in `RND.ST`: 0 IDLE, 1 OPEN, 2 CLOSING, 3 COUNTING.

1. Claim. The Cron fires at the last reward time + 2,600,000 s + `RWD_BUFFER` (6 hours by default). Slot 6 is IDLE and the claim is due, so it emits a `ClaimReward` (issuer genesis) and a retry `CronSet` 3 hours later in case the claim fails. Message `AutoClaim: reward claimed, next run armed`.
2. The reward lands. About one to five ledgers later genesis sends a `GenesisMint`. Slot 6 reads its own amount R, checks it (positive native amount, not zero, within bounds, backed by the free balance) and takes the snapshot: time T, list length N, and the age cut-off TA = T - `RWD_MINAGE`.
3. Split. The claim fee is kept by the DAO. The rest is split 80 and 20 (`RWD_KEEP`). The subscriber part D, plus any carried money, becomes the pool P and is locked in `DAO_LOCKED`. Rounding favours the DAO. Message `Rewards: reward received. Counting active subscribers`.
4. Count. Each Cron firing reads the next `RWD_BATCH` positions (10 to 50) and counts the ACTIVE ones: subscription started at or before TA (so it is at least 7 days old by default) and still valid at T. Message `Rewards: counting subscribers`. When all N positions are read the share is fixed as SHARE = P / ACTIVE. Equal shares, so lapsed list entries never dilute active members. Message `Rewards round opened`.
5. Pay. Each firing pays the next batch: one `Payment` of exactly SHARE per active subscriber (the subscriber pays nothing, the legs are paid from the DAO's 20 percent). Message `Rewards batch paid`. A position that is no longer active at pay time is skipped. A subscriber whose account cannot receive (a hook on Payment, DepositAuth, required destination tag, deleted account) is skipped and the share stays with the DAO.
6. Close. After the last batch one more firing waits for the last legs to settle (7 ledgers), moves shares of counted people who lapsed before their batch to CARRY, releases the dust (what is left after equal division) to the DAO, goes IDLE and arms the next monthly claim. Message `Rewards round closed. ...`.

The whole cycle for 50 subscribers uses about 5 slot 6 runs. The cost to the host (estimate from the spec): about 0.12 XAH a month at 50 subscribers, 0.43 at 256 and 1.38 at 1,000. These are estimates at base fee 10, not measured monthly bills.

## 3. Who counts and who is paid

A list position is paid only if all of these are true:

- `SINCE` (when the current unbroken subscription started) is at or before TA. A new subscriber waits for the next round when `RWD_MINAGE` is 7 days.
- The subscription expiry is later than T (the snapshot) and still in the future when the batch is paid.
- The account can receive a plain Payment.

Renewal grace. A subscription renewed within 3 days (259,200 s, inclusive) after expiry keeps its `SINCE` and the new period starts at the old expiry. After 3 days a renewal resets `SINCE` to now. A subscription revoked by the admin (expiry value 1) is never inside the grace. If a round is open and the lapse began at or before T, the grace is not applied, so nobody can become eligible for a snapshot after the fact.

| Case | `SINCE` after | New expiry |
|---|---|---|
| New subscriber | now | now + period |
| Renewal while active | unchanged | old expiry + period |
| Renewal 0 to 3 days after expiry, no conflicting round | unchanged | old expiry + period |
| Renewal after 3 days | now | now + period |
| Renewal after REVOKE or ISSUE after REVOKE | now | now + period |

## 4. Where money goes when it does not pay out

| Situation | Result |
|---|---|
| Nobody listed (N = 0) | the whole reward carries. Message `Rewards: no subscribers. Reward carried to the next round` |
| Nobody active at the snapshot | the pool carries. `Rewards: no active subscribers. Reward carried to the next round` |
| Share under `RWD_MIN` (0.01 XAH default) | the pool carries. `Rewards: share is below the minimum. Reward carried to the next round` |
| `RWD_HOLD` is set (in force) | the reward carries, or an open round is carried. `Rewards are on hold. ...` |
| Another round is still open when a reward lands | the reward carries. `Rewards: a round is still open. Reward carried to the next round` |
| DAO part cannot cover the round costs | the reward carries. `Rewards: the DAO part does not cover the round costs. Reward carried to the next round` |
| Amount cannot be read or fails the checks | the DAO keeps it and `MISSED` goes up. `Rewards: reward amount could not be read. Reward kept by the DAO` |
| Counted subscriber lapsed before their batch | their share moves to CARRY at close |
| Subscriber cannot receive | share stays with the DAO |
| Dust (division remainder) | stays with the DAO |

`CARRY` is locked and only ever goes to subscribers through a later round. It cannot be withdrawn by the admin. The free part of a reward (the claim fee and rounding) is ordinary free balance, so the admin WITHDRAW limits apply to it: at most 20 percent of the free balance, once every 30 days. `RWD_HOLD` carries reward rounds forward. Held rewards stay locked for subscribers and the admin cannot withdraw them. The hold ends by itself after `RWD_HOLDMAX` (90 days by default, up to 365), so a lost admin key cannot freeze carried money forever. Each new `RWD_HOLD` = 1 from the admin restarts that timer, so the admin can keep a hold in place for as long as it keeps renewing it. The hold is meant only for a major fault in the rewards system. It is not expected to be used.

## 5. Money gate and the stop

Every Cron the hook arms goes through one money gate. The free balance (balance minus locked money, pending payouts, reserve and spare entries) must pay the next firing, and while a round is open it must also keep the fee floor (`FEE_FLOOR`, 150,000 drops) after each firing. Slot 6 never pays fees or reserve from locked money.

If the gate fails the DAO waits (for a batch it cannot afford yet: 1 hour, then 2, 4, 8 and 16, and after 5 waits the round is carried) or, when not even the next firing can be paid, the schedule stops. Message: `Rewards: DAO balance too low. Schedule stopped. Top up the DAO and send KICK`.

To recover, top up the DAO (a `TOPUP` Payment) and send `KICK`. KICK is accepted only when there is no Cron or it is overdue by `RWD_GAP` + 1,800 s, at most once an hour, and it needs 85,576 drops free (`KICK_IDLE_NEED`, no round open) or 150,076 drops (`KICK_OPEN_NEED`, round open). It does not pay anyone itself. It restarts the Cron so slot 6 continues where `RND` says.

## 6. Things a front end can show

From `RND`, `CFG`, `LIST` and the host balance (see `STATE_REFERENCE.md`):

| Item | How |
|---|---|
| Round state | `RND.ST` (IDLE, COUNTING, OPEN, CLOSING) |
| Progress | `CUR / N` while counting or paying, `PAID` and `ACTIVE` |
| Share per subscriber | `RND.SHARE` (drops) once OPEN |
| Pool and carry | `RND.POOL`, `RND.CARRY` |
| Next claim time | last reward time (host `RewardTime` from `account_info`) + 2,600,000 + `CFG.BUFFER` |
| Is the schedule alive | `account_objects` type `cron` lists one object. If none and `RND.ST` is not IDLE, or the Cron is overdue, show a KICK button |
| Hold status | in force only while `HOLD` = 1 and `HOLDAT` not 0 and now < `HOLDAT + HOLDMAX` |
| A member's eligibility | their `I` record `SINCE` against `RND.TA` and their `SUB:` expiry against `RND.T` |
| Reward payments to a member | Payments from the host with amount `SHARE` (account history) |

## 7. Notes

- Rewards are earned on the whole host balance, including locked proposal stakes. The 80 percent goes to subscribers, not to proposal funders.

## 8. Operator notes

- A DAO whose balance is below its account reserve gets no AutoClaim runs at all. xahaud skips a weak (collect)
  hook chain when the hook fee plus the reserve is more than the balance. The Cron still fires, but slot 6 does not
  run and writes nothing.
- When that happens long enough, the slot 6 Cron uses up its repeat count and the schedule is dead. It does not
  come back by itself. Send a `TOPUP` and then `KICK`. A front end should warn when FREE is near zero and when the
  host has no Cron object.
- A proposal create adds 13 state entries (2.6 XAH of owner reserve at a 0.2 XAH increment). The create deposit
  (13 entries x scale x increment) covers it, but a DAO with no free reserve refuses the create with "DAO reserve too low for new state. Send a TOPUP payment".
