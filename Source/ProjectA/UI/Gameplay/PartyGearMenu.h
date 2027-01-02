#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PartyGearMenu.generated.h"

class IMenu;
class UBorder;
class UGameplayActionButton;
class UTextBlock;
struct FGameplayViewState;
struct FPartyGearPreview;

UCLASS(Abstract)
class PROJECTA_API UPartyGearMenu : public UUserWidget
{
    GENERATED_BODY()

public:
    void Open(UWidget& Owner, FVector2D Position, const FGameplayViewState& View, FGuid Buyer, int32 OfferIndex, bool bCanBuy);
    void Close();

protected:
    virtual void NativeOnInitialized() override;

private:
    void Choose(FName Action);
    void ShowAdvice(FGuid RequestId, const TArray<FPartyGearPreview>& Results);
    TWeakPtr<IMenu> Popup;
    FGuid Request;
    FGuid BuyerId;
    FName OfferId;
    int32 Revision = INDEX_NONE;
    TArray<FGuid> Allies;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> MenuFrame;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ItemTitle;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> BeforeText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> AfterText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Notice;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> PartyHeading;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Advice1;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Advice2;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Advice3;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> TradeText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UGameplayActionButton> Give1;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UGameplayActionButton> Give2;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UGameplayActionButton> Give3;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UGameplayActionButton> DismissButton;
};
