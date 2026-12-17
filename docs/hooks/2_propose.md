# Slot 2 - Propose (dao_propose)

Author: @Handy_4ndy

Source: `dao_propose.c` (with `dao_common.h`). Build: v0.1. Hashes, sizes and guard counts come from `hooks/wasm/hashes.csv` and `hooks/wasm/wce.csv`.

| Item | Value |
|---|---|
| Wasm size | 15088 bytes |
| sha256 of wasm | `f6c5dddfcec7809ff19cbd029eae29067cd96352cdfc5d4714f82b637d73732a` |
| HookHash | `90B202B896F75E42E90532D923E7A3A494D88CF276A8EAA82272F6EA437FCA27` |
| Guard checker | pass |
| HookOn | Payment only, `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFBFFFFE` |
| HookCanEmit | nothing, `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFBFFFFF` |
| Flags | 1 |
| Guard worst case | 13,238 (gate 17,750, margin 25.4 percent) |
| Install params | none |

## Purpose

Creates proposals and adds funding. Every funder's stake is also their vote weight.

## What it handles

| Payment | Result |
|---|---|
| `TASK` (and `DUR`, optional `CANCEL`, `OPEN`, `THRESH`, `CLAIM_WIN`) | creates a proposal. `Proposal created. Cancelable 0. Open 1`, return code = proposal ID |
| `ID` | adds funding. `Funding added to proposal` |

Details: `../ABI_REFERENCE.md` sections 3.3 and 3.4.

## Rules worth knowing

- Every stake must be at least `DAO_MIN_STK` (default 1 XAH, floor 0.1 XAH). A create also pays a non-refundable state deposit (13 entries, `CREATE_DEP_KEYS`, the funder index page IDX0 included) and a first stake adds a deposit of 1 entry (2 entries when it opens a new funder index page, that is the 13th and 25th funder). The deposit pays for the state the proposal writes, so creating proposals cannot drain the shared reserve.
- The threshold, claim window, cancel flag and open flag are locked at creation.
- The create order is: pause check, per-creator cap, slot allocator, then the amount, duration and flag checks. The slot allocator walks every slot below `DAO_SLOTMAX` once and uses a slot only when its namespace is proven empty.
- Funding stays open until voted weight reaches 10 percent of the pot. A funder who already voted cannot add stake, so a vote's weight always equals the stake. A claimant can never fund the proposal they claim.
- Funding works while the DAO is paused. Only creating is blocked.
- Native XAH only, no partial payments, no `SendMax`, no `DeliverMin`.
- v0.1: a proposal takes at most 30 funders (`MAX_FUNDERS`). The 31st new funder is refused with `This proposal already has 30 funders. Existing funders can still add to their stake`. Funders already in the list can still top up.

## State

Writes the nine proposal fields (`AMT_ CRE_ TSK_ DLN_ CNC_ OPN_ ST__ THR_ CLW_`), the funder's `S` key, the funder index pages `IDX0` to `IDX2` (v0.1), and in the main namespace `DAO_COUNT`, `DAO_TOTAL`, `DAO_LOCKED`, `DAO_SLOTS`, `SLOT` + slot and `CRT:` + creator. Reads the DAO defaults.

## Security notes

- The proposal ID is `(count << 6) | slot`, and every slot has a `SLOT` record holding the full ID and creator. A stale or guessed ID that does not match its slot is refused (`Proposal ID does not match the slot`), so an old ID cannot touch a new proposal.
- Slot cap and creator cap bound how much state anyone can create.
- The staked amount is added to `DAO_LOCKED` at once, so it is not spendable by any other path.

