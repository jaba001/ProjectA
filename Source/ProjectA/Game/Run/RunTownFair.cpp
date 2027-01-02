#include "Game/Run/RunTownFair.h"

#include "Combat/Round/CombatReport.h"
#include "Game/Run/RunBagItemRules.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunWorkshop.h"
#include "Types/GameplayTagCandidateSelection.h"

namespace RunTownFair
{
    using RunTownEncounters::Find;
    using namespace RunTownEncounters;

    FGameplayTag Tag(const TCHAR* Leaf)
    {
        return FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("Town.Effect.Fair.")) + Leaf)));
    }

    static const FRunTownEncounterRecord* Last(const FRunTownEncounterState& State, FName Event, FGuid Owner, int32 Visit)
    {
        const int32 Index = State.Records.FindLastByPredicate([&](const auto& Row)
        {
            return Row.Request.Visit == Visit && Row.Request.EncounterId == Event
                && Row.Request.CharacterId == Owner;
        });
        return Index != INDEX_NONE ? &State.Records[Index] : nullptr;
    }

    bool Finished(const FRunTownEncounterState& State, FName Event, FGuid Actor, int32 Visit)
    {
        const auto* History = Last(State, Event, Actor, Visit);
        return History && !History->bFairContinue;
    }

    static bool Active(FGameplayTag Key, int32 Stage)
    {
        if (Key.MatchesTag(Tag(TEXT("Maypole")))) return (Key == Tag(TEXT("Maypole.Start"))) == (Stage == 0);
        if (Key.MatchesTag(Tag(TEXT("Proof")))) return (Key == Tag(TEXT("Proof.Spear")) || Key == Tag(TEXT("Proof.Sword"))) == (Stage == 0);
        if (Key.MatchesTag(Tag(TEXT("Hat")))) return (Key == Tag(TEXT("Hat.Slot")) || Key == Tag(TEXT("Hat.Rank"))) == (Stage == 0);
        if (Key == Tag(TEXT("Press.Make"))) return Stage > 0;
        if (Key == Tag(TEXT("Bid.Wait")) || Key == Tag(TEXT("Press.Feed"))
            || Key == Tag(TEXT("Steps.Next"))) return Stage < 3;
        return true;
    }

    static bool WeaponShop(FGameplayTag ShopTag)
    {
        return ShopTag.MatchesTag(FRunEncounterOffer::GetBasicItemShopTag());
    }

    static bool ArmorShop(FGameplayTag ShopTag)
    {
        return ShopTag.MatchesTag(FRunEncounterOffer::GetArmorItemShopTag()) || FRunEncounterOffer::IsArmorSlotItemShopTag(ShopTag);
    }

    bool SpendGuildReroll(FRunPartyMember& Member, FGameplayTag ShopTag)
    {
        const bool bWeapon = WeaponShop(ShopTag);
        if (!bWeapon && !ArmorShop(ShopTag)) return false;
        auto& Effects = Member.TownGrowth.Effects;
        const auto Coupon = Tag(bWeapon ? TEXT("Guild.Weapon") : TEXT("Guild.Armor"));
        if (!Effects.HasTagExact(Coupon)) return false;
        Effects.RemoveTag(Coupon);
        Effects.AddTag(Tag(bWeapon ? TEXT("Guild.Weapon.Used") : TEXT("Guild.Armor.Used")));
        return true;
    }

    bool Shop(const FRunPartyMember& Member, FGameplayTag ShopTag, bool bReroll, int32& Price)
    {
        const auto& Effects = Member.TownGrowth.Effects;
        const bool bWeapon = WeaponShop(ShopTag);
        if (!bWeapon && !ArmorShop(ShopTag)) return true;
        if (Effects.HasTagExact(Tag(bWeapon ? TEXT("Alibi.Weapon") : TEXT("Alibi.Armor")))) return false;
        if (!bReroll) return true;
        if (Effects.HasTag(Tag(bWeapon ? TEXT("Guild.Armor") : TEXT("Guild.Weapon")))) return false;
        if (Effects.HasTagExact(Tag(bWeapon ? TEXT("Guild.Weapon") : TEXT("Guild.Armor")))) Price = 0;
        return true;
    }

    static bool Available(const FRunInnSeat* Seat, FGameplayTag Key)
    {
        if (!Seat) return true;
        if (Key.MatchesTag(Tag(TEXT("Guild")))) return Seat->RerolledShops.IsEmpty();
        if (!Key.MatchesTag(Tag(TEXT("Alibi")))) return true;
        for (const auto& Used : Seat->UsedShops)
        {
            if (Key == Tag(TEXT("Alibi.Weapon")) ? WeaponShop(Used) : ArmorShop(Used)) return false;
        }
        return true;
    }

    static FName ActionId(FName Name, FGuid Item)
    {
        return Item.IsValid() ? FName(*(Name.ToString() + TEXT("_") + Item.ToString())) : Name;
    }

    static bool UsesBag(FGameplayTag Key)
    {
        return Key.MatchesTag(Tag(TEXT("Scales"))) || Key == Tag(TEXT("Hat.Rank"))
            || Key == Tag(TEXT("Hat.Slot")) || Key == Tag(TEXT("Press.Feed"));
    }

    static int32 Cost(const FOption& Choice, int32 Step)
    {
        if (Choice.Effect == Tag(TEXT("Bid.Buy"))) return 4 - Step;
        if (Choice.Effect == Tag(TEXT("Press.Feed"))) return Step;
        return -Choice.Gold;
    }

    static const FRunItemDefinition* Prize(const FRunItemShopState& Catalog, const FRunWeaponSkillRulesState& Rules, FGameplayTag Key,
        int32 Grade, const FRunItemDefinition* Base, FRandomStream& Stream)
    {
        TArray<FGameplayTagWeightedCandidate> Candidates;
        TArray<const FRunItemDefinition*> Items;
        const auto Weapon = RunItemShopCatalog::GetWeaponTag();
        const bool Arms = Key == Tag(TEXT("Key.Weapon")) || Key == Tag(TEXT("Train.Arms"))
            || Key == Tag(TEXT("Scales.Arms"));
        const bool Armor = Key == Tag(TEXT("Train.Armor")) || Key == Tag(TEXT("Scales.Armor"));
        const auto* Profile = Base ? URunEquipmentCatalog::Get().ResolveProfile(*Base) : nullptr;
        for (const auto& Item : Catalog.Catalog)
        {
            if (RunWorkshop::Rank(Item) != Grade || !Item.Tags.HasTag(RunItemCatalog::GetCommonTag())
                || Item.Tags.HasTag(RunItemCatalog::GetDrawSuspendedTag()) || !RunWeaponSkillRules::CanGenerate(Item, Rules)
                || (Base && Base->ItemId == Item.ItemId)) continue;
            if ((Arms && !Item.Tags.HasTag(Weapon)) || (Armor && Item.Tags.HasTag(Weapon))) continue;
            if (Key == Tag(TEXT("Coral.Grow")) && !Item.Tags.HasTag(RunItemCatalog::GetHeadTag())) continue;
            if (Key == Tag(TEXT("Coral.Cut")) || Key == Tag(TEXT("Hat.Slot")))
            {
                const auto* Other = URunEquipmentCatalog::Get().ResolveProfile(Item);
                if (!Other) continue;
                if (Profile ? !Profile->AllowedSlots.HasAnyExact(Other->AllowedSlots)
                    : !Other->AllowedSlots.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Accessory")))) continue;
            }
            Candidates.AddDefaulted_GetRef().Tags = Item.Tags;
            Items.Add(&Item);
        }
        TArray<int32> Pick;
        if (Items.IsEmpty() || !GameplayTagCandidateSelection::Select(Candidates, {}, 1, false, Stream, Pick)) return nullptr;
        return Items[Pick[0]];
    }

    struct FEntry
    {
        FRunRitualOption Row;
        const FOption* Pick = nullptr;
        FGuid Bag;
    };

    static FRandomStream Seed(FGuid Owner, FName Id, int32 Visit)
    {
        return FRandomStream(HashCombine(GetTypeHash(Owner), HashCombine(FCrc::StrCrc32(*Id.ToString()), Visit)));
    }

    static TArray<FEntry> Menu(const URunStateSubsystem& Run, const FRunTownEncounterState& State, const FEncounter& Event, const FRunPartyMember& Member, int32 Visit)
    {
        TArray<FEntry> Out;
        const auto* History = Last(State, Event.Id, Member.CharacterId, Visit);
        const int32 Step = History ? History->Request.ExpectedUses + 1 : 0;
        const auto* Seat = Run.GetTargetRunState().InnTable.Seats.Find(Member.CharacterId);
        if (History && !History->bFairContinue) return Out;
        for (const FOption& Choice : Event.Options)
        {
            const auto Key = Choice.Effect;
            if (!Active(Key, Step) || !Available(Seat, Key)) continue;
            const int32 Price = Cost(Choice, Step);
            const auto Add = [&](const FRunItemDefinition* Base)
            {
                auto& Item = Out.AddDefaulted_GetRef();
                Item.Pick = &Choice;
                Item.Bag = Base ? Base->ItemInstanceId : FGuid();
                Item.Row.Id = ActionId(Choice.Id, Item.Bag);
                Item.Row.Name = Choice.Name;
                Item.Row.Detail = Base ? FText::Join(FText::FromString(TEXT(" · ")), Base->DisplayName, Choice.Description) : Choice.Description;
                if (Price > 0) Item.Row.Result = FText::Format(FText::FromString(TEXT("{0}G 지불")), Price);
                if (Choice.Effect.MatchesTag(Tag(TEXT("Bid"))))
                {
                    auto Stream = Seed(Member.CharacterId, Event.Id, Visit);
                    const auto* Lot = Prize(Run.GetItemShopState(), Run.GetWeaponSkillRules(), Key, 2, nullptr, Stream);
                    if (Lot) Item.Row.Detail = FText::Join(FText::FromString(TEXT(" · ")), Lot->DisplayName, Choice.Description);
                }
                if (Key == Tag(TEXT("Steps.Claim")) || Key == Tag(TEXT("Press.Make")))
                {
                    static const TCHAR* Ranks[] = {TEXT("초록"), TEXT("파랑"), TEXT("보라"), TEXT("주황")};
                    Item.Row.Result = FText::FromString(Ranks[FMath::Clamp(Step + (Key == Tag(TEXT("Steps.Claim")) ? 0 : -1), 0, 3)]);
                }
                if (Key == Tag(TEXT("Hat.Take")) && History) Item.Row.Result = History->Item;
            };
            if (!UsesBag(Key))
            {
                Add(nullptr);
                continue;
            }
            for (int32 Index = 0; Index < Member.Items.Num(); ++Index)
            {
                const auto& Item = Member.Items[Index];
                if (!RunWorkshop::CanOffer(Member, Index, false) || Item.bSaleLocked) continue;
                if (Key.MatchesTag(Tag(TEXT("Scales"))) && RunWorkshop::Rank(Item) < 1) continue;
                Add(&Item);
            }
        }
        return Out;
    }

    void Fill(const URunStateSubsystem& Run, FRunTownEncounterView& View, const FRunTownEncounterState& State, const FRunPartyMember& Member, int32 Visit)
    {
        const auto* Event = Find(View.EncounterId);
        if (!Event) return;
        for (const FEntry& Entry : Menu(Run, State, *Event, Member, Visit)) View.Rituals.Add(Entry.Row);
    }

    static bool Continue(FGameplayTag Key)
    {
        return Key == Tag(TEXT("Press.Feed")) || Key == Tag(TEXT("Hat.Slot"))
            || Key == Tag(TEXT("Hat.Rank")) || Key == Tag(TEXT("Steps.Next"))
            || Key == Tag(TEXT("Proof.Spear")) || Key == Tag(TEXT("Maypole.Start"));
    }

    bool Valid(const FOption& Pick, const FRunTownEncounterRecord& Record)
    {
        if (!Active(Pick.Effect, Record.Request.ExpectedUses) || Record.Request.Wager
            || Pick.Effect == FGameplayTag() || UsesBag(Pick.Effect) != Record.FairItem.IsValid()
            || Record.Request.OptionId != ActionId(Pick.Id, Record.FairItem)) return false;
        if (Pick.Effect != Tag(TEXT("Bid.Wait")) && Continue(Pick.Effect) != Record.bFairContinue) return false;
        if (Pick.Effect.MatchesTag(Tag(TEXT("Scale"))) && Pick.Effect != Tag(TEXT("Scale.Help"))) return Record.Gold == 4 || Record.Gold == 0;
        return Record.Gold == -Cost(Pick, Record.Request.ExpectedUses);
    }

    static bool Grant(URunSaveGame& Save, FRunPartyMember& Member, const FRunItemDefinition& Base, FRandomStream& Stream, FText& Error)
    {
        FRunItemDefinition Item;
        if (!RunWeaponSkillRules::Generate(Base, Save.WeaponSkillRules, Stream, Item, Error) || Member.Equipment.Revision == MAX_int32) return false;
        Member.Items.Add(MoveTemp(Item));
        ++Member.Equipment.Revision;
        return true;
    }

    static bool WearsCrown(FGameplayTag Key)
    {
        return Key.MatchesTag(Tag(TEXT("Crown"))) || Key == Tag(TEXT("Ad.Wear"));
    }

    static FGameplayTag Head()
    {
        return FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Head"));
    }

    static bool ChangeHead(FRunPartyMember& Member, int32 Index, bool bWear, FText& Error)
    {
        FRunEquipmentCommand Order;
        Order.CharacterId = Member.CharacterId;
        Order.ExpectedRevision = Member.Equipment.Revision;
        Order.ItemIndex = Index;
        if (bWear) Order.TargetSlot = Head();
        return RunEquipmentRules::Apply(Member, Order, Error);
    }

    bool Apply(const URunStateSubsystem& Run, URunSaveGame& Save, FRunPartyMember& Member, const FEncounter& Event, const FRunTownEncounterCommand& Order, FText& Error)
    {
        Error = FText::FromString(TEXT("장비와 비용 또는 이번 방문의 거래 기록을 확인해 주세요."));
        auto& State = Save.TargetRun.TownEncounter;
        const auto Options = Menu(Run, State, Event, Member, Order.Visit);
        const auto* Selected = Options.FindByPredicate([&](const auto& Entry) { return Entry.Row.Id == Order.OptionId; });
        if (!Selected || Order.Wager || Order.WorkshopId.IsValid()
            || !Order.Materials.IsEmpty() || Order.ExpectedUses < 0) return false;
        const auto& Pick = *Selected->Pick;
        const auto Key = Pick.Effect;
        const int32 Step = Order.ExpectedUses;
        FRandomStream Stream = Seed(Member.CharacterId, Event.Id, Order.Visit);
        const auto* History = Last(State, Event.Id, Member.CharacterId, Order.Visit);
        FRunTownEncounterRecord Receipt;
        Receipt.OptionId = Pick.Id;
        Receipt.Request = Order;
        Receipt.Item = Pick.Description;
        Receipt.FairItem = Selected->Bag;
        Receipt.Gold = -Cost(Pick, Step);
        Receipt.bFairContinue = Continue(Key);
        if (Key == Tag(TEXT("Bid.Wait")))
        {
            for (int32 I = 0; I < Step; ++I) Stream.FRand();
            Receipt.bFairContinue = Stream.FRand() >= 0.30f;
            Receipt.Item = FText::FromString(Receipt.bFairContinue ? TEXT("가격이 1G 내렸습니다.") : TEXT("옆 손님이 먼저 낙찰받았습니다."));
        }
        if (Key == Tag(TEXT("Scale.First")) || Key == Tag(TEXT("Scale.Second")))
        {
            const bool bFirst = Stream.RandRange(0, 1) == 0;
            Receipt.Gold = bFirst == (Key == Tag(TEXT("Scale.First"))) ? 4 : 0;
            Receipt.Item = FText::Format(FText::FromString(TEXT("진품은 {0}번째 금관 · {1}G")), bFirst ? 1 : 2, Receipt.Gold);
        }
        if (Member.Gold < -Receipt.Gold || int64(Member.Gold) + Receipt.Gold > MAX_int32) return false;
        Member.Gold += Receipt.Gold;
        const bool bSwap = Key == Tag(TEXT("Hat.Take"));
        const bool bPeek = Key == Tag(TEXT("Hat.Slot")) || Key == Tag(TEXT("Hat.Rank"));
        const FGuid Source = bSwap && History ? History->FairItem : Receipt.FairItem;
        const int32 Index = Member.Items.IndexOfByPredicate([&](const auto& Item) { return Item.ItemInstanceId == Source; });
        if (Source.IsValid() && (Index == INDEX_NONE || !RunWorkshop::CanOffer(Member, Index, false))) return false;
        const auto* Base = Source.IsValid() ? &Member.Items[Index] : nullptr;
        int32 Grade = INDEX_NONE;
        if (Key == Tag(TEXT("Bid.Buy")) || Key.MatchesTag(Tag(TEXT("Train")))
            || Key == Tag(TEXT("Rescue.Capsule")) || Key == Tag(TEXT("Key.Blue"))
            || Key == Tag(TEXT("Proof.True"))) Grade = 2;
        if (Key == Tag(TEXT("Key.Weapon"))) Grade = Stream.RandRange(1, 3);
        if (Key == Tag(TEXT("Steps.Claim"))) Grade = Step + 1;
        if (Key == Tag(TEXT("Press.Make"))) Grade = Step;
        if (Key == Tag(TEXT("Cart.Safe"))) Grade = 3;
        if (Key == Tag(TEXT("Cart.Light")) || Key == Tag(TEXT("Coral.Cut"))) Grade = 1;
        if (Key.MatchesTag(Tag(TEXT("Scales")))) Grade = 0;
        if (bPeek && Base) Grade = RunWorkshop::Rank(*Base);
        if (bSwap && (!Base || !History || History->WorkshopInputs.Num() != 1)) return false;
        const FRunItemDefinition* Reward = bSwap ? Save.ItemShopState.Catalog.FindByPredicate([&](const auto& Item) { return Item.ItemId == History->WorkshopInputs[0]; }) : nullptr;
        if (Grade != INDEX_NONE) Reward = Prize(Save.ItemShopState, Save.WeaponSkillRules, Key, Grade, Base, Stream);
        if (!Reward && (bSwap || Grade != INDEX_NONE)) return false;
        if (!bPeek && Base)
        {
            FRunBagItemCommand Drop;
            Drop.CharacterId = Member.CharacterId;
            Drop.ExpectedRevision = Member.Equipment.Revision;
            Drop.ItemInstanceId = Source;
            TArray<FRunBagItemNotice> Notices;
            const TArray<FGuid> Owners = {Member.CharacterId};
            if (!RunBagItemRules::Apply(Save, Drop, Owners, Notices, Error)) return false;
        }
        if (Reward)
        {
            Receipt.Item = Reward->DisplayName;
            if (bPeek) Receipt.WorkshopInputs.Add(Reward->ItemId);
            else
            {
                if (!Grant(Save, Member, *Reward, Stream, Error)) return false;
                if (Key.MatchesTag(Tag(TEXT("Scales"))) && !Grant(Save, Member, *Reward, Stream, Error)) return false;
            }
        }
        if (WearsCrown(Key))
        {
            const int32 Helmet = RunEquipmentRules::FindItemIndexAtSlot(Member, Head());
            if (Member.Items.IsValidIndex(Helmet))
            {
                Receipt.ReturnHelmet = Member.Items[Helmet].ItemInstanceId;
                if (!ChangeHead(Member, Helmet, false, Error)) return false;
            }
        }
        if (!Receipt.bFairContinue && !Reward)
        {
            const bool bCombat = Key.MatchesTag(Tag(TEXT("Guard"))) || Key.MatchesTag(Tag(TEXT("Flood")))
                || Key == Tag(TEXT("Flag.Carry")) || Key.MatchesTag(Tag(TEXT("Spark")))
                || Key.MatchesTag(Tag(TEXT("Crown"))) || Key.MatchesTag(Tag(TEXT("Paper")))
                || Key.MatchesTag(Tag(TEXT("Crowd"))) || Key.MatchesTag(Tag(TEXT("Sand")))
                || Key.MatchesTag(Tag(TEXT("Bell"))) || Key.MatchesTag(Tag(TEXT("Glass")))
                || Key.MatchesTag(Tag(TEXT("Books"))) || Key.MatchesTag(Tag(TEXT("Orb")))
                || Key.MatchesTag(Tag(TEXT("Eclipse"))) || Key.MatchesTag(Tag(TEXT("Current")))
                || Key == Tag(TEXT("Coral.Grow")) || Key.MatchesTag(Tag(TEXT("Fuse")))
                || Key.MatchesTag(Tag(TEXT("Fuel"))) || Key == Tag(TEXT("Ad.Wear"));
            if (bCombat || Key.MatchesTag(Tag(TEXT("Guild"))) || Key.MatchesTag(Tag(TEXT("Alibi")))) Member.TownGrowth.Effects.AddTag(Key);
        }
        if (!Valid(Pick, Receipt)) return false;
        State.Records.Add(Receipt);
        RunChoiceLog::Add(Save, ERunChoiceKind::Service, Event.Id, Member.CharacterId, Pick.Id);
        Error = FText::GetEmpty();
        return true;
    }

    static void Clear(const FRunTownEncounterState& State, FRunPartyMember& Member, bool bVisit)
    {
        auto& Effects = Member.TownGrowth.Effects;
        const auto Root = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Fair"));
        const auto Pending = Effects;
        for (const auto& Key : Pending)
        {
            if (!Key.MatchesTag(Root)) continue;
            if (!bVisit && (Key.MatchesTag(Tag(TEXT("Guild"))) || Key.MatchesTag(Tag(TEXT("Alibi"))))) continue;
            Effects.RemoveTag(Key);
            if (WearsCrown(Key) && RunEquipmentRules::FindItemIndexAtSlot(Member, Head()) == INDEX_NONE)
            {
                const int32 Previous = State.Records.FindLastByPredicate([&](const auto& Record)
                {
                    return Record.Request.CharacterId == Member.CharacterId && Record.ReturnHelmet.IsValid();
                });
                if (Previous != INDEX_NONE)
                {
                    const FGuid Id = State.Records[Previous].ReturnHelmet;
                    const int32 Index = Member.Items.IndexOfByPredicate([&](const auto& Item) { return Item.ItemInstanceId == Id; });
                    FText Error;
                    if (Index != INDEX_NONE) ChangeHead(Member, Index, true, Error);
                }
            }
        }
    }

    void Arrive(URunSaveGame& Save)
    {
        const int32 Visit = RunTownServices::VisitNumber(Save.EncounterProgress.AfterCompletedNodeCount);
        const auto& State = Save.TargetRun.TownEncounter;
        for (auto& Member : Save.Party)
        {
            if (!Member.bCreated) continue;
            const bool bHere = State.Records.ContainsByPredicate([&](const auto& Record)
            {
                const auto* Event = Find(Record.Request.EncounterId);
                return Event && Event->Mode == EMode::Fair
                    && Record.Request.CharacterId == Member.CharacterId && Record.Request.Visit == Visit;
            });
            if (!bHere) Clear(State, Member, true);
        }
    }

    bool Settle(URunSaveGame& Save, const FCombatReport* Report, bool bWin, FText& Error)
    {
        if (!Save.TargetRun.IsTownRun() || RunCompanions::IsTrial(Save.TargetRun, Save.CompletedNodes.Num())) return true;
        const bool bSurvived = !Save.Party.ContainsByPredicate([](const auto& Entry) { return Entry.bCreated && Entry.CurrentHP == 0.f; });
        for (auto& Member : Save.Party)
        {
            if (!Member.bCreated) continue;
            const auto& Effects = Member.TownGrowth.Effects;
            if (!Effects.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Fair")))) continue;
            if (bWin && Report && Report->Duration <= 15.f
                && Effects.HasTagExact(Tag(TEXT("Crowd.Fast")))) Member.Gold += 4;
            if (bWin && bSurvived && Effects.HasTagExact(Tag(TEXT("Crowd.Alive")))) Member.Gold += 3;
            if (Member.CurrentHP > 0.f && Effects.HasTagExact(Tag(TEXT("Ad.Wear")))) Member.Gold += 3;
            if (bWin && Report && Effects.HasTagExact(Tag(TEXT("Coral.Grow"))))
            {
                const auto* Unit = Report->Units.FindByPredicate([&](const auto& Entry) { return Entry.PartySlot == Member.SlotIndex; });
                if (Unit && Unit->PhysicalLoss + Unit->MagicalLoss == 0.f)
                {
                    auto Stream = Seed(Member.CharacterId, TEXT("Coral"), Save.CompletedNodes.Num());
                    const auto* Item = Prize(Save.ItemShopState, Save.WeaponSkillRules, Tag(TEXT("Coral.Grow")), 3, nullptr, Stream);
                    if (!Item || !Grant(Save, Member, *Item, Stream, Error)) return false;
                }
            }
            Clear(Save.TargetRun.TownEncounter, Member, false);
        }
        return true;
    }
}
