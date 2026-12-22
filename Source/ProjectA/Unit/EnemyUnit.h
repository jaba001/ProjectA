#pragma once

#include "CoreMinimal.h"
#include "Unit/UnitBase.h"
#include "EnemyUnit.generated.h"

// Enemy identity and presentation remain; the round coordinator owns AI planning and execution.
// 적 식별과 표현은 유지하며 라운드 조정자가 AI 계획과 실행을 소유합니다.
UCLASS()
class PROJECTA_API AEnemyUnit : public AUnitBase
{
    GENERATED_BODY()

public:
    AEnemyUnit();
    virtual void OnConstruction(const FTransform& Transform) override;

protected:
    virtual void MulticastSetRoundCastMontage_Implementation(UAnimMontage* Montage, bool bImmediateStop, float WindupSeconds, float TimeScale) override;
    virtual void MulticastBeginRoundSpellRecovery_Implementation(float ElapsedSeconds) override;
};
