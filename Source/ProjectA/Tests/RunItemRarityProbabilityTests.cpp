#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "GAS/CombatGameplayTags.h"
#include "Kismet/GameplayStatics.h"
#include "NativeGameplayTags.h"
#include "Types/GameplayTagCandidateSelection.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ProbabilityEligible, "Validation.ItemRarity.Eligible");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ProbabilityExcluded, "Validation.ItemRarity.Excluded");

    const TCHAR* ColorNames[] = {TEXT("흰색"), TEXT("초록색"), TEXT("파란색"), TEXT("보라색"), TEXT("주황색")};
    const TCHAR* ColorTags[] = {TEXT("Item.Rarity.White"), TEXT("Item.Rarity.Green"), TEXT("Item.Rarity.Blue"), TEXT("Item.Rarity.Purple"), TEXT("Item.Rarity.Orange")};
    const int32 DefaultBasisPoints[] = {5000, 3000, 1500, 400, 100};

    FString MakeProbabilityCsv(const TArray<FString>& Percentages)
    {
        FString Csv = TEXT("등급,등급 태그,확률(%),적용 범위,비고\n");
        for (int32 Index = 0; Index < 5; ++Index) Csv += FString::Printf(TEXT("%s,%s,%s,아이템상점,개발 시험값\n"), ColorNames[Index], ColorTags[Index], *Percentages[Index]);
        return Csv;
    }

    FString DefaultProbabilityCsv()
    {
        return MakeProbabilityCsv({TEXT("50"), TEXT("30"), TEXT("15"), TEXT("4"), TEXT("1")});
    }

    FRunItemDefinition MakeProbabilityItem(int32 Index, int32 Grade, FGameplayTag Eligibility = TAG_ProbabilityEligible, FName Category = TEXT("Item.Weapon.Dagger"))
    {
        FRunItemDefinition Item;
        Item.Asset = FSoftObjectPath(FString::Printf(TEXT("/Game/User_JeHoon/Validation/T12/ProbabilityItem_%d.ProbabilityItem_%d"), Index, Index));
        Item.DisplayName = FText::FromString(FString::Printf(TEXT("Probability item %d"), Index));
        Item.Tags.AddTag(RunItemShopCatalog::GetWeaponTag());
        Item.Tags.AddTag(FGameplayTag::RequestGameplayTag(Category));
        Item.Tags.AddTag(Eligibility);
        Item.CatalogRarityTag = FGameplayTag::RequestGameplayTag(FName(ColorTags[Grade]));
        return Item;
    }

    TArray<FRunItemDefinition> MakeProbabilityCatalog(const TArray<int32>& Counts)
    {
        TArray<FRunItemDefinition> Catalog;
        for (int32 Grade = 0; Grade < Counts.Num(); ++Grade)
        {
            for (int32 Index = 0; Index < Counts[Grade]; ++Index) Catalog.Add(MakeProbabilityItem(Catalog.Num(), Grade));
        }
        return Catalog;
    }

    bool SameProbabilityState(const FRunItemRarityProbabilityState& Left, const FRunItemRarityProbabilityState& Right)
    {
        return FRunItemRarityProbabilityState::StaticStruct()->CompareScriptStruct(&Left, &Right, 0);
    }

    struct FProbabilitySkillFixture
    {
        TStrongObjectPtr<UPackage> Package;
        TStrongObjectPtr<USkillDefinitionDataAsset> Skill;
        FRunWeaponSkillRulesState Rules;

        FProbabilitySkillFixture()
        {
            Package.Reset(CreatePackage(*(TEXT("/Game/User_JeHoon/Validation/T12/ProbabilitySkills_") + FGuid::NewGuid().ToString(EGuidFormats::Digits))));
            Package->SetFlags(RF_Transient);
            Skill.Reset(NewObject<USkillDefinitionDataAsset>(Package.Get(), TEXT("DaggerSkill"), RF_Transient));
            Skill->bUseRoundDefinition = true;
            Skill->RoundDefinition.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Damage);
            Skill->RoundDefinition.EffectTags.AddTag(ProjectACombatTags::Skill_Element_Physical);
            Skill->RoundDefinition.EffectTags.AddTag(ProjectACombatTags::Skill_Shape_Slash);
            Skill->RoundDefinition.Kind = ECombatRoundSkillKind::Melee;
            Skill->RoundDefinition.Approach = ECombatRoundApproach::None;
            Rules.SchemaVersion = 1;
            Rules.SkillCount = 1;
            Rules.WeaponQuery = FGameplayTagQuery::MakeQuery_MatchTag(RunItemShopCatalog::GetWeaponTag());
            FRunWeaponSkillCandidate& Candidate = Rules.Candidates.AddDefaulted_GetRef();
            Candidate.Skill = FSoftObjectPath(Skill.Get());
            Candidate.Tags = Skill->RoundDefinition.EffectTags;
            Candidate.AllowedItemQuery = FGameplayTagQuery::MakeQuery_MatchTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Dagger")));
            Candidate.BaseWeight = 1.0f;
            for (int32 Grade = 0; Grade < 5; ++Grade)
            {
                FRunWeaponRarityRule& Rarity = Rules.Rarities.AddDefaulted_GetRef();
                Rarity.RarityTag = FGameplayTag::RequestGameplayTag(FName(ColorTags[Grade]));
                Rarity.DisplayName = FText::FromString(ColorNames[Grade]);
                Rarity.BaseWeight = 1.0f;
            }
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemRarityProbabilityCsvTest, "ProjectA.Run.Shop.RarityProbabilities.CsvValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemRarityProbabilityCsvTest::RunTest(const FString& Parameters)
{
    const FString Csv = DefaultProbabilityCsv();
    FRunItemRarityProbabilityState State;
    FText Error;
    if (!TestTrue(TEXT("The complete five-grade policy loads"), RunItemRarityProbabilities::LoadFromString(Csv, State, Error) && State.SchemaVersion == 1 && State.Entries.Num() == 5)) return false;
    FRunItemRarityProbabilityState SharedScope;
    TestTrue(TEXT("Shared shop and combat scope preserves the same probabilities while the previous scope remains readable"), RunItemRarityProbabilities::LoadFromString(Csv.Replace(TEXT("아이템상점"), TEXT("아이템상점·전투보상")), SharedScope, Error) && SameProbabilityState(State, SharedScope));
    for (int32 Grade = 0; Grade < 5; ++Grade)
    {
        const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(ColorTags[Grade]));
        const FRunItemRarityProbability* Entry = State.Entries.FindByPredicate([Tag](const FRunItemRarityProbability& Candidate) { return Candidate.RarityTag == Tag; });
        if (!TestNotNull(TEXT("Every known grade occurs exactly once"), Entry)) return false;
        TestEqual(TEXT("Percentages are stored exactly in basis points"), Entry->ProbabilityBasisPoints, DefaultBasisPoints[Grade]);
    }
    FRunItemRarityProbabilityState Decimal;
    TestTrue(TEXT("Two decimal places totaling exactly one hundred percent are supported"), RunItemRarityProbabilities::LoadFromString(MakeProbabilityCsv({TEXT("49.99"), TEXT("30.01"), TEXT("15.00"), TEXT("4"), TEXT("1")}), Decimal, Error));
    FRunItemRarityProbabilityState Quoted;
    TestTrue(TEXT("Quoted notes may contain commas"), RunItemRarityProbabilities::LoadFromString(Csv.Replace(TEXT("개발 시험값"), TEXT("\"개발, 시험값\"")), Quoted, Error));
    const FRunItemRarityProbabilityState Before = State;
    TArray<FString> InvalidCsv;
    for (const FString& Value : {FString(TEXT("")), FString(TEXT(" ")), FString(TEXT("-1")), FString(TEXT("+50")), FString(TEXT("NaN")), FString(TEXT("inf")), FString(TEXT("1e2")), FString(TEXT("50x")), FString(TEXT(".5")), FString(TEXT("50.")), FString(TEXT("100.01")), FString(TEXT("50.001"))}) InvalidCsv.Add(MakeProbabilityCsv({Value, TEXT("30"), TEXT("15"), TEXT("4"), TEXT("1")}));
    InvalidCsv.Add(MakeProbabilityCsv({TEXT("50"), TEXT("30"), TEXT("15"), TEXT("4"), TEXT("0")}));
    InvalidCsv.Add(MakeProbabilityCsv({TEXT("50"), TEXT("30"), TEXT("15"), TEXT("4"), TEXT("1.01")}));
    InvalidCsv.Add(MakeProbabilityCsv({TEXT("0"), TEXT("0"), TEXT("0"), TEXT("0"), TEXT("0")}));
    InvalidCsv.Add(Csv.Replace(TEXT("주황색,Item.Rarity.Orange"), TEXT("보라색,Item.Rarity.Purple")));
    InvalidCsv.Add(Csv.Replace(TEXT("주황색,Item.Rarity.Orange,1,아이템상점,개발 시험값\n"), TEXT("")));
    InvalidCsv.Add(Csv + TEXT("주황색,Item.Rarity.Orange,0,아이템상점,개발 시험값\n"));
    InvalidCsv.Add(Csv.Replace(TEXT("주황색"), TEXT("검은색")));
    InvalidCsv.Add(Csv.Replace(TEXT("Item.Rarity.Orange"), TEXT("Item.Rarity.Unregistered")));
    InvalidCsv.Add(Csv.Replace(TEXT("흰색,Item.Rarity.White"), TEXT("흰색,Item.Rarity.Blue")));
    InvalidCsv.Add(Csv.Replace(TEXT("확률(%)"), TEXT("확률")));
    InvalidCsv.Add(Csv.Replace(TEXT("아이템상점"), TEXT("전투보상")));
    InvalidCsv.Add(Csv.Replace(TEXT("개발 시험값"), TEXT(" ")));
    InvalidCsv.Add(Csv.Replace(TEXT("개발 시험값"), TEXT("잘못된\t비고")));
    InvalidCsv.Add(Csv.Replace(TEXT("개발 시험값"), *FString::ChrN(257, TEXT('가'))));
    InvalidCsv.Add(Csv.Replace(TEXT("개발 시험값"), TEXT("개발,시험값")));
    for (int32 Index = 0; Index < InvalidCsv.Num(); ++Index)
    {
        TestFalse(*FString::Printf(TEXT("Malformed probability CSV %d is rejected"), Index), RunItemRarityProbabilities::LoadFromString(InvalidCsv[Index], State, Error));
        TestTrue(TEXT("Rejected policy input preserves every previously loaded field"), SameProbabilityState(State, Before));
    }
    FRunItemRarityProbabilityState InvalidState = State;
    InvalidState.SchemaVersion = 2;
    TestFalse(TEXT("Unknown saved policy versions cannot fall back to uniform selection"), RunItemRarityProbabilities::Validate(InvalidState, Error));
    InvalidState = State;
    InvalidState.Entries[0].ProbabilityBasisPoints = -1;
    TestFalse(TEXT("Saved negative probabilities are rejected"), RunItemRarityProbabilities::Validate(InvalidState, Error));
    InvalidState = State;
    InvalidState.SchemaVersion = 0;
    TestFalse(TEXT("Legacy policies cannot conceal nonempty weighted entries"), RunItemRarityProbabilities::Validate(InvalidState, Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemRarityGradeFirstTest, "ProjectA.Run.Shop.RarityProbabilities.GradeFirstSelection", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemRarityGradeFirstTest::RunTest(const FString& Parameters)
{
    FRunItemRarityProbabilityState Policy;
    FText Error;
    if (!TestTrue(TEXT("The reference policy loads"), RunItemRarityProbabilities::LoadFromString(DefaultProbabilityCsv(), Policy, Error))) return false;
    const TArray<FRunItemDefinition> Balanced = MakeProbabilityCatalog({5, 5, 5, 5, 5});
    const TArray<FRunItemDefinition> Uneven = MakeProbabilityCatalog({5, 8, 16, 32, 64});
    const TArray<FRunItemDefinition> Small = MakeProbabilityCatalog({2, 3, 1, 1, 1});
    const FGameplayTagQuery Eligible = FGameplayTagQuery::MakeQuery_MatchTag(TAG_ProbabilityEligible);
    for (bool bAllowDuplicates : {false, true})
    {
        FRandomStream Fixed(512);
        TArray<int32> Indices;
        if (!TestTrue(TEXT("조건에 맞는 상품 여섯 개를 등급별로 추첨"), RunItemRarityProbabilities::Select(Small, Policy, Eligible, 6, bAllowDuplicates, Fixed, Indices, Error))) return false;
        const TArray<int32> Expected = bAllowDuplicates ? TArray<int32>{3, 0, 5, 4, 3, 0} : TArray<int32>{3, 0, 5, 1, 4, 2};
        TestTrue(TEXT("중복 허용 여부와 등급 소진에 따른 상품 순서 유지"), Indices == Expected);
        TestEqual(TEXT("후속 무기 옵션 추첨의 시작 시드 유지"), Fixed.GetCurrentSeed(), 1630773500);
    }
    for (int32 Trial = 0; Trial < 128; ++Trial)
    {
        FRandomStream BalancedRandom(1777 + Trial * 7919);
        FRandomStream UnevenRandom = BalancedRandom;
        TArray<int32> BalancedChoice;
        TArray<int32> UnevenChoice;
        if (!TestTrue(TEXT("Both catalog shapes can select one eligible asset"), RunItemRarityProbabilities::Select(Balanced, Policy, FGameplayTagQuery(), 1, false, BalancedRandom, BalancedChoice, Error) && RunItemRarityProbabilities::Select(Uneven, Policy, FGameplayTagQuery(), 1, false, UnevenRandom, UnevenChoice, Error))) return false;
        if (!TestTrue(TEXT("One-slot selections return exactly one catalog index"), BalancedChoice.Num() == 1 && UnevenChoice.Num() == 1 && Balanced.IsValidIndex(BalancedChoice[0]) && Uneven.IsValidIndex(UnevenChoice[0]))) return false;
        TestEqual(TEXT("Adding same-grade assets cannot change a fixed-seed grade draw"), Balanced[BalancedChoice[0]].CatalogRarityTag, Uneven[UnevenChoice[0]].CatalogRarityTag);
    }
    // Measure first slots separately because later slots renormalize after a grade is exhausted.
    // 등급 소진 뒤에는 후속 슬롯 확률이 재정규화되므로 첫 슬롯 분포만 별도로 확인합니다.
    constexpr int32 Trials = 4096;
    int32 GradeCounts[5] = {};
    FRandomStream Random(880301);
    for (int32 Trial = 0; Trial < Trials; ++Trial)
    {
        TArray<int32> Choice;
        if (!RunItemRarityProbabilities::Select(Uneven, Policy, FGameplayTagQuery(), 1, false, Random, Choice, Error) || Choice.Num() != 1 || !Uneven.IsValidIndex(Choice[0])) return false;
        for (int32 Grade = 0; Grade < 5; ++Grade) if (Uneven[Choice[0]].CatalogRarityTag == FGameplayTag::RequestGameplayTag(FName(ColorTags[Grade]))) ++GradeCounts[Grade];
    }
    for (int32 Grade = 0; Grade < 5; ++Grade)
    {
        const double Probability = static_cast<double>(DefaultBasisPoints[Grade]) / 10000.0;
        const double Expected = Trials * Probability;
        const double Tolerance = 6.0 * FMath::Sqrt(Trials * Probability * (1.0 - Probability)) + 2.0;
        TestTrue(*FString::Printf(TEXT("Grade %d follows its configured probability within a six-sigma tolerance"), Grade), FMath::Abs(GradeCounts[Grade] - Expected) <= Tolerance);
    }
    FRunItemRarityProbabilityState WhiteOnly;
    if (!RunItemRarityProbabilities::LoadFromString(MakeProbabilityCsv({TEXT("100"), TEXT("0"), TEXT("0"), TEXT("0"), TEXT("0")}), WhiteOnly, Error)) return false;
    const TArray<FRunItemDefinition> WhiteCatalog = MakeProbabilityCatalog({8, 0, 0, 0, 0});
    int32 AssetCounts[8] = {};
    FRandomStream AssetRandom(204201);
    for (int32 Trial = 0; Trial < Trials; ++Trial)
    {
        TArray<int32> Choice;
        if (!RunItemRarityProbabilities::Select(WhiteCatalog, WhiteOnly, FGameplayTagQuery(), 1, false, AssetRandom, Choice, Error) || Choice.Num() != 1 || !WhiteCatalog.IsValidIndex(Choice[0])) return false;
        ++AssetCounts[Choice[0]];
    }
    const double AssetTolerance = 6.0 * FMath::Sqrt(Trials * 0.125 * 0.875) + 2.0;
    for (int32 Count : AssetCounts) TestTrue(TEXT("Eligible assets within the chosen grade remain equally likely"), FMath::Abs(Count - Trials / 8.0) <= AssetTolerance);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemRarityEligibilityTest, "ProjectA.Run.Shop.RarityProbabilities.EligibilityAndAtomicity", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemRarityEligibilityTest::RunTest(const FString& Parameters)
{
    FRunItemRarityProbabilityState Policy;
    FRunItemRarityProbabilityState WhiteOnly;
    FText Error;
    if (!RunItemRarityProbabilities::LoadFromString(DefaultProbabilityCsv(), Policy, Error) || !RunItemRarityProbabilities::LoadFromString(MakeProbabilityCsv({TEXT("100"), TEXT("0"), TEXT("0"), TEXT("0"), TEXT("0")}), WhiteOnly, Error)) return false;
    FRandomStream Random(6617);
    const TArray<FRunItemDefinition> Exhausting = MakeProbabilityCatalog({1, 4, 0, 0, 0});
    TArray<int32> Selected;
    if (!TestTrue(TEXT("A grade exhausted mid-display is removed while remaining positive grades fill five slots"), RunItemRarityProbabilities::Select(Exhausting, Policy, FGameplayTagQuery(), 5, false, Random, Selected, Error))) return false;
    TSet<FSoftObjectPath> Seen;
    for (int32 Index : Selected)
    {
        if (!TestTrue(TEXT("Selected indices are valid and never repeat an asset"), Exhausting.IsValidIndex(Index) && !Seen.Contains(Exhausting[Index].Asset))) return false;
        Seen.Add(Exhausting[Index].Asset);
    }
    TestEqual(TEXT("All five eligible assets are used exactly once when no alternatives exist"), Seen.Num(), 5);
    TArray<FRunItemDefinition> Queried = MakeProbabilityCatalog({10, 0, 5, 0, 0});
    for (int32 Index = 0; Index < 10; ++Index)
    {
        Queried[Index].Tags.RemoveTag(TAG_ProbabilityEligible);
        Queried[Index].Tags.AddTag(TAG_ProbabilityExcluded);
    }
    const FGameplayTagQuery EligibleQuery = FGameplayTagQuery::MakeQuery_MatchTag(TAG_ProbabilityEligible);
    if (!TestTrue(TEXT("The item query removes unavailable grades before renormalization"), RunItemRarityProbabilities::Select(Queried, Policy, EligibleQuery, 5, false, Random, Selected, Error))) return false;
    for (int32 Index : Selected) TestTrue(TEXT("Every query-filtered result is an eligible blue asset"), Queried.IsValidIndex(Index) && Index >= 10);
    const FGameplayTagQuery BlueQuery = FGameplayTagQuery::MakeQuery_MatchTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Rarity.Blue")));
    if (!TestTrue(TEXT("Authored grade tags participate in the common item query"), RunItemRarityProbabilities::Select(Queried, Policy, BlueQuery, 5, false, Random, Selected, Error))) return false;
    for (int32 Index : Selected) TestTrue(TEXT("A grade query never admits another grade's assets"), Queried.IsValidIndex(Index) && Index >= 10);
    FProbabilitySkillFixture Fixture;
    if (!TestTrue(TEXT("The skill eligibility fixture is valid"), RunWeaponSkillRules::Validate(Fixture.Rules, Error))) return false;
    TArray<FRunItemDefinition> SkillFiltered;
    for (int32 Index = 0; Index < 10; ++Index) SkillFiltered.Add(MakeProbabilityItem(Index, 0, TAG_ProbabilityEligible, TEXT("Item.Weapon.Bow")));
    for (int32 Index = 10; Index < 15; ++Index) SkillFiltered.Add(MakeProbabilityItem(Index, 2));
    if (!TestTrue(TEXT("A fixed grade without compatible weapon skills is excluded before drawing"), RunItemRarityProbabilities::Select(SkillFiltered, Policy, FGameplayTagQuery(), 5, false, Random, Selected, Error, &Fixture.Rules))) return false;
    for (int32 Index : Selected) TestTrue(TEXT("Unsupported bows cannot consume a slot or redirect to unrelated skills"), SkillFiltered.IsValidIndex(Index) && Index >= 10);
    const auto ExpectAtomicFailure = [this, &Error](const TArray<FRunItemDefinition>& Catalog, const FRunItemRarityProbabilityState& Weights, const FGameplayTagQuery& Query, int32 Count)
    {
        FRandomStream FailedRandom(7129);
        const int32 BeforeSeed = FailedRandom.GetCurrentSeed();
        TArray<int32> Output{91, 92};
        TestFalse(TEXT("Insufficient or invalid selection cannot expose a partial display"), RunItemRarityProbabilities::Select(Catalog, Weights, Query, Count, false, FailedRandom, Output, Error));
        TestTrue(TEXT("Failed selection leaves the previous output unchanged"), Output == TArray<int32>{91, 92});
        TestEqual(TEXT("Failed selection leaves the caller's random stream unchanged"), FailedRandom.GetCurrentSeed(), BeforeSeed);
    };
    ExpectAtomicFailure(Exhausting, WhiteOnly, FGameplayTagQuery(), 5);
    ExpectAtomicFailure(Queried, WhiteOnly, EligibleQuery, 5);
    ExpectAtomicFailure(Exhausting, Policy, FGameplayTagQuery::MakeQuery_MatchTag(TAG_ProbabilityExcluded), 1);
    ExpectAtomicFailure(Exhausting, Policy, FGameplayTagQuery(), 0);
    ExpectAtomicFailure(Exhausting, Policy, FGameplayTagQuery(), 6);
    TArray<FRunItemDefinition> InvalidCatalog = Exhausting;
    InvalidCatalog[1].Asset = InvalidCatalog[0].Asset;
    ExpectAtomicFailure(InvalidCatalog, Policy, FGameplayTagQuery(), 1);
    InvalidCatalog = Exhausting;
    InvalidCatalog[0].CatalogRarityTag = FGameplayTag();
    ExpectAtomicFailure(InvalidCatalog, Policy, FGameplayTagQuery(), 1);
    InvalidCatalog[0].CatalogRarityTag = TAG_ProbabilityEligible;
    ExpectAtomicFailure(InvalidCatalog, Policy, FGameplayTagQuery(), 1);
    FRunItemRarityProbabilityState InvalidPolicy = Policy;
    InvalidPolicy.Entries[0].ProbabilityBasisPoints -= 1;
    ExpectAtomicFailure(Exhausting, InvalidPolicy, FGameplayTagQuery(), 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemRarityFrozenSaveTest, "ProjectA.Run.Shop.RarityProbabilities.FrozenSaveAndLegacyPolicy", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemRarityFrozenSaveTest::RunTest(const FString& Parameters)
{
    FText Error;
    const TArray<FRunItemDefinition> Catalog = MakeProbabilityCatalog({5, 8, 16, 32, 64});
    const FRunItemRarityProbabilityState Legacy;
    TArray<FGameplayTagWeightedCandidate> LegacyCandidates;
    for (const FRunItemDefinition& Item : Catalog)
    {
        FGameplayTagWeightedCandidate& Candidate = LegacyCandidates.AddDefaulted_GetRef();
        Candidate.Tags = Item.Tags;
        Candidate.BaseWeight = 1.0f;
    }
    for (int32 Trial = 0; Trial < 32; ++Trial)
    {
        FRandomStream ExpectedRandom(512 + Trial * 3571);
        FRandomStream ActualRandom = ExpectedRandom;
        TArray<int32> Expected;
        TArray<int32> Actual;
        if (!TestTrue(TEXT("Legacy and original uniform selection both succeed"), GameplayTagCandidateSelection::Select(LegacyCandidates, FGameplayTagQuery(), 5, false, ExpectedRandom, Expected) && RunItemRarityProbabilities::Select(Catalog, Legacy, FGameplayTagQuery(), 5, false, ActualRandom, Actual, Error))) return false;
        TestTrue(TEXT("An absent saved probability policy preserves the original per-asset uniform results"), Actual == Expected);
        TestEqual(TEXT("Legacy selection consumes the original number of random draws"), ActualRandom.GetCurrentSeed(), ExpectedRandom.GetCurrentSeed());
    }
    FRunItemShopState Shop;
    Shop.SchemaVersion = 1;
    Shop.Catalog = Catalog;
    if (!RunItemRarityProbabilities::LoadFromString(DefaultProbabilityCsv(), Shop.RarityProbabilities, Error)) return false;
    FProbabilitySkillFixture Fixture;
    if (!TestTrue(TEXT("The real shop roll creates five weighted generated offers"), RunItemShopCatalog::Roll(Shop, false, FGameplayTagQuery(), Error, &Fixture.Rules))) return false;
    Shop.Offers[0].bSold = true;
    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    Save->ItemShopState = Shop;
    Save->WeaponSkillRules = Fixture.Rules;
    Save->Party.AddDefaulted_GetRef().Items.Add(Shop.Offers[0].Item);
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("The frozen policy and displayed stock serialize with the Run"), UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Restored(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestNotNull(TEXT("Weighted Run data can be read back"), Restored.Get())) return false;
    FRunItemRarityProbabilityState ChangedSource;
    if (!RunItemRarityProbabilities::LoadFromString(MakeProbabilityCsv({TEXT("0"), TEXT("0"), TEXT("0"), TEXT("0"), TEXT("100")}), ChangedSource, Error)) return false;
    TestTrue(TEXT("A newly loaded source policy cannot rewrite a saved Run's basis points"), SameProbabilityState(Restored->ItemShopState.RarityProbabilities, Shop.RarityProbabilities) && !SameProbabilityState(Restored->ItemShopState.RarityProbabilities, ChangedSource));
    TestTrue(TEXT("Saved weighted stock validates against its frozen rules"), RunItemShopCatalog::Validate(Restored->ItemShopState, Error, &Restored->WeaponSkillRules));
    if (!TestTrue(TEXT("Stock version revision price and catalog sizes survive together"), Shop.SchemaVersion == Restored->ItemShopState.SchemaVersion && Shop.Revision == Restored->ItemShopState.Revision && Shop.RerollPrice == Restored->ItemShopState.RerollPrice && Shop.Catalog.Num() == Restored->ItemShopState.Catalog.Num() && Shop.Offers.Num() == Restored->ItemShopState.Offers.Num())) return false;
    for (int32 Index = 0; Index < Shop.Catalog.Num(); ++Index) TestTrue(TEXT("Frozen catalog metadata survives without consulting source CSV"), RunItemShopCatalog::IsSameDefinition(Shop.Catalog[Index], Restored->ItemShopState.Catalog[Index]));
    for (int32 Index = 0; Index < Shop.Offers.Num(); ++Index)
    {
        const FRunItemShopOffer& Original = Shop.Offers[Index];
        const FRunItemShopOffer& Loaded = Restored->ItemShopState.Offers[Index];
        TestTrue(TEXT("Each displayed offer retains its identity sold flag and complete generated item"), Original.OfferId == Loaded.OfferId && Original.bSold == Loaded.bSold && RunItemShopCatalog::IsSameDefinition(Original.Item, Loaded.Item));
    }
    TestTrue(TEXT("Purchased item grade identity and skill results remain exactly as displayed"), Restored->Party.Num() == 1 && Restored->Party[0].Items.Num() == 1 && RunItemShopCatalog::IsSameDefinition(Shop.Offers[0].Item, Restored->Party[0].Items[0]));
    FRandomStream OriginalRandom(1673);
    FRandomStream RestoredRandom = OriginalRandom;
    TArray<int32> OriginalNext;
    TArray<int32> RestoredNext;
    if (!TestTrue(TEXT("Restored and original frozen policies can select the next display"), RunItemRarityProbabilities::Select(Shop.Catalog, Shop.RarityProbabilities, FGameplayTagQuery(), 5, false, OriginalRandom, OriginalNext, Error, &Fixture.Rules) && RunItemRarityProbabilities::Select(Restored->ItemShopState.Catalog, Restored->ItemShopState.RarityProbabilities, FGameplayTagQuery(), 5, false, RestoredRandom, RestoredNext, Error, &Restored->WeaponSkillRules))) return false;
    TestTrue(TEXT("Frozen selection is unchanged after a different source CSV is parsed"), OriginalNext == RestoredNext);
    const FRunItemShopState BeforeFailure = Shop;
    TestFalse(TEXT("A shop refresh with no eligible assets is rejected"), RunItemShopCatalog::Roll(Shop, false, FGameplayTagQuery::MakeQuery_MatchTag(TAG_ProbabilityExcluded), Error, &Fixture.Rules));
    TestTrue(TEXT("Failed real shop refresh preserves sold stock revision catalog and frozen policy"), FRunItemShopState::StaticStruct()->CompareScriptStruct(&Shop, &BeforeFailure, 0));
    Save->ItemShopState.RarityProbabilities = FRunItemRarityProbabilityState();
    if (!UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes)) return false;
    TStrongObjectPtr<URunSaveGame> LegacyRestored(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestNotNull(TEXT("Legacy uniform policy data remains loadable"), LegacyRestored.Get())) return false;
    TestTrue(TEXT("A version-zero saved policy stays empty instead of adopting current CSV probabilities"), LegacyRestored->ItemShopState.RarityProbabilities.SchemaVersion == 0 && LegacyRestored->ItemShopState.RarityProbabilities.Entries.IsEmpty() && RunItemShopCatalog::Validate(LegacyRestored->ItemShopState, Error, &LegacyRestored->WeaponSkillRules));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemEquipmentEligibilityTest, "ProjectA.Run.Shop.RarityProbabilities.EquipmentEligibilityAndLegacy", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemEquipmentEligibilityTest::RunTest(const FString& Parameters)
{
    const TArray<FRunItemDefinition> Catalog = {MakeProbabilityItem(0, 0), MakeProbabilityItem(1, 1), MakeProbabilityItem(2, 2), MakeProbabilityItem(3, 4, TAG_ProbabilityEligible, TEXT("Item.Weapon.Spellbook"))};
    const FGameplayTagQuery UnsupportedOnly = FGameplayTagQuery::MakeQuery_MatchTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Spellbook")));
    FText Error;
    for (int32 PolicyVersion = 0; PolicyVersion <= 1; ++PolicyVersion)
    {
        FRunItemRarityProbabilityState Policy;
        if (PolicyVersion == 1 && !RunItemRarityProbabilities::LoadFromString(DefaultProbabilityCsv(), Policy, Error)) return false;
        TArray<int32> Eligible;
        if (!TestTrue(TEXT("Legacy eligibility retains every frozen item without adopting equipment restrictions"), RunItemRarityProbabilities::GetEligibleIndices(Catalog, Policy, FGameplayTagQuery(), Eligible, Error) && Eligible == TArray<int32>{0, 1, 2, 3})) return false;
        if (!TestTrue(TEXT("Equipment eligibility excludes only unsupported item definitions"), RunItemRarityProbabilities::GetEligibleIndices(Catalog, Policy, FGameplayTagQuery(), Eligible, Error, nullptr, true) && Eligible == TArray<int32>{0, 1, 2})) return false;
        FRandomStream Random(7351);
        TArray<int32> Selected;
        if (!TestTrue(TEXT("Filtered selection exhausts the three supported items without entering an unsupported grade"), RunItemRarityProbabilities::Select(Catalog, Policy, FGameplayTagQuery(), 3, false, Random, Selected, Error, nullptr, true) && Selected.Num() == 3)) return false;
        TSet<int32> Seen;
        for (const int32 Index : Selected)
        {
            if (!TestTrue(TEXT("Every filtered result is a distinct item with an enabled equipment profile"), Catalog.IsValidIndex(Index) && URunEquipmentCatalog::Get().ResolveProfile(Catalog[Index]) && !Seen.Contains(Index))) return false;
            Seen.Add(Index);
        }
        if (!TestTrue(TEXT("An explicit legacy selection still includes the unsupported frozen item"), RunItemRarityProbabilities::Select(Catalog, Policy, FGameplayTagQuery(), 4, false, Random, Selected, Error, nullptr, false) && Selected.Num() == 4 && Selected.Contains(3))) return false;
        const int32 BeforeSeed = Random.GetCurrentSeed();
        Selected = {93, 94};
        TestFalse(TEXT("Equipment filtering cannot fill a request larger than its supported pool"), RunItemRarityProbabilities::Select(Catalog, Policy, FGameplayTagQuery(), 4, false, Random, Selected, Error, nullptr, true));
        TestTrue(TEXT("Insufficient equipment selection preserves output and random stream"), Selected == TArray<int32>{93, 94} && Random.GetCurrentSeed() == BeforeSeed && !Error.IsEmpty());
        TestTrue(TEXT("A frozen unsupported specialty resolves to an empty supported pool"), RunItemRarityProbabilities::GetEligibleIndices(Catalog, Policy, UnsupportedOnly, Eligible, Error, nullptr, true) && Eligible.IsEmpty());
        TestFalse(TEXT("A direct nonempty selection cannot draw from an unsupported specialty"), RunItemRarityProbabilities::Select(Catalog, Policy, UnsupportedOnly, 1, false, Random, Selected, Error, nullptr, true));
        TestTrue(TEXT("Empty equipment selection preserves the caller's previous output and random stream"), Selected == TArray<int32>{93, 94} && Random.GetCurrentSeed() == BeforeSeed && !Error.IsEmpty());
        TArray<FRunItemDefinition> Invalid = Catalog;
        Invalid.Last().Asset = Invalid[0].Asset;
        Eligible = {95};
        TestFalse(TEXT("An unsupported item cannot hide a malformed duplicate catalog entry"), RunItemRarityProbabilities::GetEligibleIndices(Invalid, Policy, FGameplayTagQuery(), Eligible, Error, nullptr, true));
        TestTrue(TEXT("Invalid filtered eligibility preserves the caller output"), Eligible == TArray<int32>{95} && !Error.IsEmpty());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemLegacyEquipmentStockTest, "ProjectA.Run.Shop.Profiles.LegacyEquipmentStockReroll", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemLegacyEquipmentStockTest::RunTest(const FString& Parameters)
{
    TArray<FRunItemDefinition> Catalog;
    FText Error;
    if (!RunItemShopCatalog::Load(Catalog, Error)) return false;
    const FName Categories[] = {TEXT("Item.Weapon.Sword"), TEXT("Item.Weapon.StaffWand")};
    const int32 SupportedCounts[] = {4, 7};
    // Recreate the original saved catalog without pulling in later weapons of the same category.
    // 같은 분류로 추가된 신규 무기는 제외하고 저장 당시의 검과 스태프 목록을 재현합니다.
    const TSet<FName> SavedIds =
    {
        TEXT("Weapon_Sword_White"), TEXT("Weapon_Sword_Blue"), TEXT("Weapon_Sword_Purple"), TEXT("Weapon_Sword_Orange"),
        TEXT("Weapon_Staff_White"), TEXT("Weapon_Staff_Blue_Fire"), TEXT("Weapon_Staff_Blue_Cold"), TEXT("Weapon_Staff_Blue_Lightning"),
        TEXT("Weapon_Staff_Blue_Chaos"), TEXT("Weapon_Staff_Purple"), TEXT("Weapon_Staff_Orange")
    };
    for (int32 CategoryIndex = 0; CategoryIndex < UE_ARRAY_COUNT(Categories); ++CategoryIndex)
    {
        const FGameplayTag Category = FGameplayTag::RequestGameplayTag(Categories[CategoryIndex]);
        FRunItemShopState Legacy;
        Legacy.SchemaVersion = 1;
        Legacy.SelectionVersion = 1;
        Legacy.Revision = 1;
        Legacy.ActiveEncounterId = FName(*FString::Printf(TEXT("LegacyCategory_%d"), CategoryIndex));
        Legacy.ActiveItemQuery = FGameplayTagQuery::MakeQuery_MatchTag(Category);
        Legacy.ActiveStockPolicyVersion = 1;
        Legacy.Catalog = Catalog.FilterByPredicate([Category, &SavedIds](const FRunItemDefinition& Item) { return SavedIds.Contains(Item.ItemId) && Item.Tags.HasTag(Category); });
        if (!TestEqual(TEXT("The retained exact-asset equipment category has its authored supported count"), Legacy.Catalog.Num(), SupportedCounts[CategoryIndex])) return false;
        // Keep the historical shape: three supported copies plus unsupported legacy products fill five offers.
        // 기존 형태를 유지해 지원 아이템 3개와 미지원 기존 상품으로 상품 5개를 채웁니다.
        Legacy.Catalog.SetNum(FMath::Min(Legacy.Catalog.Num(), 3));
        const int32 RetainedSupported = Legacy.Catalog.Num();
        while (Legacy.Catalog.Num() < 5) Legacy.Catalog.Add(MakeProbabilityItem(100 + CategoryIndex * 10 + Legacy.Catalog.Num(), 0, TAG_ProbabilityEligible, Categories[CategoryIndex]));
        for (int32 Index = 0; Index < Legacy.Catalog.Num(); ++Index)
        {
            FRunItemShopOffer& Offer = Legacy.Offers.AddDefaulted_GetRef();
            Offer.OfferId = FName(*FString::Printf(TEXT("LegacyOffer_%d"), Index));
            Offer.Item = Legacy.Catalog[Index];
            Offer.bSold = Index == 0;
        }
        const bool bLegacyValid = RunItemShopCatalog::Validate(Legacy, Error);
        if (!TestTrue(TEXT("Historical specialty stock validates all five frozen supported and unsupported offers"), bLegacyValid)) return false;
        TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
        Save->ItemShopState = Legacy;
        TArray<uint8> Bytes;
        if (!UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes)) return false;
        TStrongObjectPtr<URunSaveGame> Restored(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
        if (!TestTrue(TEXT("Deserialization preserves legacy equipment policy, sold state and all five offers"), Restored.IsValid() && Restored->ItemShopState.EquipmentSelectionVersion == 0 && Restored->ItemShopState.Offers.Num() == 5 && Restored->ItemShopState.Offers[0].bSold && RunItemShopCatalog::Validate(Restored->ItemShopState, Error))) return false;
        FRunItemShopState& Updated = Restored->ItemShopState;
        if (!TestTrue(TEXT("An explicit reroll replaces legacy stock with only the supported category items"), RunItemShopCatalog::CanReroll(Updated) && RunItemShopCatalog::Reroll(Updated, Error) && Updated.EquipmentSelectionVersion == 1 && Updated.Revision == 2 && Updated.Offers.Num() == RetainedSupported)) return false;
        TestTrue(TEXT("Reroll retains the historical catalog and active filter for existing owned copies"), Updated.Catalog.Num() == 5 && Updated.ActiveItemQuery == Legacy.ActiveItemQuery && RunItemShopCatalog::Validate(Updated, Error));
        for (const FRunItemShopOffer& Offer : Updated.Offers) TestTrue(TEXT("Every replacement offer is unsold and resolves an equipment profile"), !Offer.bSold && URunEquipmentCatalog::Get().ResolveProfile(Offer.Item));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemShopProfileStockTest, "ProjectA.Run.Shop.Profiles.FixedAndSpecializedStock", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemShopProfileStockTest::RunTest(const FString& Parameters)
{
    FText Error;
    FRunItemShopState Shop;
    Shop.SchemaVersion = 1;
    Shop.SelectionVersion = 1;
    Shop.Catalog = MakeProbabilityCatalog({5, 0, 0, 0, 2});
    Shop.Catalog[0] = MakeProbabilityItem(0, 0, TAG_ProbabilityEligible, TEXT("Item.Weapon.Bow"));
    if (!RunItemRarityProbabilities::LoadFromString(DefaultProbabilityCsv(), Shop.RarityProbabilities, Error)) return false;
    TestTrue(TEXT("A new unvisited profile has no active filter or stock"), RunItemShopCatalog::Validate(Shop, Error));
    TestFalse(TEXT("An unvisited profile cannot be rerolled"), RunItemShopCatalog::Reroll(Shop, Error));
    const FGameplayTagQuery AllWeapons = FGameplayTagQuery::MakeQuery_MatchTag(RunItemShopCatalog::GetWeaponTag());
    const FGameplayTagQuery Orange = FGameplayTagQuery::MakeQuery_MatchTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Rarity.Orange")));
    const FGameplayTagQuery Bow = FGameplayTagQuery::MakeQuery_MatchTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Bow")));
    if (!TestTrue(TEXT("The basic profile still requires five products"), RunItemShopCatalog::BeginVisit(Shop, TEXT("Basic"), AllWeapons, 0, Error) && Shop.Offers.Num() == 5)) return false;
    const int32 BasicRevision = Shop.Revision;
    if (!TestTrue(TEXT("Switching from basic stock to two eligible orange products succeeds atomically"), RunItemShopCatalog::BeginVisit(Shop, TEXT("Orange"), Orange, 1, Error) && Shop.Offers.Num() == 2 && Shop.Revision == BasicRevision + 1)) return false;
    TestEqual(TEXT("Specialization retains the full catalog used by owned and starting items"), Shop.Catalog.Num(), 7);
    TestTrue(TEXT("The active encounter and stock policy are frozen with the display"), Shop.ActiveEncounterId == TEXT("Orange") && Shop.ActiveStockPolicyVersion == 1);
    TSet<FSoftObjectPath> Seen;
    for (const FRunItemShopOffer& Offer : Shop.Offers)
    {
        TestTrue(TEXT("Every specialized product has the selected fixed grade and a unique asset"), Offer.Item.CatalogRarityTag == FGameplayTag::RequestGameplayTag(TEXT("Item.Rarity.Orange")) && !Seen.Contains(Offer.Item.Asset));
        Seen.Add(Offer.Item.Asset);
    }
    Shop.Offers[0].bSold = true;
    TestTrue(TEXT("Sold products remain part of the frozen display's expected size"), RunItemShopCatalog::Validate(Shop, Error));
    if (!TestTrue(TEXT("Reroll uses the saved grade filter and restores the same two-product capacity"), RunItemShopCatalog::Reroll(Shop, Error) && Shop.Offers.Num() == 2)) return false;
    for (const FRunItemShopOffer& Offer : Shop.Offers) TestTrue(TEXT("Rerolled products are unsold and still match the saved grade"), !Offer.bSold && Offer.Item.CatalogRarityTag == FGameplayTag::RequestGameplayTag(TEXT("Item.Rarity.Orange")));
    if (!TestTrue(TEXT("A category with one eligible asset displays exactly one product"), RunItemShopCatalog::BeginVisit(Shop, TEXT("Bow"), Bow, 1, Error) && Shop.Offers.Num() == 1 && Shop.Offers[0].Item.Asset == Shop.Catalog[0].Asset)) return false;
    if (!TestTrue(TEXT("Returning from specialized stock to the basic profile restores five products"), RunItemShopCatalog::BeginVisit(Shop, TEXT("Basic"), AllWeapons, 0, Error) && Shop.Offers.Num() == 5)) return false;
    FRunItemShopState Altered = Shop;
    Altered.Offers.Pop();
    TestFalse(TEXT("A basic profile cannot silently shrink below five products"), RunItemShopCatalog::Validate(Altered, Error));
    Altered = Shop;
    Altered.Offers[1].Item = Altered.Offers[0].Item;
    TestFalse(TEXT("A new profile rejects duplicate displayed assets even with distinct offer IDs"), RunItemShopCatalog::Validate(Altered, Error));
    Altered = Shop;
    Altered.ActiveItemQuery = Bow;
    TestFalse(TEXT("Saved stock must satisfy its saved active query"), RunItemShopCatalog::Validate(Altered, Error));
    TestFalse(TEXT("The legacy roll API cannot bypass a new profile's saved filter"), RunItemShopCatalog::Roll(Shop, false, FGameplayTagQuery(), Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemShopProfileEligibilityTest, "ProjectA.Run.Shop.Profiles.EligibilityAndAtomicity", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemShopProfileEligibilityTest::RunTest(const FString& Parameters)
{
    FText Error;
    FRunItemShopState Shop;
    Shop.SchemaVersion = 1;
    Shop.SelectionVersion = 1;
    Shop.Catalog = MakeProbabilityCatalog({3, 0, 0, 0, 2});
    Shop.Catalog[0] = MakeProbabilityItem(0, 0, TAG_ProbabilityEligible, TEXT("Item.Weapon.Bow"));
    if (!RunItemRarityProbabilities::LoadFromString(MakeProbabilityCsv({TEXT("100"), TEXT("0"), TEXT("0"), TEXT("0"), TEXT("0")}), Shop.RarityProbabilities, Error)) return false;
    FProbabilitySkillFixture Fixture;
    TArray<int32> Eligible{99};
    if (!TestTrue(TEXT("Shared eligibility removes zero-probability grades and unavailable weapon skills"), RunItemRarityProbabilities::GetEligibleIndices(Shop.Catalog, Shop.RarityProbabilities, FGameplayTagQuery(), Eligible, Error, &Fixture.Rules))) return false;
    TestTrue(TEXT("The exact available assets determine specialized capacity"), Eligible == TArray<int32>{1, 2});
    TArray<FGameplayTagContainer> ShopTags;
    if (!TestTrue(TEXT("상점 공통 후보를 한 번에 계산한다"), RunItemRarityProbabilities::GetEligibleShopTags(Shop, ShopTags, Error, &Fixture.Rules))) return false;
    TArray<FGameplayTagContainer> SavedTags;
    RunItemShopCatalog::FCatalogIndex SavedIndex;
    if (!TestTrue(TEXT("첫 진열 전에도 저장 검증에서 후보를 수집한다"), RunItemShopCatalog::Validate(Shop, Error, &Fixture.Rules, &SavedTags, &SavedIndex))) return false;
    TestEqual(TEXT("스킬 조건을 만족하지 못한 원본도 보유품 검사용으로 찾는다"), SavedIndex.Find(Shop.Catalog[0]), 0);
    TestEqual(TEXT("등급 확률이 0인 상품도 보유품 검사용으로 찾는다"), SavedIndex.Find(Shop.Catalog.Last()), Shop.Catalog.Num() - 1);
    FRunItemDefinition Unknown = Shop.Catalog[1];
    Unknown.ItemId = TEXT("OtherItem");
    TestEqual(TEXT("대표 에셋이 같아도 식별자가 다르면 일치하지 않는다"), SavedIndex.Find(Unknown), INDEX_NONE);
    TestTrue(TEXT("전체 저장 검증과 단독 후보 계산이 같다"), SavedTags == ShopTags);
    FRunWeaponSkillRulesState BrokenRules = Fixture.Rules;
    BrokenRules.WeaponQuery = FGameplayTagQuery();
    TestFalse(TEXT("직전 검증과 달리 무기 조건이 사라지면 저장을 거부한다"), RunItemShopCatalog::Validate(Shop, Error, &BrokenRules, &SavedTags));
    TestFalse(TEXT("단독 상점 검사도 무기 조건 누락을 거부한다"), RunItemShopCatalog::Validate(Shop, Error, &BrokenRules));
    TestTrue(TEXT("규칙이 잘못되면 기존 후보를 바꾸지 않는다"), SavedTags == ShopTags);
    if (!TestEqual(TEXT("같은 태그를 가진 상품도 각각 진열할 수 있다"), ShopTags.Num(), Eligible.Num())) return false;
    for (int32 Index = 0; Index < Eligible.Num(); ++Index)
    {
        const FRunItemDefinition& Item = Shop.Catalog[Eligible[Index]];
        FGameplayTagContainer Expected = Item.Tags;
        Expected.AddTag(Item.CatalogRarityTag);
        TestTrue(TEXT("상품 태그와 카탈로그 등급을 개별 추첨과 동일하게 유지한다"), ShopTags[Index] == Expected);
    }
    const FGameplayTagQuery Missing = FGameplayTagQuery::MakeQuery_MatchTag(TAG_ProbabilityExcluded);
    for (const FGameplayTagQuery& Query : {Missing, FGameplayTagQuery::MakeQuery_MatchTag(Shop.Catalog[1].CatalogRarityTag), FGameplayTagQuery::MakeQuery_MatchTag(TAG_ProbabilityEligible)})
    {
        TArray<int32> ProfileIndices;
        if (!RunItemRarityProbabilities::GetEligibleIndices(Shop.Catalog, Shop.RarityProbabilities, Query, ProfileIndices, Error, &Fixture.Rules)) return false;
        const int32 Matches = ShopTags.FilterByPredicate([&Query](const FGameplayTagContainer& Tags) { return Query.Matches(Tags); }).Num();
        TestEqual(TEXT("공통 후보에서 센 수량과 개별 상점 후보 수가 일치한다"), Matches, ProfileIndices.Num());
    }
    TestTrue(TEXT("A valid query with no candidates returns an empty eligible list"), RunItemRarityProbabilities::GetEligibleIndices(Shop.Catalog, Shop.RarityProbabilities, Missing, Eligible, Error, &Fixture.Rules) && Eligible.IsEmpty());
    TArray<FRunItemDefinition> InvalidCatalog = Shop.Catalog;
    InvalidCatalog[1].Asset = InvalidCatalog[0].Asset;
    Eligible = {91, 92};
    TestFalse(TEXT("Invalid catalog data fails shared eligibility"), RunItemRarityProbabilities::GetEligibleIndices(InvalidCatalog, Shop.RarityProbabilities, FGameplayTagQuery(), Eligible, Error, &Fixture.Rules));
    TestTrue(TEXT("Failed eligibility leaves the caller output unchanged"), Eligible == TArray<int32>{91, 92});
    FRunItemShopState InvalidShop = Shop;
    InvalidShop.Catalog = InvalidCatalog;
    const TArray<FGameplayTagContainer> BeforeTags = ShopTags;
    TestFalse(TEXT("중복 상품이 있는 카탈로그는 공통 후보 계산도 실패한다"), RunItemRarityProbabilities::GetEligibleShopTags(InvalidShop, ShopTags, Error, &Fixture.Rules));
    TestTrue(TEXT("공통 후보 계산 실패 시 기존 결과를 유지한다"), ShopTags == BeforeTags);
    if (!TestTrue(TEXT("Specialized stock uses only products that can generate their frozen skills"), RunItemShopCatalog::BeginVisit(Shop, TEXT("Available"), FGameplayTagQuery(), 1, Error, &Fixture.Rules) && Shop.Offers.Num() == 2)) return false;
    Shop.Offers[0].bSold = true;
    const FRunItemShopState Before = Shop;
    const auto ExpectUnchanged = [this, &Shop, &Before]()
    {
        TestTrue(TEXT("A failed transition preserves the full previous profile, sold stock and revision"), FRunItemShopState::StaticStruct()->CompareScriptStruct(&Shop, &Before, 0));
    };
    FRunItemShopState EmptySpecialty = Shop;
    if (!TestTrue(TEXT("A frozen specialty without supported candidates opens with empty stock"), RunItemShopCatalog::BeginVisit(EmptySpecialty, TEXT("Missing"), Missing, 1, Error, &Fixture.Rules) && EmptySpecialty.Offers.IsEmpty() && EmptySpecialty.EquipmentSelectionVersion == 1)) return false;
    SavedTags.Reset();
    TestTrue(TEXT("빈 전문 상점도 정상 방문으로 검증한다"), RunItemShopCatalog::Validate(EmptySpecialty, Error, &Fixture.Rules, &SavedTags));
    TestTrue(TEXT("현재 상점에 맞는 상품이 없어도 전체 후보를 보존한다"), SavedTags == ShopTags);
    FRunItemShopState BrokenStock = Shop;
    BrokenStock.ActiveItemQuery = Missing;
    SavedTags.Reset();
    RunItemShopCatalog::FCatalogIndex Preserved;
    Preserved.Add(Unknown, 0);
    TestFalse(TEXT("진열과 상점 조건이 다르면 저장을 거부한다"), RunItemShopCatalog::Validate(BrokenStock, Error, &Fixture.Rules, &SavedTags, &Preserved));
    TestEqual(TEXT("진열 검증 실패 시 이전 색인을 유지한다"), Preserved.Find(Unknown), 0);
    TestEqual(TEXT("실패한 카탈로그의 상품을 반환하지 않는다"), Preserved.Find(Shop.Catalog[0]), INDEX_NONE);
    TestTrue(TEXT("진열 검증 실패 시 중간 후보 목록을 반환하지 않는다"), SavedTags.IsEmpty());
    const FRunItemShopState BeforeEmptyReroll = EmptySpecialty;
    TestFalse(TEXT("An empty specialty cannot offer a paid reroll"), RunItemShopCatalog::CanReroll(EmptySpecialty, &Fixture.Rules));
    TestFalse(TEXT("The public reroll rejects an empty specialty"), RunItemShopCatalog::Reroll(EmptySpecialty, Error, &Fixture.Rules));
    TestTrue(TEXT("A rejected empty reroll preserves the profile stock revision and price"), FRunItemShopState::StaticStruct()->CompareScriptStruct(&EmptySpecialty, &BeforeEmptyReroll, 0));
    ExpectUnchanged();
    TestFalse(TEXT("A basic profile cannot use the specialized smaller-capacity rule"), RunItemShopCatalog::BeginVisit(Shop, TEXT("Basic"), FGameplayTagQuery(), 0, Error, &Fixture.Rules));
    ExpectUnchanged();
    TestFalse(TEXT("Unknown stock policy versions cannot replace the current visit"), RunItemShopCatalog::BeginVisit(Shop, TEXT("Future"), FGameplayTagQuery(), 2, Error, &Fixture.Rules));
    ExpectUnchanged();
    TestFalse(TEXT("An absent encounter identity cannot replace the current visit"), RunItemShopCatalog::BeginVisit(Shop, NAME_None, FGameplayTagQuery(), 1, Error, &Fixture.Rules));
    ExpectUnchanged();
    FRunItemShopState Overflow = Shop;
    Overflow.Revision = MAX_int32;
    const FRunItemShopState BeforeOverflow = Overflow;
    TestFalse(TEXT("A reroll cannot wrap the revision"), RunItemShopCatalog::Reroll(Overflow, Error, &Fixture.Rules));
    TestTrue(TEXT("A failed reroll preserves the entire saved profile"), FRunItemShopState::StaticStruct()->CompareScriptStruct(&Overflow, &BeforeOverflow, 0));
    Overflow = Shop;
    Overflow.RerollPrice = MAX_int32;
    TestFalse(TEXT("비용이 정수 한도에 이르면 리롤 비활성화"), RunItemShopCatalog::CanReroll(Overflow, &Fixture.Rules));
    TestFalse(TEXT("비용이 넘치는 리롤 거절"), RunItemShopCatalog::Reroll(Overflow, Error, &Fixture.Rules));
    TestEqual(TEXT("비용 한도에서 진열 유지"), Overflow.Revision, Shop.Revision);
    TestEqual(TEXT("비용 한도에서 가격 유지"), Overflow.RerollPrice, MAX_int32);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemShopProfileSaveTest, "ProjectA.Run.Shop.Profiles.FrozenSaveAndLegacyPolicy", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemShopProfileSaveTest::RunTest(const FString& Parameters)
{
    FText Error;
    FRunItemShopState Shop;
    Shop.SchemaVersion = 1;
    Shop.SelectionVersion = 1;
    Shop.Catalog = MakeProbabilityCatalog({5, 0, 0, 0, 2});
    if (!RunItemRarityProbabilities::LoadFromString(DefaultProbabilityCsv(), Shop.RarityProbabilities, Error)) return false;
    const FGameplayTagQuery Orange = FGameplayTagQuery::MakeQuery_MatchTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Rarity.Orange")));
    FProbabilitySkillFixture Fixture;
    if (!RunItemShopCatalog::BeginVisit(Shop, TEXT("FrozenOrange"), Orange, 1, Error, &Fixture.Rules)) return false;
    Shop.Offers[0].bSold = true;
    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    Save->ItemShopState = Shop;
    Save->WeaponSkillRules = Fixture.Rules;
    TArray<uint8> Bytes;
    if (!UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes)) return false;
    TStrongObjectPtr<URunSaveGame> Restored(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestNotNull(TEXT("Specialized stock and its active profile deserialize"), Restored.Get())) return false;
    TestTrue(TEXT("The active profile and its smaller display validate without source CSV"), RunItemShopCatalog::Validate(Restored->ItemShopState, Error, &Restored->WeaponSkillRules));
    TestTrue(TEXT("The active identity capacity policy and query survive together"), Restored->ItemShopState.SelectionVersion == 1 && Restored->ItemShopState.ActiveEncounterId == Shop.ActiveEncounterId && Restored->ItemShopState.ActiveStockPolicyVersion == 1 && Restored->ItemShopState.ActiveItemQuery == Shop.ActiveItemQuery);
    if (!TestEqual(TEXT("The saved specialized display is not expanded to five on load"), Restored->ItemShopState.Offers.Num(), 2)) return false;
    for (int32 Index = 0; Index < Shop.Offers.Num(); ++Index)
    {
        const FRunItemShopOffer& Original = Shop.Offers[Index];
        const FRunItemShopOffer& Loaded = Restored->ItemShopState.Offers[Index];
        TestTrue(TEXT("Saved specialized products retain their IDs sold flags grades and skills"), Original.OfferId == Loaded.OfferId && Original.bSold == Loaded.bSold && RunItemShopCatalog::IsSameDefinition(Original.Item, Loaded.Item));
    }
    TestTrue(TEXT("The restored profile rerolls through its frozen query"), RunItemShopCatalog::Reroll(Restored->ItemShopState, Error, &Restored->WeaponSkillRules) && Restored->ItemShopState.Offers.Num() == 2);
    for (int32 PolicyVersion = 0; PolicyVersion <= 1; ++PolicyVersion)
    {
        FRunItemShopState Legacy;
        Legacy.SchemaVersion = 1;
        Legacy.Catalog = Shop.Catalog;
        if (PolicyVersion == 1) Legacy.RarityProbabilities = Shop.RarityProbabilities;
        if (!TestTrue(TEXT("Both uniform and previously weighted Runs retain legacy five-product displays"), RunItemShopCatalog::Reroll(Legacy, Error) && Legacy.Offers.Num() == 5 && Legacy.SelectionVersion == 0 && Legacy.ActiveEncounterId.IsNone() && Legacy.ActiveItemQuery.IsEmpty())) return false;
        const FRunItemShopState Before = Legacy;
        TestFalse(TEXT("An older Run cannot be silently upgraded by a specialized visit"), RunItemShopCatalog::BeginVisit(Legacy, TEXT("Orange"), Orange, 1, Error));
        TestTrue(TEXT("Legacy stock and policy remain untouched after a rejected upgrade"), FRunItemShopState::StaticStruct()->CompareScriptStruct(&Legacy, &Before, 0));
        Legacy.ActiveEncounterId = TEXT("Injected");
        TestFalse(TEXT("Legacy saves cannot contain a newly injected active profile"), RunItemShopCatalog::Validate(Legacy, Error));
    }
    return true;
}

#endif
