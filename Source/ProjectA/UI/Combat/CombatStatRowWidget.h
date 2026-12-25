#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CombatStatRowWidget.generated.h"

class UBorder;
class UButton;
class UImage;
class USizeBox;
class UTextBlock;

DECLARE_DELEGATE_OneParam(FOnCombatStatRowClicked, int32);

// One bar row shared by the live meter and the result analysis. The layout is authored in each row Widget Blueprint; every binding is optional.
// 실시간 미터와 결과 분석표가 함께 쓰는 막대 행입니다. 배치는 각 행 Widget Blueprint에서 만들며 바인딩은 모두 선택입니다.
UCLASS(meta = (DisableNativeTick))
class PROJECTA_API UCombatStatRowWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    FOnCombatStatRowClicked OnRowClicked;

    // Caller-defined key handed back on click.
    // 클릭할 때 돌려주는 호출자 지정 키입니다.
    int32 Key = INDEX_NONE;

    void SetTexts(const FText& Name, const FText& Value, const FText& Share, const FText& Detail = FText::GetEmpty());
    void SetNameColor(const FLinearColor& Color);

    // Ratio of the track the bar fills, 0..1. The bar eases toward it unless snapped.
    // 막대가 채우는 비율(0~1)이며 즉시 적용하지 않으면 부드럽게 따라갑니다.
    void SetBar(float Ratio, const FLinearColor& Color, bool bSnap);

    // Vertical position inside a host that stacks rows itself; the row slides toward it unless snapped.
    // 행을 직접 쌓는 부모 안에서의 세로 위치이며 즉시 적용하지 않으면 미끄러지듯 이동합니다.
    void SetOffset(float Offset, bool bSnap);
    void SetDead(bool bDead);
    void SetClickable(bool bClickable);
    void SetIndent(float Indent);

    // Advances the bar and slide; returns true while either is still moving.
    // 막대와 이동을 진행하며 아직 움직이는 중이면 true를 돌려줍니다.
    bool Advance(float DeltaSeconds);
    float GetRowHeight() const;
    UImage* GetPortrait() const { return Image_Portrait; }
    UImage* GetIcon() const { return Image_Icon; }

protected:
    virtual void NativeOnInitialized() override;

private:
    void ApplyBar();

    UFUNCTION()
    void HandleClicked();

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Row;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<USizeBox> RowSize;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<USizeBox> IndentSize;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UBorder> PortraitFrame;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> Image_Portrait;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> Image_Dead;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> Image_Icon;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Name;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Value;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Share;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Detail;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UBorder> BarTrack;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UBorder> BarFill;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> BarSpace;

    float BarShown = 0.f;
    float BarTarget = 0.f;
    float OffsetShown = 0.f;
    float OffsetTarget = 0.f;
    FLinearColor NameColor = FLinearColor::White;
    bool bDeadShown = false;
};
