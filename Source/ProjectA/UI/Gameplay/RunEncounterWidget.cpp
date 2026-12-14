#include "UI/Gameplay/RunEncounterWidget.h"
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
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Controller/GameplayPlayerController.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/EngineBaseTypes.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Town/TownBuilding.h"
#include "UI/Gameplay/GameplayActionButton.h"
#include "UI/Gameplay/CharacterEquipmentPanel.h"
#include "UI/Gameplay/CharacterInventoryPanel.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Gameplay/ShopItemTooltipWidget.h"
#include "UI/Theme/DemonicUITheme.h"

namespace
{
    FText ShopActionStatus(bool bAvailable, bool bHasBuyer, bool bAffordable, bool bPending, const FText& Unavailable)
    {
        if (!bAvailable) return Unavailable;
        if (!bHasBuyer) return NSLOCTEXT("RunShop", "NoEligibleBuyer", "대상 없음");
        if (bPending) return NSLOCTEXT("RunShop", "ActionPending", "처리 중");
        if (!bAffordable) return NSLOCTEXT("RunShop", "InsufficientGold", "골드 부족");
        return NSLOCTEXT("RunShop", "Buy", "구매");
    }

    FText EncounterShopDescription(const FRunEncounterOffer& Offer)
    {
        const FGameplayTag Tag = Offer.GetResolvedTag();
        if (Tag.MatchesTag(FRunEncounterOffer::GetRarityItemShopTag())) return NSLOCTEXT("RunShop", "RarityStock", "선택한 등급의 상품을 최대 5개 진열합니다. 해당 등급의 가용 상품이 적으면 진열 수도 줄어듭니다.");
        if (Tag.MatchesTag(FRunEncounterOffer::GetTagItemShopTag())) return NSLOCTEXT("RunShop", "TagStock", "선택한 종류의 상품을 최대 5개 진열합니다. 해당 종류의 가용 상품이 적으면 진열 수도 줄어듭니다.");
        if (Tag.MatchesTag(FRunEncounterOffer::GetItemShopTag())) return NSLOCTEXT("RunShop", "BasicStock", "이 Run의 아이템 후보에서 서로 다른 상품 5개를 진열합니다.");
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
    UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
    Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    WidgetTree->RootWidget = Root;
    Backdrop = WidgetTree->ConstructWidget<UBorder>();
    Theme.StyleBackdrop(Backdrop);
    UOverlaySlot* BackgroundSlot = Root->AddChildToOverlay(Backdrop);
    BackgroundSlot->SetHorizontalAlignment(HAlign_Fill);
    BackgroundSlot->SetVerticalAlignment(VAlign_Fill);
    // A transparent layer behind the cards receives viewport clicks so buildings can be picked in the town overview.
    // 카드 뒤의 투명 레이어가 화면 클릭을 받아 마을 전경에서 건물을 고를 수 있게 합니다.
    TownClickCatcher = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TownClickCatcher"));
    TownClickCatcher->SetBrushColor(FLinearColor::Transparent);
    TownClickCatcher->SetVisibility(ESlateVisibility::Collapsed);
    UOverlaySlot* CatcherSlot = Root->AddChildToOverlay(TownClickCatcher);
    CatcherSlot->SetHorizontalAlignment(HAlign_Fill);
    CatcherSlot->SetVerticalAlignment(VAlign_Fill);
    // Shop names float above their buildings in the town overview and never block a building click.
    // 마을 전경에서 상점 이름이 건물 위에 떠 있으며 건물 클릭을 막지 않습니다.
    TownLabelCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("TownLabelCanvas"));
    TownLabelCanvas->SetVisibility(ESlateVisibility::Collapsed);
    UOverlaySlot* LabelSlot = Root->AddChildToOverlay(TownLabelCanvas);
    LabelSlot->SetHorizontalAlignment(HAlign_Fill);
    LabelSlot->SetVerticalAlignment(VAlign_Fill);
    // One label per shop slot, then the town exit and the quest NPC.
    // 상점 슬롯마다 이름표 하나를 두고 마을 출구와 퀘스트 NPC용 이름표를 뒤에 둡니다.
    for (int32 Index = 0; Index <= RunTownLayout::SlotCount + 1; ++Index)
    {
        UBorder* Label = WidgetTree->ConstructWidget<UBorder>();
        UTextBlock* LabelText = WidgetTree->ConstructWidget<UProjectATextBlock>();
        LabelText->SetJustification(ETextJustify::Center);
        Label->SetContent(LabelText);
        UCanvasPanelSlot* CanvasSlot = TownLabelCanvas->AddChildToCanvas(Label);
        CanvasSlot->SetAutoSize(true);
        CanvasSlot->SetAlignment(FVector2D(0.5f, 1.0f));
        Label->SetVisibility(ESlateVisibility::Collapsed);
        TownLabels.Add(Label);
        TownLabelTexts.Add(LabelText);
        StyleTownLabel(Index, false);
    }
    TownLabelBuildings.SetNum(RunTownLayout::SlotCount + 2);
    ContentFit =WidgetTree->ConstructWidget<UScaleBox>();
    ContentFit->SetStretch(EStretch::ScaleToFit);
    ContentFit->SetStretchDirection(EStretchDirection::DownOnly);
    UOverlaySlot* ContentSlot = Root->AddChildToOverlay(ContentFit);
    ContentSlot->SetHorizontalAlignment(HAlign_Fill);
    ContentSlot->SetVerticalAlignment(VAlign_Fill);
    ContentSlot->SetPadding(FMargin(32.0f, 64.0f, 32.0f, 32.0f));
    UHorizontalBox* Columns = WidgetTree->ConstructWidget<UHorizontalBox>();
    Columns->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    ContentFit->SetContent(Columns);
    if (UScaleBoxSlot* FitSlot = Cast<UScaleBoxSlot>(Columns->Slot))
    {
        FitSlot->SetHorizontalAlignment(HAlign_Center);
        FitSlot->SetVerticalAlignment(VAlign_Center);
    }
    EquipmentSize = WidgetTree->ConstructWidget<USizeBox>();
    EquipmentSize->SetWidthOverride(300.0f);
    EquipmentSize->SetHeightOverride(840.0f);
    EquipmentSize->SetClipping(EWidgetClipping::ClipToBounds);
    EquipmentPanel = CreateWidget<UCharacterEquipmentPanel>(GetOwningPlayer());
    EquipmentSize->SetContent(EquipmentPanel);
    Columns->AddChildToHorizontalBox(EquipmentSize)->SetPadding(FMargin(0.0f, 0.0f, 16.0f, 0.0f));
    InventorySize = WidgetTree->ConstructWidget<USizeBox>();
    InventorySize->SetWidthOverride(430.0f);
    InventorySize->SetHeightOverride(840.0f);
    InventorySize->SetClipping(EWidgetClipping::ClipToBounds);
    InventoryPanel = CreateWidget<UCharacterInventoryPanel>(GetOwningPlayer());
    InventorySize->SetContent(InventoryPanel);
    Columns->AddChildToHorizontalBox(InventorySize);
    // Reserve actual layout space for the NPC instead of overlaying either inventory or merchandise on the face.
    // 가방이나 상품이 얼굴 위에 겹치지 않도록 NPC를 위한 실제 배치 공간을 확보합니다.
    NpcFocusGap = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ShopNpcFocusGap"));
    NpcFocusGap->SetWidthOverride(480.0f);
    NpcFocusGap->SetHeightOverride(840.0f);
    NpcFocusGap->SetVisibility(ESlateVisibility::HitTestInvisible);
    NpcFocusGap->SetContent(WidgetTree->ConstructWidget<USpacer>());
    Columns->AddChildToHorizontalBox(NpcFocusGap);
    MerchantSize = WidgetTree->ConstructWidget<USizeBox>();
    MerchantSize->SetWidthOverride(620.0f);
    MerchantSize->SetHeightOverride(840.0f);
    MerchantSize->SetClipping(EWidgetClipping::ClipToBounds);
    Columns->AddChildToHorizontalBox(MerchantSize);
    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("EncounterPanel"));
    Theme.StylePanel(Panel);
    Panel->SetPadding(FMargin(24.0f, 40.0f, 24.0f, 24.0f));
    MerchantSize->SetContent(Panel);
    UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
    Panel->SetContent(Content);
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
    DungeonChoiceFit = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("DungeonChoiceBar"));
    // The bottom-aligned bar takes its height from its own desired size, so fitting height would feed a zero first layout back as a zero text scale.
    // 아래 정렬 막대는 높이를 자기 원하는 크기로 받으므로 높이까지 맞추면 첫 배치의 0이 텍스트 배율 0으로 되먹임됩니다.
    DungeonChoiceFit->SetStretch(EStretch::ScaleToFitX);
    DungeonChoiceFit->SetStretchDirection(EStretchDirection::DownOnly);
    DungeonChoiceFit->SetVisibility(ESlateVisibility::Collapsed);
    UOverlaySlot* DungeonSlot = Root->AddChildToOverlay(DungeonChoiceFit);
    DungeonSlot->SetHorizontalAlignment(HAlign_Fill);
    DungeonSlot->SetVerticalAlignment(VAlign_Bottom);
    DungeonSlot->SetPadding(FMargin(32.0f, 0.0f, 32.0f, 24.0f));
    USizeBox* DungeonSize = WidgetTree->ConstructWidget<USizeBox>();
    DungeonSize->SetWidthOverride(560.0f);
    DungeonChoiceFit->SetContent(DungeonSize);
    UBorder* DungeonPanel = WidgetTree->ConstructWidget<UBorder>();
    Theme.StyleInset(DungeonPanel);
    DungeonPanel->SetPadding(FMargin(16.0f, 12.0f));
    DungeonSize->SetContent(DungeonPanel);
    UVerticalBox* DungeonContent = WidgetTree->ConstructWidget<UVerticalBox>();
    DungeonPanel->SetContent(DungeonContent);
    DungeonChoiceTitle = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_DungeonChoiceTitle"));
    DungeonChoiceTitle->SetJustification(ETextJustify::Center);
    DungeonContent->AddChildToVerticalBox(DungeonChoiceTitle)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
    // Buildings are entered by clicking them in the town; the bar only offers departure.
    // 건물은 마을에서 직접 클릭해 들어가며 하단 막대는 출발만 제공합니다.
    USizeBox* DepartSize = WidgetTree->ConstructWidget<USizeBox>();
    DepartSize->SetMinDesiredHeight(80.0f);
    DepartSize->SetWidthOverride(240.0f);
    DungeonContent->AddChildToVerticalBox(DepartSize)->SetHorizontalAlignment(HAlign_Center);
    TownDepartButton = WidgetTree->ConstructWidget<UGameplayActionButton>(UGameplayActionButton::StaticClass(), TEXT("Button_TownDepart"));
    TownDepartButton->Configure(TEXT("Depart"), NSLOCTEXT("RunEncounter", "TownDepart", "출발\n다음 전투로"));
    TownDepartButton->OnActionRequested.AddUObject(this, &URunEncounterWidget::HandleTownDepart);
    TownDepartButton->SetVisibility(ESlateVisibility::Collapsed);
    DepartSize->SetContent(TownDepartButton);
    USizeBox* QuestSize = WidgetTree->ConstructWidget<USizeBox>();
    QuestSize->SetMinDesiredHeight(80.0f);
    QuestSize->SetWidthOverride(240.0f);
    DungeonContent->AddChildToVerticalBox(QuestSize)->SetHorizontalAlignment(HAlign_Center);
    TownQuestButton = WidgetTree->ConstructWidget<UGameplayActionButton>(UGameplayActionButton::StaticClass(), TEXT("Button_TownQuest"));
    TownQuestButton->Configure(TEXT("Quest"), NSLOCTEXT("RunEncounter", "TownQuest", "퀘스트 NPC\n몬스터 토벌"));
    TownQuestButton->OnActionRequested.AddUObject(this, &URunEncounterWidget::HandleQuest);
    TownQuestButton->SetVisibility(ESlateVisibility::Collapsed);
    QuestSize->SetContent(TownQuestButton);
    DungeonChoiceMessage = WidgetTree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), TEXT("Text_DungeonChoiceMessage"));
    DungeonChoiceMessage->SetJustification(ETextJustify::Center);
    DungeonChoiceMessage->SetAutoWrapText(true);
    DungeonChoiceMessage->SetWrapTextAt(520.0f);
    DungeonContent->AddChildToVerticalBox(DungeonChoiceMessage)->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 0.0f));
    Theme.ApplyControls(WidgetTree);
    Theme.StyleText(Title, true, 28);
    Theme.StyleText(ShopBalance, true, 18);
    Theme.StyleText(ShopHint, false, 14);
    Theme.StyleText(Message, false, 14);
    Theme.StyleText(DungeonChoiceTitle, true, 20);
    Theme.StyleText(DungeonChoiceMessage, false, 16);
}

void URunEncounterWidget::RefreshEncounter(const FGameplayViewState& View, bool bAllowRunCommands, bool bWorldPresentation)
{
    if (!Actions) return;
    bRunCommandsAllowed = bAllowRunCommands;
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    BuyerCharacterId = Controller ? Controller->GetShopBuyerCharacterId(View) : FGuid();
    const FRunPartyMember* Buyer = BuyerCharacterId.IsValid() ? View.PartyMembers.FindByPredicate([this](const FRunPartyMember& Member) { return Member.CharacterId == BuyerCharacterId; }) : nullptr;
    const FRunShopBuyerView* BuyerView = Buyer ? View.ShopBuyerViews.FindByPredicate([this](const FRunShopBuyerView& Entry) { return Entry.CharacterId == BuyerCharacterId; }) : nullptr;
    const bool bInShop = View.Phase == ERunPhase::Shop;
    const bool bDungeonChoice = bWorldPresentation && View.Phase == ERunPhase::EncounterChoice;
    const bool bTown = View.EncounterProgress.IsTownVisit();
    const bool bItemShop = bInShop && View.EncounterProgress.IsItemShop();
    TArray<int32> VisibleItemOfferIndices;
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
    // Potion Runs list each frozen potion as a product card instead of one service button.
    // 물약 Run은 서비스 버튼 하나 대신 고정된 물약마다 상품 카드를 표시합니다.
    const bool bPotionShop = bService && SelectedOffer->GetResolvedTag().MatchesTag(FRunEncounterOffer::GetConsumableShopTag()) && View.RecoveryState.SchemaVersion == RunRecoveryRules::PotionSchemaVersion;
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Backdrop->SetVisibility(bWorldPresentation ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    ContentFit->SetVisibility(bDungeonChoice ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
    DungeonChoiceFit->SetVisibility(bDungeonChoice ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    if (UOverlaySlot* ContentSlot = Cast<UOverlaySlot>(ContentFit->Slot)) ContentSlot->SetHorizontalAlignment(HAlign_Fill);
    MerchantSize->SetWidthOverride(620.0f);
    EquipmentSize->SetVisibility(bInShop ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    InventorySize->SetVisibility(bInShop ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    NpcFocusGap->SetWidthOverride(bWorldPresentation ? 480.0f : 16.0f);
    NpcFocusGap->SetVisibility(bInShop ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    MerchantSize->SetHeightOverride(bInShop ? 840.0f : 440.0f);
    if (bInShop)
    {
        // Reading owned inventory remains available when the character cannot buy, including after death.
        // 사망 등으로 구매할 수 없어도 본인 캐릭터의 보유 현황은 계속 열람합니다.
        const FGuid InventoryCharacterId = Controller ? Controller->GetInventoryCharacterId(View) : FGuid();
        EquipmentPanel->RefreshEquipment(View, InventoryCharacterId);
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
    RecoveryButton->SetVisibility((bService && !bPotionShop) || (bInShop && !bItemShop && View.SkillShopState.SchemaVersion == 1) ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    RerollButton->SetVisibility(bInShop && !bService && (bItemShop ? View.ItemShopState.SchemaVersion == 1 : View.SkillShopState.SchemaVersion == 1) ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (bInShop)
    {
        ShopBalance->SetText(Buyer ? FText::Format(NSLOCTEXT("RunSkillShop", "Balance", "{0} · 보유 골드 {1}G"), Buyer->CharacterName, FText::AsNumber(Buyer->Gold)) : NSLOCTEXT("RunSkillShop", "NoBuyer", "구매 가능한 직접 조작 캐릭터가 없습니다."));
        if (Buyer && BuyerView) ShopBalance->SetText(FText::Format(NSLOCTEXT("RunSkillShop", "BalanceAndHP", "{0} · 보유 골드 {1}G · HP {2}/{3}"), Buyer->CharacterName, FText::AsNumber(Buyer->Gold), FText::AsNumber(Buyer->CurrentHP), FText::AsNumber(BuyerView->MaxHP)));
        if (Buyer && BuyerView && Buyer->CurrentMP >= 0.f) ShopBalance->SetText(FText::Format(NSLOCTEXT("RunSkillShop", "BalanceHPAndMP", "{0} · MP {1}/{2}"), ShopBalance->GetText(), FText::AsNumber(Buyer->CurrentMP), FText::AsNumber(BuyerView->MaxMP)));
        if (bItemShop)
        {
            FText Hint = SelectedOffer ? EncounterShopDescription(*SelectedOffer) : FText::GetEmpty();
            int32 Remaining = 0;
            for (const int32 Index : VisibleItemOfferIndices) if (!View.ItemShopState.Offers[Index].bSold) ++Remaining;
            Hint = FText::Format(NSLOCTEXT("RunItemShop", "StockSummaryWithDetails", "{0}\n진열 {1}개 · 미판매 {2}개 · 상품 위에 마우스를 올려 상세 확인\n구매한 아이템은 인벤토리에 보관되며 자동 장착되지 않습니다."), Hint, FText::AsNumber(VisibleItemOfferIndices.Num()), FText::AsNumber(Remaining));
            if (VisibleItemOfferIndices.IsEmpty()) Hint = FText::Format(NSLOCTEXT("RunItemShop", "EmptyStockHint", "{0}\n{1}"), Hint, View.bCanRerollItemShop ? NSLOCTEXT("RunItemShop", "EmptyStockReroll", "현재 진열에 장착 가능한 상품이 없습니다. 리롤하여 새 상품을 확인하거나 나갈 수 있습니다.") : NSLOCTEXT("RunItemShop", "EmptyStockLeave", "이 상점 조건에 맞는 장착 가능 상품이 부족하여 리롤할 수 없습니다. 나가기를 선택해 진행할 수 있습니다."));
            else if (Remaining == 0) Hint = FText::Format(NSLOCTEXT("RunItemShop", "SoldStockHint", "{0}\n{1}"), Hint, View.bCanRerollItemShop ? NSLOCTEXT("RunItemShop", "SoldStockReroll", "현재 상품은 모두 판매되었습니다. 리롤하여 새 상품을 확인하거나 나갈 수 있습니다.") : NSLOCTEXT("RunItemShop", "SoldStockLeave", "현재 상품은 모두 판매되었으며 리롤할 수 없습니다. 나가기를 선택해 진행할 수 있습니다."));
            ShopHint->SetText(View.ItemShopState.SchemaVersion == 0 ? NSLOCTEXT("RunItemShop", "LegacyRun", "이전 저장에는 아이템 상점이 적용되지 않습니다. 새 Run에서 이용할 수 있습니다.") : Hint);
        }
        else if (bService) ShopHint->SetText(FText::GetEmpty());
        else if (View.SkillShopState.SchemaVersion == 0) ShopHint->SetText(NSLOCTEXT("RunSkillShop", "ShopUnavailable", "이 저장에서는 스킬 상점을 이용할 수 없습니다."));
        else if (View.SkillShopState.Revision == 0) ShopHint->SetText(NSLOCTEXT("RunSkillShop", "LegacyStock", "이전 저장의 스킬 상품과 HP 회복은 그대로 구매할 수 있습니다. 리롤은 새 Run에서 이용할 수 있습니다."));
        else ShopHint->SetText(NSLOCTEXT("RunSkillShop", "RerollRules", "가용 스킬 최대 5개 진열 · 전체 리롤 · 비용 1 → 2 → 3G… · 구매한 스킬은 본인에게 Run 동안 적용되며 같은 스킬은 한 번만 구매할 수 있습니다."));
        const int32 OfferCount = bPotionShop ? View.RecoveryState.Potions.Num() : bService ? 0 : bItemShop ? VisibleItemOfferIndices.Num() : View.SkillShopState.Offers.Num();
        if (bPotionShop) ShopHint->SetText(NSLOCTEXT("RunPotion", "ShopHint", "물약은 가방에 보관되며 전투 밖에서 인벤토리의 물약 탭으로 사용합니다. 전투 중에는 사용할 수 없습니다."));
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
            if (bPotionShop) RefreshPotionCard(Index, View, Controller, Buyer);
            else if (bItemShop) RefreshItemCard(Index, VisibleItemOfferIndices[Index], View, Controller, Buyer);
            else RefreshSkillCard(Index, View, Controller, Buyer);
        }
        // Configure recovery and reroll before the service override so the service text wins.
        // 서비스 설정이 마지막에 적용되도록 회복과 리롤 버튼을 먼저 구성합니다.
        RefreshShopButtons(View, Controller, Buyer, BuyerView, SelectedOffer, bItemShop, bService, bPotionShop);
    }
    RefreshChoiceButtons(View, bAllowRunCommands, bDungeonChoice);
    // In a town the panel button returns to the overview from a building, or departs from the overview fallback.
    // 마을에서는 패널 버튼이 건물에서 전경으로 돌아가거나 전경 대체 화면에서 출발합니다.
    const bool bLeaveVisible = View.Phase == ERunPhase::Shop || (bTown && !bDungeonChoice && View.Phase == ERunPhase::EncounterChoice);
    LeaveButton->Configure(TEXT("Leave"), !bTown ? NSLOCTEXT("RunEncounter", "Leave", "나가기") : View.Phase == ERunPhase::Shop ? NSLOCTEXT("RunEncounter", "BackToTown", "마을로 돌아가기") : NSLOCTEXT("RunEncounter", "TownDepartShort", "출발"));
    LeaveButton->SetVisibility(bLeaveVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    LeaveButton->SetIsEnabled(bLeaveVisible && bAllowRunCommands);
    TownDepartButton->SetVisibility(bTown && bDungeonChoice ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    TownDepartButton->SetIsEnabled(bTown && bDungeonChoice && bAllowRunCommands);
    TownDepartButton->Configure(TEXT("Depart"), View.bPveQuestAvailable ? NSLOCTEXT("RunEncounter", "TownDepartSkipQuest", "출발\n퀘스트 없이 PvP로") : NSLOCTEXT("RunEncounter", "TownDepart", "출발\n다음 전투로"));
    TownQuestButton->SetVisibility(bTown && bDungeonChoice && View.bPveQuestAvailable ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    TownQuestButton->SetIsEnabled(bTown && bDungeonChoice && View.bPveQuestAvailable && bAllowRunCommands);
    TownClickCatcher->SetVisibility(bTown && bDungeonChoice && bAllowRunCommands ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    RefreshTownLabels(View, bTown && bDungeonChoice);
    FText DisplayMessage = View.FlowMessage;
    if (bInShop && Controller && !Controller->GetShopPurchaseMessage().IsEmpty()) DisplayMessage = DisplayMessage.IsEmpty() ? Controller->GetShopPurchaseMessage() : FText::Format(NSLOCTEXT("RunSkillShop", "FlowAndPurchaseMessage", "{0}\n{1}"), DisplayMessage, Controller->GetShopPurchaseMessage());
    if (bInShop && Controller && Controller->IsShopPurchasePending()) DisplayMessage = NSLOCTEXT("RunShop", "Pending", "상점 요청을 처리하는 중입니다.");
    if (DisplayMessage.IsEmpty() && !bAllowRunCommands)
    {
        if (bService) DisplayMessage = NSLOCTEXT("RunRecovery", "HostLeaves", "본인 캐릭터의 회복 서비스를 구매할 수 있습니다. 인카운터 나가기는 Host가 결정합니다.");
        else if (bItemShop) DisplayMessage = NSLOCTEXT("RunItemShop", "HostLeaves", "본인 골드로 아이템 구매와 리롤을 할 수 있습니다. 상점 나가기는 Host가 결정합니다.");
        else if (bInShop && View.SkillShopState.Revision > 0) DisplayMessage = NSLOCTEXT("RunSkillShop", "HostShopActions", "본인 골드로 스킬 구매, HP 회복과 리롤을 할 수 있습니다. 상점 나가기는 Host가 결정합니다.");
        else DisplayMessage = bInShop ? NSLOCTEXT("RunSkillShop", "HostLeaves", "본인 캐릭터의 스킬과 HP 회복을 구매할 수 있습니다. 상점 나가기는 Host가 결정합니다.") : NSLOCTEXT("RunEncounter", "HostOnly", "Host의 진행을 기다리는 중입니다.");
    }
    Message->SetText(DisplayMessage);
    Message->SetVisibility(DisplayMessage.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    DungeonChoiceMessage->SetText(DisplayMessage);
    DungeonChoiceMessage->SetVisibility(DisplayMessage.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    if (View.Phase == ERunPhase::EncounterChoice)
    {
        Title->SetText(bTown ? FText::Format(NSLOCTEXT("RunEncounter", "TownChooseNamed", "{0} · 들를 건물 선택"), View.EncounterProgress.TownName) : bDungeonChoice ? NSLOCTEXT("RunEncounter", "DungeonChoose", "갈림길 · 이동할 통로 선택") : NSLOCTEXT("RunEncounter", "Choose", "인카운터 선택"));
    }
    else if (View.Phase == ERunPhase::Shop)
    {
        const FRunEncounterOffer* Selected = View.EncounterProgress.FindSelectedOffer();
        Title->SetText(Selected ? EncounterName(*Selected) : NSLOCTEXT("RunEncounter", "Shop", "상점"));
    }
    if (View.bTargetRun && (View.Phase == ERunPhase::EncounterChoice || bInShop)) Title->SetText(FText::Format(NSLOCTEXT("RunEncounter", "TargetProgressTitleTotal", "{0} · {1}/{2} 완료"), Title->GetText(), FText::AsNumber(View.TargetCompletedSteps), FText::AsNumber(View.GetTargetTotalSteps())));
    DungeonChoiceTitle->SetText(Title->GetText());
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
        IconSize->SetWidthOverride(44.0f);
        IconSize->SetHeightOverride(44.0f);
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

void URunEncounterWidget::RefreshPotionCard(int32 Index, const FGameplayViewState& View, const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer)
{
    UGameplayActionButton* Button = ShopButtons[Index];
    const FRunPotionDefinition& Potion = View.RecoveryState.Potions[Index];
    const FRunPotionStack* Owned = Buyer ? Buyer->Potions.FindByPredicate([&Potion](const FRunPotionStack& Stack) { return Stack.PotionId == Potion.PotionId; }) : nullptr;
    const int32 Quantity = Owned ? Owned->Quantity : 0;
    const bool bAlive = Buyer && Buyer->CurrentHP > 0.f;
    const bool bAffordable = Buyer && Buyer->Gold >= Potion.Price;
    const bool bRoom = Quantity < RunRecoveryRules::MaximumQuantity;
    const FText Status = ShopActionStatus(View.RecoveryState.Revision > 0 && bRoom && (!Buyer || bAlive), Buyer != nullptr, bAffordable, Controller && Controller->IsShopPurchasePending(), bRoom ? NSLOCTEXT("RunRecovery", "LivingOnly", "생존자만") : NSLOCTEXT("RunRecovery", "QuantityLimit", "보유 한도"));
    const FText Effect = RunItemPresentation::PotionEffect(Potion);
    Button->Configure(Potion.PotionId, Status);
    ShopNames[Index]->SetText(Potion.DisplayName);
    if (const FRunWeaponRarityRule* Rarity = RunItemPresentation::FindRarity(Potion, View.ItemRarities)) ShopNames[Index]->SetColorAndOpacity(Rarity->Color);
    ShopPrices[Index]->SetText(FText::Format(NSLOCTEXT("RunPotion", "PriceLine", "{0}G · {1} · 보유 {2}개"), FText::AsNumber(Potion.Price), Effect, FText::AsNumber(Quantity)));
    ShopIcons[Index]->SetVisibility(ESlateVisibility::Hidden);
    ShopCards[Index]->SetRenderOpacity(1.0f);
    ShopCards[Index]->SetToolTip(nullptr);
    ShopCards[Index]->SetToolTipText(Effect);
    Button->SetToolTipText(FText::Format(NSLOCTEXT("RunShop", "ProductActionTooltip", "{0}\n{1}"), Status, Effect));
    Button->SetIsEnabled(View.RecoveryState.Revision > 0 && bAlive && bAffordable && bRoom && Controller && !Controller->IsShopPurchasePending());
}

void URunEncounterWidget::RefreshItemCard(int32 Index, int32 OfferIndex, const FGameplayViewState& View, const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer)
{
    UGameplayActionButton* Button = ShopButtons[Index];
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    const FRunItemShopOffer& Offer = View.ItemShopState.Offers[OfferIndex];
    const bool bAffordable = Buyer && Offer.Item.Price > 0 && Buyer->Gold >= Offer.Item.Price;
    const FText Status = ShopActionStatus(!Offer.bSold, Buyer != nullptr, bAffordable, Controller && Controller->IsShopPurchasePending(), NSLOCTEXT("RunItemShop", "Sold", "판매 완료"));
    Button->Configure(Offer.OfferId, Status);
    ShopNames[Index]->SetText(RunItemPresentation::Name(Offer.Item, View.ItemRarities));
    if (const FRunWeaponRarityRule* Rarity = RunItemPresentation::FindRarity(Offer.Item, View.ItemRarities)) ShopNames[Index]->SetColorAndOpacity(Rarity->Color);
    ShopPrices[Index]->SetText(FText::Format(NSLOCTEXT("RunItemShop", "Price", "{0}G"), FText::AsNumber(Offer.Item.Price)));
    const FText GrantedSkills = RunItemPresentation::GrantedSkills(Offer.Item, false);
    if (!GrantedSkills.IsEmpty()) ShopPrices[Index]->SetText(FText::Format(NSLOCTEXT("RunItemShop", "PriceAndSkills", "{0}\n{1}"), ShopPrices[Index]->GetText(), GrantedSkills));
    ShopPrices[Index]->SetAutoWrapText(true);
    ShopPrices[Index]->SetWrapTextAt(320.0f);
    Theme.SetItemIcon(ShopIcons[Index], Offer.Item.Tags);
    ShopIcons[Index]->SetVisibility(ESlateVisibility::HitTestInvisible);
    ShopCards[Index]->SetRenderOpacity(Offer.bSold ? 0.55f : 1.0f);
    ShopTooltips[Index]->ConfigureItem(Offer.Item, View.ItemRarities, Status);
    // Let the entire card expose the same details, including disabled purchase buttons.
    // 비활성 구매 버튼을 포함한 카드 전체에서 같은 상세 설명을 표시합니다.
    Button->SetToolTipText(FText::GetEmpty());
    if (ShopCards[Index]->GetToolTip() != ShopTooltips[Index])
    {
        ShopCards[Index]->SetToolTipText(FText::GetEmpty());
        ShopCards[Index]->SetToolTip(ShopTooltips[Index]);
    }
    Button->SetIsEnabled(View.ItemShopState.SchemaVersion == 1 && !Offer.bSold && bAffordable && Controller && !Controller->IsShopPurchasePending());
}

void URunEncounterWidget::RefreshSkillCard(int32 Index, const FGameplayViewState& View, const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer)
{
    UGameplayActionButton* Button = ShopButtons[Index];
    const FRunSkillShopOffer& Offer = View.SkillShopState.Offers[Index];
    const bool bOwned = Buyer && Buyer->Skills.Contains(Offer.Skill);
    const bool bAffordable = Buyer && Offer.Price > 0 && Buyer->Gold >= Offer.Price;
    const FText Status = ShopActionStatus(!bOwned, Buyer != nullptr, bAffordable, Controller && Controller->IsShopPurchasePending(), NSLOCTEXT("RunSkillShop", "Owned", "보유 중"));
    Button->Configure(Offer.OfferId, Status);
    const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Offer.Skill.TryLoad());
    // Refresh renamed skill labels without changing the saved shop offer.
    // 저장된 상점 상품을 변경하지 않고 이름이 바뀐 스킬의 표시를 갱신합니다.
    ShopNames[Index]->SetText(Skill ? RunItemPresentation::SkillName(Skill) : Offer.DisplayName);
    ShopPrices[Index]->SetText(FText::Format(NSLOCTEXT("RunSkillShop", "Price", "{0}G"), FText::AsNumber(Offer.Price)));
    ShopIcons[Index]->SetVisibility(Skill && Skill->SkillIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
    if (Skill && Skill->SkillIcon) ShopIcons[Index]->SetBrushFromTexture(Skill->SkillIcon);
    ShopCards[Index]->SetRenderOpacity(bOwned ? 0.55f : 1.0f);
    ShopCards[Index]->SetToolTip(nullptr);
    FText Description = Skill ? ProjectALocalization::SkillDescription(FName(*Skill->GetPrimaryAssetId().ToString()), Offer.Description) : Offer.Description;
    if (Skill) Description = FText::Join(FText::AsCultureInvariant(TEXT("\n")), TArray<FText>{Skill->GetTargetCoverageText(), Description});
    ShopCards[Index]->SetToolTipText(Description);
    Button->SetToolTipText(FText::Format(NSLOCTEXT("RunShop", "ProductActionTooltip", "{0}\n{1}"), Status, Description));
    Button->SetIsEnabled(!bOwned && bAffordable && Controller && !Controller->IsShopPurchasePending());
}

void URunEncounterWidget::RefreshShopButtons(const FGameplayViewState& View, const AGameplayPlayerController* Controller, const FRunPartyMember* Buyer, const FRunShopBuyerView* BuyerView, const FRunEncounterOffer* SelectedOffer, bool bItemShop, bool bService, bool bPotionShop)
{
    const bool bCanRecover = Buyer && BuyerView && Buyer->CurrentHP > 0.f && Buyer->CurrentHP < BuyerView->MaxHP;
    const bool bRecoveryAffordable = Buyer && View.SkillShopState.Recovery.Price > 0 && Buyer->Gold >= View.SkillShopState.Recovery.Price;
    const FText RecoveryStatus = ShopActionStatus(!Buyer || !BuyerView || bCanRecover, Buyer && BuyerView, bRecoveryAffordable, Controller && Controller->IsShopPurchasePending(), NSLOCTEXT("RunSkillShop", "FullHP", "HP 가득 참"));
    RecoveryButton->Configure(FRunSkillShopState::GetRecoveryOfferId(), FText::Format(NSLOCTEXT("RunSkillShop", "RecoveryProduct", "HP 전체 회복 · {0}G · {1}"), FText::AsNumber(View.SkillShopState.Recovery.Price), RecoveryStatus));
    RecoveryButton->SetToolTipText(NSLOCTEXT("RunSkillShop", "RecoveryDescription", "본인 생존 캐릭터의 HP를 즉시 최대치까지 회복합니다. HP가 가득 차 있으면 구매할 수 없습니다."));
    RecoveryButton->SetIsEnabled(View.SkillShopState.SchemaVersion == 1 && bCanRecover && bRecoveryAffordable && Controller && !Controller->IsShopPurchasePending());
    const int32 RerollPrice = bItemShop ? View.ItemShopState.RerollPrice : View.SkillShopState.RerollPrice;
    const bool bRerollAvailable = bItemShop ? View.bCanRerollItemShop : View.SkillShopState.SchemaVersion == 1 && View.SkillShopState.Revision > 0 && !View.SkillShopState.Offers.IsEmpty();
    const bool bRerollAffordable = Buyer && RerollPrice > 0 && Buyer->Gold >= RerollPrice;
    const FName RerollOfferId = bItemShop ? FRunItemShopState::GetRerollOfferId() : FRunSkillShopState::GetRerollOfferId();
    FText RerollLabel = FText::Format(NSLOCTEXT("RunShop", "Reroll", "리롤 · {0}G"), FText::AsNumber(RerollPrice));
    if (!bRerollAvailable || !Buyer || !bRerollAffordable || (Controller && Controller->IsShopPurchasePending())) RerollLabel = FText::Format(NSLOCTEXT("RunShop", "RerollStatus", "{0} · {1}"), RerollLabel, ShopActionStatus(bRerollAvailable, Buyer != nullptr, bRerollAffordable, Controller && Controller->IsShopPurchasePending(), NSLOCTEXT("RunShop", "Unavailable", "이용 불가")));
    RerollButton->Configure(RerollOfferId, RerollLabel);
    RerollButton->SetToolTipText(bItemShop ? bRerollAvailable ? NSLOCTEXT("RunItemShop", "RerollDescription", "본인 골드를 사용하여 같은 상점 조건으로 상품을 최대 5개 다시 추첨합니다. 이전 상품이 다시 나올 수 있습니다.") : NSLOCTEXT("RunItemShop", "UnavailableRerollDescription", "상점 조건에 맞는 장착 가능 상품이 부족하여 리롤할 수 없습니다. 남아 있는 상품을 구매하거나 나가기를 선택할 수 있습니다.") : !bRerollAvailable ? NSLOCTEXT("RunSkillShop", "LegacyRerollDescription", "현재 저장된 스킬 후보가 없어 리롤을 지원하지 않습니다. 남아 있는 상품과 회복 서비스를 이용할 수 있습니다.") : NSLOCTEXT("RunSkillShop", "RerollDescription", "본인 골드로 가용 스킬 최대 5개를 중복 없이 다시 추첨합니다. 이전 스킬이 다시 나올 수 있으며, 비용은 1G부터 사용마다 1G씩 증가합니다."));
    RerollButton->SetIsEnabled(bRerollAvailable && bRerollAffordable && Controller && !Controller->IsShopPurchasePending());
    if (bService && !bPotionShop)
    {
        const FGameplayTag Service = SelectedOffer->GetResolvedTag();
        const bool bConsumable = Service.MatchesTag(FRunEncounterOffer::GetConsumableShopTag());
        const bool bRevival = Service.MatchesTag(FRunEncounterOffer::GetRevivalTag());
        const FRunRecoveryState& Rules = View.RecoveryState;
        const int32 Price = bConsumable ? Rules.ConsumablePrice : bRevival ? Rules.RevivalPrice : Rules.RecoveryPrice;
        const FRunConsumableStack* Stack = Buyer ? Buyer->Consumables.FindByPredicate([&Rules](const FRunConsumableStack& Candidate) { return Candidate.ItemTag == Rules.ConsumableTag && Candidate.Skill == Rules.HealingSkill; }) : nullptr;
        const bool bEligible = Buyer && BuyerView && (bRevival ? Buyer->CurrentHP == 0.f : Buyer->CurrentHP > 0.f) && (bConsumable ? Stack && Stack->Quantity < RunRecoveryRules::MaximumQuantity : bRevival || Buyer->CurrentHP < BuyerView->MaxHP);
        const FText Product = bConsumable ? FText::Format(NSLOCTEXT("RunRecovery", "ConsumableQuantity", "회복 소모품 1개 · 보유 {0}개"), Stack ? Stack->Quantity : 0) : bRevival ? FText::Format(NSLOCTEXT("RunRecovery", "RevivalHP", "최대 HP {0}%로 부활"), FMath::RoundToInt(Rules.RevivalFraction * 100.f)) : FText::Format(NSLOCTEXT("RunRecovery", "RecoveryHP", "샘물 마시기 · HP {0} 회복"), FMath::RoundToInt(Rules.RecoveryHP));
        const FText Ineligible = bConsumable ? NSLOCTEXT("RunRecovery", "QuantityLimit", "보유 한도") : bRevival ? NSLOCTEXT("RunRecovery", "LivingCharacter", "사망자만") : NSLOCTEXT("RunRecovery", "FullHP", "HP 가득 참");
        const bool bServiceAvailable = Rules.SchemaVersion >= 1 && Rules.Revision > 0;
        const FText Status = ShopActionStatus(bServiceAvailable && (!Buyer || !BuyerView || bEligible), Buyer && BuyerView, Buyer && Buyer->Gold >= Price, Controller && Controller->IsShopPurchasePending(), bServiceAvailable ? Ineligible : NSLOCTEXT("RunShop", "Unavailable", "이용 불가"));
        RecoveryButton->Configure(Service.GetTagName(), FText::Format(NSLOCTEXT("RunRecovery", "ProductStatus", "{0} · {1}G · {2}"), Product, FText::AsNumber(Price), Status));
        const FText Hint = bConsumable ? NSLOCTEXT("RunRecovery", "ConsumableHint", "본인 생존 캐릭터가 구매합니다. 전투에서 본인에게 MP 없이 사용하며 실제 회복이 발동한 경우에만 1개를 소모합니다.") : bRevival ? NSLOCTEXT("RunRecovery", "RevivalHint", "본인이 직접 조작하는 사망 캐릭터를 부활시킵니다. AI 동료와 다른 참가자의 캐릭터는 구매할 수 없습니다.") : NSLOCTEXT("RunRecovery", "RecoveryHint", "샘물을 마셔 생존한 본인 캐릭터의 HP를 회복합니다. 이미 최대 HP이면 이용할 수 없습니다.");
        RecoveryButton->SetToolTipText(Hint);
        ShopHint->SetText(Hint);
        RecoveryButton->SetIsEnabled(bServiceAvailable && bEligible && Buyer->Gold >= Price && Controller && !Controller->IsShopPurchasePending());
    }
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

void URunEncounterWidget::RefreshTownLabels(const FGameplayViewState& View, bool bVisible)
{
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const int32 DepartureIndex = RunTownLayout::SlotCount;
    const int32 QuestIndex = RunTownLayout::SlotCount + 1;
    for (int32 Index = 0; Index < TownLabels.Num(); ++Index)
    {
        ATownBuilding* Building = nullptr;
        if (bVisible && Controller && Index == DepartureIndex) Building = Controller->FindTownDeparture(View.EncounterProgress.TownTag);
        else if (bVisible && Controller && Index == QuestIndex) Building = View.bPveQuestAvailable ? Controller->FindTownQuestGiver(View.EncounterProgress.TownTag) : nullptr;
        else if (bVisible && Controller && View.EncounterProgress.Offers.IsValidIndex(Index)) Building = Controller->FindTownBuilding(View.EncounterProgress.TownTag, Index);
        TownLabelBuildings[Index] = Building;
        if (!Building) TownLabels[Index]->SetVisibility(ESlateVisibility::Collapsed);
        else if (Index == DepartureIndex) TownLabelTexts[Index]->SetText(View.bPveQuestAvailable ? NSLOCTEXT("RunEncounter", "TownExitSkipQuestLabel", "출발 · 퀘스트 없이 PvP") : NSLOCTEXT("RunEncounter", "TownExitLabel", "출발 · 다음 전투"));
        else if (Index == QuestIndex) TownLabelTexts[Index]->SetText(NSLOCTEXT("RunEncounter", "TownQuestLabel", "퀘스트 · 몬스터 토벌"));
        else TownLabelTexts[Index]->SetText(EncounterName(View.EncounterProgress.Offers[Index]));
    }
    // The bar's depart button is only a fallback for towns without an exit actor.
    // 하단 출발 버튼은 출구 액터가 없는 마을에서만 쓰는 대체 수단입니다.
    if (bVisible && TownLabelBuildings[DepartureIndex].IsValid()) TownDepartButton->SetVisibility(ESlateVisibility::Collapsed);
    if (bVisible && TownLabelBuildings[QuestIndex].IsValid()) TownQuestButton->SetVisibility(ESlateVisibility::Collapsed);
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
    // The focused label switches to the header banner, grows, turns gold, rises slightly and draws above its neighbours.
    // 포커스된 이름표는 헤더 배너로 바뀌고 커지며 금색으로 살짝 떠올라 이웃 이름표 위에 그려집니다.
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    UBorder* Label = TownLabels[Index];
    UTextBlock* LabelText = TownLabelTexts[Index];
    if (bFocused) Theme.StyleSectionHeader(Label);
    else Theme.StyleInset(Label);
    Label->SetPadding(bFocused ? FMargin(22.0f, 9.0f) : FMargin(14.0f, 6.0f));
    Label->SetRenderTranslation(FVector2D(0.0f, bFocused ? -10.0f : 0.0f));
    Theme.StyleText(LabelText, true, bFocused ? 24 : 18);
    if (bFocused) LabelText->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.82f, 0.38f)));
    if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Label->Slot)) CanvasSlot->SetZOrder(bFocused ? 1 : 0);
}

void URunEncounterWidget::UpdateTownHover(const FVector2D& ScreenSpacePosition)
{
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller) return;
    ATownBuilding* Building = nullptr;
    if (bRunCommandsAllowed && TownClickCatcher->GetVisibility() == ESlateVisibility::Visible && TownClickCatcher->IsHovered())
    {
        FVector2D PixelPosition;
        FVector2D ViewportPosition;
        USlateBlueprintLibrary::AbsoluteToViewport(this, ScreenSpacePosition, PixelPosition, ViewportPosition);
        Building = Controller->FindTownBuildingAtScreen(PixelPosition);
    }
    Controller->SetFocusedTownBuilding(Building);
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

FReply URunEncounterWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    // Only the transparent town layer lets clicks bubble here; buttons consume their own clicks first.
    // 투명한 마을 레이어의 클릭만 이곳까지 전달되며 버튼은 자기 클릭을 먼저 처리합니다.
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && bRunCommandsAllowed && Controller && TownClickCatcher->GetVisibility() == ESlateVisibility::Visible)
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

void URunEncounterWidget::HandleTownDepart(FName)
{
    if (!bRunCommandsAllowed) return;
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestTownDeparture();
}

void URunEncounterWidget::HandleQuest(FName)
{
    // Taking the quest departs to the board where one of three monsters is chosen.
    // 퀘스트를 받으면 세 몬스터 중 하나를 고르는 게시판으로 출발합니다.
    if (!bRunCommandsAllowed) return;
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestLeaveRunEncounter();
}

void URunEncounterWidget::HandlePurchase(FName OfferId)
{
    if (!BuyerCharacterId.IsValid()) return;
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestPurchaseShopOffer(BuyerCharacterId, OfferId, ShopRevision);
}
