#include "UI/Gameplay/TownClockWidget.h"
#include "Components/Border.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "Game/GameState/GameplayGameState.h"
#include "UI/Theme/DemonicUITheme.h"

void UTownClockWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    // Collapse only the panel, because a collapsed widget stops ticking.
    // 위젯 자체를 접으면 Tick이 멈추므로 패널만 접습니다.
    SetVisibility(ESlateVisibility::HitTestInvisible);
    UDemonicUITheme::Get().StyleHud(ClockPanel);
    ClockPanel->SetVisibility(ESlateVisibility::Collapsed);
}

void UTownClockWidget::SetPlacement(bool bAllowed, bool bBelowHeading)
{
    bPlacementAllowed = bAllowed;
    HeadingGap->SetVisibility(bBelowHeading ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UTownClockWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    const AGameplayGameState* State = GetWorld() ? GetWorld()->GetGameState<AGameplayGameState>() : nullptr;
    const bool bVisible = bPlacementAllowed && State && State->IsTownClockShown();
    ClockPanel->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (!bVisible) return;
    const int32 Seconds = FMath::CeilToInt32(State->GetTownSecondsLeft());
    if (Seconds == ShownSeconds) return;
    ShownSeconds = Seconds;
    ClockText->SetText(FText::FromString(FString::Printf(TEXT("남은 시간  %d:%02d"), Seconds / 60, Seconds % 60)));
    ClockText->SetColorAndOpacity(FSlateColor(Seconds <= WarningSeconds ? WarningColor : NormalColor));
}
