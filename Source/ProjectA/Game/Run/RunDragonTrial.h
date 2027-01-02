#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RunDragonTrial.generated.h"

class URunSaveGame;
struct FRunTargetState;
struct FRunMonsterDefinition;
struct FRunTownEnemyStatus;
struct FRunTownEncounterCommand;
struct FRunItemDefinition;
struct FRunPartyMember;

USTRUCT()
struct PROJECTA_API FRunDragonTrial
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    int32 CombatIndex = INDEX_NONE;

    UPROPERTY(SaveGame)
    FGameplayTag Trophy;

    UPROPERTY(SaveGame)
    bool bOath = false;

    UPROPERTY(SaveGame)
    bool bResolved = false;

    UPROPERTY(SaveGame)
    bool bVictory = false;

    UPROPERTY(SaveGame)
    TArray<FGuid> Winners;
};

namespace RunDragonTrial
{
    struct FRule
    {
        FName Monster;
        FText Name;
        FGameplayTag Trophy;
        FGameplayTag Status;
        int32 Amount = 0;
        float ArmorBonus = 0.f;
        float StrengthBonus = 0.f;
        FText Danger;

        FName Option(bool bOath) const { return bOath ? FName(*(TEXT("Oath_") + Monster.ToString())) : Monster; }
    };

    PROJECTA_API TConstArrayView<FRule> Choices();
    PROJECTA_API const FRunItemDefinition* Reward(TConstArrayView<FRunItemDefinition> Items, FGameplayTag Trophy);
    PROJECTA_API bool Start(URunSaveGame& Save, const FRunPartyMember& Host, const FRunTownEncounterCommand& Command, FText& Error);
    PROJECTA_API bool IsTrial(const FRunTargetState& State, int32 Index);
    PROJECTA_API bool Build(const FRunTargetState& State, int32 Index, TArray<FRunMonsterDefinition>& Roster);
    PROJECTA_API float DamageScale(const FRunTargetState& State, int32 Index);
    PROJECTA_API void AddStatuses(const FRunTargetState& State, int32 Index, TArray<FRunTownEnemyStatus>& Statuses);
    PROJECTA_API bool Resolve(URunSaveGame& Save, bool bWin, FText& Error);
    PROJECTA_API bool Validate(const URunSaveGame& Save);
}
