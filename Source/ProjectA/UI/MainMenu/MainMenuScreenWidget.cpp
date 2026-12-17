#include "UI/MainMenu/MainMenuScreenWidget.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "UI/MainMenu/EncyclopediaWidget.h"
#include "ProjectA.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Controller/MainMenuPlayerController.h"
#include "UI/MainMenu/MainMenuRootWidget.h"
#include "UI/MainMenu/OptionsWidget.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Engine/GameInstance.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Game/Development/DevelopmentCoopSubsystem.h"
#include "UI/MainMenu/GameModeSelectionWidget.h"
#include "UI/MainMenu/RunSurrenderWidget.h"
#include "UI/Theme/DemonicUITheme.h"
#include "UI/Theme/ProjectATextFit.h"

void UMainMenuScreenWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    if (bCreateLayoutInCode)
    {
        EnsureCodeGeneratedLayout();
    }

    if (Image_Background)
    {
        ConfigureBackgroundImage();
    }

    if (Button_NewGame)
    {
        if (UTextBlock* Label = Cast<UTextBlock>(Button_NewGame->GetContent())) Label->SetText(NSLOCTEXT("MainMenu", "StartGame", "게임 시작"));
        Button_NewGame->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleNewGameClicked);
        Button_NewGame->SetToolTipText(NSLOCTEXT("MainMenu", "NewGameHint", "새 파티와 여정을 만듭니다. 새 싱글플레이 여정을 시작하면 기존 저장을 교체합니다."));
    }

    if (Button_Continue)
    {
        if (UTextBlock* Label = Cast<UTextBlock>(Button_Continue->GetContent())) Label->SetText(NSLOCTEXT("MainMenu", "Continue", "이어하기"));
        Button_Continue->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleContinueClicked);
    }

    EnsureContinueRow();
    EnsureEncyclopediaButton();
    if (Button_Encyclopedia)
    {
        Button_Encyclopedia->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleEncyclopediaClicked);
        if (UTextBlock* Label = Cast<UTextBlock>(Button_Encyclopedia->GetContent())) Label->SetText(NSLOCTEXT("MainMenu", "Encyclopedia", "백과사전"));
    }
    if (Button_Surrender) Button_Surrender->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleSurrenderClicked);

    if (Button_Options)
    {
        if (UTextBlock* Label = Cast<UTextBlock>(Button_Options->GetContent())) Label->SetText(NSLOCTEXT("MainMenu", "Options", "설정"));
        Button_Options->SetToolTipText(NSLOCTEXT("MainMenu", "OptionsHint", "언어·화면 모드·해상도·그래픽 품질을 조정합니다."));
        Button_Options->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleOptionsClicked);
    }

    if (Button_Quit)
    {
        if (UTextBlock* Label = Cast<UTextBlock>(Button_Quit->GetContent())) Label->SetText(NSLOCTEXT("MainMenu", "Quit", "게임 종료"));
        Button_Quit->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleQuitClicked);
    }
    if (WidgetTree && WidgetTree->RootWidget)
    {
        UWidget* PreviousRoot = WidgetTree->RootWidget;
        UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
        WidgetTree->RootWidget = Root;
        UOverlaySlot* PreviousSlot = Root->AddChildToOverlay(PreviousRoot);
        PreviousSlot->SetHorizontalAlignment(HAlign_Fill);
        PreviousSlot->SetVerticalAlignment(VAlign_Fill);
        SaveStatus = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("SaveStatus"));
        SaveStatus->SetAutoWrapText(true);
        SaveStatus->SetWrapTextAt(760.f);
        SaveStatus->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
        SaveStatus->SetJustification(ETextJustify::Center);
        SaveStatus->SetVisibility(ESlateVisibility::HitTestInvisible);
        UOverlaySlot* StatusSlot = Root->AddChildToOverlay(SaveStatus);
        StatusSlot->SetHorizontalAlignment(HAlign_Center);
        StatusSlot->SetVerticalAlignment(VAlign_Bottom);
        StatusSlot->SetPadding(FMargin(24.0f));
        // Extend the existing Designer menu only when an explicitly selected cooperative record is available.
        // 명시적으로 선택한 협동 기록이 있을 때만 기존 Designer 메뉴에 이어가기 영역을 표시합니다.
        ManagedResumePanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ManagedResumePanel"));
        ManagedResumePanel->SetBrushColor(FLinearColor(0.025f, 0.035f, 0.05f, 0.95f));
        ManagedResumePanel->SetPadding(FMargin(20.0f));
        ManagedResumePanel->SetVisibility(ESlateVisibility::Collapsed);
        UOverlaySlot* ResumeSlot = Root->AddChildToOverlay(ManagedResumePanel);
        ResumeSlot->SetHorizontalAlignment(HAlign_Right);
        ResumeSlot->SetVerticalAlignment(VAlign_Center);
        ResumeSlot->SetPadding(FMargin(24.0f));
        USizeBox* ResumeSize = WidgetTree->ConstructWidget<USizeBox>();
        ResumeSize->SetWidthOverride(320.0f);
        ManagedResumePanel->SetContent(ResumeSize);
        UVerticalBox* ResumeContent = WidgetTree->ConstructWidget<UVerticalBox>();
        ResumeSize->SetContent(ResumeContent);
        ManagedResumeText = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_ManagedResume"));
        ManagedResumeText->SetAutoWrapText(true);
        ResumeContent->AddChildToVerticalBox(ManagedResumeText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 16.0f));
        ConvertToSoloButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Button_ConvertToSolo"));
        CreateButtonText(ConvertToSoloButton, NSLOCTEXT("ManagedRunMenu", "Convert", "싱글로 전환하기"));
        ResumeContent->AddChildToVerticalBox(ConvertToSoloButton)->SetPadding(FMargin(0.0f, 4.0f));
        ConvertToSoloButton->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleConvertToSoloClicked);
        ResumeSoloButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Button_ResumeSolo"));
        CreateButtonText(ResumeSoloButton, NSLOCTEXT("ManagedRunMenu", "Resume", "싱글 진행 이어하기"));
        ResumeContent->AddChildToVerticalBox(ResumeSoloButton)->SetPadding(FMargin(0.0f, 4.0f));
        ResumeSoloButton->OnClicked.AddUniqueDynamic(this, &UMainMenuScreenWidget::HandleResumeSoloClicked);
    }
    ApplyDemonicStyle();
}

void UMainMenuScreenWidget::ApplyDemonicStyle()
{
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.ApplyControls(WidgetTree);
    Theme.StyleButton(Button_NewGame, true);
    Theme.StylePanel(ManagedResumePanel);
    Theme.StyleText(Text_Title, true, 32);
    Theme.StyleText(SaveStatus, false, 14);
    if (Button_Surrender)
    {
        UTextBlock* Label = Cast<UTextBlock>(Button_Surrender->GetContent());
        Theme.StyleText(Label, false, 14);
        if (Label)
        {
            Label->SetJustification(ETextJustify::Center);
            // The compact button beside Continue shrinks its label instead of clipping it.
            // 이어하기 옆의 작은 버튼은 라벨을 자르지 않고 축소합니다.
            Label->RemoveFromParent();
            Button_Surrender->SetContent(ProjectATextFit::ShrinkToFit(*WidgetTree, Label));
            if (UButtonSlot* LabelSlot = Cast<UButtonSlot>(Button_Surrender->GetContentSlot())) LabelSlot->SetPadding(FMargin(4.0f, 8.0f));
        }
    }
    UVerticalBox* MenuBox = Button_NewGame ? Cast<UVerticalBox>(Button_NewGame->GetParent()) : nullptr;
    UOverlay* MenuOverlay = MenuBox ? Cast<UOverlay>(MenuBox->GetParent()) : nullptr;
    if (!MenuOverlay) return;
    // Frame the bound menu without replacing its buttons or Blueprint callbacks.
    // 바인딩된 버튼과 Blueprint 콜백을 교체하지 않고 메뉴에 프레임을 추가합니다.
    MenuBox->RemoveFromParent();
    UHorizontalBox* Panels = WidgetTree->ConstructWidget<UHorizontalBox>();
    UScaleBox* Fit = WidgetTree->ConstructWidget<UScaleBox>();
    Fit->SetStretch(EStretch::ScaleToFit);
    Fit->SetStretchDirection(EStretchDirection::DownOnly);
    Fit->SetContent(Panels);
    UOverlaySlot* FrameSlot = MenuOverlay->AddChildToOverlay(Fit);
    FrameSlot->SetHorizontalAlignment(HAlign_Fill);
    FrameSlot->SetVerticalAlignment(VAlign_Fill);
    FrameSlot->SetPadding(FMargin(40.0f, 64.0f));
    USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
    Size->SetWidthOverride(460.0f);
    Panels->AddChildToHorizontalBox(Size)->SetVerticalAlignment(VAlign_Center);
    UBorder* Frame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DemonicMenuFrame"));
    Theme.StylePanel(Frame);
    Frame->SetPadding(FMargin(44.0f, 40.0f));
    Size->SetContent(Frame);
    Frame->SetContent(MenuBox);
    if (ManagedResumePanel)
    {
        // Keep both panels in one layout governed by the global viewport DPI scale.
        // 두 패널을 전역 뷰포트 DPI 배율을 따르는 하나의 레이아웃에 유지합니다.
        ManagedResumePanel->RemoveFromParent();
        UHorizontalBoxSlot* ResumeSlot = Panels->AddChildToHorizontalBox(ManagedResumePanel);
        ResumeSlot->SetVerticalAlignment(VAlign_Center);
        ResumeSlot->SetPadding(FMargin(24.0f, 0.0f, 0.0f, 0.0f));
    }
}

void UMainMenuScreenWidget::NativeOnActivated()
{
    Super::NativeOnActivated();
    URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    Run->OnRunStateChanged.RemoveAll(this);
    Run->OnRunStateChanged.AddUObject(this, &UMainMenuScreenWidget::RefreshResumeActions);
    RefreshResumeActions();
}

void UMainMenuScreenWidget::RefreshSavedActions()
{
    const URunStateSubsystem* Run = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    FText Error;
    const bool bCanContinue = Run && Run->CanContinueStandaloneSavedRun(Error);
    if (Button_Continue)
    {
        Button_Continue->SetIsEnabled(bCanContinue);
        Button_Continue->SetToolTipText(bCanContinue ? NSLOCTEXT("MainMenu", "ContinueHint", "마지막으로 저장된 체크포인트에서 여정을 이어갑니다.") : Error);
    }
    if (Button_Surrender)
    {
        FString Token;
        FText SurrenderError;
        const AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer());
        const bool bCanSurrender = bCanContinue && Controller && Controller->GetSurrenderToken(Token, SurrenderError);
        Button_Surrender->SetIsEnabled(bCanSurrender);
        Button_Surrender->SetToolTipText(bCanSurrender ? NSLOCTEXT("MainMenu", "SurrenderHint", "확인 후 저장된 싱글플레이 여정을 포기합니다.") : SurrenderError.IsEmpty() ? Error : SurrenderError);
    }
    if (SaveStatus)
    {
        SaveStatus->SetText(bCanContinue ? NSLOCTEXT("MainMenuScreen", "Text92BCA7F0", "이어하기: 마지막 체크포인트에서 복원합니다. 새 게임을 시작하면 기존 저장을 교체합니다.") : Error);
        const FText& DevelopmentStatus = GetGameInstance()->GetSubsystem<UDevelopmentCoopSubsystem>()->GetStatus();
        if (!DevelopmentStatus.IsEmpty()) SaveStatus->SetText(DevelopmentStatus);
    }
}

void UMainMenuScreenWidget::NativeOnDeactivated()
{
    if (UGameInstance* Instance = GetGameInstance())
    {
        if (URunStateSubsystem* Run = Instance->GetSubsystem<URunStateSubsystem>()) Run->OnRunStateChanged.RemoveAll(this);
    }
    Super::NativeOnDeactivated();
}

void UMainMenuScreenWidget::RefreshResumeActions()
{
    RefreshSavedActions();
    if (!ManagedResumePanel || !ManagedResumeText || !ConvertToSoloButton || !ResumeSoloButton) return;
    const URunStateSubsystem* Run = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    const bool bSelected = Run && Run->GetManagedResumeTarget().IsValid();
    ManagedResumePanel->SetVisibility(bSelected ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    ConvertToSoloButton->SetIsEnabled(false);
    ResumeSoloButton->SetIsEnabled(false);
    ConvertToSoloButton->SetVisibility(ESlateVisibility::Collapsed);
    ResumeSoloButton->SetVisibility(ESlateVisibility::Collapsed);
    if (!bSelected) return;
    const AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer());
    FManagedRunPreview Preview;
    FText Error;
    if (!Controller || !Controller->GetManagedResumePreview(Preview, Error))
    {
        ManagedResumeText->SetText(Error);
        return;
    }
    if (Preview.Phase == ERunPhase::Complete || Preview.Phase == ERunPhase::Defeat)
    {
        ManagedResumeText->SetText(NSLOCTEXT("ManagedRunMenu", "Finished", "종료된 파티 진행입니다."));
        return;
    }
    if (!Preview.Participation.HumanParticipants.Contains(Run->GetLocalCaller()))
    {
        ManagedResumeText->SetText(NSLOCTEXT("ManagedRunMenu", "AlreadyAI", "본인 캐릭터가 이미 AI로 전환된 진행입니다. 해당 Run에서는 인간 조작으로 복귀할 수 없습니다."));
        return;
    }
    const FRunParticipantData* Participant = Preview.Identity.OriginalParticipants.FindByPredicate([Run](const FRunParticipantData& Entry) { return Entry.AccountId == Run->GetLocalCaller(); });
    if (!Participant) return;
    const bool bConvert = Preview.Participation.HumanParticipants.Num() > 1;
    ManagedResumeText->SetText(FText::Format(bConvert ? NSLOCTEXT("ManagedRunMenu", "ConvertSummary", "파티 저장 · 본인 {0}번\n\n본인이 Host가 되어 이어갑니다. 나머지 캐릭터는 이 Run이 끝날 때까지 AI로 유지되며, 돌아와도 직접 조작할 수 없습니다.") : NSLOCTEXT("ManagedRunMenu", "ResumeSummary", "파티 저장 · 본인 {0}번\n\n본인 캐릭터로 이어갑니다. 나머지 캐릭터는 계속 AI가 조작합니다."), FText::AsNumber(Participant->JoinOrdinal)));
    ConvertToSoloButton->SetVisibility(bConvert ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    ConvertToSoloButton->SetIsEnabled(bConvert);
    ResumeSoloButton->SetVisibility(bConvert ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    ResumeSoloButton->SetIsEnabled(!bConvert);
}

void UMainMenuScreenWidget::EnsureCodeGeneratedLayout()
{
    if (Button_NewGame || Button_Continue || Button_Options || Button_Quit)
    {
        return;
    }

    if (!WidgetTree)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[MainMenuScreenWidget] WidgetTree is not available."));
        return;
    }

    UOverlay* RootOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("CodeGeneratedMainMenuOverlay"));
    Image_Background = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_Background"));
    UVerticalBox* MenuBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("CodeGeneratedMainMenuBox"));

    if (!RootOverlay || !Image_Background || !MenuBox)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[MainMenuScreenWidget] Failed to create menu root layout."));
        return;
    }

    WidgetTree->RootWidget = RootOverlay;
    RootOverlay->SetVisibility(ESlateVisibility::Visible);
    ConfigureBackgroundImage();

    UOverlaySlot* BackgroundSlot = RootOverlay->AddChildToOverlay(Image_Background);

    if (BackgroundSlot)
    {
        BackgroundSlot->SetHorizontalAlignment(HAlign_Fill);
        BackgroundSlot->SetVerticalAlignment(VAlign_Fill);
    }

    UOverlaySlot* MenuBoxSlot = RootOverlay->AddChildToOverlay(MenuBox);

    if (MenuBoxSlot)
    {
        MenuBoxSlot->SetHorizontalAlignment(HAlign_Center);
        MenuBoxSlot->SetVerticalAlignment(VAlign_Center);
    }

    Text_Title = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_Title"));

    if (Text_Title)
    {
        Text_Title->SetText(FText::FromString(TEXT("Auto Squard Fight")));
        UVerticalBoxSlot* TitleSlot = MenuBox->AddChildToVerticalBox(Text_Title);

        if (TitleSlot)
        {
            TitleSlot->SetHorizontalAlignment(HAlign_Center);
            TitleSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 24.0f));
        }
    }

    Button_NewGame = CreateMenuButton(MenuBox, NSLOCTEXT("MainMenu", "StartGame", "게임 시작"));
    Button_Continue = CreateMenuButton(MenuBox, NSLOCTEXT("MainMenu", "Continue", "이어하기"));
    Button_Options = CreateMenuButton(MenuBox, NSLOCTEXT("MainMenu", "Options", "설정"));
    Button_Quit = CreateMenuButton(MenuBox, NSLOCTEXT("MainMenu", "Quit", "게임 종료"));
}

void UMainMenuScreenWidget::EnsureContinueRow()
{
    if (Button_Surrender || !WidgetTree || !Button_Continue) return;
    UVerticalBox* Menu = Cast<UVerticalBox>(Button_Continue->GetParent());
    UVerticalBoxSlot* PreviousSlot = Cast<UVerticalBoxSlot>(Button_Continue->Slot);
    if (!Menu || !PreviousSlot) return;
    const int32 Index = Menu->GetChildIndex(Button_Continue);
    const FMargin RowPadding = PreviousSlot->GetPadding();
    UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ContinueRow"));
    Button_Continue->RemoveFromParent();
    UVerticalBoxSlot* RowSlot = CastChecked<UVerticalBoxSlot>(Menu->InsertChildAt(Index, Row));
    RowSlot->SetPadding(RowPadding);
    RowSlot->SetHorizontalAlignment(HAlign_Fill);
    UHorizontalBoxSlot* ContinueSlot = Row->AddChildToHorizontalBox(Button_Continue);
    ContinueSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    ContinueSlot->SetVerticalAlignment(VAlign_Center);
    USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SurrenderSize"));
    // Wide enough for the button frame plus the full label at the menu font size.
    // 버튼 테두리와 메뉴 글자 크기의 전체 라벨이 들어가는 폭입니다.
    Size->SetWidthOverride(116.0f);
    Size->SetHeightOverride(40.0f);
    UHorizontalBoxSlot* SurrenderSlot = Row->AddChildToHorizontalBox(Size);
    SurrenderSlot->SetPadding(FMargin(8.0f, 0.0f, 0.0f, 0.0f));
    SurrenderSlot->SetVerticalAlignment(VAlign_Center);
    Button_Surrender = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Button_Surrender"));
    Size->SetContent(Button_Surrender);
    CreateButtonText(Button_Surrender, NSLOCTEXT("MainMenu", "Surrender", "항복하기"));
}

void UMainMenuScreenWidget::ConfigureBackgroundImage()
{
    if (!Image_Background)
    {
        return;
    }

    Image_Background->SetVisibility(ESlateVisibility::Visible);
    UDemonicUITheme::Get().StyleBackgroundImage(Image_Background);
}

void UMainMenuScreenWidget::EnsureEncyclopediaButton()
{
    if (Button_Encyclopedia || !WidgetTree || !Button_NewGame) return;
    UVerticalBox* Menu = Cast<UVerticalBox>(Button_NewGame->GetParent());
    if (!Menu) return;
    const int32 Index = Button_Options && Button_Options->GetParent() == Menu ? Menu->GetChildIndex(Button_Options) : Menu->GetChildrenCount();
    Button_Encyclopedia = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Button_Encyclopedia"));
    CreateButtonText(Button_Encyclopedia, NSLOCTEXT("MainMenu", "Encyclopedia", "백과사전"));
    UVerticalBoxSlot* EncyclopediaSlot = CastChecked<UVerticalBoxSlot>(Menu->InsertChildAt(Index, Button_Encyclopedia));
    EncyclopediaSlot->SetHorizontalAlignment(HAlign_Fill);
    EncyclopediaSlot->SetPadding(FMargin(0.0f, 4.0f));
}

void UMainMenuScreenWidget::HandleEncyclopediaClicked()
{
    if (!IsActivated()) return;
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer()))
    {
        if (UMainMenuRootWidget* Root = Controller->GetMainMenuRootWidget()) Root->PushMenuScreen(UEncyclopediaWidget::StaticClass());
    }
}

UButton* UMainMenuScreenWidget::CreateMenuButton(UVerticalBox* ParentBox, const FText& ButtonText)
{
    if (!WidgetTree || !ParentBox)
    {
        return nullptr;
    }

    UButton* NewButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());

    if (!NewButton)
    {
        return nullptr;
    }

    CreateButtonText(NewButton, ButtonText);

    UVerticalBoxSlot* ButtonSlot = ParentBox->AddChildToVerticalBox(NewButton);

    if (ButtonSlot)
    {
        ButtonSlot->SetHorizontalAlignment(HAlign_Fill);
        ButtonSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 4.0f));
    }

    return NewButton;
}

UTextBlock* UMainMenuScreenWidget::CreateButtonText(UButton* ParentButton, const FText& ButtonText)
{
    if (!WidgetTree || !ParentButton)
    {
        return nullptr;
    }

    UTextBlock* ButtonTextBlock = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass());

    if (!ButtonTextBlock)
    {
        return nullptr;
    }

    ButtonTextBlock->SetText(ButtonText);
    ParentButton->AddChild(ButtonTextBlock);
    return ButtonTextBlock;
}

void UMainMenuScreenWidget::HandleNewGameClicked()
{
    RequestNewGame();
}

void UMainMenuScreenWidget::HandleContinueClicked()
{
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer()))
    {
        FText Error;
        if (!Controller->ContinueSavedGame(Error) && SaveStatus)
        {
            SaveStatus->SetText(Error);
        }
    }
}

void UMainMenuScreenWidget::HandleSurrenderClicked()
{
    AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer());
    UMainMenuRootWidget* Root = Controller ? Controller->GetMainMenuRootWidget() : nullptr;
    FString Token;
    FText Error;
    if (!Root || !Controller->GetSurrenderToken(Token, Error))
    {
        RefreshSavedActions();
        if (SaveStatus) SaveStatus->SetText(Error);
        return;
    }
    if (URunSurrenderWidget* Confirmation = Cast<URunSurrenderWidget>(Root->PushModalScreen(URunSurrenderWidget::StaticClass())))
    {
        Confirmation->ConfigureConfirmation(Token);
        Confirmation->OnSurrendered.RemoveAll(this);
        Confirmation->OnSurrendered.AddUObject(this, &UMainMenuScreenWidget::HandleSurrendered);
    }
}

void UMainMenuScreenWidget::HandleSurrendered()
{
    RefreshResumeActions();
    if (SaveStatus) SaveStatus->SetText(NSLOCTEXT("MainMenu", "Surrendered", "현재 여정을 포기했습니다. 게임 시작에서 새 여정을 만들 수 있습니다."));
}

void UMainMenuScreenWidget::HandleConvertToSoloClicked()
{
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer()))
    {
        FText Error;
        if (!Controller->ConvertManagedRunToSolo(Error))
        {
            RefreshResumeActions();
            if (ManagedResumeText) ManagedResumeText->SetText(Error);
        }
    }
}

void UMainMenuScreenWidget::HandleResumeSoloClicked()
{
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer()))
    {
        FText Error;
        if (!Controller->ContinueManagedSoloRun(Error))
        {
            RefreshResumeActions();
            if (ManagedResumeText) ManagedResumeText->SetText(Error);
        }
    }
}

void UMainMenuScreenWidget::HandleOptionsClicked()
{
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer()))
    {
        Controller->GetMainMenuRootWidget()->PushMenuScreen(UOptionsWidget::StaticClass());
    }
}

void UMainMenuScreenWidget::HandleQuitClicked()
{
    RequestQuitGame();
}

void UMainMenuScreenWidget::RequestNewGame()
{
    AMainMenuPlayerController* MainMenuPlayerController = Cast<AMainMenuPlayerController>(GetOwningPlayer());

    if (!MainMenuPlayerController)
    {
        UE_LOG(LogProjectA, Warning, TEXT("RequestNewGame failed because owning player is not AMainMenuPlayerController."));
        return;
    }

    if (UMainMenuRootWidget* Root = MainMenuPlayerController->GetMainMenuRootWidget()) Root->PushMenuScreen(UGameModeSelectionWidget::StaticClass());
}

void UMainMenuScreenWidget::RequestQuitGame()
{
    UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}
