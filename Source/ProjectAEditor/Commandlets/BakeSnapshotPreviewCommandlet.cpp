#include "BakeSnapshotPreviewCommandlet.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "PvpPortraitStageBake.h"
#include "UI/Gameplay/SnapshotPreviewWidget.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "WheatShopLayout.h"

namespace SnapshotLayout
{
    using WheatLayout::Box;
    using WheatLayout::Label;
    using WheatLayout::Place;
    const FColor Ivory(252, 237, 203);
    const FColor Gold(249, 206, 129);
    const FColor Mist(189, 213, 211);
    const FColor Coral(252, 162, 130);
    const FColor Jade(142, 226, 201);

    void BuildRow(UWidgetTree* Tree, UCanvasPanel* Canvas, bool bEnemy)
    {
        const FString Side = bEnemy ? TEXT("Opponent") : TEXT("Ally");
        UHorizontalBox* Row = CastChecked<UHorizontalBox>(Place(Canvas, UHorizontalBox::StaticClass(), *(Side + TEXT("Row")), 530, bEnemy ? 68 : 414, 0, 0));
        UCanvasPanelSlot* RowSlot = CastChecked<UCanvasPanelSlot>(Row->Slot);
        RowSlot->SetAlignment(FVector2D(0.5f, 0.f));
        RowSlot->SetAutoSize(true);
        for (int32 Index = 0; Index < 4; ++Index)
        {
            const FString Suffix = FString::Printf(TEXT("_%d"), Index);
            const FString Key = Side + Suffix;
            USizeBox* Tile = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), FName(*Key));
            Tile->bIsVariable = true;
            Tile->SetWidthOverride(236);
            Tile->SetHeightOverride(bEnemy ? 286 : 86);
            Row->AddChildToHorizontalBox(Tile)->SetPadding(FMargin(6, 0));
            UCanvasPanel* Panel = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(*(Key + TEXT("Panel"))));
            Tile->SetContent(Panel);
            Box(Panel, *(Key + TEXT("Frame")), 0, 0, 236, bEnemy ? 286 : 86, bEnemy ? FColor(129, 85, 63) : FColor(61, 100, 99));
            Box(Panel, *(Key + TEXT("Fill")), 1, 1, 234, bEnemy ? 284 : 84, bEnemy ? FColor(41, 35, 35) : FColor(22, 51, 54));
            Box(Panel, *(Key + TEXT("Band")), 0, 0, 236, 3, bEnemy ? Coral : Jade);
            if (bEnemy)
            {
                Label(Panel, *(TEXT("PortraitStatus") + Suffix), TEXT("초상화 준비 중"), 16, 90, 204, 32, 16, Mist, ETextJustify::Center);
                UWidget* Portrait = Place(Panel, UImage::StaticClass(), *(TEXT("Portrait") + Suffix), 20, 8, 196, 196);
                Portrait->SetVisibility(ESlateVisibility::Hidden);
            }
            const float Top = bEnemy ? 210 : 10;
            Label(Panel, *(Key + TEXT("Name")), TEXT("이름"), 12, Top, 140, 32, 18, Ivory);
            Label(Panel, *(Key + TEXT("Class")), TEXT("직업"), 154, Top + 3, 70, 30, 16, bEnemy ? Coral : Jade, ETextJustify::Right);
            Label(Panel, *(Key + TEXT("Stats")), TEXT("HP    ·    속도"), 8, Top + 35, 220, 32, 15, Mist, ETextJustify::Center);
        }
    }

    void Build(UWidgetTree* Tree)
    {
        UScaleBox* Fit = Tree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("FitPreview"));
        Tree->RootWidget = Fit;
        Fit->SetStretch(EStretch::ScaleToFit);
        Fit->SetStretchDirection(EStretchDirection::DownOnly);
        USizeBox* Size = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PreviewSize"));
        Size->SetWidthOverride(1060);
        Size->SetHeightOverride(630);
        UScaleBoxSlot* Center = CastChecked<UScaleBoxSlot>(Fit->AddChild(Size));
        Center->SetHorizontalAlignment(HAlign_Center);
        Center->SetVerticalAlignment(VAlign_Center);
        UCanvasPanel* Canvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("PreviewLayout"));
        Size->SetContent(Canvas);
        Box(Canvas, TEXT("OuterEdge"), 0, 0, 1060, 630, FColor(162, 128, 80));
        Box(Canvas, TEXT("Ground"), 2, 2, 1056, 626, FColor(11, 29, 33));
        Box(Canvas, TEXT("HeaderLeft"), 40, 35, 385, 1, FColor(126, 99, 66));
        Box(Canvas, TEXT("HeaderRight"), 635, 35, 385, 1, FColor(126, 99, 66));
        Label(Canvas, TEXT("OpponentHeading"), TEXT("PvP 상대"), 430, 14, 200, 44, 26, Gold, ETextJustify::Center);
        BuildRow(Tree, Canvas, true);
        Label(Canvas, TEXT("PartyHeading"), TEXT("우리 파티"), 430, 367, 200, 38, 20, Jade, ETextJustify::Center);
        BuildRow(Tree, Canvas, false);
        UButton* Start = CastChecked<UButton>(Place(Canvas, UButton::StaticClass(), TEXT("Button_StartSnapshotCombat"), 380, 520, 300, 56));
        FButtonStyle Style = Start->GetStyle();
        Style.SetNormal(FSlateRoundedBoxBrush(FLinearColor::FromSRGBColor(Gold), 5.f));
        Style.SetHovered(FSlateRoundedBoxBrush(FLinearColor::FromSRGBColor(Ivory), 5.f));
        Style.SetPressed(FSlateRoundedBoxBrush(FLinearColor::FromSRGBColor(FColor(204, 151, 87)), 5.f));
        Start->SetStyle(Style);
        UTextBlock* Caption = Tree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("StartCaption"));
        FSlateFontInfo Font = Caption->GetFont();
        Font.Size = 21;
        Font.TypefaceFontName = TEXT("Bold");
        Caption->SetFont(Font);
        Caption->SetText(FText::FromString(TEXT("전투 시작")));
        Caption->SetColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(FColor(34, 29, 21))));
        UButtonSlot* ButtonSlot = CastChecked<UButtonSlot>(Start->AddChild(Caption));
        ButtonSlot->SetHorizontalAlignment(HAlign_Center);
        ButtonSlot->SetVerticalAlignment(VAlign_Center);
        Label(Canvas, TEXT("SnapshotMessage"), TEXT(""), 28, 582, 1004, 40, 15, Mist, ETextJustify::Center);
    }
}

int32 UBakeSnapshotPreviewCommandlet::Main(const FString& Params)
{
    const bool bReplace = FParse::Param(*Params, TEXT("Replace"));
    if (!BakePvpPortraitStage(bReplace)) return 1;
    UClass* Screen = WheatLayout::BakeAt(TEXT("/Game/User_JeHoon/UI/Gameplay"), USnapshotPreviewWidget::StaticClass(), TEXT("WBP_SnapshotPreview"), bReplace, SnapshotLayout::Build);
    return Screen ? 0 : 1;
}
