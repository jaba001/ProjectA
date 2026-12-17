#include "UI/Gameplay/WheatShopWidget.h"

#include "CommonInputModeTypes.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Controller/GameplayPlayerController.h"
#include "Engine/EngineBaseTypes.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunTownLayout.h"
#include "ProjectA.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Gameplay/ShopItemTooltipWidget.h"
#include "UI/Gameplay/WheatGearPanel.h"
#include "UI/Gameplay/WheatShopArt.h"

void UWheatOfferRow::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SelectButton->OnClicked.AddUniqueDynamic(this, &UWheatOfferRow::Select);
}

void UWheatOfferRow::Select()
{
    OnSelect.ExecuteIfBound(OfferId);
}

void UWheatOfferRow::SetSelected(bool bSelected)
{
    SelectedEdge->SetVisibility(bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UWheatOfferRow::RefreshOffer(const FRunItemShopOffer& Offer, const FGameplayViewState& View)
{
    OfferId = Offer.OfferId;
    ProductName->SetText(RunItemPresentation::BaseName(Offer.Item));
    const FRunWeaponRarityRule* Rarity = RunItemPresentation::FindRarity(Offer.Item, View.ItemRarities);
    WheatShopArt::SetIcon(ProductIcon, Offer.Item, Rarity);
    ProductName->SetColorAndOpacity(Rarity ? Rarity->Color : FLinearColor::FromSRGBColor(FColor(251, 238, 208)));
    TArray<FText> Names;
    for (const auto& Skill : RunItemPresentation::SkillDetails(Offer.Item)) Names.Add(Skill.Name);
    if (Names.IsEmpty())
    {
        const FText Stats = RunItemPresentation::DesignStats(Offer.Item);
        const FText Summary = Stats.IsEmpty() ? RunItemPresentation::EquipmentSlotDescription(Offer.Item) : Stats;
        ProductDetail->SetText(FText::FromString(Summary.ToString().Replace(TEXT("\n"), TEXT(" · "))));
    }
    else ProductDetail->SetText(FText::Join(FText::FromString(TEXT(" · ")), Names));
    ProductPrice->SetText(Offer.bSold ? FText::FromString(TEXT("판매됨")) : FText::AsNumber(Offer.Item.Price));
    PriceCoin->SetVisibility(Offer.bSold ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    SetRenderOpacity(Offer.bSold ? 0.55f : 1.f);
    if (!Details) Details = CreateWidget<UShopItemTooltipWidget>(GetOwningPlayer());
    Details->ConfigureItem(Offer.Item, View.ItemRarities, Offer.bSold ? FText::FromString(TEXT("판매 완료")) : FText::FromString(TEXT("선택하여 장비 비교")));
    SetToolTip(Details);
}

bool UWheatShopWidget::Matches(const FGameplayViewState& View)
{
    const FRunEncounterProgress& Visit = View.EncounterProgress;
    if (View.Phase != ERunPhase::Shop || !Visit.IsTownVisit()) return false;
    const FRunEncounterOffer* Offer = Visit.FindSelectedOffer();
    return Visit.TownTag == RunTownLayout::GetBasicTownTag()
        && Offer && Offer->GetResolvedTag() == FRunEncounterOffer::GetBasicItemShopTag();
}

TOptional<FUIInputConfig> UWheatShopWidget::GetDesiredInputConfig() const
{
    return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, false);
}

void UWheatShopWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    BuyButton->OnClicked.AddUniqueDynamic(this, &UWheatShopWidget::Buy);
    RerollButton->OnClicked.AddUniqueDynamic(this, &UWheatShopWidget::Reroll);
    LeaveButton->OnClicked.AddUniqueDynamic(this, &UWheatShopWidget::Leave);
    InventoryButton->OnClicked.AddUniqueDynamic(this, &UWheatShopWidget::Inventory);
}

void UWheatShopWidget::NativeOnDeactivated()
{
    SelectedId = NAME_None;
    BuyerId.Invalidate();
    Stock.Reset();
    OpenInventory.Unbind();
    Super::NativeOnDeactivated();
}

void UWheatShopWidget::RefreshShop(const FGameplayViewState& View, bool bAllowRunCommands)
{
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller) return;
    const FRunItemShopState& Shop = View.ItemShopState;
    bCanLeave = bAllowRunCommands;
    bPending = Controller->IsShopPurchasePending();
    BuyerId = Controller->GetShopBuyerCharacterId(View);
    const FGuid InventoryId = Controller->GetInventoryCharacterId(View);
    const FRunPartyMember* Member = View.FindCreatedMember(BuyerId.IsValid() ? BuyerId : InventoryId);
    Balance = Member ? Member->Gold : 0;
    GoldAmount->SetText(FText::AsNumber(Balance));
    ProgressText->SetText(FText::Format(FText::FromString(TEXT("목숨 {0}     ·     대전 승리 {1} / {2}")), View.LivesRemaining, View.PvpWins, View.PvpWinsTarget));
    ProgressText->SetVisibility(View.LivesRemaining >= 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    ShopRevision = Shop.Revision;
    LeaveButton->SetIsEnabled(bCanLeave);
    LeaveButton->SetToolTipText(bCanLeave ? FText::GetEmpty() : FText::FromString(TEXT("방장이 마을로 돌아갈 수 있습니다.")));
    RerollPrice->SetText(FText::AsNumber(Shop.RerollPrice));
    RerollButton->SetIsEnabled(View.bCanRerollItemShop && BuyerId.IsValid()
        && Shop.SchemaVersion == 1 && Shop.RerollPrice > 0
        && Balance >= Shop.RerollPrice && !bPending);
    RerollButton->SetToolTipText(FText::FromString(TEXT("골드를 사용해 상품을 다시 뽑습니다. 같은 상품이 다시 나올 수 있습니다.")));

    // Keep the frozen offer IDs and revision, even when an unsupported item is hidden.
    // 장착 불가 상품을 숨겨도 저장된 상품 식별자와 상점 리비전을 유지합니다.
    Stock.Reset();
    const URunEquipmentCatalog& Catalog = URunEquipmentCatalog::Get();
    for (const FRunItemShopOffer& Offer : Shop.Offers)
    {
        if (!Catalog.ResolveProfile(Offer.Item)) continue;
        UWheatOfferRow* Row = Cast<UWheatOfferRow>(OfferList->GetChildAt(Stock.Num()));
        if (!Row)
        {
            Row = OfferClass ? CreateWidget<UWheatOfferRow>(GetOwningPlayer(), OfferClass) : nullptr;
            if (!Row)
            {
                UE_LOG(LogProjectA, Warning, TEXT("황금밀밭 무기 상점의 상품 위젯을 확인하세요."));
                break;
            }
            Row->OnSelect.BindUObject(this, &UWheatShopWidget::SelectOffer);
            OfferList->AddChildToVerticalBox(Row);
        }
        Stock.Add(Offer);
        Row->RefreshOffer(Offer, View);
    }
    while (OfferList->GetChildrenCount() > Stock.Num()) OfferList->RemoveChildAt(OfferList->GetChildrenCount() - 1);
    if (!Stock.ContainsByPredicate([this](const FRunItemShopOffer& Entry) { return Entry.OfferId == SelectedId && !Entry.bSold; }))
    {
        const FRunItemShopOffer* First = Stock.FindByPredicate([this](const FRunItemShopOffer& Entry) { return !Entry.bSold && Entry.Item.Price <= Balance; });
        if (!First) First = Stock.FindByPredicate([](const FRunItemShopOffer& Entry) { return !Entry.bSold; });
        SelectedId = First ? First->OfferId : NAME_None;
    }
    if (Shop.SchemaVersion != 1) BuyerId.Invalidate();
    const FRunItemShopOffer* Selected = UpdateSelection();
    GearPanel->RefreshGear(View, InventoryId, Selected ? &Selected->Item : nullptr);

    FText Message = View.FlowMessage;
    if (Message.IsEmpty()) Message = Controller->GetShopPurchaseMessage();
    if (bPending) Message = FText::FromString(TEXT("상점 요청을 처리하고 있습니다."));
    if (Message.IsEmpty() && SelectedId.IsNone()) Message = FText::FromString(TEXT("남은 상품이 없습니다."));
    if (Message.IsEmpty()) Message = FText::FromString(TEXT("상품을 선택하면 착용 중인 장비와 비교합니다."));
    StatusText->SetText(FText::FromString(Message.ToString().Replace(TEXT("\n"), TEXT("  "))));
    StatusText->SetToolTipText(Message);
}

const FRunItemShopOffer* UWheatShopWidget::UpdateSelection()
{
    const FRunItemShopOffer* Selected = nullptr;
    for (int32 Index = 0; Index < Stock.Num(); ++Index)
    {
        const bool bSelected = Stock[Index].OfferId == SelectedId;
        if (bSelected) Selected = &Stock[Index];
        CastChecked<UWheatOfferRow>(OfferList->GetChildAt(Index))->SetSelected(bSelected);
    }
    const TCHAR* Reason = nullptr;
    if (!Selected || Selected->bSold) Reason = TEXT("판매 완료");
    else if (!BuyerId.IsValid()) Reason = TEXT("구매 불가");
    else if (bPending) Reason = TEXT("처리 중");
    else if (Selected->Item.Price <= 0 || Selected->Item.Price > Balance) Reason = TEXT("골드 부족");
    BuyText->SetText(FText::FromString(Reason ? Reason : TEXT("구매")));
    BuyButton->SetIsEnabled(!Reason);
    return Selected;
}

void UWheatShopWidget::SelectOffer(FName OfferId)
{
    SelectedId = OfferId;
    const FRunItemShopOffer* Selected = UpdateSelection();
    GearPanel->PreviewItem(Selected ? &Selected->Item : nullptr);
}

void UWheatShopWidget::Submit(FName OfferId)
{
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || Controller->IsShopPurchasePending()
        || !BuyerId.IsValid() || OfferId.IsNone()) return;
    Controller->RequestPurchaseShopOffer(BuyerId, OfferId, ShopRevision);
}

void UWheatShopWidget::Buy()
{
    if (BuyButton->GetIsEnabled()) Submit(SelectedId);
}

void UWheatShopWidget::Reroll()
{
    if (RerollButton->GetIsEnabled()) Submit(FRunItemShopState::GetRerollOfferId());
}

void UWheatShopWidget::Leave()
{
    if (!bCanLeave) return;
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestLeaveRunEncounter();
}

void UWheatShopWidget::Inventory()
{
    OpenInventory.ExecuteIfBound();
}
