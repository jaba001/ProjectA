#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemShopTypes.h"

struct FRunEncounterProgress;
struct FRunWeaponSkillRulesState;
namespace RunItemShopCatalog
{
    class FCatalogIndex;
}

namespace RunWeaponOrders
{
    constexpr int32 Visit = 9;
    constexpr int32 Limit = 3;
    constexpr int32 Price = 23;

    bool IsOpen(const FRunEncounterProgress& Progress);
    bool IsComplete(const FRunItemShopState& Shop);
    bool Generate(FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, int32 Seed, FText& OutError);
    bool Validate(const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const RunItemShopCatalog::FCatalogIndex& Index, int32 CompletedCombats, FText& OutError);
    void AppendCards(const FRunItemShopState& Shop, const FRunEncounterProgress& Progress, TArray<FRunItemShopOffer>& Cards);
}
