#include "TownChoiceBakeLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Commandlets/WheatShopLayout.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "UI/Gameplay/TownChoiceWidget.h"
#include "UI/Theme/JourneyUIStyle.h"
#include "UI/Theme/ProjectATextBlock.h"

namespace TownChoiceLayout
{
    using WheatLayout::Box;
    using WheatLayout::Label;
    using WheatLayout::Place;

    const FColor Gold(244, 203, 129);
    const FColor Ivory(251, 241, 219);
    const FColor Sage(180, 211, 202);
    const FColor Jade(130, 231, 208);
    const FColor Ink(8, 32, 37);
    const FColor Rim(172, 144, 96);

    UCanvasPanel* Stage(UWidgetTree* Tree, float Width, float Height, bool bScale)
    {
        USizeBox* Size = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("StageSize"));
        Size->SetWidthOverride(Width);
        Size->SetHeightOverride(Height);
        if (bScale)
        {
            UScaleBox* Fit = Tree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("ScreenFit"));
            Fit->SetStretch(EStretch::ScaleToFit);
            UScaleBoxSlot* Slot = CastChecked<UScaleBoxSlot>(Fit->AddChild(Size));
            Slot->SetHorizontalAlignment(HAlign_Center);
            Slot->SetVerticalAlignment(VAlign_Center);
            Tree->RootWidget = Fit;
        }
        else Tree->RootWidget = Size;
        UCanvasPanel* Canvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Stage"));
        Size->SetContent(Canvas);
        return Canvas;
    }

    void Heading(UTextBlock* Text, const UJourneyUIStyle& Style)
    {
        FSlateFontInfo Font = Text->GetFont();
        Font.FontObject = Style.HeadingFont;
        Font.TypefaceFontName = NAME_None;
        Text->SetFont(Font);
    }

    void Button(UCanvasPanel* Canvas, const FButtonStyle& Style, const TCHAR* Name, const TCHAR* Caption, const TCHAR* Text, float X, float Y, float Width)
    {
        UButton* Action = CastChecked<UButton>(Place(Canvas, UButton::StaticClass(), Name, X, Y, Width, 58));
        Action->SetStyle(Style);
        Action->SetCursor(EMouseCursor::Hand);
        UWidgetTree* Tree = CastChecked<UWidgetTree>(Canvas->GetOuter());
        UTextBlock* Title = Tree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), FName(Caption));
        Title->bIsVariable = true;
        Title->SetText(FText::FromString(Text));
        Title->SetColorAndOpacity(FSlateColor::UseForeground());
        FSlateFontInfo Font = Title->GetFont();
        Font.Size = 19;
        Title->SetFont(Font);
        UButtonSlot* Slot = CastChecked<UButtonSlot>(Action->AddChild(Title));
        Slot->SetHorizontalAlignment(HAlign_Center);
        Slot->SetVerticalAlignment(VAlign_Center);
    }

    void Preview(UWidgetTree* Tree, UCanvasPanel* Canvas, float X, float Y, float Width, float Height)
    {
        UScaleBox* Portrait = CastChecked<UScaleBox>(Place(Canvas, UScaleBox::StaticClass(), TEXT("Portrait"), X, Y, Width, Height));
        Portrait->SetStretch(EStretch::ScaleToFill);
        Portrait->SetClipping(EWidgetClipping::ClipToBounds);
        UImage* Image = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("TownPreview"));
        Image->bIsVariable = true;
        Image->SetVisibility(ESlateVisibility::Hidden);
        UScaleBoxSlot* Slot = CastChecked<UScaleBoxSlot>(Portrait->AddChild(Image));
        Slot->SetHorizontalAlignment(HAlign_Center);
        Slot->SetVerticalAlignment(VAlign_Center);
    }

    void Thumbnail(UWidgetTree* Tree)
    {
        UCanvasPanel* Canvas = Stage(Tree, 128, 112, false);
        Box(Canvas, TEXT("CurrentPageFrame"), 4, 18, 120, 92, Gold);
        Box(Canvas, TEXT("Inset"), 7, 21, 114, 86, Ink);
        Preview(Tree, Canvas, 8, 22, 112, 84);
        UButton* Action = CastChecked<UButton>(Place(Canvas, UButton::StaticClass(), TEXT("Button_BrowseTown"), 4, 18, 120, 92));
        FButtonStyle Style = Action->GetStyle();
        Style.Normal = FSlateRoundedBoxBrush(FLinearColor::Transparent, 0.f, FLinearColor::FromSRGBColor(Rim), 1.f);
        Style.Hovered = FSlateRoundedBoxBrush(FLinearColor(1.f, 0.85f, 0.56f, 0.12f), 0.f, FLinearColor::FromSRGBColor(Ivory), 3.f);
        Style.Pressed = FSlateRoundedBoxBrush(FLinearColor::Transparent, 0.f, FLinearColor::FromSRGBColor(Jade), 3.f);
        Action->SetStyle(Style);
        Action->SetCursor(EMouseCursor::Hand);
    }

    void Card(UWidgetTree* Tree, const UJourneyUIStyle& Style)
    {
        UCanvasPanel* Canvas = Stage(Tree, 464, 704, false);
        Box(Canvas, TEXT("Frame"), 16, 0, 432, 704, Rim);
        Box(Canvas, TEXT("Paper"), 17, 1, 430, 702, Ink);
        Box(Canvas, TEXT("PreviewInset"), 28, 12, 408, 544, FColor(4, 22, 26));
        Label(Canvas, TEXT("PreviewNote"), TEXT("전경을 불러오는 중"), 28, 266, 408, 36, 18, Sage, ETextJustify::Center);
        Preview(Tree, Canvas, 28, 12, 408, 544);
        Heading(Label(Canvas, TEXT("TownName"), TEXT("마을 이름"), 86, 566, 292, 52, 28, Ivory, ETextJustify::Center), Style);
        Label(Canvas, TEXT("Votes"), TEXT(""), 382, 576, 54, 36, 18, Jade, ETextJustify::Right);
        Button(Canvas, Style.Primary, TEXT("Button_ChooseTown"), TEXT("ChoiceCaption"), TEXT("이곳으로 이동"), 28, 628, 408);
    }

    void Screen(UWidgetTree* Tree, const UJourneyUIStyle& Style)
    {
        UCanvasPanel* Canvas = Stage(Tree, 1540, 940, true);
        UBorder* Panel = Box(Canvas, TEXT("PageFrame"), 16, 16, 1508, 908, FColor::White);
        Panel->SetBrush(Style.Panel);
        Panel->SetVisibility(ESlateVisibility::Visible);
        Heading(Label(Canvas, TEXT("Title"), TEXT("다음 마을 선택"), 460, 38, 620, 64, 36, Gold, ETextJustify::Center), Style);
        Label(Canvas, TEXT("ChoiceSummary"), TEXT("다음에 방문할 마을을 선택하세요."), 110, 103, 1320, 34, 18, Sage, ETextJustify::Center);
        Button(Canvas, Style.Action, TEXT("Button_PreviousTowns"), TEXT("PreviousCaption"), TEXT("이전"), 1124, 42, 122);
        Label(Canvas, TEXT("PageNumber"), TEXT("1 / 3"), 1246, 57, 114, 34, 19, Gold, ETextJustify::Center);
        Button(Canvas, Style.Action, TEXT("Button_NextTowns"), TEXT("NextCaption"), TEXT("다음"), 1360, 42, 122);

        // Collapsing the thumbnail row gives single-page choices the full card height.
        // 한 페이지일 때는 썸네일 줄을 접어 카드가 전체 높이를 사용합니다.
        UVerticalBox* Content = CastChecked<UVerticalBox>(Place(Canvas, UVerticalBox::StaticClass(), TEXT("ChoiceContent"), 44, 154, 1452, 704));
        UScaleBox* Fit = Tree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("CardFit"));
        Fit->SetStretch(EStretch::ScaleToFit);
        Content->AddChildToVerticalBox(Fit)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        USizeBox* Viewport = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CardViewport"));
        Viewport->bIsVariable = true;
        Viewport->SetWidthOverride(1392);
        Viewport->SetHeightOverride(704);
        Viewport->SetClipping(EWidgetClipping::ClipToBounds);
        UScaleBoxSlot* FitSlot = CastChecked<UScaleBoxSlot>(Fit->AddChild(Viewport));
        FitSlot->SetHorizontalAlignment(HAlign_Center);
        FitSlot->SetVerticalAlignment(VAlign_Center);
        UOverlay* Strip = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Strip"));
        Viewport->SetContent(Strip);
        for (const TCHAR* Name : { TEXT("OutgoingCards"), TEXT("TownCards") })
        {
            UHorizontalBox* Cards = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), FName(Name));
            Cards->bIsVariable = true;
            UOverlaySlot* Slot = Strip->AddChildToOverlay(Cards);
            Slot->SetHorizontalAlignment(HAlign_Center);
            Slot->SetVerticalAlignment(VAlign_Center);
        }
        UHorizontalBox* Thumbnails = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Thumbnails"));
        Thumbnails->bIsVariable = true;
        UVerticalBoxSlot* ThumbSlot = Content->AddChildToVerticalBox(Thumbnails);
        ThumbSlot->SetHorizontalAlignment(HAlign_Center);
        ThumbSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        Label(Canvas, TEXT("ChoiceMessage"), TEXT(""), 58, 870, 1424, 34, 18, Gold, ETextJustify::Center);
    }
}

bool UTownChoiceBakeLibrary::BakeTownChoices(bool bOverwrite, bool bDryRun)
{
    const UJourneyUIStyle* Style = LoadObject<UJourneyUIStyle>(nullptr, TEXT("/Game/User_JeHoon/UI/Shared/DA_JourneyStyle.DA_JourneyStyle"));
    if (!Style || !Style->HeadingFont)
    {
        UE_LOG(LogTemp, Error, TEXT("다음 마을 선택에 필요한 공통 스타일 또는 글꼴을 찾지 못했습니다."));
        return false;
    }
    const FString Folder = TEXT("/Game/User_JeHoon/UI/Gameplay");
    const auto Bake = [&](bool bCheckOnly)
    {
        const UiBake::FOptions Options{bOverwrite, bCheckOnly};
        const auto Card = [Style](UWidgetTree* Tree) { TownChoiceLayout::Card(Tree, *Style); };
        const auto Screen = [Style](UWidgetTree* Tree) { TownChoiceLayout::Screen(Tree, *Style); };
        return WheatLayout::BakeAt(Folder, UTownChoiceCard::StaticClass(), TEXT("WBP_TownChoiceCard"), Options, Card)
            && WheatLayout::BakeAt(Folder, UTownChoiceThumbnail::StaticClass(), TEXT("WBP_TownChoiceThumbnail"), Options, TownChoiceLayout::Thumbnail)
            && WheatLayout::BakeAt(Folder, UTownChoiceWidget::StaticClass(), TEXT("WBP_TownChoiceWidget"), Options, Screen);
    };
    return Bake(true)
        && (bDryRun || Bake(false));
}
