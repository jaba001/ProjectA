#include "UI/Gameplay/InventoryNoticeWidget.h"

#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UI/Theme/DemonicUITheme.h"

void UInventoryNoticeWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.StyleHud(NoticePanel);
    Theme.StyleText(NoticeText, true, 21);
    NoticeText->SetAutoWrapText(true);
    NoticeText->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
    SetVisibility(ESlateVisibility::Collapsed);
}

void UInventoryNoticeWidget::NativeDestruct()
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(NoticeTimer);
    Messages.Reset();
    Super::NativeDestruct();
}

void UInventoryNoticeWidget::Enqueue(const FText& Message)
{
    Messages.Add(Message);
    if (GetVisibility() == ESlateVisibility::Collapsed) ShowNext();
}

void UInventoryNoticeWidget::ShowNext()
{
    if (Messages.IsEmpty())
    {
        SetVisibility(ESlateVisibility::Collapsed);
        return;
    }
    NoticeText->SetText(Messages[0]);
    Messages.RemoveAt(0);
    SetVisibility(ESlateVisibility::HitTestInvisible);
    GetWorld()->GetTimerManager().SetTimer(NoticeTimer, this, &UInventoryNoticeWidget::ShowNext, 3.0f, false);
}
