#include "Game/Run/RunTownContracts.h"

#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunGeneralEvents.h"
#include "Game/Run/RunInnTable.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunPersonalRules.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunWorkshop.h"
#include "Types/GameplayTagCandidateSelection.h"

namespace RunTownContracts
{
    using RunTownEncounters::EMode;

    static FGameplayTag Tag(const TCHAR* Name)
    {
        return FGameplayTag::RequestGameplayTag(Name);
    }

    FGameplayTag CrateTag()
    {
        return Tag(TEXT("Town.Effect.Cargo.Crate"));
    }

    static FGameplayTag Paradox()
    {
        return Tag(TEXT("Town.Effect.Time.Paradox"));
    }

    FText CrateLabel(int32 Age)
    {
        static const TCHAR* Labels[] =
        {
            TEXT("평범한 나무 상자다. · 0G"), TEXT("안에서 무언가 움직이는 소리가 들린다. · 4G"),
            TEXT("상자 틈으로 황금빛이 새어 나온다. · 8G"), TEXT("누군가 안에서 당신의 이름을 부른다. · 14G")
        };
        return FText::FromString(Labels[FMath::Clamp(Age, 0, 3)]);
    }

    bool IsContract(EMode Mode)
    {
        return Mode == EMode::Borrow || Mode == EMode::Carry || Mode == EMode::DragonTrial
            || Mode == EMode::NoonDuel || FollowsParty(Mode) || RunGeneralEvents::Handles(Mode);
    }

    bool FollowsParty(EMode Mode)
    {
        return Mode == EMode::Repay || Mode == EMode::OpenCrate;
    }

    bool Offered(EMode Mode, const FRunTownEncounterState& State, int32 Visit)
    {
        if (Mode == EMode::DragonTrial || Mode == EMode::NoonDuel) return !State.Crate.bMimicPending;
        if (Mode == EMode::OpenCrate && State.Duels.ContainsByPredicate([](const auto& Duel) { return !Duel.bResolved; })) return false;
        if (Mode == EMode::OpenCrate && State.DragonTrials.ContainsByPredicate([](const auto& Trial) { return !Trial.bResolved; })) return false;
        if (Mode == EMode::Carry) return !State.Crate.OwnerId.IsValid();
        if (Mode == EMode::OpenCrate) return State.Crate.Carrying() && FMath::IsWithinInclusive(Visit - State.Crate.Visit, 0, 3);
        if (Mode == EMode::Repay) return State.FutureOffers.ContainsByPredicate([Visit](const auto& Offer) { return Offer.Active() && Offer.DueVisit == Visit; });
        return true;
    }

    void FillView(FRunTownEncounterView& View, const FRunTownEncounterState& State, const FGuid& Character, EMode Mode, int32 Visit)
    {
        if (Mode == EMode::Borrow || Mode == EMode::Repay)
        {
            for (const auto& Offer : State.FutureOffers)
            {
                if (State.bPerCharacter && Offer.TargetId != Character) continue;
                if (Mode == EMode::Borrow ? Offer.Visit == Visit : Offer.DueVisit == Visit && Offer.Active()) View.FutureOffers.Add(Offer);
            }
            if (View.FutureOffers.IsEmpty()) View.Remaining = 0;
        }
        if (Mode == EMode::OpenCrate || Mode == EMode::Carry)
        {
            if (State.Crate.OwnerId.IsValid()) View.CrateAge = Visit - State.Crate.Visit;
            if ((Mode == EMode::OpenCrate && State.Crate.OwnerId != Character) || !Offered(Mode, State, Visit)) View.Remaining = 0;
        }
    }

    static FRunPartyMember* FindMember(URunSaveGame& Save, FGuid Id)
    {
        return Save.Party.FindByPredicate([Id](const auto& Member) { return Member.CharacterId == Id && Member.bCreated; });
    }

    static const FRunItemDefinition* Base(const URunSaveGame& Save, FName Id)
    {
        return Save.ItemShopState.Catalog.FindByPredicate([Id](const auto& Item) { return Item.ItemId == Id; });
    }

    static FRandomStream Stream(const URunSaveGame& Save, const FGuid& Owner, int32 Visit, uint32 Salt)
    {
        const uint32 Seed = HashCombine(GetTypeHash(Save.TargetRun.EncounterSeed), GetTypeHash(Owner));
        return FRandomStream(static_cast<int32>(HashCombine(Seed, HashCombine(GetTypeHash(Visit), Salt))));
    }

    static FGameplayTag Contents(const URunSaveGame& Save, FGuid Owner, int32 Visit)
    {
        const int32 Pick = Stream(Save, Owner, Visit, 251).RandRange(0, 99);
        if (Pick < 35) return Tag(TEXT("Town.Crate.Gold"));
        if (Pick < 70) return Tag(TEXT("Town.Crate.Mimic"));
        return Tag(Pick < 85 ? TEXT("Town.Crate.Legendary") : TEXT("Town.Crate.Companion"));
    }

    static FName DrawGear(const URunSaveGame& Save, const FRunPartyMember& Member, int32 Visit, int32 Grade, bool bMatchBuild)
    {
        FGameplayTagContainer Families, Slots;
        if (bMatchBuild)
        {
            for (const auto& Worn : Member.Equipment.Slots)
            {
                if (!Member.Items.IsValidIndex(Worn.ItemIndex)) continue;
                Slots.AddTag(Worn.SlotTag);
                for (const auto& Type : Member.Items[Worn.ItemIndex].Tags)
                {
                    if (Type != RunItemShopCatalog::GetWeaponTag() && Type.MatchesTag(RunItemShopCatalog::GetWeaponTag())) Families.AddTag(Type);
                }
            }
        }
        const auto Rule = RunTownEffects::Combine(Member.TownGrowth.Effects);
        TArray<FGameplayTagWeightedCandidate> Candidates;
        TArray<FName> Items;
        for (const auto& Item : Save.ItemShopState.Catalog)
        {
            if (Item.ItemId.IsNone() || RunWorkshop::Rank(Item) != Grade
                || !Item.Tags.HasTag(RunItemCatalog::GetCommonTag()) || Item.Tags.HasTag(RunItemCatalog::GetDrawSuspendedTag())
                || !RunWeaponSkillRules::CanGenerate(Item, Save.WeaponSkillRules)) continue;
            if (bMatchBuild)
            {
                const auto* Profile = URunEquipmentCatalog::Get().ResolveProfile(Item);
                if (!Profile || !Rule.AllowsItem(Item.Tags)
                    || (!Slots.IsEmpty() && !Profile->AllowedSlots.HasAnyExact(Slots))) continue;
                if (Item.Tags.HasTag(RunItemShopCatalog::GetWeaponTag()) && !Item.Tags.HasAnyExact(Families)) continue;
            }
            Candidates.AddDefaulted_GetRef().Tags = Item.Tags;
            Items.Add(Item.ItemId);
        }
        FRandomStream Random = Stream(Save, Member.CharacterId, Visit, bMatchBuild ? 861 : 862);
        TArray<int32> Pick;
        if (Items.IsEmpty() || !GameplayTagCandidateSelection::Select(Candidates, {}, 1, false, Random, Pick)) return NAME_None;
        return Pick.Num() == 1 ? Items[Pick[0]] : NAME_None;
    }

    static int32 Remaining(const URunSaveGame& Save, const FRunFutureOffer& Offer, int32 Completed)
    {
        const int32 Start = Save.TargetRun.GetPvpWins((Offer.Visit - 1) * 2);
        return FMath::Max(0, 3 - Save.TargetRun.GetPvpWins(Completed) + Start);
    }

    void Prepare(URunSaveGame& Save)
    {
        if (!Save.TargetRun.IsTownRun()) return;
        RunGeneralEvents::Prepare(Save);
        const int32 Completed = Save.CompletedNodes.Num();
        const int32 Visit = RunTownServices::VisitNumber(Completed);
        auto& State = Save.TargetRun.TownEncounter;
        const bool bTown = Save.Phase == ERunPhase::EncounterChoice && Save.EncounterProgress.IsTownVisit();
        for (auto& Offer : State.FutureOffers)
        {
            if (!Offer.Active()) continue;
            auto* Member = FindMember(Save, Offer.TargetId);
            if (!Member) continue;
            auto* Item = Member->Items.FindByPredicate([&](const auto& Entry) { return Entry.ItemInstanceId == Offer.LoanId; });
            if (!Item) continue;
            Item->FutureWinsNeeded = Remaining(Save, Offer, Completed);
            if (bTown && !Item->FutureWinsNeeded && !Offer.DueVisit) Offer.DueVisit = Visit;
        }
        if (!bTown || Save.EncounterProgress.TownTag != Tag(TEXT("Town.Theme.Clockwork"))) return;
        for (const auto& Member : Save.Party)
        {
            if (!Member.bCreated || Member.CurrentHP <= 0.f
                || (State.bPerCharacter && !Save.Participation.HumanParticipants.IsEmpty()
                    && !Save.Participation.HumanParticipants.Contains(Member.OwnerAccountId))) continue;
            if (State.FutureOffers.ContainsByPredicate([&](const auto& Offer) { return Offer.TargetId == Member.CharacterId && (Offer.Active() || Offer.Visit == Visit); })) continue;
            auto& Offer = State.FutureOffers.AddDefaulted_GetRef();
            Offer.TargetId = Member.CharacterId;
            Offer.Visit = Visit;
            Offer.Item = DrawGear(Save, Member, Visit, 4, true);
        }
    }

    static FRunItemDefinition* Give(URunSaveGame& Save, FRunPartyMember& Member, FName ItemId, FGuid Request, FText& Error)
    {
        const auto* Item = Base(Save, ItemId);
        if (!Item || Member.Equipment.Revision == MAX_int32) return nullptr;
        FRandomStream Random = Stream(Save, Member.CharacterId, RunTownServices::VisitNumber(Save.CompletedNodes.Num()), 721);
        FRunItemDefinition Copy;
        if (!RunWeaponSkillRules::Generate(*Item, Save.WeaponSkillRules, Random, Copy, Error)) return nullptr;
        Copy.ItemInstanceId = FGuid::Combine(Save.Identity.RunId, Request);
        ++Member.Equipment.Revision;
        return &Member.Items.Add_GetRef(MoveTemp(Copy));
    }

    bool CanReturn(const FRunItemDefinition& Item)
    {
        return Item.ItemInstanceId.IsValid() && RunWorkshop::Rank(Item) == 4
            && !Item.IsSealed() && (!Item.IsFutureLoan() || Item.FutureWinsNeeded == 0);
    }

    static bool Settle(URunSaveGame& Save, FRunPartyMember& Member, FRunFutureOffer& Offer, FGuid Returned, FText& Error)
    {
        const FGuid Id = Returned.IsValid() ? Returned : Offer.LoanId;
        const int32 Index = Member.Items.IndexOfByPredicate([Id](const auto& Item) { return Item.ItemInstanceId == Id; });
        if (!Member.Items.IsValidIndex(Index) || !CanReturn(Member.Items[Index])
            || RunInnTable::Locked(Save.TargetRun.InnTable, Member.CharacterId, Id)) return false;
        if (RunEquipmentRules::IsItemEquipped(Member, Index))
        {
            FRunEquipmentCommand Unequip;
            Unequip.CharacterId = Member.CharacterId;
            Unequip.ExpectedRevision = Member.Equipment.Revision;
            Unequip.ItemIndex = Index;
            if (!RunEquipmentRules::Apply(Member, Unequip, Error)) return false;
        }
        if (!RunEquipmentRules::RemoveBagItem(Member, Index, Error)) return false;
        if (auto* Claim = RunPersonalRules::FindItemClaim(Save, Id)) Claim->bItemDiscarded = true;
        if (Id != Offer.LoanId)
        {
            auto* Loan = Member.Items.FindByPredicate([&](const auto& Item) { return Item.ItemInstanceId == Offer.LoanId; });
            if (!Loan) return false;
            Loan->FutureWinsNeeded = INDEX_NONE;
        }
        Offer.ReturnedId = Returned;
        Offer.SettledVisit = Offer.DueVisit;
        if (!Returned.IsValid())
        {
            Member.TownGrowth.Effects.AddTag(Paradox());
            Member.TownGrowth.Zone = Offer.SettledVisit;
        }
        const auto* Catalog = Cast<UPartyDefinitionDataAsset>(Save.Catalog.TryLoad());
        FProfessionDefinition Stats;
        if (!Catalog || !Catalog->ResolveProfession(Member.ClassId, Stats, Error)) return false;
        UTargetRunDefinitionDataAsset::ApplyGrowth(Save.TargetRun, Save.CompletedNodes.Num(), Stats);
        if (!RunEquipmentRules::ApplyStatBonuses(Member, Stats)) return false;
        Member.CurrentHP = FMath::Min(Member.CurrentHP, Stats.MaxHP);
        return true;
    }

    static bool Pay(FRunPartyMember& Member, int32 Gold, FRunTownEncounterRecord& Record)
    {
        if (Member.Gold > MAX_int32 - Gold) return false;
        Member.Gold += Gold;
        Record.Gold = Gold;
        Record.Item = FText::FromString(FString::Printf(TEXT("%dG 수령"), Gold));
        return true;
    }

    static bool Open(URunSaveGame& Save, FRunPartyMember& Member, FRunTownEncounterRecord& Record, FText& Error)
    {
        auto& Box = Save.TargetRun.TownEncounter.Crate;
        const auto& Request = Record.Request;
        if (!Box.Carrying() || Box.OwnerId != Member.CharacterId
            || !FMath::IsWithinInclusive(Request.Visit - Box.Visit, 0, 3)) return false;
        Member.TownGrowth.Effects.RemoveTag(CrateTag());
        if (Request.OptionId == TEXT("Deliver"))
        {
            if (Request.Visit - Box.Visit != 3 || !Pay(Member, 14, Record)) return false;
            Box.bDelivered = true;
            return true;
        }
        if (Request.OptionId != TEXT("Open") || Save.QuestVote.Decision.IsValid()
            || RunCompanions::IsTrial(Save.TargetRun, Save.CompletedNodes.Num())) return false;
        Box.OpenedVisit = Request.Visit;
        if (Box.Contents == Tag(TEXT("Town.Crate.Gold"))) return Pay(Member, 10, Record);
        if (Box.Contents == Tag(TEXT("Town.Crate.Legendary")))
        {
            auto* Reward = Give(Save, Member, DrawGear(Save, Member, Box.Visit, 4, false), Request.RequestId, Error);
            if (!Reward) return false;
            Record.Item = Reward->DisplayName;
        }
        else if (Box.Contents == Tag(TEXT("Town.Crate.Mimic")))
        {
            Save.QuestVote = FRunQuestVoteState();
            Box.bMimicPending = true;
            Box.MimicIndex = (Save.CompletedNodes.Num() + 1) / 2 * 2;
            Record.Item = FText::FromString(TEXT("다음 PvE 진입 시 미믹과 먼저 싸운 뒤 마을로 돌아옵니다. 승리 시 보라색 장비 1개"));
        }
        else
        {
            Box.CompanionFights = 3;
            Box.MimicIndex = (Save.CompletedNodes.Num() + 1) / 2 * 2;
            Record.Item = FText::FromString(TEXT("봉인이 풀린 동료가 다음 PvE 전투 3회에 동행합니다."));
        }
        return true;
    }

    bool ResolveMimic(URunSaveGame& Save, bool bWin, FText& Error)
    {
        auto& Box = Save.TargetRun.TownEncounter.Crate;
        if (!Box.bMimicPending || Box.Contents != Tag(TEXT("Town.Crate.Mimic"))) return false;
        auto* Owner = FindMember(Save, Box.OwnerId);
        auto* Receipt = Save.TargetRun.TownEncounter.Records.FindByPredicate([&](const auto& Record)
        {
            return Record.Request.EncounterId == TEXT("Caravan_Open") && Record.Request.CharacterId == Box.OwnerId;
        });
        if (!Owner || !Receipt) return false;
        if (bWin)
        {
            auto* Reward = Give(Save, *Owner, DrawGear(Save, *Owner, Box.Visit, 3, false), Receipt->Request.RequestId, Error);
            if (!Reward) return false;
            Receipt->Item = Reward->DisplayName;
            RunChoiceLog::Add(Save, ERunChoiceKind::Service, Receipt->Request.EncounterId, Owner->CharacterId, Reward->ItemId);
        }
        else Receipt->Item = FText::FromString(TEXT("미믹에게 패배했습니다."));
        Box.bMimicPending = false;
        Box.bMimicDefeated = bWin;
        return true;
    }

    bool Apply(URunSaveGame& Save, FRunPartyMember& Target, const FRunTownEncounterCommand& Request, EMode Mode, FText& Error)
    {
        auto& State = Save.TargetRun.TownEncounter;
        if (Mode == EMode::DragonTrial) return RunDragonTrial::Start(Save, Target, Request, Error);
        if (Mode == EMode::NoonDuel) return RunNoonDuel::Start(Save, Target, Request, Error);
        Error = FText::FromString(TEXT("계약 조건이 바뀌었습니다. 대상과 장비를 다시 확인해 주세요."));
        if (Request.TargetId != Target.CharacterId || Request.Wager || Request.WorkshopId.IsValid()
            || (State.bPerCharacter && Request.TargetId != Request.CharacterId)
            || (Mode != EMode::Repay && (!Request.Materials.IsEmpty() || Request.EquipmentRevision != INDEX_NONE))) return false;
        FRunTownEncounterRecord Record;
        Record.Request = Request;
        Record.OptionId = Request.OptionId;
        if (Mode == EMode::Borrow)
        {
            auto* Offer = State.FutureOffers.FindByPredicate([&](const auto& Entry) { return Entry.TargetId == Target.CharacterId && Entry.Visit == Request.Visit; });
            if (!Offer || Offer->LoanId.IsValid() || Offer->Item.IsNone()
                || Request.OptionId != Offer->Item) return false;
            auto* Loan = Give(Save, Target, Offer->Item, Request.RequestId, Error);
            if (!Loan || !RunTownEffects::Combine(Target.TownGrowth.Effects).AllowsItem(Loan->Tags)) return false;
            Offer->LoanId = Loan->ItemInstanceId;
            Loan->FutureWinsNeeded = 3;
            Record.Item = Loan->DisplayName;
        }
        else if (Mode == EMode::Repay)
        {
            auto* Offer = State.FutureOffers.FindByPredicate([&](const auto& Entry)
            {
                return Entry.TargetId == Target.CharacterId && Entry.Active() && Entry.DueVisit == Request.Visit;
            });
            if (!Offer || Request.Materials.Num() != 1 || !Request.Materials[0].IsValid()
                || Request.EquipmentRevision != Target.Equipment.Revision || Request.OptionId != TEXT("Return")) return false;
            if (!Settle(Save, Target, *Offer, Request.Materials[0], Error)) return false;
            Record.Item = FText::FromString(Offer->ReturnedId == Offer->LoanId ? TEXT("빌린 장비를 돌려보냈습니다.") : TEXT("다른 장비를 보냈습니다. 빌린 장비는 이제 내 것입니다."));
        }
        else if (Mode == EMode::Carry)
        {
            if (State.Crate.OwnerId.IsValid() || Request.OptionId != TEXT("Carry")) return false;
            auto& Box = State.Crate;
            Box.OwnerId = Target.CharacterId;
            Box.Visit = Request.Visit;
            Box.Contents = Contents(Save, Box.OwnerId, Box.Visit);
            Target.TownGrowth.Effects.AddTag(CrateTag());
            Target.TownGrowth.Zone = Box.Visit;
            Record.Item = FText::FromString(TEXT("봉인된 상자를 가방에 넣었습니다."));
        }
        else if (Mode != EMode::OpenCrate || !Open(Save, Target, Record, Error)) return false;
        State.Records.Add(Record);
        RunChoiceLog::Add(Save, ERunChoiceKind::Service, Request.EncounterId, Target.CharacterId, Record.OptionId, {}, Record.Gold);
        Error = FText::GetEmpty();
        return true;
    }

    bool Depart(URunSaveGame& Save, FText& Error)
    {
        auto& State = Save.TargetRun.TownEncounter;
        const int32 Visit = RunTownServices::VisitNumber(Save.CompletedNodes.Num());
        for (auto& Offer : State.FutureOffers)
        {
            if (!Offer.Active() || Offer.DueVisit != Visit) continue;
            auto* Member = FindMember(Save, Offer.TargetId);
            if (!Member || !Settle(Save, *Member, Offer, FGuid(), Error)) return false;
            RunChoiceLog::Add(Save, ERunChoiceKind::Service, TEXT("Time_Return"), Member->CharacterId, Paradox().GetTagName());
        }
        const auto& Box = State.Crate;
        if (Box.Carrying() && Visit - Box.Visit == 3)
        {
            auto* Owner = FindMember(Save, Box.OwnerId);
            FRunTownEncounterCommand Request;
            Request.CharacterId = Box.OwnerId;
            Request.TargetId = Box.OwnerId;
            Request.RequestId = FGuid::NewGuid();
            Request.EncounterId = TEXT("Caravan_Open");
            Request.Visit = Visit;
            Request.OptionId = TEXT("Deliver");
            if (!Owner || !Apply(Save, *Owner, Request, EMode::OpenCrate, Error)) return false;
        }
        return true;
    }

    static bool CheckCrate(const URunSaveGame& Save, int32 Visit)
    {
        const auto& State = Save.TargetRun.TownEncounter;
        const auto& Box = State.Crate;
        const FRunTownEncounterRecord* Carry = nullptr;
        const FRunTownEncounterRecord* Opened = nullptr;
        for (const auto& Record : State.Records)
        {
            const auto& R = Record.Request;
            if (R.EncounterId != TEXT("Caravan_Crate") && R.EncounterId != TEXT("Caravan_Open")) continue;
            if (R.CharacterId != Box.OwnerId || R.TargetId != Box.OwnerId
                || R.ExpectedUses || R.OptionId != Record.OptionId || R.Wager) return false;
            if (R.EncounterId == TEXT("Caravan_Crate"))
            {
                if (Carry || R.OptionId != TEXT("Carry") || R.Visit != Box.Visit || Record.Gold != 0) return false;
                Carry = &Record;
            }
            else
            {
                if (!Carry || Opened) return false;
                Opened = &Record;
            }
        }
        if (!Box.OwnerId.IsValid())
        {
            return !Carry && !Opened && !Box.Visit && !Box.OpenedVisit && !Box.bDelivered
                && !Box.Contents.IsValid() && !Box.bMimicPending && !Box.bMimicDefeated && !Box.CompanionFights;
        }
        if (!Carry || !FMath::IsWithinInclusive(Box.Visit, 1, Visit)
            || Contents(Save, Box.OwnerId, Box.Visit) != Box.Contents) return false;
        const auto* Town = RunTownLayout::SelectTown(Save.TargetRun, (Box.Visit - 1) * 2);
        if (!Town || Town->TownTag != Tag(TEXT("Town.Theme.Caravan"))) return false;
        if (Box.bMimicPending && Box.bMimicDefeated) return false;
        if ((Box.bMimicPending || Box.bMimicDefeated) && (!Box.OpenedVisit || Box.Contents != Tag(TEXT("Town.Crate.Mimic")))) return false;
        if (!FMath::IsWithinInclusive(Box.CompanionFights, 0, 3)
            || (Box.CompanionFights && (!Box.OpenedVisit || Box.Contents != Tag(TEXT("Town.Crate.Companion"))))) return false;
        if (!Opened) return Box.Carrying() && Visit - Box.Visit <= 3;
        if (Box.bDelivered)
        {
            return !Box.OpenedVisit && Opened->OptionId == TEXT("Deliver")
                && Opened->Request.Visit == Box.Visit + 3 && Opened->Gold == 14;
        }
        return Box.OpenedVisit == Opened->Request.Visit && Opened->OptionId == TEXT("Open")
            && FMath::IsWithinInclusive(Box.OpenedVisit - Box.Visit, 0, 3)
            && Opened->Gold == (Box.Contents == Tag(TEXT("Town.Crate.Gold")) ? 10 : 0);
    }

    bool Validate(const URunSaveGame& Save)
    {
        const auto& State = Save.TargetRun.TownEncounter;
        const int32 Completed = Save.CompletedNodes.Num();
        const int32 Visit = RunTownServices::VisitNumber(Completed);
        if (!CheckCrate(Save, Visit)) return false;
        TSet<FGuid> Removed;
        TSet<FGuid> Penalties;
        TSet<FGuid> Borrowers;
        TMap<FGuid, const FRunFutureOffer*> Active;
        TSet<TTuple<FGuid, int32>> OfferedVisits;
        int32 Receipts = 0;
        for (const auto& Offer : State.FutureOffers)
        {
            const auto Key = MakeTuple(Offer.TargetId, Offer.Visit);
            if (!FMath::IsWithinInclusive(Offer.Visit, 1, Visit) || OfferedVisits.Contains(Key)
                || !Save.Party.ContainsByPredicate([&](const auto& Member) { return Member.bCreated && Member.CharacterId == Offer.TargetId; })) return false;
            OfferedVisits.Add(Key);
            const auto* Town = RunTownLayout::SelectTown(Save.TargetRun, (Offer.Visit - 1) * 2);
            if (!Town || Town->TownTag != Tag(TEXT("Town.Theme.Clockwork"))) return false;
            const auto* Item = Base(Save, Offer.Item);
            if (!Offer.Item.IsNone() && (!Item || RunWorkshop::Rank(*Item) != 4
                || !Item->Tags.HasTag(RunItemCatalog::GetCommonTag()) || Item->Tags.HasTag(RunItemCatalog::GetDrawSuspendedTag()))) return false;
            if (!Offer.LoanId.IsValid())
            {
                if (Offer.DueVisit || Offer.SettledVisit || Offer.ReturnedId.IsValid()) return false;
                continue;
            }
            const auto* Borrowed = State.Records.FindByPredicate([&](const auto& Record)
            {
                const auto& Order = Record.Request;
                return Order.EncounterId == TEXT("Time_Borrow") && Order.TargetId == Offer.TargetId
                    && Order.Visit == Offer.Visit && Order.OptionId == Offer.Item && Record.OptionId == Offer.Item
                    && FGuid::Combine(Save.Identity.RunId, Order.RequestId) == Offer.LoanId;
            });
            if (!Item || !Borrowed || Borrowed->Gold || Borrowed->Request.ExpectedUses) return false;
            ++Receipts;
            if (Offer.DueVisit)
            {
                const int32 Due = (Offer.DueVisit - 1) * 2;
                if (Offer.DueVisit > Visit || Offer.DueVisit <= Offer.Visit
                    || Remaining(Save, Offer, Due) != 0 || Remaining(Save, Offer, Due - 2) != 1) return false;
            }
            if (Offer.Active())
            {
                if (Borrowers.Contains(Offer.TargetId) || Active.Contains(Offer.LoanId) || Offer.ReturnedId.IsValid()
                    || (Offer.DueVisit && Offer.DueVisit != Visit)) return false;
                if (Save.Phase == ERunPhase::EncounterChoice && !Remaining(Save, Offer, Completed)
                    && !Offer.DueVisit) return false;
                Borrowers.Add(Offer.TargetId);
                Active.Add(Offer.LoanId, &Offer);
                continue;
            }
            if (Offer.SettledVisit != Offer.DueVisit) return false;
            if (!Offer.ReturnedId.IsValid())
            {
                Removed.Add(Offer.LoanId);
                Penalties.Add(Offer.TargetId);
            }
            else
            {
                if (!State.Records.ContainsByPredicate([&](const auto& Record)
                {
                    const auto& Order = Record.Request;
                    return Order.EncounterId == TEXT("Time_Return") && Order.TargetId == Offer.TargetId
                        && Order.Visit == Offer.SettledVisit && Order.Materials.Num() == 1 && Order.Materials[0] == Offer.ReturnedId
                        && Order.OptionId == TEXT("Return") && Order.OptionId == Record.OptionId;
                })) return false;
                Removed.Add(Offer.ReturnedId);
                ++Receipts;
            }
        }
        for (const auto& Record : State.Records)
        {
            if (Record.Request.EncounterId == TEXT("Time_Borrow") || Record.Request.EncounterId == TEXT("Time_Return")) --Receipts;
        }
        if (Receipts) return false;
        for (const auto& Member : Save.Party)
        {
            const auto& Effects = Member.TownGrowth.Effects;
            if (Effects.HasTagExact(CrateTag()) != (State.Crate.Carrying() && State.Crate.OwnerId == Member.CharacterId)
                || Effects.HasTagExact(Paradox()) != Penalties.Contains(Member.CharacterId)) return false;
            for (const auto& Item : Member.Items)
            {
                if (Removed.Contains(Item.ItemInstanceId)) return false;
                const auto* Loan = Active.FindRef(Item.ItemInstanceId);
                if (!Loan && Item.FutureWinsNeeded != INDEX_NONE) return false;
                if (!Loan) continue;
                if (Loan->TargetId != Member.CharacterId || Loan->Item != Item.ItemId
                    || Item.FutureWinsNeeded != Remaining(Save, *Loan, Completed)) return false;
                Active.Remove(Item.ItemInstanceId);
            }
        }
        return Active.IsEmpty();
    }
}
