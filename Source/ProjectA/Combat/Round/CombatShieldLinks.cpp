#include "Combat/Round/CombatRoundCoordinator.h"
#include "Game/Run/RunItemHitRules.h"

#include "GAS/Attribute/AS_Unit.h"
#include "Unit/UnitBase.h"

// Consume grants in order. A self shield occupies its place in the queue but has no ally to credit.
// 부여 순서대로 소모하며 자신의 보호막도 순서를 지키되 동료의 기여로 세지 않습니다.
void CombatItemPassives::FShieldLinks::Spend(float Amount, TFunctionRef<void(int32, float, bool)> OnSpent)
{
    int32 Spent = 0;
    while (Amount > 0.f && Spent < Layers.Num())
    {
        FShieldLayer& Layer = Layers[Spent];
        const float Part = FMath::Min(Amount, Layer.Remaining);
        Amount -= Part;
        Layer.Remaining -= Part;
        const bool bDepleted = Layer.Remaining <= UE_KINDA_SMALL_NUMBER;
        OnSpent(Layer.SourceId, Part, bDepleted);
        if (!bDepleted) break;
        ++Spent;
    }
    if (Spent > 0) Layers.RemoveAt(0, Spent, EAllowShrinking::No);
}

// Dispel, expiration and spending shield as a cost must never count as absorbed damage.
// 해제·만료·비용 지불로 줄어든 보호막은 피해 흡수나 강화 조건에 포함하지 않습니다.
void CombatItemPassives::FShieldLinks::Reconcile(float Shield)
{
    float Tracked = 0.f;
    for (const FShieldLayer& Layer : Layers) Tracked += Layer.Remaining;
    if (Shield <= 0.f) Layers.Reset();
    else if (Tracked > Shield + UE_KINDA_SMALL_NUMBER) Spend(Tracked - Shield, [](int32, float, bool) {});
    else if (Shield > Tracked + UE_KINDA_SMALL_NUMBER) Layers.Add({INDEX_NONE, Shield - Tracked});
}

void ACombatRoundCoordinator::HandleShieldGranted(int32 SourceId, float Amount, int32 Index)
{
    if (bCleaningUp || View.Phase != ECombatRoundPhase::Resolving
        || !Passives.IsValidIndex(Index) || !View.Units.IsValidIndex(Index)
        || !IsValid(View.Units[Index].Unit) || Amount <= 0.f) return;
    const int32 Source = FindUnitIndex(SourceId);
    const bool bAlly = Source != Index && View.Units.IsValidIndex(Source)
        && View.Units[Source].bEnemy == View.Units[Index].bEnemy;
    CombatItemPassives::FState& Recipient = Passives[Index];
    CombatItemPassives::FShieldLinks& Links = Recipient.ShieldLinks;
    Links.Reconcile(View.Units[Index].Unit->GetAttributeSet()->GetShield() - Amount);
    if (Recipient.WardPenaltyUntil > SimulationTime)
    {
        Amount *= 0.5f;
        auto* Stats = View.Units[Index].Unit->GetAttributeSet();
        Stats->SetShield(FMath::Max(0.f, Stats->GetShield() - Amount));
    }
    Links.Layers.Add({bAlly ? SourceId : INDEX_NONE, Amount});
    if (bAlly && Links.PendingGiver == INDEX_NONE
        && Recipient.Ready(RunItemPassives::Effect("BlessedTwin"), SimulationTime)) Links.PendingGiver = SourceId;
    TriggerMonsterRules(RunItemHitRules::EEvent::Ward, Index, Source, FGameplayTag(), FMath::RoundToInt(Amount));
}

// A cast consumes its own pending bonus even if it misses. A grant during this cast waits for a later attack.
// 강화는 빗나가도 시전할 때 소모하며 시전 중 새로 받은 강화는 다음 공격까지 보관합니다.
void ACombatRoundCoordinator::BeginShieldLinkCast(int32 Index, const FCombatRoundSkill& Skill)
{
    CombatItemPassives::FState& State = Passives[Index];
    CombatItemPassives::FShieldLinks& Links = State.ShieldLinks;
    Links.Cast = Skill.SkillId;
    Links.Boosts.Reset();
    if (!CombatItemPassives::IsAttack(Skill)) return;
    if (Links.PendingGiver != INDEX_NONE
        && Skill.EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Twin")))
        && State.Use("BlessedTwin", SimulationTime))
    {
        const int32 Giver = FindUnitIndex(Links.PendingGiver);
        Links.PendingGiver = INDEX_NONE;
        if (View.Units.IsValidIndex(Giver))
        {
            Links.Boosts.Add({Giver, Index, State.Amount("BlessedTwin")});
            CombatReport.RecordLink(Giver, Index, ECombatLinkKind::TwinBoost);
        }
    }
    if (Links.PendingRecipient != INDEX_NONE && State.Use("GuardianGloves", SimulationTime))
    {
        const int32 Recipient = FindUnitIndex(Links.PendingRecipient);
        Links.PendingRecipient = INDEX_NONE;
        if (View.Units.IsValidIndex(Recipient))
        {
            Links.Boosts.Add({Index, Recipient, State.Amount("GuardianGloves")});
            CombatReport.RecordLink(Index, Recipient, ECombatLinkKind::GuardianBoost);
        }
    }
}
