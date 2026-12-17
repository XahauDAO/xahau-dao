# Xahau DAO v0.1 - Install reference

Author: @Handy_4ndy
Network: Xahau Testnet only (wss://xahau-test.net, NetworkID 21338). Not on Mainnet.

This page lists the slot order, HookOn, HookCanEmit, flags and install parameters of the seven hooks, and the steps that set up slot 6. Install on a fresh host only. There is no in-place upgrade from older builds.

## 1. Slots

All seven hooks go into one SetHook, in slot order 0 to 6. The array index is the slot.

| Slot | Hook | HookOn | HookCanEmit | Flags | Install params | HookHash |
|---|---|---|---|---|---|---|
| 0 | dao_router | Payment + Invoke | nothing | 1 | H_SUB, H_PRO, H_VOT, H_PAY | 64DFE475B400164F2C8827BB42DAC360B93C905CD0034C2C69EA72F1549FBB96 |
| 1 | dao_subscription | Payment + Invoke | CronSet (KICK) + Remit (URIToken) | 1 | ADMIN | B226FA2F1F8DF6D9EAB0D6EED63537B1E10089402AC88D9D74B0C9EFD5CDD180 |
| 2 | dao_propose | Payment only | nothing | 1 | none | 90B202B896F75E42E90532D923E7A3A494D88CF276A8EAA82272F6EA437FCA27 |
| 3 | dao_vote | Invoke only | nothing | 1 | none | 077976031C80A8C913D58CE1B0D620623CF5FA5C7E11E293EE06E93C1EC82E0D |
| 4 | dao_payout | Invoke only (+ cbak) | Payment only | 1 | ADMIN | E6111FCEBE27DBC3ABF75EC32E228D00490B10A43CCF3463A6DE613C75C07FBF |
| 5 | dao_refund | Invoke only (+ cbak) | Payment only | 1 | none | 99206CD2FE140E8F2DEEC93B810D26750F6BA413411E979590E159DEBF2D0DA9 |
| 6 | dao_autoclaim | Cron (92) + GenesisMint (96) | Payment + CronSet + ClaimReward | 5 | none | CE1CD28DF5DC938245FCB56517C748398645FEB5865F813A9721333305FE4C3A |

Flags 1 is hsfOVERRIDE. Flags 5 is hsfOVERRIDE | hsfCOLLECT. The ledger keeps the collect bit (4) on slot 6.

## 2. Masks

HookOn:

| Hooks | HookOn |
|---|---|
| Payment + Invoke (slots 0, 1) | FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF7FFFFFFFFFFFFFFFFFFBFFFFE |
| Payment only (slot 2) | FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFBFFFFE |
| Invoke only (slots 3, 4, 5) | FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF7FFFFFFFFFFFFFFFFFFBFFFFF |
| Cron + GenesisMint (slot 6) | FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEEFFFFFFFFFFFFFFFFFBFFFFF |

HookCanEmit:

| Slots | May emit | HookCanEmit |
|---|---|---|
| 0, 2, 3 | nothing | FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFBFFFFF |
| 1 | CronSet (93) and Remit (95) | FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF5FFFFFFFFFFFFFFFFFBFFFFF |
| 4, 5 | Payment (0) only | FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFBFFFFE |
| 6 | Payment (0), CronSet (93) and ClaimReward (98) | FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFBDFFFFFFFFFFFFFFFFFBFFFFE |

Set HookOn and HookCanEmit on every slot. HookNamespace is 64 zero hex characters on every slot. HookApiVersion is 0 when CreateCode is present. Never set HookName.

## 3. Install parameters

Parameter names and values are uppercase hex with no 0x prefix. A name is its ASCII bytes as hex.

### 3.1 Slot 0: H_SUB, H_PRO, H_VOT, H_PAY

Each value is the 32 byte HookHash of one of slots 1 to 4. The router refuses a missing value, a wrong length, or two equal values. It cannot tell a swapped pair, so check each one against this table.

| Name | Name hex | Value (HookHash) |
|---|---|---|
| H_SUB | 485F535542 | B226FA2F1F8DF6D9EAB0D6EED63537B1E10089402AC88D9D74B0C9EFD5CDD180 |
| H_PRO | 485F50524F | 90B202B896F75E42E90532D923E7A3A494D88CF276A8EAA82272F6EA437FCA27 |
| H_VOT | 485F564F54 | 077976031C80A8C913D58CE1B0D620623CF5FA5C7E11E293EE06E93C1EC82E0D |
| H_PAY | 485F504159 | E6111FCEBE27DBC3ABF75EC32E228D00490B10A43CCF3463A6DE613C75C07FBF |

### 3.2 Slots 1 and 4: ADMIN

ADMIN is the 20 byte AccountID of the admin account, 40 hex characters. Set it explicitly on both slots, with the same value. A missing ADMIN, or ADMIN equal to the host account, disables every admin action. A hook definition keeps the ADMIN of the SetHook that first published it, and a later install that leaves ADMIN out inherits that value.

## 4. Slot 6 setup

Do these from the host after the install:

1. Enable weak-TSH collect, so slot 6 runs on Cron and GenesisMint:

       { "TransactionType": "AccountSet", "Account": "<DAO_HOST>", "SetFlag": 11, "NetworkID": 21338 }

2. Set the subscription price and duration with SET_SUB, and any other DAO settings with SET_CFG.
3. Send the install CronSet from the host:

       { "TransactionType": "CronSet", "Account": "<DAO_HOST>", "StartTime": 0, "RepeatCount": 2, "DelaySeconds": 10800, "NetworkID": 21338 }

## 5. Check the install

Read the host hook object:

    { "command": "account_objects", "account": "<DAO_HOST>", "type": "hook", "ledger_index": "validated" }

Check that:

1. There are seven slots.
2. Each HookHash matches the table in section 1.
3. HookNamespace is 64 zeros on every slot.
4. HookOn and HookCanEmit match section 2, and slot 6 carries the collect flag.
5. Slot 0 holds the four H_ values from section 3.1, each in the right place.
6. Slots 1 and 4 hold the same 20 byte ADMIN, not the host account (unless admin actions should be off).
