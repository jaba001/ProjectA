#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "PartySnapshotMatchRules.generated.h"

// One rating-distance band: a candidate at most MaxDistance away from the requester is drawn with Weight.
// 평점 차이 밴드 하나이며 요청자와의 평점 차이가 MaxDistance 이하인 후보를 Weight로 추첨합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FPartySnapshotRatingBand
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot", meta = (ClampMin = "0"))
    int32 MaxDistance = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot", meta = (ClampMin = "0"))
    float Weight = 1.0f;
};

// Matching numbers kept as data. The defaults ignore rating; the values in use live in the project settings and each Run freezes its own copy.
// 매칭 수치를 데이터로 둡니다. 기본값은 평점을 무시하며 실제 사용 값은 프로젝트 설정에 두고 Run마다 사본을 고정합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FPartySnapshotMatchRules
{
    GENERATED_BODY()

    // Ascending by MaxDistance; a candidate past the last band is never matched. Empty ignores rating.
    // MaxDistance 오름차순이며 마지막 밴드를 넘는 후보는 매칭하지 않습니다. 비어 있으면 평점을 무시합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    TArray<FPartySnapshotRatingBand> RatingBands;

    // Rating at which a generated dummy has exactly the authored strength of its stage.
    // 생성 더미가 해당 회차의 제작 강도와 정확히 같아지는 평점입니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    int32 DummyBaselineRating = 0;

    // Rating points that move a generated dummy by one level-rule row; 0 keeps the authored strength.
    // 생성 더미를 레벨 규칙 한 행만큼 옮기는 평점이며 0이면 제작 강도를 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot", meta = (ClampMin = "0"))
    int32 DummyRatingPerLevel = 0;

    // Largest level shift in either direction.
    // 양쪽 방향의 최대 레벨 보정입니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot", meta = (ClampMin = "0"))
    int32 DummyMaxLevelShift = 0;

    bool IsValid() const;

    // Draw weight of a candidate; 0 means it is not matched.
    // 후보의 추첨 가중치이며 0이면 매칭하지 않습니다.
    float GetWeight(int32 RequesterRating, int32 CandidateRating) const;

    // Level-rule rows a generated dummy moves for the requester's rating.
    // 요청자 평점에 따라 생성 더미가 이동하는 레벨 규칙 행 수입니다.
    int32 GetDummyLevelShift(int32 Rating) const;
};

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "ProjectA Snapshot Matching"))
class PROJECTA_API UProjectASnapshotMatchSettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    UProjectASnapshotMatchSettings();

    virtual FName GetCategoryName() const override { return TEXT("Game"); }

    // Provisional numbers until the rating formula is decided.
    // 평점 계산식을 정할 때까지 쓰는 임시 수치입니다.
    UPROPERTY(Config, EditAnywhere, Category = "Snapshot Matching")
    FPartySnapshotMatchRules Rules;
};
