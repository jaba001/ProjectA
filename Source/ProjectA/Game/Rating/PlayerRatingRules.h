#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "PlayerRatingRules.generated.h"

// One rank tier; it starts at MinRating and runs up to the next tier.
// 계급 한 단계이며 MinRating에서 시작해 다음 단계 전까지입니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FPlayerRankTier
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rating")
    FText Name;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rating", meta = (ClampMin = "0"))
    int32 MinRating = 0;
};

// A rating's rank: its tier and its division inside the tier (DivisionCount is the lowest, 1 the highest, 0 when the tier has none).
// 평점의 계급이며 단계와 단계 안 등급입니다(DivisionCount가 가장 낮고 1이 가장 높으며 등급이 없는 단계는 0).
struct FPlayerRank
{
    int32 TierIndex = INDEX_NONE;
    int32 Division = 0;

    // Integer limits of this division. The highest tier has no next threshold.
    // 현재 등급의 정수 점수 경계입니다. 최고 계급에는 다음 기준점이 없습니다.
    int32 MinRating = 0;
    int32 NextRating = INDEX_NONE;
};

// One finished PvP of a Run as the rating formula sees it.
// 평점 계산식이 보는 Run의 끝난 PvP 한 판입니다.
struct FPlayerRatedMatch
{
    int32 OpponentRating = 0;
    bool bWon = false;
};

// Rating values are available only after the profile has settled this Run.
// 이 Run의 프로필 정산이 끝난 뒤에만 평점 값을 제공합니다.
USTRUCT()
struct PROJECTA_API FRunRatingView
{
    GENERATED_BODY()

    // False when the Run is not rated (no local profile, co-op, or a Run that predates matching).
    // 평점을 매기지 않는 Run(로컬 프로필 없음·협동·매칭 이전 Run)이면 false입니다.
    UPROPERTY()
    bool bRated = false;

    UPROPERTY()
    bool bSettled = false;

    UPROPERTY()
    int32 PvpLosses = 0;

    UPROPERTY()
    int32 Before = 0;

    UPROPERTY()
    int32 Delta = 0;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FPlayerRatingRules
{
    GENERATED_BODY()

    // Save sanity bound, not a balance value.
    // 저장 검증용 상한이며 밸런스 수치가 아닙니다.
    static constexpr int32 MaxRating = 1000000;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rating", meta = (ClampMin = "0"))
    int32 InitialRating = 0;

    // Largest change of one match; an even match moves half of it.
    // 한 판의 최대 변동폭이며 같은 평점끼리는 절반만 움직입니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rating", meta = (ClampMin = "0"))
    float MatchFactor = 0.0f;

    // Rating gap at which the stronger side is expected to win ten times as often.
    // 강한 쪽의 기대 승률이 10배가 되는 평점 차이입니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rating", meta = (ClampMin = "1"))
    float RatingScale = 0.0f;

    // Divisions of every tier except the last, which is ranked by standing instead.
    // 마지막 단계를 뺀 모든 단계의 등급 수이며 마지막 단계는 등급 대신 등수로 나눕니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rating", meta = (ClampMin = "1"))
    int32 DivisionCount = 0;

    // Ascending by MinRating; the first tier's MinRating is the rating floor.
    // MinRating 오름차순이며 첫 단계의 MinRating이 평점 하한입니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rating")
    TArray<FPlayerRankTier> Tiers;

    bool IsValid() const;
    int32 ClampRating(int64 Rating) const;

    // Change of one match for a player at Rating: MatchFactor * (result - expected win rate).
    // Rating인 플레이어의 한 판 변동이며 MatchFactor * (결과 - 기대 승률)입니다.
    double GetMatchDelta(int32 Rating, int32 OpponentRating, bool bWon) const;

    // One change for a whole Run: every match is rated against the rating the Run started with, then the sum is rounded once.
    // Run 전체의 변동 하나이며 모든 판을 Run 시작 평점 기준으로 계산해 합한 뒤 한 번 반올림합니다.
    int32 GetRunDelta(int32 Rating, const TArray<FPlayerRatedMatch>& Matches) const;

    FPlayerRank GetRank(int32 Rating) const;
    FText GetRankText(int32 Rating) const;
};

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "ProjectA Player Rating"))
class PROJECTA_API UProjectAPlayerRatingSettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    UProjectAPlayerRatingSettings();

    virtual FName GetCategoryName() const override { return TEXT("Game"); }

    // Provisional numbers; the tier names and the five divisions are decided, the rating ranges are not.
    // 임시 수치이며 단계 이름과 5등급은 정해졌고 평점 구간은 정해지지 않았습니다.
    UPROPERTY(Config, EditAnywhere, Category = "Player Rating")
    FPlayerRatingRules Rules;
};
