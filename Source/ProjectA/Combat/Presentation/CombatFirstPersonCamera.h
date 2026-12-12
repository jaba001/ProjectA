#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Camera/CameraTypes.h"
#include "CombatFirstPersonCamera.generated.h"

class AUnitBase;

namespace CombatFirstPersonCameraGeometry
{
    // Turns toward the unit heading at a bounded rate; returning holds the current yaw.
    // 유닛 방향으로 제한된 속도로 회전하며 복귀 중에는 현재 방향을 유지합니다.
    PROJECTA_API float UpdateYaw(float CurrentYaw, float UnitYaw, float DeltaTime, float InterpSpeed, float MaxDegreesPerSecond, bool bReturning);
    // Builds the follow view template from the tactical POV.
    // 전술 시점에서 추적 시점 템플릿을 만듭니다.
    PROJECTA_API FMinimalViewInfo MakeViewTemplate(const FMinimalViewInfo& TacticalPOV, float NearClipPlane);
}

// A local first-person view target at the followed unit's eyes; it never possesses or rotates the unit.
// 따라가는 유닛의 눈 위치에 두는 로컬 1인칭 시점이며 유닛을 빙의하거나 회전시키지 않습니다.
UCLASS(NotPlaceable, Transient)
class PROJECTA_API ACombatFirstPersonCamera : public AActor
{
    GENERATED_BODY()

public:
    ACombatFirstPersonCamera();
    void FollowUnit(AUnitBase* InUnit, const FMinimalViewInfo& TacticalPOV);
    AUnitBase* GetFollowedUnit() const { return FollowedUnit.Get(); }
    // Hold the action heading while walking home so the view does not spin 180 degrees.
    // 복귀 이동 중에는 행동 시선을 유지해 시점이 180도 돌지 않게 합니다.
    void SetReturning(bool bInReturning) { bReturning = bInReturning; }
    // A fallen unit's ragdoll head must not drive the view; keep the last pose instead.
    // 쓰러진 유닛의 래그돌 머리가 시점을 흔들지 않도록 마지막 구도를 유지합니다.
    void SetFrozen(bool bInFrozen) { bFrozen = bInFrozen; }
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

    UPROPERTY(EditDefaultsOnly, Category = "Combat|FirstPersonCamera")
    FName HeadBone = TEXT("head");
    // Eye offset from the head bone along the smoothed heading; keeps the camera outside the face mesh.
    // 보간된 시선 방향 기준 머리 본에서 눈까지의 오프셋이며 카메라를 얼굴 메시 밖에 둡니다.
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FirstPersonCamera", meta = (ClampMin = "0", ClampMax = "60", Units = "cm"))
    float EyeForwardOffset = 24.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FirstPersonCamera", meta = (ClampMin = "-30", ClampMax = "40", Units = "cm"))
    float EyeUpOffset = 9.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FirstPersonCamera", meta = (ClampMin = "-30", ClampMax = "10", Units = "deg"))
    float Pitch = -7.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FirstPersonCamera", meta = (ClampMin = "60", ClampMax = "110", Units = "deg"))
    float FieldOfView = 90.f;
    // Head animation bobs; position smoothing keeps attacks readable without lagging behind a dash.
    // 머리 애니메이션 흔들림을 보간해 돌진을 늦게 따라가지 않으면서 공격을 읽기 쉽게 합니다.
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FirstPersonCamera", meta = (ClampMin = "1", ClampMax = "40"))
    float PositionInterpSpeed = 14.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FirstPersonCamera", meta = (ClampMin = "0", ClampMax = "60", Units = "cm"))
    float MaxPositionLag = 30.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FirstPersonCamera", meta = (ClampMin = "1", ClampMax = "30"))
    float YawInterpSpeed = 8.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FirstPersonCamera", meta = (ClampMin = "30", ClampMax = "720"))
    float MaxYawDegreesPerSecond = 240.f;

private:
    FVector ResolveEye(const AUnitBase& Unit) const;
    TWeakObjectPtr<AUnitBase> FollowedUnit;
    UPROPERTY(Transient)
    FMinimalViewInfo ViewTemplate;
    UPROPERTY(Transient)
    FMinimalViewInfo LastView;
    FVector SmoothedEye = FVector::ZeroVector;
    float SmoothedYaw = 0.f;
    bool bHasPose = false;
    bool bReturning = false;
    bool bFrozen = false;
};
