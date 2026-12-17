#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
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
        }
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
