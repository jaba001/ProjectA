#pragma once

#include "CoreMinimal.h"

struct FRunTargetState;
struct FRunLevelDesignState;
struct FRunMonsterDefinition;
struct FRunTownSquad;
struct FRunSquadScale;
struct FRunTownEnemyStatus;
struct FGameplayTag;
enum class ERunPveFormation : uint8;
struct FTargetRunGroup;

namespace RunLevelDesign
{
    PROJECTA_API bool LoadMonsterCatalog(TArray<FRunMonsterDefinition>& OutCatalog);

    // Monster id of a catalog unit class, or None for a class the catalog does not list. The catalog is read once per process.
    // 목록에 있는 유닛 클래스의 몬스터 ID이며 목록에 없는 클래스는 None입니다. 목록은 프로세스마다 한 번만 읽습니다.
    PROJECTA_API FName FindMonsterId(const UClass* UnitClass);
    PROJECTA_API bool Load(FRunTargetState& State, int32 PartySize, FText& OutError);

    // Check a monster class without loading it. A class already in memory is also checked for type and usability.
    // 몬스터 클래스를 로드하지 않고 확인하며, 이미 메모리에 있는 클래스는 형식과 사용 가능 여부까지 확인합니다.
    PROJECTA_API bool IsMonsterClassAvailable(const FSoftClassPath& Path);

    // Load and validate every selectable monster. This is slow, so only cooking and content tests use it.
    // 선택 가능한 모든 몬스터를 로드해 검증합니다. 오래 걸리므로 쿠킹과 콘텐츠 테스트에서만 사용합니다.
    PROJECTA_API bool LoadContent(TConstArrayView<FRunMonsterDefinition> Catalog, FText& OutError);
    PROJECTA_API bool LoadFromStrings(FString Stats, FString Weights, FString Levels, int32 Seed, int32 PartySize, FRunTargetState& State, FText& OutError);

    // One deterministic draw covers the three difficulty cards, including visits beyond the original route.
    // 연장 구간을 포함해 한 번의 시드 추첨으로 난이도 카드 세 장을 재현합니다.
    PROJECTA_API int32 OpeningCount(const FRunLevelDesignState& Policy, int32 CombatIndex, int32 Card);
    PROJECTA_API ERunPveFormation FormationForCard(const FRunLevelDesignState& Policy, int32 CombatIndex, int32 Card);
    PROJECTA_API bool IsTownExclusive(const FRunMonsterDefinition& Monster);
    PROJECTA_API bool LoadQuestWeights(FRunTargetState& State, FText& OutError);
    PROJECTA_API bool BuildQuestGroups(const FRunTargetState& State, int32 CombatIndex, TArray<FTargetRunGroup>& OutGroups, bool* bOutHasLeader = nullptr);

    // New Runs freeze the authored squads of every active town.
    // 새 Run은 활성 마을마다 정해 둔 스쿼드를 고정합니다.
    PROJECTA_API bool LoadTownSquads(FRunTargetState& State, FText& OutError);
    PROJECTA_API bool LoadTownSquadsFromStrings(FString SquadCsv, FString ScaleCsv, FRunTargetState& State, FText& OutError);
    PROJECTA_API bool LoadTownEnemyStatusesFromString(FString Csv, FRunTargetState& State, FText& OutError);
    // Statuses that enemy direct hits apply in the quest at a route index. PvP indices and other towns have none.
    // 경로 인덱스의 퀘스트에서 적의 직접 적중이 거는 상태입니다. PvP 인덱스와 해당하지 않는 마을에는 없습니다.
    PROJECTA_API TArray<FRunTownEnemyStatus> GetTownEnemyStatuses(const FRunTargetState& State, int32 CombatIndex, const FGameplayTag& Difficulty);
    PROJECTA_API const FRunTownSquad* SelectSquad(const FRunTargetState& State, int32 CombatIndex, int32 Card);
    PROJECTA_API bool BuildSquadRoster(const FRunTargetState& State, int32 CombatIndex, int32 Card, TArray<FRunMonsterDefinition>& OutRoster);
    PROJECTA_API const FRunSquadScale* FindSquadScale(const FRunLevelDesignState& Policy, int32 Stage, int32 Card);

    // Build and validate frozen values without reading CSV files or loading assets.
    // CSV 파일을 읽거나 에셋을 로드하지 않고 고정 값을 구성하고 검증합니다.
    PROJECTA_API bool Build(FRunTargetState& State, FText& OutError);
    PROJECTA_API bool Validate(const FRunTargetState& State, FText& OutError);

    // Column order of DataCatalogs/MONSTER_STATS.csv shared by the run loader and the encyclopedia.
    // 런 로더와 도감이 함께 쓰는 DataCatalogs/MONSTER_STATS.csv 열 순서입니다.
    namespace MonsterStatsColumn
    {
        enum Type : int32 { Id, Name, UnitClass, Tags, MaxHP, MaxMP, Speed, Skill, ReferenceDamage, ReferenceWindup, Note, Strength, Intelligence, Armor, HPScale, Count };
    }
    PROJECTA_API TConstArrayView<const TCHAR*> GetMonsterStatsHeaders();
}
