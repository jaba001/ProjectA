#include "Game/Run/RunMirageShop.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownEncounters.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunTownShops.h"
#include "Game/Run/RunWeaponSkillRules.h"

namespace
{
    int32 MirageStockIndex(const FRunItemShopState& Shop, FGuid CharacterId, FName EncounterId, int32 Visit)
    {
        return Shop.MirageStocks.IndexOfByPredicate([&](const FRunMirageStock& Stock)
        {
            return Stock.CharacterId == CharacterId
                && Stock.EncounterId == EncounterId
                && Stock.Visit == Visit;
        });
    }

    FName MirageOfferId(const FGuid& ItemId)
    {
        return FName(*(TEXT("Mirage_") + ItemId.ToString(EGuidFormats::Digits)));
    }

    bool RollMirageStock(URunSaveGame& Save, FRunMirageStock& Stock, FText& OutError)
    {
        using namespace RunItemRarityProbabilities;
        const FRunItemShopState& Shop = Save.ItemShopState;
        const FGameplayTag Town = Save.EncounterProgress.TownTag;
        const auto* Grades = FindStockProbabilities(Shop, RunTownLayout::GetVisitTag(Stock.Visit), Town);
        OutError = FText::FromString(TEXT("이 구간의 진열 확률을 확인할 수 없습니다."));
        if (!Grades || Save.WeaponSkillRules.SchemaVersion != 1) return false;
        FSelectionPool Pool;
        if (!Pool.Prepare(Shop.Catalog, *Grades, {}, OutError, &Save.WeaponSkillRules, true, Town, EStockSource::OutsideTown)) return false;
        if (Pool.Num() == 0)
        {
            OutError = FText::FromString(TEXT("이 구간에서 신기루 상인이 보여 줄 장비가 없습니다."));
            return false;
        }
        // Draw from the remaining grades when a scarce grade runs out, keeping the visit's weights.
        // 후보가 적은 등급이 소진되면 남은 등급에 구간별 가중치를 적용해 이어서 뽑습니다.
        const uint32 Seed = HashCombineFast(GetTypeHash(Save.TargetRun.EncounterSeed), GetTypeHash(Stock.CharacterId));
        FRandomStream Random(HashCombineFast(Seed, HashCombineFast(GetTypeHash(Stock.Visit), GetTypeHash(Stock.Rerolls))));
        const int32 Count = FMath::Min(RunMirageShop::StockSize, Pool.Num());
        TArray<int32> Indices;
        if (!MoveTemp(Pool).Draw(Count, false, Random, Indices, OutError)) return false;
        Stock.Offers.Reset();
        for (int32 Index : Indices)
        {
            FRunItemShopOffer& Offer = Stock.Offers.AddDefaulted_GetRef();
            if (!RunWeaponSkillRules::Generate(Shop.Catalog[Index], Save.WeaponSkillRules, Random, Offer.Item, OutError)) return false;
            Offer.OfferId = MirageOfferId(Offer.Item.ItemInstanceId);
        }
        return true;
    }
}

int32 RunMirageShop::Price(const FRunItemDefinition& Item)
{
    return FMath::CeilToInt32(Item.Price * 1.5f);
}

const FRunMirageStock* RunMirageShop::FindStock(const FRunItemShopState& Shop, FGuid CharacterId, FName EncounterId, int32 Visit)
{
    const int32 Index = MirageStockIndex(Shop, CharacterId, EncounterId, Visit);
    return Shop.MirageStocks.IsValidIndex(Index) ? &Shop.MirageStocks[Index] : nullptr;
}

bool RunMirageShop::Apply(URunSaveGame& Save, FRunPartyMember& Buyer, const FRunTownEncounterCommand& Command, FText& OutError)
{
    OutError = FText::FromString(TEXT("신기루 상인의 진열을 다시 확인해 주세요."));
    if (Command.TargetId != Buyer.CharacterId || Command.CharacterId != Buyer.CharacterId
        || Command.PartnerId.IsValid() || Command.Wager != 0) return false;
    FRunItemShopState& Shop = Save.ItemShopState;
    const int32 Index = MirageStockIndex(Shop, Buyer.CharacterId, Command.EncounterId, Command.Visit);
    if (Index == INDEX_NONE)
    {
        if (!Command.OptionId.IsNone()) return false;
        FRunMirageStock& NewStock = Shop.MirageStocks.AddDefaulted_GetRef();
        NewStock.CharacterId = Buyer.CharacterId;
        NewStock.EncounterId = Command.EncounterId;
        NewStock.Visit = Command.Visit;
        if (!RollMirageStock(Save, NewStock, OutError)) return false;
        RunChoiceLog::Add(Save, ERunChoiceKind::Stock, Command.EncounterId, Buyer.CharacterId, NAME_None, RunChoiceLog::ItemStock(NewStock.Offers));
        return true;
    }
    FRunMirageStock& Stock = Shop.MirageStocks[Index];
    if (Stock.Offers.ContainsByPredicate([](const FRunItemShopOffer& Offer) { return Offer.bSold; })) return false;
    const bool bReroll = Command.OptionId == Stock.RerollId();
    FRunItemShopOffer* Product = Stock.Offers.FindByPredicate([&](const FRunItemShopOffer& Offer) { return Offer.OfferId == Command.OptionId; });
    if (bReroll ? Stock.Rerolls == MAX_int32 : !Product) return false;
    const int32 Gold = bReroll ? RerollPrice : Price(Product->Item);
    const RunTownShops::FCost Cost = RunTownShops::GetCost({}, Gold);
    if (Gold <= 0 || !RunTownShops::CanPay(Buyer, Cost))
    {
        OutError = FText::FromString(TEXT("골드가 부족합니다."));
        return false;
    }
    RunTownShops::Pay(Buyer, Cost);
    if (bReroll)
    {
        ++Stock.Rerolls;
        if (!RollMirageStock(Save, Stock, OutError)) return false;
        RunChoiceLog::Add(Save, ERunChoiceKind::Reroll, Command.EncounterId, Buyer.CharacterId, NAME_None, RunChoiceLog::ItemStock(Stock.Offers), -Gold);
        return true;
    }
    RunChoiceLog::Add(Save, ERunChoiceKind::Purchase, Command.EncounterId, Buyer.CharacterId, RunChoiceLog::ItemKey(Product->Item), RunChoiceLog::ItemStock(Stock.Offers), -Gold);
    Buyer.Items.Add(RunTownShops::MakePurchase(Product->Item, Cost));
    Product->bSold = true;
    FRunTownEncounterRecord& Record = Save.TargetRun.TownEncounter.Records.AddDefaulted_GetRef();
    Record.Request = Command;
    Record.OptionId = Product->OfferId;
    Record.Item = Product->Item.DisplayName;
    Record.Gold = -Gold;
    OutError = FText::GetEmpty();
    return true;
}

bool RunMirageShop::Validate(const URunSaveGame& Save, const RunItemShopCatalog::FCatalogIndex& Index, FText& OutError)
{
    const FRunItemShopState& Shop = Save.ItemShopState;
    OutError = FText::FromString(TEXT("저장된 신기루 상인의 진열 또는 구매 정보가 올바르지 않습니다."));
    const int32 CurrentVisit = RunTownServices::VisitNumber(Save.CompletedNodes.Num());
    TMap<TPair<FGuid, int32>, const FRunTownEncounterRecord*> Receipts;
    for (const FRunTownEncounterRecord& Record : Save.TargetRun.TownEncounter.Records)
    {
        const auto* Event = RunTownEncounters::Find(Record.Request.EncounterId);
        if (!Event || Event->Mode != RunTownEncounters::EMode::Mirage) continue;
        const TPair<FGuid, int32> Key(Record.Request.CharacterId, Record.Request.Visit);
        if (Receipts.Contains(Key)) return false;
        Receipts.Add(Key, &Record);
    }
    TSet<TPair<FGuid, int32>> Visits;
    for (const FRunMirageStock& Stock : Shop.MirageStocks)
    {
        bool bRepeated = false;
        Visits.Add({Stock.CharacterId, Stock.Visit}, &bRepeated);
        if (bRepeated || Stock.Rerolls < 0
            || !FMath::IsWithinInclusive(Stock.Offers.Num(), 1, StockSize)
            || !FMath::IsWithinInclusive(Stock.Visit, 1, CurrentVisit)
            || !Save.Party.ContainsByPredicate([&](const FRunPartyMember& Member) { return Member.bCreated && Member.CharacterId == Stock.CharacterId; })) return false;
        const auto* Encounter = RunTownEncounters::Find(Stock.EncounterId);
        const FRunTownDefinition* Town = RunTownLayout::SelectTown(Save.TargetRun, (Stock.Visit - 1) * 2);
        if (!Town || !Encounter
            || Encounter->Mode != RunTownEncounters::EMode::Mirage
            || !Encounter->TownTags.HasTagExact(Town->TownTag)) return false;
        const auto* Grades = RunItemRarityProbabilities::FindStockProbabilities(Shop, RunTownLayout::GetVisitTag(Stock.Visit), Town->TownTag);
        if (!Grades) return false;
        const FRunTownEncounterRecord* Receipt = nullptr;
        if (Receipts.RemoveAndCopyValue({Stock.CharacterId, Stock.Visit}, Receipt) && Receipt->Request.EncounterId != Stock.EncounterId) return false;
        TSet<int32> Seen;
        TSet<FName> Offers;
        int32 Sold = 0;
        for (const FRunItemShopOffer& Offer : Stock.Offers)
        {
            const int32 CatalogIndex = Index.Find(Offer.Item);
            FText Error;
            if (!Shop.Catalog.IsValidIndex(CatalogIndex)
                || Seen.Contains(CatalogIndex) || Offers.Contains(Offer.OfferId)
                || Offer.OfferId != MirageOfferId(Offer.Item.ItemInstanceId)
                || RunItemShopCatalog::MatchesStockSource(Offer.Item, Town->TownTag)
                || Offer.Item.Tags.HasTagExact(RunItemCatalog::GetDrawSuspendedTag())
                || !RunItemRarityProbabilities::AllowsRarity(*Grades, Offer.Item.CatalogRarityTag)
                || !RunItemShopCatalog::IsSameBaseDefinition(Shop.Catalog[CatalogIndex], Offer.Item)
                || !RunWeaponSkillRules::ValidateGeneratedCopy(Offer.Item, Save.WeaponSkillRules, Error)) return false;
            if (Offer.bSold)
            {
                if (!Receipt || Receipt->OptionId != Offer.OfferId
                    || Receipt->Request.OptionId != Offer.OfferId || Receipt->Gold != -Price(Offer.Item)) return false;
                ++Sold;
            }
            Seen.Add(CatalogIndex);
            Offers.Add(Offer.OfferId);
        }
        if (Sold != (Receipt ? 1 : 0)) return false;
    }
    if (!Receipts.IsEmpty()) return false;
    OutError = FText::GetEmpty();
    return true;
}
