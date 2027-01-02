#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Game/Run/RunCombatRewards.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/TargetRunTypes.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "GAS/CombatGameplayTags.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    const TCHAR* RewardGrades[] = {TEXT("흰색"), TEXT("초록색"), TEXT("파란색"), TEXT("보라색"), TEXT("주황색")};
    const int32 RewardWeights[] = {5000, 3000, 1500, 400, 100};

    struct FCombatRewardFixture
    {
        TStrongObjectPtr<UPackage> Package;
        TStrongObjectPtr<USkillDefinitionDataAsset> Skill;
        FRunItemShopState Shop;
        FRunWeaponSkillRulesState Rules;

        FCombatRewardFixture()
        {
            Package.Reset(CreatePackage(*(TEXT("/Game/User_JeHoon/Validation/T12/CombatRewardSkills_") + FGuid::NewGuid().ToString(EGuidFormats::Digits))));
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
            Rules.WeaponQuery = FGameplayTagQuery::MakeQuery_MatchTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Dagger")));
            FRunWeaponSkillCandidate& Candidate = Rules.Candidates.AddDefaulted_GetRef();
            Candidate.Skill = FSoftObjectPath(Skill.Get());
            Candidate.Tags = Skill->RoundDefinition.EffectTags;
            Candidate.AllowedItemQuery = Rules.WeaponQuery;
            Candidate.BaseWeight = 1.0f;
            Shop.SchemaVersion = 1;
            Shop.RarityProbabilities.SchemaVersion = 1;
            for (int32 Grade = 0; Grade < UE_ARRAY_COUNT(RewardGrades); ++Grade)
            {
                const FGameplayTag Tag = RunItemShopCatalog::ResolveRarityTag(RewardGrades[Grade]);
                FRunWeaponRarityRule& Rarity = Rules.Rarities.AddDefaulted_GetRef();
                Rarity.RarityTag = Tag;
                Rarity.DisplayName = FText::FromString(RewardGrades[Grade]);
                Rarity.BaseWeight = 1.0f;
                FRunItemRarityProbability& Probability = Shop.RarityProbabilities.Entries.AddDefaulted_GetRef();
                Probability.RarityTag = Tag;
                Probability.ProbabilityBasisPoints = RewardWeights[Grade];
                for (int32 Index = 0; Index < 3; ++Index) Shop.Catalog.Add(Item(Shop.Catalog.Num(), Grade));
            }
        }

        FRunItemDefinition Item(int32 Index, int32 Grade, FName Category = TEXT("Item.Weapon.Dagger")) const
        {
            FRunItemDefinition Result;
            Result.Asset = FSoftObjectPath(FString::Printf(TEXT("/Game/User_JeHoon/Validation/T12/CombatRewardItem_%d.CombatRewardItem_%d"), Index, Index));
            Result.DisplayName = FText::FromString(FString::Printf(TEXT("Reward item %d"), Index));
            Result.Tags.AddTag(RunItemShopCatalog::GetWeaponTag());
            Result.Tags.AddTag(FGameplayTag::RequestGameplayTag(Category));
            Result.CatalogRarityTag = RunItemShopCatalog::ResolveRarityTag(RewardGrades[Grade]);
            return Result;
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunCombatRewardBuildTest, "ProjectA.Run.Reward.Items.CommonFrozenPolicy", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunCombatRewardBuildTest::RunTest(const FString& Parameters)
{
    FCombatRewardFixture Fixture;
    FText Error;
    const TArray<int32> GoldRange{12, 5, 9};
    const FGameplayTagQuery FullQuery = FGameplayTagQuery::MakeQuery_MatchTag(RunItemShopCatalog::GetWeaponTag());
    for (int32 PolicyVersion = 0; PolicyVersion <= 1; ++PolicyVersion)
    {
        FRunItemShopState Shop = Fixture.Shop;
        if (PolicyVersion == 0)
        {
            Shop.RarityProbabilities = FRunItemRarityProbabilityState();
            for (FRunItemDefinition& Item : Shop.Catalog) Item.CatalogRarityTag = FGameplayTag();
        }
        const FRunItemShopState OriginalShop = Shop;
        FRandomStream ExpectedRandom(9173);
        FRandomStream ActualRandom = ExpectedRandom;
        TArray<int32> Selected;
        if (!RunItemRarityProbabilities::Select(Shop.Catalog, Shop.RarityProbabilities, FullQuery, 3, false, ExpectedRandom, Selected, Error, &Fixture.Rules, true)) return false;
        TArray<FRunItemDefinition> ExpectedItems;
        for (const int32 Index : Selected)
        {
            FRunItemDefinition Generated;
            if (!RunWeaponSkillRules::Generate(Shop.Catalog[Index], Fixture.Rules, ExpectedRandom, Generated, Error)) return false;
            ExpectedItems.Add(MoveTemp(Generated));
        }
        const int32 ExpectedGold = ExpectedRandom.RandRange(5, 12);
        FRunGoldRewardState Reward;
        if (!TestTrue(TEXT("Combat rewards reuse the saved uniform or weighted item policy"), RunCombatRewards::Build(TEXT("Combat_01"), Shop, Fixture.Rules, GoldRange, ActualRandom, Reward, Error))) return false;
        TestTrue(TEXT("The result has three item choices and one independent gold award"), Reward.SchemaVersion == 2 && Reward.NodeId == TEXT("Combat_01") && Reward.GoldChoices.IsEmpty() && Reward.Claims.IsEmpty() && Reward.ItemChoices.Num() == 3 && Reward.BonusGold == ExpectedGold);
        TestEqual(TEXT("The reward consumes exactly the common item, skill and gold random draws"), ActualRandom.GetCurrentSeed(), ExpectedRandom.GetCurrentSeed());
        TSet<FSoftObjectPath> Assets;
        TSet<FGuid> Ids;
        for (int32 Index = 0; Index < Reward.ItemChoices.Num(); ++Index)
        {
            const FRunItemDefinition& Item = Reward.ItemChoices[Index];
            const FRunItemDefinition& Expected = ExpectedItems[Index];
            TestTrue(TEXT("Each card preserves the common selection's asset grade and granted skill"), Item.Asset == Expected.Asset && Item.RarityTag == Expected.RarityTag && Item.GrantedSkills == Expected.GrantedSkills);
            TestTrue(TEXT("Every generated card has a distinct asset and valid independent identity"), Item.GenerationVersion == 1 && Item.ItemInstanceId.IsValid() && !Assets.Contains(Item.Asset) && !Ids.Contains(Item.ItemInstanceId));
            Assets.Add(Item.Asset);
            Ids.Add(Item.ItemInstanceId);
        }
        TestTrue(TEXT("Generating rewards never modifies the frozen shop or current display"), FRunItemShopState::StaticStruct()->CompareScriptStruct(&Shop, &OriginalShop, 0));
    }
    FRunItemShopState Mixed = Fixture.Shop;
    Mixed.Catalog = {Fixture.Item(0, 0), Fixture.Item(1, 0, TEXT("Item.Weapon.Shield")), Fixture.Item(2, 0, TEXT("Item.Weapon.Bow"))};
    Mixed.SelectionVersion = 1;
    Mixed.ActiveEncounterId = TEXT("UnrelatedOrangeShop");
    Mixed.ActiveItemQuery = FGameplayTagQuery::MakeQuery_MatchTag(RunItemShopCatalog::ResolveRarityTag(TEXT("주황색")));
    Mixed.ActiveStockPolicyVersion = 1;
    FRandomStream Random(107);
    FRunGoldRewardState MixedReward;
    if (!TestTrue(TEXT("Combat rewards include supported shields and bows and ignore an unrelated shop filter"), RunCombatRewards::Build(TEXT("Combat_01"), Mixed, Fixture.Rules, {7, 7, 7}, Random, MixedReward, Error) && MixedReward.ItemChoices.Num() == 3 && MixedReward.BonusGold == 7)) return false;
    for (const FRunItemDefinition& Item : MixedReward.ItemChoices) TestEqual(TEXT("Only items matching the frozen skill weapon query receive skills"), Item.GrantedSkills.Num(), Fixture.Rules.WeaponQuery.Matches(Item.Tags) ? 1 : 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemOriginTest, "ProjectA.Run.Reward.Items.AcquisitionSources", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemOriginTest::RunTest(const FString& Parameters)
{
    FCombatRewardFixture Fixture;
    FRunItemShopState& Shop = Fixture.Shop;
    Shop.SelectionVersion = 1;
    FText Error;
    if (!RunItemShopCatalog::Load(Shop.Catalog, Error))
    {
        AddError(Error.ToString());
        return false;
    }
    int32 Specialties = 0;
    int32 Uniques = 0;
    int32 Trophies = 0;
    TMap<FGameplayTag, int32> TownCounts;
    TMap<FName, int32> MonsterCounts;
    const FGameplayTag Theme = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme"));
    for (const FRunItemDefinition& Item : Shop.Catalog)
    {
        if (Item.Tags.HasTag(RunItemCatalog::GetTownSpecialtyTag()))
        {
            ++Specialties;
            for (const FGameplayTag& Tag : Item.Tags) if (Tag.MatchesTag(Theme)) ++TownCounts.FindOrAdd(Tag);
        }
        else if (Item.Tags.HasTag(RunItemCatalog::GetMonsterUniqueTag()))
        {
            ++Uniques;
            ++MonsterCounts.FindOrAdd(Item.DropMonsterId);
        }
        else if (Item.Tags.HasTag(RunItemCatalog::GetTrophyTag()))
        {
            ++Trophies;
            TestTrue(TEXT("전우의 증표와 시련 보상은 일반과 특수 추첨에서 제외"), Item.Tags.HasTagExact(RunItemCatalog::GetDrawSuspendedTag()) && !RunItemShopCatalog::MatchesStockSource(Item));
        }
        else TestTrue(TEXT("일반 장비의 공통 태그"), Item.Tags.HasTag(RunItemCatalog::GetCommonTag()));
    }
    TestEqual(TEXT("특산품 수"), Specialties, 68);
    TestEqual(TEXT("전우의 증표와 시련 보상 수"), Trophies, 7);
    TestEqual(TEXT("유니크 수"), Uniques, 470);
    TestEqual(TEXT("특산품 원산지 수"), TownCounts.Num(), 42);
    TestEqual(TEXT("전리품 보유 몬스터 수"), MonsterCounts.Num(), 235);
    for (const auto& Pair : TownCounts) TestTrue(Pair.Key.ToString() + TEXT(" 특산품은 두 개 이상"), Pair.Value >= 2);
    for (const auto& Pair : MonsterCounts) TestEqual(Pair.Key.ToString(), Pair.Value, 2);
    TArray<int32> Common;
    if (!RunItemRarityProbabilities::GetEligibleIndices(Shop.Catalog, Shop.RarityProbabilities, FGameplayTagQuery(), Common, Error, &Fixture.Rules, true)) return false;
    int32 SuspendedCommon = 0;
    for (int32 Index = 0; Index < Shop.Catalog.Num(); ++Index)
    {
        const FRunItemDefinition& Item = Shop.Catalog[Index];
        const bool bCommon = Item.Tags.HasTag(RunItemCatalog::GetCommonTag());
        const bool bSuspended = Item.Tags.HasTagExact(RunItemCatalog::GetDrawSuspendedTag());
        if (bCommon && bSuspended) ++SuspendedCommon;
        TestEqual(Item.ItemId.ToString() + TEXT(" 공통 추첨 자격"), Common.Contains(Index), bCommon && !bSuspended);
    }
    TestEqual(TEXT("공통 장비는 추첨 후보 또는 보류로 분류"), Common.Num() + SuspendedCommon, Shop.Catalog.Num() - Specialties - Uniques - Trophies);
    for (FName Cloak : {FName(TEXT("Common_Acc_Dream")), FName(TEXT("Accessory_Orange_FrostLord"))})
    {
        TestTrue(Cloak.ToString() + TEXT(" 신규 추첨 가능"), Common.ContainsByPredicate([&](int32 Index) { return Shop.Catalog[Index].ItemId == Cloak; }));
    }

    // A small shop retains sold slots from its saved stock, then leaves suspended items out on reroll.
    // 후보가 적은 상점도 저장된 판매 완료 칸을 유지하고 리롤부터 보류 상품을 제외합니다.
    FRunItemShopState SmallShop = Shop;
    SmallShop.Catalog.SetNum(5);
    const FGameplayTagQuery AllItems;
    if (!TestTrue(TEXT("다섯 칸 진열 생성"), RunItemShopCatalog::BeginVisit(SmallShop, TEXT("SmallShop"), AllItems, 1, Error, &Fixture.Rules))) return false;
    if (!TestEqual(TEXT("보류 전 상품 수"), SmallShop.Offers.Num(), 5)) return false;
    FRunItemShopOffer& Sold = SmallShop.Offers[0];
    Sold.bSold = true;
    Sold.Item.Tags.AddTag(RunItemCatalog::GetDrawSuspendedTag());
    for (FRunItemDefinition& Base : SmallShop.Catalog)
    {
        if (RunItemShopCatalog::IsSameCatalogItem(Base, Sold.Item)) Base.Tags.AddTag(RunItemCatalog::GetDrawSuspendedTag());
    }
    TArray<FGameplayTagContainer> StockTags;
    TestTrue(TEXT("판매 완료된 보류 상품의 진열 유지"), RunItemShopCatalog::Validate(SmallShop, Error, &Fixture.Rules, &StockTags));
    if (!TestTrue(TEXT("보류 상품이 있는 상점 리롤"), RunItemShopCatalog::Reroll(SmallShop, Error, &Fixture.Rules))) return false;
    TestEqual(TEXT("리롤은 남은 네 종만 진열"), SmallShop.Offers.Num(), 4);
    TestTrue(TEXT("리롤 후 진열 검증"), RunItemShopCatalog::Validate(SmallShop, Error, &Fixture.Rules, &StockTags));
    TestTrue(TEXT("리롤 후 단독 상점 검증"), RunItemShopCatalog::Validate(SmallShop, Error, &Fixture.Rules));

    const FGameplayTagQuery Weapons = FGameplayTagQuery::MakeQuery_MatchTag(RunItemShopCatalog::GetWeaponTag());
    const FGameplayTag Volcano = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Volcano"));
    if (!RunItemShopCatalog::BeginVisit(Shop, TEXT("Shop_Item_Basic"), Weapons, 0, Error, &Fixture.Rules, Volcano)) return false;
    if (!TestEqual(TEXT("구간별 확률이 없는 저장은 공통 무기만 진열"), Shop.Offers.Num(), 5)) return false;
    RunItemShopCatalog::FCatalogIndex SavedIndex;
    TArray<FGameplayTagContainer> EligibleTags;
    if (!TestTrue(TEXT("진열과 보유품 검증이 동일한 카탈로그를 사용한다"), RunItemShopCatalog::Validate(Shop, Error, &Fixture.Rules, &EligibleTags, &SavedIndex))) return false;
    for (int32 Index = 0; Index < Shop.Catalog.Num(); ++Index)
    {
        if (!TestEqual(TEXT("특산품과 몬스터 전리품까지 원래 위치를 찾는다"), SavedIndex.Find(Shop.Catalog[Index]), Index)) return false;
    }
    const FRunItemDefinition* Specialty = Shop.Catalog.FindByPredicate([&Weapons, Volcano](const FRunItemDefinition& Item)
    {
        return Item.Tags.HasTagExact(Volcano)
            && Item.Tags.HasTag(RunItemCatalog::GetTownSpecialtyTag())
            && Weapons.Matches(Item.Tags);
    });
    if (!TestNotNull(TEXT("용암 마을 특산 무기 정의 유지"), Specialty)) return false;
    FRunItemShopState InvalidStock = Shop;
    FRunItemShopOffer Extra;
    Extra.OfferId = TEXT("Specialty");
    FRandomStream ItemRandom(72);
    if (!RunWeaponSkillRules::Generate(*Specialty, Fixture.Rules, ItemRandom, Extra.Item, Error)) return false;
    InvalidStock.Offers.Add(Extra);
    TestFalse(TEXT("추가 특산품 진열 거절"), RunItemShopCatalog::Validate(InvalidStock, Error, &Fixture.Rules));
    InvalidStock.Offers.Pop();
    InvalidStock.Offers[0] = Extra;
    TestFalse(TEXT("공통 상품 칸의 특산품도 거절"), RunItemShopCatalog::Validate(InvalidStock, Error, &Fixture.Rules));
    FRunItemShopState SpecialtyOnly = Shop;
    const FGameplayTagQuery OnlyVolcano = FGameplayTagQuery::MakeQuery_MatchTag(Volcano);
    if (!RunItemShopCatalog::BeginVisit(SpecialtyOnly, TEXT("Shop_Item_Basic"), OnlyVolcano, 1, Error, &Fixture.Rules, Volcano)) return false;
    TestTrue(TEXT("원산지 태그만 일치하면 빈 진열"), SpecialtyOnly.Offers.IsEmpty());
    const FRunItemShopState BeforeReroll = SpecialtyOnly;
    TestFalse(TEXT("공통 상품이 없으면 유료 갱신 비활성"), RunItemShopCatalog::CanReroll(SpecialtyOnly, &Fixture.Rules));
    TestFalse(TEXT("공통 상품이 없으면 갱신 요청 거절"), RunItemShopCatalog::Reroll(SpecialtyOnly, Error, &Fixture.Rules));
    TestTrue(TEXT("거절 후 진열 상태 보존"), FRunItemShopState::StaticStruct()->CompareScriptStruct(&SpecialtyOnly, &BeforeReroll, 0));

    FRunItemShopState Phased;
    Phased.SchemaVersion = Phased.SelectionVersion = 1;
    Phased.Catalog = Shop.Catalog;
    Phased.RarityProbabilities = Shop.RarityProbabilities;
    if (!RunItemRarityProbabilities::LoadTownRarities(Phased.TownRarities, Error)) return false;
    const FGameplayTag Middle = RunTownLayout::GetVisitTag(5);
    if (!RunItemShopCatalog::BeginVisit(Phased, TEXT("Local"), OnlyVolcano, 1, Error, &Fixture.Rules, Volcano, Middle)) return false;
    if (!TestEqual(TEXT("중반 용암 마을의 파랑·보라 특산품만 추첨"), Phased.Offers.Num(), 2)) return false;
    TestTrue(TEXT("특산품도 정상 리롤 가능"), RunItemShopCatalog::CanReroll(Phased, &Fixture.Rules) && RunItemShopCatalog::Reroll(Phased, Error, &Fixture.Rules));
    FRunItemShopState Tampered = Phased;
    Tampered.ActiveTownTag = RunTownLayout::GetBasicTownTag();
    TestFalse(TEXT("다른 원산지 특산품 거절"), RunItemShopCatalog::Validate(Tampered, Error, &Fixture.Rules));
    Tampered = Phased;
    Tampered.ActiveVisitTag = RunTownLayout::GetVisitTag(1);
    TestFalse(TEXT("구간에 없는 등급 거절"), RunItemShopCatalog::Validate(Tampered, Error, &Fixture.Rules));
    Tampered = Phased;
    Tampered.TownRarities[0].Probabilities = Shop.RarityProbabilities;
    TestFalse(TEXT("주황색을 허용한 마을 확률표 거절"), RunItemShopCatalog::Validate(Tampered, Error, &Fixture.Rules));

    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunMonsterLootTest, "ProjectA.Run.Reward.Items.MonsterLoot", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunMonsterLootTest::RunTest(const FString& Parameters)
{
    FCombatRewardFixture Fixture;
    FRunItemShopState& Shop = Fixture.Shop;
    FText Error;
    if (!TestTrue(TEXT("장비 카탈로그 읽기"), RunItemShopCatalog::Load(Shop.Catalog, Error))) return false;
    if (!TestTrue(TEXT("게임용 드롭 표 읽기 ") + Error.ToString(), RunCombatRewards::LoadDropRules(Shop, Error))) return false;
    TestEqual(TEXT("하 난이도 고유 장비 확률 5%"), RunCombatRewards::GetUniqueBasisPoints(Shop, RunPveDifficulty::GetLowTag()), 500);
    TestEqual(TEXT("중 난이도 고유 장비 확률 15%"), RunCombatRewards::GetUniqueBasisPoints(Shop, RunPveDifficulty::GetMediumTag()), 1500);
    TestEqual(TEXT("상 난이도 고유 장비 확률 35%"), RunCombatRewards::GetUniqueBasisPoints(Shop, RunPveDifficulty::GetHighTag()), 3500);
    TestEqual(TEXT("출전 후보 전 종에 드롭 규칙이 있다"), Shop.DropRules.Num(), 235);
    int32 UniqueSpecies = 0;
    FRandomStream SpeciesRandom(831);
    FRunItemShopState Guaranteed = Shop;
    for (FRunMonsterDropRate& Rate : Guaranteed.DropRates) Rate.UniqueBasisPoints = 10000;
    TSet<FName> DrawnUniques;
    for (const FRunMonsterDropRule& Rule : Shop.DropRules)
    {
        TestTrue(Rule.MonsterId.ToString() + TEXT("의 일반 장비 추첨 가능"), !RunCombatRewards::FindMonsterDrops(Shop, Rule.MonsterId, false).IsEmpty());
        const TArray<int32> Unique = RunCombatRewards::FindMonsterDrops(Shop, Rule.MonsterId, true);
        if (Rule.UniqueItemIds.IsEmpty())
        {
            TestTrue(Rule.MonsterId.ToString() + TEXT(" 미편성 몬스터의 다른 종 고유 장비 차단"), Unique.IsEmpty());
            continue;
        }
        ++UniqueSpecies;
        if (!TestEqual(Rule.MonsterId.ToString() + TEXT(" 조건을 만족한 고유 장비 한 쌍"), Unique.Num(), 2)) return false;
        TArray<FRunMonsterDefinition> Single;
        Single.AddDefaulted_GetRef().MonsterId = Rule.MonsterId;
        const RunCombatRewards::FLootEncounter Only{Single, RunPveDifficulty::GetHighTag()};
        for (int32 Attempt = 0; Attempt < 64; ++Attempt)
        {
            FRunGoldRewardState Result;
            const bool bBuilt = RunCombatRewards::BuildLoot(TEXT("Combat_01"), Guaranteed, Fixture.Rules, {5, 7, 10}, Only, SpeciesRandom, Result, Error);
            if (!TestTrue(Rule.MonsterId.ToString() + Error.ToString(), bBuilt)
                || !TestEqual(Rule.MonsterId.ToString() + TEXT(" 일반·고유 장비 한 개씩"), Result.ItemChoices.Num(), 2)) return false;
            const FRunItemDefinition& RewardItem = Result.ItemChoices[1];
            TestTrue(Rule.MonsterId.ToString() + TEXT(" 실제 지급 장비의 소유 종과 사본 ID"), RewardItem.DropMonsterId == Rule.MonsterId && RewardItem.ItemInstanceId.IsValid());
            DrawnUniques.Add(RewardItem.ItemId);
            if (DrawnUniques.Contains(Rule.UniqueItemIds[0]) && DrawnUniques.Contains(Rule.UniqueItemIds[1])) break;
        }
    }
    TestEqual(TEXT("고유 장비가 구현된 종"), UniqueSpecies, 235);
    TestEqual(TEXT("모든 고유 전리품을 실제로 생성"), DrawnUniques.Num(), UniqueSpecies * 2);
    FRunItemShopState Repeated = Shop;
    FRunMonsterDropRule* Duplicate = Repeated.DropRules.FindByPredicate([](const auto& Entry) { return Entry.UniqueItemIds.Num() == 2; });
    if (!TestNotNull(TEXT("중복 검사할 고유 장비 한 쌍"), Duplicate)) return false;
    Duplicate->UniqueItemIds[1] = Duplicate->UniqueItemIds[0];
    TestFalse(TEXT("한 고유 장비의 확률을 중복 기입한 저장 거절"), RunCombatRewards::ValidateDropRules(Repeated, Error));

    const FString DropHeader = TEXT("몬스터 ID,일반 장비 ID,고유 장비 ID\n");
    const FString RateHeader = TEXT("난이도 태그,고유 확률(만분율)\n");
    const FString Wolf = TEXT("Wolf,Common_Dagger_Hide;Common_Head_ScoutRelay,Drop_Wolf_Accessory;Drop_Wolf_Head\n");
    const FString Always = TEXT("Encounter.Combat.PvE.Difficulty.High,10000\n");
    const auto Load = [&Shop, &Error](const FString& Drops, const FString& Rates) { return RunCombatRewards::LoadDropRulesFromString(Drops, Rates, Shop, Error); };
    const FRunItemShopState Before = Shop;
    TestFalse(TEXT("다른 종의 고유 장비 거절"), Load(DropHeader + Wolf.Replace(TEXT("Wolf,Common"), TEXT("Bear,Common")), RateHeader + Always));
    TestFalse(TEXT("고유 장비를 일반 후보로 지정하면 거절"), Load(DropHeader + TEXT("Wolf,Drop_Wolf_Head,\n"), RateHeader + Always));
    TestFalse(TEXT("없는 장비 거절"), Load(DropHeader + TEXT("Wolf,Unknown_Item,\n"), RateHeader + Always));
    TestFalse(TEXT("같은 종 중복 거절"), Load(DropHeader + Wolf + Wolf, RateHeader + Always));
    TestFalse(TEXT("범위를 넘는 확률 거절"), Load(DropHeader + Wolf, RateHeader + Always.Replace(TEXT("10000"), TEXT("10001"))));
    TestTrue(TEXT("거절한 표는 기존 규칙을 바꾸지 않는다"), FRunItemShopState::StaticStruct()->CompareScriptStruct(&Before, &Shop, 0));
    if (!TestTrue(TEXT("시험용 드롭 표 읽기 ") + Error.ToString(), Load(DropHeader + Wolf + TEXT("Wasp,Common_Bow_Scout,\n"), RateHeader + Always))) return false;

    TArray<FRunMonsterDefinition> Roster;
    for (const FName MonsterId : {FName(TEXT("Wasp")), FName(TEXT("Wasp")), FName(TEXT("Wolf"))}) Roster.AddDefaulted_GetRef().MonsterId = MonsterId;
    const RunCombatRewards::FLootEncounter High{Roster, RunPveDifficulty::GetHighTag()};
    const RunCombatRewards::FLootEncounter Low{Roster, RunPveDifficulty::GetLowTag()};
    const TArray<int32> Gold{5, 7, 10};
    const RunCombatRewards::FLootEncounter Portrait{Roster, RunPveDifficulty::GetHighTag(), true};
    FRandomStream OriginalSeed(227);
    FRandomStream PortraitSeed(227);
    FRunGoldRewardState OriginalLoot;
    FRunGoldRewardState Painted;
    if (!TestTrue(TEXT("담의 초상화 대조군"), RunCombatRewards::BuildLoot(TEXT("Combat_01"), Guaranteed, Fixture.Rules, Gold, High, OriginalSeed, OriginalLoot, Error))) return false;
    if (!TestTrue(TEXT("담의 초상화 일반 장비 후보 추가"), RunCombatRewards::BuildLoot(TEXT("Combat_01"), Guaranteed, Fixture.Rules, Gold, Portrait, PortraitSeed, Painted, Error))) return false;
    if (!TestTrue(TEXT("일반 둘과 추가 고유 한 점"), Painted.IsPortrait() && Painted.ItemChoices.Num() == 3)) return false;
    TestEqual(TEXT("담의 초상화 골드 보존"), Painted.BonusGold, OriginalLoot.BonusGold);
    TestEqual(TEXT("담의 초상화 기본 일반 장비 보존"), Painted.ItemChoices[0].ItemId, OriginalLoot.ItemChoices[0].ItemId);
    TestEqual(TEXT("담의 초상화 고유 장비 보존"), Painted.ItemChoices[2].ItemId, OriginalLoot.ItemChoices[1].ItemId);
    TestTrue(TEXT("같은 등급의 서로 다른 선택지"), Painted.ItemChoices[0].ItemId != Painted.ItemChoices[1].ItemId && Painted.ItemChoices[0].RarityTag == Painted.ItemChoices[1].RarityTag);
    TestTrue(TEXT("둘째 선택 시 첫째 제외, 고유 장비 자동 수령"), !Painted.Grants(1, 0) && Painted.Grants(1, 1)
        && Painted.Grants(1, 2) && !Painted.CanPick(2));
    TestFalse(TEXT("담의 약속 없는 저장에서 보상 변조 거절"), RunCombatRewards::ValidateLoot(Painted, Guaranteed, Fixture.Rules, Gold, High, Error));
    Painted.ItemChoices.Swap(1, 2);
    TestFalse(TEXT("추가 선택지에 고유 장비 삽입 거절"), RunCombatRewards::ValidateLoot(Painted, Guaranteed, Fixture.Rules, Gold, Portrait, Error));
    FRandomStream Random(227);
    TMap<FName, int32> Commons;
    FRunGoldRewardState Reward;
    for (int32 Draw = 0; Draw < 400; ++Draw)
    {
        if (!TestTrue(TEXT("전리품 생성 ") + Error.ToString(), RunCombatRewards::BuildLoot(TEXT("Combat_01"), Shop, Fixture.Rules, Gold, High, Random, Reward, Error))) return false;
        if (!TestTrue(TEXT("확률 100%면 일반과 고유를 하나씩 얻는다"), Reward.IsLoot() && Reward.ItemChoices.Num() == 2 && Reward.ItemChoices[1].DropMonsterId == TEXT("Wolf"))) return false;
        ++Commons.FindOrAdd(Reward.ItemChoices[0].ItemId);
    }
    // The species is drawn evenly before its item, so the single wasp candidate appears in about half the draws.
    // 종을 먼저 균등하게 뽑으므로 후보가 하나인 말벌 장비가 절반쯤 나옵니다.
    TestEqual(TEXT("두 종의 일반 후보가 모두 나온다"), Commons.Num(), 3);
    TestTrue(TEXT("마릿수나 후보 수가 종의 확률을 바꾸지 않는다"), FMath::IsWithinInclusive(Commons.FindRef(TEXT("Common_Bow_Scout")), 160, 240));

    FRunGoldRewardState LowReward;
    if (!TestTrue(TEXT("확률이 없는 난이도의 전리품 생성"), RunCombatRewards::BuildLoot(TEXT("Combat_01"), Shop, Fixture.Rules, Gold, Low, Random, LowReward, Error))) return false;
    TestEqual(TEXT("확률이 없으면 일반 장비만 얻는다"), LowReward.ItemChoices.Num(), 1);
    TestFalse(TEXT("고유 확률이 없는 난이도의 고유 장비 거절"), RunCombatRewards::ValidateLoot(Reward, Shop, Fixture.Rules, Gold, Low, Error));

    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    Save->ItemShopState = Shop;
    Save->WeaponSkillRules = Fixture.Rules;
    Save->GoldRewardState = Reward;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("드롭 규칙과 전리품 저장"), UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Restored(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestNotNull(TEXT("전리품 복원"), Restored.Get())) return false;
    TestTrue(TEXT("복원한 전리품은 다시 뽑지 않아도 유효하다"), RunCombatRewards::ValidateLoot(Restored->GoldRewardState, Restored->ItemShopState, Restored->WeaponSkillRules, Gold, High, Error));
    FRunGoldRewardState Swapped = Reward;
    Swapped.ItemChoices.Swap(0, 1);
    TestFalse(TEXT("일반 자리에 놓인 고유 장비 거절"), RunCombatRewards::ValidateLoot(Swapped, Shop, Fixture.Rules, Gold, High, Error));
    TArray<FRunMonsterDefinition> Others;
    Others.AddDefaulted_GetRef().MonsterId = TEXT("Bear");
    const RunCombatRewards::FLootEncounter Other{Others, RunPveDifficulty::GetHighTag()};
    TestFalse(TEXT("처치하지 않은 종의 전리품 거절"), RunCombatRewards::ValidateLoot(Reward, Shop, Fixture.Rules, Gold, Other, Error));
    FRunGoldRewardState Untouched = Reward;
    const int32 Seed = Random.GetCurrentSeed();
    TestFalse(TEXT("드롭 규칙이 없는 편성은 전리품을 만들지 않는다"), RunCombatRewards::BuildLoot(TEXT("Combat_01"), Shop, Fixture.Rules, Gold, Other, Random, Untouched, Error));
    TestTrue(TEXT("실패하면 출력과 난수를 바꾸지 않는다"), Random.GetCurrentSeed() == Seed && FRunGoldRewardState::StaticStruct()->CompareScriptStruct(&Untouched, &Reward, 0));

    TArray<FRunPveDifficultyOffer> Offers;
    Offers.AddDefaulted_GetRef().EnemyRoster = Roster;
    Offers[0].DifficultyTag = RunPveDifficulty::GetHighTag();
    RunCombatRewards::BuildPreviews(Shop, Offers);
    TestTrue(TEXT("게시판은 종마다 후보를 한 번씩 보여준다"), Offers[0].Drops.Num() == 2 && Offers[0].Drops[0].CommonItems.Num() == 1 && Offers[0].Drops[1].UniqueItems.Num() == 2 && Offers[0].UniqueBasisPoints == 10000);
    Offers[0].EnemyRoster.Pop();
    RunCombatRewards::BuildPreviews(Shop, Offers);
    TestTrue(TEXT("고유 장비가 없는 편성은 설정 확률이 100%라도 0%로 표시한다"), Offers[0].Drops.Num() == 1 && Offers[0].UniqueBasisPoints == 0);
    FRunGoldRewardState CommonOnly;
    const RunCombatRewards::FLootEncounter NoUnique{Offers[0].EnemyRoster, RunPveDifficulty::GetHighTag()};
    if (!TestTrue(TEXT("고유 후보가 없는 상 난이도 전리품 생성"), RunCombatRewards::BuildLoot(TEXT("Combat_01"), Shop, Fixture.Rules, Gold, NoUnique, Random, CommonOnly, Error))) return false;
    TestEqual(TEXT("미리보기와 같이 일반만 지급"), CommonOnly.ItemChoices.Num(), 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunPlunderTest, "ProjectA.Run.Reward.Items.Plunder", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunPlunderTest::RunTest(const FString& Parameters)
{
    FCombatRewardFixture Fixture;
    FRunItemShopState& Shop = Fixture.Shop;
    FText Error;
    if (!TestTrue(TEXT("장비 카탈로그 읽기"), RunItemShopCatalog::Load(Shop.Catalog, Error))) return false;
    // Suspend a test item explicitly so the plunder restriction remains covered after the cloaks return to the pool.
    // 망토의 추첨이 재개된 뒤에도 보류품 약탈 제한을 검사하도록 시험 카탈로그에서 직접 보류합니다.
    FRunItemDefinition* Suspended = Shop.Catalog.FindByPredicate([](const FRunItemDefinition& Item) { return Item.ItemId == TEXT("Accessory_Orange_FrostLord"); });
    if (!TestNotNull(TEXT("약탈 보류 시험용 망토"), Suspended)) return false;
    Suspended->Tags.AddTag(RunItemCatalog::GetDrawSuspendedTag());
    FPartySnapshot Opponent;
    FPartySnapshotMember& First = Opponent.Members.AddDefaulted_GetRef();
    First.ClassId = TEXT("Warrior");
    First.EquipmentIds = {TEXT("Weapon_Sword_White"), TEXT("Shield_White"), TEXT("Drop_Wolf_Head"), TEXT("Accessory_Orange_FrostLord")};
    FPartySnapshotMember& Second = Opponent.Members.AddDefaulted_GetRef();
    Second.ClassId = TEXT("Warrior");
    Second.EquipmentIds = {TEXT("Weapon_Sword_White"), TEXT("Common_Body_Hide")};
    const TSet<FName> Allowed{TEXT("Weapon_Sword_White"), TEXT("Shield_White"), TEXT("Drop_Wolf_Head"), TEXT("Common_Body_Hide")};
    FRandomStream Random(51);
    TMap<FName, int32> Seen;
    FRunGoldRewardState Reward;
    for (int32 Draw = 0; Draw < 200; ++Draw)
    {
        if (!TestTrue(TEXT("약탈 후보 생성 ") + Error.ToString(), RunCombatRewards::BuildPlunder(TEXT("Combat_02"), Shop, Fixture.Rules, Opponent, Random, Reward, Error))) return false;
        TSet<FName> Offered;
        for (const FRunItemDefinition& Item : Reward.ItemChoices)
        {
            Offered.Add(Item.ItemId);
            ++Seen.FindOrAdd(Item.ItemId);
        }
        if (!TestTrue(TEXT("착용 장비에서 서로 다른 세 가지를 골드 없이 제시한다"), Reward.IsPlunder() && Offered.Num() == 3 && Allowed.Includes(Offered) && Reward.BonusGold == 0)) return false;
    }
    TestEqual(TEXT("추첨 보류품을 뺀 네 종이 모두 후보다"), Seen.Num(), 4);
    TestTrue(TEXT("두 명이 같은 장비를 입어도 한 종으로 센다"), FMath::IsWithinInclusive(Seen.FindRef(TEXT("Weapon_Sword_White")), 125, 175));
    TestEqual(TEXT("상대의 착용 장비는 그대로 남는다"), Opponent.Members[0].EquipmentIds.Num(), 4);
    FPartySnapshot Duel = Opponent;
    Duel.Members[1].FormationSlot = 1;
    Duel.Members[1].EquipmentIds = {TEXT("Common_Body_Hide")};
    FRandomStream DuelSeed(782);
    FRunGoldRewardState Priority;
    if (!TestTrue(TEXT("진의 약속 상대 착용품을 우선 추첨"), RunCombatRewards::BuildPlunder(TEXT("Combat_02"), Shop, Fixture.Rules, Duel, DuelSeed, Priority, Error, 1))) return false;
    if (!TestEqual(TEXT("진의 약탈 후보도 최대 세 개"), Priority.ItemChoices.Num(), 3)) return false;
    TestEqual(TEXT("두 번째 상대가 착용한 갑옷을 우선 포함"), Priority.ItemChoices[0].ItemId, FName(TEXT("Common_Body_Hide")));
    TestFalse(TEXT("진의 약탈도 선택한 한 점만 수령"), Priority.Grants(0, 1));
    Priority.ItemChoices.Swap(0, 1);
    TestFalse(TEXT("약속 상대가 착용하지 않은 장비 우선 지정 거절"), RunCombatRewards::ValidatePlunder(Priority, Shop, Fixture.Rules, Duel, Error, 1));
    FPartySnapshot Changed = Opponent;
    Changed.Members[0].EquipmentIds.Reset();
    Changed.Members[1].EquipmentIds.Reset();
    TestFalse(TEXT("상대가 입지 않은 장비 거절"), RunCombatRewards::ValidatePlunder(Reward, Shop, Fixture.Rules, Changed, Error));
    FRunGoldRewardState None;
    TestTrue(TEXT("착용 장비가 없으면 빈 보상"), RunCombatRewards::BuildPlunder(TEXT("Combat_02"), Shop, Fixture.Rules, Changed, Random, None, Error) && None.SchemaVersion == 0 && None.NodeId.IsNone());
    Changed.Members[0].EquipmentIds = {TEXT("Shield_White")};
    FRunGoldRewardState Single;
    TestTrue(TEXT("한 종이면 하나만 제시"), RunCombatRewards::BuildPlunder(TEXT("Combat_02"), Shop, Fixture.Rules, Changed, Random, Single, Error) && Single.ItemChoices.Num() == 1 && Single.HasValidChoiceCount());
    for (FPartySnapshotMember& Member : Opponent.Members) Member.bPartyMirror = true;
    TestTrue(TEXT("자기 파티 복제전은 약탈 없음"), RunCombatRewards::BuildPlunder(TEXT("Combat_02"), Shop, Fixture.Rules, Opponent, Random, None, Error) && None.SchemaVersion == 0);
    TestFalse(TEXT("복제 상대의 약탈 저장 거절"), RunCombatRewards::ValidatePlunder(Reward, Shop, Fixture.Rules, Opponent, Error));

    FRunTargetState State;
    State.PvpMatch.SchemaVersion = 1;
    TestFalse(TEXT("상대 미배정은 무료 리롤 없음"), RunCombatRewards::GrantsFreeReroll(State, 1, Shop));
    State.PvpMatch.Rounds.SetNum(10);
    State.PvpMatch.Rounds[0].Snapshot = Changed;
    TestFalse(TEXT("약탈 후보가 한 개라도 있으면 무료 리롤 없음"), RunCombatRewards::GrantsFreeReroll(State, 1, Shop));
    State.PvpMatch.Rounds[0].Snapshot.Members[0].EquipmentIds.Reset();
    TestTrue(TEXT("실제 상대의 착용 장비가 없으면 무료 리롤"), RunCombatRewards::GrantsFreeReroll(State, 1, Shop));
    State.PvpMatch.Rounds[0].Snapshot.Members[0].EquipmentIds = {TEXT("Accessory_Orange_FrostLord")};
    TestTrue(TEXT("추첨 보류 장비뿐인 상대도 무료 리롤"), RunCombatRewards::GrantsFreeReroll(State, 1, Shop));
    State.PvpMatch.Rounds[0].Snapshot = Opponent;
    State.PvpMatch.Rounds.Last().Snapshot = Opponent;
    TestTrue(TEXT("파티 복제전은 무료 리롤"), RunCombatRewards::GrantsFreeReroll(State, 1, Shop));
    TestFalse(TEXT("목표 승수를 채운 복제전은 무료 리롤 없음"), RunCombatRewards::GrantsFreeReroll(State, 19, Shop));
    TestTrue(TEXT("9승째까지 약탈 허용"), RunCombatRewards::AllowsPlunder(State, 1) && RunCombatRewards::AllowsPlunder(State, 17));
    TestFalse(TEXT("10승째는 약탈 없음"), RunCombatRewards::AllowsPlunder(State, 19));
    TestFalse(TEXT("PvE는 약탈 없음"), RunCombatRewards::AllowsPlunder(State, 2));
    State.LostCombats = {1};
    TestFalse(TEXT("복제전에서 패배하면 무료 리롤 없음"), RunCombatRewards::GrantsFreeReroll(State, 1, Shop));
    TestTrue(TEXT("패배로 최종 승리가 밀리면 10번째 전투가 9승째이므로 무료 리롤"), RunCombatRewards::GrantsFreeReroll(State, 19, Shop));
    TestTrue(TEXT("진 PvP는 약탈이 없고 최종 승리가 한 구간 밀린다"), !RunCombatRewards::AllowsPlunder(State, 1) && RunCombatRewards::AllowsPlunder(State, 19) && !RunCombatRewards::AllowsPlunder(State, 21));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunCombatRewardAtomicityTest, "ProjectA.Run.Reward.Items.InvalidInputsAndAtomicity", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunCombatRewardAtomicityTest::RunTest(const FString& Parameters)
{
    FCombatRewardFixture Fixture;
    FRunGoldRewardState Previous;
    Previous.SchemaVersion = 1;
    Previous.NodeId = TEXT("ExistingReward");
    Previous.GoldChoices = {5, 7, 10};
    const auto ExpectFailure = [this, &Previous](FName NodeId, const FRunItemShopState& Shop, const FRunWeaponSkillRulesState& Rules, const TArray<int32>& GoldRange)
    {
        FText Error;
        FRunGoldRewardState Output = Previous;
        FRandomStream Random(319);
        const int32 OriginalSeed = Random.GetCurrentSeed();
        TestFalse(TEXT("Invalid or insufficient reward inputs are rejected"), RunCombatRewards::Build(NodeId, Shop, Rules, GoldRange, Random, Output, Error));
        TestFalse(TEXT("Rejected reward generation provides an explanation"), Error.IsEmpty());
        TestTrue(TEXT("Failure preserves all prior output fields"), FRunGoldRewardState::StaticStruct()->CompareScriptStruct(&Previous, &Output, 0));
        TestEqual(TEXT("Failure preserves the caller random stream"), Random.GetCurrentSeed(), OriginalSeed);
    };
    ExpectFailure(NAME_None, Fixture.Shop, Fixture.Rules, {5, 7, 10});
    ExpectFailure(TEXT("Combat_01"), Fixture.Shop, Fixture.Rules, {});
    ExpectFailure(TEXT("Combat_01"), Fixture.Shop, Fixture.Rules, {0, 7, 10});
    ExpectFailure(TEXT("Combat_01"), Fixture.Shop, Fixture.Rules, {5, 7, 1001});
    FRunItemShopState Invalid = Fixture.Shop;
    Invalid.SchemaVersion = 0;
    ExpectFailure(TEXT("Combat_01"), Invalid, Fixture.Rules, {5, 7, 10});
    Invalid = Fixture.Shop;
    Invalid.Catalog.SetNum(2);
    ExpectFailure(TEXT("Combat_01"), Invalid, Fixture.Rules, {5, 7, 10});
    Invalid = Fixture.Shop;
    Invalid.Catalog[1].Asset = Invalid.Catalog[0].Asset;
    ExpectFailure(TEXT("Combat_01"), Invalid, Fixture.Rules, {5, 7, 10});
    Invalid = Fixture.Shop;
    Invalid.RarityProbabilities.Entries[0].ProbabilityBasisPoints = -1;
    ExpectFailure(TEXT("Combat_01"), Invalid, Fixture.Rules, {5, 7, 10});
    FRunWeaponSkillRulesState Insufficient = Fixture.Rules;
    Insufficient.SkillCount = 2;
    ExpectFailure(TEXT("Combat_01"), Fixture.Shop, Insufficient, {5, 7, 10});
    ExpectFailure(TEXT("Combat_01"), Fixture.Shop, FRunWeaponSkillRulesState(), {5, 7, 10});
    FText Error;
    FRandomStream Random(431);
    FRunGoldRewardState Reward;
    if (!RunCombatRewards::Build(TEXT("Combat_01"), Fixture.Shop, Fixture.Rules, {5, 7, 10}, Random, Reward, Error)) return false;
    for (int32 Mutation = 0; Mutation < 11; ++Mutation)
    {
        FRunGoldRewardState Altered = Reward;
        switch (Mutation)
        {
        case 0: Altered.SchemaVersion = 1; break;
        case 1: Altered.NodeId = NAME_None; break;
        case 2: Altered.GoldChoices.Add(5); break;
        case 3: Altered.ItemChoices.Pop(); break;
        case 4: Altered.BonusGold = 4; break;
        case 5: Altered.BonusGold = 11; break;
        case 6: Altered.ItemChoices[1] = Altered.ItemChoices[0]; break;
        case 7: Altered.ItemChoices[1].ItemInstanceId = Altered.ItemChoices[0].ItemInstanceId; break;
        case 8: Altered.ItemChoices[0].DisplayName = FText::FromString(TEXT("Changed reward")); break;
        case 9: Altered.ItemChoices[0].GrantedSkills.Reset(); break;
        case 10: Altered.ItemChoices[0].Asset = FSoftObjectPath(TEXT("/Game/User_JeHoon/Validation/T12/Unknown.Unknown")); break;
        }
        TestFalse(TEXT("Malformed saved choices cannot pass frozen reward validation"), RunCombatRewards::Validate(Altered, Fixture.Shop, Fixture.Rules, {5, 7, 10}, Error));
    }
    FRunItemShopState ZeroProbability = Fixture.Shop;
    const FGameplayTag BlockedGrade = Reward.ItemChoices[0].CatalogRarityTag;
    const int32 BlockedIndex = ZeroProbability.RarityProbabilities.Entries.IndexOfByPredicate([BlockedGrade](const FRunItemRarityProbability& Entry) { return Entry.RarityTag == BlockedGrade; });
    const int32 ReceivingIndex = (BlockedIndex + 1) % ZeroProbability.RarityProbabilities.Entries.Num();
    ZeroProbability.RarityProbabilities.Entries[ReceivingIndex].ProbabilityBasisPoints += ZeroProbability.RarityProbabilities.Entries[BlockedIndex].ProbabilityBasisPoints;
    ZeroProbability.RarityProbabilities.Entries[BlockedIndex].ProbabilityBasisPoints = 0;
    TestFalse(TEXT("Saved rewards cannot contain a grade excluded by their frozen probabilities"), RunCombatRewards::Validate(Reward, ZeroProbability, Fixture.Rules, {5, 7, 10}, Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunCombatRewardSaveTest, "ProjectA.Run.Reward.Items.FrozenSerialization", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunCombatRewardSaveTest::RunTest(const FString& Parameters)
{
    FCombatRewardFixture Fixture;
    FText Error;
    FRandomStream Random(809);
    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    Save->ItemShopState = Fixture.Shop;
    Save->WeaponSkillRules = Fixture.Rules;
    if (!RunCombatRewards::Build(TEXT("Combat_01"), Save->ItemShopState, Save->WeaponSkillRules, {5, 7, 10}, Random, Save->GoldRewardState, Error)) return false;
    FRunGoldRewardClaim& Claim = Save->GoldRewardState.Claims.AddDefaulted_GetRef();
    Claim.CharacterId = FGuid::NewGuid();
    Claim.ChoiceIndex = 1;
    FRunPartyMember& Member = Save->Party.AddDefaulted_GetRef();
    Member.CharacterId = Claim.CharacterId;
    Member.Items.Add(Save->GoldRewardState.ItemChoices[Claim.ChoiceIndex]);
    Member.Gold = Save->GoldRewardState.BonusGold;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Frozen reward cards gold and claim serialize with their catalog and rules"), UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Restored(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestNotNull(TEXT("The item reward SaveGame can be restored"), Restored.Get())) return false;
    if (!TestTrue(TEXT("Restored item rewards validate without rebuilding or consulting source CSV"), RunCombatRewards::Validate(Restored->GoldRewardState, Restored->ItemShopState, Restored->WeaponSkillRules, {5, 7, 10}, Error))) return false;
    TestTrue(TEXT("Version node and random gold survive exactly"), Restored->GoldRewardState.SchemaVersion == 2 && Restored->GoldRewardState.NodeId == Save->GoldRewardState.NodeId && Restored->GoldRewardState.BonusGold == Save->GoldRewardState.BonusGold);
    for (int32 Index = 0; Index < Save->GoldRewardState.ItemChoices.Num(); ++Index) TestTrue(TEXT("Every displayed card preserves its generated ID grade skill and name"), RunItemShopCatalog::IsSameDefinition(Save->GoldRewardState.ItemChoices[Index], Restored->GoldRewardState.ItemChoices[Index]));
    TestTrue(TEXT("The selected exact copy and independent gold survive together"), Restored->GoldRewardState.Claims.Num() == 1 && Restored->GoldRewardState.Claims[0].ChoiceIndex == 1 && Restored->GoldRewardState.Claims[0].CharacterId == Claim.CharacterId && Restored->Party.Num() == 1 && Restored->Party[0].Items.Num() == 1 && RunItemShopCatalog::IsSameDefinition(Restored->GoldRewardState.ItemChoices[1], Restored->Party[0].Items[0]) && Restored->Party[0].Gold == Restored->GoldRewardState.BonusGold);
    Save->GoldRewardState = FRunGoldRewardState();
    Save->GoldRewardState.SchemaVersion = 1;
    Save->GoldRewardState.GoldChoices = {5, 7, 10};
    if (!UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes)) return false;
    TStrongObjectPtr<URunSaveGame> Legacy(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestNotNull(TEXT("Historical gold-only reward values remain serializable"), Legacy.Get())) return false;
    TestTrue(TEXT("New item and bonus fields remain empty in a legacy reward"), Legacy->GoldRewardState.SchemaVersion == 1 && Legacy->GoldRewardState.GoldChoices == TArray<int32>{5, 7, 10} && Legacy->GoldRewardState.ItemChoices.IsEmpty() && Legacy->GoldRewardState.BonusGold == 0);
    return true;
}

#endif
