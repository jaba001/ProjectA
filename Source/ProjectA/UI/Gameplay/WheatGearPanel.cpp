#include "UI/Gameplay/WheatGearPanel.h"

#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Controller/GameplayPlayerController.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunSkillDependencies.h"
#include "Input/Events.h"
#include "Profession/ProfessionBase.h"
#include "ProjectA.h"
#include "UI/Gameplay/EquipmentDragDropOperation.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Gameplay/WheatShopArt.h"

namespace
{
    void SetGearText(UTextBlock* Label, const FText& Value)
    {
        Label->SetText(Value);
        Label->SetToolTipText(Value);
    }

    FText GearSummary(const FRunItemDefinition& Item, bool bShowActions)
    {
        // Fit both equipped hands on one line. Each item's hover still exposes its complete action list.
        // 양손의 수치를 한 줄에 맞추고 전체 액티브 목록은 아이템 툴팁에서 보여 줍니다.
        FString Stats = RunItemPresentation::DesignStats(Item).ToString().Replace(TEXT("\n"), TEXT(" · "));
        Stats.ReplaceInline(TEXT("방어도"), TEXT("방어"));
        Stats.ReplaceInline(TEXT("일반 피해"), TEXT("일반"));
        Stats.ReplaceInline(TEXT("마법 피해"), TEXT("마법"));
        if (bShowActions)
        {
            const int32 Count = RunItemPresentation::SkillDetails(Item).Num();
            if (Count > 0) Stats += FString::Printf(TEXT("%s액티브 %d개"), Stats.IsEmpty() ? TEXT("") : TEXT(" · "), Count);
        }
        return FText::FromString(Stats);
    }

    void SetResource(UTextBlock* Label, UProgressBar* Bar, const TCHAR* Name, float Value, float Maximum)
    {
        FString Display = Value < 0.0f ? TEXT("—") : FText::AsNumber(Value).ToString();
        if (Maximum > 0.0f) Display += TEXT(" / ") + FText::AsNumber(Maximum).ToString();
        Label->SetText(FText::FromString(FString::Printf(TEXT("%s   %s"), Name, *Display)));
        Bar->SetPercent(Maximum > 0.0f ? FMath::Clamp(Value / Maximum, 0.0f, 1.0f) : 0.0f);
    }
}

void UWheatGearCell::InitializeSlotVisuals()
{
    if (!CellEdge || !CellIcon
        || !CellCaption)
    {
        UE_LOG(LogProjectA, Warning, TEXT("황금밀밭 장비 칸의 바인딩을 확인하세요. %s"), *GetNameSafe(GetClass()));
    }
}

void UWheatGearCell::RefreshSlotVisuals(const FRunItemDefinition* Item, FName EmptyIcon, const FText& SlotLabel, bool bSupported)
{
    if (!CellIcon || !CellCaption) return;
    IdleColor = FLinearColor::FromSRGBColor(FColor(82, 106, 96));
    if (!Item)
    {
        WheatShopArt::SetEmptyIcon(CellIcon, EmptyIcon);
        CellIcon->SetRenderOpacity(0.4f);
        CellCaption->SetText(SlotLabel);
        CellCaption->SetColorAndOpacity(FLinearColor::FromSRGBColor(FColor(189, 200, 182)));
        return;
    }

    CellIcon->SetRenderOpacity(bSupported ? 1.0f : 0.55f);
    const FRunWeaponRarityRule* Rarity = RunItemPresentation::FindRarity(*Item, DisplayedRarities);
    WheatShopArt::SetIcon(CellIcon, *Item, Rarity);
    const FLinearColor Color = Rarity ? Rarity->Color : FLinearColor::FromSRGBColor(FColor(251, 238, 208));
    IdleColor = FMath::Lerp(IdleColor, Color, 0.6f);
    CellCaption->SetColorAndOpacity(SlotLabel.IsEmpty() ? Color : FLinearColor::FromSRGBColor(FColor(251, 238, 208)));
    CellCaption->SetText(SlotLabel.IsEmpty() ? RunItemPresentation::BaseName(*Item) : SlotLabel);
}

void UWheatGearCell::UpdateSlotHighlight()
{
    if (!CellEdge) return;
    FLinearColor EdgeColor = bSelected || bListHovered ? FLinearColor::FromSRGBColor(FColor(255, 201, 84)) : IdleColor;
    if (bDropHighlighted) EdgeColor = FLinearColor::FromSRGBColor(bDropAccepted ? FColor(127, 237, 172) : FColor(252, 106, 77));
    CellEdge->SetBrushColor(EdgeColor);
}

void UWheatGearPanel::RefreshResources(const FGameplayViewState& View)
{
    const UProfessionBase* Profession = Member.bCreated ? UProfessionBase::FindProfession(Member.ClassId) : nullptr;
    const FText ClassLabel = Profession ? Profession->DisplayName : FText::FromName(Member.ClassId);
    FText NameLabel = Member.CharacterName.IsEmpty() ? ClassLabel : Member.CharacterName;
    if (!Member.bCreated) NameLabel = FText::FromString(TEXT("캐릭터 없음"));
    SetGearText(GearName, NameLabel);
    FText Occupation = !Member.bCreated || ClassLabel.EqualTo(NameLabel) ? FText::GetEmpty() : ClassLabel;
    const FRunShopBuyerView* Resource = View.ResourceViews.FindByPredicate([this](const FRunShopBuyerView& Entry) { return Entry.CharacterId == Member.CharacterId; });
    if (Resource && !Resource->CompanionStatus.IsEmpty())
    {
        Occupation = Occupation.IsEmpty() ? Resource->CompanionStatus : FText::Join(FText::FromString(TEXT(" · ")), Occupation, Resource->CompanionStatus);
    }
    SetGearText(GearClass, Occupation);
    if (GearClass) GearClass->SetToolTipText(Occupation);
    SetResource(HealthText, HealthBar, TEXT("HP"), Member.CurrentHP, Resource ? Resource->MaxHP : 0.0f);
    SetResource(ManaText, ManaBar, TEXT("MP"), Member.CurrentMP, Resource ? Resource->MaxMP : 0.0f);
}

void UWheatGearPanel::PreviewItem(const FRunItemDefinition* SelectedItem)
{
    const TArray<FGameplayTag> Tags = URunEquipmentCatalog::GetSlotTags();
    if (EquippedCells.IsEmpty() || Tags.Num() != EquippedCells.Num()) return;
    const FRunEquipmentProfile* Profile = SelectedItem ? URunEquipmentCatalog::Get().ResolveProfile(*SelectedItem) : nullptr;
    FGameplayTag Anchor;
    if (Profile)
    {
        for (FGameplayTag Tag : Tags)
        {
            Anchor = URunEquipmentCatalog::ResolveSlot(*Profile, Tag);
            if (Anchor.IsValid()) break;
        }
    }
    const FGameplayTagContainer Occupied = Profile && Anchor.IsValid() ? URunEquipmentCatalog::GetOccupiedSlots(*Profile, Anchor) : FGameplayTagContainer();
    for (int32 Index = 0; Index < Tags.Num(); ++Index) EquippedCells[Index]->SetSelected(Occupied.HasTagExact(Tags[Index]));
    TArray<FText> Names;
    TArray<FText> Stats;
    TArray<int32> Seen;
    // One two-handed item can cover two cells, but is only compared once.
    // 양손 아이템은 두 칸을 차지해도 한 번만 비교합니다.
    for (FGameplayTag SlotTag : Occupied)
    {
        const int32 Index = RunEquipmentRules::FindItemIndexAtSlot(Member, SlotTag);
        if (!Member.Items.IsValidIndex(Index) || Seen.Contains(Index)) continue;
        Seen.Add(Index);
        Names.Add(RunItemPresentation::BaseName(Member.Items[Index]));
        const FText Summary = GearSummary(Member.Items[Index], Occupied.Num() == 1);
        if (!Summary.IsEmpty()) Stats.Add(Summary);
    }
    const FText Separator = FText::FromString(TEXT(" · "));
    const bool bBothHands = Occupied.HasTagExact(URunEquipmentCatalog::GetWeaponSlot(0)) && Occupied.HasTagExact(URunEquipmentCatalog::GetWeaponSlot(1));
    const FText EquipmentLabel = bBothHands ? FText::FromString(TEXT("양손")) : Anchor.IsValid() ? RunItemPresentation::SlotName(Anchor) : FText::GetEmpty();
    SetGearText(CompareSlot, EquipmentLabel);
    SetGearText(CurrentName, Names.IsEmpty() ? FText::FromString(Anchor.IsValid() ? TEXT("미장착") : TEXT("—")) : FText::Join(Separator, Names));
    SetGearText(CurrentStats, FText::Join(Separator, Stats));
    SetGearText(OfferName, SelectedItem ? RunItemPresentation::BaseName(*SelectedItem) : FText::FromString(TEXT("상품을 선택하세요")));
    const FText Summary = SelectedItem ? GearSummary(*SelectedItem, true) : FText::GetEmpty();
    const FText Warning = SelectedItem && Anchor.IsValid() ? RunSkillDependencies::PreviewChange(Member, *SelectedItem, Anchor) : FText::GetEmpty();
    SetGearText(OfferStats, Warning.IsEmpty() ? Summary : FText::Format(FText::FromString(TEXT("{0} · {1}")), Warning, Summary));
}

void UWheatGearPanel::RefreshCell(UWheatGearCell* Cell, int32 ItemIndex, FGameplayTag SlotTag, FName EmptyIcon, const TArray<FRunWeaponRarityRule>& Rarities)
{
    Cell->CanAcceptDrop.BindUObject(this, &UWheatGearPanel::CanAcceptDrop);
    Cell->ReceiveDrop.BindUObject(this, &UWheatGearPanel::HandleDrop);
    const FRunItemDefinition* Item = Member.Items.IsValidIndex(ItemIndex) ? &Member.Items[ItemIndex] : nullptr;
    const FText Label = SlotTag.IsValid() ? RunItemPresentation::SlotName(SlotTag) : FText::GetEmpty();
    Cell->RefreshSlot(Member.CharacterId, Member.Equipment.Revision, ItemIndex, Item, SlotTag, EmptyIcon, Label, bCanChangeEquipment, Rarities);
}

void UWheatGearPanel::RefreshGear(const FGameplayViewState& View, FGuid CharacterId, const FRunItemDefinition* SelectedItem)
{
    EquippedCells = {MainHandCell, OffHandCell, HeadCell, HandsCell, FeetCell, BodyCell, AccessoryCell};
    const FName Icons[] = {TEXT("Weapon"), TEXT("Shield"), TEXT("Head"), TEXT("Hands"), TEXT("Feet"), TEXT("Body"), TEXT("Accessory")};
    const TArray<FGameplayTag> Tags = URunEquipmentCatalog::GetSlotTags();
    if (Tags.Num() != EquippedCells.Num()
        || EquippedCells.Num() != UE_ARRAY_COUNT(Icons)
        || !GearName || !GearClass || !GearHint
        || !HealthText || !ManaText || !HealthBar || !ManaBar
        || !BagScroll || !BagItems || !BagCount || !EmptyBag
        || !CompareSlot || !CurrentName || !CurrentStats || !OfferName || !OfferStats
        || EquippedCells.Contains(nullptr))
    {
        EquippedCells.Reset();
        UE_LOG(LogProjectA, Warning, TEXT("황금밀밭 장비 패널과 장비 칸 구성을 확인하세요. %s"), *GetNameSafe(GetClass()));
        return;
    }

    const FRunPartyMember* Character = View.FindCreatedMember(CharacterId);
    if (Member.CharacterId != CharacterId) BagScroll->ScrollToStart();
    Member = Character ? *Character : FRunPartyMember();
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    bCanChangeEquipment = Character && Controller
        && Controller->CanChangeEquipment(View, CharacterId);
    RefreshResources(View);
    FText Hint = FText::FromString(bCanChangeEquipment ? TEXT("가방과 장비 사이로 끌어 이동") : TEXT("장비 변경 불가"));
    if (Controller && Controller->IsEquipmentChangePending()) Hint = FText::FromString(TEXT("장비 변경 중"));
    else if (Controller && !Controller->GetEquipmentMessage().IsEmpty()) Hint = Controller->GetEquipmentMessage();
    SetGearText(GearHint, Hint);

    for (int32 Index = 0; Index < Tags.Num(); ++Index)
    {
        RefreshCell(EquippedCells[Index], RunEquipmentRules::FindItemIndexAtSlot(Member, Tags[Index]), Tags[Index], Icons[Index], View.ItemRarities);
    }
    PreviewItem(SelectedItem);

    // Keep existing bag cells while inspecting other offers so a scroll position or drag source survives.
    // 다른 상품을 살펴볼 때 가방 칸을 재사용하여 스크롤 위치와 드래그 원본을 유지합니다.
    int32 Count = 0;
    for (int32 Index = 0; Index < Member.Items.Num(); ++Index)
    {
        if (RunEquipmentRules::IsItemEquipped(Member, Index)) continue;
        UWheatGearCell* Cell = Cast<UWheatGearCell>(BagItems->GetChildAt(Count));
        if (!Cell)
        {
            Cell = CreateWidget<UWheatGearCell>(GetOwningPlayer(), MainHandCell->GetClass());
            if (!Cell)
            {
                UE_LOG(LogProjectA, Warning, TEXT("황금밀밭 가방 칸을 불러올 수 없습니다."));
                return;
            }
            BagItems->AddChildToWrapBox(Cell);
        }
        RefreshCell(Cell, Index, FGameplayTag(), NAME_None, View.ItemRarities);
        ++Count;
    }
    for (const FText& Cargo : RunItemPresentation::Cargo(View, Member))
    {
        UWheatGearCell* Cell = Cast<UWheatGearCell>(BagItems->GetChildAt(Count));
        if (!Cell)
        {
            Cell = CreateWidget<UWheatGearCell>(GetOwningPlayer(), MainHandCell->GetClass());
            if (!Cell) return;
            BagItems->AddChildToWrapBox(Cell);
        }
        Cell->CanAcceptDrop.Unbind();
        Cell->ReceiveDrop.Unbind();
        Cell->RefreshSlot(Member.CharacterId, Member.Equipment.Revision, INDEX_NONE, nullptr, {}, NAME_None, Cargo, false);
        Cell->SetToolTipText(Cargo);
        ++Count;
    }
    while (BagItems->GetChildrenCount() > Count) BagItems->RemoveChildAt(BagItems->GetChildrenCount() - 1);
    EmptyBag->SetVisibility(Count ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    BagCount->SetText(FText::Format(FText::FromString(TEXT("보관 장비 {0}개")), FText::AsNumber(Count)));
}

bool UWheatGearPanel::CanAcceptDrop(const UEquipmentDragDropOperation* Operation, FGameplayTag TargetSlot) const
{
    FText Error;
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const bool bAllowed = bCanChangeEquipment && Controller
        && !Controller->IsShopPurchasePending();
    return FEquipmentDropRequest::CanDrop(Controller, Member, bAllowed, Operation, TargetSlot, Error);
}

bool UWheatGearPanel::HandleDrop(const UEquipmentDragDropOperation* Operation, FGameplayTag TargetSlot)
{
    FText Error;
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const bool bAllowed = bCanChangeEquipment && Controller
        && !Controller->IsShopPurchasePending();
    if (!FEquipmentDropRequest::Submit(Controller, Member, bAllowed, Operation, TargetSlot, Error)) SetGearText(GearHint, Error);
    return Operation != nullptr;
}

bool UWheatGearPanel::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& DragDropEvent, UDragDropOperation* Operation)
{
    if (!BagScroll || !BagScroll->GetCachedGeometry().IsUnderLocation(DragDropEvent.GetScreenSpacePosition())) return false;
    const UEquipmentDragDropOperation* Drag = Cast<UEquipmentDragDropOperation>(Operation);
    return Drag && HandleDrop(Drag, FGameplayTag());
}
