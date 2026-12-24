#include "Combat/Round/CombatRoundCoordinator.h"
#include "GAS/CombatGameplayTags.h"
#include "Types/ProjectARandom.h"
#include "Unit/UnitBase.h"

void ACombatRoundCoordinator::StartTownEffects()
{
    TownRandom.Initialize(ProjectARandom::NewSeed());
    NextTownDrainSecond = 1;
    LastTownSkill.Init(NAME_None, View.Units.Num());
    TownRules.Reset(View.Units.Num());
    for (FCombatRoundUnitView& Entry : View.Units)
    {
        TownRules.Add(IsValid(Entry.Unit) ? RunTownEffects::Combine(Entry.Unit->GetTownEffects()) : RunTownEffects::FRule());
        if (!IsValid(Entry.Unit) || Entry.Unit->OpeningPoison <= 0 || !Entry.Unit->IsUnitAlive()) continue;
        CombatStatusRules::AddValueStatus(Entry.Statuses, ProjectACombatTags::Status_Poisoned, Entry.Unit->OpeningPoison, StatusTuning);
        CombatStatusRules::SyncOwnedTags(Entry.Unit, Entry.Statuses);
    }
}

void ACombatRoundCoordinator::AdvanceTownEffects()
{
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
}

float ACombatRoundCoordinator::ScaleTownDamage(int32 SourceIndex, int32 Index, float Power)
{
    if (!TownRules.IsValidIndex(Index)) return Power;
    Power *= 1.f + TownRules[Index].Taken;
    if (!TownRules.IsValidIndex(SourceIndex)) return Power;
    const RunTownEffects::FRule& Source = TownRules[SourceIndex];
    Power *= Source.DamageScale(FVector::Dist2D(View.Units[SourceIndex].Unit->GetActorLocation(), View.Units[Index].Unit->GetActorLocation()));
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
        if (Other.bEnemy != View.Units[Index].bEnemy && IsValid(Other.Unit) && Other.Unit->IsUnitAlive()) Foes.Add(Other.UnitId);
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
