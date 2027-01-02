#include "Combat/Round/CombatCompanions.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Game/Run/RunNoonDuel.h"
#include "Game/Run/RunRobots.h"
#include "Game/Run/RunStateSubsystem.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "ProjectA.h"
#include "Unit/UnitBase.h"

void FCombatCompanions::RecruitRobots(ACombatRoundCoordinator& Round, URunStateSubsystem& Run, const FRunTargetState& State, int32 Combat)
{
    const auto& Local = State.TownEncounter.Robot;
    const auto* Opponent = State.FindPvpOpponent(Combat);
    for (int32 Index = 0; Index < Round.View.Units.Num(); ++Index)
    {
        const auto& Entry = Round.View.Units[Index];
        if (!IsValid(Entry.Unit) || Entry.CompanionTag.IsValid()) continue;
        const int32 Slot = Entry.Unit->GetTacticSlot();
        FGameplayTag Heart;
        if (!Entry.bEnemy)
        {
            const auto* Owner = Run.GetPartyMembers().FindByPredicate([&](const auto& Member) { return Member.SlotIndex == Slot; });
            if (Owner) Heart = Local.Heart(Owner->CharacterId);
        }
        else if (Opponent)
        {
            const auto* Copy = Opponent->Members.FindByPredicate([&](const auto& Member) { return Member.FormationSlot == Slot; });
            if (Copy) Heart = Copy->RobotHeart;
        }
        if (const auto* Rule = RunRobots::Find(Heart)) HeartShields.Add(Index, Rule->Shield);
    }
    if (RunNoonDuel::Participant(State, Combat).IsValid()) return;
    FText Error;
    if (Local.Deployed() && !JoinMonster(Round, &Run, State, Local.Body.Role, Local.Body.OwnerSlot, Error, &Local.Body))
    {
        UE_LOG(LogProjectA, Error, TEXT("전투 로봇 참가 실패 · %s"), *Error.ToString());
    }
    if (Opponent && Opponent->Robot.Role.IsValid()
        && !JoinMonster(Round, &Run, State, Opponent->Robot.Role, Opponent->Robot.OwnerSlot, Error, &Opponent->Robot, true))
    {
        UE_LOG(LogProjectA, Error, TEXT("상대 전투 로봇 참가 실패 · %s"), *Error.ToString());
    }
}

bool FCombatCompanions::Protect(ACombatRoundCoordinator& Round, int32 Owner, float& Damage)
{
    int32 Shield = 0;
    if (HeartShields.RemoveAndCopyValue(Owner, Shield))
    {
        CombatItemPassives::Grant(Round.View.Units[Owner], Shield);
        Round.CombatReport.RecordUse(Owner, TEXT("Town.Robot.Implant"), TEXT("주인님, 아직 작동 중이십니까?"));
        Damage = 0.f;
        return true;
    }
    for (auto& Active : Robots)
    {
        if (!Active.bAwake || Active.Owner != Owner || !Round.View.Units.IsValidIndex(Active.Body)) continue;
        auto& Body = Round.View.Units[Active.Body];
        if (!IsValid(Body.Unit) || !Body.Unit->IsUnitAlive()) continue;
        // Spend the guard before death effects can cause another hit. A copied enemy body owns no local inventory.
        // 사망 연쇄가 재진입하기 전에 대신 받기를 끝냅니다. 적 복제본은 로컬 가방을 바꾸지 않습니다.
        Active.bAwake = false;
        Damage = 0.f;
        if (!Active.bEnemy) Round.CombatReport.bRobotSacrificed = true;
        Round.CombatReport.RecordUse(Active.Body, Body.CompanionTag.GetTagName(), TEXT("주인 보호"));
        Body.Unit->GetAttributeSet()->SetHP(0.f);
        Body.Unit->GetAttributeSet()->SetShield(0.f);
        Body.HP = 0.f;
        Body.Unit->Die();
        Round.RecordTownKill(Active.Body, INDEX_NONE);
        Round.Inn.Death(Active.Body, INDEX_NONE);
        Round.ResolveStatusDeath(Active.Body);
        return true;
    }
    return false;
}

bool FCombatCompanions::Allows(const ACombatRoundCoordinator& Round, int32 Source, int32 Target) const
{
    if (Robots.IsEmpty() || !Round.View.Units.IsValidIndex(Target)) return true;
    const auto& Attacker = Round.View.Units[Source];
    const auto& Victim = Round.View.Units[Target];
    if (Attacker.bEnemy == Victim.bEnemy || !IsValid(Attacker.Unit)) return true;
    for (const auto& Active : Robots)
    {
        const auto& Body = Round.View.Units[Active.Body];
        if (Attacker.bEnemy == Body.bEnemy || !IsValid(Body.Unit) || !Body.Unit->IsUnitAlive()) continue;
        const auto* Rule = RunRobots::Find(Body.CompanionTag);
        if (Rule && Round.SimulationTime < Rule->TauntSeconds
            && FVector::Dist2D(Attacker.Unit->GetActorLocation(), Body.Unit->GetActorLocation()) <= Rule->TauntRange) return Target == Active.Body;
    }
    if (Attacker.CompanionTag == FGameplayTag::RequestGameplayTag(TEXT("Town.Robot.Unit.Hunter")))
    {
        const auto* Robot = Robots.FindByPredicate([&](const auto& Entry) { return Entry.Body == Source; });
        if (!Robot || !Round.Actions.IsValidIndex(Robot->Owner)) return true;
        const int32 Focus = Round.Actions[Robot->Owner].EffectiveTargetUnitId;
        return Focus == INDEX_NONE || Victim.UnitId == Focus;
    }
    if (Attacker.CompanionTag != FGameplayTag::RequestGameplayTag(TEXT("Town.Robot.Unit.Hound"))) return true;
    for (FName Id : Victim.SkillIds)
    {
        const auto* Skill = Round.FindSkill(Id, Victim.UnitId);
        if (Skill && Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Projectile)) return true;
    }
    return false;
}
