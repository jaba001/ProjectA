#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InventoryItemMenu.generated.h"

class IMenu;
class UBorder;
class UGameplayActionButton;
class UImage;
class UTextBlock;
struct FRunItemDefinition;
struct FRunWeaponRarityRule;

// A transfer target exposes only a name and a stable identifier.
// 전달 대상에는 이름과 고정 식별자만 포함합니다.
struct FInventoryRecipient
{
    FGuid CharacterId;
    FText Name;
};

DECLARE_DELEGATE_OneParam(FBagItemRecipientDelegate, FGuid);

UCLASS()
class PROJECTA_API UInventoryItemMenu : public UUserWidget
{
    GENERATED_BODY()

public:
    void Open(UWidget& Owner, FVector2D Position, const FRunItemDefinition& Item, const FRunWeaponRarityRule* Rarity,
        bool bAllowEquip, bool bAllowSale, bool bAllowTransfer, const TArray<FInventoryRecipient>& Targets);
    void Close();
    void ShowTacticTargets();

    FSimpleDelegate OnEquip;
    FSimpleDelegate OnSaleConfirmed;
    FBagItemRecipientDelegate OnBagChange;

protected:
    virtual void NativeOnInitialized() override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip, FSlateWindowElementList& Elements,
        int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

    UPROPERTY(Transient)
    FSlateBrush InscriptionBrush;

private:
    void HandleAction(FName ActionId);
    void ShowRecipients();
    void ShowConfirmation(bool bSelling);

    TWeakPtr<IMenu> Popup;
    TArray<FInventoryRecipient> Recipients;
    int32 SalePrice = 0;
    bool bBreaksWeb = false;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> MenuFrame;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> MenuItemIcon;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> MenuItemName;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> MenuHint;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UGameplayActionButton> MenuEquip;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UGameplayActionButton> MenuAction1;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UGameplayActionButton> MenuAction2;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UGameplayActionButton> MenuAction3;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UGameplayActionButton> MenuCancel;
};
