#include "UI/Gameplay/GoldInterestTooltipWidget.h"

#include "Components/TextBlock.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunTownServices.h"
#include "ProjectA.h"

void UGoldInterestTooltipWidget::Refresh(UWidget* Target, const FGameplayViewState& View, const FRunPartyMember* Member)
{
    if (!Member || !View.EncounterProgress.IsTownVisit()
        || View.Phase == ERunPhase::Defeat || View.Phase == ERunPhase::Complete
        || View.CompletedNodes.Num() >= View.Nodes.Num())
    {
        Target->SetToolTip(nullptr);
        return;
    }

    UGoldInterestTooltipWidget* Tooltip = Cast<UGoldInterestTooltipWidget>(Target->GetToolTip());
    if (!Tooltip)
    {
        UClass* WidgetClass = LoadClass<UGoldInterestTooltipWidget>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_GoldInterestTooltip.WBP_GoldInterestTooltip_C"));
        if (!WidgetClass)
        {
            UE_LOG(LogProjectA, Warning, TEXT("골드 이자 툴팁 WBP_GoldInterestTooltip을 찾을 수 없습니다."));
            return;
        }
        Tooltip = CreateWidget<UGoldInterestTooltipWidget>(Target, WidgetClass);
        if (!Tooltip) return;
        Target->SetToolTip(Tooltip);
    }
    Tooltip->ShowBalance(*Member);
}

void UGoldInterestTooltipWidget::ShowBalance(const FRunPartyMember& Member)
{
    const int32 Gold = Member.Gold;
    const int32 Interest = RunTownEffects::GoldInterest(Member);
    if (DisplayedGold == Gold && DisplayedInterest == Interest) return;
    DisplayedGold = Gold;
    DisplayedInterest = Interest;
    const RunTownEffects::FRule Effect = RunTownEffects::Combine(Member.TownGrowth.Effects);
    if (Effect.bUncappedInterest)
    {
        const int32 PerStep = FMath::RoundToInt32(Effect.InterestScale);
        const int32 Missing = RunTownServices::GoldPerInterest - Gold % RunTownServices::GoldPerInterest;
        BalanceText->SetText(FText::Format(FText::FromString(TEXT("보유 골드  {0}G")), Gold));
        InterestText->SetText(FText::Format(FText::FromString(TEXT("다음 마을 예상 이자  +{0}G")), Interest));
        RuleText->SetText(FText::Format(FText::FromString(TEXT("황금의 축복 · 다음 마을에 도착하면\n보유 골드 {0}G당 {1}G를 받습니다. (한도 없음)")), RunTownServices::GoldPerInterest, PerStep));
        SpendingText->SetText(FText::Format(FText::FromString(TEXT("{0}G까지 써도 현재 이자가 유지됩니다.")), Gold % RunTownServices::GoldPerInterest));
        NextInterestText->SetText(FText::Format(FText::FromString(TEXT("{0}G 더 모으면 이자가 {1}G로 늘어납니다.")), Missing, Interest + PerStep));
        return;
    }
    const int32 Step = RunTownServices::GoldPerInterest;
    const int32 Cap = RunTownServices::MaxInterest;
    const int32 Spendable = Gold - Interest * Step;
    BalanceText->SetText(FText::Format(FText::FromString(TEXT("보유 골드  {0}G")), Gold));
    InterestText->SetText(FText::Format(FText::FromString(TEXT("다음 마을 예상 이자  +{0}G")), Interest));
    RuleText->SetText(FText::Format(FText::FromString(TEXT("PvP 후 다음 마을에 도착하면\n보유 골드 {0}G당 1G를 받습니다. (최대 {1}G)")), Step, Cap));

    if (Gold > MAX_int32 - Cap)
    {
        SpendingText->SetText(FText::FromString(TEXT("보유 한도까지만 이자를 받습니다.")));
        NextInterestText->SetText(FText::GetEmpty());
        return;
    }
    if (Interest == 0) SpendingText->SetText(FText::FromString(TEXT("현재 받을 이자가 없습니다.")));
    else if (Spendable == 0) SpendingText->SetText(FText::FromString(TEXT("1G라도 쓰면 이자가 1G 줄어듭니다.")));
    else SpendingText->SetText(FText::Format(FText::FromString(TEXT("{0}G까지 써도 현재 이자가 유지됩니다.")), Spendable));

    if (Interest == Cap) NextInterestText->SetText(FText::FromString(TEXT("최대 이자에 도달했습니다.")));
    else NextInterestText->SetText(FText::Format(FText::FromString(TEXT("{0}G 더 모으면 이자가 {1}G로 늘어납니다.")), Step - Spendable, Interest + 1));
}
