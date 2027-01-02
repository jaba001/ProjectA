#include "Combat/Round/CombatRoundCoordinator.h"
#include "AbilitySystemComponent.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "ProjectA.h"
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
            State.bWasAlive = true;
            const auto& Effects = Entry.Unit->GetTownEffects();
            State.bFoodReady = Effects.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Feast.Food")));
            if (Effects.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Feast.Shield")))) CombatItemPassives::Grant(Entry, 10.f);
            if (Effects.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Web.Shield")))) CombatItemPassives::Grant(Entry, 10.f);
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
        Entry.Speed = CombatStatusRules::ChilledSpeed(GetEquippedSpeed(Index), Entry.Statuses, StatusTuning);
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
    if (Skill.EffectTags.HasTagExact(ProjectACombatTags::Skill_Town_Teaching))
    {
        const FCombatReportUse* Use = CombatReport.Uses.FindByPredicate([&](const FCombatReportUse& Entry) { return Entry.Unit == Index && Entry.SkillId == Skill.SkillId; });
        if (!Use || Use->Count < 3) return true;
        if (Skill.EffectTags.HasTagExact(ProjectACombatTags::Skill_Town_TeachingOnly)) return false;
    }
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

int32 ACombatRoundCoordinator::FindTownPartner(int32 Index) const
{
    const AUnitBase* Unit = View.Units[Index].Unit;
    if (!IsValid(Unit) || Unit->GetTownBond() == 0) return INDEX_NONE;
    return View.Units.IndexOfByPredicate([&](const FCombatRoundUnitView& Other) { return Other.Unit != Unit && Other.bEnemy == View.Units[Index].bEnemy && IsValid(Other.Unit) && Other.Unit->GetTownBond() == Unit->GetTownBond(); });
}

float ACombatRoundCoordinator::GetTownActionSpeed(int32 Index) const
{
    if (!TownRules.IsValidIndex(Index)) return 1.f;
    const RunTownEffects::FRule& Rule = TownRules[Index];
    const float Speed = Rule.ActionSpeed * FCombatCompanions::OpeningDrum(*this, Index) * MiddleEvents.ActionSpeed(Index);
    if (Rule.BondSpeed <= 0.f) return Speed;
    const int32 Partner = FindTownPartner(Index);
    return Speed * (Partner != INDEX_NONE && View.Units[Partner].Unit->IsUnitAlive() ? 1.f + Rule.BondSpeed : 1.f);
}

void ACombatRoundCoordinator::RecordTownKill(int32 Index, int32 KillerIndex)
{
    if (TownStates.IsValidIndex(Index)) TownStates[Index].Killer = KillerIndex;
}

void ACombatRoundCoordinator::StunTownUnit(int32 Index, float Seconds, const FText& Reason)
{
    FCombatRoundUnitView& Entry = View.Units[Index];
    if (Seconds <= 0.f || !IsValid(Entry.Unit)
        || !Entry.Unit->IsUnitAlive()) return;
    if (ActionBlockedUntil.IsValidIndex(Index)) ActionBlockedUntil[Index] = FMath::Max(ActionBlockedUntil[Index], SimulationTime + Seconds);
    // An attack that already left the unit still lands, like every other interrupt.
    // 다른 시전 차단과 같이 이미 발동한 공격은 그대로 적중합니다.
    if (Actions.IsValidIndex(Index) && !CombatRoundRules::IsTerminal(Entry.ActionPhase) && !Actions[Index].bReleased) FinishAction(Index, true, Reason);
    Entry.Status = Reason;
}

float ACombatRoundCoordinator::GetTownStrongestAttack(int32 Index) const
{
    const FCombatRoundUnitView& Entry = View.Units[Index];
    float Best = 0.f;
    for (const FName SkillId : Entry.SkillIds)
    {
        const FCombatRoundSkill* Found = FindSkill(SkillId, Entry.UnitId);
        if (!Found || !CombatSkillExecution::IsDirectDamage(*Found)) continue;
        if (Found->EffectTags.HasTag(ProjectACombatTags::Skill_Town_Claw) != TownStates[Index].bTransformed) continue;
        FCombatRoundSkill Skill = *Found;
        const UCharacterEquipmentComponent* Gear = Entry.Unit->CharacterEquipment;
        if (Gear && Gear->HasEquipmentLoadout() && !CombatSkillExecution::ResolveEquippedPower(Gear->GetEquipment(), Skill)) continue;
        Best = FMath::Max(Best, (Skill.Power + Entry.Unit->GetAttackStatBonus(Skill.EffectTags)) * FMath::Max(1, Skill.MeleeStrikes.Num()));
    }
    return Entry.bEnemy ? Best * EnemyAttack.DamageScale : Best;
}

void ACombatRoundCoordinator::LaunchTownFirework(int32 Fallen)
{
    const int32 Star = TownStates[Fallen].Killer;
    if (!TownRules.IsValidIndex(Star) || TownRules[Star].FireworkPower <= 0.f
        || View.Units[Star].bEnemy == View.Units[Fallen].bEnemy
        || !IsValid(View.Units[Star].Unit) || !View.Units[Star].Unit->IsUnitAlive()) return;
    const RunTownEffects::FRule& Rule = TownRules[Star];
    FTownState& State = TownStates[Star];
    State.FireworkChain = State.LastFirework >= 0.0 && SimulationTime - State.LastFirework <= Rule.ChainSeconds ? State.FireworkChain + 1 : 0;
    State.LastFirework = SimulationTime;
    const float Radius = Rule.FireworkCm + Rule.ChainCm * State.FireworkChain;
    const float Damage = GetTownStrongestAttack(Star) * (Rule.FireworkPower + Rule.ChainPower * State.FireworkChain);
    const FVector Center = View.Units[Fallen].Unit->GetActorLocation();
    UE_LOG(LogProjectA, Log, TEXT("[TownFirework] Time=%.2f Star=%d Fallen=%d Chain=%d Radius=%.0f Damage=%.1f / 폭죽"), SimulationTime, View.Units[Star].UnitId, View.Units[Fallen].UnitId, State.FireworkChain, Radius, Damage);
    MulticastTownFirework(Center, Radius);
    for (int32 Other = 0; Other < View.Units.Num(); ++Other)
    {
        const FCombatRoundUnitView& Near = View.Units[Other];
        if (Near.bEnemy != View.Units[Fallen].bEnemy
            || !IsValid(Near.Unit)
            || !Near.Unit->IsUnitAlive()
            || FVector::Dist2D(Center, Near.Unit->GetActorLocation()) > Radius) continue;
        ApplyStatusDamage(Other, View.Units[Star].Unit, ProjectACombatTags::Skill_Attack_Magic, Damage, TEXT("폭죽"));
    }
}

void ACombatRoundCoordinator::MulticastTownFirework_Implementation(FVector_NetQuantize Location, float RadiusCm)
{
    if (GetNetMode() == NM_DedicatedServer || !FApp::CanEverRender()) return;
    const FSoftObjectPath& Path = GetDefault<URunEquipmentCatalog>()->FireworkEffect;
    UNiagaraSystem* Effect = Cast<UNiagaraSystem>(Path.TryLoad());
    if (Effect) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Effect, Location, FRotator::ZeroRotator, FVector(RadiusCm / 300.f));
    else UE_LOG(LogProjectA, Warning, TEXT("폭죽 이펙트를 불러오지 못했습니다. %s"), *Path.ToString());
}

void ACombatRoundCoordinator::ResolveTownDeaths()
{
    // A firework can fell more units, so repeat until a pass finds nobody new.
    // 폭죽이 다른 유닛을 더 쓰러뜨릴 수 있으므로 새로 쓰러진 유닛이 없을 때까지 반복합니다.
    for (;;)
    {
        TArray<int32> Fallen;
        for (int32 Index = 0; Index < TownStates.Num(); ++Index)
        {
            const AUnitBase* Unit = View.Units[Index].Unit;
            if (!TownStates[Index].bWasAlive || !IsValid(Unit)
                || Unit->IsUnitAlive()) continue;
            TownStates[Index].bWasAlive = false;
            Fallen.Add(Index);
        }
        if (Fallen.IsEmpty()) return;
        for (const int32 Index : Fallen)
        {
            LaunchTownFirework(Index);
            const auto& Keeper = View.Units[Index];
            static const FGameplayTag Bones = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Hatchling.Bones"));
            if (IsValid(Keeper.Unit) && Keeper.Unit->GetTownEffects().HasTagExact(Bones))
            {
                for (int32 Other = 0; Other < View.Units.Num(); ++Other)
                {
                    const auto& Enemy = View.Units[Other];
                    if (Enemy.bEnemy == Keeper.bEnemy || !IsValid(Enemy.Unit)
                        || !Enemy.Unit->IsUnitAlive() || Keeper.Unit->GetDistanceTo(Enemy.Unit) > 400.f) continue;
                    ApplyStatusDamage(Other, Keeper.Unit, ProjectACombatTags::Skill_Attack_Magic, 15.f, TEXT("골룡의 파편"));
                }
            }
            const int32 Partner = FindTownPartner(Index);
            if (Partner != INDEX_NONE && View.Units[Partner].Unit->IsUnitAlive())
            {
                TownStates[Partner].GriefUntil = SimulationTime + TownRules[Partner].GriefStunSeconds;
                StunTownUnit(Partner, TownRules[Partner].GriefStunSeconds, FText::FromString(TEXT("슬픔: 기절")));
            }
            if (TownRules[Index].FinaleStunSeconds <= 0.f) continue;
            for (int32 Other = 0; Other < TownStates.Num(); ++Other) StunTownUnit(Other, TownRules[Index].FinaleStunSeconds, FText::FromString(TEXT("축제의 끝: 기절")));
        }
    }
}

void ACombatRoundCoordinator::AdvanceTownEffects()
{
    ResolveTownDeaths();
    UpdateTownForms();
    for (int32 Index = 0; Index < TownStates.Num(); ++Index)
    {
        if (!TownStates[Index].bFoodReady) continue;
        const auto* Unit = View.Units[Index].Unit.Get();
        if (!IsValid(Unit) || !Unit->IsUnitAlive() || !Unit->GetAttributeSet()
            || Unit->GetAttributeSet()->GetHP() >= Unit->GetAttributeSet()->GetMaxHP()) continue;
        TownStates[Index].bFoodReady = false;
        CombatItemPassives::Grant(View.Units[Index], 20.f, true);
    }
    if (SimulationTime + 0.00001 < NextTownDrainSecond) return;
    ++NextTownDrainSecond;
    if (GetSurvivalResult() != ECombatResult::None) return;
    if ((NextTownDrainSecond - 1) % 4 == 0)
    {
        static const FGameplayTag Root = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Hatchling"));
        static const FGameplayTag Fire = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Hatchling.Fire"));
        static const FGameplayTag Frost = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Hatchling.Frost"));
        static const FGameplayTag Wolf = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Hatchling.Wolf"));
        static const FGameplayTag Grab = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Hatchling.Tentacle"));
        static const FGameplayTag Spirit = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Hatchling.Spirit"));
        for (const FCombatRoundUnitView& Keeper : View.Units)
        {
            if (!IsValid(Keeper.Unit) || !Keeper.Unit->IsUnitAlive()) continue;
            const auto& Effects = Keeper.Unit->GetTownEffects();
            if (!Effects.HasTag(Root)) continue;
            const bool bHealing = Effects.HasTagExact(Spirit);
            int32 Target = INDEX_NONE;
            float Best = bHealing ? 1.f : MAX_flt;
            for (int32 Other = 0; Other < View.Units.Num(); ++Other)
            {
                const auto& Candidate = View.Units[Other];
                if ((Candidate.bEnemy == Keeper.bEnemy) != bHealing || !IsValid(Candidate.Unit)
                    || !Candidate.Unit->IsUnitAlive() || !Candidate.Unit->GetAttributeSet()) continue;
                const UAS_Unit* Stats = Candidate.Unit->GetAttributeSet();
                const float Score = bHealing ? Stats->GetHP() / FMath::Max(1.f, Stats->GetMaxHP()) : Keeper.Unit->GetDistanceTo(Candidate.Unit);
                if (Score >= Best) continue;
                Target = Other;
                Best = Score;
            }
            if (Target == INDEX_NONE) continue;
            auto& Recipient = View.Units[Target];
            if (bHealing) CombatItemPassives::Grant(Recipient, 5.f, true);
            else if (Effects.HasTagExact(Grab)) StunTownUnit(Target, 0.5f, FText::FromString(TEXT("촉수의 구속")));
            else
            {
                FGameplayTag Status;
                if (Effects.HasTagExact(Fire)) Status = ProjectACombatTags::Status_Burning;
                if (Effects.HasTagExact(Frost)) Status = ProjectACombatTags::Status_Chilled;
                if (Effects.HasTagExact(Wolf)) Status = ProjectACombatTags::Status_Bleeding;
                if (!Status.IsValid() || TownRules[Target].Immunities.HasTag(Status)) continue;
                CombatStatusRules::AddValueStatus(Recipient.Statuses, Status, Status == ProjectACombatTags::Status_Chilled ? 2 : 3, StatusTuning, Keeper.UnitId);
            }
        }
    }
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
    if (Skill && Power > 0.f
        && TownStates.IsValidIndex(SourceIndex) && !TownStates[SourceIndex].bUsedSilver)
    {
        const auto* Gear = View.Units[SourceIndex].Unit->CharacterEquipment.Get();
        static const auto Silver = FGameplayTag::RequestGameplayTag(TEXT("Item.Lake.Silver"));
        if (Gear && Gear->GetEquipment().ContainsByPredicate([&](const FRunEquipmentVisual& Weapon)
        {
            if (!Weapon.ItemTags.HasTagExact(Silver)) return false;
            if (Skill->DamageWeaponSlot.IsValid()) return Skill->DamageWeaponSlot == Weapon.SlotTag;
            return !Skill->SkillId.IsNone() && Weapon.ItemTags.HasTagExact(FGameplayTag::RequestGameplayTag(Skill->SkillId, false));
        }))
        {
            TownStates[SourceIndex].bUsedSilver = true;
            Power *= 1.10f;
        }
    }
    Power *= Source.DamageScale(FVector::Dist2D(View.Units[SourceIndex].Unit->GetActorLocation(), View.Units[Index].Unit->GetActorLocation()));
    if (Skill && Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)) Power *= 1.f + Source.MeleeDealt;
    if (TownStates.IsValidIndex(SourceIndex) && TownStates[SourceIndex].bAmbush) Power *= Source.AmbushScale;
    if (TownStates.IsValidIndex(SourceIndex) && TownStates[SourceIndex].GriefUntil > 0.0 && SimulationTime >= TownStates[SourceIndex].GriefUntil) Power *= 1.f + Source.GriefDealt;
    if (Source.CriticalChance >= 1.f || (Source.CriticalChance > 0.f && TownRandom.FRand() < Source.CriticalChance)) Power *= RunTownEffects::CriticalScale;
    return Power;
}

FCombatRoundCommand ACombatRoundCoordinator::ChooseTownCommand(int32 Index, TFunctionRef<FCombatRoundCommand()> Choose, const bool& bWaiting, int32& OutForcedTarget)
{
    OutForcedTarget = INDEX_NONE;
    if (!TownRules.IsValidIndex(Index)) return Choose();
    if (!TownRules[Index].bRandomTarget)
    {
        const int32 Star = View.Units.IndexOfByPredicate([&](const FCombatRoundUnitView& Other)
        {
            const int32 OtherIndex = FindUnitIndex(Other.UnitId);
            return Other.bEnemy != View.Units[Index].bEnemy
                && TownRules[OtherIndex].bSpotlight
                && IsValid(Other.Unit)
                && Other.Unit->IsUnitAlive()
                && !IsTownHidden(OtherIndex);
        });
        if (Star == INDEX_NONE) return Choose();
        // Everyone aims at the star of the festival and falls back to others only when no skill can reach them.
        // 모두 축제의 주인공을 노리며 어떤 스킬로도 노릴 수 없을 때만 다른 대상을 고릅니다.
        OutForcedTarget = View.Units[Star].UnitId;
        const FCombatRoundCommand Aimed = Choose();
        if (!Aimed.SkillId.IsNone() || bWaiting) return Aimed;
        OutForcedTarget = INDEX_NONE;
        return Choose();
    }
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
