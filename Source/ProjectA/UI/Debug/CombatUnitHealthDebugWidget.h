#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "CombatUnitHealthDebugWidget.generated.h"

// Read-only development overlay; unit attributes remain authoritative for combat.
// 전투 어트리뷰트를 변경하지 않는 개발용 읽기 전용 오버레이입니다.
UCLASS()
class PROJECTA_API UCombatUnitHealthDebugWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    static bool IsDisplayEnabled();

protected:
    virtual void NativeOnInitialized() override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
private:
    struct FHealthLabel
    {
        bool Update(float HP, float MaxHP, float Shield, int32 Seal = 0);
        FString Text;
        FVector2D TextSize = FVector2D::ZeroVector;
        float LastHP = -1.f;
        float LastMaxHP = -1.f;
        float LastShield = -1.f;
        int32 LastSeal = 0;
    };

    mutable TArray<FHealthLabel> Labels;
    mutable FSlateFontInfo LabelFont;
    friend class FCombatHealthLabelTest;
#endif
};
