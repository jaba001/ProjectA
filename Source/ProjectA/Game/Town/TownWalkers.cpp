#include "Game/Town/TownWalkers.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "ProjectA.h"

FTransform FTownWalkRoute::Sample(float Angle) const
{
    const FVector Delta(Radius.X * FMath::Cos(Angle), Radius.Y * FMath::Sin(Angle), 0.);
    const FVector Tangent(-Radius.X * FMath::Sin(Angle), Radius.Y * FMath::Cos(Angle), 0.);
    const float Yaw = Tangent.Rotation().Yaw + MeshYaw + (bClockwise ? 0.f : 180.f);
    return FTransform(FRotator(0.f, Yaw, 0.f), Center + Delta, FVector(Scale));
}

ATownWalker::ATownWalker()
{
    PrimaryActorTick.bCanEverTick = true;
    Model = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Walker"));
    SetRootComponent(Model);
    Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Model->SetCanEverAffectNavigation(false);
    Model->SetGenerateOverlapEvents(false);
}

void ATownWalker::Show(ULevel& Town, FGameplayTag Theme, FVector Origin)
{
    UWorld* World = Town.GetWorld();
    if (!World || World->GetNetMode() == NM_DedicatedServer) return;
    for (AActor* Actor : Town.Actors) if (IsValid(Actor) && Actor->IsA<ATownWalker>()) return;
    const auto* Routes = LoadObject<UTownWalkRoutes>(nullptr, TEXT("/Game/User_JeHoon/Town/Walks/DA_TownWalks.DA_TownWalks"));
    if (!Routes)
    {
        UE_LOG(LogProjectA, Warning, TEXT("마을 산책 경로 에셋을 찾을 수 없습니다."));
        return;
    }
    FActorSpawnParameters Spawn;
    Spawn.OverrideLevel = &Town;
    Spawn.ObjectFlags |= RF_Transient;
    for (const auto& Route : Routes->Routes)
    {
        if (!Route.Towns.Contains(Theme)) continue;
        auto* Body = Route.Body.LoadSynchronous();
        auto* Animation = Route.Walk.LoadSynchronous();
        if (!Body || !Animation
            || FMath::Min(Route.Radius.X, Route.Radius.Y) <= 0.)
        {
            UE_LOG(LogProjectA, Warning, TEXT("마을 산책 경로 또는 동작 확인 필요 · %s"), *Theme.ToString());
            continue;
        }
        auto Path = Route;
        Path.Center += Origin;
        const float Phase = FMath::DegreesToRadians(Path.StartAngle);
        auto* Walker = World->SpawnActor<ATownWalker>(ATownWalker::StaticClass(), Path.Sample(Phase), Spawn);
        if (!Walker) continue;
        Walker->Route = Path;
        Walker->Angle = Phase;
        Walker->Model->SetSkeletalMeshAsset(Body);
        Walker->Model->PlayAnimation(Animation, true);
        Walker->Model->SetPlayRate(Path.AnimationRate);
    }
}

void ATownWalker::Tick(float Seconds)
{
    Super::Tick(Seconds);
    const FVector2D Tangent(Route.Radius.X * FMath::Sin(Angle), Route.Radius.Y * FMath::Cos(Angle));
    Angle = FMath::Fmod(Angle + float(Route.Speed * Seconds * (Route.bClockwise ? 1. : -1.) / FMath::Max(1., Tangent.Size())), 2.f * PI);
    SetActorTransform(Route.Sample(Angle));
}
