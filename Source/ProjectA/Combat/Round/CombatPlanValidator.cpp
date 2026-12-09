#include "Combat/Round/CombatPlanValidator.h"
#include "GAS/CombatGameplayTags.h"

namespace
{
    bool Fail(FText& OutError, const TCHAR* Message)
    {
        OutError = FText::FromString(Message);
        return false;
    }
}

const FCombatRoundSkill* CombatPlanValidation::FindSkill(const FState& State, FName SkillId)
{
    return State.Skills.FindByPredicate([SkillId](const FCombatRoundSkill& Skill) { return Skill.SkillId == SkillId; });
}

bool CombatPlanValidation::IsProtectedByFront(const FState& State, bool bEnemy, FIntPoint Coord)
{
    if (!CombatRoundRules::IsOwnTerritory(bEnemy, Coord) || Coord.Y != (bEnemy ? 3 : 0)) return false;
    const FIntPoint FrontCoord(Coord.X, bEnemy ? 2 : 1);
    return State.Units.ContainsByPredicate([bEnemy, FrontCoord](const FUnit& Unit)
    {
        return Unit.bAlive
            && Unit.bEnemy == bEnemy
            && Unit.HomeCoord == FrontCoord;
    });
}

bool CombatPlanValidation::IsTargetProtectedByFront(const FState& State, bool bSourceEnemy, const FCombatRoundSkill& Skill, int32 TargetUnitId)
{
    if (!Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)) return false;
    const FUnit* Target = State.Units.FindByPredicate([TargetUnitId](const FUnit& Unit) { return Unit.UnitId == TargetUnitId; });
    return Target
        && Target->bAlive
        && Target->bEnemy != bSourceEnemy
        && IsProtectedByFront(State, Target->bEnemy, Target->HomeCoord);
}

bool CombatPlanValidation::IsReservedByOther(const FState& State, int32 UnitId, FIntPoint Coord)
{
    for (const FUnit& Unit : State.Units)
    {
        if (Unit.UnitId == UnitId || !Unit.bAlive) continue;
        if (Unit.HomeCoord == Coord || (Unit.bHasMovePlan && Unit.MoveDestinationCoord == Coord)) return true;
        const FCombatRoundSkill* Skill = FindSkill(State, Unit.Command.SkillId);
        if (Skill && Skill->Approach == ECombatRoundApproach::Tile && Unit.Command.DestinationCoord == Coord) return true;
    }
    return false;
}

bool CombatPlanValidation::ValidateCommand(const FState& State, const FCombatRoundCommand& Command, FText& OutError)
{
    OutError = FText::GetEmpty();
    const FUnit* Unit = State.Units.FindByPredicate([&Command](const FUnit& Candidate) { return Candidate.UnitId == Command.UnitId; });
    const FCombatRoundSkill* Skill = FindSkill(State, Command.SkillId);
    if (!Unit || !Unit->bAlive || (!Command.SkillId.IsNone() && !Skill)) return Fail(OutError, TEXT("행동할 유닛 또는 스킬이 올바르지 않습니다."));
    if (!Command.SkillId.IsNone() && !Unit->SkillIds.Contains(Command.SkillId)) return Fail(OutError, TEXT("이 유닛에게 부여된 스킬이 아닙니다."));
    const int32 MPCost = Skill ? Skill->MPCost : 0;
    const int32 SAPCost = (Skill ? Skill->SubActionPointCost : 0) + (Unit->bHasMovePlan ? 1 : 0);
    if (Unit->MP < MPCost) return Fail(OutError, TEXT("MP가 부족합니다. MP 비용이 0인 스킬을 선택하거나 물약으로 MP를 회복하세요."));
    if (Unit->SAP < SAPCost) return Fail(OutError, TEXT("예약 이동과 스킬의 합산 SAP가 부족합니다."));
    if (Skill && Unit->Ammo < Skill->AmmoCost) return Fail(OutError, TEXT("화살통의 탄약이 부족합니다."));
    if (!Skill || Skill->Kind == ECombatRoundSkillKind::Wait) return true;
    if (Skill->Approach == ECombatRoundApproach::Tile)
    {
        const int32* Occupant = State.Tiles.Find(Command.DestinationCoord);
        if (!Occupant || (*Occupant != INDEX_NONE && *Occupant != Unit->UnitId) || IsReservedByOther(State, Unit->UnitId, Command.DestinationCoord)) return Fail(OutError, TEXT("다른 유닛의 복귀 칸이나 예약 목적지가 아닌 빈 접근 칸을 선택하세요."));
        if (Skill->bRemainAtDestination && !CombatRoundRules::IsOwnTerritory(Unit->bEnemy, Command.DestinationCoord)) return Fail(OutError, TEXT("이동 공격의 최종 위치는 자기 진영이어야 합니다."));
    }
    if (!CombatRoundRules::UsesUnitTarget(*Skill))
    {
        return State.Tiles.Contains(Command.TargetCoord) || Fail(OutError, TEXT("공격할 지점 칸을 선택하세요."));
    }
    const FUnit* Target = State.Units.FindByPredicate([&Command](const FUnit& Candidate) { return Candidate.UnitId == Command.TargetUnitId; });
    if (!Target || !Target->bAlive) return Fail(OutError, TEXT("살아 있는 대상 유닛을 선택하세요."));
    if (IsTargetProtectedByFront(State, Unit->bEnemy, *Skill, Target->UnitId)) return Fail(OutError, TEXT("전열의 생존 아군이 보호하는 후열 유닛은 근접 공격 대상으로 선택할 수 없습니다."));
    return CombatRoundRules::MatchesTargetTeam(*Skill, Unit->bEnemy, Target->bEnemy) || Fail(OutError, TEXT("스킬의 대상 진영이 올바르지 않습니다."));
}

bool CombatPlanValidation::ValidateMoveDestination(const FState& State, const FUnit& Unit, FIntPoint Destination, FText& OutError)
{
    const int32* Occupant = State.Tiles.Find(Destination);
    if (!Unit.bAlive || !Occupant || *Occupant != INDEX_NONE || Destination == Unit.HomeCoord || !CombatRoundRules::IsOwnTerritory(Unit.bEnemy, Destination) || IsReservedByOther(State, Unit.UnitId, Destination)) return Fail(OutError, TEXT("이동할 아군 진영의 예약되지 않은 빈칸을 선택하세요."));
    return true;
}

bool CombatPlanValidation::ValidateDestinations(const FState& State, FText& OutError)
{
    TMap<FIntPoint, int32> Reserved;
    for (const FUnit& Unit : State.Units)
    {
        if (Unit.bAlive) Reserved.Add(Unit.HomeCoord, Unit.UnitId);
    }
    for (const FUnit& Unit : State.Units)
    {
        if (!Unit.bAlive) continue;
        const FCombatRoundSkill* Skill = FindSkill(State, Unit.Command.SkillId);
        TArray<FIntPoint> Destinations;
        if (Unit.bHasMovePlan) Destinations.Add(Unit.MoveDestinationCoord);
        if (Skill && Skill->Approach == ECombatRoundApproach::Tile) Destinations.Add(Unit.Command.DestinationCoord);
        for (FIntPoint Destination : Destinations)
        {
            const int32* Existing = Reserved.Find(Destination);
            if (Existing && *Existing != Unit.UnitId) return Fail(OutError, TEXT("목적지가 다른 유닛의 원래 칸, SAP 이동 또는 스킬 접근 목적지와 겹칩니다."));
            Reserved.Add(Destination, Unit.UnitId);
        }
    }
    return true;
}
