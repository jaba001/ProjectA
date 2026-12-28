#pragma once

#include "CoreMinimal.h"
#include "Game/Run/TargetRunTypes.h"

namespace RunTownLayout
{
    // Building slots per town; the level places one clickable building for each index of every theme.
    // 마을당 건물 슬롯 수이며 레벨은 테마마다 인덱스별로 클릭 가능한 건물을 하나씩 배치합니다.
    constexpr int32 SlotCount = 7;
    // Runs created before the per-slot equipment shops keep their frozen five-slot towns.
    // 장비 슬롯별 상점 이전에 만든 Run은 고정된 5칸 마을을 유지합니다.
    constexpr int32 LegacySlotCount = 5;
    // Enough for every planned concept (TOWNS.csv keeps at most 64 rows); runs saved with fewer towns stay valid.
    // 계획한 모든 컨셉을 담는 수이며(TOWNS.csv 최대 64행) 더 적은 마을로 저장된 Run도 유효합니다.
    constexpr int32 MaximumTowns = 64;

    PROJECTA_API FGameplayTag GetBasicTownTag();
    PROJECTA_API FGameplayTag GetHotSpringTownTag();
    PROJECTA_API FGameplayTag GetVisitTag(int32 Visit);
    PROJECTA_API const FGameplayTagContainer& GetVisitTags();
    // Read active rows in CSV order without a Run, encounter pool or visit draw.
    // 런과 인카운터 풀, 방문 추첨 없이 CSV 순서대로 활성 행을 읽습니다.
    PROJECTA_API bool LoadDefinitions(TArray<FRunTownDefinition>& OutTowns, FText& OutError);
    PROJECTA_API bool Load(FRunTargetState& State, FText& OutError);
    PROJECTA_API bool LoadFromString(FString CsvText, FRunTargetState& State, FText& OutError);
    PROJECTA_API bool Validate(const FRunTargetState& State, FText& OutError);
    PROJECTA_API bool DrawDestinations(const FRunTargetState& State, int32 CombatIndex, TArray<FGameplayTag>& OutTags);
    PROJECTA_API bool ValidateDestinations(const URunSaveGame& Save);
    // Draw the town of one combat boundary from the frozen weights and seed.
    // 고정된 가중치와 시드로 전투 경계 하나의 마을을 뽑습니다.
    PROJECTA_API const FRunTownDefinition* SelectTown(const FRunTargetState& State, int32 CombatIndex);
    // Draw one pool encounter per slot of that town with the existing group and variant weights, never repeating an ID.
    // 그 마을의 슬롯마다 기존 그룹·변형 가중치로 풀 인카운터 하나를 뽑으며 같은 ID를 반복하지 않습니다.
    PROJECTA_API bool SelectOffers(const FRunTargetState& State, int32 CombatIndex, TArray<FRunEncounterOffer>& OutOffers, FText& OutError);
    // Copy the boundary's town into a fresh visit and clear per-visit shop state.
    // 경계의 마을을 새 방문에 복사하고 방문별 상점 상태를 비웁니다.
    PROJECTA_API bool ApplyVisit(const FRunTargetState& State, int32 CombatIndex, FRunEncounterProgress& Progress);
    PROJECTA_API bool MatchesVisit(const FRunTargetState& State, int32 CombatIndex, const FRunEncounterProgress& Progress);
}
