#include "Game/Run/RunTownLayout.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NativeGameplayTags.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/GameplayTagCandidateSelection.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownThemeBasic, "Town.Theme.Basic");

namespace
{
    bool ParseAnyTags(const TCHAR* Text, FGameplayTagContainer& OutTags)
    {
        const FString Value(Text);
        if (Value.IsEmpty() || Value.Len() > 1024) return false;
        TArray<FString> Names;
        Value.ParseIntoArray(Names, TEXT("|"), false);
        for (const FString& Name : Names)
        {
            const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(Name), false);
            if (!Tag.IsValid() || Tag.ToString() != Name || OutTags.HasTagExact(Tag)) return false;
            OutTags.AddTag(Tag);
        }
        return true;
    }

    bool IsEligible(const FRunEncounterOffer& Offer, const FRunTargetState& State, const FRunTownSlot& Slot)
    {
        if (Offer.GroupWeight <= 0.0f || Offer.VariantWeight <= 0.0f || !Offer.IsSupportedEncounter()) return false;
        FGameplayTagContainer Tags(Offer.GetResolvedTag());
        if (Offer.SelectionGroupTag.IsValid()) Tags.AddTag(Offer.SelectionGroupTag);
        if (!State.EncounterQuery.IsEmpty() && !State.EncounterQuery.Matches(Tags)) return false;
        return Tags.HasAny(Slot.EncounterTags);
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
    OutError = NSLOCTEXT("RunTown", "InvalidCsv", "마을 CSV의 열·식별자·태그·가중치 또는 건물 슬롯이 올바르지 않습니다.");
    if (State.SchemaVersion != 1 || State.EncounterSelectionVersion != 1 || State.IsTownRun()) return false;
    const FCsvParser Parser(MoveTemp(CsvText));
    const FCsvParser::FRows& Rows = Parser.GetRows();
    const TCHAR* Headers[] = {TEXT("마을 ID"), TEXT("게임 내 이름"), TEXT("마을 태그"), TEXT("활성 여부"), TEXT("가중치"), TEXT("슬롯 1"), TEXT("슬롯 2"), TEXT("슬롯 3"), TEXT("확인 사항")};
    if (Rows.Num() < 2 || Rows.Num() > 65 || Rows[0].Num() != UE_ARRAY_COUNT(Headers)) return false;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Headers); ++Index) if (FCString::Strcmp(Rows[0][Index], Headers[Index]) != 0) return false;
    // Only the first active town is frozen until town appearance weights and repetition are decided.
    // 마을 등장 가중치와 중복 규칙이 정해지기 전까지 첫 번째 활성 마을만 고정합니다.
    for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
    {
        const TArray<const TCHAR*>& Row = Rows[RowIndex];
        if (Row.Num() != UE_ARRAY_COUNT(Headers)) return false;
        const FString Enabled(Row[3]);
        if (Enabled != TEXT("0") && Enabled != TEXT("1")) return false;
        if (Enabled != TEXT("1")) continue;
        const FString Name = FString(Row[1]).TrimStartAndEnd();
        const FGameplayTag TownTag = FGameplayTag::RequestGameplayTag(FName(Row[2]), false);
        if (FName(Row[0]).IsNone() || Name.IsEmpty() || Name.Len() > 64 || !TownTag.IsValid()) return false;
        FRunTargetState Candidate = State;
        Candidate.TownId = FName(Row[0]);
        Candidate.TownName = FText::FromString(Name);
        for (int32 Slot = 0; Slot < SlotCount; ++Slot)
        {
            FRunTownSlot& TownSlot = Candidate.TownSlots.AddDefaulted_GetRef();
            if (!ParseAnyTags(Row[5 + Slot], TownSlot.EncounterTags)) return false;
        }
        if (!Validate(Candidate, OutError)) return false;
        State = MoveTemp(Candidate);
        OutError = FText::GetEmpty();
        return true;
    }
    return false;
}

bool RunTownLayout::Validate(const FRunTargetState& State, FText& OutError)
{
    OutError = NSLOCTEXT("RunTown", "InvalidState", "저장된 마을 정보 또는 건물 슬롯 후보가 올바르지 않습니다.");
    if (!State.IsTownRun()) return State.TownId.IsNone() && State.TownName.IsEmpty();
    if (State.TownId.IsNone() || State.TownName.IsEmpty() || State.TownSlots.Num() != SlotCount || State.EncounterSelectionVersion != 1) return false;
    // Every slot must be fillable without repeating an encounter at the first boundary.
    // 첫 경계에서 인카운터를 반복하지 않고 모든 슬롯을 채울 수 있어야 합니다.
    TArray<FRunEncounterOffer> Offers;
    FText SelectionError;
    if (!SelectOffers(State, 0, Offers, SelectionError)) return false;
    OutError = FText::GetEmpty();
    return true;
}

bool RunTownLayout::SelectOffers(const FRunTargetState& State, int32 CombatIndex, TArray<FRunEncounterOffer>& OutOffers, FText& OutError)
{
    OutError = NSLOCTEXT("RunTown", "InvalidSelection", "마을 건물에 배치할 인카운터 후보가 부족합니다.");
    if (!State.IsTownRun() || State.TownSlots.Num() != SlotCount || CombatIndex < 0 || CombatIndex >= 20) return false;
    // Mix the frozen Run seed with the boundary using a stream separate from corridor visits.
    // 통로 방문과 다른 흐름으로 저장된 Run 시드와 전투 경계를 결합합니다.
    uint32 Seed = static_cast<uint32>(State.EncounterSeed) ^ (0x7f4a7c15u * static_cast<uint32>(CombatIndex + 101));
    Seed ^= Seed >> 15;
    Seed *= 0x2c1b3c6du;
    Seed ^= Seed >> 12;
    FRandomStream Random(static_cast<int32>(Seed));
    TArray<FRunEncounterOffer> Offers;
    for (const FRunTownSlot& Slot : State.TownSlots)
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
