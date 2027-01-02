#include "UI/Theme/DemonicUITheme.h"
#include "UI/Theme/ProjectUIAudio.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/EditableTextBox.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "UI/Theme/JourneyUIStyle.h"
#include "GameplayTagContainer.h"
#include "ProjectA.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
FSlateBrush TextureBrush(UTexture2D* Texture, FVector2D Size)
{
    FSlateBrush Brush;
    Brush.SetResourceObject(Texture);
    Brush.SetImageSize(Size);
    // Preserve the complete artwork because Slate box margins use source pixels instead of brush image size.
    // Slate Box 여백은 브러시 크기가 아닌 원본 픽셀로 계산되므로 전체 문양을 이미지로 보존합니다.
    Brush.DrawAs = ESlateBrushDrawType::Image;
    return Brush;
}

bool UsesDefaultTextColor(const UTextBlock* Text, const FLinearColor& BodyColor)
{
    const FSlateColor Color = Text->GetColorAndOpacity();
    return !Color.IsColorSpecified() || Color.GetSpecifiedColor().Equals(FLinearColor::White) || Color.GetSpecifiedColor().Equals(BodyColor);
}

FScrollBarStyle ThemeScrollBar(FScrollBarStyle Style, const UJourneyUIStyle& Palette)
{
    Style.NormalThumbImage.TintColor = Palette.Muted;
    Style.HoveredThumbImage.TintColor = Palette.Body;
    Style.DraggedThumbImage.TintColor = Palette.Heading;
    return Style;
}
}

UDemonicUITheme::UDemonicUITheme()
{
    // Keep the style in the default object's initial reference graph during cooked map travel.
    // 패키지 맵 전환 중에도 스타일이 기본 객체의 초기 참조 그래프에 포함되도록 생성 시 연결합니다.
    static ConstructorHelpers::FObjectFinder<UJourneyUIStyle> JourneyStyle(TEXT("/Game/User_JeHoon/UI/Shared/DA_JourneyStyle.DA_JourneyStyle"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> EquipmentBackdrop(TEXT("/Game/DemonicUI/GUI_Elements/equipment_male.equipment_male"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Weapon(TEXT("/Game/DemonicUI/Equipment_icons/weapon.weapon"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Head(TEXT("/Game/DemonicUI/Equipment_icons/helm.helm"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Hands(TEXT("/Game/DemonicUI/Equipment_icons/glowes.glowes"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Feet(TEXT("/Game/DemonicUI/Equipment_icons/boots.boots"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Body(TEXT("/Game/DemonicUI/Equipment_icons/chest.chest"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Accessory(TEXT("/Game/DemonicUI/Equipment_icons/back.back"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Bracers(TEXT("/Game/DemonicUI/Equipment_icons/bracers.bracers"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Bow(TEXT("/Game/DemonicUI/Equipment_icons/bow.bow"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Staff(TEXT("/Game/DemonicUI/Equipment_icons/staff.staff"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Book(TEXT("/Game/DemonicUI/Equipment_icons/book.book"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Shield(TEXT("/Game/DemonicUI/Equipment_icons/shield.shield"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Arrow(TEXT("/Game/DemonicUI/Equipment_icons/arrow.arrow"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Firearm(TEXT("/Game/DemonicUI/Menu_icons/Icon_Engineering.Icon_Engineering"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Explosive(TEXT("/Game/DemonicUI/Menu_icons/Icon_alchemy.Icon_alchemy"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Inventory(TEXT("/Game/DemonicUI/Menu_icons/Icon_inventory.Icon_inventory"));
    Palette = JourneyStyle.Object;
    EquipmentBackdropTexture = EquipmentBackdrop.Object;
    ItemFallbackTexture = Inventory.Object;
    EquipmentIcons.Add(TEXT("Weapon"), Weapon.Object);
    EquipmentIcons.Add(TEXT("Head"), Head.Object);
    EquipmentIcons.Add(TEXT("Hands"), Hands.Object);
    EquipmentIcons.Add(TEXT("Feet"), Feet.Object);
    EquipmentIcons.Add(TEXT("Body"), Body.Object);
    EquipmentIcons.Add(TEXT("Accessory"), Accessory.Object);
    // Resolve visual categories from the catalog's gameplay tags when the widget is refreshed.
    // 위젯 갱신 시 카탈로그의 게임플레이 태그로 표시용 분류를 확인합니다.
    for (const TCHAR* Category : { TEXT("Sword"), TEXT("Dagger"), TEXT("Axe"), TEXT("Hammer"), TEXT("MaceClub"), TEXT("Spear"), TEXT("Scythe"), TEXT("Thrown") }) ItemCategoryIcons.Add(FName(*FString::Printf(TEXT("Item.Weapon.%s"), Category)), Weapon.Object);
    ItemCategoryIcons.Add(TEXT("Item.Weapon.Bow"), Bow.Object);
    ItemCategoryIcons.Add(TEXT("Item.Weapon.Crossbow"), Bow.Object);
    ItemCategoryIcons.Add(TEXT("Item.Weapon.StaffWand"), Staff.Object);
    ItemCategoryIcons.Add(TEXT("Item.Weapon.Spellbook"), Book.Object);
    ItemCategoryIcons.Add(TEXT("Item.Weapon.Shield"), Shield.Object);
    ItemCategoryIcons.Add(TEXT("Item.Weapon.Gauntlet"), Hands.Object);
    ItemCategoryIcons.Add(TEXT("Item.Weapon.Firearm"), Firearm.Object);
    ItemCategoryIcons.Add(TEXT("Item.Weapon.Explosive"), Explosive.Object);
    ItemCategoryIcons.Add(TEXT("Item.Weapon.ArrowBolt"), Arrow.Object);
    ItemCategoryIcons.Add(TEXT("Item.Weapon.Bullet"), Arrow.Object);
    ItemCategoryIcons.Add(TEXT("Item.Weapon.Other"), Inventory.Object);
    ItemCategoryIcons.Add(TEXT("Item.Armor.Body"), Body.Object);
    ItemCategoryIcons.Add(TEXT("Item.Armor.Hands"), Hands.Object);
    ItemCategoryIcons.Add(TEXT("Item.Armor.Hands.Bracers"), Bracers.Object);
    ItemCategoryIcons.Add(TEXT("Item.Accessory.Cloak"), Accessory.Object);
}

const UDemonicUITheme& UDemonicUITheme::Get()
{
    return *GetDefault<UDemonicUITheme>();
}

void UDemonicUITheme::StyleButton(UButton* Button, bool bPrimary) const
{
    if (!Button || !Palette) return;
    UProjectUIAudio::BindControl(Button);
    Button->SetStyle(bPrimary ? Palette->Primary : Palette->Action);
    Button->SetCursor(EMouseCursor::Hand);
    Button->SetBackgroundColor(FLinearColor::White);
    UWidgetTree::ForWidgetAndChildren(Button, [this, bPrimary](UWidget* Widget)
    {
        if (UTextBlock* Text = Cast<UTextBlock>(Widget); Text && UsesDefaultTextColor(Text, Palette->Body))
        {
            StyleText(Text);
            if (bPrimary) Text->SetShadowOffset(FVector2D::ZeroVector);
            Text->SetColorAndOpacity(FSlateColor::UseForeground());
        }
    });
}

void UDemonicUITheme::StyleText(UTextBlock* Text, bool bHeading, int32 FontSize) const
{
    if (!Text || !Palette) return;
    Text->SetColorAndOpacity(bHeading ? Palette->Heading : Palette->Body);
    Text->SetShadowColorAndOpacity(FLinearColor(0.f, 0.008f, 0.01f, 0.68f));
    Text->SetShadowOffset(FVector2D(0.f, 1.f));
    FSlateFontInfo Font = Text->GetFont();
    if (FontSize > 0) Font.Size = FontSize;
    if (bHeading && Palette->HeadingFont)
    {
        Font.FontObject = Palette->HeadingFont;
        Font.TypefaceFontName = TEXT("Default");
    }
    Text->SetFont(Font);
}

void UDemonicUITheme::ApplyControls(UWidgetTree* Tree) const
{
    if (!Tree || !Palette) return;
    Tree->ForEachWidget([this](UWidget* Widget)
    {
        if (UButton* Button = Cast<UButton>(Widget))
        {
            StyleButton(Button);
        }
        else if (UComboBoxString* Combo = Cast<UComboBoxString>(Widget))
        {
            UProjectUIAudio::BindControl(Combo);
            FComboBoxStyle Style = Combo->GetWidgetStyle();
            Style.ComboButtonStyle.ButtonStyle = Palette->Action;
            Style.ComboButtonStyle.DownArrowImage.TintColor = Palette->Body;
            Style.ComboButtonStyle.MenuBorderBrush = Palette->Hud;
            Style.ComboButtonStyle.MenuBorderPadding = FMargin(8.0f);
            Combo->SetWidgetStyle(Style);
            FTableRowStyle Row = Combo->GetItemStyle();
            Row.TextColor = Palette->Body;
            Row.SelectedTextColor = FLinearColor::White;
            Row.EvenRowBackgroundBrush = Palette->Inset;
            Row.OddRowBackgroundBrush = Row.EvenRowBackgroundBrush;
            Row.EvenRowBackgroundHoveredBrush = Palette->Section;
            Row.OddRowBackgroundHoveredBrush = Row.EvenRowBackgroundHoveredBrush;
            Row.ActiveBrush = Row.EvenRowBackgroundHoveredBrush;
            Row.ActiveHoveredBrush = Row.EvenRowBackgroundHoveredBrush;
            Row.InactiveBrush = Row.EvenRowBackgroundHoveredBrush;
            Row.InactiveHoveredBrush = Row.EvenRowBackgroundHoveredBrush;
            Combo->SetItemStyle(Row);
        }
        else if (UCheckBox* Check = Cast<UCheckBox>(Widget))
        {
            UProjectUIAudio::BindControl(Check);
            Check->SetWidgetStyle(Palette->Toggle);
        }
        else if (UEditableTextBox* Input = Cast<UEditableTextBox>(Widget))
        {
            FEditableTextBoxStyle Style = Input->GetWidgetStyle();
            Style.TextStyle.Font.Size = 18;
            Style.Padding = FMargin(12.f, 6.f);
            const FButtonStyle& ButtonStyle = Palette->Action;
            Style.BackgroundImageNormal = ButtonStyle.Normal;
            Style.BackgroundImageHovered = ButtonStyle.Hovered;
            Style.BackgroundImageFocused = ButtonStyle.Hovered;
            Style.BackgroundImageReadOnly = ButtonStyle.Disabled;
            Style.ForegroundColor = Palette->Body;
            Style.ReadOnlyForegroundColor = Palette->Muted;
            Style.FocusedForegroundColor = FLinearColor::White;
            Input->SetWidgetStyle(Style);
            Input->SetForegroundColor(Palette->Body);
        }
        else if (UScrollBox* Scroll = Cast<UScrollBox>(Widget))
        {
            Scroll->SetWidgetBarStyle(ThemeScrollBar(Scroll->GetWidgetBarStyle(), *Palette));
            Scroll->SetScrollbarThickness(FVector2D(10.f, 10.f));
            Scroll->SetAllowOverscroll(false);
            Scroll->SetAnimateWheelScrolling(true);
            if (Scroll->GetScrollWhenFocusChanges() == EScrollWhenFocusChanges::NoScroll) Scroll->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll);
        }
        else if (UTextBlock* Text = Cast<UTextBlock>(Widget); Text && UsesDefaultTextColor(Text, Palette->Body))
        {
            // Preserve inherited button-state colors and explicit warning or profession colors.
            // 버튼 상태의 상속 색상과 명시적인 경고 또는 직업 색상을 보존합니다.
            if (Text->GetColorAndOpacity().IsColorSpecified()) StyleText(Text);
        }
    });
}

void UDemonicUITheme::StylePanel(UBorder* Panel) const
{
    if (!Panel || !Palette) return;
    Panel->SetBrush(Palette->Panel);
    Panel->SetBrushColor(FLinearColor::White);
}

void UDemonicUITheme::StyleHud(UBorder* Panel) const
{
    if (!Panel || !Palette) return;
    Panel->SetBrush(Palette->Hud);
    Panel->SetBrushColor(FLinearColor::White);
}

void UDemonicUITheme::StyleInset(UBorder* Panel) const
{
    if (!Panel || !Palette) return;
    Panel->SetBrush(Palette->Inset);
    Panel->SetBrushColor(FLinearColor::White);
}

void UDemonicUITheme::StyleSlot(UBorder* Panel, bool bOccupied) const
{
    if (!Panel || !Palette) return;
    Panel->SetBrush(bOccupied ? Palette->Equipped : Palette->Slot);
    Panel->SetBrushColor(FLinearColor::White);
}

void UDemonicUITheme::StyleSectionHeader(UBorder* Panel) const
{
    if (!Panel || !Palette) return;
    Panel->SetBrush(Palette->Section);
    Panel->SetBrushColor(FLinearColor::White);
}

void UDemonicUITheme::StyleNameplate(UBorder* Panel, UTextBlock* Text, bool bFocused) const
{
    if (!Panel || !Text
        || !Palette) return;
    Panel->SetBrush(bFocused ? Palette->FocusedNameplate : Palette->Nameplate);
    Panel->SetBrushColor(FLinearColor::White);
    StyleText(Text, true, bFocused ? 23 : 18);
    Text->SetColorAndOpacity(bFocused ? Palette->Primary.NormalForeground : FSlateColor(Palette->Body));
    if (bFocused) Text->SetShadowOffset(FVector2D::ZeroVector);
}

void UDemonicUITheme::StyleBackdrop(UBorder* Matte, UImage* Illustration) const
{
    if (!Matte) return;
    Matte->SetBrushColor(FLinearColor(0.002f, 0.01f, 0.012f));
    if (!Illustration)
    {
        UE_LOG(LogProjectA, Warning, TEXT("%s에 배경 일러스트 위젯이 없습니다."), *Matte->GetPathName());
        return;
    }
    StyleBackgroundImage(Illustration);
    Illustration->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UDemonicUITheme::StyleBackgroundImage(UImage* Background) const
{
    if (!Background || !Palette) return;
    Background->SetBrush(Palette->Backdrop);
    Background->SetColorAndOpacity(FLinearColor::White);
}

void UDemonicUITheme::StyleMenuBackdrop(UWidgetTree* Tree, UBorder* Matte) const
{
    if (!Tree || !Matte
        || !Palette) return;
    // The main menu frames this illustration as a 1680x945 page scaled to fit, so its sub-screens must not stretch it to the viewport.
    // 메인 메뉴가 이 일러스트를 1680x945 페이지로 비율을 유지해 맞추므로 하위 화면도 뷰포트에 늘려 그리지 않습니다.
    Matte->SetPadding(FMargin(0.0f));
    Matte->SetHorizontalAlignment(HAlign_Fill);
    Matte->SetVerticalAlignment(VAlign_Fill);
    USizeBox* Page = Tree->ConstructWidget<USizeBox>();
    Page->SetWidthOverride(1680.0f);
    Page->SetHeightOverride(945.0f);
    UImage* Illustration = Tree->ConstructWidget<UImage>();
    StyleBackdrop(Matte, Illustration);
    Page->SetContent(Illustration);
    UScaleBox* Fit = Tree->ConstructWidget<UScaleBox>();
    Fit->SetStretch(EStretch::ScaleToFit);
    Fit->SetContent(Page);
    Matte->SetContent(Fit);
}

void UDemonicUITheme::SetEquipmentIcon(UImage* Image, FName SlotId) const
{
    if (!Image) return;
    const TObjectPtr<UTexture2D>* Texture = EquipmentIcons.Find(SlotId);
    Image->SetBrush(TextureBrush(Texture ? Texture->Get() : ItemFallbackTexture.Get(), FVector2D(48.0f, 48.0f)));
    Image->SetColorAndOpacity(FLinearColor::White);
    Image->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UDemonicUITheme::SetItemIcon(UImage* Image, const FGameplayTagContainer& ItemTags) const
{
    if (!Image) return;
    UTexture2D* Texture = ItemFallbackTexture;
    FGameplayTag MatchedTag;
    FString MatchedCategory;
    for (const TPair<FName, TObjectPtr<UTexture2D>>& Category : ItemCategoryIcons)
    {
        const FGameplayTag CategoryTag = FGameplayTag::RequestGameplayTag(Category.Key, false);
        if (!CategoryTag.IsValid()) continue;
        for (const FGameplayTag& ItemTag : ItemTags)
        {
            if (!ItemTag.MatchesTag(CategoryTag)) continue;
            const FString CategoryName = Category.Key.ToString();
            // Prefer a specific matching tag and a stable order when several visual categories apply.
            // 표시 분류가 여러 개 일치하면 구체적인 태그와 고정 순서를 우선합니다.
            if (!MatchedTag.IsValid() || CategoryTag.MatchesTag(MatchedTag) || (!MatchedTag.MatchesTag(CategoryTag) && CategoryName < MatchedCategory))
            {
                MatchedTag = CategoryTag;
                MatchedCategory = CategoryName;
                Texture = Category.Value;
            }
            break;
        }
    }
    Image->SetBrush(TextureBrush(Texture, FVector2D(48.0f, 48.0f)));
    Image->SetColorAndOpacity(FLinearColor::White);
    Image->SetVisibility(ESlateVisibility::HitTestInvisible);
}

namespace
{
    FSoftObjectPath MonsterPortraitPath(FName MonsterId)
    {
        const FString Name = FString::Printf(TEXT("T_MonsterPortrait_%s"), *MonsterId.ToString());
        return FSoftObjectPath(FString::Printf(TEXT("/Game/User_JeHoon/UI/MonsterPortraits/%s.%s"), *Name, *Name));
    }

    bool ApplyMonsterPortrait(UImage& Image, FName MonsterId, float Size, UTexture2D* Texture)
    {
        static TSet<FName> ReportedMissing;
        if (!Texture && !ReportedMissing.Contains(MonsterId))
        {
            ReportedMissing.Add(MonsterId);
            UE_LOG(LogProjectA, Warning, TEXT("%s 몬스터 초상화가 없습니다. BakeMonsterPortraits.py로 생성하세요."), *MonsterId.ToString());
        }
        Image.SetBrush(TextureBrush(Texture, FVector2D(Size, Size)));
        Image.SetColorAndOpacity(FLinearColor::White);
        Image.SetVisibility(Texture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        return Texture != nullptr;
    }
}

bool UDemonicUITheme::SetMonsterPortrait(UImage* Image, FName MonsterId, float Size) const
{
    return Image && ApplyMonsterPortrait(*Image, MonsterId, Size, Cast<UTexture2D>(MonsterPortraitPath(MonsterId).TryLoad()));
}

void UDemonicUITheme::RequestMonsterPortrait(UImage* Image, FName MonsterId, float Size) const
{
    if (!Image) return;
    const FSoftObjectPath Path = MonsterPortraitPath(MonsterId);
    if (UTexture2D* Texture = Cast<UTexture2D>(Path.ResolveObject()))
    {
        ApplyMonsterPortrait(*Image, MonsterId, Size, Texture);
        return;
    }
    // Reserve the final size while loading. Each card entry owns a distinct image for its lifetime.
    // 불러오는 동안 최종 크기를 확보합니다. 카드 항목마다 전용 이미지를 사용합니다.
    Image->SetBrush(TextureBrush(nullptr, FVector2D(Size, Size)));
    Image->SetVisibility(ESlateVisibility::Hidden);
    Path.LoadAsync(FLoadSoftObjectPathAsyncDelegate::CreateWeakLambda(Image, [Image, MonsterId, Size](const FSoftObjectPath&, UObject* Loaded)
    {
        ApplyMonsterPortrait(*Image, MonsterId, Size, Cast<UTexture2D>(Loaded));
    }));
}

void UDemonicUITheme::SetEquipmentBackdrop(UImage* Image) const
{
    if (!Image || !EquipmentBackdropTexture) return;
    Image->SetBrush(TextureBrush(EquipmentBackdropTexture, FVector2D(256.0f, 256.0f)));
    Image->SetColorAndOpacity(FLinearColor(0.75f, 0.75f, 0.75f));
    Image->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UDemonicUITheme::AddDivider(UWidgetTree* Tree, UVerticalBox* Parent) const
{
    if (!Tree || !Parent
        || !Palette) return;
    USizeBox* Size = Tree->ConstructWidget<USizeBox>();
    Size->SetHeightOverride(2.f);
    UImage* Image = Tree->ConstructWidget<UImage>();
    Image->SetBrush(Palette->Divider);
    Image->SetVisibility(ESlateVisibility::HitTestInvisible);
    Size->SetContent(Image);
    Parent->AddChildToVerticalBox(Size)->SetPadding(FMargin(0.0f, 8.0f));
}

UDemonicComboBoxString::UDemonicComboBoxString()
{
    // Initialize the inherited text color before Slate builds the selected item and popup rows.
    // Slate가 선택 항목과 펼침 목록을 만들기 전에 상속 글자색을 초기화합니다.
    InitForegroundColor(FLinearColor::FromSRGBColor(FColor(246, 241, 222)));
}
