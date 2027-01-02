#if WITH_DEV_AUTOMATION_TESTS

#include "Tests/PveEntryTrace.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HardwareInfo.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace StandaloneEntry
{
    static FString Cell(FString Value)
    {
        Value.ReplaceInline(TEXT("\""), TEXT("\"\""));
        return TEXT("\"") + Value + TEXT("\"");
    }

    static FString Label(const TCHAR* Key)
    {
        FString Value;
        if (!FParse::Value(FCommandLine::Get(), Key, Value) || Value.IsEmpty()) return TEXT("unspecified");
        Value.RemoveFromStart(TEXT("="));
        return Value;
    }

    static FString QualitySettings()
    {
        TArray<FString> Settings;
        for (const TCHAR* Name : {TEXT("r.ScreenPercentage"), TEXT("r.VSync"), TEXT("t.MaxFPS"), TEXT("r.PSOPrecaching"), TEXT("r.ShaderPipelineCache.Enabled"),
            TEXT("sg.ViewDistanceQuality"), TEXT("sg.AntiAliasingQuality"), TEXT("sg.ShadowQuality"), TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ReflectionQuality"),
            TEXT("sg.PostProcessQuality"), TEXT("sg.TextureQuality"), TEXT("sg.EffectsQuality"), TEXT("sg.FoliageQuality"), TEXT("sg.ShadingQuality"), TEXT("projecta.Encounter.PveSpawnBudgetMs")})
        {
            if (const auto* Variable = IConsoleManager::Get().FindConsoleVariable(Name)) Settings.Add(FString(Name) + TEXT("=") + Variable->GetString());
        }
        return FString::Join(Settings, TEXT("|"));
    }

    void FEntryTrace::Begin()
    {
        Frames.Reserve(2048);
        Initial = PipelineStateCache::GetPSORuntimeCreationStats();
    }

    void FEntryTrace::Record(double Interval, double Elapsed, bool bEntry, int32 SyncCount, uint32 Before, uint32 After)
    {
        Frames.Add({Interval, Elapsed, bEntry, SyncCount, Before, After, PipelineStateCache::GetPSORuntimeCreationStats()});
    }

    void FEntryTrace::Save(FAutomationTestBase& Test, const FGuid& Id, FIntPoint Size, const FString& Roster, FName Skill, const TArray<FString>& SyncLoads) const
    {
        if (Frames.IsEmpty()) return;
        const FString Directory = FPaths::ProjectSavedDir() / TEXT("Profiling/PveEntry");
        const FString Run = Id.ToString(EGuidFormats::Digits);
        const FString Filename = Directory / (TEXT("PveEntry_") + Run + TEXT(".csv"));
        const FString Mode = FPlatformProperties::RequiresCookedData() ? TEXT("Package") : TEXT("Standalone");
        const FString Screen = FString::Printf(TEXT("%dx%d"), Size.X, Size.Y);
        const TArray<FString> Fields =
        {
            Run, Mode, Cell(Label(TEXT("ProjectAPveLabel="))), Cell(Label(TEXT("ProjectAPveCache="))), Cell(FEngineVersion::Current().ToString()),
            Cell(FPlatformMisc::GetCPUBrand()), Cell(GRHIAdapterName), Cell(GRHIAdapterUserDriverVersion), Cell(FHardwareInfo::GetHardwareInfo(NAME_RHI)),
            Screen, Cell(QualitySettings()), Cell(Roster), Cell(Skill.ToString()), FString::Printf(TEXT("%.4f"), BoardMs), FString::FromInt(BoardLoads)
        };
        const FString Prefix = FString::Join(Fields, TEXT(",")) + TEXT(",");
        FString Data = TEXT("Run,Mode,Label,Cache,Engine,CPU,GPU,Driver,RHI,Screen,Settings,Roster,FirstSkill,BoardMs,BoardSyncLoads,Frame,Phase,EndMs,FrameMs,PendingBefore,PendingAfter,");
        Data += TEXT("Created,GraphicsSlow,ComputeSlow,PrecachedSlow,CounterReset,SyncLoads,Packages\r\n");
        int32 SyncIndex = 0;
        auto Previous = Initial;
        uint32 Slow = 0;
        // Observe renderer counters without resetting them or waiting for any asynchronous work.
        // 렌더러 집계값을 초기화하거나 비동기 작업을 기다리지 않고 관찰합니다.
        for (int32 Index = 0; Index < Frames.Num(); ++Index)
        {
            const auto& Frame = Frames[Index];
            const auto& Stats = Frame.Stats;
            bool bReset = false;
            const auto Diff = [&](uint32 Current, uint32 Last)
            {
                if (Current >= Last) return Current - Last;
                bReset = true;
                return Current;
            };
            const uint32 Created = Diff(Stats.TotalPSOCreations, Previous.TotalPSOCreations);
            const uint32 Graphics = Diff(Stats.GraphicsPSOHitches, Previous.GraphicsPSOHitches);
            const uint32 Compute = Diff(Stats.ComputePSOHitches, Previous.ComputePSOHitches);
            const uint32 Precached = Diff(Stats.PreviouslyPrecachedPSOHitches, Previous.PreviouslyPrecachedPSOHitches);
            Slow += Graphics + Compute;
            TArray<FString> Packages;
            while (SyncIndex < Frame.SyncCount) Packages.Add(SyncLoads[SyncIndex++]);
            Data += Prefix;
            Data += FString::Printf(TEXT("%d,%s,%.4f,%.4f,%u,%u,%u,%u,%u,%u,%d,%d,"), Index, Frame.bEntry ? TEXT("Entry") : TEXT("Action"),
                Frame.Elapsed * 1000., Frame.Interval * 1000., Frame.Before, Frame.After, Created, Graphics, Compute, Precached, static_cast<int32>(bReset), Packages.Num());
            Data += Cell(FString::Join(Packages, TEXT("|"))) + TEXT("\r\n");
            Previous = Stats;
        }
        if (!IFileManager::Get().MakeDirectory(*Directory, true)
            || !FFileHelper::SaveStringToFile(Data, *Filename, FFileHelper::EEncodingOptions::ForceUTF8))
        {
            Test.AddError(TEXT("전투 진입 프레임 표본 저장 실패 · ") + Filename);
            return;
        }
        Test.AddInfo(FString::Printf(TEXT("[StandalonePVE] Mode=%s SlowRuntimePSOs=%u Trace=%s"), *Mode, Slow, *Filename));
    }
}

#endif
