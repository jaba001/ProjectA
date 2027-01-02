#include "Game/Run/RunWeaponOrders.h"
#include "Game/Run/RunEncounterTypes.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunWeaponSkillRules.h"

namespace
{
    FGameplayTagQuery WeaponOrderQuery()
    {
        FGameplayTagContainer Required;
        Required.AddTag(RunItemCatalog::GetCommonTag());
        Required.AddTag(RunItemShopCatalog::GetWeaponTag());
        Required.AddTag(RunItemShopCatalog::ResolveRarityTag(TEXT("주황색")));
        return FGameplayTagQuery::MakeQuery_MatchAllTags(Required);
    }

    FName WeaponOrderId(const FGuid& ItemId)
    {
        return FName(*(TEXT("PartyOrder_") + ItemId.ToString(EGuidFormats::Digits)));
    }
}

bool RunWeaponOrders::IsOpen(const FRunEncounterProgress& Progress)
{
    const FRunEncounterOffer* Offer = Progress.FindSelectedOffer();
    return Progress.IsTownVisit()
        && RunTownServices::VisitNumber(Progress.AfterCompletedNodeCount) == Visit
        && Offer && Offer->GetResolvedTag().MatchesTag(FRunEncounterOffer::GetBasicItemShopTag());
}

bool RunWeaponOrders::IsComplete(const FRunItemShopState& Shop)
{
    return Shop.PartyOrders.ContainsByPredicate([](const FRunItemShopOffer& Offer) { return Offer.bSold; });
}

bool RunWeaponOrders::Generate(FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, int32 Seed, FText& OutError)
{
    if (!Shop.PartyOrders.IsEmpty() || Rules.SchemaVersion != 1) return true;
    // Use the Run catalog rather than the visited town's grade table, which can exclude orange entirely.
    // 주황색을 제외하는 방문 마을의 확률표 대신 Run 카탈로그에 주문 조건을 적용합니다.
    RunItemRarityProbabilities::FSelectionPool Pool;
    if (!Pool.Prepare(Shop.Catalog, Shop.RarityProbabilities, WeaponOrderQuery(), OutError, &Rules, true)) return false;
    const int32 Count = FMath::Min(Limit, Pool.Num());
    if (Count == 0) return true;
    FRandomStream Random(Seed);
    TArray<int32> Indices;
    if (!MoveTemp(Pool).Draw(Count, false, Random, Indices, OutError)) return false;
    TArray<FRunItemShopOffer> Orders;
    for (int32 Index : Indices)
    {
        FRunItemShopOffer& Offer = Orders.AddDefaulted_GetRef();
        if (!RunWeaponSkillRules::Generate(Shop.Catalog[Index], Rules, Random, Offer.Item, OutError)) return false;
        Offer.OfferId = WeaponOrderId(Offer.Item.ItemInstanceId);
    }
    Shop.PartyOrders = MoveTemp(Orders);
    return true;
}

bool RunWeaponOrders::Validate(const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const RunItemShopCatalog::FCatalogIndex& Index, int32 CompletedCombats, FText& OutError)
{
    if (Shop.PartyOrders.IsEmpty()) return true;
    OutError = FText::FromString(TEXT("저장된 파티 무기 주문 목록이 올바르지 않습니다."));
    if (RunTownServices::VisitNumber(CompletedCombats) < Visit || Shop.PartyOrders.Num() > Limit) return false;
    const FGameplayTagQuery Query = WeaponOrderQuery();
    TSet<int32> Items;
    TSet<FName> Offers;
    int32 Sold = 0;
    for (const FRunItemShopOffer& Offer : Shop.PartyOrders)
    {
        const int32 CatalogIndex = Index.Find(Offer.Item);
        FText CopyError;
        FGameplayTagContainer Tags = Offer.Item.Tags;
        Tags.AddTag(Offer.Item.CatalogRarityTag);
        if (!Shop.Catalog.IsValidIndex(CatalogIndex)
            || Items.Contains(CatalogIndex) || Offers.Contains(Offer.OfferId)
            || Offer.OfferId != WeaponOrderId(Offer.Item.ItemInstanceId)
            || !Query.Matches(Tags) || !RunItemShopCatalog::MatchesStockSource(Offer.Item)
            || Tags.HasTagExact(RunItemCatalog::GetDrawSuspendedTag())
            || !RunItemShopCatalog::IsSameBaseDefinition(Shop.Catalog[CatalogIndex], Offer.Item)
            || !RunWeaponSkillRules::ValidateGeneratedCopy(Offer.Item, Rules, CopyError)) return false;
        if (Offer.bSold && ++Sold > 1) return false;
        Items.Add(CatalogIndex);
        Offers.Add(Offer.OfferId);
    }
    OutError = FText::GetEmpty();
    return true;
}

void RunWeaponOrders::AppendCards(const FRunItemShopState& Shop, const FRunEncounterProgress& Progress, TArray<FRunItemShopOffer>& Cards)
{
    if (Shop.PartyOrders.IsEmpty() || !IsOpen(Progress)) return;
    const bool bComplete = IsComplete(Shop);
    for (const FRunItemShopOffer& Order : Shop.PartyOrders)
    {
        FRunItemShopOffer& Card = Cards.Add_GetRef(Order);
        Card.bPartyOrder = true;
        Card.bSold = bComplete;
    }
}
