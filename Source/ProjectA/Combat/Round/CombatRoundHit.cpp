#include "Combat/Round/CombatRoundCoordinator.h"
#include "Game/Run/RunItemHitRules.h"
#include "ProjectA.h"
#include "Combat/Round/CombatRoundProjectile.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunWeaponActives.h"
#include "Game/Run/RunInscription.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"

struct ACombatRoundCoordinator::FShockDischarge
{
    int32 Power = 0;
    bool bFocused = false;
    TArray<int32, TInlineAllocator<8>> Targets;

    FShockDischarge(const FCombatRoundView& View, int32 Index, const FCombatRoundSkill& Skill, bool bCanShock)
    {
        if (!bCanShock) return;
        const FCombatRoundUnitView& Entry = View.Units[Index];
        Power = CombatStatusRules::GetValue(Entry.Statuses, ProjectACombatTags::Status_Shocked);
        if (Power <= 0) return;
        bFocused = CombatSkillVariants::FocusShock(Skill);
        // Snapshot horizontal distances at impact, before damage can move or remove the target.
        // 피해로 대상이 이동하거나 사라지기 전에 피격 순간의 수평 거리로 전도 대상을 정합니다.
        const FVector ImpactCenter = Entry.Unit->GetActorLocation();
        Targets.Add(Index);
        if (bFocused) return;
        for (int32 Other = 0; Other < View.Units.Num(); ++Other)
        {
            const FCombatRoundUnitView& Candidate = View.Units[Other];
            if (Other == Index || Candidate.bEnemy != Entry.bEnemy) continue;
            if (!IsValid(Candidate.Unit) || !Candidate.Unit->IsUnitAlive()) continue;
            if (CombatStatusRules::IsWithinShockRadius(ImpactCenter, Candidate.Unit->GetActorLocation())) Targets.Add(Other);
        }
    }
};

void ACombatRoundCoordinator::ApplyHit(AUnitBase* Source, AUnitBase* Target, const FCombatRoundSkill& Skill, FCombatProjectileCast* Shot)
{
    ResolveHit(Source, Target, Skill, Shot, false);
    // Mirror the actual contacts, including separate melee strikes and projectile targets, without another release or resource cost.
    // 연속 참격과 투사체의 개별 적중을 같은 대상에게 복제하고 발사와 자원 소모는 반복하지 않습니다.
    if (Companions.bShadowPending && FCombatCompanions::Echo(Source, Skill)
        && IsValid(Target) && Target->IsUnitAlive()) ResolveHit(Source, Target, Skill, nullptr, true);
}

void ACombatRoundCoordinator::ResolveHit(AUnitBase* Source, AUnitBase* Target, const FCombatRoundSkill& Skill, FCombatProjectileCast* Shot, bool bShadow)
{
    if (!HasAuthority()
        || View.Phase != ECombatRoundPhase::Resolving
        || !CombatSkillExecution::IsValidEffectTarget(Source, Target, Skill)
        || !FMath::IsFinite(Skill.Power)
        || Skill.Power < 0.f) return;
    const int32 Index = View.Units.IndexOfByPredicate([Target](const FCombatRoundUnitView& Entry) { return Entry.Unit == Target; });
    if (!View.Units.IsValidIndex(Index)) return;
    FCombatRoundUnitView& Entry = View.Units[Index];
    // Capture an existing shock before the hit so a lethal hit cannot erase the discharge targets.
    // 치명타가 방전 대상을 지우지 않도록 피격 전에 기존 감전을 확인합니다.
    const bool bDirectDamage = CombatSkillExecution::IsDirectDamage(Skill);
    const int32 SourceIndex = View.Units.IndexOfByPredicate([Source](const FCombatRoundUnitView& Unit) { return Unit.Unit == Source; });
    if (bDirectDamage && EarlyEvents.BlocksHit(Index, SourceIndex, Skill)) return;
    const bool bEquipment = bAutoBattle
        && Passives.IsValidIndex(Index)
        && Passives.IsValidIndex(SourceIndex);
    if (bEquipment && bDirectDamage
        && FixedEvents.Intercept(SourceIndex, Index, Skill)) return;
    const bool bCanShock = bDirectDamage
        && (!bEquipment
            || !Passives[SourceIndex].Contacts.Contains(Entry.UnitId));
    FShockDischarge Shock(View, Index, Skill, bCanShock);
    FCombatRoundSkill HitSkill = Skill;
    FGameplayTag InscribedStatus;
    // Strength or Intelligence adds a flat amount per hit target only to direct damage of tagged melee or magic skills.
    // 힘·지능은 근접·마법 태그 스킬의 직접 피해에만 맞은 대상마다 고정값으로 더합니다.
    if (bDirectDamage)
    {
        if (Source->CharacterEquipment && Source->CharacterEquipment->HasEquipmentLoadout())
        {
            const TArray<FRunEquipmentVisual>& Gear = Source->CharacterEquipment->GetEquipment();
            if (!CombatSkillExecution::ResolveEquippedPower(Gear, HitSkill)) return;
            // Equipment status amounts join the skill's own statuses here, so conversions, amplifiers and per-cast limits treat them as the base amount.
            // 장비 상태 수치를 여기서 스킬 기본 상태에 합쳐 전환·증폭·시전당 제한이 기본량으로 함께 다루게 합니다.
            EquipmentCombatRules::AddStatusPower(Gear, HitSkill);
            InscribedStatus = RunInscription::PrepareHit(Gear, HitSkill);
        }
        const FGameplayTagContainer& StatTags = Skill.Variant.UnitId == INDEX_NONE ? Skill.EffectTags : Skill.Variant.OriginalTags;
        float StatBonus = Source->GetAttackStatBonus(StatTags);
        if (bEquipment && StatTags.HasTag(Passives[SourceIndex].Extra.BonusStat)) StatBonus += Passives[SourceIndex].Extra.StatBonus;
        if (bEquipment && StatTags.HasTag(ProjectACombatTags::Skill_Attack_Magic)) StatBonus += Passives[SourceIndex].GainedIntelligence;
        if (bEquipment && StatTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)) StatBonus += Passives[SourceIndex].Extra.GainedStrength;
        HitSkill.Power = (HitSkill.Power + StatBonus) * CombatSkillVariants::DamageScale(Skill, Entry);
        if (View.Units.IsValidIndex(SourceIndex) && View.Units[SourceIndex].bEnemy
            && !View.Units[SourceIndex].CompanionTag.IsValid()) HitSkill.Power *= EnemyAttack.DamageScale;
        RunWeaponActives::PrepareHit(View, Source, Entry, HitSkill);
        static const FGameplayTag EngineTag = FGameplayTag::RequestGameplayTag(TEXT("Item.Upgrade.Engine"));
        if (HitSkill.EffectTags.HasTagExact(EngineTag)) HitSkill.Power *= 1.3f;
    }
    const bool bPhysical = CombatSkillExecution::IsPhysical(HitSkill.EffectTags);
    const bool bCold = InscribedStatus == ProjectACombatTags::Status_Chilled;
    if (!bEquipment && bCold) CombatItemPassives::Add(HitSkill, InscribedStatus, 2);
    const float HealthBefore = Entry.HP;
    const float ShieldBefore = Target->GetAttributeSet() ? Target->GetAttributeSet()->GetShield() : 0.f;
    TArray<CombatItemPassives::FShieldBoost, TInlineAllocator<2>> Boosts;
    float Bonus = 0.f;
    if (bEquipment)
    {
        CombatItemPassives::FState& A = Passives[SourceIndex];
        CombatItemPassives::FState& D = Passives[Index];
        if (bDirectDamage)
        {
            if (!A.HitRules.IsEmpty() || !D.HitRules.IsEmpty()) ReadMonsterHit(Index, SourceIndex, HitSkill);
            A.LastStrike = Actions.IsValidIndex(SourceIndex) ? Actions[SourceIndex].NextMeleeStrike : 0;
            if (A.NextPenalty > 0.f)
            {
                HitSkill.Power = FMath::Max(0.f, HitSkill.Power - A.NextPenalty);
                A.NextPenalty = 0.f;
            }
            A.AimDistance = HitSkill.Kind == ECombatRoundSkillKind::GroundAttack && Actions.IsValidIndex(SourceIndex)
                ? FVector::Dist2D(Actions[SourceIndex].AimLocation, Target->GetActorLocation()) : 0.f;
            if (A.bCountsNearby || D.bCountsNearby)
            {
                A.bIsolatedTarget = true;
                A.bHighestHealthTarget = true;
                A.bAllyTarget = false;
                D.NearbyFoes = 0;
                for (const FCombatRoundUnitView& Other : View.Units)
                {
                    if (!IsValid(Other.Unit) || !Other.Unit->IsUnitAlive()
                        || Other.UnitId == Entry.UnitId) continue;
                    const double Range = FVector::DistSquared2D(Other.Unit->GetActorLocation(), Target->GetActorLocation());
                    if (Other.bEnemy == Entry.bEnemy && Other.HP > Entry.HP) A.bHighestHealthTarget = false;
                    if (Other.bEnemy != Entry.bEnemy && Other.Unit != Source
                        && Other.Command.TargetUnitId == Entry.UnitId
                        && !CombatRoundRules::IsTerminal(Other.ActionPhase)) A.bAllyTarget = true;
                    if (Other.bEnemy == Entry.bEnemy && Range <= FMath::Square(300.0)) A.bIsolatedTarget = false;
                    if (Other.bEnemy != Entry.bEnemy && Range <= FMath::Square(200.0)) ++D.NearbyFoes;
                }
            }
            if (!A.HitRules.IsEmpty())
            {
                // Data-defined item effects read how many foes are left and how many this cast reaches.
                // 데이터 정의 장비 효과는 남은 적 수와 이번 시전의 범위 안 적 수를 조건으로 씁니다.
                A.LivingFoes = 0;
                for (const FCombatRoundUnitView& Foe : View.Units)
                {
                    if (Foe.bEnemy == Entry.bEnemy
                        && IsValid(Foe.Unit)
                        && Foe.Unit->IsUnitAlive()) ++A.LivingFoes;
                }
                if (A.bCountsReach && A.Contacts.IsEmpty())
                {
                    const int32 Primary = FindUnitIndex(View.Units[SourceIndex].Command.TargetUnitId);
                    CombatSkillVariants::MeetsTargetRule(View, SourceIndex, View.Units.IsValidIndex(Primary) ? Primary : Index, Skill, &A.CastReach);
                }
            }
            ModifyEquipmentHit(SourceIndex, Index, HitSkill, bPhysical);
            CombatItemPassives::AdjustHit(A, D, View.Units[SourceIndex], Entry, HitSkill, SimulationTime, bPhysical, bCold);
            // Spend the cast's bonus on one direct contact. No second damage effect is created.
            // 이 시전의 첫 직접 적중에만 강화를 소모하며 별도 피해 효과를 만들지 않습니다.
            if (!A.ShieldLinks.Boosts.IsEmpty() && A.ShieldLinks.Cast == Skill.SkillId)
            {
                Boosts = MoveTemp(A.ShieldLinks.Boosts);
                if (HitSkill.Power > 0.f) for (const auto& Boost : Boosts) Bonus += Boost.Power;
                HitSkill.Power += Bonus;
            }
        }
        else
        {
            if (HitSkill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal))
            {
                HitSkill.Power = D.HealScale * CombatItemPassives::AdjustHealing(A, D, Entry, HitSkill.Power, SimulationTime);
                D.HealScale = 1.f;
            }
            HitSkill.Power += CombatItemPassives::SupportBonus(A, HitSkill, SourceIndex == Index);
            TriggerMonsterRules(RunItemHitRules::EEvent::Support, SourceIndex, Index, FGameplayTag(), 0, &HitSkill);
        }
    }
    if (bEquipment && bDirectDamage)
    {
        Inn.Modify(SourceIndex, Index, HitSkill, HitSkill.Power);
        FixedEvents.Modify(SourceIndex, HitSkill.Power);
        EarlyEvents.Hit(Index, SourceIndex, HitSkill);
        FairEvents.Modify(SourceIndex, Index, HitSkill);
        Companions.Damage(*this, SourceIndex, Index, bPhysical, HitSkill.Power);
        MiddleEvents.Damage(SourceIndex, Index, HitSkill.Power);
    }
    if (bShadow)
    {
        HitSkill.Name = FText::FromString(TEXT("그림자 · ") + HitSkill.Name.ToString());
        HitSkill.Power *= 0.5f;
    }
    const float LinkedPower = HitSkill.Power;
    if (bDirectDamage) HitSkill.Power = ScaleTownDamage(SourceIndex, Index, HitSkill.Power, &HitSkill);
    const float Reflected = bDirectDamage && bPhysical ? MitigateNormalHit(Index, HitSkill, bEquipment ? Passives[SourceIndex].ArmorIgnore : 0.f) : 0.f;
    // Marks and splash use only the unboosted hit. Keep the mitigated bonus on the original target.
    // 표식과 주변 피해는 원래 타격으로만 계산하고 방어 적용을 마친 강화분은 본래 대상에게만 더합니다.
    float ScaledBonus = Bonus > 0.f && LinkedPower > 0.f ? Bonus * HitSkill.Power / LinkedPower : 0.f;
    HitSkill.Power -= ScaledBonus;
    if (bAutoBattle) CombatSkillVariants::BeforeHit(VariantStates, View, Source->UnitIndex, Index, HitSkill, SimulationTime);
    if (InscribedStatus == ProjectACombatTags::Status_Burning)
    {
        // Convert the final spell and its linked power once, before splash, interception or direct HP loss.
        // 주변 피해·가로채기·즉시 HP 감소 전에 최종 주문 위력과 연계분을 한 번만 화상으로 바꿉니다.
        HitSkill.Power += ScaledBonus;
        ScaledBonus = 0.f;
        const int32 Amount = RunInscription::ConvertPower(HitSkill.Power);
        TArray<FCombatStatusApplication> Burn;
        CombatItemPassives::Add(Burn, InscribedStatus, Amount);
        if (bEquipment) CombatItemPassives::LimitStatuses(Passives[SourceIndex], Passives[Index], Entry, Burn, SimulationTime);
        for (const auto& Rider : Burn) CombatItemPassives::Add(HitSkill, Rider.Status, Rider.Value);
    }
    int32 Splash = INDEX_NONE;
    float SplashPower = 0.f;
    if (bEquipment
        && bDirectDamage
        && Passives[SourceIndex].Has("Splash")
        && Passives[SourceIndex].Contacts.Num() == 1)
    {
        Splash = FindAdjacentUnit(Index, 300.f);
        if (Splash != INDEX_NONE && Passives[SourceIndex].Use("Splash", SimulationTime))
        {
            SplashPower = FMath::Min(Passives[SourceIndex].Amount("Splash"), HitSkill.Power * 0.45f);
            HitSkill.Power *= 0.85f;
        }
    }
    if (bEquipment && bDirectDamage)
    {
        HitSkill.Power += ScaledBonus;
        const float BeforeSharing = HitSkill.Power;
        Inn.Guard(SourceIndex, Index, HitSkill, HitSkill.Power);
        FairEvents.Share(SourceIndex, Index, HitSkill.Power);
        ShareEquipmentDamage(Index, Source, HitSkill.Power);
        if (Passives.IsValidIndex(Index)) CombatItemPassives::LimitTrialDamage(Passives[Index], HitSkill.Power);
        FixedEvents.Prism(SourceIndex, Index, bPhysical, HitSkill.Power);
        if (BeforeSharing > 0.f) ScaledBonus *= HitSkill.Power / BeforeSharing;
    }
    const float Unboosted = FMath::Max(0.f, HitSkill.Power - ScaledBonus);
    if (bDirectDamage) PreventFatal(Index, HitSkill.Power);
    const float BeforeEffect = Bonus > 0.f ? Target->GetAttributeSet()->GetHP() + Target->GetAttributeSet()->GetShield() : 0.f;
    if (!CombatSkillExecution::ApplyEffect(Source, Target, HitSkill)) return;
    if (Bonus > 0.f)
    {
        // Credit only the extra loss that reached shield or HP, excluding overkill and cancelled hits.
        // 초과 피해와 무효화된 타격을 빼고 보호막이나 HP를 실제로 더 깎은 부분만 기록합니다.
        const float Loss = BeforeEffect - Target->GetAttributeSet()->GetHP() - Target->GetAttributeSet()->GetShield();
        const float Added = FMath::Clamp(Loss - Unboosted, 0.f, ScaledBonus);
        for (const auto& Boost : Boosts) CombatReport.RecordLink(Boost.Giver, Boost.Recipient, ECombatLinkKind::BonusDamage, Added * Boost.Power / Bonus);
    }
    const float Burst = bEquipment && bDirectDamage ? CombatItemPassives::ResolveBoltBurst(Passives[SourceIndex], HitSkill) : 0.f;
    if (bDirectDamage) CombatSkillExecution::ApplyHotSpringDamage(Source, Target);
    if (bDirectDamage) RevealTownUnit(Index);
    TArray<RunWeaponActives::FSpreadStatus> Spread;
    int32 Relayed = INDEX_NONE;
    RunWeaponActives::AfterHit(View, Source, Entry, HitSkill, bEquipment ? &Spread : nullptr, &Relayed);
    if (bEquipment && View.Units.IsValidIndex(Relayed)) CombatItemPassives::Grant(View.Units[Relayed], Passives[SourceIndex].Amount("SpringShare"), false, Source);
    for (const RunWeaponActives::FSpreadStatus& Nearby : Spread)
    {
        // Statuses spread to nearby units pass the same gear bonuses, protection and source records as a direct hit.
        // 주변으로 퍼뜨리는 상태도 직접 적중과 같은 장비 추가량·방어·부여자 기록을 거칩니다.
        FCombatRoundSkill Carrier;
        Carrier.EffectTags = HitSkill.EffectTags;
        Carrier.StatusApplications.Add(Nearby.Status);
        CombatItemPassives::LimitStatuses(Passives[SourceIndex], Passives[Nearby.UnitIndex], View.Units[Nearby.UnitIndex], Carrier.StatusApplications, SimulationTime);
        ApplyStatusesFromHit(Nearby.UnitIndex, Carrier, SourceIndex);
    }
    if (Entry.bInterruptRequested)
    {
        Entry.bInterruptRequested = false;
        if (Entry.ActionPhase == ECombatRoundActionPhase::Casting
            && Actions.IsValidIndex(Index)
            && !Actions[Index].bReleased)
        {
            FinishAction(Index, true, FText::FromString(TEXT("시전 차단")));
            if (bEquipment)
            {
                CombatItemPassives::ResolveInterrupt(Passives[SourceIndex], View.Units[SourceIndex]);
                TriggerMonsterRules(RunItemHitRules::EEvent::Interrupt, SourceIndex, Index, FGameplayTag(), 0, &HitSkill);
            }
        }
    }
    if (Actions.IsValidIndex(SourceIndex)) Actions[SourceIndex].bHasSkillImpact = true;
    // Remember the last enemy that damaged the target for the helmet attacker lines.
    // 투구 공격자 줄을 위해 대상에게 마지막으로 피해를 준 적을 기억합니다.
    if (bDirectDamage
        && View.Units.IsValidIndex(SourceIndex)
        && View.Units[SourceIndex].bEnemy != Entry.bEnemy
        && LastAttackerUnitId.IsValidIndex(Index))
    {
        LastAttackerUnitId[Index] = View.Units[SourceIndex].UnitId;
        Entry.LastAttackerId = LastAttackerUnitId[Index];
    }
    Entry.HP = Target->GetAttributeSet() ? Target->GetAttributeSet()->GetHP() : 0.f;
    if (bDirectDamage && CombatReport.Units.IsValidIndex(Index))
    {
        auto& Row = CombatReport.Units[Index];
        float& Loss = bPhysical ? Row.PhysicalLoss : Row.MagicalLoss;
        Loss += FMath::Max(0.f, HealthBefore - Entry.HP);
    }
    if (bEquipment && bDirectDamage)
    {
        const float RemainingShield = Target->GetAttributeSet() ? Target->GetAttributeSet()->GetShield() : 0.f;
        FixedEvents.Impact(SourceIndex, Index, HealthBefore + ShieldBefore - Entry.HP - RemainingShield);
    }
    if (bEquipment) Inn.Impact(SourceIndex, Index, HitSkill, HealthBefore, ShieldBefore, bDirectDamage);
    if (bEquipment && bDirectDamage)
    {
        const float CurrentShield = Target->GetAttributeSet() ? Target->GetAttributeSet()->GetShield() : 0.f;
        MiddleEvents.Impact(SourceIndex, Index, FMath::Max(0.f, HealthBefore - Entry.HP) + FMath::Max(0.f, ShieldBefore - CurrentShield));
    }
    if (!Target->IsUnitAlive())
    {
        RecordTownKill(Index, SourceIndex);
        CombatItemPassives::TrialKill(Passives, View, SourceIndex, Index);
        Inn.Death(Index, SourceIndex);
        EarlyEvents.Death(Index);
        FairEvents.Death(Index);
    }
    if (bEquipment)
    {
        if (bDirectDamage && TownRules.IsValidIndex(SourceIndex)
            && TownRules[SourceIndex].Leech > 0.f) CombatItemPassives::Leech(Passives[SourceIndex], View.Units[SourceIndex], (HealthBefore - Entry.HP) * TownRules[SourceIndex].Leech, SimulationTime);
        HandleEquipmentImpact(Index, SourceIndex, HitSkill, HealthBefore, ShieldBefore, bDirectDamage);
        RememberEquipmentHit(SourceIndex, Index, HitSkill, HealthBefore, bDirectDamage);
    }
    if (Reflected > 0.f && Passives[Index].Use("Reflect", SimulationTime)) ApplyStatusDamage(SourceIndex, Target, ProjectACombatTags::Skill_Element_Physical, ScaleNormalDamage(SourceIndex, Reflected), TEXT("피해 반사"), nullptr, ECombatReportOrigin::Reflect);
    if (SplashPower > 0.f)
    {
        if (Shot && View.Units.IsValidIndex(Splash)) Shot->SplashHits.Add(View.Units[Splash].Unit.Get());
        ApplyStatusDamage(Splash, Source, ProjectACombatTags::Skill_Attack_Magic, SplashPower, TEXT("마법 파편"));
    }
    // A charged bolt bursts on its first target and damages every other living unit of that team within the burst radius.
    // 충전된 마력탄은 첫 대상에서 터져 폭발 반경 안에 있는 같은 편의 다른 생존 유닛에게도 피해를 줍니다.
    for (int32 Other = 0; Burst > 0.f && Other < View.Units.Num(); ++Other)
    {
        const FCombatRoundUnitView& Near = View.Units[Other];
        if (Other == Index
            || Near.bEnemy != Entry.bEnemy
            || !IsValid(Near.Unit)
            || !Near.Unit->IsUnitAlive()) continue;
        const double Range = FVector::Dist2D(Target->GetActorLocation(), Near.Unit->GetActorLocation());
        if (Range > CombatItemPassives::BoltBurstRadiusCm) continue;
        if (Shot) Shot->SplashHits.Add(Near.Unit.Get());
        ApplyStatusDamage(Other, Source, ProjectACombatTags::Skill_Attack_Magic, Burst, TEXT("마력탄 폭발"));
    }
    if (bEquipment && bDirectDamage)
    {
        if (HitSkill.AmmoCost > 0) ResolveQuiverHit(Index, SourceIndex, Source, HitSkill.Power);
        if (ACombatRoundProjectile::IsReportingReturnHit()) CombatItemPassives::SlowOnReturn(Passives[SourceIndex], Passives[Index], SimulationTime);
    }
    if (bEquipment && !Target->IsUnitAlive()) SpreadBurnOnDeath(Index);
    if (!Target->IsUnitAlive())
    {
        // The first ally death grants a single chance to target its killer.
        // 첫 아군 사망 후 처치자를 한 번만 우선 대상으로 삼습니다.
        for (int32 AllyIndex = 0; AllyIndex < AutoChoiceMemory.Num(); ++AllyIndex)
        {
            FCombatAutoChoiceMemory& Memory = AutoChoiceMemory[AllyIndex];
            if (Memory.bAllyLost
                || !View.Units.IsValidIndex(AllyIndex)
                || View.Units[AllyIndex].bEnemy != Entry.bEnemy) continue;
            Memory.bAllyLost = true;
            if (View.Units.IsValidIndex(SourceIndex) && View.Units[SourceIndex].bEnemy != Entry.bEnemy) Memory.RevengeTargetId = View.Units[SourceIndex].UnitId;
        }
        Entry.ActionPhase = ECombatRoundActionPhase::Cancelled;
        Entry.Status = FText::FromString(TEXT("사망으로 남은 행동 취소"));
    }
    UE_LOG(LogProjectA, Log, TEXT("[Round] Round=%d Time=%.2f Source=%d Target=%d Damage=%.1f / 서버 피격"), View.RoundNumber, SimulationTime, Source->UnitIndex, Target->UnitIndex, HitSkill.Power);
    if (Shock.Power > 0)
    {
        if (bEquipment && Inn.ExtendShock(SourceIndex) && !Shock.bFocused)
        {
            for (int32 Other = 0; Other < View.Units.Num(); ++Other)
            {
                const auto& Foe = View.Units[Other];
                if (Foe.bEnemy != Entry.bEnemy || !IsValid(Foe.Unit) || !Foe.Unit->IsUnitAlive()) continue;
                if (FVector::DistSquared2D(Target->GetActorLocation(), Foe.Unit->GetActorLocation()) <= 62500.0) Shock.Targets.AddUnique(Other);
            }
        }
        DischargeShock(Index, SourceIndex, Source, Target, bEquipment, Shock);
    }
    if (Target->IsUnitAlive())
    {
        ApplyStatusesFromHit(Index, HitSkill, SourceIndex);
        if (bDirectDamage) ApplyEnemyHitStatuses(Index, SourceIndex);
        if (bDirectDamage && bEquipment) FCombatCompanions::Hammer(*this, SourceIndex, Index);
    }
    // Resolve burn spread and shock discharge before removing the dead unit's remaining statuses and GAS tags.
    // 화상 전파와 감전 방전을 마친 뒤 사망한 유닛의 남은 상태와 GAS 태그를 정리합니다.
    else if (!Entry.Statuses.IsEmpty()) ClearStatuses(Index);
    // Push a surviving target only after damage, statuses and interrupts resolved at the impact position.
    // 피해·상태·시전 차단을 피격 위치에서 모두 처리한 뒤 생존한 대상만 밀어냅니다.
    if (bDirectDamage
        && !FMath::IsNearlyZero(HitSkill.KnockbackCm)
        && Target->IsUnitAlive()) StartKnockback(Index, Source, HitSkill.KnockbackCm);
}

void ACombatRoundCoordinator::DischargeShock(int32 Index, int32 SourceIndex, AUnitBase* Source, AUnitBase* Target, bool bEquipment, FShockDischarge& Shock)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    // One discharge per shock: remove it first, then damage every captured unit once without recursion.
    // 감전 하나는 한 번만 방전하며 먼저 제거한 뒤 확보한 유닛마다 재귀 없이 한 번씩 피해를 줍니다.
#if WITH_DEV_AUTOMATION_TESTS
    Entry.ConsumedStatuses.FindOrAdd(ProjectACombatTags::Status_Shocked) += Shock.Power;
#endif
    CombatStatusRules::Remove(Entry.Statuses, ProjectACombatTags::Status_Shocked);
    CombatStatusRules::SyncOwnedTags(Target, Entry.Statuses);
    float Damage = static_cast<float>(Shock.Power);
    // The unit that applied this shock owns the effects worded as "my shock".
    // ‘내가 건 감전’으로 적힌 효과는 이 감전을 건 유닛의 것입니다.
    const int32 EffectOwnerIndex = bEquipment ? FindUnitIndex(Passives[Index].ShockSource) : INDEX_NONE;
    if (bEquipment) TriggerMonsterRules(RunItemHitRules::EEvent::Discharge, SourceIndex, Index);
    const CombatItemPassives::FState* Applier = Passives.IsValidIndex(EffectOwnerIndex) ? &Passives[EffectOwnerIndex] : nullptr;
    if (bEquipment)
    {
        CombatItemPassives::FState& A = Passives[SourceIndex];
        if (Applier && Applier->Has("ShockResist")) Damage *= 1.2f;
        if (A.Has("FocusedShock") || Shock.bFocused)
        {
            Shock.Targets.SetNum(1);
            Damage *= 1.75f;
        }
        else if (Applier && Applier->Has("Conduct"))
        {
            int32 Extra = INDEX_NONE;
            double Best = 150.0;
            for (int32 Other = 0; Other < View.Units.Num(); ++Other)
            {
                const FCombatRoundUnitView& Candidate = View.Units[Other];
                if (Candidate.bEnemy != Entry.bEnemy
                    || !IsValid(Candidate.Unit)
                    || !Candidate.Unit->IsUnitAlive()) continue;
                const double Range = FVector::Dist2D(Target->GetActorLocation(), Candidate.Unit->GetActorLocation());
                if (Range <= CombatStatusRules::ShockRadiusCm || Range > Best) continue;
                Extra = Other;
                Best = Range;
            }
            if (Extra != INDEX_NONE) Shock.Targets.AddUnique(Extra);
        }
        if (A.Use("ShockShield", SimulationTime)) CombatItemPassives::Grant(View.Units[SourceIndex], A.Amount("ShockShield"));
        if (A.Use("ShockHaste", SimulationTime))
        {
            A.NextDamage += A.Amount("ShockHaste");
            A.BoostUntil = SimulationTime + 4.0;
        }
    }
    const bool bEcho = Passives.IsValidIndex(EffectOwnerIndex) && Passives[EffectOwnerIndex].UseOnTarget("EchoShock", Entry.UnitId, SimulationTime);
    if (bEquipment) Passives[Index].ShockSource = INDEX_NONE;
    int32 Struck = 0;
    for (const int32 ShockIndex : Shock.Targets)
    {
        if (IsValid(View.Units[ShockIndex].Unit) && View.Units[ShockIndex].Unit->IsUnitAlive()) ++Struck;
        ApplyStatusDamage(ShockIndex, Source, ProjectACombatTags::Status_Shocked, Damage);
        if (bEcho) ApplyStatusDamage(ShockIndex, View.Units[EffectOwnerIndex].Unit, ProjectACombatTags::Status_Shocked, Damage * 0.6f, TEXT("감전 메아리"));
    }
    // A discharge that struck two or more units charges the discharger's next attack once; charges do not stack.
    // 방전이 둘 이상을 맞히면 터뜨린 유닛의 다음 공격을 한 번 강화하며 중복 충전하지 않습니다.
    if (bEquipment
        && Struck >= 2
        && Passives[SourceIndex].Has("ShockOpening")) Passives[SourceIndex].NextMultiplier = FMath::Max(Passives[SourceIndex].NextMultiplier, 1.3f);
}

void ACombatRoundCoordinator::ApplyEnemyHitStatuses(int32 Index, int32 SourceIndex)
{
    if (!bAutoBattle
        || !View.Units.IsValidIndex(SourceIndex)
        || !View.Units[SourceIndex].bEnemy
        || View.Units[SourceIndex].CompanionTag.IsValid()
        || View.Units[Index].bEnemy) return;
    // A separate carrier keeps the town's status out of the skill's own per-cast status limits.
    // 마을의 상태는 별도로 실어 스킬의 시전당 상태 제한에 걸리지 않게 합니다.
    FCombatRoundSkill Carrier;
    for (int32 Status = 0; Status < EnemyHitStatuses.Num(); ++Status)
    {
        const int32 Slot = Index * EnemyHitStatuses.Num() + Status;
        if (!EnemyHitStatusReadyAt.IsValidIndex(Slot) || SimulationTime + 0.00001 < EnemyHitStatusReadyAt[Slot]) continue;
        const FRunTownEnemyStatus& Entry = EnemyHitStatuses[Status];
        EnemyHitStatusReadyAt[Slot] = SimulationTime + Entry.IntervalSeconds;
        Carrier.StatusApplications.Add({Entry.StatusTag, Entry.Value});
    }
    if (Carrier.StatusApplications.IsEmpty()) return;
    if (Passives.IsValidIndex(SourceIndex) && Passives.IsValidIndex(Index)) CombatItemPassives::LimitStatuses(Passives[SourceIndex], Passives[Index], View.Units[Index], Carrier.StatusApplications, SimulationTime);
    ApplyStatusesFromHit(Index, Carrier, SourceIndex);
}

float ACombatRoundCoordinator::MitigateNormalHit(int32 Index, FCombatRoundSkill& Hit, float Ignored)
{
    const FCombatRoundUnitView& Entry = View.Units[Index];
    const AUnitBase* Target = Entry.Unit;
    if (!IsValid(Target)) return 0.f;
    // Quest monsters wear no equipment and bring their own armor instead.
    // 퀘스트 몬스터는 장비를 착용하지 않는 대신 자기 방어도를 씁니다.
    const bool bGeared = Target->CharacterEquipment && Target->CharacterEquipment->HasEquipmentLoadout();
    const float MealPenalty = Inn.ArmorPenalty(Index);
    if (!bGeared && Target->NaturalArmor == 0.f && MealPenalty == 0.f) return 0.f;
    TConstArrayView<FRunEquipmentVisual> Gear;
    if (bGeared) Gear = Target->CharacterEquipment->GetEquipment();
    const CombatItemPassives::FState* Defense = bAutoBattle && Passives.IsValidIndex(Index) ? &Passives[Index] : nullptr;
    // A guard captain or an escort with no living ally left to protect hardens instead.
    // 지킬 아군이 남지 않은 수호대장과 호위는 대신 자신의 방어를 높입니다.
    const bool bAlone = Defense && FindAdjacentUnit(Index, MAX_flt) == INDEX_NONE;
    const float Solo = bAlone ? Defense->Amount("Lone") + (Defense->Has("Sharing") ? CombatItemPassives::LastGuardArmor : 0.f) : 0.f;
    const float Innate = Target->NaturalArmor + (TownRules.IsValidIndex(Index) ? TownRules[Index].Armor : 0.f) + Solo - MealPenalty;
    return CombatItemPassives::MitigatePhysicalHit(Gear, Defense, Entry, Hit, SimulationTime, Ignored, Innate);
}

float ACombatRoundCoordinator::ScaleNormalDamage(int32 Index, float Power)
{
    if (!View.Units.IsValidIndex(Index)) return Power;
    // Indirect normal damage carries no skill tags, so it never reflects again or ignores armor.
    // 간접 일반 피해는 스킬 태그가 없어 다시 반사되지 않고 방어도를 무시하지도 않습니다.
    FCombatRoundSkill Carrier;
    Carrier.Power = Power;
    MitigateNormalHit(Index, Carrier, 0.f);
    return Carrier.Power;
}
