#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "GameFramework/Actor.h"
#include "TownWalkers.generated.h"

class UAnimSequence;
class USkeletalMesh;
class USkeletalMeshComponent;

USTRUCT(BlueprintType)
struct PROJECTA_API FTownWalkRoute
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Route")
    TArray<FGameplayTag> Towns;

    UPROPERTY(EditAnywhere, Category = "Route")
    TSoftObjectPtr<USkeletalMesh> Body;

    UPROPERTY(EditAnywhere, Category = "Route")
    TSoftObjectPtr<UAnimSequence> Walk;

    UPROPERTY(EditAnywhere, Category = "Route")
    FVector Center = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, Category = "Route")
    FVector2D Radius = FVector2D::ZeroVector;

    UPROPERTY(EditAnywhere, Category = "Route", meta = (ClampMin = "1"))
    float Speed = 100.f;

    UPROPERTY(EditAnywhere, Category = "Route")
    float AnimationRate = 1.f;

    UPROPERTY(EditAnywhere, Category = "Route")
    float MeshYaw = -90.f;

    UPROPERTY(EditAnywhere, Category = "Route")
    float Scale = 1.f;

    UPROPERTY(EditAnywhere, Category = "Route")
    float StartAngle = 0.f;

    UPROPERTY(EditAnywhere, Category = "Route")
    bool bClockwise = true;

    FTransform Sample(float Angle) const;
};

UCLASS(BlueprintType)
class PROJECTA_API UTownWalkRoutes : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category = "Town")
    TArray<FTownWalkRoute> Routes;
};

UCLASS(Transient, NotPlaceable)
class PROJECTA_API ATownWalker : public AActor
{
    GENERATED_BODY()

public:
    ATownWalker();
    static void Show(ULevel& Town, FGameplayTag Theme, FVector Origin);
    virtual void Tick(float Seconds) override;

private:
    UPROPERTY()
    TObjectPtr<USkeletalMeshComponent> Model;

    FTownWalkRoute Route;
    float Angle = 0.f;
};
