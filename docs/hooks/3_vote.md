# Slot 3 - Vote (dao_vote)

Author: @Handy_4ndy

Source: `dao_vote.c` (with `dao_common.h`). Build: v0.1. Hashes, sizes and guard counts come from `hooks/wasm/hashes.csv` and `hooks/wasm/wce.csv`.

| Item | Value |
|---|---|
| Wasm size | 14439 bytes |
| sha256 of wasm | `6801992c96220f1366ce9b09d3d331da62c46561470571b2e48ae20be748ac64` |
| HookHash | `077976031C80A8C913D58CE1B0D620623CF5FA5C7E11E293EE06E93C1EC82E0D` |
| Guard checker | pass |
| HookOn | Invoke only, `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF7FFFFFFFFFFFFFFFFFFBFFFFF` |
| HookCanEmit | nothing, `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFBFFFFF` |
| Flags | 1 |
| Guard worst case | 6,274 (gate 8,400, margin 25.3 percent) |
| Install params | none |

## Purpose

Claims, votes, cancel and strike. It decides whether a proposal passes and records which stakes backed the winner.

## What it handles

| ACT | Who | Result |
|---|---|---|
| `SUBMIT` | subscriber without a stake | `Claim submitted` |
| `VOTE` | a funder | `Vote recorded` or `Vote passed. Winner can now claim` |
| `VOTE` + `CHG` = 01 | a funder who voted | `Vote changed` or `Vote changed. Winner can now claim` |
| `CANCEL` | creator | `Proposal canceled. Contributors can refund` |
| `STRIKE` | creator | `Zero-vote claim struck` |

Details: `../ABI_REFERENCE.md` sections 4.2 to 4.5.

## Rules worth knowing

- One vote per funder with the full stake. No partial votes, no top-ups after voting.
- One change per funder per proposal (`CHG=1`). The funder's whole weight moves to another claimant. Total voted weight does not change, so the 10 percent freeze is not affected. A switch that takes a claimant over the threshold approves the proposal at once.
- A pass needs `claimant votes * 100 >= pot * threshold`. The winner is paid only the stakes that voted for them (`PAY_`). Every other stake stays refundable.
- A claim that holds votes cannot have its proof edited. A claim with zero votes can be struck by the creator, so junk claims cannot lock honest claimants out.
- At most 32 claims per proposal. A claimant must be payable and hook free when claiming.
- Funders cannot claim their own proposal and nobody votes for their own claim.

## State

Writes `C`, `V`, `B` records, `CLMC`, `VOTW`, `WIN_`, `CDL_`, `PAY_` and `ST__` in the proposal namespace. Reads `S`, `AMT_`, `DLN_`, `THR_`, `CLW_`, `CNC_`, `CRE_`.

## Security notes

- A shared receipt reader accepts exactly a 28 or 29 byte voter receipt. Any other length fails closed (`Vote receipt has a bad length`) and is never treated as "no vote".
- The pass test is `claimant votes * 100 >= pot * threshold`, where the pot is `AMT_` and the threshold is the one locked into the proposal at creation. Funding closes once voted weight reaches 10 percent of the pot, so the pot cannot move much after votes start.
- No subscription is needed to vote, so a stake is always usable.

