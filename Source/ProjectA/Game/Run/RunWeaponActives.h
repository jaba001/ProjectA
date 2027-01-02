#pragma once

#include "CoreMinimal.h"
#include "Combat/Round/CombatRoundTypes.h"

struct FRunEquipmentVisual;

namespace RunWeaponActives
{
    struct FPreview
    {
        FGameplayTag Tag;
        FGameplayTagContainer EffectTags;
        FSoftObjectPath Asset;
        FText Name;
        FText Condition;
        FText Values;
    };

    PROJECTA_API void CollectPresentationAssets(const FGameplayTagContainer& Tags, TArray<FSoftObjectPath>& Assets);
    PROJECTA_API bool AppendTags(FName ItemId, FGameplayTagContainer& Tags);
    PROJECTA_API float GetChargeSeconds(FGameplayTag Tag, float DefaultSeconds);
    PROJECTA_API TArray<FPreview> Preview(const FGameplayTagContainer& Tags);
    // With Equipment, the card shows the status amounts a hit applies after adding that loadout's equipment status totals.
    // Equipment를 넘기면 그 장비의 상태 수치 합계를 더해 적중 한 번이 부여하는 상태량을 카드에 보여 줍니다.
    PROJECTA_API FPreview PreviewEquipped(const FCombatRoundSkill& Skill, const TArray<FRunEquipmentVisual>* Equipment = nullptr);

    // Read "Status.Burning=200;Status.Shocked=0": the percent of the equipment status total a hit applies, replacing the power percent for that status.
    // Each scale is stored relative to PowerPercent so later power modifiers still carry over. Poison and bleeding accept only 0 or 50 to 150.
    // "Status.Burning=200;Status.Shocked=0" 형식으로, 그 상태에서 위력(%) 대신 장비 상태 수치 합계에 곱할 퍼센트를 읽습니다.
    // 이후 위력 보정이 그대로 반영되도록 PowerPercent에 대한 비율로 저장합니다. 중독·출혈은 0 또는 50~150만 허용합니다.
    PROJECTA_API bool ParseStatusScales(const TCHAR* Input, float PowerPercent, TArray<FCombatStatusScale>& Scales);
    PROJECTA_API void PrepareCast(FCombatRoundView& View, int32 SourceIndex, FCombatRoundSkill& Skill, int32 TargetId, const FVector& Aim);
    PROJECTA_API bool Append(const TArray<FRunEquipmentVisual>& Equipment, FCombatRoundUnitView& Entry, TArray<FCombatRoundSkill>& Skills, TSet<FSoftObjectPath>& Replaced,
        FText& Error, const FGameplayTagContainer& TownEffects = FGameplayTagContainer());
    PROJECTA_API bool MeetsTargetRule(const FCombatRoundView& View, int32 SourceIndex, int32 TargetIndex, const FCombatRoundSkill& Skill);
    PROJECTA_API void PrepareHit(const FCombatRoundView& View, AUnitBase* Source, FCombatRoundUnitView& Target, FCombatRoundSkill& Skill);
    // A status an action spreads to a unit near its direct target.
    // 액티브가 직접 대상 주변의 유닛에게 퍼뜨리는 상태입니다.
    struct FSpreadStatus
    {
        int32 UnitIndex = INDEX_NONE;
        FCombatStatusApplication Status;
    };

    // With Spread, nearby statuses are returned so the caller can apply gear bonuses, protection and source records first.
    // Spread를 넘기면 주변 상태를 직접 걸지 않고 돌려주며, 호출자가 장비 추가량·방어·부여자 기록을 먼저 적용합니다.
    // Relayed receives the index of the second ally a relay heal reached.
    // Relayed에는 이어지는 치유가 닿은 두 번째 아군의 인덱스를 돌려줍니다.
    PROJECTA_API void AfterHit(FCombatRoundView& View, AUnitBase* Source, FCombatRoundUnitView& Target, const FCombatRoundSkill& Skill, TArray<FSpreadStatus>* Spread = nullptr, int32* Relayed = nullptr);
}
