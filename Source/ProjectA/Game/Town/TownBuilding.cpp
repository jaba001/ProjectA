#include "Game/Town/TownBuilding.h"

#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Controller/GameplayPlayerController.h"
#include "Game/Run/RunTownLayout.h"
#include "ProjectA.h"
#include "Unit/CharacterPreviewViewExtension.h"

ATownBuilding::ATownBuilding()
{
    PrimaryActorTick.bCanEverTick = false;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
    RootComponent = SceneRoot;
    ClickBox = CreateDefaultSubobject<UBoxComponent>(TEXT("ClickBox"));
    ClickBox->SetupAttachment(SceneRoot);
    ClickBox->SetBoxExtent(FVector(400.f, 400.f, 400.f));
    ClickBox->SetRelativeLocation(FVector(0.f, 0.f, 400.f));
    ClickBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    ClickBox->SetCollisionResponseToAllChannels(ECR_Ignore);
    ClickBox->SetGenerateOverlapEvents(false);
    ClickBox->SetCanEverAffectNavigation(false);
    ClickBox->ShapeColor = FColor(255, 196, 64);
    FocusCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FocusCamera"));
    FocusCamera->SetupAttachment(SceneRoot);
    FocusCamera->SetRelativeLocationAndRotation(FVector(900.f, 0.f, 500.f), FRotator(-20.f, 180.f, 0.f));
    FocusCamera->SetFieldOfView(55.f);
    // Development defaults: a warm shadowless light in front of the facade, matching the town fill lights in units.
    // 개발 초기값이며 정면 앞의 그림자 없는 따뜻한 조명으로 마을 보조광과 같은 단위를 씁니다.
    FocusLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FocusLight"));
    FocusLight->SetupAttachment(SceneRoot);
    FocusLight->SetMobility(EComponentMobility::Movable);
    FocusLight->SetRelativeLocation(FVector(650.f, 0.f, 600.f));
    FocusLight->SetIntensityUnits(ELightUnits::Candelas);
    FocusLight->SetIntensity(120.f);
    FocusLight->SetAttenuationRadius(1600.f);
    FocusLight->SetLightColor(FLinearColor(1.f, 0.78f, 0.45f));
    FocusLight->SetCastShadows(false);
    FocusLight->SetVisibility(false);
}

void ATownBuilding::BecomeViewTarget(APlayerController* PC)
{
    Super::BecomeViewTarget(PC);
    const AGameplayPlayerController* Visitor = Cast<AGameplayPlayerController>(PC);
    bInConversation = Visitor && Visitor->IsVisitingTownEncounter();
    // A listen server finishes camera blends from a timer, which can arrive after this building's level has left the world.
    // 리슨 서버는 카메라 전환을 타이머로 끝내므로 이 건물의 레벨이 월드에서 빠진 뒤에 호출될 수 있습니다.
    if (!bDeparture && GetWorld()) PortraitViewExtension = FSceneViewExtensions::NewExtension<FCharacterPreviewViewExtension>(*this);
}

void ATownBuilding::EndViewTarget(APlayerController* PC)
{
    PortraitViewExtension.Reset();
    bInConversation = false;
    Super::EndViewTarget(PC);
}

void ATownBuilding::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    Super::CalcCamera(DeltaTime, OutResult);
    // Shift the projection instead of turning the camera, so the authored angle and perspective stay the same.
    // 카메라를 돌리지 않고 투영만 옮겨 제작된 각도와 원근을 그대로 유지합니다.
    if (bInConversation) OutResult.OffCenterProjectionOffset.X += ConversationShift;
}

void ATownBuilding::SetFocused(bool bInFocused)
{
    if (bFocused == bInFocused) return;
    bFocused = bInFocused;
    FocusLight->SetVisibility(bFocused);
    if (!bFocused)
    {
        for (const FFocusedPrimitive& Saved : FocusedPrimitives)
        {
            UPrimitiveComponent* Primitive = Saved.Component.Get();
            if (!Primitive) continue;
            Primitive->SetCustomDepthStencilValue(Saved.StencilValue);
            Primitive->SetRenderCustomDepth(Saved.bRenderCustomDepth);
        }
        FocusedPrimitives.Reset();
        return;
    }
    // A building without baked highlight meshes still gets the light and label, but the missing outline is reported.
    // 구운 강조 메시가 없는 건물도 조명과 이름표는 받지만 빠진 외곽선은 경고로 알립니다.
    if (HighlightActors.IsEmpty() && !bDeparture && !bReportedMissingHighlight)
    {
        bReportedMissingHighlight = true;
        UE_LOG(LogProjectA, Warning, TEXT("%s has no HighlightActors; rebake its town with BuildTownThemes.py."), *GetName());
    }
    for (AActor* Actor : HighlightActors)
    {
        if (!Actor) continue;
        Actor->ForEachComponent<UPrimitiveComponent>(false, [this](UPrimitiveComponent* Primitive)
        {
            if (!Primitive->IsVisible()) return;
            FocusedPrimitives.Add({Primitive, static_cast<bool>(Primitive->bRenderCustomDepth), Primitive->CustomDepthStencilValue});
            Primitive->SetRenderCustomDepth(true);
            Primitive->SetCustomDepthStencilValue(FocusStencilValue);
        });
    }
}

bool ATownBuilding::BelongsToTown(FGameplayTag VisitedTownTag) const
{
    return TownTag.IsValid() ? TownTag == VisitedTownTag : VisitedTownTag == RunTownLayout::GetBasicTownTag();
}

bool ATownBuilding::TraceClick(const FVector& Start, const FVector& End, float& OutDistance) const
{
    // Intersect against the oriented box directly; the box ignores every collision channel.
    // 모든 충돌 채널을 무시하는 상자와 방향을 고려해 직접 교차를 계산합니다.
    const FTransform Transform = ClickBox->GetComponentTransform();
    const FVector LocalStart = Transform.InverseTransformPosition(Start);
    const FVector LocalEnd = Transform.InverseTransformPosition(End);
    const FVector Extent = ClickBox->GetUnscaledBoxExtent();
    FVector HitLocation;
    FVector HitNormal;
    float HitTime = 0.f;
    if (!FMath::LineExtentBoxIntersection(FBox(-Extent, Extent), LocalStart, LocalEnd, FVector::ZeroVector, HitLocation, HitNormal, HitTime)) return false;
    OutDistance = HitTime * FVector::Distance(Start, End);
    return true;
}

FVector ATownBuilding::GetLabelLocation() const
{
    const FTransform Transform = ClickBox->GetComponentTransform();
    return Transform.TransformPosition(FVector(0.f, 0.f, ClickBox->GetUnscaledBoxExtent().Z));
}
