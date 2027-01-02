#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "PipelineStateCache.h"

class FAutomationTestBase;

namespace StandaloneEntry
{
    struct FEntryTrace
    {
        struct FFrame
        {
            double Interval;
            double Elapsed;
            bool bEntry;
            int32 SyncCount;
            uint32 Before;
            uint32 After;
            FPSORuntimeCreationStats Stats;
        };

        TArray<FFrame> Frames;
        FPSORuntimeCreationStats Initial;
        double BoardMs = 0.0;
        int32 BoardLoads = 0;

        void Begin();
        void Record(double Interval, double Elapsed, bool bEntry, int32 SyncCount, uint32 Before, uint32 After);
        void Save(FAutomationTestBase& Test, const FGuid& Id, FIntPoint Size, const FString& Roster, FName Skill, const TArray<FString>& SyncLoads) const;
    };
}

#endif
