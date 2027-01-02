#include "Game/Run/RunItemRarityProbabilities.h"

#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownShops.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"
#include "Types/ProjectATextValidation.h"

namespace
{
    constexpr int32 SupportedRarityCount = 5;
    constexpr int32 TotalBasisPoints = 10000;

    bool MatchesShopProfile(const FRunItemDefinition& Item, const FGameplayTagContainer& Tags, const FGameplayTagQuery& Query, bool bRequireEquipment)
    {
        if (!Query.IsEmpty() && !Query.Matches(Tags)) return false;
        return !bRequireEquipment || URunEquipmentCatalog::Get().ResolveProfile(Item) != nullptr;
    }

    // Share eligibility between selection, specialized stock size and frozen-stock validation.
    // 추첨·전문 상점 상품 수·저장된 진열 검증에서 같은 적격 조건을 사용합니다.
    bool GatherEligible(const TArray<FRunItemDefinition>& Catalog, const FRunItemRarityProbabilityState& State, const FGameplayTagQuery& Query,
        FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules, bool bRequireEquipment,
        TFunctionRef<void(int32, int32, FGameplayTagWeightedCandidate&&)> Add, FGameplayTag TownTag,
        RunItemShopCatalog::FCatalogIndex* OutIndex = nullptr, TConstArrayView<FRunItemShopOffer> SavedOffers = {},
        RunItemRarityProbabilities::EStockSource Source = RunItemRarityProbabilities::EStockSource::Regular)
    {
        if (!RunItemRarityProbabilities::Validate(State, OutError) || (WeaponSkillRules && !RunWeaponSkillRules::Validate(*WeaponSkillRules, OutError))) return false;
        OutError = NSLOCTEXT("ItemRarityProbabilities", "InvalidCatalog", "등급별 추첨에는 유효한 원본 아이템 카탈로그와 양수 선택 개수가 필요합니다.");
        if (Catalog.IsEmpty()) return false;
        RunItemShopCatalog::FCatalogIndex ItemIndex(Catalog.Num());
        for (int32 Index = 0; Index < Catalog.Num(); ++Index)
        {
            const FRunItemDefinition& Item = Catalog[Index];
            if (!RunItemShopCatalog::ValidateItem(Item) || Item.GenerationVersion != 0) return false;
            if (!ItemIndex.Add(Item, Index)) return false;
            const int32 Grade = State.Entries.IndexOfByPredicate([&Item](const FRunItemRarityProbability& Entry) { return Entry.RarityTag == Item.CatalogRarityTag; });
            if (State.SchemaVersion == 1 && Grade == INDEX_NONE) return false;
            if (Grade != INDEX_NONE && State.Entries[Grade].ProbabilityBasisPoints == 0) continue;
            if (RunItemShopCatalog::MatchesStockSource(Item, TownTag) != (Source == RunItemRarityProbabilities::EStockSource::Regular)) continue;
            // Only an existing offer can count a suspended item towards the saved shop's size.
            // 추첨 보류 장비는 판매 여부와 무관하게 저장된 진열에 있을 때만 해당 상점의 수량에 포함합니다.
            if (Item.Tags.HasTagExact(RunItemCatalog::GetDrawSuspendedTag())
                && !SavedOffers.ContainsByPredicate([&Item](const FRunItemShopOffer& Offer) { return RunItemShopCatalog::IsSameCatalogItem(Item, Offer.Item); })) continue;
            FGameplayTagWeightedCandidate Candidate;
            Candidate.Tags = Item.Tags;
            if (Grade != INDEX_NONE) Candidate.Tags.AddTag(Item.CatalogRarityTag);
            if (!MatchesShopProfile(Item, Candidate.Tags, Query, bRequireEquipment)) continue;
            if (WeaponSkillRules && WeaponSkillRules->SchemaVersion == 1
                && !RunWeaponSkillRules::CanGenerate(Item, *WeaponSkillRules)) continue;
            Add(Index, Grade, MoveTemp(Candidate));
        }
        if (OutIndex) *OutIndex = MoveTemp(ItemIndex);
        OutError = FText::GetEmpty();
        return true;
    }
}

// Parse two decimal places as integer basis points, without floating-point rounding or exponent syntax.
// 부동소수점 반올림이나 지수 표기 없이 소수 둘째 자리까지 정수 기준점으로 해석합니다.
bool RunItemRarityProbabilities::ParseProbability(const TCHAR* Text, int32& OutBasisPoints)
{
    const FString Value = FString(Text).TrimStartAndEnd();
    if (Value.IsEmpty()) return false;
    int32 Whole = 0;
    int32 Fraction = 0;
    int32 FractionDigits = 0;
    bool bDecimal = false;
    for (int32 Index = 0; Index < Value.Len(); ++Index)
    {
        const TCHAR Character = Value[Index];
        if (Character == TEXT('.'))
        {
            if (bDecimal || Index == 0 || Index == Value.Len() - 1) return false;
            bDecimal = true;
            continue;
        }
        if (Character < TEXT('0') || Character > TEXT('9')) return false;
        const int32 Digit = Character - TEXT('0');
        if (bDecimal)
        {
            if (++FractionDigits > 2) return false;
            Fraction = Fraction * 10 + Digit;
        }
        else
        {
            if (Whole > 10 || (Whole == 10 && Digit > 0)) return false;
            Whole = Whole * 10 + Digit;
        }
    }
    if (FractionDigits == 1) Fraction *= 10;
    const int32 ParsedBasisPoints = Whole * 100 + Fraction;
    if (ParsedBasisPoints > TotalBasisPoints) return false;
    OutBasisPoints = ParsedBasisPoints;
    return true;
}

bool RunItemRarityProbabilities::Load(FRunItemRarityProbabilityState& OutState, FText& OutError)
{
    FString CsvText;
    if (!ProjectACsv::LoadDataCatalog(TEXT("ITEM_RARITY_PROBABILITIES.csv"), CsvText))
    {
        OutError = NSLOCTEXT("ItemRarityProbabilities", "MissingCsv", "아이템 등급 확률 CSV를 읽을 수 없습니다.");
        return false;
    }
    return LoadFromString(MoveTemp(CsvText), OutState, OutError);
}

bool RunItemRarityProbabilities::LoadFromString(FString CsvText, FRunItemRarityProbabilityState& OutState, FText& OutError)
{
    OutError = NSLOCTEXT("ItemRarityProbabilities", "InvalidCsv", "아이템 등급 확률 CSV의 열·5개 등급·태그·적용 범위·비고 또는 확률이 올바르지 않습니다.");
    const FCsvParser Parser(MoveTemp(CsvText));
    const FCsvParser::FRows& Rows = Parser.GetRows();
    const TCHAR* Headers[] = {TEXT("등급"), TEXT("등급 태그"), TEXT("확률(%)"), TEXT("적용 범위"), TEXT("비고")};
    if (Rows.Num() != SupportedRarityCount + 1 || !ProjectACsv::HasExactHeader(Rows, Headers)) return false;

    FRunItemRarityProbabilityState State;
    State.SchemaVersion = 1;
    for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
    {
        const TArray<const TCHAR*>& Row = Rows[RowIndex];
        if (Row.Num() != UE_ARRAY_COUNT(Headers)) return false;
        const FGameplayTag Tag = RunItemShopCatalog::ResolveRarityTag(Row[0]);
        const FString Scope(Row[3]);
        if (!Tag.IsValid() || Tag.ToString() != Row[1] || (Scope != TEXT("아이템상점") && Scope != TEXT("아이템상점·전투보상")) || !ProjectATextValidation::IsPrintableText(Row[4], 256)) return false;
        FRunItemRarityProbability Entry;
        Entry.RarityTag = Tag;
        if (!ParseProbability(Row[2], Entry.ProbabilityBasisPoints)) return false;
        State.Entries.Add(Entry);
    }
    if (!Validate(State, OutError)) return false;
    OutState = MoveTemp(State);
    OutError = FText::GetEmpty();
    return true;
}

bool RunItemRarityProbabilities::Validate(const FRunItemRarityProbabilityState& State, FText& OutError)
{
    OutError = NSLOCTEXT("ItemRarityProbabilities", "InvalidState", "저장된 아이템 등급 확률의 버전·5개 등급 또는 100% 합계가 올바르지 않습니다.");
    if (State.SchemaVersion == 0)
    {
        if (!State.Entries.IsEmpty()) return false;
        OutError = FText::GetEmpty();
        return true;
    }
    if (State.SchemaVersion != 1 || State.Entries.Num() != SupportedRarityCount) return false;
    TSet<FGameplayTag> Tags;
    int32 Total = 0;
    for (const FRunItemRarityProbability& Entry : State.Entries)
    {
        if (!RunItemShopCatalog::IsSupportedRarityTag(Entry.RarityTag) || Tags.Contains(Entry.RarityTag) || Entry.ProbabilityBasisPoints < 0 || Entry.ProbabilityBasisPoints > TotalBasisPoints) return false;
        Tags.Add(Entry.RarityTag);
        Total += Entry.ProbabilityBasisPoints;
    }
    if (Total != TotalBasisPoints) return false;
    OutError = FText::GetEmpty();
    return true;
}

bool RunItemRarityProbabilities::LoadTownRarities(TArray<FRunTownShopRarity>& OutRarities, FText& OutError)
{
    OutError = FText::FromString(TEXT("마을 상점의 방문 구간과 등급별 확률표를 확인하세요."));
    FString CsvText;
    if (!ProjectACsv::LoadDataCatalog(TEXT("TOWN_SHOP_RARITIES.csv"), CsvText)) return false;
    const FCsvParser Parser(MoveTemp(CsvText));
    const FCsvParser::FRows& Rows = Parser.GetRows();
    if (Rows.IsEmpty() || Rows[0].Num() != SupportedRarityCount + 1
        || FString(Rows[0][0]) != TEXT("등장 구간 태그")) return false;
    TArray<FRunTownShopRarity> Rarities;
    for (int32 Index = 1; Index < Rows.Num(); ++Index)
    {
        const TArray<const TCHAR*>& Row = Rows[Index];
        if (Row.Num() != Rows[0].Num()) return false;
        FRunTownShopRarity& Phase = Rarities.AddDefaulted_GetRef();
        Phase.VisitTag = FGameplayTag::RequestGameplayTag(FName(Row[0]), false);
        Phase.Probabilities.SchemaVersion = 1;
        for (int32 Column = 1; Column < Row.Num(); ++Column)
        {
            FRunItemRarityProbability& Entry = Phase.Probabilities.Entries.AddDefaulted_GetRef();
            Entry.RarityTag = FGameplayTag::RequestGameplayTag(FName(Rows[0][Column]), false);
            if (!ParseProbability(Row[Column], Entry.ProbabilityBasisPoints)) return false;
        }
    }
    if (!ValidateTownRarities(Rarities, OutError)) return false;
    OutRarities = MoveTemp(Rarities);
    return true;
}

bool RunItemRarityProbabilities::ValidateTownRarities(const TArray<FRunTownShopRarity>& Rarities, FText& OutError)
{
    OutError = FText::FromString(TEXT("마을 상점의 방문 구간이 누락되거나 중복되었거나 판매 등급이 잘못되었습니다."));
    FGameplayTagContainer Remaining = RunTownLayout::GetVisitTags();
    const FGameplayTag Orange = RunItemShopCatalog::ResolveRarityTag(TEXT("주황색"));
    for (const FRunTownShopRarity& Phase : Rarities)
    {
        if (!Remaining.RemoveTag(Phase.VisitTag) || Phase.Probabilities.SchemaVersion != 1) return false;
        FText Error;
        if (!Validate(Phase.Probabilities, Error) || AllowsRarity(Phase.Probabilities, Orange)) return false;
    }
    if (!Remaining.IsEmpty()) return false;
    OutError = FText::GetEmpty();
    return true;
}

const FRunItemRarityProbabilityState* RunItemRarityProbabilities::FindStockProbabilities(const FRunItemShopState& Shop, FGameplayTag VisitTag, FGameplayTag TownTag)
{
    if (!VisitTag.IsValid()) return &Shop.RarityProbabilities;
    // A town with its own grades replaces the table of the visited zone.
    // 자체 등급 확률이 있는 마을은 방문 구간의 표를 대신합니다.
    const RunTownShops::FRule& Rule = RunTownShops::Find(TownTag);
    if (Rule.Rarities.SchemaVersion == 1) return &Rule.Rarities;
    const FRunTownShopRarity* Phase = Shop.TownRarities.FindByPredicate([VisitTag](const FRunTownShopRarity& Row) { return Row.VisitTag == VisitTag; });
    return Phase ? &Phase->Probabilities : nullptr;
}

bool RunItemRarityProbabilities::AllowsRarity(const FRunItemRarityProbabilityState& State, FGameplayTag RarityTag)
{
    return State.SchemaVersion == 0 || State.Entries.ContainsByPredicate([RarityTag](const FRunItemRarityProbability& Entry)
    {
        return Entry.RarityTag == RarityTag && Entry.ProbabilityBasisPoints > 0;
    });
}

bool RunItemRarityProbabilities::GetEligibleShopTags(const FRunItemShopState& Shop, TArray<FGameplayTagContainer>& OutTags, FText& OutError,
    const FRunWeaponSkillRulesState* WeaponSkillRules, TArray<int32>* OutActiveIndices, RunItemShopCatalog::FCatalogIndex* OutIndex)
{
    // Keep one entry per eligible item, including equal tag sets, to preserve stock capacity.
    // 같은 태그 조합의 상품도 진열 가능 수량에 각각 포함되도록 상품 단위로 유지합니다.
    const FRunItemRarityProbabilityState* Probabilities = FindStockProbabilities(Shop, Shop.ActiveVisitTag, Shop.ActiveTownTag);
    if (!Probabilities) return false;
    TArray<FGameplayTagContainer> Tags;
    Tags.Reserve(Shop.Catalog.Num());
    TArray<int32> ActiveIndices;
    const auto Add = [&](int32 Index, int32, FGameplayTagWeightedCandidate&& Candidate)
    {
        const FRunItemDefinition& Item = Shop.Catalog[Index];
        if (OutActiveIndices && MatchesShopProfile(Item, Candidate.Tags, Shop.ActiveItemQuery, Shop.EquipmentSelectionVersion == 1)) ActiveIndices.Add(Index);
        // Other shops must be viable without relying on this town's specialties.
        // 다른 상점의 최소 진열 수는 이 마을의 특산품 없이도 충족해야 합니다.
        if (RunItemShopCatalog::MatchesStockSource(Item)) Tags.Add(MoveTemp(Candidate.Tags));
    };
    if (!GatherEligible(Shop.Catalog, *Probabilities, FGameplayTagQuery(), OutError, WeaponSkillRules, false, Add, Shop.GetSpecialtyTown(), OutIndex, Shop.Offers)) return false;
    if (OutActiveIndices) *OutActiveIndices = MoveTemp(ActiveIndices);
    OutTags = MoveTemp(Tags);
    return true;
}

bool RunItemRarityProbabilities::GetEligibleIndices(const TArray<FRunItemDefinition>& Catalog, const FRunItemRarityProbabilityState& State, const FGameplayTagQuery& Query,
    TArray<int32>& OutIndices, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules, bool bRequireEquipment,
    RunItemShopCatalog::FCatalogIndex* OutIndex, TConstArrayView<FRunItemShopOffer> SavedOffers, FGameplayTag TownTag)
{
    TArray<int32> EligibleIndices;
    EligibleIndices.Reserve(Catalog.Num());
    const auto Add = [&EligibleIndices](int32 Index, int32, FGameplayTagWeightedCandidate&&)
    {
        EligibleIndices.Add(Index);
    };
    if (!GatherEligible(Catalog, State, Query, OutError, WeaponSkillRules, bRequireEquipment, Add, TownTag, OutIndex, SavedOffers)) return false;
    OutIndices = MoveTemp(EligibleIndices);
    return true;
}

bool RunItemRarityProbabilities::FSelectionPool::Prepare(const TArray<FRunItemDefinition>& Catalog, const FRunItemRarityProbabilityState& State, const FGameplayTagQuery& Query,
    FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules, bool bRequireEquipment, FGameplayTag TownTag, EStockSource Source)
{
    EligibleCount = 0;
    Rarities.Reset();
    Groups.Reset();
    Groups.SetNum(State.SchemaVersion == 1 ? SupportedRarityCount : 1);
    const auto Add = [this](int32 Index, int32 Grade, FGameplayTagWeightedCandidate&& Candidate)
    {
        FGroup& Group = Groups[Grade == INDEX_NONE ? 0 : Grade];
        Group.CatalogIndices.Add(Index);
        Group.Items.Add(MoveTemp(Candidate));
        ++EligibleCount;
    };
    if (!GatherEligible(Catalog, State, Query, OutError, WeaponSkillRules, bRequireEquipment, Add, TownTag, nullptr, {}, Source))
    {
        EligibleCount = 0;
        return false;
    }
    for (int32 Grade = 0; Grade < State.Entries.Num(); ++Grade)
    {
        FGameplayTagWeightedCandidate& Rarity = Rarities.AddDefaulted_GetRef();
        Rarity.Tags.AddTag(State.Entries[Grade].RarityTag);
        Rarity.BaseWeight = Groups[Grade].Items.IsEmpty() ? 0.0f : State.Entries[Grade].ProbabilityBasisPoints;
    }
    return true;
}

bool RunItemRarityProbabilities::FSelectionPool::Draw(int32 Count, bool bAllowDuplicates, FRandomStream& Random, TArray<int32>& OutIndices, FText& OutError) &&
{
    OutError = FText::FromString(TEXT("태그·등급 확률·스킬 조건을 만족하는 아이템 후보가 부족합니다."));
    if (Count <= 0 || EligibleCount == 0
        || (!bAllowDuplicates && EligibleCount < Count)) return false;
    EligibleCount = 0;
    FRandomStream SelectionRandom = Random;
    TArray<int32> SelectedIndices;
    SelectedIndices.Reserve(Count);
    const FGameplayTagQuery AlreadyFiltered;
    if (Rarities.IsEmpty())
    {
        const FGroup& Group = Groups[0];
        TArray<int32> Positions;
        if (!GameplayTagCandidateSelection::Select(Group.Items, AlreadyFiltered, Count, bAllowDuplicates, SelectionRandom, Positions)) return false;
        for (int32 Position : Positions) SelectedIndices.Add(Group.CatalogIndices[Position]);
    }
    else
    {
        for (int32 Selection = 0; Selection < Count; ++Selection)
        {
            TArray<int32> SelectedRarity;
            if (!GameplayTagCandidateSelection::Select(Rarities, AlreadyFiltered, 1, false, SelectionRandom, SelectedRarity)) return false;
            const int32 Grade = SelectedRarity[0];
            FGroup& Group = Groups[Grade];
            TArray<int32> SelectedItem;
            if (!GameplayTagCandidateSelection::Select(Group.Items, AlreadyFiltered, 1, false, SelectionRandom, SelectedItem)) return false;
            const int32 Position = SelectedItem[0];
            SelectedIndices.Add(Group.CatalogIndices[Position]);
            if (!bAllowDuplicates)
            {
                Group.CatalogIndices.RemoveAt(Position, 1, EAllowShrinking::No);
                Group.Items.RemoveAt(Position, 1, EAllowShrinking::No);
                if (Group.Items.IsEmpty()) Rarities[Grade].BaseWeight = 0.0f;
            }
        }
    }
    OutIndices = MoveTemp(SelectedIndices);
    Random = SelectionRandom;
    OutError = FText::GetEmpty();
    return true;
}

bool RunItemRarityProbabilities::Select(const TArray<FRunItemDefinition>& Catalog, const FRunItemRarityProbabilityState& State, const FGameplayTagQuery& Query,
    int32 Count, bool bAllowDuplicates, FRandomStream& Random, TArray<int32>& OutIndices, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules, bool bRequireEquipment)
{
    FSelectionPool Pool;
    if (!Pool.Prepare(Catalog, State, Query, OutError, WeaponSkillRules, bRequireEquipment)) return false;
    return MoveTemp(Pool).Draw(Count, bAllowDuplicates, Random, OutIndices, OutError);
}
