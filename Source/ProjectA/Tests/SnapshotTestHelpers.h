#pragma once

#include "Game/Run/RunLevelDesignTypes.h"
#include "Game/Snapshot/PartySnapshotMatchRules.h"
#include "Game/Snapshot/PartySnapshotTypes.h"
#include "Game/Snapshot/SnapshotDummy.h"

namespace SnapshotTests
{
    // Ten rows shaped like MONSTER_ENCOUNTERS: HP rises by 5 and bonus speed by 1 per row.
    // MONSTER_ENCOUNTERS와 같은 모양의 10행이며 행마다 HP가 5, 추가 속도가 1 오릅니다.
    inline TArray<FRunLevelRule> MakeLevelRules()
    {
        TArray<FRunLevelRule> Rules;
        for (int32 Index = 0; Index < 10; ++Index)
        {
            FRunLevelRule& Rule = Rules.AddDefaulted_GetRef();
            Rule.SnapshotHP = 100.0f + 5.0f * Index;
            Rule.SnapshotSpeed = static_cast<float>(Index);
        }
        return Rules;
    }

    // Explicit test numbers, independent of the provisional project settings: rating distances up to 100, 200 and 400 draw at
    // weights 1, 0.5 and 0.25, and a dummy moves one level row per 100 points around 1000, three rows at most.
    // 임시 프로젝트 설정과 무관한 명시적 시험 수치입니다. 평점 차이 100·200·400 이하를 가중치 1·0.5·0.25로 추첨하고,
    // 더미는 1000을 기준으로 100점마다 레벨 한 행씩 최대 세 행 이동합니다.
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
        Rules.DummyBaselineRating = 1000;
        Rules.DummyRatingPerLevel = 100;
        Rules.DummyMaxLevelShift = 3;
        return Rules;
    }

    inline FSnapshotDummyRequest MakeDummyRequest(int32 ProgressStage, int32 PartySize, int32 Seed, int32 LevelShift = 0)
    {
        FSnapshotDummyRequest Request;
        Request.ProgressStage = ProgressStage;
        Request.LevelShift = LevelShift;
        Request.PartySize = PartySize;
        Request.Seed = Seed;
        return Request;
    }

    inline bool SameSnapshot(const FPartySnapshot& Left, const FPartySnapshot& Right)
    {
        return FPartySnapshot::StaticStruct()->CompareScriptStruct(&Left, &Right, 0);
    }
}
