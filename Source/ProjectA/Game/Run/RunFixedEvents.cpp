#include "Game/Run/RunFixedEvents.h"

#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Misc/Crc.h"
#include "Types/GameplayTagCandidateSelection.h"

namespace RunFixedEvents
{
    namespace
    {
        bool Matches(FGameplayTag Tag, const TCHAR* Root)
        {
            return Tag.IsValid() && Tag.MatchesTag(FGameplayTag::RequestGameplayTag(FName(Root)));
        }

        FGameplayTag Resolve(const FRunTownEncounterRecord& Record)
        {
            const auto* Event = RunTownEncounters::Find(Record.Request.EncounterId);
            const auto* Option = Event ? Event->FindOption(Record.OptionId) : nullptr;
            return Option ? Option->Fixed : FGameplayTag();
        }

        bool HasAlly(const TArray<FRunPartyMember>& Party, FGuid Character)
        {
            return Party.ContainsByPredicate([Character](const FRunPartyMember& Other)
            {
                return Other.bCreated && Other.CurrentHP > 0.f && Other.CharacterId != Character;
            });
        }

        // The offered item and puzzle answer are independent of the choice, request id and listen count.
        // 전시 장비와 문제의 답은 선택지, 요청 ID, 다시 들은 횟수에 영향받지 않습니다.
        FRandomStream Draw(int32 Seed, FGuid Character, int32 Visit, FName Event)
        {
            uint32 Key = HashCombine(GetTypeHash(Character), GetTypeHash(Visit));
            Key = HashCombine(Key, FCrc::StrCrc32(*Event.ToString().ToLower()));
            return FRandomStream(static_cast<int32>(HashCombine(Key, GetTypeHash(Seed))));
        }

        int32 Guess(FGameplayTag Choice)
        {
            if (Matches(Choice, TEXT("Town.Fixed.Bell.Low")) || Matches(Choice, TEXT("Town.Fixed.Crack.Left"))) return 1;
            if (Matches(Choice, TEXT("Town.Fixed.Bell.Mid")) || Matches(Choice, TEXT("Town.Fixed.Crack.Middle"))) return 2;
            if (Matches(Choice, TEXT("Town.Fixed.Bell.High")) || Matches(Choice, TEXT("Town.Fixed.Crack.Right"))) return 3;
            return 0;
        }

        bool PrizeType(FGameplayTag Choice, FGameplayTagContainer& Required)
        {
            const TCHAR* Type = nullptr;
            const TCHAR* Grade = TEXT("파란색");
            if (Matches(Choice, TEXT("Town.Fixed.Mill")))
            {
                Grade = TEXT("흰색");
                if (Matches(Choice, TEXT("Town.Fixed.Mill.Sword"))) Type = TEXT("Item.Weapon.Sword");
                else if (Matches(Choice, TEXT("Town.Fixed.Mill.Staff"))) Type = TEXT("Item.Weapon.StaffWand");
                else if (Matches(Choice, TEXT("Town.Fixed.Mill.Dagger"))) Type = TEXT("Item.Weapon.Dagger");
                else if (Matches(Choice, TEXT("Town.Fixed.Mill.Bow"))) Type = TEXT("Item.Weapon.Bow");
                else if (Matches(Choice, TEXT("Town.Fixed.Mill.Shield"))) Type = TEXT("Item.Weapon.Shield");
                else return false;
            }
            else if (Matches(Choice, TEXT("Town.Fixed.Letter")) || Matches(Choice, TEXT("Town.Fixed.Bell")))
            {
                Type = TEXT("Item.Accessory");
                if (Matches(Choice, TEXT("Town.Fixed.Letter.Sealed"))) Grade = TEXT("초록색");
            }
            else if (Matches(Choice, TEXT("Town.Fixed.Seat.Sword"))) Type = TEXT("Item.Weapon.Sword");
            else if (!Matches(Choice, TEXT("Town.Fixed.Crack")) || !Guess(Choice)) return false;
            Required.AddTag(RunItemCatalog::GetCommonTag());
            Required.AddTag(RunItemCatalog::GetEquipmentTag());
            Required.AddTag(RunItemShopCatalog::ResolveRarityTag(Grade));
            if (Type) Required.AddTag(FGameplayTag::RequestGameplayTag(FName(Type)));
            return true;
        }

        const FRunItemDefinition* Prize(const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const FGameplayTagContainer& Required, FRandomStream& Stream)
        {
            const auto Query = FGameplayTagQuery::MakeQuery_MatchAllTags(Required);
            TArray<FGameplayTagWeightedCandidate> Choices;
            TArray<int32> Indices;
            for (int32 Index = 0; Index < Shop.Catalog.Num(); ++Index)
            {
                const auto& Item = Shop.Catalog[Index];
                if (Item.Tags.HasTag(RunItemCatalog::GetDrawSuspendedTag())) continue;
                auto Tags = Item.Tags;
                Tags.AddTag(Item.CatalogRarityTag);
                if (!Query.Matches(Tags) || !RunWeaponSkillRules::CanGenerate(Item, Rules)) continue;
                Choices.AddDefaulted_GetRef().Tags = MoveTemp(Tags);
                Indices.Add(Index);
            }
            TArray<int32> Picks;
            if (!GameplayTagCandidateSelection::Select(Choices, Query, 1, false, Stream, Picks) || Picks.Num() != 1) return nullptr;
            return &Shop.Catalog[Indices[Picks[0]]];
        }
    }

    bool Handles(const FEncounter& Event)
    {
        return !Event.Options.IsEmpty() && Event.Options[0].Fixed.IsValid();
    }

    bool IsBell(const FEncounter& Event)
    {
        return Handles(Event) && Matches(Event.Options[0].Fixed, TEXT("Town.Fixed.Bell"));
    }

    bool IsReplay(const FEncounter& Event, FName Option)
    {
        const auto* Choice = Event.FindOption(Option);
        return Choice && Matches(Choice->Fixed, TEXT("Town.Fixed.Bell.Replay"));
    }

    bool Finished(const FRunTownEncounterState& State, const FEncounter& Event, FGuid Character, int32 Visit)
    {
        if (!IsBell(Event)) return false;
        for (const auto& Record : State.Records)
        {
            if (Record.Request.CharacterId == Character && Record.Request.Visit == Visit
                && Record.Request.EncounterId == Event.Id && !IsReplay(Event, Record.OptionId)) return true;
        }
        return false;
    }

    void Preview(const URunStateSubsystem& Run, FRunTownEncounterView& View, const FEncounter& Event, const FRunPartyMember& Member, int32 Visit)
    {
        if (!Handles(Event)) return;
        const FGameplayTag Key = Event.Options[0].Fixed;
        if (Matches(Key, TEXT("Town.Fixed.Cat")))
        {
            const bool bAlly = HasAlly(Run.GetPartyMembers(), Member.CharacterId);
            for (const auto& Choice : Event.Options)
            {
                if (Matches(Choice.Fixed, TEXT("Town.Fixed.Cat.Name")) == bAlly) View.VisibleOptions.Add(Choice.Id);
            }
        }
        const bool bBell = Matches(Key, TEXT("Town.Fixed.Bell"));
        if (!bBell && !Matches(Key, TEXT("Town.Fixed.Letter"))) return;
        FRandomStream Stream = Draw(Run.GetTargetRunState().EncounterSeed, Member.CharacterId, Visit, Event.Id);
        FGameplayTagContainer Required;
        if (!PrizeType(Key, Required)) return;
        if (bBell) View.BellTone = Stream.RandRange(1, 3);
        const auto* Reward = Prize(Run.GetItemShopState(), Run.GetWeaponSkillRules(), Required, Stream);
        if (!Reward) return;
        FString Text = FString::Printf(TEXT("전시 장신구 · %s"), *Reward->DisplayName.ToString());
        if (bBell)
        {
            const TCHAR* Wave[] = {TEXT(""), TEXT("종의 파형   ∿        ∿        ∿"), TEXT("종의 파형   ∿    ∿    ∿    ∿    ∿"), TEXT("종의 파형   ∿ ∿ ∿ ∿ ∿ ∿ ∿ ∿ ∿")};
            Text += FString(TEXT("\n")) + Wave[View.BellTone];
        }
        View.FixedPreview = FText::FromString(Text);
    }

    bool Apply(URunSaveGame& Save, FRunPartyMember& Member, const FOption& Option, FRunTownEncounterRecord& Record, FText& Error)
    {
        const auto& Request = Record.Request;
        const auto Key = Option.Fixed;
        Error = FText::FromString(TEXT("선택 조건이 바뀌었습니다. 다시 확인하세요."));
        if (Request.TargetId.IsValid() && Request.TargetId != Member.CharacterId) return false;
        if (Matches(Key, TEXT("Town.Fixed.Cat"))
            && HasAlly(Save.Party, Member.CharacterId) != Matches(Key, TEXT("Town.Fixed.Cat.Name"))) return false;
        if (Matches(Key, TEXT("Town.Fixed.Bell.Replay"))) return Request.ExpectedUses < MAX_int32 - 1;
        FRandomStream Stream = Draw(Save.TargetRun.EncounterSeed, Member.CharacterId, Request.Visit, Request.EncounterId);
        if (const int32 Pick = Guess(Key))
        {
            Record.Roll = Stream.RandRange(1, 3);
            Record.bFailedChoice = Record.Roll != Pick;
            if (Record.bFailedChoice) return true;
        }
        FGameplayTagContainer Required;
        if (!PrizeType(Key, Required)) return true;
        Error = FText::FromString(TEXT("받을 수 있는 장비를 찾지 못했습니다."));
        if (Member.Equipment.Revision == MAX_int32) return false;
        const auto* Source = Prize(Save.ItemShopState, Save.WeaponSkillRules, Required, Stream);
        FRunItemDefinition Copy;
        if (!Source || !RunWeaponSkillRules::Generate(*Source, Save.WeaponSkillRules, Stream, Copy, Error)) return false;
        Copy.bSaleLocked = Matches(Key, TEXT("Town.Fixed.Seat.Sword"));
        Record.FixedPrize = Copy.ItemId;
        Record.Item = Copy.DisplayName;
        Member.Items.Add(MoveTemp(Copy));
        ++Member.Equipment.Revision;
        return true;
    }

    bool ValidReceipt(const URunSaveGame& Save, const FEncounter& Event, const FRunTownEncounterRecord& Record)
    {
        const auto& Order = Record.Request;
        const auto* Choice = Event.FindOption(Record.OptionId);
        if (!Choice || !Choice->Fixed.IsValid() || Order.OptionId != Record.OptionId
            || (Order.TargetId.IsValid() && Order.TargetId != Order.CharacterId) || Record.Gold != Choice->Gold) return false;
        if (Record.RestVisit != 0 && (!Matches(Choice->Fixed, TEXT("Town.Fixed.Seat.Tea"))
            || Record.RestVisit < Order.Visit || Record.RestVisit > RunTownServices::VisitNumber(Save.CompletedNodes.Num()))) return false;
        FRandomStream Stream = Draw(Save.TargetRun.EncounterSeed, Order.CharacterId, Order.Visit, Order.EncounterId);
        const int32 Pick = Guess(Choice->Fixed);
        const int32 Roll = Pick ? Stream.RandRange(1, 3) : 0;
        if (Record.Roll != Roll || Record.bFailedChoice != (Pick != Roll)) return false;
        FGameplayTagContainer Required;
        if (Record.bFailedChoice || IsReplay(Event, Record.OptionId)
            || !PrizeType(Choice->Fixed, Required)) return Record.Item.IsEmpty() && Record.FixedPrize.IsNone();
        const auto* Expected = Prize(Save.ItemShopState, Save.WeaponSkillRules, Required, Stream);
        return Expected && Expected->ItemId == Record.FixedPrize && Expected->DisplayName.EqualTo(Record.Item);
    }

    const FRunTownEncounterRecord* Ticket(const FRunTownEncounterState& State, FGuid Character)
    {
        return State.Records.FindByPredicate([Character](const FRunTownEncounterRecord& Record)
        {
            return Record.Request.CharacterId == Character && !Record.RestVisit && Matches(Resolve(Record), TEXT("Town.Fixed.Seat.Tea"));
        });
    }

    FGameplayTagContainer CombatEffects(const FRunTownEncounterState& State, int32 Visit, FGuid Character)
    {
        FGameplayTagContainer Result;
        for (const auto& Record : State.Records)
        {
            if (Record.Request.Visit != Visit || Record.Request.CharacterId != Character || Record.bFailedChoice) continue;
            const FGameplayTag Key = Resolve(Record);
            if (Key.IsValid()) Result.AddTag(Key);
        }
        return Result;
    }
}
