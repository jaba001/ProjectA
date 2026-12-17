#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "InventoryWidget.generated.h"

class UBorder;
class UButton;
class UCharacterEquipmentPanel;
class UCharacterInventoryPanel;
struct FGameplayViewState;

UCLASS()
class PROJECTA_API UInventoryWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()

public:
    UInventoryWidget();
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
    void RefreshInventory(const FGameplayViewState& View, FGuid CharacterId);

protected:
    virtual void NativeOnInitialized() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;
    virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;

private:
    UFUNCTION()
    void HandleClose();

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UCharacterEquipmentPanel> EquipmentPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UCharacterInventoryPanel> InventoryPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> InventoryFooter;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_CloseInventory;
};
