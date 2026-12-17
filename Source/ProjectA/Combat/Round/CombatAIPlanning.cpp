#include "Combat/Round/CombatAIPlanning.h"
#include "Combat/Round/CombatPlanValidator.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunItemAiRules.h"
#include "Unit/UnitBase.h"

int32 CombatAIPlanning::FindNearestEnemy(const FCombatRoundView& View, int32 SourceIndex, TFunctionRef<bool(const FCombatRoundUnitView&)> IsAllowed)
{
    if (!View.Units.IsValidIndex(SourceIndex) || !IsValid(View.Units[SourceIndex].Unit)) return INDEX_NONE;
    const FCombatRoundUnitView& Source = View.Units[SourceIndex];
    int32 Best = INDEX_NONE;
    double Distance = TNumericLimits<double>::Max();
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        const FCombatRoundUnitView& Candidate = View.Units[Index];
        if (Candidate.bEnemy == Source.bEnemy || !IsValid(Candidate.Unit) || !Candidate.Unit->IsUnitAlive() || !IsAllowed(Candidate)) continue;
        const double CandidateDistance = FVector::DistSquared2D(Source.Unit->GetActorLocation(), Candidate.Unit->GetActorLocation());
        if (CandidateDistance < Distance)
        {
            Distance = CandidateDistance;
            Best = Index;
        }
    }
    return Best;
}

namespace
{
    bool IsPlannableSkill(const FCombatRoundSkill* Skill)
    {
        return Skill && Skill->Kind != ECombatRoundSkillKind::Wait && !Skill->bRemainAtDestination;
    }

    FCombatRoundCommand BuildCommand(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, FName SkillId, const FCombatRoundSkill& Skill, int32 TargetIndex)
    {
        const FCombatRoundUnitView& Entry = View.Units[UnitIndex];
        FCombatRoundCommand Command = Entry.Command;
        Command.TargetUnitId = View.Units[TargetIndex].UnitId;
        Command.TargetCoord = View.Units[TargetIndex].HomeCoord;
        Command.SkillId = SkillId;
        Command.DestinationCoord = Entry.HomeCoord;
        if (Skill.Approach != ECombatRoundApproach::Tile) return Command;
        const FVector TargetLocation = View.Units[TargetIndex].Unit->GetActorLocation();
        double BestDistance = TNumericLimits<double>::Max();
        for (int32 X = 0; X < 4; ++X)
        {
            for (int32 Y = 0; Y < 4; ++Y)
            {
                const FIntPoint Coord(X, Y);
                const int32* Occupant = State.Tiles.Find(Coord);
                if (!Occupant || (*Occupant != INDEX_NONE && *Occupant != Entry.UnitId) || CombatPlanValidation::IsReservedByOther(State, Entry.UnitId, Coord)) continue;
                const FVector* Center = State.TileCenters.Find(Coord);
                if (!Center) continue;
                const double Distance = FVector::DistSquared2D(*Center, TargetLocation);
                if (Distance < BestDistance)
                {
                    BestDistance = Distance;
                    Command.DestinationCoord = Coord;
                }
            }
        }
        return Command;
    }
}

FCombatRoundCommand CombatAIPlanning::ChooseCommand(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, TFunctionRef<bool(const FCombatRoundCommand&)> IsAllowed)
{
    const FCombatRoundUnitView& Entry = View.Units[UnitIndex];
    FCombatRoundCommand Command = Entry.Command;
    Command.SkillId = NAME_None;
    // Try ordinary skills in authored order; retain the first legal fallback until all ordinary skills fail.
    // 일반 스킬을 작성 순서대로 검토하며 모두 사용할 수 없을 때를 위해 첫 유효 대체 행동을 보관합니다.
    for (FName SkillId : Entry.SkillIds)
    {
        const FCombatRoundSkill* Skill = CombatPlanValidation::FindSkill(State, SkillId);
        if (!IsPlannableSkill(Skill)) continue;
        int32 TargetIndex = INDEX_NONE;
        double TargetDistance = TNumericLimits<double>::Max();
        FCombatRoundCommand BestCommand;
        for (int32 CandidateIndex = 0; CandidateIndex < View.Units.Num(); ++CandidateIndex)
        {
            const FCombatRoundUnitView& Candidate = View.Units[CandidateIndex];
            if (!CombatSkillExecution::IsValidEffectTarget(Entry.Unit, Candidate.Unit, *Skill)) continue;
            const FCombatRoundCommand CandidateCommand = BuildCommand(View, State, UnitIndex, SkillId, *Skill, CandidateIndex);
            if (!IsAllowed(CandidateCommand)) continue;
            const double Distance = FVector::DistSquared2D(Entry.Unit->GetActorLocation(), Candidate.Unit->GetActorLocation());
            if (Distance < TargetDistance)
            {
                TargetIndex = CandidateIndex;
                TargetDistance = Distance;
                // Keep the command built for the nearest allowed target instead of rebuilding it.
                // 가장 가까운 허용 대상에 대해 만든 명령을 다시 만들지 않고 보관합니다.
                BestCommand = CandidateCommand;
            }
        }
        if (!View.Units.IsValidIndex(TargetIndex)) continue;
        if (!Skill->EffectTags.HasTag(ProjectACombatTags::Skill_AI_Fallback)) return BestCommand;
        if (Command.SkillId.IsNone()) Command = BestCommand;
    }
    return Command;
}

namespace
{
    using namespace RunItemAiTags;

    float HealthRatio(const AUnitBase* Unit)
    {
        const UAS_Unit* Attributes = IsValid(Unit) ? Unit->GetAttributeSet() : nullptr;
        return Attributes && Attributes->GetMaxHP() > 0.f ? Attributes->GetHP() / Attributes->GetMaxHP() : 1.f;
    }

    float Attribute(const AUnitBase* Unit, float (UAS_Unit::*Getter)() const)
    {
        const UAS_Unit* Attributes = IsValid(Unit) ? Unit->GetAttributeSet() : nullptr;
        return Attributes ? (Attributes->*Getter)() : 0.f;
    }

    bool IsSupportSkill(const FCombatRoundSkill& Skill)
    {
        return Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal) || Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Shield);
    }

    bool IsLiving(const FCombatRoundUnitView& Unit)
    {
        return IsValid(Unit.Unit) && Unit.Unit->IsUnitAlive();
    }

    bool HasSkillMatching(const CombatPlanValidation::FState& State, const FCombatRoundUnitView& Unit, TFunctionRef<bool(const FCombatRoundSkill&)> Predicate)
    {
        return Unit.SkillIds.ContainsByPredicate([&State, &Predicate](FName SkillId)
        {
            const FCombatRoundSkill* Skill = CombatPlanValidation::FindSkill(State, SkillId);
            return Skill && Predicate(*Skill);
        });
    }

    // An attacker is on a victim when its running action targets the victim or it dealt the victim's last damage.
    // 진행 중인 행동이 피해자를 노리거나 피해자에게 마지막 피해를 준 유닛을 공격자로 봅니다.
    bool IsAttacking(const FCombatRoundView& View, const FCombatAutoChoiceContext& Context, int32 AttackerIndex, int32 VictimIndex)
    {
        if (!View.Units.IsValidIndex(VictimIndex)) return false;
        const FCombatRoundUnitView& Attacker = View.Units[AttackerIndex];
        const FCombatRoundUnitView& Victim = View.Units[VictimIndex];
        if (Context.LastAttacker && Context.LastAttacker(VictimIndex) == Attacker.UnitId) return true;
        return !CombatRoundRules::IsTerminal(Attacker.ActionPhase) && !Attacker.Command.SkillId.IsNone() && Attacker.Command.TargetUnitId == Victim.UnitId;
    }

    // Picks the living ally other than the unit with the lowest score.
    // 자신을 제외한 생존 아군 중 점수가 가장 낮은 유닛을 고릅니다.
    int32 FindAlly(const FCombatRoundView& View, int32 UnitIndex, TFunctionRef<double(const FCombatRoundUnitView&)> Score)
    {
        int32 Best = INDEX_NONE;
        double BestScore = TNumericLimits<double>::Max();
        for (int32 Index = 0; Index < View.Units.Num(); ++Index)
        {
            const FCombatRoundUnitView& Candidate = View.Units[Index];
            if (Index == UnitIndex || Candidate.bEnemy != View.Units[UnitIndex].bEnemy || !IsLiving(Candidate)) continue;
            const double CandidateScore = Score(Candidate);
            if (CandidateScore < BestScore)
            {
                BestScore = CandidateScore;
                Best = Index;
            }
        }
        return Best;
    }

    struct FTargetCandidate
    {
        int32 Index = INDEX_NONE;
        FCombatRoundCommand Command;
    };

    // Chooses the target of one skill: support skills go to the most hurt ally, attacks follow the helmet filters and sort, else the nearest.
    // 스킬 하나의 대상을 고릅니다. 지원 스킬은 가장 다친 아군에게, 공격은 투구 조건·정렬을 따르며 없으면 가장 가까운 적입니다.
    bool ChooseTarget(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, FName SkillId, const FCombatRoundSkill& Skill, const FCombatAutoChoiceContext& Context, TFunctionRef<bool(const FCombatRoundCommand&)> IsLegal, FCombatRoundCommand& OutCommand, float& OutTargetRatio)
    {
        const FCombatRoundUnitView& Entry = View.Units[UnitIndex];
        TArray<FTargetCandidate> Candidates;
        for (int32 Index = 0; Index < View.Units.Num(); ++Index)
        {
            if (!IsLiving(View.Units[Index]) || !CombatSkillExecution::IsValidEffectTarget(Entry.Unit, View.Units[Index].Unit, Skill)) continue;
            FTargetCandidate Candidate{Index, BuildCommand(View, State, UnitIndex, SkillId, Skill, Index)};
            if (IsLegal(Candidate.Command)) Candidates.Add(MoveTemp(Candidate));
        }
        if (Candidates.IsEmpty()) return false;
        const FVector Origin = Entry.Unit->GetActorLocation();
        const auto Distance = [&View, &Origin](const FTargetCandidate& Candidate) { return FVector::DistSquared2D(Origin, View.Units[Candidate.Index].Unit->GetActorLocation()); };
        // A filter narrows the candidates only when someone passes it, so a missing match falls through to the next line.
        // 조건을 통과한 후보가 있을 때만 좁히므로 맞는 대상이 없으면 다음 줄로 넘어갑니다.
        const auto Narrow = [&Candidates](TFunctionRef<bool(const FTargetCandidate&)> Keep)
        {
            TArray<FTargetCandidate> Kept;
            for (const FTargetCandidate& Candidate : Candidates)
            {
                if (Keep(Candidate)) Kept.Add(Candidate);
            }
            if (!Kept.IsEmpty()) Candidates = MoveTemp(Kept);
        };
        TFunction<double(const FTargetCandidate&)> Score = Distance;
        if (IsSupportSkill(Skill))
        {
            // Defensive wearers below half HP look after themselves first.
            // 방어 줄 착용자는 HP가 절반 이하면 자신을 먼저 챙깁니다.
            if (Context.Rules.Contains(SkillDefensive) && HealthRatio(Entry.Unit) <= CombatAIPlanning::AllyDangerRatio) Narrow([UnitIndex](const FTargetCandidate& Candidate) { return Candidate.Index == UnitIndex; });
            Score = [&View](const FTargetCandidate& Candidate) { return static_cast<double>(HealthRatio(View.Units[Candidate.Index].Unit)); };
        }
        else
        {
            for (const FGameplayTag& Rule : Context.Rules)
            {
                if (Rule == FilterRangedWeapon) Narrow([&](const FTargetCandidate& Candidate) { return HasSkillMatching(State, View.Units[Candidate.Index], [](const FCombatRoundSkill& Other) { return Other.Kind == ECombatRoundSkillKind::Projectile; }); });
                else if (Rule == FilterHealer) Narrow([&](const FTargetCandidate& Candidate) { return HasSkillMatching(State, View.Units[Candidate.Index], [](const FCombatRoundSkill& Other) { return Other.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal); }); });
                else if (Rule == FilterLastAttacker && Context.LastAttacker) Narrow([&](const FTargetCandidate& Candidate) { return Context.LastAttacker(UnitIndex) == View.Units[Candidate.Index].UnitId; });
                else if (Rule == FilterNoStatus) Narrow([&](const FTargetCandidate& Candidate) { return View.Units[Candidate.Index].Statuses.IsEmpty(); });
                else if (Rule == FilterDisabled && Context.IsDisabled) Narrow([&](const FTargetCandidate& Candidate) { return Context.IsDisabled(Candidate.Index); });
                else if (Rule == FilterAllyAttacker || Rule == FilterGuardedAllyAttacker)
                {
                    // AllyAttacker guards the most hurt ally; GuardedAllyAttacker guards the nearest ally.
                    // AllyAttacker는 가장 다친 아군을, GuardedAllyAttacker는 가장 가까운 아군을 지킵니다.
                    const int32 Victim = Rule == FilterAllyAttacker
                        ? FindAlly(View, UnitIndex, [](const FCombatRoundUnitView& Ally) { return static_cast<double>(HealthRatio(Ally.Unit)); })
                        : FindAlly(View, UnitIndex, [&Origin](const FCombatRoundUnitView& Ally) { return FVector::DistSquared2D(Origin, Ally.Unit->GetActorLocation()); });
                    Narrow([&](const FTargetCandidate& Candidate) { return IsAttacking(View, Context, Candidate.Index, Victim); });
                }
            }
            if (Context.Rules.Contains(PartyShareTarget))
            {
                // Join the target the most allies are already attacking.
                // 가장 많은 아군이 이미 공격 중인 대상에 합류합니다.
                const auto Attackers = [&](const FTargetCandidate& Candidate)
                {
                    int32 Count = 0;
                    for (int32 Ally = 0; Ally < View.Units.Num(); ++Ally)
                    {
                        if (Ally != UnitIndex && View.Units[Ally].bEnemy == Entry.bEnemy && IsLiving(View.Units[Ally]) && IsAttacking(View, Context, Ally, Candidate.Index)) ++Count;
                    }
                    return Count;
                };
                int32 MostAttackers = 0;
                for (const FTargetCandidate& Candidate : Candidates) MostAttackers = FMath::Max(MostAttackers, Attackers(Candidate));
                if (MostAttackers > 0) Narrow([&](const FTargetCandidate& Candidate) { return Attackers(Candidate) == MostAttackers; });
            }
            const auto Unit = [&View](const FTargetCandidate& Candidate) { return View.Units[Candidate.Index].Unit.Get(); };
            if (Context.Rules.Contains(SortLowestHealth)) Score = [&](const FTargetCandidate& Candidate) { return static_cast<double>(Attribute(Unit(Candidate), &UAS_Unit::GetHP)); };
            else if (Context.Rules.Contains(SortHighestHealth)) Score = [&](const FTargetCandidate& Candidate) { return -static_cast<double>(Attribute(Unit(Candidate), &UAS_Unit::GetHP)); };
            else if (Context.Rules.Contains(SortFarthest)) Score = [&](const FTargetCandidate& Candidate) { return -Distance(Candidate); };
            else if (Context.Rules.Contains(SortHighestIntelligence)) Score = [&](const FTargetCandidate& Candidate) { return -static_cast<double>(Attribute(Unit(Candidate), &UAS_Unit::GetIntelligence)); };
            else if (Context.Rules.Contains(SortHighestPower)) Score = [&](const FTargetCandidate& Candidate) { return -static_cast<double>(FMath::Max(Attribute(Unit(Candidate), &UAS_Unit::GetStrength), Attribute(Unit(Candidate), &UAS_Unit::GetIntelligence))); };
            else if (Context.Rules.Contains(SortMostCrowded))
            {
                // Count the candidate's living teammates within four metres.
                // 후보 주변 4m 안의 생존 아군 수를 셉니다.
                Score = [&](const FTargetCandidate& Candidate)
                {
                    const FCombatRoundUnitView& Target = View.Units[Candidate.Index];
                    int32 Crowd = 0;
                    for (const FCombatRoundUnitView& Other : View.Units)
                    {
                        if (&Other != &Target && Other.bEnemy == Target.bEnemy && IsLiving(Other) && FVector::DistSquared2D(Other.Unit->GetActorLocation(), Target.Unit->GetActorLocation()) <= FMath::Square(400.0)) ++Crowd;
                    }
                    return -static_cast<double>(Crowd);
                };
            }
        }
        // Lowest score wins; the nearest candidate breaks ties.
        // 점수가 가장 낮은 후보를 고르며 같으면 가장 가까운 후보입니다.
        const FTargetCandidate* Best = nullptr;
        double BestScore = 0.0;
        double BestDistance = 0.0;
        for (const FTargetCandidate& Candidate : Candidates)
        {
            const double CandidateScore = Score(Candidate);
            const double CandidateDistance = Distance(Candidate);
            if (!Best || CandidateScore < BestScore - KINDA_SMALL_NUMBER || (FMath::IsNearlyEqual(CandidateScore, BestScore, KINDA_SMALL_NUMBER) && CandidateDistance < BestDistance))
            {
                Best = &Candidate;
                BestScore = CandidateScore;
                BestDistance = CandidateDistance;
            }
        }
        OutCommand = Best->Command;
        OutTargetRatio = HealthRatio(View.Units[Best->Index].Unit);
        return true;
    }

    struct FAutoOption
    {
        const FCombatRoundSkill* Skill = nullptr;
        FCombatRoundCommand Command;
        float TargetRatio = 1.f;
        double Remaining = 0.0;
    };

    // The option that charges first; the longer charge breaks ties so a stronger skill is not skipped.
    // 가장 먼저 충전되는 선택지이며 같으면 충전이 긴 강한 스킬을 고릅니다.
    const FAutoOption* FindSoonest(const TArray<FAutoOption>& Options)
    {
        const FAutoOption* Best = nullptr;
        for (const FAutoOption& Option : Options)
        {
            if (!Best || Option.Remaining < Best->Remaining - KINDA_SMALL_NUMBER || (FMath::IsNearlyEqual(Option.Remaining, Best->Remaining, KINDA_SMALL_NUMBER) && Option.Skill->CooldownSeconds > Best->Skill->CooldownSeconds)) Best = &Option;
        }
        return Best;
    }
}

FCombatRoundCommand CombatAIPlanning::ChooseAutoCommand(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, const FCombatAutoChoiceContext& Context, TFunctionRef<bool(const FCombatRoundCommand&)> IsLegal, bool& bOutWaiting)
{
    bOutWaiting = false;
    const FCombatRoundUnitView& Entry = View.Units[UnitIndex];
    FCombatRoundCommand Idle = Entry.Command;
    Idle.SkillId = NAME_None;
    TArray<FAutoOption> Support;
    TArray<FAutoOption> Attack;
    TArray<FAutoOption> Fallback;
    for (FName SkillId : Entry.SkillIds)
    {
        FAutoOption Option;
        Option.Skill = CombatPlanValidation::FindSkill(State, SkillId);
        if (!IsPlannableSkill(Option.Skill) || !ChooseTarget(View, State, UnitIndex, SkillId, *Option.Skill, Context, IsLegal, Option.Command, Option.TargetRatio)) continue;
        Option.Remaining = Context.RemainingCharge ? Context.RemainingCharge(SkillId) : 0.0;
        if (Option.Skill->EffectTags.HasTag(ProjectACombatTags::Skill_AI_Fallback)) Fallback.Add(MoveTemp(Option));
        else if (IsSupportSkill(*Option.Skill)) Support.Add(MoveTemp(Option));
        else Attack.Add(MoveTemp(Option));
    }
    // An ally in danger comes first: wait for the support skill even if an attack is ready, since any use resets every charge.
    // ProtectAlly reacts to any damage; Defensive also counts the wearer below half HP through its self target.
    // 위험한 아군이 먼저입니다. 사용하면 모든 충전이 초기화되므로 공격이 준비돼도 지원 스킬을 기다립니다.
    // ProtectAlly는 피해를 조금만 입어도 반응하고 Defensive는 HP 절반 이하인 자신을 대상으로 잡아 반영합니다.
    const float DangerRatio = Context.Rules.Contains(SkillProtectAlly) ? 0.999f : AllyDangerRatio;
    TArray<FAutoOption> Urgent = Support.FilterByPredicate([DangerRatio](const FAutoOption& Option) { return Option.TargetRatio < 0.999f && Option.TargetRatio <= DangerRatio; });
    const TArray<FAutoOption>& Pool = !Urgent.IsEmpty() ? Urgent : (!Attack.IsEmpty() ? Attack : Fallback);
    if (Pool.IsEmpty())
    {
        // Only support skills with nobody hurt: keep charging and wait.
        // 다친 아군이 없어 지원 스킬만 남으면 충전하며 기다립니다.
        bOutWaiting = !Support.IsEmpty();
        return Idle;
    }
    const FAutoOption* Chosen = nullptr;
    if (&Pool == &Attack)
    {
        // Wait for the strongest attack: the longest charge, or the highest power for HighestDamage; authored order breaks ties.
        // 가장 강한 공격을 기다립니다. 충전이 가장 긴 스킬이며 HighestDamage는 위력이 가장 높은 스킬이고 같으면 작성 순서입니다.
        const bool bByDamage = Context.Rules.Contains(SkillHighestDamage);
        for (const FAutoOption& Option : Attack)
        {
            const float Key = bByDamage ? Option.Skill->Power : Option.Skill->CooldownSeconds;
            const float BestKey = Chosen ? (bByDamage ? Chosen->Skill->Power : Chosen->Skill->CooldownSeconds) : 0.f;
            if (!Chosen || Key > BestKey + KINDA_SMALL_NUMBER) Chosen = &Option;
        }
    }
    else Chosen = FindSoonest(Pool);
    if (Chosen->Remaining > 0.0)
    {
        bOutWaiting = true;
        return Idle;
    }
    return Chosen->Command;
}

TArray<FCombatRoundCommand> CombatAIPlanning::CollectCommands(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, TFunctionRef<bool(const FCombatRoundCommand&)> IsAllowed)
{
    TArray<FCombatRoundCommand> Commands;
    const FCombatRoundUnitView& Entry = View.Units[UnitIndex];
    for (FName SkillId : Entry.SkillIds)
    {
        const FCombatRoundSkill* Skill = CombatPlanValidation::FindSkill(State, SkillId);
        if (!IsPlannableSkill(Skill)) continue;
        for (int32 CandidateIndex = 0; CandidateIndex < View.Units.Num(); ++CandidateIndex)
        {
            if (!CombatSkillExecution::IsValidEffectTarget(Entry.Unit, View.Units[CandidateIndex].Unit, *Skill)) continue;
            const FCombatRoundCommand Candidate = BuildCommand(View, State, UnitIndex, SkillId, *Skill, CandidateIndex);
            if (IsAllowed(Candidate)) Commands.Add(Candidate);
        }
    }
    return Commands;
}
