#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraActor.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Town/TownLevelSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/StringOutputDevice.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "TodoReviewWindowPlacement.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

namespace TownDebugPIE
{
    constexpr const TCHAR* Menu = TEXT("/Game/User_JeHoon/LEVEL/Core/MainMenu");
    constexpr const TCHAR* Preview = TEXT("/Game/User_JeHoon/LEVEL/Development/DebugTown");

    struct FStep
    {
        FString Command;
        FString ExpectedTag;
        bool bKeepView = false;
    };

    class FPreview final : public IAutomationLatentCommand
    {
    public:
        explicit FPreview(FAutomationTestBase* InTest) : Test(InTest) {}

        virtual bool Update() override
        {
            if (!Settings.IsValid()) return Start();
            const double Elapsed = FPlatformTime::Seconds() - Started;
            if (bEnding)
            {
                if (!GEditor->IsPlaySessionInProgress()) return true;
                if (Elapsed < 30.0) return false;
                Test->AddError(TEXT("마을 디버그 PIE 종료 시간 초과"));
                return true;
            }
            if (Elapsed > 120.0)
            {
                Test->AddError(FString::Printf(TEXT("마을 디버그 시간 초과 (%s)"), *Steps[Step].Command));
                return End();
            }
            UWorld* World = GEditor->PlayWorld;
            APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
            if (!Controller || !World->HasBegunPlay()) return false;
            const FString Map = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
            if (bWaiting)
            {
                const FStep& Current = Steps[Step];
                ACameraActor* Camera = Cast<ACameraActor>(Controller->GetViewTarget());
                const UTownLevelSubsystem* Towns = World->GetSubsystem<UTownLevelSubsystem>();
                const bool bShown = Map == Preview && Towns && Towns->GetShownTownTag().ToString() == Current.ExpectedTag
                    && Camera && Camera->ActorHasTag(TEXT("TownOverview")) && Camera->ActorHasTag(FName(*Current.ExpectedTag));
                if (Current.bKeepView && !Test->TestTrue(Current.Command, bShown
                    && Camera == PreviousCamera.Get())) return End();
                if (!bShown) return false;
                Test->AddInfo(FString::Printf(TEXT("%s → %s 전경 확인"), *Current.Command, *Current.ExpectedTag));
                if (++Step == Steps.Num()) return End();
            }
            else if (!Test->TestEqual(TEXT("메인 메뉴에서 시작"), Map, FString(Menu)) || !TodoReviewWindowPlacement::Ensure(Test, World)) return End();

            PreviousCamera = Controller->GetViewTarget();
            FStringOutputDevice Output;
            const FStep& Next = Steps[Step];
            if (!Test->TestTrue(Next.Command, IConsoleManager::Get().ProcessUserConsoleInput(*Next.Command, Output, World))) return End();
            if (Next.bKeepView && !Test->TestFalse(TEXT("잘못된 입력과 목록 요청은 콘솔에 안내를 출력한다"), Output.IsEmpty())) return End();
            if (Next.Command == TEXT("DebugTown list") && !Test->TestTrue(TEXT("목록에 마을 ID와 레벨을 표시한다"), Output.Contains(TEXT("Town_Volcano"))
                && Output.Contains(TEXT("Town_Lava")))) return End();
            bWaiting = true;
            Started = FPlatformTime::Seconds();
            return false;
        }

    private:
        bool Start()
        {
            if (!Test->TestTrue(TEXT("진행 중인 PIE가 없다"), GEditor && !GEditor->IsPlaySessionInProgress())) return true;
            TArray<FRunTownDefinition> Towns;
            FText Error;
            if (!RunTownLayout::LoadDefinitions(Towns, Error))
            {
                Test->AddError(Error.ToString());
                return true;
            }
            for (int32 Index = 0; Index < Towns.Num(); ++Index) Steps.Add({FString::Printf(TEXT("DebugTown %d"), Index + 1), Towns[Index].TownTag.ToString()});
            Settings.Reset(NewObject<ULevelEditorPlaySettings>());
            Settings->SetPlayNetMode(PIE_Standalone);
            Settings->SetPlayNumberOfClients(1);
            Settings->SetRunUnderOneProcess(true);
            Settings->bLaunchSeparateServer = false;
            if (!TodoReviewWindowPlacement::Configure(Test, Settings.Get())) return true;
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.SessionDestination = EPlaySessionDestinationType::InProcess;
            Params.WorldType = EPlaySessionWorldType::PlayInEditor;
            Params.bAllowOnlineSubsystem = false;
            Params.GlobalMapOverride = Menu;
            GEditor->RequestPlaySession(Params);
            Started = FPlatformTime::Seconds();
            return false;
        }

        bool End()
        {
            if (GEditor->PlayWorld) GEditor->RequestEndPlayMap();
            else if (GEditor->IsPlaySessionRequestQueued()) GEditor->CancelRequestPlaySession();
            bEnding = true;
            Started = FPlatformTime::Seconds();
            return false;
        }

        FAutomationTestBase* Test;
        TArray<FStep> Steps =
        {
            {TEXT("DebugTown Lava"), TEXT("Town.Theme.Volcano")},
            {TEXT("DebugTown NoSuchTown"), TEXT("Town.Theme.Volcano"), true},
            {TEXT("DebugTown Town_Cat"), TEXT("Town.Theme.Volcano"), true},
            {TEXT("DebugTown Town.Theme.TurtleShell"), TEXT("Town.Theme.Volcano"), true},
            {TEXT("DebugTown list"), TEXT("Town.Theme.Volcano"), true},
            {TEXT("DebugTown 온천 마을"), TEXT("Town.Theme.Snow")},
            {TEXT("DebugTown Town_Volcano"), TEXT("Town.Theme.Volcano")},
            {TEXT("DebugTown Town.Theme.Snow"), TEXT("Town.Theme.Snow")},
            {TEXT("DebugTown"), TEXT("Town.Theme.Basic")}
        };
        TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
        TWeakObjectPtr<AActor> PreviousCamera;
        int32 Step = 0;
        double Started = 0.0;
        bool bWaiting = false;
        bool bEnding = false;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownDebugPreviewTest, "ProjectA.Town.DebugPreview", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownDebugPreviewTest::RunTest(const FString& Parameters)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<TownDebugPIE::FPreview>(this));
    return true;
}

#endif
