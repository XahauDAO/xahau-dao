# Slot 1 - Subscription (dao_subscription)

Author: @Handy_4ndy

Source: `dao_subscription.c` (with `dao_common.h`). Build: v0.1. Hashes, sizes and guard counts come from `hooks/wasm/hashes.csv` and `hooks/wasm/wce.csv`.

| Item | Value |
|---|---|
| Wasm size | 27316 bytes |
| sha256 of wasm | `8b96b2f302d25aa4418a0f63992dea28c68ea87e6353624b4e8ec9efee8ac95e` |
| HookHash | `B226FA2F1F8DF6D9EAB0D6EED63537B1E10089402AC88D9D74B0C9EFD5CDD180` |
| Guard checker | pass |
| HookOn | Payment + Invoke, `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF7FFFFFFFFFFFFFFFFFFBFFFFE` |
| HookCanEmit | CronSet (KICK) and Remit (URIToken), `FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF5FFFFFFFFFFFFFFFFFBFFFFF` |
| Flags | 1 |
| Guard worst case | hook 17,860 (gate 23,850, margin 25.1 percent), cbak 2,275 (gate 3,050, margin 25.4 percent) |
| Install params | `ADMIN` (20 bytes) |
| Router param | `H_SUB` on slot 0 must carry this HookHash |

## Purpose

Sells timed DAO subscriptions and sends the buyer a URIToken with each paid sale, keeps the admin settings for the DAO, and keeps the rewards subscriber list that slot 6 pays from.

## What it handles

| Input | Who | Result |
|---|---|---|
| Payment of exactly `SUB_PRICE` (monthly) or 10 x `SUB_PRICE` (annual, one year) | anyone | buy or renew. `DAO subscription activated` or `DAO subscription renewed`. With a base URI set, the buyer also gets a URIToken by Remit, or the payment is refused |
| Payment with `NOURI` (1 byte, value 1) | anyone | buy or renew without a URIToken. With a base URI set the result is `DAO subscription activated. No URIToken sent as requested` or `DAO subscription renewed. No URIToken sent as requested`. With no base URI NOURI is ignored |
| Payment with `TOPUP` | anyone | `DAO topped up` (never withdrawable) |
| `CHECK` | anyone | `Subscription active` or `Subscription inactive` |
| `UNLIST` | anyone | removes one expired subscriber from the rewards list |
| `KICK` | anyone | restarts a stopped rewards schedule (emits one CronSet) |
| `URICLAIM` | the buyer | sends a URIToken that is due after a failed Remit. `URIToken claimed. It will arrive in a few ledgers` |
| `SET_SUB` | admin | price, duration, base URI |
| `SET_CFG` | admin | DAO defaults, caps, grace, `RWD_` reward settings |
| `ISSUE`, `REVOKE` | admin | grant or revoke a subscription |
| `PAUSE`, `UNPAUSE` | admin | block or allow new proposals |

Details: `../ABI_REFERENCE.md` sections 3.1, 3.2, 4.1, 4.12, 4.13, 4.15, 5.1, 5.3 and the v0.1 section. State keys are in `../STATE_REFERENCE.md`. Every result string is in `../MESSAGES.md`.

## Rules worth knowing

- One subscription per account. Expiry is Unix seconds and never goes beyond now + 2 years (v0.1). A sale or ISSUE that would pass it is refused with `Subscription would go past the 2 year cap`. Nothing is trimmed. An active renewal extends from the current expiry, so paying early loses nothing.
- Renewal grace of 3 days keeps the account's list age. A constant, not an admin setting, so nobody can move it between someone's lapse and renewal.
- Every subscriber is in the rewards list exactly once. Renewals never add a second entry, so nobody can be paid twice. REVOKE writes the value 1 instead of deleting, which keeps the list and the subscription record in step. Only `UNLIST` removes an entry, and only outside a round and after the 3 day grace.
- With a base URI set, a paid sale is accepted only if its URIToken can be sent. If it cannot, the whole payment is refused and nothing is saved. `NOURI` skips the URIToken.
- SET_SUB and SET_CFG validate every param first, check reserve for any new key, then write. A refused call writes nothing.
- Admin actions need the `ADMIN` install param. Without it, or when it equals the host, every admin action is refused.
- The `cbak` acts only on this hook's own URIToken Remits. It clears the sale's cost from `SUB_BIF` and, when the Remit failed, writes a `SUBDUE:` record. The callback of the KICK CronSet is ignored. The cbak never emits.

## State

Writes: `SUB_PRICE`, `SUB_DUR`, `SUB_COUNT`, `SUB_URI`, `SUB_M_CNT`, `SUB_Y_CNT`, `SUB_BIF`, `SUBDUE:<account>`, `SUB:<account>`, `DAO_THRESH`, `DAO_CLMWIN`, `DAO_MIN_STK`, `DAO_MIN_DUR`, `DAO_MIN_CLW`, `DAO_SLOTMAX`, `DAO_MAXCRE`, `DAO_GRACE`, `DAO_PAUSED` (main), and `CFG`, `LIST`, `I`, `A` (`RWD`). `SUBDUE:<account>` is written by the cbak and deleted by URICLAIM. Reads `RND` (for UNLIST, KICK and the grace rule), the account's Cron object (for KICK), the DAO and buyer account objects (balance, owner count, flags) and the live reserve from FeeSettings.

## Security notes

- A purchase that cannot be recorded in the rewards list is rolled back whole (the hook is strong), so a payment is never taken without the matching list entry.
- UNLIST refuses while a round is open (COUNTING, OPEN or CLOSING), which keeps list positions stable during the pay cursor.
- KICK is not a free payout machine. It only restarts a dead schedule, once an hour, and only when the free balance can pay the firings it creates.
- The cost of each URIToken (reserve base + one reserve increment + Remit fee) is saved in `SUB_BIF` in the sale ledger. Every slot counts it as not free until the cbak clears it or 7 ledgers pass, so payouts, refunds and WITHDRAW cannot spend it.
- URITokens are transferable and the holder can burn one. The DAO, as issuer, cannot burn it. Holding one is never proof of a subscription. Use `CHECK` or `SUB:<account>`.

## v0.1 URITokens and tiers

- Annual tier: a payment of exactly 10 x `SUB_PRICE` adds one year (31,536,000 s). `SET_SUB` refuses a `PRICE` above UINT64_MAX / 10 with `PRICE is too large for the annual price`.
- `SET_SUB DUR` must be at least 1 hour (3600 s) and at most 1 year.
- `SET_SUB URI`: 1 to 233 bytes of printable ASCII (0x21 to 0x7E), no trailing slash. One zero byte clears it.
- When SET_SUB sets a price or a base URI, and a base URI is stored or being set, the price must be at least 2 x (reserve base + reserve increment) + 10,000 drops (live reserve). A lower price is refused with `PRICE must cover the account reserve, URIToken reserve and fee`.
- `ISSUE` takes an optional `YEAR` (1 byte, value 1) to issue one year. ISSUE never sends a URIToken and never moves the tier counters.
- With a base URI set, a paid sale emits one Remit to the buyer that mints a URIToken with URI `base/m/N` or `base/y/N`. N is the tier counter after the sale. Every paid sale counts, also a `NOURI` sale, so a gap in the numbers is normal.
- The buyer pays for it. The payment must cover the reserve base, one reserve increment and the Remit fee (`Subscription price does not cover the URIToken cost. Contact the DAO admin`). The Remit fee must be at most 10,000 drops (`URIToken fee for this account is above the limit. Payment refused`).
- Early refusals, before anything is written: a URIToken is already due for the buyer (`A URIToken is due for this account. Claim it with URICLAIM or add NOURI`), the buyer has DisallowIncomingRemit, DepositAuth or RequireDestTag set (mask 0x81020000, `This account is not eligible for a URIToken. Clear the flag or add NOURI to subscribe without one`), or the DAO free balance cannot carry the cost (`DAO balance too low to send the subscription URIToken. Send a TOPUP payment`). A NOURI sale skips all of these.
- After the state writes, the hook saves the cost in `SUB_BIF` and emits the Remit. If either step fails the payment is refused (`Could not save URIToken in flight. Payment refused`, `Could not send the subscription URIToken. Payment refused`). There is no one URIToken per ledger limit. Several sales in one ledger each send their own.
- If a Remit fails after the sale (the buyer changed a flag or added a hook, or the Remit was dropped), the cbak writes `SUBDUE:<account>` (14 bytes: tier, serial, ledger, tries) when the DAO balance is at least reserve base + (owner count + state scale) x reserve increment + 150,000 drops. A tecDUPLICATE writes none. While a record exists, a buy is refused unless it carries `NOURI`.
- The buyer sends `URICLAIM` to get it. The wait is 100 ledgers after the record, doubled for each failed claim up to 6,400 (`Wait a little before claiming again`). The claim clears the record first, then emits the Remit with DestinationTag = tries + 1 (at most 255). A failed claim writes the record back with the new count.
