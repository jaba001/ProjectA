#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Game/Run/RunLevelDesignTypes.h"
#include "RunPveDifficultyTypes.generated.h"

// Freeze player-selected stat rules without changing the underlying monster roster or skill rules.
// 원본 몬스터 편성과 스킬 규칙을 바꾸지 않고 플레이어가 고르는 스탯 규칙을 고정합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunPveDifficultyRule
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    FGameplayTag DifficultyTag;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    FText DisplayName;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    FName ArenaId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float HPScale = 1.f;
    // Version one fixes the toughest roster member's HP per group and preserves the remaining HP ratios.
    // 버전 1은 묶음별 최고 체력 몬스터의 HP를 고정하고 나머지 몬스터의 HP 비율을 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    TArray<float> ReferenceHPByGroup;
    // The four-member party baseline is frozen alongside the health curve.
    // 4인 파티 기준 피해 배율을 체력 곡선과 함께 고정합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    TArray<float> DamageScaleByGroup;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float SpeedScale = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float GoldScale = 1.f;

    bool UsesPartyBudget() const;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunPveDifficultyState
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 SchemaVersion = 0;
    // Older saves retain their original arena; new Runs freeze the presentation profile separately from balance.
    // 이전 저장은 원래 무대를 유지하며 새 Run은 밸런스와 별도로 연출 프로필을 고정합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 PresentationVersion = 0;
    // Missing fields in older saves retain legacy HP multipliers without reloading current CSV values.
    // 이전 저장에서 필드가 없으면 최신 CSV를 다시 읽지 않고 기존 HP 배율을 유지합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 HealthCurveVersion = 0;
    UPROPERTY(BlueprintReadOnly, SaveGame)
    TArray<FRunPveDifficultyRule> Rules;
    // One entry per started PvE, including the current unfinished combat.
    // 현재 미완료 전투를 포함하여 시작한 PvE마다 한 항목을 보관합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    TArray<FGameplayTag> SelectedTags;
};

UENUM(BlueprintType)
enum class ERunPveFormation : uint8
{
    Standard,
    Swarm,
    Elite
};

// Drop candidates of one species, shown before the quest is chosen.
// 퀘스트를 고르기 전에 보여 주는 한 종의 드롭 후보입니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunPveDropPreview
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    FName MonsterId;
    UPROPERTY(BlueprintReadOnly)
    TArray<FText> CommonItems;
    UPROPERTY(BlueprintReadOnly)
    TArray<FText> UniqueItems;
};

// Preview only derived values; the server still validates the requested difficulty tag.
// 파생 값만 미리 표시하며 요청한 난이도 태그는 서버가 검증합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunPveDifficultyOffer
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    FGameplayTag DifficultyTag;
    UPROPERTY(BlueprintReadOnly)
    FText DisplayName;
    UPROPERTY(BlueprintReadOnly)
    FName ArenaId;
    UPROPERTY(BlueprintReadOnly)
    TArray<FRunMonsterDefinition> EnemyRoster;
    UPROPERTY(BlueprintReadOnly)
    ERunPveFormation Formation = ERunPveFormation::Standard;
    UPROPERTY(BlueprintReadOnly)
    float HPScale = 1.f;
    UPROPERTY(BlueprintReadOnly)
    float SpeedScale = 1.f;
    UPROPERTY(BlueprintReadOnly)
    float GoldScale = 1.f;
    UPROPERTY(BlueprintReadOnly)
    int32 EnemyCount = 0;
    UPROPERTY(BlueprintReadOnly)
    int32 GoldMin = 0;
    UPROPERTY(BlueprintReadOnly)
    int32 GoldMax = 0;
    UPROPERTY(BlueprintReadOnly)
    float TotalEnemyHP = 0.f;
    // Statuses this town's enemies apply with direct hits at this difficulty.
    // 이 난이도에서 이 마을의 적이 직접 적중으로 거는 상태입니다.
    UPROPERTY(BlueprintReadOnly)
    TArray<FRunTownEnemyStatus> EnemyStatuses;
    // Empty when the party keeps the weapon choice instead of monster loot.
    // 몬스터 전리품 대신 무기 3택1을 유지하는 파티에서는 비어 있습니다.
    UPROPERTY(BlueprintReadOnly)
    TArray<FRunPveDropPreview> Drops;
    UPROPERTY(BlueprintReadOnly)
    int32 UniqueBasisPoints = 0;

    UPROPERTY(BlueprintReadOnly)
    int32 GladiatorRound = 0;

    UPROPERTY(BlueprintReadOnly)
    FText TrialHeading;

    UPROPERTY(BlueprintReadOnly)
    int32 LastGladiatorGold = 0;
};
