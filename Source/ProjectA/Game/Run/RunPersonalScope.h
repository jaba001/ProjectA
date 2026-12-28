#pragma once

#include "Game/Run/RunPersonalRules.h"
#include "Game/Run/RunStateSubsystem.h"

// Lay one co-op character's own town state over the shared fields so the single-player rules run unchanged.
// A committed save folds the changes back; leaving the scope without one restores the shared fields.
// 협동 캐릭터 한 명의 마을 상태를 공용 값에 덧씌워 싱글플레이 규칙을 그대로 실행합니다.
// 저장에 성공하면 변경을 개인 상태로 되돌리고, 저장 없이 끝나면 공용 값을 복구합니다.
struct URunStateSubsystem::FPersonalScope
{
    FPersonalScope(URunStateSubsystem& InRun, FGuid CharacterId) : Run(InRun)
    {
        if (Run.ActivePersonalId.IsValid() || !Run.UsesPersonalTown()) return;
        const FRunPersonalState* State = Run.FindPersonalState(CharacterId);
        if (!State) return;
        bOpened = true;
        Run.ActivePersonalId = CharacterId;
        RunPersonalRules::Open(*State, Slots());
    }

    ~FPersonalScope()
    {
        if (!bOpened || !Run.ActivePersonalId.IsValid()) return;
        FRunPersonalState Discarded;
        RunPersonalRules::Close(Discarded, Slots());
        Run.ActivePersonalId.Invalidate();
    }

    FPersonalScope(const FPersonalScope&) = delete;
    FPersonalScope& operator=(const FPersonalScope&) = delete;

    bool IsOpen() const { return bOpened; }

private:
    FRunPersonalSlots Slots() const { return {Run.Phase, Run.EncounterProgress, Run.ItemShopState, Run.TargetRun.Recovery.Revision, Run.GoldRewardState}; }

    URunStateSubsystem& Run;
    bool bOpened = false;
};
