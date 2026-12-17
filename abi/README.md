# Xahau DAO v0.1 - ABI files

Author: @Handy_4ndy

These files describe the hook state of the seven Xahau DAO hooks in the XahauWin manifest format, so an explorer can decode and label each HookState entry.

| File | Hook | HookHash |
|---|---|---|
| 0_dao_router.* | slot 0 router | 64DFE475B400164F2C8827BB42DAC360B93C905CD0034C2C69EA72F1549FBB96 |
| 1_dao_subscription.* | slot 1 subscription | B226FA2F1F8DF6D9EAB0D6EED63537B1E10089402AC88D9D74B0C9EFD5CDD180 |
| 2_dao_propose.* | slot 2 propose | 90B202B896F75E42E90532D923E7A3A494D88CF276A8EAA82272F6EA437FCA27 |
| 3_dao_vote.* | slot 3 vote | 077976031C80A8C913D58CE1B0D620623CF5FA5C7E11E293EE06E93C1EC82E0D |
| 4_dao_payout.* | slot 4 payout | E6111FCEBE27DBC3ABF75EC32E228D00490B10A43CCF3463A6DE613C75C07FBF |
| 5_dao_refund.* | slot 5 refund | 99206CD2FE140E8F2DEEC93B810D26750F6BA413411E979590E159DEBF2D0DA9 |
| 6_dao_autoclaim.* | slot 6 autoclaim | CE1CD28DF5DC938245FCB56517C748398645FEB5865F813A9721333305FE4C3A |
| proposal_namespace.* | Xahau DAO Proposal Namespace (reference, not tied to one HookHash) | none |

- *.manifest.json is the full manifest: name, description, readme, namespaces and the ABI.
- *.hookStates.json is the ABI array on its own, which is what the explorer ABI box takes.
- The router and the refund hook write no key kind of their own, so their arrays are empty.

Namespaces: the main namespace is 32 zero bytes. The rewards namespace is ASCII "RWD" padded to 32 bytes. Each proposal slot namespace is ASCII "PRP" plus the two digit slot number 00 to 63, padded to 32 bytes.

The human readable list of every state key is in docs/STATE_REFERENCE.md.
