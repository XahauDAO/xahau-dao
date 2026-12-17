# Xahau DAO integration reference (v0.1 build)

Author: @Handy_4ndy

This is the reference for anyone who builds a client, a web app or a bot on the Xahau DAO hook chain. It lists every action a member, a creator, a claimant, the admin or any bystander can send, with the transaction type, the exact HookParameters, the amounts, the result strings and the state that changes. Messages are checked against the C sources.

Related files:
- `INSTALL.md` covers installing the seven hooks.
- `STATE_REFERENCE.md` lists every state key and record layout.
- `REWARDS.md` explains the Cron and rewards lifecycle.
- `MESSAGES.md` lists every result string.

Status: v0.1 is installed on Xahau Testnet (`wss://xahau-test.net`, NetworkID 21338). See `DEPLOYMENT.md`.

## 1. Conventions

### 1.1 Networks and the host account

- Testnet: `wss://xahau-test.net`, NetworkID `21338`. Put `NetworkID: 21338` in every transaction.
- The DAO host is the account that carries the seven hooks. Every member transaction is sent to the host. For a Payment, `Destination` is the host. For an Invoke, `Destination` is the host too, because that is how the chain is targeted.
- Slot order on the host: 0 router, 1 subscription, 2 propose, 3 vote, 4 payout, 5 refund, 6 autoclaim. Slot 5 runs on every Invoke after the routed hook. Slot 6 never sees a member transaction (it runs only on Cron and GenesisMint).

### 1.2 HookParameters encoding

Every parameter is a name and a value, both as uppercase hex without `0x`.

```json
{ "HookParameter": { "HookParameterName": "<ASCII name as hex>", "HookParameterValue": "<value as hex>" } }
```

- Names are plain ASCII, for example `ACT` = `414354`, `ID` = `4944`.
- The value of `ACT` is the ASCII action name as hex, exact length, no trailing zero byte. `CLAIM` and `CLAIM\0` are different and the second is refused.
- Numbers (`PRICE`, `DUR`, `AMOUNT`, `ID`, `CLAIM_WIN`, all `RWD_` times) are 8 bytes, big endian. 5 XAH = 5,000,000 drops = `00000000004C4B40`.
- One byte values (`THRESH`, `CANCEL`, `OPEN`, `CHG`, `SLOT`, `MAX_SLOTS`, `MAX_PER_CREATOR`, `RWD_KEEP`, `RWD_BATCH`, `RWD_HOLD`) are 2 hex characters.
- Accounts (`ACC`, `DEST`, `TARGET`, `ADMIN`) are the 20 byte AccountID, 40 hex characters. Convert an r-address with `decodeAccountID`.
- An empty (zero length) value is treated by the ledger as "parameter not present".
- A value with the wrong length is refused with a message that names the parameter, for example `ACC param is missing or is not 20 bytes`.

### 1.3 Proposal IDs

A proposal ID is 8 bytes: `(creation count << 6) | slot`. The first proposal on a fresh host is `64` (`0000000000000040`), the second is `129` (count 2, slot 1), and so on. The low 6 bits are the slot and name the state namespace `PRPnn` where the proposal lives (nn = ID & 63, two digits). The create accept returns the new ID in `HookReturnCode`.

### 1.4 Reading a result

The hook chain runs several hooks per transaction. The router runs first and accepts with `Routed to ...`, then the hook that does the work runs. In v0.1 slot 5 (HookHash `99206CD2FE140E8F2DEEC93B810D26750F6BA413411E979590E159DEBF2D0DA9`) runs after it on every Invoke and adds its own entry (`Refund: nothing to do` or `Refunds done ...`). The user-facing result is therefore the LAST entry of `meta.HookExecutions` that is not slot 5. Only for `REFALL` is the slot 5 entry the result. Identify slot 5 by its HookHash.

- Accept: engine result `tesSUCCESS`, `HookResult` 3 (accept, xahaud ExitType ACCEPT; a rollback is 2), `HookReturnString` is the accept message.
- Reject: engine result `tecHOOK_REJECTED`, the failing hook returns a reject message and the whole transaction is rolled back. The fee is still charged.
- `HookReturnString` is hex. Decode it as ASCII and drop trailing zero bytes.
- `HookReturnCode` is a 64 bit hex string. On create it is the proposal ID. On other accepts it is the source line of the accept call and has no meaning for a client.
- A payout (CLAIM, REFUND, WITHDRAW, ADMREF, OWED) is a two step flow. The Invoke accepts with `... emitted`, then the host's emitted Payment lands one or two ledgers later and the callback settles it. A client should watch the host account for the emitted Payment.

### 1.5 Time and money

- Unix time used by all hooks is `ledger_last_time() + 946684800`. Ripple time is the ledger close time. Cron and RewardTime use Ripple time. Subscription expiry, proposal deadlines and `SINCE` use Unix time.
- Amounts are native XAH in drops (1 XAH = 1,000,000). The hooks refuse issued currencies, `tfPartialPayment`, `SendMax` and `DeliverMin` (`Native XAH only`, `Partial payments not accepted`, `SendMax not accepted. Send plain XAH`, `DeliverMin not accepted`).
- Incoming Payments must be addressed to the host (`Payment is not addressed to the DAO`).

### 1.6 Fees a client should expect (v0.1 build)

Do not hard-code fees. Price every transaction with the `fee` RPC on the signed blob and use `base_fee + 20% + 10 drops`.

| Transaction | Why |
|---|---|
| Any Invoke | every Invoke pays the worst case of all Invoke-hooked slots (0, 1, 3, 4, 5) |
| Payment to the host (buy, create, fund, TOPUP) | slots 0, 1 and 2 are hooked on Payment. Slot 5 is Invoke only, so a Payment skips it |
| Payout emit fee | taken out of the paid amount, includes the callback worst case. Read it from the emitted transaction |

### 1.7 Who may send what, and the subscription rule

The router checks `SUB:<sender>` (expiry in the future) before these actions only:

| Needs an active subscription | Does not |
|---|---|
| Payment with `TASK` (create) or `ID` (fund) | buy or renew, TOPUP |
| `SUBMIT` (new claim or proof edit) | `VOTE`, `CANCEL`, `STRIKE` (stake or creator backed) |
| | `CLAIM`, `REFUND`, `REFALL`, `ADMREF`, `ESCROW`, `OWED`, `WITHDRAW`, `RECOVER`, `PRUNE`, `SLOTFIX` |
| | `CHECK`, `UNLIST`, `KICK`, `URICLAIM`, `PAUSE`, `UNPAUSE`, `SET_SUB`, `SET_CFG`, `ISSUE`, `REVOKE` |

A lapsed subscription therefore never traps money. Refunds, claims and votes on an existing stake keep working.

## 2. Action matrix

| Action | Tx type | Sender | Route (slot) | Section |
|---|---|---|---|---|
| Buy or renew a subscription | Payment | anyone | 1 | 3.1 |
| TOPUP | Payment + `TOPUP` | anyone | 1 | 3.2 |
| Create a proposal | Payment + `TASK` | subscriber | 2 | 3.3 |
| Fund a proposal | Payment + `ID` | subscriber | 2 | 3.4 |
| CHECK | Invoke | anyone | 1 | 4.1 |
| SUBMIT | Invoke | subscriber without a stake | 3 | 4.2 |
| VOTE, VOTE + CHG | Invoke | funder | 3 | 4.3 |
| CANCEL | Invoke | creator | 3 | 4.4 |
| STRIKE | Invoke | creator | 3 | 4.5 |
| CLAIM | Invoke | approved winner | 4 and 5 | 4.6 |
| REFUND | Invoke | funder | 4 and 5 | 4.7 |
| ESCROW | Invoke | anyone | 4 | 4.8 |
| OWED | Invoke | owner of an owed balance | 4 | 4.9 |
| RECOVER | Invoke | anyone | 4 | 4.10 |
| PRUNE (P2 to P4) | Invoke | anyone | 4 | 4.11 |
| REFALL | Invoke | anyone | 5 only | 4.14 |
| UNLIST | Invoke | anyone | 1 | 4.12 |
| KICK | Invoke | anyone | 1 | 4.13 |
| URICLAIM | Invoke | buyer with a due URIToken | 1 | 4.15 |
| SET_SUB, SET_CFG | Invoke | admin | 1 | 5.1, 5.2 |
| ISSUE, REVOKE | Invoke | admin | 1 | 5.3 |
| PAUSE, UNPAUSE | Invoke | admin | 1 | 5.4 |
| WITHDRAW | Invoke | admin | 4 | 5.5 |
| ADMREF | Invoke | admin | 4 and 5 | 5.6 |
| SLOTFIX | Invoke | admin | 4 | 5.7 |
| PRUNE P5 (raw keys) | Invoke | admin | 4 | 5.8 |

Any other `ACT` gets `Unknown DAO action` from the router.

## 3. Payments to the host

### 3.1 Buy or renew a subscription

- Tx: Payment, `Destination` = host, `Amount` = exactly `SUB_PRICE` (monthly) or exactly 10 x `SUB_PRICE` (annual, adds one year). Optional HookParameter `NOURI` (`4E4F555249`) with the value `01` (1 byte) to subscribe without a URIToken.
- Accept: `DAO subscription activated` (new), `DAO subscription renewed` (renewal). With `NOURI` and a base URI set: `DAO subscription activated. No URIToken sent as requested` or `DAO subscription renewed. No URIToken sent as requested`. The code is not used by clients.
- Effect: `SUB:<sender>` = expiry. A new or lapsed subscription starts at now + `SUB_DUR` (annual: now + 1 year). An active renewal extends from the current expiry. The expiry never goes past now + 2 years.
- Late renewal grace: a subscription renewed within 3 days (259,200 s) after it expired keeps its list age (`SINCE`) and starts the new period at the OLD expiry (old expiry + the period). Beyond 3 days it counts as a new subscription (now + the period, `SINCE` = now). `REWARDS.md` section 3 has the table.
- URIToken: with a base URI set and no `NOURI`, the sale also emits one Remit that mints a URIToken for the buyer. If it cannot be sent, the payment is refused. See the v0.1 section.
- Rejects: `Subscription sales are not set up` (no `SUB_PRICE` or `SUB_DUR` yet), `Payment must match subscription price`, `Subscription would go past the 2 year cap`, `NOURI must be 1 byte with value 1`, `A URIToken is due for this account. Claim it with URICLAIM or add NOURI`, `This account is not eligible for a URIToken. Clear the flag or add NOURI to subscribe without one`, `Could not prepare the subscription URIToken. Payment refused`, `URIToken fee for this account is above the limit. Payment refused`, `Subscription price does not cover the URIToken cost. Contact the DAO admin`, `DAO balance too low to send the subscription URIToken. Send a TOPUP payment`, `Subscriber list is out of step. Contact the DAO admin`, `Subscriber list record is missing. Contact the DAO admin`, `Could not save subscriber list`, `Could not save subscription`, `Could not save subscription count`, `Could not save subscription counter`, `Could not save URIToken in flight. Payment refused`, `Could not send the subscription URIToken. Payment refused`, `DAO reserve too low for new state. Send a TOPUP payment` (the new subscriber needs 2 or 3 more state entries for the rewards list).
- Rewards: every new subscriber is appended to the rewards list (`I` and `A` records in the `RWD` namespace).

### 3.2 TOPUP

- Tx: Payment, `Destination` = host, any amount above zero, HookParameter `TOPUP` (`544F505550`) with any non-empty value (for example `01`). Never together with `TASK` or `ID` (`Pass TOPUP alone, without TASK or ID`).
- Accept: `DAO topped up`.
- Effect: only the account balance rises. The amount is not stake and is never refunded. It counts as free balance: it backs reserve and fees, and the admin can take at most 20 percent of the free balance per WITHDRAW, once every 30 days (section 5.5).
- Reject: `Amount must be above zero`.

### 3.3 Create a proposal

- Tx: Payment, `Destination` = host, `Amount` = stake + state deposit, with these HookParameters:

| Name | Size | Required | Meaning |
|---|---|---|---|
| `TASK` | 1 to 256 bytes | yes | the task text or reference |
| `DUR` | 8 bytes, seconds | yes | time until the deadline. From `DAO_MIN_DUR` (default 3600) to 1 year (31,536,000) |
| `CANCEL` | 1 byte, 0 or 1 | no, default 0 | creator may cancel while votes are under 10 percent |
| `OPEN` | 1 byte, 0 or 1 | no, default 1 | others may co-fund |
| `THRESH` | 1 byte, 10 to 100 | no, default `DAO_THRESH` else 51 | pass threshold, percent of the pot |
| `CLAIM_WIN` | 8 bytes, seconds | no, default `DAO_CLMWIN` else 604,800 | how long the winner has to claim. From `DAO_MIN_CLW` (default 86,400) to 1 year |

- Amount: `DAO_MIN_STK` (default 1,000,000 drops) plus the state deposit of 13 entries (`CREATE_DEP_KEYS`) x `HookStateScale` x reserve increment. At scale 1 and a 0.2 XAH increment the deposit is 2.6 XAH, so the smallest create is 3.6 XAH. Read the live increment from FeeSettings. The deposit is not refunded and stays as reserve. Only the stake counts as vote weight and as refundable money.
- Accept: `Proposal created. Cancelable 0. Open 1` (the two digits echo the flags). `HookReturnCode` = the new proposal ID.
- Check order and rejects: `Amount below DAO minimum stake`, `Pass TASK or ID, not both`, `New proposals are paused by the admin`, `You already have the maximum number of live proposals. Wait for one of them to finish` (cap `DAO_MAXCRE`, default 3), `All proposal slots are in use or waiting for cleanup. Run PRUNE on a finished proposal to free one` (cap `DAO_SLOTMAX`, default 50, at most 64), `TASK must be 1 to 256 bytes`, `DUR param is missing or is not 8 bytes`, `DUR must be 8 bytes from 1 second to 1 year`, `DUR is below the DAO minimum duration (DAO_MIN_DUR)`, `CANCEL must be 0 or 1`, `OPEN must be 0 or 1`, `THRESH must be 1 byte from 10 to 100`, `CLAIM_WIN must be 8 bytes from 1 second to 1 year`, `Claim window is below the DAO minimum (DAO_MIN_CLW)`, `Create needs DAO minimum stake plus a state deposit of 13 state entries`, `DAO reserve too low for new state. Send a TOPUP payment`, `Could not save proposal state`, `Active DAO subscription required` (from the router).
- Effect: the threshold, claim window and flags are locked into the proposal at creation. Later `SET_CFG` changes do not move them.

### 3.4 Fund a proposal

- Tx: Payment, `Destination` = host, HookParameter `ID` (8 bytes). The sender must have an active subscription.
- Amount: a first stake needs `DAO_MIN_STK` plus a state deposit of 1 entry x `HookStateScale` x reserve increment (0.2 XAH at scale 1). A top-up by an existing funder needs `DAO_MIN_STK` and keeps no deposit.
- Accept: `Funding added to proposal`, `HookReturnCode` = the ID.
- Rejects: `ID param is missing or is not 8 bytes`, `ID must be greater than zero`, `Proposal not found`, `Proposal ID does not match the slot`, `Proposal record is incomplete`, `Proposal is not open`, `Proposal deadline has passed`, `Proposal is closed to outside funding` (OPEN = 0 and the sender is not the creator), `Funding closed once votes reach 10 percent of the proposal funding`, `Claimants cannot fund this proposal`, `Voters cannot add stake after voting`, `First stake needs DAO minimum stake plus a state deposit of 1 state entry`, `Amount below DAO minimum stake`, `Amount overflow`, `DAO reserve too low for new state. Send a TOPUP payment`.
- v0.1: a proposal takes at most 30 funders. A new funder past 30 gets `This proposal already has 30 funders. Existing funders can still add to their stake`. The 13th and 25th funder open a new funder list page and keep a 2 entry deposit (`First stake needs DAO minimum stake plus a state deposit of 2 state entries`). `Could not save the funder list` is a write failure.
- Funding stays allowed while the DAO is paused. Funding is "adding XAH weight" and every funder's stake is also their vote weight.

## 4. Invoke actions open to members and bystanders

Every Invoke has `HookParameter ACT` and the others listed. All go to the host.

### 4.1 CHECK

- Params: `ACC` 20 bytes. Sender: anyone, no subscription needed.
- Accept: `Subscription active` or `Subscription inactive`. Read-only, but it still pays the Invoke fee. A front end should read `SUB:<account>` from state instead.

### 4.2 SUBMIT (claim a proposal)

- Params: `ID` 8 bytes, `PROOF` 1 to 256 bytes (optional, a missing proof is stored as the single byte `01`).
- Sender: a subscriber who has no stake on this proposal (funders and the creator cannot claim). Claimant must be payable and hook free.
- Accept: `Claim submitted`.
- Effect: writes the claim record `C` and raises `CLMC` (at most 32 claims per proposal). The same account can edit its proof while its claim has zero votes.
- Rejects: `Active DAO subscription required`, `Unknown DAO action`, `Proposal not found`, `Proposal ID does not match the slot`, `Proposal record is incomplete`, `Proposal is not open`, `Proposal deadline has passed`, `Contributors cannot claim this proposal`, `Cannot edit claim after votes exist`, `PROOF must be 1 to 256 bytes`, `Claim limit reached for this proposal (max 32 claims)`, `Account has DepositAuth set. Payout would fail`, `Account has RequireDestTag set. Payout would fail`, `Account has hooks installed. Payout could fail`, `Could not load account`, `DAO reserve too low for new state. Send a TOPUP payment`.

### 4.3 VOTE and VOTE with CHG

- Params: `ID` 8 bytes, `DEST` 20 bytes (the claimant), `CHG` 1 byte = `01` (optional).
- Sender: a funder of this proposal. No subscription needed. The vote uses the funder's FULL stake. Votes cannot be split and a funder cannot vote for their own claim.
- Plain vote accept: `Vote recorded`, or `Vote passed. Winner can now claim` when the claimant reaches the threshold (`V * 100 >= AMT_ * THR_`). A pass sets status 1 (approved), `WIN_`, `CDL_` = now + claim window and `PAY_` = the stakes that voted for the winner.
- Change (CHG=1): moves the funder's whole weight to another claimant, once per funder per proposal, only while the proposal is open and before the deadline. Accept: `Vote changed` or `Vote changed. Winner can now claim`.
- Rejects: `DEST param is missing or is not 20 bytes`, `Cannot vote for your own claim`, `No claim found for candidate`, `No XAH stake on this proposal`, `Already voted for another claimant`, `Already voted with full stake`, `CHG param must be 1 byte equal to 1`, `No earlier vote to change. Vote first`, `You have already changed your vote on this proposal`, `Already voting for this claimant`, `Vote receipt does not match your stake`, `Vote receipt has a bad length`, `Vote totals out of balance`, `Proposal is not open`, `Proposal deadline has passed`, `Could not save vote`, `Could not save vote result`.
- Effect on funding: once voted weight (`VOTW`) reaches 10 percent of the pot, funding and CANCEL are frozen.

### 4.4 CANCEL

- Params: `ID`. Sender: the creator. Needs the proposal created with `CANCEL=1`, status open, and votes under 10 percent.
- Accept: `Proposal canceled. Contributors can refund`. Status becomes 3 and every funder can REFUND at once.
- Rejects: `Proposal is not cancellable`, `Only the proposal creator can cancel`, `Cannot cancel once votes reach 10 percent of the proposal funding`, `Proposal is not open`.

### 4.5 STRIKE

- Params: `ID`, `TARGET` 20 bytes (the claimant). Sender: the creator, proposal open.
- Accept: `Zero-vote claim struck`. Deletes that claim and frees one of the 32 claim places.
- Rejects: `Only the proposal creator can strike a claim`, `TARGET param is missing or is not 20 bytes`, `Claim not found`, `Cannot strike a claim that already has votes`, `Proposal is not open`.

### 4.6 CLAIM

- Params: `ID`. Sender: the approved winner (`WIN_`). No subscription needed. Must be before `CDL_`.
- Accept: `Proposal payout emitted`. The host emits one Payment to the winner of `PAY_` minus the emit fee. The callback then settles (`Emitted payment settled`) or restores the proposal (`Payout failed. Proposal restored`). v0.1: when the DAO free funds pay the burned fee the result reads `Payout failed. Proposal restored, fee covered by the DAO` and the full pot is restored. After 3 failed payouts caused by the receiver (`FAIL` = 3) the claim window closes: `Payout failed 3 times. Claim window closed, funders can refund`.
- Rejects: `A payout is still in flight. Wait for it to settle or run RECOVER`, `Proposal is not approved for payout`, `Only the approved winner can claim`, `Claim window expired. Proposal is refundable`, `Nothing left to claim`, `Account has DepositAuth set. Payout would fail`, `Account has RequireDestTag set. Payout would fail`, `Account has hooks installed. Payout could fail`, `DAO reserve too low. Send a TOPUP payment`, `Amount too small to cover emit fee`, `Payout emit failed`.

### 4.7 REFUND

- Params: `ID`. Sender: a funder. No subscription needed.
- Allowed when the proposal is canceled, expired without passing, approved but the winner missed the claim window, or (immediately) when the funder did not back the winning claim. A funder who backed the winner cannot refund before the window ends.
- Accept: `Refund emitted`. The host emits `min(stake, remaining pot)` minus the emit fee to the funder.
- v0.1: slot 5 Refund normally refunds every funder on its own (see 4.14). After that a manual REFUND says `Your stake was already refunded`, or `Your stake was already settled when the proposal was claimed` on a paid proposal. ADMREF and ESCROW say `This stake was already refunded`.
- Rejects: `No refundable stake found`, `Your stake was moved to the owed balance. Use OWED to withdraw it`, `Your stake went to the winning claim`, `Your stake backs the approved claim`, `Proposal is not refundable yet`, `An open proposal can only be refunded early while the DAO is paused`, `Proposal is approved. The winner can claim until the claim window ends`, `Vote receipt has a bad length`, and the same payable checks and payout checks as CLAIM.

### 4.8 ESCROW

- Params: `ID`, `ACC` 20 bytes. Sender: anyone.
- Allowed once the grace period (`DAO_GRACE`, default 30 days, range 1 day to 1 year) has passed after a proposal finished. Moves that account's unpulled stake to its owed balance `OWE:<ACC>`. The money stays the owner's.
- Accept: `Stake moved to the owed balance. The owner can withdraw it with OWED`.
- Rejects: `Proposal is not finished yet`, `The grace period for this proposal has not ended`, `None of the listed accounts hold a stake in this proposal`.

### 4.9 OWED

- Params: none. Sender: the owner of an owed balance.
- Accept: `Owed amount emitted`. Pays the whole `OWE:<sender>` balance minus the emit fee.
- Rejects: `Nothing is owed to this account`, `Owed amount is below the emit fee`, the payable checks. A failed pull is put back: `Owed payout failed. Amount kept as owed`.

### 4.10 RECOVER

- Params: `EHASH` 32 bytes (hash of the emitted Payment). Sender: anyone.
- Use: a payout whose callback never ran. Allowed only after the emitted transaction's `LastLedgerSequence` + 2 has passed and the emitted transaction is gone from the ledger.
- Accept: `Stranded emit recovered`. Rejects: `EHASH param is missing or is not 32 bytes`, `Pending emit not found`, `Emit not expired yet`, `Emitted payment still in ledger`.

### 4.11 PRUNE (P2 to P4, open to anyone)

| Mode | Params | Effect and accept message |
|---|---|---|
| P2 | `ID` + `ACC`, or `ID` + `ACCS` (1 to 12 accounts, 20 to 240 bytes) | removes leftover `S`, `B`, `C`, `V` records of a finished proposal. `Proposal account keys pruned` |
| P3 | `ID` | retires a finished proposal (frees the creator count, deletes the proposal fields). `Proposal metadata pruned` |
| P4 | `ID` of a retired proposal | frees the slot once its namespace is empty. `Proposal slot freed` |

Rejects include `Proposal is still active`, `A payout is still in flight. Wait for it to settle or run RECOVER`, `Nothing to prune`, `Pass ACC or ACCS, not both`, `ACCS must hold 1 to 12 accounts of 20 bytes`, `This proposal slot still holds old keys. Prune the listed accounts first`, `Proposal not found`, `Proposal ID does not match the slot`.

PRUNE with `ACC` and no `ID` is refused: `Use UNLIST to remove an expired subscription`. Old PRUNE P1 no longer exists in v0.1.

### 4.12 UNLIST (remove an expired subscriber from the rewards list)

- Params: `ACC` 20 bytes. Sender: anyone. The sender pays the Invoke fee and the DAO gets 3 reserve entries back.
- Accept: `Subscriber removed from the list`.
- Rejects: `ACC param is missing or is not 20 bytes`, `A rewards round is in progress. Try again when it ends`, `Account is not on the subscriber list`, `Subscription still active`, `Subscription is in its renewal grace period`, `Subscriber list is out of step. Contact the DAO admin`, `Could not save subscriber list`.
- Effect: the last list entry moves into the freed position (swap with last). A revoked subscription (expiry value 1) can be removed at once. An expired one can be removed 3 days after it expired.

### 4.13 KICK (restart a stopped rewards schedule)

- Params: none. Sender: anyone, no subscription.
- Accept: `Rewards schedule restarted`. The host emits one CronSet so slot 6 runs in the next ledger and does whatever the round record says.
- Allowed only when the host has no Cron object, or its Cron is overdue by `RWD_GAP` + 1,800 s, and at most once an hour.
- Rejects: `Rewards schedule is running. Nothing to restart`, `Rewards schedule was restarted recently. Try again later`, `DAO balance too low to restart the rewards schedule` (free balance under 85,576 drops with no round open, `KICK_IDLE_NEED`), `DAO balance too low to restart the open rewards round. Send a TOPUP payment` (free balance under 150,076 drops while a round is open, `KICK_OPEN_NEED`), `Could not restart the rewards schedule`.

### 4.14 REFALL and automatic refunds (v0.1, slot 5)

- Params: `ACT` = REFALL, `ID`. Sender: anyone. No subscription needed. The router skips slots 1 to 4, so only slot 5 Refund runs.
- Automatic: slot 5 also runs on every other Invoke (CLAIM, CANCEL, REFUND, VOTE and the rest). It picks one finished proposal with a funder list, the ID param first, else the proposal in slot (ledger sequence mod 64), and refunds up to 30 funders in the same tx. Payable stakes are emitted, unpayable or dust stakes go to the owed ledger (pull with OWED). It never rejects for lack of work. Only REFALL is rejected for a wrong ID. A failed state write inside slot 5 would still roll the whole transaction back (`Could not save pending record`, `Could not clear stake`, `Could not save proposal state`), which the reserve check before the emits is there to prevent.
- Accept: `Refunds done` (code = legs emitted), `Refunds done. Proposal cleaned`, `Some refunds are waiting for reserve. They run on a later DAO action` (code = funders waiting), `Refund: nothing to do`.
- Rejects (REFALL only): `ID param is missing or is not 8 bytes`, `This proposal is not finished or has no funder list. Nothing to refund`.

### 4.15 URICLAIM (claim a URIToken that is due, v0.1, slot 1)

- Params: none. Sender: the buyer who has a due record. No subscription needed. The sender pays the Invoke fee.
- When: the URIToken Remit of a sale failed after the sale was accepted (the buyer changed a flag or added a hook that refuses it, or the Remit was dropped). The slot 1 cbak then wrote `SUBDUE:<account>` (see `STATE_REFERENCE.md`).
- Accept: `URIToken claimed. It will arrive in a few ledgers`. The hook clears the record, saves the cost in `SUB_BIF` and emits one Remit to the sender. The URI is the current base URI with the original tier and serial. The Remit carries DestinationTag = tries + 1 (at most 255).
- Wait: 100 ledgers after the record was written, doubled for each failed claim, at most 6,400 ledgers. A failed claim writes the record back with the new count.
- Rejects: `No URIToken is due for this account`, `Wait a little before claiming again`, `Due URIToken record is malformed. Contact the DAO admin`, `No URIToken base is set. Contact the DAO admin`, `Could not prepare the URIToken. Claim refused`, `This account is not eligible for a URIToken. Clear the flag and claim again`, `URIToken fee for this account is above the limit. Claim refused`, `DAO balance too low to send the URIToken. Try again later`, `Could not clear the due URIToken record`, `Could not save URIToken in flight. Claim refused`, `Could not send the URIToken. Claim refused`.

## 5. Admin actions

The admin is the account whose AccountID was installed as `ADMIN` on slots 1 and 4. A non-admin sender gets `Only the DAO admin can do this`. When `ADMIN` is missing or equals the host, every admin action is refused with `No admin account is set. Admin actions are disabled`.

### 5.1 SET_SUB

- Params: `PRICE` 8 bytes (above zero, at most UINT64_MAX / 10), `DUR` 8 bytes (1 hour to 1 year), `URI` (the URIToken base URI, 1 to 233 bytes of printable ASCII, no trailing slash, or one zero byte `00` to clear it). At least one. All are checked before anything is written.
- Accept: `Subscription settings updated`. Rejects: `PRICE must be 8 bytes and above zero`, `PRICE is too large for the annual price`, `DUR must be 8 bytes and above zero`, `DUR must be at most 1 year`, `DUR must be at least 1 hour`, `URI must be 1 to 233 bytes of printable ASCII or one zero byte to clear`, `Base URI must not end with a slash`, `Pass PRICE, DUR or URI`, `PRICE must cover the account reserve, URIToken reserve and fee`, `DAO reserve too low for new state. Send a TOPUP payment`, `Could not save price`, `Could not save duration`, `Could not clear base URI`, `Could not save base URI`.
- With a base URI stored or being set, a price or URI change must leave the price at or above 2 x (reserve base + reserve increment) + 10,000 drops (live reserve).
- Existing subscriptions keep their expiry. The new price applies to the next buy or renew. A new base URI applies to the next sale. A changed `DUR` floor never changes a stored `DUR`.

### 5.2 SET_CFG

Every param is optional, at least one must be present, and all are validated before any write.

| Param | Size | Range | Default | Accept effect |
|---|---|---|---|---|
| `THRESH` | 1 | 10 to 100 | 51 | default pass threshold for new proposals |
| `CLAIM_WIN` | 8 | 1 s to 1 year | 604,800 | default claim window for new proposals |
| `MIN_STAKE` | 8 | at least 100,000 drops (0.1 XAH) | 1,000,000 | minimum Payment to create or fund |
| `MIN_DUR` | 8 | 10 s to 1 year | 3,600 | lowest proposal `DUR` |
| `MIN_CLW` | 8 | 10 s to 1 year | 86,400 | lowest effective claim window |
| `MAX_SLOTS` | 1 | 1 to 64 | 50 | proposal slots in use at once |
| `MAX_PER_CREATOR` | 1 | 1 to 64 | 3 | live proposals per creator |
| `GRACE` | 8 | 1 day to 1 year | 2,592,000 (30 days) | wait before ESCROW |
| `RWD_KEEP` | 1 | 5 to 50 | 20 | percent of each reward kept by the DAO |
| `RWD_BATCH` | 1 | 10 to 50 | 50 | subscribers per count or pay firing |
| `RWD_HOLD` | 1 | 0 or 1 | 0 | 1 puts rewards on hold, stamped with the time, ends by itself after `RWD_HOLDMAX` |
| `RWD_GAP` | 8 | 0 to 3,600 s | 10 | seconds between firings. Values under 120 mean "next ledger" |
| `RWD_BUFFER` | 8 | 3,600 to 604,800 s | 21,600 (6 h) | wait after the 2,600,000 s claim period before the next claim |
| `RWD_MIN` | 8 | 1,000 to 1,000,000,000 drops | 10,000 (0.01 XAH) | smallest share per subscriber |
| `RWD_HOLDMAX` | 8 | 86,400 to 31,536,000 s | 7,776,000 (90 days) | longest a hold lasts |
| `RWD_MINAGE` | 8 | 0 to 2,592,000 s | 604,800 (7 days) | how old a subscription must be at the snapshot (0 switches the rule off) |

- Accept: `DAO settings updated`.
- Rejects: `THRESH must be 1 byte from 10 to 100`, `CLAIM_WIN must be 8 bytes from 1 second to 1 year`, `MIN_STAKE must be 8 bytes and at least 0.1 XAH`, `MIN_DUR must be 10 seconds to 1 year`, `MIN_CLW must be 10 seconds to 1 year`, `MAX_SLOTS must be 1 byte from 1 to 64`, `MAX_PER_CREATOR must be 1 byte from 1 to 64`, `GRACE must be 8 bytes from 1 day to 1 year`, `RWD_KEEP must be 1 byte from 5 to 50`, `RWD_BATCH must be 1 byte from 10 to 50`, `RWD_HOLD must be 1 byte, 0 or 1`, `RWD_GAP must be 8 bytes from 0 to 3600 seconds`, `RWD_BUFFER must be 8 bytes from 1 hour to 7 days`, `RWD_MIN must be 8 bytes from 1000 drops to 1000 XAH`, `RWD_HOLDMAX must be 8 bytes from 1 day to 365 days`, `RWD_MINAGE must be 8 bytes from 0 to 30 days`, `Default claim window cannot be below minimum claim window`, `Pass THRESH, CLAIM_WIN, MIN_STAKE, MIN_DUR, MIN_CLW, MAX_SLOTS, MAX_PER_CREATOR, GRACE or a RWD_ setting`, `DAO reserve too low for new state. Send a TOPUP payment`, `Could not save reward settings` and the other `Could not save ...` messages.
- Timing: proposal settings only affect proposals created after the change (and `MIN_STAKE` for later funding). `RWD_KEEP` applies to rewards that land after the change, `RWD_MIN` at the end of the next count, `RWD_MINAGE` to the next reward, `RWD_BATCH` and `RWD_GAP` to the next firing, `RWD_BUFFER` to the next re-arm.

### 5.3 ISSUE and REVOKE

- Params: `ACC` 20 bytes. ISSUE also takes an optional `YEAR` (1 byte, value `01`).
- ISSUE: grants one subscription period (`SUB_DUR`, or one year with `YEAR`) to the account by the same rule as a purchase (3.1), never shortening. It is refused if the expiry would pass now + 2 years. Accept: `Subscription issued`. Rejects: `ACC param is missing or is not 20 bytes`, `YEAR must be 1 byte with value 1`, `Subscription duration not set`, `Subscription would go past the 2 year cap`, list errors as in 3.1. An ISSUE adds the account to the rewards list like a purchase. ISSUE never sends a URIToken and never moves the tier counters.
- REVOKE: writes expiry value `1` (always in the past), so the account is expired at once but stays in the rewards list until someone sends UNLIST. Accept: `Subscription revoked`. Reject: `No subscription to revoke`.

### 5.4 PAUSE and UNPAUSE

- Params: none. PAUSE accept: `DAO paused. New proposals are blocked`. UNPAUSE accept: `DAO resumed`. Rejects: `DAO is already paused`, `DAO is not paused`.
- Pause blocks only NEW proposals. Funding, voting, claims, refunds and rewards continue. While paused, the admin may also refund an open proposal early (ADMREF). Pause does not stop rewards. `RWD_HOLD` is the separate switch for rewards.

### 5.5 WITHDRAW

- Params: `DEST` 20 bytes (optional, default = the ADMIN account), `AMOUNT` 8 bytes drops (optional, default = all that is allowed).
- Rule (v0.1): at most 20 percent of the free balance per withdraw (`WD_PCT`) and one withdraw every 30 days (`WD_PERIOD` 2592000 s, counted from `DAO_WDLAST`). The first one is allowed. Free balance is the host balance minus locked proposal money, pending payouts, the live reserve for every entry plus 5 spare entries and the callback slack. The host also keeps a float of 2 x the same reserve measure (at least `FEE_FLOOR`, 150,000 drops) free, so the amount is `min(free - float, 20 percent of free)` (`dao_payout.c` 722-770). `WITHDRAW_FLOAT`, `SUB_REV` and `DAO_SWEPT` no longer exist. A request above the cap is refused, not trimmed. The 80 percent subscriber share of a reward is locked until paid, so it can never be withdrawn. A failed WITHDRAW restores the old `DAO_WDLAST`.
- Accept: `Surplus withdrawn`. Rejects: `DEST param is missing or is not 20 bytes`, `No withdrawable surplus`, `Only one withdraw is allowed every 30 days`, `AMOUNT must be 8 bytes and above zero`, `Requested amount exceeds surplus`, `Withdraw is limited to 20 percent of the free balance`, `Surplus too small for emit fee`, the payable checks on `DEST`.

### 5.6 ADMREF (admin refund of one staker)

- v0.1: slot 5 Refund runs after slot 4 in the same tx and treats status 4 as finished. One ADMREF refunds the named staker, then slot 5 refunds every other funder of that proposal in the same tx, each to its own account. A later ADMREF for another staker of that proposal is refused with `Proposal not found`.

- Params: `SLOT` 1 byte (0 to 63), `ID` 8 bytes, `ACC` 20 bytes. `SLOT` must equal `ID & 63`.
- Pays that account's own stake back to that account (never to the admin). The first ADMREF freezes the proposal (status 4): no more funding, claims or votes. An open proposal before its deadline can be refunded only while the DAO is paused. An approved proposal only after its claim window.
- Accept: `Admin refund emitted`, or `Stake moved to the owed balance. The owner can withdraw it with OWED` when the account cannot be paid, or `Account keys cleaned. No refund was due`.
- Rejects: `SLOT must be 1 byte from 0 to 63`, `SLOT does not match the proposal ID`, `Proposal not found`, `A payout is still in flight. Wait for it to settle or run RECOVER`, `ACC param is missing or is not 20 bytes`.

### 5.7 SLOTFIX

- Params: `SLOT` 1 byte, `ID` 8 bytes. Frees a slot marked used whose namespace is empty (only after an operator wiped it). Accept: `Slot repaired and freed`. Rejects: `Slot is not in use`, `Slot namespace is not empty. Run PRUNE first`, `Proposal ID does not match the slot`.

### 5.8 PRUNE P5 (raw key delete)

- Params: `ID` (or `SLOT`) with `KEYS` (1 to 8 raw 32 byte keys). Every key must start with the proposal ID. Admin only: `Only the DAO admin can delete raw keys`. Accept: `Raw keys pruned`. Rejects: `KEYS must hold 1 to 8 keys of 32 bytes`, `Every key must start with the proposal ID`, `Slot is in use. Pass the proposal ID instead`, `Pass ID or SLOT with KEYS`.

## 6. Limits and defaults

| Item | Value |
|---|---|
| Claims per proposal | 32 |
| Proposal slots | `DAO_SLOTMAX` default 50, hard max 64 |
| Live proposals per creator | `DAO_MAXCRE` default 3 |
| TASK length | 1 to 256 bytes |
| PROOF length | 1 to 256 bytes |
| Pass threshold | 10 to 100 percent, default 51 |
| Funding and CANCEL freeze | voted weight at 10 percent of the pot |
| Subscription cap | now + 2 years, a sale or ISSUE past it is refused |
| Subscription duration (`SET_SUB DUR`) | 1 hour to 1 year |
| Base URI | 1 to 233 bytes of printable ASCII |
| URIToken Remit fee limit | 10,000 drops (`URI_FEE_MAX`) |
| URICLAIM wait | 100 ledgers, doubled per failed claim, at most 6,400 |
| Renewal grace | 259,200 s (3 days), a constant |
| State deposit | create 13 entries, first stake 1 entry (2 for the 13th and 25th funder), times scale times reserve increment |
| Funders per proposal | 30 (`MAX_FUNDERS`) |
| WITHDRAW | at most 20 percent of the free balance (`WD_PCT`), once every 30 days (`WD_PERIOD` 2,592,000 s), float 2 x the live reserve, at least `FEE_FLOOR` |
| Fee floor | `FEE_FLOOR` 150,000 drops kept free by anything that takes free money |
| Payout cushion | `PAYOUT_CUSHION` 28,519 drops (`RUN_FEE_EST` 28,500 + 19) kept by payouts of users' own money |
| Rewards claim period | 2,600,000 s plus `RWD_BUFFER` |
| Emits per execution | at most 50 reward legs per firing (Xahau allows 255) |

## 7. Which actions change money, and where it sits

| Money | Where it is tracked | Who can move it |
|---|---|---|
| Proposal stakes | `DAO_LOCKED`, per proposal `AMT_`, per funder `S` | winner (CLAIM, only `PAY_`), funder (REFUND), admin (ADMREF, pays the funder) |
| Pending payouts | `DAO_PENDING`, `E` records, `DAO_INFLIGHT` | settled by the callback or RECOVER |
| Owed balances | `DAO_OWED`, `OWE:<account>`, part of `DAO_LOCKED` | the owner (OWED) |
| Free balance | plain balance, `DAO_WDLAST` | admin WITHDRAW, 20 percent once every 30 days |
| Reward pool, in-flight and carry | `RND` fields `LEFT`, `INFA`, `INFB`, `CARRY`, part of `DAO_LOCKED` | slot 6 only, to subscribers |
| URIToken cost in flight | `SUB_BIF`, reserve base + reserve increment + Remit fee per sale | nobody. Every slot counts it as not free until the Remit lands or 7 ledgers pass |
| TOPUPs, subscription payments and deposits | plain balance (free balance) | admin WITHDRAW, limited to 20 percent of the free balance once every 30 days |


## v0.1. Slot 1 subscription tiers and URITokens

Slot 1 is `dao_subscription` with HookHash `B226FA2F1F8DF6D9EAB0D6EED63537B1E10089402AC88D9D74B0C9EFD5CDD180` (27,316 bytes).

| Action | Tx | Params | Amount | Results |
|---|---|---|---|---|
| Buy or renew monthly | Payment to the DAO | none | exactly `SUB_PRICE` | `DAO subscription activated`, `DAO subscription renewed` |
| Buy or renew annual | Payment to the DAO | none | exactly 10 x `SUB_PRICE` | same, adds one year |
| Buy or renew without a URIToken | Payment to the DAO | `NOURI`=`01` | as above | `DAO subscription activated. No URIToken sent as requested`, `DAO subscription renewed. No URIToken sent as requested` |
| Claim a due URIToken | Invoke, the buyer | `ACT`=`URICLAIM` | 0 | `URIToken claimed. It will arrive in a few ledgers` |
| Set base URI | Invoke, admin | `ACT`=`SET_SUB`, `URI` 1..233 B printable ASCII | 0 | `Subscription settings updated` |
| Clear base URI | Invoke, admin | `ACT`=`SET_SUB`, `URI`=`00` (one zero byte) | 0 | `Subscription settings updated` |
| Issue one year | Invoke, admin | `ACT`=`ISSUE`, `ACC` 20 B, `YEAR`=`01` | 0 | `Subscription issued` |

Rejects are listed in 3.1 (sales), 4.15 (URICLAIM), 5.1 (SET_SUB) and 5.3 (ISSUE). `MESSAGES.md` has every string.

URIToken: one emitted Remit (tt 95) from the DAO to the buyer with a `MintURIToken` holding only `URI` = base + `/m/` or `/y/` + the tier counter. No tfBurnable, so the DAO cannot burn it. The holder can send, sell or burn it, so holding one is never proof of a subscription. The cost of each URIToken is the reserve base, one reserve increment and the Remit fee, and the buyer's payment must cover it. The Remit fee must be at most 10,000 drops.

Refused sales: a sale with a base URI set is refused when the buyer is not eligible (DisallowIncomingRemit, DepositAuth or RequireDestTag, mask 0x81020000), when a URIToken is already due for the buyer, when the DAO free balance cannot carry the cost, or when the Remit cannot be saved or emitted. `NOURI` skips the URIToken and all of these checks. There is no one URIToken per ledger limit.

Due record: if a Remit fails after the sale, the cbak writes `SUBDUE:<account>` and the buyer claims with `URICLAIM` (4.15). The cbak writes nothing for a tecDUPLICATE, and skips the record when the DAO balance is below reserve base + (owner count + state scale) x reserve increment + 150,000 drops.

State (main namespace): `SUB_URI` (1..233 B), `SUB_M_CNT` and `SUB_Y_CNT` (8 B, paid sales only, counted also when `NOURI` is used), `SUB_BIF` (160 B, the cost of URITokens in flight, 8 buckets of 20 B), `SUBDUE:` + account + 5 zero bytes (14 B, the due record). `STATE_REFERENCE.md` has the layouts.

HookCanEmit for slot 1: `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF5FFFFFFFFFFFFFFFFFBFFFFF` (CronSet and Remit).
