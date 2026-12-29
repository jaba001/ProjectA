#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UI/Gameplay/EncounterResultWidget.h"
#include "UI/Gameplay/GameplayRootWidget.h"
#include "UI/Gameplay/TownChoiceWidget.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownChoiceWidgetTest, "ProjectA.Standalone.TownChoices", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FTownChoiceWidgetTest::RunTest(const FString& Parameters)
{
    APlayerController* Owner = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.WorldType == EWorldType::Game && Context.World()) Owner = Context.World()->GetFirstPlayerController();
    }
    if (!TestTrue(TEXT("마을 선택의 로컬 플레이어"), Owner && Owner->IsLocalController())) return false;
    UClass* ResultClass = LoadClass<UEncounterResultWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_EncounterResultWidget.WBP_EncounterResultWidget_C"));
    UEncounterResultWidget* Result = ResultClass ? CreateWidget<UEncounterResultWidget>(Owner, ResultClass) : nullptr;
    if (!TestNotNull(TEXT("결과창"), Result)) return false;
    UButton* Continue = Cast<UButton>(Result->GetWidgetFromName(TEXT("Button_Continue")));
    UTexture2D* Preview = LoadObject<UTexture2D>(nullptr, TEXT("/Game/User_JeHoon/UI/Loading/Towns/T_Loading_DesertOasis.T_Loading_DesertOasis"));
    if (!TestNotNull(TEXT("기존 계속하기"), Continue) || !TestNotNull(TEXT("마을 전경"), Preview)) return false;

    FGameplayViewState View;
    View.Phase = ERunPhase::Result;
    View.LastResult = ECombatResult::Victory;
    View.bPersonalTown = true;
    Result->SetContinueEnabled(false);
    Result->RefreshResult(View);
    TestTrue(TEXT("일반 참가자의 결과창에는 계속하기 권한 없음"), !Continue->GetIsEnabled() && Continue->GetVisibility() == ESlateVisibility::Visible);
    const TCHAR* Towns[] =
    {
        TEXT("DesertOasis"), TEXT("DwarfMine"), TEXT("PirateHarbor"), TEXT("Witch"), TEXT("Mushroom"), TEXT("SkyIsland"), TEXT("TurtleShell"), TEXT("DragonBones"), TEXT("Atlantis")
    };
    for (const TCHAR* Town : Towns)
    {
        FRunTownChoiceView& Choice = View.TownChoices.AddDefaulted_GetRef();
        Choice.TownTag = FGameplayTag::RequestGameplayTag(FName(*FString::Printf(TEXT("Town.Theme.%s"), Town)));
        Choice.Name = FText::Format(FText::FromString(TEXT("후보 {0}")), View.TownChoices.Num());
        Choice.Preview = Preview;
    }
    UClass* RootClass = LoadClass<UGameplayRootWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_GameplayRootWidget.WBP_GameplayRootWidget_C"));
    UGameplayRootWidget* Root = RootClass ? CreateWidget<UGameplayRootWidget>(Owner, RootClass) : nullptr;
    if (!TestNotNull(TEXT("게임 화면"), Root)) return false;
    const TSharedRef<SWidget> RootWidget = Root->TakeWidget();
    UOverlay* Overlay = Cast<UOverlay>(Root->GetWidgetFromName(TEXT("RootOverlay")));
    UCommonActivatableWidgetStack* Layer = Cast<UCommonActivatableWidgetStack>(Root->GetWidgetFromName(TEXT("TownChoiceLayer")));
    UCommonActivatableWidgetStack* Modal = Cast<UCommonActivatableWidgetStack>(Root->GetWidgetFromName(TEXT("ModalLayer")));
    if (!TestNotNull(TEXT("게임 레이어"), Overlay) || !TestNotNull(TEXT("마을 선택 레이어"), Layer)
        || !TestNotNull(TEXT("결과 레이어"), Modal)) return false;
    TestTrue(TEXT("마을 선택은 HUD 위 최상단"), Overlay->GetChildIndex(Root->GetWidgetFromName(TEXT("GoldPanel"))) != INDEX_NONE && Overlay->GetChildIndex(Layer) == Overlay->GetChildrenCount() - 1);
    FGameplayViewState Empty;
    Empty.Phase = ERunPhase::Result;
    Empty.LastResult = ECombatResult::Victory;
    Root->RefreshFlowView(Empty, true);
    TestTrue(TEXT("전투 결과 레이어"), Modal->GetActiveWidget() && !Layer->IsVisible());
    Root->RefreshFlowView(View, true);
    TestTrue(TEXT("같은 결과 단계에서 마을 선택으로 전환"), Layer->IsVisible() && Layer->GetActiveWidget()
        && !Modal->GetActiveWidget());
    Root->RefreshFlowView(Empty, true);
    TestTrue(TEXT("선택 종료 후 결과 레이어 복원"), Modal->IsVisible() && Modal->GetActiveWidget()
        && !Layer->GetActiveWidget());

    View.TownChoices[0].PreviewFocusX = 0.65f;
    View.TownChoices[8].PreviewFocusX = 0.f;
    Result->RefreshResult(View);
    UTownChoiceWidget* Screen = Cast<UTownChoiceWidget>(Result->GetWidgetFromName(TEXT("TownChoiceScreen")));
    if (!TestNotNull(TEXT("결과창 안의 마을 선택 화면"), Screen)) return false;
    TestTrue(TEXT("선택 중 계속하기 숨김"), Continue->GetVisibility() == ESlateVisibility::Collapsed && Screen->GetVisibility() == ESlateVisibility::SelfHitTestInvisible);
    UHorizontalBox* Cards = Cast<UHorizontalBox>(Screen->GetWidgetFromName(TEXT("TownCards")));
    UHorizontalBox* Thumbnails = Cast<UHorizontalBox>(Screen->GetWidgetFromName(TEXT("Thumbnails")));
    if (!TestNotNull(TEXT("마을 썸네일 목록"), Thumbnails) || !TestEqual(TEXT("항구 후보 전체 표시"), Thumbnails->GetChildrenCount(), 9)) return false;
    const auto CheckThumbnails = [&](int32 PageIndex)
    {
        for (int32 Index = 0; Index < Thumbnails->GetChildrenCount(); ++Index)
        {
            UTownChoiceThumbnail* Item = CastChecked<UTownChoiceThumbnail>(Thumbnails->GetChildAt(Index));
            UBorder* Frame = Cast<UBorder>(Item->GetWidgetFromName(TEXT("CurrentPageFrame")));
            UImage* Image = Cast<UImage>(Item->GetWidgetFromName(TEXT("TownPreview")));
            if (!TestNotNull(TEXT("현재 페이지 테두리"), Frame) || !TestNotNull(TEXT("작은 전경"), Image)) return;
            const ESlateVisibility Expected = Index / 3 == PageIndex ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
            TestTrue(TEXT("현재 페이지 세 곳만 강조"), Frame->GetVisibility() == Expected);
            TestTrue(TEXT("원본 그림 재사용"), Image->GetBrush().GetResourceObject() == Preview);
        }
    };
    const auto Wheel = [&](float Delta)
    {
        const TSet<FKey> Buttons;
        const FPointerEvent Event(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Buttons, EKeys::Invalid, Delta, FModifierKeysState());
        return Screen->NativeOnMouseWheel(FGeometry(), Event).IsEventHandled();
    };
    UButton* Previous = Cast<UButton>(Screen->GetWidgetFromName(TEXT("Button_PreviousTowns")));
    UButton* Next = Cast<UButton>(Screen->GetWidgetFromName(TEXT("Button_NextTowns")));
    if (!TestNotNull(TEXT("이전 페이지"), Previous) || !TestNotNull(TEXT("다음 페이지"), Next)) return false;
    if (!TestNotNull(TEXT("후보 목록"), Cards) || !TestEqual(TEXT("한 화면에 세 곳 표시"), Cards->GetChildrenCount(), 3)) return false;
    const auto CheckCard = [&](int32 Index, int32 Candidate, bool bEnabled)
    {
        UTownChoiceCard* Card = Cast<UTownChoiceCard>(Cards->GetChildAt(Index));
        if (!TestNotNull(TEXT("마을 카드"), Card)) return;
        UButton* Choose = Cast<UButton>(Card->GetWidgetFromName(TEXT("Button_ChooseTown")));
        UImage* Image = Cast<UImage>(Card->GetWidgetFromName(TEXT("TownPreview")));
        if (!TestNotNull(TEXT("마을 선택 버튼"), Choose) || !TestNotNull(TEXT("전경 이미지"), Image)) return;
        TestEqual(TEXT("해당 참가자의 투표 가능 여부"), Choose->GetIsEnabled(), bEnabled);
        TestTrue(TEXT("원본 전경 표시"), Image->GetBrush().GetResourceObject() == Preview);
        const FVector2D BrushSize = Image->GetBrush().GetImageSize();
        TestTrue(TEXT("원본 그림 비율 유지"), BrushSize.X == Preview->GetSizeX() && BrushSize.Y == Preview->GetSizeY());
        const UScaleBox* Portrait = Cast<UScaleBox>(Image->GetParent());
        const UScaleBoxSlot* Alignment = Cast<UScaleBoxSlot>(Image->Slot);
        if (!TestNotNull(TEXT("세로형 전경"), Portrait) || !TestNotNull(TEXT("전경 정렬"), Alignment)) return;
        const UCanvasPanelSlot* Frame = Cast<UCanvasPanelSlot>(Portrait->Slot);
        if (!TestNotNull(TEXT("전경 배치"), Frame)) return;
        const FVector2D Size = Frame->GetSize();
        TestTrue(TEXT("3:4 세로형 프레임"), Size.X > 0 && Size.X * 4 == Size.Y * 3);
        TestTrue(TEXT("가운데 정렬"), Alignment->GetHorizontalAlignment() == HAlign_Center && Alignment->GetVerticalAlignment() == VAlign_Center);
        TestTrue(TEXT("프레임을 채우고 넘치는 부분만 자름"), Portrait->GetStretch() == EStretch::ScaleToFill && Portrait->GetClipping() == EWidgetClipping::ClipToBounds);
        for (const TCHAR* Id : {TEXT("TownDetails"), TEXT("Monsters"), TEXT("Specialties"), TEXT("Encounters")}) TestNull(Id, Card->GetWidgetFromName(FName(Id)));
        const FRunTownChoiceView& Expected = View.TownChoices[Candidate];
        const double Shift = Image->GetRenderTransform().Translation.X;
        const double HalfWidth = BrushSize.Y * 0.375;
        const double Center = FMath::Clamp(BrushSize.X * Expected.PreviewFocusX, HalfWidth, BrushSize.X - HalfWidth);
        TestTrue(TEXT("세로 구도에 마을별 중심점 적용"), FMath::IsNearlyEqual(BrushSize.X * 0.5 - Shift, Center, 0.001));
        const auto CheckText = [&](const TCHAR* Id, const FText& Value)
        {
            UTextBlock* Text = Cast<UTextBlock>(Card->GetWidgetFromName(FName(Id)));
            if (TestNotNull(Id, Text)) TestEqual(Id, Text->GetText().ToString(), Value.ToString());
        };
        CheckText(TEXT("TownName"), Expected.Name);
        CheckText(TEXT("Votes"), View.bPersonalTown ? FText::Format(FText::FromString(TEXT("{0}표")), Expected.Votes) : FText::GetEmpty());
    };
    CheckCard(0, 0, true);
    CheckThumbnails(0);
    TestTrue(TEXT("첫 페이지 위로 휠 입력 소비"), Wheel(1.f));
    const TSet<FKey> Pressed = {EKeys::LeftMouseButton};
    const FPointerEvent HeldWheel(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Pressed, EKeys::Invalid, -1.f, FModifierKeysState());
    TestTrue(TEXT("누른 상태에서 휠을 돌리면 클릭 취소"), Screen->NativeOnMouseWheel(FGeometry(), HeldWheel).ShouldReleaseMouse());
    CheckCard(0, 0, true);
    TestTrue(TEXT("아래로 휠 입력"), Wheel(-1.f));
    CheckCard(0, 3, true);
    CheckThumbnails(1);
    UTownChoiceThumbnail* Last = CastChecked<UTownChoiceThumbnail>(Thumbnails->GetChildAt(8));
    UButton* Browse = Cast<UButton>(Last->GetWidgetFromName(TEXT("Button_BrowseTown")));
    if (!TestNotNull(TEXT("썸네일로 이동"), Browse)) return false;
    Browse->OnClicked.Broadcast();
    CheckCard(2, 8, true);
    CheckThumbnails(2);
    Wheel(-1.f);
    CheckCard(2, 8, true);
    Wheel(1.f);
    Wheel(1.f);
    CheckThumbnails(0);
    View.TownChoices[0].PreviewFocusX = 1.f;
    Result->RefreshResult(View);
    CheckCard(0, 0, true);
    Next->OnClicked.Broadcast();
    Next->OnClicked.Broadcast();
    TestFalse(TEXT("마지막 페이지의 다음 버튼 비활성화"), Next->GetIsEnabled());
    CheckCard(2, 8, true);
    View.TownChoices[8].Votes = 1;
    View.TownChoices[8].bVoted = true;
    Result->RefreshResult(View);
    CheckCard(2, 8, false);
    Previous->OnClicked.Broadcast();
    CheckCard(1, 4, false);
    Result->RefreshResult(Empty);
    Result->RefreshResult(View);
    CheckCard(2, 8, false);
    View.TownChoices.SetNum(3);
    View.bPersonalTown = false;
    Result->RefreshResult(View);
    TestTrue(TEXT("일반 후보는 페이지 이동 없이 세 곳 표시"), Cards->GetChildrenCount() == 3 && Previous->GetVisibility() == ESlateVisibility::Collapsed);
    TestTrue(TEXT("일반 후보는 썸네일 숨김"), Thumbnails->GetVisibility() == ESlateVisibility::Collapsed && Thumbnails->GetChildrenCount() == 0);
    TestFalse(TEXT("한 페이지에서는 휠 입력 통과"), Wheel(-1.f));
    CheckCard(2, 2, true);
    View.TownChoices.SetNum(1);
    Result->RefreshResult(View);
    TestTrue(TEXT("후보 부족 시 한 곳만 표시"), Cards->GetChildrenCount() == 1 && Next->GetVisibility() == ESlateVisibility::Collapsed);
    CheckCard(0, 0, true);
    View.TownChoices.Reset();
    Result->SetContinueEnabled(true);
    Result->RefreshResult(View);
    TestTrue(TEXT("결과창 재사용 시 이전 후보 제거"), Screen->GetVisibility() == ESlateVisibility::Collapsed && Cards->GetChildrenCount() == 0);
    TestTrue(TEXT("기존 계속하기 복원"), Continue->GetVisibility() == ESlateVisibility::Visible && Continue->GetIsEnabled());
    return true;
}

#endif
