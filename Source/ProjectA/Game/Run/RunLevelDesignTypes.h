#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RunLevelDesignTypes.generated.h"

class USkillDefinitionDataAsset;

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
    FSoftObjectPath Skill;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float Weight = 0.0f;
    // Old saves have only the primary attack. Preserve slot order in every frozen roster.
    // 이전 저장에는 기본 공격만 있습니다. 고정 편성마다 장착 순서를 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    FSoftObjectPath ExtraSkill;
    // Older encounters had no direct damage bonus. Keep that value when loading a frozen roster.
    // 이전 전투에는 직접 피해 보너스가 없었으므로 저장된 편성을 불러올 때 0을 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float Strength = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float Intelligence = 0.f;
    // Armor against normal damage. Rosters frozen before this field existed have none.
    // 일반 피해를 줄이는 방어도이며 이 필드가 없던 고정 편성은 0입니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float Armor = 0.f;
    // Applied after a squad splits its stage's total HP, so a lone monster can also be tougher or frailer.
    // 스쿼드가 구간의 총 HP를 나눈 뒤 곱하므로 혼자 나오는 몬스터의 HP도 조절합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    float HPScale = 1.f;

    TArray<FSoftObjectPath> SkillPaths() const;
    bool ResolveSkills(TArray<TObjectPtr<USkillDefinitionDataAsset>>& OutSkills, FText& OutError) const;

    // Check the class and skills without loading assets that are not in memory yet.
    // 아직 메모리에 없는 에셋을 로드하지 않고 클래스와 스킬을 확인합니다.
    bool CheckContent(FText& OutError) const;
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
    UPROPERTY(SaveGame)
    FGameplayTag OpeningDifficulty;
    UPROPERTY(SaveGame)
    int32 OpeningCount = 0;
};

USTRUCT()
struct PROJECTA_API FRunSquadMember
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FName MonsterId;
    UPROPERTY(SaveGame)
    int32 Count = 0;
};

// One authored enemy group of a town with a fixed difficulty.
// 난이도가 고정된 마을 몬스터 편성 하나입니다.
USTRUCT()
struct PROJECTA_API FRunTownSquad
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGameplayTag TownTag;
    UPROPERTY(SaveGame)
    int32 Number = 0;
    UPROPERTY(SaveGame)
    FGameplayTag DifficultyTag;
    UPROPERTY(SaveGame)
    TArray<FRunSquadMember> Members;
    UPROPERTY(SaveGame)
    float Weight = 0.f;

    // Empty means every visit to this town. Additional rounds use the last progression group.
    // 비어 있으면 이 마을의 모든 방문에 나오고 추가 구간은 마지막 성장 구간을 공유합니다.
    UPROPERTY(SaveGame)
    uint32 StageMask = 0;

    bool AllowsStage(int32 GroupIndex) const
    {
        return GroupIndex >= 0 && GroupIndex < 32
            && (StageMask == 0 || (StageMask & (1u << GroupIndex)) != 0);
    }
};

// Total health and damage of a squad for one stage and difficulty.
// 구간과 난이도 하나에 적용하는 스쿼드의 총 체력과 피해 기준입니다.
USTRUCT()
struct PROJECTA_API FRunSquadScale
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    float TotalHP = 0.f;
    UPROPERTY(SaveGame)
    float DamageScale = 0.f;
    // Baseline headcount behind the lone-champion and swarm corrections.
    // 단독 강적과 무리의 보정에 쓰는 기준 마릿수입니다.
    UPROPERTY(SaveGame)
    float BaseCount = 0.f;
};

// One status that every enemy's direct hits apply in the quests of one town at one difficulty.
// 한 마을의 한 난이도 퀘스트에서 모든 적의 직접 적중이 거는 상태 하나입니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunTownEnemyStatus
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame)
    FGameplayTag TownTag;
    UPROPERTY(BlueprintReadOnly, SaveGame)
    FGameplayTag DifficultyTag;
    UPROPERTY(BlueprintReadOnly, SaveGame)
    FGameplayTag StatusTag;
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 Value = 0;
    // Shortest time between two applications to one target, counted across all enemies.
    // 같은 대상에게 다시 걸기까지의 최소 시간이며 적 전체를 합쳐 셉니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    float IntervalSeconds = 0.f;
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
    // Keep the actual headcount for ownership checks. Only old saves need their original roster during validation and combat recovery.
    // 소유권 검증에는 실제 인원을 유지합니다. 이전 저장 검증과 진행 중인 전투 복구에만 기존 편성이 필요합니다.
    UPROPERTY(SaveGame)
    bool bFixedPartyBalance = false;
    // Old runs freeze explicit MP independently of Intelligence.
    // 이전 런의 최대 MP는 지능과 무관하게 저장된 값을 유지합니다.
    UPROPERTY(SaveGame)
    bool bUsesMonsterIntelligenceMP = false;

    static constexpr int32 FullPartySize = 4;
    int32 GetBalanceSize() const { return bFixedPartyBalance ? FullPartySize : PartySize; }

    // Preserve the one-enemy floor when loading saves created before this field existed.
    // 이 필드가 없던 기존 저장을 불러올 때 최소 적 수 1을 보존합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 MinimumEnemyCount = 1;
    // Version two leaves native PvP groups empty until departure.
    // 버전 2는 출전 전까지 기본 PvP 묶음에 상대를 넣지 않습니다.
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

    // From this version each quest card is an authored town squad instead of a species draw.
    // 이 버전부터 퀘스트 카드는 종 추첨 대신 마을마다 정해 둔 스쿼드입니다.
    static constexpr int32 SquadVersion = 6;
    bool UsesSquads() const { return QuestVersion == SquadVersion; }
    bool UsesSpeciesDraw() const { return QuestVersion > 0 && QuestVersion < SquadVersion; }

    UPROPERTY(SaveGame)
    TArray<FRunTownSquad> Squads;
    // Rows run low, medium, high within each stage.
    // 구간마다 하·중·상 순서로 놓습니다.
    UPROPERTY(SaveGame)
    TArray<FRunSquadScale> SquadScales;
    // Runs frozen before this table existed keep an empty list.
    // 이 표가 없던 때 고정한 Run은 빈 목록을 유지합니다.
    UPROPERTY(SaveGame)
    TArray<FRunTownEnemyStatus> EnemyStatuses;
};
