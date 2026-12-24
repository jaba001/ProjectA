#include "Combat/Round/CombatRoundCoordinator.h"
#include "AbilitySystemComponent.h"
#include "GAS/CombatGameplayTags.h"
#include "Types/ProjectARandom.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"

void ACombatRoundCoordinator::StartTownEffects()
{
    TownRandom.Initialize(ProjectARandom::NewSeed());
    NextTownDrainSecond = 1;
    LastTownSkill.Init(NAME_None, View.Units.Num());
    TownRules.Reset(View.Units.Num());
    TownStates.Reset();
    TownStates.SetNum(View.Units.Num());
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        const RunTownEffects::FRule& Rule = TownRules.Add_GetRef(IsValid(Entry.Unit) ? RunTownEffects::Combine(Entry.Unit->GetTownEffects()) : RunTownEffects::FRule());
        if (!IsValid(Entry.Unit)) continue;
        Entry.Unit->SetTownForm(ETownForm::None, false);
        if (Entry.Unit->IsUnitAlive())
        {
            FTownState& State = TownStates[Index];
            const double SealEnd = SimulationTime + Rule.SealSeconds;
            // Stealth starts when the unit leaves its cocoon.
            // 은신은 고치에서 나온 때부터 셉니다.
            if (Rule.StealthSeconds > 0.f) State.StealthUntil = SealEnd + Rule.StealthSeconds;
            if (Rule.SealSeconds > 0.f)
            {
                State.SealUntil = SealEnd;
                if (ActionBlockedUntil.IsValidIndex(Index)) ActionBlockedUntil[Index] = State.SealUntil;
                Entry.Unit->SetTownForm(ETownForm::Cocoon, false);
            }
        }
        if (Rule.Immunities.HasTagExact(ProjectACombatTags::Status_Poisoned)) continue;
        if (Entry.Unit->OpeningPoison <= 0 || !Entry.Unit->IsUnitAlive()) continue;
        CombatStatusRules::AddValueStatus(Entry.Statuses, ProjectACombatTags::Status_Poisoned, Entry.Unit->OpeningPoison, StatusTuning);
        CombatStatusRules::SyncOwnedTags(Entry.Unit, Entry.Statuses);
    }
    UpdateTownForms();
}

void ACombatRoundCoordinator::UpdateTownForms()
{
    const auto IsLiving = [this](int32 Index) { return IsValid(View.Units[Index].Unit) && View.Units[Index].Unit->IsUnitAlive(); };
    for (int32 Index = 0; Index < TownStates.Num(); ++Index)
    {
        FTownState& State = TownStates[Index];
        const RunTownEffects::FRule& Rule = TownRules[Index];
        if (!IsLiving(Index) || SimulationTime < State.SealUntil) continue;
        FCombatRoundUnitView& Entry = View.Units[Index];
        AUnitBase* Unit = Entry.Unit;
        if (Unit->GetTownForm() == ETownForm::Cocoon) Unit->SetTownForm(ETownForm::None, false);
        const bool bStealth = State.StealthUntil > 0.0 && SimulationTime < State.StealthUntil;
        if (bStealth != State.bHidden)
        {
            State.bHidden = bStealth;
            Unit->SetTownForm(Unit->GetTownForm(), bStealth);
        }
        const UAS_Unit* Attributes = Unit->GetAttributeSet();
        if (State.bTransformed || Rule.FormHP <= 0.f || !Attributes
            || Attributes->GetHP() > Attributes->GetMaxHP() * Rule.FormHP) continue;
        // The transformation lasts until the combat ends, even when healing raises the HP again.
        // 변신은 HP를 다시 회복해도 전투가 끝날 때까지 유지됩니다.
        State.bTransformed = true;
        UAbilitySystemComponent* Abilities = Unit->GetAbilitySystemComponent();
        Abilities->SetNumericAttributeBase(UAS_Unit::GetStrengthAttribute(), Attributes->GetStrength() + Rule.FormStrength);
        Abilities->SetNumericAttributeBase(UAS_Unit::GetSpeedAttribute(), Attributes->GetSpeed() + Rule.FormAgility);
        Entry.Speed = CombatStatusRules::ChilledSpeed(Unit->GetCombatSpeed(), Entry.Statuses, StatusTuning);
        Unit->SetTownForm(ETownForm::Beast, State.bHidden);
    }
    // Stealth ends for a team once no visible ally remains to draw attention.
    // 적의 시선을 끌 숨지 않은 아군이 남지 않으면 그 편의 은신이 풀립니다.
    for (const bool bEnemy : {false, true})
    {
        bool bVisible = false;
        for (int32 Index = 0; Index < TownStates.Num(); ++Index) bVisible |= View.Units[Index].bEnemy == bEnemy && IsLiving(Index) && !TownStates[Index].bHidden;
        for (int32 Index = 0; !bVisible && Index < TownStates.Num(); ++Index) if (View.Units[Index].bEnemy == bEnemy) RevealTownUnit(Index);
    }
}

void ACombatRoundCoordinator::RevealTownUnit(int32 Index)
{
    if (!TownStates.IsValidIndex(Index) || TownStates[Index].StealthUntil <= 0.0) return;
    const bool bWasHidden = TownStates[Index].bHidden;
    TownStates[Index].bHidden = false;
    // Damage taken inside the cocoon does not spend the stealth that starts afterwards.
    // 고치 안에서 받은 피해는 나온 뒤 시작하는 은신을 없애지 않습니다.
    if (!IsTownSealed(Index)) TownStates[Index].StealthUntil = 0.0;
    if (bWasHidden && IsValid(View.Units[Index].Unit)) View.Units[Index].Unit->SetTownForm(View.Units[Index].Unit->GetTownForm(), false);
}

void ACombatRoundCoordinator::SetTownAmbush(int32 Index, bool bAttack)
{
    if (!TownStates.IsValidIndex(Index)) return;
    // The bonus stays with this cast, including projectiles that land after the stealth ended.
    // 은신이 풀린 뒤 맞는 투사체를 포함해 이번 시전 동안 기습을 유지합니다.
    TownStates[Index].bAmbush = bAttack && TownStates[Index].bHidden;
    if (bAttack) RevealTownUnit(Index);
}

bool ACombatRoundCoordinator::IsFreeTownSkill(int32 Index, const FCombatRoundSkill& Skill) const
{
    if (!TownRules.IsValidIndex(Index) || !TownRules[Index].FreeWeapon.IsValid()) return false;
    const AUnitBase* Unit = View.Units[Index].Unit;
    if (!IsValid(Unit) || !Unit->CharacterEquipment) return false;
    return Unit->CharacterEquipment->GetEquipment().ContainsByPredicate([&](const FRunEquipmentVisual& Item)
    {
        if (!Item.ItemTags.HasTag(TownRules[Index].FreeWeapon)) return false;
        return (Skill.DamageWeaponSlot.IsValid() && Skill.DamageWeaponSlot == Item.SlotTag)
            || Item.ItemTags.HasTagExact(FGameplayTag::RequestGameplayTag(Skill.SkillId, false));
    });
}

void ACombatRoundCoordinator::AdvanceTownEffects()
{
    UpdateTownForms();
    if (SimulationTime + 0.00001 < NextTownDrainSecond) return;
    ++NextTownDrainSecond;
    if (GetSurvivalResult() != ECombatResult::None) return;
    // Drain every unit before resolving deaths, so the unit order never decides who survives the same second.
    // 같은 초의 생존 여부가 유닛 순서로 갈리지 않도록 전원의 HP를 줄인 뒤 사망을 처리합니다.
    TArray<int32> Deaths;
    for (int32 Index = 0; Index < TownRules.Num(); ++Index)
    {
        const AUnitBase* Unit = View.Units[Index].Unit;
        if (TownRules[Index].DrainPerSecond <= 0.f || !IsValid(Unit) || !Unit->GetAttributeSet()) continue;
        ApplyStatusDamage(Index, nullptr, ProjectACombatTags::Skill_Effect_Damage_Exhaustion, Unit->GetAttributeSet()->GetMaxHP() * TownRules[Index].DrainPerSecond, TEXT("굶주린 심장"), &Deaths);
    }
    for (int32 Index : Deaths) ResolveStatusDeath(Index);
    for (int32 Index = 0; Index < TownRules.Num(); ++Index)
    {
        const AUnitBase* Unit = View.Units[Index].Unit;
        if (TownRules[Index].RegenPerSecond > 0.f && IsValid(Unit) && Unit->IsUnitAlive() && Unit->GetAttributeSet()) CombatItemPassives::Grant(View.Units[Index], Unit->GetAttributeSet()->GetMaxHP() * TownRules[Index].RegenPerSecond, true);
    }
}

float ACombatRoundCoordinator::ScaleTownDamage(int32 SourceIndex, int32 Index, float Power, const FCombatRoundSkill* Skill)
{
    if (!TownRules.IsValidIndex(Index)) return Power;
    Power *= 1.f + TownRules[Index].Taken;
    if (Skill && Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Element_Fire)) Power *= TownRules[Index].FireScale;
    if (!TownRules.IsValidIndex(SourceIndex)) return Power;
    const RunTownEffects::FRule& Source = TownRules[SourceIndex];
    Power *= Source.DamageScale(FVector::Dist2D(View.Units[SourceIndex].Unit->GetActorLocation(), View.Units[Index].Unit->GetActorLocation()));
    if (Skill && Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)) Power *= 1.f + Source.MeleeDealt;
    if (TownStates.IsValidIndex(SourceIndex) && TownStates[SourceIndex].bAmbush) Power *= Source.AmbushScale;
    if (Source.CriticalChance >= 1.f || (Source.CriticalChance > 0.f && TownRandom.FRand() < Source.CriticalChance)) Power *= RunTownEffects::CriticalScale;
    return Power;
}

FCombatRoundCommand ACombatRoundCoordinator::ChooseTownCommand(int32 Index, TFunctionRef<FCombatRoundCommand()> Choose, const bool& bWaiting, int32& OutForcedTarget)
{
    OutForcedTarget = INDEX_NONE;
    if (!TownRules.IsValidIndex(Index) || !TownRules[Index].bRandomTarget) return Choose();
    TArray<int32> Foes;
    for (const FCombatRoundUnitView& Other : View.Units)
    {
        if (Other.bEnemy != View.Units[Index].bEnemy && IsValid(Other.Unit) && Other.Unit->IsUnitAlive() && !IsTownHidden(FindUnitIndex(Other.UnitId))) Foes.Add(Other.UnitId);
    }
    // Try living enemies in random order until one can be attacked now.
    // 살아 있는 적을 무작위 순서로 살펴 지금 공격할 수 있는 첫 대상을 고릅니다.
    FCombatRoundCommand Command;
    while (!Foes.IsEmpty())
    {
        const int32 Pick = TownRandom.RandHelper(Foes.Num());
        OutForcedTarget = Foes[Pick];
        Foes.RemoveAtSwap(Pick);
        Command = Choose();
        if (!Command.SkillId.IsNone() || bWaiting) break;
    }
    return Command;
}
