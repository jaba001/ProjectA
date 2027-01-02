#include "UI/Gameplay/TownInnWidget.h"
#include "UI/Gameplay/GoldInterestTooltipWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Controller/GameplayPlayerController.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunTownServices.h"
#include "ProjectA.h"
#include "UI/Theme/DemonicUITheme.h"

namespace
{
    FText DescribeRecovery(const RunTownServices::FInnService& Inn)
    {
        const auto Part = [](const TCHAR* Stat, float Ratio)
        {
            return Ratio >= 1.f ? FString::Printf(TEXT("%s 전부"), Stat) : FString::Printf(TEXT("최대 %s의 %g%%"), Stat, Ratio * 100.f);
        };
        if (Inn.HP > 0.f && Inn.HP < 1.f && Inn.HP == Inn.MP) return FText::FromString(FString::Printf(TEXT("최대 HP와 MP의 %g%%씩 회복"), Inn.HP * 100.f));
        TArray<FString> Parts;
        if (Inn.HP > 0.f) Parts.Add(Part(TEXT("HP"), Inn.HP));
        if (Inn.MP > 0.f) Parts.Add(Part(TEXT("MP"), Inn.MP));
        return FText::FromString(FString::Join(Parts, TEXT(", ")) + TEXT(" 회복"));
    }
}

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
    if (RunTownServices::IsHotSpring(View.EncounterProgress.TownTag))
    {
        RefreshBath(*Guest, *Resources, bWaiting, bCanUse);
        return;
    }
    RestoreInn();
    const bool bAvailable = bCanUse && !bWaiting;
    bool bNeedsRecovery = false;
    bool bCanPay = false;
    // Prices and recovery text come from INN_SERVICES.csv, so the layout keeps only placeholder copy.
    // 요금과 회복 문구는 INN_SERVICES.csv에서 가져오므로 배치 에셋의 문구는 자리 표시만 합니다.
    auto ShowPrice = [&](ETownService Service, UButton* Button, UTextBlock* Label, FName Title, FName Description)
    {
        const RunTownServices::FInnService* Inn = RunTownServices::FindInn(Service);
        const int32 Price = Inn ? Inn->Price : 0;
        const auto Amount = RunTownServices::Recovery(Service, *Guest, Resources->MaxHP, Resources->MaxMP);
        bNeedsRecovery |= Amount.HasEffect();
        bCanPay |= Amount.HasEffect() && Guest->Gold >= Price;
        Button->SetIsEnabled(bAvailable && Inn && Amount.HasEffect()
            && Guest->Gold >= Price);
        Label->SetText(Inn ? FText::Format(FText::FromString(TEXT("{0}G")), FText::AsNumber(Price)) : FText::FromString(TEXT("-")));
        if (!Inn) return;
        if (UTextBlock* Text = Cast<UTextBlock>(GetWidgetFromName(Title))) Text->SetText(FText::FromString(Inn->Name));
        if (UTextBlock* Text = Cast<UTextBlock>(GetWidgetFromName(Description))) Text->SetText(DescribeRecovery(*Inn));
    };
    ShowPrice(ETownService::Rest, Button_Rest, RestPrice, TEXT("RestTitle"), TEXT("RestDescription"));
    ShowPrice(ETownService::Meditation, Button_Meditation, MeditationPrice, TEXT("MeditationTitle"), TEXT("MeditationDescription"));
    ShowPrice(ETownService::Treatment, Button_Treatment, TreatmentPrice, TEXT("TreatmentTitle"), TEXT("TreatmentDescription"));
    const bool bCapped = Guest->PaidHP > 0;
    const FText Limit = FText::AsNumber(FMath::FloorToInt32(RunTownEffects::RecoveryLimit(*Guest, Resources->MaxHP)));
    if (UTextBlock* Rule = Cast<UTextBlock>(GetWidgetFromName(TEXT("InnRule"))))
    {
        Rule->SetText(bCapped
            ? FText::Format(FText::FromString(TEXT("체력으로 낸 HP {0}만큼 회복 상한이 낮아졌습니다.\n다음 전투가 시작되기 전까지 HP {1}까지만 회복합니다.")), FText::AsNumber(Guest->PaidHP), Limit)
            : FText::FromString(TEXT("본인만 회복합니다. 이용 횟수에는 제한이 없습니다.")));
    }
    const TCHAR* Status = TEXT("원하는 회복 방법을 선택하세요.");
    if (bWaiting) Status = TEXT("회복 중입니다.");
    else if (!bAvailable) Status = TEXT("지금은 여관을 이용할 수 없습니다.");
    else if (!bNeedsRecovery) Status = bCapped ? TEXT("지금 회복할 수 있는 만큼 모두 회복했습니다.") : TEXT("생명력과 마나가 모두 가득 찼습니다.");
    else if (!bCanPay) Status = TEXT("골드가 부족합니다.");
    InnStatus->SetText(FText::FromString(Status));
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

void UTownInnWidget::Rest()
{
    auto* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || !Button_Rest->GetIsEnabled()) return;
    if (DisplayedBathCount == INDEX_NONE) Controller->RequestTownService(ETownService::Rest);
    else Controller->RequestTownService(ETownService::HotSpring, DisplayedBathCount);
}

void UTownInnWidget::Meditation()
{
    if (auto* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestTownService(ETownService::Meditation);
}

void UTownInnWidget::Treatment()
{
    if (auto* Controller = GetOwningPlayer<AGameplayPlayerController>()) Controller->RequestTownService(ETownService::Treatment);
}

void UTownInnWidget::Leave()
{
    DeactivateWidget();
}
