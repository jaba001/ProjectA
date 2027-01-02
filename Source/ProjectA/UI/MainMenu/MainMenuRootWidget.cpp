#include "UI/MainMenu/MainMenuRootWidget.h"
#include "UI/Theme/ProjectUIAudio.h"
#include "ProjectA.h"

#include "Blueprint/WidgetTree.h"
#include "CommonActivatableWidget.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

void UMainMenuRootWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    EnsureCodeGeneratedRootLayout();
    ApplyInstantTransitions();
    UProjectUIAudio::BindStack(MenuStack);
    UProjectUIAudio::BindStack(ModalStack);
    // Keep the first menu hidden exactly while a menu flow screen is displayed.
    // 메뉴 흐름 화면이 표시되는 동안에만 첫 메뉴를 숨긴 상태로 유지합니다.
    if (MenuStack)
    {
        MenuStack->OnDisplayedWidgetChanged().AddUObject(this, &UMainMenuRootWidget::HandleMenuStackDisplayedWidgetChanged);
    }
    ApplyMainStackVisibility();
}

void UMainMenuRootWidget::EnsureCodeGeneratedRootLayout()
{
    if (MainStack && MenuStack && ModalStack)
    {
        return;
    }

    if (!bCreateStacksInCode)
    {
        return;
    }

    if (!WidgetTree)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[MainMenuRootWidget] WidgetTree is not available."));
        return;
    }

    UOverlay* RootOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("CodeGeneratedRootOverlay"));

    if (!RootOverlay)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[MainMenuRootWidget] Failed to create root overlay."));
        return;
    }

    MainStack = WidgetTree->ConstructWidget<UCommonActivatableWidgetStack>(UCommonActivatableWidgetStack::StaticClass(), TEXT("MainStack"));
    MenuStack = WidgetTree->ConstructWidget<UCommonActivatableWidgetStack>(UCommonActivatableWidgetStack::StaticClass(), TEXT("MenuStack"));
    ModalStack = WidgetTree->ConstructWidget<UCommonActivatableWidgetStack>(UCommonActivatableWidgetStack::StaticClass(), TEXT("ModalStack"));

    if (!MainStack || !MenuStack || !ModalStack)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[MainMenuRootWidget] Failed to create CommonUI stacks."));
        return;
    }

    WidgetTree->RootWidget = RootOverlay;

    UOverlaySlot* MainStackSlot = RootOverlay->AddChildToOverlay(MainStack);
    UOverlaySlot* MenuStackSlot = RootOverlay->AddChildToOverlay(MenuStack);
    UOverlaySlot* ModalStackSlot = RootOverlay->AddChildToOverlay(ModalStack);

    if (MainStackSlot)
    {
        MainStackSlot->SetHorizontalAlignment(HAlign_Fill);
        MainStackSlot->SetVerticalAlignment(VAlign_Fill);
    }

    if (MenuStackSlot)
    {
        MenuStackSlot->SetHorizontalAlignment(HAlign_Fill);
        MenuStackSlot->SetVerticalAlignment(VAlign_Fill);
    }

    if (ModalStackSlot)
    {
        ModalStackSlot->SetHorizontalAlignment(HAlign_Fill);
        ModalStackSlot->SetVerticalAlignment(VAlign_Fill);
    }
}

void UMainMenuRootWidget::ApplyInstantTransitions()
{
    // Replace screens instantly so the previous menu never shows through the default crossfade.
    // 기본 교차 페이드로 이전 메뉴가 비쳐 보이지 않도록 화면을 즉시 교체합니다.
    for (UCommonActivatableWidgetStack* Stack : { MainStack.Get(), MenuStack.Get(), ModalStack.Get() })
    {
        if (Stack)
        {
            Stack->SetTransitionDuration(0.f);
        }
    }
}

UCommonActivatableWidget* UMainMenuRootWidget::PushMainScreen(TSubclassOf<UCommonActivatableWidget> WidgetClass)
{
    SetMainStackHiddenByMenu(false);
    return PushScreen(MainStack, WidgetClass, TEXT("MainStack"));
}

UCommonActivatableWidget* UMainMenuRootWidget::PushMenuScreen(TSubclassOf<UCommonActivatableWidget> WidgetClass)
{
    UCommonActivatableWidget* PushedWidget = PushScreen(MenuStack, WidgetClass, TEXT("MenuStack"));

    if (PushedWidget)
    {
        SetMainStackHiddenByMenu(true);
    }

    return PushedWidget;
}

UCommonActivatableWidget* UMainMenuRootWidget::PushModalScreen(TSubclassOf<UCommonActivatableWidget> WidgetClass)
{
    return PushScreen(ModalStack, WidgetClass, TEXT("ModalStack"));
}

void UMainMenuRootWidget::ClearMenuStack()
{
    if (!MenuStack)
    {
        UE_LOG(LogProjectA, Warning, TEXT("ClearMenuStack failed because MenuStack is not bound."));
        return;
    }

    MenuStack->ClearWidgets();
    SetMainStackHiddenByMenu(false);
}

void UMainMenuRootWidget::ClearModalStack()
{
    if (!ModalStack)
    {
        UE_LOG(LogProjectA, Warning, TEXT("ClearModalStack failed because ModalStack is not bound."));
        return;
    }

    ModalStack->ClearWidgets();
}

void UMainMenuRootWidget::SetMainStackHiddenByMenu(bool bShouldHide)
{
    bMainStackHiddenByMenu = bShouldHide;
    ApplyMainStackVisibility();
}

void UMainMenuRootWidget::HandleMenuStackDisplayedWidgetChanged(UCommonActivatableWidget* DisplayedWidget)
{
    SetMainStackHiddenByMenu(DisplayedWidget != nullptr);
}

UCommonActivatableWidget* UMainMenuRootWidget::PushScreen(UCommonActivatableWidgetStack* Stack, TSubclassOf<UCommonActivatableWidget> WidgetClass, const TCHAR* StackName)
{
    if (!Stack)
    {
        UE_LOG(LogProjectA, Warning, TEXT("PushScreen failed because %s is not bound."), StackName);
        return nullptr;
    }

    if (!WidgetClass)
    {
        UE_LOG(LogProjectA, Warning, TEXT("PushScreen failed because WidgetClass is not set for %s."), StackName);
        return nullptr;
    }

    return Stack->AddWidget(WidgetClass);
}

void UMainMenuRootWidget::ApplyMainStackVisibility()
{
    if (!MainStack)
    {
        return;
    }

    // CommonUI compares each active screen's own visibility and last paint layer, even when its parent is hidden.
    // CommonUI는 부모를 숨겨도 활성 화면 자체의 표시 상태와 마지막 그리기 순서로 입력 대상을 정합니다.
    UCommonActivatableWidget* Screen = bMainStackHiddenByMenu ? MainStack->GetActiveWidget() : nullptr;
    if (HiddenMainScreen.Get() != Screen)
    {
        if (UCommonActivatableWidget* Previous = HiddenMainScreen.Get()) Previous->SetVisibility(PreviousMainVisibility);
        HiddenMainScreen = Screen;
        if (Screen)
        {
            PreviousMainVisibility = Screen->GetVisibility();
            Screen->SetVisibility(ESlateVisibility::Hidden);
        }
    }
    MainStack->SetVisibility(bMainStackHiddenByMenu ? ESlateVisibility::Hidden : ESlateVisibility::Visible);
}
