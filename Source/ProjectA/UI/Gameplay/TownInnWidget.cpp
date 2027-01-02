#include "UI/Gameplay/TownInnWidget.h"
#include "UI/Gameplay/GoldInterestTooltipWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Controller/GameplayPlayerController.h"
#include "Game/Run/RunInnTable.h"
#include "Game/Run/RunTownServices.h"
#include "ProjectA.h"
#include "UI/Theme/DemonicUITheme.h"

void UTownInnWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.ApplyControls(WidgetTree);
    Theme.StylePanel(InnPanel);
    Theme.StyleInset(GuestPanel);
    Theme.StyleButton(Button_Leave, true);
    Button_Rest->OnClicked.AddUniqueDynamic(this, &UTownInnWidget::Rest);
    Button_Meditation->OnClicked.AddUniqueDynamic(this, &UTownInnWidget::Meditation);
    Button_Treatment->OnClicked.AddUniqueDynamic(this, &UTownInnWidget::Treatment);
    Button_Leave->OnClicked.AddUniqueDynamic(this, &UTownInnWidget::Leave);
}

void UTownInnWidget::NativeOnDeactivated()
{
    RestoreInn();
    Choices.Reset();
    Table = {};
    Super::NativeOnDeactivated();
}

UWidget* UTownInnWidget::NativeGetDesiredFocusTarget() const
{
    return Button_Leave;
}

void UTownInnWidget::RefreshService(const FGameplayViewState& View)
{
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const FGuid Id = Controller ? Controller->GetInventoryCharacterId(View) : FGuid();
    const FRunPartyMember* Guest = View.FindCreatedMember(Id);
    const auto* Resources = View.ResourceViews.FindByPredicate([Id](const FRunShopBuyerView& Entry) { return Entry.CharacterId == Id; });
    if (!Guest || !Resources)
    {
        DeactivateWidget();
        return;
    }

    const int32 Visit = RunTownServices::VisitNumber(View.CompletedNodes.Num());
    TownTitle->SetText(FText::Format(FText::FromString(TEXT("{0}  ·  {1}구간")), View.EncounterProgress.TownName, FText::AsNumber(Visit)));
    Balance->SetText(FText::Format(FText::FromString(TEXT("보유 골드  {0}G")), FText::AsNumber(Guest->Gold)));
    UGoldInterestTooltipWidget::Refresh(Balance, View, Guest);
    GuestName->SetText(Guest->CharacterName);
    Health->SetText(FText::Format(FText::FromString(TEXT("HP  {0} / {1}")), FText::AsNumber(Guest->CurrentHP), FText::AsNumber(Resources->MaxHP)));
    Mana->SetText(FText::Format(FText::FromString(TEXT("MP  {0} / {1}")), FText::AsNumber(Guest->CurrentMP), FText::AsNumber(Resources->MaxMP)));
    const bool bWaiting = Controller->IsTownServicePending();
    const bool bCanUse = Controller->CanChangeEquipment(View, Id);
    if (Choices.ContainsByPredicate([&](int32 Index)
    {
        return !Resources->Inn.Options.IsValidIndex(Index) || Table.Options[Index].Selection != Resources->Inn.Options[Index].Selection;
    })) Choices.Reset();
    Table = Resources->Inn;
    bTableReady = bCanUse && !bWaiting;
    if (RunTownServices::IsHotSpring(View.EncounterProgress.TownTag) && Choices.IsEmpty())
    {
        RefreshBath(*Guest, *Resources, bWaiting, bCanUse);
        if (UWidget* Ribbon = GetWidgetFromName(TEXT("MeditationRibbon"))) Ribbon->SetVisibility(Table.Options.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
        if (!Table.Options.IsEmpty()) ShowRow(1, TEXT("정산"), Table.Options[0].Label, TEXT("확인"), true);
        return;
    }
    RestoreInn();
    ShowTable();
}

void UTownInnWidget::SetBathLabel(FName Name, const FText& Text)
{
    UTextBlock* Label = Cast<UTextBlock>(GetWidgetFromName(Name));
    if (!Label)
    {
        UE_LOG(LogProjectA, Warning, TEXT("온천의 문구를 찾을 수 없습니다. %s"), *Name.ToString());
        return;
    }
    InnLabels.FindOrAdd(Name, Label->GetText());
    Label->SetText(Text);
}

void UTownInnWidget::RefreshBath(const FRunPartyMember& Guest, const FRunShopBuyerView& Resources, bool bWaiting, bool bCanUse)
{
    if (DisplayedBathCount == INDEX_NONE)
    {
        SetBathLabel(TEXT("InnTitle"), FText::FromString(TEXT("온천")));
        SetBathLabel(TEXT("InnRule"), FText::Format(FText::FromString(TEXT("재입욕할 때마다 최대 HP의 10%를 잃습니다.\n다음 전투에서만 직접 적중할 때마다 중첩당 화염 피해 +{0}")), RunTownServices::FireDamagePerStack));
        SetBathLabel(TEXT("RestTitle"), FText::FromString(TEXT("무료")));
        for (UButton* Button : {Button_Meditation.Get(), Button_Treatment.Get()}) Button->SetIsEnabled(false);
        for (FName Name : {FName(TEXT("MeditationRibbon")), FName(TEXT("TreatmentRibbon"))})
        {
            if (UWidget* Ribbon = GetWidgetFromName(Name)) Ribbon->SetVisibility(ESlateVisibility::Collapsed);
        }
    }
    DisplayedBathCount = Resources.BathCount;
    const bool bFirst = DisplayedBathCount == 0;
    const bool bEnoughHP = bFirst || RunTownServices::CanBathe(Guest.CurrentHP, Resources.MaxHP);
    const float Damage = RunTownServices::BathDamage(Resources.MaxHP);
    FText Description = FText::FromString(TEXT("첫 입욕  ·  HP와 MP 전부 회복"));
    if (!bFirst)
    {
        if (bEnoughHP) Description = FText::Format(FText::FromString(TEXT("HP {0} 소모  ·  입욕 후 HP {1}")), Damage, Guest.CurrentHP - Damage);
        else Description = FText::Format(FText::FromString(TEXT("HP {0} 소모")), Damage);
    }
    SetBathLabel(TEXT("RestDescription"), Description);
    RestPrice->SetText(FText::FromString(bFirst ? TEXT("입욕") : TEXT("재입욕")));

    const int64 Stacks = Resources.HotSpringStacks;
    const int64 Fire = Stacks * RunTownServices::FireDamagePerStack;
    const TCHAR* Reason = nullptr;
    if (bWaiting) Reason = TEXT("입욕 중입니다.");
    else if (!bCanUse) Reason = TEXT("지금은 입욕할 수 없습니다.");
    else if (!bEnoughHP) Reason = TEXT("입욕 후 HP가 남아야 합니다.");
    else if (DisplayedBathCount == MAX_int32 || Stacks == MAX_int32) Reason = TEXT("입욕 횟수 한도에 도달했습니다.");
    Button_Rest->SetIsEnabled(!Reason);
    FText Status = FText::Format(FText::FromString(TEXT("현재 {0}중첩  ·  화염 피해 +{1}")), Stacks, Fire);
    if (Reason) Status = FText::Format(FText::FromString(TEXT("{0}\n{1}")), Status, FText::FromString(Reason));
    else if (!bFirst) Status = FText::Format(FText::FromString(TEXT("{0}   →   재입욕 후 +{1}")), Status, Fire + RunTownServices::FireDamagePerStack);
    InnStatus->SetText(Status);
}

void UTownInnWidget::RestoreInn()
{
    if (DisplayedBathCount == INDEX_NONE) return;
    // CommonUI can reuse the same widget when the next town opens its ordinary inn.
    // 다음 마을의 일반 여관이 같은 위젯을 재사용할 수 있어 원래 문구와 서비스 행을 복원합니다.
    for (const auto& Label : InnLabels)
    {
        if (UTextBlock* Text = Cast<UTextBlock>(GetWidgetFromName(Label.Key))) Text->SetText(Label.Value);
    }
    InnLabels.Reset();
    for (FName Name : {FName(TEXT("MeditationRibbon")), FName(TEXT("TreatmentRibbon"))})
    {
        if (UWidget* Ribbon = GetWidgetFromName(Name)) Ribbon->SetVisibility(ESlateVisibility::Visible);
    }
    DisplayedBathCount = INDEX_NONE;
}

void UTownInnWidget::ShowRow(int32 Row, const FString& Title, const FString& Body, const FString& Action, bool bEnabled, const FString& Tip)
{
    UButton* Buttons[] = {Button_Rest.Get(), Button_Meditation.Get(), Button_Treatment.Get()};
    UTextBlock* Labels[] = {RestPrice.Get(), MeditationPrice.Get(), TreatmentPrice.Get()};
    const TCHAR* Keys[] = {TEXT("Rest"), TEXT("Meditation"), TEXT("Treatment")};
    const FString Prefix(Keys[Row]);
    SetBathLabel(FName(*(Prefix + TEXT("Title"))), FText::FromString(Title));
    SetBathLabel(FName(*(Prefix + TEXT("Description"))), FText::FromString(Body));
    Labels[Row]->SetText(FText::FromString(Action));
    Buttons[Row]->SetIsEnabled(bTableReady && bEnabled);
    Buttons[Row]->SetToolTipText(FText::FromString(Tip.IsEmpty() ? Body : Tip));
}

void UTownInnWidget::ShowTable()
{
    SetBathLabel(TEXT("InnTitle"), FText::FromString(TEXT("여관의 식탁")));
    if (Choices.IsEmpty())
    {
        const auto Payments = Table.Options.FilterByPredicate([](const auto& Entry) { return Entry.Selection.Action != ERunInnAction::Dine; });
        const FString Rule = Table.bPrepaid ? TEXT("선결제 또는 휴식권 · 한 자리 무료") : TEXT("한 사람에 한 자리 · 확정할 때 1G");
        SetBathLabel(TEXT("InnRule"), FText::FromString(Rule + TEXT("\n선택 전에 장비와 약속 조건을 확인하세요.")));
        const FString Food = RunInnTable::Name(Table.Meal);
        const FString Label = Payments.IsEmpty() ? Food : Table.bUsed ? Payments[0].Label : Food + TEXT(" · 정산 가능");
        ShowRow(0, Table.bUsed && !Payments.IsEmpty() ? TEXT("정산") : TEXT("요리"), Label, TEXT("확인"), !Table.Options.IsEmpty());
        auto ShowGuest = [&](int32 Row, FGameplayTag Guest)
        {
            TArray<FString> Options;
            for (const auto& Entry : RunInnTable::Guests())
            {
                if (Guest != Entry.Tag) continue;
                for (const auto& Offer : Entry.Options) Options.Add(Offer.Name);
            }
            const FString Names = FString::Join(Options, TEXT(" / "));
            ShowRow(Row, RunInnTable::Name(Guest), Names, TEXT("합석"), !Table.bUsed && Guest.IsValid());
        };
        ShowGuest(1, Table.Trade);
        ShowGuest(2, Table.Story);
        InnStatus->SetText(FText::FromString(Table.Status.IsEmpty() ? TEXT("둘러보거나 나가는 것은 무료입니다.") : Table.Status));
        return;
    }
    const FRunInnOptionView& Option = Table.Options[Choices[Cursor]];
    const FString Price = Option.Selection.Action != ERunInnAction::Dine ? TEXT("정산") : Table.bPrepaid ? TEXT("무료") : TEXT("1G");
    const FString Full = Option.Label + TEXT("\n") + Option.Detail;
    const FString Pages = FString::Printf(TEXT("%d / %d"), Cursor + 1, Choices.Num());
    SetBathLabel(TEXT("InnRule"), FText::FromString(Option.Detail.Left(36) + TEXT("\n") + Option.Detail.Mid(36, 36)));
    ShowRow(0, Price, Option.Label, TEXT("확정"), Option.Blocked.IsEmpty(), Full);
    ShowRow(1, Pages, Option.Detail.Len() > 72 ? Option.Detail.Mid(72, 27) : TEXT("다른 제안과 대상 보기"), TEXT("다음"), Choices.Num() > 1, Full);
    ShowRow(2, TEXT("취소"), TEXT("처음으로 돌아갑니다."), TEXT("뒤로"), true);
    InnStatus->SetText(FText::FromString(Option.Blocked.IsEmpty() ? TEXT("확정 전에는 비용이 들지 않습니다. 버튼 위에 마우스를 올리면 전체 조건을 봅니다.") : Option.Blocked));
}

void UTownInnWidget::Choose(int32 Row)
{
    if (!bTableReady) return;
    if (Choices.IsEmpty())
    {
        for (int32 Index = 0; Index < Table.Options.Num(); ++Index)
        {
            const auto& Pick = Table.Options[Index].Selection;
            const bool bSettle = Pick.Action != ERunInnAction::Dine;
            int32 Group = 0;
            if (!bSettle && Pick.Option.MatchesTag(Table.Trade)) Group = 1;
            else if (!bSettle && Pick.Option.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Town.Guest")))) Group = 2;
            if (Group == (DisplayedBathCount == INDEX_NONE ? Row : 0)) Choices.Add(Index);
        }
        if (Choices.IsEmpty()) return;
        Cursor = 0;
        RestoreInn();
    }
    else if (Row == 0)
    {
        const auto Option = Table.Options[Choices[Cursor]];
        if (!Option.Blocked.IsEmpty()) return;
        Choices.Reset();
        if (auto* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestTownService(ETownService::InnTable, 0, Option.Selection);
        return;
    }
    else if (Row == 1) Cursor = (Cursor + 1) % Choices.Num();
    else
    {
        Leave();
        return;
    }
    ShowTable();
}

void UTownInnWidget::Rest()
{
    auto* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || !Button_Rest->GetIsEnabled()) return;
    if (DisplayedBathCount == INDEX_NONE) Choose(0);
    else Controller->RequestTownService(ETownService::HotSpring, DisplayedBathCount);
}

void UTownInnWidget::Meditation()
{
    Choose(1);
}

void UTownInnWidget::Treatment()
{
    Choose(2);
}

void UTownInnWidget::Leave()
{
    if (Choices.IsEmpty()) DeactivateWidget();
    else
    {
        Choices.Reset();
        if (auto* Controller = GetOwningPlayer<AGameplayPlayerController>()) RefreshService(Controller->GetCurrentViewState());
    }
}
