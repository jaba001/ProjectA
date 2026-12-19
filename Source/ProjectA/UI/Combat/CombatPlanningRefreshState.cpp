#include "UI/Combat/CombatPlanningRefreshState.h"

bool FCombatPlanningUnitObservation::operator==(const FCombatPlanningUnitObservation& Other) const
{
    if (Unit != Other.Unit
        || AbilitySystem != Other.AbilitySystem
        || Location != Other.Location
        || Tags != Other.Tags
        || BlockedAbilityTags != Other.BlockedAbilityTags
        || Name != Other.Name
        || MP != Other.MP
        || MaxMP != Other.MaxMP
        || ConsumableQuantities != Other.ConsumableQuantities
        || bAlive != Other.bAlive
        || bHasEquipment != Other.bHasEquipment
        || Equipment.Num() != Other.Equipment.Num())
    {
        return false;
    }
    for (int32 Index = 0; Index < Equipment.Num(); ++Index)
    {
        if (!FRunEquipmentVisual::StaticStruct()->CompareScriptStruct(&Equipment[Index], &Other.Equipment[Index], 0)) return false;
    }
    return true;
}

void FCombatPlanningRefreshState::CaptureView(const FCombatRoundView& Source, bool bInAutoBattle)
{
    bAutoBattle = bInAutoBattle;
    View = Source;
    // Auto battle shows individual cooldowns, never the simulation clock.
    // 자동 전투는 시뮬레이션 시각을 표시하지 않고 개별 쿨타임을 표시합니다.
    if (bAutoBattle) View.ElapsedSeconds = 0.f;
}

bool FCombatPlanningRefreshState::operator==(const FCombatPlanningRefreshState& Other) const
{
    if (Controller != Other.Controller
        || Coordinator != Other.Coordinator
        || OwnerSlot != Other.OwnerSlot
        || SelectedUnit != Other.SelectedUnit
        || SelectedTarget != Other.SelectedTarget
        || TargetLocation != Other.TargetLocation
        || bActivated != Other.bActivated
        || bAutoBattle != Other.bAutoBattle
        || bInputEnabled != Other.bInputEnabled
        || bRequestPending != Other.bRequestPending
        || RequestStatus != Other.RequestStatus
        || LocalStatus != Other.LocalStatus
        || Units != Other.Units
        || Skills.Num() != Other.Skills.Num()
        || !FCombatRoundView::StaticStruct()->CompareScriptStruct(&View, &Other.View, 0)) return false;
    for (int32 Index = 0; Index < Skills.Num(); ++Index)
    {
        if (!FCombatRoundSkill::StaticStruct()->CompareScriptStruct(&Skills[Index], &Other.Skills[Index], 0)) return false;
    }
    return true;
}
