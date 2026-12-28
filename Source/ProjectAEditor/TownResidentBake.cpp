#include "CharacterAppearanceAssetLibrary.h"
#include "Animation/SkeletalMeshActor.h"
#include "Animation/Skeleton.h"
#include "AssetCompilingManager.h"
#include "DataAsset/CharacterAppearanceCatalog.h"
#include "Engine/SkeletalMesh.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Town/TownResidentPartComponent.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "GroomComponent.h"
#include "Materials/MaterialInterface.h"

namespace
{
    struct FResidentLayer
    {
        USkeletalMesh* Mesh = nullptr;
        UMaterialInterface* Material = nullptr;
        FTransform Fit = FTransform::Identity;
        bool bBareSkin = false;
    };

    // Exposed limbs use the same skin material as the player's short-sleeved armor.
    // 옷 밖으로 드러난 팔은 플레이어의 반소매 갑옷과 같은 피부 재질을 쓴다.
    const FRunEquipmentUnderlayer* FindBareSkin(const USkeletalMesh* Mesh, FName BodyId)
    {
        const URunEquipmentCatalog& Equipment = URunEquipmentCatalog::Get();
        return Equipment.Underlayers.FindByPredicate([&](const FRunEquipmentUnderlayer& Layer)
        {
            return Layer.bUseSkinTone && Equipment.ResolveBodyMesh(Layer.MeshAsset, BodyId) == FSoftObjectPath(Mesh);
        });
    }

    // Match by asset, not by component registration order after streaming.
    // 스트리밍 후의 컴포넌트 등록 순서에 의존하지 않고 에셋으로 대조한다.
    bool MatchesResident(const TInlineComponentArray<UTownResidentPartComponent*>& Parts, const TArray<FResidentLayer>& Layers,
        const TArray<UGroomBindingAsset*>& Bindings, const FCharacterAppearanceSelection& Selection, USkeletalMeshComponent* Body, UCharacterAppearanceCatalog* Catalog)
    {
        if (Parts.Num() != Layers.Num() || Body->IsVisible() != (Catalog == nullptr)) return false;
        for (const FResidentLayer& Layer : Layers)
        {
            auto* const* Found = Parts.FindByPredicate([&Layer](const UTownResidentPartComponent* Part)
            {
                return Part->GetSkeletalMeshAsset() == Layer.Mesh;
            });
            if (!Found) return false;
            UTownResidentPartComponent* Part = *Found;
            if (Part->GetAttachParent() != Body || Part->LeaderPoseComponent.Get() != Body
                || !Part->HeadFit.Equals(Layer.Fit) || (Layer.Material && Part->GetMaterial(0) != Layer.Material)) return false;
            if (Layer.bBareSkin)
            {
                if (Part->Palette != Catalog || Part->SkinToneId != Selection.SkinToneId) return false;
                for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
                {
                    if (Part->GetMaterial(Slot) != Layer.Material) return false;
                }
            }
            if (!Catalog || Layer.Mesh != Layers[0].Mesh) continue;
            if (Part->SkinToneId != Selection.SkinToneId || Part->HairColorId != Selection.HairColorId
                || Part->Palette != Catalog) return false;
            TArray<UGroomBindingAsset*> Missing = Bindings;
            for (USceneComponent* Child : Part->GetAttachChildren())
            {
                if (const auto* Groom = Cast<UGroomComponent>(Child))
                {
                    if (!Groom->BindingAsset || !Missing.RemoveSingle(Groom->BindingAsset.Get())
                        || Groom->GroomAsset != Groom->BindingAsset->GetGroom()) return false;
                }
            }
            if (!Missing.IsEmpty()) return false;
        }
        return true;
    }

    template <typename T>
    T* AddResidentComponent(ASkeletalMeshActor* Actor, USkeletalMeshComponent* Parent)
    {
        T* Part = NewObject<T>(Actor, NAME_None, RF_Transactional);
        Actor->AddInstanceComponent(Part);
        Part->SetupAttachment(Parent);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        return Part;
    }
}

int32 UCharacterAppearanceAssetLibrary::BakeTownResident(ASkeletalMeshActor* Actor, UCharacterAppearanceCatalog* Catalog, const FCharacterAppearanceSelection& Selection,
    const TArray<USkeletalMesh*>& Clothes, bool bApply)
{
    if (!Actor || !Actor->GetWorld() || Actor->GetWorld()->IsGameWorld()) return -1;
    USkeletalMeshComponent* Body = Actor->GetSkeletalMeshComponent();
    TInlineComponentArray<UTownResidentPartComponent*> Parts(Actor);
    TArray<FResidentLayer> Layers;
    TArray<UGroomBindingAsset*> Bindings;
    if (Catalog)
    {
        FText Error;
        if (!Catalog->ValidateSelection(Selection, Error))
        {
            UE_LOG(LogTemp, Error, TEXT("%s %s"), *Actor->GetActorLabel(), *Error.ToString());
            return -1;
        }
        const FCharacterAppearanceBodyVariant* Variant = Catalog->FindBodyVariant(Selection.BodyId);
        if (!Variant || Clothes.IsEmpty() || Clothes.Contains(nullptr)) return -1;
        USkeletalMesh* Leader = Variant->Mesh.LoadSynchronous();
        UAnimationAsset* Idle = Variant->PreviewAnimation.LoadSynchronous();
        if (!Leader || !Idle
            || !Idle->GetSkeleton() || !Idle->GetSkeleton()->IsCompatibleMesh(Leader)) return -1;
        if (bApply && (Body->GetSkeletalMeshAsset() != Leader
            || Body->AnimationData.AnimToPlay != Idle)) return -1;
        // Use the player catalog's fitted face and helmet. The town recipe supplies the complete outfit.
        // 플레이어 카탈로그의 보정된 얼굴과 투구를 쓰고 주민 제작표에서 복장 한 벌을 지정한다.
        Catalog->ForEachStyleMesh(Selection, [&](const FCharacterStyleMesh& Style, const FCharacterStyleColor* Color)
        {
            if (Color || Style.HiddenBySlot == FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Head")))
            {
                Layers.Add({Style.Mesh.LoadSynchronous(), Style.Material.LoadSynchronous(), Style.HeadFit});
            }
        });
        if (Layers.IsEmpty() || !Layers[0].Material) return -1;
        for (const FResidentLayer& Layer : Layers)
        {
            if (!Layer.Mesh || Layer.Mesh->GetRefSkeleton().FindBoneIndex(TEXT("head")) == INDEX_NONE) return -1;
        }
        for (USkeletalMesh* Mesh : Clothes)
        {
            if (Mesh->GetSkeleton() != Leader->GetSkeleton()) return -1;
            FResidentLayer& Layer = Layers.Add_GetRef({Mesh});
            if (const FRunEquipmentUnderlayer* Skin = FindBareSkin(Mesh, Selection.BodyId))
            {
                const FSoftObjectPath* BodyMaterial = Skin->MaterialByBody.Find(Selection.BodyId);
                Layer.Material = Cast<UMaterialInterface>((BodyMaterial ? *BodyMaterial : Skin->Material).TryLoad());
                Layer.bBareSkin = true;
                if (!Layer.Material) return -1;
            }
        }
        TArray<FCharacterGroomPart> Hair;
        Catalog->GetVisibleGrooms(Selection, Hair);
        for (const FCharacterGroomPart& Part : Hair)
        {
            UGroomBindingAsset* Binding = Part.Binding.LoadSynchronous();
            if (!Binding || !Binding->GetGroom() || Binding->GetTargetSkeletalMesh() != Layers[0].Mesh) return -1;
            Bindings.Add(Binding);
        }
    }
    else if (!Clothes.IsEmpty())
    {
        // Keep the creature visible under its own modular gear.
        // 종족별 방어구는 원래 몸체를 보이게 두고 같은 뼈대를 따라가게 한다.
        USkeletalMesh* Base = Body->GetSkeletalMeshAsset();
        if (!Base || !Base->GetSkeleton()) return -1;
        for (USkeletalMesh* Mesh : Clothes)
        {
            if (!Mesh || Mesh->GetSkeleton() != Base->GetSkeleton()) return -1;
            Layers.Add({Mesh});
        }
    }
    if (MatchesResident(Parts, Layers, Bindings, Selection, Body, Catalog)) return 0;
    if (!bApply) return 1;
    Actor->Modify();
    Body->Modify();
    for (UTownResidentPartComponent* Part : Parts)
    {
        TArray<USceneComponent*> Children = Part->GetAttachChildren();
        for (USceneComponent* Child : Children)
        {
            if (UGroomComponent* Groom = Cast<UGroomComponent>(Child)) Groom->DestroyComponent();
        }
        Part->DestroyComponent();
    }
    Body->SetVisibility(!Catalog, false);
    Body->VisibilityBasedAnimTickOption = Catalog ? EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones : EVisibilityBasedAnimTickOption::AlwaysTickPose;
    for (const FResidentLayer& Layer : Layers)
    {
        auto* Part = AddResidentComponent<UTownResidentPartComponent>(Actor, Body);
        Part->SetSkeletalMeshAsset(Layer.Mesh);
        Part->HeadFit = Layer.Fit;
        if (Layer.Material) Part->SetMaterial(0, Layer.Material);
        if (Layer.bBareSkin)
        {
            for (int32 Slot = 1; Slot < Part->GetNumMaterials(); ++Slot) Part->SetMaterial(Slot, Layer.Material);
            Part->Palette = Catalog;
            Part->SkinToneId = Selection.SkinToneId;
        }
        Part->RegisterComponent();
        if (!Catalog || Layer.Mesh != Layers[0].Mesh) continue;
        Part->Palette = Catalog;
        Part->SkinToneId = Selection.SkinToneId;
        Part->HairColorId = Selection.HairColorId;
        for (UGroomBindingAsset* Binding : Bindings)
        {
            UObject* Assets[] = {Binding->GetGroom(), Binding};
            FAssetCompilingManager::Get().FinishCompilationForObjects(Assets);
            auto* Groom = AddResidentComponent<UGroomComponent>(Actor, Part);
            Groom->SetUseCards(true);
            Groom->SetGroomAsset(Binding->GetGroom(), Binding, false);
            Groom->SimulationSettings.bOverrideSettings = true;
            Groom->SetEnableSimulation(false);
            Groom->RegisterComponent();
        }
    }
    return 1;
}
