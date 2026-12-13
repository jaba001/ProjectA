#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Camera/CameraTypes.h"
#include "CombatFollowCamera.generated.h"

class AUnitBase;

namespace CombatFollowCameraGeometry
{
    // Turns toward the unit heading at a bounded rate; returning holds the current yaw.
    // 유닛 방향으로 제한된 속도로 회전하며 복귀 중에는 현재 방향을 유지합니다.
    PROJECTA_API float UpdateYaw(float CurrentYaw, float UnitYaw, float DeltaTime, float InterpSpeed, float MaxDegreesPerSecond, bool bReturning);
    // Builds the follow view template from the tactical POV.
    // 전술 시점에서 추적 시점 템플릿을 만듭니다.
    PROJECTA_API FMinimalViewInfo MakeViewTemplate(const FMinimalViewInfo& TacticalPOV, float NearClipPlane);
    // Distance at which a sphere of the given radius fills the horizontal field of view.
    // 주어진 반지름의 구가 수평 시야를 채우는 거리입니다.
    PROJECTA_API float FitDistance(float Radius, float FieldOfView);
}

// A local combat view target: a third-person camera behind one unit, or a distant quarter view framing every living unit.
// It never possesses or rotates a unit.
// 로컬 전투 시점 대상이며 한 유닛 뒤의 3인칭 카메라이거나 생존 유닛 전체를 비추는 먼 쿼터뷰입니다.
// 유닛을 빙의하거나 회전시키지 않습니다.
UCLASS(NotPlaceable, Transient)
class PROJECTA_API ACombatFollowCamera : public AActor
{
    GENERATED_BODY()

public:
    ACombatFollowCamera();
    void FollowUnit(AUnitBase* InUnit, const FMinimalViewInfo& TacticalPOV);
    void ShowOverview(const TArray<AUnitBase*>& InUnits, const FMinimalViewInfo& TacticalPOV);
    AUnitBase* GetFollowedUnit() const { return FollowedUnit.Get(); }
    bool IsOverview() const { return bOverview; }
    // Hold the action heading while walking home so the view does not spin 180 degrees.
    // 복귀 이동 중에는 행동 시선을 유지해 시점이 180도 돌지 않게 합니다.
    void SetReturning(bool bInReturning) { bReturning = bInReturning; }
    // A fallen unit's ragdoll must not drive the view; keep the last pose instead.
    // 쓰러진 유닛의 래그돌이 시점을 흔들지 않도록 마지막 구도를 유지합니다.
    void SetFrozen(bool bInFrozen) { bFrozen = bInFrozen; }
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

    // Third-person boom behind the unit, measured from its capsule center.
    // 캡슐 중심에서 잰 유닛 뒤쪽 3인칭 붐 길이입니다.
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FollowCamera", meta = (ClampMin = "150", ClampMax = "1500", Units = "cm"))
    float BoomLength = 520.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FollowCamera", meta = (ClampMin = "0", ClampMax = "600", Units = "cm"))
    float BoomHeight = 220.f;
    // Point above the capsule center the camera looks at, so the unit sits slightly below screen center.
    // 카메라가 바라보는 캡슐 중심 위 지점이며 유닛이 화면 중앙보다 조금 아래에 보입니다.
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FollowCamera", meta = (ClampMin = "0", ClampMax = "300", Units = "cm"))
    float LookAtHeight = 90.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FollowCamera", meta = (ClampMin = "60", ClampMax = "110", Units = "deg"))
    float FieldOfView = 80.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FollowCamera", meta = (ClampMin = "1", ClampMax = "40"))
    float PositionInterpSpeed = 10.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FollowCamera", meta = (ClampMin = "0", ClampMax = "300", Units = "cm"))
    float MaxPositionLag = 120.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FollowCamera", meta = (ClampMin = "1", ClampMax = "30"))
    float YawInterpSpeed = 6.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|FollowCamera", meta = (ClampMin = "30", ClampMax = "720"))
    float MaxYawDegreesPerSecond = 180.f;

    // Quarter view: fixed diagonal direction looking down on the whole fight; yaw is relative to the arena's tactical view.
    // 쿼터뷰: 전투 전체를 내려다보는 고정 대각선 방향이며 요는 전투장 전술 시점 기준입니다.
    UPROPERTY(EditDefaultsOnly, Category = "Combat|OverviewCamera", meta = (ClampMin = "-80", ClampMax = "-20", Units = "deg"))
    float OverviewPitch = -45.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|OverviewCamera", meta = (Units = "deg"))
    float OverviewYaw = 45.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|OverviewCamera", meta = (ClampMin = "40", ClampMax = "100", Units = "deg"))
    float OverviewFieldOfView = 60.f;
    // Extra space around the living units and the closest the quarter view may come.
    // 생존 유닛 주변 여유 공간과 쿼터뷰가 다가올 수 있는 최소 거리입니다.
    UPROPERTY(EditDefaultsOnly, Category = "Combat|OverviewCamera", meta = (ClampMin = "0", ClampMax = "2000", Units = "cm"))
    float OverviewMargin = 400.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|OverviewCamera", meta = (ClampMin = "500", ClampMax = "10000", Units = "cm"))
    float OverviewMinDistance = 2200.f;
    UPROPERTY(EditDefaultsOnly, Category = "Combat|OverviewCamera", meta = (ClampMin = "0.5", ClampMax = "10"))
    float OverviewInterpSpeed = 2.f;

private:
    void CalcFollow(float DeltaTime, const AUnitBase& Unit, FMinimalViewInfo& OutResult);
    void CalcOverview(float DeltaTime, FMinimalViewInfo& OutResult);
    TWeakObjectPtr<AUnitBase> FollowedUnit;
    TArray<TWeakObjectPtr<AUnitBase>> OverviewUnits;
    UPROPERTY(Transient)
    FMinimalViewInfo ViewTemplate;
    UPROPERTY(Transient)
    FMinimalViewInfo LastView;
    FVector SmoothedFocus = FVector::ZeroVector;
    float SmoothedYaw = 0.f;
    float SmoothedDistance = 0.f;
    float OverviewBaseYaw = 0.f;
    bool bHasPose = false;
    bool bReturning = false;
    bool bFrozen = false;
    bool bOverview = false;
};
