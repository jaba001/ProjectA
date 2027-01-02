#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RunGladiators.generated.h"

struct FRunTargetState;
struct FRunMonsterDefinition;
class URunSaveGame;

USTRUCT()
struct PROJECTA_API FRunGladiatorBout
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FName Opponent;

    UPROPERTY(SaveGame)
    int32 Gold = 0;

    UPROPERTY(SaveGame)
    bool bDefeat = false;
};

USTRUCT()
struct PROJECTA_API FRunGladiatorSeries
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    int32 CombatIndex = INDEX_NONE;

    UPROPERTY(SaveGame)
    TArray<FRunGladiatorBout> Results;

    UPROPERTY(SaveGame)
    FName NextOpponent;

    UPROPERTY(SaveGame)
    bool bAwaitingReturn = false;

    int32 Wins() const { return Results.Num() - int32(!Results.IsEmpty() && Results.Last().bDefeat); }
    bool IsOpen(int32 Index) const { return Index >= 0 && Index == CombatIndex && !NextOpponent.IsNone(); }
    int32 Card() const { return FMath::Min(2, Wins()); }
    int32 ExtraWins() const { return FMath::Max(0, Wins() - 2); }
};

namespace RunGladiators
{
    PROJECTA_API bool Prepare(URunSaveGame& Save, FText& Error);
    PROJECTA_API bool Validate(const URunSaveGame& Save, FText& Error);
    PROJECTA_API bool Allows(const FRunTargetState& State, int32 Index, FGameplayTag Choice);
    PROJECTA_API bool Record(URunSaveGame& Save, bool bWin, FText& Error);
    PROJECTA_API bool Recover(URunSaveGame& Save, FText& Error);
    PROJECTA_API bool DrawCycle(const FRunTargetState& State, int32 Cycle, TArray<FName>& Out);
}
