#include "Unit/CharacterEquipmentComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Unit/UnitBase.h"
#include "Unit/TowerShieldAnimInstance.h"
#include "DataAsset/CharacterAppearanceCatalog.h"
#include "Animation/Skeleton.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunItemCatalog.h"
#include "Unit/CharacterAppearanceComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogCharacterEquipment, Log, All);

namespace
{
    void ApplyEquipmentPoseMap(USkeletalMeshComponent& Garment, const USkeletalMeshComponent& Body)
    {
        const USkeleton* Source = Garment.GetSkeletalMeshAsset()->GetSkeleton();
        const USkeleton* Target = Body.GetSkeletalMeshAsset()->GetSkeleton();
        if (Source == Target) return;
        // Keep the engine's name matches except for the configured joints on this skeleton pair.
        // 이 스켈레톤 조합에 지정한 관절만 보정하고 나머지는 엔진의 이름 매칭을 유지합니다.
        for (const FRunEquipmentPoseMap& Map : URunEquipmentCatalog::Get().PoseMaps)
        {
            if (Map.GarmentSkeleton.ResolveObject() != Source || Map.BodySkeleton.ResolveObject() != Target) continue;
            TArray<int32>& Indices = Garment.GetMutableLeaderBoneMap();
            for (const auto& Pair : Map.Bones)
            {
                const int32 From = Garment.GetBoneIndex(Pair.Key);
                const int32 To = Body.GetBoneIndex(Pair.Value);
                if (Indices.IsValidIndex(From) && To != INDEX_NONE) Indices[From] = To;
                else UE_LOG(LogCharacterEquipment, Warning, TEXT("의상 본 연결 실패 %s %s → %s"), *Garment.GetName(), *Pair.Key.ToString(), *Pair.Value.ToString());
            }
            return;
        }
    }

    // Scale the skin around each joint; the leader pose keeps placing the joints themselves.
    // 관절 위치는 본체 자세를 그대로 따르고 각 관절 주변의 두께만 조절합니다.
    void ScaleBody(USkeletalMeshComponent& Mesh, float Scale)
    {
        TArray<FTransform> BindPose = Mesh.GetSkeletalMeshAsset()->GetRefSkeleton().GetRawRefBonePose();
        for (int32 Index = 1; Index < BindPose.Num(); ++Index) BindPose[Index].ScaleTranslation(Scale);
        BindPose[0].SetScale3D(BindPose[0].GetScale3D() / Scale);
        Mesh.SetRefPoseOverride(BindPose);
    }
}

UCharacterEquipmentComponent::UCharacterEquipmentComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    SetIsReplicatedByDefault(true);
}

void UCharacterEquipmentComponent::OnRegister()
{
    Super::OnRegister();
    RefreshEquipment();
}

void UCharacterEquipmentComponent::BeginPlay()
{
    Super::BeginPlay();
    RefreshEquipment();
}

void UCharacterEquipmentComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    // Finish cloth simulation before the leader discards its bone transforms during encounter teardown.
    // 전투 종료 시 본체의 뼈 변환이 사라지기 전에 장비의 천 시뮬레이션을 마칩니다.
    RemoveEquipmentMeshes();
    Super::EndPlay(EndPlayReason);
}

void UCharacterEquipmentComponent::OnUnregister()
{
    UpdateShieldPose(nullptr);
    RestoreBodyMaterials();
    RemoveEquipmentMeshes();
    Super::OnUnregister();
}

void UCharacterEquipmentComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UCharacterEquipmentComponent, Presentation);
}

void UCharacterEquipmentComponent::OnRep_Presentation()
{
    RefreshEquipment();
}

void UCharacterEquipmentComponent::RemoveEquipmentMeshes()
{
    for (UMeshComponent* Mesh : EquipmentMeshes)
    {
        if (!IsValid(Mesh)) continue;
        if (AActor* Owner = GetOwner()) Owner->RemoveInstanceComponent(Mesh);
        Mesh->DestroyComponent();
    }
    EquipmentMeshes.Reset();
    ExposedSkin.Reset();
}

void UCharacterEquipmentComponent::RestoreBodyMaterials()
{
    if (MaterialBody.IsValid() && MaterialBody->GetSkeletalMeshAsset() == MaterialBodyAsset.Get())
    {
        for (int32 Index = 0; Index < OriginalBodyMaterials.Num(); ++Index) MaterialBody->SetMaterial(Index, OriginalBodyMaterials[Index]);
    }
    OriginalBodyMaterials.Reset();
    MaterialBody.Reset();
    MaterialBodyAsset.Reset();
}

bool UCharacterEquipmentComponent::SetEquipment(bool bHasLoadout, const TArray<FRunEquipmentVisual>& Visuals)
{
    AActor* Owner = GetOwner();
    if (!IsValid(Owner) || !Owner->HasAuthority() || (!bHasLoadout && !Visuals.IsEmpty())) return false;
    const FCharacterEquipmentPresentation Previous = Presentation;
    Presentation.bHasLoadout = bHasLoadout;
    Presentation.Visuals = Visuals;
    if (!RefreshEquipment())
    {
        Presentation = Previous;
        return false;
    }
    Owner->ForceNetUpdate();
    return true;
}

void UCharacterEquipmentComponent::UpdateShieldPose(USkeletalMeshComponent* Body)
{
    const UCharacterAppearanceComponent* Appearance = Body ? GetOwner()->FindComponentByClass<UCharacterAppearanceComponent>() : nullptr;
    const UCharacterAppearanceCatalog* Catalog = Appearance ? Appearance->AppearanceCatalog.Get() : nullptr;
    static const FGameplayTag Shield = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Shield"));
    const bool bBraced = Catalog && Presentation.Visuals.ContainsByPredicate([](const FRunEquipmentVisual& Visual)
    {
        return Visual.ItemTags.HasTag(Shield) && Visual.ItemTags.HasTagExact(RunItemCatalog::GetTwoHandedTag());
    });
    if (bBraced && ShieldBody.Get() == Body
        && Body->OverridePostProcessAnimBP.Get() == Catalog->TowerShieldPose.Get()) return;
    if (ShieldBody.IsValid() && ShieldBody->OverridePostProcessAnimBP
        && ShieldBody->OverridePostProcessAnimBP->IsChildOf(UTowerShieldAnimInstance::StaticClass()))
    {
        ShieldBody->SetOverridePostProcessAnimBP(PreviousPostProcess, false);
        ShieldBody->InitializeAnimScriptInstance(false);
    }
    ShieldBody.Reset();
    PreviousPostProcess = nullptr;
    if (!bBraced) return;
    if (!Catalog->TowerShieldPose)
    {
        UE_LOG(LogCharacterEquipment, Warning, TEXT("양손 방패 자세가 지정되지 않았습니다. %s"), *Catalog->GetPathName());
        return;
    }
    ShieldBody = Body;
    PreviousPostProcess = Body->OverridePostProcessAnimBP;
    // Recreate only the changed post-process instance so an active montage is not restarted.
    // 진행 중인 몽타주가 재시작되지 않게 바뀐 후처리 인스턴스만 다시 만듭니다.
    Body->SetOverridePostProcessAnimBP(Catalog->TowerShieldPose, false);
    Body->InitializeAnimScriptInstance(false);
}

ERunVisualRole UCharacterEquipmentComponent::GetWornRole() const
{
    const FRunEquipmentVisual* Body = Presentation.Visuals.FindByPredicate([](const FRunEquipmentVisual& Visual)
    {
        return Visual.Role == ERunVisualRole::FullBody || Visual.Role == ERunVisualRole::KeepFace || Visual.Role == ERunVisualRole::KeepGear;
    });
    return Body ? Body->Role : ERunVisualRole::Gear;
}

EBodyLook UCharacterEquipmentComponent::GetBodyLook() const
{
    const AUnitBase* Unit = Cast<AUnitBase>(GetOwner());
    if (Unit && Unit->GetTownForm() != ETownForm::None) return EBodyLook::Hidden;
    const ERunVisualRole Role = GetWornRole();
    if (Role == ERunVisualRole::Gear) return EBodyLook::Normal;
    return Role == ERunVisualRole::KeepFace ? EBodyLook::KeepFace : EBodyLook::Hidden;
}

void UCharacterEquipmentComponent::RestoreStealth()
{
    for (const FStealthMesh& Entry : StealthMeshes)
    {
        if (!IsValid(Entry.Mesh)) continue;
        for (int32 Index = 0; Index < Entry.Materials.Num(); ++Index) Entry.Mesh->SetMaterial(Index, Entry.Materials[Index]);
    }
    StealthMeshes.Reset();
}

void UCharacterEquipmentComponent::RefreshForm()
{
    AActor* Owner = GetOwner();
    if (!IsValid(Owner)) return;
    RestoreStealth();
    const AUnitBase* Unit = Cast<AUnitBase>(Owner);
    const ETownForm Form = Unit ? Unit->GetTownForm() : ETownForm::None;
    const ERunVisualRole Worn = GetWornRole();
    static const FGameplayTag WeaponTag = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon"));
    for (int32 Index = 0; Index < EquipmentMeshes.Num() && Index < Presentation.Visuals.Num(); ++Index)
    {
        const FRunEquipmentVisual& Visual = Presentation.Visuals[Index];
        const bool bWeapon = Visual.ItemTags.HasTag(WeaponTag)
            || Visual.SlotTag == URunEquipmentCatalog::GetWeaponSlot(0)
            || Visual.SlotTag == URunEquipmentCatalog::GetWeaponSlot(1);
        bool bShow = true;
        if (Visual.Role == ERunVisualRole::Cocoon) bShow = Form == ETownForm::Cocoon;
        else if (Visual.Role == ERunVisualRole::Beast) bShow = Form == ETownForm::Beast;
        else if (Form != ETownForm::None) bShow = false;
        else if (Visual.Role == ERunVisualRole::Gear && Worn == ERunVisualRole::KeepGear) bShow = !Visual.bUseSkinTone;
        else if (Visual.Role == ERunVisualRole::Gear && Worn != ERunVisualRole::Gear) bShow = bWeapon;
        // Hidden-in-game is separate from visibility, which other presentation code already controls.
        // 표시 여부는 다른 표현 코드가 이미 다루므로 게임 중 숨김 값만 따로 씁니다.
        if (IsValid(EquipmentMeshes[Index])) EquipmentMeshes[Index]->SetHiddenInGame(!bShow);
    }
    if (UCharacterAppearanceComponent* Appearance = Owner->FindComponentByClass<UCharacterAppearanceComponent>()) Appearance->RefreshLayerVisibility();
    if (!Unit || (!Unit->IsTownStealthed() && !Unit->IsShadowBody())) return;
    const URunEquipmentCatalog& Catalog = URunEquipmentCatalog::Get();
    static const FSoftObjectPath Shadow(TEXT("/Game/User_JeHoon/Blueprint/Environment/Abyss/M_ShadowBody.M_ShadowBody"));
    const FSoftObjectPath& VeilPath = Unit->GetTeam() == ETeam::Player ? Catalog.StealthAllyMaterial : Catalog.StealthEnemyMaterial;
    const FSoftObjectPath& Path = Unit->IsTownStealthed() ? VeilPath : Shadow;
    UMaterialInterface* Veil = Cast<UMaterialInterface>(Path.TryLoad());
    if (!Veil)
    {
        UE_LOG(LogCharacterEquipment, Warning, TEXT("은신 또는 그림자 재질을 불러올 수 없습니다. %s"), *Path.ToString());
        return;
    }
    for (UMeshComponent* Mesh : TInlineComponentArray<UMeshComponent*>(Owner))
    {
        if (!Mesh->IsA<USkeletalMeshComponent>() && !Mesh->IsA<UStaticMeshComponent>())
        {
            // Hair cards cannot use the veil material, so they disappear until the stealth ends.
            // 머리카락 카드는 은신 재질을 쓸 수 없어 은신이 끝날 때까지 숨깁니다.
            if (Mesh->GetClass()->GetFName() == TEXT("GroomComponent")) Mesh->SetHiddenInGame(true);
            continue;
        }
        FStealthMesh& Entry = StealthMeshes.AddDefaulted_GetRef();
        Entry.Mesh = Mesh;
        for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
        {
            Entry.Materials.Add(Mesh->GetMaterial(Index));
            Mesh->SetMaterial(Index, Veil);
        }
    }
}

bool UCharacterEquipmentComponent::RefreshEquipment()
{
    AActor* Owner = GetOwner();
    if (IsTemplate() || !IsValid(Owner) || Owner->IsTemplate()
        || !Owner->GetWorld() || !Owner->GetWorld()->IsGameWorld()) return false;
    AUnitBase* Unit = Cast<AUnitBase>(Owner);
    const auto RefreshPresentation = [this, Unit]()
    {
        RefreshForm();
        if (Unit) Unit->RefreshSkillPresentation();
    };
    if (!Presentation.bHasLoadout)
    {
        RestoreStealth();
        UpdateShieldPose(nullptr);
        RestoreBodyMaterials();
        RemoveEquipmentMeshes();
        RefreshPresentation();
        return true;
    }
    USkeletalMeshComponent* Body = Unit ? Unit->GetMesh() : Cast<USkeletalMeshComponent>(Owner->GetRootComponent());
    if (!IsValid(Body) || !IsValid(Body->GetSkeletalMeshAsset()))
    {
        UE_LOG(LogCharacterEquipment, Warning, TEXT("%s has no valid body skeletal mesh for equipment; retaining the previous equipment."), *GetPathName());
        return false;
    }
    TArray<UObject*> Assets;
    TArray<UMaterialInterface*> MeshMaterials;
    TArray<UMaterialInterface*> BodyMaterials;
    for (const FRunEquipmentVisual& Visual : Presentation.Visuals)
    {
        UObject* Asset = Visual.Asset.TryLoad();
        const bool bValidAttachment = Visual.bFollowBodyPose ? Cast<USkeletalMesh>(Asset) != nullptr : (Cast<UStaticMesh>(Asset) || Cast<USkeletalMesh>(Asset)) && !Visual.SocketName.IsNone() && Body->DoesSocketExist(Visual.SocketName);
        if (!bValidAttachment || Visual.RelativeTransform.ContainsNaN() || !Visual.RelativeTransform.IsRotationNormalized())
        {
            UE_LOG(LogCharacterEquipment, Warning, TEXT("%s cannot attach %s to %s; retaining the previous equipment."), *GetPathName(), *Visual.Asset.ToString(), *Visual.SocketName.ToString());
            return false;
        }
        Assets.Add(Asset);
        UMaterialInterface* Override = Visual.MeshMaterial.IsNull() ? nullptr : Cast<UMaterialInterface>(Visual.MeshMaterial.TryLoad());
        if (!Visual.MeshMaterial.IsNull() && !IsValid(Override))
        {
            UE_LOG(LogCharacterEquipment, Warning, TEXT("장비 재질을 불러올 수 없습니다. %s"), *Visual.MeshMaterial.ToString());
            return false;
        }
        MeshMaterials.Add(Override);
        if (!Visual.BodyMaterials.IsEmpty())
        {
            if (Visual.BodyMaterials.Num() > Body->GetNumMaterials() || !BodyMaterials.IsEmpty())
            {
                UE_LOG(LogCharacterEquipment, Warning,
                    TEXT("%s cannot apply %d body materials from %s (body has %d slots, another visual already set body materials: %s); retaining the previous equipment."),
                    *GetPathName(), Visual.BodyMaterials.Num(), *Visual.Asset.ToString(), Body->GetNumMaterials(), BodyMaterials.IsEmpty() ? TEXT("false") : TEXT("true"));
                return false;
            }
            for (const FSoftObjectPath& Path : Visual.BodyMaterials)
            {
                UMaterialInterface* Material = Cast<UMaterialInterface>(Path.TryLoad());
                if (!IsValid(Material))
                {
                    UE_LOG(LogCharacterEquipment, Warning, TEXT("%s cannot load body material %s for %s; retaining the previous equipment."),
                        *GetPathName(), *Path.ToString(), *Visual.Asset.ToString());
                    return false;
                }
                BodyMaterials.Add(Material);
            }
        }
    }

    // Resolve every mesh and attachment before replacing the visible equipment.
    // 보이는 장비를 교체하기 전에 모든 메시와 부착 지점을 확인합니다.
    TArray<TObjectPtr<UMeshComponent>> NewMeshes;
    FGameplayTagContainer NewExposedSkin;
    const UCharacterAppearanceComponent* Look = Owner->FindComponentByClass<UCharacterAppearanceComponent>();
    for (int32 Index = 0; Index < Presentation.Visuals.Num(); ++Index)
    {
        const FRunEquipmentVisual& Visual = Presentation.Visuals[Index];
        const FGameplayTag SharedPart = Look ? Look->FindSharedSkin(Visual) : FGameplayTag();
        if (SharedPart.IsValid())
        {
            // Preserve visual indices without creating a second skin mesh owned by equipment.
            // 장비용 피부 메시를 중복 생성하지 않고 표시 항목의 인덱스를 유지합니다.
            NewExposedSkin.AddTag(SharedPart);
            NewMeshes.Add(nullptr);
            continue;
        }
        UMeshComponent* Mesh = nullptr;
        if (UStaticMesh* StaticAsset = Cast<UStaticMesh>(Assets[Index]))
        {
            UStaticMeshComponent* StaticMesh = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
            StaticMesh->SetStaticMesh(StaticAsset);
            Mesh = StaticMesh;
        }
        else
        {
            USkeletalMeshComponent* SkeletalMesh = NewObject<USkeletalMeshComponent>(Owner, NAME_None, RF_Transient);
            SkeletalMesh->SetSkeletalMeshAsset(CastChecked<USkeletalMesh>(Assets[Index]));
            Mesh = SkeletalMesh;
            if (Visual.BodyScale != 1.f) ScaleBody(*SkeletalMesh, Visual.BodyScale);
        }
        if (MeshMaterials[Index])
        {
            for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot) Mesh->SetMaterial(Slot, MeshMaterials[Index]);
        }
        if (Visual.bUseSkinTone && Look
            && Look->AppearanceCatalog)
        {
            if (const FCharacterStyleColor* Skin = Look->AppearanceCatalog->FindSkinTone(Look->Selection.SkinToneId)) Skin->ApplyTo(*Mesh);
            Look->PaintTownSkin(*Mesh);
        }
        Owner->AddInstanceComponent(Mesh);
        NewMeshes.Add(Mesh);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetupAttachment(Body, Visual.SocketName);
        Mesh->SetRelativeTransform(Visual.RelativeTransform);
        if (!Visual.MirroredBone.IsNone())
        {
            // Left and right bones have opposite axes, so negating the bone space mirrors the mesh.
            // 좌우 본은 축 방향이 서로 반대라 본 공간의 부호를 바꾸면 메시가 좌우로 뒤집힙니다.
            const FReferenceSkeleton& Bones = CastChecked<USkeletalMesh>(Assets[Index])->GetRefSkeleton();
            const int32 Bone = Bones.FindBoneIndex(Visual.MirroredBone);
            if (Bone != INDEX_NONE)
            {
                const FTransform Local = Bones.GetBoneAbsoluteTransform(Bone).Inverse();
                Mesh->SetRelativeTransform(FTransform(Local.GetRotation(), -Local.GetTranslation(), -Local.GetScale3D()));
            }
        }
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetSimulatePhysics(false);
        // Worn garments share the body's animated pose so they move with every authored animation and ragdoll.
        // 착용 의상은 몸체의 애니메이션 포즈를 공유하여 작성된 모든 애니메이션과 래그돌을 따라갑니다.
        USkeletalMeshComponent* Garment = Visual.bFollowBodyPose ? CastChecked<USkeletalMeshComponent>(Mesh) : nullptr;
        if (Garment) Garment->SetLeaderPoseComponent(Body, true, false);
        Mesh->RegisterComponent();
        // Registration rebuilds the leader map, so apply the garment's joint mapping afterwards.
        // 컴포넌트 등록 시 본 연결이 초기화되므로 등록 후에 의상용 관절 대응을 적용합니다.
        if (Garment) ApplyEquipmentPoseMap(*Garment, *Body);
        USkeletalMeshComponent* Skinned = Visual.HiddenMaterials.IsEmpty() ? nullptr : Cast<USkeletalMeshComponent>(Mesh);
        for (int32 LOD = 0; Skinned && LOD < Skinned->GetNumLODs(); ++LOD)
        {
            for (const FName Slot : Visual.HiddenMaterials) if (Skinned->GetMaterialIndex(Slot) != INDEX_NONE) Skinned->ShowMaterialSection(Skinned->GetMaterialIndex(Slot), 0, false, LOD);
        }
    }
    RestoreStealth();
    RemoveEquipmentMeshes();
    EquipmentMeshes = MoveTemp(NewMeshes);
    ExposedSkin = MoveTemp(NewExposedSkin);
    UpdateShieldPose(Body);
    RestoreBodyMaterials();
    if (!BodyMaterials.IsEmpty())
    {
        MaterialBody = Body;
        MaterialBodyAsset = Body->GetSkeletalMeshAsset();
        for (int32 Index = 0; Index < Body->GetNumMaterials(); ++Index) OriginalBodyMaterials.Add(Body->GetMaterial(Index));
        for (int32 Index = 0; Index < BodyMaterials.Num(); ++Index) Body->SetMaterial(Index, BodyMaterials[Index]);
    }
    RefreshPresentation();
    return true;
}
