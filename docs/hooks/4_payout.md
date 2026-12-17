# Slot 4 - Payout (dao_payout)

Author: @Handy_4ndy

Source: `dao_payout.c` (with `dao_common.h`). Build: v0.1. Hashes, sizes and guard counts come from `hooks/wasm/hashes.csv` and `hooks/wasm/wce.csv`.

| Item | Value |
|---|---|
| Wasm size | 46680 bytes |
| sha256 of wasm | `2aa8635811af24f8e5d2eae78f92f620acb02b14da62569fcd0dcfc66b053bbb` |
| HookHash | `E6111FCEBE27DBC3ABF75EC32E228D00490B10A43CCF3463A6DE613C75C07FBF` |
| Guard checker | pass |
| HookOn | Invoke only, plus an exported `cbak()`, `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF7FFFFFFFFFFFFFFFFFFBFFFFF` |
| HookCanEmit | Payment only, `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFBFFFFE` |
| Flags | 1 |
| Guard worst case | hook 21,140 (gate 28,200, margin 25.0 percent), cbak 15,082 (gate 20,150, margin 25.2 percent) |
| Install params | `ADMIN` (20 bytes) |

## Purpose

Every payout of XAH leaves the DAO through this hook. It pays winners, refunds funders, pays the admin a limited WITHDRAW, escrows stakes nobody pulled and cleans up finished proposals.

## What it handles

| ACT | Who | Result |
|---|---|---|
| `CLAIM` | the approved winner | `Proposal payout emitted` |
| `REFUND` | a funder | `Refund emitted` |
| `WITHDRAW` | admin | `Surplus withdrawn` |
| `ADMREF` | admin | `Admin refund emitted` (to the staker, never the admin) |
| `ESCROW` | anyone, after the grace | moves a stake to the owner's owed balance |
| `OWED` | the owner | `Owed amount emitted` |
| `RECOVER` | anyone | `Stranded emit recovered` |
| `PRUNE` P2 to P4 | anyone | clean up a finished proposal and free its slot |
| `PRUNE` P5, `SLOTFIX` | admin | raw key delete, slot repair |

Details: `../ABI_REFERENCE.md` sections 4.6 to 4.11 and 5.5 to 5.8.

## The emit and callback cycle

1. The Invoke checks everything, writes the new state and emits one Payment. The amount moves into `DAO_PENDING`, the proposal's `PND_` counter goes up, `DAO_INFLIGHT` goes up and a 50 byte `E` record is stored under the emitted transaction hash. The emit fee comes out of the paid amount.
2. The Payment applies one or two ledgers later and `cbak()` runs. On success it settles (clears `E`, `DAO_PENDING`, `PND_`) and retires a finished empty proposal. On a `tec` result it restores the money and state minus the burned fee. For a CLAIM (v0.1) the DAO free funds pay the burned fee and the full gross is restored, while FREE stays at or above `FEE_FLOOR` after it. On expiry it restores the full gross. A restored CLAIM gets at least 1 more hour.
3. If the callback never runs, anyone can send `RECOVER` with the emitted hash once the ledger is past `LastLedgerSequence` + 2 and the transaction is gone.

## Rules worth knowing

- A winner is paid only `PAY_` (the stakes that voted for them). Funders who backed another claimant are refunded by slot 5 in the same CLAIM transaction (v0.1), or can send REFUND as the fallback.
- v0.1 cbak: when a CLAIM settles, `clean_winvotes` deletes the `S` and `B` keys of the stakes that voted for the winner (they were paid through `PAY_`). It fails soft.
- A winner who fails the payout three times (for example by setting `DepositAuth` after approval) closes the claim window, so funders can refund and the winner cannot hold the pot hostage. Each failure burns only the emit fee. v0.1 (option A): the DAO free funds pay that fee and the pot stays whole, while FREE stays at or above `FEE_FLOOR` (150,000 drops) after it. The result then ends with "fee covered by the DAO". When free funds are too low the old rule applies: the fee comes out of the pot, refunds pay min(stake, what is left) in order, and the funders refunded last carry the shortfall. That is at most 3 fees (`MAX_CLAIM_FAILS`), about 0.045 XAH at a 15,092 drop fee. The CLAIM pre-check keeps enough free funds that a first failure is always covered unless free funds drop between the CLAIM and its callback.
- WITHDRAW takes at most 20 percent of the free balance (`WD_PCT`), once every 30 days (`WD_PERIOD`, last time in `DAO_WDLAST`). It never takes proposal money, owed balances, pending payouts or reward money, and it leaves the live reserve (with `STATE_SLACK` 5 spare entries and the callback slack) plus a float of 2 x that reserve measure (at least `FEE_FLOOR` 150,000 drops). Both use the live fee settings and owner count, so the float grows with the DAO. A request above the cap is refused. A failed WITHDRAW restores the old `DAO_WDLAST` from the E record.
- Payouts of users' own money keep a cushion of `PAYOUT_CUSHION` = 28,519 drops free so a reward firing fee and the unset of a stopped schedule are never paid from locked money. Each payout in flight also reserves callback slack.
- Receivers are checked (account exists, no `DepositAuth`, no required tag, no hooks) so the payout is unlikely to fail.
- After the 30 day grace anyone can ESCROW an unpulled stake. The stake becomes the owner's owed balance. It stays the owner's money.

## State

Writes the main keys `DAO_LOCKED`, `DAO_PENDING`, `DAO_INFLIGHT`, `DAO_WDLAST`, `DAO_OWED`, `OWE:`, `E` records, `DAO_SLOTS`, `SLOT`, `CRT:` and in each proposal namespace `ST__`, `AMT_`, `S`, `B`, `C`, `V`, `PAY_`, `CDL_`, `PND_`, `FAIL` and the retire sequence of proposal fields.

## Security notes

- State is written before the emit. If the emit fails the hook rolls back. If it succeeds the callback or RECOVER always settles or restores.
- The in-flight counter (`DAO_INFLIGHT`) sizes callback slack per payout, which closes a shared-slack gap that existed before v0.1.
- Replacing slot 4 while payouts are in flight is unsupported.

