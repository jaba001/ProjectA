#include "BakeJourneyStyleCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "FileHelpers.h"
#include "UiBakeTarget.h"
#include "UI/Theme/JourneyUIStyle.h"

namespace JourneyStyle
{
    FLinearColor Ink(uint8 Red, uint8 Green, uint8 Blue, uint8 Alpha = 255)
    {
        return FLinearColor::FromSRGBColor(FColor(Red, Green, Blue, Alpha));
    }

    FSlateBrush Face(FLinearColor Fill, FLinearColor Edge, float Width = 1.f, float Radius = 5.f)
    {
        return FSlateRoundedBoxBrush(Fill, Radius, Edge, Width);
    }

    FButtonStyle Action(const UJourneyUIStyle& Palette, bool bPrimary)
    {
        const FLinearColor Dark = Ink(17, 42, 42);
        FButtonStyle Button;
        Button.Normal = bPrimary ? Face(Ink(241, 190, 99), Ink(255, 223, 152), 2.f) : Face(Ink(27, 63, 64), Ink(111, 144, 127));
        Button.Hovered = bPrimary ? Face(Ink(255, 215, 139), Ink(255, 244, 190), 2.f) : Face(Ink(39, 87, 84), Palette.Heading, 2.f);
        Button.Pressed = bPrimary ? Face(Ink(213, 155, 70), Ink(247, 197, 110)) : Face(Ink(12, 42, 45), Palette.Heading);
        Button.Disabled = Face(Ink(19, 42, 45), Ink(64, 83, 79));
        Button.NormalForeground = bPrimary ? Dark : Palette.Body;
        Button.HoveredForeground = bPrimary ? Dark : Palette.Heading;
        Button.PressedForeground = bPrimary ? Dark : Palette.Body;
        Button.DisabledForeground = Palette.Muted;
        Button.NormalPadding = FMargin(0.f);
        Button.PressedPadding = FMargin(0.f, 1.f, 0.f, -1.f);
        return Button;
    }
}

int32 UBakeJourneyStyleCommandlet::Main(const FString& Params)
{
    using namespace JourneyStyle;
    const FString Path = TEXT("/Game/User_JeHoon/UI/Shared/DA_JourneyStyle");
    const UiBake::FOptions Options{FParse::Param(*Params, TEXT("Overwrite")), FParse::Param(*Params, TEXT("DryRun"))};
    UJourneyUIStyle* Style = nullptr;
    if (!UiBake::Inspect(Path, Options, Style)) return 1;
    const bool bExisting = Style != nullptr;
    if (bExisting && !Options.bReplace) return 0;
    UTexture2D* Panel = LoadObject<UTexture2D>(nullptr, TEXT("/Game/User_JeHoon/UI/Shared/T_WheatPanel.T_WheatPanel"));
    UTexture2D* Backdrop = LoadObject<UTexture2D>(nullptr, TEXT("/Game/User_JeHoon/UI/MainMenu/T_WheatfieldJourney.T_WheatfieldJourney"));
    UFont* Font = LoadObject<UFont>(nullptr, TEXT("/Game/User_JeHoon/UI/MainMenu/NanumMyeongjoExtraBold_Font.NanumMyeongjoExtraBold_Font"));
    UTexture2D* Compass = LoadObject<UTexture2D>(nullptr, TEXT("/Game/User_JeHoon/UI/MainMenu/T_WheatCompass.T_WheatCompass"));
    if (!Panel || !Backdrop
        || !Font || !Compass)
    {
        UE_LOG(LogTemp, Error, TEXT("공통 UI의 패널, 배경, 글꼴 또는 체크 표시를 찾지 못했습니다."));
        return 1;
    }
    if (Options.bCheckOnly) return 0;
    if (!bExisting) Style = NewObject<UJourneyUIStyle>(CreatePackage(*Path), TEXT("DA_JourneyStyle"), RF_Public | RF_Standalone);
    if (!Style) return 1;
    Style->Modify();
    Style->HeadingFont = Font;
    Style->Heading = Ink(255, 211, 135);
    Style->Body = Ink(246, 241, 222);
    Style->Muted = Ink(162, 182, 172);
    Style->Action = Action(*Style, false);
    Style->Primary = Action(*Style, true);
    Style->Panel.SetResourceObject(Panel);
    Style->Panel.DrawAs = ESlateBrushDrawType::Box;
    Style->Panel.Margin = FMargin(0.23f);
    Style->Panel.SetImageSize(FVector2D(216.f, 216.f));
    Style->Backdrop.SetResourceObject(Backdrop);
    Style->Backdrop.DrawAs = ESlateBrushDrawType::Image;
    Style->Backdrop.SetImageSize(FVector2D(1680.f, 945.f));
    Style->Backdrop.TintColor = FLinearColor(0.14f, 0.22f, 0.22f);
    Style->Hud = Face(Ink(8, 32, 36, 242), Ink(191, 160, 94), 1.5f, 6.f);
    Style->Section = Face(Ink(22, 66, 66), Ink(195, 159, 94), 1.f, 4.f);
    Style->Inset = Face(Ink(9, 38, 41, 250), Ink(48, 82, 77), 1.f, 4.f);
    Style->Slot = Face(Ink(10, 29, 33), Ink(71, 102, 93));
    Style->Equipped = Face(Ink(30, 56, 53), Ink(206, 163, 87), 1.5f);
    Style->Nameplate = Face(Ink(9, 37, 40, 243), Ink(182, 150, 91), 1.4f, 4.f);
    Style->FocusedNameplate = Face(Ink(250, 207, 123), Ink(255, 241, 184), 2.f, 4.f);
    Style->Divider = FSlateColorBrush(Ink(149, 130, 81, 181));
    Style->Toggle.UncheckedImage = Style->Slot;
    Style->Toggle.UncheckedHoveredImage = Style->Equipped;
    Style->Toggle.UncheckedPressedImage = Style->Equipped;
    // A checked box uses the menu's existing gold star instead of a color-only distinction.
    // 체크 상태는 색에만 의존하지 않고 기존 메인 메뉴의 금색 별로 구분합니다.
    for (FSlateBrush* Check : {&Style->Toggle.CheckedImage, &Style->Toggle.CheckedHoveredImage, &Style->Toggle.CheckedPressedImage})
    {
        *Check = FSlateBrush();
        Check->DrawAs = ESlateBrushDrawType::Image;
        Check->SetResourceObject(Compass);
        Check->SetUVRegion(FBox2f(FVector2f(0.5f, 0.f), FVector2f(1.f, 1.f)));
        Check->SetImageSize(FVector2D(28.f, 28.f));
    }
    for (FSlateBrush* Check : {&Style->Toggle.UncheckedImage, &Style->Toggle.UncheckedHoveredImage, &Style->Toggle.UncheckedPressedImage}) Check->SetImageSize(FVector2D(28.f, 28.f));
    if (!bExisting) FAssetRegistryModule::AssetCreated(Style);
    Style->MarkPackageDirty();
    return UEditorLoadingAndSavingUtils::SavePackages({Style->GetOutermost()}, false) ? 0 : 1;
}
