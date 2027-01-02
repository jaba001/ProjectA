#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "Game/Run/RunItemShopTypes.h"
#include "Game/Run/RunTownShops.h"
#include "WheatShopWidget.generated.h"

class UBorder;
class UButton;
class UImage;
class UShopItemTooltipWidget;
class UTextBlock;
class UVerticalBox;
class UWheatGearPanel;
struct FGameplayViewState;

UCLASS(Abstract)
class PROJECTA_API UWheatOfferRow : public UUserWidget
{
    GENERATED_BODY()

public:
    DECLARE_DELEGATE_OneParam(FSelectOffer, FName);
    FSelectOffer OnSelect;
    void RefreshOffer(const FRunItemShopOffer& Offer, const FGameplayViewState& View);
    void SetSelected(bool bSelected);

protected:
    virtual void NativeOnInitialized() override;

private:
    UFUNCTION()
    void Select();

    FName OfferId;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> SelectButton;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> SelectedEdge;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> ProductIcon;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ProductName;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ProductDetail;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ProductPrice;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> PriceCoin;

    UPROPERTY(Transient)
    TObjectPtr<UShopItemTooltipWidget> Details;
};

UCLASS(Abstract)
class PROJECTA_API UWheatShopWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()

public:
    void RefreshShop(const FGameplayViewState& View, bool bAllowRunCommands);
    FSimpleDelegate OpenInventory;
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;

    UPROPERTY(EditDefaultsOnly, Category = "Shop")
    TSubclassOf<UWheatOfferRow> OfferClass;

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeOnDeactivated() override;

private:
    UFUNCTION()
    void Buy();

    UFUNCTION()
    void Reroll();

    UFUNCTION()
    void Leave();

    UFUNCTION()
    void Inventory();

    void SelectOffer(FName OfferId);
    const FRunItemShopOffer* UpdateSelection();
    void Submit(FName OfferId);
    RunTownShops::FCost GetCost(const FRunItemShopOffer& Offer) const;
    bool CanPay(const RunTownShops::FCost& Cost) const;
    FText DescribeHP(const FRunItemShopOffer& Offer) const;

    FGuid BuyerId;
    FName SelectedId;
    int32 ShopRevision = INDEX_NONE;
    int32 Balance = 0;
    float BuyerHP = 0.f;
    float BuyerHPLimit = 0.f;
    FGameplayTag TownTag;
    bool bCanLeave = false;
    bool bPending = false;

    UPROPERTY(Transient)
    TArray<FRunItemShopOffer> Stock;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWheatGearPanel> GearPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UVerticalBox> OfferList;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> GoldAmount;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ProgressText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> StatusText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> BuyText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> RerollPrice;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> BuyButton;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> RerollButton;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> InventoryButton;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> LeaveButton;
};
