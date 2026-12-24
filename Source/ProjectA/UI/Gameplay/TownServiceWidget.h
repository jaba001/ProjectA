#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "TownServiceWidget.generated.h"

struct FGameplayViewState;

// Shared screen behaviour of the town buildings visited without leaving the town, such as the inn and special encounters.
// 여관과 특수 인카운터처럼 마을을 떠나지 않고 방문하는 건물 화면의 공통 동작입니다.
UCLASS(Abstract)
class PROJECTA_API UTownServiceWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()

public:
    UTownServiceWidget();
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
    virtual void RefreshService(const FGameplayViewState& View) {}

protected:
    virtual void NativeOnDeactivated() override;
};