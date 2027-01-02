#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunLevelDesignTypes.h"
#include "Game/Run/RunPveDifficultyTypes.h"

struct FRunTargetState;
struct FRunProgressView;

namespace RunPveDifficulty
{
    struct FAttackTuning
    {
        float DamageScale = 1.f;
        float ChargeScale = 1.f;
        float OpeningStep = 0.f;
        float PlayerDelay = 0.f;
        float EnemyDelay = 0.f;
    };

    PROJECTA_API FAttackTuning GetAttackTuning(const FRunTargetState& State, int32 CombatIndex, int32 EnemyCount);
    PROJECTA_API FGameplayTag GetLowTag();
    PROJECTA_API FGameplayTag GetMediumTag();
    PROJECTA_API FGameplayTag GetHighTag();
    PROJECTA_API bool ScaleGold(const TArray<int32>& Choices, float Scale, TArray<int32>& OutGold);
    // Recorded instead of a difficulty when the party leaves town without taking the PvE quest.
    // 파티가 PvE 퀘스트를 받지 않고 마을을 떠날 때 난이도 대신 기록합니다.
    PROJECTA_API FGameplayTag GetSkippedTag();
    // The difficulty chosen for a PvE at a route index; invalid when the Run records none.
    // 경로 인덱스의 PvE에서 고른 난이도이며 기록이 없는 Run에서는 유효하지 않은 태그입니다.
    PROJECTA_API FGameplayTag GetSelectedTag(const FRunTargetState& State, int32 CombatIndex);
    PROJECTA_API bool IsSkipped(const FRunTargetState& State, int32 GroupIndex);
    PROJECTA_API bool Load(FRunPveDifficultyState& State, FText& OutError);
    PROJECTA_API bool LoadFromString(FString Csv, FRunPveDifficultyState& State, FText& OutError);
    PROJECTA_API bool LoadFromStrings(FString RulesCsv, FString HealthCsv, FRunPveDifficultyState& State, FText& OutError);
    PROJECTA_API bool Validate(const FRunTargetState& State, const FRunProgressView& Progress, FText& OutError);
    PROJECTA_API bool Resolve(const FRunTargetState& State, int32 CombatIndex, TArray<FRunMonsterDefinition>& OutRoster, TArray<int32>& OutGoldChoices, FText& OutError);
    PROJECTA_API bool ResolveArena(const FRunTargetState& State, int32 CombatIndex, FName& OutArenaId, FText& OutError);
    PROJECTA_API bool BuildOffers(const FRunTargetState& State, int32 CombatIndex, TArray<FRunPveDifficultyOffer>& OutOffers, FText& OutError);
}
