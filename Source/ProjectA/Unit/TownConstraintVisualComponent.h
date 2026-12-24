#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TownConstraintVisualComponent.generated.h"

class AUnitBase;
class UInstancedStaticMeshComponent;

// Shows the town constraints of one unit on each client: the red thread to its partner and the festival star's light.
// 유닛 한 명이 가진 마을 제약을 각 클라이언트에서 보여 주며, 짝과 잇는 붉은 실과 축제 주인공의 조명을 담당합니다.
UCLASS()
class PROJECTA_API UTownConstraintVisualComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UTownConstraintVisualComponent();

    static bool IsNeeded(const AUnitBase& Unit);

protected:
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

private:
    void UpdateThread(AUnitBase& Unit);
    void UpdateStar(AUnitBase& Unit);

    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> Thread;

    UPROPERTY(Transient)
    TObjectPtr<AActor> Star;

    TWeakObjectPtr<AUnitBase> Partner;
    bool bLoadFailed = false;
};
