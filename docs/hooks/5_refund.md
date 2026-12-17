# Slot 5 - Refund (dao_refund, v0.1)

Author: @Handy_4ndy

Source: `dao_refund.c` (with `dao_common.h`). Build: v0.1. Hashes, sizes and guard counts come from `hooks/wasm/hashes.csv` and `hooks/wasm/wce.csv`.

| Item | Value |
|---|---|
| Wasm size | 19939 bytes |
| sha256 of wasm | `626c327307209e2900e0aaede4675815e4aa7a950384a574ba2668d6136070e2` |
| HookHash | `99206CD2FE140E8F2DEEC93B810D26750F6BA413411E979590E159DEBF2D0DA9` |
| Guard checker | pass |
| HookOn | Invoke only, `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF7FFFFFFFFFFFFFFFFFFBFFFFF` |
| HookCanEmit | Payment only, `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFBFFFFE` |
| Flags | 1 |
| Guard worst case | hook 46,022 (gate 62,700, margin 26.6 percent), cbak 5,886 (gate 7,850, margin 25.0 percent) |
| Install params | none |
| Routing | not skipped by the router. Runs on every Invoke after the routed hook. `REFALL` skips slots 1 to 4 and runs only this hook |

## What it does

On every Invoke it picks one finished proposal that still has a funder list (`IDX0` exists): the `ID` param first, else the proposal in slot (ledger sequence mod 64) (`dao_refund.c` hook, "Pick one proposal"). It then works through up to 30 funders (`MAX_FUNDERS`) in one run.

- A payable stake above the emit fee is emitted (stake minus fee) as a Payment with an `E` record (kind 2, REFUND). The `S` and `B` keys of that funder are deleted.
- An unpayable stake (no account, DepositAuth, RequireDestTag, hooks installed) or a dust stake (not above the emit fee) is moved to the owed ledger (`OWE:` and `DAO_OWED`). The owner pulls it with `OWED`.
- On a paid proposal the stakes that voted for the winner are skipped. The slot 4 cbak deletes their keys once the claim payout settles.
- When the reserve cannot carry another leg, the rest wait for the next Invoke. The result `Some refunds are waiting for reserve. They run on a later DAO action` carries the number waiting as its return code.
- When nothing is left and nothing is in flight the proposal is retired in the same transaction (`Refunds done. Proposal cleaned`). Otherwise the last refund cbak retires it (`Refund settled. Proposal cleaned`).
- A proposal counts as finished when `ST__` is 2, 3 or 4 (paid, canceled, admin refund), or open and past its deadline, or approved and past `CDL_`. So `ADMREF` (status 4) also triggers a refund of every other funder in the same transaction, each to its own account.

`ACT=REFALL` with `ID` (8 bytes) runs only this hook and anyone may send it. It is rejected when the proposal is not finished or has no funder list. Every other Invoke is a soft touch. It never rejects the transaction, it answers `Refund: nothing to do` when there is nothing to refund. Manual `REFUND`, `ADMREF` and `ESCROW` on slot 4 stay as the fallback.

## cbak

Settles one refund leg: it clears the `E` record, lowers `DAO_PENDING`, `DAO_INFLIGHT` and `PND_`, and retires the proposal when it is empty. On a failed or expired leg the stake is restored (`S`, `AMT_`, `DAO_LOCKED`) with `Refund failed. Stake restored`, so the next touch retries it. An `E` record whose proposal is no longer in its slot is kept as an owed balance.

## State

Writes in the main namespace: `DAO_LOCKED`, `DAO_PENDING`, `DAO_INFLIGHT`, `DAO_OWED`, `OWE:`, `E` records, `DAO_SLOTS` and `CRT:` (when it retires a proposal). In the proposal namespace: `AMT_`, `PND_`, `S`, `B`, `C`, `V` and the retire sequence of proposal fields including `IDX0` to `IDX2`.

## Limits

| Limit | Value | Source |
|---|---|---|
| Funders per proposal | 30 (`MAX_FUNDERS`), 3 index pages of 12 | `dao_common.h` 210-213, `dao_propose.c` 332-335 |
| Refund state writes per run | `MAX_FUNDERS * 5 + 40 < 256` (static assert `sa_mods`) | `dao_common.h` 215 |
| Emits per run | at most the reserve can carry, up to 30 (`etxn_reserve(rn)`) | `dao_refund.c` 355-364 |

## Messages

See `../MESSAGES.md`, slot 5.

| Message | When |
|---|---|
| Refunds done | All listed funders were handled. Code = refund legs emitted |
| Refunds done. Proposal cleaned | Nothing left, proposal retired in the same tx |
| Refunds done. Proposal clean skipped, use PRUNE | Nothing left but the retire write was skipped |
| Some refunds are waiting for reserve. They run on a later DAO action | Reserve short. Code = funders still waiting |
| Refund: nothing to do | No finished proposal with a funder list was picked, or not an Invoke from another account |
| This proposal is not finished or has no funder list. Nothing to refund | REFALL only |
| ID param is missing or is not 8 bytes | REFALL only |
| Refund settled | cbak, leg paid |
| Refund settled. Proposal cleaned | cbak, leg paid and proposal retired |
| Refund settled. Proposal clean skipped, use PRUNE | cbak, leg paid and the retire write was skipped |
| Refund settled. Its proposal slot was not found | cbak, the proposal slot no longer holds this ID |
| Refund failed. Stake restored | cbak, leg failed |
