#include "UI/Gameplay/CharacterInventoryPanel.h"
#include "UI/Gameplay/GoldInterestTooltipWidget.h"
#include "UI/Theme/ProjectATextBlock.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Controller/GameplayPlayerController.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunBagItemTypes.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemSaleRules.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "ProjectA.h"
#include "UI/Gameplay/EquipmentDragDropOperation.h"
#include "UI/Gameplay/EquipmentItemSlotWidget.h"
#include "UI/Gameplay/GameplayActionButton.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Theme/DemonicUITheme.h"
#include "UI/Theme/ProjectATextFit.h"
#include "Components/ScaleBox.h"

namespace
{
    FInventoryDisplayCategory MakeCategory(const FText& Label, const TCHAR* IconTag, const FGameplayTagQuery& Query = FGameplayTagQuery(), bool bPotions = false)
    {
        FInventoryDisplayCategory Category;
        Category.Label = Label;
        if (IconTag) Category.IconTags.AddTag(FGameplayTag::RequestGameplayTag(FName(IconTag)));
        Category.Query = Query;
        Category.bPotions = bPotions;
        return Category;
    }
}

void UInventoryCategoryButton::InitializeCategory(int32 InCategoryIndex)
{
    CategoryIndex = InCategoryIndex;
    OnClicked.AddUniqueDynamic(this, &UInventoryCategoryButton::HandleClicked);
}

void UInventoryCategoryButton::HandleClicked()
{
    CategorySelected.ExecuteIfBound(CategoryIndex);
}

UTextBlock* UCharacterInventoryPanel::AddText(UVerticalBox* Parent, const FText& Text, int32 FontSize, float BottomPadding)
{
    UProjectATextBlock* Label = WidgetTree->ConstructWidget<UProjectATextBlock>();
    if (Parent == DetailsSkills) Label->EnableStatusIcons();
    Label->SetText(Text);
    Label->SetAutoWrapText(true);
    UDemonicUITheme::Get().StyleText(Label, FontSize >= 22, FontSize);
    Parent->AddChildToVerticalBox(Label)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, BottomPadding));
    return Label;
}

void UCharacterInventoryPanel::InitializeCategories()
{
    const FGameplayTag WeaponTag = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon"));
    const FGameplayTag ShieldTag = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Shield"));
    const FGameplayTag ArrowTag = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.ArrowBolt"));
    const FGameplayTag BulletTag = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Bullet"));
    const FGameplayTag OtherTag = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Other"));
    FGameplayTagQueryExpression Weapon;
    Weapon.AllExprMatch().AddExpr(FGameplayTagQueryExpression().AllTagsMatch().AddTag(WeaponTag)).AddExpr(FGameplayTagQueryExpression().NoTagsMatch().AddTag(ShieldTag).AddTag(ArrowTag).AddTag(BulletTag).AddTag(OtherTag));
    FGameplayTagQueryExpression Shield;
    Shield.AnyTagsMatch().AddTag(ShieldTag);
    FGameplayTagQueryExpression Ammo;
    Ammo.AllExprMatch().AddExpr(FGameplayTagQueryExpression().AnyTagsMatch().AddTag(ArrowTag).AddTag(BulletTag)).AddExpr(FGameplayTagQueryExpression().NoTagsMatch().AddTag(ShieldTag));
    FGameplayTagQueryExpression Other;
    Other.NoExprMatch().AddExpr(Weapon).AddExpr(Shield).AddExpr(Ammo);
    // The fallback query also keeps unknown future item tags visible instead of dropping their copies.
    // 기본 분류 쿼리는 향후 알 수 없는 아이템 태그의 사본도 누락하지 않고 표시합니다.
    Categories =
    {
        MakeCategory(FText::FromString(TEXT("전체")), nullptr),
        MakeCategory(FText::FromString(TEXT("무기")), TEXT("Item.Weapon.Sword"), FGameplayTagQuery::BuildQuery(Weapon)),
        MakeCategory(FText::FromString(TEXT("방패")), TEXT("Item.Weapon.Shield"), FGameplayTagQuery::BuildQuery(Shield)),
        MakeCategory(FText::FromString(TEXT("탄약")), TEXT("Item.Weapon.ArrowBolt"), FGameplayTagQuery::BuildQuery(Ammo)),
        MakeCategory(FText::FromString(TEXT("기타")), TEXT("Item.Weapon.Other"), FGameplayTagQuery::BuildQuery(Other)),
        MakeCategory(FText::FromString(TEXT("물약")), nullptr, FGameplayTagQuery(), true)
    };
}

void UCharacterInventoryPanel::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetVisibility(ESlateVisibility::Visible);
    InitializeCategories();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("CharacterInventoryPanel"));
    Theme.StylePanel(Panel);
    Panel->SetPadding(FMargin(18.0f, 24.0f));
    WidgetTree->RootWidget = Panel;
    UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
    Panel->SetContent(Content);
    UBorder* Header = WidgetTree->ConstructWidget<UBorder>();
    Theme.StyleSectionHeader(Header);
    Header->SetPadding(FMargin(8.0f));
    Content->AddChildToVerticalBox(Header)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
    UTextBlock* Title = WidgetTree->ConstructWidget<UProjectATextBlock>();
    Title->SetText(FText::FromString(TEXT("소지품")));
    Title->SetJustification(ETextJustify::Center);
    Theme.StyleText(Title, true, 26);
    Header->SetContent(Title);
    GoldText = AddText(Content, FText::GetEmpty(), 20, 6.0f);
    StatusText = AddText(Content, FText::GetEmpty(), 15, 4.0f);
    ItemCountText = AddText(Content, FText::GetEmpty(), 14, 8.0f);
    Theme.AddDivider(WidgetTree, Content);

    UHorizontalBox* Tabs = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("InventoryCategoryTabs"));
    Content->AddChildToVerticalBox(Tabs)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
    for (int32 Index = 0; Index < Categories.Num(); ++Index)
    {
        UInventoryCategoryButton* Button = WidgetTree->ConstructWidget<UInventoryCategoryButton>();
        Button->InitializeCategory(Index);
        Button->CategorySelected.BindUObject(this, &UCharacterInventoryPanel::SelectCategory);
        Button->SetToolTipText(Categories[Index].Label);
        UHorizontalBoxSlot* TabSlot = Tabs->AddChildToHorizontalBox(Button);
        TabSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        TabSlot->SetPadding(FMargin(1.0f, 0.0f));
        UVerticalBox* TabContent = WidgetTree->ConstructWidget<UVerticalBox>();
        CastChecked<UButtonSlot>(Button->AddChild(TabContent))->SetPadding(FMargin(0.0f, 5.0f));
        UHorizontalBox* CountRow = WidgetTree->ConstructWidget<UHorizontalBox>();
        TabContent->AddChildToVerticalBox(CountRow)->SetHorizontalAlignment(HAlign_Center);
        USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>();
        IconSize->SetWidthOverride(20.0f);
        IconSize->SetHeightOverride(20.0f);
        CountRow->AddChildToHorizontalBox(IconSize)->SetPadding(FMargin(0.0f, 0.0f, 3.0f, 0.0f));
        UImage* Icon = WidgetTree->ConstructWidget<UImage>();
        Theme.SetItemIcon(Icon, Categories[Index].IconTags);
        IconSize->SetContent(Icon);
        UTextBlock* Count = WidgetTree->ConstructWidget<UProjectATextBlock>();
        Theme.StyleText(Count, false, 15);
        CountRow->AddChildToHorizontalBox(Count)->SetVerticalAlignment(VAlign_Center);
        UTextBlock* Label = AddText(TabContent, Categories[Index].Label, 15, 0.0f);
        Label->SetJustification(ETextJustify::Center);
        // Shrink the label to fit the available tab width.
        // 탭 너비에 맞게 이름을 축소합니다.
        Label->RemoveFromParent();
        TabContent->AddChildToVerticalBox(ProjectATextFit::ShrinkToFit(*WidgetTree, Label))->SetHorizontalAlignment(HAlign_Center);
        CategoryButtons.Add(Button);
        CategoryCounts.Add(Count);
    }

    ListScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("InventoryListScroll"));
    ListScroll->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
    Content->AddChildToVerticalBox(ListScroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    UVerticalBox* ListContent = WidgetTree->ConstructWidget<UVerticalBox>();
    ListScroll->AddChild(ListContent);
    EmptyItemsText = AddText(ListContent, FText::GetEmpty(), 16, 12.0f);
    ItemList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("InventoryItems"));
    ListContent->AddChildToVerticalBox(ItemList);
    PotionList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("InventoryPotions"));
    ListContent->AddChildToVerticalBox(PotionList);

    DetailsPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SelectedInventoryItem"));
    Theme.StyleInset(DetailsPanel);
    DetailsPanel->SetPadding(FMargin(10.0f));
    Content->AddChildToVerticalBox(DetailsPanel)->SetPadding(FMargin(0.0f, 10.0f, 0.0f, 0.0f));
    USizeBox* DetailsSize = WidgetTree->ConstructWidget<USizeBox>();
    DetailsSize->SetHeightOverride(220.0f);
    DetailsPanel->SetContent(DetailsSize);
    UVerticalBox* DetailsLayout = WidgetTree->ConstructWidget<UVerticalBox>();
    DetailsSize->SetContent(DetailsLayout);
    DetailsScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("InventoryDetailsScroll"));
    DetailsScroll->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
    DetailsLayout->AddChildToVerticalBox(DetailsScroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    UVerticalBox* DetailsContent = WidgetTree->ConstructWidget<UVerticalBox>();
    DetailsScroll->AddChild(DetailsContent);
    UHorizontalBox* DetailRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    DetailsContent->AddChildToVerticalBox(DetailRow);
    USizeBox* DetailsIconSize = WidgetTree->ConstructWidget<USizeBox>();
    DetailsIconSize->SetWidthOverride(48.0f);
    DetailsIconSize->SetHeightOverride(48.0f);
    UHorizontalBoxSlot* DetailsIconSlot = DetailRow->AddChildToHorizontalBox(DetailsIconSize);
    DetailsIconSlot->SetVerticalAlignment(VAlign_Center);
    DetailsIconSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
    DetailsIcon = WidgetTree->ConstructWidget<UImage>();
    DetailsIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
    DetailsIconSize->SetContent(DetailsIcon);
    UVerticalBox* Description = WidgetTree->ConstructWidget<UVerticalBox>();
    DetailRow->AddChildToHorizontalBox(Description)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    DetailsName = AddText(Description, FText::GetEmpty(), 20, 6.0f);
    DetailsSummary = AddText(Description, FText::GetEmpty(), 14, 6.0f);
    DetailsHint = AddText(DetailsContent, FText::GetEmpty(), 14, 0.0f);
    CastChecked<UProjectATextBlock>(DetailsHint)->EnableStatusIcons();
    DetailsSkills = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("InventoryItemSkillDetails"));
    DetailsContent->AddChildToVerticalBox(DetailsSkills)->SetPadding(FMargin(0.0f, 10.0f, 0.0f, 0.0f));
    // Keep confirmation controls visible while long skill descriptions scroll above them.
    // 긴 스킬 설명만 스크롤하고 판매 확인 버튼은 아래에 고정합니다.
    SaleControls = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("InventorySaleControls"));
    DetailsLayout->AddChildToVerticalBox(SaleControls)->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 0.0f));
    SaleSummary = AddText(SaleControls, FText::GetEmpty(), 15, 3.0f);
    SaleSummary->SetAutoWrapText(false);
    SaleSummary->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    SaleHint = AddText(SaleControls, FText::GetEmpty(), 13, 5.0f);
    UHorizontalBox* SaleActions = WidgetTree->ConstructWidget<UHorizontalBox>();
    SaleControls->AddChildToVerticalBox(SaleActions);
    SellButton = WidgetTree->ConstructWidget<UGameplayActionButton>(UGameplayActionButton::StaticClass(), TEXT("Button_SellInventoryItem"));
    SellButton->OnActionRequested.AddUObject(this, &UCharacterInventoryPanel::HandleSaleAction);
    SaleActions->AddChildToHorizontalBox(SellButton)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    CancelSaleButton = WidgetTree->ConstructWidget<UGameplayActionButton>(UGameplayActionButton::StaticClass(), TEXT("Button_CancelInventorySale"));
    CancelSaleButton->OnActionRequested.AddUObject(this, &UCharacterInventoryPanel::HandleSaleAction);
    UHorizontalBoxSlot* CancelSlot = SaleActions->AddChildToHorizontalBox(CancelSaleButton);
    CancelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    CancelSlot->SetPadding(FMargin(8.0f, 0.0f, 0.0f, 0.0f));
    RefreshSaleControls();
    Theme.ApplyControls(WidgetTree);
}

void UCharacterInventoryPanel::NativeDestruct()
{
    if (ItemMenu) ItemMenu->Close();
    Super::NativeDestruct();
}

void UCharacterInventoryPanel::AddItem(const FRunItemDefinition& Item, int32 ItemIndex)
{
    UEquipmentItemSlotWidget* Row = CreateWidget<UEquipmentItemSlotWidget>(GetOwningPlayer());
    Row->UseListPresentation();
    Row->ItemSelected.BindUObject(this, &UCharacterInventoryPanel::SelectItem);
    Row->ItemMenuRequested.BindUObject(this, &UCharacterInventoryPanel::OpenItemMenu);
    if (bCanQuickEquip) Row->EquipRequested.BindUObject(this, &UCharacterInventoryPanel::QuickEquip, DisplayedMember.CharacterId, DisplayedMember.Equipment.Revision);
    Row->CanAcceptDrop.BindUObject(this, &UCharacterInventoryPanel::CanAcceptDrop);
    Row->ReceiveDrop.BindUObject(this, &UCharacterInventoryPanel::HandleDrop);
    Row->RefreshSlot(DisplayedMember.CharacterId, DisplayedMember.Equipment.Revision, ItemIndex, &Item, FGameplayTag(), NAME_None, FText::GetEmpty(), bCanChangeEquipment, DisplayedRarities);
    ItemList->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 2.0f));
    ItemRows.Add(Row);
}

void UCharacterInventoryPanel::AddPotion(const FRunPotionDefinition& Potion, int32 Quantity)
{
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    UBorder* Card = WidgetTree->ConstructWidget<UBorder>();
    Theme.StyleInset(Card);
    Card->SetPadding(FMargin(8.0f, 6.0f));
    PotionList->AddChildToVerticalBox(Card)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 2.0f));
    UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
    Card->SetContent(Row);
    UVerticalBox* Info = WidgetTree->ConstructWidget<UVerticalBox>();
    UHorizontalBoxSlot* InfoSlot = Row->AddChildToHorizontalBox(Info);
    InfoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    InfoSlot->SetVerticalAlignment(VAlign_Center);
    UTextBlock* Name = AddText(Info, Potion.DisplayName, 16, 2.0f);
    if (const FRunWeaponRarityRule* Rarity = RunItemPresentation::FindRarity(Potion, DisplayedRarities)) Name->SetColorAndOpacity(Rarity->Color);
    AddText(Info, FText::Format(NSLOCTEXT("RunPotion", "BagLine", "{0} · 보유 {1}개"), RunItemPresentation::PotionEffect(Potion), FText::AsNumber(Quantity)), 14, 0.0f);
    const bool bMana = Potion.ItemTag == RunRecoveryRules::GetManaPotionTag();
    const bool bNeeded = bMana ? DisplayedMember.CurrentMP >= 0.f && DisplayedMember.CurrentMP < DisplayedMaxMP : DisplayedMember.CurrentHP > 0.f && DisplayedMember.CurrentHP < DisplayedMaxHP;
    USizeBox* ButtonSize = WidgetTree->ConstructWidget<USizeBox>();
    ButtonSize->SetWidthOverride(96.0f);
    Row->AddChildToHorizontalBox(ButtonSize)->SetVerticalAlignment(VAlign_Center);
    UGameplayActionButton* Button = WidgetTree->ConstructWidget<UGameplayActionButton>();
    Button->OnActionRequested.AddUObject(this, &UCharacterInventoryPanel::HandlePotionUse);
    Button->Configure(Potion.PotionId, !bCanUsePotions ? NSLOCTEXT("RunPotion", "OutOfCombatOnly", "사용 불가") : bNeeded ? NSLOCTEXT("RunPotion", "Use", "사용") : bMana ? NSLOCTEXT("RunPotion", "FullMPShort", "MP 가득") : NSLOCTEXT("RunPotion", "FullHPShort", "HP 가득"));
    Theme.StyleButton(Button);
    Button->SetIsEnabled(bCanUsePotions && bNeeded && Quantity > 0);
    Button->SetToolTipText(NSLOCTEXT("RunPotion", "UseHint", "전투 밖(지도·인카운터 선택·상점)에서 본인 생존 캐릭터만 사용할 수 있습니다."));
    ButtonSize->SetContent(Button);
}

void UCharacterInventoryPanel::HandlePotionUse(FName PotionId)
{
    if (AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>(); Controller && bCanUsePotions) Controller->RequestUsePotion(DisplayedMember.CharacterId, PotionId);
}

void UCharacterInventoryPanel::RefreshInventory(const FGameplayViewState& View, FGuid CharacterId)
{
    if (!ItemList || !PotionList) return;
    // A refreshed view invalidates local confirmation, even when its item index happens to stay the same.
    // 표시 상태가 갱신되면 아이템 인덱스가 같아도 로컬 판매 확인을 취소합니다.
    ResetItemActions();
    const FRunPartyMember* Member = View.FindCreatedMember(CharacterId);
    // Preserve a selection only when the same character still owns the same indexed copy and definition.
    // 같은 캐릭터가 동일 인덱스의 사본과 정의를 계속 보유할 때만 선택을 유지합니다.
    const FRunItemDefinition* Candidate = Member && Member->Items.IsValidIndex(SelectedItemIndex) ? &Member->Items[SelectedItemIndex] : nullptr;
    if (!Candidate
        || Member->CharacterId != DisplayedMember.CharacterId
        || Candidate->Asset != SelectedItem.Asset
        || !Candidate->DisplayName.EqualTo(SelectedItem.DisplayName)
        || Candidate->Tags != SelectedItem.Tags
        || Candidate->Price != SelectedItem.Price
        || Candidate->ItemInstanceId != SelectedItem.ItemInstanceId)
    {
        if (SelectedItemIndex != INDEX_NONE) bSuppressAutomaticSelection = true;
        SelectedItemIndex = INDEX_NONE;
        DetailsScroll->ScrollToStart();
    }
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    DisplayedMember = Member ? *Member : FRunPartyMember();
    DisplayedRarities = View.ItemRarities;
    DisplayedEncounterId = View.EncounterProgress.SelectedEncounterId;
    DisplayedShopRevision = View.ItemShopState.Revision;
    // The shop has a bag but no drop targets. Both shortcuts still use the owner's equipment permissions.
    // 상점은 장비를 놓을 칸 없이 가방만 표시하므로 빠른 장착에는 소유자의 장비 변경 권한을 그대로 적용합니다.
    bCanQuickEquip = Member && Controller
        && Controller->CanChangeEquipment(View, CharacterId);
    bCanChangeEquipment = bCanQuickEquip && View.Phase != ERunPhase::Shop;
    bCanSellItems = Member && Controller
        && Controller->CanSellInventoryItems(View, CharacterId);
    bCanChangeBagItems = Member && Controller
        && Controller->CanChangeBagItems(View, CharacterId);
    Recipients.Reset();
    if (bCanChangeBagItems)
    {
        for (const FRunPartyMember& Ally : View.PartyMembers)
        {
            if (!Ally.bCreated || !Ally.bHasSkillLoadout
                || !Ally.CharacterId.IsValid() || Ally.CharacterId == CharacterId
                || Ally.CurrentHP <= 0.f) continue;
            const FText Label = FText::Format(FText::FromString(TEXT("[{0}] {1}")), FText::AsNumber(Ally.SlotIndex + 1), Ally.CharacterName);
            Recipients.Add(FInventoryRecipient{Ally.CharacterId, Label});
        }
    }
    GoldText->SetVisibility(Member && View.Phase != ERunPhase::Shop ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    ItemCountText->SetVisibility(Member ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    StatusText->SetVisibility(ESlateVisibility::Visible);
    GoldText->SetText(Member ? FText::Format(NSLOCTEXT("Inventory", "Gold", "보유 골드 {0}G"), FText::AsNumber(Member->Gold)) : FText::GetEmpty());
    if (View.Phase != ERunPhase::Shop) UGoldInterestTooltipWidget::Refresh(GoldText, View, Member);
    const FRunShopBuyerView* Resource = Member ? View.ResourceViews.FindByPredicate([CharacterId](const FRunShopBuyerView& Entry) { return Entry.CharacterId == CharacterId; }) : nullptr;
    DisplayedMaxHP = Resource ? Resource->MaxHP : 0.0f;
    DisplayedMaxMP = Resource ? Resource->MaxMP : 0.0f;
    DisplayedPotions = View.RecoveryState.SchemaVersion == RunRecoveryRules::PotionSchemaVersion ? View.RecoveryState.Potions : TArray<FRunPotionDefinition>();
    bCanUsePotions = Member && Controller
        && Controller->CanUsePotions(View, CharacterId);
    RefreshCategories();
    RebuildList();
}

void UCharacterInventoryPanel::ResetItemActions()
{
    if (ItemMenu) ItemMenu->Close();
    bConfirmingSale = false;
    SaleCommand = FRunItemSaleCommand();
}

FText UCharacterInventoryPanel::GetInventoryStatus(bool bPotions) const
{
    if (!DisplayedMember.bCreated) return FText::FromString(TEXT("직접 조작 캐릭터가 없어 표시할 인벤토리가 없습니다."));
    if (DisplayedMember.CurrentHP == 0.f) return FText::FromString(TEXT("사망 · 소지품 보기"));
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (bPotions)
    {
        if (Controller && Controller->IsPotionUsePending()) return FText::FromString(TEXT("물약 사용을 저장하고 있습니다."));
        if (Controller && !Controller->GetPotionMessage().IsEmpty()) return Controller->GetPotionMessage();
        return FText::FromString(bCanUsePotions ? TEXT("사용할 물약을 선택하세요.") : TEXT("물약은 전투 밖에서만 사용할 수 있습니다."));
    }
    if (Controller && Controller->IsBagItemPending()) return FText::FromString(TEXT("아이템 변경을 저장하고 있습니다."));
    if (Controller && Controller->IsItemSalePending()) return FText::FromString(TEXT("아이템 판매를 저장하고 있습니다."));
    if (Controller && !Controller->GetItemSaleMessage().IsEmpty()) return Controller->GetItemSaleMessage();
    if (bCanChangeEquipment) return FText::FromString(TEXT("더블클릭 또는 드래그로 장착 · 우클릭으로 관리"));
    if (bCanQuickEquip) return FText::FromString(TEXT("더블클릭으로 장착 · 우클릭으로 아이템 관리"));
    if (bCanSellItems) return FText::FromString(TEXT("클릭으로 상세 보기 · 우클릭으로 판매, 버리기, 전달"));
    if (bCanChangeBagItems) return FText::FromString(TEXT("클릭으로 상세 보기 · 우클릭으로 버리기, 전달"));
    return FText::FromString(TEXT("선택하여 상세 보기 · 장비 변경은 마을에서"));
}

void UCharacterInventoryPanel::FocusInventory()
{
    // Move keyboard focus without selecting a different copy or confirming a sale.
    // 다른 사본을 선택하거나 판매를 확정하지 않고 키보드 포커스만 이동합니다.
    const int32 SelectedRow = GetVisibleItemIndices().IndexOfByKey(SelectedItemIndex);
    const int32 FocusRow = ItemRows.IsValidIndex(SelectedRow) ? SelectedRow : 0;
    if (ItemRows.IsValidIndex(FocusRow)) ItemRows[FocusRow]->SetFocus();
    else if (CategoryButtons.IsValidIndex(SelectedCategoryIndex)) CategoryButtons[SelectedCategoryIndex]->SetFocus();
}

void UCharacterInventoryPanel::SelectCategory(int32 CategoryIndex)
{
    if (!Categories.IsValidIndex(CategoryIndex) || SelectedCategoryIndex == CategoryIndex) return;
    ResetItemActions();
    SelectedCategoryIndex = CategoryIndex;
    ListScroll->ScrollToStart();
    DetailsScroll->ScrollToStart();
    RebuildList();
}

void UCharacterInventoryPanel::RefreshCategories()
{
    // Classify each copy once per inventory update. Tab changes reuse the original bag indices.
    // 가방 갱신 시 사본별로 한 번만 분류하고 탭을 바꿀 때는 원래 가방 인덱스를 재사용합니다.
    for (FInventoryDisplayCategory& Category : Categories) Category.ItemIndices.Reset();
    for (int32 ItemIndex = 0; ItemIndex < DisplayedMember.Items.Num(); ++ItemIndex)
    {
        if (RunEquipmentRules::IsItemEquipped(DisplayedMember, ItemIndex)) continue;
        const FRunItemDefinition& Item = DisplayedMember.Items[ItemIndex];
        for (FInventoryDisplayCategory& Category : Categories)
        {
            if (Category.bPotions
                || (!Category.Query.IsEmpty() && !Category.Query.Matches(Item.Tags))) continue;
            Category.ItemIndices.Add(ItemIndex);
        }
    }
    PotionCount = 0;
    for (const FRunPotionStack& Stack : DisplayedMember.Potions) PotionCount += Stack.Quantity;
    for (int32 Index = 0; Index < Categories.Num(); ++Index)
    {
        const FInventoryDisplayCategory& Category = Categories[Index];
        CategoryCounts[Index]->SetText(FText::AsNumber(Category.bPotions ? PotionCount : Category.ItemIndices.Num()));
        CategoryButtons[Index]->SetIsEnabled(DisplayedMember.bCreated);
    }
}

void UCharacterInventoryPanel::RebuildList()
{
    ItemList->ClearChildren();
    PotionList->ClearChildren();
    ItemRows.Reset();
    const FInventoryDisplayCategory& Selected = Categories[SelectedCategoryIndex];
    const bool bPotions = Selected.bPotions;
    ItemList->SetVisibility(bPotions ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
    PotionList->SetVisibility(bPotions ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    for (int32 ItemIndex : Selected.ItemIndices) AddItem(DisplayedMember.Items[ItemIndex], ItemIndex);
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    for (int32 Index = 0; Index < Categories.Num(); ++Index) Theme.StyleButton(CategoryButtons[Index], Index == SelectedCategoryIndex);
    StatusText->SetText(GetInventoryStatus(bPotions));
    const int32 BagCount = Categories[0].ItemIndices.Num();
    const FText CountFormat = FText::FromString(bPotions ? TEXT("보유 물약 {0}개") : TEXT("가방에 보관 중인 장비 {0}개"));
    ItemCountText->SetText(FText::Format(CountFormat, FText::AsNumber(bPotions ? PotionCount : BagCount)));
    if (bPotions && DisplayedMember.bCreated)
    {
        for (const FRunPotionStack& Stack : DisplayedMember.Potions)
        {
            if (const FRunPotionDefinition* Potion = DisplayedPotions.FindByPredicate([&Stack](const FRunPotionDefinition& Candidate) { return Candidate.PotionId == Stack.PotionId; })) AddPotion(*Potion, Stack.Quantity);
        }
        if (DisplayedMember.Potions.IsEmpty())
        {
            const FText Empty = FText::FromString(DisplayedPotions.IsEmpty() ? TEXT("이 여정에서는 물약을 사용할 수 없습니다. 새 여정에서 이용하세요.") : TEXT("보유한 물약이 없습니다. 물약 상점에서 구매할 수 있습니다."));
            AddText(PotionList, Empty, 16);
        }
    }
    const bool bEmptyItems = !bPotions && Selected.ItemIndices.IsEmpty()
        && DisplayedMember.bCreated;
    const FText EmptyBag = FText::FromString(bCanChangeEquipment ? TEXT("가방이 비어 있습니다.\n장착 아이템을 이곳으로 끌어 해제할 수 있습니다.") : TEXT("가방이 비어 있습니다."));
    EmptyItemsText->SetText(BagCount == 0 ? EmptyBag : FText::Format(NSLOCTEXT("Inventory", "EmptyCategory", "{0} 분류에 보관된 아이템이 없습니다.\n전체 탭에서 다른 아이템을 확인하세요."), Categories[SelectedCategoryIndex].Label));
    EmptyItemsText->SetVisibility(bEmptyItems ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (!Selected.ItemIndices.Contains(SelectedItemIndex)) SelectedItemIndex = bSuppressAutomaticSelection || Selected.ItemIndices.IsEmpty() ? INDEX_NONE : Selected.ItemIndices[0];
    RefreshSelectedItem();
}

void UCharacterInventoryPanel::SelectItem(int32 ItemIndex)
{
    if (!GetVisibleItemIndices().Contains(ItemIndex) || !DisplayedMember.Items.IsValidIndex(ItemIndex)) return;
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (Controller && Controller->IsShopPurchasePending()) return;
    ResetItemActions();
    bSuppressAutomaticSelection = false;
    SelectedItemIndex = ItemIndex;
    DetailsScroll->ScrollToStart();
    // Change only highlights and details so mouse selection does not replace a pending drag source.
    // 마우스 선택이 대기 중인 드래그 원본을 교체하지 않도록 강조와 상세만 변경합니다.
    RefreshSelectedItem();
}

void UCharacterInventoryPanel::QuickEquip(int32 ItemIndex, FGuid CharacterId, int32 Revision)
{
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || Controller->IsShopPurchasePending()
        || !bCanQuickEquip
        || CharacterId != DisplayedMember.CharacterId
        || Revision != DisplayedMember.Equipment.Revision
        || !GetVisibleItemIndices().Contains(ItemIndex)) return;
    FText Error;
    FRunEquipmentCommand Command;
    Command.CharacterId = CharacterId;
    Command.ExpectedRevision = Revision;
    Command.ItemIndex = ItemIndex;
    Command.TargetSlot = RunEquipmentRules::FindQuickEquipSlot(DisplayedMember, ItemIndex, Error);
    if (!Command.TargetSlot.IsValid())
    {
        StatusText->SetText(Error);
        return;
    }
    ResetItemActions();
    Controller->RequestChangeEquipment(Command);
}

void UCharacterInventoryPanel::OpenItemMenu(int32 ItemIndex, FVector2D Position)
{
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || Controller->IsShopPurchasePending()
        || !GetVisibleItemIndices().Contains(ItemIndex) || !DisplayedMember.Items.IsValidIndex(ItemIndex)) return;
    SelectItem(ItemIndex);
    if (!bCanQuickEquip
        && !bCanChangeBagItems
        && !bCanSellItems) return;
    if (!ItemMenu)
    {
        UClass* MenuClass = LoadClass<UInventoryItemMenu>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_InventoryItemMenu.WBP_InventoryItemMenu_C"));
        if (MenuClass) ItemMenu = CreateWidget<UInventoryItemMenu>(GetOwningPlayer(), MenuClass);
        if (!ItemMenu)
        {
            UE_LOG(LogProjectA, Warning, TEXT("WBP_InventoryItemMenu를 불러올 수 없습니다."));
            return;
        }
        ItemMenu->OnSaleConfirmed.BindUObject(this, &UCharacterInventoryPanel::HandleSaleAction, FName(TEXT("MenuSale")));
        ItemMenu->OnBagChange.BindUObject(this, &UCharacterInventoryPanel::SubmitBagChange);
    }
    const bool bAllowed = !RunEquipmentRules::IsStartingOutfit(SelectedItem);
    const bool bManage = bAllowed && bCanChangeBagItems
        && (SelectedItem.GenerationVersion == 0 || SelectedItem.ItemInstanceId.IsValid());
    FText Error;
    const bool bEquip = bCanQuickEquip && RunEquipmentRules::FindQuickEquipSlot(DisplayedMember, ItemIndex, Error).IsValid();
    ItemMenu->OnEquip.BindUObject(this, &UCharacterInventoryPanel::QuickEquip, ItemIndex, DisplayedMember.CharacterId, DisplayedMember.Equipment.Revision);
    ItemMenu->Open(*this, Position, SelectedItem, RunItemPresentation::FindRarity(SelectedItem, DisplayedRarities), bEquip, bAllowed && bCanSellItems, bManage, Recipients);
}

void UCharacterInventoryPanel::SubmitBagChange(FGuid RecipientId)
{
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || Controller->IsShopPurchasePending()
        || !bCanChangeBagItems || (SelectedItem.GenerationVersion != 0 && !SelectedItem.ItemInstanceId.IsValid())
        || !GetVisibleItemIndices().Contains(SelectedItemIndex) || !DisplayedMember.Items.IsValidIndex(SelectedItemIndex)
        || DisplayedMember.Items[SelectedItemIndex].ItemInstanceId != SelectedItem.ItemInstanceId) return;
    FRunBagItemCommand Command;
    Command.CharacterId = DisplayedMember.CharacterId;
    Command.ExpectedRevision = DisplayedMember.Equipment.Revision;
    Command.ItemIndex = SelectedItemIndex;
    Command.ItemInstanceId = SelectedItem.ItemInstanceId;
    Command.RecipientId = RecipientId;
    Controller->RequestChangeBagItem(Command);
}

void UCharacterInventoryPanel::RefreshSelectedItem()
{
    for (int32 Index = 0; Index < ItemRows.Num(); ++Index) ItemRows[Index]->SetSelected(GetVisibleItemIndices()[Index] == SelectedItemIndex);
    const bool bHasItem = DisplayedMember.Items.IsValidIndex(SelectedItemIndex) && GetVisibleItemIndices().Contains(SelectedItemIndex);
    DetailsPanel->SetVisibility(bHasItem ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    SelectedItem = bHasItem ? DisplayedMember.Items[SelectedItemIndex] : FRunItemDefinition();
    DetailsSkills->ClearChildren();
    RefreshSaleControls();
    if (!bHasItem) return;
    RunItemPresentation::SetItemIcon(DetailsIcon, SelectedItem, RunItemPresentation::FindRarity(SelectedItem, DisplayedRarities));
    DetailsName->SetText(RunItemPresentation::Name(SelectedItem, DisplayedRarities));
    UDemonicUITheme::Get().StyleText(DetailsName, false, 20);
    if (const FRunWeaponRarityRule* Rarity = RunItemPresentation::FindRarity(SelectedItem, DisplayedRarities)) DetailsName->SetColorAndOpacity(Rarity->Color);
    FText CategoryLabel = Categories[0].Label;
    for (const FInventoryDisplayCategory& Category : Categories)
    {
        if (!Category.Query.IsEmpty() && Category.Query.Matches(SelectedItem.Tags))
        {
            CategoryLabel = Category.Label;
            break;
        }
    }
    DetailsSummary->SetText(FText::Format(NSLOCTEXT("Inventory", "ItemDetails", "{0} · 보관 1개\n카탈로그 기준 가격 {1}G"), CategoryLabel, FText::AsNumber(SelectedItem.Price)));
    const TArray<RunItemPresentation::FItemSkillDetails> SkillDetails = RunItemPresentation::SkillDetails(SelectedItem);
    if (!SkillDetails.IsEmpty())
    {
        AddText(DetailsSkills, FText::FromString(TEXT("액티브")), 16, 6.0f);
        for (const RunItemPresentation::FItemSkillDetails& Detail : SkillDetails)
        {
            AddText(DetailsSkills, Detail.Name, 16, 4.0f)->SetColorAndOpacity(Detail.Color);
            AddText(DetailsSkills, Detail.Stats, 14, 4.0f);
            AddText(DetailsSkills, Detail.Description, 14, 10.0f);
        }
    }
    const FRunEquipmentProfile* Profile = URunEquipmentCatalog::Get().ResolveProfile(SelectedItem);
    if (!Profile)
    {
        DetailsHint->SetText(RunItemPresentation::EquipmentDescription(SelectedItem));
        return;
    }
    const FText Equipment = RunItemPresentation::EquipmentDetails(SelectedItem);
    DetailsHint->SetText(DisplayedMember.CurrentHP == 0.0f ? FText::Format(FText::FromString(TEXT("{0}\n사망한 캐릭터는 장비를 변경할 수 없습니다.")), Equipment) : Equipment);
}

void UCharacterInventoryPanel::RefreshSaleControls()
{
    if (!SaleControls) return;
    const bool bHasItem = DisplayedMember.Items.IsValidIndex(SelectedItemIndex) && GetVisibleItemIndices().Contains(SelectedItemIndex);
    SaleControls->SetVisibility(bHasItem && bCanSellItems ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const bool bPending = Controller && Controller->IsShopPurchasePending();
    const int32 Price = bHasItem ? RunItemSaleRules::GetPrice(SelectedItem) : 0;
    const bool bStartingOutfit = bHasItem && RunEquipmentRules::IsStartingOutfit(SelectedItem);
    const bool bCanSell = bHasItem
        && bCanSellItems
        && !bStartingOutfit
        && !bPending
        && Price > 0
        && !RunEquipmentRules::IsItemEquipped(DisplayedMember, SelectedItemIndex);
    const FText Name = bHasItem ? RunItemPresentation::Name(SelectedItem, DisplayedRarities) : FText::GetEmpty();
    SaleSummary->SetText(bConfirmingSale ? FText::Format(NSLOCTEXT("InventorySale", "ConfirmSummary", "{0} · 판매가 {1}G"), Name, FText::AsNumber(Price)) : FText::Format(NSLOCTEXT("InventorySale", "Price", "판매가격 {0}G"), FText::AsNumber(Price)));
    SaleSummary->SetToolTipText(SaleSummary->GetText());
    FText Hint;
    if (bPending) Hint = FText::FromString(TEXT("처리 중인 거래가 끝날 때까지 기다려 주세요."));
    else if (bConfirmingSale) Hint = FText::FromString(TEXT("판매하면 되돌릴 수 없습니다."));
    else if (bStartingOutfit) Hint = FText::FromString(TEXT("시작 의상은 판매할 수 없습니다."));
    else if (Price <= 0) Hint = FText::FromString(TEXT("가격이 없는 아이템은 판매할 수 없습니다."));
    else if (!bCanSell) Hint = FText::FromString(TEXT("이 아이템은 지금 판매할 수 없습니다."));
    SaleHint->SetVisibility(Hint.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    SaleHint->SetText(Hint);
    SellButton->Configure(TEXT("Sell"), bConfirmingSale ? NSLOCTEXT("InventorySale", "Confirm", "판매 확정") : NSLOCTEXT("InventorySale", "Sell", "판매"));
    SellButton->SetIsEnabled(bCanSell);
    CancelSaleButton->Configure(TEXT("Cancel"), NSLOCTEXT("InventorySale", "Cancel", "취소"));
    CancelSaleButton->SetVisibility(bConfirmingSale ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    CancelSaleButton->SetIsEnabled(!bPending);
}

void UCharacterInventoryPanel::HandleSaleAction(FName ActionId)
{
    if (ActionId == TEXT("Cancel"))
    {
        ResetItemActions();
        RefreshSaleControls();
        return;
    }
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const bool bConfirmedInMenu = ActionId == TEXT("MenuSale");
    if ((ActionId != TEXT("Sell") && !bConfirmedInMenu)
        || !Controller || !bCanSellItems || Controller->IsShopPurchasePending()
        || !GetVisibleItemIndices().Contains(SelectedItemIndex) || !DisplayedMember.Items.IsValidIndex(SelectedItemIndex)
        || RunEquipmentRules::IsStartingOutfit(SelectedItem)
        || RunItemSaleRules::GetPrice(SelectedItem) <= 0 || RunEquipmentRules::IsItemEquipped(DisplayedMember, SelectedItemIndex)) return;
    if (!bConfirmingSale)
    {
        SaleCommand.CharacterId = DisplayedMember.CharacterId;
        SaleCommand.ItemIndex = SelectedItemIndex;
        SaleCommand.Asset = SelectedItem.Asset;
        SaleCommand.ItemInstanceId = SelectedItem.ItemInstanceId;
        SaleCommand.ExpectedEquipmentRevision = DisplayedMember.Equipment.Revision;
        SaleCommand.ExpectedShopRevision = DisplayedShopRevision;
        SaleCommand.EncounterId = DisplayedEncounterId;
        if (!bConfirmedInMenu)
        {
            bConfirmingSale = true;
            RefreshSaleControls();
            return;
        }
    }
    const FRunItemSaleCommand Command = SaleCommand;
    // Clear the selected copy before a synchronous result or replicated list can reuse its former index.
    // 동기 결과나 복제 목록이 이전 인덱스를 재사용하기 전에 선택한 사본을 비웁니다.
    ResetItemActions();
    bSuppressAutomaticSelection = true;
    SelectedItemIndex = INDEX_NONE;
    RefreshSelectedItem();
    Controller->RequestSellInventoryItem(Command);
}

bool UCharacterInventoryPanel::CanAcceptDrop(const UEquipmentDragDropOperation* Operation, FGameplayTag TargetSlot) const
{
    FText Error;
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    return FEquipmentDropRequest::CanDrop(Controller, DisplayedMember, bCanChangeEquipment && Controller && !Controller->IsShopPurchasePending(), Operation, FGameplayTag(), Error);
}

bool UCharacterInventoryPanel::HandleDrop(const UEquipmentDragDropOperation* Operation, FGameplayTag TargetSlot)
{
    FText Error;
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!FEquipmentDropRequest::Submit(Controller, DisplayedMember, bCanChangeEquipment && Controller && !Controller->IsShopPurchasePending(), Operation, FGameplayTag(), Error)) StatusText->SetText(Error);
    return Operation != nullptr;
}

bool UCharacterInventoryPanel::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& DragDropEvent, UDragDropOperation* Operation)
{
    const UEquipmentDragDropOperation* Drag = Cast<UEquipmentDragDropOperation>(Operation);
    return Drag && HandleDrop(Drag, FGameplayTag());
}
