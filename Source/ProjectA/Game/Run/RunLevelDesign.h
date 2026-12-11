#pragma once

#include "CoreMinimal.h"

struct FRunTargetState;

namespace RunLevelDesign
{
    PROJECTA_API bool Load(FRunTargetState& State, int32 PartySize, FText& OutError);
    PROJECTA_API bool LoadFromStrings(FString Stats, FString Weights, FString Levels, int32 Seed, int32 PartySize, FRunTargetState& State, FText& OutError);

    // Build and validate frozen values without reading CSV files or loading assets.
    // CSV 파일을 읽거나 에셋을 로드하지 않고 고정 값을 구성하고 검증합니다.
    PROJECTA_API bool Build(FRunTargetState& State, FText& OutError);
    PROJECTA_API bool Validate(const FRunTargetState& State, FText& OutError);

    // Column order of DataCatalogs/MONSTER_STATS.csv shared by the run loader and the encyclopedia.
    // 런 로더와 도감이 함께 쓰는 DataCatalogs/MONSTER_STATS.csv 열 순서입니다.
    namespace MonsterStatsColumn
    {
        enum Type : int32 { Id, Name, UnitClass, Tags, MaxHP, MaxMP, SAP, Speed, MoveRange, Skill, ReferenceDamage, ReferenceWindup, Note, Count };
    }
    PROJECTA_API TConstArrayView<const TCHAR*> GetMonsterStatsHeaders();
}
