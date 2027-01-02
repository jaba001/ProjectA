#include "UI/MainMenu/OptionsWidget.h"
#include "UI/Theme/ProjectUIAudio.h"
#include "CommonInputModeTypes.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Controller/MainMenuPlayerController.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/InputSettings.h"
#include "HAL/PlatformTime.h"
#include "Kismet/KismetSystemLibrary.h"
#include "ProjectA.h"
#include "UI/MainMenu/MainMenuRootWidget.h"
#include "Widgets/SWindow.h"

namespace
{
constexpr int32 CustomQualityIndex = 5;
constexpr int32 ConfirmationSeconds = 15;

bool IsValidResolution(FIntPoint Value)
{
    return Value.X > 0 && Value.Y > 0;
}

int32 GetQualityPreset(const Scalability::FQualityLevels& Quality)
{
    const int32 Level = Quality.GetSingleQualityLevel();
    if (Level < 0 || Level >= CustomQualityIndex) return CustomQualityIndex;
    Scalability::FQualityLevels Preset;
    Preset.SetFromSingleQualityLevel(Level);
    return Quality == Preset ? Level : CustomQualityIndex;
}
}

UOptionsWidget::UOptionsWidget()
{
    bIsBackHandler = true;
    bIsModal = true;
}

TOptional<FUIInputConfig> UOptionsWidget::GetDesiredInputConfig() const
{
    return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, false);
}

UClass* UOptionsWidget::LoadScreenClass()
{
    UClass* Screen = LoadClass<UOptionsWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Shared/WBP_OptionsWidget.WBP_OptionsWidget_C"));
    if (!Screen) UE_LOG(LogProjectA, Warning, TEXT("설정 화면을 불러오지 못했습니다. WBP_OptionsWidget을 확인해 주세요."));
    return Screen;
}

void UOptionsWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    UProjectUIAudio::BindControls(WidgetTree);
    for (const TCHAR* Mode : {TEXT("전체 화면"), TEXT("테두리 없는 전체 화면"), TEXT("창 모드")}) WindowModeSelect->AddOption(Mode);
    for (const TCHAR* Level : {TEXT("낮음"), TEXT("중간"), TEXT("높음"), TEXT("최고"), TEXT("시네마틱"), TEXT("사용자 지정")}) QualitySelect->AddOption(Level);
    WindowModeSelect->OnSelectionChanged.AddUniqueDynamic(this, &UOptionsWidget::HandleWindowModeChanged);
    ResolutionSelect->OnSelectionChanged.AddUniqueDynamic(this, &UOptionsWidget::HandleSelectionChanged);
    QualitySelect->OnSelectionChanged.AddUniqueDynamic(this, &UOptionsWidget::HandleSelectionChanged);
    VSyncCheck->OnCheckStateChanged.AddUniqueDynamic(this, &UOptionsWidget::HandleVSyncChanged);
    ApplyOptionsButton->OnClicked.AddUniqueDynamic(this, &UOptionsWidget::ApplyOptions);
    CloseOptionsButton->OnClicked.AddUniqueDynamic(this, &UOptionsWidget::CloseOptions);
    ConfirmOptionsButton->OnClicked.AddUniqueDynamic(this, &UOptionsWidget::ConfirmOptions);
    RevertOptionsButton->OnClicked.AddUniqueDynamic(this, &UOptionsWidget::RevertOptions);
    SetConfirmationVisible(false);
}

void UOptionsWidget::NativeOnActivated()
{
    Super::NativeOnActivated();
    RefreshOptions();
    if (GetWorld() && GetWorld()->GetGameViewport())
    {
        ObservedViewport = GetWorld()->GetGameViewport();
        ObservedViewport->OnCloseRequested().RemoveAll(this);
        ObservedViewport->OnCloseRequested().AddUObject(this, &UOptionsWidget::HandleViewportClosed);
    }
}

void UOptionsWidget::RefreshOptions()
{
    UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
    if (Settings)
    {
        TGuardValue<bool> Guard(bRefreshing, true);
        PendingResolutions.Reset();
        WindowModeSelect->SetSelectedIndex(static_cast<int32>(Settings->GetFullscreenMode()));
        QualitySelect->SetSelectedIndex(GetQualityPreset(Settings->ScalabilityQuality));
        VSyncCheck->SetIsChecked(Settings->IsVSyncEnabled());
        RefreshResolutions(Settings->GetScreenResolution());
    }
    RefreshFeedback();
}

void UOptionsWidget::RefreshResolutions(FIntPoint PreferredResolution)
{
    UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
    if (!Settings) return;
    AvailableResolutions.Reset();
    ResolutionSelect->ClearOptions();
    const EWindowMode::Type Mode = static_cast<EWindowMode::Type>(WindowModeSelect->GetSelectedIndex());
    ResolutionListMode = Mode;
    const FIntPoint Desktop = GetDesktopResolution();
    const FIntPoint Current = Settings->GetScreenResolution();
    const bool bBorderless = Mode == EWindowMode::WindowedFullscreen;
    if (bBorderless)
    {
        PreferredResolution = IsValidResolution(Desktop) ? Desktop : Current;
        AvailableResolutions.Add(PreferredResolution);
    }
    else
    {
        if (Mode == EWindowMode::Fullscreen)
        {
            UKismetSystemLibrary::GetSupportedFullscreenResolutions(AvailableResolutions);
        }
        else
        {
            UKismetSystemLibrary::GetConvenientWindowedResolutions(AvailableResolutions);
        }
        // Keep a valid current size when enumeration omits a manually resized window.
        // 수동으로 조정한 창 크기가 열거되지 않아도 유효한 현재 크기를 유지합니다.
        if (Mode == Settings->GetFullscreenMode() && IsValidResolution(Current)) AvailableResolutions.AddUnique(Current);
        if (AvailableResolutions.IsEmpty()) AvailableResolutions.Add(IsValidResolution(Current) ? Current : Desktop);
    }
    AvailableResolutions.RemoveAll([](FIntPoint Value) { return !IsValidResolution(Value); });
    AvailableResolutions.Sort([](FIntPoint Left, FIntPoint Right) { return Left.X == Right.X ? Left.Y < Right.Y : Left.X < Right.X; });
    for (int32 Index = AvailableResolutions.Num() - 1; Index > 0; --Index)
    {
        if (AvailableResolutions[Index] == AvailableResolutions[Index - 1]) AvailableResolutions.RemoveAt(Index);
    }
    for (FIntPoint Value : AvailableResolutions) ResolutionSelect->AddOption(FString::Printf(TEXT("%d × %d"), Value.X, Value.Y));
    int32 SelectedIndex = AvailableResolutions.IndexOfByKey(PreferredResolution);
    if (SelectedIndex == INDEX_NONE) SelectedIndex = AvailableResolutions.IndexOfByKey(Desktop);
    if (SelectedIndex == INDEX_NONE && !AvailableResolutions.IsEmpty()) SelectedIndex = AvailableResolutions.Num() - 1;
    ResolutionSelect->SetSelectedIndex(SelectedIndex);
    ResolutionSelect->SetIsEnabled(!bBorderless && !AvailableResolutions.IsEmpty());
    const TCHAR* Hint = Mode == EWindowMode::Windowed ? TEXT("게임 창 크기") : TEXT("모니터 지원 해상도");
    ResolutionHint->SetText(FText::FromString(bBorderless ? TEXT("바탕 화면 해상도 고정") : Hint));
}

FIntPoint UOptionsWidget::GetSelectedResolution() const
{
    const int32 Index = ResolutionSelect->GetSelectedIndex();
    return AvailableResolutions.IsValidIndex(Index) ? AvailableResolutions[Index] : FIntPoint::ZeroValue;
}

FIntPoint UOptionsWidget::GetDesktopResolution() const
{
    UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
    if (Viewport && Viewport->GetWindow() && FSlateApplication::IsInitialized())
    {
        const FSlateRect WorkArea = FSlateApplication::Get().GetWorkArea(Viewport->GetWindow()->GetRectInScreen());
        FDisplayMetrics Metrics;
        FSlateApplication::Get().GetCachedDisplayMetrics(Metrics);
        for (const FMonitorInfo& Monitor : Metrics.MonitorInfo)
        {
            if (WorkArea.GetTopLeft() == FVector2D(Monitor.WorkArea.Left, Monitor.WorkArea.Top))
            {
                return FIntPoint(Monitor.DisplayRect.Right - Monitor.DisplayRect.Left, Monitor.DisplayRect.Bottom - Monitor.DisplayRect.Top);
            }
        }
    }
    const UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
    return Settings ? Settings->GetDesktopResolution() : FIntPoint::ZeroValue;
}

void UOptionsWidget::HandleWindowModeChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
    if (bRefreshing || bAwaitingConfirmation) return;
    TGuardValue<bool> Guard(bRefreshing, true);
    // The mode selector already changed, but the resolution list still belongs to the previous mode.
    // 모드 선택은 바뀌었지만 현재 해상도 목록은 아직 이전 모드에 속합니다.
    const FIntPoint Current = GetSelectedResolution();
    if (ResolutionListMode != EWindowMode::WindowedFullscreen && IsValidResolution(Current)) PendingResolutions.Add(ResolutionListMode, Current);
    const FIntPoint* Pending = PendingResolutions.Find(static_cast<EWindowMode::Type>(WindowModeSelect->GetSelectedIndex()));
    RefreshResolutions(Pending ? *Pending : Current);
    RefreshFeedback();
}

void UOptionsWidget::HandleSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
    if (!bRefreshing && !bAwaitingConfirmation) RefreshFeedback();
}

void UOptionsWidget::HandleVSyncChanged(bool bChecked)
{
    if (!bRefreshing && !bAwaitingConfirmation) RefreshFeedback();
}

bool UOptionsWidget::HasVideoChange(const UGameUserSettings& Settings) const
{
    const EWindowMode::Type Mode = static_cast<EWindowMode::Type>(WindowModeSelect->GetSelectedIndex());
    return Mode != Settings.GetFullscreenMode()
        || (Mode != EWindowMode::WindowedFullscreen && GetSelectedResolution() != Settings.GetScreenResolution());
}

void UOptionsWidget::RefreshFeedback()
{
    VSyncState->SetActiveWidgetIndex(VSyncCheck->IsChecked() ? 1 : 0);
    const int32 Preset = QualitySelect->GetSelectedIndex();
    QualityHint->SetText(FText::FromString(Preset == CustomQualityIndex ? TEXT("현재 세부 설정 유지") : TEXT("높을수록 성능 부담 증가")));
    const UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
    const bool bValid = Settings && IsValidResolution(GetSelectedResolution());
    ApplyOptionsButton->SetIsEnabled(bValid);
    const bool bVideo = bValid && HasVideoChange(*Settings);
    const bool bQuality = Settings && Preset != CustomQualityIndex
        && Preset != GetQualityPreset(Settings->ScalabilityQuality);
    const bool bChanged = bVideo || bQuality
        || (Settings && VSyncCheck->IsChecked() != Settings->IsVSyncEnabled());
    CloseCaption->SetText(FText::FromString(bChanged ? TEXT("변경 취소") : TEXT("뒤로가기")));
    if (!bValid) Status->SetText(FText::FromString(TEXT("화면 설정을 불러올 수 없습니다.")));
    else if (bVideo) Status->SetText(FText::FromString(FString::Printf(TEXT("적용 후 %d초 안에 화면을 확인하면 저장됩니다."), ConfirmationSeconds)));
    else if (bChanged) Status->SetText(FText::FromString(TEXT("적용하면 변경한 그래픽 설정이 저장됩니다.")));
    else Status->SetText(FText::FromString(TEXT("화면 모드와 해상도는 저장 전에 미리 볼 수 있습니다.")));
}

void UOptionsWidget::ApplyOptions()
{
    if (bAwaitingConfirmation) return;
    UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
    if (!Settings) return;
    const FIntPoint SelectedResolution = GetSelectedResolution();
    const int32 ModeIndex = WindowModeSelect->GetSelectedIndex();
    const int32 QualityIndex = QualitySelect->GetSelectedIndex();
    if (!IsValidResolution(SelectedResolution) || ModeIndex < 0
        || ModeIndex > 2 || QualityIndex < 0
        || QualityIndex > CustomQualityIndex) return;
    const EWindowMode::Type SelectedMode = static_cast<EWindowMode::Type>(ModeIndex);
    PreviousResolution = Settings->GetScreenResolution();
    PreviousWindowMode = Settings->GetFullscreenMode();
    PreviousQuality = Settings->ScalabilityQuality;
    bPreviousVSync = Settings->IsVSyncEnabled();
    const bool bVideoChanged = HasVideoChange(*Settings);
    if (bVideoChanged)
    {
        Settings->SetFullscreenMode(SelectedMode);
        Settings->SetScreenResolution(SelectedResolution);
    }
    // Video setters adjust resolution scale; preserve every custom quality value unless a new preset was selected.
    // 화면 설정 함수가 렌더링 비율을 조정하므로 새 프리셋을 선택하지 않으면 모든 기존 품질 값을 유지합니다.
    Settings->ScalabilityQuality = PreviousQuality;
    if (QualityIndex < CustomQualityIndex && QualityIndex != GetQualityPreset(PreviousQuality)) Settings->SetOverallScalabilityLevel(QualityIndex);
    Settings->SetVSyncEnabled(VSyncCheck->IsChecked());
    if (!bVideoChanged)
    {
        Settings->ApplyNonResolutionSettings();
        Settings->SaveSettings();
        UProjectUIAudio::Play(this, EProjectUISound::Confirm);
        RefreshOptions();
        Status->SetText(FText::FromString(TEXT("설정을 적용하고 저장했습니다.")));
        return;
    }
    // ApplySettings saves immediately; preview without writing the unconfirmed video mode to disk.
    // ApplySettings는 즉시 저장하므로 확인 전 화면 모드를 파일에 기록하지 않고 시험 적용합니다.
    bAwaitingConfirmation = true;
    SetFullscreenShortcutsBlocked(true);
    // A direct request also leaves the preferred Alt+Enter fullscreen mode unchanged until confirmation.
    // 직접 요청하여 확인 전까지 Alt+Enter의 기본 전체화면 모드도 변경하지 않습니다.
    UGameUserSettings::RequestResolutionChange(SelectedResolution.X, SelectedResolution.Y, SelectedMode, false);
    Settings->ApplyNonResolutionSettings();
    ConfirmationDeadline = FPlatformTime::Seconds() + ConfirmationSeconds;
    ConfirmationTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UOptionsWidget::TickConfirmation), 0.1f);
    VideoSummary->SetText(FText::FromString(WindowModeSelect->GetSelectedOption() + TEXT("   ·   ") + ResolutionSelect->GetSelectedOption()));
    UpdateConfirmationText();
    SetConfirmationVisible(true);
    UProjectUIAudio::Play(this, EProjectUISound::Notice);
    RevertOptionsButton->SetFocus();
}

void UOptionsWidget::ConfirmOptions()
{
    if (!bAwaitingConfirmation) return;
    if (FPlatformTime::Seconds() >= ConfirmationDeadline)
    {
        RevertOptions();
        return;
    }
    if (UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings())
    {
        Settings->ApplyResolutionSettings(false);
        Settings->ConfirmVideoMode();
        Settings->SaveSettings();
        UProjectUIAudio::Play(this, EProjectUISound::Confirm);
    }
    bAwaitingConfirmation = false;
    StopConfirmationTicker();
    SetFullscreenShortcutsBlocked(false);
    SetConfirmationVisible(false);
    RefreshOptions();
    Status->SetText(FText::FromString(TEXT("설정을 적용하고 저장했습니다.")));
    ApplyOptionsButton->SetFocus();
}

void UOptionsWidget::RevertOptions()
{
    if (!bAwaitingConfirmation) return;
    if (IsActivated()) UProjectUIAudio::Play(this, EProjectUISound::Close);
    bAwaitingConfirmation = false;
    StopConfirmationTicker();
    SetFullscreenShortcutsBlocked(false);
    if (UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings())
    {
        // Window resizing can update the engine's last-confirmed mode during preview; use our own snapshot.
        // 시험 적용 중 창 크기 변경이 엔진의 마지막 확인 값을 갱신할 수 있으므로 별도 스냅샷으로 복구합니다.
        Settings->SetFullscreenMode(PreviousWindowMode);
        Settings->SetScreenResolution(PreviousResolution);
        Settings->ScalabilityQuality = PreviousQuality;
        Settings->SetVSyncEnabled(bPreviousVSync);
        Settings->ApplyResolutionSettings(false);
        Settings->ApplyNonResolutionSettings();
        Settings->ConfirmVideoMode();
        Settings->SaveSettings();
    }
    SetConfirmationVisible(false);
    RefreshOptions();
    Status->SetText(FText::FromString(TEXT("이전 화면과 그래픽 설정으로 되돌렸습니다.")));
    if (IsActivated()) ApplyOptionsButton->SetFocus();
}

void UOptionsWidget::SetConfirmationVisible(bool bVisible)
{
    SettingsPanel->SetVisibility(bVisible ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
    VideoConfirmationPanel->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void UOptionsWidget::StopConfirmationTicker()
{
    FTSTicker::GetCoreTicker().RemoveTicker(ConfirmationTicker);
    ConfirmationTicker.Reset();
}

void UOptionsWidget::SetFullscreenShortcutsBlocked(bool bBlocked)
{
    if (bFullscreenShortcutsBlocked == bBlocked) return;
    UInputSettings* Input = GetMutableDefault<UInputSettings>();
    if (bBlocked)
    {
        bPreviousAltEnter = Input->bAltEnterTogglesFullscreen;
        bPreviousF11 = Input->bF11TogglesFullscreen;
    }
    // Viewport fullscreen shortcuts save settings before CommonUI receives input; suspend them only during preview.
    // 뷰포트 전체화면 단축키는 CommonUI 입력 전에 설정을 저장하므로 시험 적용 중에만 중지합니다.
    Input->bAltEnterTogglesFullscreen = bBlocked ? false : bPreviousAltEnter;
    Input->bF11TogglesFullscreen = bBlocked ? false : bPreviousF11;
    bFullscreenShortcutsBlocked = bBlocked;
}

bool UOptionsWidget::TickConfirmation(float DeltaTime)
{
    if (!bAwaitingConfirmation) return false;
    if (FPlatformTime::Seconds() >= ConfirmationDeadline)
    {
        RevertOptions();
        return false;
    }
    UpdateConfirmationText();
    return true;
}

void UOptionsWidget::UpdateConfirmationText()
{
    const double Remaining = FMath::Max(0.0, ConfirmationDeadline - FPlatformTime::Seconds());
    ConfirmationTime->SetPercent(Remaining / ConfirmationSeconds);
    ConfirmationText->SetText(FText::FromString(FString::Printf(TEXT("%d초 후 이전 설정으로 돌아갑니다."), FMath::CeilToInt32(Remaining))));
}

bool UOptionsWidget::NativeOnHandleBackAction()
{
    RequestBack();
    return true;
}

void UOptionsWidget::RequestBack()
{
    if (bAwaitingConfirmation)
    {
        RevertOptions();
    }
    else
    {
        CloseOptions();
    }
}

UWidget* UOptionsWidget::NativeGetDesiredFocusTarget() const
{
    return bAwaitingConfirmation ? static_cast<UWidget*>(RevertOptionsButton) : static_cast<UWidget*>(WindowModeSelect);
}

void UOptionsWidget::NativeOnDeactivated()
{
    RevertOptions();
    StopConfirmationTicker();
    if (ObservedViewport.IsValid()) ObservedViewport->OnCloseRequested().RemoveAll(this);
    ObservedViewport.Reset();
    Super::NativeOnDeactivated();
}

void UOptionsWidget::NativeDestruct()
{
    RevertOptions();
    StopConfirmationTicker();
    if (ObservedViewport.IsValid()) ObservedViewport->OnCloseRequested().RemoveAll(this);
    ObservedViewport.Reset();
    Super::NativeDestruct();
}

void UOptionsWidget::HandleViewportClosed(FViewport* Viewport)
{
    RevertOptions();
}

void UOptionsWidget::CloseOptions()
{
    RevertOptions();
    if (AMainMenuPlayerController* Controller = Cast<AMainMenuPlayerController>(GetOwningPlayer()))
    {
        if (UMainMenuRootWidget* Root = Controller->GetMainMenuRootWidget())
        {
            Root->ClearMenuStack();
            return;
        }
    }
    DeactivateWidget();
}
