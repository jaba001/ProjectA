#include "Game/Run/RunTownEarlyEvents.h"

#include "Combat/Round/CombatReport.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunCompanions.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunInnTable.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunPersonalRules.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunWorkshop.h"

namespace RunTownEarlyEvents
{
    using RunTownEncounters::FEncounter;
    using RunTownEncounters::FOption;

    static FGameplayTag Tag(const TCHAR* Suffix)
    {
        return FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("Town.Early.")) + Suffix)));
    }

    static bool Is(FGameplayTag Key, const TCHAR* Suffix)
    {
        return Key.MatchesTag(Tag(Suffix));
    }

    static FGameplayTag KeyOf(const FRunTownEncounterRecord& Record)
    {
        const auto* Event = RunTownEncounters::Find(Record.Request.EncounterId);
        const auto* Option = Event ? Event->FindOption(Record.OptionId) : nullptr;
        return Option ? Option->Early : FGameplayTag();
    }

    bool Handles(const FEncounter& Event)
    {
        return !Event.Options.IsEmpty() && Event.Options[0].Early.IsValid();
    }

    bool Waiting(const FOption& Choice)
    {
        return Is(Choice.Early, TEXT("Auction.Wait")) || Is(Choice.Early, TEXT("Auction.Reveal"));
    }

    bool Visible(const FOption& Choice, int32 Uses)
    {
        const auto Key = Choice.Early;
        if (!Key.IsValid() || !Is(Key, TEXT("Auction"))) return true;
        if (Uses == 0) return Is(Key, TEXT("Auction.Early")) || Is(Key, TEXT("Auction.Wait"));
        if (Uses == 1) return Is(Key, TEXT("Auction.Middle")) || Is(Key, TEXT("Auction.Reveal"));
        return Uses == 2 && Is(Key, TEXT("Auction.Late"));
    }

    bool Finished(const FRunTownEncounterState& State, const FEncounter& Event, FGuid Owner, int32 Visit)
    {
        if (Event.Uses <= 1 || !Handles(Event)) return false;
        return State.Records.ContainsByPredicate([&](const auto& Receipt)
        {
            const auto& Order = Receipt.Request;
            if (Order.EncounterId != Event.Id || Order.CharacterId != Owner || Order.Visit != Visit) return false;
            const auto* Option = Event.FindOption(Order.OptionId);
            return Option && !Waiting(*Option);
        });
    }

    bool NeedsItem(const FOption* Choice)
    {
        if (!Choice || !Choice->Early.IsValid()) return false;
        return Is(Choice->Early, TEXT("Roots")) || Is(Choice->Early, TEXT("Parcel.High"));
    }

    bool Eligible(const FRunPartyMember& Member, int32 Index)
    {
        if (!Member.Items.IsValidIndex(Index) || RunEquipmentRules::IsItemEquipped(Member, Index)) return false;
        const auto& Item = Member.Items[Index];
        return Item.ItemInstanceId.IsValid() && Item.Tags.HasTag(RunItemCatalog::GetEquipmentTag())
            && !Item.bSaleLocked && !Item.IsFutureLoan() && !Item.IsSealed()
            && !RunEquipmentRules::IsStartingOutfit(Item) && !Item.Tags.HasTag(RunItemCatalog::GetTrophyTag());
    }

    static FGameplayTag Slot(const FRunItemDefinition& Item)
    {
        static const FGameplayTag Slots[] =
        {
            RunItemShopCatalog::GetWeaponTag(), RunItemCatalog::GetHeadTag(), RunItemCatalog::GetFeetTag(),
            FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Body")), FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Hands")),
            FGameplayTag::RequestGameplayTag(TEXT("Item.Accessory"))
        };
        for (const auto& Type : Slots) if (Item.Tags.HasTag(Type)) return Type;
        return {};
    }

    static FGameplayTag Wanted(FGameplayTag Key)
    {
        if (Is(Key, TEXT("Market.Left")) || Is(Key, TEXT("Knock.Weapon")) || Is(Key, TEXT("Hold.Weapon"))) return RunItemShopCatalog::GetWeaponTag();
        if (Is(Key, TEXT("Market.Right"))) return FGameplayTag::RequestGameplayTag(TEXT("Item.Armor"));
        if (Is(Key, TEXT("Knock.Head"))) return RunItemCatalog::GetHeadTag();
        if (Is(Key, TEXT("Knock.Feet"))) return RunItemCatalog::GetFeetTag();
        if (Is(Key, TEXT("Knock.Body")) || Is(Key, TEXT("Hold.Body"))) return FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Body"));
        if (Is(Key, TEXT("Knock.Hands"))) return FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Hands"));
        if (Is(Key, TEXT("Knock.Pendant"))) return FGameplayTag::RequestGameplayTag(TEXT("Item.Accessory"));
        return RunItemCatalog::GetEquipmentTag();
    }

    static const FRunItemDefinition* Base(const FRunItemShopState& Shop, FName Id)
    {
        return Shop.Catalog.FindByPredicate([&](const auto& Item) { return Item.ItemId == Id; });
    }

    static TArray<FName> Goods(const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const FOption& Option, FGuid Character, int32 Visit, FName Material)
    {
        const bool bRoots = Is(Option.Early, TEXT("Roots.Young"));
        if (Option.Rarities.IsEmpty() && !bRoots) return {};
        const auto* Original = bRoots ? Base(Shop, Material) : nullptr;
        const auto Type = Original ? Slot(*Original) : Wanted(Option.Early);
        if (!Type.IsValid() || (bRoots && !Original)) return {};
        TArray<FName> Pool;
        for (const auto& Item : Shop.Catalog)
        {
            if (Item.ItemId.IsNone() || Item.ItemId == Material || !Item.Tags.HasTag(Type)
                || !Item.Tags.HasTag(RunItemCatalog::GetCommonTag()) || Item.Tags.HasTag(RunItemCatalog::GetDrawSuspendedTag())
                || (!bRoots && !Option.Rarities.Contains(Item.CatalogRarityTag)) || !RunWeaponSkillRules::CanGenerate(Item, Rules)) continue;
            Pool.Add(Item.ItemId);
        }
        if (Pool.IsEmpty()) return {};
        // Each auction stage points at the same sealed item. Only the amount of information changes.
        // 경매 대기 단계가 바뀌어도 같은 물건의 정보만 더 드러냅니다.
        const auto Key = Is(Option.Early, TEXT("Auction")) ? Tag(TEXT("Auction")) : Option.Early;
        const uint32 Seed = HashCombine(GetTypeHash(Character), HashCombine(GetTypeHash(Visit), FCrc::StrCrc32(*Key.ToString())));
        FRandomStream Random(static_cast<int32>(Seed));
        TArray<FName> Result;
        const int32 Amount = Is(Key, TEXT("Knock.Ore")) ? 3 : 1;
        for (int32 Count = 0; Count < Amount; ++Count) Result.Add(Pool[Random.RandRange(0, Pool.Num() - 1)]);
        return Result;
    }

    void Fill(const URunStateSubsystem& Run, const FEncounter& Event, const FRunPartyMember& Member, int32 Visit, FRunTownEncounterView& View)
    {
        if (!Handles(Event)) return;
        for (const auto& Option : Event.Options)
        {
            FText& Preview = View.EarlyOffers.AddDefaulted_GetRef();
            if (Option.Rarities.IsEmpty() || !Visible(Option, View.Uses)) continue;
            const auto GoodsIds = Goods(Run.GetItemShopState(), Run.GetWeaponSkillRules(), Option, Member.CharacterId, Visit, NAME_None);
            const auto* Item = GoodsIds.IsEmpty() ? nullptr : Base(Run.GetItemShopState(), GoodsIds[0]);
            if (!Item) continue;
            if (Is(Option.Early, TEXT("Auction.Early")) || Is(Option.Early, TEXT("Auction.Middle")) || Is(Option.Early, TEXT("Vault.Break")))
            {
                const auto Type = Slot(*Item);
                FString Part = TEXT("액세서리");
                if (Type == RunItemShopCatalog::GetWeaponTag()) Part = TEXT("무기");
                else if (Type == RunItemCatalog::GetHeadTag()) Part = TEXT("투구");
                else if (Type == RunItemCatalog::GetFeetTag()) Part = TEXT("신발");
                else if (Type == FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Body"))) Part = TEXT("갑옷");
                else if (Type == FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Hands"))) Part = TEXT("장갑");
                static const TCHAR* Grades[] = {TEXT("흰색"), TEXT("초록색"), TEXT("파란색"), TEXT("보라색"), TEXT("주황색")};
                if (Is(Option.Early, TEXT("Auction.Middle"))) Part = FString(Grades[FMath::Clamp(RunWorkshop::Rank(*Item), 0, 4)]) + TEXT(" ") + Part;
                Preview = FText::FromString(Part);
            }
            else if (GoodsIds.Num() == 1) Preview = Item->DisplayName;
        }
    }

    static bool Deferred(FGameplayTag Key)
    {
        return Is(Key, TEXT("Hold.Weapon")) || Is(Key, TEXT("Hold.Body"))
            || Is(Key, TEXT("Torch.Crack")) || Is(Key, TEXT("Egg.Keep"));
    }

    static bool Grant(URunSaveGame& Save, FRunPartyMember& Member, FRunTownEncounterRecord& Record, FText& Error)
    {
        FRandomStream Seed(static_cast<int32>(GetTypeHash(Record.Request.RequestId)));
        TArray<FText> Names;
        for (const auto Id : Record.EarlyGoods)
        {
            const auto* Item = Base(Save.ItemShopState, Id);
            FRunItemDefinition Copy;
            if (!Item || Member.Equipment.Revision == MAX_int32
                || !RunWeaponSkillRules::Generate(*Item, Save.WeaponSkillRules, Seed, Copy, Error)) return false;
            Names.Add(Copy.DisplayName);
            Member.Items.Add(MoveTemp(Copy));
            ++Member.Equipment.Revision;
        }
        if (!Names.IsEmpty()) Record.Item = FText::Join(FText::FromString(TEXT(" · ")), Names);
        return true;
    }

    bool Apply(URunSaveGame& Save, FRunPartyMember& Member, const FEncounter& Event, const FRunTownEncounterCommand& Order, FText& Error)
    {
        Error = FText::FromString(TEXT("선택할 수 있는 항목과 비용을 다시 확인해 주세요."));
        const auto* Choice = Event.FindOption(Order.OptionId);
        if (!Choice || !Choice->Early.IsValid() || Order.Wager || Order.WorkshopId.IsValid()
            || Order.CharacterId != Order.TargetId || Order.CharacterId != Member.CharacterId
            || !Visible(*Choice, Order.ExpectedUses) || static_cast<int64>(Member.Gold) + Choice->Gold > MAX_int32 || Member.Gold < -Choice->Gold) return false;
        FRunTownEncounterRecord Record;
        Record.Request = Order;
        Record.OptionId = Order.OptionId;
        Record.Gold = Choice->Gold;
        FName Material;
        if (NeedsItem(Choice))
        {
            if (Order.Materials.Num() != 1 || Order.EquipmentRevision != Member.Equipment.Revision) return false;
            const auto Id = Order.Materials[0];
            const int32 Index = Member.Items.IndexOfByPredicate([&](const auto& Item) { return Item.ItemInstanceId == Id; });
            if (!Eligible(Member, Index) || RunInnTable::Locked(Save.TargetRun.InnTable, Member.CharacterId, Id)) return false;
            Material = Member.Items[Index].ItemId;
            Record.WorkshopInputs.Add(Material);
            if (!RunEquipmentRules::RemoveBagItem(Member, Index, Error)) return false;
            if (auto* Claim = RunPersonalRules::FindItemClaim(Save, Id)) Claim->bItemDiscarded = true;
        }
        else if (!Order.Materials.IsEmpty() || Order.EquipmentRevision != INDEX_NONE) return false;
        const auto Key = Choice->Early;
        Record.EarlyGoods = Goods(Save.ItemShopState, Save.WeaponSkillRules, *Choice, Member.CharacterId, Order.Visit, Material);
        if (Record.EarlyGoods.IsEmpty() && (!Choice->Rarities.IsEmpty() || Is(Key, TEXT("Roots.Young"))))
        {
            Error = FText::FromString(TEXT("조건을 만족하는 장비가 없습니다."));
            return false;
        }
        if (Is(Key, TEXT("Cart.Lift")))
        {
            Error = FText::FromString(TEXT("광차까지 끌어올리려면 HP 11 이상이 필요합니다."));
            if (Member.CurrentHP < 11.f) return false;
            Member.CurrentHP -= 10.f;
        }
        Member.Gold += Choice->Gold;
        if (!Deferred(Key) && !Grant(Save, Member, Record, Error)) return false;
        RunChoiceLog::Add(Save, ERunChoiceKind::Service, Event.Id, Member.CharacterId, Choice->Id, {}, Record.Gold);
        Save.TargetRun.TownEncounter.Records.Add(MoveTemp(Record));
        Error = FText::GetEmpty();
        return true;
    }

    bool Validate(const URunSaveGame& Save, const FEncounter& Event, const FRunTownEncounterRecord& Record)
    {
        const auto& Order = Record.Request;
        const auto* Choice = Event.FindOption(Record.OptionId);
        if (!Choice || !Choice->Early.IsValid() || Order.OptionId != Choice->Id || Order.CharacterId != Order.TargetId
            || Order.PartnerId.IsValid() || Order.PairOfferId.IsValid() || Order.bWithdrawPair || Order.Wager
            || Order.WorkshopId.IsValid() || Record.WorkshopClaim.RequestId.IsValid() || !Record.WorkshopChoices.IsEmpty()
            || !Visible(*Choice, Order.ExpectedUses)) return false;
        const bool bMaterial = NeedsItem(Choice);
        if (Order.Materials.Num() != (bMaterial ? 1 : 0) || Record.WorkshopInputs.Num() != Order.Materials.Num()
            || (bMaterial ? Order.EquipmentRevision < 0 : Order.EquipmentRevision != INDEX_NONE)) return false;
        const FName Material = bMaterial ? Record.WorkshopInputs[0] : NAME_None;
        if (bMaterial && (!Order.Materials[0].IsValid() || !Base(Save.ItemShopState, Material))) return false;
        const auto Key = Choice->Early;
        const bool bEgg = Is(Key, TEXT("Egg.Keep"));
        if (Record.Gold != Choice->Gold && !(bEgg && Record.bEarlySpent && Record.Gold == 4)) return false;
        if (Record.bEarlySpent && !Deferred(Key)
            && !Is(Key, TEXT("Magnet")) && !Is(Key, TEXT("Vault.Freeze"))) return false;
        return Record.EarlyGoods == Goods(Save.ItemShopState, Save.WeaponSkillRules, *Choice, Order.CharacterId, Order.Visit, Material);
    }

    bool Settle(URunSaveGame& Save, const FCombatReport* Report, bool bWin, FText& Error)
    {
        const int32 Index = Save.CompletedNodes.Num();
        if (!Save.TargetRun.IsTownRun() || Index % 2 || RunCompanions::IsTrial(Save.TargetRun, Index)) return true;
        for (auto& Record : Save.TargetRun.TownEncounter.Records)
        {
            if (Record.bEarlySpent || Record.Request.Visit != Index / 2 + 1) continue;
            const auto Key = KeyOf(Record);
            if (!Key.IsValid() || !Deferred(Key)) continue;
            Record.bEarlySpent = true;
            if (!bWin) continue;
            auto* Member = Save.Party.FindByPredicate([&](const auto& Candidate) { return Candidate.CharacterId == Record.Request.CharacterId; });
            if (!Member) return false;
            if (Is(Key, TEXT("Egg.Keep")))
            {
                if (!Report) continue;
                const int32 Unit = Report->Units.IndexOfByPredicate([&](const auto& Entry) { return !Entry.bEnemy && Entry.PartySlot == Member->SlotIndex; });
                if (!Report->UnitTotals.IsValidIndex(Unit) || Report->UnitTotals[Unit].Taken > 0.f) continue;
                if (Member->Gold > MAX_int32 - 4) return false;
                Record.Gold = 4;
                Member->Gold += Record.Gold;
                Record.Item = FText::FromString(TEXT("달걀을 지켰습니다. +4G"));
            }
            else if (!Grant(Save, *Member, Record, Error)) return false;
            RunChoiceLog::Add(Save, ERunChoiceKind::Service, Record.Request.EncounterId, Member->CharacterId, Record.OptionId, Record.EarlyGoods, Record.Gold);
        }
        return true;
    }

    bool Reroll(URunSaveGame& Save, const FGuid& CharacterId, const FRunWeaponSkillRulesState* Rules, FText& Error)
    {
        auto& Shop = Save.ItemShopState;
        const int32 Visit = RunTownServices::VisitNumber(Save.CompletedNodes.Num());
        for (auto& Record : Save.TargetRun.TownEncounter.Records)
        {
            const auto& Order = Record.Request;
            if (Record.bEarlySpent || Order.CharacterId != CharacterId || Order.Visit != Visit) continue;
            const auto Key = KeyOf(Record);
            if (!Key.IsValid()) continue;
            const bool bFreeze = Is(Key, TEXT("Vault.Freeze"));
            if (!bFreeze && !Is(Key, TEXT("Magnet"))) continue;
            const int32 OldPrice = Shop.RerollPrice;
            if (bFreeze)
            {
                if (!RunItemShopCatalog::Reroll(Shop, Error, Rules)) return false;
                Shop.RerollPrice = OldPrice;
                Record.bEarlySpent = true;
                return true;
            }
            const auto* Event = RunTownEncounters::Find(Order.EncounterId);
            if (!Event) return false;
            const int32 Index = Event->Options.IndexOfByPredicate([&](const auto& Option) { return Option.Early == Key; });
            const int32 Pin = Index % RunItemShopCatalog::OfferCount;
            if (!Shop.Offers.IsValidIndex(Pin) || Shop.Offers[Pin].bSold)
            {
                Error = FText::FromString(TEXT("자석이 가리키는 칸에 미판매 상품이 있는 상점에서 다시 시도하세요."));
                return false;
            }
            const bool bKeep = Index < RunItemShopCatalog::OfferCount;
            const auto Original = Shop.Offers;
            if (!RunItemShopCatalog::Reroll(Shop, Error, Rules)) return false;
            if (Original.Num() != Shop.Offers.Num()) return false;
            if (bKeep)
            {
                const int32 Duplicate = Shop.Offers.IndexOfByPredicate([&](const auto& Offer) { return Offer.Item.ItemId == Original[Pin].Item.ItemId; });
                if (Duplicate != INDEX_NONE && Duplicate != Pin) Shop.Offers.Swap(Pin, Duplicate);
                Shop.Offers[Pin] = Original[Pin];
            }
            else
            {
                const auto* Fresh = Shop.Offers.FindByPredicate([&](const auto& Offer)
                {
                    return !Original.ContainsByPredicate([&](const auto& Old) { return Old.Item.ItemId == Offer.Item.ItemId; });
                });
                if (!Fresh)
                {
                    Error = FText::FromString(TEXT("이 상점에 교체할 다른 상품이 없습니다."));
                    return false;
                }
                auto Replacement = *Fresh;
                Shop.Offers = Original;
                Shop.Offers[Pin] = MoveTemp(Replacement);
            }
            if (!RunItemShopCatalog::Validate(Shop, Error, Rules)) return false;
            Record.bEarlySpent = true;
            return true;
        }
        return RunItemShopCatalog::Reroll(Shop, Error, Rules);
    }

    void AddMonster(const FRunTargetState& State, int32 Combat, TArray<FRunMonsterDefinition>& Roster)
    {
        if (!State.IsTownRun() || Roster.IsEmpty() || Roster.Num() >= CombatRoundRules::MaxPveEnemies
            || RunCompanions::IsTrial(State, Combat)) return;
        for (const auto& Record : State.TownEncounter.Records)
        {
            if (Record.Request.Visit != Combat / 2 + 1 || !Is(KeyOf(Record), TEXT("Torch.Crack"))) continue;
            const auto* Bear = State.LevelDesign.Catalog.FindByPredicate([](const auto& Item) { return Item.MonsterId == TEXT("SnowBear"); });
            if (!Bear) return;
            float HP = 0.f;
            for (const auto& Enemy : Roster) HP += Enemy.MaxHP;
            auto& Extra = Roster.Add_GetRef(*Bear);
            Extra.MaxHP = FMath::Max(1.f, FMath::RoundToFloat(HP * 0.25f));
            if (Roster.Num() >= CombatRoundRules::MaxPveEnemies) break;
        }
    }

    FGameplayTagContainer CombatEffects(const FRunTargetState& State, int32 Combat, FGuid Character, int32& Shield)
    {
        FGameplayTagContainer Result;
        if (!State.IsTownRun() || Combat % 2 || RunCompanions::IsTrial(State, Combat)) return Result;
        for (const auto& Record : State.TownEncounter.Records)
        {
            if (Record.Request.Visit != Combat / 2 + 1 || Record.Request.CharacterId != Character) continue;
            const auto Key = KeyOf(Record);
            if (!Key.IsValid()) continue;
            Result.AddTag(Key);
            if (Is(Key, TEXT("Roots.Old")) && Record.WorkshopInputs.Num() == 1)
            {
                const auto* Item = RunItemCatalog::GetPresentationItems().FindByPredicate([&](const auto& Entry) { return Entry.ItemId == Record.WorkshopInputs[0]; });
                if (Item) Shield += 8 * (RunWorkshop::Rank(*Item) + 1);
            }
        }
        return Result;
    }
}
