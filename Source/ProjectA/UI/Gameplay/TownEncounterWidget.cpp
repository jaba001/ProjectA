#include "UI/Gameplay/TownEncounterWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Controller/GameplayPlayerController.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunTownEncounters.h"
#include "ProjectA.h"
#include "UI/Gameplay/GoldInterestTooltipWidget.h"
#include "UI/Gameplay/TownEncounterOption.h"
#include "UI/Theme/DemonicUITheme.h"

using namespace RunTownEncounters;

namespace
{
    FText Compare(const TCHAR* Name, float Before, float After)
    {
        const FNumberFormattingOptions Format = FNumberFormattingOptions().SetMaximumFractionalDigits(0);
        const FText Old = FText::AsNumber(Before, &Format);
        const FText New = FText::AsNumber(After, &Format);
        if (Old.EqualTo(New)) return FText::Format(FText::FromString(TEXT("{0}  {1}")), FText::FromString(Name), Old);
        return FText::Format(FText::FromString(TEXT("{0}  {1}  →  {2}")), FText::FromString(Name), Old, New);
    }

    const FRunShopBuyerView* FindResources(const FGameplayViewState& View, FGuid Id)
    {
        return View.ResourceViews.FindByPredicate([Id](const FRunShopBuyerView& Entry) { return Entry.CharacterId == Id; });
    }
}

UTownEncounterWidget::UTownEncounterWidget()
{
    OptionClass = TSoftClassPtr<UTownEncounterOption>(FSoftObjectPath(TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_TownEncounterOption.WBP_TownEncounterOption_C")));
}

void UTownEncounterWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.ApplyControls(WidgetTree);
    Theme.StylePanel(EncounterPanel);
    Theme.StyleInset(GuestPanel);
    Theme.StyleSlot(DicePanel, true);
    Theme.StyleButton(Button_Use, true);
    Button_Use->OnClicked.AddUniqueDynamic(this, &UTownEncounterWidget::Use);
    Button_Leave->OnClicked.AddUniqueDynamic(this, &UTownEncounterWidget::Leave);
    Button_WagerLess->OnClicked.AddUniqueDynamic(this, &UTownEncounterWidget::WagerLess);
    Button_WagerMore->OnClicked.AddUniqueDynamic(this, &UTownEncounterWidget::WagerMore);
    Button_WagerMinimum->OnClicked.AddUniqueDynamic(this, &UTownEncounterWidget::WagerMinimum);
    Button_WagerHalf->OnClicked.AddUniqueDynamic(this, &UTownEncounterWidget::WagerHalf);
    Button_WagerAll->OnClicked.AddUniqueDynamic(this, &UTownEncounterWidget::WagerAll);
}

void UTownEncounterWidget::NativeOnActivated()
{
    // CommonUI can reuse this widget for the next town, so every visit starts without a selection.
    // 다음 마을에서 같은 위젯을 재사용할 수 있어 방문할 때마다 선택을 비우고 시작합니다.
    TownTag = FGameplayTag();
    SelectedOption = NAME_None;
    SelectedTarget.Invalidate();
    SelectedPartner.Invalidate();
    Wager = 1;
    bConfirming = false;
    Super::NativeOnActivated();
}

UWidget* UTownEncounterWidget::NativeGetDesiredFocusTarget() const
{
    return Button_Leave;
}

void UTownEncounterWidget::Refresh()
{
    if (const auto* Controller = GetOwningPlayer<AGameplayPlayerController>()) RefreshService(Controller->GetCurrentViewState());
}

void UTownEncounterWidget::RefreshService(const FGameplayViewState& View)
{
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const FGuid Id = Controller ? Controller->GetInventoryCharacterId(View) : FGuid();
    const FRunPartyMember* Guest = View.FindCreatedMember(Id);
    const FRunShopBuyerView* Resources = FindResources(View, Id);
    const FEncounter* Encounter = Find(View.EncounterProgress.TownTag);
    if (!Guest || !Resources
        || !Encounter)
    {
        DeactivateWidget();
        return;
    }
    if (TownTag != Encounter->TownTag)
    {
        TownTag = Encounter->TownTag;
        if (Encounter->Mode == EMode::Choose && Encounter->Options.Num() == 1) SelectedOption = Encounter->Options[0].Id;
    }
    const bool bWaiting = Controller->IsTownServicePending();
    const bool bUsesLeft = Resources->EncounterUses < Encounter->Uses;
    const bool bCanUse = Controller->CanChangeEquipment(View, Id) && bUsesLeft;
    if (DisplayedUses != Resources->EncounterUses) bConfirming = false;
    DisplayedUses = Resources->EncounterUses;
    Balanced = Guest->Gold;
    Wager = FMath::Clamp(Wager, 1, FMath::Max(1, Balanced));

    EncounterTitle->SetText(Encounter->Name);
    EncounterGuide->SetText(Encounter->Guide);
    Balance->SetText(FText::Format(FText::FromString(TEXT("보유 골드  {0}G")), FText::AsNumber(Guest->Gold)));
    UGoldInterestTooltipWidget::Refresh(Balance, View, Guest);
    UsesText->SetText(FText::Format(FText::FromString(TEXT("남은 횟수  {0} / {1}")), Encounter->Uses - Resources->EncounterUses, Encounter->Uses));

    if (!Encounter->bPartyTarget) SelectedTarget = Id;
    const FRunPartyMember* Target = View.FindCreatedMember(SelectedTarget);
    const FOption* Option = Encounter->FindOption(SelectedOption);
    const auto Owns = [](const FRunPartyMember& Member, const FOption& Entry) { return Entry.Effect.IsValid() && Member.TownGrowth.Effects.HasTagExact(Entry.Effect); };
    int32 Rows = 0;
    const bool bSingle = Encounter->Mode == EMode::Choose && Encounter->Options.Num() == 1;
    for (const FOption& Entry : Encounter->Options)
    {
        UTownEncounterOption* Row = GetRow(Rows++);
        if (!Row) return;
        const bool bDraw = Encounter->Mode == EMode::Draw;
        const bool bOwned = !Encounter->bPartyTarget && Owns(*Guest, Entry);
        const FNumberFormattingOptions Percent = FNumberFormattingOptions().SetMaximumFractionalDigits(1);
        FText Note;
        if (bOwned) Note = FText::FromString(TEXT("보유 중"));
        else if (bDraw) Note = FText::AsPercent(Encounter->GetChance(Entry), &Percent);
        const bool bSelected = bDraw ? Resources->Encounter.LastOption == Entry.Id : SelectedOption == Entry.Id;
        // A single choice shows its long text wrapped beside the stats instead of shrinking into the row.
        // 선택지가 하나면 긴 설명을 줄에 욱여넣지 않고 능력치 옆에 여러 줄로 보여 줍니다.
        Row->Show(Entry.Name, bSingle ? FText::GetEmpty() : Entry.Description, Note, bSelected, !bDraw && !bOwned && bCanUse);
        Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickOption, Entry.Id);
    }
    if (Encounter->bPartyTarget)
    {
        for (const FRunPartyMember& Member : View.PartyMembers)
        {
            const FRunShopBuyerView* Stats = Member.bCreated ? FindResources(View, Member.CharacterId) : nullptr;
            if (!Stats || Member.OwnerAccountId != Guest->OwnerAccountId) continue;
            UTownEncounterOption* Row = GetRow(Rows++);
            if (!Row) return;
            const bool bOwned = Option && Owns(Member, *Option);
            const bool bAlive = Member.CurrentHP > 0.f;
            const FText Note = bOwned ? FText::FromString(TEXT("보유 중")) : bAlive ? FText::GetEmpty() : FText::FromString(TEXT("쓰러짐"));
            const FText Health = FText::Format(FText::FromString(TEXT("HP {0} / {1}")), FText::AsNumber(FMath::RoundToInt32(Member.CurrentHP)), FText::AsNumber(FMath::RoundToInt32(Stats->MaxHP)));
            Row->Show(Member.CharacterName, Health, Note, SelectedTarget == Member.CharacterId || SelectedPartner == Member.CharacterId, bAlive && !bOwned && bCanUse);
            Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickTarget, Member.CharacterId);
        }
    }
    for (int32 Index = Rows; Index < OptionList->GetChildrenCount(); ++Index) OptionList->GetChildAt(Index)->SetVisibility(ESlateVisibility::Collapsed);

    RefreshStats(View, Target ? *Target : *Guest, bUsesLeft && Target ? Option : nullptr, bSingle ? Encounter->Options[0].Description : FText::GetEmpty());
    const bool bWager = Encounter->Mode == EMode::Wager;
    WagerPanel->SetVisibility(bWager ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    WagerAmount->SetText(FText::Format(FText::FromString(TEXT("{0}G")), FText::AsNumber(Wager)));
    const bool bCanWager = bCanUse && !bWaiting && Balanced > 0;
    for (UButton* Button : {Button_WagerLess.Get(), Button_WagerMinimum.Get()}) Button->SetIsEnabled(bCanWager && Wager > 1);
    for (UButton* Button : {Button_WagerMore.Get(), Button_WagerAll.Get()}) Button->SetIsEnabled(bCanWager && Wager < Balanced);
    Button_WagerHalf->SetIsEnabled(bCanWager);

    const FRunTownEncounterGuest& Last = Resources->Encounter;
    DicePanel->SetVisibility(bWager && Last.LastRoll > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    DiceFace->SetText(FText::AsNumber(Last.LastRoll));
    EncounterResult->SetText(Last.Uses > 0 ? DescribeResult(*Encounter, Last) : FText::GetEmpty());

    FText Status;
    if (bWaiting) Status = FText::FromString(TEXT("진행 중입니다."));
    else if (!bUsesLeft) Status = FText::FromString(TEXT("이 마을에서는 모두 이용했습니다."));
    else if (!bCanUse) Status = FText::FromString(TEXT("지금은 이용할 수 없습니다."));
    else if (bWager && Balanced < 1) Status = FText::FromString(TEXT("걸 골드가 없습니다."));
    else if (Encounter->Mode != EMode::Draw && !Option) Status = FText::FromString(bWager ? TEXT("홀이나 짝을 고르세요.") : TEXT("하나를 고르세요."));
    else if (Encounter->bPairTarget && !SelectedPartner.IsValid()) Status = FText::FromString(TEXT("이을 두 명을 고르세요."));
    else if (!Target) Status = FText::FromString(TEXT("효과를 받을 캐릭터를 고르세요."));
    else if (Option && Option->Effect.IsValid()
        && RunTownEffects::Find(Option->Effect)->bOnePerParty
        && View.PartyMembers.ContainsByPredicate([&](const FRunPartyMember& Member) { return Owns(Member, *Option); })) Status = FText::FromString(TEXT("파티에 이미 이 효과를 가진 캐릭터가 있습니다."));
    else if (Option && Owns(*Target, *Option)) Status = FText::FromString(TEXT("이미 가진 효과입니다."));
    const bool bReady = Status.IsEmpty();
    bConfirming &= bReady;
    if (bConfirming) Status = Encounter->ConfirmLabel;
    EncounterStatus->SetText(Status);
    UseLabel->SetText(bConfirming ? FText::FromString(TEXT("확인")) : Encounter->ActionLabel);
    Button_Use->SetIsEnabled(bReady);
}

UTownEncounterOption* UTownEncounterWidget::GetRow(int32 Index)
{
    if (Index < OptionList->GetChildrenCount())
    {
        OptionList->GetChildAt(Index)->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        return CastChecked<UTownEncounterOption>(OptionList->GetChildAt(Index));
    }
    UClass* Class = OptionClass.LoadSynchronous();
    UTownEncounterOption* Row = Class ? CreateWidget<UTownEncounterOption>(this, Class) : nullptr;
    if (!Row)
    {
        UE_LOG(LogProjectA, Warning, TEXT("마을 인카운터의 항목 위젯을 불러오지 못했습니다."));
        return nullptr;
    }
    OptionList->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
    return Row;
}

void UTownEncounterWidget::RefreshStats(const FGameplayViewState& View, const FRunPartyMember& Target, const FOption* Option, const FText& Detail)
{
    GuestName->SetText(Target.CharacterName);
    const FText Effects = RunTownEffects::DescribeTransformations(Target.TownGrowth.Effects);
    TArray<FText> Lines;
    if (!Detail.IsEmpty()) Lines.Add(FText::FromString(Detail.ToString().Replace(TEXT(" / 대가: "), TEXT("\n대가: "))));
    if (!Effects.IsEmpty()) Lines.Add(FText::Format(FText::FromString(TEXT("현재 변화  {0}")), Effects));
    StatEffects->SetText(FText::Join(FText::FromString(TEXT("\n")), Lines));
    const FRunShopBuyerView* Resources = FindResources(View, Target.CharacterId);
    const FRunPartyPortraitView* Profile = View.FindPartyPortrait(Target.CharacterId);
    if (!Resources || !Profile) return;
    const FStats Before{Target.CurrentHP, Resources->MaxHP, Resources->MaxMP, Profile->Strength, Profile->Agility, Profile->Intelligence};
    const FStats After = Option ? Preview(Target, *Option, Before) : Before;
    StatHealth->SetText(Compare(TEXT("최대 HP"), Before.MaxHP, After.MaxHP));
    StatMana->SetText(Compare(TEXT("최대 MP"), Before.MaxMP, After.MaxMP));
    StatStrength->SetText(Compare(TEXT("힘"), Before.Strength, After.Strength));
    StatAgility->SetText(Compare(TEXT("민첩"), Before.Agility, After.Agility));
    StatIntelligence->SetText(Compare(TEXT("지능"), Before.Intelligence, After.Intelligence));
}

FText UTownEncounterWidget::DescribeResult(const FEncounter& Encounter, const FRunTownEncounterGuest& Guest) const
{
    const FOption* Option = Encounter.FindOption(Guest.LastOption);
    if (!Option) return FText::GetEmpty();
    if (Encounter.Mode == EMode::Wager)
    {
        const FText Format = FText::FromString(Guest.LastGold > 0 ? TEXT("{0}이(가) 맞았습니다  ·  +{1}G") : TEXT("{0}이(가) 틀렸습니다  ·  -{1}G"));
        return FText::Format(Format, Option->Name, FMath::Abs(Guest.LastGold));
    }
    if (!Guest.LastItem.IsEmpty()) return FText::Format(FText::FromString(TEXT("{0}  ·  {1} 획득")), Option->Name, Guest.LastItem);
    if (Guest.LastGold > 0) return FText::Format(FText::FromString(TEXT("{0}  ·  +{1}G")), Option->Name, Guest.LastGold);
    return FText::Format(FText::FromString(TEXT("{0}  ·  {1}")), Option->Name, Option->Description);
}

void UTownEncounterWidget::PickOption(FName Id)
{
    SelectedOption = Id;
    bConfirming = false;
    Refresh();
}

void UTownEncounterWidget::PickTarget(FGuid Id)
{
    const FEncounter* Encounter = Find(TownTag);
    if (Encounter && Encounter->bPairTarget && SelectedTarget.IsValid())
    {
        // Picking a chosen character again drops it; the first pick stays when a third is chosen.
        // 고른 캐릭터를 다시 누르면 빼고, 셋째를 누르면 첫 번째는 두고 두 번째만 바꿉니다.
        if (Id == SelectedTarget) SelectedTarget = SelectedPartner;
        SelectedPartner = Id == SelectedTarget || Id == SelectedPartner ? FGuid() : Id;
    }
    else SelectedTarget = Id;
    bConfirming = false;
    Refresh();
}

void UTownEncounterWidget::SetWager(int32 Amount)
{
    Wager = FMath::Clamp(Amount, 1, FMath::Max(1, Balanced));
    bConfirming = false;
    Refresh();
}

void UTownEncounterWidget::WagerLess()
{
    SetWager(Wager - 1);
}

void UTownEncounterWidget::WagerMore()
{
    if (Wager < Balanced) SetWager(Wager + 1);
}

void UTownEncounterWidget::WagerMinimum()
{
    SetWager(1);
}

void UTownEncounterWidget::WagerHalf()
{
    SetWager(Balanced / 2);
}

void UTownEncounterWidget::WagerAll()
{
    SetWager(Balanced);
}

void UTownEncounterWidget::Use()
{
    auto* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const FEncounter* Encounter = Find(TownTag);
    if (!Controller || !Encounter
        || !Button_Use->GetIsEnabled()) return;
    // A wager asks again only when it risks every coin.
    // 내기는 가진 골드를 전부 걸 때만 다시 확인합니다.
    const bool bWager = Encounter->Mode == EMode::Wager;
    const bool bNeedsConfirm = !Encounter->ConfirmLabel.IsEmpty() && (!bWager || Wager == Balanced);
    if (bNeedsConfirm && !bConfirming)
    {
        bConfirming = true;
        Refresh();
        return;
    }
    bConfirming = false;
    FRunTownEncounterCommand Command;
    Command.TargetId = SelectedTarget;
    Command.PartnerId = SelectedPartner;
    Command.OptionId = Encounter->Mode == EMode::Draw ? NAME_None : SelectedOption;
    Command.Wager = bWager ? Wager : 0;
    Command.ExpectedUses = DisplayedUses;
    Controller->RequestTownEncounter(Command);
}

void UTownEncounterWidget::Leave()
{
    DeactivateWidget();
}