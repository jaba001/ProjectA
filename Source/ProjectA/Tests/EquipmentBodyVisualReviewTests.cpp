#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Materials/MaterialInterface.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"
#include "UObject/StrongObjectPtr.h"

namespace EquipmentBodyVisualReviewTests
{
    // A disposable world with a native unit wearing the existing female ROG body.
    // 기존 ROG 여성 몸체를 입힌 네이티브 유닛이 있는 일회용 월드입니다.
    struct FFixture
    {
        TStrongObjectPtr<UWorld> World;
        AUnitBase* Unit = nullptr;
        USkeletalMesh* Body = nullptr;
        UMaterialInterface* Original = nullptr;

        bool Initialize()
        {
            const UWorld::InitializationValues Values = UWorld::InitializationValues()
                .AllowAudioPlayback(false)
                .CreatePhysicsScene(true)
                .CreateNavigation(false)
                .CreateAISystem(false)
                .ShouldSimulatePhysics(false);
            World.Reset(UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values));
            if (!World) return false;
            Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/ROG_Modular_Armor/Characters/UE5_Mannequins/Quinn/SK_Quinn.SK_Quinn"));
            Unit = World->SpawnActor<AUnitBase>();
            if (!Body
                || !Unit
                || !Unit->CharacterEquipment) return false;
            Unit->GetMesh()->SetSkeletalMeshAsset(Body);
            Original = Unit->GetMesh()->GetMaterial(0);
            return true;
        }

        ~FFixture()
        {
            if (World) World->DestroyWorld(false);
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEquipmentBodyVisualReviewTest, "ProjectA.Review.EquipmentBodyMaterialsAndRestoration", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEquipmentBodyVisualReviewTest::RunTest(const FString& Parameters)
{
    EquipmentBodyVisualReviewTests::FFixture Fixture;
    if (!TestTrue(TEXT("The existing female body and native unit are available"), Fixture.Initialize())) return false;
    const URunEquipmentCatalog& Catalog = URunEquipmentCatalog::Get();
    for (const FRunEquipmentBodyMesh& Variant : Catalog.BodyMeshes)
    {
        TestTrue(TEXT("Body-specific garment selection retains the item's stable source identity"), Catalog.ResolveBodyMesh(Variant.ItemAsset, Variant.BodyId) == Variant.MeshAsset);
        TestEqual(TEXT("Other body identifiers retain the original item mesh"), Catalog.ResolveBodyMesh(Variant.ItemAsset, TEXT("UnmappedBody")), Variant.ItemAsset);
        // ROG garments fit the ROG bodies, so no mapping may carry a skin mask and wearing one keeps the body materials.
        // ROG 의상은 ROG 몸체에 맞으므로 어떤 대응도 신체 가림 재질을 갖지 않으며 착용해도 몸체 재질을 유지합니다.
        TestTrue(TEXT("ROG body mappings need no Primitive skin mask"), Variant.BodyMaterials.IsEmpty());
        FRunEquipmentVisual Plain;
        Plain.Asset = Variant.MeshAsset;
        Plain.bFollowBodyPose = true;
        TestTrue(TEXT("A Quinn garment is attached"), Fixture.Unit->CharacterEquipment->SetEquipment(true, {Plain}));
        TestEqual(TEXT("A garment without a skin mask keeps the original body material"), Fixture.Unit->GetMesh()->GetMaterial(0), Fixture.Original);
        TestTrue(TEXT("The garment is removed again"), Fixture.Unit->CharacterEquipment->SetEquipment(true, {}));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEquipmentBodyMaterialRejectTest, "ProjectA.Review.EquipmentBodyMaterialRejectAndRestore", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEquipmentBodyMaterialRejectTest::RunTest(const FString& Parameters)
{
    EquipmentBodyVisualReviewTests::FFixture Fixture;
    if (!TestTrue(TEXT("The existing female body and native unit are available"), Fixture.Initialize())) return false;
    const URunEquipmentCatalog& Catalog = URunEquipmentCatalog::Get();
    if (!TestFalse(TEXT("A body garment exists to carry the substitute skin material"), Catalog.BodyMeshes.IsEmpty())) return false;
    // No catalog garment carries a skin material now, so an engine material stands in for one to keep the reject and restore path covered.
    // 현재 카탈로그 의상에는 신체 재질이 없으므로 엔진 재질로 대신해 거부·복원 경로를 검증합니다.
    const FSoftObjectPath SkinPath(TEXT("/Engine/EngineMaterials/WorldGridMaterial.WorldGridMaterial"));
    UMaterialInterface* Skin = Cast<UMaterialInterface>(SkinPath.TryLoad());
    if (!TestTrue(TEXT("The substitute skin material differs from the body's own"), Skin && Skin != Fixture.Original)) return false;
    FRunEquipmentVisual Visual;
    Visual.Asset = Catalog.BodyMeshes[0].MeshAsset;
    Visual.bFollowBodyPose = true;
    Visual.BodyMaterials = {SkinPath};
    TArray<FSoftObjectPath> Paths;
    Visual.CollectMeshAssets(Paths);
    Visual.CollectMeshAssets(Paths);
    TestEqual(TEXT("장비 메시와 신체 재질을 한 번씩만 준비"), Paths.Num(), 2);
    TestTrue(TEXT("착용 전에 메시와 신체 재질 경로를 모두 수집"), Paths.Contains(Visual.Asset) && Paths.Contains(SkinPath));
    if (!TestTrue(TEXT("The real component accepts a garment with a skin material"), Fixture.Unit->CharacterEquipment->SetEquipment(true, {Visual}))) return false;
    TestTrue(TEXT("The skin material is installed without replacing the source body mesh"),
        Fixture.Unit->GetMesh()->GetMaterial(0) == Skin && Fixture.Unit->GetMesh()->GetSkeletalMeshAsset() == Fixture.Body);
    FRunEquipmentVisual Missing = Visual;
    Missing.BodyMaterials = {FSoftObjectPath(TEXT("/Game/User_JeHoon/Validation/MissingBodyMask.MissingBodyMask"))};
    // Match the component's own warning; the engine's lookup failure text follows the editor language.
    // 엔진의 조회 실패 문구는 에디터 언어를 따르므로 컴포넌트 자체 경고를 확인합니다.
    AddExpectedError(TEXT("cannot load body material"), EAutomationExpectedErrorFlags::Contains, 1);
    TestFalse(TEXT("A missing skin material rejects the complete equipment edit"), Fixture.Unit->CharacterEquipment->SetEquipment(true, {Missing}));
    TestEqual(TEXT("Rejected equipment retains the previously applied skin material"), Fixture.Unit->GetMesh()->GetMaterial(0), Skin);
    TestTrue(TEXT("Unequipping succeeds"), Fixture.Unit->CharacterEquipment->SetEquipment(true, {}));
    TestEqual(TEXT("Unequipping restores the original skin material"), Fixture.Unit->GetMesh()->GetMaterial(0), Fixture.Original);
    return true;
}

#endif
