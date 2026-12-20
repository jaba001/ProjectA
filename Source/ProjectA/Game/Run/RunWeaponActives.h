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
    PROJECTA_API FPreview PreviewEquipped(const FCombatRoundSkill& Skill);
    PROJECTA_API void PrepareCast(FCombatRoundView& View, int32 SourceIndex, FCombatRoundSkill& Skill, int32 TargetId, const FVector& Aim);
    PROJECTA_API bool Append(const TArray<FRunEquipmentVisual>& Equipment, FCombatRoundUnitView& Entry, TArray<FCombatRoundSkill>& Skills, TSet<FSoftObjectPath>& Replaced, FText& Error);
    PROJECTA_API bool MeetsTargetRule(const FCombatRoundView& View, int32 SourceIndex, int32 TargetIndex, const FCombatRoundSkill& Skill);
    PROJECTA_API void PrepareHit(const FCombatRoundView& View, AUnitBase* Source, FCombatRoundUnitView& Target, FCombatRoundSkill& Skill);
    PROJECTA_API void AfterHit(FCombatRoundView& View, AUnitBase* Source, FCombatRoundUnitView& Target, const FCombatRoundSkill& Skill);
}
