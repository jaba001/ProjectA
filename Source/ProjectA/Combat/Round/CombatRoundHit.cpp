#include "Combat/Round/CombatRoundCoordinator.h"
#include "ProjectA.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunWeaponActives.h"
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

void ACombatRoundCoordinator::ApplyHit(AUnitBase* Source, AUnitBase* Target, const FCombatRoundSkill& Skill)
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
    const bool bEquipment = bAutoBattle
        && Passives.IsValidIndex(Index)
        && Passives.IsValidIndex(SourceIndex);
    const bool bCanShock = bDirectDamage
        && (!bEquipment
            || !Passives[SourceIndex].Contacts.Contains(Entry.UnitId));
    FShockDischarge Shock(View, Index, Skill, bCanShock);
    FCombatRoundSkill HitSkill = Skill;
    // Strength or Intelligence adds a flat amount per hit target only to direct damage of tagged melee or magic skills.
    // 힘·지능은 근접·마법 태그 스킬의 직접 피해에만 맞은 대상마다 고정값으로 더합니다.
    if (bDirectDamage)
    {
        if (Source->CharacterEquipment
            && Source->CharacterEquipment->HasEquipmentLoadout()
            && !CombatSkillExecution::ResolveEquippedPower(Source->CharacterEquipment->GetEquipment(), HitSkill)) return;
        const FGameplayTagContainer& StatTags = Skill.Variant.UnitId == INDEX_NONE ? Skill.EffectTags : Skill.Variant.OriginalTags;
        float StatBonus = Source->GetAttackStatBonus(StatTags);
        if (bEquipment && StatTags.HasTag(Passives[SourceIndex].Extra.BonusStat)) StatBonus += Passives[SourceIndex].Extra.StatBonus;
        HitSkill.Power = (HitSkill.Power + StatBonus) * CombatSkillVariants::DamageScale(Skill, Entry);
        if (View.Units.IsValidIndex(SourceIndex) && View.Units[SourceIndex].bEnemy) HitSkill.Power *= EnemyAttack.DamageScale;
        RunWeaponActives::PrepareHit(View, Source, Entry, HitSkill);
    }
    const bool bPhysical = CombatSkillExecution::IsPhysical(Skill.EffectTags);
    const float HealthBefore = Entry.HP;
    const float ShieldBefore = Target->GetAttributeSet() ? Target->GetAttributeSet()->GetShield() : 0.f;
    if (bEquipment)
    {
        CombatItemPassives::FState& A = Passives[SourceIndex];
        CombatItemPassives::FState& D = Passives[Index];
        if (bDirectDamage)
        {
            ModifyEquipmentHit(SourceIndex, Index, HitSkill, bPhysical);
            CombatItemPassives::AdjustHit(A, D, View.Units[SourceIndex], Entry, HitSkill, SimulationTime, bPhysical);
        }
        else if (HitSkill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal))
        {
            HitSkill.Power = CombatItemPassives::AdjustHealing(A, D, Entry, HitSkill.Power, SimulationTime);
        }
    }
    float Reflected = 0.f;
    if (bDirectDamage
        && bPhysical
        && Target->CharacterEquipment
        && Target->CharacterEquipment->HasEquipmentLoadout())
    {
        const CombatItemPassives::FState* Defense = bEquipment ? &Passives[Index] : nullptr;
        Reflected = CombatItemPassives::MitigatePhysicalHit(Target->CharacterEquipment->GetEquipment(), Defense, Entry, HitSkill, SimulationTime);
    }
    if (bAutoBattle) CombatSkillVariants::BeforeHit(VariantStates, View, Source->UnitIndex, Index, HitSkill, SimulationTime);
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
    if (bDirectDamage) PreventFatal(Index, HitSkill.Power);
    if (!CombatSkillExecution::ApplyEffect(Source, Target, HitSkill)) return;
    if (bDirectDamage) CombatSkillExecution::ApplyHotSpringDamage(Source, Target);
    RunWeaponActives::AfterHit(View, Source, Entry, HitSkill);
    if (Entry.bInterruptRequested)
    {
        Entry.bInterruptRequested = false;
        if (Entry.ActionPhase == ECombatRoundActionPhase::Casting
            && Actions.IsValidIndex(Index)
            && !Actions[Index].bReleased) FinishAction(Index, true, FText::FromString(TEXT("시전 차단")));
    }
    if (Actions.IsValidIndex(SourceIndex)) Actions[SourceIndex].bHasSkillImpact = true;
    // Remember the last enemy that damaged the target for the helmet attacker lines.
    // 투구 공격자 줄을 위해 대상에게 마지막으로 피해를 준 적을 기억합니다.
    if (bDirectDamage
        && View.Units.IsValidIndex(SourceIndex)
        && View.Units[SourceIndex].bEnemy != Entry.bEnemy
        && LastAttackerUnitId.IsValidIndex(Index)) LastAttackerUnitId[Index] = View.Units[SourceIndex].UnitId;
    Entry.HP = Target->GetAttributeSet() ? Target->GetAttributeSet()->GetHP() : 0.f;
    if (bEquipment)
    {
        HandleEquipmentImpact(Index, SourceIndex, HitSkill, HealthBefore, ShieldBefore, bDirectDamage);
        RememberEquipmentHit(SourceIndex, Index, HitSkill, HealthBefore, bDirectDamage);
    }
    if (Reflected > 0.f && Passives[Index].Use("Reflect", SimulationTime)) ApplyStatusDamage(SourceIndex, Target, ProjectACombatTags::Skill_Element_Physical, Reflected, TEXT("피해 반사"));
    if (SplashPower > 0.f) ApplyStatusDamage(Splash, Source, ProjectACombatTags::Skill_Attack_Magic, SplashPower, TEXT("마법 파편"));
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
    if (Shock.Power > 0) DischargeShock(Index, SourceIndex, Source, Target, bEquipment, Shock);
    if (Target->IsUnitAlive())
    {
        ApplyStatusesFromHit(Index, HitSkill, SourceIndex);
        if (bEquipment
            && Passives[SourceIndex].Has("Freeze")
            && Passives[Index].CanFreeze(SimulationTime)
            && HitSkill.StatusApplications.ContainsByPredicate([](const auto& App) { return App.Status == ProjectACombatTags::Status_Chilled; }))
        {
            const int32 Cold = CombatStatusRules::GetValue(Entry.Statuses, ProjectACombatTags::Status_Chilled);
            if (Cold >= 3)
            {
                CombatStatusRules::Remove(Entry.Statuses, ProjectACombatTags::Status_Chilled);
                CombatStatusRules::AddValueStatus(Entry.Statuses, ProjectACombatTags::Status_Chilled, Cold - 3, StatusTuning);
                FCombatRoundSkill Freeze;
                CombatItemPassives::Add(Freeze, ProjectACombatTags::Status_Frozen, 1);
                ApplyStatusesFromHit(Index, Freeze, SourceIndex);
            }
        }
    }
    // Resolve burn spread and shock discharge before removing the dead unit's remaining statuses and GAS tags.
    // 화상 전파와 감전 방전을 마친 뒤 사망한 유닛의 남은 상태와 GAS 태그를 정리합니다.
    else if (!Entry.Statuses.IsEmpty()) ClearStatuses(Index);
}

void ACombatRoundCoordinator::DischargeShock(int32 Index, int32 SourceIndex, AUnitBase* Source, AUnitBase* Target, bool bEquipment, FShockDischarge& Shock)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    // One discharge per shock: remove it first, then damage every captured unit once without recursion.
    // 감전 하나는 한 번만 방전하며 먼저 제거한 뒤 확보한 유닛마다 재귀 없이 한 번씩 피해를 줍니다.
    CombatStatusRules::Remove(Entry.Statuses, ProjectACombatTags::Status_Shocked);
    CombatStatusRules::SyncOwnedTags(Target, Entry.Statuses);
    float Damage = static_cast<float>(Shock.Power);
    if (bEquipment)
    {
        CombatItemPassives::FState& A = Passives[SourceIndex];
        if (A.Has("FocusedShock") || Shock.bFocused)
        {
            Shock.Targets.SetNum(1);
            Damage *= 1.75f;
        }
        else if (A.Has("Conduct"))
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
    const int32 EffectOwnerIndex = bEquipment ? FindUnitIndex(Passives[Index].ShockSource) : INDEX_NONE;
    const bool bEcho = Passives.IsValidIndex(EffectOwnerIndex) && Passives[EffectOwnerIndex].UseOnTarget("EchoShock", Entry.UnitId, SimulationTime);
    if (bEquipment) Passives[Index].ShockSource = INDEX_NONE;
    for (const int32 ShockIndex : Shock.Targets)
    {
        ApplyStatusDamage(ShockIndex, Source, ProjectACombatTags::Status_Shocked, Damage);
        if (bEcho) ApplyStatusDamage(ShockIndex, View.Units[EffectOwnerIndex].Unit, ProjectACombatTags::Status_Shocked, Damage * 0.6f, TEXT("감전 메아리"));
    }
}
