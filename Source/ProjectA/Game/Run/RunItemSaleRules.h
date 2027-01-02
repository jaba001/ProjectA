#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemSaleTypes.h"

struct FRunPartyMember;
struct FRunItemDefinition;
struct FRunItemShopState;
struct FRunEncounterProgress;

namespace RunItemSaleRules
{
    PROJECTA_API int32 GetPrice(const FRunItemDefinition& Item);
    // Why this copy can never be sold, or empty when it can.
    // 이 사본을 판매할 수 없는 이유이며 판매할 수 있으면 비어 있습니다.
    PROJECTA_API FText GetLockReason(const FRunItemDefinition& Item);
    PROJECTA_API bool Validate(const FRunPartyMember& Member, const FRunItemShopState& Shop, const FRunEncounterProgress& Encounter, const FRunItemSaleCommand& Command, FText& OutError);
    PROJECTA_API bool Apply(FRunPartyMember& Member, FRunItemShopState& Shop, const FRunEncounterProgress& Encounter, const FRunItemSaleCommand& Command, FText& OutError);
}
