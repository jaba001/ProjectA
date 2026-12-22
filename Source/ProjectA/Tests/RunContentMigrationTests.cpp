#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Combat/Round/CombatStatusRules.h"
#include "GAS/CombatGameplayTags.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "NativeGameplayTags.h"
#include "DataAsset/RunEncounterPoolDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunContentMigration.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_RunMigrationEligible, "ProjectA.Test.RunMigration.Eligible");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_RunMigrationExcluded, "ProjectA.Test.RunMigration.Excluded");

namespace
{
    const FSoftObjectPath RemovedPaths[] = {FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_SweepingStrike.BPDA_SweepingStrike")), FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/DA_SweepingStrike.DA_SweepingStrike")), FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/DA_SweepingStrike.DA_SweepingStrike")), FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_AreaAttack.BPDA_AreaAttack")), FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/BPDA_AreaAttack.BPDA_AreaAttack")), FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_RangedAttack.BPDA_RangedAttack"))};

    FRunSkillShopOffer MakeOffer(int32 Index, FGameplayTag Tag = TAG_RunMigrationEligible, float Weight = 1.0f)
    {
        FRunSkillShopOffer Offer;
        Offer.OfferId = FName(*FString::Printf(TEXT("Fixture_%02d"), Index));
        Offer.Skill = FSoftObjectPath(*FString::Printf(TEXT("/Game/RunMigrationFixture/Skill_%02d.Skill_%02d"), Index, Index));
        Offer.DisplayName = FText::FromString(FString::Printf(TEXT("Migration Skill %d"), Index));
        Offer.Description = FText::FromString(FString::Printf(TEXT("Preserved description %d"), Index));
        Offer.Price = 10 + Index;
        Offer.Tags.AddTag(Tag);
        Offer.BaseWeight = Weight;
        return Offer;
    }

    struct FRunMigrationFixture
    {
        TStrongObjectPtr<URunSaveGame> Save{NewObject<URunSaveGame>()};
        TArray<FRunSkillShopOffer> RetainedOffers;

        FRunMigrationFixture()
        {
            Save->Identity.RunId = FGuid(1, 2, 3, 4);
            Save->Identity.HostEpoch = 3;
            Save->Identity.HostAccountId.Provider = TEXT("MigrationFixture");
            Save->Identity.HostAccountId.Subject = TEXT("OriginalOwner");
            FRunPartyMember& Member = Save->Party.AddDefaulted_GetRef();
            Member.bCreated = Member.bHasSkillLoadout = true;
            Member.SlotIndex = 2;
            Member.CharacterId = FGuid(5, 6, 7, 8);
            Member.OwnerAccountId = Save->Identity.HostAccountId;
            Member.Gold = 127;
            Member.CurrentHP = 73.0f;
            Member.Skills = {MakeOffer(0).Skill, RemovedPaths[0], RemovedPaths[3], RemovedPaths[5]};
            Member.Items.AddDefaulted();
            FRunNodeDefinition& Node = Save->Nodes.AddDefaulted_GetRef();
            Node.NodeId = TEXT("Combat_03");
            Node.EncounterId = TEXT("FixtureEncounter");
            Save->CompletedNodes = {TEXT("Combat_01"), TEXT("Combat_02")};
            Save->CurrentNode = TEXT("Combat_02");
            Save->Phase = ERunPhase::Shop;
            Save->Result = ECombatResult::Victory;
            FRunSkillShopState& Shop = Save->SkillShopState;
            Shop.SchemaVersion = 1;
            Shop.Revision = 11;
            Shop.RerollPrice = 7;
            Shop.Recovery.Price = 9;
            Shop.Query = FGameplayTagQuery::MakeQuery_MatchTag(TAG_RunMigrationEligible);
            for (int32 Index = 0; Index < 7; ++Index) Shop.Catalog.Add(MakeOffer(Index, TAG_RunMigrationEligible, Index == 5 ? 2.0f : Index == 6 ? 7.0f : 1.0f));
            Shop.Catalog[4].Skill = RemovedPaths[0];
            Shop.Catalog.Add(MakeOffer(7, TAG_RunMigrationExcluded, 10000.0f));
            Shop.Catalog.Add(MakeOffer(8, TAG_RunMigrationEligible, 0.0f));
            RetainedOffers = {Shop.Catalog[0], Shop.Catalog[1], Shop.Catalog[2], Shop.Catalog[3]};
            Shop.Offers = {RetainedOffers[0], RetainedOffers[1], Shop.Catalog[4], RetainedOffers[2], RetainedOffers[3]};
        }
    };

    bool SameShop(const FRunSkillShopState& Left, const FRunSkillShopState& Right)
    {
        return FRunSkillShopState::StaticStruct()->CompareScriptStruct(&Left, &Right, 0);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunRetiredStatusTest, "ProjectA.Run.ContentMigration.RetiredStatus", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunRetiredStatusTest::RunTest(const FString& Parameters)
{
    // Recreate names from a prior save without registering them as live gameplay tags.
    // 과거 저장의 태그 이름을 현재 게임 태그로 등록하지 않고 재현합니다.
    const auto SavedTag = [](FName Name)
    {
        TArray<uint8> Bytes;
        FMemoryWriter Writer(Bytes);
        Writer << Name;
        FMemoryReader Reader(Bytes);
        FGameplayTag Tag;
        Reader << Tag;
        return Tag;
    };
    const FGameplayTag Retired = SavedTag(TEXT("Status.Confused"));
    TestFalse(TEXT("폐기된 상태는 전투에서 허용하지 않는다"), CombatStatusRules::IsSupportedStatus(Retired));
    TStrongObjectPtr<URunSaveGame> Original(NewObject<URunSaveGame>());
    FRunSkillBalance& Balance = Original->WeaponSkillRules.Candidates.AddDefaulted_GetRef().Balance;
    Balance.Power = 48.f;
    Balance.StatusApplications.AddDefaulted_GetRef().Status = Retired;
    Balance.StatusApplications.AddDefaulted_GetRef().Status = ProjectACombatTags::Status_Poisoned;
    FRunItemDefinition Item;
    Item.GrantedSkillBalances.Add(Balance);
    Item.ItemInstanceId = FGuid::NewGuid();
    Item.Tags.AddTag(SavedTag(TEXT("Item.Passive.Confuse")));
    Original->ItemShopState.Catalog.Add(Item);
    Original->ItemShopState.Offers.AddDefaulted_GetRef().Item = Item;
    Original->EncounterProgress.TownStocks.AddDefaulted_GetRef().Offers = Original->ItemShopState.Offers;
    Original->Party.AddDefaulted_GetRef().Items.Add(Item);
    Original->GoldRewardState.ItemChoices.Add(Item);
    Original->Party[0].Items.AddDefaulted_GetRef().Tags.AddTag(SavedTag(TEXT("Item.Passive.Dream")));
    FCombatCheckpointData& Checkpoint = Original->CombatCheckpoint;
    Checkpoint.SchemaVersion = 3;
    Checkpoint.PlanRevision = 2;
    for (int32 Index = 0; Index < 3; ++Index)
    {
        FCombatCheckpointUnit& Unit = Checkpoint.Units.AddDefaulted_GetRef();
        Unit.RoundUnitId = Index + 1;
        FCombatStatusEntry& Entry = Unit.Statuses.AddDefaulted_GetRef();
        Entry.Status = Retired;
        Entry.RemainingRounds = Index == 1 ? 1 : 0;
        if (Index == 2) Unit.Statuses.AddDefaulted_GetRef().Status = SavedTag(TEXT("Status.Frozen"));
        FCombatCheckpointRoundPlan& Plan = Checkpoint.RoundPlans.AddDefaulted_GetRef();
        Plan.UnitId = Unit.RoundUnitId;
        Plan.Command.UnitId = Unit.RoundUnitId;
        Plan.Command.SkillId = TEXT("DefaultAttack");
        Plan.bReady = true;
    }

    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("기존 형식 직렬화"), UGameplayStatics::SaveGameToMemory(Original.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    FText Error;
    if (!TestTrue(TEXT("저장 데이터 변환"), Save && RunContentMigration::RemoveDeletedSkills(*Save, Error))) return false;
    const FRunSkillBalance& Clean = Save->WeaponSkillRules.Candidates[0].Balance;
    TestTrue(TEXT("기존 위력과 중독 유지"), Clean.Power == 48.f
        && Clean.StatusApplications.Num() == 1
        && Clean.StatusApplications[0].Status == ProjectACombatTags::Status_Poisoned);
    const FRunItemDefinition* Copies[] =
    {
        &Save->ItemShopState.Catalog[0], &Save->ItemShopState.Offers[0].Item, &Save->EncounterProgress.TownStocks[0].Offers[0].Item,
        &Save->Party[0].Items[0], &Save->GoldRewardState.ItemChoices[0]
    };
    for (const FRunItemDefinition* Copy : Copies)
    {
        TestTrue(TEXT("폐기된 패시브만 제거하고 장비 식별자 유지"), Copy->Tags.IsEmpty() && Copy->ItemInstanceId == Item.ItemInstanceId);
        TestTrue(TEXT("카탈로그와 사본의 스킬 수치 일치"), FRunSkillBalance::StaticStruct()->CompareScriptStruct(&Clean, &Copy->GrantedSkillBalances[0], 0));
    }
    TestTrue(TEXT("소지 중인 망토에 신규 추첨 보류 태그 적용"), Save->Party[0].Items[1].Tags.HasTagExact(RunItemCatalog::GetDrawSuspendedTag()));
    const FCombatCheckpointData& Loaded = Save->CombatCheckpoint;
    TestTrue(TEXT("발동했던 강제 행동을 해제한다"), Loaded.Units[0].Statuses.IsEmpty()
        && Loaded.RoundPlans[0].Command.SkillId.IsNone()
        && !Loaded.RoundPlans[0].bReady);
    TestTrue(TEXT("예약만 된 경우에는 기존 명령 유지"), Loaded.Units[1].Statuses.IsEmpty()
        && Loaded.RoundPlans[1].bReady
        && Loaded.RoundPlans[1].Command.SkillId == TEXT("DefaultAttack"));
    TestTrue(TEXT("폐기한 두 상태를 모두 제거하고 강제 계획을 해제한다"), Loaded.Units[2].Statuses.IsEmpty()
        && !Loaded.RoundPlans[2].bReady
        && Loaded.RoundPlans[2].Command.SkillId.IsNone());
    TestTrue(TEXT("재변환해도 계획 번호는 한 번만 변경"), RunContentMigration::RemoveDeletedSkills(*Save, Error) && Loaded.PlanRevision == 3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunRemovedSkillIdentityTest, "ProjectA.Run.ContentMigration.ExactRemovedIdentities", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunRemovedSkillIdentityTest::RunTest(const FString& Parameters)
{
    for (const FSoftObjectPath& Path : RemovedPaths) TestTrue(TEXT("Each exact historical or current skill path is removed"), RunContentMigration::IsRemovedSkill(Path));
    for (FName Id : {FName(TEXT("SweepingStrike")), FName(TEXT("SkillDefinitionDataAsset:DA_SweepingStrike")), FName(TEXT("SkillDefinitionDataAsset:BPDA_SweepingStrike")), FName(TEXT("AOE")), FName(TEXT("SkillDefinitionDataAsset:BPDA_AreaAttack")), FName(TEXT("RangedAttack")), FName(TEXT("SkillDefinitionDataAsset:BPDA_RangedAttack"))}) TestTrue(TEXT("Each supported historical skill identifier is removed"), RunContentMigration::IsRemovedSkillId(Id));
    for (FName Id : {FName(TEXT("Whirlwind")), FName(TEXT("Sweep")), FName(TEXT("AreaAttack")), FName(TEXT("AnotherType:DA_SweepingStrike")), FName(TEXT("SweepingStrike_Copy")), FName(TEXT("RangedAttack_Copy"))}) TestFalse(TEXT("Other named skills and similar identifiers remain available"), RunContentMigration::IsRemovedSkillId(Id));
    for (const TCHAR* Path : {TEXT("/Game/AnotherPack/DA_SweepingStrike.DA_SweepingStrike"), TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_SweepingStrike_Copy.BPDA_SweepingStrike_Copy"), TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_DefaulatAttack.BPDA_DefaulatAttack"), TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_Strike.BPDA_Strike"), TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/Monsters/DA_Monster_Bear.DA_Monster_Bear"), TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_FutureVfxSkill.BPDA_FutureVfxSkill")}) TestFalse(TEXT("Retained monster attacks base skills similar names and future content stay available"), RunContentMigration::IsRemovedSkill(FSoftObjectPath(Path)));
    for (const TCHAR* Path : {TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_NS_Mage_Whirlwind.BPDA_NS_Mage_Whirlwind"), TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_NS_Mage_Whirlwind_d5d622a9.BPDA_NS_Mage_Whirlwind_d5d622a9"), TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/Catalog/RPGEffects/ParticlesNiagara/Mage/Whirlwind/BPDA_NS_Mage_Whirlwind_d5d622a9.BPDA_NS_Mage_Whirlwind_d5d622a9")}) TestTrue(TEXT("Current and both exact historical catalog paths retire together"), RunContentMigration::IsRemovedSkill(FSoftObjectPath(Path)));
    for (FName Id : {FName(TEXT("Catalog_438db4e2237d4037")), FName(TEXT("SkillDefinitionDataAsset:BPDA_NS_Mage_Whirlwind")), FName(TEXT("SkillDefinitionDataAsset:BPDA_NS_Mage_Whirlwind_d5d622a9"))}) TestTrue(TEXT("Authored catalog and current or renamed primary identities retire together"), RunContentMigration::IsRemovedSkillId(Id));
    TestFalse(TEXT("An empty path cannot be treated as deleted content"), RunContentMigration::IsRemovedSkill(FSoftObjectPath()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunRemovedSkillShopRepairTest, "ProjectA.Run.ContentMigration.TaggedShopRepairAndIdempotence", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunRemovedSkillShopRepairTest::RunTest(const FString& Parameters)
{
    FRunMigrationFixture Fixture;
    TStrongObjectPtr<URunSaveGame> Repeated(DuplicateObject<URunSaveGame>(Fixture.Save.Get(), GetTransientPackage()));
    FRunPartyMember ExpectedMember = Fixture.Save->Party[0];
    ExpectedMember.Skills.SetNum(1);
    const FRunIdentityData Identity = Fixture.Save->Identity;
    FText Error;
    if (!TestTrue(TEXT("A deleted displayed skill is repaired from frozen candidates"), RunContentMigration::RemoveDeletedSkills(*Fixture.Save, Error))) return false;
    TestTrue(TEXT("Success clears the migration explanation"), Error.IsEmpty());
    const FRunSkillShopState& Shop = Fixture.Save->SkillShopState;
    if (!TestEqual(TEXT("Repair retains all five displayed slots"), Shop.Offers.Num(), 5)) return false;
    TestEqual(TEXT("Only the removed catalog candidate is discarded"), Shop.Catalog.Num(), 8);
    for (int32 Index = 0; Index < Fixture.RetainedOffers.Num(); ++Index) TestTrue(TEXT("Retained offers keep order identity tags weights and prices without rerolling"), FRunSkillShopOffer::StaticStruct()->CompareScriptStruct(&Fixture.RetainedOffers[Index], &Shop.Offers[Index], 0));
    const FRunSkillShopOffer& Replacement = Shop.Offers.Last();
    TestTrue(TEXT("The replacement satisfies the saved tag query and has positive weight"), Shop.Query.Matches(Replacement.Tags) && Replacement.BaseWeight > 0.0f && (Replacement.Skill == MakeOffer(5).Skill || Replacement.Skill == MakeOffer(6).Skill));
    const FRunSkillShopOffer* Candidate = Shop.Catalog.FindByPredicate([&Replacement](const FRunSkillShopOffer& Offer) { return Offer.Skill == Replacement.Skill; });
    TestTrue(TEXT("Replacement preserves its authored price description tags and weight"), Candidate && Replacement.Price == Candidate->Price && Replacement.Description.ToString() == Candidate->Description.ToString() && Replacement.Tags == Candidate->Tags && Replacement.BaseWeight == Candidate->BaseWeight);
    TSet<FSoftObjectPath> Paths;
    for (const FRunSkillShopOffer& Offer : Shop.Offers) Paths.Add(Offer.Skill);
    TestEqual(TEXT("Repair never duplicates a retained offer"), Paths.Num(), 5);
    TestTrue(TEXT("No gold is spent and all other party state is preserved"), FRunPartyMember::StaticStruct()->CompareScriptStruct(&ExpectedMember, &Fixture.Save->Party[0], 0));
    TestTrue(TEXT("Run identity ownership and host epoch remain unchanged"), FRunIdentityData::StaticStruct()->CompareScriptStruct(&Identity, &Fixture.Save->Identity, 0));
    TestTrue(TEXT("Run node progress phase and result remain unchanged"), Fixture.Save->Nodes.Num() == 1 && Fixture.Save->Nodes[0].NodeId == TEXT("Combat_03") && Fixture.Save->Nodes[0].EncounterId == TEXT("FixtureEncounter") && Fixture.Save->CompletedNodes == TArray<FName>{TEXT("Combat_01"), TEXT("Combat_02")} && Fixture.Save->CurrentNode == TEXT("Combat_02") && Fixture.Save->Phase == ERunPhase::Shop && Fixture.Save->Result == ECombatResult::Victory);
    TestTrue(TEXT("Repair advances one revision without changing reroll or recovery prices"), Shop.Revision == 12 && Shop.RerollPrice == 7 && Shop.Recovery.Price == 9);
    if (!TestTrue(TEXT("The same original save can be independently migrated"), RunContentMigration::RemoveDeletedSkills(*Repeated, Error))) return false;
    TestTrue(TEXT("The same original save gives the same full shop state and replacement identifier"), SameShop(Shop, Repeated->SkillShopState));
    const FRunSkillShopState Once = Shop;
    TestTrue(TEXT("Repeated migration is successful and changes no shop or party value"), RunContentMigration::RemoveDeletedSkills(*Fixture.Save, Error) && SameShop(Once, Fixture.Save->SkillShopState) && FRunPartyMember::StaticStruct()->CompareScriptStruct(&ExpectedMember, &Fixture.Save->Party[0], 0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTwoRemovedSkillShopRepairTest, "ProjectA.Run.ContentMigration.TwoDeletedOffersAndStableProgress", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTwoRemovedSkillShopRepairTest::RunTest(const FString& Parameters)
{
    FRunMigrationFixture Fixture;
    FRunSkillShopState& OriginalShop = Fixture.Save->SkillShopState;
    OriginalShop.Catalog[4].Skill = RemovedPaths[4];
    OriginalShop.Catalog[5].Skill = RemovedPaths[5];
    const TArray<FRunSkillShopOffer> Retained = {OriginalShop.Catalog[0], OriginalShop.Catalog[1], OriginalShop.Catalog[2]};
    OriginalShop.Offers = {Retained[0], OriginalShop.Catalog[4], Retained[1], OriginalShop.Catalog[5], Retained[2]};
    TStrongObjectPtr<URunSaveGame> Repeated(DuplicateObject<URunSaveGame>(Fixture.Save.Get(), GetTransientPackage()));
    FRunPartyMember ExpectedMember = Fixture.Save->Party[0];
    ExpectedMember.Skills.SetNum(1);
    const FRunIdentityData Identity = Fixture.Save->Identity;
    FText Error;
    if (!TestTrue(TEXT("Two deleted AOE and ranged offers are replaced together"), RunContentMigration::RemoveDeletedSkills(*Fixture.Save, Error))) return false;
    const FRunSkillShopState& Shop = Fixture.Save->SkillShopState;
    if (!TestEqual(TEXT("Two replacements restore exactly five displayed offers"), Shop.Offers.Num(), 5)) return false;
    TestEqual(TEXT("Only the two deleted frozen candidates are removed"), Shop.Catalog.Num(), 7);
    for (int32 Index = 0; Index < Retained.Num(); ++Index) TestTrue(TEXT("Both holes leave retained offer identity order price text tags and weight untouched"), FRunSkillShopOffer::StaticStruct()->CompareScriptStruct(&Retained[Index], &Shop.Offers[Index], 0));
    TSet<FSoftObjectPath> Paths;
    for (const FRunSkillShopOffer& Offer : Shop.Offers) Paths.Add(Offer.Skill);
    TestEqual(TEXT("Two replacements never repeat one another or retained stock"), Paths.Num(), 5);
    for (int32 Index = Retained.Num(); Index < Shop.Offers.Num(); ++Index)
    {
        const FRunSkillShopOffer& Replacement = Shop.Offers[Index];
        const FRunSkillShopOffer* Candidate = Shop.Catalog.FindByPredicate([&Replacement](const FRunSkillShopOffer& Offer) { return Offer.Skill == Replacement.Skill; });
        TestTrue(TEXT("Each replacement respects the saved query positive weight and retained-stock exclusion"), Candidate && Shop.Query.Matches(Replacement.Tags) && Replacement.BaseWeight > 0.0f && (Replacement.Skill == MakeOffer(3).Skill || Replacement.Skill == MakeOffer(6).Skill));
        TestTrue(TEXT("Each replacement preserves its frozen price text tags and weight"), Candidate && Replacement.Price == Candidate->Price && Replacement.DisplayName.ToString() == Candidate->DisplayName.ToString() && Replacement.Description.ToString() == Candidate->Description.ToString() && Replacement.Tags == Candidate->Tags && Replacement.BaseWeight == Candidate->BaseWeight);
    }
    TestTrue(TEXT("Removing all three owned prototypes preserves gold HP ownership equipment and other party fields"), FRunPartyMember::StaticStruct()->CompareScriptStruct(&ExpectedMember, &Fixture.Save->Party[0], 0));
    TestTrue(TEXT("Simultaneous deletion preserves Run identity and current progress"), FRunIdentityData::StaticStruct()->CompareScriptStruct(&Identity, &Fixture.Save->Identity, 0) && Fixture.Save->CurrentNode == Repeated->CurrentNode && Fixture.Save->CompletedNodes == Repeated->CompletedNodes && Fixture.Save->Phase == Repeated->Phase && Fixture.Save->Result == Repeated->Result);
    TestTrue(TEXT("Two holes advance one revision and do not charge either reroll or recovery"), Shop.Revision == 12 && Shop.RerollPrice == 7 && Shop.Recovery.Price == 9);
    if (!TestTrue(TEXT("The same two-hole original candidate migrates independently"), RunContentMigration::RemoveDeletedSkills(*Repeated, Error))) return false;
    TestTrue(TEXT("Both replacements and their identifiers are deterministic"), SameShop(Shop, Repeated->SkillShopState));
    const FRunSkillShopState Once = Shop;
    TestTrue(TEXT("A second pass is idempotent after removing all three prototypes"), RunContentMigration::RemoveDeletedSkills(*Fixture.Save, Error) && SameShop(Once, Fixture.Save->SkillShopState));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunRemovedSkillCatalogAndLegacyTest, "ProjectA.Run.ContentMigration.CatalogOnlyAndLegacyFixedOffers", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunRemovedSkillCatalogAndLegacyTest::RunTest(const FString& Parameters)
{
    FRunMigrationFixture CatalogOnly;
    CatalogOnly.Save->SkillShopState.Offers = CatalogOnly.RetainedOffers;
    CatalogOnly.Save->SkillShopState.Offers.Add(CatalogOnly.Save->SkillShopState.Catalog[5]);
    FRunSkillShopState ExpectedCatalog = CatalogOnly.Save->SkillShopState;
    ExpectedCatalog.Catalog.RemoveAt(4);
    ++ExpectedCatalog.Revision;
    FText Error;
    TestTrue(TEXT("Catalog-only removal preserves all displayed offers and advances exactly one revision"), RunContentMigration::RemoveDeletedSkills(*CatalogOnly.Save, Error) && SameShop(ExpectedCatalog, CatalogOnly.Save->SkillShopState));
    FRunMigrationFixture Legacy;
    Legacy.Save->SkillShopState.Offers = {Legacy.RetainedOffers[0], Legacy.Save->SkillShopState.Catalog[4], Legacy.RetainedOffers[1], Legacy.RetainedOffers[2]};
    Legacy.Save->SkillShopState.Catalog.Reset();
    Legacy.Save->SkillShopState.Query = FGameplayTagQuery();
    Legacy.Save->SkillShopState.Revision = 0;
    Legacy.Save->SkillShopState.RerollPrice = 1;
    FRunSkillShopState ExpectedLegacy = Legacy.Save->SkillShopState;
    ExpectedLegacy.Offers.RemoveAt(1);
    TestTrue(TEXT("A legacy fixed shop removes just the deleted offer and preserves revision zero and price one"), RunContentMigration::RemoveDeletedSkills(*Legacy.Save, Error) && SameShop(ExpectedLegacy, Legacy.Save->SkillShopState));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunRemovedSkillFailureTest, "ProjectA.Run.ContentMigration.InvalidRevisionOrSchema", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunRemovedSkillFailureTest::RunTest(const FString& Parameters)
{
    for (int32 Case = 0; Case < 2; ++Case)
    {
        FRunMigrationFixture Original;
        if (Case == 0) Original.Save->SkillShopState.Revision = MAX_int32;
        if (Case == 1) Original.Save->SkillShopState.SchemaVersion = 2;
        const FRunSkillShopState OriginalShop = Original.Save->SkillShopState;
        const FRunPartyMember OriginalMember = Original.Save->Party[0];
        TStrongObjectPtr<URunSaveGame> Candidate(DuplicateObject<URunSaveGame>(Original.Save.Get(), GetTransientPackage()));
        FText Error;
        TestFalse(TEXT("An exhausted revision or unsupported schema rejects the migration candidate"), RunContentMigration::RemoveDeletedSkills(*Candidate, Error));
        TestFalse(TEXT("Every rejected candidate provides a visible explanation"), Error.IsEmpty());
        TestTrue(TEXT("Migrating an isolated candidate leaves every original shop and party value unchanged"), SameShop(OriginalShop, Original.Save->SkillShopState) && FRunPartyMember::StaticStruct()->CompareScriptStruct(&OriginalMember, &Original.Save->Party[0], 0));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunMigrationLoadFailureTest, "ProjectA.Run.ContentMigration.PreserveLoadFailure", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunMigrationLoadFailureTest::RunTest(const FString& Parameters)
{
    FRunMigrationFixture Fixture;
    Fixture.Save->SkillShopState.Revision = MAX_int32;
    const FString Slot = TEXT("RunMigration_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    ON_SCOPE_EXIT
    {
        UGameplayStatics::DeleteGameInSlot(Slot, 0);
    };
    if (!TestTrue(TEXT("상점 갱신이 불가능한 저장을 격리 슬롯에 쓴다"), UGameplayStatics::SaveGameToSlot(Fixture.Save.Get(), Slot, 0))) return false;
    TArray<uint8> Before;
    if (!TestTrue(TEXT("원본 저장을 읽는다"), UGameplayStatics::LoadDataFromSlot(Before, Slot, 0))) return false;
    FText Expected;
    TestNull(TEXT("교체할 수 없는 상품의 복구를 거부한다"), FRunCheckpointStorage::Load(Slot, Expected));
    if (!TestTrue(TEXT("상점 복구 실패와 원본 보존을 안내한다"), Expected.ToString().Contains(TEXT("상점")) && Expected.ToString().Contains(TEXT("원본 저장")))) return false;

    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
    TStrongObjectPtr<URunStateSubsystem> Run(NewObject<URunStateSubsystem>(Instance.Get()));
    Run->EnableCheckpointSaving(Slot);
    FText Error;
    auto CheckFailure = [&](const TCHAR* Context, bool bSuccess)
    {
        TestFalse(Context, bSuccess);
        TestEqual(Context, Error.ToString(), Expected.ToString());
        Error = FText::GetEmpty();
    };
    CheckFailure(TEXT("이어하기 검사에서 복구 오류를 유지한다"), Run->CanContinueSavedRun(Error));
    CheckFailure(TEXT("싱글플레이 검사에서 복구 오류를 유지한다"), Run->CanContinueStandaloneSavedRun(Error));
    CheckFailure(TEXT("불러오기에서 복구 오류를 유지한다"), Run->LoadCheckpoint(Error));
    CheckFailure(TEXT("싱글플레이 불러오기에서 복구 오류를 유지한다"), Run->LoadStandaloneCheckpoint(Error));
    FString Token = TEXT("OldToken");
    CheckFailure(TEXT("포기 확인에서 복구 오류를 유지한다"), Run->GetStandaloneSurrenderToken(Token, Error));
    TestTrue(TEXT("포기 확인용 토큰을 비운다"), Token.IsEmpty());
    CheckFailure(TEXT("포기 실행에서 복구 오류를 유지한다"), Run->SurrenderStandaloneSavedRun(TEXT("OldToken"), Error));
    TestTrue(TEXT("진행과 파티를 적용하지 않는다"), Run->GetPhase() == ERunPhase::None && Run->GetPartyMembers().IsEmpty());
    TArray<uint8> After;
    TestTrue(TEXT("원본 파일을 그대로 보존한다"), UGameplayStatics::LoadDataFromSlot(After, Slot, 0) && Before == After);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunRemovedSkillReducedCatalogTest, "ProjectA.Run.ContentMigration.ReducedCatalogAndRetiredOnlyFallback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunRemovedSkillReducedCatalogTest::RunTest(const FString& Parameters)
{
    FRunMigrationFixture Fixture;
    FRunSkillShopState& Shop = Fixture.Save->SkillShopState;
    Shop.Catalog = {Shop.Catalog[0], Shop.Catalog[4]};
    Shop.Offers = Shop.Catalog;
    Fixture.Save->Party[0].Skills = {RemovedPaths[0]};
    FRunPartyMember ExpectedMember = Fixture.Save->Party[0];
    const FSoftObjectPath Unarmed(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_DefaulatAttack.BPDA_DefaulatAttack"));
    ExpectedMember.Skills = {Unarmed};
    const FRunSkillShopOffer Retained = Shop.Catalog[0];
    FText Error;
    if (!TestTrue(TEXT("A one-candidate catalog and retired-only party migrate successfully"), RunContentMigration::RemoveDeletedSkills(*Fixture.Save, Error))) return false;
    TestTrue(TEXT("Reduced stock keeps the existing candidate and every frozen offer field"), Shop.Catalog.Num() == 1 && Shop.Offers.Num() == 1 && FRunSkillShopOffer::StaticStruct()->CompareScriptStruct(&Retained, &Shop.Offers[0], 0));
    TestTrue(TEXT("Fallback replaces only the retired loadout without changing gold ownership HP or progress"), FRunPartyMember::StaticStruct()->CompareScriptStruct(&ExpectedMember, &Fixture.Save->Party[0], 0));
    TestTrue(TEXT("Reducing stock advances only the revision and never charges a reroll"), Shop.Revision == 12 && Shop.RerollPrice == 7 && Shop.Recovery.Price == 9);
    const FRunSkillShopState Once = Shop;
    TestTrue(TEXT("The reduced catalog and unarmed fallback are idempotent"), RunContentMigration::RemoveDeletedSkills(*Fixture.Save, Error) && SameShop(Once, Shop));

    FRunMigrationFixture Empty;
    Empty.Save->SkillShopState.Catalog = {Empty.Save->SkillShopState.Catalog[4]};
    Empty.Save->SkillShopState.Offers = Empty.Save->SkillShopState.Catalog;
    if (!TestTrue(TEXT("A retired-only modern catalog retains its recovery service"), RunContentMigration::RemoveDeletedSkills(*Empty.Save, Error))) return false;
    TestTrue(TEXT("Empty modern stock preserves recovery and reroll prices without adding products"), Empty.Save->SkillShopState.Offers.IsEmpty() && Empty.Save->SkillShopState.Catalog.IsEmpty() && Empty.Save->SkillShopState.Revision == 12 && Empty.Save->SkillShopState.RerollPrice == 7 && Empty.Save->SkillShopState.Recovery.Price == 9);
    TestTrue(TEXT("Recovery-only modern state validates and cannot charge a reroll"), URunEncounterPoolDataAsset::ValidateSkillShop(Empty.Save->SkillShopState, Error) && !URunEncounterPoolDataAsset::RollSkillShop(Empty.Save->SkillShopState, false, Error));
    return true;
}

#endif
