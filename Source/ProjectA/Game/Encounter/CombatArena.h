#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CombatArena.generated.h"

class ACombatGridManager;

UCLASS(Blueprintable)
class PROJECTA_API ACombatArena : public AActor
{
    GENERATED_BODY()

public:
    ACombatArena();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Arena")
    TObjectPtr<ACombatGridManager> Grid;

    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Arena")
    TObjectPtr<AActor> CameraAnchor;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arena")
    TArray<FIntPoint> PlayerCoords;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arena")
    TArray<FIntPoint> EnemyCoords;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arena")
    FTransform CameraTransform;

    // Local ground point and usable half extents for encounter units, in centimetres.
    // 인카운터 유닛이 사용할 로컬 지면 중심과 가로·세로 반폭입니다. 단위는 cm입니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arena|PvE", meta = (MakeEditWidget = "true"))
    FVector PveSpawnCenter = FVector(-300.f, 685.f, 5.f);

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arena|PvE")
    FVector2D PveSpawnExtent = FVector2D(455.f, 265.f);

    void SetWorldPveEnemies(bool bEnabled);
    bool UsesWorldPveEnemies() const { return bWorldPveEnemies; }
    bool BuildPveSpawnPositions(int32 Count, double Radius, TArray<FVector>& Positions) const;

    // Reduce scene saturation only when the placed camera has no authored saturation override.
    // 배치된 카메라에 채도 재정의가 없을 때만 장면의 채도를 완화합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arena|Presentation", meta = (ClampMin = "0", ClampMax = "1"))
    float DefaultSceneSaturation = 0.88f;

    // Arena owns placement and visibility; encounters own units and results.
    // 아레나는 배치와 표시를 담당하고 인카운터는 유닛과 결과를 소유합니다.
    virtual bool PrepareArena(FText& OutError);
    virtual void ActivateArena(APlayerController* Controller);
    virtual void CleanupArena();

    // Load editor-baked decoration; missing templates never fall back to runtime mesh generation.
    // 에디터에서 구운 장식을 로드하며 템플릿 누락 시 런타임 메시 생성으로 대체하지 않습니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arena|Presentation")
    TMap<FName, TSoftClassPtr<AActor>> EnvironmentTemplates;

    // Background encounter preparation streams this template before the synchronous placement.
    // 백그라운드 전투 준비가 동기 배치 전에 이 템플릿을 비동기로 읽습니다.
    FSoftObjectPath GetEnvironmentTemplatePath(FName ArenaId) const
    {
        const TSoftClassPtr<AActor>* Template = EnvironmentTemplates.Find(ArenaId);
        return Template ? Template->ToSoftObjectPath() : FSoftObjectPath();
    }

    // Hide authored occluders visually while retaining their collision and navigation.
    // 충돌과 내비게이션을 유지하며 작성된 가림 대상을 시각적으로 숨깁니다.
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Arena|Presentation")
    TArray<TObjectPtr<AActor>> EnvironmentOccluders;

    // The authority freezes the environment and each peer places the same authored Blueprint.
    // 권위 측이 환경을 고정하고 각 피어는 동일한 작성 Blueprint를 배치합니다.
    bool ApplyEnvironment(FName ArenaId, FText& OutError);
    void ResetEnvironment();

    UPROPERTY(ReplicatedUsing = OnRep_EnvironmentId, BlueprintReadOnly, Category = "Arena|Presentation")
    FName EnvironmentId;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    bool bWorldPveEnemies = false;

    UPROPERTY(Transient)
    TObjectPtr<AActor> RuntimeCamera;

    UPROPERTY(Transient)
    TObjectPtr<AActor> EnvironmentVisual;

    // Keep original visibility so retries, switching and teardown restore only our own changes.
    // 재시도·교체·종료 시 이 기능의 변경만 복원하도록 원래 표시 상태를 보관합니다.
    TMap<TWeakObjectPtr<AActor>, bool> OriginalEnvironmentVisibility;
    FName AppliedEnvironmentId;

    UFUNCTION()
    void OnRep_EnvironmentId();
    bool ApplyEnvironmentVisuals(FName ArenaId, FText& OutError);
    void ResetEnvironmentVisuals();
};
