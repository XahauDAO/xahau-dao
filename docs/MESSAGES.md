# Result messages by hook (v0.1 build)

Author: @Handy_4ndy

Generated from the C sources. Do not edit by hand. Every string below is the exact text the hook returns in `HookReturnString`.

How to read a result: an accepted run ends the transaction with `tesSUCCESS` and the hook returns an "accept" string. A rollback ends with `tecHOOK_REJECTED` and a "reject" string. A "result" row is a message chosen at run time and returned through an accept. The string is in `meta.HookExecutions[].HookExecution.HookReturnString` (hex encoded, decode as ASCII). The `HookReturnCode` of an accept is the source line number, except where noted (create returns the new proposal ID, `Some refunds are waiting` returns the number waiting, `Refunds done` returns the number of refunds emitted).

Slot 6 messages are indexed text (the hook picks one of 37 fixed strings, m0 to m36), so the compound claim-step messages are listed whole.

Slot 5 is the new v0.1 refund hook. Its router message is `Routed to Refund` (REFALL only). On every other Invoke the router does not skip slot 5, so its messages follow the slot 4 message in `HookExecutions`. Read the last execution that is not slot 5 for the action result (see `ABI_REFERENCE.md` section 1.4).

The Line column is the source line in the v0.1 sources. Do not key a front end on it.


## Slot 0 router (dao_router.c)

| Kind | Message | Line |
|---|---|---|
| reject | `Could not read hook account` | 40 |
| reject | `Could not read sender` | 44 |
| reject | `H_SUB install param must be 32 bytes` | 49 |
| reject | `H_PRO install param must be 32 bytes` | 50 |
| reject | `H_VOT install param must be 32 bytes` | 51 |
| reject | `H_PAY install param must be 32 bytes` | 52 |
| reject | `Router install params must be four different hashes` | 56 |
| accept | `Outgoing allowed` | 65, 112 |
| reject | `Pass TOPUP alone, without TASK or ID` | 82 |
| reject | `Active DAO subscription required` | 86, 136 |
| accept | `Routed to Propose` | 88 |
| accept | `Routed to Subscription` | 91, 105 |
| reject | `Unsupported tx type` | 95 |
| accept | `Routed to Payout` | 122 |
| accept | `Routed to Refund` | 129 |
| accept | `Routed to Vote` | 138 |
| reject | `Unknown DAO action` | 141 |

## Slot 1 subscription (dao_subscription.c)

| Kind | Message | Line |
|---|---|---|
| reject | `Could not read hook account` | 232 |
| reject | `Could not read sender` | 236 |
| reject | `ACC param is missing or is not 20 bytes` | 272, 282, 618 |
| accept | `Subscription active` | 275 |
| accept | `Subscription inactive` | 276 |
| reject | `A rewards round is in progress. Try again when it ends` | 283 |
| reject | `Account is not on the subscriber list` | 286 |
| reject | `Subscription still active` | 287 |
| reject | `Subscription is in its renewal grace period` | 288 |
| reject | `Subscriber list is out of step. Contact the DAO admin` | 294, 298, 746, 752 |
| reject | `Could not save subscriber list` | 301, 305, 758, 760 |
| accept | `Subscriber removed from the list` | 306 |
| reject | `Rewards schedule is running. Nothing to restart` | 321 |
| reject | `Rewards schedule was restarted recently. Try again later` | 323 |
| reject | `Could not restart the rewards schedule` | 324, 342, 346, 356 +1 |
| reject | `DAO balance too low to restart the open rewards round. Send a TOPUP payment` | 351 |
| reject | `DAO balance too low to restart the rewards schedule` | 353 |
| accept | `Rewards schedule restarted` | 360 |
| reject | `No URIToken is due for this account` | 369 |
| reject | `Wait a little before claiming again` | 374 |
| reject | `Due URIToken record is malformed. Contact the DAO admin` | 376 |
| reject | `No URIToken base is set. Contact the DAO admin` | 380 |
| reject | `Could not prepare the URIToken. Claim refused` | 382, 388 |
| reject | `This account is not eligible for a URIToken. Clear the flag and claim again` | 383 |
| reject | `URIToken fee for this account is above the limit. Claim refused` | 389 |
| reject | `DAO balance too low to send the URIToken. Try again later` | 392 |
| reject | `Could not clear the due URIToken record` | 395 |
| reject | `Could not save URIToken in flight. Claim refused` | 396 |
| reject | `Could not send the URIToken. Claim refused` | 397 |
| accept | `URIToken claimed. It will arrive in a few ledgers` | 398 |
| reject | `Unknown DAO action` | 403 |
| reject | `DAO is not paused` | 415 |
| reject | `Could not save pause flag` | 416, 422 |
| accept | `DAO resumed` | 417 |
| reject | `DAO is already paused` | 419 |
| accept | `DAO paused. New proposals are blocked` | 423 |
| reject | `PRICE must be 8 bytes and above zero` | 432 |
| reject | `PRICE is too large for the annual price` | 434 |
| reject | `DUR must be 8 bytes and above zero` | 437 |
| reject | `DUR must be at most 1 year` | 439 |
| reject | `DUR must be at least 1 hour` | 441 |
| reject | `URI must be 1 to 233 bytes of printable ASCII or one zero byte to clear` | 451, 460 |
| reject | `Base URI must not end with a slash` | 462 |
| reject | `Pass PRICE, DUR or URI` | 465 |
| reject | `PRICE must cover the account reserve, URIToken reserve and fee` | 475 |
| reject | `Could not save price` | 484 |
| reject | `Could not save duration` | 486 |
| reject | `Could not clear base URI` | 488 |
| reject | `Could not save base URI` | 490 |
| accept | `Subscription settings updated` | 491 |
| reject | `THRESH must be 1 byte from 10 to 100` | 500 |
| reject | `CLAIM_WIN must be 8 bytes from 1 second to 1 year` | 503 |
| reject | `MIN_STAKE must be 8 bytes and at least 0.1 XAH` | 506 |
| reject | `MIN_DUR must be 10 seconds to 1 year` | 510 |
| reject | `MIN_CLW must be 10 seconds to 1 year` | 513 |
| reject | `MAX_SLOTS must be 1 byte from 1 to 64` | 517 |
| reject | `MAX_PER_CREATOR must be 1 byte from 1 to 64` | 520 |
| reject | `GRACE must be 8 bytes from 1 day to 1 year` | 523 |
| reject | `RWD_KEEP must be 1 byte from 5 to 50` | 528 |
| reject | `RWD_BATCH must be 1 byte from 10 to 50` | 531 |
| reject | `RWD_HOLD must be 1 byte, 0 or 1` | 534 |
| reject | `RWD_GAP must be 8 bytes from 0 to 3600 seconds` | 537 |
| reject | `RWD_BUFFER must be 8 bytes from 1 hour to 7 days` | 540 |
| reject | `RWD_MIN must be 8 bytes from 1000 drops to 1000 XAH` | 543 |
| reject | `RWD_HOLDMAX must be 8 bytes from 1 day to 365 days` | 546 |
| reject | `RWD_MINAGE must be 8 bytes from 0 to 30 days` | 549 |
| reject | `Pass THRESH, CLAIM_WIN, MIN_STAKE, MIN_DUR, MIN_CLW, MAX_SLOTS, MAX_PER_CREATOR, GRACE or a RWD_ setting` | 555 |
| reject | `Default claim window cannot be below minimum claim window` | 564 |
| reject | `Could not save threshold` | 588 |
| reject | `Could not save claim window` | 590 |
| reject | `Could not save minimum stake` | 592 |
| reject | `Could not save minimum duration` | 594 |
| reject | `Could not save minimum claim window` | 596 |
| reject | `Could not save slot cap` | 598 |
| reject | `Could not save creator cap` | 600 |
| reject | `Could not save grace period` | 602 |
| reject | `Could not save reward settings` | 613 |
| accept | `DAO settings updated` | 614 |
| reject | `No subscription to revoke` | 625 |
| reject | `Could not revoke subscription` | 626 |
| accept | `Subscription revoked` | 627 |
| reject | `YEAR must be 1 byte with value 1` | 633 |
| reject | `Subscription duration not set` | 635 |
| reject | `Unsupported tx type` | 642 |
| accept | `Outgoing allowed` | 645 |
| reject | `Amount must be above zero` | 654 |
| accept | `DAO topped up` | 655 |
| reject | `Subscription sales are not set up` | 659 |
| reject | `Payment must match subscription price` | 665 |
| reject | `Subscription would go past the 2 year cap` | 684 |
| reject | `NOURI must be 1 byte with value 1` | 710 |
| reject | `A URIToken is due for this account. Claim it with URICLAIM or add NOURI` | 719 |
| reject | `This account is not eligible for a URIToken. Clear the flag or add NOURI to subscribe without one` | 723 |
| reject | `URIToken fee for this account is above the limit. Payment refused` | 728 |
| reject | `Subscription price does not cover the URIToken cost. Contact the DAO admin` | 731 |
| reject | `DAO balance too low to send the subscription URIToken. Send a TOPUP payment` | 734 |
| reject | `Subscriber list record is missing. Contact the DAO admin` | 748 |
| reject | `Could not save subscription` | 763 |
| reject | `Could not save subscription count` | 765 |
| reject | `Could not save subscription counter` | 767 |
| accept | `Subscription issued` | 770 |
| reject | `Could not save URIToken in flight. Payment refused` | 777 |
| reject | `Could not send the subscription URIToken. Payment refused` | 779 |
| accept | `DAO subscription renewed. No URIToken sent as requested` | 783 |
| accept | `DAO subscription activated. No URIToken sent as requested` | 785 |
| accept | `DAO subscription renewed` | 787 |
| accept | `DAO subscription activated` | 788 |

## Slot 2 propose (dao_propose.c)

| Kind | Message | Line |
|---|---|---|
| reject | `Could not read hook account` | 58 |
| reject | `Could not read sender` | 62 |
| reject | `Unsupported tx type` | 65 |
| accept | `Outgoing allowed` | 68 |
| reject | `Amount must be above zero` | 73 |
| reject | `Amount below DAO minimum stake` | 80 |
| reject | `Amount overflow` | 90, 347 |
| reject | `Pass TASK or ID, not both` | 95 |
| reject | `New proposals are paused by the admin` | 102 |
| reject | `You already have the maximum number of live proposals. Wait for one of them to finish` | 112 |
| reject | `All proposal slots are in use or waiting for cleanup. Run PRUNE on a finished proposal to free one` | 152 |
| reject | `TASK must be 1 to 256 bytes` | 159 |
| reject | `DUR param is missing or is not 8 bytes` | 163 |
| reject | `DUR must be 8 bytes from 1 second to 1 year` | 166 |
| reject | `DUR is below the DAO minimum duration (DAO_MIN_DUR)` | 172 |
| reject | `CANCEL must be 0 or 1` | 178 |
| reject | `OPEN must be 0 or 1` | 184 |
| reject | `THRESH must be 1 byte from 10 to 100` | 193 |
| reject | `CLAIM_WIN must be 8 bytes from 1 second to 1 year` | 204 |
| reject | `Claim window is below the DAO minimum (DAO_MIN_CLW)` | 217 |
| reject | `Create needs DAO minimum stake plus a state deposit of 13 state entries` | 222 |
| reject | `Could not save proposal state` | 275, 366 |
| reject | `ID param is missing or is not 8 bytes` | 285 |
| reject | `ID must be greater than zero` | 288 |
| reject | `Proposal not found` | 301 |
| reject | `Proposal record is incomplete` | 305 |
| reject | `Proposal is not open` | 307 |
| reject | `Proposal deadline has passed` | 309 |
| reject | `Proposal is closed to outside funding` | 311 |
| reject | `Funding closed once votes reach 10 percent of the proposal funding` | 317 |
| reject | `Claimants cannot fund this proposal` | 320 |
| reject | `Voters cannot add stake after voting` | 324 |
| reject | `This proposal already has 30 funders. Existing funders can still add to their stake` | 334 |
| reject | `First stake needs DAO minimum stake plus a state deposit of 2 state entries` | 342 |
| reject | `First stake needs DAO minimum stake plus a state deposit of 1 state entry` | 344 |
| reject | `Could not save the funder list` | 359 |
| accept | `Funding added to proposal` | 368 |

## Slot 3 vote (dao_vote.c)

| Kind | Message | Line |
|---|---|---|
| reject | `Could not read hook account` | 46 |
| reject | `Could not read sender` | 50 |
| reject | `Unsupported tx type` | 53 |
| reject | `Unknown DAO action` | 57 |
| reject | `Proposal not found` | 76 |
| reject | `Proposal record is incomplete` | 80 |
| reject | `Proposal is not open` | 82 |
| reject | `Proposal is not cancellable` | 94 |
| reject | `Only the proposal creator can cancel` | 96 |
| reject | `Cannot cancel once votes reach 10 percent of the proposal funding` | 98 |
| reject | `Could not save proposal state` | 107 |
| accept | `Proposal canceled. Contributors can refund` | 108 |
| reject | `Only the proposal creator can strike a claim` | 115 |
| reject | `TARGET param is missing or is not 20 bytes` | 118 |
| reject | `Claim not found` | 121 |
| reject | `Cannot strike a claim that already has votes` | 124 |
| reject | `Could not strike claim` | 127 |
| reject | `Could not save claim count` | 129, 172 |
| accept | `Zero-vote claim struck` | 130 |
| reject | `Proposal deadline has passed` | 134 |
| reject | `Contributors cannot claim this proposal` | 141 |
| reject | `Cannot edit claim after votes exist` | 150 |
| reject | `PROOF must be 1 to 256 bytes` | 160 |
| reject | `Claim limit reached for this proposal (max 32 claims)` | 166 |
| reject | `Could not save claim` | 170 |
| accept | `Claim submitted` | 173 |
| reject | `DEST param is missing or is not 20 bytes` | 179 |
| reject | `Cannot vote for your own claim` | 181 |
| reject | `No claim found for candidate` | 185 |
| reject | `No XAH stake on this proposal` | 190 |
| reject | `CHG param must be 1 byte equal to 1` | 201 |
| reject | `Vote receipt has a bad length` | 213 |
| reject | `No earlier vote to change. Vote first` | 220 |
| reject | `You have already changed your vote on this proposal` | 222 |
| reject | `Already voting for this claimant` | 224 |
| reject | `Vote receipt does not match your stake` | 226 |
| reject | `Vote totals out of balance` | 231 |
| reject | `Already voted for another claimant` | 236 |
| reject | `Already voted with full stake` | 237 |
| reject | `Could not save vote` | 272, 278, 281 |
| reject | `Could not save vote result` | 298 |
| accept | `Vote changed. Winner can now claim` | 300 |
| accept | `Vote passed. Winner can now claim` | 301 |
| accept | `Vote changed` | 305 |
| accept | `Vote recorded` | 306 |

## Slot 4 payout (dao_payout.c)

| Kind | Message | Line |
|---|---|---|
| reject | `Could not save owed balance` | 178, 1064 |
| reject | `Could not settle pending payout` | 189, 199 |
| reject | `Could not restore withdraw time` | 210, 213 |
| reject | `Could not restore proposal` | 225, 235, 243 |
| reject | `Could not restore stake` | 250 |
| reject | `Could not read hook account` | 294, 448 |
| reject | `Could not read emitted tx id` | 299 |
| accept | `No pending record for this emit` | 304 |
| accept | `Emitted payment settled` | 344, 353, 390 |
| accept | `Withdraw failed. Pending XAH released` | 346 |
| accept | `Emitted payment settled. Its proposal slot was not found` | 354 |
| accept | `Owed payout failed. Amount kept as owed` | 359 |
| accept | `Emit record points to a proposal that is not in its slot. Amount kept as owed` | 360, 514 |
| accept | `Emitted payment settled. Proposal clean skipped, use PRUNE` | 387 |
| accept | `Emitted payment settled. Proposal cleaned` | 388 |
| reject | `Could not save claim fail count` | 420 |
| reject | `Could not close claim window` | 425 |
| accept | `Payout failed 3 times. Claim window closed, funders can refund. Fee covered by the DAO` | 427 |
| accept | `Payout failed 3 times. Claim window closed, funders can refund` | 428 |
| accept | `Payout failed. Proposal restored, fee covered by the DAO` | 435 |
| accept | `Payout failed. Proposal restored` | 436 |
| accept | `Refund failed. Stake restored` | 438 |
| reject | `Could not read sender` | 452 |
| reject | `Unsupported tx type` | 455 |
| reject | `Unknown DAO action` | 461 |
| reject | `EHASH param is missing or is not 32 bytes` | 484 |
| reject | `Pending emit not found` | 488 |
| reject | `Emit not expired yet` | 490 |
| reject | `Could not build emitted keylet` | 494 |
| reject | `Emitted payment still in ledger` | 496 |
| accept | `Stranded emit recovered` | 507, 513, 519 |
| reject | `SLOT must be 1 byte from 0 to 63` | 540, 610, 818 |
| reject | `SLOT does not match the proposal ID` | 543, 830 |
| reject | `Slot is not in use` | 546, 1163 |
| reject | `Proposal ID does not match the slot` | 550, 597, 661 |
| result | `Slot repaired and freed` | 555 |
| reject | `ACC param is missing or is not 20 bytes` | 569, 826 |
| reject | `ID param is missing or is not 8 bytes` | 571 |
| reject | `Pass ACC or ACCS, not both` | 573 |
| reject | `ACCS must hold 1 to 12 accounts of 20 bytes` | 575 |
| reject | `No admin account is set. Admin actions are disabled` | 581 |
| reject | `Only the DAO admin can delete raw keys` | 583 |
| reject | `KEYS must hold 1 to 8 keys of 32 bytes` | 585 |
| reject | `ID must be greater than zero` | 591, 654 |
| reject | `Proposal not found` | 595, 659, 850 |
| reject | `Proposal is still active` | 605, 685, 704 |
| reject | `Slot is in use. Pass the proposal ID instead` | 616 |
| reject | `Pass ID or SLOT with KEYS` | 619 |
| reject | `Every key must start with the proposal ID` | 631 |
| reject | `Could not prune proposal keys` | 635, 722 |
| reject | `Nothing to prune` | 640, 726 |
| accept | `Raw keys pruned` | 641 |
| reject | `Pass ACC, ACCS or ID` | 648 |
| reject | `Use UNLIST to remove an expired subscription` | 649 |
| reject | `A payout is still in flight. Wait for it to settle or run RECOVER` | 683, 861 |
| result | `Proposal slot freed` | 687 |
| accept | `Proposal account keys pruned` | 727 |
| result | `Proposal metadata pruned` | 732 |
| reject | `Nothing is owed to this account` | 743 |
| reject | `DEST param is missing or is not 20 bytes` | 761 |
| reject | `No withdrawable surplus` | 772, 787 |
| reject | `Only one withdraw is allowed every 30 days` | 777 |
| reject | `AMOUNT must be 8 bytes and above zero` | 796 |
| reject | `Requested amount exceeds surplus` | 798 |
| reject | `Withdraw is limited to 20 percent of the free balance` | 800 |
| reject | `Proposal is not approved for payout` | 877 |
| reject | `Only the approved winner can claim` | 879 |
| reject | `Claim window expired. Proposal is refundable` | 881 |
| reject | `Nothing left to claim` | 887 |
| reject | `Vote receipt has a bad length` | 899 |
| reject | `Your stake was moved to the owed balance. Use OWED to withdraw it` | 908 |
| reject | `Your stake was already settled when the proposal was claimed` | 910 |
| reject | `Your stake was already refunded` | 912 |
| reject | `No refundable stake found` | 913 |
| reject | `Your stake went to the winning claim` | 921 |
| reject | `Your stake backs the approved claim` | 923 |
| reject | `Proposal is not refundable yet` | 927 |
| reject | `An open proposal can only be refunded early while the DAO is paused` | 932 |
| reject | `Proposal is approved. The winner can claim until the claim window ends` | 934 |
| reject | `Proposal is not finished yet` | 938 |
| reject | `The grace period for this proposal has not ended` | 945 |
| reject | `This stake was already refunded` | 952 |
| reject | `None of the listed accounts hold a stake in this proposal` | 953 |
| reject | `Could not save proposal state` | 967, 970, 1033, 1045 +1 |
| reject | `Could not reserve emit` | 987 |
| reject | `Could not price emit fee` | 994 |
| reject | `Could not load account` | 999 |
| reject | `Account has DepositAuth set. Payout would fail` | 1000 |
| reject | `Account has RequireDestTag set. Payout would fail` | 1001 |
| reject | `Account has hooks installed. Payout could fail` | 1002 |
| reject | `Surplus too small for emit fee` | 1005 |
| reject | `Owed amount is below the emit fee` | 1006 |
| reject | `Amount too small to cover emit fee` | 1007 |
| reject | `DAO reserve too low. Send a TOPUP payment` | 1017 |
| reject | `Could not clear stake` | 1041, 1116 |
| reject | `Could not save pending payout` | 1051 |
| reject | `Could not save withdraw time` | 1055 |
| reject | `Payout emit failed` | 1070, 1089 |
| reject | `Could not save pending record` | 1086 |
| accept | `Surplus withdrawn` | 1093 |
| accept | `Proposal payout emitted` | 1095 |
| accept | `Admin refund emitted` | 1097 |
| accept | `Owed amount emitted` | 1099 |
| accept | `Refund emitted` | 1100 |
| reject | `DAO reserve too low for new state. Send a TOPUP payment` | 1113 |
| result | `Stake moved to the owed balance. The owner can withdraw it with OWED` | 1124 |
| result | `Account keys cleaned. No refund was due` | 1127 |
| reject | `Could not prune proposal` | 1139 |
| reject | `Could not build namespace keylet` | 1150 |
| reject | `Slot namespace is not empty. Run PRUNE first` | 1154 |
| accept | `This proposal slot still holds old keys. Ask anyone to run PRUNE to clean it` | 1156 |
| reject | `This proposal slot still holds old keys. Prune the listed accounts first` | 1157 |
| reject | `Could not free proposal slot` | 1169 |

## Slot 5 refund (dao_refund.c)

| Kind | Message | Line |
|---|---|---|
| reject | `Could not save owed balance` | 128 |
| reject | `Could not settle pending payout` | 139, 149 |
| reject | `Could not restore proposal` | 162, 172, 180 |
| reject | `Could not restore stake` | 187 |
| reject | `Could not read hook account` | 211 |
| reject | `Could not read emitted tx id` | 214 |
| accept | `No pending record for this emit` | 218 |
| accept | `Refund settled. Its proposal slot was not found` | 250 |
| accept | `Emit record points to a proposal that is not in its slot. Amount kept as owed` | 252 |
| accept | `Refund settled. Proposal clean skipped, use PRUNE` | 271 |
| accept | `Refund settled. Proposal cleaned` | 272 |
| accept | `Refund settled` | 274 |
| accept | `Refund failed. Stake restored` | 277 |
| accept | `Refund: nothing to do` | 288, 333 |
| reject | `ID param is missing or is not 8 bytes` | 296 |
| reject | `This proposal is not finished or has no funder list. Nothing to refund` | 332 |
| reject | `Could not save pending record` | 437 |
| reject | `Could not clear stake` | 452 |
| reject | `Could not save proposal state` | 462 |
| accept | `Some refunds are waiting for reserve. They run on a later DAO action` | 465 |
| accept | `Refunds done. Proposal clean skipped, use PRUNE` | 469 |
| accept | `Refunds done. Proposal cleaned` | 470 |
| accept | `Refunds done` | 472 |

## Slot 6 autoclaim (dao_autoclaim.c)

| Kind | Message | Line |
|---|---|---|
| accept (weak) | `AutoClaim: pass` | 55 |
| accept (weak) | `Rewards: mint not from genesis. Ignored` | 56 |
| accept (weak) | `Rewards: reward amount could not be read. Reward kept by the DAO` | 57 |
| accept (weak) | `Rewards: a round is still open. Reward carried to the next round` | 58 |
| accept (weak) | `Rewards are on hold. Reward carried to the next round` | 59 |
| accept (weak) | `Rewards: no subscribers. Reward carried to the next round` | 60 |
| accept (weak) | `Rewards: share is below the minimum. Reward carried to the next round` | 61 |
| accept (weak) | `Rewards: the DAO part does not cover the round costs. Reward carried to the next round` | 62 |
| accept (weak) | `Rewards: reward received. Counting active subscribers` | 63 |
| accept (weak) | `Rewards: counting subscribers` | 64 |
| accept (weak) | `Rewards: no active subscribers. Reward carried to the next round` | 65 |
| accept (weak) | `Rewards round opened` | 66 |
| accept (weak) | `Rewards are on hold. The open round was carried to the next round` | 67 |
| accept (weak) | `Rewards: DAO balance too low for this batch. Waiting` | 68 |
| accept (weak) | `Rewards: the round could not pay its fees. Round carried to the next round` | 69 |
| accept (weak) | `Rewards batch paid` | 70 |
| accept (weak) | `Rewards: waiting for the last batch to settle` | 71 |
| accept (weak) | `Rewards: DAO balance too low. Schedule stopped. Top up the DAO and send KICK` | 72, 77 |
| accept (weak) | `AutoClaim: reward not due yet, next run armed` | 73 |
| accept (weak) | `AutoClaim: cooldown active` | 74 |
| accept (weak) | `AutoClaim: DAO balance too low to claim. Waiting` | 75 |
| accept (weak) | `AutoClaim: reward claimed, next run armed` | 76 |
| accept (weak) | `Rewards round closed. AutoClaim: reward not due yet, next run armed` | 78 |
| accept (weak) | `Rewards round closed. AutoClaim: cooldown active` | 79 |
| accept (weak) | `Rewards round closed. AutoClaim: DAO balance too low to claim. Waiting` | 80 |
| accept (weak) | `Rewards round closed. AutoClaim: reward claimed, next run armed` | 81 |
| accept (weak) | `Rewards round closed. Rewards: DAO balance too low. Schedule stopped. Top up the DAO and send KICK` | 82 |
| accept (weak) | `Rewards: the last reward was not seen. Kept by the DAO. AutoClaim: reward not due yet, next run armed` | 83 |
| accept (weak) | `Rewards: the last reward was not seen. Kept by the DAO. AutoClaim: cooldown active` | 84 |
| accept (weak) | `Rewards: the last reward was not seen. Kept by the DAO. AutoClaim: DAO balance too low to claim. Waiting` | 85 |
| accept (weak) | `Rewards: the last reward was not seen. Kept by the DAO. AutoClaim: reward claimed, next run armed` | 86 |
| accept (weak) | `Rewards: the last reward was not seen. Kept by the DAO. Rewards: DAO balance too low. Schedule stopped. Top up the DAO and send KICK` | 87 |
| accept (weak) | `AutoClaim: ClaimReward emit failed` | 88 |
| accept (weak) | `AutoClaim: CronSet emit failed` | 89 |
| accept (weak) | `AutoClaim: could not save last run` | 90 |
| reject (weak) | `AutoClaim: cbak` | 116 |
| reject (weak) | `AutoClaim: could not read hook account` | 125 |
| reject (weak) | `AutoClaim: could not read ledger time` | 167 |
| reject (weak) | `AutoClaim: could not reserve emits` | 410 |
| reject (weak) | `AutoClaim: could not build emit details` | 428 |
| reject (weak) | `AutoClaim: could not price emit fee` | 432 |

## Shared messages (dao_common.h macros)

These come from macros used by several hooks. Which hook returns them depends on the call site (for example the admin check macro runs in slots 1 and 4).

| Kind | Message | Line |
|---|---|---|
| reject | `ID param is missing or is not 8 bytes` | 412 |
| reject | `ID must be greater than zero` | 414 |
| reject | `Proposal not found` | 422 |
| reject | `Proposal ID does not match the slot` | 423 |
| reject | `ADMIN install param must be 20 bytes` | 441 |
| reject | `No admin account is set. Admin actions are disabled` | 447 |
| reject | `Only the DAO admin can do this` | 448 |
| reject | `Payment is not addressed to the DAO` | 454 |
| reject | `Could not build account keylet` | 460 |
| reject | `Could not load account` | 462 |
| reject | `Could not read account flags` | 464, 466 |
| reject | `Account has DepositAuth set. Payout would fail` | 467 |
| reject | `Account has RequireDestTag set. Payout would fail` | 468 |
| reject | `Could not build hook keylet` | 474 |
| reject | `Account has hooks installed. Payout could fail` | 476 |
| reject | `Partial payments not accepted` | 486 |
| reject | `SendMax not accepted. Send plain XAH` | 489 |
| reject | `DeliverMin not accepted` | 491 |
| reject | `Native XAH only` | 493 |
| reject | `Could not read DAO account` | 523, 524, 528 |
| reject | `DAO reserve too low for new state. Send a TOPUP payment` | 584 |
| reject | `Could not build emit details` | 616 |
| reject | `Could not price emit fee` | 620 |



## Messages built at run time

| Slot | Message | Notes |
|---|---|---|
| 2 propose | `Proposal created. Cancelable C. Open O` | C and O are the digits 0 or 1 for the CANCEL and OPEN flags. The HookReturnCode is the new proposal ID (dao_propose.c lines 50, 278, 279, 280) |
| 1 subscription | (empty) | the callback cbak() of slot 1 accepts with no message (dao_subscription.c line 144, 147, 149, 180, 182, 184, 187, 189, 201, 212, 216, 223) |

