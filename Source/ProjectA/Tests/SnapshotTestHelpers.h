#pragma once

#include "Game/Snapshot/PartySnapshotMatchRules.h"
#include "Game/Snapshot/PartySnapshotTypes.h"

namespace SnapshotTests
{
    inline FPartySnapshotMatchRules MakeMatchRules()
    {
        FPartySnapshotMatchRules Rules;
        const int32 Distances[] = {100, 200, 400};
        const float Weights[] = {1.0f, 0.5f, 0.25f};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Distances); ++Index)
        {
            FPartySnapshotRatingBand& Band = Rules.RatingBands.AddDefaulted_GetRef();
            Band.MaxDistance = Distances[Index];
            Band.Weight = Weights[Index];
        }
        return Rules;
    }

    inline bool SameSnapshot(const FPartySnapshot& Left, const FPartySnapshot& Right)
    {
        return FPartySnapshot::StaticStruct()->CompareScriptStruct(&Left, &Right, 0);
    }
}
