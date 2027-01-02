#pragma once

#include "CoreMinimal.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Game/Run/RunSkillPriority.h"

namespace CombatPlanValidation
{
    struct FState;
}

// Per-combat intent survives idle charge checks and is consumed only on actual casts.
// 전투 중 판단 기록은 충전 대기에 유지하고 실제 시전에만 갱신합니다.
struct FCombatAutoChoiceMemory
{
    FName LastPrioritySkill;
    int32 PursuitTargetId = INDEX_NONE;
    int32 RevengeTargetId = INDEX_NONE;
    bool bAllyLost = false;
};

// What the auto battle AI needs from the coordinator besides the view.
// 자동 전투 AI가 View 외에 조정자에게서 받는 정보입니다.
struct FCombatAutoChoiceContext
{
    // The unit's helmet AI lines in authored order.
    // 유닛 투구 AI 줄이며 작성 순서를 유지합니다.
    TArray<FGameplayTag> Rules;
    // Seconds until each skill of the unit is charged; zero or less means ready.
    // 유닛 스킬별 충전 완료까지 남은 초이며 0 이하면 사용할 수 있습니다.
    TFunction<double(FName SkillId)> RemainingCharge;
    // Unit id of the last enemy that damaged each view unit, or INDEX_NONE.
    // View 유닛마다 마지막으로 피해를 준 적의 유닛 ID이며 없으면 INDEX_NONE입니다.
    TFunction<int32(int32 ViewIndex)> LastAttacker;
    // Whether a view unit cannot act now (stunned).
    // View 유닛이 지금 행동할 수 없는지(스턴) 여부입니다.
    TFunction<bool(int32 ViewIndex)> IsDisabled;
    FCombatAutoChoiceMemory Memory;
    const FRunSkillPriority* SkillPriority = nullptr;
    FName PreviousSkill;
    int32 EvadedCasterId = INDEX_NONE;
    bool bEvadedProjectile = false;
};

namespace CombatAIPlanning
{
    // Below this HP ratio an ally counts as in danger for the default AI.
    // 기본 AI는 HP 비율이 이 값 이하인 아군을 위험으로 봅니다.
    constexpr float AllyDangerRatio = 0.5f;
    PROJECTA_API int32 FindTacticAlly(const FCombatRoundView& View, int32 UnitIndex);
    // Every skill charges at once and any use resets them all; wait for the strongest skill and break off only for the situation.
    // Returns an idle command (SkillId none) while waiting; bOutWaiting tells a charge wait from having no usable skill.
    // 모든 스킬이 동시에 충전되고 사용하면 전부 0이 됩니다. 가장 강한 스킬을 기다리되 상황에 따라서만 끊습니다.
    // 기다리는 동안 SkillId가 없는 명령을 돌려주며 bOutWaiting으로 충전 대기와 사용할 스킬 없음을 구분합니다.
    PROJECTA_API FCombatRoundCommand ChooseAutoCommand(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, const FCombatAutoChoiceContext& Context,
        TFunctionRef<bool(const FCombatRoundCommand&)> IsLegal, bool& bOutWaiting, FName* OrderedChoice = nullptr);
    // When no attack has a target, returns the ranged basic attack and nearest enemy to walk toward, only if every enemy it may hit is out of range.
    // An idle command means stay: an attack is already in reach, an endangered ally needs support, or walking would not help.
    // 공격할 대상이 없을 때 원거리 기본기와 다가갈 가장 가까운 적을 돌려주며, 그 기본기로 칠 수 있는 적이 모두 사거리 밖일 때만 고릅니다.
    // 이미 닿는 공격이 있거나 위험한 아군을 지원해야 하거나 걸어도 소용없으면 대기 명령을 돌려줍니다.
    PROJECTA_API FCombatRoundCommand ChooseRangeApproach(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, const FCombatAutoChoiceContext& Context,
        TFunctionRef<bool(const FCombatRoundCommand&)> IsLegal, TFunctionRef<bool(const FCombatRoundCommand&)> IsLegalInRange);
    PROJECTA_API int32 FindNearestEnemy(const FCombatRoundView& View, int32 SourceIndex, TFunctionRef<bool(const FCombatRoundUnitView&)> IsAllowed);
    PROJECTA_API FCombatRoundCommand ChooseCommand(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, TFunctionRef<bool(const FCombatRoundCommand&)> IsAllowed);
}
