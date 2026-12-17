# Slot 6 - AutoClaim and rewards (dao_autoclaim)

Author: @Handy_4ndy

Source: `dao_autoclaim.c` (with `dao_common.h`). Build: v0.1. Hashes, sizes and guard counts come from `hooks/wasm/hashes.csv` and `hooks/wasm/wce.csv`.

| Item | Value |
|---|---|
| Wasm size | 16994 bytes |
| sha256 of wasm | `3cad5f60eef9643bbeb590b2b0dc074f8fff8d6f696286260524b025c47cd5e3` |
| HookHash | `CE1CD28DF5DC938245FCB56517C748398645FEB5865F813A9721333305FE4C3A` |
| Guard checker | pass |
| HookOn | Cron (92) + GenesisMint (96), `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEEFFFFFFFFFFFFFFFFFBFFFFF` |
| HookCanEmit | Payment + CronSet + ClaimReward, `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFBDFFFFFFFFFFFFFFFFFBFFFFE` |
| Flags | 5 (override + collect). The ledger keeps the collect bit |
| Guard worst case | hook 22,293 (gate 29,750, margin 25.1 percent), cbak 9 (gate 100, margin 91.0 percent) |
| Install params | none |
| Host requirement | `AccountSet SetFlag 11` (asfTshCollect) and a signed install CronSet |

## Purpose

Claims the Balance Adjustment reward for the DAO every month and shares it: 20 percent kept by the DAO, 80 percent in equal shares to the subscribers who are active at the snapshot and old enough. The full cycle is in `../REWARDS.md`.

## What it handles

It runs only as a weak (collect) execution, chosen by the round state `RND.ST`:

| Trigger | State | Step |
|---|---|---|
| GenesisMint | any | read the reward, split it, lock the pool, start counting (or carry) |
| Cron | COUNTING | count active subscribers, then open the round |
| Cron | OPEN | pay one batch of equal shares |
| Cron | CLOSING | wait for the last legs, settle, then the claim step |
| Cron | IDLE | claim when due, otherwise arm the monthly run |

## Rules worth knowing

- At most once. The cursor moves and the state is written BEFORE the payments are emitted. A crash between the two skips subscribers, never pays anyone twice.
- Every CronSet passes one money gate. Fees are paid only from free money, never from locked or pending money.
- A single Cron object per account, replaced by every CronSet, so the hook is state driven rather than schedule driven.
- The GenesisMint run has no loop and no payments. An amount that cannot be read, or fails the checks, is kept by the DAO and counted in `MISSED`.
- Payments to subscribers: at most 50 per firing (Xahau allows 255 emits). The destination account must be able to receive a plain Payment.

## State

Writes `RND` (RWD namespace) and `DAO_LOCKED` (main). Reads `CFG`, `LIST`, `I`, `SUB:<account>` and the host's balance and reserve.

## Security notes

- Slot 6 is never routed and never sees a member transaction, so spam Payments to the DAO cost it nothing.
- The 80 percent pool is locked in `DAO_LOCKED` the moment the reward lands and no other hook can spend it.
