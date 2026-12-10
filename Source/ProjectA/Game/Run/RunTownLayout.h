#pragma once

#include "CoreMinimal.h"
#include "Game/Run/TargetRunTypes.h"

namespace RunTownLayout
{
    // Building slots per town; the level places one clickable building for each index.
    // 마을당 건물 슬롯 수이며 레벨은 인덱스마다 클릭 가능한 건물을 하나씩 배치합니다.
    constexpr int32 SlotCount = 3;

    PROJECTA_API FGameplayTag GetBasicTownTag();
    PROJECTA_API bool Load(FRunTargetState& State, FText& OutError);
    PROJECTA_API bool LoadFromString(FString CsvText, FRunTargetState& State, FText& OutError);
    PROJECTA_API bool Validate(const FRunTargetState& State, FText& OutError);
    // Draw one pool encounter per slot with the existing group and variant weights, never repeating an ID.
    // 기존 그룹·변형 가중치로 슬롯마다 풀 인카운터 하나를 뽑으며 같은 ID를 반복하지 않습니다.
    PROJECTA_API bool SelectOffers(const FRunTargetState& State, int32 CombatIndex, TArray<FRunEncounterOffer>& OutOffers, FText& OutError);
}
