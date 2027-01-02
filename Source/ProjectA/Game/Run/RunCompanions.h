#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RunCompanions.generated.h"

class URunSaveGame;
struct FRunMonsterDefinition;
struct FRunTargetState;
struct FCombatReport;
struct FCombatRoundView;
struct FRunPartyMember;

USTRUCT()
struct PROJECTA_API FRunOrcHire
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGameplayTag Role;

    UPROPERTY(SaveGame)
    FGuid Employer;

    UPROPERTY(SaveGame)
    int32 FirstCombat = INDEX_NONE;

    UPROPERTY(SaveGame)
    TArray<int32> Fights;

    UPROPERTY(SaveGame)
    bool bFallen = false;

    UPROPERTY(SaveGame)
    FName Nemesis;

    UPROPERTY(SaveGame)
    FGuid Trophy;

    bool Active() const { return Role.IsValid() && !bFallen && !Trophy.IsValid(); }
};

namespace RunCompanions
{
    struct FRule
    {
        FName Monster;
        float HealthScale = 0.f;
        int32 Fights = 0;
        FName Gift;
        int32 Period = 0;
        int32 Duration = 0;
        int32 Speed = 0;

        bool IsHire() const { return !Gift.IsNone(); }
    };

    PROJECTA_API FText Status(const FCombatRoundView& Round, int32 UnitId);
    PROJECTA_API FText Status(const FRunTargetState& State, const FRunPartyMember& Member);
    PROJECTA_API const FRule* Find(FGameplayTag Key);
    PROJECTA_API const FRunMonsterDefinition* Resolve(const FRunTargetState& State, const FRule& Rule);
    PROJECTA_API bool IsMimic(const FRunTargetState& State, int32 CombatIndex);
    PROJECTA_API bool IsTrial(const FRunTargetState& State, int32 CombatIndex);
    PROJECTA_API bool BuildTrial(const FRunTargetState& State, int32 CombatIndex, TArray<FRunMonsterDefinition>& Roster);
    PROJECTA_API bool ResolveTrial(URunSaveGame& Save, bool bWin, FText& Error);
    PROJECTA_API bool Validate(const URunSaveGame& Save);
    PROJECTA_API bool Settle(URunSaveGame& Save, const FCombatReport* Report, FText& Error);
}
