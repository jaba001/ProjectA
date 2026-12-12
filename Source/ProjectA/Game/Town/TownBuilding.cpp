#include "Game/Town/TownBuilding.h"

#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Game/Run/RunTownLayout.h"

ATownBuilding::ATownBuilding()
{
    PrimaryActorTick.bCanEverTick = false;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
    RootComponent = SceneRoot;
    ClickBox = CreateDefaultSubobject<UBoxComponent>(TEXT("ClickBox"));
    ClickBox->SetupAttachment(SceneRoot);
    ClickBox->SetBoxExtent(FVector(400.f, 400.f, 400.f));
    ClickBox->SetRelativeLocation(FVector(0.f, 0.f, 400.f));
    ClickBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    ClickBox->SetCollisionResponseToAllChannels(ECR_Ignore);
    ClickBox->SetGenerateOverlapEvents(false);
    ClickBox->SetCanEverAffectNavigation(false);
    ClickBox->ShapeColor = FColor(255, 196, 64);
    FocusCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FocusCamera"));
    FocusCamera->SetupAttachment(SceneRoot);
    FocusCamera->SetRelativeLocationAndRotation(FVector(900.f, 0.f, 500.f), FRotator(-20.f, 180.f, 0.f));
    FocusCamera->SetFieldOfView(55.f);
}

bool ATownBuilding::BelongsToTown(FGameplayTag VisitedTownTag) const
{
    return TownTag.IsValid() ? TownTag == VisitedTownTag : VisitedTownTag == RunTownLayout::GetBasicTownTag();
}

bool ATownBuilding::TraceClick(const FVector& Start, const FVector& End, float& OutDistance) const
{
    // Intersect against the oriented box directly; the box ignores every collision channel.
    // 모든 충돌 채널을 무시하는 상자와 방향을 고려해 직접 교차를 계산합니다.
    const FTransform Transform = ClickBox->GetComponentTransform();
    const FVector LocalStart = Transform.InverseTransformPosition(Start);
    const FVector LocalEnd = Transform.InverseTransformPosition(End);
    const FVector Extent = ClickBox->GetUnscaledBoxExtent();
    FVector HitLocation;
    FVector HitNormal;
    float HitTime = 0.f;
    if (!FMath::LineExtentBoxIntersection(FBox(-Extent, Extent), LocalStart, LocalEnd, FVector::ZeroVector, HitLocation, HitNormal, HitTime)) return false;
    OutDistance = HitTime * FVector::Distance(Start, End);
    return true;
}

FVector ATownBuilding::GetLabelLocation() const
{
    const FTransform Transform = ClickBox->GetComponentTransform();
    return Transform.TransformPosition(FVector(0.f, 0.f, ClickBox->GetUnscaledBoxExtent().Z));
}
