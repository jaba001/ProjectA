#include "UI/Gameplay/RunEncounterWidget.h"
#include "UI/Gameplay/GoldInterestTooltipWidget.h"
#include "UI/Gameplay/TownNameplate.h"
#include "ProjectA.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "UI/ProjectALocalization.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "CommonInputModeTypes.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Overlay.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Controller/GameplayPlayerController.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/Texture2D.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunInnTable.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunTownShops.h"
#include "Game/Run/RunTownFair.h"
#include "Game/Run/RunWeaponOrders.h"
#include "Game/Town/TownBuilding.h"
#include "UI/Gameplay/GameplayActionButton.h"
#include "UI/Gameplay/CharacterInventoryPanel.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Gameplay/PartyGearMenu.h"
#include "UI/Gameplay/ShopItemTooltipWidget.h"
#include "UI/Theme/DemonicUITheme.h"

namespace
{
    constexpr int32 DepartureIndex = RunTownLayout::SlotCount;
    constexpr int32 QuestIndex = DepartureIndex + 1;
    constexpr int32 InnIndex = QuestIndex + 1;
    constexpr int32 ChiefIndex = InnIndex + 1;
    constexpr int32 SiteIndex = ChiefIndex + 1;

    struct FShopAction
    {
        FText Label;
        bool bEnabled = false;
    };

    // One decision drives both the label and button. The server still validates each transaction.
    // 안내 문구와 버튼 활성 여부를 함께 정하고 거래마다 서버에서 다시 검증합니다.
    FShopAction ResolveShopAction(const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer, int32 Price,
        const TCHAR* Blocked = nullptr, FGameplayTag TownTag = FGameplayTag(), bool bFreeReroll = false)
    {
        const RunTownShops::FCost Cost = RunTownShops::GetCost(TownTag, Price);
        if (Blocked) return {FText::FromString(Blocked)};
        if (!Buyer) return {FText::FromString(TEXT("대상 없음"))};
        if (!Controller || (Price <= 0 && !bFreeReroll)) return {FText::FromString(TEXT("이용 불가"))};
        if (Controller->IsShopPurchasePending()) return {FText::FromString(TEXT("처리 중"))};
        if (!RunTownShops::CanPay(*Buyer, Cost)) return {FText::FromString(Cost.HP > 0 ? TEXT("체력 부족") : TEXT("골드 부족"))};
        return {FText::FromString(TEXT("구매")), true};
    }

    const TCHAR* FullHealthReason(const FRunPartyMember* Buyer, const FRunShopBuyerView* BuyerView)
    {
        if (!Buyer || !BuyerView || Buyer->CurrentHP < RunTownEffects::RecoveryLimit(*Buyer, BuyerView->MaxHP)) return nullptr;
        return Buyer->PaidHP > 0 ? TEXT("회복 상한") : TEXT("HP 가득 참");
    }

    bool HasShopRevision(int32 Revision)
    {
        return Revision > 0 && Revision < MAX_int32;
    }

    bool IsSkillShopAvailable(const FRunSkillShopState& Shop)
    {
        // A revision-zero skill shop can sell its existing offers but cannot reroll.
        // 진열 번호가 0인 스킬 상점은 보유 상품 판매만 가능하고 리롤은 불가합니다.
        if (Shop.SchemaVersion != 1) return false;
        return Shop.Revision == 0 || HasShopRevision(Shop.Revision);
    }

    FText RerollDescription(bool bItemShop, bool bAvailable, bool bPaysHP)
    {
        if (bItemShop)
        {
            if (!bAvailable) return FText::FromString(TEXT("현재 진열은 리롤할 수 없습니다. 남은 상품을 구매하거나 상점을 나갈 수 있습니다."));
            if (bPaysHP) return FText::FromString(TEXT("체력을 내고 상품을 최대 5개 다시 뽑습니다. 같은 상품이 나올 수 있습니다.\n리롤할 때마다 이 상점의 리롤 비용만 오릅니다.\n낸 HP만큼 다음 전투 시작 전까지 회복 상한이 낮아집니다."));
            return FText::FromString(TEXT("내 골드로 상품을 최대 5개 다시 뽑습니다. 같은 상품이 나올 수 있습니다.\n리롤할 때마다 이 상점의 리롤 비용만 1G씩 오릅니다."));
        }
        if (!bAvailable) return FText::FromString(TEXT("현재 진열은 리롤할 수 없습니다. 남은 상품과 회복 서비스를 이용할 수 있습니다."));
        return FText::FromString(TEXT("내 골드로 스킬을 최대 5개까지 중복 없이 다시 뽑습니다. 이전 스킬이 다시 나올 수 있습니다."));
    }

    FText EncounterShopDescription(const FRunEncounterOffer& Offer)
    {
        const FGameplayTag Tag = Offer.GetResolvedTag();
        if (Tag.MatchesTag(FRunEncounterOffer::GetRarityItemShopTag())) return NSLOCTEXT("RunShop", "RarityStock", "선택한 등급의 상품을 최대 5개 진열합니다. 해당 등급의 가용 상품이 적으면 진열 수도 줄어듭니다.");
        if (Tag.MatchesTag(FRunEncounterOffer::GetTagItemShopTag())) return FText::FromString(TEXT("선택한 종류의 장비를 최대 5개 진열합니다."));
        if (Tag.MatchesTag(FRunEncounterOffer::GetItemShopTag())) return FText::FromString(TEXT("공통 장비와 이 마을 특산품 중 최대 5개를 진열합니다."));
        if (Tag.MatchesTag(FRunEncounterOffer::GetRecoveryTag())) return NSLOCTEXT("RunShop", "RecoveryChoice", "샘물을 마셔 생존한 본인 캐릭터의 HP를 회복합니다. 최대 HP이면 이용할 수 없습니다.");
        if (Tag.MatchesTag(FRunEncounterOffer::GetRevivalTag())) return NSLOCTEXT("RunShop", "RevivalChoice", "사망한 본인 직접 조작 캐릭터를 부활시킵니다. AI 동료는 대상이 아닙니다.");
        if (Tag.MatchesTag(FRunEncounterOffer::GetConsumableShopTag())) return NSLOCTEXT("RunShop", "ConsumableChoice", "전투에서 사용할 회복 소모품을 구매합니다. 본인 생존 캐릭터만 구매할 수 있습니다.");
        return NSLOCTEXT("RunShop", "SkillChoice", "이 Run에 저장된 스킬 상품과 HP 회복 서비스를 이용합니다.");
    }

    // Resolve the localized encounter name with the saved display name as fallback.
    // 저장된 표시 이름을 대체값으로 사용하여 인카운터 이름을 현지화합니다.
    FText EncounterName(const FRunEncounterOffer& Offer)
    {
        return ProjectALocalization::Content(TEXT("Encounter.") + Offer.EncounterId.ToString() + TEXT(".Name"), Offer.GetDisplayName());
    }
}

TOptional<FUIInputConfig> URunEncounterWidget::GetDesiredInputConfig() const
{
    return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, false);
}

void URunEncounterWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    UOverlay* Root = CastChecked<UOverlay>(WidgetTree->RootWidget);
    Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Theme.StyleBackdrop(Backdrop, BackdropImage);
    TownClickCatcher->SetVisibility(ESlateVisibility::Collapsed);
    TownLabelCanvas->SetVisibility(ESlateVisibility::Collapsed);
    UClass* PlateClass = LoadClass<UTownNameplate>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_TownNameplate.WBP_TownNameplate_C"));
    if (!PlateClass) UE_LOG(LogProjectA, Warning, TEXT("마을 이름표 위젯을 찾지 못했습니다."));
    for (int32 Index = 0; PlateClass && Index <= SiteIndex; ++Index)
    {
        UTownNameplate* Label = CreateWidget<UTownNameplate>(this, PlateClass);
        if (!Label || !Label->NameplateBorder
            || !Label->NameplateText)
        {
            UE_LOG(LogProjectA, Warning, TEXT("마을 이름표의 배경과 글자 연결을 확인하세요."));
            break;
        }
        UCanvasPanelSlot* CanvasSlot = TownLabelCanvas->AddChildToCanvas(Label);
        CanvasSlot->SetAutoSize(true);
        CanvasSlot->SetAlignment(FVector2D(0.5f, 1.0f));
        Label->SetVisibility(ESlateVisibility::Collapsed);
        TownLabels.Add(Label);
        StyleTownLabel(Index, false);
    }
    TownLabelBuildings.SetNum(SiteIndex + 1);
    ContentFit->SetStretchDirection(EStretchDirection::DownOnly);
    InventorySize->SetClipping(EWidgetClipping::ClipToBounds);
    MerchantSize->SetClipping(EWidgetClipping::ClipToBounds);
    Theme.StylePanel(EncounterPanel);
    UVerticalBox* Content = MerchantContent;
    UBorder* TitleBar = WidgetTree->ConstructWidget<UBorder>();
    Theme.StyleSectionHeader(TitleBar);
    TitleBar->SetPadding(FMargin(20.0f, 8.0f));
    Content->AddChildToVerticalBox(TitleBar);
    Title = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_EncounterTitle"));
    Title->SetJustification(ETextJustify::Center);
    Title->SetAutoWrapText(true);
    Title->SetWrapTextAt(532.0f);
    Title->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
    TitleBar->SetContent(Title);
    Theme.AddDivider(WidgetTree, Content);
    UScrollBox* MerchantScroll = WidgetTree->ConstructWidget<UScrollBox>();
    MerchantScroll->SetOrientation(Orient_Vertical);
    MerchantScroll->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
    Content->AddChildToVerticalBox(MerchantScroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    Actions = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("EncounterActions"));
    MerchantScroll->AddChild(Actions);
    for (int32 Index = 0; Index < RunTownLayout::SlotCount; ++Index)
    {
        UGameplayActionButton* Button = WidgetTree->ConstructWidget<UGameplayActionButton>();
        Button->OnActionRequested.AddUObject(this, &URunEncounterWidget::HandleSelection);
        Actions->AddChildToVerticalBox(Button)->SetPadding(FMargin(0.0f, 5.0f));
        ChoiceButtons.Add(Button);
    }
    ShopBalance = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_ShopBalance"));
    Actions->AddChildToVerticalBox(ShopBalance)->SetPadding(FMargin(0.0f, 5.0f));
    ShopBalance->SetAutoWrapText(true);
    ShopBalance->SetWrapTextAt(540.0f);
    ShopHint = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_ShopHint"));
    ShopHint->SetAutoWrapText(true);
    ShopHint->SetWrapTextAt(540.0f);
    Actions->AddChildToVerticalBox(ShopHint)->SetPadding(FMargin(0.0f, 5.0f));
    ShopActions = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ShopActions"));
    Actions->AddChildToVerticalBox(ShopActions);
    RecoveryButton = WidgetTree->ConstructWidget<UGameplayActionButton>(UGameplayActionButton::StaticClass(), TEXT("Button_ShopRecovery"));
    RecoveryButton->OnActionRequested.AddUObject(this, &URunEncounterWidget::HandlePurchase);
    Content->AddChildToVerticalBox(RecoveryButton)->SetPadding(FMargin(0.0f, 5.0f));
    RerollButton = WidgetTree->ConstructWidget<UGameplayActionButton>(UGameplayActionButton::StaticClass(), TEXT("Button_ShopReroll"));
    RerollButton->OnActionRequested.AddUObject(this, &URunEncounterWidget::HandlePurchase);
    Content->AddChildToVerticalBox(RerollButton)->SetPadding(FMargin(0.0f, 5.0f));
    LeaveButton = WidgetTree->ConstructWidget<UGameplayActionButton>(UGameplayActionButton::StaticClass(), TEXT("Button_LeaveShop"));
    LeaveButton->Configure(TEXT("Leave"), NSLOCTEXT("RunEncounter", "Leave", "나가기"));
    LeaveButton->OnActionRequested.AddUObject(this, &URunEncounterWidget::HandleLeave);
    Content->AddChildToVerticalBox(LeaveButton)->SetPadding(FMargin(0.0f, 5.0f));
    Message = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_EncounterMessage"));
    Message->SetAutoWrapText(true);
    Message->SetWrapTextAt(540.0f);
    Content->AddChildToVerticalBox(Message)->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 0.0f));
    // Fit the width only. The bottom bar gets its height from its visible children.
    // 하단 막대는 보이는 자식으로 높이를 정하므로 가로 폭에만 맞춥니다.
    DungeonChoiceBar->SetStretch(EStretch::ScaleToFitX);
    DungeonChoiceBar->SetStretchDirection(EStretchDirection::DownOnly);
    Theme.StyleInset(DungeonPanel);
    Theme.StyleHud(TownHeading);
    Text_DungeonChoiceTitle->SetJustification(ETextJustify::Center);
    Text_DungeonChoiceMessage->SetJustification(ETextJustify::Center);
    Text_DungeonChoiceMessage->SetWrapTextAt(520.f);
    Button_TownDepart->OnActionRequested.AddUObject(this, &URunEncounterWidget::HandleTownDepart);
    Button_TownQuest->Configure(TEXT("Quest"), FText::FromString(TEXT("용병 길드\n몬스터 토벌")));
    Button_TownQuest->OnActionRequested.AddUObject(this, &URunEncounterWidget::HandleQuest);
    if (TownEventsSize && Button_TownEvents) Button_TownEvents->OnActionRequested.AddUObject(this, &URunEncounterWidget::HandleTownEvents);
    else UE_LOG(LogProjectA, Warning, TEXT("WBP_RunEncounterWidget에 마을 사건 버튼 연결이 없습니다."));
    Theme.ApplyControls(WidgetTree);
    Theme.StyleText(Title, true, 28);
    Theme.StyleText(ShopBalance, true, 18);
    Theme.StyleText(ShopHint, false, 14);
    Theme.StyleText(Message, false, 14);
    Theme.StyleText(TownName, true);
    Theme.StyleText(Text_DungeonChoiceTitle, true);
}

void URunEncounterWidget::RefreshEncounter(const FGameplayViewState& View, bool bAllowRunCommands, bool bWorldPresentation)
{
    if (!Actions) return;
#if WITH_DEV_AUTOMATION_TESTS
    ++RefreshCount;
#endif
    bRunCommandsAllowed = bAllowRunCommands;
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    BuyerCharacterId = Controller ? Controller->GetShopBuyerCharacterId(View) : FGuid();
    const FRunPartyMember* Buyer = BuyerCharacterId.IsValid() ? View.PartyMembers.FindByPredicate([this](const FRunPartyMember& Member) { return Member.CharacterId == BuyerCharacterId; }) : nullptr;
    const FRunShopBuyerView* BuyerView = Buyer ? View.ShopBuyerViews.FindByPredicate([this](const FRunShopBuyerView& Entry) { return Entry.CharacterId == BuyerCharacterId; }) : nullptr;
    const bool bInShop = View.Phase == ERunPhase::Shop;
    const bool bDungeonChoice = (bWorldPresentation || View.bTownPaused)
        && View.Phase == ERunPhase::EncounterChoice;
    const bool bTown = View.EncounterProgress.IsTownVisit();
    const bool bItemShop = bInShop && View.EncounterProgress.IsItemShop();
    if (GearComparison) GearComparison->Close();
    ItemOfferIndices.Reset();
    TArray<int32>& VisibleItemOfferIndices = ItemOfferIndices;
    if (bItemShop)
    {
        // Filter presentation without rewriting frozen stock or changing saved offer identities.
        // 고정된 진열과 저장된 상품 식별자는 변경하지 않고 표시 대상만 선별합니다.
        const URunEquipmentCatalog& Equipment = URunEquipmentCatalog::Get();
        for (int32 Index = 0; Index < View.ItemShopState.Offers.Num(); ++Index)
        {
            if (Equipment.ResolveProfile(View.ItemShopState.Offers[Index].Item)) VisibleItemOfferIndices.Add(Index);
        }
    }
    const FRunEncounterOffer* SelectedOffer = View.EncounterProgress.FindSelectedOffer();
    const bool bService = bInShop && SelectedOffer && SelectedOffer->IsService();
    // Only saves that still carry combat consumables buy from the consumable shop.
    // 전투 소모품이 남아 있는 저장만 소모품 상점에서 구매합니다.
    const bool bShowService = bService && (!SelectedOffer->GetResolvedTag().MatchesTag(FRunEncounterOffer::GetConsumableShopTag()) || View.RecoveryState.SchemaVersion == 1);
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Backdrop->SetVisibility(bWorldPresentation ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    ContentFit->SetVisibility(bDungeonChoice ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
    const bool bTownOverview = bTown && bDungeonChoice;
    RefreshTownHeading(View, bTownOverview);
    InventorySize->SetVisibility(bInShop ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    ShopNpcFocusGap->SetVisibility(bInShop && bWorldPresentation ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    MerchantSize->SetHeightOverride(bInShop ? InventorySize->GetHeightOverride() : 440.0f);
    if (bInShop)
    {
        // Reading owned inventory remains available when the character cannot buy, including after death.
        // 사망 등으로 구매할 수 없어도 본인 캐릭터의 보유 현황은 계속 열람합니다.
        const FGuid InventoryCharacterId = Controller ? Controller->GetInventoryCharacterId(View) : FGuid();
        InventoryPanel->RefreshInventory(View, InventoryCharacterId);
    }
    ShopRevision = bInShop ? (bService ? View.RecoveryState.Revision : bItemShop ? View.ItemShopState.Revision : View.SkillShopState.Revision) : INDEX_NONE;
    ShopBalance->SetVisibility(bInShop ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    ShopHint->SetVisibility(bInShop ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    ShopActions->SetVisibility(bInShop ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (!bInShop)
    {
        for (int32 Index = 0; Index < ShopCards.Num(); ++Index)
        {
            ShopCards[Index]->SetToolTipText(FText::GetEmpty());
            ShopCards[Index]->SetToolTip(nullptr);
            ShopButtons[Index]->SetToolTipText(FText::GetEmpty());
        }
    }
    const bool bSkillShop = bInShop && !bItemShop
        && !bService && View.SkillShopState.SchemaVersion == 1;
    const bool bShowReroll = bSkillShop
        || (bItemShop && View.ItemShopState.SchemaVersion == 1);
    RecoveryButton->SetVisibility(bShowService || bSkillShop ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    RerollButton->SetVisibility(bShowReroll ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (bInShop)
    {
        FText Balance = Buyer ? FText::Format(FText::FromString(TEXT("보유 골드 {0}G")), FText::AsNumber(Buyer->Gold)) : FText::FromString(TEXT("구매 가능한 캐릭터가 없습니다."));
        if (bService && Buyer
            && BuyerView)
        {
            Balance = FText::Format(FText::FromString(TEXT("{0} · HP {1}/{2}")), Balance, FText::AsNumber(Buyer->CurrentHP), FText::AsNumber(BuyerView->MaxHP));
            if (Buyer->CurrentMP >= 0.f) Balance = FText::Format(FText::FromString(TEXT("{0} · MP {1}/{2}")), Balance, FText::AsNumber(Buyer->CurrentMP), FText::AsNumber(BuyerView->MaxMP));
        }
        if (BuyerView && !BuyerView->CompanionStatus.IsEmpty()) Balance = FText::Join(FText::FromString(TEXT(" · ")), Balance, BuyerView->CompanionStatus);
        ShopBalance->SetText(Balance);
        UGoldInterestTooltipWidget::Refresh(ShopBalance, View, Buyer);
        if (bItemShop)
        {
            int32 Remaining = 0;
            int32 Orders = 0;
            bool bOrdered = false;
            for (const int32 Index : VisibleItemOfferIndices)
            {
                const FRunItemShopOffer& Offer = View.ItemShopState.Offers[Index];
                if (Offer.bPartyOrder)
                {
                    ++Orders;
                    bOrdered = Offer.bSold;
                }
                else if (!Offer.bSold) ++Remaining;
            }
            const FText Summary = FText::FromString(TEXT("남은 상품 {0} / {1}    우클릭으로 장비 비교 · 구매 후 전달\n가방에서 장비를 두 번 누르면 착용합니다."));
            FText Hint = FText::Format(Summary, FText::AsNumber(Remaining), FText::AsNumber(VisibleItemOfferIndices.Num() - Orders));
            if (Orders > 0)
            {
                const FText OrderHint = FText::FromString(bOrdered ? TEXT("{0}\n파티 주문 완료 · 일반 상품만 리롤할 수 있습니다.") : TEXT("{0}\n파티 주문 · 아래 고정 {1}종 중 하나를 {2}G에 구매할 수 있습니다."));
                Hint = FText::Format(OrderHint, Hint, FText::AsNumber(Orders), FText::AsNumber(RunWeaponOrders::Price));
            }
            else if (Remaining == 0)
            {
                const bool bEmpty = VisibleItemOfferIndices.IsEmpty();
                const FText StockHint = FText::FromString(bEmpty ? TEXT("진열할 장비가 없습니다.") : TEXT("현재 상품은 모두 판매되었습니다."));
                const FText Next = FText::FromString(View.bCanRerollItemShop ? TEXT("리롤하여 새 상품을 확인하거나 나갈 수 있습니다.") : TEXT("리롤할 수 없습니다. 나가기를 선택해 진행할 수 있습니다."));
                Hint = FText::Format(FText::FromString(TEXT("{0}\n{1} {2}")), Hint, StockHint, Next);
            }
            if (View.ItemShopState.bBreaksInnPromise) Hint = FText::FromString(TEXT("구매하거나 리롤하면 별과의 약속이 깨집니다."));
            ShopHint->SetText(View.ItemShopState.SchemaVersion == 0 ? NSLOCTEXT("RunItemShop", "LegacyRun", "이전 저장에는 아이템 상점이 적용되지 않습니다. 새 Run에서 이용할 수 있습니다.") : Hint);
        }
        else if (bService) ShopHint->SetText(FText::GetEmpty());
        else if (View.SkillShopState.SchemaVersion == 0) ShopHint->SetText(NSLOCTEXT("RunSkillShop", "ShopUnavailable", "이 저장에서는 스킬 상점을 이용할 수 없습니다."));
        else if (View.SkillShopState.Revision == 0) ShopHint->SetText(NSLOCTEXT("RunSkillShop", "LegacyStock", "이전 저장의 스킬 상품과 HP 회복은 그대로 구매할 수 있습니다. 리롤은 새 Run에서 이용할 수 있습니다."));
        else ShopHint->SetText(NSLOCTEXT("RunSkillShop", "RerollRules", "가용 스킬 최대 5개 진열 · 전체 리롤 · 비용 1 → 2 → 3G… · 구매한 스킬은 본인에게 Run 동안 적용되며 같은 스킬은 한 번만 구매할 수 있습니다."));
        const int32 OfferCount = bService ? 0 : bItemShop ? VisibleItemOfferIndices.Num() : View.SkillShopState.Offers.Num();
        EnsureShopCards(OfferCount);
        for (int32 Index = 0; Index < ShopButtons.Num(); ++Index)
        {
            UGameplayActionButton* Button = ShopButtons[Index];
            const bool bVisible = Index < OfferCount;
            ShopCards[Index]->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
            if (!bVisible)
            {
                ShopCards[Index]->SetToolTipText(FText::GetEmpty());
                ShopCards[Index]->SetToolTip(nullptr);
                Button->SetToolTipText(FText::GetEmpty());
                Button->SetIsEnabled(false);
                continue;
            }
            Theme.StyleText(ShopNames[Index], true, 17);
            if (bItemShop) RefreshItemCard(Index, VisibleItemOfferIndices[Index], View, Controller, Buyer);
            else RefreshSkillCard(Index, View, Controller, Buyer);
        }
        if (bShowService) RefreshService(View.RecoveryState, SelectedOffer->GetResolvedTag(), Controller, Buyer, BuyerView);
        else if (bSkillShop) RefreshSkillRecovery(View.SkillShopState, Controller, Buyer, BuyerView);
        if (bShowReroll) RefreshReroll(View, Controller, Buyer, bItemShop);
    }
    RefreshChoiceButtons(View, bAllowRunCommands, bDungeonChoice);
    // The fallback panel opens the quest board when a hunt is available. Only the town gate skips the quest.
    // 토벌을 받을 수 있을 때 대체 패널은 퀘스트 게시판을 열고, 성문으로 출발할 때만 퀘스트를 건너뜁니다.
    const bool bTownPanel = bTown && !bWorldPresentation
        && View.Phase == ERunPhase::EncounterChoice;
    const bool bLeaveVisible = bInShop || bTownPanel;
    const TCHAR* LeaveLabel = bTown ? TEXT("마을로 돌아가기") : TEXT("나가기");
    const bool bReady = Controller && View.TownReadyCharacters.Contains(Controller->GetInventoryCharacterId(View));
    const TCHAR* Departure = bReady ? TEXT("준비 완료") : View.bPersonalTown ? TEXT("PvP 출발 준비") : TEXT("출발");
    if (bTownPanel) LeaveLabel = View.bPveQuestAvailable ? TEXT("퀘스트 게시판") : Departure;
    LeaveButton->Configure(TEXT("Leave"), FText::FromString(LeaveLabel));
    LeaveButton->SetVisibility(bLeaveVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    LeaveButton->SetIsEnabled(bLeaveVisible
        && bAllowRunCommands
        && (!bTownPanel || !bReady));
    Button_TownDepart->SetIsEnabled(bTownOverview
        && bAllowRunCommands
        && !bReady);
    Button_TownDepart->Configure(TEXT("Depart"), FText::FromString(View.bPveQuestAvailable ? TEXT("출발\n퀘스트 없이 PvP로") : View.bPersonalTown ? Departure : TEXT("출발\n다음 전투로")));
    Button_TownQuest->Configure(TEXT("Quest"), FText::FromString(TEXT("용병 길드\n몬스터 토벌")));
    Button_TownQuest->SetIsEnabled(bTownOverview && bAllowRunCommands);
    const bool bPersonalService = bTownOverview && Controller
        && Controller->CanChangeEquipment(View, Controller->GetInventoryCharacterId(View));
    const bool bAcceptClicks = bTownOverview && (bAllowRunCommands || bPersonalService);
    TownClickCatcher->SetVisibility(bAcceptClicks ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    RefreshTownLabels(View, bTownOverview);
    FText DisplayMessage = View.FlowMessage;
    if (bTownOverview
        && Controller
        && Controller->HasAuthority()
        && (View.bTownPaused || !View.MissingTownOrdinals.IsEmpty())) RefreshTownInterruption(View, DisplayMessage);
    else PendingAIOrdinal = INDEX_NONE;
    if (bInShop && Controller && !Controller->GetShopPurchaseMessage().IsEmpty()) DisplayMessage = DisplayMessage.IsEmpty() ? Controller->GetShopPurchaseMessage() : FText::Format(NSLOCTEXT("RunSkillShop", "FlowAndPurchaseMessage", "{0}\n{1}"), DisplayMessage, Controller->GetShopPurchaseMessage());
    if (bInShop && Controller && Controller->IsShopPurchasePending()) DisplayMessage = NSLOCTEXT("RunShop", "Pending", "상점 요청을 처리하는 중입니다.");
    if (DisplayMessage.IsEmpty() && !bAllowRunCommands)
    {
        if (bService) DisplayMessage = NSLOCTEXT("RunRecovery", "HostLeaves", "본인 캐릭터의 회복 서비스를 구매할 수 있습니다. 인카운터 나가기는 Host가 결정합니다.");
        else if (bItemShop) DisplayMessage = NSLOCTEXT("RunItemShop", "HostLeaves", "본인 골드로 아이템 구매와 리롤을 할 수 있습니다. 상점 나가기는 Host가 결정합니다.");
        else if (bInShop && View.SkillShopState.Revision > 0) DisplayMessage = NSLOCTEXT("RunSkillShop", "HostShopActions", "본인 골드로 스킬 구매, HP 회복과 리롤을 할 수 있습니다. 상점 나가기는 Host가 결정합니다.");
        else DisplayMessage = bInShop ? NSLOCTEXT("RunSkillShop", "HostLeaves", "본인 캐릭터의 스킬과 HP 회복을 구매할 수 있습니다. 상점 나가기는 Host가 결정합니다.") : NSLOCTEXT("RunEncounter", "HostOnly", "Host의 진행을 기다리는 중입니다.");
    }
    if (bTownOverview)
    {
        const auto* Speaker = View.ResourceViews.FindByPredicate([&](const FRunShopBuyerView& Entry)
        {
            return !Entry.CompanionQuote.IsEmpty() && (!View.bPersonalTown || Entry.CharacterId == BuyerCharacterId);
        });
        if (Speaker) DisplayMessage = DisplayMessage.IsEmpty() ? Speaker->CompanionQuote : FText::Join(FText::FromString(TEXT("\n")), DisplayMessage, Speaker->CompanionQuote);
    }
    Message->SetText(DisplayMessage);
    Message->SetVisibility(DisplayMessage.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    Text_DungeonChoiceMessage->SetText(DisplayMessage);
    Text_DungeonChoiceMessage->SetVisibility(DisplayMessage.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    Text_DungeonChoiceTitle->SetVisibility(bTownOverview ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    const bool bShowTownBar = TownDepartSize->GetVisibility() != ESlateVisibility::Collapsed || TownQuestSize->GetVisibility() != ESlateVisibility::Collapsed
        || (TownEventsSize && TownEventsSize->GetVisibility() != ESlateVisibility::Collapsed)
        || !DisplayMessage.IsEmpty();
    const bool bShowBar = bDungeonChoice
        && (!bTown || bShowTownBar);
    DungeonChoiceBar->SetVisibility(bShowBar ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    if (bTownOverview)
    {
        Title->SetText(FText::GetEmpty());
        Text_DungeonChoiceTitle->SetText(FText::GetEmpty());
        return;
    }
    if (View.Phase == ERunPhase::EncounterChoice)
    {
        Title->SetText(bTown ? FText::Format(NSLOCTEXT("RunEncounter", "TownChooseNamed", "{0} · 들를 건물 선택"), View.EncounterProgress.TownName) : bDungeonChoice ? NSLOCTEXT("RunEncounter", "DungeonChoose", "갈림길 · 이동할 통로 선택") : NSLOCTEXT("RunEncounter", "Choose", "인카운터 선택"));
    }
    else if (View.Phase == ERunPhase::Shop)
    {
        const FRunEncounterOffer* Selected = View.EncounterProgress.FindSelectedOffer();
        Title->SetText(Selected ? EncounterName(*Selected) : NSLOCTEXT("RunEncounter", "Shop", "상점"));
    }
    if (View.bTargetRun && !bTown
        && (View.Phase == ERunPhase::EncounterChoice || bInShop))
    {
        Title->SetText(FText::Format(FText::FromString(TEXT("{0} · {1}/{2} 완료")), Title->GetText(), FText::AsNumber(View.TargetCompletedSteps), FText::AsNumber(View.GetTargetTotalSteps())));
    }
    Text_DungeonChoiceTitle->SetText(Title->GetText());
}

void URunEncounterWidget::EnsureShopCards(int32 OfferCount)
{
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    while (ShopButtons.Num() < OfferCount)
    {
        UBorder* Card = WidgetTree->ConstructWidget<UBorder>();
        Theme.StyleInset(Card);
        Card->SetPadding(FMargin(12.0f));
        ShopActions->AddChildToVerticalBox(Card)->SetPadding(FMargin(0.0f, 4.0f));
        ShopCards.Add(Card);
        ShopTooltips.Add(CreateWidget<UShopItemTooltipWidget>(GetOwningPlayer()));
        UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
        Card->SetContent(Row);
        USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>();
        IconSize->SetWidthOverride(RunItemPresentation::IconSize);
        IconSize->SetHeightOverride(RunItemPresentation::IconSize);
        UHorizontalBoxSlot* IconSlot = Row->AddChildToHorizontalBox(IconSize);
        IconSlot->SetVerticalAlignment(VAlign_Center);
        IconSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
        UImage* Icon = WidgetTree->ConstructWidget<UImage>();
        IconSize->SetContent(Icon);
        ShopIcons.Add(Icon);
        UVerticalBox* Info = WidgetTree->ConstructWidget<UVerticalBox>();
        UHorizontalBoxSlot* InfoSlot = Row->AddChildToHorizontalBox(Info);
        InfoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        InfoSlot->SetVerticalAlignment(VAlign_Center);
        InfoSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
        UTextBlock* Name = WidgetTree->ConstructWidget<UProjectATextBlock>();
        Name->SetAutoWrapText(true);
        Name->SetWrapTextAt(320.0f);
        Name->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
        Theme.StyleText(Name, true, 17);
        Info->AddChildToVerticalBox(Name);
        ShopNames.Add(Name);
        UTextBlock* Price = WidgetTree->ConstructWidget<UProjectATextBlock>();
        Theme.StyleText(Price, false, 14);
        Price->SetClipping(EWidgetClipping::ClipToBounds);
        Info->AddChildToVerticalBox(Price)->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 0.0f));
        ShopPrices.Add(Price);
        USizeBox* ButtonSize = WidgetTree->ConstructWidget<USizeBox>();
        ButtonSize->SetWidthOverride(124.0f);
        Row->AddChildToHorizontalBox(ButtonSize)->SetVerticalAlignment(VAlign_Center);
        UGameplayActionButton* Button = WidgetTree->ConstructWidget<UGameplayActionButton>();
        Button->OnActionRequested.AddUObject(this, &URunEncounterWidget::HandlePurchase);
        ButtonSize->SetContent(Button);
        ShopButtons.Add(Button);
    }
}

void URunEncounterWidget::RefreshItemCard(int32 Index, int32 OfferIndex, const FGameplayViewState& View, const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer)
{
    UGameplayActionButton* Button = ShopButtons[Index];
    const FRunItemShopOffer& Offer = View.ItemShopState.Offers[OfferIndex];
    const TCHAR* Blocked = nullptr;
    if (Offer.bSold) Blocked = Offer.bPartyOrder ? TEXT("주문 마감") : TEXT("품절");
    else if (View.ItemShopState.SchemaVersion != 1 || !HasShopRevision(View.ItemShopState.Revision)) Blocked = TEXT("이용 불가");
    const FGameplayTag Town = Offer.bPartyOrder ? FGameplayTag() : View.ItemShopState.ActiveTownTag;
    const int32 TownPrice = Offer.bPartyOrder ? RunWeaponOrders::Price : RunTownShops::Price(Offer.Item, Town) - Offer.InnDiscount;
    const FShopAction Action = ResolveShopAction(Controller, Buyer, TownPrice, Blocked, Town, Offer.InnDiscount > 0 && TownPrice == 0);
    Button->Configure(Offer.OfferId, Action.Label);
    ShopNames[Index]->SetText(RunItemPresentation::Name(Offer.Item, View.ItemRarities));
    if (const FRunWeaponRarityRule* Rarity = RunItemPresentation::FindRarity(Offer.Item, View.ItemRarities)) ShopNames[Index]->SetColorAndOpacity(Rarity->Color);
    FText Price = Offer.bPartyOrder ? FText::Format(FText::FromString(TEXT("파티 주문 · {0}G")), FText::AsNumber(TownPrice)) : RunTownShops::DescribePrice(Offer.Item, Town, Buyer);
    if (Offer.InnDiscount > 0) Price = FText::Format(FText::FromString(TEXT("별 할인 · 본인 {0}G")), FText::AsNumber(TownPrice));
    // Keep every price on one line. The card tooltip lists all skills and their effects.
    // 모든 상품의 가격 줄을 한 줄로 맞추고 전체 스킬과 효과는 카드 툴팁에 표시합니다.
    TArray<FText> SkillNames;
    for (const auto& Skill : RunItemPresentation::SkillDetails(Offer.Item)) SkillNames.Add(Skill.Name);
    const FText Skills = FText::Join(FText::FromString(TEXT(" / ")), SkillNames);
    ShopPrices[Index]->SetText(Skills.IsEmpty() ? Price : FText::Format(FText::FromString(TEXT("{0}    {1}")), Price, Skills));
    ShopPrices[Index]->SetAutoWrapText(false);
    ShopPrices[Index]->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    RunItemPresentation::SetItemIcon(ShopIcons[Index], Offer.Item, RunItemPresentation::FindRarity(Offer.Item, View.ItemRarities));
    ShopCards[Index]->SetRenderOpacity(Offer.bSold ? 0.55f : 1.0f);
    const bool bPaysHP = RunTownShops::GetCost(Town, TownPrice).HP > 0;
    const FText Trade = FText::FromString(bPaysHP ? TEXT("가격 {0} · {1}\n체력으로 사면 판매할 수 없고, 다음 전투 시작 전까지 낸 HP만큼 회복 상한이 낮아집니다.") : TEXT("가격 {0} · {1}"));
    ShopTooltips[Index]->ConfigureDetails(Offer.Item, View.ItemRarities, FText::Format(Trade, Price, Action.Label));
    // Let the entire card expose the same details, including disabled purchase buttons.
    // 비활성 구매 버튼을 포함한 카드 전체에서 같은 상세 설명을 표시합니다.
    Button->SetToolTipText(FText::GetEmpty());
    if (ShopCards[Index]->GetToolTip() != ShopTooltips[Index])
    {
        ShopCards[Index]->SetToolTipText(FText::GetEmpty());
        ShopTooltips[Index]->AttachToItem(ShopCards[Index]);
    }
    Button->SetIsEnabled(Action.bEnabled);
}

void URunEncounterWidget::RefreshSkillCard(int32 Index, const FGameplayViewState& View, const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer)
{
    UGameplayActionButton* Button = ShopButtons[Index];
    const FRunSkillShopOffer& Offer = View.SkillShopState.Offers[Index];
    const bool bOwned = Buyer && Buyer->Skills.Contains(Offer.Skill);
    const TCHAR* Blocked = nullptr;
    if (bOwned) Blocked = TEXT("보유 중");
    else if (!IsSkillShopAvailable(View.SkillShopState)) Blocked = TEXT("이용 불가");
    const FShopAction Action = ResolveShopAction(Controller, Buyer, Offer.Price, Blocked);
    Button->Configure(Offer.OfferId, Action.Label);
    const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Offer.Skill.TryLoad());
    // Refresh renamed skill labels without changing the saved shop offer.
    // 저장된 상점 상품을 변경하지 않고 이름이 바뀐 스킬의 표시를 갱신합니다.
    ShopNames[Index]->SetText(Skill ? RunItemPresentation::SkillName(Skill) : Offer.DisplayName);
    ShopPrices[Index]->SetText(FText::Format(NSLOCTEXT("RunSkillShop", "Price", "{0}G"), FText::AsNumber(Offer.Price)));
    ShopIcons[Index]->SetVisibility(Skill && Skill->SkillIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
    if (Skill && Skill->SkillIcon)
    {
        ShopIcons[Index]->SetBrush(FSlateBrush());
        ShopIcons[Index]->SetBrushFromTexture(Skill->SkillIcon);
    }
    ShopCards[Index]->SetRenderOpacity(bOwned ? 0.55f : 1.0f);
    ShopCards[Index]->SetToolTip(nullptr);
    FText Description = Skill ? ProjectALocalization::SkillDescription(FName(*Skill->GetPrimaryAssetId().ToString()), Offer.Description) : Offer.Description;
    if (Skill) Description = FText::Join(FText::AsCultureInvariant(TEXT("\n")), TArray<FText>{Skill->GetTargetCoverageText(), Description});
    ShopCards[Index]->SetToolTipText(Description);
    Button->SetToolTipText(FText::Format(FText::FromString(TEXT("{0}\n{1}")), Action.Label, Description));
    Button->SetIsEnabled(Action.bEnabled);
}

void URunEncounterWidget::RefreshSkillRecovery(const FRunSkillShopState& Shop, const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer, const FRunShopBuyerView* BuyerView)
{
    const TCHAR* Blocked = nullptr;
    if (!IsSkillShopAvailable(Shop)) Blocked = TEXT("이용 불가");
    else if (Buyer && Buyer->CurrentHP <= 0.f) Blocked = TEXT("생존자만");
    else Blocked = FullHealthReason(Buyer, BuyerView);
    const FShopAction Action = ResolveShopAction(Controller, BuyerView ? Buyer : nullptr, Shop.Recovery.Price, Blocked);
    const FText Label = FText::Format(FText::FromString(TEXT("HP 전체 회복 · {0}G · {1}")), FText::AsNumber(Shop.Recovery.Price), Action.Label);
    RecoveryButton->Configure(FRunSkillShopState::GetRecoveryOfferId(), Label);
    RecoveryButton->SetToolTipText(FText::FromString(TEXT("본인 생존 캐릭터의 HP를 즉시 최대치까지 회복합니다. HP가 가득 차 있으면 구매할 수 없습니다.")));
    RecoveryButton->SetIsEnabled(Action.bEnabled);
}

void URunEncounterWidget::RefreshReroll(const FGameplayViewState& View, const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer, bool bItemShop)
{
    const FGameplayTag Town = bItemShop ? View.ItemShopState.ActiveTownTag : FGameplayTag();
    const int32 BasePrice = bItemShop ? View.ItemShopState.RerollPrice : View.SkillShopState.RerollPrice;
    int32 Price = RunTownEffects::RerollPrice(Buyer, BasePrice, bItemShop);
    const auto* Selected = View.EncounterProgress.FindSelectedOffer();
    const bool bAllowed = !bItemShop || !Buyer || !Selected
        || RunTownFair::Shop(*Buyer, Selected->GetResolvedTag(), true, Price);
    const bool bFreeReroll = bItemShop && Price == 0
        && BasePrice > 0;
    const bool bEligible = bItemShop ? View.bCanRerollItemShop : !View.SkillShopState.Offers.IsEmpty() && BasePrice < MAX_int32;
    const bool bAvailable = bAllowed && bEligible && HasShopRevision(ShopRevision);
    const FShopAction Action = ResolveShopAction(Controller, Buyer, Price, bAvailable ? nullptr : TEXT("이용 불가"), Town, bFreeReroll);
    const FName OfferId = bItemShop ? FRunItemShopState::GetRerollOfferId() : FRunSkillShopState::GetRerollOfferId();
    FText Label = bFreeReroll ? FText::FromString(TEXT("리롤 · 무료")) : FText::Format(FText::FromString(TEXT("리롤 · {0}")), RunTownShops::CostText(RunTownShops::GetCost(Town, Price)));
    if (!Action.bEnabled) Label = FText::Format(FText::FromString(TEXT("{0} · {1}")), Label, Action.Label);
    RerollButton->Configure(OfferId, Label);
    if (bFreeReroll && bAvailable) RerollButton->SetToolTipText(FText::FromString(TEXT("약탈 대신 이번 마을에서 장비 상점 리롤 1회가 무료입니다. 사용하면 이 상점의 다음 리롤 비용이 오릅니다.")));
    else RerollButton->SetToolTipText(RerollDescription(bItemShop, bAvailable, RunTownShops::Find(Town).HPPerGold > 0));
    RerollButton->SetIsEnabled(Action.bEnabled);
}

void URunEncounterWidget::RefreshService(const FRunRecoveryState& Rules, const FGameplayTag& Service,
    const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer, const FRunShopBuyerView* BuyerView)
{
    const bool bRevival = Service.MatchesTag(FRunEncounterOffer::GetRevivalTag());
    const TCHAR* Blocked = nullptr;
    if (Rules.SchemaVersion < 1 || !HasShopRevision(Rules.Revision)) Blocked = TEXT("이용 불가");
    else if (Buyer && bRevival
        && Buyer->CurrentHP != 0.f) Blocked = TEXT("사망자만");
    else if (Buyer && !bRevival
        && Buyer->CurrentHP <= 0.f) Blocked = TEXT("생존자만");

    FText Product;
    FText Hint;
    int32 Price = 0;
    if (Service.MatchesTag(FRunEncounterOffer::GetConsumableShopTag()))
    {
        const FRunConsumableStack* Stack = Buyer ? Buyer->Consumables.FindByPredicate([&Rules](const FRunConsumableStack& Candidate)
        {
            return Candidate.ItemTag == Rules.ConsumableTag && Candidate.Skill == Rules.HealingSkill;
        }) : nullptr;
        if (!Blocked && Buyer
            && (!Stack || Stack->Quantity >= RunRecoveryRules::MaximumQuantity)) Blocked = TEXT("보유 한도");
        Price = Rules.ConsumablePrice;
        Product = FText::Format(FText::FromString(TEXT("회복 소모품 1개 · 보유 {0}개")), Stack ? Stack->Quantity : 0);
        Hint = FText::FromString(TEXT("본인 생존 캐릭터가 구매합니다. 전투에서 본인에게 MP 없이 사용하며 실제 회복이 발동한 경우에만 1개를 소모합니다."));
    }
    else if (bRevival)
    {
        Price = Rules.RevivalPrice;
        Product = FText::Format(FText::FromString(TEXT("최대 HP {0}%로 부활")), FMath::RoundToInt(Rules.RevivalFraction * 100.f));
        Hint = FText::FromString(TEXT("본인이 직접 조작하는 사망 캐릭터를 부활시킵니다. AI 동료와 다른 참가자의 캐릭터는 구매할 수 없습니다."));
    }
    else
    {
        if (!Blocked) Blocked = FullHealthReason(Buyer, BuyerView);
        Price = Rules.RecoveryPrice;
        Product = FText::Format(FText::FromString(TEXT("샘물 마시기 · HP {0} 회복")), FMath::RoundToInt(Rules.RecoveryHP));
        Hint = FText::FromString(TEXT("본인 생존 캐릭터가 구매합니다. 이미 최대 HP이면 이용할 수 없습니다."));
    }
    const FShopAction Action = ResolveShopAction(Controller, BuyerView ? Buyer : nullptr, Price, Blocked);
    RecoveryButton->Configure(Service.GetTagName(), FText::Format(FText::FromString(TEXT("{0} · {1}G · {2}")), Product, FText::AsNumber(Price), Action.Label));
    RecoveryButton->SetToolTipText(Hint);
    RecoveryButton->SetIsEnabled(Action.bEnabled);
    ShopHint->SetText(Hint);
}

void URunEncounterWidget::RefreshChoiceButtons(const FGameplayViewState& View, bool bAllowRunCommands, bool bDungeonChoice)
{
    for (int32 Index = 0; Index < ChoiceButtons.Num(); ++Index)
    {
        UGameplayActionButton* Button = ChoiceButtons[Index];
        const bool bVisible = !bDungeonChoice && View.Phase == ERunPhase::EncounterChoice && View.EncounterProgress.Offers.IsValidIndex(Index);
        Button->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        Button->SetIsEnabled(bVisible && bAllowRunCommands);
        if (bVisible)
        {
            const FRunEncounterOffer& Offer = View.EncounterProgress.Offers[Index];
            Button->Configure(Offer.EncounterId, EncounterName(Offer));
            Button->SetToolTipText(EncounterShopDescription(Offer));
        }
    }
}

void URunEncounterWidget::RefreshTownHeading(const FGameplayViewState& View, bool bVisible)
{
    TownHeading->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (!bVisible) return;
    TownName->SetText(View.EncounterProgress.TownName);
    const FGameplayTag Tag = View.EncounterProgress.TownTag;
    const FBox2D* Region = TownEmblemRegions.Find(Tag);
    if (!TownEmblemAtlas || !Region
        || !Region->bIsValid)
    {
        UE_LOG(LogTemp, Warning, TEXT("마을 문장을 찾지 못했습니다. %s"), *Tag.ToString());
        TownEmblemSize->SetVisibility(ESlateVisibility::Collapsed);
        return;
    }
    SetEmblem(TownEmblem, *Region);
    TownEmblemSize->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void URunEncounterWidget::SetEmblem(UImage* Image, const FBox2D& Region) const
{
    FSlateBrush Brush = Image->GetBrush();
    Brush.SetResourceObject(TownEmblemAtlas);
    Brush.SetUVRegion(Region);
    Image->SetBrush(Brush);
}

void URunEncounterWidget::RefreshTownLabels(const FGameplayViewState& View, bool bVisible)
{
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const bool bMenu = bVisible && Controller
        && !View.TownEncounters.IsEmpty() && Controller->UsesTownEventMenu(View.EncounterProgress.TownTag);
    if (TownEventsSize && Button_TownEvents)
    {
        TownEventsSize->SetVisibility(bMenu && !View.bTownPaused ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
        if (bMenu)
        {
            const auto* Event = View.TownEncounters.Num() == 1 ? RunTownEncounters::Find(View.TownEncounters[0]) : nullptr;
            const FText Label = Event ? FText::Format(FText::FromString(TEXT("마을 사건 · {0}")), Event->Name) : FText::Format(FText::FromString(TEXT("마을 사건 · {0}건")), View.TownEncounters.Num());
            Button_TownEvents->Configure(TEXT("TownEvents"), Label);
            Button_TownEvents->SetIsEnabled(!View.bTownPaused && Controller->CanChangeEquipment(View, Controller->GetInventoryCharacterId(View)));
        }
    }
    for (int32 Index = 0; Index < TownLabels.Num(); ++Index)
    {
        ATownBuilding* Building = nullptr;
        if (bVisible && Controller)
        {
            const FGameplayTag Tag = View.EncounterProgress.TownTag;
            if (Index == DepartureIndex) Building = Controller->FindTownDeparture(Tag);
            else if (Index == QuestIndex) Building = View.bPveQuestAvailable ? Controller->FindTownQuestGiver(Tag) : nullptr;
            else if (Index == InnIndex || Index == ChiefIndex) Building = Controller->FindTownService(Tag, Index == InnIndex);
            else if (Index == SiteIndex)
            {
                // A place without an open encounter shows no nameplate.
                // 열린 인카운터가 없는 장소는 이름표를 표시하지 않습니다.
                if (!View.TownEncounters.IsEmpty()) Building = Controller->FindTownEncounterSite(Tag);
                if (!View.TownEncounters.IsEmpty() && !Building
                    && !bMenu) UE_LOG(LogProjectA, Warning, TEXT("마을 레벨에 인카운터 장소가 없습니다. %s"), *Tag.ToString());
            }
            else if (View.EncounterProgress.Offers.IsValidIndex(Index) && !RunTownEncounters::IsClosedSlot(View.EncounterProgress.Offers[Index])) Building = Controller->FindTownBuilding(Tag, Index);
        }
        TownLabelBuildings[Index] = Building;
        if (UImage* Emblem = TownLabels[Index]->NameplateEmblem)
        {
            const bool bShop = View.EncounterProgress.Offers.IsValidIndex(Index) && View.EncounterProgress.Offers[Index].IsItemShop();
            const FBox2D* Region = Building && bShop && RunTownShops::Find(View.EncounterProgress.TownTag).bNameplateEmblem ? TownEmblemRegions.Find(View.EncounterProgress.TownTag) : nullptr;
            if (Region) SetEmblem(Emblem, *Region);
            Emblem->SetVisibility(Region ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        }
        UTextBlock* Name = TownLabels[Index]->NameplateText;
        if (!Building) TownLabels[Index]->SetVisibility(ESlateVisibility::Collapsed);
        else if (Index == DepartureIndex)
        {
            const bool bReady = View.TownReadyCharacters.Contains(Controller->GetInventoryCharacterId(View));
            const TCHAR* ReturnText = bReady ? TEXT("PvP 준비 완료") : View.bPersonalTown ? TEXT("PvP 출발 준비") : TEXT("출발 · 다음 전투");
            Name->SetText(FText::FromString(View.bPveQuestAvailable ? TEXT("출발 · 퀘스트 없이 PvP") : ReturnText));
        }
        else if (Index == QuestIndex) Name->SetText(FText::FromString(TEXT("용병 길드 · 퀘스트")));
        else if (Index == InnIndex)
        {
            const bool bBath = RunTownServices::IsHotSpring(View.EncounterProgress.TownTag);
            const FGuid OwnerId = Controller->GetInventoryCharacterId(View);
            const FRunShopBuyerView* Owner = View.ResourceViews.FindByPredicate([OwnerId](const FRunShopBuyerView& Entry) { return Entry.CharacterId == OwnerId; });
            FString Caption = bBath ? TEXT("온천") : TEXT("여관");
            if (!bBath && Owner
                && Owner->Inn.Meal.IsValid())
            {
                Caption += TEXT(" · ") + RunInnTable::Summary(Owner->Inn);
            }
            Name->SetText(FText::FromString(Caption));
            Name->SetToolTipText(Name->GetText());
        }
        else if (Index == ChiefIndex) Name->SetText(FText::FromString(TEXT("촌장")));
        else if (Index == SiteIndex)
        {
            TArray<FText> Names;
            for (const FName Id : View.TownEncounters) if (const RunTownEncounters::FEncounter* Encounter = RunTownEncounters::Find(Id)) Names.Add(Encounter->Name);
            Name->SetText(FText::Join(FText::FromString(TEXT(" · ")), Names));
        }
        else Name->SetText(EncounterName(View.EncounterProgress.Offers[Index]));
    }
    // Keep the fallback buttons only when the corresponding world actors are missing.
    // 마을에 해당 액터가 없을 때만 대체 버튼을 표시합니다.
    const bool bShowQuest = bVisible && View.bPveQuestAvailable
        && !TownLabelBuildings[QuestIndex].IsValid();
    TownDepartSize->SetVisibility(bVisible && !TownLabelBuildings[DepartureIndex].IsValid() ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    TownQuestSize->SetVisibility(bShowQuest ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    TownLabelCanvas->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    UpdateTownLabelPositions();
}

void URunEncounterWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (TownLabelCanvas && TownLabelCanvas->IsVisible()) UpdateTownLabelPositions();
}

void URunEncounterWidget::StyleTownLabel(int32 Index, bool bFocused)
{
    // Lift the focused nameplate above its neighbours.
    // 포커스가 있는 이름표를 이웃 이름표 위로 올립니다.
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    UTownNameplate* Label = TownLabels[Index];
    Theme.StyleNameplate(Label->NameplateBorder, Label->NameplateText, bFocused);
    Label->NameplateBorder->SetPadding(bFocused ? FMargin(22.0f, 9.0f) : FMargin(14.0f, 6.0f));
    Label->SetRenderTranslation(FVector2D(0.0f, bFocused ? -10.0f : 0.0f));
    if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Label->Slot)) CanvasSlot->SetZOrder(bFocused ? 1 : 0);
}

void URunEncounterWidget::UpdateTownHover(const FVector2D& ScreenSpacePosition)
{
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller) return;
    if (TownClickCatcher->GetVisibility() == ESlateVisibility::Visible && TownClickCatcher->IsHovered())
    {
        FVector2D PixelPosition;
        FVector2D ViewportPosition;
        USlateBlueprintLibrary::AbsoluteToViewport(this, ScreenSpacePosition, PixelPosition, ViewportPosition);
        Controller->FocusTownBuildingAtScreen(PixelPosition);
        return;
    }
    Controller->SetFocusedTownBuilding(nullptr);
}

FReply URunEncounterWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    // Only real cursor movement changes focus, so a later pad or keyboard focus is kept while the mouse rests.
    // 실제 커서 이동만 포커스를 바꿔 이후 패드·키보드 포커스가 마우스가 멈춘 동안 유지됩니다.
    if (!InMouseEvent.GetCursorDelta().IsNearlyZero()) UpdateTownHover(InMouseEvent.GetScreenSpacePosition());
    return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

void URunEncounterWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
    Super::NativeOnMouseLeave(InMouseEvent);
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->SetFocusedTownBuilding(nullptr);
}

void URunEncounterWidget::UpdateTownLabelPositions()
{
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const ATownBuilding* Focused = Controller ? Controller->GetFocusedTownBuilding() : nullptr;
    const int32 NewFocusedIndex = Focused ? TownLabelBuildings.IndexOfByPredicate([Focused](const TWeakObjectPtr<ATownBuilding>& Building) { return Building.Get() == Focused; }) : INDEX_NONE;
    if (NewFocusedIndex != FocusedLabelIndex)
    {
        if (TownLabels.IsValidIndex(FocusedLabelIndex)) StyleTownLabel(FocusedLabelIndex, false);
        if (TownLabels.IsValidIndex(NewFocusedIndex)) StyleTownLabel(NewFocusedIndex, true);
        FocusedLabelIndex = NewFocusedIndex;
    }
    for (int32 Index = 0; Index < TownLabels.Num(); ++Index)
    {
        const ATownBuilding* Building = TownLabelBuildings[Index].Get();
        FVector2D Position = FVector2D::ZeroVector;
        // Hide a label whose building is behind the camera instead of mirroring it onto the screen.
        // 카메라 뒤에 있는 건물의 이름표는 화면에 뒤집어 그리지 않고 숨깁니다.
        const bool bOnScreen = Controller && Building && UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Controller, Building->GetLabelLocation(), Position, false);
        TownLabels[Index]->SetVisibility(bOnScreen ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (!bOnScreen) continue;
        // Labels hang from their bottom center, so one behind the town name and clock drops just below them.
        // 이름표는 아래 가운데가 기준이며 마을 이름과 시계에 가려지면 바로 아래로 내립니다.
        const FVector2D LabelSize = TownLabels[Index]->GetDesiredSize();
        const double CenterDistance = FMath::Abs(Position.X - TownLabelCanvas->GetCachedGeometry().GetLocalSize().X * 0.5);
        if (CenterDistance < TownClockArea.X + LabelSize.X * 0.5) Position.Y = FMath::Max(Position.Y, TownClockArea.Y + LabelSize.Y);
        if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(TownLabels[Index]->Slot)) CanvasSlot->SetPosition(Position);
    }
}

void URunEncounterWidget::FocusInventory()
{
    // Focus the visible bag without opening an overlay or issuing a gameplay request.
    // 오버레이를 열거나 게임 요청을 보내지 않고 표시 중인 가방으로 포커스만 옮깁니다.
    if (!IsActivated() || !GetIsEnabled() || !InventoryPanel || !InventorySize || !InventorySize->IsVisible()) return;
    InventoryPanel->FocusInventory();
}

void URunEncounterWidget::HandleSelection(FName EncounterId)
{
    if (!bRunCommandsAllowed) return;
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestSelectRunEncounter(EncounterId);
}

void URunEncounterWidget::NativeOnDeactivated()
{
    if (GearComparison) GearComparison->Close();
    Super::NativeOnDeactivated();
}

bool URunEncounterWidget::OpenGearComparison(int32 Row, FVector2D Position)
{
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || !ItemOfferIndices.IsValidIndex(Row)
        || !BuyerCharacterId.IsValid() || Controller->IsShopPurchasePending()) return false;
    const FGameplayViewState View = Controller->GetCurrentViewState();
    const int32 Index = ItemOfferIndices[Row];
    if (!View.ItemShopState.Offers.IsValidIndex(Index)
        || View.ItemShopState.Revision != ShopRevision
        || View.ItemShopState.Offers[Index].bSold
        || Controller->GetShopBuyerCharacterId(View) != BuyerCharacterId) return false;
    if (!GearComparison)
    {
        UClass* Class = LoadClass<UPartyGearMenu>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_PartyGearMenu.WBP_PartyGearMenu_C"));
        if (Class) GearComparison = CreateWidget<UPartyGearMenu>(Controller, Class);
        if (!GearComparison)
        {
            UE_LOG(LogProjectA, Warning, TEXT("WBP_PartyGearMenu 장비 비교 창을 불러올 수 없습니다."));
            return false;
        }
    }
    GearComparison->Open(*this, Position, View, BuyerCharacterId, Index, ShopButtons[Row]->GetIsEnabled());
    return true;
}

FReply URunEncounterWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
    {
        for (int32 Index = 0; Index < ItemOfferIndices.Num(); ++Index)
        {
            if (ShopCards[Index]->IsHovered() && OpenGearComparison(Index, InMouseEvent.GetScreenSpacePosition())) return FReply::Handled();
        }
    }
    // Only the transparent town layer lets clicks bubble here; buttons consume their own clicks first.
    // 투명한 마을 레이어의 클릭만 이곳까지 전달되며 버튼은 자기 클릭을 먼저 처리합니다.
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton
        && Controller && TownClickCatcher->GetVisibility() == ESlateVisibility::Visible)
    {
        FVector2D PixelPosition;
        FVector2D ViewportPosition;
        USlateBlueprintLibrary::AbsoluteToViewport(this, InMouseEvent.GetScreenSpacePosition(), PixelPosition, ViewportPosition);
        if (Controller->SelectTownBuildingAtScreen(PixelPosition)) return FReply::Handled();
    }
    return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void URunEncounterWidget::HandleLeave(FName)
{
    if (!bRunCommandsAllowed) return;
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestLeaveRunEncounter();
}

void URunEncounterWidget::RefreshTownInterruption(const FGameplayViewState& View, FText& MessageText)
{
    // Reuse the two authored town buttons. Selecting a seat never commits its irreversible change.
    // 기존 마을 버튼 두 개를 사용합니다. 참가자 선택만으로 되돌릴 수 없는 전환을 확정하지 않습니다.
    const int32 Index = View.MissingTownOrdinals.IndexOfByKey(PendingAIOrdinal);
    if (Index == INDEX_NONE) PendingAIOrdinal = INDEX_NONE;
    if (View.bTownPaused || Index != INDEX_NONE)
    {
        TownDepartSize->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        Button_TownDepart->SetIsEnabled(true);
        const TCHAR* Label = Index == INDEX_NONE ? TEXT("마을 재개") : Index + 1 < View.MissingTownOrdinals.Num() ? TEXT("다음 참가자") : TEXT("취소");
        Button_TownDepart->Configure(Index == INDEX_NONE ? TEXT("ResumeTown") : TEXT("NextSeat"), FText::FromString(Label));
    }
    if (View.MissingTownOrdinals.IsEmpty()) return;
    TownQuestSize->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Button_TownQuest->SetIsEnabled(true);
    if (Index == INDEX_NONE)
    {
        Button_TownQuest->Configure(TEXT("SelectSeat"), FText::FromString(TEXT("AI 전환 대상 선택")));
        return;
    }
    MessageText = FText::FromString(FString::Printf(TEXT("%d번을 AI로 전환하면 이번 런이 끝날 때까지 직접 조작할 수 없습니다."), PendingAIOrdinal));
    Button_TownQuest->Configure(TEXT("ConfirmAI"), FText::FromString(FString::Printf(TEXT("%d번 AI 전환 확정"), PendingAIOrdinal)));
}

void URunEncounterWidget::HandleTownDepart(FName Action)
{
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller) return;
    if (Action == TEXT("ResumeTown")) Controller->ManageTownConnection(0);
    else if (Action == TEXT("NextSeat"))
    {
        const FGameplayViewState View = Controller->GetCurrentViewState();
        const int32 Index = View.MissingTownOrdinals.IndexOfByKey(PendingAIOrdinal);
        PendingAIOrdinal = View.MissingTownOrdinals.IsValidIndex(Index + 1) ? View.MissingTownOrdinals[Index + 1] : INDEX_NONE;
        RefreshEncounter(View, bRunCommandsAllowed, true);
    }
    else if (bRunCommandsAllowed) Controller->RequestTownDeparture();
}

void URunEncounterWidget::HandleTownEvents(FName ActionId)
{
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->OpenTownEvents();
}

void URunEncounterWidget::HandleQuest(FName Action)
{
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller) return;
    if (Action == TEXT("SelectSeat"))
    {
        const FGameplayViewState View = Controller->GetCurrentViewState();
        if (!View.MissingTownOrdinals.IsEmpty()) PendingAIOrdinal = View.MissingTownOrdinals[0];
        RefreshEncounter(View, bRunCommandsAllowed, true);
    }
    else if (Action == TEXT("ConfirmAI") && PendingAIOrdinal > 0)
    {
        const int32 Ordinal = PendingAIOrdinal;
        PendingAIOrdinal = INDEX_NONE;
        Controller->ManageTownConnection(Ordinal);
    }
    else if (bRunCommandsAllowed) Controller->RequestLeaveRunEncounter();
}

void URunEncounterWidget::HandlePurchase(FName OfferId)
{
    if (!BuyerCharacterId.IsValid()) return;
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestPurchaseShopOffer(BuyerCharacterId, OfferId, ShopRevision);
}
