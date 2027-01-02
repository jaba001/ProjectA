#pragma once

#include "CoreMinimal.h"
#include "UI/Gameplay/TownServiceWidget.h"
#include "Game/Run/RunInnTypes.h"
#include "TownInnWidget.generated.h"

class UBorder;
class UButton;
class UTextBlock;
struct FRunPartyMember;
struct FRunShopBuyerView;

UCLASS()
class PROJECTA_API UTownInnWidget : public UTownServiceWidget
{
    GENERATED_BODY()

public:
    virtual void RefreshService(const FGameplayViewState& View) override;

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeOnDeactivated() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;

private:
    void RefreshBath(const FRunPartyMember& Guest, const FRunShopBuyerView& Resources, bool bWaiting, bool bCanUse);
    void SetBathLabel(FName Name, const FText& Text);
    void RestoreInn();
    void ShowTable();
    void Choose(int32 Row);
    void ShowRow(int32 Row, const FString& Title, const FString& Body, const FString& Action, bool bEnabled, const FString& Tip = {});
    FRunInnView Table;
    TArray<int32> Choices;
    int32 Cursor = 0;
    bool bTableReady = false;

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
