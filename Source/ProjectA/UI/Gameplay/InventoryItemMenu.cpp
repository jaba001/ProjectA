#include "UI/Gameplay/InventoryItemMenu.h"

#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Framework/Application/IMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemSaleRules.h"
#include "Game/Run/RunWeaponSkillTypes.h"
#include "UI/Gameplay/GameplayActionButton.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Theme/DemonicUITheme.h"

namespace
{
    const FName RecipientActions[] = {TEXT("Recipient1"), TEXT("Recipient2"), TEXT("Recipient3")};
}

int32 UInventoryItemMenu::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip, FSlateWindowElementList& Elements,
    int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
    const int32 Base = Super::NativePaint(Args, Geometry, Clip, Elements, Layer, Style, bEnabled);
    return RunItemPresentation::PaintInscription(MenuItemIcon, InscriptionBrush, Elements, Base);
}

void UInventoryItemMenu::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetIsFocusable(true);
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.ApplyControls(WidgetTree);
    Theme.StyleHud(MenuFrame);
    MenuItemName->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    MenuItemName->SetClipping(EWidgetClipping::ClipToBounds);
    MenuHint->SetJustification(ETextJustify::Center);
    MenuHint->SetAutoWrapText(true);
    MenuEquip->Configure(TEXT("Equip"), FText::FromString(TEXT("장착하기")));
    MenuCancel->Configure(TEXT("Cancel"), FText::FromString(TEXT("취소")));
    for (UGameplayActionButton* Button : {MenuEquip.Get(), MenuAction1.Get(), MenuAction2.Get(), MenuAction3.Get(), MenuCancel.Get()})
    {
        Button->OnActionRequested.AddUObject(this, &UInventoryItemMenu::HandleAction);
    }
}

void UInventoryItemMenu::Open(UWidget& Owner, FVector2D Position, const FRunItemDefinition& Item, const FRunWeaponRarityRule* Rarity,
    bool bAllowEquip, bool bAllowSale, bool bAllowTransfer, const TArray<FInventoryRecipient>& Targets)
{
    Close();
    Recipients = Targets;
    SalePrice = RunItemSaleRules::GetPrice(Item);
    bBreaksWeb = Item.Woven.IsValid();
    RunItemPresentation::SetItemIcon(MenuItemIcon, Item, Rarity);
    RunItemPresentation::SetInscriptionBrush(InscriptionBrush, Item);
    MenuItemName->SetText(RunItemPresentation::BaseName(Item));
    MenuItemName->SetToolTipText(MenuItemName->GetText());
    MenuItemName->SetColorAndOpacity(Rarity ? Rarity->Color : FLinearColor::White);
    MenuAction1->Configure(TEXT("Sell"), FText::Format(FText::FromString(TEXT("판매하기   {0}G")), FText::AsNumber(SalePrice)));
    MenuAction2->Configure(TEXT("Discard"), FText::FromString(TEXT("버리기")));
    MenuAction3->Configure(TEXT("Give"), FText::FromString(TEXT("전달하기")));
    MenuEquip->SetIsEnabled(bAllowEquip);
    MenuEquip->SetVisibility(ESlateVisibility::Visible);
    const FText LockReason = RunItemSaleRules::GetLockReason(Item);
    MenuAction1->SetIsEnabled(bAllowSale && SalePrice > 0 && LockReason.IsEmpty());
    MenuAction2->SetIsEnabled(bAllowTransfer && !Item.IsFutureLoan());
    MenuAction3->SetIsEnabled(bAllowTransfer && !Item.IsFutureLoan()
        && !Recipients.IsEmpty());
    if (RunEquipmentRules::IsStartingOutfit(Item)) MenuHint->SetText(FText::FromString(TEXT("시작 의상은 판매·버리기·전달이 불가능합니다.")));
    else if (!LockReason.IsEmpty()) MenuHint->SetText(LockReason);
    else MenuHint->SetText(FText::FromString(bAllowSale ? TEXT("판매·버리기 전 확인합니다.") : TEXT("장비 상점에서만 판매 가능")));
    for (UGameplayActionButton* Button : {MenuAction1.Get(), MenuAction2.Get(), MenuAction3.Get()})
    {
        Button->SetVisibility(ESlateVisibility::Visible);
        Button->SetToolTipText(FText::GetEmpty());
    }
    // Keep the menu in the game window. Slate fits it to the edges and dismisses it on focus loss or Escape.
    // 게임 창 안에서 Slate가 가장자리에 맞춰 메뉴를 배치하고 포커스 이탈이나 Esc 입력 시 닫습니다.
    Popup = FSlateApplication::Get().PushMenu(Owner.TakeWidget(), FWidgetPath(), TakeWidget(), Position,
        FPopupTransitionEffect(FPopupTransitionEffect::ContextMenu), true, FVector2f::ZeroVector, EPopupMethod::UseCurrentWindow);
}

void UInventoryItemMenu::Close()
{
    if (TSharedPtr<IMenu> Menu = Popup.Pin()) Menu->Dismiss();
    Popup.Reset();
}

void UInventoryItemMenu::ShowRecipients()
{
    MenuEquip->SetVisibility(ESlateVisibility::Collapsed);
    MenuHint->SetText(FText::FromString(bBreaksWeb ? TEXT("전달하면 거미줄 연결이 끊깁니다.") : TEXT("받을 파티원을 선택하세요.")));
    MenuHint->SetVisibility(ESlateVisibility::HitTestInvisible);
    UGameplayActionButton* Buttons[] = {MenuAction1.Get(), MenuAction2.Get(), MenuAction3.Get()};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Buttons); ++Index)
    {
        UGameplayActionButton* Button = Buttons[Index];
        Button->SetVisibility(Recipients.IsValidIndex(Index) ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        if (!Recipients.IsValidIndex(Index)) continue;
        Button->Configure(RecipientActions[Index], Recipients[Index].Name);
        Button->SetToolTipText(Recipients[Index].Name);
        // Long names stay on one line so a full party fits at the bottom of the viewport.
        // 화면 아래쪽에서도 파티원 목록이 잘리지 않도록 긴 이름은 한 줄로 표시합니다.
        if (UTextBlock* Label = Cast<UTextBlock>(Button->GetContent()))
        {
            Label->SetAutoWrapText(false);
            Label->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
            Label->SetClipping(EWidgetClipping::ClipToBounds);
            if (UButtonSlot* RecipientSlot = Cast<UButtonSlot>(Label->Slot)) RecipientSlot->SetHorizontalAlignment(HAlign_Fill);
        }
        Button->SetIsEnabled(true);
    }
}

void UInventoryItemMenu::ShowTacticTargets()
{
    ShowRecipients();
    MenuHint->SetText(FText::FromString(TEXT("전술 대상을 선택하세요.")));
    MenuEquip->Configure(TEXT("Equip"), FText::FromString(TEXT("자동 선택")));
    MenuEquip->SetVisibility(ESlateVisibility::Visible);
    MenuEquip->SetIsEnabled(true);
}

void UInventoryItemMenu::ShowConfirmation(bool bSelling)
{
    MenuEquip->SetVisibility(ESlateVisibility::Collapsed);
    MenuHint->SetText(FText::FromString(bSelling ? TEXT("판매 후 복구할 수 없습니다.") : TEXT("버리면 복구할 수 없습니다.")));
    if (bBreaksWeb) MenuHint->SetText(FText::FromString(TEXT("처분하면 거미줄 연결도 끊깁니다.")));
    MenuHint->SetVisibility(ESlateVisibility::HitTestInvisible);
    const FText Price = FText::Format(FText::FromString(TEXT("판매 확정   {0}G")), FText::AsNumber(SalePrice));
    MenuAction1->Configure(bSelling ? TEXT("ConfirmSale") : TEXT("ConfirmDiscard"), bSelling ? Price : FText::FromString(TEXT("버리기 확정")));
    MenuAction1->SetIsEnabled(true);
    MenuAction2->SetVisibility(ESlateVisibility::Collapsed);
    MenuAction3->SetVisibility(ESlateVisibility::Collapsed);
}

void UInventoryItemMenu::HandleAction(FName ActionId)
{
    if (!Popup.IsValid()) return;
    if (ActionId == TEXT("Give"))
    {
        ShowRecipients();
        return;
    }
    if (ActionId == TEXT("Sell") || ActionId == TEXT("Discard"))
    {
        ShowConfirmation(ActionId == TEXT("Sell"));
        return;
    }
    Close();
    if (ActionId == TEXT("Equip")) OnEquip.ExecuteIfBound();
    else if (ActionId == TEXT("ConfirmSale")) OnSaleConfirmed.ExecuteIfBound();
    else if (ActionId == TEXT("ConfirmDiscard")) OnBagChange.ExecuteIfBound(FGuid());
    else
    {
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(RecipientActions); ++Index)
        {
            if (RecipientActions[Index] == ActionId && Recipients.IsValidIndex(Index))
            {
                OnBagChange.ExecuteIfBound(Recipients[Index].CharacterId);
                return;
            }
        }
    }
}
