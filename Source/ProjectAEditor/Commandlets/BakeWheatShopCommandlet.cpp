#include "BakeWheatShopCommandlet.h"

#include "AssetToolsModule.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "WheatGearLayout.h"
#include "WheatShopLayout.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Engine/Texture2D.h"
#include "FileHelpers.h"
#include "IAssetTools.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UI/Gameplay/WheatShopArt.h"
#include "UI/Gameplay/WheatShopWidget.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"

namespace WheatLayout
{
    const FString Folder = TEXT("/Game/User_JeHoon/UI/Gameplay/WheatField");
    const FColor Ivory(251, 238, 208);
    const FColor Gold(249, 200, 102);
    const FColor Sage(189, 208, 189);
    const FColor Ink(8, 43, 44);

    UClass* Bake(UClass* Parent, const TCHAR* Name, bool bReplace, TFunctionRef<void(UWidgetTree*)> Build)
    {
        return BakeAt(Folder, Parent, Name, bReplace, Build);
    }

    UClass* BakeAt(const FString& Directory, UClass* Parent, const TCHAR* Name, bool bReplace, TFunctionRef<void(UWidgetTree*)> Build)
    {
        const FString Path = Directory / Name;
        UWidgetBlueprint* BP = nullptr;
        if (FPackageName::DoesPackageExist(Path))
        {
            BP = LoadObject<UWidgetBlueprint>(nullptr, *(Path + TEXT(".") + Name));
            if (!BP || BP->ParentClass != Parent) return nullptr;
            if (!bReplace) return BP->GeneratedClass;
            UWidgetTree* Previous = BP->WidgetTree;
            Previous->ClearFlags(RF_ArchetypeObject | RF_DefaultSubObject);
            Previous->SetFlags(RF_Transient);
            if (!Previous->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty)) return nullptr;
            BP->WidgetTree = NewObject<UWidgetTree>(BP, TEXT("WidgetTree"), RF_Transactional | RF_ArchetypeObject);
        }
        else
        {
            UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
            Factory->BlueprintType = BPTYPE_Normal;
            Factory->ParentClass = Parent;
            IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
            BP = Cast<UWidgetBlueprint>(Tools.CreateAsset(Name, Directory, UWidgetBlueprint::StaticClass(), Factory));
        }
        if (!BP || !BP->WidgetTree) return nullptr;
        // Preserve existing designer references when explicitly rebaking the same named widgets.
        // 명시적으로 다시 구워도 이름이 같은 위젯은 기존 디자이너 참조를 유지합니다.
        TSet<FName> Removed;
        BP->WidgetVariableNameToGuidMap.GetKeys(Removed);
        Build(BP->WidgetTree);
        BP->WidgetTree->ForEachWidget([BP, &Removed](UWidget* Widget)
        {
            if (!Removed.Remove(Widget->GetFName())) BP->OnVariableAdded(Widget->GetFName());
        });
        for (FName RemovedName : Removed) BP->OnVariableRemoved(RemovedName);
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
        FKismetEditorUtilities::CompileBlueprint(BP);
        if (BP->Status == BS_Error || !BP->GeneratedClass) return nullptr;
        if (UWheatShopWidget* Shop = Cast<UWheatShopWidget>(BP->GeneratedClass->GetDefaultObject()))
        {
            Shop->OfferClass = LoadClass<UWheatOfferRow>(nullptr, *(Folder / TEXT("WBP_WheatOffer.WBP_WheatOffer_C")));
            if (!Shop->OfferClass) return nullptr;
        }
        BP->MarkPackageDirty();
        return UEditorLoadingAndSavingUtils::SavePackages({BP->GetOutermost()}, false) ? BP->GeneratedClass.Get() : nullptr;
    }

    UCanvasPanel* Root(UWidgetTree* Tree)
    {
        UCanvasPanel* Canvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Layout"));
        Canvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        Tree->RootWidget = Canvas;
        return Canvas;
    }

    UWidget* Place(UCanvasPanel* Canvas, UClass* Type, const TCHAR* Name, float X, float Y, float W, float H)
    {
        UWidgetTree* Tree = CastChecked<UWidgetTree>(Canvas->GetOuter());
        UWidget* Widget = Tree->ConstructWidget<UWidget>(Type, FName(Name));
        Widget->bIsVariable = true;
        UCanvasPanelSlot* Entry = Canvas->AddChildToCanvas(Widget);
        Entry->SetPosition(FVector2D(X, Y));
        Entry->SetSize(FVector2D(W, H));
        return Widget;
    }

    UTextBlock* Label(UCanvasPanel* Canvas, const TCHAR* Name, const TCHAR* Text, float X, float Y, float W, float H, int32 Size, FColor Color, ETextJustify::Type Align)
    {
        // Keep the authored text and scale only labels that exceed their available width.
        // 원문을 보존하고 할당된 폭을 넘는 문구만 줄여 표시합니다.
        const FString WrapperName = FString(Name) + TEXT("Fit");
        UScaleBox* Fit = CastChecked<UScaleBox>(Place(Canvas, UScaleBox::StaticClass(), *WrapperName, X, Y, W, H));
        Fit->bIsVariable = false;
        Fit->SetStretch(EStretch::ScaleToFit);
        Fit->SetStretchDirection(EStretchDirection::DownOnly);
        Fit->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        UWidgetTree* Tree = CastChecked<UWidgetTree>(Canvas->GetOuter());
        UTextBlock* Block = Tree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), FName(Name));
        Block->bIsVariable = true;
        UScaleBoxSlot* Entry = CastChecked<UScaleBoxSlot>(Fit->AddChild(Block));
        Entry->SetHorizontalAlignment(Align == ETextJustify::Left ? HAlign_Left : Align == ETextJustify::Right ? HAlign_Right : HAlign_Center);
        Entry->SetVerticalAlignment(VAlign_Top);
        FSlateFontInfo Font = Block->GetFont();
        Font.Size = Size;
        Font.TypefaceFontName = Size >= 18 ? TEXT("Bold") : TEXT("Regular");
        Block->SetFont(Font);
        Block->SetText(FText::FromString(Text));
        Block->SetColorAndOpacity(FLinearColor::FromSRGBColor(Color));
        Block->SetJustification(Align);
        Block->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
        Block->SetClipping(EWidgetClipping::ClipToBounds);
        Block->SetVisibility(ESlateVisibility::HitTestInvisible);
        return Block;
    }

    UBorder* Box(UCanvasPanel* Canvas, const TCHAR* Name, float X, float Y, float W, float H, FColor Color)
    {
        UBorder* Border = CastChecked<UBorder>(Place(Canvas, UBorder::StaticClass(), Name, X, Y, W, H));
        Border->SetBrushColor(FLinearColor::FromSRGBColor(Color));
        Border->SetVisibility(ESlateVisibility::HitTestInvisible);
        return Border;
    }

    FSlateBrush Rim(FColor Fill, FColor Edge, float Width)
    {
        return FSlateRoundedBoxBrush(FLinearColor::FromSRGBColor(Fill), 6.f, FLinearColor::FromSRGBColor(Edge), Width);
    }

    void Button(UCanvasPanel* Canvas, const TCHAR* Name, float X, float Y, float W, float H, FColor Fill, FColor Edge)
    {
        UButton* Control = CastChecked<UButton>(Place(Canvas, UButton::StaticClass(), Name, X, Y, W, H));
        FButtonStyle Style = Control->GetStyle();
        Style.Normal = Rim(Fill, Edge, 2.f);
        Style.Hovered = Rim(Fill == Gold ? FColor(255, 216, 129) : FColor(64, 94, 79, 185), Gold, 2.f);
        Style.Pressed = Rim(Fill == Gold ? FColor(224, 157, 63) : FColor(41, 73, 63), Ivory, 2.f);
        Style.Disabled = Rim(FColor(93, 105, 90), FColor(137, 143, 120), 1.f);
        Control->SetStyle(Style);
        Control->SetCursor(EMouseCursor::Hand);
    }

    void Picture(UCanvasPanel* Canvas, const TCHAR* Name, UTexture2D* Texture, float X, float Y, float W, float H)
    {
        UImage* Art = CastChecked<UImage>(Place(Canvas, UImage::StaticClass(), Name, X, Y, W, H));
        Art->SetBrushFromTexture(Texture);
        Art->SetVisibility(ESlateVisibility::HitTestInvisible);
    }

    void Tile(UCanvasPanel* Canvas, const TCHAR* Name, int32 Index, float X, float Y, float Size)
    {
        UImage* Image = CastChecked<UImage>(Place(Canvas, UImage::StaticClass(), Name, X, Y, Size, Size));
        WheatShopArt::SetTile(Image, Index);
    }

    void BuildOffer(UWidgetTree* Tree)
    {
        UCanvasPanel* Canvas = Root(Tree);
        Button(Canvas, TEXT("SelectButton"), 0, 0, 506, 90, FColor::Transparent, FColor::Transparent);
        UBorder* Edge = Box(Canvas, TEXT("SelectedEdge"), 0, 0, 506, 90, FColor::White);
        Edge->SetBrush(Rim(FColor(183, 117, 36, 80), Gold, 2.f));
        Tile(Canvas, TEXT("ProductIcon"), 0, 8, 3, 84);
        Label(Canvas, TEXT("ProductName"), TEXT("상품"), 106, 10, 305, 40, 22);
        Label(Canvas, TEXT("ProductDetail"), TEXT(""), 106, 51, 305, 30, 15, Sage);
        Tile(Canvas, TEXT("PriceCoin"), 14, 414, 27, 36);
        Label(Canvas, TEXT("ProductPrice"), TEXT("1"), 410, 28, 80, 38, 19, Ivory, ETextJustify::Right);
        Box(Canvas, TEXT("RowRule"), 4, 94, 498, 1, FColor(145, 153, 122, 150));
    }

    void BuildShop(UWidgetTree* Tree, UClass* GearClass, UTexture2D* Forge, UTexture2D* Frame)
    {
        UCanvasPanel* Canvas = Root(Tree);
        UScaleBox* Fit = Tree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("FitScreen"));
        Fit->SetStretch(EStretch::ScaleToFit);
        USizeBox* Page = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ShopSize"));
        Page->SetWidthOverride(1680.f);
        Page->SetHeightOverride(945.f);
        Page->SetContent(Canvas);
        Fit->SetContent(Page);
        UBorder* Back = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Matte"));
        Back->SetBrushColor(FLinearColor::FromSRGBColor(FColor(4, 24, 27)));
        Back->SetPadding(FMargin(0));
        Back->SetContent(Fit);
        Tree->RootWidget = Back;

        Picture(Canvas, TEXT("Forge"), Forge, 0, 0, 1680, 945);
        Picture(Canvas, TEXT("MerchantFrame"), Frame, 0, 11, 598, 904);
        Picture(Canvas, TEXT("EquipmentFrame"), Frame, 1153, 11, 520, 904);
        Tile(Canvas, TEXT("WheatEmblem"), 15, 50, 45, 85);
        Label(Canvas, TEXT("ShopTitle"), TEXT("무기 상점"), 150, 61, 266, 72, 36);
        Tile(Canvas, TEXT("Wallet"), 14, 415, 65, 47);
        Label(Canvas, TEXT("GoldAmount"), TEXT("10"), 462, 66, 86, 48, 26, Gold, ETextJustify::Right);
        Box(Canvas, TEXT("HeadingRule"), 50, 149, 506, 2, Gold);
        Place(Canvas, UVerticalBox::StaticClass(), TEXT("OfferList"), 50, 163, 506, 475);
        Label(Canvas, TEXT("StatusText"), TEXT(""), 50, 650, 506, 34, 16, Ivory, ETextJustify::Center)->SetVisibility(ESlateVisibility::Visible);
        Button(Canvas, TEXT("BuyButton"), 50, 694, 506, 78, Gold, FColor(255, 219, 148));
        Label(Canvas, TEXT("BuyText"), TEXT("구매"), 50, 710, 506, 56, 29, Ink, ETextJustify::Center);
        Button(Canvas, TEXT("RerollButton"), 50, 790, 506, 68, FColor(38, 73, 66), FColor(123, 149, 126));
        Label(Canvas, TEXT("RefreshLabel"), TEXT("새로고침"), 72, 804, 350, 48, 23, Ivory, ETextJustify::Center);
        Tile(Canvas, TEXT("RefreshCoin"), 14, 416, 803, 41);
        Label(Canvas, TEXT("RerollPrice"), TEXT("1"), 460, 806, 69, 41, 22, Ivory, ETextJustify::Right);

        Place(Canvas, GearClass, TEXT("GearPanel"), 1203, 54, 420, 730);
        Button(Canvas, TEXT("InventoryButton"), 1203, 799, 420, 60, FColor(38, 73, 66), FColor(123, 149, 126));
        Label(Canvas, TEXT("InventoryLabel"), TEXT("가방 상세   [ I ]"), 1203, 813, 420, 42, 19, Ivory, ETextJustify::Center);
        Button(Canvas, TEXT("LeaveButton"), 698, 822, 284, 70, Ink, Gold);
        Label(Canvas, TEXT("LeaveLabel"), TEXT("←   마을로"), 698, 837, 284, 54, 24, Ivory, ETextJustify::Center);
        Box(Canvas, TEXT("ProgressBand"), 674, 748, 332, 53, FColor(5, 32, 32, 219));
        UTextBlock* Progress = Label(Canvas, TEXT("ProgressText"), TEXT(""), 688, 760, 304, 38, 17, Ivory, ETextJustify::Center);
        Progress->SetShadowOffset(FVector2D(1, 2));
        Progress->SetShadowColorAndOpacity(FLinearColor::Black);
    }
}

int32 UBakeWheatShopCommandlet::Main(const FString& Params)
{
    using namespace WheatLayout;
    const bool bReplace = FParse::Param(*Params, TEXT("Overwrite"));
    UTexture2D* Forge = LoadObject<UTexture2D>(nullptr, *(Folder / TEXT("T_WheatForge.T_WheatForge")));
    UTexture2D* Frame = LoadObject<UTexture2D>(nullptr, *(Folder / TEXT("T_WheatFrame.T_WheatFrame")));
    if (!Forge || !Frame
        || !LoadObject<UTexture2D>(nullptr, *(Folder / TEXT("T_WheatIcons.T_WheatIcons")))) return 1;
    UClass* Gear = BakeGear(bReplace);
    if (!Gear || !Bake(UWheatOfferRow::StaticClass(), TEXT("WBP_WheatOffer"), bReplace, BuildOffer)) return 1;
    UClass* Shop = Bake(UWheatShopWidget::StaticClass(), TEXT("WBP_WheatShop"), bReplace, [Gear, Forge, Frame](UWidgetTree* Tree)
    {
        BuildShop(Tree, Gear, Forge, Frame);
    });
    return Shop ? 0 : 1;
}
