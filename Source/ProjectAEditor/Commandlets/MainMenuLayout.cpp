#include "MainMenuLayout.h"

#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/TextBlock.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"

namespace MainMenuLayout
{
    const FLinearColor Gold = FLinearColor::FromSRGBColor(FColor(255, 202, 94));
    const FLinearColor Ivory = FLinearColor::FromSRGBColor(FColor(255, 244, 220));

    void StyleButton(UButton& Button)
    {
        const FString Name = Button.GetName();
        FButtonStyle Style = Button.GetStyle();
        Style.Normal = FSlateNoResource();
        Style.Hovered = FSlateNoResource();
        Style.Pressed = FSlateNoResource();
        Style.Disabled = FSlateNoResource();
        Style.NormalPadding = FMargin(0.f);
        Style.PressedPadding = FMargin(0.f, 2.f, 0.f, -2.f);
        Style.NormalForeground = Ivory;
        Style.HoveredForeground = Gold;
        Style.PressedForeground = Gold;
        if (Name == TEXT("EditProfileName"))
        {
            Style.Normal = FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.085f, 0.08f), 3.f, Gold.CopyWithNewOpacity(0.38f), 1.f);
            Style.Hovered = FSlateRoundedBoxBrush(FLinearColor(0.06f, 0.19f, 0.17f), 3.f, Gold, 1.f);
            Style.Pressed = Style.Normal;
            Button.SetToolTipText(FText::FromString(TEXT("이름을 입력하고 엔터를 눌러 저장합니다.")));
        }
        if (Name == TEXT("Button_ConvertToSolo") || Name == TEXT("Button_ResumeSolo"))
        {
            Style.Normal = FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.09f, 0.09f), 4.f, Gold, 1.f);
            Style.Hovered = FSlateRoundedBoxBrush(FLinearColor(0.06f, 0.19f, 0.17f), 4.f, Gold, 2.f);
            Style.Pressed = Style.Normal;
        }
        Button.SetStyle(Style);
        Button.SetCursor(EMouseCursor::Hand);
    }

    void StyleLabel(UTextBlock& Label, UFont* Typeface)
    {
        const FString Name = Label.GetName();
        const bool bTitle = Name == TEXT("Text_Title");
        const bool bStatus = Name == TEXT("SaveStatus") || Name == TEXT("Text_ManagedResume");
        FSlateFontInfo Font = Label.GetFont();
        Font.FontObject = Typeface;
        Font.TypefaceFontName = TEXT("Default");
        if (bTitle)
        {
            Font.LetterSpacing = 8;
            Font.OutlineSettings.OutlineSize = 1;
            Font.OutlineSettings.OutlineColor = Ivory;
            Label.SetTextTransformPolicy(ETextTransformPolicy::ToUpper);
            Label.SetRenderScale(FVector2D(1.f, 1.48f));
        }
        Label.SetFont(Font);
        Label.SetColorAndOpacity(Name == TEXT("Text_NewGame") || Name == TEXT("ProfileRating") ? Gold : Ivory);
        if (Name == TEXT("ProfileName") || Name == TEXT("ProfileRank"))
        {
            Label.SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
            Label.SetClipping(EWidgetClipping::ClipToBounds);
        }
        Label.SetShadowColorAndOpacity(FLinearColor(0.f, 0.012f, 0.014f, 0.75f));
        Label.SetShadowOffset(FVector2D(1.f, 2.f));
        Label.SetVisibility(ESlateVisibility::HitTestInvisible);
        if (bStatus)
        {
            Label.SetWrapTextAt(Name == TEXT("SaveStatus") ? 660.f : 384.f);
            Label.SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
        }
    }

    void StyleImage(UImage& Image, UTexture2D* Landscape, UTexture2D* Emblem, UTexture2D* Markers)
    {
        const FString Name = Image.GetName();
        Image.SetVisibility(ESlateVisibility::HitTestInvisible);
        if (Name.StartsWith(TEXT("Profile"))) return;
        if (Name == TEXT("Image_Background"))
        {
            Image.SetBrushFromTexture(Landscape);
            return;
        }
        const bool bEmblem = Name == TEXT("Image_Compass");
        const bool bSmall = Name.EndsWith(TEXT("_Surrender"));
        FSlateBrush Brush;
        Brush.DrawAs = ESlateBrushDrawType::Image;
        if (Name.StartsWith(TEXT("Image_Rule_")))
        {
            Brush.TintColor = Gold;
            Brush.SetImageSize(FVector2D(Name == TEXT("Image_Rule_Continue") ? 38.f : 162.f, 2.6f));
        }
        else
        {
            const float Size = bEmblem ? 184.f : bSmall ? 30.f : 53.f;
            Brush.SetResourceObject(bEmblem ? Emblem : Markers);
            Brush.SetImageSize(FVector2D(Size, Size));
            if (!bEmblem) Brush.SetUVRegion(FBox2f(FVector2f(0.5f, 0.f), FVector2f(1.f, 1.f)));
        }
        Image.SetBrush(Brush);
        if (!bEmblem && !Name.EndsWith(TEXT("_NewGame"))) Image.SetVisibility(ESlateVisibility::Hidden);
    }

    bool Apply(const TMap<FString, UWidget*>& Widgets)
    {
        UTexture2D* Landscape = LoadObject<UTexture2D>(nullptr, TEXT("/Game/User_JeHoon/UI/MainMenu/T_WheatfieldJourney.T_WheatfieldJourney"));
        UTexture2D* Emblem = LoadObject<UTexture2D>(nullptr, TEXT("/Game/User_JeHoon/UI/MainMenu/T_SwordCompass.T_SwordCompass"));
        UTexture2D* Markers = LoadObject<UTexture2D>(nullptr, TEXT("/Game/User_JeHoon/UI/MainMenu/T_WheatCompass.T_WheatCompass"));
        UFont* Typeface = LoadObject<UFont>(nullptr, TEXT("/Game/User_JeHoon/UI/MainMenu/NanumMyeongjoExtraBold_Font.NanumMyeongjoExtraBold_Font"));
        if (!Landscape || !Emblem
            || !Markers || !Typeface)
        {
            UE_LOG(LogTemp, Error, TEXT("메인 메뉴 배경, 로고, 선택 표시 또는 글꼴을 찾을 수 없습니다."));
            return false;
        }
        for (const TPair<FString, UWidget*>& Pair : Widgets)
        {
            UWidget* Widget = Pair.Value;
            const FString& Name = Pair.Key;
            if (Name == TEXT("ProfilePanel"))
            {
                UBorder* Panel = CastChecked<UBorder>(Widget);
                Panel->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.003f, 0.024f, 0.025f, 0.96f), 6.f, Gold.CopyWithNewOpacity(0.8f), 1.5f));
                Panel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            }
            if (Name == TEXT("ProfileNameInput"))
            {
                UEditableTextBox* Input = CastChecked<UEditableTextBox>(Widget);
                FEditableTextBoxStyle Style = Input->GetWidgetStyle();
                Style.TextStyle.Font = FSlateFontInfo(Typeface, 22, TEXT("Default"));
                Style.Padding = FMargin(6.f, 2.f);
                Style.BackgroundImageNormal = FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.085f, 0.08f), 3.f, Gold, 1.f);
                Style.BackgroundImageFocused = Style.BackgroundImageHovered = Style.BackgroundImageNormal;
                Style.ForegroundColor = Style.FocusedForegroundColor = Ivory;
                Input->SetWidgetStyle(Style);
                Input->SetSelectAllTextWhenFocused(true);
                Input->SetRevertTextOnEscape(true);
                Input->SetHintText(FText::FromString(TEXT("이름 입력 후 엔터")));
            }
            if (UImage* Image = Cast<UImage>(Widget)) StyleImage(*Image, Landscape, Emblem, Markers);
            if (UButton* Button = Cast<UButton>(Widget)) StyleButton(*Button);
            if (UTextBlock* Label = Cast<UTextBlock>(Widget)) StyleLabel(*Label, Typeface);
            if (UScaleBox* Fit = Cast<UScaleBox>(Widget))
            {
                Fit->SetStretch(EStretch::ScaleToFit);
                if (Name == TEXT("FitTitle")) Fit->SetStretchDirection(EStretchDirection::DownOnly);
            }
            if (Name == TEXT("Button_NewGame")) Widget->SetToolTipText(FText::FromString(TEXT("새 파티와 여정을 만듭니다. 새 싱글플레이 여정을 시작하면 기존 저장을 교체합니다.")));
            if (Name == TEXT("Button_Continue")) Widget->SetToolTipText(FText::FromString(TEXT("마지막으로 저장된 체크포인트에서 여정을 이어갑니다.")));
            if (Name == TEXT("Button_Options")) Widget->SetToolTipText(FText::FromString(TEXT("언어·화면 모드·해상도·그래픽 품질을 조정합니다.")));
            if (Name == TEXT("Button_Surrender") || Name == TEXT("Button_Continue")
                || Name == TEXT("SaveStatusPanel") || Name == TEXT("ManagedResumePanel")) Widget->SetVisibility(ESlateVisibility::Collapsed);
        }
        return true;
    }
}
