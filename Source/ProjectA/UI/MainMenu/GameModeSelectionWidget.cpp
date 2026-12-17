#include "UI/MainMenu/GameModeSelectionWidget.h"
#include "UI/Theme/ProjectATextBlock.h"

#include "Blueprint/WidgetTree.h"
#include "CommonInputModeTypes.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Controller/MainMenuPlayerController.h"
#include "Engine/GameInstance.h"
#include "Game/Development/DevelopmentCoopSubsystem.h"
#include "Game/Online/SteamDevelopmentSubsystem.h"
#include "UI/MainMenu/DevelopmentCoopWidget.h"
#include "UI/MainMenu/MainMenuRootWidget.h"
#include "UI/Theme/DemonicUITheme.h"

UGameModeSelectionWidget::UGameModeSelectionWidget()
{
    bIsBackHandler = true;
    bAutoRestoreFocus = true;
}

TOptional<FUIInputConfig> UGameModeSelectionWidget::GetDesiredInputConfig() const
{
    return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, false);
}

UButton* UGameModeSelectionWidget::AddButton(UVerticalBox* Parent, FName Name, const FText& Text)
{
    UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
    UTextBlock* Label = WidgetTree->ConstructWidget<UProjectATextBlock>();
    Label->SetText(Text);
    Label->SetJustification(ETextJustify::Center);
    Label->SetAutoWrapText(true);
    Label->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
    CastChecked<UButtonSlot>(Button->AddChild(Label))->SetPadding(FMargin(24.0f, 16.0f));
    Parent->AddChildToVerticalBox(Button)->SetPadding(FMargin(0.0f, 6.0f));
    return Button;
}

void UGameModeSelectionWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
    WidgetTree->RootWidget = Root;
    UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
    Theme.StyleMenuBackdrop(WidgetTree, Background);
    UOverlaySlot* BackgroundSlot = Root->AddChildToOverlay(Background);
    BackgroundSlot->SetHorizontalAlignment(HAlign_Fill);
    BackgroundSlot->SetVerticalAlignment(VAlign_Fill);

    USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
    Size->SetWidthOverride(620.0f);
    UScaleBox* Fit = WidgetTree->ConstructWidget<UScaleBox>();
    Fit->SetStretch(EStretch::ScaleToFit);
    Fit->SetStretchDirection(EStretchDirection::DownOnly);
    Fit->SetContent(Size);
    UOverlaySlot* ContentSlot = Root->AddChildToOverlay(Fit);
    ContentSlot->SetHorizontalAlignment(HAlign_Fill);
    ContentSlot->SetVerticalAlignment(VAlign_Fill);
    ContentSlot->SetPadding(FMargin(24.0f));
    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>();
    Theme.StylePanel(Panel);
    Panel->SetPadding(FMargin(40.0f));
    Size->SetContent(Panel);
    UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
    Panel->SetContent(Content);

    UTextBlock* Title = WidgetTree->ConstructWidget<UProjectATextBlock>();
    Title->SetText(NSLOCTEXT("GameModeSelection", "Title", "게임 모드 선택"));
    Title->SetJustification(ETextJustify::Center);
    Content->AddChildToVerticalBox(Title)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 24.0f));
    SinglePlayerButton = AddButton(Content, TEXT("Button_SinglePlayer"), NSLOCTEXT("GameModeSelection", "SinglePlayer", "싱글플레이"));
    SinglePlayerButton->OnClicked.AddUniqueDynamic(this, &UGameModeSelectionWidget::HandleSinglePlayer);
    UTextBlock* SinglePlayerNotice = WidgetTree->ConstructWidget<UProjectATextBlock>();
    SinglePlayerNotice->SetText(NSLOCTEXT("GameModeSelection", "SinglePlayerControlNotice", "직접 조작할 캐릭터 1명을 선택합니다.\n함께 만든 나머지 동료는 AI가 조작합니다."));
    SinglePlayerNotice->SetAutoWrapText(true);
    SinglePlayerNotice->SetJustification(ETextJustify::Center);
    Content->AddChildToVerticalBox(SinglePlayerNotice)->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 16.0f));

    MultiplayerButton = AddButton(Content, TEXT("Button_Multiplayer"), NSLOCTEXT("GameModeSelection", "Multiplayer", "멀티플레이"));
    MultiplayerButton->OnClicked.AddUniqueDynamic(this, &UGameModeSelectionWidget::HandleMultiplayer);
    MultiplayerNotice = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_MultiplayerAvailability"));
    MultiplayerNotice->SetAutoWrapText(true);
    MultiplayerNotice->SetJustification(ETextJustify::Center);
    Content->AddChildToVerticalBox(MultiplayerNotice)->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 20.0f));
    Theme.AddDivider(WidgetTree, Content);
    BackButton = AddButton(Content, TEXT("Button_GameModeBack"), NSLOCTEXT("GameModeSelection", "Back", "뒤로가기"));
    BackButton->OnClicked.AddUniqueDynamic(this, &UGameModeSelectionWidget::HandleBack);

    Theme.ApplyControls(WidgetTree);
    Theme.StyleText(Title, true, 30);
    Theme.StyleText(SinglePlayerNotice, false, 16);
    Theme.StyleText(MultiplayerNotice, false, 16);
    Theme.StyleButton(SinglePlayerButton, true);
    RefreshAvailability();
}

void UGameModeSelectionWidget::NativeOnActivated()
{
    Super::NativeOnActivated();
    RefreshAvailability();
}

void UGameModeSelectionWidget::RefreshAvailability()
{
    const AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer());
    const bool bHasMenu = Controller && Controller->GetMainMenuRootWidget();
    const UDevelopmentCoopSubsystem* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDevelopmentCoopSubsystem>() : nullptr;
    const bool bMultiplayerAvailable = bHasMenu && UDevelopmentCoopSubsystem::IsAvailable() && Session && Controller->IsLocalController() && Controller->GetNetMode() == NM_Standalone;
    SinglePlayerButton->SetIsEnabled(bHasMenu);
    MultiplayerButton->SetIsEnabled(bMultiplayerAvailable);
    // Steam 480 prototype runs send Multiplayer to the Steam probe screen, so do not claim Steam is unsupported there.
    // Steam 480 프로토타입 실행에서는 멀티플레이가 Steam 확인 화면으로 이어지므로 Steam 미지원 안내를 표시하지 않습니다.
    const FText AvailableNotice = USteamDevelopmentSubsystem::IsRequested() ? NSLOCTEXT("GameModeSelection", "MultiplayerSteamProbeNotice", "Steam 480 개발 연결을 확인합니다.\n친구 전용 Steam 연결과 서버 인증만 확인하며 게임 Run은 연결하지 않습니다.") : NSLOCTEXT("GameModeSelection", "MultiplayerNotice", "같은 PC 또는 LAN에서 2~4명이 함께 플레이합니다.\nSteam 연결은 아직 지원하지 않습니다.");
    MultiplayerNotice->SetText(bMultiplayerAvailable ? AvailableNotice : NSLOCTEXT("GameModeSelection", "MultiplayerUnavailable", "현재 환경에서는 멀티플레이를 이용할 수 없습니다.\n같은 PC 또는 LAN의 2~4인 방을 지원하며, Steam 연결은 아직 지원하지 않습니다."));
}

UWidget* UGameModeSelectionWidget::NativeGetDesiredFocusTarget() const
{
    if (SinglePlayerButton && SinglePlayerButton->GetIsEnabled()) return SinglePlayerButton;
    return BackButton;
}

bool UGameModeSelectionWidget::NativeOnHandleBackAction()
{
    HandleBack();
    return true;
}

void UGameModeSelectionWidget::HandleSinglePlayer()
{
    if (!IsActivated()) return;
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer())) Controller->ShowCharacterCreationScreen();
}

void UGameModeSelectionWidget::HandleMultiplayer()
{
    if (!IsActivated()) return;
    RefreshAvailability();
    if (!MultiplayerButton->GetIsEnabled()) return;
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer()))
    {
        if (UMainMenuRootWidget* Root = Controller->GetMainMenuRootWidget()) Root->PushMenuScreen(UDevelopmentCoopWidget::StaticClass());
    }
}

void UGameModeSelectionWidget::HandleBack()
{
    if (!IsActivated()) return;
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer()))
    {
        if (UMainMenuRootWidget* Root = Controller->GetMainMenuRootWidget())
        {
            Root->ClearMenuStack();
            return;
        }
    }
    DeactivateWidget();
}
