#pragma once

#include "CoreMinimal.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "GameplayTagContainer.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "CombatPlanningRefreshState.generated.h"

class ACombatRoundPlayerController;
class ACombatRoundCoordinator;

struct FCombatPlanningUnitObservation
{
    TWeakObjectPtr<AUnitBase> Unit;
    TWeakObjectPtr<UObject> AbilitySystem;
    FVector Location = FVector::ZeroVector;
    FGameplayTagContainer Tags;
    FGameplayTagContainer BlockedAbilityTags;
    FString Name;
    int32 MP = 0;
    int32 MaxMP = 0;
    TArray<int32> ConsumableQuantities;
    TArray<FRunEquipmentVisual> Equipment;
    bool bHasEquipment = false;
    bool bAlive = false;

    bool operator==(const FCombatPlanningUnitObservation& Other) const;
};

// Observe replicated data and live query inputs without running validation or changing widgets.
// 검증이나 위젯 변경 없이 복제 데이터와 실제 조회 입력의 변경을 관찰합니다.
USTRUCT()
struct PROJECTA_API FCombatPlanningRefreshState
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    FCombatRoundView View;

    UPROPERTY(Transient)
    TArray<FCombatRoundSkill> Skills;

    TArray<FCombatPlanningUnitObservation> Units;
    TWeakObjectPtr<ACombatRoundPlayerController> Controller;
    TWeakObjectPtr<ACombatRoundCoordinator> Coordinator;
    FString RequestStatus;
    FString LocalStatus;
    int32 OwnerSlot = 0;
    int32 SelectedUnit = INDEX_NONE;
    int32 SelectedTarget = INDEX_NONE;
    TOptional<FVector> TargetLocation;
    bool bActivated = false;
    bool bAutoBattle = false;
    bool bInputEnabled = false;
    bool bRequestPending = false;

    void CaptureView(const FCombatRoundView& Source, bool bInAutoBattle);
    bool operator==(const FCombatPlanningRefreshState& Other) const;
};
