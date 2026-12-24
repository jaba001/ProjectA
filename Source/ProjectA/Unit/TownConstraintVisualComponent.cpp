#include "Unit/TownConstraintVisualComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunTownEffects.h"
#include "Materials/MaterialInterface.h"
#include "ProjectA.h"
#include "Unit/UnitBase.h"

namespace
{
    constexpr int32 ThreadPieces = 12;
    constexpr double ThreadThicknessCm = 1.6;
    constexpr double ThreadSagCm = 35.0;
}

UTownConstraintVisualComponent::UTownConstraintVisualComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
}

bool UTownConstraintVisualComponent::IsNeeded(const AUnitBase& Unit)
{
    return Unit.GetTownBond() != 0 || RunTownEffects::Combine(Unit.GetTownEffects()).bSpotlight;
}

void UTownConstraintVisualComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    AUnitBase* Unit = Cast<AUnitBase>(GetOwner());
    if (!Unit || bLoadFailed) return;
    UpdateThread(*Unit);
    UpdateStar(*Unit);
}

void UTownConstraintVisualComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
    if (Star) Star->Destroy();
    Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void UTownConstraintVisualComponent::UpdateThread(AUnitBase& Unit)
{
    if (Unit.GetTownBond() == 0) return;
    if (!Partner.IsValid())
    {
        for (TActorIterator<AUnitBase> It(GetWorld()); It; ++It)
        {
            if (*It != &Unit && It->GetTeam() == Unit.GetTeam() && It->GetTownBond() == Unit.GetTownBond()) Partner = *It;
        }
    }
    // One of the two draws the thread, and it snaps as soon as either falls.
    // 둘 중 한 명만 실을 그리며 어느 한쪽이 쓰러지면 바로 끊어집니다.
    const AUnitBase* Other = Partner.Get();
    const bool bShow = Other && Unit.IsUnitAlive()
        && Other->IsUnitAlive()
        && Unit.GetUniqueID() < Other->GetUniqueID();
    if (!bShow)
    {
        if (Thread) Thread->SetVisibility(false);
        return;
    }
    if (!Thread)
    {
        const FSoftObjectPath& Path = GetDefault<URunEquipmentCatalog>()->ThreadMaterial;
        UMaterialInterface* Material = Cast<UMaterialInterface>(Path.TryLoad());
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
        if (!Material || !Mesh)
        {
            UE_LOG(LogProjectA, Warning, TEXT("붉은 실의 메시나 재질을 불러오지 못했습니다. %s"), *Path.ToString());
            bLoadFailed = true;
            return;
        }
        Thread = NewObject<UInstancedStaticMeshComponent>(&Unit);
        Thread->SetStaticMesh(Mesh);
        Thread->SetMaterial(0, Material);
        Thread->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Thread->SetCastShadow(false);
        Thread->SetUsingAbsoluteLocation(true);
        Thread->SetUsingAbsoluteRotation(true);
        Thread->SetUsingAbsoluteScale(true);
        Thread->SetupAttachment(Unit.GetRootComponent());
        Thread->RegisterComponent();
        for (int32 Piece = 0; Piece < ThreadPieces; ++Piece) Thread->AddInstance(FTransform::Identity);
    }
    Thread->SetVisibility(true);
    const FVector Start = Unit.GetActorLocation();
    const FVector End = Other->GetActorLocation();
    Thread->SetWorldLocation(Start);
    const auto Point = [&](int32 Piece)
    {
        const double Alpha = static_cast<double>(Piece) / ThreadPieces;
        return (End - Start) * Alpha - FVector(0.0, 0.0, FMath::Sin(Alpha * UE_DOUBLE_PI) * ThreadSagCm);
    };
    TArray<FTransform> Pieces;
    for (int32 Piece = 0; Piece < ThreadPieces; ++Piece)
    {
        const FVector From = Point(Piece);
        const FVector Step = Point(Piece + 1) - From;
        Pieces.Emplace(FQuat::FindBetweenVectors(FVector::UpVector, Step), From + Step * 0.5, FVector(ThreadThicknessCm / 100.0, ThreadThicknessCm / 100.0, Step.Size() / 100.0));
    }
    Thread->BatchUpdateInstancesTransforms(0, Pieces, false, true, true);
}

void UTownConstraintVisualComponent::UpdateStar(AUnitBase& Unit)
{
    if (!Star)
    {
        if (!RunTownEffects::Combine(Unit.GetTownEffects()).bSpotlight) return;
        const FSoftClassPath& Path = GetDefault<URunEquipmentCatalog>()->StarVisual;
        UClass* Class = Path.TryLoadClass<AActor>();
        FActorSpawnParameters Params;
        Params.Owner = &Unit;
        Params.ObjectFlags |= RF_Transient;
        Star = Class ? GetWorld()->SpawnActor<AActor>(Class, Unit.GetActorTransform(), Params) : nullptr;
        if (!Star)
        {
            UE_LOG(LogProjectA, Warning, TEXT("축제 주인공의 조명을 불러오지 못했습니다. %s"), *Path.ToString());
            bLoadFailed = true;
            return;
        }
        Star->AttachToActor(&Unit, FAttachmentTransformRules::KeepWorldTransform);
        Star->SetActorRelativeLocation(FVector(0.0, 0.0, -Unit.GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
    }
    Star->SetActorHiddenInGame(!Unit.IsUnitAlive() || Unit.IsTownStealthed());
}
