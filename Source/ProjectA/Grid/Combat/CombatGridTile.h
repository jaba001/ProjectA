#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaperSpriteComponent.h"
#include "Components/BoxComponent.h"
#include "CombatGridTile.generated.h"

class AUnitBase;
class ACombatGridManager;

// Territory owner assigned to a combat grid tile.
// 전투 그리드 타일에 지정되는 영역 소유자입니다.
UENUM(BlueprintType)
enum class ETileTerritory : uint8
{
    None,
    Player,
    Enemy
};

// Actor representing one selectable tile on the combat grid.
// 전투 그리드에서 선택 가능한 단일 타일을 나타내는 액터입니다.
UCLASS()
class PROJECTA_API ACombatGridTile : public AActor
{
    GENERATED_BODY()

public:
    // Sets tile defaults and component references.
    // 타일 기본값과 컴포넌트 참조를 설정합니다.
    ACombatGridTile();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
    // Caches the original visual state after startup.
    // 시작 후 원래 시각 상태를 캐시합니다.
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
    // Applies hover visual feedback.
    // 마우스 오버 시각 피드백을 적용합니다.
    virtual void NotifyActorBeginCursorOver() override;

    // Clears hover visual feedback.
    // 마우스 오버 시각 피드백을 해제합니다.
    virtual void NotifyActorEndCursorOver() override;

public:
    // Assigns the unit currently occupying this tile.
    // 현재 이 타일을 점유한 유닛을 지정합니다.
    void SetOccupyingUnit(AUnitBase* NewUnit);

    // Returns the unit currently occupying this tile.
    // 현재 이 타일을 점유한 유닛을 반환합니다.
    UFUNCTION(BlueprintCallable, Category = "CombatGridTile")
    AUnitBase* GetOccupyingUnit() const    {return OccupyingUnit;}

    // Updates the tile sprite and color from current state.
    // 현재 상태에 따라 타일 스프라이트와 색상을 갱신합니다.
    void UpdateTileVisual();

public:
    // Marks whether this tile is protected by a front-line unit.
    // 이 타일이 전열 유닛에 의해 보호되는지 표시합니다.
    void SetProtectedByFront(bool bInProtectedByFront);

    // Returns whether this tile is protected by a front-line unit.
    // 이 타일이 전열 유닛에 의해 보호되는지 반환합니다.
    UFUNCTION(BlueprintCallable, Category = "CombatGridTile")
    bool GetProtectedByFront() const { return bProtectedByFront; }

private:
    FLinearColor OriginalColor = FLinearColor::White;
    bool bOriginalColorCached = false;

    UPROPERTY(EditAnywhere, Category = "CombatGridTile")
    FLinearColor ProtectedByFrontColor = FLinearColor(1.0f, 0.0f, 1.0f, 1.0f);

    // State opacity scales the authored sprite alpha without changing its source asset or gameplay state.
    // 상태별 불투명도는 원본 에셋이나 게임 상태를 바꾸지 않고 제작된 스프라이트 알파에 곱합니다.
    UPROPERTY(EditAnywhere, Category = "CombatGridTile|Presentation", meta = (ClampMin = "0", ClampMax = "1"))
    float IdleOpacity = 0.24f;
    UPROPERTY(EditAnywhere, Category = "CombatGridTile|Presentation", meta = (ClampMin = "0", ClampMax = "1"))
    float OccupiedOpacity = 0.42f;
    UPROPERTY(EditAnywhere, Category = "CombatGridTile|Presentation", meta = (ClampMin = "0", ClampMax = "1"))
    float HoverOpacityBoost = 0.12f;
    UPROPERTY(EditAnywhere, Category = "CombatGridTile|Presentation", meta = (ClampMin = "0", ClampMax = "1"))
    float MaximumHoverOpacity = 0.9f;
    UPROPERTY(EditAnywhere, Category = "CombatGridTile|Presentation", meta = (ClampMin = "0", ClampMax = "1"))
    float ProtectedTintStrength = 0.25f;

private:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CombatGridTile", meta = (AllowPrivateAccess = "true"))
    TObjectPtr<UBoxComponent> CollisionBox;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CombatGridTile", meta = (AllowPrivateAccess = "true"))
    TObjectPtr<UPaperSpriteComponent> TileSprite;

    UPROPERTY(EditAnywhere, Category = "TileSprite")
    TObjectPtr<UPaperSprite> EmptySprite;

    UPROPERTY(EditAnywhere, Category = "TileSprite")
    TObjectPtr<UPaperSprite> PlayerSprite;

    UPROPERTY(EditAnywhere, Category = "TileSprite")
    TObjectPtr<UPaperSprite> EnemySprite;

public:
    // Sets tile territory ownership.
    // 타일의 영역 소유자를 설정합니다.
    void SetTerritory(ETileTerritory NewTerritory);

    // Assign the authoritative grid identity before indexing a generated tile.
    // 생성된 타일을 색인하기 전에 서버 그리드 식별 정보를 지정합니다.
    void InitializeGridTile(ACombatGridManager* Manager, const FIntPoint& Coord, ETileTerritory NewTerritory);
    ACombatGridManager* GetGridManager() const { return GridManager; }

    // Returns tile territory ownership.
    // 타일의 영역 소유자를 반환합니다.
    UFUNCTION(BlueprintCallable, Category = "CombatGridTile")
    ETileTerritory GetTerritory() const { return Territory; }

public:
    // Grid coordinate of this tile.
    // 이 타일의 그리드 좌표입니다.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, ReplicatedUsing = OnRep_GridIndex, Category = "CombatGridTile")
    FIntPoint GridCoord = FIntPoint::ZeroValue;

private:
    UPROPERTY(ReplicatedUsing = OnRep_TileState)
    TObjectPtr<AUnitBase> OccupyingUnit;

    UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_TileState, Category = "CombatGridTile")
    ETileTerritory Territory = ETileTerritory::None;

    UPROPERTY(ReplicatedUsing = OnRep_TileState)
    bool bProtectedByFront = false;

    UPROPERTY(ReplicatedUsing = OnRep_GridIndex)
    TObjectPtr<ACombatGridManager> GridManager = nullptr;

    TWeakObjectPtr<ACombatGridManager> RegisteredGridManager;

    UFUNCTION()
    void OnRep_GridIndex();

    UFUNCTION()
    void OnRep_TileState();

private:
    UPROPERTY(Transient)
    bool bCursorHovered = false;
};
