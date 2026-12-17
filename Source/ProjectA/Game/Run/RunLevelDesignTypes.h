#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RunLevelDesignTypes.generated.h"

// Freeze monster identity, authored tags and combat stats without owning live actors.
// 실행 액터를 소유하지 않고 몬스터 식별자·제작 태그·전투 능력치를 고정합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunMonsterDefinition
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    FName MonsterId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    FText DisplayName;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    FSoftClassPath UnitClass;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    FGameplayTagContainer Tags;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float MaxHP = 150.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    int32 MaxMP = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float Speed = 5.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    int32 MoveRange = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    FSoftObjectPath Skill;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float Weight = 0.0f;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunLevelRule
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    FText Name;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    FGameplayTagQuery EnemyQuery;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    FGameplayTagQuery LeaderQuery;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    int32 EnemyCount = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float HPScale = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float SpeedScale = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    int32 GoldMin = 5;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    int32 GoldMax = 10;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float MaxHPGrowth = 5.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float SpeedGrowth = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float RestHP = 0.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    int32 SnapshotCount = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float SnapshotHP = 100.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float SnapshotSpeed = 10.0f;
};

// Quest odds are saved separately from the enemy's combat data and the selected card payload.
// 퀘스트 가중치는 적의 전투 수치 및 선택한 카드 정보와 분리해 저장합니다.
USTRUCT()
struct PROJECTA_API FRunQuestMonsterWeight
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FName MonsterId;
    UPROPERTY(SaveGame)
    TArray<float> StageWeights;
    UPROPERTY(SaveGame)
    FGameplayTagContainer PreferredTowns;
    UPROPERTY(SaveGame)
    float TownScale = 1.f;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunLevelDesignState
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 SchemaVersion = 0;
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 Seed = 0;
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 PartySize = 0;
    // Preserve the one-enemy floor when loading saves created before this field existed.
    // 이 필드가 없던 기존 저장을 불러올 때 최소 적 수 1을 보존합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 MinimumEnemyCount = 1;
    // 1 mirrors the party: one opponent per party member with profession stats; 0 keeps older saves' flat dummies.
    // 1은 파티를 따라 파티원마다 직업 능력치를 가진 상대를 두며, 0은 기존 저장의 단순 더미를 유지합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 SnapshotMirrorVersion = 0;
    UPROPERTY(BlueprintReadOnly, SaveGame)
    TArray<FRunMonsterDefinition> Catalog;
    UPROPERTY(BlueprintReadOnly, SaveGame)
    TArray<FRunLevelRule> Rules;
    UPROPERTY(SaveGame)
    int32 QuestVersion = 0;
    UPROPERTY(SaveGame)
    TArray<FRunQuestMonsterWeight> QuestWeights;
};
