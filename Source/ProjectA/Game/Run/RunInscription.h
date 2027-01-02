#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

class URunSaveGame;
struct FRunItemDefinition;
struct FRunPartyMember;
struct FRunEquipmentVisual;
struct FRunTownEncounterCommand;
struct FCombatRoundSkill;

namespace RunInscription
{
    PROJECTA_API FGameplayTag Fire();
    PROJECTA_API FGameplayTag Cold();
    PROJECTA_API FGameplayTag ForTown(FGameplayTag Town);
    PROJECTA_API bool Eligible(const FRunItemDefinition& Item);
    PROJECTA_API bool Apply(URunSaveGame& Save, FRunPartyMember& Owner, const FRunTownEncounterCommand& Command, FText& Error);
    PROJECTA_API bool Validate(const URunSaveGame& Save);
    PROJECTA_API FText Label(FGameplayTag Tag);
    PROJECTA_API FText Effect(const FRunItemDefinition& Item, FGameplayTag Tag);
    PROJECTA_API FGameplayTag PrepareHit(const TArray<FRunEquipmentVisual>& Equipment, FCombatRoundSkill& Hit);
    PROJECTA_API int32 ConvertPower(float& Power);
}
