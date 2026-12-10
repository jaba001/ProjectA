#pragma once

#include "CoreMinimal.h"
#include "Game/Run/TargetRunTypes.h"

namespace RunTownLayout
{
    // Building slots per town; the level places one clickable building for each index of every theme.
    // 마을당 건물 슬롯 수이며 레벨은 테마마다 인덱스별로 클릭 가능한 건물을 하나씩 배치합니다.
    constexpr int32 SlotCount = 3;
    constexpr int32 MaximumTowns = 16;
    constexpr int32 MaximumCategories = 6;

    PROJECTA_API FGameplayTag GetBasicTownTag();
    PROJECTA_API bool Load(FRunTargetState& State, FText& OutError);
    PROJECTA_API bool LoadFromString(FString CsvText, FRunTargetState& State, FText& OutError);
    PROJECTA_API bool Validate(const FRunTargetState& State, FText& OutError);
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
    // Stock profile of a shop visit: a category tab narrows the basic shop and allows fewer than five goods.
    // 상점 방문의 진열 조건이며 분류 탭은 기본 상점을 좁히고 5개 미만 진열을 허용합니다.
    PROJECTA_API void ResolveShopProfile(const FRunEncounterOffer& Offer, FGameplayTag Category, FGameplayTagQuery& OutQuery, int32& OutStockPolicyVersion);
    PROJECTA_API bool IsAllowedShopProfile(const FRunTargetState& State, const FRunEncounterOffer& Offer, const FGameplayTagQuery& Query, int32 StockPolicyVersion);
}
