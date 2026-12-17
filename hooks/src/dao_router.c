//**************************************************************
// Xahau DAO v0.1 - Slot 0: Router
// Author: @Handy_4ndy
//
// Sends each tx to the right DAO hook with hook_skip and checks
// the DAO subscription before create, fund and claim submit. VOTE
// and CANCEL are stake backed: dao_vote only lets a funder vote and
// only the creator cancel, so a lapsed or revoked subscription can
// not silence an existing stake. Refunds, payouts, RECOVER, PRUNE
// and the v0.1 cleanup actions do not need a subscription.
// Every hook_skip result is checked, so a wrong install param
// fails closed instead of running the wrong hook.
//
// HookOn: Payment + Invoke. Never Cron, so the slot 6 AutoClaim
// Cron runs without the router. v0.1: slot 5 Refund is not routed.
// It runs on every Invoke and only acts on finished proposals.
// Install params (32B HookHash each, all four different):
//   H_SUB = dao_subscription, H_PRO = dao_propose,
//   H_VOT = dao_vote, H_PAY = dao_payout
// Invokes are routed by ACT (exact length):
//   CHECK SET_SUB ISSUE REVOKE SET_CFG PAUSE UNPAUSE UNLIST KICK URICLAIM -> Subscription
//   SUBMIT -> Vote (subscription)
//   VOTE CANCEL STRIKE -> Vote (stake backed or creator)
//   CLAIM REFUND WITHDRAW RECOVER PRUNE ADMREF SLOTFIX ESCROW OWED
//     -> Payout (no subscription)
//   REFALL -> Refund only (v0.1, slots 1 to 4 skipped)
// Payments: TOPUP alone -> Subscription, TASK or ID -> Propose.
//**************************************************************

#include "dao_common.h"

#define SKIP(h) if (hook_skip((uint32_t)(h), 32, 0) != 1) NO("Router misconfigured. Check H_ install params")

int64_t hook(uint32_t reserved)
{
    _g(1, 1);

    uint8_t hook_acc[20];
    if (hook_account(SBUF(hook_acc)) != 20)
        NO("Could not read hook account");

    uint8_t sender[20];
    if (otxn_field(SBUF(sender), sfAccount) != 20)
        NO("Could not read sender");

    // hook_param truncates long values, so read into 33 bytes and
    // require exactly 32
    uint8_t h_sub[33], h_pro[33], h_vot[33], h_pay[33];
    if (HPARAM(h_sub, "H_SUB") != 32) NO("H_SUB install param must be 32 bytes");
    if (HPARAM(h_pro, "H_PRO") != 32) NO("H_PRO install param must be 32 bytes");
    if (HPARAM(h_vot, "H_VOT") != 32) NO("H_VOT install param must be 32 bytes");
    if (HPARAM(h_pay, "H_PAY") != 32) NO("H_PAY install param must be 32 bytes");
    // The four hashes must differ
    if (EQ32(h_sub, h_pro) || EQ32(h_sub, h_vot) || EQ32(h_sub, h_pay) ||
        EQ32(h_pro, h_vot) || EQ32(h_pro, h_pay) || EQ32(h_vot, h_pay))
        NO("Router install params must be four different hashes");

    int64_t tt = otxn_type();
    int outgoing = EQ20(sender, hook_acc);

    // Outgoing Payments (incl. emitted payouts) skip the whole chain
    if (outgoing && tt == ttPAYMENT)
    {
        SKIP(h_sub); SKIP(h_pro); SKIP(h_vot); SKIP(h_pay);
        OK("Outgoing allowed");
    }

    // Subscription check: SUB:<sender> must be in the future
    uint64_t now = (uint64_t)ledger_last_time() + UNIX_OFFSET;
    SUBKEY(k_sub, sender);
    int subscribed = sget64(k_sub, hook_acc) > now;

    uint8_t tmp[1];

    if (tt == ttPAYMENT)
    {
        // Only payments addressed to the DAO are deposits
        CHECK_DEST_IS_DAO(hook_acc);
        int task_or_id = OPARAM(tmp, "TASK") != DOESNT_EXIST || OPARAM(tmp, "ID") != DOESNT_EXIST;
        // TOPUP never mixes with a create or a fund
        if (OPARAM(tmp, "TOPUP") != DOESNT_EXIST && task_or_id)
            NO("Pass TOPUP alone, without TASK or ID");
        if (task_or_id)
        {
            if (!subscribed)
                NO("Active DAO subscription required");
            SKIP(h_sub); SKIP(h_vot); SKIP(h_pay);
            OK("Routed to Propose");
        }
        SKIP(h_pro); SKIP(h_vot); SKIP(h_pay);
        OK("Routed to Subscription");
    }

    if (tt != ttINVOKE)
        NO("Unsupported tx type");

    READ_ACT(act);

    // Subscription and DAO admin actions go to Subscription (incl. self-invokes)
    if (act == ACT_CHECK || act == ACT_SET_SUB || act == ACT_ISSUE ||
        act == ACT_REVOKE || act == ACT_SET_CFG || act == ACT_PAUSE || act == ACT_UNPAUSE ||
        act == ACT_UNLIST || act == ACT_KICK || act == ACT_URICLAIM)
    {
        SKIP(h_pro); SKIP(h_vot); SKIP(h_pay);
        OK("Routed to Subscription");
    }

    // Other self-invokes from the hook account pass untouched
    if (outgoing)
    {
        SKIP(h_sub); SKIP(h_pro); SKIP(h_vot); SKIP(h_pay);
        OK("Outgoing allowed");
    }

    // No subscription needed for payouts, refunds, the admin actions,
    // stranded emit recovery, escrow, owed pulls and state pruning
    if (act == ACT_CLAIM || act == ACT_REFUND || act == ACT_WITHDRAW ||
        act == ACT_RECOVER || act == ACT_PRUNE || act == ACT_ADMREF ||
        act == ACT_SLOTFIX || act == ACT_ESCROW || act == ACT_OWED)
    {
        SKIP(h_sub); SKIP(h_pro); SKIP(h_vot);
        OK("Routed to Payout");
    }

    // v0.1: refund every funder of one finished proposal. Slot 5 only.
    if (act == ACT_REFALL)
    {
        SKIP(h_sub); SKIP(h_pro); SKIP(h_vot); SKIP(h_pay);
        OK("Routed to Refund");
    }

    if (act == ACT_SUBMIT || act == ACT_VOTE || act == ACT_CANCEL || act == ACT_STRIKE)
    {
        // Only a new claim needs a live subscription
        if (act == ACT_SUBMIT && !subscribed)
            NO("Active DAO subscription required");
        SKIP(h_sub); SKIP(h_pro); SKIP(h_pay);
        OK("Routed to Vote");
    }

    NO("Unknown DAO action");
    return 0;
}
