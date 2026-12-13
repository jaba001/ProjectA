#include "Combat/Presentation/CombatFollowCamera.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Unit/UnitBase.h"

float CombatFollowCameraGeometry::UpdateYaw(float CurrentYaw, float UnitYaw, float DeltaTime, float InterpSpeed, float MaxDegreesPerSecond, bool bReturning)
{
    if (bReturning) return CurrentYaw;
    const float Step = FMath::Clamp(DeltaTime, 0.f, 0.1f);
    const float Alpha = 1.f - FMath::Exp(-FMath::Max(1.f, InterpSpeed) * Step);
    const float DeltaYaw = FMath::FindDeltaAngleDegrees(CurrentYaw, UnitYaw);
    const float MaxStep = FMath::Max(0.f, MaxDegreesPerSecond) * Step;
    return FRotator::NormalizeAxis(CurrentYaw + FMath::Clamp(DeltaYaw * Alpha, -MaxStep, MaxStep));
}

FMinimalViewInfo CombatFollowCameraGeometry::MakeViewTemplate(const FMinimalViewInfo& TacticalPOV, float NearClipPlane)
{
    FMinimalViewInfo Template;
    Template.PostProcessSettings = TacticalPOV.PostProcessSettings;
    Template.PostProcessBlendWeight = TacticalPOV.PostProcessBlendWeight;
    Template.AspectRatio = TacticalPOV.AspectRatio;
    Template.AspectRatioAxisConstraint = AspectRatio_MaintainYFOV;
    Template.PerspectiveNearClipPlane = NearClipPlane;
    Template.bConstrainAspectRatio = false;
    return Template;
}

float CombatFollowCameraGeometry::FitDistance(float Radius, float FieldOfView)
{
    const float HalfAngle = FMath::DegreesToRadians(FMath::Clamp(FieldOfView, 10.f, 170.f) * 0.5f);
    return FMath::Max(0.f, Radius) / FMath::Sin(HalfAngle);
}

ACombatFollowCamera::ACombatFollowCamera()
{
    // Camera actors bypass CalcCamera; a plain view target keeps the custom POV on the engine camera path.
    // CameraActor는 CalcCamera를 우회하므로 일반 시점 액터로 엔진의 커스텀 POV 호출 경로를 사용합니다.
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("CameraRoot"));
    bFindCameraComponentWhenViewTarget = false;
    PrimaryActorTick.bCanEverTick = false;
    bReplicates = false;
    SetReplicateMovement(false);
    SetActorEnableCollision(false);
}

void ACombatFollowCamera::FollowUnit(AUnitBase* InUnit, const FMinimalViewInfo& TacticalPOV)
{
    FollowedUnit = InUnit;
    OverviewUnits.Reset();
    bOverview = false;
    bHasPose = false;
    bReturning = false;
    bFrozen = false;
    ViewTemplate = CombatFollowCameraGeometry::MakeViewTemplate(TacticalPOV, 10.f);
    LastView = TacticalPOV;
    // Initialize the pose before blending so the new view target never starts at its spawn origin.
    // 블렌드 전에 구도를 초기화하여 새 시점이 스폰 원점에서 시작하지 않도록 합니다.
    FMinimalViewInfo InitialView;
    CalcCamera(0.f, InitialView);
}

void ACombatFollowCamera::ShowOverview(const TArray<AUnitBase*>& InUnits, const FMinimalViewInfo& TacticalPOV)
{
    FollowedUnit.Reset();
    OverviewUnits.Reset();
    for (AUnitBase* Unit : InUnits) OverviewUnits.Add(Unit);
    bOverview = true;
    OverviewBaseYaw = TacticalPOV.Rotation.Yaw;
    bHasPose = false;
    bReturning = false;
    bFrozen = false;
    ViewTemplate = CombatFollowCameraGeometry::MakeViewTemplate(TacticalPOV, 10.f);
    LastView = TacticalPOV;
    FMinimalViewInfo InitialView;
    CalcCamera(0.f, InitialView);
}

void ACombatFollowCamera::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    const AUnitBase* Unit = FollowedUnit.Get();
    if ((!bOverview && !Unit) || (bFrozen && bHasPose))
    {
        OutResult = LastView;
        return;
    }
    if (bOverview) CalcOverview(DeltaTime, OutResult);
    else CalcFollow(DeltaTime, *Unit, OutResult);
    SetActorLocationAndRotation(OutResult.Location, OutResult.Rotation);
    LastView = OutResult;
    bHasPose = true;
}

void ACombatFollowCamera::CalcFollow(float DeltaTime, const AUnitBase& Unit, FMinimalViewInfo& OutResult)
{
    const float Step = FMath::Clamp(DeltaTime, 0.f, 0.1f);
    const float Alpha = 1.f - FMath::Exp(-FMath::Max(1.f, PositionInterpSpeed) * Step);
    const FVector Focus = Unit.GetActorLocation();
    if (!bHasPose)
    {
        SmoothedFocus = Focus;
        SmoothedYaw = Unit.GetActorRotation().Yaw;
    }
    else
    {
        SmoothedFocus = FMath::Lerp(SmoothedFocus, Focus, Alpha);
        SmoothedFocus = Focus + (SmoothedFocus - Focus).GetClampedToMaxSize(FMath::Max(0.f, MaxPositionLag));
        SmoothedYaw = CombatFollowCameraGeometry::UpdateYaw(SmoothedYaw, Unit.GetActorRotation().Yaw, DeltaTime, YawInterpSpeed, MaxYawDegreesPerSecond, bReturning);
    }
    // Sit behind and above the unit, looking at a point over its shoulders along its heading.
    // 유닛 뒤 위쪽에 서서 진행 방향의 어깨 위 지점을 바라봅니다.
    const FVector Heading = FRotator(0.f, SmoothedYaw, 0.f).Vector();
    const FVector Target = SmoothedFocus + FVector(0.f, 0.f, LookAtHeight);
    OutResult = ViewTemplate;
    OutResult.Location = SmoothedFocus - Heading * BoomLength + FVector(0.f, 0.f, BoomHeight);
    OutResult.Rotation = (Target - OutResult.Location).Rotation();
    OutResult.FOV = FMath::Clamp(FieldOfView, 60.f, 110.f);
    OutResult.DesiredFOV = OutResult.FOV;
}

void ACombatFollowCamera::CalcOverview(float DeltaTime, FMinimalViewInfo& OutResult)
{
    // Frame every living unit; once all have fallen keep framing the last known group.
    // 생존 유닛을 모두 담으며 모두 쓰러지면 마지막으로 알던 무리를 계속 비춥니다.
    FBox Bounds(ForceInit);
    for (const TWeakObjectPtr<AUnitBase>& Entry : OverviewUnits)
    {
        if (const AUnitBase* Unit = Entry.Get(); Unit && Unit->IsUnitAlive()) Bounds += Unit->GetActorLocation();
    }
    if (!Bounds.IsValid)
    {
        for (const TWeakObjectPtr<AUnitBase>& Entry : OverviewUnits)
        {
            if (const AUnitBase* Unit = Entry.Get()) Bounds += Unit->GetActorLocation();
        }
    }
    if (!Bounds.IsValid)
    {
        OutResult = LastView;
        return;
    }
    const FVector Focus = Bounds.GetCenter();
    const float Radius = FVector2D(Bounds.GetExtent()).Size() + OverviewMargin;
    const float Distance = FMath::Max(OverviewMinDistance, CombatFollowCameraGeometry::FitDistance(Radius, OverviewFieldOfView));
    if (!bHasPose)
    {
        SmoothedFocus = Focus;
        SmoothedDistance = Distance;
    }
    else
    {
        // Slow drift keeps the whole fight readable without chasing every step.
        // 느리게 따라가 모든 이동을 쫓지 않으면서 전황 전체를 읽기 쉽게 합니다.
        const float Alpha = 1.f - FMath::Exp(-FMath::Max(0.5f, OverviewInterpSpeed) * FMath::Clamp(DeltaTime, 0.f, 0.1f));
        SmoothedFocus = FMath::Lerp(SmoothedFocus, Focus, Alpha);
        SmoothedDistance = FMath::Lerp(SmoothedDistance, Distance, Alpha);
    }
    const FRotator Rotation(FMath::Clamp(OverviewPitch, -80.f, -20.f), OverviewBaseYaw + OverviewYaw, 0.f);
    OutResult = ViewTemplate;
    OutResult.Rotation = Rotation;
    OutResult.Location = SmoothedFocus - Rotation.Vector() * SmoothedDistance;
    OutResult.FOV = FMath::Clamp(OverviewFieldOfView, 40.f, 100.f);
    OutResult.DesiredFOV = OutResult.FOV;
}
