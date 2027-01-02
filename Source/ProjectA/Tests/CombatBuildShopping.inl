#include "DataAsset/RunWeaponSkillRulesDataAsset.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunEncounterPool.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownShops.h"

namespace CombatBuildBalance
{
    struct FBuild
    {
        FString Axis;
        FString Name;
        TArray<FName> Items;
        int32 Cost = 0;
        int32 WeaponCount = 1;
    };

    struct FTrial
    {
        int32 Start = 0;
        int32 Goal = 0;
        FString Route;
        TArray<FName> Opening;
        FName Substitute;
    };

    struct FReceipt
    {
        int32 Purchases = 0;
        int32 Rerolls = 0;
        int32 Fees = 0;
        int32 EarlySpend = 0;
        int32 Matched = 0;
        FString Opening;
        FString Missing;
        FString Worn;
    };

    struct FDisplay
    {
        int32 Fee = 0;
        TArray<FRunItemShopOffer> Offers;
    };

    struct FShop
    {
        TSet<FName> Eligible;
        TArray<FDisplay> Displays;
    };

    struct FVisit
    {
        FGameplayTag Town;
        TArray<FShop> Shops;
    };

    struct FMarket
    {
        int32 Budget = 0;
        TArray<FVisit> Visits;
        TMap<FName, const FRunItemDefinition*> Catalog;

        // Pre-roll the same shelves for all strategies. A buyer sees a new shelf only after paying its actual fee.
        // 전략별로 같은 진열을 만나도록 미리 추첨합니다. 실제 갱신 비용을 낸 뒤에만 새 상품을 살 수 있습니다.
        bool Prepare(int32 Seed, const TArray<FRunItemDefinition>& Items, const UPartyDefinitionDataAsset* Party, FText& Error)
        {
            FRunTargetState Target;
            Target.SchemaVersion = 1;
            FRunItemShopState Shop;
            Shop.SchemaVersion = Shop.SelectionVersion = 1;
            Shop.Catalog = Items;
            FRunWeaponSkillRulesState Rules;
            if (!URunWeaponSkillRulesDataAsset::ResolveForParty(Party)->BuildState(Rules, Error)
                || !RunEncounterPool::Load(Target, Error)
                || !RunTownLayout::Load(Target, Error)
                || !RunItemRarityProbabilities::Load(Shop.RarityProbabilities, Error)
                || !RunItemRarityProbabilities::LoadTownRarities(Shop.TownRarities, Error)) return false;
            Target.EncounterSeed = Seed;
            FRandomStream Seeds(Seed);
            for (const int32 VisitNumber : {5, 9})
            {
                int32 Boundary = (VisitNumber - 1) * 2;
                const FRunTownDefinition* Town = RunTownLayout::SelectTown(Target, Boundary);
                // HP purchases cannot be compared against a gold budget. Take the next town in the same phase.
                // HP 결제는 골드 예산으로 비교할 수 없으므로 같은 구간의 다음 마을을 사용합니다.
                if (Town && RunTownShops::Find(Town->TownTag).HPPerGold > 0)
                {
                    Boundary += 2;
                    Town = RunTownLayout::SelectTown(Target, Boundary);
                }
                TArray<FRunEncounterOffer> Offers;
                if (!Town || RunTownShops::Find(Town->TownTag).HPPerGold > 0
                    || !RunTownLayout::SelectOffers(Target, Boundary, Offers, Error)) return false;
                FVisit& Visit = Visits.AddDefaulted_GetRef();
                Visit.Town = Town->TownTag;
                for (const FRunEncounterOffer& Profile : Offers)
                {
                    if (!Profile.IsItemShop()) continue;
                    if (!RunItemShopCatalog::BeginVisit(Shop, Profile.EncounterId, Profile.ItemQuery, Profile.ItemStockPolicyVersion, Error,
                        &Rules, Visit.Town, RunTownLayout::GetVisitTag(VisitNumber), &Seeds)) return false;
                    FShop& Store = Visit.Shops.AddDefaulted_GetRef();
                    TArray<FGameplayTagContainer> Tags;
                    TArray<int32> Candidates;
                    if (!RunItemRarityProbabilities::GetEligibleShopTags(Shop, Tags, Error, &Rules, &Candidates)) return false;
                    for (int32 Index : Candidates) Store.Eligible.Add(Items[Index].ItemId);
                    Store.Displays.Add({0, Shop.Offers});
                    for (int32 Roll = 0; Roll < 3; ++Roll)
                    {
                        const int32 Price = Shop.RerollPrice;
                        if (!RunItemShopCatalog::Reroll(Shop, Error, &Rules, &Seeds)) return false;
                        Store.Displays.Add({Price, Shop.Offers});
                    }
                }
                if (Visit.Shops.Num() != 6) return false;
            }
            return true;
        }

        FString Names(const TArray<FName>& Items) const
        {
            return FString::JoinBy(Items, TEXT(" / "), [&](FName Id) { return Catalog.FindChecked(Id)->DisplayName.ToString(); });
        }

        static TArray<FName> Missing(const TArray<FName>& Goal, const TArray<FName>& Owned)
        {
            TArray<FName> Needed = Goal;
            for (FName Id : Owned) Needed.RemoveSingle(Id);
            return Needed;
        }

        void Equip(FPartySnapshotMember& Member, const TArray<FRunItemDefinition>& Items, const TArray<FName>& Goal, TArray<FName> Owned) const
        {
            const auto HasTag = [&](FName Id, FGameplayTag Tag) { return Catalog.FindChecked(Id)->Tags.HasTag(Tag); };
            const auto IsBow = [&](FName Id) { return HasTag(Id, EquipmentCombatRules::CommonBowTag); };
            const auto IsQuiver = [&](FName Id) { return HasTag(Id, EquipmentCombatRules::QuiverTag); };
            Member.EquipmentIds.Reset();
            for (FName Item : Goal) if (Owned.RemoveSingle(Item)) Member.EquipmentIds.Add(Item);
            // A target quiver can use a previously acquired bow. Never let it displace a two-handed staff on its own.
            // 목표 화살통은 이전에 얻은 활과 쓸 수 있습니다. 화살통만으로 양손 지팡이를 밀어내지 않습니다.
            if (Member.EquipmentIds.ContainsByPredicate(IsQuiver) && !Member.EquipmentIds.ContainsByPredicate(IsBow))
            {
                const int32 Bow = Owned.IndexOfByPredicate(IsBow);
                if (Bow != INDEX_NONE)
                {
                    Member.EquipmentIds.Add(Owned[Bow]);
                    Owned.RemoveAt(Bow);
                }
            }
            for (int32 Index = Owned.Num() - 1; Index >= 0; --Index) Member.EquipmentIds.Add(Owned[Index]);
            const TArray<FName> Quivers = Member.EquipmentIds.FilterByPredicate(IsQuiver);
            Member.EquipmentIds.RemoveAll(IsQuiver);
            FRunPartyMember Wearer;
            SnapshotLoadout::BuildMember(Member, {}, Items, Wearer);
            const int32 Main = RunEquipmentRules::FindItemIndexAtSlot(Wearer, URunEquipmentCatalog::GetWeaponSlot(0));
            Member.EquipmentIds.Reset();
            for (const auto& Slot : Wearer.Equipment.Slots) Member.EquipmentIds.Add(Wearer.Items[Slot.ItemIndex].ItemId);
            if (!Quivers.IsEmpty() && Wearer.Items.IsValidIndex(Main)
                && IsBow(Wearer.Items[Main].ItemId)) Member.EquipmentIds.Add(Quivers[0]);
        }

        void Buy(int32 Stage, TArray<FName> Goal, FName Substitute, FName Replace, TArray<FName>& Owned, FReceipt& Receipt) const
        {
            const FVisit& Visit = Visits[Stage];
            FRunPartyMember Buyer;
            Buyer.Gold = (Stage == 0 ? Budget / 2 : Budget) - Receipt.Purchases - Receipt.Fees;
            TArray<FName> Needed = Missing(Goal, Owned);
            // Inspect every free display before spending gold to refresh a shop. Never consult a future offer to decide whether to refresh.
            // 무료 진열을 모두 살펴본 뒤 갱신하며, 아직 보지 못한 상품은 갱신 여부 판정에 쓰지 않습니다.
            TSet<int32> Finished;
            for (int32 Page = 0; Page <= 3; ++Page)
            {
                for (int32 Index = 0; Index < Visit.Shops.Num(); ++Index)
                {
                    if (Finished.Contains(Index)) continue;
                    const FShop& Store = Visit.Shops[Index];
                    const FDisplay& Display = Store.Displays[Page];
                    const auto Affordable = [&](FName Id)
                    {
                        return Store.Eligible.Contains(Id) && RunTownShops::Price(*Catalog.FindChecked(Id), Visit.Town) <= Buyer.Gold - Display.Fee;
                    };
                    const bool bAlternative = !Substitute.IsNone() && Needed.Contains(Replace);
                    if (!Needed.ContainsByPredicate(Affordable) && !(bAlternative && Affordable(Substitute)))
                    {
                        Finished.Add(Index);
                        continue;
                    }
                    const auto Fee = RunTownShops::GetCost(Visit.Town, Display.Fee);
                    RunTownShops::Pay(Buyer, Fee);
                    Receipt.Fees += Fee.Gold;
                    if (Page > 0) ++Receipt.Rerolls;
                    TArray<FName> Priority = Needed;
                    if (bAlternative) Priority.Add(Substitute);
                    TSet<FName> Sold;
                    for (FName Id : Priority)
                    {
                        const bool bInstead = Id == Substitute && !Needed.Contains(Id);
                        if (bInstead && !Needed.Contains(Replace)) continue;
                        const auto* Offer = Display.Offers.FindByPredicate([Id](const FRunItemShopOffer& Product) { return Product.Item.ItemId == Id; });
                        if (!Offer || Sold.Contains(Offer->OfferId)) continue;
                        const auto Cost = RunTownShops::GetCost(Visit.Town, RunTownShops::Price(Offer->Item, Visit.Town));
                        if (!RunTownShops::CanPay(Buyer, Cost)) continue;
                        RunTownShops::Pay(Buyer, Cost);
                        Receipt.Purchases += Cost.Gold;
                        Sold.Add(Offer->OfferId);
                        Owned.Add(Id);
                        Needed.RemoveSingle(bInstead ? Replace : Id);
                    }
                }
            }
        }
    };
}
