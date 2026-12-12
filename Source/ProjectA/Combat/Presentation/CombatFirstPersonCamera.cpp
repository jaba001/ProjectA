#include "Combat/Presentation/CombatFirstPersonCamera.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Unit/UnitBase.h"

float CombatFirstPersonCameraGeometry::UpdateYaw(float CurrentYaw, float UnitYaw, float DeltaTime, float InterpSpeed, float MaxDegreesPerSecond, bool bReturning)
{
    if (bReturning) return CurrentYaw;
    const float Step = FMath::Clamp(DeltaTime, 0.f, 0.1f);
    const float Alpha = 1.f - FMath::Exp(-FMath::Max(1.f, InterpSpeed) * Step);
    const float DeltaYaw = FMath::FindDeltaAngleDegrees(CurrentYaw, UnitYaw);
    const float MaxStep = FMath::Max(0.f, MaxDegreesPerSecond) * Step;
    return FRotator::NormalizeAxis(CurrentYaw + FMath::Clamp(DeltaYaw * Alpha, -MaxStep, MaxStep));
}

FMinimalViewInfo CombatFirstPersonCameraGeometry::MakeViewTemplate(const FMinimalViewInfo& TacticalPOV, float NearClipPlane)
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

ACombatFirstPersonCamera::ACombatFirstPersonCamera()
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

void ACombatFirstPersonCamera::FollowUnit(AUnitBase* InUnit, const FMinimalViewInfo& TacticalPOV)
{
    FollowedUnit = InUnit;
    bHasPose = false;
    bReturning = false;
    bFrozen = false;
    ViewTemplate = CombatFirstPersonCameraGeometry::MakeViewTemplate(TacticalPOV, 4.f);
    LastView = TacticalPOV;
    // Initialize the pose before blending so the new view target never starts at its spawn origin.
    // 블렌드 전에 구도를 초기화하여 새 시점이 스폰 원점에서 시작하지 않도록 합니다.
    FMinimalViewInfo InitialView;
    CalcCamera(0.f, InitialView);
}

FVector ACombatFirstPersonCamera::ResolveEye(const AUnitBase& Unit) const
{
    const USkeletalMeshComponent* Mesh = Unit.GetMesh();
    if (Mesh && Mesh->GetSkeletalMeshAsset() && Mesh->GetBoneIndex(HeadBone) != INDEX_NONE) return Mesh->GetSocketLocation(HeadBone);
    // Bodies without the mannequin head bone fall back to the capsule top.
    // 마네킹 머리 본이 없는 몸체는 캡슐 상단을 사용합니다.
    return Unit.GetActorLocation() + FVector(0.f, 0.f, Unit.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 0.8f);
}

void ACombatFirstPersonCamera::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    const AUnitBase* Unit = FollowedUnit.Get();
    if (!Unit || (bFrozen && bHasPose))
    {
        OutResult = LastView;
        return;
    }
    const float Step = FMath::Clamp(DeltaTime, 0.f, 0.1f);
    const float Alpha = 1.f - FMath::Exp(-FMath::Max(1.f, PositionInterpSpeed) * Step);
    const FVector Head = ResolveEye(*Unit);
    if (!bHasPose)
    {
        SmoothedEye = Head;
        SmoothedYaw = Unit->GetActorRotation().Yaw;
    }
    else
    {
        SmoothedEye = FMath::Lerp(SmoothedEye, Head, Alpha);
        SmoothedEye = Head + (SmoothedEye - Head).GetClampedToMaxSize(FMath::Max(0.f, MaxPositionLag));
        SmoothedYaw = CombatFirstPersonCameraGeometry::UpdateYaw(SmoothedYaw, Unit->GetActorRotation().Yaw, DeltaTime, YawInterpSpeed, MaxYawDegreesPerSecond, bReturning);
    }
    const FRotator Heading(0.f, SmoothedYaw, 0.f);
    OutResult = ViewTemplate;
    OutResult.Location = SmoothedEye + Heading.Vector() * FMath::Max(0.f, EyeForwardOffset) + FVector(0.f, 0.f, EyeUpOffset);
    OutResult.Rotation = FRotator(FMath::Clamp(Pitch, -30.f, 10.f), SmoothedYaw, 0.f);
    OutResult.FOV = FMath::Clamp(FieldOfView, 60.f, 110.f);
    OutResult.DesiredFOV = OutResult.FOV;
    SetActorLocationAndRotation(OutResult.Location, OutResult.Rotation);
    LastView = OutResult;
    bHasPose = true;
}
