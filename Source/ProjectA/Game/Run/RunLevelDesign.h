#pragma once

#include "CoreMinimal.h"

struct FRunTargetState;
struct FRunLevelDesignState;
struct FRunMonsterDefinition;
enum class ERunPveFormation : uint8;
struct FTargetRunGroup;

namespace RunLevelDesign
{
    PROJECTA_API bool LoadMonsterCatalog(TArray<FRunMonsterDefinition>& OutCatalog);
    PROJECTA_API bool Load(FRunTargetState& State, int32 PartySize, FText& OutError);
    PROJECTA_API bool LoadFromStrings(FString Stats, FString Weights, FString Levels, int32 Seed, int32 PartySize, FRunTargetState& State, FText& OutError);

    // One deterministic draw covers the three difficulty cards, including visits beyond the original route.
    // 연장 구간을 포함해 한 번의 시드 추첨으로 난이도 카드 세 장을 재현합니다.
    PROJECTA_API int32 OpeningCount(const FRunLevelDesignState& Policy, int32 CombatIndex, int32 Card);
    PROJECTA_API ERunPveFormation FormationForCard(const FRunLevelDesignState& Policy, int32 CombatIndex, int32 Card);
    PROJECTA_API bool IsTownExclusive(const FRunMonsterDefinition& Monster);
    PROJECTA_API bool LoadQuestWeights(FRunTargetState& State, FText& OutError);
    PROJECTA_API bool BuildQuestGroups(const FRunTargetState& State, int32 CombatIndex, TArray<FTargetRunGroup>& OutGroups, bool* bOutHasLeader = nullptr);

    // Build and validate frozen values without reading CSV files or loading assets.
    // CSV 파일을 읽거나 에셋을 로드하지 않고 고정 값을 구성하고 검증합니다.
    PROJECTA_API bool Build(FRunTargetState& State, FText& OutError);
    PROJECTA_API bool Validate(const FRunTargetState& State, FText& OutError);

    // Column order of DataCatalogs/MONSTER_STATS.csv shared by the run loader and the encyclopedia.
    // 런 로더와 도감이 함께 쓰는 DataCatalogs/MONSTER_STATS.csv 열 순서입니다.
    namespace MonsterStatsColumn
    {
        enum Type : int32 { Id, Name, UnitClass, Tags, MaxHP, MaxMP, Speed, Skill, ReferenceDamage, ReferenceWindup, Note, Strength, Intelligence, Count };
    }
    PROJECTA_API TConstArrayView<const TCHAR*> GetMonsterStatsHeaders();
}
