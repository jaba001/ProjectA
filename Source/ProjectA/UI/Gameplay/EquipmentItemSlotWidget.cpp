#include "UI/Gameplay/EquipmentItemSlotWidget.h"
#include "UI/Theme/ProjectUIAudio.h"
#include "UI/Theme/ProjectATextBlock.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Controller/GameplayPlayerController.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunSkillDependencies.h"
#include "InputCoreTypes.h"
#include "UI/Gameplay/EquipmentDragDropOperation.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Gameplay/ShopItemTooltipWidget.h"
#include "UI/Theme/DemonicUITheme.h"
#include "UI/Theme/ProjectATextFit.h"
#include "Components/ScaleBox.h"

int32 UEquipmentItemSlotWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip, FSlateWindowElementList& Elements,
    int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
    const int32 Base = Super::NativePaint(Args, Geometry, Clip, Elements, Layer, Style, bEnabled);
    return RunItemPresentation::PaintInscription(GetInscriptionIcon(), InscriptionBrush, Elements, Base);
}

void UEquipmentItemSlotWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetVisibility(ESlateVisibility::Visible);
    InitializeSlotVisuals();
}

void UEquipmentItemSlotWidget::InitializeSlotVisuals()
{
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Card = WidgetTree->ConstructWidget<UBorder>();
    Theme.StyleInset(Card);
    Card->SetPadding(FMargin(4.0f, 8.0f));
    WidgetTree->RootWidget = Card;
    UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
    Card->SetContent(Content);
    SlotText = WidgetTree->ConstructWidget<UProjectATextBlock>();
    SlotText->SetJustification(ETextJustify::Center);
    Theme.StyleText(SlotText, false, 13);
    // Narrow slot labels shrink instead of clipping, so every label stays whole on one line.
    // 좁은 슬롯 이름은 잘리지 않고 축소되어 항상 한 줄에 온전히 보입니다.
    Content->AddChildToVerticalBox(ProjectATextFit::ShrinkToFit(*WidgetTree, SlotText))->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 5.0f));
    IconSize = WidgetTree->ConstructWidget<USizeBox>();
    Content->AddChildToVerticalBox(IconSize)->SetHorizontalAlignment(HAlign_Center);
    Frame = WidgetTree->ConstructWidget<UBorder>();
    Theme.StyleSlot(Frame);
    Frame->SetPadding(FMargin(8.0f));
    IconSize->SetContent(Frame);
    Icon = WidgetTree->ConstructWidget<UImage>();
    Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
    Frame->SetContent(Icon);
    // Narrow slots keep one shrunken line so every slot has the same height in any language; the tooltip shows the full name.
    // 좁은 슬롯은 축소한 한 줄로 언어와 관계없이 높이를 통일하며 전체 이름은 툴팁에서 보여 줍니다.
    ItemText = WidgetTree->ConstructWidget<UProjectATextBlock>();
    CastChecked<UProjectATextBlock>(ItemText)->EnableItemLabel();
    ItemText->SetJustification(ETextJustify::Center);
    Theme.StyleText(ItemText, false, 13);
    Content->AddChildToVerticalBox(ProjectATextFit::ShrinkToFit(*WidgetTree, ItemText))->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 4.0f));
    StateText = WidgetTree->ConstructWidget<UProjectATextBlock>();
    StateText->SetAutoWrapText(false);
    StateText->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    StateText->SetClipping(EWidgetClipping::ClipToBounds);
    StateText->SetJustification(ETextJustify::Center);
    Theme.StyleText(StateText, false, 12);
    Content->AddChildToVerticalBox(StateText);
}

void UEquipmentItemSlotWidget::UseListPresentation()
{
    if (bListPresentation || !Card) return;
    bListPresentation = true;
    SetIsFocusable(true);
    // Reuse the existing icon and name so selecting a row never rebuilds its drag source.
    // 행 선택 시 드래그 원본을 다시 만들지 않도록 기존 아이콘과 이름을 재사용합니다.
    Icon->RemoveFromParent();
    IconSize->RemoveFromParent();
    ItemText->RemoveFromParent();
    StateText->RemoveFromParent();
    IconSize->SetContent(Icon);
    IconSize->SetWidthOverride(RunItemPresentation::IconSize);
    IconSize->SetHeightOverride(RunItemPresentation::IconSize);
    SlotText->SetVisibility(ESlateVisibility::Collapsed);
    StateText->SetVisibility(ESlateVisibility::Collapsed);
    ItemText->SetAutoWrapText(false);
    ItemText->SetWrapTextAt(0.0f);
    ItemText->SetJustification(ETextJustify::Left);
    ItemText->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    ItemText->SetClipping(EWidgetClipping::ClipToBounds);
    ItemText->SetVisibility(ESlateVisibility::HitTestInvisible);
    UDemonicUITheme::Get().StyleText(ItemText, false, 16);
    Card->SetBrush(FSlateColorBrush(FLinearColor::White));
    Card->SetPadding(FMargin(8.0f, 4.0f));
    USizeBox* RowSize = WidgetTree->ConstructWidget<USizeBox>();
    RowSize->SetMinDesiredHeight(RunItemPresentation::IconSize);
    Card->SetContent(RowSize);
    UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
    RowSize->SetContent(Row);
    UHorizontalBoxSlot* IconSlot = Row->AddChildToHorizontalBox(IconSize);
    IconSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
    IconSlot->SetVerticalAlignment(VAlign_Center);
    UHorizontalBoxSlot* NameSlot = Row->AddChildToHorizontalBox(ItemText);
    NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    NameSlot->SetVerticalAlignment(VAlign_Center);
    UHorizontalBoxSlot* StateSlot = Row->AddChildToHorizontalBox(StateText);
    StateSlot->SetPadding(FMargin(8.0f, 0.0f, 0.0f, 0.0f));
    StateSlot->SetVerticalAlignment(VAlign_Center);
    StateText->SetAutoWrapText(false);
    StateText->SetWrapTextAt(0.0f);
    UpdateSlotHighlight();
}

void UEquipmentItemSlotWidget::SetSelected(bool bInSelected)
{
    bSelected = bInSelected;
    UpdateSlotHighlight();
}

void UEquipmentItemSlotWidget::RefreshSlot(FGuid InCharacterId, int32 InRevision, int32 InItemIndex, const FRunItemDefinition* Item, FGameplayTag InTargetSlot, FName EmptyIcon, const FText& SlotLabel, bool bAllowDrag, const TArray<FRunWeaponRarityRule>& Rarities)
{
    CharacterId = InCharacterId;
    Revision = InRevision;
    ItemIndex = Item ? InItemIndex : INDEX_NONE;
    TargetSlot = InTargetSlot;
    DisplayedItem = Item ? *Item : FRunItemDefinition();
    RunItemPresentation::SetInscriptionBrush(InscriptionBrush, DisplayedItem);
    DisplayedRarities = Rarities;
    const bool bEquipmentSlot = TargetSlot.IsValid();
    const bool bSupported = Item && URunEquipmentCatalog::Get().ResolveProfile(*Item);
    bCanDrag = bAllowDrag && Item && (bEquipmentSlot || bSupported);
    RefreshSlotVisuals(Item, EmptyIcon, SlotLabel, bSupported);
    ResetDropHighlight();

    // Share the same tooltip even when a designer slot replaces the normal visuals.
    // 디자이너 슬롯이 기본 표시를 대체해도 같은 상세 툴팁을 사용합니다.
    const FText State = !Item ? FText::GetEmpty() : bEquipmentSlot ? FText::FromString(TEXT("장착 중")) : FText::FromString(bSupported ? TEXT("보관 중") : TEXT("장착 미지원"));
    if (StateText)
    {
        StateText->SetText(State);
        StateText->SetVisibility(Item && !bListPresentation ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    }
    if (!Item)
    {
        SetToolTip(nullptr);
        SetToolTipText(FText::Format(FText::FromString(TEXT("{0} · 미장착\n마을에서 I로 가방을 열고 장비를 이 슬롯으로 끌어 놓으세요.")), SlotLabel));
        return;
    }
    if (!ItemTooltip) ItemTooltip = CreateWidget<UShopItemTooltipWidget>(GetOwningPlayer());
    ItemTooltip->ConfigureDetails(*Item, DisplayedRarities, State);
    if (GetToolTip() != ItemTooltip)
    {
        SetToolTipText(FText::GetEmpty());
        ItemTooltip->AttachToItem(this);
    }
}

void UEquipmentItemSlotWidget::RefreshSlotVisuals(const FRunItemDefinition* Item, FName EmptyIcon, const FText& SlotLabel, bool bSupported)
{
    const bool bEquipmentSlot = TargetSlot.IsValid();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    SlotText->SetText(SlotLabel);
    SlotText->SetVisibility(bListPresentation || SlotLabel.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    const float Size = bListPresentation ? RunItemPresentation::IconSize : bEquipmentSlot ? 60.0f : 54.0f;
    IconSize->SetWidthOverride(Size);
    IconSize->SetHeightOverride(Size);
    if (!bListPresentation) Frame->SetPadding(FMargin((Size - RunItemPresentation::IconSize) * 0.5f));
    // Single-line names with an ellipsis keep every card the same height; the tooltip carries the full name.
    // 한 줄 이름과 말줄임표로 모든 카드 높이를 같게 유지하며 전체 이름은 툴팁에 표시합니다.
    ItemText->SetWrapTextAt(0.0f);
    StateText->SetWrapTextAt(0.0f);
    Theme.StyleSlot(Frame, Item != nullptr);
    if (Item) RunItemPresentation::SetItemIcon(Icon, *Item, RunItemPresentation::FindRarity(*Item, DisplayedRarities));
    else Theme.SetEquipmentIcon(Icon, EmptyIcon);
    Icon->SetColorAndOpacity(Item ? FLinearColor::White : FLinearColor(0.62f, 0.56f, 0.46f, 0.72f));
    Card->SetRenderOpacity(bListPresentation || !Item || bSupported ? 1.0f : 0.6f);
    // Slot cards show rarity through the name color, so only the list row keeps the bracketed rarity prefix.
    // 슬롯 카드는 이름 색으로 등급을 보여 주므로 목록 행에만 대괄호 등급 접두어를 붙입니다.
    const FText ItemName = !Item ? NSLOCTEXT("Equipment", "Empty", "미장착") : bListPresentation ? RunItemPresentation::Name(*Item, DisplayedRarities) : RunItemPresentation::BaseName(*Item);
    Theme.StyleText(ItemText, false, bListPresentation ? 16 : 13);
    if (const FRunWeaponRarityRule* Rarity = RunItemPresentation::FindRarity(DisplayedItem, DisplayedRarities)) ItemText->SetColorAndOpacity(Rarity->Color);
    ItemText->SetText(bListPresentation && Item ? FText::Format(NSLOCTEXT("Equipment", "ListItem", "{0} (1)"), ItemName) : ItemName);
}

FReply UEquipmentItemSlotWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
    if (bListPresentation && ItemIndex != INDEX_NONE && (KeyEvent.GetKey() == EKeys::Enter || KeyEvent.GetKey() == EKeys::SpaceBar))
    {
        UProjectUIAudio::Play(this, EProjectUISound::Select);
        ItemSelected.ExecuteIfBound(ItemIndex);
        return FReply::Handled();
    }
    return Super::NativeOnKeyDown(Geometry, KeyEvent);
}

void UEquipmentItemSlotWidget::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
    Super::NativeOnMouseEnter(Geometry, MouseEvent);
    if (ItemIndex != INDEX_NONE) UProjectUIAudio::Play(this, EProjectUISound::Hover);
    bListHovered = true;
    UpdateSlotHighlight();
    // Preview only the hovered copy, including the separate choices for either hand.
    // 마우스를 올린 사본만 평가하며 양쪽 손에 착용할 수 있을 때는 손별로 결과를 구분합니다.
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || !ItemTooltip
        || !bCanDrag) return;
    const FGameplayViewState View = Controller->GetCurrentViewState();
    const FRunPartyMember* Member = View.FindCreatedMember(CharacterId);
    if (!Member || Member->Equipment.Revision != Revision
        || !Member->Items.IsValidIndex(ItemIndex)) return;
    const FRunEquipmentProfile* Profile = URunEquipmentCatalog::Get().ResolveProfile(DisplayedItem);
    if (!Profile) return;
    TArray<FText> Lines;
    if (TargetSlot.IsValid())
    {
        const FText Loss = RunSkillDependencies::PreviewChange(*Member, DisplayedItem, FGameplayTag(), ItemIndex);
        if (!Loss.IsEmpty()) Lines.Add(FText::Format(FText::FromString(TEXT("해제 시 {0}")), Loss));
    }
    else
    {
        FGameplayTagContainer Seen;
        for (const FGameplayTag AllowedSlot : Profile->AllowedSlots)
        {
            const FGameplayTag Anchor = URunEquipmentCatalog::ResolveSlot(*Profile, AllowedSlot);
            if (!Anchor.IsValid() || Seen.HasTagExact(Anchor)) continue;
            Seen.AddTag(Anchor);
            const FText Loss = RunSkillDependencies::PreviewChange(*Member, DisplayedItem, Anchor, ItemIndex);
            if (!Loss.IsEmpty()) Lines.Add(FText::Format(FText::FromString(TEXT("{0} 착용 시 {1}")), RunItemPresentation::SlotName(Anchor), Loss));
        }
    }
    if (!Lines.IsEmpty()) ItemTooltip->ConfigureDetails(DisplayedItem, DisplayedRarities, FText::Join(FText::FromString(TEXT("\n")), Lines));
}

void UEquipmentItemSlotWidget::NativeOnMouseLeave(const FPointerEvent& MouseEvent)
{
    Super::NativeOnMouseLeave(MouseEvent);
    bListHovered = false;
    UpdateSlotHighlight();
}

FReply UEquipmentItemSlotWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
    if (ItemIndex != INDEX_NONE && ItemMenuRequested.IsBound()
        && MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
    {
        UProjectUIAudio::Play(this, EProjectUISound::Open);
        ItemMenuRequested.Execute(ItemIndex, MouseEvent.GetScreenSpacePosition());
        return FReply::Handled();
    }
    const bool bSelectItem = bListPresentation && ItemIndex != INDEX_NONE && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton;
    if (bSelectItem)
    {
        UProjectUIAudio::Play(this, EProjectUISound::Select);
        ItemSelected.ExecuteIfBound(ItemIndex);
        SetKeyboardFocus();
    }
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (bCanDrag && Controller && !Controller->IsShopPurchasePending()) return UWidgetBlueprintLibrary::DetectDragIfPressed(MouseEvent, this, EKeys::LeftMouseButton).NativeReply;
    if (bSelectItem) return FReply::Handled();
    return Super::NativeOnMouseButtonDown(Geometry, MouseEvent);
}

FReply UEquipmentItemSlotWidget::NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
    if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton
        && ItemIndex != INDEX_NONE
        && !TargetSlot.IsValid()
        && EquipRequested.IsBound())
    {
        EquipRequested.Execute(ItemIndex);
        return FReply::Handled();
    }
    return Super::NativeOnMouseButtonDoubleClick(Geometry, MouseEvent);
}

void UEquipmentItemSlotWidget::NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& MouseEvent, UDragDropOperation*& OutOperation)
{
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!bCanDrag || !Controller || Controller->IsShopPurchasePending() || ItemIndex == INDEX_NONE) return;
    UEquipmentDragDropOperation* Drag = NewObject<UEquipmentDragDropOperation>(this);
    Drag->CharacterId = CharacterId;
    Drag->ItemIndex = ItemIndex;
    Drag->ExpectedRevision = Revision;
    UEquipmentItemSlotWidget* Preview = CreateWidget<UEquipmentItemSlotWidget>(GetOwningPlayer(), GetClass());
    if (!Preview) return;
    Preview->RefreshSlot(CharacterId, Revision, ItemIndex, &DisplayedItem, FGameplayTag(), NAME_None, FText::GetEmpty(), false, DisplayedRarities);
    Preview->SetVisibility(ESlateVisibility::HitTestInvisible);
    Preview->SetRenderOpacity(0.9f);
    Drag->DefaultDragVisual = Preview;
    Drag->Pivot = EDragPivot::CenterCenter;
    OutOperation = Drag;
    UProjectUIAudio::Play(this, EProjectUISound::Drag);
}

bool UEquipmentItemSlotWidget::NativeOnDragOver(const FGeometry& Geometry, const FDragDropEvent& DragDropEvent, UDragDropOperation* Operation)
{
    const UEquipmentDragDropOperation* Drag = Cast<UEquipmentDragDropOperation>(Operation);
    if (!Drag || !CanAcceptDrop.IsBound()) return false;
    const bool bAccepted = CanAcceptDrop.Execute(Drag, TargetSlot);
    bDropHighlighted = true;
    bDropAccepted = bAccepted;
    UpdateSlotHighlight();
    return true;
}

void UEquipmentItemSlotWidget::NativeOnDragLeave(const FDragDropEvent& DragDropEvent, UDragDropOperation* Operation)
{
    Super::NativeOnDragLeave(DragDropEvent, Operation);
    ResetDropHighlight();
}

bool UEquipmentItemSlotWidget::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& DragDropEvent, UDragDropOperation* Operation)
{
    ResetDropHighlight();
    const UEquipmentDragDropOperation* Drag = Cast<UEquipmentDragDropOperation>(Operation);
    if (!Drag || !ReceiveDrop.IsBound()) return false;
    return ReceiveDrop.Execute(Drag, TargetSlot);
}

void UEquipmentItemSlotWidget::ResetDropHighlight()
{
    bDropHighlighted = false;
    UpdateSlotHighlight();
}

void UEquipmentItemSlotWidget::UpdateSlotHighlight()
{
    if (!bListPresentation)
    {
        if (!Frame) return;
        if (bDropHighlighted) Frame->SetBrushColor(bDropAccepted ? FLinearColor(0.62f, 1.0f, 0.65f, 1.0f) : FLinearColor(1.0f, 0.35f, 0.3f, 1.0f));
        else UDemonicUITheme::Get().StyleSlot(Frame, ItemIndex != INDEX_NONE);
        return;
    }
    if (!Card) return;
    const bool bUnsupported = ItemIndex != INDEX_NONE && !URunEquipmentCatalog::Get().ResolveProfile(DisplayedItem);
    StateText->SetText(bSelected ? NSLOCTEXT("Equipment", "SelectedItem", "선택") : bUnsupported ? NSLOCTEXT("Equipment", "Unsupported", "장착 미지원") : FText::GetEmpty());
    StateText->SetVisibility(bSelected || bUnsupported ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    FLinearColor Background = FLinearColor::FromSRGBColor(FColor(9, 35, 38, 220));
    if (bDropHighlighted) Background = bDropAccepted ? FLinearColor(0.1f, 0.24f, 0.1f, 0.92f) : FLinearColor(0.3f, 0.09f, 0.06f, 0.92f);
    else if (bSelected) Background = FLinearColor::FromSRGBColor(FColor(44, 93, 88));
    else if (bListHovered) Background = FLinearColor::FromSRGBColor(FColor(28, 67, 66));
    Card->SetBrushColor(Background);
    const FRunWeaponRarityRule* Rarity = RunItemPresentation::FindRarity(DisplayedItem, DisplayedRarities);
    ItemText->SetColorAndOpacity(Rarity ? Rarity->Color : bSelected || bListHovered ? FLinearColor(1.0f, 0.96f, 0.84f) : FLinearColor(0.91f, 0.87f, 0.81f));
}
