#pragma once

#include "CoreMinimal.h"
#include "CommonUserWidget.h"
#include "Game/Run/RunTypes.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "GameplayRootWidget.generated.h"

class UCommonActivatableWidgetStack;
class UCommonActivatableWidget;
class UDataTable;
class UCombatHUDWidget;
class UEncounterResultWidget;
class URunMapWidget;
class URunEncounterWidget;
class UBorder;
class UButton;
class UTextBlock;
struct FGameplayViewState;
class ADevelopmentCoopLobby;
class UDevelopmentCoopWidget;
class UTownClockWidget;

UCLASS()
class PROJECTA_API UGameplayRootWidget : public UCommonUserWidget
{
    GENERATED_BODY()

public:
    void RefreshFlowView(const FGameplayViewState& View, bool bAllowRunCommands, bool bCanRetryCheckpoint = false, bool bWorldPresentation = false, bool bPresentationTransition = false);
    void RefreshDevelopmentLobby(ADevelopmentCoopLobby* Lobby);
    bool IsUtilityMenuOpen() const;
    void ToggleInventory();

protected:
    virtual void NativeOnInitialized() override;

    UPROPERTY(EditDefaultsOnly, Category = "Gameplay|UI")
    TSubclassOf<URunMapWidget> RunMapWidgetClass;

    // Retained only to deserialize authored root widgets; active combat uses the native round screen.
    // 작성된 루트 위젯 역직렬화용으로만 보존하며 실제 전투는 native 라운드 화면을 사용합니다.
    UPROPERTY(meta = (DeprecatedProperty, DeprecationMessage = "Combat uses the native round planning screen."))
    TSubclassOf<UCombatHUDWidget> CombatHUDWidgetClass;

    UPROPERTY(EditDefaultsOnly, Category = "Gameplay|UI")
    TSubclassOf<UEncounterResultWidget> ResultWidgetClass;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UCommonActivatableWidgetStack> RunLayer;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UCommonActivatableWidgetStack> CombatLayer;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UCommonActivatableWidgetStack> ModalLayer;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UCommonActivatableWidgetStack> TownChoiceLayer;

private:
    void RegisterGameplayShortcuts();
    void ToggleSettings();
    bool OpenTownService();
    void RefreshUtility();
    void RefreshGold();
    void RefreshTownClock();
    void HandleUtilityWidgetChanged(UCommonActivatableWidget* ActiveWidget);

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UBorder> GoldPanel;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> GoldText;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> RunProgressText;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> ShortcutHint;

    UPROPERTY(Transient)
    TObjectPtr<UTownClockWidget> TownClock;

    UPROPERTY(Transient)
    TObjectPtr<UBorder> PreparationNotice;

    UPROPERTY(Transient)
    TObjectPtr<UDataTable> ShortcutActions;

    UPROPERTY(Transient)
    TObjectPtr<UCommonActivatableWidgetStack> UtilityLayer;

    UPROPERTY(Transient)
    FGameplayViewState CurrentView;

    UFUNCTION()
    void HandleLeaveDevelopmentCoop();
    UPROPERTY(Transient)
    TObjectPtr<UDevelopmentCoopWidget> DevelopmentWidget;
    UPROPERTY(Transient)
    TObjectPtr<UCommonActivatableWidgetStack> DevelopmentLayer;
    UPROPERTY(Transient)
    TObjectPtr<UBorder> DevelopmentBar;
    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> DevelopmentMessage;
    UFUNCTION()
    void HandleRetryCheckpoint();

    UPROPERTY(Transient)
    TObjectPtr<UBorder> CheckpointNotice;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> CheckpointMessage;

    UPROPERTY(Transient)
    TObjectPtr<UButton> RetryCheckpointButton;

    ERunPhase DisplayedPhase = ERunPhase::None;
    bool bHasDisplayedPhase = false;
    bool bFlowTransition = false;

    UPROPERTY(Transient)
    TObjectPtr<URunMapWidget> RunMapWidget;

    UPROPERTY(Transient)
    TObjectPtr<UEncounterResultWidget> ResultWidget;

    UPROPERTY(Transient)
    TObjectPtr<URunEncounterWidget> RunEncounterWidget;
};
