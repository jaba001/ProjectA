#include "UI/Gameplay/CharacterEquipmentPanel.h"
#include "UI/Theme/ProjectATextBlock.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Controller/GameplayPlayerController.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemAiRules.h"
#include "ProjectA.h"
#include "UI/Gameplay/InventoryItemMenu.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "UI/Gameplay/EquipmentDragDropOperation.h"
#include "UI/Gameplay/EquipmentItemSlotWidget.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Theme/DemonicUITheme.h"

UTextBlock* UCharacterEquipmentPanel::AddText(UVerticalBox* Parent, const FText& Text, int32 FontSize, float BottomPadding)
{
    UTextBlock* Label = WidgetTree->ConstructWidget<UProjectATextBlock>();
    Label->SetText(Text);
    Label->SetAutoWrapText(true);
    UDemonicUITheme::Get().StyleText(Label, FontSize >= 22, FontSize);
    Parent->AddChildToVerticalBox(Label)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, BottomPadding));
    return Label;
}

void UCharacterEquipmentPanel::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("EquipmentPanel"));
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
    Title->SetText(NSLOCTEXT("Equipment", "Title", "현재 장비"));
    Title->SetJustification(ETextJustify::Center);
    Theme.StyleText(Title, true, 26);
    Header->SetContent(Title);
    CharacterText = AddText(Content, FText::GetEmpty(), 20, 6.0f);
    CharacterText->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
    StatusText = AddText(Content, FText::GetEmpty(), 15, 4.0f);
    Theme.AddDivider(WidgetTree, Content);

    UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
    Scroll->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
    Content->AddChildToVerticalBox(Scroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    UVerticalBox* EquipmentContent = WidgetTree->ConstructWidget<UVerticalBox>();
    Scroll->AddChild(EquipmentContent);
    UOverlay* EquipmentLayout = WidgetTree->ConstructWidget<UOverlay>();
    EquipmentContent->AddChildToVerticalBox(EquipmentLayout)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
    USizeBox* BackdropSize = WidgetTree->ConstructWidget<USizeBox>();
    BackdropSize->SetWidthOverride(240.0f);
    BackdropSize->SetHeightOverride(240.0f);
    UOverlaySlot* BackdropSlot = EquipmentLayout->AddChildToOverlay(BackdropSize);
    BackdropSlot->SetHorizontalAlignment(HAlign_Center);
    BackdropSlot->SetVerticalAlignment(VAlign_Center);
    UScaleBox* BackdropScale = WidgetTree->ConstructWidget<UScaleBox>();
    BackdropScale->SetStretch(EStretch::ScaleToFit);
    BackdropSize->SetContent(BackdropScale);
    UImage* Backdrop = WidgetTree->ConstructWidget<UImage>();
    Theme.SetEquipmentBackdrop(Backdrop);
    Backdrop->SetRenderOpacity(0.22f);
    BackdropScale->SetContent(Backdrop);
    EquipmentSlots = WidgetTree->ConstructWidget<UUniformGridPanel>();
    EquipmentSlots->SetSlotPadding(FMargin(3.0f, 5.0f));
    UOverlaySlot* EquipmentSlot = EquipmentLayout->AddChildToOverlay(EquipmentSlots);
    EquipmentSlot->SetHorizontalAlignment(HAlign_Fill);
    EquipmentSlot->SetVerticalAlignment(VAlign_Fill);

    const TArray<FGameplayTag> Tags = URunEquipmentCatalog::GetSlotTags();
    // Slot labels come from RunItemPresentation so every panel names a slot the same way.
    // 모든 화면이 같은 슬롯 이름을 쓰도록 슬롯 라벨은 RunItemPresentation에서 가져옵니다.
    AddEquipmentSlot(Tags[0], TEXT("Weapon"), RunItemPresentation::SlotName(Tags[0]), 0, 0);
    AddEquipmentSlot(Tags[2], TEXT("Head"), RunItemPresentation::SlotName(Tags[2]), 0, 1);
    AddEquipmentSlot(Tags[1], TEXT("Weapon"), RunItemPresentation::SlotName(Tags[1]), 0, 2);
    AddEquipmentSlot(Tags[3], TEXT("Hands"), RunItemPresentation::SlotName(Tags[3]), 1, 0);
    AddEquipmentSlot(Tags[5], TEXT("Body"), RunItemPresentation::SlotName(Tags[5]), 1, 1);
    AddEquipmentSlot(Tags[6], TEXT("Accessory"), RunItemPresentation::SlotName(Tags[6]), 1, 2);
    AddEquipmentSlot(Tags[4], TEXT("Feet"), RunItemPresentation::SlotName(Tags[4]), 2, 1);
    HintText = AddText(EquipmentContent, FText::GetEmpty(), 15, 8.0f);
    Theme.ApplyControls(WidgetTree);
}

void UCharacterEquipmentPanel::AddEquipmentSlot(FGameplayTag SlotTag, FName SlotId, const FText& Label, int32 Row, int32 Column)
{
    UEquipmentItemSlotWidget* EquipmentWidget = CreateWidget<UEquipmentItemSlotWidget>(GetOwningPlayer());
    EquipmentWidget->CanAcceptDrop.BindUObject(this, &UCharacterEquipmentPanel::CanAcceptDrop);
    EquipmentWidget->ReceiveDrop.BindUObject(this, &UCharacterEquipmentPanel::HandleDrop);
    if (SlotId == TEXT("Head")) EquipmentWidget->ItemMenuRequested.BindUObject(this, &UCharacterEquipmentPanel::OpenTacticMenu);
    EquipmentWidget->RefreshSlot(FGuid(), 0, INDEX_NONE, nullptr, SlotTag, SlotId, Label, false);
    UUniformGridSlot* GridSlot = EquipmentSlots->AddChildToUniformGrid(EquipmentWidget, Row, Column);
    GridSlot->SetHorizontalAlignment(HAlign_Fill);
    GridSlot->SetVerticalAlignment(VAlign_Top);
    SlotWidgets.Add(EquipmentWidget);
    SlotTags.Add(SlotTag);
    SlotIcons.Add(SlotId);
    SlotLabels.Add(Label);
}

void UCharacterEquipmentPanel::RefreshEquipment(const FGameplayViewState& View, FGuid CharacterId)
{
    if (!CharacterText || !StatusText || !EquipmentSlots) return;
    const FRunPartyMember* Member = View.FindCreatedMember(CharacterId);
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (TacticMenu && (!Member || Member->CharacterId != DisplayedMember.CharacterId
        || DisplayedMember.Equipment.Revision != Member->Equipment.Revision)) TacticMenu->Close();
    DisplayedMember = Member ? *Member : FRunPartyMember();
    bCanChangeEquipment = Member && Controller && Controller->CanChangeEquipment(View, CharacterId);
    for (int32 Index = 0; Index < SlotWidgets.Num(); ++Index)
    {
        const int32 ItemIndex = Member ? RunEquipmentRules::FindItemIndexAtSlot(*Member, SlotTags[Index]) : INDEX_NONE;
        const FRunItemDefinition* Item = Member && Member->Items.IsValidIndex(ItemIndex) ? &Member->Items[ItemIndex] : nullptr;
        SlotWidgets[Index]->RefreshSlot(CharacterId, DisplayedMember.Equipment.Revision, ItemIndex, Item, SlotTags[Index], SlotIcons[Index], SlotLabels[Index], bCanChangeEquipment, View.ItemRarities);
    }
    if (!Member) HintText->SetText(FText::FromString(TEXT("직접 조작할 캐릭터가 생기면 장비를 확인할 수 있습니다.")));
    else if (Member->CurrentHP == 0.f) HintText->SetText(FText::FromString(TEXT("사망한 캐릭터는 장비를 변경할 수 없습니다.")));
    else if (bCanChangeEquipment) HintText->SetText(FText::FromString(TEXT("장비 칸에 끌어 놓으면 착용하고 가방으로 옮기면 해제합니다.")));
    else HintText->SetText(FText::FromString(TEXT("마을에서 장비를 변경할 수 있습니다.")));
    if (Controller && Controller->IsEquipmentChangePending()) HintText->SetText(NSLOCTEXT("Equipment", "Pending", "장비 변경을 저장하고 있습니다."));
    else if (Controller && !Controller->GetEquipmentMessage().IsEmpty()) HintText->SetText(Controller->GetEquipmentMessage());
    if (bCanChangeEquipment && RunItemAiRules::CanAssignAlly(DisplayedMember))
    {
        const FRunPartyMember* Target = View.FindCreatedMember(DisplayedMember.Equipment.TacticAllyId);
        const FText Name = Target && Target->CurrentHP > 0.f ? Target->CharacterName : FText::FromString(TEXT("자동"));
        HintText->SetText(FText::Format(FText::FromString(TEXT("{0}\n투구 우클릭 · 전술 대상  {1}")), HintText->GetText(), Name));
    }
    else if (TacticMenu) TacticMenu->Close();
    EquipmentSlots->SetRenderOpacity(Member ? 1.0f : 0.4f);
    if (!Member)
    {
        CharacterText->SetText(NSLOCTEXT("Equipment", "NoCharacter", "직접 조작 캐릭터가 없습니다."));
        StatusText->SetText(NSLOCTEXT("Equipment", "NoEquipment", "표시할 캐릭터 장비가 없습니다."));
        return;
    }

    TSet<int32> EquippedItems;
    TArray<FText> Weapons;
    float Reduction = RunTownEffects::Combine(Member->TownGrowth.Effects).Armor;
    for (const FRunEquipmentSlot& EquippedSlot : Member->Equipment.Slots)
    {
        if (!Member->Items.IsValidIndex(EquippedSlot.ItemIndex) || EquippedItems.Contains(EquippedSlot.ItemIndex)) continue;
        EquippedItems.Add(EquippedSlot.ItemIndex);
        const FRunItemDefinition& Item = Member->Items[EquippedSlot.ItemIndex];
        Reduction += Item.Armor;
        if (!EquipmentCombatRules::IsDamageWeapon(Item.Tags)) continue;
        if (Item.WeaponDamage > 0.f) Weapons.Add(FText::Format(FText::FromString(TEXT("일반 {0}")), FText::AsNumber(Item.WeaponDamage)));
        if (Item.MagicDamage > 0.f) Weapons.Add(FText::Format(FText::FromString(TEXT("마법 {0}")), FText::AsNumber(Item.MagicDamage)));
    }
    const FText Damage = Weapons.IsEmpty() ? FText::FromString(TEXT("없음")) : FText::Join(FText::FromString(TEXT(" / ")), Weapons);
    CharacterText->SetText(FText::Format(FText::FromString(TEXT("무기 피해  {0}")), Damage));
    const FText Armor = FText::AsNumber(FMath::RoundToInt(Reduction));
    if (!Member->Equipment.bHasLoadout) StatusText->SetText(FText::FromString(TEXT("장비 정보 없음")));
    else if (Member->CurrentHP == 0.f) StatusText->SetText(FText::FromString(TEXT("사망 · 보관 정보 보기")));
    else StatusText->SetText(FText::Format(FText::FromString(TEXT("방어도 {0}   ·   착용 장비 {1}개")), Armor, FText::AsNumber(EquippedItems.Num())));
}

void UCharacterEquipmentPanel::OpenTacticMenu(int32 ItemIndex, FVector2D Position)
{
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || !bCanChangeEquipment
        || !DisplayedMember.Items.IsValidIndex(ItemIndex) || !RunItemAiRules::CanAssignAlly(DisplayedMember)) return;
    const FGameplayViewState View = Controller->GetCurrentViewState();
    if (!Controller->CanChangeEquipment(View, DisplayedMember.CharacterId)) return;
    if (!TacticMenu)
    {
        UClass* MenuClass = LoadClass<UInventoryItemMenu>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_InventoryItemMenu.WBP_InventoryItemMenu_C"));
        if (MenuClass) TacticMenu = CreateWidget<UInventoryItemMenu>(Controller, MenuClass);
        if (!TacticMenu)
        {
            UE_LOG(LogProjectA, Warning, TEXT("전술 대상 메뉴를 불러올 수 없습니다."));
            return;
        }
        TacticMenu->OnEquip.BindUObject(this, &UCharacterEquipmentPanel::SubmitTactic, FGuid());
        TacticMenu->OnBagChange.BindUObject(this, &UCharacterEquipmentPanel::SubmitTactic);
    }
    TArray<FInventoryRecipient> Targets;
    for (const FRunPartyMember& Ally : View.PartyMembers)
    {
        if (!Ally.bCreated || Ally.CurrentHP <= 0.f
            || Ally.CharacterId == DisplayedMember.CharacterId) continue;
        const FText Label = FText::Format(FText::FromString(TEXT("[{0}] {1}")), FText::AsNumber(Ally.SlotIndex + 1), Ally.CharacterName);
        Targets.Add(FInventoryRecipient{Ally.CharacterId, Label});
    }
    const FRunItemDefinition& Helmet = DisplayedMember.Items[ItemIndex];
    TacticMenu->Open(*this, Position, Helmet, RunItemPresentation::FindRarity(Helmet, View.ItemRarities), false, false, false, Targets);
    TacticMenu->ShowTacticTargets();
}

void UCharacterEquipmentPanel::SubmitTactic(FGuid AllyId)
{
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || !bCanChangeEquipment) return;
    FRunTacticAllyCommand Command;
    Command.CharacterId = DisplayedMember.CharacterId;
    Command.AllyId = AllyId;
    Command.ExpectedRevision = DisplayedMember.Equipment.Revision;
    Controller->RequestTacticAlly(Command);
}

bool UCharacterEquipmentPanel::CanAcceptDrop(const UEquipmentDragDropOperation* Operation, FGameplayTag TargetSlot) const
{
    FText Error;
    return FEquipmentDropRequest::CanDrop(GetOwningPlayer<AGameplayPlayerController>(), DisplayedMember, bCanChangeEquipment, Operation, TargetSlot, Error);
}

bool UCharacterEquipmentPanel::HandleDrop(const UEquipmentDragDropOperation* Operation, FGameplayTag TargetSlot)
{
    FText Error;
    if (!FEquipmentDropRequest::Submit(GetOwningPlayer<AGameplayPlayerController>(), DisplayedMember, bCanChangeEquipment, Operation, TargetSlot, Error)) HintText->SetText(Error);
    return Operation != nullptr;
}
