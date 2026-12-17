#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Math/RandomStream.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnapshotLoadoutTest, "ProjectA.Run.SnapshotLoadout.OpponentsWearItems", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnapshotLoadoutTest::RunTest(const FString& Parameters)
{
    TArray<FRunItemDefinition> Catalog;
    FText Error;
    if (!TestTrue(TEXT("The production item catalog loads"), RunItemShopCatalog::Load(Catalog, Error))) return false;
    USkillDefinitionDataAsset* Unarmed = LoadObject<USkillDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_DefaulatAttack.BPDA_DefaulatAttack"));
    if (!TestNotNull(TEXT("The snapshot unarmed attack resolves"), Unarmed)) return false;
    // One catalog shared by every member below must resolve the same builds as a catalog read per member.
    // 아래 모든 멤버가 공유하는 카탈로그 하나는 멤버마다 읽은 카탈로그와 같은 빌드를 해석해야 합니다.
    FSnapshotItemCatalog Shared;
    for (const TCHAR* ClassId : {TEXT("Warrior"), TEXT("Archer"), TEXT("Mage"), TEXT("Rogue")})
    {
        for (int32 Tier = 0; Tier < 4; ++Tier)
        {
            FPartySnapshotMember Member;
            Member.ClassId = ClassId;
            Member.Stats.MaxHP = Member.Stats.CurrentHP = 100.f;
            Member.Stats.Speed = 5.f;
            FRandomStream Random(17 + Tier);
            SnapshotLoadout::PickItems(Member.ClassId, Tier, Random, Catalog, Member.EquipmentIds);
            FRandomStream Same(17 + Tier);
            TArray<FName> Repeated;
            SnapshotLoadout::PickItems(Member.ClassId, Tier, Same, Catalog, Repeated);
            TestTrue(*FString::Printf(TEXT("%s tier %d picks the same items from the same seed"), ClassId, Tier), Repeated == Member.EquipmentIds);
            TestTrue(*FString::Printf(TEXT("%s tier %d wears a weapon and four armor pieces"), ClassId, Tier), Member.EquipmentIds.Num() >= 5);
            // Resolved first, while the meshes may still be unloaded, so the check that skips loading is the one exercised.
            // 메시가 아직 로드되지 않았을 수 있는 시점에 먼저 해석하여 로드를 건너뛰는 확인 경로를 실행합니다.
            FSnapshotResolvedBuild CheckedBuild;
            const bool bChecked = SnapshotLoadout::Resolve(Member, {Unarmed}, CheckedBuild, Error, &Shared, false);
            FSnapshotResolvedBuild Build;
            if (!TestTrue(*FString::Printf(TEXT("%s tier %d resolves its build: %s"), ClassId, Tier, *Error.ToString()), SnapshotLoadout::Resolve(Member, {Unarmed}, Build, Error))) continue;
            TestTrue(TEXT("A weapon replaces the unarmed attack exactly as for the party"), Build.bHasLoadout && !Build.Skills.IsEmpty() && !Build.Skills.Contains(Unarmed));
            TestTrue(TEXT("Worn items are shown as equipment meshes"), Build.Visuals.Num() >= Member.EquipmentIds.Num());
            TestTrue(TEXT("Item bonuses never lower the opponent's health and stay full"), Build.Stats.MaxHP >= Member.Stats.MaxHP && Build.Stats.CurrentHP == Build.Stats.MaxHP);
            FSnapshotResolvedBuild SharedBuild;
            const bool bSameBuild = SnapshotLoadout::Resolve(Member, {Unarmed}, SharedBuild, Error, &Shared)
                && SharedBuild.Skills == Build.Skills
                && SharedBuild.Visuals.Num() == Build.Visuals.Num()
                && FPartySnapshotStats::StaticStruct()->CompareScriptStruct(&SharedBuild.Stats, &Build.Stats, 0);
            TestTrue(*FString::Printf(TEXT("%s tier %d resolves the same build from a shared catalog"), ClassId, Tier), bSameBuild);
            // Validation resolves the build without loading meshes and must reach the same assets and attachments.
            // 검증은 메시를 로드하지 않고 빌드를 해석하며 같은 에셋과 부착 결과에 도달해야 합니다.
            bool bSameVisuals = bChecked && CheckedBuild.Skills == Build.Skills && CheckedBuild.Visuals.Num() == Build.Visuals.Num();
            for (int32 Index = 0; bSameVisuals && Index < Build.Visuals.Num(); ++Index)
            {
                bSameVisuals = CheckedBuild.Visuals[Index].Asset == Build.Visuals[Index].Asset
                    && CheckedBuild.Visuals[Index].SocketName == Build.Visuals[Index].SocketName
                    && CheckedBuild.Visuals[Index].bFollowBodyPose == Build.Visuals[Index].bFollowBodyPose;
            }
            TestTrue(*FString::Printf(TEXT("%s tier %d resolves the same visuals without loading meshes"), ClassId, Tier), bSameVisuals);
        }
    }
    // A staff with a different mesh grip can satisfy the requested grade. A two-handed sword cannot replace the sword and shield.
    // 메시 손잡이 설정이 다른 지팡이도 해당 등급에 맞춰 뽑되 검과 방패를 양손검으로 바꾸지 않습니다.
    const TCHAR* Grades[] = {TEXT("흰색"), TEXT("파란색"), TEXT("보라색"), TEXT("주황색")};
    const FGameplayTag Staff = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.StaffWand"));
    const FGameplayTag Sword = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Sword"));
    for (int32 Tier = 0; Tier < UE_ARRAY_COUNT(Grades); ++Tier)
    {
        const FGameplayTag Rarity = RunItemShopCatalog::ResolveRarityTag(Grades[Tier]);
        for (const int32 Seed : {0, 1, 37, 104729})
        {
            FRandomStream Random(Seed);
            TArray<FName> Picks;
            SnapshotLoadout::PickItems(TEXT("Mage"), Tier, Random, Catalog, Picks);
            const FRunItemDefinition* Weapon = Catalog.FindByPredicate([&](const FRunItemDefinition& Item) { return Picks.Contains(Item.ItemId) && Item.Tags.HasTag(Staff); });
            if (!TestNotNull(TEXT("마법사 더미의 양손 지팡이"), Weapon)) return false;
            TestTrue(TEXT("지팡이 종류와 점유 슬롯 유지"), Weapon->Tags.HasTag(RunItemCatalog::GetTwoHandedTag()));
            TestEqual(FString::Printf(TEXT("지팡이 %s 등급 유지, 시드 %d"), Grades[Tier], Seed), Weapon->CatalogRarityTag, Rarity);
            SnapshotLoadout::PickItems(TEXT("Warrior"), Tier, Random, Catalog, Picks);
            const FRunItemDefinition* Blade = Catalog.FindByPredicate([&](const FRunItemDefinition& Item) { return Picks.Contains(Item.ItemId) && Item.Tags.HasTag(Sword); });
            if (!TestNotNull(TEXT("전사 더미의 검"), Blade)) return false;
            TestFalse(TEXT("한손검 대신 양손검 선택 금지"), Blade->Tags.HasTag(RunItemCatalog::GetTwoHandedTag()));
        }
    }
    FPartySnapshotMember SavedMage;
    SavedMage.ClassId = TEXT("Mage");
    SavedMage.EquipmentIds = {TEXT("Common_Staff_Verdure")};
    FRunPartyMember SavedWearer;
    SnapshotLoadout::BuildMember(SavedMage, {}, Catalog, SavedWearer);
    TestTrue(TEXT("이미 저장된 초록 지팡이는 등급을 다시 뽑지 않음"), SavedWearer.Items.Num() == 1 && SavedWearer.Items[0].ItemId == SavedMage.EquipmentIds[0]);
    // A restricted helmet cannot fill an empty pool, but its saved ID must still resolve.
    // 특산·유니크 투구는 일반 후보가 없어도 지급하지 않으며 저장된 ID로는 착용할 수 있습니다.
    for (FGameplayTag Source : {RunItemCatalog::GetTownSpecialtyTag(), RunItemCatalog::GetMonsterUniqueTag()})
    {
        const FRunItemDefinition* Helmet = Catalog.FindByPredicate([Source](const FRunItemDefinition& Item)
        {
            return Item.Tags.HasTag(Source) && Item.Tags.HasTag(RunItemCatalog::GetHeadTag());
        });
        if (!TestNotNull(TEXT("획득 제한 투구"), Helmet)) return false;
        FRandomStream Random(37);
        FPartySnapshotMember Frozen;
        Frozen.ClassId = TEXT("Warrior");
        SnapshotLoadout::PickItems(Frozen.ClassId, 0, Random, {*Helmet}, Frozen.EquipmentIds);
        TestTrue(TEXT("공통 후보가 없어도 획득 제한 장비 제외"), Frozen.EquipmentIds.IsEmpty());
        Frozen.EquipmentIds = {Helmet->ItemId};
        FRunPartyMember Wearer;
        SnapshotLoadout::BuildMember(Frozen, {}, Catalog, Wearer);
        TestTrue(TEXT("저장된 획득 제한 장비 복원"), Wearer.Items.Num() == 1 && Wearer.Items[0].ItemId == Helmet->ItemId);
    }
    FPartySnapshotMember Removed;
    Removed.ClassId = TEXT("Warrior");
    Removed.Stats.MaxHP = Removed.Stats.CurrentHP = 100.f;
    Removed.EquipmentIds = {TEXT("DeletedItemId")};
    FSnapshotResolvedBuild Build;
    TestTrue(TEXT("An item removed from the catalog is skipped so a frozen Run still loads"), SnapshotLoadout::Resolve(Removed, {Unarmed}, Build, Error) && Build.Skills == TArray<TObjectPtr<USkillDefinitionDataAsset>>{Unarmed});
    return true;
}

#endif
