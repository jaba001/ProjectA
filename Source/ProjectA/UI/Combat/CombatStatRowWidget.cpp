#include "UI/Combat/CombatStatRowWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "UI/Combat/CombatStatPresentation.h"
#include "UI/Theme/DemonicUITheme.h"

namespace
{
    constexpr float BarSpeed = 9.f;
    constexpr float SlideSpeed = 11.f;
    const FLinearColor DeadTint(0.3f, 0.3f, 0.3f, 1.f);
    const FLinearColor DeadInk(0.52f, 0.56f, 0.55f, 1.f);
}

void UCombatStatRowWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.StyleText(Text_Name);
    Theme.StyleText(Text_Value);
    Theme.StyleText(Text_Share);
    Theme.StyleText(Text_Detail);
    if (Text_Share) Text_Share->SetColorAndOpacity(FLinearColor::FromSRGBColor(FColor(162, 182, 172)));
    if (Text_Detail) Text_Detail->SetColorAndOpacity(FLinearColor::FromSRGBColor(FColor(162, 182, 172)));
    Theme.StyleSlot(PortraitFrame);
    if (BarTrack) BarTrack->SetBrushColor(FLinearColor(0.f, 0.02f, 0.03f, 0.55f));
    if (Image_Dead)
    {
        CombatStats::SetMetricIcon(Image_Dead, ECombatStatMetric::Kills, Image_Dead->GetBrush().GetImageSize().X);
        Image_Dead->SetVisibility(ESlateVisibility::Collapsed);
    }
    if (Text_Name) NameColor = Text_Name->GetColorAndOpacity().GetSpecifiedColor();
    if (Button_Row)
    {
        CombatStats::StyleFlatButton(Button_Row);
        Button_Row->OnClicked.AddUniqueDynamic(this, &UCombatStatRowWidget::HandleClicked);
    }
    ApplyBar();
}

void UCombatStatRowWidget::SetTexts(const FText& Name, const FText& Value, const FText& Share, const FText& Detail)
{
    if (Text_Name) Text_Name->SetText(Name);
    if (Text_Value) Text_Value->SetText(Value);
    if (Text_Share) Text_Share->SetText(Share);
    if (Text_Detail)
    {
        Text_Detail->SetText(Detail);
        Text_Detail->SetVisibility(Detail.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    }
}

void UCombatStatRowWidget::SetNameColor(const FLinearColor& Color)
{
    NameColor = Color;
    if (Text_Name && !bDeadShown) Text_Name->SetColorAndOpacity(Color);
}

void UCombatStatRowWidget::SetBar(float Ratio, const FLinearColor& Color, bool bSnap)
{
    BarTarget = FMath::Clamp(Ratio, 0.f, 1.f);
    if (BarFill) BarFill->SetBrushColor(Color);
    if (!bSnap) return;
    BarShown = BarTarget;
    ApplyBar();
}

void UCombatStatRowWidget::ApplyBar()
{
    UHorizontalBoxSlot* Fill = BarFill ? Cast<UHorizontalBoxSlot>(BarFill->Slot) : nullptr;
    UHorizontalBoxSlot* Space = BarSpace ? Cast<UHorizontalBoxSlot>(BarSpace->Slot) : nullptr;
    if (!Fill || !Space) return;
    // The two slots split the track, so the bar keeps its ratio at any width or UI scale.
    // 두 슬롯이 막대 자리를 나누므로 어떤 폭과 UI 배율에서도 비율을 유지합니다.
    FSlateChildSize Size(ESlateSizeRule::Fill);
    Size.Value = BarShown;
    Fill->SetSize(Size);
    Size.Value = 1.f - BarShown;
    Space->SetSize(Size);
    BarFill->SetVisibility(BarShown > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UCombatStatRowWidget::SetOffset(float Offset, bool bSnap)
{
    OffsetTarget = Offset;
    if (!bSnap) return;
    OffsetShown = Offset;
    SetRenderTranslation(FVector2D(0.0, OffsetShown));
}

void UCombatStatRowWidget::SetDead(bool bDead)
{
    bDeadShown = bDead;
    if (Image_Portrait) Image_Portrait->SetColorAndOpacity(bDead ? DeadTint : FLinearColor::White);
    if (Image_Dead) Image_Dead->SetVisibility(bDead ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (Text_Name) Text_Name->SetColorAndOpacity(bDead ? DeadInk : NameColor);
}

void UCombatStatRowWidget::SetClickable(bool bClickable)
{
    if (Button_Row) Button_Row->SetVisibility(bClickable ? ESlateVisibility::Visible : ESlateVisibility::SelfHitTestInvisible);
}

void UCombatStatRowWidget::SetIndent(float Indent)
{
    if (!IndentSize) return;
    IndentSize->SetWidthOverride(FMath::Max(0.f, Indent));
    IndentSize->SetVisibility(Indent > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

bool UCombatStatRowWidget::Advance(float DeltaSeconds)
{
    bool bMoving = false;
    if (BarShown != BarTarget)
    {
        BarShown = FMath::FInterpTo(BarShown, BarTarget, DeltaSeconds, BarSpeed);
        if (FMath::IsNearlyEqual(BarShown, BarTarget, 0.002f)) BarShown = BarTarget;
        else bMoving = true;
        ApplyBar();
    }
    if (OffsetShown != OffsetTarget)
    {
        OffsetShown = FMath::FInterpTo(OffsetShown, OffsetTarget, DeltaSeconds, SlideSpeed);
        if (FMath::IsNearlyEqual(OffsetShown, OffsetTarget, 0.25f)) OffsetShown = OffsetTarget;
        else bMoving = true;
        SetRenderTranslation(FVector2D(0.0, OffsetShown));
    }
    return bMoving;
}

float UCombatStatRowWidget::GetRowHeight() const
{
    return RowSize && RowSize->GetHeightOverride() > 0.f ? RowSize->GetHeightOverride() : 40.f;
}

void UCombatStatRowWidget::HandleClicked()
{
    OnRowClicked.ExecuteIfBound(Key);
}
