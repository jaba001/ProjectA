#include "UI/MainMenu/MainMenuPreviewStage.h"
#include "ProjectA.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Unit/CharacterPreviewViewExtension.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "DataAsset/CharacterAppearanceCatalog.h"
#include "UI/MainMenu/CharacterPartyDraft.h"

namespace MainMenuPreviewStageConstants
{
    // One preview slot per party member; the stage authors exactly four slot anchors.
    // 파티원마다 프리뷰 슬롯 하나를 두며 스테이지는 정확히 네 개의 슬롯 앵커를 가집니다.
    constexpr int32 SlotCount = 4;
    // Field of view used while one character is focused; the framing math uses its half angle.
    // 캐릭터 하나에 포커스할 때의 시야각이며 구도 계산은 그 절반 각도를 사용합니다.
    constexpr float FocusedFieldOfView = 45.0f;
}

// Adding party slots also requires new slot anchors in this stage.
// 파티 슬롯을 늘리면 이 스테이지에도 슬롯 앵커를 추가해야 합니다.
static_assert(MainMenuPreviewStageConstants::SlotCount == FCharacterPartyDraft::Capacity, "Preview stage slot count must match party capacity.");

AMainMenuPreviewStage::AMainMenuPreviewStage()
{
    PrimaryActorTick.bCanEverTick = true;
    SpawnedPreviewActors.SetNum(MainMenuPreviewStageConstants::SlotCount);
    PreviewBaseRotations.Init(FQuat::Identity, MainMenuPreviewStageConstants::SlotCount);
    AwaitingAppearance.Init(false, MainMenuPreviewStageConstants::SlotCount);

    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
    RootComponent = SceneRoot;

    PreviewCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("PreviewCamera"));
    PreviewCamera->SetupAttachment(SceneRoot);
    PreviewCamera->SetRelativeLocation(FVector(-500.0f, 0.0f, 140.0f));
    PreviewCamera->SetRelativeRotation(FRotator(-5.0f, 0.0f, 0.0f));

    Slot0Anchor = CreateDefaultSubobject<USceneComponent>(TEXT("Slot0Anchor"));
    Slot0Anchor->SetupAttachment(SceneRoot);
    Slot0Anchor->SetRelativeLocation(FVector(0.0f, -450.0f, 0.0f));
    Slot0Anchor->SetRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));

    Slot1Anchor = CreateDefaultSubobject<USceneComponent>(TEXT("Slot1Anchor"));
    Slot1Anchor->SetupAttachment(SceneRoot);
    Slot1Anchor->SetRelativeLocation(FVector(0.0f, -150.0f, 0.0f));
    Slot1Anchor->SetRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));

    Slot2Anchor = CreateDefaultSubobject<USceneComponent>(TEXT("Slot2Anchor"));
    Slot2Anchor->SetupAttachment(SceneRoot);
    Slot2Anchor->SetRelativeLocation(FVector(0.0f, 150.0f, 0.0f));
    Slot2Anchor->SetRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));

    Slot3Anchor = CreateDefaultSubobject<USceneComponent>(TEXT("Slot3Anchor"));
    Slot3Anchor->SetupAttachment(SceneRoot);
    Slot3Anchor->SetRelativeLocation(FVector(0.0f, 450.0f, 0.0f));
    Slot3Anchor->SetRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));
}

void AMainMenuPreviewStage::BeginPlay()
{
    Super::BeginPlay();
    PreviewViewExtension = FSceneViewExtensions::NewExtension<FCharacterPreviewViewExtension>(*this);
    OverviewCameraTransform = PreviewCamera->GetComponentTransform();
    OverviewFieldOfView = PreviewCamera->FieldOfView;
    RefreshOverviewCamera();
}

void AMainMenuPreviewStage::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    APlayerController* Controller = GetWorld()->GetFirstPlayerController();
    if (!Controller || Controller->GetViewTarget() != this) return;
    FIntPoint Size;
    Controller->GetViewportSize(Size.X, Size.Y);
    if (Size.X <= 0 || Size.Y <= 0 || Size == PreviewViewportSize) return;
    PreviewViewportSize = Size;
    if (FocusedSlot == INDEX_NONE) RefreshOverviewCamera();
    else RefreshPreviewFocus();
}

void AMainMenuPreviewStage::RefreshOverviewCamera()
{
    // Reserve the same space for every slot, even before any characters are created.
    // 캐릭터를 생성하기 전부터 모든 슬롯에 같은 공간을 확보합니다.
    constexpr double SlotHalfWidth = 100.0;
    constexpr double FrameWidthFraction = 0.8;
    const double Aspect = PreviewViewportSize.Y > 0 ? static_cast<double>(PreviewViewportSize.X) / PreviewViewportSize.Y : PreviewCamera->AspectRatio;
    const double HalfWidthPerDepth = FMath::Tan(FMath::DegreesToRadians(OverviewFieldOfView * 0.5)) * Aspect / PreviewCamera->AspectRatio;
    double Pullback = 0.0;
    for (int32 Index = 0; Index < MainMenuPreviewStageConstants::SlotCount; ++Index)
    {
        const FVector SlotCenter = GetSlotAnchor(Index)->GetComponentLocation() + GetActorUpVector() * 90.0;
        const FVector Local = OverviewCameraTransform.InverseTransformPositionNoScale(SlotCenter);
        const double RequiredDepth = (FMath::Abs(Local.Y) + SlotHalfWidth) / (FrameWidthFraction * HalfWidthPerDepth);
        Pullback = FMath::Max(Pullback, RequiredDepth - Local.X);
    }
    FTransform Camera = OverviewCameraTransform;
    Camera.AddToTranslation(-Camera.GetUnitAxis(EAxis::X) * Pullback);
    PreviewCamera->SetWorldTransform(Camera);
    PreviewCamera->SetFieldOfView(OverviewFieldOfView);
}

void AMainMenuPreviewStage::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    Super::CalcCamera(DeltaTime, OutResult);
    OutResult.AspectRatioAxisConstraint = AspectRatio_MaintainYFOV;
    if (!GetPreviewActorForSlot(FocusedSlot) || SubjectDistance <= 0.0f) return;

    // Override only the current view so the party overview retains the camera's authored settings.
    // 현재 시점에만 적용해 파티 편성으로 돌아가면 카메라의 원래 설정을 사용합니다.
    FPostProcessSettings& Settings = OutResult.PostProcessSettings;
    Settings.bOverride_DepthOfFieldFocalDistance = true;
    Settings.DepthOfFieldFocalDistance = SubjectDistance;
    Settings.bOverride_DepthOfFieldFstop = true;
    Settings.DepthOfFieldFstop = bFaceZoom ? PortraitFStop : BodyFStop;
}

void AMainMenuPreviewStage::SetPreviewActorForSlot(int32 SlotIndex, FName ClassId)
{
    USceneComponent* SlotAnchor = GetSlotAnchor(SlotIndex);
    if (!SlotAnchor)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[MainMenuPreviewStage] Invalid preview slot index: %d"), SlotIndex);
        return;
    }

    ClearPreviewActorForSlot(SlotIndex);

    const TSubclassOf<AActor>* PreviewActorClass = PreviewActorClasses.Find(ClassId);
    if (!PreviewActorClass || !PreviewActorClass->Get())
    {
        UE_LOG(LogProjectA, Warning, TEXT("[MainMenuPreviewStage] Preview actor class is not configured for ClassId: %s"), *ClassId.ToString());
        return;
    }

    UWorld* World = GetWorld();
    if (!World)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[MainMenuPreviewStage] World is not available."));
        return;
    }

    FActorSpawnParameters SpawnParameters;
    SpawnParameters.Owner = this;
    SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    AActor* PreviewActor = World->SpawnActor<AActor>(PreviewActorClass->Get(), SlotAnchor->GetComponentTransform(), SpawnParameters);
    if (!PreviewActor)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[MainMenuPreviewStage] Failed to spawn preview actor for slot %d."), SlotIndex);
        return;
    }

    PreviewActor->AttachToComponent(SlotAnchor, FAttachmentTransformRules::KeepWorldTransform);
    SpawnedPreviewActors[SlotIndex] = PreviewActor;
    if (const USceneComponent* PreviewRoot = PreviewActor->GetRootComponent()) PreviewBaseRotations[SlotIndex] = PreviewRoot->GetRelativeTransform().GetRotation();
    RefreshPreviewFocus();
    UE_LOG(LogProjectA, Log, TEXT("[MainMenuPreviewStage] Preview actor updated. SlotIndex: %d, ClassId: %s"), SlotIndex, *ClassId.ToString());
}

void AMainMenuPreviewStage::ClearPreviewActorForSlot(int32 SlotIndex)
{
    if (!SpawnedPreviewActors.IsValidIndex(SlotIndex))
    {
        return;
    }

    AActor* PreviewActor = SpawnedPreviewActors[SlotIndex];
    if (IsValid(PreviewActor))
    {
        PreviewActor->Destroy();
    }
    SpawnedPreviewActors[SlotIndex] = nullptr;
    PreviewBaseRotations[SlotIndex] = FQuat::Identity;
    AwaitingAppearance[SlotIndex] = false;
}

void AMainMenuPreviewStage::AwaitPreviewAppearance(int32 SlotIndex)
{
    if (!GetPreviewActorForSlot(SlotIndex)) return;
    AwaitingAppearance[SlotIndex] = true;
    RefreshPreviewVisibility();
}

void AMainMenuPreviewStage::RefreshPreviewVisibility()
{
    for (int32 Index = 0; Index < SpawnedPreviewActors.Num(); ++Index)
    {
        if (AActor* Actor = GetPreviewActorForSlot(Index)) Actor->SetActorHiddenInGame(AwaitingAppearance[Index] || (FocusedSlot != INDEX_NONE && Index != FocusedSlot));
    }
}

void AMainMenuPreviewStage::ClearAllPreviewActors()
{
    ClearPreviewFocus();
    for (int32 Index = 0; Index < SpawnedPreviewActors.Num(); ++Index)
    {
        ClearPreviewActorForSlot(Index);
    }
}

bool AMainMenuPreviewStage::SetPreviewAppearance(int32 SlotIndex, UCharacterAppearanceCatalog* Catalog, const FCharacterAppearanceSelection& Selection)
{
    AActor* PreviewActor = GetPreviewActorForSlot(SlotIndex);
    if (!PreviewActor) return false;
    AwaitingAppearance[SlotIndex] = false;
    RefreshPreviewVisibility();
    // Restore the body orientation before applying appearance so repeated refreshes do not accumulate drag rotation.
    // 외형 적용 전에 몸체 기본 방향을 복원하여 반복 갱신에서 드래그 회전이 누적되지 않게 합니다.
    PreviewActor->SetActorRelativeRotation(PreviewBaseRotations[SlotIndex]);
    UCharacterAppearanceComponent* Appearance = PreviewActor->FindComponentByClass<UCharacterAppearanceComponent>();
    if (!Appearance && Catalog)
    {
        Appearance = NewObject<UCharacterAppearanceComponent>(PreviewActor);
        PreviewActor->AddInstanceComponent(Appearance);
        Appearance->RegisterComponent();
    }
    bool bApplied = Appearance ? Appearance->SetAppearance(Catalog, Selection) : !Catalog && Selection.IsEmpty();
    UCharacterEquipmentComponent* Equipment = PreviewActor->FindComponentByClass<UCharacterEquipmentComponent>();
    if (bApplied && Equipment
        && Equipment->HasEquipmentLoadout()) bApplied = Equipment->SetEquipment(false, {});
    if (bApplied && PreviewActor->GetRootComponent()) PreviewBaseRotations[SlotIndex] = PreviewActor->GetRootComponent()->GetRelativeTransform().GetRotation();
    if (FocusedSlot == SlotIndex)
    {
        if (bFaceZoom) PreviewActor->PrestreamTextures(3.f, true);
        RefreshPreviewFocus();
    }
    return bApplied;
}

void AMainMenuPreviewStage::SetFocusedPreviewSlot(int32 SlotIndex)
{
    if (!GetPreviewActorForSlot(SlotIndex)) return;
    if (FocusedSlot != SlotIndex) bFaceZoom = false;
    FocusedSlot = SlotIndex;
    FocusedYawOffset = 0.0f;
    RefreshPreviewFocus();
}

void AMainMenuPreviewStage::SetFaceZoom(bool bEnabled)
{
    bFaceZoom = bEnabled && FocusedSlot != INDEX_NONE;
    if (bFaceZoom)
    {
        if (AActor* Actor = GetPreviewActorForSlot(FocusedSlot)) Actor->PrestreamTextures(3.f, true);
    }
    RefreshPreviewFocus();
}

void AMainMenuPreviewStage::RefreshPreviewFocus()
{
    AActor* FocusedActor = GetPreviewActorForSlot(FocusedSlot);
    if (!FocusedActor) return;
    RefreshPreviewVisibility();
    // Rotate around the slot anchor while retaining the selected body's local orientation.
    // 선택한 몸체의 로컬 방향을 유지한 채 슬롯 앵커를 기준으로 회전합니다.
    const FQuat RotationOffset(FVector::UpVector, FMath::DegreesToRadians(FocusedYawOffset));
    FocusedActor->SetActorRelativeRotation(RotationOffset * PreviewBaseRotations[FocusedSlot]);
    const USkeletalMeshComponent* Mesh = FocusedActor->FindComponentByClass<USkeletalMeshComponent>();
    const bool bPortrait = bFaceZoom && Mesh && Mesh->DoesSocketExist(TEXT("head"));
    const FVector BodyCenter = Mesh ? Mesh->Bounds.Origin : FocusedActor->GetActorLocation() + FVector(0.0f, 0.0f, 90.0f);
    const FVector Center = bPortrait ? Mesh->GetSocketLocation(TEXT("head")) : BodyCenter;
    const float HalfHeight = bPortrait ? 31.0f : Mesh ? FMath::Max(90.0f, Mesh->Bounds.BoxExtent.Z) : 100.0f;
    int32 Width = 1920;
    int32 Height = 1080;
    if (APlayerController* Controller = GetWorld()->GetFirstPlayerController()) Controller->GetViewportSize(Width, Height);
    const float Aspect = Height > 0 && Width > 0 ? static_cast<float>(Width) / Height : 16.0f / 9.0f;
    const FRotator Rotation(0.0f, OverviewCameraTransform.Rotator().Yaw, 0.0f);
    const FVector Forward = Rotation.Vector();
    const FVector Right = FRotationMatrix(Rotation).GetUnitAxis(EAxis::Y);
    const float HorizontalTangent = FMath::Tan(FMath::DegreesToRadians(MainMenuPreviewStageConstants::FocusedFieldOfView * 0.5f));
    // Maintain vertical framing at the authored lens aspect. Only the panel offset depends on viewport width.
    // 카메라에 설정된 비율로 세로 구도를 유지하고 패널용 가로 여백만 화면 너비에 맞춥니다.
    const float FrameHalfHeight = HalfHeight * FMath::Max(0.1f, FocusedCameraDistanceScale);
    SubjectDistance = FrameHalfHeight * PreviewCamera->AspectRatio / HorizontalTangent;
    PreviewCamera->SetWorldLocationAndRotation(Center - Forward * SubjectDistance + Right * FrameHalfHeight * Aspect * 0.38f, Rotation);
    PreviewCamera->SetFieldOfView(MainMenuPreviewStageConstants::FocusedFieldOfView);
}

void AMainMenuPreviewStage::RotateFocusedPreview(float DeltaYaw)
{
    if (FocusedSlot == INDEX_NONE) return;
    FocusedYawOffset = FRotator::NormalizeAxis(FocusedYawOffset + DeltaYaw);
    RefreshPreviewFocus();
}

void AMainMenuPreviewStage::ClearPreviewFocus()
{
    if (FocusedSlot == INDEX_NONE) return;
    for (int32 Index = 0; Index < SpawnedPreviewActors.Num(); ++Index)
    {
        if (AActor* Actor = GetPreviewActorForSlot(Index)) Actor->SetActorRelativeRotation(PreviewBaseRotations[Index]);
    }
    RefreshOverviewCamera();
    bFaceZoom = false;
    FocusedSlot = INDEX_NONE;
    RefreshPreviewVisibility();
    FocusedYawOffset = 0.0f;
}

AActor* AMainMenuPreviewStage::GetPreviewActorForSlot(int32 SlotIndex) const
{
    return SpawnedPreviewActors.IsValidIndex(SlotIndex) && IsValid(SpawnedPreviewActors[SlotIndex]) ? SpawnedPreviewActors[SlotIndex].Get() : nullptr;
}

void AMainMenuPreviewStage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ClearAllPreviewActors();
    Super::EndPlay(EndPlayReason);
}

USceneComponent* AMainMenuPreviewStage::GetSlotAnchor(int32 SlotIndex) const
{
    switch (SlotIndex)
    {
    case 0:
        return Slot0Anchor;
    case 1:
        return Slot1Anchor;
    case 2:
        return Slot2Anchor;
    case 3:
        return Slot3Anchor;
    default:
        return nullptr;
    }
}
