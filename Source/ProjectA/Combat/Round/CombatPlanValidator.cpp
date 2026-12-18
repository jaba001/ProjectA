#include "Combat/Round/CombatPlanValidator.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "GAS/CombatGameplayTags.h"

namespace
{
    bool Fail(FText& OutError, const TCHAR* Message)
    {
        OutError = FText::FromString(Message);
        return false;
    }
}

const FCombatRoundSkill* CombatPlanValidation::FindSkill(const FState& State, FName SkillId, int32 UnitId)
{
    return CombatSkillVariants::Find(State.LiveSkills ? *State.LiveSkills : State.Skills, SkillId, UnitId);
}

bool CombatPlanValidation::IsProtectedByFront(const FState& State, const FUnit& Source, const FUnit& Target)
{
    if (!Source.bAlive || !Target.bAlive) return false;
    if (Source.bEnemy == Target.bEnemy) return false;
    constexpr double GuardRangeCm = 200.0;
    constexpr double GuardHalfWidthCm = 100.0;
    const FVector ToTarget = Target.Location - Source.Location;
    const double DistanceSq = ToTarget.SizeSquared2D();
    if (DistanceSq <= UE_DOUBLE_SMALL_NUMBER) return false;
    const FVector Forward = ToTarget.GetSafeNormal2D();
    return State.Units.ContainsByPredicate([&](const FUnit& Guard)
    {
        if (!Guard.bAlive || Guard.bEnemy != Target.bEnemy) return false;
        if (Guard.UnitId == Target.UnitId) return false;
        if (FVector::DistSquared2D(Guard.Location, Target.Location) > FMath::Square(GuardRangeCm)) return false;
        const FVector Offset = Guard.Location - Source.Location;
        // Requiring a strictly nearer guard prevents two side-by-side units from protecting each other.
        // 공격자에게 더 가까운 유닛만 보호할 수 있어 나란히 선 둘이 서로를 보호하지 않습니다.
        if (Offset.SizeSquared2D() >= DistanceSq || FVector::DotProduct(Offset, Forward) <= 0.0) return false;
        return FMath::Abs(Offset.X * Forward.Y - Offset.Y * Forward.X) <= GuardHalfWidthCm;
    });
}

bool CombatPlanValidation::IsTargetProtectedByFront(const FState& State, int32 SourceUnitId, const FCombatRoundSkill& Skill, int32 TargetUnitId)
{
    if (!Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)) return false;
    const FUnit* Source = State.Units.FindByPredicate([SourceUnitId](const FUnit& Unit) { return Unit.UnitId == SourceUnitId; });
    const FUnit* Target = State.Units.FindByPredicate([TargetUnitId](const FUnit& Unit) { return Unit.UnitId == TargetUnitId; });
    if (!Source || !Target) return false;
    return IsProtectedByFront(State, *Source, *Target);
}

bool CombatPlanValidation::IsReservedByOther(const FState& State, int32 UnitId, FIntPoint Coord)
{
    for (const FUnit& Unit : State.Units)
    {
        if (Unit.UnitId == UnitId || !Unit.bAlive) continue;
        if (Unit.HomeCoord == Coord) return true;
        const FCombatRoundSkill* Skill = FindSkill(State, Unit.Command.SkillId, Unit.UnitId);
        if (Skill && Skill->Approach == ECombatRoundApproach::Tile && Unit.Command.DestinationCoord == Coord) return true;
    }
    return false;
}

bool CombatPlanValidation::ValidateCommand(const FState& State, const FCombatRoundCommand& Command, FText& OutError)
{
    OutError = FText::GetEmpty();
    const FUnit* Unit = State.Units.FindByPredicate([&Command](const FUnit& Candidate) { return Candidate.UnitId == Command.UnitId; });
    const FCombatRoundSkill* Skill = FindSkill(State, Command.SkillId, Command.UnitId);
    if (!Unit || !Unit->bAlive || (!Command.SkillId.IsNone() && !Skill)) return Fail(OutError, TEXT("행동할 유닛 또는 스킬이 올바르지 않습니다."));
    if (!Command.SkillId.IsNone() && !Unit->SkillIds.Contains(Command.SkillId)) return Fail(OutError, TEXT("이 유닛에게 부여된 스킬이 아닙니다."));
    const bool bOffering = Skill && CombatSkillVariants::CanOffer(*Skill, Command.TargetUnitId == Unit->UnitId, Unit->CurrentHP, Unit->MaximumHP);
    const int32 MPCost = Skill && !bOffering ? Skill->MPCost : 0;
    if (Unit->MP < MPCost) return Fail(OutError, TEXT("MP가 부족합니다. MP 비용이 0인 스킬을 선택하거나 물약으로 MP를 회복하세요."));
    if (Skill && Unit->Ammo < Skill->AmmoCost) return Fail(OutError, TEXT("화살통의 탄약이 부족합니다."));
    if (!Skill || Skill->Kind == ECombatRoundSkillKind::Wait) return true;
    if (!State.bFreeMovement && Skill->Approach == ECombatRoundApproach::Tile)
    {
        const int32* Occupant = State.Tiles.Find(Command.DestinationCoord);
        if (!Occupant || (*Occupant != INDEX_NONE && *Occupant != Unit->UnitId) || IsReservedByOther(State, Unit->UnitId, Command.DestinationCoord)) return Fail(OutError, TEXT("다른 유닛의 자기 칸이나 예약 목적지가 아닌 빈 접근 칸을 선택하세요."));
        if (Skill->bRemainAtDestination && !CombatRoundRules::IsOwnTerritory(Unit->bEnemy, Command.DestinationCoord)) return Fail(OutError, TEXT("이동 공격의 최종 위치는 자기 진영이어야 합니다."));
    }
    const bool bUnitTarget = CombatRoundRules::UsesUnitTarget(*Skill);
    if (!bUnitTarget && Command.TargetUnitId == INDEX_NONE)
    {
        if (State.bFreeMovement) return Fail(OutError, TEXT("지면 공격을 조준할 대상이 없습니다."));
        return State.Tiles.Contains(Command.TargetCoord) || Fail(OutError, TEXT("공격할 지점 칸을 선택하세요."));
    }
    const FUnit* Target = State.Units.FindByPredicate([&Command](const FUnit& Candidate) { return Candidate.UnitId == Command.TargetUnitId; });
    if (!Target || !Target->bAlive) return Fail(OutError, TEXT("살아 있는 대상 유닛을 선택하세요."));
    if (bUnitTarget && IsTargetProtectedByFront(State, Unit->UnitId, *Skill, Target->UnitId))
    {
        return Fail(OutError, TEXT("대상 앞을 동료가 막고 있어 근접 공격 대상으로 선택할 수 없습니다."));
    }
    return CombatRoundRules::MatchesTargetTeam(*Skill, Unit->bEnemy, Target->bEnemy) || Fail(OutError, TEXT("스킬의 대상 진영이 올바르지 않습니다."));
}


bool CombatPlanValidation::ValidateDestinations(const FState& State, FText& OutError)
{
    if (State.bFreeMovement) return true;
    TMap<FIntPoint, int32> Reserved;
    for (const FUnit& Unit : State.Units)
    {
        if (Unit.bAlive) Reserved.Add(Unit.HomeCoord, Unit.UnitId);
    }
    for (const FUnit& Unit : State.Units)
    {
        if (!Unit.bAlive) continue;
        const FCombatRoundSkill* Skill = FindSkill(State, Unit.Command.SkillId, Unit.UnitId);
        if (!Skill || Skill->Approach != ECombatRoundApproach::Tile) continue;
        const int32* Existing = Reserved.Find(Unit.Command.DestinationCoord);
        if (Existing && *Existing != Unit.UnitId) return Fail(OutError, TEXT("목적지가 다른 유닛의 원래 칸 또는 스킬 접근 목적지와 겹칩니다."));
        Reserved.Add(Unit.Command.DestinationCoord, Unit.UnitId);
    }
    return true;
}
