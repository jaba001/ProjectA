#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

struct FCombatRoundSkill;
struct FRunEquipmentVisual;
struct FRunItemDefinition;
struct FRunPartyMember;

namespace RunSkillDependencies
{
    struct FItemUse
    {
        bool bCompatible = true;
        FText Summary;
    };

    PROJECTA_API FItemUse EvaluateEquipped(const FRunPartyMember& Member, int32 ItemIndex);
    PROJECTA_API FText PreviewGift(const FRunPartyMember& Member, const FRunItemDefinition& Item);
    PROJECTA_API FText DescribeSupply(const FCombatRoundSkill& Skill, const TArray<FCombatRoundSkill>& Actions, const TArray<FRunEquipmentVisual>& Equipment);
    PROJECTA_API FText DescribeLoss(const FRunPartyMember& Before, const FRunPartyMember& After);
    PROJECTA_API FText PreviewChange(const FRunPartyMember& Member, const FRunItemDefinition& Item, FGameplayTag TargetSlot, int32 ItemIndex = INDEX_NONE);
}
