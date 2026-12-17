#include "UI/Gameplay/InventoryWidget.h"

#include "CommonInputModeTypes.h"
#include "ProjectA.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Engine/EngineBaseTypes.h"
#include "UI/Gameplay/CharacterEquipmentPanel.h"
#include "UI/Gameplay/CharacterInventoryPanel.h"
#include "UI/Theme/DemonicUITheme.h"

UInventoryWidget::UInventoryWidget()
{
    bIsBackHandler = true;
    bIsModal = true;
}

TOptional<FUIInputConfig> UInventoryWidget::GetDesiredInputConfig() const
{
    return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, false);
}

void UInventoryWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if (!EquipmentPanel || !InventoryPanel
        || !InventoryFooter || !Button_CloseInventory)
    {
        UE_LOG(LogProjectA, Warning, TEXT("WBP_InventoryWidget의 장비, 가방 또는 하단 버튼 연결을 확인하세요."));
        return;
    }
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.StyleHud(InventoryFooter);
    Theme.ApplyControls(WidgetTree);
    Theme.StyleButton(Button_CloseInventory, true);
    Button_CloseInventory->OnClicked.AddUniqueDynamic(this, &UInventoryWidget::HandleClose);
}

void UInventoryWidget::RefreshInventory(const FGameplayViewState& View, FGuid CharacterId)
{
    if (EquipmentPanel) EquipmentPanel->RefreshEquipment(View, CharacterId);
    if (InventoryPanel) InventoryPanel->RefreshInventory(View, CharacterId);
}

void UInventoryWidget::HandleClose()
{
    DeactivateWidget();
}

UWidget* UInventoryWidget::NativeGetDesiredFocusTarget() const
{
    return Button_CloseInventory;
}

FReply UInventoryWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
    return FReply::Handled();
}

FReply UInventoryWidget::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
    return FReply::Handled();
}
