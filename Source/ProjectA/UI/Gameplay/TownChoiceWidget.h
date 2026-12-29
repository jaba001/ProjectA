#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "TownChoiceWidget.generated.h"

class UButton;
class UBorder;
class UHorizontalBox;
class UImage;
class USizeBox;
class UTextBlock;

UCLASS(Abstract)
class PROJECTA_API UTownChoicePreview : public UUserWidget
{
    GENERATED_BODY()

protected:
    void ShowPreview(const FRunTownChoiceView& Choice);
    FGameplayTag TownTag;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> TownPreview;

private:
    void PreviewReady(FSoftObjectPath Path);
    FSoftObjectPath RequestedPreview;
    float PreviewFocusX = 0.5f;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> PreviewNote;
};

UCLASS()
class PROJECTA_API UTownChoiceThumbnail : public UTownChoicePreview
{
    GENERATED_BODY()

public:
    void Show(const FRunTownChoiceView& Choice, int32 Index, bool bCurrentPage);
    DECLARE_DELEGATE_OneParam(FOnPreviewClicked, int32);
    FOnPreviewClicked OnPreviewClicked;

protected:
    virtual void NativeOnInitialized() override;

private:
    UFUNCTION()
    void Browse();

    int32 ChoiceIndex = INDEX_NONE;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_BrowseTown;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> CurrentPageFrame;
};

UCLASS()
class PROJECTA_API UTownChoiceCard : public UTownChoicePreview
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

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> TownName;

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
    virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
    UFUNCTION()
    void PreviousPage();

    UFUNCTION()
    void NextPage();

    void Browse(int32 Index);
    void ShowPage(int32 NewPage, bool bAnimate);
    void FillCards(UHorizontalBox* Row, int32 PageIndex);
    void UpdateThumbnails();
    void UpdateSlide();
    void Pick(FGameplayTag TownTag);
    bool CanPick() const;

    UPROPERTY(EditDefaultsOnly, Category = "Town", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float SlideDuration = 0.3f;

    int32 Page = 0;
    int32 FocusIndex = 0;
    float SlideProgress = 1.f;
    float SlideDirection = 1.f;
    bool bCoop = false;
    bool bPaused = false;
    TArray<FRunTownChoiceView> Choices;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UHorizontalBox> TownCards;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UHorizontalBox> OutgoingCards;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> CardViewport;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UHorizontalBox> Thumbnails;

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
