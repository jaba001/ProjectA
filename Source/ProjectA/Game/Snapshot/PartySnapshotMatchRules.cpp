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
    return true;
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

UProjectASnapshotMatchSettings::UProjectASnapshotMatchSettings()
{
    Rules.RatingBands = {MakeRatingBand(100, 1.0f), MakeRatingBand(200, 0.5f), MakeRatingBand(400, 0.25f)};
}
