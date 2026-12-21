#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "TownInnWidget.generated.h"

class UBorder;
class UButton;
class UTextBlock;
struct FGameplayViewState;
struct FRunPartyMember;
struct FRunShopBuyerView;

UCLASS()
class PROJECTA_API UTownInnWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()

public:
    UTownInnWidget();
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
    void RefreshInn(const FGameplayViewState& View);

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeOnDeactivated() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;

private:
    void RefreshBath(const FRunPartyMember& Guest, const FRunShopBuyerView& Resources, bool bWaiting, bool bCanUse);
    void SetBathLabel(FName Name, const FText& Text);
    void RestoreInn();

    int32 DisplayedBathCount = INDEX_NONE;
    TMap<FName, FText> InnLabels;

    UFUNCTION()
    void Rest();

    UFUNCTION()
    void Meditation();

    UFUNCTION()
    void Treatment();

    UFUNCTION()
    void Leave();

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> InnPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> GuestPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> TownTitle;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Balance;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> GuestName;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Health;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Mana;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> InnStatus;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> RestPrice;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> MeditationPrice;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> TreatmentPrice;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_Rest;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_Meditation;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_Treatment;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_Leave;
};
