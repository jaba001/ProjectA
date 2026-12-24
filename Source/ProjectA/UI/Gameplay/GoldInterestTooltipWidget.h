#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GoldInterestTooltipWidget.generated.h"

class UTextBlock;
struct FGameplayViewState;
struct FRunPartyMember;

UCLASS()
class PROJECTA_API UGoldInterestTooltipWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    static void Refresh(UWidget* Target, const FGameplayViewState& View, const FRunPartyMember* Member);

private:
    void ShowBalance(const FRunPartyMember& Member);
    int32 DisplayedGold = INDEX_NONE;
    int32 DisplayedInterest = INDEX_NONE;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> BalanceText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> InterestText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> RuleText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> SpendingText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> NextInterestText;
};
