# Slot 0 - Router (dao_router)

Author: @Handy_4ndy

Source: `dao_router.c` (with `dao_common.h`). Build: v0.1. Hashes, sizes and guard counts come from `hooks/wasm/hashes.csv` and `hooks/wasm/wce.csv`.

| Item | Value |
|---|---|
| Wasm size | 3745 bytes |
| sha256 of wasm | `c09cc7271ad683bba8f2f2d4826ee761c9e026445bc43cab43fcb5df232ade45` |
| HookHash | `64DFE475B400164F2C8827BB42DAC360B93C905CD0034C2C69EA72F1549FBB96` |
| Guard checker | pass |
| HookOn | Payment + Invoke, `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF7FFFFFFFFFFFFFFFFFFBFFFFE` |
| HookCanEmit | nothing, `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFBFFFFF` |
| Flags | 1 (override) |
| Guard worst case | 1,246 (gate 1,750, margin 28.8 percent) |
| Install params | `H_SUB`, `H_PRO`, `H_VOT`, `H_PAY`, 32 bytes each |

## Purpose

The router is the front door. It is the first hook that runs on every Payment and Invoke to the DAO host. It does two things: it sends each transaction to the one hook that should handle it, and it checks the subscription where a subscription is required. It holds no money and writes no state.

## How it routes

The router uses `hook_skip` to switch off the hooks that should NOT run. Slots 1 to 4 are skipped by their HookHash (the four install params), so the chain runs the router and then exactly one of slots 1 to 4. Slot 5 (refund, v0.1) is never skipped except on a Payment from the host itself. It has HookOn Invoke only, so it runs after the router on every Invoke and only acts on a finished proposal. Slot 6 is not routed (HookOn Cron and GenesisMint).

| Transaction | Condition | Goes to |
|---|---|---|
| Payment from the host itself | outgoing payout | none of the hooks run (`Outgoing allowed`) |
| Payment with `TOPUP` and `TASK` or `ID` | mixed | refused: `Pass TOPUP alone, without TASK or ID` |
| Payment with `TASK` or `ID` | sender subscribed | slot 2 (`Routed to Propose`) |
| Payment with `TASK` or `ID` | not subscribed | refused: `Active DAO subscription required` |
| Any other Payment to the host (buy, renew, TOPUP) | - | slot 1 (`Routed to Subscription`) |
| Invoke `CHECK SET_SUB ISSUE REVOKE SET_CFG PAUSE UNPAUSE UNLIST KICK URICLAIM` | - | slot 1 |
| Invoke `SUBMIT` | sender subscribed | slot 3 (`Routed to Vote`) |
| Invoke `VOTE CANCEL STRIKE` | - | slot 3 |
| Invoke `CLAIM REFUND WITHDRAW RECOVER PRUNE ADMREF SLOTFIX ESCROW OWED` | - | slot 4 (`Routed to Payout`), then slot 5 runs too (v0.1) |
| Invoke `REFALL` | - | slot 5 only (`Routed to Refund`, v0.1). Slots 1 to 4 are skipped |
| Other Invoke from the host to itself | - | `Outgoing allowed` |
| Anything else | - | `Unknown DAO action` |
| Other transaction types | - | `Unsupported tx type` |

The router never runs on `Cron` or `GenesisMint` (its HookOn excludes them), so the slot 6 rewards cycle does not pass through it.

## Why it is built this way

- Fail closed. Every `hook_skip` result is checked. A wrong install param makes the router refuse instead of running the wrong hook. Each bad parameter is named (`H_PAY install param must be 32 bytes`). Two equal hashes are refused (`Router install params must be four different hashes`).
- The ACT is compared by exact length, so `CLAIM` and `CLAIM` followed by a zero byte are different actions. No action name can be disguised as another.
- Votes, cancels and strikes do not need a subscription. They are backed by a stake (VOTE) or by being the creator (CANCEL, STRIKE) and slot 3 checks that itself. A lapsed or revoked subscription can therefore not silence an existing funder.
- Payouts, refunds and clean-up never need a subscription, so money is never trapped behind a lapsed membership.
- It reads one state value (`SUB:<sender>`) and uses only the validated ledger time.

## State

Reads `SUB:<sender>` (main namespace). Writes nothing.

## Result strings

See `../MESSAGES.md`, slot 0. Accepts: `Routed to Propose`, `Routed to Subscription`, `Routed to Vote`, `Routed to Payout`, `Routed to Refund`, `Outgoing allowed`.

## Notes for front ends

The router accept is always the first entry in `meta.HookExecutions`. For slots 1 to 4 the action result is the entry of the routed hook. In v0.1 slot 5 (HookHash `99206CD2FE140E8F2DEEC93B810D26750F6BA413411E979590E159DEBF2D0DA9`) adds its own entry after it on every Invoke (`Refund: nothing to do` when it has nothing to do), so read the last entry that is NOT slot 5. For `REFALL` the result is the slot 5 entry.

