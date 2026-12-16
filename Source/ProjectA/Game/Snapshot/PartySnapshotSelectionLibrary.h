#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Game/Run/RunLevelDesignTypes.h"
#include "Game/Snapshot/PartySnapshotMatchRules.h"
#include "Game/Snapshot/PartySnapshotTypes.h"
#include "PartySnapshotSelectionLibrary.generated.h"

class UOpponentSnapshotCatalogDataAsset;

// Local candidate metadata is value data and does not establish remote publication authority.
// 로컬 후보 메타데이터는 값 데이터이며 원격 게시의 권위를 증명하지 않습니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FPartySnapshotCandidate
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FPartySnapshot Snapshot;

    // For rating-based matching: the 1-based ordinal of the PvP battle within the publisher's Run.
    // 평점 기반 매칭에서는 게시자의 Run 안에서 몇 번째 PvP인지(1부터)입니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    int32 ProgressStage = INDEX_NONE;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FGameplayTagContainer Tags;

    // Publisher's rating at publication; only rating-based matching reads it.
    // 게시 시점의 게시자 평점이며 평점 기반 매칭만 읽습니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    int32 Rating = 0;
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

    // Original party size of the Run and the equipment seed of the dummy generated when no candidate matches.
    // Run의 원래 파티 인원과, 맞는 후보가 없을 때 생성하는 더미의 장비 시드입니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Snapshot")
    int32 PartySize = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Snapshot")
    int32 Seed = 0;
};

// The opponent chosen for one PvP battle and how it was found.
// PvP 한 판의 상대와 그 상대를 구한 방법입니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FPartySnapshotMatch
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Snapshot")
    FPartySnapshot Snapshot;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Snapshot")
    int32 ProgressStage = INDEX_NONE;

    // The candidate's published rating, or the requester's rating for a generated dummy.
    // 후보의 게시 평점이며 생성 더미는 요청자의 평점입니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Snapshot")
    int32 Rating = 0;

    // True when no published candidate matched and a dummy was generated.
    // 맞는 게시 후보가 없어 더미를 생성했으면 참입니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Snapshot")
    bool bDummy = false;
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

    // Pick the opponent of one PvP battle: a same-stage candidate drawn by rating-band weight, otherwise a generated dummy.
    // The dummy depends only on the request and rules, so it does not consume the random stream. Failure preserves the output and the stream.
    // PvP 한 판의 상대를 고릅니다. 같은 회차 후보를 평점 밴드 가중치로 추첨하고, 없으면 더미를 생성합니다.
    // 더미는 요청과 규칙만으로 결정되어 난수를 쓰지 않습니다. 실패하면 출력과 난수 상태를 보존합니다.
    UFUNCTION(BlueprintCallable, Category = "Snapshot|Development")
    static bool MatchOpponent(const FPartySnapshotMatchRequest& Request, const TArray<FPartySnapshotCandidate>& Candidates, const UOpponentSnapshotCatalogDataAsset* Catalog,
        const FPartySnapshotMatchRules& Rules, const TArray<FRunLevelRule>& LevelRules, UPARAM(ref) FRandomStream& Random, FPartySnapshotMatch& OutMatch, FText& OutError);
};
