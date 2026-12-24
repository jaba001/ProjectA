#include "UI/Gameplay/TownServiceWidget.h"

#include "CommonInputModeTypes.h"
#include "Controller/GameplayPlayerController.h"
#include "Engine/EngineBaseTypes.h"

UTownServiceWidget::UTownServiceWidget()
{
    bIsBackHandler = true;
    bIsModal = true;
}

TOptional<FUIInputConfig> UTownServiceWidget::GetDesiredInputConfig() const
{
    return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, false);
}

void UTownServiceWidget::NativeOnDeactivated()
{
    Super::NativeOnDeactivated();
    if (auto* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->CloseTownInn();
}