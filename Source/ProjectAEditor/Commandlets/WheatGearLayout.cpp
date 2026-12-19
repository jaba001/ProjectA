#include "WheatGearLayout.h"

#include "Blueprint/WidgetTree.h"
#include "WheatShopLayout.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "UI/Gameplay/WheatGearPanel.h"

namespace WheatLayout
{
    namespace
    {
        const FColor GearGold(247, 201, 104);
        const FColor GearIvory(251, 238, 208);
        const FColor GearMuted(192, 205, 187);
        const FColor GearShade(33, 65, 61);

        UTextBlock* GearLabel(UCanvasPanel* Panel, const TCHAR* Name, const TCHAR* Text, float X, float Y, float W, float H, int32 Size, FColor Color, ETextJustify::Type Align = ETextJustify::Left)
        {
            UTextBlock* Block = Label(Panel, Name, Text, X, Y, W, H, Size, Color, Align);
            Block->SetAutoWrapText(false);
            Block->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
            Block->SetClipping(EWidgetClipping::ClipToBounds);
            Block->SetVisibility(ESlateVisibility::Visible);
            return Block;
        }

        void BuildGearCell(UWidgetTree* Tree)
        {
            UCanvasPanel* Panel = Root(Tree);
            Box(Panel, TEXT("CellEdge"), 0, 0, 96, 100, FColor(82, 106, 96));
            Box(Panel, TEXT("CellInside"), 2, 2, 92, 96, FColor(9, 37, 39));
            Place(Panel, UImage::StaticClass(), TEXT("CellIcon"), 14, 4, 68, 68)->SetVisibility(ESlateVisibility::HitTestInvisible);
            UTextBlock* Caption = GearLabel(Panel, TEXT("CellCaption"), TEXT("장비"), 3, 73, 90, 24, 13, GearIvory, ETextJustify::Center);
            Caption->SetVisibility(ESlateVisibility::HitTestInvisible);
        }

        void BuildGearBar(UCanvasPanel* Panel, const TCHAR* Name, float X, FColor Tint)
        {
            UProgressBar* Bar = CastChecked<UProgressBar>(Place(Panel, UProgressBar::StaticClass(), Name, X, 81, 198, 6));
            Bar->SetFillColorAndOpacity(FLinearColor::FromSRGBColor(Tint));
            Bar->SetBorderPadding(FVector2D::ZeroVector);
            Bar->SetVisibility(ESlateVisibility::HitTestInvisible);
        }

        void BuildGear(UWidgetTree* Tree, UClass* Cell)
        {
            UCanvasPanel* Panel = Root(Tree);
            GearLabel(Panel, TEXT("GearName"), TEXT("캐릭터"), 2, 0, 310, 48, 28, GearIvory);
            GearLabel(Panel, TEXT("GearClass"), TEXT("직업"), 312, 10, 106, 34, 18, GearGold, ETextJustify::Right);
            GearLabel(Panel, TEXT("HealthText"), TEXT("HP"), 2, 49, 198, 30, 16, GearIvory);
            GearLabel(Panel, TEXT("ManaText"), TEXT("MP"), 220, 49, 198, 30, 16, GearIvory);
            BuildGearBar(Panel, TEXT("HealthBar"), 2, FColor(239, 116, 83));
            BuildGearBar(Panel, TEXT("ManaBar"), 220, FColor(93, 189, 218));

            Box(Panel, TEXT("GearHeading"), 0, 107, 420, 41, GearShade);
            GearLabel(Panel, TEXT("EquipmentLabel"), TEXT("장비"), 12, 111, 69, 34, 19, GearGold);
            GearLabel(Panel, TEXT("GearHint"), TEXT(""), 83, 115, 326, 28, 14, GearMuted, ETextJustify::Right);
            Place(Panel, Cell, TEXT("MainHandCell"), 0, 159, 96, 100);
            Place(Panel, Cell, TEXT("OffHandCell"), 108, 159, 96, 100);
            Place(Panel, Cell, TEXT("HeadCell"), 216, 159, 96, 100);
            Place(Panel, Cell, TEXT("AccessoryCell"), 324, 159, 96, 100);
            Place(Panel, Cell, TEXT("HandsCell"), 54, 269, 96, 100);
            Place(Panel, Cell, TEXT("BodyCell"), 162, 269, 96, 100);
            Place(Panel, Cell, TEXT("FeetCell"), 270, 269, 96, 100);

            Box(Panel, TEXT("BagHeading"), 0, 384, 420, 41, GearShade);
            GearLabel(Panel, TEXT("BagLabel"), TEXT("가방"), 12, 388, 100, 34, 19, GearGold);
            GearLabel(Panel, TEXT("BagCount"), TEXT(""), 128, 392, 281, 28, 14, GearMuted, ETextJustify::Right);
            Box(Panel, TEXT("BagBackground"), 0, 435, 420, 104, FColor(6, 30, 31, 155));
            UScrollBox* Scroll = CastChecked<UScrollBox>(Place(Panel, UScrollBox::StaticClass(), TEXT("BagScroll"), 0, 437, 420, 100));
            Scroll->SetVisibility(ESlateVisibility::Visible);
            Scroll->SetAllowOverscroll(false);
            Scroll->SetScrollbarThickness(FVector2D(6, 6));
            Scroll->SetScrollbarPadding(FMargin(3, 0));
            UWrapBox* Items = Tree->ConstructWidget<UWrapBox>(UWrapBox::StaticClass(), TEXT("BagItems"));
            Items->bIsVariable = true;
            Items->SetInnerSlotPadding(FVector2D(6, 6));
            Items->SetExplicitWrapSize(true);
            Items->SetWrapSize(404);
            Items->SetHorizontalAlignment(HAlign_Center);
            Scroll->AddChild(Items);
            GearLabel(Panel, TEXT("EmptyBag"), TEXT("보관 중인 장비가 없습니다"), 4, 473, 412, 31, 16, GearMuted, ETextJustify::Center)->SetVisibility(ESlateVisibility::HitTestInvisible);

            Box(Panel, TEXT("CompareRule"), 0, 554, 420, 1, GearGold);
            GearLabel(Panel, TEXT("CompareLabel"), TEXT("장비 비교"), 3, 565, 199, 33, 18, GearGold);
            GearLabel(Panel, TEXT("CompareSlot"), TEXT(""), 204, 568, 213, 29, 15, GearMuted, ETextJustify::Right);
            GearLabel(Panel, TEXT("CurrentLabel"), TEXT("현재"), 3, 605, 60, 28, 14, GearMuted);
            GearLabel(Panel, TEXT("CurrentName"), TEXT(""), 65, 601, 352, 31, 17, GearIvory);
            GearLabel(Panel, TEXT("CurrentStats"), TEXT(""), 65, 631, 352, 26, 14, GearMuted);
            Box(Panel, TEXT("CompareDivider"), 65, 660, 352, 1, GearShade);
            GearLabel(Panel, TEXT("OfferLabel"), TEXT("선택"), 3, 673, 60, 28, 14, GearGold);
            GearLabel(Panel, TEXT("OfferName"), TEXT(""), 65, 669, 352, 31, 17, GearIvory);
            GearLabel(Panel, TEXT("OfferStats"), TEXT(""), 65, 699, 352, 26, 14, GearMuted);
        }
    }

    bool BakeGear(UiBake::FOptions Options, UClass*& OutGear)
    {
        UClass* Cell = nullptr;
        if (!Bake(UWheatGearCell::StaticClass(), TEXT("WBP_WheatGearCell"), Options, BuildGearCell, &Cell)) return false;
        return Bake(UWheatGearPanel::StaticClass(), TEXT("WBP_WheatGear"), Options, [Cell](UWidgetTree* Tree)
        {
            BuildGear(Tree, Cell);
        }, &OutGear);
    }
}
