#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "TownChoiceWidget.generated.h"

class UButton;
class UHorizontalBox;
class UImage;
class UScrollBox;
class UTextBlock;

UCLASS()
class PROJECTA_API UTownChoiceCard : public UUserWidget
{
    GENERATED_BODY()

public:
    void Show(const FRunTownChoiceView& Choice, bool bCoop, bool bCanChoose);
    void FocusChoice();

    DECLARE_DELEGATE_OneParam(FOnTownPicked, FGameplayTag);
    FOnTownPicked OnPicked;

protected:
    virtual void NativeOnInitialized() override;

private:
    UFUNCTION()
    void Pick();

    void PreviewReady(FSoftObjectPath Path);
    FSoftObjectPath RequestedPreview;
    FGameplayTag TownTag;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> TownName;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> TownPreview;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> PreviewNote;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UScrollBox> TownDetails;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Monsters;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Specialties;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Encounters;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Votes;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_ChooseTown;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ChoiceCaption;
};

UCLASS()
class PROJECTA_API UTownChoiceWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void Show(const FGameplayViewState& View);
    void ResetChoices();

protected:
    virtual void NativeOnInitialized() override;

private:
    UFUNCTION()
    void PreviousPage();

    UFUNCTION()
    void NextPage();

    void ShowPage(int32 NewPage, bool bFocus);
    void Pick(FGameplayTag TownTag);
    bool CanPick() const;

    int32 Page = 0;
    bool bCoop = false;
    bool bPaused = false;
    TArray<FRunTownChoiceView> Choices;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UHorizontalBox> TownCards;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ChoiceSummary;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ChoiceMessage;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> PageNumber;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_PreviousTowns;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_NextTowns;
};
