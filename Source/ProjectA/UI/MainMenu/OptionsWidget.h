#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "Containers/Ticker.h"
#include "Scalability.h"
#include "OptionsWidget.generated.h"

class UComboBoxString;
class UCheckBox;
class UButton;
class UProgressBar;
class UTextBlock;
class UWidgetSwitcher;
class UGameUserSettings;
class UGameViewportClient;
class FViewport;

UCLASS(Abstract)
class PROJECTA_API UOptionsWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()

public:
    UOptionsWidget();
    static UClass* LoadScreenClass();
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
    void RequestBack();

    UFUNCTION()
    void ApplyOptions();
    UFUNCTION()
    void CloseOptions();
    UFUNCTION()
    void ConfirmOptions();
    UFUNCTION()
    void RevertOptions();

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeOnActivated() override;
    virtual void NativeOnDeactivated() override;
    virtual void NativeDestruct() override;
    virtual bool NativeOnHandleBackAction() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;

private:
    void RefreshOptions();
    void RefreshResolutions(FIntPoint PreferredResolution);
    bool HasVideoChange(const UGameUserSettings& Settings) const;
    void RefreshFeedback();
    FIntPoint GetSelectedResolution() const;
    FIntPoint GetDesktopResolution() const;
    void HandleViewportClosed(FViewport* Viewport);
    void SetConfirmationVisible(bool bVisible);
    void StopConfirmationTicker();
    void SetFullscreenShortcutsBlocked(bool bBlocked);
    bool TickConfirmation(float DeltaTime);
    void UpdateConfirmationText();

    UFUNCTION()
    void HandleWindowModeChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
    UFUNCTION()
    void HandleSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
    UFUNCTION()
    void HandleVSyncChanged(bool bChecked);

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UComboBoxString> ResolutionSelect;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UComboBoxString> WindowModeSelect;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UComboBoxString> QualitySelect;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UCheckBox> VSyncCheck;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWidgetSwitcher> VSyncState;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWidget> SettingsPanel;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWidget> VideoConfirmationPanel;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> ApplyOptionsButton;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> CloseOptionsButton;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> ConfirmOptionsButton;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> RevertOptionsButton;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ResolutionHint;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> QualityHint;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Status;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CloseCaption;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> VideoSummary;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ConfirmationText;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UProgressBar> ConfirmationTime;

    TArray<FIntPoint> AvailableResolutions;
    TMap<EWindowMode::Type, FIntPoint> PendingResolutions;
    EWindowMode::Type ResolutionListMode = EWindowMode::Windowed;
    FIntPoint PreviousResolution = FIntPoint::ZeroValue;
    EWindowMode::Type PreviousWindowMode = EWindowMode::Windowed;
    Scalability::FQualityLevels PreviousQuality;
    bool bPreviousVSync = false;
    bool bRefreshing = false;
    bool bAwaitingConfirmation = false;
    bool bFullscreenShortcutsBlocked = false;
    bool bPreviousAltEnter = false;
    bool bPreviousF11 = false;
    double ConfirmationDeadline = 0.0;
    FTSTicker::FDelegateHandle ConfirmationTicker;
    TWeakObjectPtr<UGameViewportClient> ObservedViewport;
};
