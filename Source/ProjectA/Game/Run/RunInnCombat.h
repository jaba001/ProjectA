#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

struct FCombatRoundSkill;
struct FRunInnSeat;
struct FRunItemDefinition;
struct FRunPartyMember;

namespace RunInnCombat
{
    PROJECTA_API bool CanTune(const FRunPartyMember& Member, const FRunItemDefinition& Item, FGameplayTag Option, FText& Description);
    PROJECTA_API FGameplayTag WornSlot(const FRunPartyMember& Member, FGuid ItemId);
    PROJECTA_API bool TuneSlash(FCombatRoundSkill& Skill, FGameplayTag WeaponSlot, FGameplayTag Option);
    PROJECTA_API bool AccessoryLoadout(const FRunPartyMember& Member, const FRunInnSeat* Seat, FRunPartyMember& Out);
}
