#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RunNoonDuel.generated.h"

class URunSaveGame;
struct FRunTargetState;
struct FRunTownEncounterCommand;
struct FRunMonsterDefinition;
struct FRunPartyMember;

USTRUCT()
struct PROJECTA_API FRunNoonDuel
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    int32 Index = INDEX_NONE;

    UPROPERTY(SaveGame)
    FGuid Character;

    UPROPERTY(SaveGame)
    FName Wanted;

    UPROPERTY(SaveGame)
    FGameplayTag Opening;

    UPROPERTY(SaveGame)
    FGameplayTag Reply;

    UPROPERTY(SaveGame)
    bool bResolved = false;

    UPROPERTY(SaveGame)
    bool bVictory = false;
};

namespace RunNoonDuel
{
    struct FPoster
    {
        FName Monster;
        FText Name;
        FGameplayTag Preferred;
        float Health = 0.f;
        int32 Gold = 0;

        FName Choice(FGameplayTag Opening) const { return FName(*(Monster.ToString() + TEXT("_") + Opening.GetTagLeafName().ToString())); }
    };

    struct FMove
    {
        FGameplayTag Tag;
        FGameplayTag Beats;
        FText Name;
        FText Hint;
    };

    PROJECTA_API TConstArrayView<FPoster> Posters();
    PROJECTA_API TConstArrayView<FMove> Moves();
    PROJECTA_API const FMove* FindMove(FGameplayTag Tag);
    PROJECTA_API FGuid Participant(const FRunTargetState& State, int32 Index);
    PROJECTA_API float Delay(const FRunTargetState& State, int32 Index, bool bEnemy);
    PROJECTA_API FText Reveal(const FRunTargetState& State, int32 Index);
    PROJECTA_API bool Start(URunSaveGame& Save, const FRunPartyMember& Member, const FRunTownEncounterCommand& Request, FText& Error);
    PROJECTA_API bool Build(const FRunTargetState& State, int32 Index, TArray<FRunMonsterDefinition>& Roster);
    PROJECTA_API bool Resolve(URunSaveGame& Save, bool bWin, FText& Error);
    PROJECTA_API bool Validate(const URunSaveGame& Save);
}
