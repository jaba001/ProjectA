#include "Game/Run/RunInnTable.h"
#include "Game/Run/RunFixedEvents.h"

#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunInnCombat.h"
#include "Game/Run/RunItemSaleRules.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunTownShops.h"
#include "Types/GameplayTagCandidateSelection.h"

namespace RunInnTable
{
    static FGameplayTag Tag(const TCHAR* Value)
    {
        return FGameplayTag::RequestGameplayTag(FName(Value), false);
    }

    const FRunEncounterOffer* FindShop(const FRunEncounterProgress& Town, FGameplayTag Choice)
    {
        FGameplayTag Shop;
        if (Choice == Tag(TEXT("Town.Guest.Danbi.Hands"))) Shop = Tag(TEXT("Encounter.Shop.Item.Hands"));
        else if (Choice == Tag(TEXT("Town.Guest.Duru.Weapon"))) Shop = FRunEncounterOffer::GetBasicItemShopTag();
        else if (Choice == Tag(TEXT("Town.Guest.Duru.Armor"))) Shop = Tag(TEXT("Encounter.Shop.Item.Body"));
        else Shop = Tag(TEXT("Encounter.Shop.Item.Feet"));
        return Town.Offers.FindByPredicate([&](const FRunEncounterOffer& Row) { return Row.GetResolvedTag().MatchesTag(Shop); });
    }

    bool FamilyShop(FGameplayTag Choice, FGameplayTag Shop)
    {
        if (Choice == Tag(TEXT("Town.Guest.Byeol.Father")))
        {
            return Shop.MatchesTag(FRunEncounterOffer::GetBasicItemShopTag()) || Shop.MatchesTag(FRunEncounterOffer::GetGeneralItemShopTag())
                || Shop.MatchesTag(Tag(TEXT("Encounter.Shop.Item.Hands")));
        }
        if (Choice != Tag(TEXT("Town.Guest.Byeol.Mother"))) return false;
        return Shop.MatchesTag(Tag(TEXT("Encounter.Shop.Item.Head"))) || Shop.MatchesTag(Tag(TEXT("Encounter.Shop.Item.Body")))
            || Shop.MatchesTag(Tag(TEXT("Encounter.Shop.Item.Feet")));
    }

    static void Targets(TArray<FRunInnOptionView>& Out, const FOffer& Offer, const FRunTargetState& State, const FRunEncounterProgress& Town,
        const FRunPartyMember& Member, const FRunInnSeat& Seat, bool bDrawing)
    {
        const int32 Start = Out.Num();
        const FGameplayTag Choice = Offer.Tag;
        const int32 Index = Town.AfterCompletedNodeCount;
        const bool bNext = State.GetPvpWins(Index) + 1 < FRunTargetState::PvpWinGoal;
        const bool bQuest = Index % 2 == 0 && Town.TownTag != Tag(TEXT("Town.Theme.Colosseum"));
        const bool bGold = RunTownShops::Find(Town.TownTag).HPPerGold == 0;
        auto Add = [&](const FString& Title = FString(), const FString& Detail = FString()) -> FRunInnSelection&
        {
            FRunInnOptionView& View = Out.AddDefaulted_GetRef();
            View.Selection.Option = Choice;
            View.Label = Title.IsEmpty() ? Offer.Name : Offer.Name + TEXT(" · ") + Title;
            if (!bDrawing) View.Detail = Detail.IsEmpty() ? Offer.Detail : Detail + TEXT(" / ") + Offer.Detail;
            return View.Selection;
        };
        auto Block = [&](const TCHAR* Reason)
        {
            if (bDrawing) return;
            Add();
            Out.Last().Blocked = Reason;
        };
        if (Choice.MatchesTag(Tag(TEXT("Town.Guest.Danbi"))))
        {
            if (FindShop(Town, Choice)) Add();
            else Block(TEXT("해당 가게가 없습니다."));
        }
        else if (Choice.MatchesTag(Tag(TEXT("Town.Guest.Roco"))))
        {
            if (Seat.bPrepaid || !bNext) return Block(TEXT("다음 일반 여관 선결제가 불가능합니다."));
            if (Choice == Tag(TEXT("Town.Guest.Roco.Story"))) Add();
            else
            {
                TSet<FGameplayTag> Visited;
                for (int32 Step = 0; Step <= Index; Step += 2)
                {
                    const auto* Place = RunTownLayout::SelectTown(State, Step);
                    const FOffer* Meal = Place ? Meals().Find(Place->TownTag) : nullptr;
                    if (!Meal || Visited.Contains(Meal->Tag)) continue;
                    Visited.Add(Meal->Tag);
                    Add(Meal->Name, Meal->Detail).Meal = Meal->Tag;
                }
            }
        }
        else if (Choice.MatchesTag(Tag(TEXT("Town.Guest.Duru"))))
        {
            const auto* Shop = FindShop(Town, Choice);
            if (!bNext || !Shop) return Block(TEXT("다음 마을이나 대상 가게가 없습니다."));
            const auto* Stock = Town.FindTownStock(Shop->EncounterId);
            if (Stock)
            {
                for (const auto& Product : Stock->Offers)
                {
                    if (Product.bSold) continue;
                    FRunInnSelection& Entry = Add(Product.Item.DisplayName.ToString(), RunTownShops::DescribePrice(Product.Item, Town.TownTag, &Member).ToString());
                    Entry.TargetId = Product.OfferId;
                    Entry.ItemId = Product.Item.ItemInstanceId;
                }
            }
            else if (bDrawing) Add();
            if (Start == Out.Num()) Block(Stock ? TEXT("미판매품이 없습니다.") : TEXT("먼저 해당 가게에 들러 진열을 확인하세요."));
        }
        else if (Choice.MatchesTag(Tag(TEXT("Town.Guest.Sori")))) Add();
        else if (Choice.MatchesTag(Tag(TEXT("Town.Guest.Bom"))))
        {
            if (bQuest && bGold && bNext
                && FindShop(Town, Choice)) Add();
            else Block(TEXT("일반 퀘스트와 다음 마을, 골드 신발점이 필요합니다."));
        }
        else if (Choice.MatchesTag(Tag(TEXT("Town.Guest.Jin"))))
        {
            if (bNext) Add();
            else Block(TEXT("최종 승리 전에는 약탈할 수 없습니다."));
        }
        else if (Choice.MatchesTag(Tag(TEXT("Town.Guest.Byeol"))))
        {
            if (!bQuest || !bGold) return Block(TEXT("골드 결제 마을의 일반 퀘스트 전에만 가능합니다."));
            for (const auto& Shop : Seat.UsedShops)
            {
                if (FamilyShop(Choice, Shop)) return Block(TEXT("이미 해당 가게에서 구매하거나 리롤했습니다."));
            }
            Add();
        }
        else if (Choice.MatchesTag(Tag(TEXT("Town.Guest.Dam"))))
        {
            if (!bQuest || State.LevelDesign.SchemaVersion == 0) return Block(TEXT("일반 퀘스트를 받기 전에만 가능합니다."));
            TArray<FRunPveDifficultyOffer> Cards;
            FText Error;
            TSet<FName> Seen;
            if (RunPveDifficulty::BuildOffers(State, Index, Cards, Error))
            {
                for (const auto& Card : Cards)
                {
                    for (const auto& Monster : Card.EnemyRoster)
                    {
                        if (Seen.Contains(Monster.MonsterId)) continue;
                        Seen.Add(Monster.MonsterId);
                        Add(Monster.DisplayName.ToString()).TargetId = Monster.MonsterId;
                    }
                }
            }
            if (Start == Out.Num()) Block(TEXT("출전 후보가 없습니다."));
        }
        else if (Choice.MatchesTag(Tag(TEXT("Town.Guest.Ran"))))
        {
            if (!bNext) return Block(TEXT("다음 마을이 필요합니다."));
            const FGameplayTag Slot = Tag(Choice == Tag(TEXT("Town.Guest.Ran.Hands")) ? TEXT("Equipment.Slot.Hands") : TEXT("Equipment.Slot.Feet"));
            const int32 ItemIndex = RunEquipmentRules::FindItemIndexAtSlot(Member, Slot);
            if (Member.Items.IsValidIndex(ItemIndex))
            {
                const auto& Item = Member.Items[ItemIndex];
                if (Item.ItemInstanceId.IsValid() && RunItemSaleRules::GetLockReason(Item).IsEmpty()
                    && !Locked(State.InnTable, Member.CharacterId, Item.ItemInstanceId))
                {
                    Add(Item.DisplayName.ToString(), FString::Printf(TEXT("판매가 %dG"), Item.Price)).ItemId = Item.ItemInstanceId;
                }
            }
            if (Start == Out.Num()) Block(TEXT("팔 수 있는 장비를 착용하세요."));
        }
        else
        {
            const bool bPair = Choice.MatchesTag(Tag(TEXT("Town.Guest.Eunha")));
            for (const auto& Slot : Member.Equipment.Slots)
            {
                if (!Member.Items.IsValidIndex(Slot.ItemIndex)) continue;
                const auto& Item = Member.Items[Slot.ItemIndex];
                FText BeforeAfter;
                if (!Item.ItemInstanceId.IsValid() || Locked(State.InnTable, Member.CharacterId, Item.ItemInstanceId)
                    || !RunInnCombat::CanTune(Member, Item, Choice, BeforeAfter)) continue;
                if (!bPair) Add(Item.DisplayName.ToString(), BeforeAfter.ToString()).ItemId = Item.ItemInstanceId;
                else
                {
                    for (int32 Other = 0; Other < Member.Items.Num(); ++Other)
                    {
                        const auto& Bag = Member.Items[Other];
                        if (!Bag.ItemInstanceId.IsValid() || Bag.IsFutureLoan() || RunEquipmentRules::IsItemEquipped(Member, Other)
                            || Locked(State.InnTable, Member.CharacterId, Bag.ItemInstanceId)
                            || !RunInnCombat::CanTune(Member, Bag, Choice, BeforeAfter)) continue;
                        FRunInnSelection& Entry = Add(Item.DisplayName.ToString() + TEXT(" + ") + Bag.DisplayName.ToString());
                        Entry.ItemId = Item.ItemInstanceId;
                        Entry.OtherItemId = Bag.ItemInstanceId;
                    }
                }
                if (bDrawing && Start != Out.Num()) break;
            }
            if (Start == Out.Num()) Block(TEXT("조건을 만족하는 본인 장비가 없습니다."));
        }
    }

    static FGameplayTag Draw(const FRunTargetState& State, const FRunEncounterProgress& Town, const FRunPartyMember& Member, const FRunInnSeat& Seat, bool bTrade, FRandomStream& Random)
    {
        TArray<FGameplayTagWeightedCandidate> Pool;
        TArray<FGameplayTag> Tags;
        for (const FGuest& Guest : Guests())
        {
            if (bTrade != Guest.bTrade || Guest.Tag == Seat.Story) continue;
            TArray<FRunInnOptionView> Eligible;
            for (const FOffer& Option : Guest.Options)
            {
                Targets(Eligible, Option, State, Town, Member, Seat, true);
                if (!Eligible.IsEmpty()) break;
            }
            if (Eligible.IsEmpty()) continue;
            auto& Candidate = Pool.AddDefaulted_GetRef();
            Candidate.Tags.AddTag(Guest.Tag);
            Candidate.BaseWeight = Guest.Weight;
            Tags.Add(Guest.Tag);
        }
        TArray<int32> Picks;
        if (!Pool.IsEmpty() && GameplayTagCandidateSelection::Select(Pool, FGameplayTagQuery::MakeQuery_MatchTag(Tag(TEXT("Town.Guest"))), 1, false, Random, Picks)
            && Picks.Num() == 1) return Tags[Picks[0]];
        return {};
    }

    void Prepare(URunSaveGame& Save)
    {
        FRunTargetState& State = Save.TargetRun;
        if (!State.IsTownRun() || !Save.EncounterProgress.IsTownVisit()
            || Save.Phase != ERunPhase::EncounterChoice) return;
        const auto& Town = Save.EncounterProgress;
        const int32 Visit = RunTownServices::VisitNumber(Town.AfterCompletedNodeCount);
        State.InnTable.Deliveries.RemoveAll([Visit](const FRunInnDelivery& Delivery) { return Delivery.Visit < Visit; });
        for (const auto& Member : Save.Party)
        {
            if (!Member.bCreated || !Member.CharacterId.IsValid()
                || (!Member.bPlayerControlled && !State.TownEncounter.bPerCharacter)) continue;
            FRunInnSeat& Seat = State.InnTable.Seats.FindOrAdd(Member.CharacterId);
            if (Seat.Visit == Visit) continue;
            const auto NextMeal = Seat.NextMeal;
            const bool bNextStory = Seat.bNextStory;
            Seat = {};
            Seat.Visit = Visit;
            if (RunTownServices::IsHotSpring(Town.TownTag))
            {
                Seat.NextMeal = NextMeal;
                Seat.bNextStory = bNextStory;
                continue;
            }
            Seat.ExtraMeal = NextMeal;
            Seat.bPrepaid = NextMeal.IsValid() || bNextStory;
            const uint32 Seed = HashCombine(GetTypeHash(Save.Identity.RunId), GetTypeHash(Visit));
            FRandomStream Random(static_cast<int32>(HashCombine(Seed, GetTypeHash(Member.CharacterId))));
            Seat.Trade = Draw(State, Town, Member, Seat, true, Random);
            Seat.Story = Draw(State, Town, Member, Seat, false, Random);
            if (bNextStory) Seat.ExtraStory = Draw(State, Town, Member, Seat, false, Random);
        }
    }

    FRunInnView Menu(const FRunTargetState& State, const FRunEncounterProgress& Town, const FRunPartyMember& Member)
    {
        FRunInnView View;
        const FRunInnSeat* Seat = State.InnTable.Seats.Find(Member.CharacterId);
        if (!Seat || Seat->Visit != RunTownServices::VisitNumber(Town.AfterCompletedNodeCount)) return View;
        const FOffer* Dish = Meals().Find(Town.TownTag);
        View.Meal = Dish ? Dish->Tag : FGameplayTag();
        View.Trade = Seat->Trade;
        View.Story = Seat->Story;
        View.bPrepaid = Seat->bPrepaid || RunFixedEvents::Ticket(State.TownEncounter, Member.CharacterId) != nullptr;
        View.bUsed = Seat->Chosen.IsValid();
        View.Status = Seat->Result;
        if (Dish && !View.bUsed)
        {
            auto AddMeal = [&](const FOffer& Meal)
            {
                auto& Row = View.Options.AddDefaulted_GetRef();
                Row.Label = Meal.Name;
                Row.Detail = Meal.Detail + TEXT(" 다음 한 전투에만 적용됩니다.");
                Row.Selection.Option = Meal.Tag;
            };
            AddMeal(*Dish);
            for (const auto& Entry : Meals())
            {
                if (Entry.Value.Tag == Seat->ExtraMeal && Seat->ExtraMeal != Dish->Tag) AddMeal(Entry.Value);
            }
            for (const auto& Guest : Guests())
            {
                if (Guest.Tag != Seat->Trade && Guest.Tag != Seat->Story
                    && Guest.Tag != Seat->ExtraStory) continue;
                for (const auto& Offer : Guest.Options) Targets(View.Options, Offer, State, Town, Member, *Seat, false);
            }
            if (!View.bPrepaid && Member.Gold < 1)
            {
                for (auto& Entry : View.Options) if (Entry.Blocked.IsEmpty()) Entry.Blocked = TEXT("식사비 1G가 필요합니다.");
            }
        }
        if (Seat->bTrialOpen)
        {
            const auto* Shop = FindShop(Town, Seat->Chosen);
            const auto* Stock = Shop ? Town.FindTownStock(Shop->EncounterId) : nullptr;
            if (!Stock) View.Status = TEXT("봄 · 신발점에 들른 뒤 여관에서 시험 구매하세요.");
            else for (const auto& Product : Stock->Offers)
            {
                if (Product.bSold) continue;
                auto& Row = View.Options.AddDefaulted_GetRef();
                Row.Selection.Action = ERunInnAction::TryShoes;
                Row.Selection.Option = Seat->Chosen;
                Row.Selection.ItemId = Product.Item.ItemInstanceId;
                Row.Selection.TargetId = Product.OfferId;
                Row.Label = TEXT("시험 구매 · ") + Product.Item.DisplayName.ToString();
                Row.Detail = RunTownShops::DescribePrice(Product.Item, Town.TownTag, &Member).ToString() + TEXT(" · 다음 PvP 착용 후 다음 마을에서 반납 시 환불, 기한이 지나면 구매 확정");
                if (Member.Gold < RunTownShops::Price(Product.Item, Town.TownTag)) Row.Blocked = TEXT("골드가 부족합니다.");
            }
        }
        for (const auto& Delivery : State.InnTable.Deliveries)
        {
            if (Delivery.CharacterId != Member.CharacterId || Delivery.Visit != Seat->Visit) continue;
            auto& Row = View.Options.AddDefaulted_GetRef();
            Row.Selection.Option = Delivery.Source;
            Row.Selection.ItemId = Delivery.ItemId;
            Row.Detail = TEXT("이번 마을을 떠나기 전 한 번만 가능합니다.");
            if (Delivery.Is(TEXT("Town.Guest.Duru")))
            {
                const auto Cost = RunTownShops::GetCost(Delivery.Town, Delivery.Price);
                Row.Label = TEXT("예약 구매 · ") + Delivery.Reserved.Item.DisplayName.ToString() + TEXT(" · ") + RunTownShops::CostText(Cost).ToString();
                Row.Selection.Action = ERunInnAction::Buy;
                if (!RunTownShops::CanPay(Member, Cost)) Row.Blocked = TEXT("결제에 필요한 골드나 HP가 부족합니다.");
            }
            else
            {
                const bool bSell = Delivery.Is(TEXT("Town.Guest.Ran"));
                Row.Selection.Action = bSell ? ERunInnAction::Sell : ERunInnAction::ReturnShoes;
                const auto* Item = Member.Items.FindByPredicate([&](const FRunItemDefinition& Entry) { return Entry.ItemInstanceId == Delivery.ItemId; });
                if (!Item)
                {
                    View.Options.Pop();
                    continue;
                }
                Row.Label = FString::Printf(TEXT("%s · %s · %dG"), bSell ? TEXT("정가 판매") : TEXT("반납"), *Item->DisplayName.ToString(), Delivery.Price);
                if (RunInnCombat::WornSlot(Member, Delivery.ItemId).IsValid()) Row.Blocked = TEXT("장비를 벗은 뒤 정산하세요.");
            }
        }
        return View;
    }
}
