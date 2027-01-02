#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemShopTypes.h"

struct FRunPartyMember;

// Towns whose equipment shops differ from the common rules, read from TOWN_SHOP_RULES.csv.
// 장비 상점 규칙이 공통과 다른 마을을 TOWN_SHOP_RULES.csv에서 읽습니다.
namespace RunTownShops
{
    struct FRule
    {
        float PriceScale = 1.f;
        int32 FirstReroll = 1;
        // Current HP taken for each gold of the price; zero means the town charges gold.
        // 가격 1골드마다 내는 현재 HP이며 0이면 골드로 받는 마을입니다.
        int32 HPPerGold = 0;
        // Shows the town emblem on the nameplates of the equipment shops.
        // 장비 상점 이름표에 마을 문장을 붙입니다.
        bool bNameplateEmblem = false;
        // Schema version zero keeps the grade table of the visited zone.
        // 버전이 0이면 방문 구간의 등급 확률을 그대로 씁니다.
        FRunItemRarityProbabilityState Rarities;
    };

    struct FCost
    {
        int32 Gold = 0;
        int32 HP = 0;
    };

    PROJECTA_API const FRule& Find(FGameplayTag TownTag);
    // Gold price of an item in this town, rounded up.
    // 이 마을에서 파는 아이템의 골드 가격이며 소수점은 올립니다.
    PROJECTA_API int32 Price(const FRunItemDefinition& Item, FGameplayTag TownTag);
    // What the buyer hands over for a gold price in this town.
    // 이 마을에서 골드 가격만큼 살 때 실제로 내는 것입니다.
    PROJECTA_API FCost GetCost(FGameplayTag TownTag, int32 Gold);
    PROJECTA_API bool CanPay(const FRunPartyMember& Member, const FCost& Cost);
    PROJECTA_API void Pay(FRunPartyMember& Member, const FCost& Cost);
    // The copy the buyer receives; equipment paid for with HP can never be sold.
    // 구매자가 받는 사본이며 HP를 내고 산 장비는 판매할 수 없습니다.
    PROJECTA_API FRunItemDefinition MakePurchase(const FRunItemDefinition& Item, const FCost& Cost);
    PROJECTA_API FText CostText(const FCost& Cost);
    // Price line of a product: the usual price where the town charges more, and the HP left after paying with HP.
    // 상품의 가격 문구로, 더 비싼 마을은 원래 가격을, 체력으로 내는 마을은 내고 남을 HP를 함께 적습니다.
    PROJECTA_API FText DescribePrice(const FRunItemDefinition& Item, FGameplayTag TownTag, const FRunPartyMember* Buyer);
}
