# Xahau DAO hookchain v0.1

Author: @Handy_4ndy
Network: Xahau Testnet only (wss://xahau-test.net, NetworkID 21338). Not on Mainnet.

Xahau DAO is a community fund built from seven hooks on one Xahau account. Members hold a timed subscription, which comes with a URIToken when a base URI is set. Subscribers create proposals and fund them, submit claims and vote with the XAH they staked. The approved winner pulls the stakes that voted for them, and the other funders are refunded. The DAO also claims its monthly reward and shares it with active subscribers.

## The chain

| Slot | Hook | HookHash | Job |
|---|---|---|---|
| 0 | dao_router | 64DFE475B400164F2C8827BB42DAC360B93C905CD0034C2C69EA72F1549FBB96 | routes every Payment and Invoke, checks the subscription gate |
| 1 | dao_subscription | B226FA2F1F8DF6D9EAB0D6EED63537B1E10089402AC88D9D74B0C9EFD5CDD180 | subscriptions, URITokens, admin settings, rewards list |
| 2 | dao_propose | 90B202B896F75E42E90532D923E7A3A494D88CF276A8EAA82272F6EA437FCA27 | create proposals, add funding, funder index |
| 3 | dao_vote | 077976031C80A8C913D58CE1B0D620623CF5FA5C7E11E293EE06E93C1EC82E0D | claims, votes, cancel, strike |
| 4 | dao_payout | E6111FCEBE27DBC3ABF75EC32E228D00490B10A43CCF3463A6DE613C75C07FBF | payouts, claim, manual refund, limited withdraw, escrow, recover, prune |
| 5 | dao_refund | 99206CD2FE140E8F2DEEC93B810D26750F6BA413411E979590E159DEBF2D0DA9 | refunds every funder of a finished proposal, up to 30 |
| 6 | dao_autoclaim | CE1CD28DF5DC938245FCB56517C748398645FEB5865F813A9721333305FE4C3A | monthly reward claim and equal-share payouts (Cron, GenesisMint) |

Sizes and sha256 values are in hooks/wasm/hashes.csv. Guard worst cases are in hooks/wasm/wce.csv. A HookHash is the first 32 bytes of the SHA-512 of the wasm.

## Live Testnet host

| Host | Admin | Install tx |
|---|---|---|
| rUbLUsCWkqXQ2RzthuFMCYJtGAwwEE9aDU | rDL5cHB5Uo7o3VVfvAk5rJS3QucESwqXFK | 9FAEB76AAB8B1C165F5161DB149C245E003F9B39B7F6CE166F007C22D850E851 |

Details are in docs/DEPLOYMENT.md.

## Contents

| Path | What it is |
|---|---|
| build.sh | builds the 7 hooks and compares them with hooks/wasm/hashes.csv |
| hooks/src | the 7 hook sources |
| hooks/include | the shared header dao_common.h and the hook API headers |
| hooks/wasm | the 7 compiled wasm files, hashes.csv and wce.csv |
| abi | ABI manifests and hook state descriptions for explorers |
| docs/OVERVIEW.md | the whole hookchain explained in order |
| docs/hooks | one page per hook |
| docs/INSTALL.md | slot order, HookOn, HookCanEmit, flags and install parameters |
| docs/DEPLOYMENT.md | the live Testnet host |
| docs/STATE_REFERENCE.md | every state key, namespace and layout |
| docs/ABI_REFERENCE.md | every action: parameters, amounts and results |
| docs/MESSAGES.md | every result message per hook |
| docs/REWARDS.md | the monthly reward cycle |
| MANIFEST.csv | every file with its sha256 and purpose |

## Build

Run `./build.sh` from the repo root. It builds the 7 hooks from hooks/src and hooks/include into build/, and prints each hook's size, sha256 and HookHash with match or mismatch against hooks/wasm/hashes.csv. `./build.sh <dir>` writes to another folder. The toolchain is xrpl-hooks-compiler v1.27 (clang-15, wasm-ld, hook-cleaner, guard_checker) plus wasm-opt, in the folder named by XAHAU_TOOLCHAIN (default /workspace/xahau_toolchain).
