#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "Game/Run/ManagedRunTypes.h"
#include "MainMenuScreenWidget.generated.h"

class UButton;
class UEditableTextBox;
class UImage;
class UTextBlock;
class UBorder;
class UWidgetSwitcher;

// Main menu screen widget base for blueprint button callbacks.
// 블루프린트 버튼 콜백을 위한 메인메뉴 화면 위젯 기반 클래스입니다.
UCLASS()
class PROJECTA_API UMainMenuScreenWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()

public:
    // Requests the single-player and multiplayer selection screen.
    // 싱글플레이와 멀티플레이 선택 화면을 요청합니다.
    UFUNCTION(BlueprintCallable, Category = "MainMenu")
    void RequestNewGame();

    // Requests game quit behavior from the main menu.
    // 메인메뉴에서 게임 종료 동작을 요청합니다.
    UFUNCTION(BlueprintCallable, Category = "MainMenu")
    void RequestQuitGame();

    void RefreshResumeActions();

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeOnActivated() override;
    virtual void NativeOnDeactivated() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;
    virtual void NativeOnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent) override;

private:
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> Image_Background;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_Title;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidgetSwitcher> ProfileEmblem;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> ProfileName;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> ProfileRating;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> ProfileRank;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> EditProfileName;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UEditableTextBox> ProfileNameInput;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_NewGame;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_Continue;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_Surrender;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_Encyclopedia;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_Options;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_Quit;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> SaveStatusPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> SaveStatus;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> ManagedResumePanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_ManagedResume;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_ConvertToSolo;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_ResumeSolo;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UButton>> MenuActions;

    void RefreshSavedActions();
    void RenderManagedParty();
    TArray<FManagedRunPreview> PartySaves;
    TArray<FManagedTownChoice> PartyChoices;
    int32 PartySaveIndex = 0;
    int32 PartyChoiceIndex = INDEX_NONE;
    bool bConfirmPartyChange = false;
    void RefreshProfile();
    FString LocalDisplayName;

    UFUNCTION()
    void BeginNameEdit();

    UFUNCTION()
    void CommitName(const FText& Text, ETextCommit::Type Method);

    void HandleSurrendered();
    void ShowSaveStatus(const FText& Message);
    void HighlightAction(UButton* Selected);

    UFUNCTION()
    void HandleActionHovered();

    UFUNCTION()
    void HandleNewGameClicked();

    UFUNCTION()
    void HandleContinueClicked();

    UFUNCTION()
    void HandleSurrenderClicked();

    UFUNCTION()
    void HandlePartyAction();

    UFUNCTION()
    void HandleNextPartyOption();

    UFUNCTION()
    void HandleOptionsClicked();

    UFUNCTION()
    void HandleEncyclopediaClicked();

    UFUNCTION()
    void HandleQuitClicked();
};
