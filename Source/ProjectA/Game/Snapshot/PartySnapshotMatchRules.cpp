#include "Game/Snapshot/PartySnapshotMatchRules.h"

namespace
{
    FPartySnapshotRatingBand MakeRatingBand(int32 MaxDistance, float Weight)
    {
        FPartySnapshotRatingBand Band;
        Band.MaxDistance = MaxDistance;
        Band.Weight = Weight;
        return Band;
    }
}

bool FPartySnapshotMatchRules::IsValid() const
{
    int32 PreviousDistance = -1;
    for (const FPartySnapshotRatingBand& Band : RatingBands)
    {
        const bool bValidWeight = FMath::IsFinite(Band.Weight) && Band.Weight >= 0.0f;
        if (Band.MaxDistance <= PreviousDistance || !bValidWeight) return false;
        PreviousDistance = Band.MaxDistance;
    }
    return DummyRatingPerLevel >= 0 && DummyMaxLevelShift >= 0;
}

float FPartySnapshotMatchRules::GetWeight(int32 RequesterRating, int32 CandidateRating) const
{
    if (RatingBands.IsEmpty()) return 1.0f;
    const int64 Distance = FMath::Abs(static_cast<int64>(RequesterRating) - static_cast<int64>(CandidateRating));
    for (const FPartySnapshotRatingBand& Band : RatingBands)
    {
        if (Distance <= Band.MaxDistance) return Band.Weight;
    }
    return 0.0f;
}

int32 FPartySnapshotMatchRules::GetDummyLevelShift(int32 Rating) const
{
    if (DummyRatingPerLevel <= 0) return 0;
    // Integer division drops the remainder, so each row needs a full step above or below the baseline.
    // 정수 나눗셈은 나머지를 버리므로 한 행마다 기준 평점에서 위아래로 한 단계 전체가 필요합니다.
    const int64 Shift = (static_cast<int64>(Rating) - DummyBaselineRating) / DummyRatingPerLevel;
    const int64 Limit = FMath::Max(0, DummyMaxLevelShift);
    return static_cast<int32>(FMath::Clamp<int64>(Shift, -Limit, Limit));
}

UProjectASnapshotMatchSettings::UProjectASnapshotMatchSettings()
{
    Rules.RatingBands = {MakeRatingBand(100, 1.0f), MakeRatingBand(200, 0.5f), MakeRatingBand(400, 0.25f)};
    Rules.DummyBaselineRating = 1000;
    Rules.DummyRatingPerLevel = 100;
    Rules.DummyMaxLevelShift = 3;
}
