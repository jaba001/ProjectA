#include "Game/Run/RunTownLayout.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NativeGameplayTags.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/GameplayTagCandidateSelection.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownThemeBasic, "Town.Theme.Basic");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownThemeSnow, "Town.Theme.Snow");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownThemeVolcano, "Town.Theme.Volcano");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownItem, "Item");

namespace
{
    bool ParseTags(const TCHAR* Text, TArray<FGameplayTag>& OutTags, bool bAllowEmpty)
    {
        const FString Value(Text);
        if (Value.IsEmpty()) return bAllowEmpty;
        if (Value.Len() > 1024) return false;
        TArray<FString> Names;
        Value.ParseIntoArray(Names, TEXT("|"), false);
        for (const FString& Name : Names)
        {
            const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(Name), false);
            if (!Tag.IsValid() || Tag.ToString() != Name || OutTags.Contains(Tag)) return false;
            OutTags.Add(Tag);
        }
        return true;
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

    bool IsSameTown(const FRunTownDefinition& Town, const FRunEncounterProgress& Progress)
    {
        return Progress.TownId == Town.TownId && Progress.TownName.EqualTo(Town.TownName) && Progress.TownTag == Town.TownTag && Progress.TownShopCategories == Town.ShopCategories;
    }
}

FGameplayTag RunTownLayout::GetBasicTownTag()
{
    return TAG_TownThemeBasic;
}

bool RunTownLayout::Load(FRunTargetState& State, FText& OutError)
{
    FString CsvText;
    if (!FFileHelper::LoadFileToString(CsvText, *FPaths::Combine(FPaths::ProjectDir(), TEXT("DataCatalogs/TOWNS.csv"))))
    {
        OutError = NSLOCTEXT("RunTown", "MissingCsv", "마을 CSV를 읽을 수 없습니다.");
        return false;
    }
    return LoadFromString(MoveTemp(CsvText), State, OutError);
}

bool RunTownLayout::LoadFromString(FString CsvText, FRunTargetState& State, FText& OutError)
{
    OutError = NSLOCTEXT("RunTown", "InvalidCsv", "마을 CSV의 열·식별자·태그·가중치·건물 슬롯 또는 상점 분류가 올바르지 않습니다.");
    if (State.SchemaVersion != 1 || State.EncounterSelectionVersion != 1 || State.IsTownRun()) return false;
    const FCsvParser Parser(MoveTemp(CsvText));
    const FCsvParser::FRows& Rows = Parser.GetRows();
    const TCHAR* Headers[] = {TEXT("마을 ID"), TEXT("게임 내 이름"), TEXT("마을 태그"), TEXT("활성 여부"), TEXT("가중치"), TEXT("슬롯 1"), TEXT("슬롯 2"), TEXT("슬롯 3"), TEXT("기본 상점 분류"), TEXT("확인 사항")};
    if (Rows.Num() < 2 || Rows.Num() > 65 || Rows[0].Num() != UE_ARRAY_COUNT(Headers)) return false;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Headers); ++Index) if (FCString::Strcmp(Rows[0][Index], Headers[Index]) != 0) return false;
    FRunTargetState Candidate = State;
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
        if (Town.TownId.IsNone() || Name.IsEmpty() || Name.Len() > 64 || !Town.TownTag.IsValid() || Town.TownTag.ToString() != Row[2] || !ParseWeight(Row[4], Town.Weight)) return false;
        for (int32 Slot = 0; Slot < SlotCount; ++Slot)
        {
            TArray<FGameplayTag> SlotTags;
            if (!ParseTags(Row[5 + Slot], SlotTags, false)) return false;
            Town.Slots.AddDefaulted_GetRef().EncounterTags = FGameplayTagContainer::CreateFromArray(SlotTags);
        }
        if (!ParseTags(Row[8], Town.ShopCategories, true)) return false;
        Candidate.Towns.Add(MoveTemp(Town));
    }
    if (!Validate(Candidate, OutError)) return false;
    State = MoveTemp(Candidate);
    OutError = FText::GetEmpty();
    return true;
}

bool RunTownLayout::Validate(const FRunTargetState& State, FText& OutError)
{
    OutError = NSLOCTEXT("RunTown", "InvalidState", "저장된 마을 정보·건물 슬롯 후보 또는 상점 분류가 올바르지 않습니다.");
    if (!State.IsTownRun()) return true;
    if (State.Towns.Num() > MaximumTowns || State.EncounterSelectionVersion != 1) return false;
    TSet<FName> Ids;
    TSet<FGameplayTag> Themes;
    for (const FRunTownDefinition& Town : State.Towns)
    {
        if (Town.TownId.IsNone() || Ids.Contains(Town.TownId) || Town.TownName.IsEmpty() || !Town.TownTag.IsValid() || Themes.Contains(Town.TownTag) || !FMath::IsFinite(Town.Weight) || Town.Weight <= 0.0f || Town.Slots.Num() != SlotCount || Town.ShopCategories.Num() > MaximumCategories) return false;
        Ids.Add(Town.TownId);
        Themes.Add(Town.TownTag);
        for (const FRunTownSlot& Slot : Town.Slots) if (Slot.EncounterTags.IsEmpty()) return false;
        for (const FGameplayTag Category : Town.ShopCategories) if (!Category.MatchesTag(TAG_TownItem) || Town.ShopCategories.FilterByPredicate([Category](FGameplayTag Other) { return Other == Category; }).Num() != 1) return false;
        // Every town must fill all of its slots without repeating an encounter.
        // 모든 마을은 인카운터를 반복하지 않고 슬롯을 전부 채울 수 있어야 합니다.
        FRunTargetState Single = State;
        Single.Towns = {Town};
        TArray<FRunEncounterOffer> Offers;
        FText SelectionError;
        if (!SelectOffers(Single, 0, Offers, SelectionError)) return false;
    }
    OutError = FText::GetEmpty();
    return true;
}

const FRunTownDefinition* RunTownLayout::SelectTown(const FRunTargetState& State, int32 CombatIndex)
{
    if (!State.IsTownRun() || CombatIndex < 0 || CombatIndex >= 20) return nullptr;
    if (State.Towns.Num() == 1) return &State.Towns[0];
    TArray<FGameplayTagWeightedCandidate> Candidates;
    for (const FRunTownDefinition& Town : State.Towns)
    {
        FGameplayTagWeightedCandidate& Candidate = Candidates.AddDefaulted_GetRef();
        Candidate.Tags.AddTag(Town.TownTag);
        Candidate.BaseWeight = Town.Weight;
    }
    FRandomStream Random = MakeStream(State.EncounterSeed, CombatIndex, 0x51ed270bu);
    TArray<int32> Selected;
    if (!GameplayTagCandidateSelection::Select(Candidates, FGameplayTagQuery(), 1, false, Random, Selected) || !State.Towns.IsValidIndex(Selected[0])) return nullptr;
    return &State.Towns[Selected[0]];
}

bool RunTownLayout::SelectOffers(const FRunTargetState& State, int32 CombatIndex, TArray<FRunEncounterOffer>& OutOffers, FText& OutError)
{
    OutError = NSLOCTEXT("RunTown", "InvalidSelection", "마을 건물에 배치할 인카운터 후보가 부족합니다.");
    const FRunTownDefinition* Town = SelectTown(State, CombatIndex);
    if (!Town || Town->Slots.Num() != SlotCount) return false;
    FRandomStream Random = MakeStream(State.EncounterSeed, CombatIndex, 0x7f4a7c15u);
    TArray<FRunEncounterOffer> Offers;
    for (const FRunTownSlot& Slot : Town->Slots)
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
    OutError = FText::GetEmpty();
    return true;
}

bool RunTownLayout::ApplyVisit(const FRunTargetState& State, int32 CombatIndex, FRunEncounterProgress& Progress)
{
    const FRunTownDefinition* Town = SelectTown(State, CombatIndex);
    if (!Town) return false;
    Progress.TownId = Town->TownId;
    Progress.TownName = Town->TownName;
    Progress.TownTag = Town->TownTag;
    Progress.TownShopCategories = Town->ShopCategories;
    Progress.ActiveShopCategory = FGameplayTag();
    Progress.TownStocks.Reset();
    return true;
}

bool RunTownLayout::MatchesVisit(const FRunTargetState& State, int32 CombatIndex, const FRunEncounterProgress& Progress)
{
    const FRunTownDefinition* Town = SelectTown(State, CombatIndex);
    return Town && IsSameTown(*Town, Progress);
}

void RunTownLayout::ResolveShopProfile(const FRunEncounterOffer& Offer, FGameplayTag Category, FGameplayTagQuery& OutQuery, int32& OutStockPolicyVersion)
{
    if (Category.IsValid())
    {
        OutQuery = FGameplayTagQuery::MakeQuery_MatchTag(Category);
        OutStockPolicyVersion = 1;
        return;
    }
    OutQuery = Offer.ItemQuery;
    OutStockPolicyVersion = Offer.ItemStockPolicyVersion;
}

bool RunTownLayout::IsAllowedShopProfile(const FRunTargetState& State, const FRunEncounterOffer& Offer, const FGameplayTagQuery& Query, int32 StockPolicyVersion)
{
    if (Offer.ItemStockPolicyVersion == StockPolicyVersion && FGameplayTagQuery::StaticStruct()->CompareScriptStruct(&Offer.ItemQuery, &Query, 0)) return true;
    if (!State.IsTownRun() || Offer.GetResolvedTag() != FRunEncounterOffer::GetBasicItemShopTag() || StockPolicyVersion != 1) return false;
    for (const FRunTownDefinition& Town : State.Towns)
    {
        for (const FGameplayTag Category : Town.ShopCategories)
        {
            const FGameplayTagQuery Expected = FGameplayTagQuery::MakeQuery_MatchTag(Category);
            if (FGameplayTagQuery::StaticStruct()->CompareScriptStruct(&Expected, &Query, 0)) return true;
        }
    }
    return false;
}
