# Xahau DAO: the full chain, explained

Author: @Handy_4ndy

Build: v0.1. Installed on the live Xahau Testnet host rUbLUsCWkqXQ2RzthuFMCYJtGAwwEE9aDU. Not on Mainnet. This file walks through the whole system in the order things happen. Read it start to finish once. The reference material (every parameter, key and message) is in the other files in this folder.

## 1. The idea

One Xahau account (the host) holds the XAH. Seven hooks installed on it decide what any transaction sent to it may do. Nobody can move money out of the host except through those hooks. After the host is blackholed (its master key disabled and its regular key set to AccountZero, which has no key), the rules cannot be changed any more. On Mainnet this is done after the first real reward run is checked and correct, about 30 days after install.

## 2. What happens to a transaction

1. A user sends a Payment or an Invoke to the host.
2. The router (slot 0) runs first. It reads the transaction and uses `hook_skip` to turn off every hook that should not run. If a subscription is needed it checks `SUB:<sender>`.
3. One specialist (slot 1, 2, 3 or 4) runs and either accepts or rolls back with a message.
4. On an Invoke, slot 5 (Refund) also runs after the specialist. If a finished proposal still holds stakes it refunds up to 30 funders in that same transaction (see section 3). Otherwise it does nothing and says so. `REFALL` is an Invoke that skips slots 1 to 4 and runs only slot 5.
5. The ledger result is `tesSUCCESS` or `tecHOOK_REJECTED`. Every hook that ran leaves a message. On an Invoke the last one is slot 5's, so read the message of the hook you called (`ABI_REFERENCE.md` section 1.4).
6. For payouts the specialist (slot 4 or 5) also emits a Payment from the host. A callback (`cbak`) of that hook settles it one or two ledgers later.

Slot 6 is separate. It never sees a user transaction. Xahau runs it when the host's Cron fires and when the reward arrives (GenesisMint).

## 3. A proposal from start to finish

An illustrative walk through. Amounts are examples.

1. Alice pays the subscription price. Slot 1 writes `SUB:alice` = now + period and adds her to the rewards list.
2. Alice creates a proposal: task text, a 7 day duration, cancel allowed, a stake of 3 XAH plus the state deposit. Slot 2 gives it the next slot and ID (the first ID is 64), stores its fields in namespace `PRPnn`, adds her stake and raises `DAO_LOCKED` by the stake.
3. Bob, also subscribed, adds 2 XAH. The pot is 5 XAH. Alice has 60 percent of the weight and Bob 40 percent.
4. Carol, subscribed with no stake, submits a claim with a proof link. Dan submits a competing claim.
5. Alice votes for Carol with her full stake. 3 of 5 is 60 percent, which is at least the 51 percent threshold, so the proposal is approved. Carol is the winner. Her payable amount is 3 XAH (only the stakes that voted for her). The claim deadline is now plus the claim window.
6. Carol sends CLAIM. Slot 4 reduces the locked total, records a pending payout and emits a Payment of 3 XAH (less the emit fee). The callback confirms it.
7. Bob backed nobody. In v0.1 slot 5 refunds him on its own: on the next Invoke from anyone (or an explicit `REFALL`) it emits his 2 XAH back, up to 30 funders per proposal. Stakes that cannot be paid (a dust amount, or an account that cannot receive XAH) are moved to the owner's owed balance (`OWED`). Bob can still send REFUND himself. If Carol never claims, after the window the same happens for everyone. If nobody collects at all, after the grace period anyone can ESCROW the stakes to their owners' owed balances.
8. Once the proposal holds no money, slot 5 or the callback retires it (or anyone sends PRUNE) and frees its slot. When Carol's claim settles, the slot 4 callback also deletes the voting keys of the stakes that backed her.

If the proposal had not passed by its deadline, every funder refunds. If Alice cancels early (and under 10 percent of the pot has voted), everyone refunds.

## 4. Subscriptions and the subscriber list

- The price and period are set by the admin (`SET_SUB`). A payment of exactly the price activates or renews.
- Expiry is stored per account. Renewing while active adds the period to the current expiry.
- Within 3 days after expiry a renewal keeps the account's age on the list. After that the age restarts.
- `ISSUE` gives a free subscription, `REVOKE` writes 1 (an expired, never-renewable-in-grace marker).
- `UNLIST` removes an expired account from the list, but only when no reward round is running and 3 days have passed.

## 5. The monthly reward

1. About a month after the last claim, plus a buffer (6 hours default), the Cron fires and slot 6 emits a ClaimReward.
2. Genesis sends the reward as a GenesisMint. Slot 6 reads the amount, keeps 20 percent for the DAO and locks 80 percent as the subscriber pool.
3. Slot 6 counts the active subscribers (old enough and still subscribed at the snapshot) in batches, then fixes an equal share for each.
4. Slot 6 pays one share per active subscriber in batches of up to 50 per Cron run.
5. A final run settles stragglers, carries the shares of people who lapsed, releases the dust to the DAO and arms the next claim.

If anything prevents a payout (nobody eligible, share too small, a hold, not enough free XAH for the fees) the money is carried or kept, never spent on something else. See `REWARDS.md`.

## 6. Where the money sits

At any time the host balance covers: the reserve, the sum of all proposal pots, owed balances, payouts in flight, the reward pool and carry, plus free money (subscription income, TOPUPs and deposits). `DAO_LOCKED` is the promised part. The admin can withdraw at most 20 percent of the free part, once every 30 days (the host keeps a float of 2 x the reserve, at least 150,000 drops). `ABI_REFERENCE.md` section 7 has the table.

## 7. Roles

| Role | Can do |
|---|---|
| Anyone | CHECK, ESCROW, RECOVER, PRUNE, UNLIST, KICK, REFALL, TOPUP, vote or refund if they have a stake |
| Subscriber | create, fund, submit |
| Creator | cancel, strike |
| Funder | vote (and change once), refund |
| Winner | claim |
| Admin | SET_SUB, SET_CFG, ISSUE, REVOKE, PAUSE, UNPAUSE, WITHDRAW, ADMREF, SLOTFIX, PRUNE P5 |

## 8. Where to go next

| For | See |
|---|---|
| An overview and doc map | `../README.md` |
| Install order, HookOn and install params | `INSTALL.md` |
| Live Testnet host | `DEPLOYMENT.md` |
| Every action and message | `ABI_REFERENCE.md`, `MESSAGES.md` |
| Every state key | `STATE_REFERENCE.md` |
| One page per hook | `hooks/` |
| ABI files for explorers | `../abi/` |
