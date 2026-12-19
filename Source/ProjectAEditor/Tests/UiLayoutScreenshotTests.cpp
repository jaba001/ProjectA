#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Controller/GameplayPlayerController.h"
#include "Controller/MainMenuPlayerController.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/GameState/GameplayViewTypes.h"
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
                if (FParse::Param(FCommandLine::Get(), TEXT("ProjectARatingReview")))
                {
                    UClass* Class = LoadClass<UEncounterResultWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_EncounterResultWidget.WBP_EncounterResultWidget_C"));
                    UEncounterResultWidget* Result = Class ? CreateWidget<UEncounterResultWidget>(World->GetFirstPlayerController(), Class) : nullptr;
                    if (!Check(Result != nullptr, TEXT("정산 결과 위젯을 불러온다"))) return End();
                    Result->AddToViewport(1000);
                    Result->ActivateWidget();
                    Advance(10);
                    return false;
                }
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
            if (Stage >= 10) return ReviewRating(World);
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
        // Exercise the real result screen without changing a profile or playing twenty fights per capture.
        // 프로필을 바꾸거나 캡처마다 스무 번 싸우지 않고 실제 결과 화면을 검증합니다.
        bool ReviewRating(UWorld* World)
        {
            struct FCase
            {
                int32 Before;
                int32 Delta;
                int32 Wins;
                int32 Losses;
                const TCHAR* Shot;
            };
            static const FCase Cases[] =
            {
                {1388, 160, 10, 0, TEXT("Promotion")},
                {1512, -32, 0, 2, TEXT("Demotion")},
                {1000, 0, 0, 2, TEXT("Floor")},
                {1040, 32, 3, 1, TEXT("GainAfterWipe")},
                {2100, 160, 10, 0, TEXT("Silver")},
                {2450, 160, 10, 0, TEXT("Gold")},
                {3188, 160, 10, 0, TEXT("Platinum")},
                {3599, 160, 10, 0, TEXT("Diamond")},
                {3960, 160, 10, 0, TEXT("Legend")}
            };
            UEncounterResultWidget* Result = Screen<UEncounterResultWidget>(World);
            if (!Check(Result != nullptr, TEXT("결과창이 활성화되어 있다"))) return End();
            const int32 CaseIndex = Stage - 10;
            if (CaseIndex == UE_ARRAY_COUNT(Cases))
            {
                if (WarmFrames == 0)
                {
                    FGameplayViewState Revived;
                    Revived.Phase = ERunPhase::Result;
                    Revived.LastResult = ECombatResult::Victory;
                    Revived.bRevived = true;
                    Revived.CompletedNodes = {TEXT("TargetCombat_01"), TEXT("TargetCombat_02")};
                    Revived.LivesRemaining = 1;
                    Revived.FlowMessage = FText::FromString(TEXT("진행을 저장하지 못했습니다. 이전 확정 저장을 유지합니다."));
                    Result->RefreshResult(Revived);
                }
                if (!Warm(World, 3, 0.3f)) return false;
                const UTextBlock* Summary = Cast<UTextBlock>(Result->GetWidgetFromName(TEXT("Text_Result")));
                if (!Check(Summary && RunEncounterPIE::IsWidgetVisible(Summary), TEXT("부활 결과 안내가 보인다"))) return End();
                Check(Summary->GetText().ToString().Contains(TEXT("저장하지 못했습니다")), TEXT("부활 후 저장 실패를 표시한다"));
                const FVector2D Size = Summary->GetCachedGeometry().GetLocalSize();
                Check(Size.X > Size.Y, TEXT("짧은 정산 제목에서 긴 부활 안내로 바꿔도 본문이 좁은 세로 열로 접히지 않는다"));
                Capture(World, TEXT("RevivalSaveError"));
                return End();
            }
            const FCase& Example = Cases[CaseIndex];
            FGameplayViewState View;
            const bool bWon = Example.Wins == FRunTargetState::PvpWinGoal;
            View.Phase = bWon ? ERunPhase::Result : ERunPhase::Defeat;
            View.LastResult = bWon ? ECombatResult::Victory : ECombatResult::Defeat;
            View.PvpWins = Example.Wins;
            View.CombatReport.Units.AddDefaulted();
            View.Rating.bRated = View.Rating.bSettled = true;
            View.Rating.Before = Example.Before;
            View.Rating.Delta = Example.Delta;
            View.Rating.PvpLosses = Example.Losses;
            UTextBlock* Score = Cast<UTextBlock>(Result->GetWidgetFromName(TEXT("RatingScore")));
            UTextBlock* Rank = Cast<UTextBlock>(Result->GetWidgetFromName(TEXT("RatingRank")));
            if (!Check(Score && Rank, TEXT("평점과 계급 표시가 있다"))) return End();
            if (WarmFrames == 0)
            {
                Result->RefreshResult(View);
                Check(Score->GetText().EqualTo(FText::AsNumber(Example.Before)), TEXT("정산 전 평점에서 시작한다"));
            }
            if (Stage <= 11 && WarmFrames % 2 == 1
                && FParse::Param(FCommandLine::Get(), TEXT("ProjectARatingFrames")))
            {
                if (!Capture(World, FString::Printf(TEXT("%s_%03d"), Example.Shot, WarmFrames / 2))) return End();
            }
            if (!Warm(World, 3, 0.7f)) return false;
            const int32 After = Example.Before + Example.Delta;
            if (!bCapturedCount && Stage == 10)
            {
                const FText Middle = Score->GetText();
                Check(!Middle.EqualTo(FText::AsNumber(Example.Before)) && !Middle.EqualTo(FText::AsNumber(After)), TEXT("중간 평점을 표시한다"));
                Result->RefreshResult(View);
                Check(Score->GetText().EqualTo(Middle), TEXT("갱신해도 연출이 다시 시작하지 않는다"));
                if (!Capture(World, TEXT("Counting"))) return End();
                bCapturedCount = true;
            }
            if (!Warm(World, 8, 2.6f)) return false;
            const FPlayerRatingRules& Rules = GetDefault<UProjectAPlayerRatingSettings>()->Rules;
            Check(Score->GetText().EqualTo(FText::AsNumber(After)), TEXT("실제 정산 점수에 멈춘다"));
            Check(Rank->GetText().EqualTo(Rules.GetRankText(After)), TEXT("정산 후 등급이 일치한다"));
            const UTextBlock* Change = Cast<UTextBlock>(Result->GetWidgetFromName(TEXT("RatingChange")));
            const UTextBlock* Promotion = Cast<UTextBlock>(Result->GetWidgetFromName(TEXT("RatingPromotion")));
            const UTextBlock* Goal = Cast<UTextBlock>(Result->GetWidgetFromName(TEXT("RatingGoal")));
            if (!Check(Change && Promotion && Goal, TEXT("변동량과 승급 안내가 있다"))) return End();
            const FString Expected = Example.Delta == 0 ? TEXT("±0") : FString::Printf(TEXT("%+d"), Example.Delta);
            Check(Change->GetText().ToString() == Expected, TEXT("전투 승패와 무관하게 정산 증감량을 표시한다"));
            const FPlayerRank FinalRank = Rules.GetRank(After);
            const UWidgetSwitcher* Emblem = Cast<UWidgetSwitcher>(Result->GetWidgetFromName(TEXT("RatingEmblem")));
            const UHorizontalBox* Stars = Cast<UHorizontalBox>(Result->GetWidgetFromName(TEXT("RatingStars")));
            if (!Check(Emblem && Stars, TEXT("계급 문장과 등급 별이 있다"))) return End();
            Check(Emblem->GetActiveWidgetIndex() == FinalRank.TierIndex, TEXT("정산 후 계급에 맞는 문장을 선택한다"));
            const UImage* Shield = Cast<UImage>(Emblem->GetActiveWidget());
            if (!Check(Shield && Shield->GetBrush().GetResourceObject(), TEXT("선택한 문장에 텍스처가 있다"))) return End();
            const FBox2f Region = Shield->GetBrush().GetUVRegion();
            const FVector2f Center((FinalRank.TierIndex % 4 + 0.5f) / 4.f, (FinalRank.TierIndex / 4 + 0.5f) / 2.f);
            Check(Region.bIsValid && Region.IsInside(Center), TEXT("계급 아틀라스에서 해당 칸을 사용한다"));
            Check(RunEncounterPIE::IsWidgetVisible(Stars) == (FinalRank.Division > 0), TEXT("세부 등급이 있는 계급에만 별을 표시한다"));
            if (FinalRank.Division > 0)
            {
                int32 Lit = 0;
                for (const UWidget* Star : Stars->GetAllChildren()) if (Star->GetRenderOpacity() > 0.5f) ++Lit;
                Check(Lit == Rules.DivisionCount - FinalRank.Division + 1, TEXT("등급에 맞는 수의 별을 밝힌다"));
            }
            const bool bRankChanged = FinalRank.MinRating != Rules.GetRank(Example.Before).MinRating;
            Check(RunEncounterPIE::IsWidgetVisible(Promotion) == bRankChanged, TEXT("등급 변경 시에만 승급 또는 강등을 표시한다"));
            if (bRankChanged) Check(Promotion->GetText().ToString() == (Example.Delta > 0 ? TEXT("승급") : TEXT("강등")), TEXT("등급 변경 방향이 일치한다"));
            if (FinalRank.NextRating == INDEX_NONE) Check(Goal->GetText().ToString() == TEXT("최고 계급"), TEXT("최고 계급에서 추가 승급 목표가 없다"));
            Check(RunEncounterPIE::IsWidgetVisible(Result->GetWidgetFromName(bWon ? TEXT("Button_Continue") : TEXT("Button_MainMenu"))), TEXT("결과에 맞는 진행 버튼을 표시한다"));
            if (!Capture(World, Example.Shot)) return End();
            if (!Click(Result, TEXT("Button_ShowCombatLog")) || !Click(Result, TEXT("Button_CloseCombatLog"))) return End();
            Result->RefreshResult(View);
            Check(Score->GetText().EqualTo(FText::AsNumber(After)), TEXT("전투 기록을 닫아도 정산 점수가 유지된다"));
            View.Rating.bSettled = false;
            Result->RefreshResult(View);
            Check(!RunEncounterPIE::IsWidgetVisible(Score), TEXT("정산 전 화면에 이전 점수가 남지 않는다"));
            Advance(Stage + 1);
            return false;
        }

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
        bool bCapturedCount = false;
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
