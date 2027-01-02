#include "UI/Gameplay/PartyGearMenu.h"

#include "Components/TextBlock.h"
#include "Components/Border.h"
#include "Controller/GameplayPlayerController.h"
#include "Framework/Application/IMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunTownShops.h"
#include "Game/Run/RunWeaponOrders.h"
#include "UI/Gameplay/GameplayActionButton.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Theme/DemonicUITheme.h"

namespace
{
    const FName GiftButtons[] = {TEXT("Gift1"), TEXT("Gift2"), TEXT("Gift3")};
}

void UPartyGearMenu::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetIsFocusable(true);
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.ApplyControls(WidgetTree);
    Theme.StyleHud(MenuFrame);
    for (UTextBlock* Label : {ItemTitle.Get(), Advice1.Get(), Advice2.Get(), Advice3.Get()})
    {
        Label->SetAutoWrapText(false);
        Label->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
        Label->SetClipping(EWidgetClipping::ClipToBounds);
    }
    DismissButton->Configure(TEXT("Dismiss"), FText::FromString(TEXT("닫기")));
    for (UGameplayActionButton* Button : {Give1.Get(), Give2.Get(), Give3.Get(), DismissButton.Get()})
    {
        Button->OnActionRequested.AddUObject(this, &UPartyGearMenu::Choose);
    }
}

void UPartyGearMenu::Open(UWidget& Owner, FVector2D Position, const FGameplayViewState& View, FGuid Buyer, int32 OfferIndex, bool bCanBuy)
{
    Close();
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const FRunPartyMember* Member = View.FindCreatedMember(Buyer);
    if (!Controller || !Member
        || !View.ItemShopState.Offers.IsValidIndex(OfferIndex)) return;
    BuyerId = Buyer;
    Revision = View.ItemShopState.Revision;
    const FRunItemShopOffer& Offer = View.ItemShopState.Offers[OfferIndex];
    OfferId = Offer.OfferId;
    FRunPartyMember Trial = *Member;
    const int32 Index = Trial.Items.Add(Offer.Item);
    FText Error;
    const FGameplayTag TargetSlot = RunEquipmentRules::FindQuickEquipSlot(Trial, Index, Error);
    RunItemPresentation::FEquipmentComparison Info;
    if (TargetSlot.IsValid()) Info = RunItemPresentation::CompareEquipment(*Member, Offer.Item, TargetSlot);
    else Info.Warning = Error;
    ItemTitle->SetText(RunItemPresentation::Name(Offer.Item, View.ItemRarities));
    ItemTitle->SetToolTipText(ItemTitle->GetText());
    BeforeText->SetText(Info.Before);
    AfterText->SetText(Info.After);
    Notice->SetText(Info.Warning.IsEmpty() ? FText::Format(FText::FromString(TEXT("빠른 장착 기준 · {0}")), RunItemPresentation::SlotName(TargetSlot)) : Info.Warning);
    Notice->SetToolTipText(Notice->GetText());
    const FGameplayTag Town = View.ItemShopState.ActiveTownTag;
    const FText Cost = Offer.bPartyOrder ? FText::Format(FText::FromString(TEXT("파티 주문 · {0}G")), FText::AsNumber(RunWeaponOrders::Price)) : RunTownShops::DescribePrice(Offer.Item, Town, Member);
    const bool bHP = !Offer.bPartyOrder && RunTownShops::GetCost(Town, RunTownShops::Price(Offer.Item, Town)).HP > 0;
    TradeText->SetText(FText::Format(FText::FromString(bHP ? TEXT("본인 부담  {0} · 판매 불가 · 다음 전투까지 회복 상한 감소") : TEXT("본인 부담  {0} · AI가 거절한 장비는 내 가방으로 돌아옵니다.")), Cost));
    UGameplayActionButton* Buttons[] = {Give1.Get(), Give2.Get(), Give3.Get()};
    UTextBlock* Labels[] = {Advice1.Get(), Advice2.Get(), Advice3.Get()};
    Allies.Reset();
    for (const FRunPartyMember& Ally : View.PartyMembers)
    {
        if (!Ally.bCreated || Ally.CharacterId == Buyer
            || Ally.CurrentHP <= 0.f || !Ally.bHasSkillLoadout
            || Allies.Num() >= UE_ARRAY_COUNT(Buttons)) continue;
        const int32 Row = Allies.Add(Ally.CharacterId);
        const FText Label = FText::Format(FText::FromString(TEXT("[{0}] {1}")), FText::AsNumber(Ally.SlotIndex + 1), Ally.CharacterName);
        Buttons[Row]->Configure(GiftButtons[Row], Label);
        if (UTextBlock* NameLabel = Cast<UTextBlock>(Buttons[Row]->GetContent()))
        {
            NameLabel->SetAutoWrapText(false);
            NameLabel->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
            NameLabel->SetClipping(EWidgetClipping::ClipToBounds);
        }
        Buttons[Row]->SetToolTipText(FText::Format(FText::FromString(TEXT("{0}에게 구매 후 전달 · {1}")), Label, Cost));
        Buttons[Row]->SetIsEnabled(bCanBuy);
        Labels[Row]->SetText(FText::FromString(TEXT("장비 조건 확인 중")));
        Labels[Row]->SetToolTipText(FText::GetEmpty());
    }
    for (int32 Row = 0; Row < UE_ARRAY_COUNT(Buttons); ++Row)
    {
        const ESlateVisibility RowVisibility = Allies.IsValidIndex(Row) ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
        Buttons[Row]->SetVisibility(RowVisibility);
        Labels[Row]->SetVisibility(RowVisibility);
    }
    PartyHeading->SetText(FText::FromString(Allies.IsEmpty() ? TEXT("전달할 동료가 없습니다") : bCanBuy ? TEXT("구매 후 전달  ·  받을 동료를 누르세요") : TEXT("현재 구매할 수 없습니다")));
    Popup = FSlateApplication::Get().PushMenu(Owner.TakeWidget(), FWidgetPath(), TakeWidget(), Position,
        FPopupTransitionEffect(FPopupTransitionEffect::ContextMenu), true, FVector2f::ZeroVector, EPopupMethod::UseCurrentWindow);
    if (Allies.IsEmpty()) return;
    Request = FGuid::NewGuid();
    Controller->OnPartyGearPreview.AddUObject(this, &UPartyGearMenu::ShowAdvice);
    Controller->ServerPreviewPartyGear(Request, BuyerId, OfferId, INDEX_NONE, Revision);
}

void UPartyGearMenu::ShowAdvice(FGuid RequestId, const TArray<FPartyGearPreview>& Results)
{
    if (!Popup.IsValid() || Request != RequestId) return;
    UTextBlock* Labels[] = {Advice1.Get(), Advice2.Get(), Advice3.Get()};
    for (int32 Row = 0; Row < Allies.Num(); ++Row)
    {
        const auto* Match = Results.FindByPredicate([this, Row](const FPartyGearPreview& Entry) { return Entry.CharacterId == Allies[Row]; });
        Labels[Row]->SetText(FText::FromString(Match ? Match->Summary : TEXT("다시 비교해 주세요.")));
        Labels[Row]->SetToolTipText(Labels[Row]->GetText());
    }
}

void UPartyGearMenu::Close()
{
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->OnPartyGearPreview.RemoveAll(this);
    Request.Invalidate();
    if (TSharedPtr<IMenu> Menu = Popup.Pin()) Menu->Dismiss();
    Popup.Reset();
}

void UPartyGearMenu::Choose(FName Action)
{
    if (!Popup.IsValid()) return;
    Close();
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || Controller->IsShopPurchasePending()) return;
    for (int32 Index = 0; Index < Allies.Num(); ++Index)
    {
        if (Action != GiftButtons[Index]) continue;
        Controller->RequestPurchaseShopOffer(BuyerId, OfferId, Revision, Allies[Index]);
        return;
    }
}
