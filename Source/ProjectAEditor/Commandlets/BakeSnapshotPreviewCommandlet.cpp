#include "BakeSnapshotPreviewCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Blueprint/WidgetTree.h"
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
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "FileHelpers.h"
#include "PvpPortraitStageBake.h"
#include "UI/Gameplay/SnapshotPreviewWidget.h"
#include "UI/Theme/JourneyUIStyle.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "WheatShopLayout.h"

namespace SnapshotLayout
{
    using WheatLayout::Box;
    using WheatLayout::Label;
    using WheatLayout::Place;
    const FColor Ivory(255, 242, 214);
    const FColor Gold(233, 192, 117);
    const FColor Coral(255, 161, 132);
    const FColor Jade(127, 232, 207);
    constexpr float RowHeight = 0.444f;

    // Bake one shared alpha ramp so a designer can tint or reposition the fade over each portrait.
    // 각 초상화에서 색과 위치를 편집할 수 있도록 공통 투명도 그라데이션을 굽습니다.
    bool PortraitFade(bool bCheckOnly, UTexture2D*& Texture)
    {
        const FString Path = TEXT("/Game/User_JeHoon/UI/Gameplay/T_PortraitFade");
        if (!UiBake::Inspect(Path, {false, bCheckOnly}, Texture)) return false;
        if (Texture || bCheckOnly) return true;
        Texture = NewObject<UTexture2D>(CreatePackage(*Path), TEXT("T_PortraitFade"), RF_Public | RF_Standalone);
        FColor Ramp[128];
        for (int32 Y = 0; Y < UE_ARRAY_COUNT(Ramp); ++Y)
        {
            const float Alpha = FMath::SmoothStep(0.f, 1.f, Y / 127.f);
            Ramp[Y] = FColor(255, 255, 255, FMath::RoundToInt(Alpha * 255.f));
        }
        Texture->Source.Init(1, UE_ARRAY_COUNT(Ramp), 1, 1, TSF_BGRA8, reinterpret_cast<const uint8*>(Ramp));
        Texture->CompressionSettings = TC_EditorIcon;
        Texture->LODGroup = TEXTUREGROUP_UI;
        Texture->MipGenSettings = TMGS_NoMipmaps;
        Texture->AddressY = TA_Clamp;
        Texture->NeverStream = true;
        Texture->PostEditChange();
        FAssetRegistryModule::AssetCreated(Texture);
        Texture->MarkPackageDirty();
        return UEditorLoadingAndSavingUtils::SavePackages({Texture->GetOutermost()}, false);
    }

    void Anchor(UWidget* Widget, float Top, float Bottom, FMargin Inset)
    {
        UCanvasPanelSlot* Slot = CastChecked<UCanvasPanelSlot>(Widget->Slot);
        Slot->SetAnchors(FAnchors(0, Top, 1, Bottom));
        Slot->SetOffsets(Inset);
    }

    void FitSection(UCanvasPanel* Canvas, const TCHAR* Name, UWidget* Content, float Top, float Bottom)
    {
        UScaleBox* Fit = CastChecked<UScaleBox>(Place(Canvas, UScaleBox::StaticClass(), Name, 0, 0, 0, 0));
        Anchor(Fit, Top, Bottom, FMargin(12, Top == 0.f ? 14 : 0, 12, Bottom == 1.f ? 14 : 0));
        Fit->SetStretch(EStretch::ScaleToFit);
        UScaleBoxSlot* Slot = CastChecked<UScaleBoxSlot>(Fit->AddChild(Content));
        Slot->SetHorizontalAlignment(HAlign_Center);
        Slot->SetVerticalAlignment(VAlign_Center);
    }

    void Heading(UTextBlock* Block, const UJourneyUIStyle& Style)
    {
        FSlateFontInfo Font = Block->GetFont();
        Font.FontObject = Style.HeadingFont;
        Font.TypefaceFontName = NAME_None;
        Block->SetFont(Font);
    }

    void BuildRow(UWidgetTree* Tree, UCanvasPanel* Canvas, const UJourneyUIStyle& Style, UTexture2D* Fade, bool bEnemy)
    {
        const FString Side = bEnemy ? TEXT("Opponent") : TEXT("Ally");
        const FColor Accent = bEnemy ? Coral : Jade;
        const FColor Edge = bEnemy ? FColor(193, 112, 85) : FColor(71, 162, 153);
        const FColor Ink = bEnemy ? FColor(35, 21, 27) : FColor(7, 32, 37);
        UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), FName(*(Side + TEXT("Row"))));
        FitSection(Canvas, *(Side + TEXT("Fit")), Row, bEnemy ? 0.f : 1.f - RowHeight, bEnemy ? RowHeight : 1.f);
        for (int32 Index = 0; Index < 4; ++Index)
        {
            const FString Suffix = FString::Printf(TEXT("_%d"), Index);
            const FString Key = Side + Suffix;
            const FString Prefix = bEnemy ? TEXT("") : TEXT("Ally");
            USizeBox* Tile = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), FName(*Key));
            Tile->bIsVariable = true;
            Tile->SetWidthOverride(400);
            Tile->SetHeightOverride(466);
            Row->AddChildToHorizontalBox(Tile)->SetPadding(FMargin(10, 0));
            UCanvasPanel* Panel = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(*(Key + TEXT("Panel"))));
            Tile->SetContent(Panel);
            Box(Panel, *(Key + TEXT("Frame")), 0, 0, 400, 466, Edge);
            Box(Panel, *(Key + TEXT("Fill")), 2, 2, 396, 462, Ink);
            Label(Panel, *(Prefix + TEXT("PortraitStatus") + Suffix), TEXT("초상화 준비 중"), 20, 175, 360, 36, 18, Ivory, ETextJustify::Center);
            UWidget* Portrait = Place(Panel, UImage::StaticClass(), *(Prefix + TEXT("Portrait") + Suffix), 3, 3, 394, 394);
            Portrait->SetVisibility(ESlateVisibility::Hidden);
            UImage* Shadow = CastChecked<UImage>(Place(Panel, UImage::StaticClass(), *(Key + TEXT("Fade")), 3, 260, 394, 137));
            Shadow->SetBrushFromTexture(Fade);
            Shadow->SetColorAndOpacity(FLinearColor::FromSRGBColor(Ink));
            Shadow->SetVisibility(ESlateVisibility::HitTestInvisible);
            Box(Panel, *(Key + TEXT("Band")), 2, 2, 396, 3, Accent);
            Box(Panel, *(Key + TEXT("LeftRule")), 34, 427, 96, 1, Edge);
            Box(Panel, *(Key + TEXT("RightRule")), 270, 427, 96, 1, Edge);
            Box(Panel, *(Key + TEXT("LeftGem")), 128, 424, 7, 7, Gold)->SetRenderTransformAngle(45.f);
            Box(Panel, *(Key + TEXT("RightGem")), 265, 424, 7, 7, Gold)->SetRenderTransformAngle(45.f);
            Heading(Label(Panel, *(Key + TEXT("Name")), TEXT("이름"), 14, 361, 372, 45, 26, Ivory, ETextJustify::Center), Style);
            Label(Panel, *(Key + TEXT("Class")), TEXT("직업"), 140, 411, 120, 34, 19, Accent, ETextJustify::Center);
        }
    }

    void Build(UWidgetTree* Tree, const UJourneyUIStyle& Style, UTexture2D* Fade)
    {
        UCanvasPanel* Root = WheatLayout::Root(Tree);
        Anchor(Box(Root, TEXT("Dusk"), 0, 0, 0, 0, FColor(4, 13, 23, 156)), 0.f, 1.f, FMargin(0));
        BuildRow(Tree, Root, Style, Fade, true);
        BuildRow(Tree, Root, Style, Fade, false);

        USizeBox* Center = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CenterSize"));
        Center->SetWidthOverride(1660);
        Center->SetHeightOverride(120);
        FitSection(Root, TEXT("CenterFit"), Center, RowHeight, 1.f - RowHeight);
        UCanvasPanel* Canvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CenterPanel"));
        Center->SetContent(Canvas);
        Box(Canvas, TEXT("LeftWing"), 0, 55, 388, 1, Gold);
        Box(Canvas, TEXT("RightWing"), 1272, 55, 388, 1, Gold);
        Box(Canvas, TEXT("LeftTip"), 0, 51, 9, 9, Gold)->SetRenderTransformAngle(45.f);
        Box(Canvas, TEXT("RightTip"), 1651, 51, 9, 9, Gold)->SetRenderTransformAngle(45.f);
        Heading(Label(Canvas, TEXT("OpponentHeading"), TEXT("상대 파티"), 390, 33, 204, 46, 24, Coral, ETextJustify::Center), Style);
        Heading(Label(Canvas, TEXT("PartyHeading"), TEXT("우리 파티"), 1066, 33, 204, 46, 24, Jade, ETextJustify::Center), Style);
        UImage* LeftStar = CastChecked<UImage>(Place(Canvas, UImage::StaticClass(), TEXT("LeftStar"), 595, 35, 40, 40));
        UImage* RightStar = CastChecked<UImage>(Place(Canvas, UImage::StaticClass(), TEXT("RightStar"), 1025, 35, 40, 40));
        LeftStar->SetBrush(Style.Toggle.CheckedImage);
        RightStar->SetBrush(Style.Toggle.CheckedImage);
        UButton* Start = CastChecked<UButton>(Place(Canvas, UButton::StaticClass(), TEXT("Button_StartSnapshotCombat"), 665, 21, 330, 68));
        Start->SetStyle(Style.Primary);
        UTextBlock* Caption = Tree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("StartCaption"));
        FSlateFontInfo Font = Caption->GetFont();
        Font.Size = 25;
        Caption->SetFont(Font);
        Heading(Caption, Style);
        Caption->SetText(FText::FromString(TEXT("전투 시작")));
        Caption->SetColorAndOpacity(FSlateColor::UseForeground());
        UButtonSlot* ButtonSlot = CastChecked<UButtonSlot>(Start->AddChild(Caption));
        ButtonSlot->SetHorizontalAlignment(HAlign_Center);
        ButtonSlot->SetVerticalAlignment(VAlign_Center);
        Label(Canvas, TEXT("SnapshotMessage"), TEXT(""), 200, 91, 1260, 28, 15, Ivory, ETextJustify::Center);
    }
}

int32 UBakeSnapshotPreviewCommandlet::Main(const FString& Params)
{
    const bool bReplace = FParse::Param(*Params, TEXT("Replace"));
    const bool bReplaceLayout = bReplace || FParse::Param(*Params, TEXT("ReplaceLayout"));
    const UJourneyUIStyle* Style = LoadObject<UJourneyUIStyle>(nullptr, TEXT("/Game/User_JeHoon/UI/Shared/DA_JourneyStyle.DA_JourneyStyle"));
    if (!Style || !Style->HeadingFont)
    {
        UE_LOG(LogTemp, Error, TEXT("PvP 미리보기의 공통 스타일 또는 글꼴을 찾지 못했습니다."));
        return 1;
    }
    return UiBake::Run(Params, [bReplace, bReplaceLayout, Style](bool bCheckOnly)
    {
        UTexture2D* Fade = nullptr;
        if (!BakePvpPortraitStage({bReplace, bCheckOnly}) || !SnapshotLayout::PortraitFade(bCheckOnly, Fade)) return false;
        const UiBake::FOptions Options{bReplaceLayout, bCheckOnly};
        return WheatLayout::BakeAt(TEXT("/Game/User_JeHoon/UI/Gameplay"), USnapshotPreviewWidget::StaticClass(), TEXT("WBP_SnapshotPreview"), Options, [Style, Fade](UWidgetTree* Tree)
        {
            SnapshotLayout::Build(Tree, *Style, Fade);
        });
    });
}
