#include "UI/Gameplay/GameplayRootWidget.h"
#include "UI/Theme/ProjectUIAudio.h"
#include "UI/Theme/ProjectATextBlock.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "CommonUITypes.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/CircularThrobber.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Controller/GameplayPlayerController.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunStateSubsystem.h"
#include "UI/Combat/CombatHUDWidget.h"
#include "UI/Combat/CombatRoundPlanningWidget.h"
#include "UI/Gameplay/EncounterResultWidget.h"
#include "UI/Gameplay/GoldInterestTooltipWidget.h"
#include "UI/Gameplay/RunMapWidget.h"
#include "UI/Gameplay/RunEncounterWidget.h"
#include "ProjectA.h"
#include "UI/Gameplay/InventoryWidget.h"
#include "UI/Gameplay/TownInnWidget.h"
#include "UI/Gameplay/TownClockWidget.h"
#include "UI/Gameplay/TownEncounterWidget.h"
#include "UI/MainMenu/OptionsWidget.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "Game/Development/DevelopmentCoopLobby.h"
#include "Game/Development/DevelopmentCoopSubsystem.h"
#include "UI/MainMenu/DevelopmentCoopWidget.h"
#include "UI/Theme/DemonicUITheme.h"
#include "Engine/GameInstance.h"
#include "Engine/DataTable.h"
#include "Input/CommonUIInputTypes.h"

namespace
{
    struct FGameplayShortcutAction : public FCommonInputActionDataBase
    {
        FGameplayShortcutAction(const FText& Label, FKey Key)
        {
            DisplayName = Label;
            KeyboardInputTypeInfo.SetKey(Key);
        }
    };
}

void UGameplayRootWidget::RegisterGameplayShortcuts()
{
    // Persistent CommonUI actions also work on menu-only screens where controller keys are blocked.
    // 컨트롤러 키가 차단되는 메뉴 전용 화면에서도 동작하도록 CommonUI 지속 액션을 사용합니다.
    ShortcutActions = NewObject<UDataTable>(this);
    ShortcutActions->RowStruct = FCommonInputActionDataBase::StaticStruct();
    ShortcutActions->AddRow(TEXT("Inventory"), FGameplayShortcutAction(NSLOCTEXT("GameplayShortcuts", "Inventory", "인벤토리"), EKeys::I));
    ShortcutActions->AddRow(TEXT("Settings"), FGameplayShortcutAction(NSLOCTEXT("GameplayShortcuts", "Settings", "설정"), EKeys::Escape));
    ShortcutActions->AddRow(TEXT("SettingsAlternate"), FGameplayShortcutAction(NSLOCTEXT("GameplayShortcuts", "Settings", "설정"), EKeys::O));
    const auto BindShortcut = [this](FName RowName, const FSimpleDelegate& Callback)
    {
        FDataTableRowHandle Action;
        Action.DataTable = ShortcutActions;
        Action.RowName = RowName;
        FBindUIActionArgs Args(Action, false, Callback);
        Args.bIsPersistent = true;
        Args.bConsumeInput = true;
        RegisterUIActionBinding(Args);
    };
    BindShortcut(TEXT("Inventory"), FSimpleDelegate::CreateUObject(this, &UGameplayRootWidget::ToggleInventory));
    BindShortcut(TEXT("Settings"), FSimpleDelegate::CreateUObject(this, &UGameplayRootWidget::ToggleSettings));
    BindShortcut(TEXT("SettingsAlternate"), FSimpleDelegate::CreateUObject(this, &UGameplayRootWidget::ToggleSettings));
}

bool UGameplayRootWidget::IsUtilityMenuOpen() const
{
    return UtilityLayer && UtilityLayer->GetActiveWidget() && UtilityLayer->GetActiveWidget()->IsActivated();
}

void UGameplayRootWidget::HandleUtilityWidgetChanged(UCommonActivatableWidget* ActiveWidget)
{
    const bool bOpen = ActiveWidget != nullptr;
    if (bOpen)
    {
        if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->SetFocusedTownBuilding(nullptr);
    }
    UtilityLayer->SetVisibility(bOpen ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    UWidget* Layers[] = { RunLayer.Get(), CombatLayer.Get(), ModalLayer.Get(), TownChoiceLayer.Get(), DevelopmentLayer.Get(), DevelopmentBar.Get(), CheckpointNotice.Get() };
    for (UWidget* Layer : Layers)
    {
        if (Layer) Layer->SetIsEnabled(!bOpen);
    }
    RefreshGold();
    RefreshTownClock();
    RefreshUtility();
}

void UGameplayRootWidget::RefreshTownClock()
{
    if (!TownClock) return;
    const UCommonActivatableWidget* Utility = UtilityLayer ? UtilityLayer->GetActiveWidget() : nullptr;
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const bool bHeading = CurrentView.Phase == ERunPhase::EncounterChoice && !Utility && !(Controller && Controller->IsVisitingTownInn());
    TownClock->SetPlacement(!Cast<UOptionsWidget>(Utility), bHeading);
}

void UGameplayRootWidget::RefreshUtility()
{
    if (UTownServiceWidget* Service = UtilityLayer ? Cast<UTownServiceWidget>(UtilityLayer->GetActiveWidget()) : nullptr)
    {
        if (bFlowTransition || CurrentView.Phase != ERunPhase::EncounterChoice
            || !CurrentView.EncounterProgress.IsTownVisit()) Service->DeactivateWidget();
        else Service->RefreshService(CurrentView);
        return;
    }
    UInventoryWidget* Inventory = UtilityLayer ? Cast<UInventoryWidget>(UtilityLayer->GetActiveWidget()) : nullptr;
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (Inventory) Inventory->RefreshInventory(CurrentView, Controller ? Controller->GetInventoryCharacterId(CurrentView) : FGuid());
}

void UGameplayRootWidget::RefreshGold()
{
    if (!GoldPanel || !GoldText
        || !RunProgressText) return;
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const FGuid CharacterId = Controller ? Controller->GetInventoryCharacterId(CurrentView) : FGuid();
    const FRunPartyMember* Member = CurrentView.FindCreatedMember(CharacterId);
    const bool bVisible = Member && !bFlowTransition
        && !(UtilityLayer && UtilityLayer->GetActiveWidget())
        && !(ResultWidget && CurrentView.Rating.bSettled)
        && CurrentView.TownChoices.IsEmpty()
        && !CurrentView.bSnapshotPreview
        && CurrentView.Phase != ERunPhase::None && !(DevelopmentWidget && DevelopmentWidget->IsActivated());
    GoldPanel->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    if (!bVisible) return;
    const bool bShowProgress = CurrentView.LivesRemaining >= 0;
    const bool bShowGold = CurrentView.Phase != ERunPhase::Shop || !bShowProgress;
    GoldText->SetVisibility(bShowGold ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (bShowGold)
    {
        GoldText->SetText(FText::Format(FText::FromString(TEXT("보유 골드  {0}G")), Member->Gold));
        UGoldInterestTooltipWidget::Refresh(GoldText, CurrentView, Member);
        // The golden blessing tints the panel, so its uncapped interest is visible at a glance.
        // 황금의 축복을 받으면 한도 없는 이자를 바로 알아보도록 골드 패널을 금빛으로 표시합니다.
        GoldPanel->SetBrushColor(RunTownEffects::Combine(Member->TownGrowth.Effects).bUncappedInterest ? FLinearColor(1.f, 0.72f, 0.2f) : FLinearColor::White);
    }
    RunProgressText->SetVisibility(bShowProgress ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (bShowProgress)
    {
        // Filled hearts for lives left, empty ones for lives spent.
        // 남은 목숨은 채운 하트, 쓴 목숨은 빈 하트로 표시합니다.
        const int32 Spent = FMath::Max(0, CurrentView.MaxLives - CurrentView.LivesRemaining);
        const FText Lives = FText::FromString(FString::ChrN(CurrentView.LivesRemaining, TEXT('♥')) + FString::ChrN(Spent, TEXT('♡')));
        const FText Progress = FText::Format(FText::FromString(TEXT("목숨  {0}     PvP 승리  {1} / {2}")), Lives, FText::AsNumber(CurrentView.PvpWins), FText::AsNumber(CurrentView.PvpWinsTarget));
        RunProgressText->SetText(Progress);
    }
}

bool UGameplayRootWidget::OpenTownService()
{
    if (!UtilityLayer || UtilityLayer->GetActiveWidget()
        || bFlowTransition || CurrentView.Phase != ERunPhase::EncounterChoice
        || !CurrentView.EncounterProgress.IsTownVisit()) return false;
    const auto* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const bool bEncounter = Controller && Controller->IsVisitingTownEncounter();
    const TCHAR* Path = bEncounter ? TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_TownEncounterWidget.WBP_TownEncounterWidget_C") : TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_TownInnWidget.WBP_TownInnWidget_C");
    UClass* ServiceClass = LoadClass<UTownServiceWidget>(nullptr, Path);
    if (!ServiceClass)
    {
        UE_LOG(LogProjectA, Warning, TEXT("마을 시설 화면을 불러오지 못했습니다. %s"), Path);
        return false;
    }
    UtilityLayer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    UTownServiceWidget* Service = UtilityLayer->AddWidget<UTownServiceWidget>(ServiceClass);
    return Service && Service->IsActivated();
}

void UGameplayRootWidget::ToggleInventory()
{
    if (!UtilityLayer || bFlowTransition || !bHasDisplayedPhase || DisplayedPhase == ERunPhase::None || (DevelopmentWidget && DevelopmentWidget->IsActivated())) return;
    UCommonActivatableWidget* Active = UtilityLayer->GetActiveWidget();
    if (Cast<UOptionsWidget>(Active) || Cast<UTownServiceWidget>(Active)) return;
    if (DisplayedPhase == ERunPhase::Shop && RunEncounterWidget)
    {
        if (UInventoryWidget* Inventory = Cast<UInventoryWidget>(Active)) Inventory->DeactivateWidget();
        RunEncounterWidget->FocusInventory();
        return;
    }
    if (UInventoryWidget* Inventory = Cast<UInventoryWidget>(Active))
    {
        Inventory->DeactivateWidget();
        return;
    }
    UClass* InventoryClass = LoadClass<UInventoryWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_InventoryWidget.WBP_InventoryWidget_C"));
    if (!InventoryClass)
    {
        UE_LOG(LogProjectA, Warning, TEXT("WBP_InventoryWidget을 찾지 못했습니다."));
        return;
    }
    UtilityLayer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    // HandleUtilityWidgetChanged populates the inventory when it becomes visible.
    // 가방이 표시되면 HandleUtilityWidgetChanged에서 목록을 채웁니다.
    UtilityLayer->AddWidget<UInventoryWidget>(InventoryClass);
}

void UGameplayRootWidget::ToggleSettings()
{
    if (!UtilityLayer) return;
    if (UTownServiceWidget* Service = Cast<UTownServiceWidget>(UtilityLayer->GetActiveWidget()))
    {
        Service->DeactivateWidget();
        return;
    }
    if (auto* Controller = GetOwningPlayer<AGameplayPlayerController>(); Controller && Controller->IsVisitingTownInn())
    {
        Controller->CloseTownInn();
        return;
    }
    if (UOptionsWidget* Options = Cast<UOptionsWidget>(UtilityLayer->GetActiveWidget()))
    {
        Options->RequestBack();
        return;
    }
    UClass* Screen = UOptionsWidget::LoadScreenClass();
    if (!Screen) return;
    UtilityLayer->ClearWidgets();
    UtilityLayer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    UtilityLayer->AddWidget<UOptionsWidget>(Screen);
}

void UGameplayRootWidget::HandleLeaveDevelopmentCoop()
{
    GetGameInstance()->GetSubsystem<UDevelopmentCoopSubsystem>()->Leave(GetOwningPlayer());
}

void UGameplayRootWidget::RefreshDevelopmentLobby(ADevelopmentCoopLobby* Lobby)
{
    const bool bEnabled = Lobby && UDevelopmentCoopSubsystem::IsAvailable();
    DevelopmentBar->SetVisibility(bEnabled && Lobby->HasStarted() ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (bEnabled) DevelopmentMessage->SetText(Lobby->GetMessage());
    if (bEnabled && !Lobby->HasStarted())
    {
        DevelopmentLayer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        if (!DevelopmentWidget) DevelopmentWidget = DevelopmentLayer->AddWidget<UDevelopmentCoopWidget>(UDevelopmentCoopWidget::StaticClass());
        DevelopmentWidget->RefreshLobby(Lobby);
    }
    else
    {
        if (DevelopmentWidget) DevelopmentWidget->DeactivateWidget();
        DevelopmentWidget = nullptr;
        DevelopmentLayer->SetVisibility(ESlateVisibility::Collapsed);
    }
    RefreshGold();
}

void UGameplayRootWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    // The authored screens and layers live in the Widget Blueprints; every native substitute below must stay visible in the log.
    // 제작된 화면과 레이어는 Widget Blueprint에 있으므로 아래에서 네이티브로 대신할 때는 모두 로그에 드러냅니다.
    if (!RunMapWidgetClass)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[GameplayRootWidget] RunMapWidgetClass is not set on %s; using the native fallback."), *GetClass()->GetName());
        RunMapWidgetClass = URunMapWidget::StaticClass();
    }

    if (!ResultWidgetClass)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[GameplayRootWidget] ResultWidgetClass is not set on %s; using the native fallback."), *GetClass()->GetName());
        ResultWidgetClass = UEncounterResultWidget::StaticClass();
    }

    if (!RunLayer || !CombatLayer || !ModalLayer)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[GameplayRootWidget] %s has no authored layers; building the fallback layout in code."), *GetClass()->GetName());
        UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("RootOverlay"));
        WidgetTree->RootWidget = Root;
        RunLayer = WidgetTree->ConstructWidget<UCommonActivatableWidgetStack>(UCommonActivatableWidgetStack::StaticClass(), TEXT("RunLayer"));
        CombatLayer = WidgetTree->ConstructWidget<UCommonActivatableWidgetStack>(UCommonActivatableWidgetStack::StaticClass(), TEXT("CombatLayer"));
        ModalLayer = WidgetTree->ConstructWidget<UCommonActivatableWidgetStack>(UCommonActivatableWidgetStack::StaticClass(), TEXT("ModalLayer"));
        // Layers are collapsed between phases, which pauses the default fade; instant swaps keep the previous screen from reappearing when a layer is shown again.
        // 레이어는 단계 사이에 접혀 기본 페이드가 멈추므로, 즉시 교체해 레이어가 다시 보일 때 이전 화면이 나타나지 않게 합니다.
        RunLayer->SetTransitionDuration(0.f);
        CombatLayer->SetTransitionDuration(0.f);

        for (UCommonActivatableWidgetStack* Layer : { RunLayer.Get(), CombatLayer.Get(), ModalLayer.Get() })
        {
            UOverlaySlot* LayerSlot = Root->AddChildToOverlay(Layer);
            LayerSlot->SetHorizontalAlignment(HAlign_Fill);
            LayerSlot->SetVerticalAlignment(VAlign_Fill);
        }
    }

    ModalLayer->SetTransitionDuration(0.f);
    if (TownChoiceLayer) TownChoiceLayer->SetTransitionDuration(0.f);
    else UE_LOG(LogProjectA, Warning, TEXT("WBP_GameplayRootWidget에 TownChoiceLayer가 없어 결과창 레이어에 마을 선택을 표시합니다."));

    UWidget* ExistingRoot = WidgetTree->RootWidget;
    ExistingRoot->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    UOverlay* NoticeRoot = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("CheckpointOverlay"));
    WidgetTree->RootWidget = NoticeRoot;
    UOverlaySlot* ContentSlot = NoticeRoot->AddChildToOverlay(ExistingRoot);
    ContentSlot->SetHorizontalAlignment(HAlign_Fill);
    ContentSlot->SetVerticalAlignment(VAlign_Fill);
    if (GoldPanel && GoldText
        && RunProgressText && ShortcutHint)
    {
        UDemonicUITheme::Get().StyleHud(GoldPanel);
        GoldPanel->SetVisibility(ESlateVisibility::Collapsed);
        GoldText->GetParent()->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        ShortcutHint->SetVisibility(ESlateVisibility::HitTestInvisible);
    }
    else UE_LOG(LogProjectA, Warning, TEXT("WBP_GameplayRootWidget의 골드 패널 연결을 확인하세요."));
    PreparationNotice = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PreparationNotice"));
    PreparationNotice->SetPadding(FMargin(16.f, 10.f));
    PreparationNotice->SetVisibility(ESlateVisibility::Collapsed);
    UOverlaySlot* PreparationSlot = NoticeRoot->AddChildToOverlay(PreparationNotice);
    PreparationSlot->SetHorizontalAlignment(HAlign_Right);
    PreparationSlot->SetVerticalAlignment(VAlign_Bottom);
    PreparationSlot->SetPadding(FMargin(24.f));
    UHorizontalBox* PreparationContent = WidgetTree->ConstructWidget<UHorizontalBox>();
    PreparationNotice->SetContent(PreparationContent);
    UCircularThrobber* PreparationSpinner = WidgetTree->ConstructWidget<UCircularThrobber>();
    PreparationSpinner->SetRadius(12.f);
    PreparationContent->AddChildToHorizontalBox(PreparationSpinner)->SetVerticalAlignment(VAlign_Center);
    UTextBlock* PreparationText = WidgetTree->ConstructWidget<UProjectATextBlock>();
    PreparationText->SetText(NSLOCTEXT("ProjectALoading", "Travel", "불러오는 중"));
    UDemonicUITheme::Get().StyleText(PreparationText, false, 18);
    UHorizontalBoxSlot* PreparationTextSlot = PreparationContent->AddChildToHorizontalBox(PreparationText);
    PreparationTextSlot->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
    PreparationTextSlot->SetVerticalAlignment(VAlign_Center);
    CheckpointNotice = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("CheckpointNotice"));
    UOverlaySlot* NoticeSlot = NoticeRoot->AddChildToOverlay(CheckpointNotice);
    NoticeSlot->SetHorizontalAlignment(HAlign_Center);
    NoticeSlot->SetVerticalAlignment(VAlign_Top);
    NoticeSlot->SetPadding(FMargin(24.f, 128.f, 24.f, 0.f));
    CheckpointNotice->SetPadding(FMargin(16.f));
    UVerticalBox* NoticeContent = WidgetTree->ConstructWidget<UVerticalBox>();
    CheckpointNotice->SetContent(NoticeContent);
    CheckpointMessage = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_CheckpointMessage"));
    CheckpointMessage->SetAutoWrapText(true);
    CheckpointMessage->SetWrapTextAt(680.f);
    NoticeContent->AddChildToVerticalBox(CheckpointMessage);
    RetryCheckpointButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Button_RetryCheckpoint"));
    UTextBlock* RetryLabel = WidgetTree->ConstructWidget<UProjectATextBlock>();
    RetryLabel->SetText(NSLOCTEXT("GameplayRoot", "TextB0D2D689", "저장 다시 시도"));
    RetryCheckpointButton->SetContent(RetryLabel);
    RetryCheckpointButton->OnClicked.AddDynamic(this, &UGameplayRootWidget::HandleRetryCheckpoint);
    NoticeContent->AddChildToVerticalBox(RetryCheckpointButton);
    CheckpointNotice->SetVisibility(ESlateVisibility::Collapsed);
    DevelopmentLayer = WidgetTree->ConstructWidget<UCommonActivatableWidgetStack>();
    DevelopmentLayer->SetTransitionDuration(0.f);
    UOverlaySlot* DevelopmentLayerSlot = NoticeRoot->AddChildToOverlay(DevelopmentLayer);
    DevelopmentLayerSlot->SetHorizontalAlignment(HAlign_Fill);
    DevelopmentLayerSlot->SetVerticalAlignment(VAlign_Fill);
    DevelopmentLayer->SetVisibility(ESlateVisibility::Collapsed);
    DevelopmentBar = WidgetTree->ConstructWidget<UBorder>();
    DevelopmentBar->SetPadding(FMargin(8.f));
    UOverlaySlot* DevelopmentSlot = NoticeRoot->AddChildToOverlay(DevelopmentBar);
    DevelopmentSlot->SetHorizontalAlignment(HAlign_Right);
    DevelopmentSlot->SetVerticalAlignment(VAlign_Top);
    UVerticalBox* DevelopmentContent = WidgetTree->ConstructWidget<UVerticalBox>();
    DevelopmentBar->SetContent(DevelopmentContent);
    DevelopmentMessage = WidgetTree->ConstructWidget<UProjectATextBlock>();
    DevelopmentMessage->SetAutoWrapText(true);
    DevelopmentMessage->SetWrapTextAt(280.f);
    DevelopmentContent->AddChildToVerticalBox(DevelopmentMessage);
    UButton* Leave = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Button_LeaveDevelopmentCoop"));
    UTextBlock* LeaveLabel = WidgetTree->ConstructWidget<UProjectATextBlock>();
    LeaveLabel->SetText(NSLOCTEXT("GameplayRoot", "Text2BED3A7F", "개발 협동 나가기 · Host는 방 종료"));
    Leave->SetContent(LeaveLabel);
    Leave->OnClicked.AddDynamic(this, &UGameplayRootWidget::HandleLeaveDevelopmentCoop);
    DevelopmentContent->AddChildToVerticalBox(Leave);
    DevelopmentBar->SetVisibility(ESlateVisibility::Collapsed);
    UtilityLayer = WidgetTree->ConstructWidget<UCommonActivatableWidgetStack>(UCommonActivatableWidgetStack::StaticClass(), TEXT("GameplayUtilityLayer"));
    UtilityLayer->SetTransitionDuration(0.f);
    UtilityLayer->SetVisibility(ESlateVisibility::Collapsed);
    UProjectUIAudio::BindStack(UtilityLayer);
    UtilityLayer->OnDisplayedWidgetChanged().AddUObject(this, &UGameplayRootWidget::HandleUtilityWidgetChanged);
    UOverlaySlot* UtilitySlot = NoticeRoot->AddChildToOverlay(UtilityLayer);
    UtilitySlot->SetHorizontalAlignment(HAlign_Fill);
    UtilitySlot->SetVerticalAlignment(VAlign_Fill);
    // The clock stays above the inventory and town services, where the stay keeps running.
    // 체류 시간이 계속 흐르는 가방과 마을 시설 화면 위에도 시계를 표시합니다.
    if (UClass* ClockClass = LoadClass<UTownClockWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_TownClockWidget.WBP_TownClockWidget_C")))
    {
        TownClock = CreateWidget<UTownClockWidget>(this, ClockClass);
        UOverlaySlot* ClockSlot = NoticeRoot->AddChildToOverlay(TownClock);
        ClockSlot->SetHorizontalAlignment(HAlign_Fill);
        ClockSlot->SetVerticalAlignment(VAlign_Fill);
    }
    else UE_LOG(LogProjectA, Warning, TEXT("WBP_TownClockWidget을 찾지 못했습니다."));
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.ApplyControls(WidgetTree);
    Theme.StyleHud(CheckpointNotice);
    Theme.StyleHud(DevelopmentBar);
    Theme.StyleHud(PreparationNotice);

    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    WidgetTree->RootWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    RegisterGameplayShortcuts();
}

void UGameplayRootWidget::HandleRetryCheckpoint()
{
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>())
    {
        Controller->RequestRetryCombatCheckpoint();
    }
}

void UGameplayRootWidget::RefreshFlowView(const FGameplayViewState& View, bool bAllowRunCommands, bool bCanRetryCheckpoint, bool bWorldPresentation, bool bPresentationTransition)
{
    // A vote can start or finish without leaving the result phase.
    // 결과 단계가 유지되는 동안에도 마을 투표가 시작되거나 끝날 수 있습니다.
    const bool bChoiceChanged = CurrentView.TownChoices.IsEmpty() != View.TownChoices.IsEmpty();
    CurrentView = View;
    bFlowTransition = bPresentationTransition || View.Phase == ERunPhase::Preparing;
    const ERunPhase Phase = View.Phase == ERunPhase::Combat && bPresentationTransition ? ERunPhase::Preparing : View.Phase;
    const bool bLoading = (View.Phase == ERunPhase::Preparing && View.FlowMessage.IsEmpty() && !bCanRetryCheckpoint) || (View.Phase == ERunPhase::Combat && bPresentationTransition);
    PreparationNotice->SetVisibility(bLoading ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (UtilityLayer && View.bTownPaused) UtilityLayer->ClearWidgets();
    else if (bFlowTransition
        && UtilityLayer
        && Cast<UInventoryWidget>(UtilityLayer->GetActiveWidget())) UtilityLayer->ClearWidgets();
    if (UtilityLayer && Phase == ERunPhase::Shop)
    {
        if (UInventoryWidget* Inventory = Cast<UInventoryWidget>(UtilityLayer->GetActiveWidget())) Inventory->DeactivateWidget();
    }
    const bool bShowNotice = (Phase == ERunPhase::Combat && !View.FlowMessage.IsEmpty())
        || bCanRetryCheckpoint;
    if (bShowNotice && !CheckpointNotice->IsVisible()) UProjectUIAudio::Play(this, bCanRetryCheckpoint ? EProjectUISound::Error : EProjectUISound::Notice);
    CheckpointNotice->SetVisibility(bShowNotice ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    CheckpointMessage->SetText(View.FlowMessage);
    RetryCheckpointButton->SetVisibility(bCanRetryCheckpoint ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);

    const bool bPhaseChanged = !bHasDisplayedPhase || DisplayedPhase != Phase;
    if (bPhaseChanged || bChoiceChanged)
    {
        if (bPhaseChanged)
        {
            if (Phase == ERunPhase::Combat) UProjectUIAudio::Play(this, EProjectUISound::Battle);
            else if (Phase == ERunPhase::Shop) UProjectUIAudio::Play(this, EProjectUISound::Open);
            else if (DisplayedPhase == ERunPhase::Shop && Phase == ERunPhase::EncounterChoice) UProjectUIAudio::Play(this, EProjectUISound::Close);
            else if ((Phase == ERunPhase::Result || Phase == ERunPhase::Defeat)
                && View.TownChoices.IsEmpty())
            {
                if (View.bRevived || View.LastResult == ECombatResult::Defeat) UProjectUIAudio::Play(this, EProjectUISound::Defeat);
                else if (View.LastResult == ECombatResult::Victory) UProjectUIAudio::Play(this, EProjectUISound::Victory);
            }
        }
        bHasDisplayedPhase = true;
        DisplayedPhase = Phase;
        RunLayer->ClearWidgets();
        CombatLayer->ClearWidgets();
        ModalLayer->ClearWidgets();
        if (TownChoiceLayer)
        {
            TownChoiceLayer->ClearWidgets();
            TownChoiceLayer->SetVisibility(ESlateVisibility::Collapsed);
        }
        RunMapWidget = nullptr;
        ResultWidget = nullptr;
        RunEncounterWidget = nullptr;
        RunLayer->SetVisibility(ESlateVisibility::Collapsed);
        CombatLayer->SetVisibility(ESlateVisibility::Collapsed);
        ModalLayer->SetVisibility(ESlateVisibility::Collapsed);

        if (Phase == ERunPhase::Combat)
        {
            CombatLayer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            CombatLayer->AddWidget<UCombatRoundPlanningWidget>(UCombatRoundPlanningWidget::StaticClass());
        }
        else if (Phase == ERunPhase::Result || Phase == ERunPhase::Defeat)
        {
            UCommonActivatableWidgetStack* Layer = !View.TownChoices.IsEmpty() && TownChoiceLayer ? TownChoiceLayer.Get() : ModalLayer.Get();
            Layer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            ResultWidget = Cast<UEncounterResultWidget>(Layer->AddWidget(ResultWidgetClass));
        }
        else if (Phase == ERunPhase::EncounterChoice || Phase == ERunPhase::Shop)
        {
            RunLayer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            UClass* EncounterClass = LoadClass<URunEncounterWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_RunEncounterWidget.WBP_RunEncounterWidget_C"));
            if (EncounterClass) RunEncounterWidget = RunLayer->AddWidget<URunEncounterWidget>(EncounterClass);
            else UE_LOG(LogProjectA, Warning, TEXT("WBP_RunEncounterWidget을 찾지 못했습니다."));
        }
        else
        {
            RunLayer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            RunMapWidget = Cast<URunMapWidget>(RunLayer->AddWidget(RunMapWidgetClass));
        }
    }

    if (RunMapWidget)
    {
        RunMapWidget->RefreshRunMapView(View, bAllowRunCommands, bWorldPresentation);
        RunMapWidget->SetIsEnabled(Phase != ERunPhase::Preparing && !bPresentationTransition);
    }

    if (RunEncounterWidget)
    {
        RunEncounterWidget->RefreshEncounter(View, bAllowRunCommands, bWorldPresentation);
        RunEncounterWidget->SetIsEnabled(!bPresentationTransition);
    }
    auto* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const bool bAtInn = Controller && Controller->IsVisitingTownInn();
    if (RunMapWidget || RunEncounterWidget) RunLayer->SetVisibility(bPresentationTransition || bAtInn ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);

    if (ResultWidget)
    {
        ResultWidget->SetContinueEnabled(bAllowRunCommands);
        ResultWidget->RefreshResult(View);
    }
    const bool bShowInn = bAtInn && !bFlowTransition;
    if (bShowInn && !Cast<UTownServiceWidget>(UtilityLayer->GetActiveWidget()))
    {
        if (!OpenTownService()) Controller->CloseTownInn();
    }
    else RefreshUtility();
    RefreshGold();
    RefreshTownClock();
}
