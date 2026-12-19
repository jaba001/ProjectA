#include "BakeOptionsWidgetCommandlet.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CheckBox.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/Font.h"
#include "UI/MainMenu/OptionsWidget.h"
#include "UI/Theme/DemonicUITheme.h"
#include "UI/Theme/JourneyUIStyle.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "WheatShopLayout.h"

namespace OptionsLayout
{
    using WheatLayout::Box;
    using WheatLayout::Label;
    using WheatLayout::Place;

    const FColor Gold(255, 211, 135);
    const FColor Sage(178, 204, 190);
    const FColor Rule(202, 165, 94, 156);
    constexpr float ControlX = 324.f;
    constexpr float ControlWidth = 394.f;
    constexpr float ControlHeight = 62.f;

    void Stretch(UWidget* Widget)
    {
        UCanvasPanelSlot* Slot = CastChecked<UCanvasPanelSlot>(Widget->Slot);
        Slot->SetAnchors(FAnchors(0, 0, 1, 1));
        Slot->SetOffsets(FMargin(0.f));
    }

    void Heading(UTextBlock* Text, const UJourneyUIStyle& Style)
    {
        FSlateFontInfo Font = Text->GetFont();
        Font.FontObject = Style.HeadingFont;
        Font.TypefaceFontName = TEXT("Default");
        Text->SetFont(Font);
    }

    void Section(UCanvasPanel* Panel, const UJourneyUIStyle& Style, const FString& Name, const TCHAR* Text, float Y, float LineStart)
    {
        Heading(Label(Panel, *Name, Text, 52, Y, 140, 46, 26, Gold), Style);
        Box(Panel, *(Name + TEXT("Rule")), LineStart, Y + 21, 714 - LineStart, 1.5f, Rule);
        Box(Panel, *(Name + TEXT("Tip")), 711, Y + 18, 7, 7, Gold)->SetRenderTransformAngle(45.f);
    }

    void Row(UCanvasPanel* Panel, const FString& Name, const TCHAR* Title, const TCHAR* Hint, float Y)
    {
        Label(Panel, *(Name + TEXT("Label")), Title, 54, Y - 3, 264, 37, 21);
        Label(Panel, *(Name + TEXT("Hint")), Hint, 54, Y + 36, 258, 28, 15, Sage);
    }

    void Selector(UCanvasPanel* Panel, const TCHAR* Name, float Y)
    {
        UComboBoxString* Control = CastChecked<UComboBoxString>(Place(Panel, UDemonicComboBoxString::StaticClass(), Name, ControlX, Y, ControlWidth, ControlHeight));
        Control->SetContentPadding(FMargin(20, 8));
        Control->SetMaxListHeight(286.f);
        Control->SetCursor(EMouseCursor::Hand);
        FComboBoxStyle Style = Control->GetWidgetStyle();
        Style.ComboButtonStyle.DownArrowImage.SetImageSize(FVector2D(16, 12));
        Style.MenuRowPadding = FMargin(14, 7);
        Control->SetWidgetStyle(Style);
        // The combo font is a designer property with no runtime setter.
        // 콤보 상자의 글꼴은 런타임 설정 함수가 없는 디자이너 속성입니다.
        if (FStructProperty* Font = FindFProperty<FStructProperty>(UComboBoxString::StaticClass(), TEXT("Font"))) Font->ContainerPtrToValuePtr<FSlateFontInfo>(Control)->Size = 20;
    }

    void Toggle(UCanvasPanel* Panel, const UJourneyUIStyle& Style, float Y)
    {
        UCheckBox* Check = CastChecked<UCheckBox>(Place(Panel, UCheckBox::StaticClass(), TEXT("VSyncCheck"), ControlX, Y, ControlWidth, ControlHeight));
        Check->SetCursor(EMouseCursor::Hand);
        Check->SetToolTipText(FText::FromString(TEXT("화면 찢어짐을 줄이지만 입력 반응이 느려질 수 있습니다.")));
        FCheckBoxStyle ToggleStyle = Style.Toggle;
        ToggleStyle.CheckBoxType = ESlateCheckBoxType::ToggleButton;
        ToggleStyle.Padding = FMargin(0.f);
        ToggleStyle.CheckedImage = ToggleStyle.UncheckedImage = Style.Action.Normal;
        ToggleStyle.CheckedHoveredImage = ToggleStyle.UncheckedHoveredImage = Style.Action.Hovered;
        ToggleStyle.CheckedPressedImage = ToggleStyle.UncheckedPressedImage = Style.Action.Pressed;
        Check->SetWidgetStyle(ToggleStyle);
        UWidgetTree* Tree = CastChecked<UWidgetTree>(Panel->GetOuter());
        UWidgetSwitcher* State = Tree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("VSyncState"));
        State->bIsVariable = true;
        State->SetVisibility(ESlateVisibility::HitTestInvisible);
        Check->SetContent(State);
        for (bool bOn : {false, true})
        {
            const FString Prefix = bOn ? TEXT("SyncOn") : TEXT("SyncOff");
            UCanvasPanel* Face = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(*Prefix));
            State->AddChild(Face);
            Label(Face, *(Prefix + TEXT("Value")), bOn ? TEXT("켜짐") : TEXT("꺼짐"), 20, 15, 180, 36, 20);
            UBorder* Track = Box(Face, *(Prefix + TEXT("Track")), 312, 15, 64, 32, FColor::White);
            Track->SetBrush(FSlateRoundedBoxBrush(bOn ? Style.Heading : FLinearColor::FromSRGBColor(FColor(12, 36, 39)), 16.f, bOn ? Style.Heading : Style.Muted, 1.f));
            UBorder* Thumb = Box(Face, *(Prefix + TEXT("Thumb")), bOn ? 348 : 316, 19, 24, 24, FColor::White);
            Thumb->SetBrush(FSlateRoundedBoxBrush(bOn ? FLinearColor::FromSRGBColor(FColor(14, 50, 50)) : Style.Muted, 12.f));
        }
    }

    void Action(UCanvasPanel* Panel, const FButtonStyle& Style, const TCHAR* Name, const TCHAR* Caption, const TCHAR* Text, float X, float Y, float Width)
    {
        UButton* Button = CastChecked<UButton>(Place(Panel, UButton::StaticClass(), Name, X, Y, Width, 68));
        Button->SetStyle(Style);
        Button->SetCursor(EMouseCursor::Hand);
        UWidgetTree* Tree = CastChecked<UWidgetTree>(Panel->GetOuter());
        UTextBlock* Title = Tree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), FName(Caption));
        Title->bIsVariable = true;
        Title->SetText(FText::FromString(Text));
        Title->SetColorAndOpacity(FSlateColor::UseForeground());
        FSlateFontInfo Font = Title->GetFont();
        Font.Size = 22;
        Title->SetFont(Font);
        UButtonSlot* Slot = CastChecked<UButtonSlot>(Button->AddChild(Title));
        Slot->SetHorizontalAlignment(HAlign_Center);
        Slot->SetVerticalAlignment(VAlign_Center);
    }

    void Settings(UCanvasPanel* Page, const UJourneyUIStyle& Style)
    {
        UCanvasPanel* Panel = CastChecked<UCanvasPanel>(Place(Page, UCanvasPanel::StaticClass(), TEXT("SettingsPanel"), 76, 75, 770, 795));
        Box(Panel, TEXT("SettingsFrame"), 0, 0, 770, 795, FColor::White)->SetBrush(Style.Panel);
        Heading(Label(Panel, TEXT("SettingsTitle"), TEXT("설정"), 245, 38, 280, 74, 42, Gold, ETextJustify::Center), Style);
        Box(Panel, TEXT("LeftRule"), 52, 73, 210, 2, Rule);
        Box(Panel, TEXT("RightRule"), 508, 73, 210, 2, Rule);
        CastChecked<UImage>(Place(Panel, UImage::StaticClass(), TEXT("LeftStar"), 267, 53, 42, 42))->SetBrush(Style.Toggle.CheckedImage);
        CastChecked<UImage>(Place(Panel, UImage::StaticClass(), TEXT("RightStar"), 461, 53, 42, 42))->SetBrush(Style.Toggle.CheckedImage);
        Section(Panel, Style, TEXT("DisplaySection"), TEXT("화면"), 126, 144);
        Row(Panel, TEXT("Mode"), TEXT("화면 모드"), TEXT("게임 화면 표시 방식"), 188);
        Selector(Panel, TEXT("WindowModeSelect"), 188);
        Row(Panel, TEXT("Resolution"), TEXT("해상도"), TEXT("게임 창 크기"), 278);
        Selector(Panel, TEXT("ResolutionSelect"), 278);
        Section(Panel, Style, TEXT("GraphicsSection"), TEXT("그래픽"), 378, 178);
        Row(Panel, TEXT("Quality"), TEXT("그래픽 품질"), TEXT("현재 세부 설정 유지"), 440);
        Selector(Panel, TEXT("QualitySelect"), 440);
        Row(Panel, TEXT("VSync"), TEXT("수직 동기화"), TEXT("화면 찢어짐 완화"), 530);
        UDemonicUITheme::Get().ApplyControls(CastChecked<UWidgetTree>(Page->GetOuter()));
        Toggle(Panel, Style, 530);
        Box(Panel, TEXT("FooterRule"), 52, 627, 666, 1.5f, Rule);
        Label(Panel, TEXT("Status"), TEXT("화면 모드와 해상도는 저장 전에 미리 볼 수 있습니다."), 52, 648, 666, 34, 17, Sage, ETextJustify::Center);
        Action(Panel, Style.Action, TEXT("CloseOptionsButton"), TEXT("CloseCaption"), TEXT("뒤로가기"), 52, 688, 284);
        Action(Panel, Style.Primary, TEXT("ApplyOptionsButton"), TEXT("ApplyCaption"), TEXT("적용 및 저장"), 354, 688, 364);
    }

    void Confirmation(UCanvasPanel* Page, const UJourneyUIStyle& Style)
    {
        UCanvasPanel* Panel = CastChecked<UCanvasPanel>(Place(Page, UCanvasPanel::StaticClass(), TEXT("VideoConfirmationPanel"), 0, 0, 1680, 945));
        Panel->SetVisibility(ESlateVisibility::Collapsed);
        Box(Panel, TEXT("Shade"), 0, 0, 1680, 945, FColor(3, 17, 20, 152));
        UCanvasPanel* Dialog = CastChecked<UCanvasPanel>(Place(Panel, UCanvasPanel::StaticClass(), TEXT("ConfirmDialog"), 477, 282, 726, 381));
        Box(Dialog, TEXT("ConfirmFrame"), 0, 0, 726, 381, FColor::White)->SetBrush(Style.Panel);
        Heading(Label(Dialog, TEXT("ConfirmTitle"), TEXT("이 화면 설정을 유지할까요?"), 42, 48, 642, 58, 31, Gold, ETextJustify::Center), Style);
        Label(Dialog, TEXT("VideoSummary"), TEXT("창 모드   ·   1280 × 720"), 52, 128, 622, 42, 23, FColor(246, 241, 222), ETextJustify::Center);
        UProgressBar* Bar = CastChecked<UProgressBar>(Place(Dialog, UProgressBar::StaticClass(), TEXT("ConfirmationTime"), 55, 190, 616, 6));
        FProgressBarStyle Meter;
        Meter.BackgroundImage = FSlateColorBrush(FColor(46, 78, 73));
        Meter.FillImage = FSlateColorBrush(Style.Heading);
        Bar->SetWidgetStyle(Meter);
        Bar->SetFillColorAndOpacity(FLinearColor::White);
        Bar->SetPercent(1.f);
        Label(Dialog, TEXT("ConfirmationText"), TEXT("15초 후 이전 설정으로 돌아갑니다."), 52, 216, 622, 38, 19, Sage, ETextJustify::Center);
        Action(Dialog, Style.Action, TEXT("RevertOptionsButton"), TEXT("RevertCaption"), TEXT("되돌리기"), 52, 268, 302);
        Action(Dialog, Style.Primary, TEXT("ConfirmOptionsButton"), TEXT("ConfirmCaption"), TEXT("유지 및 저장"), 372, 268, 302);
    }

    void Build(UWidgetTree* Tree, const UJourneyUIStyle& Style)
    {
        UCanvasPanel* Root = WheatLayout::Root(Tree);
        Stretch(Box(Root, TEXT("Matte"), 0, 0, 0, 0, FColor(7, 25, 28)));
        UScaleBox* Fit = CastChecked<UScaleBox>(Place(Root, UScaleBox::StaticClass(), TEXT("PageFit"), 0, 0, 0, 0));
        Stretch(Fit);
        Fit->SetStretch(EStretch::ScaleToFit);
        USizeBox* Size = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PageSize"));
        Size->SetWidthOverride(1680);
        Size->SetHeightOverride(945);
        UScaleBoxSlot* Slot = CastChecked<UScaleBoxSlot>(Fit->AddChild(Size));
        Slot->SetHorizontalAlignment(HAlign_Center);
        Slot->SetVerticalAlignment(VAlign_Center);
        UCanvasPanel* Page = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Page"));
        Size->SetContent(Page);
        UImage* Art = CastChecked<UImage>(Place(Page, UImage::StaticClass(), TEXT("BackdropImage"), 0, 0, 1680, 945));
        FSlateBrush Landscape = Style.Backdrop;
        Landscape.TintColor = FLinearColor::White;
        Art->SetBrush(Landscape);
        Art->SetVisibility(ESlateVisibility::HitTestInvisible);
        Settings(Page, Style);
        Confirmation(Page, Style);
    }
}

int32 UBakeOptionsWidgetCommandlet::Main(const FString& Params)
{
    const UJourneyUIStyle* Style = LoadObject<UJourneyUIStyle>(nullptr, TEXT("/Game/User_JeHoon/UI/Shared/DA_JourneyStyle.DA_JourneyStyle"));
    if (!Style || !Style->HeadingFont
        || !Style->Panel.GetResourceObject() || !Style->Backdrop.GetResourceObject()
        || !Style->Toggle.CheckedImage.GetResourceObject())
    {
        UE_LOG(LogTemp, Error, TEXT("설정 화면에 필요한 공통 글꼴과 그림을 불러오지 못했습니다."));
        return 1;
    }
    const bool bReplace = FParse::Param(*Params, TEXT("Replace"));
    const UiBake::FOptions Options{bReplace, FParse::Param(*Params, TEXT("DryRun"))};
    const bool bSuccess = WheatLayout::BakeAt(TEXT("/Game/User_JeHoon/UI/Shared"), UOptionsWidget::StaticClass(), TEXT("WBP_OptionsWidget"), Options, [Style](UWidgetTree* Tree)
    {
        OptionsLayout::Build(Tree, *Style);
    });
    return bSuccess ? 0 : 1;
}
