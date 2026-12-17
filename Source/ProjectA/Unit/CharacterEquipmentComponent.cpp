#include "Unit/CharacterEquipmentComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Unit/UnitBase.h"
#include "Unit/CharacterAppearanceComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogCharacterEquipment, Log, All);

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

void UCharacterEquipmentComponent::OnUnregister()
{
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

bool UCharacterEquipmentComponent::RefreshEquipment()
{
    AActor* Owner = GetOwner();
    if (IsTemplate() || !IsValid(Owner) || Owner->IsTemplate()
        || !Owner->GetWorld() || !Owner->GetWorld()->IsGameWorld()) return false;
    AUnitBase* Unit = Cast<AUnitBase>(Owner);
    const auto RefreshPresentation = [Owner, Unit]()
    {
        if (UCharacterAppearanceComponent* Appearance = Owner->FindComponentByClass<UCharacterAppearanceComponent>()) Appearance->RefreshLayerVisibility();
        if (Unit) Unit->RefreshSkillPresentation();
    };
    if (!Presentation.bHasLoadout)
    {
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
    for (int32 Index = 0; Index < Presentation.Visuals.Num(); ++Index)
    {
        const FRunEquipmentVisual& Visual = Presentation.Visuals[Index];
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
        }
        Owner->AddInstanceComponent(Mesh);
        NewMeshes.Add(Mesh);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetupAttachment(Body, Visual.SocketName);
        Mesh->SetRelativeTransform(Visual.RelativeTransform);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetSimulatePhysics(false);
        // Worn garments share the body's animated pose so they move with every authored animation and ragdoll.
        // 착용 의상은 몸체의 애니메이션 포즈를 공유하여 작성된 모든 애니메이션과 래그돌을 따라갑니다.
        if (Visual.bFollowBodyPose) CastChecked<USkeletalMeshComponent>(Mesh)->SetLeaderPoseComponent(Body, true, false);
        Mesh->RegisterComponent();
    }
    RemoveEquipmentMeshes();
    EquipmentMeshes = MoveTemp(NewMeshes);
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
