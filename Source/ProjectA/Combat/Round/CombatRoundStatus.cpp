#include "Combat/Round/CombatRoundCoordinator.h"
#include "Game/Run/RunItemHitRules.h"
#include "ProjectA.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "GAS/CombatGameplayTags.h"
#include "GAS/Effect/GE_Damage.h"
#include "Unit/UnitBase.h"

void ACombatRoundCoordinator::AdvanceUnitStatusBoundary(FCombatRoundUnitView& Entry)
{
    // Expire durations and activate reservations before chill shapes the unit's speed.
    // 냉각이 유닛 속도에 반영되기 전에 지속시간을 만료하고 예약을 활성화합니다.
    CombatStatusRules::AdvancePlanningBoundary(Entry.Statuses, bAutoBattle);
    CombatStatusRules::SyncOwnedTags(Entry.Unit, Entry.Statuses);
    const int32 Index = FindUnitIndex(Entry.UnitId);
    const bool bListed = View.Units.IsValidIndex(Index) && &View.Units[Index] == &Entry;
    Entry.Speed = CombatStatusRules::ChilledSpeed(bListed ? GetEquippedSpeed(Index) : Entry.Unit->GetCombatSpeed(), Entry.Statuses, StatusTuning);
}

void ACombatRoundCoordinator::UpdateChill(int32 Index)
{
    if (!bAutoBattle || !ChillStacks.IsValidIndex(Index) || !View.Units.IsValidIndex(Index)) return;
    FCombatRoundUnitView& Entry = View.Units[Index];
    Inn.ExpireChill(Index);
    if (!CombatStatusRules::AdvanceChill(Entry.Statuses, ChillStacks[Index], SimulationTime, StatusTuning.ChillSeconds) || !IsValid(Entry.Unit)) return;
    CombatStatusRules::SyncOwnedTags(Entry.Unit, Entry.Statuses);
    Entry.Speed = CombatStatusRules::ChilledSpeed(GetEquippedSpeed(Index), Entry.Statuses, StatusTuning);
}

void ACombatRoundCoordinator::AdvanceAutoStatusPulse()
{
    for (int32 Index = 0; Index < View.Units.Num(); ++Index) UpdateChill(Index);
    // Resolve burn and poison first when damage and duration updates coincide.
    // 피해와 지속시간 갱신이 겹치면 화상과 중독을 먼저 처리합니다.
    if (SimulationTime + 0.00001 >= NextStatusDamageTime)
    {
        NextStatusDamageTime += StatusDamageIntervalSeconds;
        ApplyRoundEndStatuses();
    }
    if (SimulationTime + 0.00001 < NextStatusPulse) return;
    NextStatusPulse += StatusPulseSeconds;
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
        ApplyStatusDamage(Index, nullptr, ProjectACombatTags::Skill_Effect_Damage_Exhaustion, Damage * (TownRules.IsValidIndex(Index) ? 1.f + TownRules[Index].Taken : 1.f), TEXT("탈진"), &Deaths);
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
    // Settle chill consumed by this hit before new chill joins, so each application keeps its own expiry.
    // 이번 적중이 소모한 냉각을 먼저 정리해 새로 거는 냉각마다 자기 만료 시각을 갖게 합니다.
    UpdateChill(Index);
    if (Skill.StatusApplications.IsEmpty()) return;
    const int32 PreviousChills = bAutoBattle && ChillStacks.IsValidIndex(Index) ? ChillStacks[Index].Num() : 0;
    FCombatRoundUnitView& Entry = View.Units[Index];
    for (const FCombatStatusApplication& Application : Skill.StatusApplications)
    {
        const FGameplayTag& Status = Application.Status;
        if (TownRules.IsValidIndex(Index) && TownRules[Index].Immunities.HasTagExact(Status)) continue;
        int32 Value = Application.Value;
        // Burn-warding gear takes half of each burn amount, rounded up.
        // 화상을 막는 장비는 받는 화상 수치를 올림한 절반만 받습니다.
        const bool bWard = Status == ProjectACombatTags::Status_Burning && bAutoBattle && Passives.IsValidIndex(Index);
        if (bWard && (Passives[Index].Has("BurnCounter") || Passives[Index].Has("FireResist"))) Value = FMath::DivideAndRoundUp(Value, 2);
        if (bAutoBattle && Passives.IsValidIndex(Index))
        {
            if (Value > 0 && Inn.Stops(Index, Status)) continue;
            if (Value > 0 && EarlyEvents.BlocksStatus(Index, SourceIndex, Status)) continue;
            if (Value > 0 && FairEvents.BlockStatus(Index, Status)) continue;
            auto& D = Passives[Index];
            static const auto GasMask = FGameplayTag::RequestGameplayTag(TEXT("Item.Defense.GasMask"));
            if (Status == ProjectACombatTags::Status_Poisoned && D.Tags.HasTagExact(GasMask)) Value = FMath::DivideAndRoundUp(Value, 2);
            const bool bGear = Skill.Variant.UnitId != INDEX_NONE
                || !D.Tags.IsEmpty()
                || (Passives.IsValidIndex(SourceIndex)
                    && !Passives[SourceIndex].Tags.IsEmpty());
            if (!D.TryApplyControl(Status, bGear, SimulationTime, StunSeconds)) continue;
            if (TriggerMonsterRules(RunItemHitRules::EEvent::Receive, Index, SourceIndex, Status, Value)) continue;
            if (Passives.IsValidIndex(SourceIndex))
            {
                const int32 InstigatorId = View.Units[SourceIndex].UnitId;
                if (Status == ProjectACombatTags::Status_Shocked) D.ShockSource = InstigatorId;
                if (Status == ProjectACombatTags::Status_Chilled) D.ChillSource = InstigatorId;
                if (Status == ProjectACombatTags::Status_Burning)
                {
                    D.BurnSource = InstigatorId;
                    D.bBurnFloor = Passives[SourceIndex].Has("Kindle");
                }
                if (Status == ProjectACombatTags::Status_Poisoned && !CombatStatusRules::Has(Entry.Statuses, Status)) D.KeepPoisonUntil = 0.0;
                // Poison ticks every second, so the hold lasts for the catalog's seconds instead of one tick.
                // 중독은 매초 줄어들므로 감소 유예는 한 번이 아니라 표에 적힌 초 동안 이어집니다.
                if (Status == ProjectACombatTags::Status_Poisoned && Passives[SourceIndex].UseOnTarget("PoisonHold", Entry.UnitId, SimulationTime)) D.KeepPoisonUntil = SimulationTime + Passives[SourceIndex].Amount("PoisonHold");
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
                Inn.Stun(Index, ActionBlockedUntil[Index]);
                if (Passives.IsValidIndex(Index)) Passives[Index].bRuleStunned = true;
                TriggerMonsterRules(RunItemHitRules::EEvent::Inflict, SourceIndex, Index, Status, Value);
                Entry.Status = FText::FromString(TEXT("스턴: 행동 지연"));
            }
        }
        else
        {
            CombatStatusRules::AddValueStatus(Entry.Statuses, Status, Value, StatusTuning, View.Units.IsValidIndex(SourceIndex) ? View.Units[SourceIndex].UnitId : CombatStatusRules::UnknownApplier);
            if (bAutoBattle && Passives.IsValidIndex(SourceIndex)
                && !Passives[SourceIndex].HitRules.IsEmpty())
            {
                FCombatRoundSkill SourceSkill;
                SourceSkill.EffectTags = Skill.EffectTags;
                TriggerMonsterRules(RunItemHitRules::EEvent::Inflict, SourceIndex, Index, Status, Value, &SourceSkill);
                if (!Entry.Unit->IsUnitAlive()) break;
            }
            if (bAutoBattle) TriggerMonsterRules(RunItemHitRules::EEvent::SelfStatus, Index, Index, Status, CombatStatusRules::GetValue(Entry.Statuses, Status));
        }
        UE_LOG(LogProjectA, Log, TEXT("[RoundStatus] Round=%d Time=%.2f Target=%d Status=%s Value=%d / 상태 부여"), View.RoundNumber, SimulationTime, Entry.UnitId, *Status.ToString(), Value);
    }
    CombatStatusRules::SyncOwnedTags(Entry.Unit, Entry.Statuses);
    UpdateChill(Index);
    // Only a new stack on an already chilled target spends the wearer's per-target charge.
    // 이미 냉각된 대상에게 새 냉각이 실제로 쌓여야 착용자의 대상별 기회를 씁니다.
    if (PreviousChills > 0
        && ChillStacks[Index].Num() > PreviousChills
        && Passives.IsValidIndex(SourceIndex)
        && Passives[SourceIndex].UseOnTarget("ChillExtension", Entry.UnitId, SimulationTime))
    {
        ChillStacks[Index].Last().ExpireTime += Passives[SourceIndex].Amount("ChillExtension");
    }
    Inn.Chill(Index, SourceIndex, PreviousChills);
}

void ACombatRoundCoordinator::ApplyStatusDamage(int32 Index, AUnitBase* Source, const FGameplayTag& Status, float Amount, const TCHAR* Action, TArray<int32>* DeferredDeaths, ECombatReportOrigin Origin, TConstArrayView<FCombatStatusShare> Credits)
{
    if (!View.Units.IsValidIndex(Index) || !(Amount > 0.f)) return;
    FCombatRoundUnitView& Entry = View.Units[Index];
    AUnitBase* Unit = Entry.Unit;
    if (!IsValid(Unit) || !Unit->IsUnitAlive()) return;
    if (bAutoBattle && Passives.IsValidIndex(Index))
    {
        const auto& D = Passives[Index];
        if (TownRules.IsValidIndex(Index) && Status != ProjectACombatTags::Skill_Effect_Damage_Exhaustion) Amount *= 1.f + TownRules[Index].Taken;
        if (TownRules.IsValidIndex(Index) && Status == ProjectACombatTags::Status_Burning) Amount *= TownRules[Index].FireScale;
        if (Origin == ECombatReportOrigin::Status && D.StatusGuardUntil > SimulationTime) Amount *= 0.5f;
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
    // The report files a status tag under its status and divides a sourceless tick between the units that applied it; the GAS instigator stays the same.
    // 전투 기록은 상태 태그를 해당 상태로 분류하고 원인자 없는 지속 피해를 건 유닛들에게 나눠 귀속하며 GAS 원인자는 그대로입니다.
    FCombatReportSource Report;
    Report.Origin = CombatStatusRules::IsSupportedStatus(Status) ? ECombatReportOrigin::Status : Origin;
    if (Report.Origin == ECombatReportOrigin::Status) Report.Id = Status.GetTagName();
    if (bUnknown)
    {
        for (const FCombatStatusShare& Credit : Credits) Report.Credits.Add({Credit.UnitId, Credit.Weight});
    }
    if (!UCombatEffectLibrary::ApplyTaggedEffectToUnit(bUnknown ? Unit : Source, Unit, UGE_Damage::StaticClass(), Amount, StatusTags, FText::FromString(Action), bUnknown, Report)) return;
    Entry.HP = Unit->GetAttributeSet() ? Unit->GetAttributeSet()->GetHP() : 0.f;
    RevealTownUnit(Index);
    UE_LOG(LogProjectA, Log, TEXT("[RoundStatus] Round=%d Time=%.2f Target=%d Status=%s Damage=%.1f / %s"), View.RoundNumber, SimulationTime, Entry.UnitId, *Status.ToString(), Amount, Action);
    if (Unit->IsUnitAlive())
    {
        if (Status == ProjectACombatTags::Status_Burning
            && Passives.IsValidIndex(Index)
            && Passives[Index].Use("BurnShield", SimulationTime)) CombatItemPassives::Grant(Entry, 8.f);
        return;
    }
    // Use the same share as the report, including an uncredited winning share.
    // 귀속할 수 없는 몫이 가장 큰 경우까지 전투 기록과 같은 처치 판정을 사용합니다.
    int32 Killer = INDEX_NONE;
    if (bUnknown)
    {
        const int32 Largest = FCombatReportCredit::LargestIndex(Report.Credits);
        if (Largest != INDEX_NONE) Killer = FindUnitIndex(Report.Credits[Largest].Unit);
    }
    else Killer = View.Units.IndexOfByPredicate([Source](const FCombatRoundUnitView& Other) { return Other.Unit == Source; });
    RecordTownKill(Index, Killer);
    CombatItemPassives::TrialKill(Passives, View, Killer, Index);
    if (Passives.IsValidIndex(Index)) Passives[Index].bDeathByBurn = Status == ProjectACombatTags::Status_Burning;
    Inn.Death(Index, Killer);
    EarlyEvents.Death(Index);
    FairEvents.Death(Index);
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
            float Amount = static_cast<float>(Tick.Amount);
            if (bAutoBattle && Passives.IsValidIndex(Index))
            {
                CombatItemPassives::FState& D = Passives[Index];
                if (Tick.Status == ProjectACombatTags::Status_Poisoned && SimulationTime < D.KeepPoisonUntil) CombatStatusRules::KeepValueStatus(Entry.Statuses, Tick.Status, 1, StatusTuning, Tick.Shares);
                if (Tick.Status == ProjectACombatTags::Status_Burning)
                {
                    // The unit that lit this burn strengthens its damage. Its first tick leaves at least 3 when the burn was 4 or more.
                    // 이 화상을 건 유닛이 피해를 키우며, 건 뒤 첫 피해 때 화상이 4 이상이었다면 최소 3을 남깁니다.
                    const int32 Igniter = FindUnitIndex(D.BurnSource);
                    if (Passives.IsValidIndex(Igniter)) Amount *= 1.f + Passives[Igniter].Amount("Kindle");
                    const int32 Left = CombatStatusRules::GetValue(Entry.Statuses, Tick.Status);
                    if (Inn.HoldBurn(Index)) CombatStatusRules::KeepValueStatus(Entry.Statuses, Tick.Status, Tick.Amount - Left, StatusTuning, Tick.Shares);
                    else if (D.bBurnFloor
                        && Tick.Amount >= 4
                        && Left < 3) CombatStatusRules::KeepValueStatus(Entry.Statuses, Tick.Status, 3 - Left, StatusTuning, Tick.Shares);
                    D.bBurnFloor = false;
                }
            }
            ApplyStatusDamage(Index, nullptr, Tick.Status, Amount, nullptr, nullptr, ECombatReportOrigin::Status, Tick.Shares);
            // Death clears all statuses. A later tick in the same pulse must not restore poison on this unit.
            // 사망으로 상태를 정리한 뒤 같은 펄스의 다음 피해에서 중독 유지 효과가 다시 적용되지 않게 합니다.
            if (!IsValid(Entry.Unit) || !Entry.Unit->IsUnitAlive()) break;
            if (bAutoBattle && Passives.IsValidIndex(Index))
            {
                const int32 Left = CombatStatusRules::GetValue(Entry.Statuses, Tick.Status);
                TriggerMonsterRules(RunItemHitRules::EEvent::Tick, Index, INDEX_NONE, Tick.Status, Tick.Amount);
                if (Left < Tick.Amount) TriggerMonsterRules(RunItemHitRules::EEvent::Decrease, Index, INDEX_NONE, Tick.Status, Tick.Amount - Left);
                if (Left == 0) TriggerMonsterRules(RunItemHitRules::EEvent::Expire, Index, INDEX_NONE, Tick.Status);
            }
        }
        if (IsValid(Entry.Unit) && Entry.Unit->IsUnitAlive()) CombatStatusRules::SyncOwnedTags(Entry.Unit, Entry.Statuses);
    }
}

void ACombatRoundCoordinator::ClearStatuses(int32 Index)
{
    if (!View.Units.IsValidIndex(Index)) return;
    if (Inn.Diners.IsValidIndex(Index)) Inn.Diners[Index].bHoldBurn = false;
    View.Units[Index].Statuses.Reset();
    CombatStatusRules::SyncOwnedTags(View.Units[Index].Unit, View.Units[Index].Statuses);
}
