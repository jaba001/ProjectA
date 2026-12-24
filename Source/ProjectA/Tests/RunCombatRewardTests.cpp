#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Game/Run/RunCombatRewards.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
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
        else TestTrue(TEXT("일반 장비의 공통 태그"), Item.Tags.HasTag(RunItemCatalog::GetCommonTag()));
    }
    TestEqual(TEXT("특산품 수"), Specialties, 58);
    TestEqual(TEXT("유니크 수"), Uniques, 24);
    TestEqual(TEXT("특산품 원산지 수"), TownCounts.Num(), 38);
    TestEqual(TEXT("전리품 보유 몬스터 수"), MonsterCounts.Num(), 12);
    for (const auto& Pair : TownCounts) TestTrue(Pair.Key.ToString() + TEXT(" 특산품은 두 개 이상"), Pair.Value >= 2);
    for (const auto& Pair : MonsterCounts) TestEqual(Pair.Key.ToString(), Pair.Value, 2);
    TArray<int32> Common;
    if (!RunItemRarityProbabilities::GetEligibleIndices(Shop.Catalog, Shop.RarityProbabilities, FGameplayTagQuery(), Common, Error, &Fixture.Rules, true)) return false;
    TestEqual(TEXT("보류 장비를 제외한 공통 풀의 장착 가능 후보"), Common.Num(), 321);
    for (int32 Index : Common) TestTrue(TEXT("특산품·유니크 제외"), Shop.Catalog[Index].Tags.HasTag(RunItemCatalog::GetCommonTag()));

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

    TArray<FRunMonsterDefinition> Roster;
    Roster.AddDefaulted_GetRef().MonsterId = TEXT("Wolf");
    TestTrue(TEXT("편성에 없는 몬스터 전리품 제외"), RunCombatRewards::FindMonsterDrops(Shop, Roster, TEXT("Bear")).IsEmpty());
    const TArray<int32> Drops = RunCombatRewards::FindMonsterDrops(Shop, Roster, TEXT("Wolf"));
    if (!TestEqual(TEXT("편성에 포함된 늑대의 전리품 후보"), Drops.Num(), 2)) return false;
    const RunCombatRewards::FHuntEncounter Hunt{Roster, 1};
    const FString Header = TEXT("PvE 번호,사냥 목표 몬스터 ID,전리품 ID,드롭 확률(만분율)\n");
    const FString First = FString::Printf(TEXT("1,Wolf,%s,10000\n"), *Shop.Catalog[Drops[0]].ItemId.ToString());
    const FString Second = FString::Printf(TEXT("1,Wolf,%s,1\n"), *Shop.Catalog[Drops[1]].ItemId.ToString());
    TestTrue(TEXT("미지정 사냥 규칙 허용"), RunCombatRewards::LoadHuntRulesFromString(Header, Shop, Error));
    TestFalse(TEXT("합산 확률 초과 거부"), RunCombatRewards::LoadHuntRulesFromString(Header + First + Second, Shop, Error));
    TestFalse(TEXT("다른 몬스터 전리품 거부"), RunCombatRewards::LoadHuntRulesFromString(Header + First.Replace(TEXT(",Wolf,"), TEXT(",Bear,")), Shop, Error));
    if (!RunCombatRewards::LoadHuntRulesFromString(Header + First, Shop, Error)) return false;
    FRandomStream Random(227);
    FRunGoldRewardState Reward;
    if (!RunCombatRewards::Build(TEXT("Combat_01"), Shop, Fixture.Rules, {5, 7, 10}, Random, Reward, Error, &Hunt)) return false;
    TestEqual(TEXT("드롭 성공 시 세 번째 칸은 지정된 유니크"), Reward.ItemChoices.Last().ItemId, Shop.Catalog[Drops[0]].ItemId);
    TestFalse(TEXT("확정하지 않은 전리품 거절"), RunCombatRewards::Validate(Reward, Shop, Fixture.Rules, {5, 7, 10}, Error));
    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    Save->ItemShopState = Shop;
    Save->WeaponSkillRules = Fixture.Rules;
    Save->GoldRewardState = Reward;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("사냥 규칙과 전리품 선택지 저장"), UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Restored(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestNotNull(TEXT("사냥 보상 복원"), Restored.Get())) return false;
    TestEqual(TEXT("추첨값 재사용"), Restored->GoldRewardState.HuntRoll, Reward.HuntRoll);
    TestTrue(TEXT("저장된 편성·규칙·사본 일치"), RunCombatRewards::Validate(Restored->GoldRewardState, Restored->ItemShopState, Restored->WeaponSkillRules, {5, 7, 10}, Error, &Hunt));
    Restored->GoldRewardState.HuntRoll = INDEX_NONE;
    TestFalse(TEXT("유니크 당첨 규칙의 추첨값 누락 거절"), RunCombatRewards::Validate(Restored->GoldRewardState, Restored->ItemShopState, Restored->WeaponSkillRules, {5, 7, 10}, Error, &Hunt));
    Roster[0].MonsterId = TEXT("Bear");
    TestFalse(TEXT("사냥 목표가 편성에 없으면 유니크 거절"), RunCombatRewards::Validate(Reward, Shop, Fixture.Rules, {5, 7, 10}, Error, &Hunt));
    if (!RunCombatRewards::Build(TEXT("Combat_01"), Shop, Fixture.Rules, {5, 7, 10}, Random, Reward, Error, &Hunt)) return false;
    TestTrue(TEXT("목표 없는 전투에는 추첨 없이 공통 무기 세 종"), Reward.HuntRoll == INDEX_NONE && Reward.ItemChoices.Last().Tags.HasTag(RunItemCatalog::GetCommonTag()));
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
