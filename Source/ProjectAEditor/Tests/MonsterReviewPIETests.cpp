#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Editor.h"
#include "Engine/World.h"
#include "Game/GameModes/MonsterReviewGameMode.h"
#include "HAL/PlatformTime.h"
#include "InputKeyEventArgs.h"
#include "Misc/Paths.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "TodoReviewWindowPlacement.h"
#include "UObject/StrongObjectPtr.h"
#include "UnrealClient.h"

namespace MonsterReviewPIE
{
    constexpr double ShotSeconds = 1.2;

    // Watch every placed monster play each of its skills once, then exercise the review keys.
    // 배치한 모든 몬스터가 각 스킬을 한 번씩 재생하는지 확인한 뒤 검수 키를 눌러 봅니다.
    class FReview final : public IAutomationLatentCommand
    {
    public:
        explicit FReview(FAutomationTestBase* InTest) : Test(InTest) {}

        virtual bool Update() override
        {
            if (!Settings.IsValid()) return Start();
            const double Elapsed = FPlatformTime::Seconds() - Started;
            if (bEnding) return !GEditor->IsPlaySessionInProgress() || Elapsed > 30.0;
            if (Elapsed > 240.0)
            {
                Test->AddError(TEXT("몬스터 검수 레벨 시간 초과"));
                return End();
            }
            UWorld* World = GEditor->PlayWorld;
            if (!World || !World->HasBegunPlay()) return false;
            const AMonsterReviewGameMode* Mode = World->GetAuthGameMode<AMonsterReviewGameMode>();
            AMonsterReviewController* Controller = Cast<AMonsterReviewController>(World->GetFirstPlayerController());
            if (!Test->TestNotNull(TEXT("검수 게임 모드"), Mode) || !Test->TestNotNull(TEXT("검수 컨트롤러"), Controller)) return End();
            const TArray<FMonsterReviewEntry>& Entries = Mode->GetEntries();
            if (Entries.IsEmpty() || Elapsed < NextStepAt) return false;
            if (Step == 0)
            {
                if (!TodoReviewWindowPlacement::Ensure(Test, World)) return End();
                for (const FString& Notice : Mode->GetNotices()) Test->AddError(Notice);
                for (const FMonsterReviewEntry& Entry : Entries)
                {
                    if (Entry.Issue.IsEmpty() && Entry.CastCount <= Entry.Skills.Num()) return false;
                }
                int32 Played = 0;
                for (const FMonsterReviewEntry& Entry : Entries)
                {
                    if (Entry.Issue.IsEmpty())
                    {
                        ++Played;
                        continue;
                    }
                    // The review label already reports development units that never enter battle.
                    // 전투에 나오지 않는 개발용 유닛의 문제는 화면에만 표시하고 실패로 보지 않습니다.
                    const FString Message = Entry.MonsterId.ToString() + TEXT(" ") + Entry.Issue;
                    if (Entry.bDevelopment) Test->AddInfo(Message);
                    else Test->AddError(Message);
                }
                Test->AddInfo(FString::Printf(TEXT("몬스터 %d종 중 %d종의 모든 공격 재생 확인"), Entries.Num(), Played));
                Shoot(TEXT("Overview"), Elapsed);
                return false;
            }
            if (Step == 1 && !bPlaced)
            {
                Press(Controller, EKeys::N);
                Press(Controller, EKeys::Two);
                Press(Controller, EKeys::Hyphen);
                Test->TestEqual(TEXT("N으로 첫 몬스터 선택"), Controller->GetFocusedIndex(), 0);
                Test->TestEqual(TEXT("2로 마법만 재생"), Mode->GetSkillFilter(), 1);
                Test->TestEqual(TEXT("-로 느리게 재생"), Controller->GetPlaybackSpeed(), 0.5f);
                Press(Controller, EKeys::Zero);
                Press(Controller, EKeys::Equals);
                Press(Controller, EKeys::PageDown);
                Test->TestEqual(TEXT("PageDown으로 10마리 이동"), Controller->GetFocusedIndex(), 10);
                Press(Controller, EKeys::PageUp);
                Press(Controller, EKeys::B);
                Test->TestEqual(TEXT("B로 처음에서 마지막으로 순환"), Controller->GetFocusedIndex(), Entries.Num() - 1);
            }
            constexpr int32 Samples = 12;
            // These skeletons have stray or tightly clustered bones that are easy to measure wrongly.
            // 멀리 떨어지거나 한곳에 몰린 본 때문에 크기를 잘못 재기 쉬운 몬스터도 함께 찍습니다.
            static const FName Tricky[] = {TEXT("ChainWarden"), TEXT("AbyssStalker"), TEXT("Eagle")};
            if (Step > Samples + static_cast<int32>(UE_ARRAY_COUNT(Tricky))) return End();
            const int32 Index = Step <= Samples ? (Step - 1) * (Entries.Num() - 1) / (Samples - 1)
                : Entries.IndexOfByPredicate([this](const FMonsterReviewEntry& Entry) { return Entry.MonsterId == Tricky[Step - Samples - 1]; });
            if (!Test->TestTrue(TEXT("촬영할 몬스터 배치"), Entries.IsValidIndex(Index))) return End();
            if (!bPlaced)
            {
                Controller->FocusEntry(Index);
                bPlaced = true;
                NextStepAt = Elapsed + ShotSeconds;
                return false;
            }
            bPlaced = false;
            Shoot(FString::Printf(TEXT("%03d_%s"), Index + 1, *Entries[Index].MonsterId.ToString()), Elapsed);
            return false;
        }

    private:
        void Press(APlayerController* Controller, const FKey& Key)
        {
            // The key bindings run on the next input tick, so process it here to check the result at once.
            // 키 바인딩은 다음 입력 처리에서 실행되므로 결과를 바로 확인하도록 여기서 처리합니다.
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
            Controller->PlayerTick(0.016f);
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
            Controller->PlayerTick(0.016f);
        }

        void Shoot(const FString& Name, double Elapsed)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/MonsterReview") / Name + TEXT(".png")), false, false);
            ++Step;
            NextStepAt = Elapsed + 0.4;
        }

        bool Start()
        {
            if (!Test->TestTrue(TEXT("진행 중인 PIE가 없다"), GEditor && !GEditor->IsPlaySessionInProgress())) return true;
            Settings.Reset(NewObject<ULevelEditorPlaySettings>());
            Settings->SetPlayNetMode(PIE_Standalone);
            Settings->SetPlayNumberOfClients(1);
            Settings->SetRunUnderOneProcess(true);
            Settings->bLaunchSeparateServer = false;
            Settings->NewWindowWidth = 1600;
            Settings->NewWindowHeight = 900;
            if (!TodoReviewWindowPlacement::Configure(Test, Settings.Get())) return true;
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.SessionDestination = EPlaySessionDestinationType::InProcess;
            Params.WorldType = EPlaySessionWorldType::PlayInEditor;
            Params.bAllowOnlineSubsystem = false;
            Params.GlobalMapOverride = TEXT("/Game/User_JeHoon/LEVEL/Development/MonsterReview");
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
        TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
        int32 Step = 0;
        double Started = 0.0;
        double NextStepAt = 0.0;
        bool bPlaced = false;
        bool bEnding = false;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterReviewLevelTest, "ProjectA.Content.MonsterReviewLevel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterReviewLevelTest::RunTest(const FString& Parameters)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<MonsterReviewPIE::FReview>(this));
    return true;
}

#endif
