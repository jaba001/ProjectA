#include "Grid/Combat/CombatGridManager.h"
#include "ProjectA.h"
#include "Grid/Combat/CombatGridTile.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

ACombatGridManager::ACombatGridManager()
{
    PrimaryActorTick.bCanEverTick = false;
    bReplicates = true;
    bAlwaysRelevant = true;
}

void ACombatGridManager::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACombatGridManager, GridDisplay);
}

void ACombatGridManager::BeginPlay()
{
    Super::BeginPlay();

    if (!HasAuthority())
    {
        return;
    }

    if (!TileClass)
    {
        UE_LOG(LogProjectA, Error, TEXT("CombatGridManager: TileClass not set."));
        return;
    }

    GenerateGrid();
}

void ACombatGridManager::GenerateGrid()
{
    if (!HasAuthority() || !TileClass) return;

    UWorld* World = GetWorld();
    if (!World) return;

    DestroyGrid();

    for (int32 Row = 0; Row < RowCount; ++Row)
    {
        for (int32 Col = 0; Col < ColCount; ++Col)
        {
            // Base column position (Spacing * Col)
            // 기본 열 위치(Spacing * Col)
            float AdjustedY = Col * Spacing;

            // Add extra gap spacing when the column index reaches GapStartIndex or beyond
            // 열 인덱스가 GapStartIndex 이상이면 추가 간격을 더한다
            if (Col >= GapStartIndex)
            {
                AdjustedY += GapSpacing;
            }

            // Columns extend along the Y axis
            // 열은 Y축 방향으로 늘어난다
            float X = -Row * Spacing;
            float Y = AdjustedY;

            FVector SpawnLocation = GetActorLocation() + FVector(X, Y, 0.f);

            ACombatGridTile* Tile = World->SpawnActor<ACombatGridTile>(TileClass, SpawnLocation, FRotator::ZeroRotator);

            if (Tile)
            {
                Tile->InitializeGridTile(this, FIntPoint(Row, Col), Col < ColCount / 2 ? ETileTerritory::Player : ETileTerritory::Enemy);
            }
        }
    }
}

ACombatGridTile* ACombatGridManager::GetTileAtCoord(const FIntPoint& Coord) const
{
    if (ACombatGridTile* const* FoundTilePtr = TileMap.Find(Coord))
    {
        return *FoundTilePtr;
    }

    return nullptr;
}

void ACombatGridManager::ClearOccupancy()
{
    if (!HasAuthority())
    {
        return;
    }

    for (const TPair<FIntPoint, ACombatGridTile*>& Entry : TileMap)
    {
        if (IsValid(Entry.Value))
        {
            Entry.Value->SetOccupyingUnit(nullptr);
            Entry.Value->SetProtectedByFront(false);
        }
    }
}

void ACombatGridManager::SetGridActive(bool bActive, bool bShowEnemy)
{
    if (!HasAuthority())
    {
        return;
    }

    GridDisplay = !bActive ? ECombatGridDisplay::Hidden : bShowEnemy ? ECombatGridDisplay::Both : ECombatGridDisplay::PlayerOnly;
    OnRep_GridDisplay();
    ForceNetUpdate();
}

void ACombatGridManager::OnRep_GridDisplay()
{
    for (const TPair<FIntPoint, ACombatGridTile*>& Entry : TileMap) ApplyTileVisibility(Entry.Value);
}

void ACombatGridManager::ApplyTileVisibility(ACombatGridTile* Tile) const
{
    if (!IsValid(Tile) || Tile->GetGridManager() != this) return;
    const bool bVisible = GridDisplay == ECombatGridDisplay::Both
        || (GridDisplay == ECombatGridDisplay::PlayerOnly && Tile->GetTerritory() == ETileTerritory::Player);
    Tile->SetActorHiddenInGame(!bVisible);
    Tile->SetActorEnableCollision(bVisible);
}

void ACombatGridManager::DestroyGrid()
{
    if (!HasAuthority())
    {
        return;
    }

    // Tile EndPlay unregisters itself, so detach the index before destruction.
    // 타일 EndPlay가 자신을 해제하므로 파괴 전에 색인을 분리합니다.
    TArray<ACombatGridTile*> Tiles;
    TileMap.GenerateValueArray(Tiles);
    TileMap.Reset();
    for (ACombatGridTile* Tile : Tiles)
    {
        if (IsValid(Tile))
        {
            Tile->Destroy();
        }
    }
}

void ACombatGridManager::RegisterReplicatedTile(ACombatGridTile* Tile)
{
    if (!IsValid(Tile) || Tile->GetWorld() != GetWorld() || Tile->GetGridManager() != this)
    {
        return;
    }

    UnregisterReplicatedTile(Tile);
    TileMap.Add(Tile->GridCoord, Tile);
    ApplyTileVisibility(Tile);
}

void ACombatGridManager::UnregisterReplicatedTile(ACombatGridTile* Tile)
{
    for (auto It = TileMap.CreateIterator(); It; ++It)
    {
        if (It.Value() == Tile)
        {
            It.RemoveCurrent();
        }
    }
}

void ACombatGridManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    DestroyGrid();
    TileMap.Reset();
    Super::EndPlay(EndPlayReason);
}
