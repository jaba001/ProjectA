#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Tests/ProjectATestWorld.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunFirearms.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Materials/MaterialInterface.h"
#include "Profession/ProfessionBase.h"
#include "StaticMeshResources.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "Unit/TowerShieldAnimInstance.h"
#include "DataAsset/CharacterAppearanceCatalog.h"
#include "Animation/AnimSequence.h"
#include "Unit/UnitBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunEquipmentAssetGripTest, "ProjectA.Run.Equipment.AssetGrips", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunEquipmentAssetGripTest::RunTest(const FString& Parameters)
{
    const URunEquipmentCatalog& Catalog = URunEquipmentCatalog::Get();
    const FRunEquipmentProfile* Dagger = Catalog.Profiles.FindByPredicate([](const FRunEquipmentProfile& Profile) { return Profile.ProfileId == TEXT("Dagger"); });
    if (!TestNotNull(TEXT("The dagger profile exists"), Dagger)) return false;
    const FGameplayTag Main = URunEquipmentCatalog::GetWeaponSlot(0);
    const FGameplayTag Off = URunEquipmentCatalog::GetWeaponSlot(1);
    const FSoftObjectPath Knife(TEXT("/Game/Adventures_Pack/Mesh/Adventure_01/Mesh_UE4/Separate/SM_Adventure_01_Knife.SM_Adventure_01_Knife"));
    FName MainSocket, OffSocket, GeneralSocket;
    FTransform MainGrip, OffGrip, GeneralGrip;
    bool bFollow = false;
    TestTrue(TEXT("An asset grip resolves for the main hand"), URunEquipmentCatalog::GetAttachment(*Dagger, Knife, Main, MainSocket, MainGrip, bFollow) && MainSocket == TEXT("hand_r"));
    TestTrue(TEXT("An asset grip resolves for the off hand"), URunEquipmentCatalog::GetAttachment(*Dagger, Knife, Off, OffSocket, OffGrip, bFollow) && OffSocket == TEXT("hand_l"));
    TestTrue(TEXT("The asset grip moves the weapon away from the wrist"), MainGrip.GetTranslation().Size() > 1.0);
    TestTrue(TEXT("The off-hand grip mirrors the main-hand offset because hand_l negates every hand_r axis"), MainGrip.GetTranslation().Equals(-OffGrip.GetTranslation(), 0.01));
    TestTrue(TEXT("Items without an asset grip keep the general socket grip"), URunEquipmentCatalog::GetAttachment(*Dagger, FSoftObjectPath(TEXT("/Game/Other/SM_Other.SM_Other")), Main, GeneralSocket, GeneralGrip, bFollow) && GeneralSocket == TEXT("hand_r") && GeneralGrip.Equals(FTransform::Identity));
    TestTrue(TEXT("The asset-free lookup ignores asset grips"), URunEquipmentCatalog::GetAttachment(*Dagger, Main, GeneralSocket, GeneralGrip) && GeneralGrip.Equals(FTransform::Identity));

    // The two-handed tower shield must stand upright instead of using the flat general off-hand grip.
    // 두손 탑 방패는 누운 일반 보조 손 그립 대신 세운 그립을 써야 합니다.
    const FRunEquipmentProfile* TowerShield = Catalog.Profiles.FindByPredicate([](const FRunEquipmentProfile& Profile) { return Profile.ProfileId == TEXT("DesignTowerShield"); });
    FName TowerSocket;
    FTransform TowerGrip;
    TestTrue(TEXT("The tower shield has an upright asset grip"), TowerShield && URunEquipmentCatalog::GetAttachment(*TowerShield, FSoftObjectPath(TEXT("/Game/Fantastic_Dungeon_Pack/meshes/props/tools/SM_PROP_weapon_shield_dungeon_01.SM_PROP_weapon_shield_dungeon_01")), Off, TowerSocket, TowerGrip, bFollow) && TowerSocket == TEXT("hand_l") && !TowerGrip.GetRotation().Equals(FQuat::Identity));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunWeaponVisualTest, "ProjectA.Run.Equipment.WeaponVisuals", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunWeaponVisualTest::RunTest(const FString& Parameters)
{
    TArray<FRunItemDefinition> Items;
    FText Error;
    if (!TestTrue(TEXT("기획 카탈로그 로드"), RunItemShopCatalog::Load(Items, Error))) return false;
    ProjectATests::FTestWorld TestWorld = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("장착 검사용 월드"), TestWorld.Get())) return false;
    USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/ROG_Modular_Armor/Characters/UE5_Mannequins/Quinn/SK_Quinn.SK_Quinn"));
    AUnitBase* Unit = TestWorld->SpawnActor<AUnitBase>();
    if (!TestNotNull(TEXT("퀸 메시"), Body) || !TestNotNull(TEXT("장착 유닛"), Unit)) return false;
    if (!TestNotNull(TEXT("장비 컴포넌트"), Unit->CharacterEquipment.Get())) return false;
    Unit->GetMesh()->SetSkeletalMeshAsset(Body);
    UCharacterAppearanceCatalog* Appearance = LoadObject<UCharacterAppearanceCatalog>(nullptr, TEXT("/Game/User_JeHoon/Assets/ROG_Modular_Armor/DA_MannyAppearance.DA_MannyAppearance"));
    if (!TestNotNull(TEXT("두손 방패 자세 설정"), Appearance)) return false;
    Unit->CharacterAppearance->AppearanceCatalog = Appearance;
    const auto Attach = [Unit](const TArray<FRunEquipmentVisual>& Visuals, const UStaticMesh* Mesh)
    {
        if (!Unit->CharacterEquipment->SetEquipment(true, Visuals)) return false;
        for (USceneComponent* Child : Unit->GetMesh()->GetAttachChildren())
        {
            const UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(Child);
            if (!Part || Part->GetStaticMesh() != Mesh) continue;
            return Part->IsRegistered()
                && Part->GetAttachSocketName() == Visuals[0].SocketName
                && Part->GetRelativeTransform().Equals(Visuals[0].RelativeTransform, 0.001);
        }
        return false;
    };
    const URunEquipmentCatalog& Catalog = URunEquipmentCatalog::Get();
    const FGameplayTag Main = URunEquipmentCatalog::GetWeaponSlot(0);
    const FGameplayTag Off = URunEquipmentCatalog::GetWeaponSlot(1);
    const FGameplayTag Shield = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Shield"));
    TSet<FSoftObjectPath> Meshes;
    int32 WeaponCount = 0;
    int32 DedicatedMeshCount = 0;
    FRunPartyMember Member;
    Member.bCreated = true;
    Member.bHasSkillLoadout = true;
    Member.Equipment.bHasLoadout = true;
    FRunEquipmentSlot& Slot = Member.Equipment.Slots.AddDefaulted_GetRef();
    Slot.ItemIndex = 0;
    for (const FRunItemDefinition& Item : Items)
    {
        if (!Item.Tags.HasTag(RunItemShopCatalog::GetWeaponTag())) continue;
        const FString Id = Item.ItemId.ToString();
        ++WeaponCount;
        if (Item.Tags.HasTag(RunFirearms::WeaponTag()))
        {
            const auto* GunProfile = Catalog.ResolveProfile(Item);
            if (!TestNotNull(Id + TEXT(" 총기 장착 프로필"), GunProfile)) return false;
            const bool bLongGun = Item.Tags.HasTag(RunItemCatalog::GetTwoHandedTag());
            TestEqual(Id + TEXT(" 총기 점유 수"), Catalog.GetOccupiedSlots(*GunProfile, Main).Num(), bLongGun ? 2 : 1);
            Member.Items = {Item};
            Slot.SlotTag = Main;
            TArray<FRunEquipmentVisual> GunVisuals;
            if (!TestTrue(Id + TEXT(" 원본 총기 장착"), RunEquipmentRules::BuildVisuals(Member, GunVisuals, Error) && GunVisuals.Num() == 1)) return false;
            UObject* Gun = Item.Asset.TryLoad();
            if (!TestNotNull(Id + TEXT(" 총기 원본"), Gun)) return false;
            TestTrue(Id + TEXT(" 원본 총기 메시와 오른손 소켓"), GunVisuals[0].Asset == Item.Asset && GunVisuals[0].SocketName == TEXT("hand_r"));
            if (!TestTrue(Id + TEXT(" 퀸 총기 장착"), Unit->CharacterEquipment->SetEquipment(true, GunVisuals))) return false;
            bool bAttached = false;
            for (USceneComponent* Child : Unit->GetMesh()->GetAttachChildren())
            {
                if (!Child || !Child->IsRegistered() || Child->GetAttachSocketName() != TEXT("hand_r")) continue;
                if (const auto* Part = Cast<USkeletalMeshComponent>(Child)) bAttached |= Part->GetSkeletalMeshAsset() == Gun;
                if (const auto* Part = Cast<UStaticMeshComponent>(Child)) bAttached |= Part->GetStaticMesh() == Gun;
            }
            TestTrue(Id + TEXT(" 실제 총기 부착"), bAttached);
            continue;
        }
        const FString SourcePrefix = TEXT("/Game/User_JeHoon/Assets/Weapons/SM_");
        TestTrue(Id + TEXT(" 무기 원본 참조"), Item.Asset.GetLongPackageName().StartsWith(SourcePrefix));
        if (Item.Asset.GetLongPackageName() == SourcePrefix + Id) ++DedicatedMeshCount;
        Meshes.Add(Item.Asset);
        const UStaticMesh* Mesh = Cast<UStaticMesh>(Item.Asset.TryLoad());
        if (!TestNotNull(Id + TEXT(" 스태틱 메시"), Mesh)) return false;
        // M_Armory reads both colour and glow from the vertex colour stream.
        // M_Armory는 정점 색 스트림에서 표면색과 발광량을 함께 읽습니다.
        const FStaticMeshRenderData* RenderData = Mesh->GetRenderData();
        if (!TestTrue(Id + TEXT(" LOD0 데이터"), RenderData && RenderData->LODResources.IsValidIndex(0))) return false;
        const FStaticMeshVertexBuffers& Buffers = RenderData->LODResources[0].VertexBuffers;
        const uint32 Vertices = Buffers.PositionVertexBuffer.GetNumVertices();
        TestTrue(Id + TEXT(" 모든 정점에 색상 존재"), Vertices > 0 && Buffers.ColorVertexBuffer.GetNumVertices() == Vertices);
        TestTrue(Id + TEXT(" 표면 무늬와 금속성 UV 채널"), Buffers.StaticMeshVertexBuffer.GetNumTexCoords() >= 2);
        TestTrue(Id + TEXT(" 유효한 크기와 재질 슬롯"), Mesh->GetBoundingBox().GetSize().GetMin() > 0.0 && !Mesh->GetStaticMaterials().IsEmpty());
        for (const FStaticMaterial& Material : Mesh->GetStaticMaterials()) TestTrue(Id + TEXT(" 재질 연결"), Material.MaterialInterface != nullptr);
        const FRunEquipmentProfile* Profile = Catalog.ResolveProfile(Item);
        if (!TestNotNull(Id + TEXT(" 장착 프로필"), Profile)) return false;
        const bool bBack = Item.Tags.HasTag(EquipmentCombatRules::QuiverTag);
        const bool bShield = Item.Tags.HasTag(Shield);
        const bool bBow = Item.Tags.HasTag(EquipmentCombatRules::CommonBowTag);
        const bool bTwoHanded = Item.Tags.HasTag(RunItemCatalog::GetTwoHandedTag());
        Member.Items = { Item };
        Slot.SlotTag = bBack || bShield ? Off : Main;
        TestEqual(Id + TEXT(" 슬롯 점유 수"), Catalog.GetOccupiedSlots(*Profile, Slot.SlotTag).Num(), bTwoHanded ? 2 : 1);
        TArray<FRunEquipmentVisual> Visuals;
        if (!TestTrue(Id + TEXT(" 장착 표시"), RunEquipmentRules::BuildVisuals(Member, Visuals, Error) && Visuals.Num() == 1)) return false;
        const FRunEquipmentVisual Visual = Visuals[0];
        const FName Socket = bBack ? TEXT("spine_03") : (bShield || bBow ? TEXT("hand_l") : TEXT("hand_r"));
        TestTrue(Id + TEXT(" 부착 소켓과 메시"), Visual.SocketName == Socket && Visual.Asset == Item.Asset);
        TestTrue(Id + TEXT(" 퀸 소켓 부착"), Attach(Visuals, Mesh));
        if (bShield && !bTwoHanded) TestTrue(Id + TEXT(" 방패 문장 방향"), Visual.RelativeTransform.GetRotation().Equals(FRotator(90.0, 0.0, 0.0).Quaternion(), 0.001));
        if (bShield && bTwoHanded)
        {
            USkeletalMeshComponent* Leader = Unit->GetMesh();
            UAnimSequence* Attack = LoadObject<UAnimSequence>(nullptr,
                TEXT("/Game/User_JeHoon/Assets/ParagonAnimationsRetargetedToManny/steelmanny/Ability/Steel_Ability_Bash.Steel_Ability_Bash"));
            if (!TestNotNull(TEXT("양손 방패 가격 동작"), Attack)) return false;
            Leader->PlayAnimation(Attack, false);
            const UTowerShieldAnimInstance* Pose = Cast<UTowerShieldAnimInstance>(Leader->GetPostProcessInstance());
            if (!TestNotNull(TEXT("양손 방패 후처리 자세 적용"), Pose)) return false;
            const auto Sample = [&](float Time)
            {
                Leader->SetPosition(Time);
                Leader->TickAnimation(0.f, false);
                Leader->RefreshBoneTransforms();
                const FTransform Left = Leader->GetSocketTransform(TEXT("hand_l"), RTS_Component);
                const FTransform Right = Leader->GetSocketTransform(TEXT("hand_r"), RTS_Component);
                const FTransform ShieldPose = Visual.RelativeTransform * Left;
                const FVector Brace = URunEquipmentCatalog::GetShieldHand(false).InverseTransformPosition(FVector::ZeroVector);
                TestTrue(TEXT("왼손의 방패 문장이 똑바로 선다"), ShieldPose.GetUnitAxis(EAxis::Z).Z > 0.98);
                TestTrue(TEXT("오른손이 방패 안쪽을 받친다"), Right.TransformPosition(Brace).Equals(ShieldPose.TransformPosition(Pose->SupportFromGrip), 1.0));
                return ShieldPose.GetLocation().Y;
            };
            const double Start = Sample(0.f);
            Sample(0.2f);
            const double Hit = Sample(0.4f);
            Sample(0.65f);
            Sample(0.9f);
            TestTrue(TEXT("가격 시 방패를 앞으로 내민다"), Hit > Start + 10.0);
            TestTrue(TEXT("방패 해제 뒤 후처리 복구"), Unit->CharacterEquipment->SetEquipment(true, {}) && !Leader->GetPostProcessInstance());
        }
        if (bBow)
        {
            const FVector Palm = Visual.RelativeTransform.GetTranslation();
            const FVector String = Visual.RelativeTransform.TransformVectorNoScale(-FVector::YAxisVector);
            TestTrue(Id + TEXT(" 활 손잡이가 손바닥 안쪽"), Palm.Equals(FVector(8.5, -3.0, -1.0), 0.5));
            TestTrue(Id + TEXT(" 시위가 사격 직전 당기는 손을 향함"), FVector::DotProduct(String, (FVector(-80.4, 16.2, -13.6) - Palm).GetSafeNormal()) > 0.99);
        }
        TestTrue(Id + TEXT(" 원래 크기와 태그"), Visual.RelativeTransform.GetScale3D().Equals(FVector::OneVector) && Visual.ItemTags == Item.Tags);
        if (bBack)
        {
            // The seven frozen quiver rows once shared a single path.
            // 저장된 화살통 7종은 한 경로를 공유하므로 ID로 외형을 구별합니다.
            const FSoftObjectPath Shared(TEXT("/Game/PurePoly/FreeLowPolyFantasyRPGWeapons/Meshes/SM_PP_Theme_01_Quiver_001.SM_PP_Theme_01_Quiver_001"));
            Member.Items[0].Asset = Shared;
            if (!TestTrue(Id + TEXT(" 저장 화살통 장착"), RunEquipmentRules::BuildVisuals(Member, Visuals, Error) && Visuals.Num() == 1)) return false;
            TestTrue(Id + TEXT(" 원본 저장 유지와 개별 외형"), Member.Items[0].Asset == Shared && Visuals[0].Asset == Item.Asset);
        }
        else if (!bBow && !bShield)
        {
            TestTrue(Id + TEXT(" 손바닥 중심"), Visual.RelativeTransform.GetTranslation().Size() > 1.0);
            // Staves lean off the blade grip so the long head clears the body while casting.
            // 스태프는 긴 머리가 시전 중 몸을 비켜 가도록 칼날 그립에서 기울어 있어야 합니다.
            const bool bLeans = !Visual.RelativeTransform.GetRotation().Equals(FQuat(0.289771769, -0.026343001, 0.954720189, -0.062026727).GetNormalized(), 0.01);
            TestEqual(Id + TEXT(" 스태프만 기울인 그립"), bLeans, Item.Tags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.StaffWand"))));
            if (bTwoHanded) continue;
            Slot.SlotTag = Off;
            if (!TestTrue(Id + TEXT(" 보조 손 장착"), RunEquipmentRules::BuildVisuals(Member, Visuals, Error) && Visuals.Num() == 1)) return false;
            TestTrue(Id + TEXT(" 퀸 보조 손 부착"), Attach(Visuals, Mesh));
            TestTrue(Id + TEXT(" 좌우 그립 대칭"), Visuals[0].SocketName == TEXT("hand_l") && Visuals[0].RelativeTransform.GetTranslation().Equals(-Visual.RelativeTransform.GetTranslation(), 0.01));
        }
    }
    TestEqual(TEXT("무기 외형 수"), Meshes.Num(), 31);
    TestEqual(TEXT("기존 무기 전용 경로 보존"), DedicatedMeshCount, 31);
    TestEqual(TEXT("공통·특산·유니크 무기 장착"), WeaponCount, 255);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunWeaponSavedVisualTest, "ProjectA.Run.Equipment.SavedWeaponVisuals", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunWeaponSavedVisualTest::RunTest(const FString& Parameters)
{
    TArray<FRunItemDefinition> Items;
    FText Error;
    if (!TestTrue(TEXT("기획 카탈로그 로드"), RunItemShopCatalog::Load(Items, Error))) return false;
    for (FName ClassId : UProfessionBase::GetPlayableIds())
    {
        const UProfessionBase* Profession = UProfessionBase::FindProfession(ClassId);
        if (!TestNotNull(ClassId.ToString(), Profession)) return false;
        TArray<FRunItemDefinition> Saved = Items;
        FPartySnapshotMember Snapshot;
        Snapshot.ClassId = ClassId;
        for (const FRunStartingEquipment& Starting : Profession->StartingEquipment)
        {
            FRunItemDefinition* Item = Saved.FindByPredicate([&Starting](const FRunItemDefinition& Entry) { return Entry.ItemId == Starting.ItemId; });
            if (!TestNotNull(Starting.ItemId.ToString(), Item)) return false;
            Item->Asset = Starting.Asset;
            Item->WeaponDamage = 7.f;
            Snapshot.EquipmentIds.AddUnique(Starting.ItemId);
        }
        FRunPartyMember Member;
        Member.bCreated = true;
        Member.bHasSkillLoadout = true;
        Member.ClassId = ClassId;
        RunEquipmentRules::InitializeStartingEquipment(Member, Saved);
        TArray<FRunEquipmentVisual> Visuals;
        if (!TestTrue(TEXT("저장 카탈로그 시작 장비"), RunEquipmentRules::BuildVisuals(Member, Visuals, Error) && Visuals.Num() == Profession->StartingEquipment.Num())) return false;
        FRunPartyMember Opponent;
        SnapshotLoadout::BuildMember(Snapshot, {}, Saved, Opponent);
        TArray<FRunEquipmentVisual> OpponentVisuals;
        if (!TestTrue(TEXT("저장 카탈로그의 상대 시작 장비"), RunEquipmentRules::BuildVisuals(Opponent, OpponentVisuals, Error) && OpponentVisuals.Num() == Snapshot.EquipmentIds.Num())) return false;
        for (int32 Index = 0; Index < Visuals.Num(); ++Index)
        {
            const FRunStartingEquipment& Starting = Profession->StartingEquipment[Index];
            const FRunEquipmentVisual& Visual = Visuals[Index];
            const FRunItemDesignEntry* Entry = RunItemCatalog::FindEntry(Starting.ItemId);
            TestTrue(TEXT("시작 장비 경로와 수치 보존"), Member.Items[Index].Asset == Starting.Asset && Visual.WeaponDamage == 7.f);
            TestTrue(TEXT("시작 장비 외형 전환"), Entry && Entry->VisualAsset == Visual.Asset);
            const int32 SavedIndex = Snapshot.EquipmentIds.IndexOfByKey(Starting.ItemId);
            TestTrue(TEXT("저장된 상대 장비의 외형과 수치 복원"), OpponentVisuals[SavedIndex].Asset == Visual.Asset && OpponentVisuals[SavedIndex].WeaponDamage == Visual.WeaponDamage);
        }
    }
    return true;
}

#endif
