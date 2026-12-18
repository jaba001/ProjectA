#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "TowerShieldAnimInstance.generated.h"

// The post-process graph receives the full locomotion or montage pose before both arms brace the same shield.
// 후처리 그래프에서 이동 또는 몽타주 포즈를 받은 뒤 양팔로 같은 방패를 받칩니다.
UCLASS(Blueprintable)
class PROJECTA_API UTowerShieldAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

public:
    UPROPERTY(EditDefaultsOnly, Category = "Shield")
    FVector GuardFromShoulders = FVector(6.0, 35.0, -41.0);

    UPROPERTY(EditDefaultsOnly, Category = "Shield")
    FVector SupportFromGrip = FVector(-21.0, 0.0, 5.0);

    UPROPERTY(EditDefaultsOnly, Category = "Shield", meta = (ClampMin = "0"))
    float ThrustDistance = 25.f;

protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
