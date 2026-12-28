#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TownClockWidget.generated.h"

class UBorder;
class USizeBox;
class UTextBlock;

// Countdown of the current town stay, below the town name or at the top while the name is hidden.
// 현재 마을의 남은 체류 시간이며 마을 이름 아래에, 이름이 없는 화면에서는 맨 위에 표시합니다.
UCLASS()
class PROJECTA_API UTownClockWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetPlacement(bool bAllowed, bool bBelowHeading);

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> HeadingGap;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> ClockPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ClockText;

    UPROPERTY(EditDefaultsOnly, Category = "Town")
    FLinearColor NormalColor = FLinearColor(0.95f, 0.76f, 0.34f);

    UPROPERTY(EditDefaultsOnly, Category = "Town")
    FLinearColor WarningColor = FLinearColor(1.f, 0.18f, 0.1f);

    UPROPERTY(EditDefaultsOnly, Category = "Town", meta = (ClampMin = "0"))
    int32 WarningSeconds = 30;

    bool bPlacementAllowed = false;
    int32 ShownSeconds = INDEX_NONE;
};
