#pragma once

#include "Game/Run/RunStateSubsystem.h"

namespace RunRewardTests
{
    // Progression fixtures follow the first offered route, using the same votes and arrival transaction as play.
    // 진행 검사는 실제 플레이와 같은 투표와 도착 절차로 첫 번째 후보를 선택합니다.
    inline bool ContinueWithFirstTown(URunStateSubsystem& Run)
    {
        if (!Run.ContinueRun()) return false;
        if (!Run.GetTargetRunState().IsChoosingTown()) return true;
        const FGameplayTag Town = Run.GetTargetRunState().Destinations.Last().Candidates[0];
        for (const FRunAccountId& Account : Run.GetHumanAccounts())
        {
            if (!Run.VoteTown(Account, Run.GetCurrentNodeId(), Town)) return false;
        }
        return !Run.GetTargetRunState().IsChoosingTown();
    }

    // Progression fixtures explicitly collect rewards before testing their unrelated next phase.
    // 진행 테스트는 이후 단계 검증 전에 보상을 명시적으로 수령합니다.
    inline bool CollectPendingGoldRewards(URunStateSubsystem* Run)
    {
        if (!Run) return false;
        const TArray<FGuid> Recipients = Run->GetGoldRewardRecipientIds();
        for (const FGuid& CharacterId : Recipients)
        {
            if (Run->GetGoldRewardState().Claims.ContainsByPredicate([&CharacterId](const FRunGoldRewardClaim& Claim) { return Claim.CharacterId == CharacterId; })) continue;
            const FRunPartyMember* Member = Run->GetPartyMembers().FindByPredicate([&CharacterId](const FRunPartyMember& Entry) { return Entry.CharacterId == CharacterId; });
            FText Error;
            if (!Member || !Run->SelectGoldReward(Member->OwnerAccountId, CharacterId, Run->GetCurrentNodeId(), 0, Error)) return false;
        }
        return Run->CanContinueAfterRewards();
    }
}
