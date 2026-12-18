#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/ScrollBox.h"
#include "Controller/GameplayPlayerController.h"
#include "Controller/MainMenuPlayerController.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Game/Encounter/CombatArena.h"
#include "Grid/Combat/CombatGridManager.h"
#include "Grid/Combat/CombatGridTile.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Unit/UnitBase.h"
#include "Game/Run/RunStateSubsystem.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "PlayInEditorDataTypes.h"
#include "RenderingThread.h"
#include "RunEncounterPIEHelpers.h"
#include "Tests/AutomationEditorCommon.h"
#include "TodoReviewWindowPlacement.h"
#include "UiTextLayoutAudit.h"
#include "UI/Gameplay/EncounterResultWidget.h"
#include "UI/MainMenu/CharacterCreationWidget.h"
#include "UI/MainMenu/EncyclopediaWidget.h"
#include "UI/MainMenu/GameModeSelectionWidget.h"
#include "UI/MainMenu/MainMenuScreenWidget.h"
#include "UI/MainMenu/OptionsWidget.h"
#include "UnrealClient.h"
#include "UObject/StrongObjectPtr.h"

namespace UiLayoutScreenshots
{
    // Review viewport size; -ProjectAUiReviewSize=WxH checks smaller or odd aspect windows.
    // 검수 뷰포트 크기이며 -ProjectAUiReviewSize=WxH로 작거나 비율이 다른 창을 검사합니다.
    static FIntPoint ReviewSize()
    {
        FString Value;
        int32 Width = 0;
        int32 Height = 0;
        FString Left, Right;
        if (FParse::Value(FCommandLine::Get(), TEXT("ProjectAUiReviewSize="), Value) && Value.Split(TEXT("x"), &Left, &Right))
        {
            Width = FCString::Atoi(*Left);
            Height = FCString::Atoi(*Right);
        }
        return Width >= 320 && Height >= 240 ? FIntPoint(Width, Height) : FIntPoint(1280, 720);
    }

    template <typename T>
    T* Screen(UWorld* World)
    {
        TArray<UUserWidget*> Widgets;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Widgets, T::StaticClass(), false);
        for (UUserWidget* Widget : Widgets) if (Widget->GetOwningPlayer() == World->GetFirstPlayerController() && Cast<T>(Widget)->IsActivated()) return Cast<T>(Widget);
        return nullptr;
    }

    // Walk the real menus and first Run screens and capture each layout once for visual review.
    // 실제 메뉴와 첫 Run 화면을 진행하며 각 레이아웃을 한 번씩 캡처해 시각 검수에 사용합니다.
    class FReview : public IAutomationLatentCommand
    {
    public:
        FReview(FAutomationTestBase* InTest, FString InSlot, FString InOutput) : Test(InTest), Slot(MoveTemp(InSlot)), Output(MoveTemp(InOutput)) {}

        virtual ~FReview() override
        {
            ReleaseViewport();
        }

        virtual bool Update() override
        {
            const double Now = FPlatformTime::Seconds();
            if (Started == 0.0) Started = StageStarted = Now;
            if (Stage == 99)
            {
                for (const FWorldContext& Context : GEngine->GetWorldContexts())
                {
                    if (Context.WorldType == EWorldType::PIE && Now - StageStarted < 30.0) return false;
                }
                ReleaseViewport();
                if (UGameplayStatics::DoesSaveGameExist(Slot, 0)) UGameplayStatics::DeleteGameInSlot(Slot, 0);
                return true;
            }
            if (Now - Started > 480.0 || Now - StageStarted > 150.0)
            {
                Check(false, FString::Printf(TEXT("UI layout review timed out at stage %d."), Stage));
                return End();
            }
            if (Stage == 0) return Start();
            UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
            if (!World || !World->GetFirstPlayerController()) return false;
            RetainViewport(World);
            if (Stage == 1)
            {
                UMainMenuScreenWidget* Menu = Screen<UMainMenuScreenWidget>(World);
                if (!Menu || !PrepareViewport(World) || !Warm(World, 30, 1.f)) return false;
                if (!Capture(World, TEXT("01_MainMenu")) || !Click(Menu, TEXT("Button_Options"))) return End();
                Advance(2);
                return false;
            }
            if (Stage == 2)
            {
                UOptionsWidget* Options = Screen<UOptionsWidget>(World);
                if (!Options || !Warm(World, 10, 0.3f)) return false;
                if (!Capture(World, TEXT("02_Options"))) return End();
                Options->DeactivateWidget();
                Advance(3);
                return false;
            }
            if (Stage == 3)
            {
                UMainMenuScreenWidget* Menu = Screen<UMainMenuScreenWidget>(World);
                if (!Menu || !Warm(World, 5, 0.1f)) return false;
                if (!Click(Menu, TEXT("Button_Encyclopedia"))) return End();
                Advance(4);
                return false;
            }
            if (Stage == 4)
            {
                UEncyclopediaWidget* Encyclopedia = Screen<UEncyclopediaWidget>(World);
                if (!Encyclopedia || !Encyclopedia->IsCatalogReady()
                    || !Warm(World, 10, 0.3f)) return false;
                if (!Capture(World, TEXT("03_Encyclopedia"))) return End();
                Encyclopedia->DeactivateWidget();
                Advance(5);
                return false;
            }
            if (Stage == 5)
            {
                UMainMenuScreenWidget* Menu = Screen<UMainMenuScreenWidget>(World);
                if (!Menu || !Warm(World, 5, 0.1f)) return false;
                if (!Click(Menu, TEXT("Button_NewGame"))) return End();
                Advance(6);
                return false;
            }
            if (Stage == 6)
            {
                UGameModeSelectionWidget* Mode = Screen<UGameModeSelectionWidget>(World);
                if (!Mode || !Warm(World, 10, 0.3f)) return false;
                if (!Capture(World, TEXT("04_ModeSelect")) || !Click(Mode, TEXT("Button_SinglePlayer"))) return End();
                Advance(7);
                return false;
            }
            if (Stage == 7)
            {
                UCharacterCreationWidget* Creation = Screen<UCharacterCreationWidget>(World);
                if (!Creation) return false;
                if (!bCreated)
                {
                    for (int32 Index = 0; Index < 4; ++Index) if (!Click(Creation, FName(*FString::Printf(TEXT("Button_Slot%d_Create"), Index)))) return End();
                    if (!Click(Creation, TEXT("Button_Slot0_PlayerControl"))) return End();
                    bCreated = true;
                    ResetWarm();
                }
                if (!Warm(World, 30, 1.f)) return false;
                if (!Capture(World, TEXT("05_CharacterCreation")) || !Click(Creation, TEXT("Button_StartGame"))) return End();
                Advance(8);
                return false;
            }
            Controller = Cast<AGameplayPlayerController>(World->GetFirstPlayerController());
            URunStateSubsystem* Run = World->GetGameInstance()->GetSubsystem<URunStateSubsystem>();
            if (!Controller.IsValid() || !Run || Run->GetPhase() == ERunPhase::None) return false;
            if (Stage == 9)
            {
                if (!Warm(World, 10, 0.3f)) return false;
                if (!Capture(World, TEXT("08_Inventory"))) return End();
                Controller->RequestToggleInventory();
                Advance(8);
                return false;
            }
            return AdvanceRun(World, Run);
        }

    private:
        bool AdvanceRun(UWorld* World, URunStateSubsystem* Run)
        {
            const ERunPhase Phase = Run->GetPhase();
            if (Phase == ERunPhase::EncounterChoice || Phase == ERunPhase::Shop)
            {
                UUserWidget* Widget = RunEncounterPIE::FindScreen(Controller.Get());
                if (!RunEncounterPIE::PresentationReady(Controller.Get(), Widget) || !Warm(World, 20, 0.6f)) return false;
                if (Phase == ERunPhase::EncounterChoice)
                {
                    if (!bCapturedChoice && !Capture(World, TEXT("06_EncounterChoice"))) return End();
                    bCapturedChoice = true;
                    const TArray<FRunEncounterOffer>& Offers = Run->GetEncounterProgress().Offers;
                    if (!Check(Offers.Num() > 0, TEXT("The encounter offers at least one branch."))) return End();
                    // After one shop visit, accept the town quest so the review reaches the map and combat screens.
                    // 상점을 한 번 본 뒤에는 마을 퀘스트를 받아 지도와 전투 화면까지 진행합니다.
                    if (bCapturedShop && FParse::Param(FCommandLine::Get(), TEXT("ProjectAPvpResultReview"))) Controller->RequestSkipPveQuest();
                    else if (bCapturedShop) Controller->RequestLeaveRunEncounter();
                    else Controller->RequestSelectRunEncounter(Offers[0].EncounterId);
                }
                else
                {
                    if (!bCapturedShop)
                    {
                        if (!Capture(World, TEXT("07_Shop"))) return End();
                        bCapturedShop = true;
                        Controller->RequestToggleInventory();
                        Advance(9);
                        return false;
                    }
                    Controller->RequestLeaveRunEncounter();
                }
                ResetWarm();
                StageStarted = FPlatformTime::Seconds();
                return false;
            }
            if (Phase == ERunPhase::Map)
            {
                if (!RunEncounterPIE::PresentationReady(Controller.Get(), RunEncounterPIE::FindActiveScreen<URunMapWidget>(Controller.Get())) || !Warm(World, 20, 0.6f)) return false;
                if (!bCapturedMap && !Capture(World, TEXT("09_DifficultyCards"))) return End();
                bCapturedMap = true;
                const FRunNodeDefinition* Next = Run->GetNodes().FindByPredicate([Run](const FRunNodeDefinition& Node) { return Run->CanStartNode(Node.NodeId); });
                if (!Check(Next != nullptr, TEXT("A PvE node is available."))) return End();
                if (FParse::Param(FCommandLine::Get(), TEXT("ProjectAPvpResultReview"))) Controller->RequestStartNode(Next->NodeId);
                else
                {
                    FGameplayTag Difficulty = RunPveDifficulty::GetMediumTag();
                    const bool bSwarm = FParse::Param(FCommandLine::Get(), TEXT("ProjectAReviewSwarm"));
                    const bool bElite = FParse::Param(FCommandLine::Get(), TEXT("ProjectAReviewElite"));
                    if (bSwarm || bElite)
                    {
                        TArray<FRunPveDifficultyOffer> Offers;
                        FText Error;
                        const ERunPveFormation Requested = bSwarm ? ERunPveFormation::Swarm : ERunPveFormation::Elite;
                        const bool bBuilt = RunPveDifficulty::BuildOffers(Run->GetTargetRunState(), Run->GetCompletedNodes().Num(), Offers, Error);
                        if (!Check(bBuilt, Error.ToString())) return End();
                        const auto* Offer = Offers.FindByPredicate([Requested](const FRunPveDifficultyOffer& Card) { return Card.Formation == Requested; });
                        if (!Check(Offer != nullptr, TEXT("요청한 편성 카드가 있어야 합니다."))) return End();
                        Difficulty = Offer->DifficultyTag;
                        ExpectedEnemies = Offer->EnemyCount;
                    }
                    Controller->RequestStartNode(Next->NodeId, Difficulty);
                }
                ResetWarm();
                StageStarted = FPlatformTime::Seconds();
                return false;
            }
            if (Phase == ERunPhase::Combat)
            {
                if (bCapturedCombat)
                {
                    // Capture the running auto battle once its cooldown lists have changed from the opening state.
                    // 시작 상태에서 쿨타임 목록이 바뀐 진행 중 자동 전투를 한 번 캡처합니다.
                    if (!bCapturedAutoBattle && Warm(World, 120, 8.f))
                    {
                        if (!Capture(World, TEXT("11_CombatAuto"))) return End();
                        bCapturedAutoBattle = true;
                    }
                    return false;
                }
                const ACombatRoundCoordinator* Round = Controller->GetRoundCoordinator();
                if (!Round) return false;
                const bool bPlanning = Round->GetView().Phase == ECombatRoundPhase::Planning && Controller->IsRoundInputEnabled();
                const bool bRunning = Round->IsAutoBattle() && Round->GetView().Phase == ECombatRoundPhase::Resolving;
                if ((!bPlanning && !bRunning)
                    || !Warm(World, 60, 2.f)) return false;
                if (ExpectedEnemies > 0)
                {
                    const ACombatArena* Arena = Round->GetArena();
                    if (!Check(Arena
                        && Arena->UsesWorldPveEnemies()
                        && Arena->Grid, TEXT("PvE 자유 배치 확인"))) return End();
                    for (const auto& Pair : Arena->Grid->TileMap)
                    {
                        const ACombatGridTile* Tile = Pair.Value;
                        if (Tile->GetTerritory() != ETileTerritory::Enemy) continue;
                        if (!Check(Tile->IsHidden() && !Tile->GetOccupyingUnit(), TEXT("적 배치 영역은 숨기고 비워 둡니다."))) return End();
                    }
                    int32 Count = 0;
                    for (const FCombatRoundUnitView& Unit : Round->GetView().Units)
                    {
                        if (!Unit.bEnemy) continue;
                        if (!Check(Unit.Unit && !Unit.Unit->GetCurrentTile(), TEXT("적은 시작 칸을 사용하지 않습니다."))) return End();
                        ++Count;
                    }
                    if (!Check(Count == ExpectedEnemies, TEXT("미리 본 개체 수와 전투 인원 일치"))) return End();
                }
                if (!Capture(World, TEXT("10_Combat"))) return End();
                bCapturedCombat = true;
                ResetWarm();
                StageStarted = FPlatformTime::Seconds();
                return false;
            }
            if (bCapturedCombat && (Phase == ERunPhase::Result || Phase == ERunPhase::Defeat || Phase == ERunPhase::Complete))
            {
                UEncounterResultWidget* Result = RunEncounterPIE::FindActiveScreen<UEncounterResultWidget>(Controller.Get());
                if (!RunEncounterPIE::PresentationReady(Controller.Get(), Result)) return false;
                if (!bResultVisible)
                {
                    ResetWarm();
                    bResultVisible = true;
                }
                if (!Warm(World, LogPage == 0 ? 30 : 6, LogPage == 0 ? 1.5f : 0.2f)) return false;
                const FCombatReport& Report = Run->GetCombatReport();
                if (!Check(!Report.Events.IsEmpty(), TEXT("실제 전투 효과가 결과에 남는다"))) return End();
                UScrollBox* Rows = Cast<UScrollBox>(Result->GetWidgetFromName(TEXT("CombatLogRows")));
                if (!Check(Rows != nullptr, TEXT("전투 기록 목록이 있다"))) return End();
                if (LogPage > 0)
                {
                    const int32 Count = LogPage == 1 ? Report.Units.Num() : LogPage == 2 ? Report.Lines.Num() : Report.Events.Num();
                    if (!Check(RunEncounterPIE::IsWidgetVisible(Rows) && Rows->GetChildrenCount() == Count, TEXT("열린 탭과 기록 행 수가 일치한다"))) return End();
                }
                if (LogPage == 2)
                {
                    UComboBoxString* Filter = Cast<UComboBoxString>(Result->GetWidgetFromName(TEXT("LogUnitFilter")));
                    if (!Check(Filter && Filter->GetOptionCount() == Report.Units.Num() + 1, TEXT("참여 유닛별 필터가 있다"))) return End();
                    int32 Expected = 0;
                    for (const FCombatReportLine& Line : Report.Lines) if (Line.Source == 0 || Line.Target == 0) ++Expected;
                    Filter->SetSelectedIndex(1);
                    if (!Check(Rows->GetChildrenCount() == Expected, TEXT("첫 유닛이 주고받은 효과만 표시한다"))) return End();
                    Filter->SetSelectedIndex(0);
                    if (!Check(Rows->GetChildrenCount() == Report.Lines.Num(), TEXT("전체 유닛으로 복귀한다"))) return End();
                }
                const TCHAR* Shots[] = {TEXT("12_Result"), TEXT("13_Units"), TEXT("14_Actions"), TEXT("15_Events")};
                const TCHAR* Buttons[] = {TEXT("Button_ShowCombatLog"), TEXT("Button_LogActions"), TEXT("Button_LogEvents"), TEXT("Button_CloseCombatLog")};
                if (!Capture(World, Shots[LogPage])) return End();
                if (!Check(RunEncounterPIE::IsWidgetVisible(Result->GetWidgetFromName(Buttons[LogPage])), TEXT("활성 화면에 로그 조작 버튼이 표시된다"))) return End();
                if (!Click(Result, Buttons[LogPage])) return End();
                if (++LogPage == UE_ARRAY_COUNT(Shots))
                {
                    Check(!RunEncounterPIE::IsWidgetVisible(Rows) && RunEncounterPIE::IsWidgetVisible(Result->GetWidgetFromName(TEXT("Text_Result"))), TEXT("로그를 닫으면 결과로 돌아간다"));
                    Test->AddInfo(FString::Printf(TEXT("전투 기록 유닛 %d명, 집계 %d행, 효과 %d건"), Report.Units.Num(), Report.Lines.Num(), Report.TotalEvents));
                    return End();
                }
                ResetWarm();
                return false;
            }
            return false;
        }

        bool Check(bool bCondition, const FString& Message)
        {
            Test->TestTrue(*Message, bCondition);
            return bCondition;
        }

        bool Click(UUserWidget* Widget, FName ButtonName)
        {
            UButton* Button = Widget ? Cast<UButton>(Widget->GetWidgetFromName(ButtonName)) : nullptr;
            if (!Check(Button && Button->GetIsEnabled(), TEXT("The menu button is available: ") + ButtonName.ToString())) return false;
            Button->OnClicked.Broadcast();
            return true;
        }

        bool Start()
        {
            Settings.Reset(DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
            Settings->SetPlayNetMode(PIE_Standalone);
            Settings->SetPlayNumberOfClients(1);
            Settings->SetRunUnderOneProcess(true);
            Settings->bLaunchSeparateServer = false;
            Settings->NewWindowWidth = ReviewSize().X;
            Settings->NewWindowHeight = ReviewSize().Y;
            Settings->SetClientWindowSize(ReviewSize());
            if (!TodoReviewWindowPlacement::Configure(Test, Settings.Get())) return End();
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.SessionDestination = EPlaySessionDestinationType::InProcess;
            Params.WorldType = EPlaySessionWorldType::PlayInEditor;
            Params.bAllowOnlineSubsystem = false;
            Params.GlobalMapOverride = TEXT("/Game/User_JeHoon/LEVEL/Core/MainMenu");
            GEditor->RequestPlaySession(Params);
            Advance(1);
            return false;
        }

        bool PrepareViewport(UWorld* World)
        {
            UGameViewportClient* Viewport = World->GetGameViewport();
            const TSharedPtr<SViewport> Widget = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
            const TSharedPtr<SWindow> Window = Widget.IsValid() ? FSlateApplication::Get().FindWidgetWindow(Widget.ToSharedRef()) : nullptr;
            if (!Viewport || !Viewport->Viewport || !Window.IsValid()) return false;
            const FIntPoint Size = Viewport->Viewport->GetSizeXY();
            if (Size == ReviewSize()) return TodoReviewWindowPlacement::Ensure(Test, World);
            if (LastResizeFrame > 0 && GFrameCounter - LastResizeFrame < 10) return false;
            if (!Check(++ResizeAttempts <= 6 && Size.X > 0 && Size.Y > 0, TEXT("The review viewport converges to the requested size."))) return false;
            Window->Resize(Window->GetClientSizeInScreen() + FVector2D(ReviewSize().X - Size.X, ReviewSize().Y - Size.Y));
            LastResizeFrame = GFrameCounter;
            ResetWarm();
            return false;
        }

        bool Warm(UWorld* World, int32 Frames, float Seconds)
        {
            if (WarmFrame != GFrameCounter)
            {
                WarmFrame = GFrameCounter;
                if (WarmFrames++ == 0) WarmWorldTime = World->GetTimeSeconds();
            }
            return WarmFrames >= Frames && World->GetTimeSeconds() - WarmWorldTime >= Seconds;
        }

        void ResetWarm()
        {
            WarmFrame = MAX_uint64;
            WarmFrames = 0;
            WarmWorldTime = 0.f;
        }

        void Advance(int32 Next)
        {
            Stage = Next;
            StageStarted = FPlatformTime::Seconds();
            ResetWarm();
        }

        bool Capture(UWorld* World, const FString& Name)
        {
            UGameViewportClient* Viewport = World->GetGameViewport();
            const TSharedPtr<SViewport> Widget = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
            TArray<FColor> Pixels;
            FIntVector Size = FIntVector::ZeroValue;
            if (!Check(Widget.IsValid() && FSlateApplication::Get().TakeScreenshot(Widget.ToSharedRef(), Pixels, Size) && Size.X > 0 && Size.Y > 0 && Pixels.Num() == Size.X * Size.Y, TEXT("The gameplay viewport produces a screenshot with UI."))) return false;
            for (FColor& Pixel : Pixels) Pixel.A = 255;
            TArray64<uint8> Png;
            FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
            const FString Filename = Output / (Name + TEXT(".png"));
            if (!Check(!Png.IsEmpty() && FFileHelper::SaveArrayToFile(Png, *Filename), TEXT("The screenshot is written under the review directory."))) return false;
            Test->AddInfo(TEXT("UI layout screenshot: ") + Filename);
            // Record measured text layout problems next to the screenshot; they are review findings, not failures.
            // 측정한 텍스트 배치 문제를 스크린샷 옆에 기록하며 실패가 아닌 검수 항목으로 다룹니다.
            TArray<FString> Lines;
            for (const UiTextLayoutAudit::FIssue& Issue : UiTextLayoutAudit::Run(World))
            {
                Lines.Add(FString::Printf(TEXT("%s | %s | 할당 %.0fx%.0f 필요 %.0fx%.0f | %s"), *Issue.Kind, *Issue.Widget, Issue.Allotted.X, Issue.Allotted.Y, Issue.Desired.X, Issue.Desired.Y, *Issue.Text.Replace(TEXT("\n"), TEXT(" / "))));
                Test->AddInfo(TEXT("[TextAudit] ") + Name + TEXT(" | ") + Lines.Last());
            }
            FFileHelper::SaveStringArrayToFile(Lines, *(Output / (Name + TEXT("_TextAudit.txt"))), FFileHelper::EEncodingOptions::ForceUTF8);
            return true;
        }

        void RetainViewport(UWorld* World)
        {
            if (RetainedViewport.IsValid()) return;
            UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
            const TSharedPtr<SViewport> Widget = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
            if (Widget.IsValid()) RetainedViewport = Widget->GetViewportInterface().Pin();
        }

        void ReleaseViewport()
        {
            if (!RetainedViewport.IsValid()) return;
            FlushRenderingCommands();
            RetainedViewport.Reset();
        }

        bool End()
        {
            GEditor->RequestEndPlayMap();
            Advance(99);
            return false;
        }

        FAutomationTestBase* Test;
        FString Slot;
        FString Output;
        TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
        TWeakObjectPtr<AGameplayPlayerController> Controller;
        TSharedPtr<ISlateViewport> RetainedViewport;
        int32 Stage = 0;
        int32 ResizeAttempts = 0;
        int32 WarmFrames = 0;
        uint64 LastResizeFrame = 0;
        uint64 WarmFrame = MAX_uint64;
        float WarmWorldTime = 0.f;
        double Started = 0.0;
        double StageStarted = 0.0;
        bool bCreated = false;
        bool bCapturedChoice = false;
        bool bCapturedShop = false;
        int32 ExpectedEnemies = 0;
        bool bCapturedMap = false;
        bool bCapturedCombat = false;
        bool bCapturedAutoBattle = false;
        bool bResultVisible = false;
        int32 LogPage = 0;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUiLayoutScreenshotReview, "ProjectA.TodoReview.UiLayoutScreens", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FUiLayoutScreenshotReview::RunTest(const FString& Parameters)
{
    const FString Slot = URunStateSubsystem::ResolveCheckpointSlot(FCommandLine::Get());
    const FString Prefix = TEXT("ProjectA_Automation_UiLayout_");
    if (!TestTrue(TEXT("UI layout review requires explicit opt-in, left-monitor rendering and no current PIE."), GEditor && GEngine && !GEditor->PlayWorld && FApp::CanEverRender() && FSlateApplication::IsInitialized() && FParse::Param(FCommandLine::Get(), TEXT("ProjectAUiLayoutReview")) && FParse::Param(FCommandLine::Get(), TEXT("ProjectAReviewLeftMonitor")) && !FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))) return false;
    if (!TestTrue(TEXT("A fresh owned save slot protects existing Runs."), Slot.StartsWith(Prefix) && !UGameplayStatics::DoesSaveGameExist(Slot, 0))) return false;
    FString OutputRoot;
    if (!TodoReviewWindowPlacement::OutputRoot(this, OutputRoot)) return false;
    const FIntPoint Size = UiLayoutScreenshots::ReviewSize();
    const FString Output = OutputRoot / (Size == FIntPoint(1280, 720) ? FString(TEXT("UiLayout")) : FString::Printf(TEXT("UiLayout_%dx%d"), Size.X, Size.Y));
    IFileManager::Get().MakeDirectory(*Output, true);
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/User_JeHoon/LEVEL/Core/MainMenu")));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<UiLayoutScreenshots::FReview>(this, Slot, Output));
    return true;
}

#endif
