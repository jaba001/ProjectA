#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Game/Snapshot/PartySnapshotMatchRules.h"
#include "Game/Snapshot/PartySnapshotTypes.h"
#include "PartySnapshotSelectionLibrary.generated.h"

class UOpponentSnapshotCatalogDataAsset;

UENUM(BlueprintType)
enum class ESnapshotDraw : uint8
{
    Selected,
    NoCandidate,
    Rejected
};

// Local slots provide stored value data only; caller metadata is not online publication authority.
// 로컬 슬롯은 저장된 값 데이터만 제공하며 호출자 메타데이터는 온라인 게시 권위가 아닙니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FPartySnapshotSlotCandidate
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FName SlotId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    int32 ProgressStage = INDEX_NONE;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FGameplayTagContainer Tags;
};

// What one PvP battle of a Run asks for when it needs an opponent.
// Run의 PvP 한 판이 상대를 구할 때 요청하는 값입니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FPartySnapshotMatchRequest
{
    GENERATED_BODY()

    // 1-based ordinal of this PvP battle within the Run; only candidates published at the same stage are drawn.
    // Run 안에서 몇 번째 PvP인지(1부터)이며 같은 회차에 게시된 후보만 추첨합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Snapshot")
    int32 ProgressStage = INDEX_NONE;

    // Requester's rating; closer candidates draw with the weight of a nearer band.
    // 요청자의 평점이며 가까운 후보일수록 가까운 밴드의 가중치로 추첨합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Snapshot")
    int32 Rating = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Snapshot")
    FGameplayTagQuery Query;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Snapshot")
    int32 FormationSlotCount = 4;

    // Snapshots already met in this Run or published by the requester; never drawn.
    // 이 Run에서 이미 만났거나 요청자가 게시한 Snapshot이며 추첨하지 않습니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Snapshot")
    TArray<FName> ExcludedSnapshotIds;
};

UCLASS()
class PROJECTA_API UPartySnapshotSelectionLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    // Select a validated value copy uniformly; failure preserves the previous output and random stream.
    // 검증된 값 사본을 균등 추첨하며 실패하면 이전 출력과 난수 상태를 보존합니다.
    UFUNCTION(BlueprintCallable, Category = "Snapshot|Development")
    static bool SelectOpponent(const TArray<FPartySnapshotCandidate>& Candidates, const UOpponentSnapshotCatalogDataAsset* Catalog, int32 ProgressStage, const FGameplayTagQuery& Query, int32 FormationSlotCount, UPARAM(ref) FRandomStream& Random, FPartySnapshot& OutSnapshot, FText& OutError);

    // Read matching local slots and reuse the shared selector without saving or changing a Run's fixed opponent.
    // 일치하는 로컬 슬롯을 읽어 공통 선별기를 사용하며 저장하거나 Run의 고정 상대를 변경하지 않습니다.
    UFUNCTION(BlueprintCallable, Category = "Snapshot|Development")
    static bool LoadAndSelectOpponent(const TArray<FPartySnapshotSlotCandidate>& Slots, const UOpponentSnapshotCatalogDataAsset* Catalog, int32 ProgressStage, const FGameplayTagQuery& Query, int32 FormationSlotCount, UPARAM(ref) FRandomStream& Random, FPartySnapshot& OutSnapshot, FText& OutError);

    // Only an empty draw allows the Run to mirror its party. Rejected requests keep the previous match and stream.
    // 후보가 없을 때만 Run이 파티를 복제합니다. 거절된 요청은 이전 매칭과 난수 상태를 보존합니다.
    UFUNCTION(BlueprintCallable, Category = "Snapshot|Development")
    static ESnapshotDraw MatchOpponent(const FPartySnapshotMatchRequest& Request, const TArray<FPartySnapshotCandidate>& Candidates, const UOpponentSnapshotCatalogDataAsset* Catalog,
        const FPartySnapshotMatchRules& Rules, UPARAM(ref) FRandomStream& Random, FPartySnapshotMatch& OutMatch, FText& OutError);
};
