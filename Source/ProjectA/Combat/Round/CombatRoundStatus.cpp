#include "Combat/Round/CombatRoundCoordinator.h"
#include "ProjectA.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "GAS/CombatGameplayTags.h"
#include "GAS/Effect/GE_Damage.h"
#include "Unit/UnitBase.h"

void ACombatRoundCoordinator::AdvanceUnitStatusBoundary(FCombatRoundUnitView& Entry)
{
    // Expire durations and activate reservations before chill shapes the unit's speed.
    // 냉각이 유닛 속도에 반영되기 전에 지속시간을 만료하고 예약을 활성화합니다.
    CombatStatusRules::AdvancePlanningBoundary(Entry.Statuses);
    CombatStatusRules::SyncOwnedTags(Entry.Unit, Entry.Statuses);
    Entry.Speed = CombatStatusRules::ChilledSpeed(Entry.Unit->GetCombatSpeed(), Entry.Statuses, StatusTuning);
}

void ACombatRoundCoordinator::AdvanceAutoStatusPulse()
{
    if (SimulationTime + 0.00001 < NextStatusPulse) return;
    NextStatusPulse += StatusPulseSeconds;
    // A pulse is the former round end and planning boundary: status damage, durations and chill speed.
    // 펄스는 기존 라운드 종료·계획 경계로 상태 피해·지속시간·냉각 속도를 처리합니다.
    ApplyRoundEndStatuses();
    ++View.RoundNumber;
    for (FCombatRoundUnitView& Entry : View.Units)
    {
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) continue;
        AdvanceUnitStatusBoundary(Entry);
    }
}

void ACombatRoundCoordinator::AdvanceExhaustion()
{
    if (SimulationTime + 0.00001 < NextExhaustionSecond) return;
    const int32 Second = NextExhaustionSecond++;
    if (GetSurvivalResult() != ECombatResult::None) return;
    const int32 Damage = 1 + FMath::Max(0, Second - ExhaustionRampSecond + 1);
    if (!bDebugAutoStopRequested) View.Message = FText::FromString(FString::Printf(TEXT("서든데스 · 전원 초당 탈진 피해 %d"), Damage));

    // Resolve death passives after the whole wave so a shield from one death cannot protect a later target.
    // 사망으로 생긴 보호막이 같은 초의 다른 대상을 보호하지 않도록 전원에게 피해를 준 뒤 사망 효과를 처리합니다.
    TArray<int32> Deaths;
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        ApplyStatusDamage(Index, nullptr, ProjectACombatTags::Skill_Effect_Damage_Exhaustion, Damage, TEXT("탈진"), &Deaths);
    }
    for (int32 Index : Deaths) ResolveStatusDeath(Index);
}

bool ACombatRoundCoordinator::TryBlockWaitingAction(int32 Index, const FText& Status)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    const FCombatRoundSkill* Skill = FindCommandSkill(Entry.Command);
    // Only an unstarted real action is blockable; approach and cast continue unchanged.
    // 시작 전의 실제 행동만 차단하며 접근·시전은 그대로 진행합니다.
    if (Entry.ActionPhase != ECombatRoundActionPhase::Waiting
        || !Skill
        || Skill->Kind == ECombatRoundSkillKind::Wait) return false;
    Entry.ActionPhase = ECombatRoundActionPhase::Cancelled;
    Entry.Status = Status;
    if (IsValid(Entry.Unit)) Entry.Unit->SetRoundCastMontage(nullptr);
    return true;
}

void ACombatRoundCoordinator::ApplyStatusesFromHit(int32 Index, const FCombatRoundSkill& Skill, int32 SourceIndex)
{
    if (Skill.StatusApplications.IsEmpty()) return;
    FCombatRoundUnitView& Entry = View.Units[Index];
    for (const FCombatStatusApplication& Application : Skill.StatusApplications)
    {
        const FGameplayTag& Status = Application.Status;
        if (bAutoBattle && Passives.IsValidIndex(Index))
        {
            auto& D = Passives[Index];
            const bool bGear = Skill.Variant.UnitId != INDEX_NONE
                || !D.Tags.IsEmpty()
                || (Passives.IsValidIndex(SourceIndex)
                    && !Passives[SourceIndex].Tags.IsEmpty());
            if (!D.TryApplyControl(Status, bGear, SimulationTime, StunSeconds, StatusPulseSeconds)) continue;
            if (Passives.IsValidIndex(SourceIndex))
            {
                const int32 InstigatorId = View.Units[SourceIndex].UnitId;
                if (Status == ProjectACombatTags::Status_Shocked) D.ShockSource = InstigatorId;
                if (Status == ProjectACombatTags::Status_Chilled) D.ChillSource = InstigatorId;
                if (Status == ProjectACombatTags::Status_Poisoned && !CombatStatusRules::Has(Entry.Statuses, Status)) D.bKeepPoison = false;
                if (Status == ProjectACombatTags::Status_Poisoned && Passives[SourceIndex].UseOnTarget("PoisonHold", Entry.UnitId, SimulationTime)) D.bKeepPoison = true;
            }
        }
        if (Status == ProjectACombatTags::Status_Stunned)
        {
            TryBlockWaitingAction(Index, FText::FromString(TEXT("스턴: 이번 행동 차단")));
            // Auto battle starts actions at once, so stun also delays the next action for a fixed time.
            // 자동 전투는 행동을 즉시 시작하므로 스턴이 다음 행동도 고정 시간 동안 지연합니다.
            if (bAutoBattle && ActionBlockedUntil.IsValidIndex(Index))
            {
                ActionBlockedUntil[Index] = FMath::Max(ActionBlockedUntil[Index], SimulationTime + StunSeconds);
                Entry.Status = FText::FromString(TEXT("스턴: 행동 지연"));
            }
        }
        else if (Status == ProjectACombatTags::Status_Frozen)
        {
            // A blocked current action consumes the freeze; otherwise it reserves the next round.
            // 현재 행동을 막으면 빙결이 소모되고 막을 행동이 없으면 다음 라운드를 예약합니다.
            if (!TryBlockWaitingAction(Index, FText::FromString(TEXT("빙결: 이번 행동 차단")))) CombatStatusRules::ReserveNextRound(Entry.Statuses, Status);
        }
        else if (Status == ProjectACombatTags::Status_Confused)
        {
            CombatStatusRules::ReserveNextRound(Entry.Statuses, Status);
        }
        else
        {
            CombatStatusRules::AddValueStatus(Entry.Statuses, Status, Application.Value, StatusTuning);
        }
        UE_LOG(LogProjectA, Log, TEXT("[RoundStatus] Round=%d Time=%.2f Target=%d Status=%s Value=%d / 상태 부여"), View.RoundNumber, SimulationTime, Entry.UnitId, *Status.ToString(), Application.Value);
    }
    CombatStatusRules::SyncOwnedTags(Entry.Unit, Entry.Statuses);
}

void ACombatRoundCoordinator::ApplyStatusDamage(int32 Index, AUnitBase* Source, const FGameplayTag& Status, float Amount, const TCHAR* Action, TArray<int32>* DeferredDeaths)
{
    if (!View.Units.IsValidIndex(Index) || !(Amount > 0.f)) return;
    FCombatRoundUnitView& Entry = View.Units[Index];
    AUnitBase* Unit = Entry.Unit;
    if (!IsValid(Unit) || !Unit->IsUnitAlive()) return;
    if (bAutoBattle && Passives.IsValidIndex(Index))
    {
        const auto& D = Passives[Index];
        if (Status == ProjectACombatTags::Status_Burning
            && (D.Has("BurnCounter")
                || D.Has("FireResist"))) Amount *= 0.5f;
        if (PreventFatal(Index, Amount) && Amount <= 0.f) return;
    }
    FGameplayTagContainer StatusTags;
    StatusTags.AddTag(ProjectACombatTags::Skill_Effect_Damage);
    StatusTags.AddTag(Status);
    if (Status == ProjectACombatTags::Status_Shocked) StatusTags.AddTag(ProjectACombatTags::Skill_Element_Lightning);
    // Status damage reuses the GAS damage effect; a missing source makes the unit its own instigator.
    // 상태 피해는 GAS 피해 효과를 재사용하며 원인자가 없으면 유닛 자신을 원인자로 사용합니다.
    if (!Action)
    {
        if (Status == ProjectACombatTags::Status_Burning) Action = TEXT("화상");
        else if (Status == ProjectACombatTags::Status_Poisoned) Action = TEXT("중독");
        else if (Status == ProjectACombatTags::Status_Bleeding) Action = TEXT("출혈");
        else if (Status == ProjectACombatTags::Status_Shocked) Action = TEXT("감전");
        else Action = TEXT("상태 피해");
    }
    const bool bUnknown = !IsValid(Source);
    if (!UCombatEffectLibrary::ApplyTaggedEffectToUnit(bUnknown ? Unit : Source, Unit, UGE_Damage::StaticClass(), Amount, StatusTags, FText::FromString(Action), bUnknown)) return;
    Entry.HP = Unit->GetAttributeSet() ? Unit->GetAttributeSet()->GetHP() : 0.f;
    UE_LOG(LogProjectA, Log, TEXT("[RoundStatus] Round=%d Time=%.2f Target=%d Status=%s Damage=%.1f / %s"), View.RoundNumber, SimulationTime, Entry.UnitId, *Status.ToString(), Amount, Action);
    if (Unit->IsUnitAlive())
    {
        if (Status == ProjectACombatTags::Status_Burning
            && Passives.IsValidIndex(Index)
            && Passives[Index].Use("BurnShield", SimulationTime)) CombatItemPassives::Grant(Entry, 8.f);
        return;
    }
    if (DeferredDeaths) DeferredDeaths->Add(Index);
    else ResolveStatusDeath(Index);
}

void ACombatRoundCoordinator::ResolveStatusDeath(int32 Index)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    if (bAutoBattle) SpreadBurnOnDeath(Index);
    if (!CombatRoundRules::IsTerminal(Entry.ActionPhase))
    {
        Entry.ActionPhase = ECombatRoundActionPhase::Cancelled;
        Entry.Status = FText::FromString(TEXT("사망으로 남은 행동 취소"));
    }
    ClearStatuses(Index);
}

void ACombatRoundCoordinator::ApplyRoundEndStatuses()
{
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive())
        {
            ClearStatuses(Index);
            continue;
        }
        for (const CombatStatusRules::FRoundEndDamage& Tick : CombatStatusRules::TickRoundEnd(Entry.Statuses, StatusTuning))
        {
            if (bAutoBattle
                && Passives.IsValidIndex(Index)
                && Tick.Status == ProjectACombatTags::Status_Poisoned
                && Passives[Index].bKeepPoison)
            {
                Passives[Index].bKeepPoison = false;
                CombatStatusRules::AddValueStatus(Entry.Statuses, Tick.Status, 1, StatusTuning);
            }
            ApplyStatusDamage(Index, nullptr, Tick.Status, static_cast<float>(Tick.Amount));
            // Death clears all statuses. A later tick in the same pulse must not restore poison on this unit.
            // 사망으로 상태를 정리한 뒤 같은 펄스의 다음 피해에서 중독 유지 효과가 다시 적용되지 않게 합니다.
            if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) break;
        }
        if (IsValid(Entry.Unit) && Entry.Unit->IsUnitAlive()) CombatStatusRules::SyncOwnedTags(Entry.Unit, Entry.Statuses);
    }
}

void ACombatRoundCoordinator::PrepareStatusesForPlanning()
{
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) continue;
        // Freeze wins over confusion in the same round, and that blocked round consumes both.
        // 같은 라운드에서는 빙결이 혼란보다 우선하며 차단된 라운드가 둘을 함께 소모합니다.
        if (CombatStatusRules::IsActiveThisRound(Entry.Statuses, ProjectACombatTags::Status_Frozen))
        {
            Entry.bReady = true;
            Entry.Status = FText::FromString(TEXT("빙결: 이번 라운드 행동 불가"));
        }
        else if (CombatStatusRules::IsActiveThisRound(Entry.Statuses, ProjectACombatTags::Status_Confused))
        {
            Entry.Command = ChooseConfusedCommand(Index);
            Entry.bReady = true;
            Entry.Status = FText::FromString(TEXT("혼란: 무작위 행동 고정"));
        }
    }
}

void ACombatRoundCoordinator::ClearStatuses(int32 Index)
{
    if (!View.Units.IsValidIndex(Index)) return;
    View.Units[Index].Statuses.Reset();
    CombatStatusRules::SyncOwnedTags(View.Units[Index].Unit, View.Units[Index].Statuses);
}
