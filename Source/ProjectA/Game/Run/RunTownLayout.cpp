#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunSaveGame.h"

#include "Algo/Compare.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NativeGameplayTags.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/GameplayTagCandidateSelection.h"
#include "Types/ProjectACsv.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownTheme, "Town.Theme");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownThemeBasic, "Town.Theme.Basic");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownThemeSnow, "Town.Theme.Snow");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownThemeVolcano, "Town.Theme.Volcano");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownThemePirateHarbor, "Town.Theme.PirateHarbor");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownVisitStart, "Town.Visit.Start");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownVisitEarly, "Town.Visit.Early");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownVisitMiddle, "Town.Visit.Middle");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownVisitLate, "Town.Visit.Late");

namespace
{
    constexpr int32 FirstMiddleVisit = 5;
    constexpr int32 FirstLateVisit = 9;
    constexpr int32 EarlyDraws = FirstMiddleVisit - 2;
    constexpr int32 MiddleDraws = FirstLateVisit - FirstMiddleVisit;
    constexpr int32 LateDraws = FRunTargetState::MaxBaseTiers - FirstLateVisit + 1;

    // Reserve enough distinct towns even if every earlier draw takes a shared candidate.
    // 앞 구간에서 공통 후보를 최대한 뽑아도 추가 목숨이 없는 가장 긴 경로를 중복 없이 채울 수 있어야 합니다.
    bool HasVisitCoverage(const TArray<FRunTownDefinition>& Towns)
    {
        const FGameplayTagContainer& Allowed = RunTownLayout::GetVisitTags();
        int32 Starts = 0;
        int32 Early = 0;
        int32 Middle = 0;
        int32 Late = 0;
        int32 EarlyMiddle = 0;
        int32 EarlyLate = 0;
        int32 MiddleLate = 0;
        int32 SharedLate = 0;
        for (const FRunTownDefinition& Town : Towns)
        {
            const FGameplayTagContainer& Tags = Town.VisitTags;
            if (!Town.TownTag.MatchesTag(TAG_TownTheme) || Town.TownTag == TAG_TownTheme) return false;
            if (Tags.IsEmpty() || !Allowed.HasAllExact(Tags)) return false;
            if (Tags.HasTagExact(TAG_TownVisitStart))
            {
                if (Tags.Num() != 1) return false;
                ++Starts;
                continue;
            }
            const bool bEarly = Tags.HasTagExact(TAG_TownVisitEarly);
            const bool bMiddle = Tags.HasTagExact(TAG_TownVisitMiddle);
            const bool bLate = Tags.HasTagExact(TAG_TownVisitLate);
            Early += bEarly;
            Middle += bMiddle;
            Late += bLate;
            EarlyMiddle += bEarly && bMiddle;
            EarlyLate += bEarly && bLate;
            MiddleLate += bMiddle && bLate;
            if (bLate) SharedLate += bEarly || bMiddle;
        }
        const int32 UsedBeforeMiddle = FMath::Min(EarlyDraws, EarlyMiddle);
        const int32 UsedBeforeLate = FMath::Min(SharedLate, FMath::Min(EarlyDraws, EarlyLate) + FMath::Min(MiddleDraws, MiddleLate));
        return Starts == 1 && Early >= EarlyDraws
            && Middle - UsedBeforeMiddle >= MiddleDraws
            && Late - UsedBeforeLate >= LateDraws;
    }

    bool ParseWeight(const TCHAR* Text, float& OutWeight)
    {
        const FString Value = FString(Text).TrimStartAndEnd();
        if (Value.IsEmpty() || Value.Len() > 16 || !Value.IsNumeric()) return false;
        OutWeight = FCString::Atof(*Value);
        return FMath::IsFinite(OutWeight) && OutWeight > 0.0f && OutWeight <= 1000000.0f;
    }

    bool IsEligible(const FRunEncounterOffer& Offer, const FRunTargetState& State, const FRunTownSlot& Slot)
    {
        if (Offer.GroupWeight <= 0.0f || Offer.VariantWeight <= 0.0f || !Offer.IsSupportedEncounter()) return false;
        FGameplayTagContainer Tags(Offer.GetResolvedTag());
        if (Offer.SelectionGroupTag.IsValid()) Tags.AddTag(Offer.SelectionGroupTag);
        if (!State.EncounterQuery.IsEmpty() && !State.EncounterQuery.Matches(Tags)) return false;
        return Tags.HasAny(Slot.EncounterTags);
    }

    // Separate streams for the town draw and its buildings, both fixed by the Run seed and boundary.
    // 마을 추첨과 건물 추첨을 다른 흐름으로 두며 둘 다 Run 시드와 경계로 고정합니다.
    FRandomStream MakeStream(int32 Seed, int32 CombatIndex, uint32 Salt)
    {
        uint32 Value = static_cast<uint32>(Seed) ^ (Salt * static_cast<uint32>(CombatIndex + 101));
        Value ^= Value >> 15;
        Value *= 0x2c1b3c6du;
        Value ^= Value >> 12;
        return FRandomStream(static_cast<int32>(Value));
    }

    // Both boundaries of a PvE and PvP pair draw with the pair's first index.
    // PvE·PvP 한 쌍의 두 경계는 쌍의 첫 인덱스로 추첨합니다.
    int32 GetTownIndex(int32 CombatIndex)
    {
        return CombatIndex - CombatIndex % 2;
    }

    bool IsSameTown(const FRunTownDefinition& Town, const FRunEncounterProgress& Progress)
    {
        return Progress.TownId == Town.TownId && Progress.TownName.EqualTo(Town.TownName) && Progress.TownTag == Town.TownTag;
    }

    bool SameSlotTags(const FRunTownSlot& A, const FRunTownSlot& B)
    {
        return A.EncounterTags.GetGameplayTagArray() == B.EncounterTags.GetGameplayTagArray();
    }

    bool SelectTownOffers(TConstArrayView<FRunTownSlot> Slots, const FRunTargetState& State, int32 CombatIndex, TArray<FRunEncounterOffer>& OutOffers)
    {
        if (Slots.Num() != RunTownLayout::SlotCount && Slots.Num() != RunTownLayout::LegacySlotCount) return false;
        FRandomStream Random = MakeStream(State.EncounterSeed, CombatIndex, 0x7f4a7c15u);
        TArray<FRunEncounterOffer> Offers;
        Offers.Reserve(Slots.Num());
        for (const FRunTownSlot& Slot : Slots)
        {
            TArray<FGameplayTag> Groups;
            TArray<FGameplayTagWeightedCandidate> GroupCandidates;
            TArray<TArray<int32>> GroupEntries;
            for (int32 Index = 0; Index < State.EncounterPool.Num(); ++Index)
            {
                const FRunEncounterOffer& Offer = State.EncounterPool[Index];
                if (!IsEligible(Offer, State, Slot) || Offers.ContainsByPredicate([&Offer](const FRunEncounterOffer& Chosen) { return Chosen.EncounterId == Offer.EncounterId; })) continue;
                int32 GroupIndex = Groups.IndexOfByKey(Offer.SelectionGroupTag);
                if (GroupIndex == INDEX_NONE)
                {
                    GroupIndex = Groups.Add(Offer.SelectionGroupTag);
                    FGameplayTagWeightedCandidate& Group = GroupCandidates.AddDefaulted_GetRef();
                    Group.Tags.AddTag(Offer.SelectionGroupTag);
                    Group.BaseWeight = Offer.GroupWeight;
                    GroupEntries.AddDefaulted();
                }
                GroupEntries[GroupIndex].Add(Index);
            }
            TArray<int32> SelectedGroups;
            if (GroupCandidates.IsEmpty() || !GameplayTagCandidateSelection::Select(GroupCandidates, FGameplayTagQuery(), 1, false, Random, SelectedGroups)) return false;
            const TArray<int32>& Entries = GroupEntries[SelectedGroups[0]];
            TArray<FGameplayTagWeightedCandidate> Variants;
            for (const int32 Index : Entries)
            {
                FGameplayTagWeightedCandidate& Variant = Variants.AddDefaulted_GetRef();
                Variant.Tags.AddTag(State.EncounterPool[Index].GetResolvedTag());
                Variant.BaseWeight = State.EncounterPool[Index].VariantWeight;
            }
            TArray<int32> SelectedVariants;
            if (!GameplayTagCandidateSelection::Select(Variants, FGameplayTagQuery(), 1, false, Random, SelectedVariants)) return false;
            Offers.Add(State.EncounterPool[Entries[SelectedVariants[0]]]);
        }
        OutOffers = MoveTemp(Offers);
        return true;
    }
}

FGameplayTag RunTownLayout::GetBasicTownTag()
{
    return TAG_TownThemeBasic;
}

FGameplayTag RunTownLayout::GetHotSpringTownTag()
{
    return TAG_TownThemeSnow;
}

FGameplayTag RunTownLayout::GetVisitTag(int32 Visit)
{
    if (Visit < 1) return FGameplayTag();
    if (Visit == 1) return TAG_TownVisitStart;
    if (Visit < FirstMiddleVisit) return TAG_TownVisitEarly;
    if (Visit < FirstLateVisit) return TAG_TownVisitMiddle;
    return TAG_TownVisitLate;
}

const FGameplayTagContainer& RunTownLayout::GetVisitTags()
{
    static const FGameplayTagContainer Tags = FGameplayTagContainer::CreateFromArray(TArray<FGameplayTag>{TAG_TownVisitStart, TAG_TownVisitEarly, TAG_TownVisitMiddle, TAG_TownVisitLate});
    return Tags;
}

static bool ReadTownCsv(FString& CsvText, FText& OutError)
{
    if (ProjectACsv::LoadDataCatalog(TEXT("TOWNS.csv"), CsvText)) return true;
    OutError = NSLOCTEXT("RunTown", "MissingCsv", "마을 CSV를 읽을 수 없습니다.");
    return false;
}

static bool ParseTownDefinitions(FString CsvText, TArray<FRunTownDefinition>& OutTowns, FText& OutError)
{
    OutError = NSLOCTEXT("RunTown", "InvalidCsv", "마을 CSV의 열·식별자·태그·등장 구간·가중치 또는 건물 슬롯이 올바르지 않습니다.");
    const FCsvParser Parser(MoveTemp(CsvText));
    const FCsvParser::FRows& Rows = Parser.GetRows();
    const TCHAR* Headers[] =
    {
        TEXT("마을 ID"), TEXT("게임 내 이름"), TEXT("마을 태그"), TEXT("활성 여부"), TEXT("가중치"), TEXT("등장 구간 태그"),
        TEXT("슬롯 1"), TEXT("슬롯 2"), TEXT("슬롯 3"), TEXT("슬롯 4"), TEXT("슬롯 5"), TEXT("슬롯 6"), TEXT("슬롯 7"), TEXT("확인 사항")
    };
    if (Rows.Num() < 2 || Rows.Num() > 65 || !ProjectACsv::HasExactHeader(Rows, Headers)) return false;
    TArray<FRunTownDefinition> Towns;
    for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
    {
        const TArray<const TCHAR*>& Row = Rows[RowIndex];
        if (Row.Num() != UE_ARRAY_COUNT(Headers)) return false;
        const FString Enabled(Row[3]);
        if (Enabled != TEXT("0") && Enabled != TEXT("1")) return false;
        if (Enabled != TEXT("1")) continue;
        FRunTownDefinition Town;
        const FString Name = FString(Row[1]).TrimStartAndEnd();
        Town.TownId = FName(Row[0]);
        Town.TownName = FText::FromString(Name);
        Town.TownTag = FGameplayTag::RequestGameplayTag(FName(Row[2]), false);
        if (Town.TownId.IsNone() || Name.IsEmpty() || Name.Len() > 64
            || !Town.TownTag.IsValid() || Town.TownTag.ToString() != Row[2]
            || !ParseWeight(Row[4], Town.Weight) || !GameplayTagCandidateSelection::ParseTagList(Row[5], Town.VisitTags)) return false;
        for (int32 Slot = 0; Slot < RunTownLayout::SlotCount; ++Slot)
        {
            FGameplayTagContainer SlotTags;
            if (Row[6 + Slot][0] == TEXT('\0') || !GameplayTagCandidateSelection::ParseTagList(Row[6 + Slot], SlotTags)) return false;
            Town.Slots.AddDefaulted_GetRef().EncounterTags = MoveTemp(SlotTags);
        }
        Towns.Add(MoveTemp(Town));
    }
    // A new Run needs at least one enabled town; never fall back to the legacy corridor flow.
    // 새 Run에는 활성 마을이 하나 이상 필요하며 이전 통로 흐름으로 대체하지 않습니다.
    if (Towns.IsEmpty()) return false;
    OutTowns = MoveTemp(Towns);
    OutError = FText::GetEmpty();
    return true;
}

bool RunTownLayout::LoadDefinitions(TArray<FRunTownDefinition>& OutTowns, FText& OutError)
{
    FString CsvText;
    return ReadTownCsv(CsvText, OutError) && ParseTownDefinitions(MoveTemp(CsvText), OutTowns, OutError);
}

bool RunTownLayout::Load(FRunTargetState& State, FText& OutError)
{
    FString CsvText;
    return ReadTownCsv(CsvText, OutError) && LoadFromString(MoveTemp(CsvText), State, OutError);
}

bool RunTownLayout::LoadFromString(FString CsvText, FRunTargetState& State, FText& OutError)
{
    if (State.SchemaVersion != 1 || State.EncounterSelectionVersion != 1
        || State.IsTownRun())
    {
        OutError = FText::FromString(TEXT("마을 정보를 적용할 수 없는 런 상태입니다."));
        return false;
    }
    FRunTargetState Candidate = State;
    Candidate.TownSelectionVersion = 1;
    if (!ParseTownDefinitions(MoveTemp(CsvText), Candidate.Towns, OutError)) return false;
    if (!Validate(Candidate, OutError)) return false;
    State = MoveTemp(Candidate);
    OutError = FText::GetEmpty();
    return true;
}

bool RunTownLayout::Validate(const FRunTargetState& State, FText& OutError)
{
    OutError = NSLOCTEXT("RunTown", "InvalidState", "저장된 마을 정보 또는 건물 슬롯 후보가 올바르지 않습니다.");
    if (!State.IsTownRun()) return true;
    if (State.Towns.Num() > MaximumTowns || State.EncounterSelectionVersion != 1) return false;
    if (!FMath::IsWithinInclusive(State.TownSelectionVersion, 0, 2)) return false;
    if (State.TownSelectionVersion >= 1 && !HasVisitCoverage(State.Towns))
    {
        OutError = FText::FromString(TEXT("시작 마을은 한 곳이어야 하며 초반·중반·후반에 중복 없이 방문할 마을이 충분해야 합니다."));
        return false;
    }
    TSet<FName> Ids;
    TSet<FGameplayTag> Themes;
    TArray<TConstArrayView<FRunTownSlot>, TInlineAllocator<4>> ValidatedLayouts;
    for (const FRunTownDefinition& Town : State.Towns)
    {
        if (Town.TownId.IsNone() || Ids.Contains(Town.TownId) || Town.TownName.IsEmpty()
            || !Town.TownTag.IsValid() || Themes.Contains(Town.TownTag)
            || !FMath::IsFinite(Town.Weight) || Town.Weight <= 0.0f
            || (Town.Slots.Num() != SlotCount && Town.Slots.Num() != LegacySlotCount)) return false;
        if (State.TownSelectionVersion == 0 && !Town.VisitTags.IsEmpty()) return false;
        Ids.Add(Town.TownId);
        Themes.Add(Town.TownTag);
        for (const FRunTownSlot& Slot : Town.Slots) if (Slot.EncounterTags.IsEmpty()) return false;
        // The pool, seed and combat index are fixed for this check. Only the ordered slot tags can change the draw.
        // 이번 검증에서는 후보·시드·전투 번호가 고정되므로 슬롯별 태그와 순서가 같으면 추첨 결과도 같습니다.
        if (ValidatedLayouts.ContainsByPredicate([&Town](TConstArrayView<FRunTownSlot> Slots) { return Algo::Compare(Slots, Town.Slots, SameSlotTags); })) continue;
        TArray<FRunEncounterOffer> Offers;
        if (!SelectTownOffers(Town.Slots, State, 0, Offers)) return false;
        ValidatedLayouts.Emplace(Town.Slots);
    }
    OutError = FText::GetEmpty();
    return true;
}

static const FRunTownDefinition* ReplayTowns(const FRunTargetState& State, int32 CombatIndex, TArray<FGameplayTag>* OutTags)
{
    if (!State.IsTownRun() || CombatIndex < 0
        || CombatIndex >= State.GetRouteNodeCount()) return nullptr;
    if (!FMath::IsWithinInclusive(State.TownSelectionVersion, 0, 2)) return nullptr;
    TArray<FGameplayTagWeightedCandidate> Candidates;
    Candidates.Reserve(State.Towns.Num());
    for (const FRunTownDefinition& Town : State.Towns)
    {
        FGameplayTagWeightedCandidate& Candidate = Candidates.AddDefaulted_GetRef();
        Candidate.Tags.AddTag(Town.TownTag);
        Candidate.Tags.AppendTags(Town.VisitTags);
        Candidate.BaseWeight = Town.Weight;
    }
    // Replay the seeded prefix so quests, future previews and save checks agree without a mutable draw history.
    // 퀘스트·미리보기·저장 검증이 별도 추첨 이력 없이 일치하도록 시드로 앞 구간부터 재현합니다.
    const int32 TargetVisit = GetTownIndex(CombatIndex) / 2 + 1;
    const bool bPhased = State.TownSelectionVersion >= 1;
    const FRunTownDefinition* Previous = nullptr;
    FGameplayTag LastPhase;
    FGameplayTagQuery Query;
    TArray<int32> Selected;
    for (int32 Visit = bPhased ? 1 : TargetVisit; Visit <= TargetVisit; ++Visit)
    {
        FRandomStream Random = MakeStream(State.EncounterSeed, (Visit - 1) * 2, 0x51ed270bu);
        if (bPhased && LastPhase != RunTownLayout::GetVisitTag(Visit))
        {
            LastPhase = RunTownLayout::GetVisitTag(Visit);
            Query = FGameplayTagQuery::MakeQuery_MatchTag(LastPhase);
        }
        const bool bDraw = OutTags && Visit == TargetVisit;
        const int32 Limit = bDraw ? (Previous && Previous->TownTag == TAG_TownThemePirateHarbor ? 9 : 3) : 1;
        const auto Draw = [&]()
        {
            int32 Count = 0;
            for (const FGameplayTagWeightedCandidate& Candidate : Candidates)
            {
                if (Candidate.BaseWeight > 0.f
                    && (Query.IsEmpty() || Query.Matches(Candidate.Tags))) ++Count;
                if (Count == Limit) break;
            }
            return Count > 0 && GameplayTagCandidateSelection::Select(Candidates, Query, Count, false, Random, Selected);
        };
        if (!Draw())
        {
            // Visits added by bonus lives can exhaust the late towns. Refill that phase only.
            // 추가 목숨으로 늘어난 방문이 후반 후보를 소진하면 후반 마을만 다시 채웁니다.
            if (!bPhased || Visit <= FRunTargetState::MaxBaseTiers) return nullptr;
            for (int32 Index = 0; Index < Candidates.Num(); ++Index)
            {
                if (Query.Matches(Candidates[Index].Tags)) Candidates[Index].BaseWeight = State.Towns[Index].Weight;
            }
            if (!Draw()) return nullptr;
        }
        if (bDraw) for (int32 Index : Selected) OutTags->Add(State.Towns[Index].TownTag);
        int32 Chosen = Selected[0];
        if (State.TownSelectionVersion == 2 && State.Destinations.IsValidIndex(Visit - 2))
        {
            const FGameplayTag Tag = State.Destinations[Visit - 2].Selected;
            if (Tag.IsValid())
            {
                Chosen = State.Towns.IndexOfByPredicate([Tag](const FRunTownDefinition& Town) { return Town.TownTag == Tag; });
                if (Chosen == INDEX_NONE
                    || Candidates[Chosen].BaseWeight <= 0.f
                    || !Query.Matches(Candidates[Chosen].Tags)) return nullptr;
            }
        }
        Candidates[Chosen].BaseWeight = 0.0f;
        Previous = &State.Towns[Chosen];
    }
    return Previous;
}

const FRunTownDefinition* RunTownLayout::SelectTown(const FRunTargetState& State, int32 CombatIndex)
{
    return ReplayTowns(State, CombatIndex, nullptr);
}

bool RunTownLayout::DrawDestinations(const FRunTargetState& State, int32 CombatIndex, TArray<FGameplayTag>& OutTags)
{
    OutTags.Reset();
    if (State.TownSelectionVersion != 2
        || CombatIndex < 2
        || CombatIndex % 2 != 0) return false;
    return ReplayTowns(State, CombatIndex, &OutTags) != nullptr;
}

bool RunTownLayout::ValidateDestinations(const URunSaveGame& Save)
{
    const FRunTargetState& State = Save.TargetRun;
    const FRunQuestVoteState& Vote = State.DestinationVote;
    if (Vote.Decision.IsValid()) return false;
    if (State.TownSelectionVersion != 2) return State.Destinations.IsEmpty() && Vote.Votes.IsEmpty();
    const int32 Visited = Save.EncounterProgress.AfterCompletedNodeCount / 2;
    const bool bPending = State.IsChoosingTown();
    if (!State.IsTownRun() || State.Destinations.Num() != Visited + int32(bPending)) return false;
    for (int32 Index = 0; Index < State.Destinations.Num(); ++Index)
    {
        TArray<FGameplayTag> Expected;
        const FRunTownDestination& Destination = State.Destinations[Index];
        if (!DrawDestinations(State, 2 * (Index + 1), Expected) || Expected != Destination.Candidates) return false;
        if (Index < Visited && !Expected.Contains(Destination.Selected)) return false;
    }
    if (!bPending) return Vote.Votes.IsEmpty();
    if (Save.Phase != ERunPhase::Result
        || Save.CompletedNodes.Num() != (Visited + 1) * 2
        || Save.CompletedNodes.Num() >= Save.Nodes.Num()) return false;
    TArray<FRunAccountId> Voted;
    for (const FRunQuestVote& Ballot : Vote.Votes)
    {
        if (!State.Destinations.Last().Candidates.Contains(Ballot.Choice) || Voted.Contains(Ballot.AccountId)) return false;
        if (!Save.Identity.OriginalParticipants.ContainsByPredicate([&](const FRunParticipantData& Player) { return Player.AccountId == Ballot.AccountId; })) return false;
        if (!Save.Participation.HumanParticipants.IsEmpty() && !Save.Participation.HumanParticipants.Contains(Ballot.AccountId)) return false;
        Voted.Add(Ballot.AccountId);
    }
    const int32 Humans = Save.Participation.HumanParticipants.IsEmpty() ? Save.Identity.OriginalParticipants.Num() : Save.Participation.HumanParticipants.Num();
    return Voted.Num() < Humans;
}

bool RunTownLayout::SelectOffers(const FRunTargetState& State, int32 CombatIndex, TArray<FRunEncounterOffer>& OutOffers, FText& OutError)
{
    OutError = NSLOCTEXT("RunTown", "InvalidSelection", "마을 건물에 배치할 인카운터 후보가 부족합니다.");
    const FRunTownDefinition* Town = SelectTown(State, CombatIndex);
    if (!Town || !SelectTownOffers(Town->Slots, State, GetTownIndex(CombatIndex), OutOffers)) return false;
    OutError = FText::GetEmpty();
    return true;
}

bool RunTownLayout::ApplyVisit(const FRunTargetState& State, int32 CombatIndex, FRunEncounterProgress& Progress)
{
    const FRunTownDefinition* Town = SelectTown(State, CombatIndex);
    if (!Town) return false;
    // Shops keep the stock they showed while the party stays in one town; only arriving at a new town clears it.
    // 한 마을에 머무는 동안 상점은 보여 준 진열을 유지하며 새 마을에 도착할 때만 비웁니다.
    if (CombatIndex == GetTownIndex(CombatIndex) || !IsSameTown(*Town, Progress)) Progress.TownStocks.Reset();
    Progress.TownId = Town->TownId;
    Progress.TownName = Town->TownName;
    Progress.TownTag = Town->TownTag;
    return true;
}

bool RunTownLayout::MatchesVisit(const FRunTargetState& State, int32 CombatIndex, const FRunEncounterProgress& Progress)
{
    const FRunTownDefinition* Town = SelectTown(State, CombatIndex);
    return Town && IsSameTown(*Town, Progress);
}
