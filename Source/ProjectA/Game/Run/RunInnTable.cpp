#include "Game/Run/RunInnTable.h"
#include "Game/Run/RunFixedEvents.h"

#include "Combat/Round/CombatReport.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunInnCombat.h"
#include "Game/Run/RunItemSaleRules.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunPersonalRules.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunTownShops.h"
#include "Game/Run/RunWeaponSkillRules.h"

namespace RunInnTable
{
    bool Locked(const FRunInnTable& Table, FGuid CharacterId, FGuid ItemId)
    {
        if (!ItemId.IsValid()) return false;
        const auto* Seat = Table.Seats.Find(CharacterId);
        if (Seat && Seat->Is(TEXT("Town.Guest.Eunha")) && Seat->OtherItemId == ItemId) return true;
        return Table.Deliveries.ContainsByPredicate([&](const FRunInnDelivery& Delivery)
        {
            return Delivery.CharacterId == CharacterId && Delivery.ItemId == ItemId
                && Delivery.Is(TEXT("Town.Guest.Bom"));
        });
    }

    void Trade(FRunInnSeat& Seat, FGameplayTag Shop, FName ShopId, bool bReroll, int32 Discount)
    {
        Seat.UsedShops.AddTag(Shop);
        if (bReroll) Seat.RerolledShops.AddTag(Shop);
        if (bReroll && Seat.ExtraShop == ShopId)
        {
            Seat.ExtraShop = NAME_None;
            Seat.ExtraStock.Reset();
        }
        if (FamilyShop(Seat.Active, Shop))
        {
            Seat.Result = TEXT("별 · 가게를 이용해 약속이 끝났습니다.");
            Seat.Active = {};
        }
        if (Discount > 0)
        {
            Seat.bCoupon = false;
            Seat.Result = FString::Printf(TEXT("별 · 할인권 사용, %dG 절약"), Discount);
        }
    }

    static FRunInnDelivery& Carry(FRunInnTable& Table, const FRunInnSeat& Seat, FGuid CharacterId, FGuid ItemId, int32 Price)
    {
        auto& Delivery = Table.Deliveries.AddDefaulted_GetRef();
        Delivery.CharacterId = CharacterId;
        Delivery.Visit = Seat.Visit + 1;
        Delivery.Source = Seat.Chosen;
        Delivery.ItemId = ItemId;
        Delivery.Price = Price;
        return Delivery;
    }

    static bool FinishDelivery(URunSaveGame& Save, FRunPartyMember& Member, FRunInnSeat& Seat, const FRunInnSelection& Pick, FText& Error)
    {
        auto& Deliveries = Save.TargetRun.InnTable.Deliveries;
        const int32 Index = Deliveries.IndexOfByPredicate([&](const FRunInnDelivery& Entry)
        {
            return Entry.CharacterId == Member.CharacterId && Entry.Visit == Seat.Visit
                && Entry.Source == Pick.Option && Entry.ItemId == Pick.ItemId;
        });
        if (Index == INDEX_NONE || Member.Equipment.Revision == MAX_int32) return false;
        const auto& Delivery = Deliveries[Index];
        if (Pick.Action == ERunInnAction::Buy)
        {
            const auto Cost = RunTownShops::GetCost(Delivery.Town, Delivery.Price);
            if (!RunTownShops::CanPay(Member, Cost)) return false;
            RunTownShops::Pay(Member, Cost);
            Member.Items.Add(RunTownShops::MakePurchase(Delivery.Reserved.Item, Cost));
            ++Member.Equipment.Revision;
            Seat.Result = TEXT("두루 · 예약품 구매 완료");
        }
        else
        {
            const int32 Item = Member.Items.IndexOfByPredicate([&](const FRunItemDefinition& Entry) { return Entry.ItemInstanceId == Pick.ItemId; });
            if (Item == INDEX_NONE || Member.Gold > MAX_int32 - Delivery.Price) return false;
            if (Pick.Action == ERunInnAction::Sell && !RunItemSaleRules::GetLockReason(Member.Items[Item]).IsEmpty()) return false;
            if (!RunEquipmentRules::RemoveBagItem(Member, Item, Error)) return false;
            if (auto* Claim = RunPersonalRules::FindItemClaim(Save, Pick.ItemId)) Claim->bItemSold = true;
            Member.Gold += Delivery.Price;
            Seat.Result = FString::Printf(TEXT("%s · %dG 수령"), Pick.Action == ERunInnAction::Sell ? TEXT("란") : TEXT("봄"), Delivery.Price);
        }
        Deliveries.RemoveAt(Index);
        return true;
    }

    static bool PickStock(URunSaveGame& Save, FRunPartyMember& Member, FRunInnSeat& Seat, const FRunInnSelection& Pick)
    {
        const auto* Shop = FindShop(Save.EncounterProgress, Pick.Option);
        if (!Shop) return false;
        auto* Stock = Save.EncounterProgress.TownStocks.FindByPredicate([&](const FRunTownShopStock& Row) { return Row.EncounterId == Shop->EncounterId; });
        if (!Stock) return false;
        auto* Product = Stock->Offers.FindByPredicate([&](const FRunItemShopOffer& Row) { return Row.OfferId == Pick.TargetId && Row.Item.ItemInstanceId == Pick.ItemId; });
        if (!Product || Product->bSold) return false;
        const FGameplayTag Town = Save.EncounterProgress.TownTag;
        const int32 Price = RunTownShops::Price(Product->Item, Town);
        if (Pick.Action == ERunInnAction::TryShoes)
        {
            if (Member.Gold < Price || Member.Equipment.Revision == MAX_int32) return false;
            Member.Gold -= Price;
            Member.Items.Add(Product->Item);
            ++Member.Equipment.Revision;
            Carry(Save.TargetRun.InnTable, Seat, Member.CharacterId, Pick.ItemId, Price);
            Seat.bTrialOpen = false;
            Seat.Result = TEXT("봄 · 다음 PvP에서 착용하고 다음 마을에서 반납하세요.");
        }
        else
        {
            auto& Delivery = Carry(Save.TargetRun.InnTable, Seat, Member.CharacterId, Pick.ItemId, Price);
            Delivery.Town = Town;
            Delivery.Reserved = *Product;
            Seat.Result = TEXT("두루 · 다음 마을 여관에서 구매할 수 있습니다.");
        }
        Product->bSold = true;
        return true;
    }

    static bool ExtraStock(URunSaveGame& Save, FRunInnSeat& Seat, FText& Error)
    {
        const auto* Shop = FindShop(Save.EncounterProgress, Seat.Chosen);
        if (!Shop) return false;
        FRunItemShopState Candidate = Save.ItemShopState;
        const FGameplayTag Visit = Candidate.TownRarities.IsEmpty() ? FGameplayTag() : RunTownLayout::GetVisitTag(Seat.Visit);
        const auto* Rules = Save.WeaponSkillRules.SchemaVersion == 1 ? &Save.WeaponSkillRules : nullptr;
        if (!RunItemShopCatalog::BeginVisit(Candidate, Shop->EncounterId, Shop->ItemQuery, Shop->ItemStockPolicyVersion, Error, Rules, Save.EncounterProgress.TownTag, Visit)
            || Candidate.Offers.Num() < 2) return false;
        Seat.ExtraShop = Shop->EncounterId;
        for (int32 Index = 0; Index < 2; ++Index)
        {
            FRunItemShopOffer& Offer = Seat.ExtraStock.Add_GetRef(Candidate.Offers[Index]);
            Offer.OfferId = FName(*FString::Printf(TEXT("InnExtra_%d_%d"), Seat.Visit, Index));
        }
        Seat.Result = TEXT("단비 · 다음 리롤까지 해당 가게에 두 점 추가");
        return true;
    }

    bool Apply(URunSaveGame& Save, int32 Index, const FRunInnSelection& Selection, FText& Error)
    {
        Error = FText::FromString(TEXT("식탁의 제안이나 대상이 바뀌었습니다. 다시 확인하세요."));
        if (!Save.Party.IsValidIndex(Index)) return false;
        FRunPartyMember& Member = Save.Party[Index];
        auto* Seat = Save.TargetRun.InnTable.Seats.Find(Member.CharacterId);
        if (!Seat || Seat->Visit != RunTownServices::VisitNumber(Save.CompletedNodes.Num())) return false;
        const auto View = Menu(Save.TargetRun, Save.EncounterProgress, Member);
        const auto* Row = View.Options.FindByPredicate([&](const auto& Entry) { return Entry.Selection == Selection; });
        if (!Row) return false;
        if (!Row->Blocked.IsEmpty())
        {
            Error = FText::FromString(Row->Blocked);
            return false;
        }
        const int32 Before = Member.Gold;
        if (Selection.Action == ERunInnAction::TryShoes)
        {
            if (!PickStock(Save, Member, *Seat, Selection)) return false;
        }
        else if (Selection.Action != ERunInnAction::Dine)
        {
            if (!FinishDelivery(Save, Member, *Seat, Selection, Error)) return false;
        }
        else
        {
            if (!Seat->bPrepaid && View.bPrepaid)
            {
                auto& Events = Save.TargetRun.TownEncounter;
                const auto* Ticket = RunFixedEvents::Ticket(Events, Member.CharacterId);
                if (!Ticket) return false;
                Events.Records[static_cast<int32>(Ticket - Events.Records.GetData())].RestVisit = Seat->Visit;
                Seat->bPrepaid = true;
            }
            Seat->Paid = Seat->bPrepaid ? 0 : 1;
            Member.Gold -= Seat->Paid;
            Seat->Chosen = Selection.Option;
            Seat->Active = Selection.Option;
            Seat->ItemId = Selection.ItemId;
            Seat->OtherItemId = Selection.OtherItemId;
            Seat->Result = Row->Label;
            if (Seat->Is(TEXT("Town.Guest.Dam"))) Seat->MonsterId = Selection.TargetId;
            if (Seat->Is(TEXT("Town.Guest.Danbi")))
            {
                if (!ExtraStock(Save, *Seat, Error)) return false;
                Seat->Active = {};
            }
            else if (Seat->Is(TEXT("Town.Guest.Duru")))
            {
                if (!PickStock(Save, Member, *Seat, Selection)) return false;
                Seat->Active = {};
            }
            else if (Seat->Is(TEXT("Town.Guest.Roco")))
            {
                Seat->NextMeal = Selection.Meal;
                Seat->bNextStory = Seat->Is(TEXT("Town.Guest.Roco.Story"));
                Seat->Result = TEXT("로코 · 다음 일반 여관 한 끼 선결제");
                Seat->Active = {};
            }
        }
        RunChoiceLog::Add(Save, ERunChoiceKind::Service, Save.EncounterProgress.TownTag.GetTagName(), Member.CharacterId, Selection.Option.GetTagName(), {}, Member.Gold - Before);
        Error = FText::GetEmpty();
        return true;
    }

    void Settle(URunSaveGame& Save, const FCombatReport* Report, bool bWon)
    {
        const int32 Index = Save.CompletedNodes.Num();
        const bool bPvp = Index % 2 != 0;
        const auto& Rounds = Save.TargetRun.PvpMatch.Rounds;
        const bool bMirror = bPvp && Rounds.IsValidIndex(Index / 2)
            && Rounds[Index / 2].IsPartyMirror();
        FRunInnTable& Table = Save.TargetRun.InnTable;
        for (auto& Member : Save.Party)
        {
            FRunInnSeat* Seat = Table.Seats.Find(Member.CharacterId);
            if (!Seat || Seat->Visit != RunTownServices::VisitNumber(Index)) continue;
            if (bPvp)
            {
                Seat->bTrialOpen = false;
                Seat->bCoupon = false;
                Table.Deliveries.RemoveAll([&](const auto& Delivery)
                {
                    return Delivery.CharacterId == Member.CharacterId && (Delivery.Visit <= Seat->Visit
                        || (!Delivery.Is(TEXT("Town.Guest.Duru")) && !RunInnCombat::WornSlot(Member, Delivery.ItemId).IsValid()));
                });
            }
            if (!Seat->Active.IsValid() || (!bPvp && Seat->Is(TEXT("Town.Guest.Jin")))) continue;
            const int32* Target = Report ? Report->InnAchievements.Find(Member.SlotIndex) : nullptr;
            Seat->Result = Name(Seat->Chosen) + TEXT(" · 종료");
            if (Seat->Is(TEXT("Town.Guest.Sori")) && Target && bWon)
            {
                Member.Gold = FMath::Min(MAX_int32 - 3, Member.Gold) + 3;
                Seat->Result = TEXT("소리의 노래 · ") + Name(Seat->Chosen) + TEXT(" · 3G 수령");
            }
            else if (Seat->Is(TEXT("Town.Guest.Jin")) && bMirror)
            {
                Member.Gold = FMath::Min(MAX_int32 - Seat->Paid, Member.Gold) + Seat->Paid;
                Seat->Result = FString::Printf(TEXT("진 · 복제전 식사비 %dG 반환"), Seat->Paid);
            }
            else if (Seat->Is(TEXT("Town.Guest.Jin")) || Seat->Is(TEXT("Town.Guest.Dam")))
            {
                if (bWon && Target && bPvp == Seat->Is(TEXT("Town.Guest.Jin"))) Seat->LootSlot = *Target;
            }
            else if (Seat->Is(TEXT("Town.Guest.Byeol")) && bWon && !bPvp)
            {
                const auto Difficulty = RunPveDifficulty::GetSelectedTag(Save.TargetRun, Index);
                Seat->bCoupon = Difficulty == RunPveDifficulty::GetMediumTag() || Difficulty == RunPveDifficulty::GetHighTag();
                if (Seat->bCoupon) Seat->Result = TEXT("별 · 답장이 왔어요. 약속한 세 가게의 다음 구매 2G 할인");
            }
            else if (Seat->Is(TEXT("Town.Guest.Bom")) && !bPvp && Target)
            {
                Seat->bTrialOpen = true;
                Seat->Result = TEXT("봄 · 신발점에 들른 뒤 여관에서 한 켤레 시험 구매");
            }
            else if (Seat->Is(TEXT("Town.Guest.Ran")) && Target && RunInnCombat::WornSlot(Member, Seat->ItemId).IsValid())
            {
                const auto* Item = Member.Items.FindByPredicate([&](const auto& Entry) { return Entry.ItemInstanceId == Seat->ItemId; });
                if (Item && RunItemSaleRules::GetLockReason(*Item).IsEmpty())
                {
                    Carry(Table, *Seat, Member.CharacterId, Seat->ItemId, Item->Price);
                    Seat->Result = TEXT("란 · 그대로 착용하면 다음 마을에서 정가 판매 가능");
                }
            }
            Seat->Active = {};
        }
    }

    bool Validate(const URunSaveGame& Save, FText& Error)
    {
        const auto& Table = Save.TargetRun.InnTable;
        if (Table.Seats.IsEmpty() && Table.Deliveries.IsEmpty()) return true;
        Error = FText::FromString(TEXT("여관의 약속 또는 맡긴 장비를 확인하세요."));
        if (!Save.TargetRun.IsTownRun() || Table.Seats.Num() > Save.Party.Num()
            || Table.Deliveries.Num() > Save.Party.Num() * 2) return false;
        const int32 Visit = RunTownServices::VisitNumber(Save.CompletedNodes.Num());
        for (const auto& [Id, Seat] : Table.Seats)
        {
            const auto* Member = Save.Party.FindByPredicate([&](const auto& Entry) { return Entry.bCreated && Entry.CharacterId == Id; });
            if (!Member || Seat.Visit <= 0 || Seat.Visit > Visit || Seat.ExtraStock.Num() > 2
                || Seat.Paid != (Seat.Chosen.IsValid() && !Seat.bPrepaid ? 1 : 0)
                || (Seat.Active.IsValid() && Seat.Active != Seat.Chosen)) return false;
            const auto Matches = [&](FGameplayTag Tag, bool bTrade)
            {
                return !Tag.IsValid() || Guests().ContainsByPredicate([&](const FGuest& Guest) { return Guest.Tag == Tag && Guest.bTrade == bTrade; });
            };
            if (!Matches(Seat.Trade, true) || !Matches(Seat.Story, false) || !Matches(Seat.ExtraStory, false)
                || (Seat.ExtraStory.IsValid() && (!Seat.bPrepaid || Seat.Story == Seat.ExtraStory))) return false;
            if (Seat.Chosen.IsValid())
            {
                const auto Group = Seat.Chosen.RequestDirectParent();
                const auto* Town = RunTownLayout::SelectTown(Save.TargetRun, (Seat.Visit - 1) * 2);
                const FOffer* Dish = Town ? Meals().Find(Town->TownTag) : nullptr;
                if (Group != Seat.Story && Group != Seat.ExtraStory && Group != Seat.Trade
                    && Seat.Chosen != Seat.ExtraMeal && (!Dish || Seat.Chosen != Dish->Tag)) return false;
                if (Name(Seat.Chosen).IsEmpty()) return false;
            }
            if (Seat.Is(TEXT("Town.Guest.Eunha")))
            {
                if (!Seat.OtherItemId.IsValid() || RunInnCombat::WornSlot(*Member, Seat.OtherItemId).IsValid()
                    || !Member->Items.ContainsByPredicate([&](const auto& Item) { return Item.ItemInstanceId == Seat.OtherItemId; })) return false;
            }
            for (const auto& Offer : Seat.ExtraStock)
            {
                if (Seat.ExtraShop.IsNone() || !RunWeaponSkillRules::ValidateGeneratedCopy(Offer.Item, Save.WeaponSkillRules, Error)) return false;
            }
        }
        for (const auto& Delivery : Table.Deliveries)
        {
            const auto* Seat = Table.Seats.Find(Delivery.CharacterId);
            if (!Seat || Delivery.Visit < Seat->Visit || Delivery.Visit > Seat->Visit + 1
                || !Delivery.ItemId.IsValid() || Delivery.Price <= 0) return false;
            if (Delivery.Is(TEXT("Town.Guest.Duru")))
            {
                if (Delivery.Reserved.Item.ItemInstanceId != Delivery.ItemId || Delivery.Reserved.bSold
                    || RunTownShops::Price(Delivery.Reserved.Item, Delivery.Town) != Delivery.Price
                    || !RunWeaponSkillRules::ValidateGeneratedCopy(Delivery.Reserved.Item, Save.WeaponSkillRules, Error)) return false;
                continue;
            }
            const auto* Member = Save.Party.FindByPredicate([&](const auto& Entry) { return Entry.CharacterId == Delivery.CharacterId; });
            const auto* Item = Member ? Member->Items.FindByPredicate([&](const auto& Entry) { return Entry.ItemInstanceId == Delivery.ItemId; }) : nullptr;
            if (Delivery.Is(TEXT("Town.Guest.Bom")))
            {
                if (!Item || !Item->Tags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Feet")))) return false;
            }
            else if (!Delivery.Is(TEXT("Town.Guest.Ran")) || (Item && Item->Price != Delivery.Price)) return false;
        }
        Error = FText::GetEmpty();
        return true;
    }
}
