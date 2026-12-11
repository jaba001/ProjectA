#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Game/Snapshot/PartySnapshotTypes.h"
#include "PartySnapshotLibrary.generated.h"

UCLASS()
class PROJECTA_API UPartySnapshotLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category = "Snapshot")
    static bool ValidateSnapshot(const FPartySnapshot& Snapshot, FText& OutError);

    // Synchronous slot operations are intended for small snapshots outside active combat.
    // 동기 슬롯 저장 작업은 진행 중인 전투 밖에서 작은 Snapshot을 처리할 때 사용합니다.
    UFUNCTION(BlueprintCallable, Category = "Snapshot")
    static bool SaveSnapshot(FName SlotId, const FPartySnapshot& Snapshot, FText& OutError);

    UFUNCTION(BlueprintCallable, Category = "Snapshot")
    static bool LoadSnapshot(FName SlotId, FPartySnapshot& OutSnapshot, FText& OutError);

    UFUNCTION(BlueprintPure, Category = "Snapshot")
    static FString GetSaveSlotName(FName SlotId);

    // Reads the developer opponent Snapshot switch; returns true when present and yields NAME_None for empty or oversized values.
    // 개발용 상대 Snapshot 스위치를 읽어 존재하면 true를 돌려주며, 값이 비었거나 너무 길면 NAME_None을 냅니다.
    static bool ParseOpponentSnapshotOverride(const TCHAR* CommandLine, FName& OutSlot);

    // Snapshots without MP (MaxMP 0) start with a full Intelligence x10 pool; others use the published values.
    // MP가 없는 스냅샷(최대 MP 0)은 지능 × 10을 가득 채워 시작하고, 나머지는 게시된 값을 사용합니다.
    static int32 ResolveMaxMP(const FPartySnapshotStats& Stats);
    static int32 ResolveCurrentMP(const FPartySnapshotStats& Stats);
};
