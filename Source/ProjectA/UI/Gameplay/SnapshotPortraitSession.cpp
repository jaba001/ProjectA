#include "UI/Gameplay/SnapshotPortraitSession.h"

#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Game/Run/RunEquipmentRules.h"
#include "GroomComponent.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"

TSharedPtr<FSnapshotPortraitSession> FSnapshotPortraitSession::Create(int32 Count)
{
    if (!FApp::CanEverRender()) return nullptr;
    UClass* StageClass = LoadClass<AActor>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/UI/BP_PvpPortraitStage.BP_PvpPortraitStage_C"));
    if (!StageClass) return nullptr;
    TSharedPtr<FSnapshotPortraitSession> Session = MakeShared<FSnapshotPortraitSession>();
    AActor* Stage = Session->Studio.GetWorld()->SpawnActor<AActor>(StageClass);
    if (!Stage) return nullptr;
    Session->Camera = Stage->FindComponentByClass<USceneCaptureComponent2D>();
    if (!Session->Camera.IsValid()) return nullptr;
    Session->Camera->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    Session->Models.SetNum(Count);
    return Session;
}

AUnitBase* FSnapshotPortraitSession::PoseMember(TSubclassOf<AUnitBase> Class, const FRunPartyMember& Member, FText& Error) const
{
    TArray<FRunEquipmentVisual> Visuals;
    if (!RunEquipmentRules::BuildVisuals(Member, Visuals, Error)) return nullptr;
    return Pose(Class, Member.Appearance, Member.Equipment.bHasLoadout, Visuals, Member.TownGrowth.Effects);
}

AUnitBase* FSnapshotPortraitSession::Pose(TSubclassOf<AUnitBase> Class, const FCharacterAppearanceSelection& Appearance, bool bHasLoadout, const TArray<FRunEquipmentVisual>& Visuals, const FGameplayTagContainer& TownEffects) const
{
    if (!Class || !Camera.IsValid()) return nullptr;
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.ObjectFlags |= RF_Transient;
    Params.CustomPreSpawnInitialization = [&Appearance](AActor* Actor)
    {
        if (UCharacterAppearanceComponent* Parts = CastChecked<AUnitBase>(Actor)->CharacterAppearance) Parts->Selection = Appearance;
    };
    AUnitBase* Model = Camera->GetWorld()->SpawnActor<AUnitBase>(Class, FTransform::Identity, Params);
    if (!Model) return nullptr;
    if (Model->CharacterAppearance && Model->CharacterEquipment
        && Model->CharacterAppearance->SetAppearance(Model->CharacterAppearance->AppearanceCatalog, Appearance)
        && Model->CharacterEquipment->SetEquipment(bHasLoadout, Visuals))
    {
        Model->SetTownEffects(TownEffects);
        USkeletalMeshComponent* Body = Model->GetMesh();
        Body->TickAnimation(0.f, false);
        Body->RefreshBoneTransforms();
        // Keep the PvP headshot framing authored on the stage.
        // PvP 얼굴 사진은 무대에 지정한 구도에 맞춥니다.
        const double HeadZ = Body->DoesSocketExist(TEXT("head")) ? Body->GetSocketLocation(TEXT("head")).Z : Model->GetPawnViewLocation().Z;
        Model->AddActorWorldOffset(FVector(0.0, 0.0, -HeadZ));
        return Model;
    }
    Model->Destroy();
    return nullptr;
}

UTextureRenderTarget2D* FSnapshotPortraitSession::AddModel(int32 Index, AUnitBase& Model, FIntPoint Size, bool bFullBody)
{
    Models[Index] = &Model;
    if (bFullBody)
    {
        // Fit the capsule and equipment into the portrait while preserving the stage's lighting, angle and horizontal field of view.
        // 무대 조명·각도·수평 시야각을 유지하고 체형과 장비가 전신 사진에 들어오도록 모델의 거리를 맞춥니다.
        const double HalfHeight = Model.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 1.28;
        const double HalfWidth = HalfHeight * Size.X / Size.Y;
        const double Distance = HalfWidth / FMath::Tan(FMath::DegreesToRadians(FMath::Max(1.f, Camera->FOVAngle) * 0.5));
        Model.SetActorLocation(Camera->GetComponentLocation() + Camera->GetForwardVector() * Distance);
    }
    TInlineComponentArray<UMeshComponent*> Meshes(&Model);
    for (UMeshComponent* Mesh : Meshes)
    {
        for (UMaterialInterface* Material : Mesh->GetMaterials()) if (Material) Materials.Add(Material);
        TArray<UTexture*> Assets;
        Mesh->GetUsedTextures(Assets, GetCurrentMaterialQualityLevelChecked());
        for (UTexture* Asset : Assets)
        {
            UTexture2D* Texture = Cast<UTexture2D>(Asset);
            if (Texture && !Texture->IsCurrentlyVirtualTextured()) Textures.Add(Texture);
        }
    }
    UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient);
    Target->RenderTargetFormat = RTF_RGBA8_SRGB;
    Target->ClearColor = FLinearColor::Black;
    Target->InitAutoFormat(Size.X, Size.Y);
    Photograph(Index, Target);
    return Target;
}

bool FSnapshotPortraitSession::Photograph(int32 Index, UTextureRenderTarget2D* Target) const
{
    AUnitBase* Model = Models[Index].Get();
    if (!Model || !Target
        || !Camera.IsValid()) return false;
    // The preview world does not tick. Sync visible grooms to the posed face before capture.
    // 미리보기 월드는 틱이 없어 촬영 전에 보이는 머리카락과 수염을 얼굴 위치에 맞춥니다.
    for (UGroomComponent* Groom : TInlineComponentArray<UGroomComponent*>(Model))
    {
        if (Groom->IsRegistered() && Groom->IsVisible()) Groom->TickComponent(0.f, LEVELTICK_All, nullptr);
    }
    Camera->ShowOnlyActorComponents(Model, true);
    Camera->TextureTarget = Target;
    Camera->CaptureScene();
    Camera->TextureTarget = nullptr;
    Camera->ClearShowOnlyComponents();
    return true;
}

void FSnapshotPortraitSession::BeginStreaming()
{
    RequestDetails();
    Started = FPlatformTime::Seconds();
}

bool FSnapshotPortraitSession::IsStreaming()
{
    if (!Camera.IsValid()) return false;
    // Only the editor compiles materials on demand; cooked materials are always ready.
    // 재질을 그때그때 컴파일하는 것은 에디터뿐이며 쿠킹된 재질은 항상 준비되어 있습니다.
    bool bCompiling = false;
    for (const TWeakObjectPtr<UMaterialInterface>& Material : Materials) bCompiling |= Material.IsValid() && Material->IsCompiling();
    const double Elapsed = FPlatformTime::Seconds() - Started;
    if (bCompiling) return Elapsed < 30.0;
    return !RequestDetails() && Elapsed < 1.1;
}

// Limit texture detail to the size needed for portraits to avoid exhausting the streaming pool.
// 전체 스트리밍 메모리를 소진하지 않도록 초상화에 필요한 수준으로 텍스처 해상도를 제한합니다.
bool FSnapshotPortraitSession::RequestDetails()
{
    constexpr int32 PortraitMips = 12;
    bool bReady = true;
    for (const TWeakObjectPtr<UTexture2D>& Asset : Textures)
    {
        UTexture2D* Texture = Asset.Get();
        if (!Texture || !Texture->IsStreamable()) continue;
        const FStreamableRenderResourceState& State = Texture->GetStreamableResourceState();
        const int32 Wanted = FMath::Min<int32>(PortraitMips, State.MaxNumLODs);
        if (State.NumResidentLODs >= Wanted) continue;
        if (State.NumRequestedLODs < Wanted) Texture->StreamIn(Wanted, true);
        bReady = false;
    }
    return bReady;
}
