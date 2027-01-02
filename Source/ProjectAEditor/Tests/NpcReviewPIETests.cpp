#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/SkeletalMeshActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/GameModes/NpcReviewGameMode.h"
#include "Game/Town/TownResidentPartComponent.h"
#include "HAL/PlatformTime.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "TodoReviewWindowPlacement.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SViewport.h"

namespace NpcReviewPIE
{
    enum class EStep
    {
        Overview, Focus, Turn, Reset, Zoom, Lineup, NextTown, PreviousTown, LastResident, FirstResident, Scan, Wrap, Ending
    };

    class FReview final : public IAutomationLatentCommand
    {
    public:
        explicit FReview(FAutomationTestBase* InTest) : Test(InTest)
        {
        }

        virtual bool Update() override
        {
            if (!Settings.IsValid()) return Start();
            const double Now = FPlatformTime::Seconds();
            if (Step == EStep::Ending)
            {
                if (!GEditor->IsPlaySessionInProgress()) return true;
                if (Now - Started < 30.0) return false;
                Test->AddError(TEXT("주민 검수 종료 시간 초과"));
                return true;
            }
            if (Now - Started > (bAll ? 600.0 : 180.0))
            {
                Test->AddError(FString::Printf(TEXT("주민 검수 시간 초과 (단계 %d, 마을 %d)"), static_cast<int32>(Step), Scanned));
                return End();
            }
            UWorld* World = GEditor->PlayWorld;
            if (!World || !World->HasBegunPlay()) return false;
            ANpcReviewController* Controller = Cast<ANpcReviewController>(World->GetFirstPlayerController());
            if (!Test->TestNotNull(TEXT("주민 검수 컨트롤러"), Controller)) return End();
            if (!Controller->GetReviewError().IsEmpty())
            {
                Test->AddError(Controller->GetReviewError());
                return End();
            }
            if (Controller->IsReviewLoading()) return false;
            if (Frames++ == 0)
            {
                ReadyAt = Now;
                if (Step == EStep::Overview && !TodoReviewWindowPlacement::Ensure(Test, World)) return End();
            }
            // Wait for texture streaming and temporal accumulation after each change of view.
            // 화면을 바꾼 뒤 텍스처 스트리밍과 시간축 합성이 안정될 때까지 기다립니다.
            const bool bCapture = Step == EStep::Overview || Step == EStep::Focus
                || Step == EStep::Turn || Step == EStep::Zoom;
            const bool bCheckMotion = Step == EStep::Overview || Step == EStep::Scan;
            if (Frames == 2 && bCheckMotion)
            {
                SampleTime = World->GetTimeSeconds();
                if (!CheckMotion(Controller, false)) return End();
            }
            // Editor ticks during asset compilation can pass without advancing the PIE world.
            // 에셋 컴파일 중에는 에디터 프레임이 지나도 PIE 월드 시간이 흐르지 않을 수 있다.
            if (bCheckMotion && World->GetTimeSeconds() - SampleTime < 0.4) return false;
            const int32 MinFrames = bCapture || bCheckMotion ? 12 : 5;
            if (Frames < MinFrames || Now - ReadyAt < (bCapture ? 1.5 : 0.2)) return false;
            if (bCheckMotion && !CheckMotion(Controller, true)) return End();
            Frames = 0;
            return CheckKeys(Controller);
        }

    private:
        bool CheckKeys(ANpcReviewController* Controller)
        {
            const int32 Town = Controller->GetGroupIndex();
            const int32 Count = Controller->GetResidentCount();
            const int32 Focus = Controller->GetFocusedIndex();
            if (!Test->TestTrue(TEXT("마을에 주민이 있음"), Count > 0)) return End();
            ASkeletalMeshActor* First = Controller->GetResident(0);
            if (!Test->TestNotNull(TEXT("첫 주민"), First)) return End();
            if (!Test->TestNotNull(TEXT("검수 카메라"), Controller->PlayerCameraManager.Get())) return End();
            switch (Step)
            {
            case EStep::Overview:
                Groups = Controller->GetGroupCount();
                if (!Test->TestTrue(TEXT("마을 전환 가능"), Groups > 1)) return End();
                if (!Test->TestTrue(TEXT("첫 마을 주민 간 선택 가능"), Town == 0 && Count >= 2)) return End();
                Test->TestEqual(TEXT("첫 화면은 마을 전체"), Focus, INDEX_NONE);
                if (!Capture(Controller, TEXT("Overview"))) return End();
                Total = Count;
                Scanned = 1;
                Press(Controller, EKeys::N);
                Test->TestEqual(TEXT("N으로 첫 주민 선택"), Controller->GetFocusedIndex(), 0);
                Press(Controller, EKeys::Right);
                Test->TestEqual(TEXT("오른쪽 화살표로 두 번째 주민 선택"), Controller->GetFocusedIndex(), 1);
                Press(Controller, EKeys::B);
                Test->TestEqual(TEXT("B로 첫 주민 복귀"), Controller->GetFocusedIndex(), 0);
                Press(Controller, EKeys::Two);
                Test->TestEqual(TEXT("숫자로 두 번째 주민 선택"), Controller->GetFocusedIndex(), 1);
                Press(Controller, EKeys::One);
                Step = EStep::Focus;
                break;
            case EStep::Focus:
                Test->TestEqual(TEXT("숫자로 첫 주민 복귀"), Focus, 0);
                if (!Test->TestNotNull(TEXT("두 번째 주민"), Controller->GetResident(1))) return End();
                Test->TestTrue(TEXT("선택한 주민만 표시"), !First->IsHidden() && Controller->GetResident(1)->IsHidden());
                if (!Capture(Controller, TEXT("Focus"))) return End();
                Front = First->GetActorRotation();
                Press(Controller, EKeys::D);
                Test->TestFalse(TEXT("D로 수동 회전"), First->GetActorRotation().Equals(Front, 0.1));
                Press(Controller, EKeys::A);
                Test->TestTrue(TEXT("A로 반대 회전"), First->GetActorRotation().Equals(Front, 0.1));
                Press(Controller, EKeys::SpaceBar);
                Step = EStep::Turn;
                break;
            case EStep::Turn:
                Test->TestTrue(TEXT("스페이스로 모델 자동 회전"), FMath::Abs(FMath::FindDeltaAngleDegrees(First->GetActorRotation().Yaw, Front.Yaw)) > 1.0);
                if (!Capture(Controller, TEXT("Turn"))) return End();
                Press(Controller, EKeys::R);
                Step = EStep::Reset;
                break;
            case EStep::Reset:
                Test->TestTrue(TEXT("R로 정면 복귀 후 회전 정지"), First->GetActorRotation().Equals(Front, 0.1));
                Wide = Controller->PlayerCameraManager->GetCameraLocation();
                Press(Controller, EKeys::MouseScrollUp);
                Step = EStep::Zoom;
                break;
            case EStep::Zoom:
            {
                const FVector Target = First->GetActorLocation();
                Test->TestTrue(TEXT("휠을 올리면 카메라가 주민에게 접근"), FVector::Dist(Controller->PlayerCameraManager->GetCameraLocation(), Target) < FVector::Dist(Wide, Target));
                if (!Capture(Controller, TEXT("Zoom"))) return End();
                Press(Controller, EKeys::Tab);
                Step = EStep::Lineup;
                break;
            }
            case EStep::Lineup:
                Test->TestEqual(TEXT("Tab으로 전체 보기"), Focus, INDEX_NONE);
                Press(Controller, EKeys::PageDown);
                Step = EStep::NextTown;
                break;
            case EStep::NextTown:
                Test->TestEqual(TEXT("PageDown으로 다음 마을"), Town, 1);
                Press(Controller, EKeys::PageUp);
                Step = EStep::PreviousTown;
                break;
            case EStep::PreviousTown:
                Test->TestEqual(TEXT("PageUp으로 첫 마을 복귀"), Town, 0);
                Test->TestEqual(TEXT("마을 전환 후 전체 보기"), Focus, INDEX_NONE);
                Press(Controller, EKeys::Left);
                Step = EStep::LastResident;
                break;
            case EStep::LastResident:
                Test->TestEqual(TEXT("왼쪽 화살표로 마지막 마을 순환"), Town, Groups - 1);
                Test->TestEqual(TEXT("마지막 주민 선택"), Focus, Count - 1);
                Press(Controller, EKeys::Right);
                Step = EStep::FirstResident;
                break;
            case EStep::FirstResident:
                Test->TestTrue(TEXT("오른쪽 화살표로 첫 마을 첫 주민 순환"), Town == 0 && Focus == 0);
                if (!bAll) return End();
                Press(Controller, EKeys::Tab);
                Press(Controller, EKeys::PageDown);
                Step = EStep::Scan;
                break;
            case EStep::Scan:
                if (!Test->TestEqual(TEXT("주민 검수 마을 순서"), Town, Scanned)) return End();
                Test->TestEqual(TEXT("마을 전체 주민 표시"), Focus, INDEX_NONE);
                if (!Capture(Controller, FString::Printf(TEXT("Group%02d"), Town + 1))) return End();
                Total += Count;
                ++Scanned;
                if (Scanned % 5 == 0) GEngine->ForceGarbageCollection(true);
                Press(Controller, EKeys::PageDown);
                if (Scanned == Groups) Step = EStep::Wrap;
                break;
            case EStep::Wrap:
                Test->TestEqual(TEXT("마지막 마을에서 첫 마을로 순환"), Town, 0);
                Test->AddInfo(FString::Printf(TEXT("마을과 미배치 모델 %d개 그룹, 주민 %d명의 전신 모델과 대기 동작 검사"), Scanned, Total));
                return End();
            default:
                return End();
            }
            return false;
        }

        // Compare two frames to catch a loaded idle clip that never advances.
        // 대기 동작이 로드만 되고 멈춘 경우를 찾도록 두 프레임의 재생 위치를 비교합니다.
        bool CheckMotion(ANpcReviewController* Controller, bool bCompare)
        {
            const int32 Count = Controller->GetResidentCount();
            if (!Test->TestTrue(TEXT("검사할 주민이 있음"), Count > 0)) return false;
            if (!bCompare) Times.Reset(Count);
            else if (!Test->TestEqual(TEXT("재생 중 주민 수 유지"), Count, Times.Num())) return false;
            for (int32 Index = 0; Index < Count; ++Index)
            {
                ASkeletalMeshActor* Actor = Controller->GetResident(Index);
                USkeletalMeshComponent* Mesh = IsValid(Actor) ? Actor->GetSkeletalMeshComponent() : nullptr;
                UAnimSingleNodeInstance* Player = Mesh ? Mesh->GetSingleNodeInstance() : nullptr;
                const FString Label = FString::Printf(TEXT("마을 %d 주민 %d "), Controller->GetGroupIndex() + 1, Index + 1);
                // Modular residents drive their visible outfit with a hidden leader.
                // 조립형 주민은 숨긴 몸체로 화면에 보이는 외형의 동작을 구동한다.
                const auto* Part = Mesh ? Actor->FindComponentByClass<UTownResidentPartComponent>() : nullptr;
                const bool bOutfit = Part && Part->IsVisible()
                    && Part->GetSkeletalMeshAsset() && Part->LeaderPoseComponent.Get() == Mesh;
                const bool bVisible = Mesh && Mesh->GetSkeletalMeshAsset()
                    && !Actor->IsHidden() && (Mesh->IsVisible() || bOutfit);
                if (!Test->TestTrue(Label + TEXT("전신 메시 표시"), bVisible)) return false;
                if (!Test->TestTrue(Label + TEXT("대기 동작 재생"), Player && Player->IsPlaying())) return false;
                if (!bCompare) Times.Add(Player->GetCurrentTime());
                else Test->TestTrue(Label + TEXT("대기 동작 진행"), !FMath::IsNearlyEqual(Times[Index], Player->GetCurrentTime()));
            }
            return true;
        }

        void Press(APlayerController* Controller, const FKey& Key)
        {
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
            Controller->PlayerTick(0.016f);
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
            Controller->PlayerTick(0.016f);
        }

        bool Capture(ANpcReviewController* Controller, const FString& Name)
        {
            // Include the resident name and shortcut hints drawn by the game viewport's widgets.
            // 게임 뷰포트 위젯의 주민 이름과 단축키 안내까지 촬영합니다.
            const UGameViewportClient* Viewport = Controller->GetWorld()->GetGameViewport();
            const TSharedPtr<SViewport> Widget = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
            TArray<FColor> Pixels;
            FIntVector Size = FIntVector::ZeroValue;
            if (!Test->TestTrue(TEXT("게임 화면 캡처"), Widget.IsValid() && FSlateApplication::Get().TakeScreenshot(Widget.ToSharedRef(), Pixels, Size))) return false;
            if (!Test->TestTrue(TEXT("화면 크기 확인"), !Pixels.IsEmpty() && Pixels.Num() == Size.X * Size.Y)) return false;
            for (FColor& Pixel : Pixels) Pixel.A = 255;
            const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/NpcReview") / (Name + TEXT(".png")));
            return Test->TestTrue(TEXT("캡처 저장"), FImageUtils::SaveImageAutoFormat(*Path, FImageView(Pixels.GetData(), Size.X, Size.Y)));
        }

        bool Start()
        {
            if (!Test->TestTrue(TEXT("진행 중인 PIE가 없음"), GEditor && !GEditor->IsPlaySessionInProgress())) return true;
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
            Params.GlobalMapOverride = TEXT("/Game/User_JeHoon/LEVEL/Development/NpcReview");
            GEditor->RequestPlaySession(Params);
            Started = FPlatformTime::Seconds();
            return false;
        }

        bool End()
        {
            if (GEditor->PlayWorld) GEditor->RequestEndPlayMap();
            else if (GEditor->IsPlaySessionRequestQueued()) GEditor->CancelRequestPlaySession();
            Step = EStep::Ending;
            Started = FPlatformTime::Seconds();
            return false;
        }

        FAutomationTestBase* Test;
        TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
        const bool bAll = FParse::Param(FCommandLine::Get(), TEXT("NpcReviewAll"));
        EStep Step = EStep::Overview;
        double Started = 0.0;
        double ReadyAt = 0.0;
        double SampleTime = 0.0;
        int32 Frames = 0;
        int32 Groups = 0;
        int32 Scanned = 0;
        int32 Total = 0;
        TArray<float> Times;
        FRotator Front = FRotator::ZeroRotator;
        FVector Wide = FVector::ZeroVector;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNpcReviewLevelTest, "ProjectA.Content.NpcReviewLevel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNpcReviewLevelTest::RunTest(const FString& Parameters)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<NpcReviewPIE::FReview>(this));
    return true;
}

#endif
