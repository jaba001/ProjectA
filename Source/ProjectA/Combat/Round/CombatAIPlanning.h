#pragma once

#include "CoreMinimal.h"
#include "Combat/Round/CombatRoundTypes.h"

namespace CombatPlanValidation
{
    struct FState;
}

// Per-combat intent survives idle charge checks and is consumed only on actual casts.
// 전투 중 판단 기록은 충전 대기에 유지하고 실제 시전에만 갱신합니다.
struct FCombatAutoChoiceMemory
{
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
    // Whether a view unit cannot act now (frozen or stunned).
    // View 유닛이 지금 행동할 수 없는지(빙결·스턴) 여부입니다.
    TFunction<bool(int32 ViewIndex)> IsDisabled;
    FCombatAutoChoiceMemory Memory;
    int32 EvadedCasterId = INDEX_NONE;
    bool bEvadedProjectile = false;
};

namespace CombatAIPlanning
{
    // Below this HP ratio an ally counts as in danger for the default AI.
    // 기본 AI는 HP 비율이 이 값 이하인 아군을 위험으로 봅니다.
    constexpr float AllyDangerRatio = 0.5f;
    // Every skill charges at once and any use resets them all; wait for the strongest skill and break off only for the situation.
    // Returns an idle command (SkillId none) while waiting; bOutWaiting tells a charge wait from having no usable skill.
    // 모든 스킬이 동시에 충전되고 사용하면 전부 0이 됩니다. 가장 강한 스킬을 기다리되 상황에 따라서만 끊습니다.
    // 기다리는 동안 SkillId가 없는 명령을 돌려주며 bOutWaiting으로 충전 대기와 사용할 스킬 없음을 구분합니다.
    PROJECTA_API FCombatRoundCommand ChooseAutoCommand(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, const FCombatAutoChoiceContext& Context, TFunctionRef<bool(const FCombatRoundCommand&)> IsLegal, bool& bOutWaiting);
    PROJECTA_API int32 FindNearestEnemy(const FCombatRoundView& View, int32 SourceIndex, TFunctionRef<bool(const FCombatRoundUnitView&)> IsAllowed);
    PROJECTA_API FCombatRoundCommand ChooseCommand(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, TFunctionRef<bool(const FCombatRoundCommand&)> IsAllowed);
    // Every allowed skill and target pair, using the same destination rule as the regular AI.
    // 일반 AI와 같은 목적지 규칙으로 허용되는 모든 스킬·대상 조합을 만듭니다.
    PROJECTA_API TArray<FCombatRoundCommand> CollectCommands(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, TFunctionRef<bool(const FCombatRoundCommand&)> IsAllowed);
}
