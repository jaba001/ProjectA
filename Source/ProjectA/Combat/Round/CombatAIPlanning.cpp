#include "Combat/Round/CombatAIPlanning.h"
#include "Game/Run/RunFirearms.h"
#include "Combat/Library/CombatCollisionPolicy.h"
#include "Combat/Round/CombatPlanValidator.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Engine/World.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunItemAiRules.h"
#include "Unit/UnitBase.h"
#include "Unit/CharacterEquipmentComponent.h"

int32 CombatAIPlanning::FindTacticAlly(const FCombatRoundView& View, int32 UnitIndex)
{
    if (!View.Units.IsValidIndex(UnitIndex) || !IsValid(View.Units[UnitIndex].Unit)) return INDEX_NONE;
    const FCombatRoundUnitView& Source = View.Units[UnitIndex];
    const int32 Slot = Source.Unit->GetTacticAllySlot();
    if (Slot == INDEX_NONE) return INDEX_NONE;
    return View.Units.IndexOfByPredicate([&Source, Slot](const FCombatRoundUnitView& Other)
    {
        return Other.bEnemy == Source.bEnemy
            && Other.Unit != Source.Unit
            && IsValid(Other.Unit)
            && Other.Unit->GetTacticSlot() == Slot
            && Other.Unit->IsUnitAlive();
    });
}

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
        return Skill && Skill->Kind != ECombatRoundSkillKind::Wait;
    }

    // Prefer a monster's own spell when command validation permits its MP cost and target.
    // 같은 몬스터의 기본 공격과 마법이 한 쌍일 때 비용과 대상 검증을 통과한 마법을 우선합니다.
    FName PreferredMonsterMagic(const FCombatRoundUnitView& Entry)
    {
        if (!Entry.bEnemy
            || Entry.OwnerSlot != 0
            || Entry.SkillIds.Num() != 2) return NAME_None;
        for (int32 Index = 0; Index < 2; ++Index)
        {
            FString MonsterId = Entry.SkillIds[Index].ToString();
            if (!MonsterId.RemoveFromStart(TEXT("SkillDefinitionDataAsset:DA_Monster_")) || MonsterId.IsEmpty()) continue;
            const FName Magic = Entry.SkillIds[1 - Index];
            if (Magic.ToString() != TEXT("SkillDefinitionDataAsset:DA_MonsterMagic_") + MonsterId) return NAME_None;
            return Magic;
        }
        return NAME_None;
    }

    FCombatRoundCommand BuildCommand(const FCombatRoundUnitView& Source, FName SkillId, const FCombatRoundUnitView& Target)
    {
        FCombatRoundCommand Command;
        Command.UnitId = Source.UnitId;
        Command.TargetUnitId = Target.UnitId;
        Command.SkillId = SkillId;
        return Command;
    }
}

FCombatRoundCommand CombatAIPlanning::ChooseCommand(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, TFunctionRef<bool(const FCombatRoundCommand&)> IsAllowed)
{
    const FCombatRoundUnitView& Entry = View.Units[UnitIndex];
    FCombatRoundCommand Command = CombatRoundRules::MakeIdleCommand(Entry);
    const FName PreferredMagic = PreferredMonsterMagic(Entry);
    // Try ordinary skills in authored order; retain the first legal fallback until all ordinary skills fail.
    // 일반 스킬을 작성 순서대로 검토하며 모두 사용할 수 없을 때를 위해 첫 유효 대체 행동을 보관합니다.
    for (FName SkillId : Entry.SkillIds)
    {
        const FCombatRoundSkill* Skill = CombatPlanValidation::FindSkill(State, SkillId, Entry.UnitId);
        if (!IsPlannableSkill(Skill)) continue;
        int32 TargetIndex = INDEX_NONE;
        double TargetDistance = TNumericLimits<double>::Max();
        FCombatRoundCommand BestCommand;
        for (int32 CandidateIndex = 0; CandidateIndex < View.Units.Num(); ++CandidateIndex)
        {
            const FCombatRoundUnitView& Candidate = View.Units[CandidateIndex];
            if (!CombatSkillExecution::IsValidEffectTarget(Entry.Unit, Candidate.Unit, *Skill)) continue;
            const FCombatRoundCommand CandidateCommand = BuildCommand(Entry, SkillId, View.Units[CandidateIndex]);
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
        if (SkillId == PreferredMagic) return BestCommand;
        if (PreferredMagic.IsNone() && !Skill->EffectTags.HasTag(ProjectACombatTags::Skill_AI_Fallback)) return BestCommand;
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
        return Unit.SkillIds.ContainsByPredicate([&State, &Predicate, &Unit](FName SkillId)
        {
            const FCombatRoundSkill* Skill = CombatPlanValidation::FindSkill(State, SkillId, Unit.UnitId);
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
        int32 ExpectedHits = 1;
        int32 AllyAttackers = 0;
    };

    bool IsTelegraphing(const FCombatRoundUnitView& Entry)
    {
        return Entry.ActionPhase == ECombatRoundActionPhase::Casting
            && !Entry.Command.SkillId.IsNone()
            && !Entry.bSkillImpactSettled;
    }

    bool IsIsolated(const FCombatRoundView& View, const FCombatRoundUnitView& Target)
    {
        for (const FCombatRoundUnitView& Other : View.Units)
        {
            if (&Other != &Target
                && Other.bEnemy == Target.bEnemy
                && IsLiving(Other)
                && FVector::DistSquared2D(Other.Unit->GetActorLocation(), Target.Unit->GetActorLocation()) <= FMath::Square(300.0)) return false;
        }
        return true;
    }

    // Estimate only for helmets that compare coverage. Damage still depends on the actual hit test.
    // 적중 범위를 비교하는 투구만 예상 인원을 계산하며 피해는 실제 충돌 판정으로 결정합니다.
    int32 EstimateHits(const FCombatRoundView& View, int32 UnitIndex, int32 TargetIndex, const FCombatRoundSkill& Skill)
    {
        int32 Hits = 0;
        if (Skill.Variant.Shape.IsValid())
        {
            CombatSkillVariants::MeetsTargetRule(View, UnitIndex, TargetIndex, Skill, &Hits);
            return Hits;
        }
        const bool bChain = Skill.Chain.MaxTargets > 1 || Skill.Variant.ChainCount > 0;
        const bool bTwin = Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Trigger.Dual")));
        const bool bArea = Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Area) || Skill.bUseMeleeAreaCollision;
        if (!bChain
            && !bTwin
            && !bArea) return 1;
        AUnitBase* Source = View.Units[UnitIndex].Unit;
        AUnitBase* Target = View.Units[TargetIndex].Unit;
        UWorld* World = Source->GetWorld();
        if (!World) return 1;
        const FVector Start = Source->GetActorLocation();
        const FVector Primary = Target->GetActorLocation();
        const FVector Origin = bChain || bArea ? Primary : Start;
        const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(World, Source);
        const FCollisionResponseParams Responses = CombatCollisionPolicy::WorldResponses();
        const float AreaRange = Skill.bUseMeleeAreaCollision ? Skill.MeleeAreaHalfExtent.Y : Skill.EffectHalfExtent.Y;
        const float JumpRange = Skill.Chain.JumpDistance > 0.f ? Skill.Chain.JumpDistance : Skill.HitRange;
        const float Range = bChain ? JumpRange : (bArea ? AreaRange : Skill.HitRange);
        const int32 Limit = bChain ? FMath::Max(Skill.Chain.MaxTargets, Skill.Variant.ChainCount + 1) : (bTwin ? 2 : MAX_int32);
        Hits = 1;
        for (const FCombatRoundUnitView& Other : View.Units)
        {
            if (Other.Unit == Target || !IsLiving(Other)) continue;
            if (!CombatSkillExecution::IsValidEffectTarget(Source, Other.Unit, Skill)) continue;
            const FVector Location = Other.Unit->GetActorLocation();
            if (FVector::DistSquared2D(Location, Origin) > FMath::Square(Range)) continue;
            if (World->LineTraceTestByChannel(Origin, Location, ECC_WorldDynamic, Params, Responses)) continue;
            if (++Hits >= Limit) break;
        }
        return Hits;
    }

    bool IsUrgent(const FCombatAutoChoiceContext& Context, float TargetRatio);

    // Chooses the target of one skill: support skills go to the most hurt ally, attacks follow the helmet filters and sort, else the nearest.
    // 스킬 하나의 대상을 고릅니다. 지원 스킬은 가장 다친 아군에게, 공격은 투구 조건·정렬을 따르며 없으면 가장 가까운 적입니다.
    bool ChooseTarget(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, FName SkillId, const FCombatRoundSkill& Skill,
        const FCombatAutoChoiceContext& Context, TFunctionRef<bool(const FCombatRoundCommand&)> IsLegal, FCombatRoundCommand& OutCommand, float& OutTargetRatio, int32& OutHits)
    {
        const FCombatRoundUnitView& Entry = View.Units[UnitIndex];
        TArray<FTargetCandidate, TInlineAllocator<CombatRoundRules::MaxPveUnits>> Candidates;
        for (int32 Index = 0; Index < View.Units.Num(); ++Index)
        {
            if (!IsLiving(View.Units[Index]) || !CombatSkillExecution::IsValidEffectTarget(Entry.Unit, View.Units[Index].Unit, Skill)) continue;
            FTargetCandidate Candidate{Index, BuildCommand(Entry, SkillId, View.Units[Index])};
            if (IsLegal(Candidate.Command)) Candidates.Add(MoveTemp(Candidate));
        }
        if (Candidates.IsEmpty()) return false;
        const int32 TacticAlly = CombatAIPlanning::FindTacticAlly(View, UnitIndex);
        const FVector Origin = Entry.Unit->GetActorLocation();
        const auto Distance = [&View, &Origin](const FTargetCandidate& Candidate) { return FVector::DistSquared2D(Origin, View.Units[Candidate.Index].Unit->GetActorLocation()); };
        // A filter narrows the candidates only when someone passes it, so a missing match falls through to the next line.
        // 조건을 통과한 후보가 있을 때만 좁히므로 맞는 대상이 없으면 다음 줄로 넘어갑니다.
        const auto Narrow = [&Candidates](TFunctionRef<bool(const FTargetCandidate&)> Keep)
        {
            int32 Kept = 0;
            for (int32 Index = 0; Index < Candidates.Num(); ++Index)
            {
                if (!Keep(Candidates[Index])) continue;
                if (Index != Kept) Candidates[Kept] = MoveTemp(Candidates[Index]);
                ++Kept;
            }
            if (Kept > 0) Candidates.SetNum(Kept, EAllowShrinking::No);
            return Kept > 0;
        };
        TFunction<double(const FTargetCandidate&)> Score = Distance;
        const auto Unit = [&View](const FTargetCandidate& Candidate) { return View.Units[Candidate.Index].Unit.Get(); };
        if (IsSupportSkill(Skill))
        {
            const bool bSpread = Context.Rules.Contains(SkillSpreadShield) && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Shield);
            if (bSpread)
            {
                Narrow([&](const FTargetCandidate& Candidate) { return Attribute(Unit(Candidate), &UAS_Unit::GetShield) <= 0.f || HealthRatio(Unit(Candidate)) <= 0.3f; });
            }
            if (TacticAlly != INDEX_NONE
                && (bSpread || Context.Rules.Contains(SkillProtectAlly))
                && IsUrgent(Context, HealthRatio(View.Units[TacticAlly].Unit)))
            {
                Narrow([TacticAlly](const FTargetCandidate& Candidate) { return Candidate.Index == TacticAlly; });
            }
            // Defensive wearers below half HP look after themselves first.
            // 방어 줄 착용자는 HP가 절반 이하면 자신을 먼저 챙깁니다.
            if (Context.Rules.Contains(SkillDefensive) && HealthRatio(Entry.Unit) <= CombatAIPlanning::AllyDangerRatio) Narrow([UnitIndex](const FTargetCandidate& Candidate) { return Candidate.Index == UnitIndex; });
            Score = [&View](const FTargetCandidate& Candidate) { return static_cast<double>(HealthRatio(View.Units[Candidate.Index].Unit)); };
        }
        else if (RunFirearms::PrefersFarthest(Skill.EffectTags))
        {
            Score = [&](const FTargetCandidate& Candidate) { return -Distance(Candidate); };
        }
        else
        {
            if (Context.Rules.Contains(SkillAreaThree)
                || Context.Rules.Contains(SkillMultiHit)
                || Context.Rules.Contains(FilterTwinAim))
            {
                int32 MostHits = 0;
                for (FTargetCandidate& Candidate : Candidates)
                {
                    Candidate.ExpectedHits = EstimateHits(View, UnitIndex, Candidate.Index, Skill);
                    MostHits = FMath::Max(MostHits, Candidate.ExpectedHits);
                }
                const int32 Threshold = Context.Rules.Contains(SkillAreaThree) ? 3 : 2;
                if (MostHits >= Threshold) Narrow([MostHits](const FTargetCandidate& Candidate) { return Candidate.ExpectedHits == MostHits; });
            }
            for (const FGameplayTag& Rule : Context.Rules)
            {
                if (Rule == FilterRangedWeapon) Narrow([&](const FTargetCandidate& Candidate) { return HasSkillMatching(State, View.Units[Candidate.Index], [](const FCombatRoundSkill& Other) { return Other.Kind == ECombatRoundSkillKind::Projectile; }); });
                else if (Rule == FilterHealer) Narrow([&](const FTargetCandidate& Candidate) { return HasSkillMatching(State, View.Units[Candidate.Index], [](const FCombatRoundSkill& Other) { return Other.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal); }); });
                else if (Rule == FilterLastAttacker && Context.LastAttacker) Narrow([&](const FTargetCandidate& Candidate) { return Context.LastAttacker(UnitIndex) == View.Units[Candidate.Index].UnitId; });
                else if (Rule == FilterNoStatus) Narrow([&](const FTargetCandidate& Candidate) { return CombatStatusRules::CountAilments(View.Units[Candidate.Index].Statuses) == 0; });
                else if (Rule == FilterShielded) Narrow([&](const FTargetCandidate& Candidate) { return Attribute(Unit(Candidate), &UAS_Unit::GetShield) > 0.f; });
                else if (Rule == FilterNearby) Narrow([&](const FTargetCandidate& Candidate) { return Distance(Candidate) <= FMath::Square(300.0); });
                else if (Rule == FilterOpenShot)
                {
                    Narrow([&](const FTargetCandidate& Candidate)
                    {
                        const FVector End = Unit(Candidate)->GetActorLocation();
                        for (const auto& Other : View.Units)
                        {
                            if (Other.bEnemy == Entry.bEnemy || !IsValid(Other.Unit)
                                || Other.Unit == Unit(Candidate) || !Other.Unit->IsUnitAlive()) continue;
                            if (FMath::PointDistToSegment(Other.Unit->GetActorLocation(), Origin, End) <= 35.f + Skill.ProjectileRadius) return false;
                        }
                        return true;
                    });
                }
                else if (Rule == FilterApproaching) Narrow([&](const FTargetCandidate& Candidate) { return View.Units[Candidate.Index].ActionPhase == ECombatRoundActionPhase::Approaching; });
                else if (Rule == FilterUnpoisoned)
                {
                    Narrow([&](const FTargetCandidate& Candidate) { return !CombatStatusRules::Has(View.Units[Candidate.Index].Statuses, ProjectACombatTags::Status_Poisoned); });
                }
                else if (Rule == FilterUnburned)
                {
                    Narrow([&](const FTargetCandidate& Candidate) { return !CombatStatusRules::Has(View.Units[Candidate.Index].Statuses, ProjectACombatTags::Status_Burning); });
                }
                else if (Rule == FilterBleeding || Rule == FilterBurning)
                {
                    const FGameplayTag Status = Rule == FilterBleeding ? ProjectACombatTags::Status_Bleeding.GetTag() : ProjectACombatTags::Status_Burning.GetTag();
                    Narrow([&](const FTargetCandidate& Candidate) { return CombatStatusRules::Has(View.Units[Candidate.Index].Statuses, Status); });
                }
                else if (Rule == FilterPoisoned
                    || Rule == FilterShocked
                    || Rule == FilterChilled)
                {
                    const FGameplayTag Status = Rule == FilterPoisoned ? ProjectACombatTags::Status_Poisoned.GetTag()
                        : (Rule == FilterShocked ? ProjectACombatTags::Status_Shocked.GetTag() : ProjectACombatTags::Status_Chilled.GetTag());
                    Narrow([&](const FTargetCandidate& Candidate) { return CombatStatusRules::Has(View.Units[Candidate.Index].Statuses, Status); });
                }
                else if (Rule == FilterCasting) Narrow([&](const FTargetCandidate& Candidate) { return IsTelegraphing(View.Units[Candidate.Index]); });
                else if (Rule == FilterIsolated) Narrow([&](const FTargetCandidate& Candidate) { return IsIsolated(View, View.Units[Candidate.Index]); });
                else if (Rule == FilterPursue) Narrow([&](const FTargetCandidate& Candidate) { return Context.Memory.PursuitTargetId == View.Units[Candidate.Index].UnitId; });
                else if (Rule == FilterRevenge) Narrow([&](const FTargetCandidate& Candidate) { return Context.Memory.RevengeTargetId == View.Units[Candidate.Index].UnitId; });
                else if (Rule == FilterEvadedCaster
                    || (Rule == FilterEvadedShooter
                        && Context.bEvadedProjectile))
                {
                    Narrow([&](const FTargetCandidate& Candidate) { return Context.EvadedCasterId == View.Units[Candidate.Index].UnitId; });
                }
                else if (Rule == FilterUnengaged)
                {
                    Narrow([&](const FTargetCandidate& Candidate)
                    {
                        for (int32 Ally = 0; Ally < View.Units.Num(); ++Ally)
                        {
                            if (Ally != UnitIndex
                                && View.Units[Ally].bEnemy == Entry.bEnemy
                                && IsLiving(View.Units[Ally])
                                && IsAttacking(View, Context, Ally, Candidate.Index)) return false;
                        }
                        return true;
                    });
                }
                else if (Rule == FilterDisabled && Context.IsDisabled) Narrow([&](const FTargetCandidate& Candidate) { return Context.IsDisabled(Candidate.Index); });
                else if (Rule == FilterAllyAttacker || Rule == FilterGuardedAllyAttacker)
                {
                    // Only a legal guard or cover target overrides the original helmet filter.
                    // 지정 동료를 호위하거나 엄호할 수 있는 유효 표적이 있을 때만 기존 투구 조건보다 우선합니다.
                    if (TacticAlly != INDEX_NONE && Narrow([&](const FTargetCandidate& Candidate)
                    {
                        if (Rule == FilterGuardedAllyAttacker) return IsAttacking(View, Context, Candidate.Index, TacticAlly);
                        const FCombatRoundUnitView& Threat = View.Units[Candidate.Index];
                        return Threat.ActionPhase == ECombatRoundActionPhase::Approaching && Threat.Command.TargetUnitId == View.Units[TacticAlly].UnitId;
                    })) continue;
                    const int32 Victim = Rule == FilterAllyAttacker
                        ? FindAlly(View, UnitIndex, [](const FCombatRoundUnitView& Ally) { return static_cast<double>(HealthRatio(Ally.Unit)); })
                        : FindAlly(View, UnitIndex, [&Origin](const FCombatRoundUnitView& Ally) { return FVector::DistSquared2D(Origin, Ally.Unit->GetActorLocation()); });
                    Narrow([&](const FTargetCandidate& Candidate) { return IsAttacking(View, Context, Candidate.Index, Victim); });
                }
            }
            if (Context.Rules.Contains(PartyShareTarget))
            {
                if (TacticAlly != INDEX_NONE)
                {
                    const FCombatRoundUnitView& Ally = View.Units[TacticAlly];
                    if (!CombatRoundRules::IsTerminal(Ally.ActionPhase) && !Ally.Command.SkillId.IsNone())
                    {
                        Narrow([&](const FTargetCandidate& Candidate) { return View.Units[Candidate.Index].UnitId == Ally.Command.TargetUnitId; });
                    }
                }
                // Join the target the most allies are already attacking.
                // 가장 많은 아군이 이미 공격 중인 대상에 합류합니다.
                int32 MostAttackers = 0;
                for (FTargetCandidate& Candidate : Candidates)
                {
                    for (int32 Ally = 0; Ally < View.Units.Num(); ++Ally)
                    {
                        if (Ally != UnitIndex
                            && View.Units[Ally].bEnemy == Entry.bEnemy
                            && IsLiving(View.Units[Ally])
                            && IsAttacking(View, Context, Ally, Candidate.Index)) ++Candidate.AllyAttackers;
                    }
                    MostAttackers = FMath::Max(MostAttackers, Candidate.AllyAttackers);
                }
                if (MostAttackers > 0) Narrow([MostAttackers](const FTargetCandidate& Candidate) { return Candidate.AllyAttackers == MostAttackers; });
            }
            if (Context.Rules.Contains(SortLowestHealth)) Score = [&](const FTargetCandidate& Candidate) { return static_cast<double>(Attribute(Unit(Candidate), &UAS_Unit::GetHP)); };
            else if (Context.Rules.Contains(SortHighestHealth)) Score = [&](const FTargetCandidate& Candidate) { return -static_cast<double>(Attribute(Unit(Candidate), &UAS_Unit::GetHP)); };
            else if (Context.Rules.Contains(SortFarthest)) Score = [&](const FTargetCandidate& Candidate) { return -Distance(Candidate); };
            else if (Context.Rules.Contains(SortNearest)) Score = Distance;
            else if (Context.Rules.Contains(SortHighestIntelligence)) Score = [&](const FTargetCandidate& Candidate) { return -static_cast<double>(Attribute(Unit(Candidate), &UAS_Unit::GetIntelligence)); };
            else if (Context.Rules.Contains(SortHighestStrength)) Score = [&](const FTargetCandidate& Candidate) { return -static_cast<double>(Attribute(Unit(Candidate), &UAS_Unit::GetStrength)); };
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
        OutHits = Best->ExpectedHits;
        OutTargetRatio = HealthRatio(View.Units[Best->Index].Unit);
        return true;
    }

    // ChooseTarget's gate without ranking: stops at the first living, valid and legal target.
    // 순위 계산 없는 ChooseTarget의 관문이며 살아 있고 유효하며 합법인 첫 대상에서 멈춥니다.
    bool HasLegalTarget(const FCombatRoundView& View, int32 UnitIndex, FName SkillId, const FCombatRoundSkill& Skill, TFunctionRef<bool(const FCombatRoundCommand&)> IsLegal)
    {
        const FCombatRoundUnitView& Entry = View.Units[UnitIndex];
        for (const FCombatRoundUnitView& Target : View.Units)
        {
            if (!IsLiving(Target) || !CombatSkillExecution::IsValidEffectTarget(Entry.Unit, Target.Unit, Skill)) continue;
            if (IsLegal(BuildCommand(Entry, SkillId, Target))) return true;
        }
        return false;
    }

    // True when the unit has a plannable skill and every one of them still has charge left; without charge data the normal choice runs.
    // 계획 가능한 스킬이 있고 모두 충전이 남았을 때 참이며 충전 정보가 없으면 기존 선택을 따릅니다.
    bool IsEverySkillCharging(const CombatPlanValidation::FState& State, const FCombatRoundUnitView& Entry, const FCombatAutoChoiceContext& Context)
    {
        if (!Context.RemainingCharge) return false;
        bool bAnyPlannable = false;
        for (FName SkillId : Entry.SkillIds)
        {
            if (!IsPlannableSkill(CombatPlanValidation::FindSkill(State, SkillId, Entry.UnitId))) continue;
            if (Context.RemainingCharge(SkillId) <= 0.0) return false;
            bAnyPlannable = true;
        }
        return bAnyPlannable;
    }

    struct FAutoOption
    {
        const FCombatRoundSkill* Skill = nullptr;
        FCombatRoundCommand Command;
        float TargetRatio = 1.f;
        double Remaining = 0.0;
        int32 Hits = 1;
    };

    float EquippedPower(const FCombatRoundUnitView& Entry, const FCombatRoundSkill& Action, const FCombatRoundUnitView* Target)
    {
        FCombatRoundSkill Hit = Action;
        if (IsValid(Entry.Unit))
        {
            const UCharacterEquipmentComponent* Gear = Entry.Unit->CharacterEquipment;
            if (Gear && Gear->HasEquipmentLoadout() && !CombatSkillExecution::ResolveEquippedPower(Gear->GetEquipment(), Hit)) return 0.f;
            Hit.Power += Entry.Unit->GetAttackStatBonus(Hit.Variant.UnitId == INDEX_NONE ? Hit.EffectTags : Hit.Variant.OriginalTags);
        }
        return Hit.Power * (Target && IsValid(Target->Unit) ? CombatSkillVariants::DamageScale(Hit, *Target) : Hit.Variant.PowerScale);
    }

    bool IsThreatened(const FCombatRoundView& View, const FCombatRoundUnitView& Entry)
    {
        for (const FCombatRoundUnitView& Other : View.Units)
        {
            if (Other.bEnemy == Entry.bEnemy || !IsLiving(Other)) continue;
            const bool bTargeted = Other.Command.TargetUnitId == Entry.UnitId && !CombatRoundRules::IsTerminal(Other.ActionPhase);
            if (!bTargeted) continue;
            if (IsTelegraphing(Other) || FVector::DistSquared2D(Other.Unit->GetActorLocation(), Entry.Unit->GetActorLocation()) <= FMath::Square(300.0)) return true;
        }
        return false;
    }

    bool CanInterrupt(const FCombatRoundView& View, const CombatPlanValidation::FState& State, const FCombatRoundUnitView& Entry, const FAutoOption& Option)
    {
        if (!Option.Skill->EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Trigger.Interrupt")))) return false;
        const FCombatRoundUnitView* Target = View.Units.FindByPredicate([&Option](const FCombatRoundUnitView& Unit) { return Unit.UnitId == Option.Command.TargetUnitId; });
        if (!Target || !IsTelegraphing(*Target)) return false;
        const FCombatRoundSkill* Cast = CombatPlanValidation::FindSkill(State, Target->Command.SkillId, Target->UnitId);
        if (!Cast) return false;
        const double Distance = FVector::Dist2D(Entry.Unit->GetActorLocation(), Target->Unit->GetActorLocation());
        const double Travel = FMath::Max(0.0, Distance - Option.Skill->HitRange) / FMath::Max(1.f, Option.Skill->MoveSpeed);
        // Compare real times: the target's cast keeps the time scale it started with and this unit would start at its current speed.
        // 실제 시각으로 비교합니다. 대상의 시전은 시작할 때 고정한 시간 배율을, 이 유닛은 현재 속도의 시간 배율을 씁니다.
        const double OwnWindup = Option.Skill->WindupSeconds * CombatRoundRules::SkillTimeScale(Entry.Speed);
        return View.ElapsedSeconds + FMath::Max(0.0, Option.Remaining) + OwnWindup + Travel <= Target->StartDelay + Cast->WindupSeconds * Target->ActionTimeScale;
    }

    // A retaliation skill under the Reaction line waits until someone threatens the unit.
    // Reaction 줄의 반격 스킬은 유닛이 위협받을 때까지 후보에서 빠집니다.
    bool IsHeldReaction(const FCombatRoundView& View, const FCombatRoundUnitView& Entry, const FCombatAutoChoiceContext& Context, const FCombatRoundSkill& Skill)
    {
        return Context.Rules.Contains(SkillReaction)
            && Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Trigger.Retaliate")))
            && !IsThreatened(View, Entry);
    }

    // ProtectAlly reacts to any damage; Defensive also counts the wearer below half HP through its self target.
    // ProtectAlly는 피해를 조금만 입어도 반응하고 Defensive는 HP 절반 이하인 자신을 대상으로 잡아 반영합니다.
    bool IsUrgent(const FCombatAutoChoiceContext& Context, float TargetRatio)
    {
        return Context.Rules.Contains(SkillProtectAlly) ? TargetRatio < 1.f : TargetRatio <= CombatAIPlanning::AllyDangerRatio;
    }

    // Only a matching tactical line promotes a basic attack over the normal active pool.
    // 전술 조건에 맞을 때만 기본 공격이 일반 액티브 후보보다 앞섭니다.
    int32 TacticalPriority(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, const FCombatAutoChoiceContext& Context, const FAutoOption& Option)
    {
        const FCombatRoundSkill& Skill = *Option.Skill;
        const FCombatRoundUnitView& Entry = View.Units[UnitIndex];
        for (const FGameplayTag& Rule : Context.Rules)
        {
            if (Rule == SkillQuickResponse && Option.Remaining <= 0.0) return 1;
            if (Rule == SkillMelee && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)) return 1;
            if (Rule == SkillProjectile && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Projectile)) return 1;
            if (Rule == SkillInterrupt && CanInterrupt(View, State, Entry, Option)) return 1;
            if (Rule == SkillReaction && Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Trigger.Retaliate")))) return 1;
            if (Rule == SkillSaveAmmo
                && Entry.Ammo > 0
                && Entry.Ammo <= 5
                && Skill.AmmoCost > 0) return 6 - Skill.AmmoCost;
            if (Rule == SkillAreaThree)
            {
                if (Option.Hits >= 3) return Option.Hits;
                if (!CombatRoundRules::CanHitMultipleTargets(Skill) && !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Area)) return 1;
            }
            if ((Rule == SkillMultiHit
                    || Rule == FilterTwinAim)
                && Option.Hits > 1) return Option.Hits;
        }
        return 0;
    }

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

    // With both staff basics charged, keep the chosen target and strike only within melee reach.
    // 지팡이 기본기 둘이 모두 충전되면 표적을 유지하고 근접 사거리 안에서만 타격합니다.
    const FAutoOption* ChooseFallback(const FCombatRoundView& View, const FCombatRoundUnitView& Entry, const TArray<FAutoOption>& Options)
    {
        const FAutoOption* First = FindSoonest(Options);
        if (!First
            || First->Remaining > 0.0
            || !First->Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)) return First;
        const int32 TargetId = First->Command.TargetUnitId;
        const FCombatRoundUnitView* Target = View.Units.FindByPredicate([TargetId](const FCombatRoundUnitView& Unit) { return Unit.UnitId == TargetId; });
        if (!Target || !IsLiving(*Target)) return First;
        const double Distance = FVector::DistSquared2D(Entry.Unit->GetActorLocation(), Target->Unit->GetActorLocation());
        if (Distance <= FMath::Square(First->Skill->HitRange)) return First;
        for (const FAutoOption& Option : Options)
        {
            if (Option.Command.TargetUnitId == TargetId
                && Option.Remaining <= 0.0
                && Option.Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic)
                && Option.Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Projectile)) return &Option;
        }
        return First;
    }
}

FCombatRoundCommand CombatAIPlanning::ChooseAutoCommand(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, const FCombatAutoChoiceContext& Context,
    TFunctionRef<bool(const FCombatRoundCommand&)> IsLegal, bool& bOutWaiting, FName* OrderedChoice)
{
    if (OrderedChoice) *OrderedChoice = NAME_None;
    bOutWaiting = false;
    const FCombatRoundUnitView& Entry = View.Units[UnitIndex];
    const FCombatRoundCommand Idle = CombatRoundRules::MakeIdleCommand(Entry);
    // With every skill charging the choice can only be a wait, so one usable skill and target settles it.
    // 모든 스킬이 충전 중이면 결과는 대기뿐이므로 사용할 수 있는 스킬과 대상 하나로 결정합니다.
    if (IsEverySkillCharging(State, Entry, Context))
    {
        for (FName SkillId : Entry.SkillIds)
        {
            const FCombatRoundSkill* Skill = CombatPlanValidation::FindSkill(State, SkillId, Entry.UnitId);
            if (!IsPlannableSkill(Skill) || IsHeldReaction(View, Entry, Context, *Skill)) continue;
            if (HasLegalTarget(View, UnitIndex, SkillId, *Skill, IsLegal))
            {
                bOutWaiting = true;
                return Idle;
            }
        }
        return Idle;
    }
    const FName PreferredMagic = PreferredMonsterMagic(Entry);
    TArray<FAutoOption> Support;
    TArray<FAutoOption> Attack;
    TArray<FAutoOption> Fallback;
    for (FName SkillId : Entry.SkillIds)
    {
        FAutoOption Option;
        Option.Skill = CombatPlanValidation::FindSkill(State, SkillId, Entry.UnitId);
        if (!IsPlannableSkill(Option.Skill) || IsHeldReaction(View, Entry, Context, *Option.Skill)) continue;
        if (!ChooseTarget(View, State, UnitIndex, SkillId, *Option.Skill, Context, IsLegal, Option.Command, Option.TargetRatio, Option.Hits)) continue;
        Option.Remaining = Context.RemainingCharge ? Context.RemainingCharge(SkillId) : 0.0;
        // Wait only for a legal spell so an unaffordable spell never delays the basic attack.
        // 기본 공격과 충전량을 공유하므로 비용과 대상 검증을 통과한 마법만 기다립니다.
        if (SkillId == PreferredMagic)
        {
            bOutWaiting = Option.Remaining > 0.0;
            return bOutWaiting ? Idle : Option.Command;
        }
        if (Option.Skill->EffectTags.HasTag(ProjectACombatTags::Skill_AI_Fallback)) Fallback.Add(MoveTemp(Option));
        else if (IsSupportSkill(*Option.Skill)) Support.Add(MoveTemp(Option));
        else Attack.Add(MoveTemp(Option));
    }
    // An ally in danger comes first: wait for the support skill even if an attack is ready, since any use resets every charge.
    // 위험한 아군이 먼저입니다. 사용하면 모든 충전이 초기화되므로 공격이 준비돼도 지원 스킬을 기다립니다.
    TArray<FAutoOption> Urgent = Support.FilterByPredicate([&Context](const FAutoOption& Option) { return IsUrgent(Context, Option.TargetRatio); });
    // Rank legal targets before checking charge so fast basics cannot starve a slower choice.
    // 빠른 기본기가 느린 선택을 계속 밀어내지 않도록 충전 확인 전에 유효한 대상을 정렬합니다.
    const FRunSkillPriority* Setting = Context.SkillPriority;
    if (Setting && Setting->Mode != ERunSkillMode::Auto)
    {
        const TArray<FName> Order = Setting->Arrange(Entry.SkillIds);
        if (!Urgent.IsEmpty())
        {
            for (FName Id : Order)
            {
                const FAutoOption* Aid = Urgent.FindByPredicate([Id](const FAutoOption& Option) { return Option.Command.SkillId == Id; });
                if (!Aid) continue;
                bOutWaiting = Aid->Remaining > 0.0;
                return bOutWaiting ? Idle : Aid->Command;
            }
        }
        const int32 Start = Setting->Mode == ERunSkillMode::Cycle ? Order.IndexOfByKey(Context.Memory.LastPrioritySkill) + 1 : 0;
        const FAutoOption* Selected = nullptr;
        const bool bInterrupt = Context.Rules.Contains(SkillInterrupt);
        for (int32 Offset = 0; Offset < Order.Num(); ++Offset)
        {
            const FName Id = Order[(Start + Offset) % Order.Num()];
            const auto Match = [Id](const FAutoOption& Option) { return Option.Command.SkillId == Id; };
            const FAutoOption* Candidate = Attack.FindByPredicate(Match);
            if (!Candidate) Candidate = Fallback.FindByPredicate(Match);
            if (!Candidate) continue;
            if (bInterrupt && CanInterrupt(View, State, Entry, *Candidate))
            {
                bOutWaiting = Candidate->Remaining > 0.0;
                return bOutWaiting ? Idle : Candidate->Command;
            }
            if (!Selected) Selected = Candidate;
            if (!bInterrupt) break;
        }
        if (Selected)
        {
            bOutWaiting = Selected->Remaining > 0.0;
            if (!bOutWaiting && OrderedChoice) *OrderedChoice = Selected->Command.SkillId;
            return bOutWaiting ? Idle : Selected->Command;
        }
    }
    // Keep explicit orders and only prefer a legal Bolt when Hex has no second enemy.
    // 직접 지정한 순서를 유지하고 뒤바뀐 길로 맞힐 다른 적이 없을 때만 사용 가능한 마력탄을 우선합니다.
    static const FGameplayTag HexTag = FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Hex"));
    static const FGameplayTag BoltTag = FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Bolt"));
    const int32 HexIndex = Attack.IndexOfByPredicate([](const FAutoOption& Option) { return Option.Skill->EffectTags.HasTagExact(HexTag); });
    if (HexIndex != INDEX_NONE && Fallback.ContainsByPredicate([](const FAutoOption& Option) { return Option.Skill->EffectTags.HasTagExact(BoltTag); }))
    {
        const FAutoOption& Hex = Attack[HexIndex];
        const bool bHasOtherEnemy = View.Units.ContainsByPredicate([&](const FCombatRoundUnitView& Other)
        {
            return Other.UnitId != Hex.Command.TargetUnitId && CombatSkillExecution::IsValidEffectTarget(Entry.Unit, Other.Unit, *Hex.Skill);
        });
        if (!bHasOtherEnemy) Attack.RemoveAt(HexIndex);
    }
    // Only automatic selection alternates weapon specials. A lethal hit or a timely interrupt can repeat.
    // 자동 선택만 무기 전용기를 교대하며 마무리와 제때 가능한 차단은 반복할 수 있습니다.
    if (Urgent.IsEmpty()
        && !Context.PreviousSkill.IsNone()
        && Attack.Num() + Fallback.Num() > 1)
    {
        const int32 Repeat = Attack.IndexOfByPredicate([&](const FAutoOption& Option) { return Option.Command.SkillId == Context.PreviousSkill; });
        if (Attack.IsValidIndex(Repeat))
        {
            const FAutoOption& Option = Attack[Repeat];
            const FGameplayTagContainer& Tags = Option.Skill->EffectTags;
            const FCombatRoundUnitView* Target = View.Units.FindByPredicate([&](const FCombatRoundUnitView& Unit) { return Unit.UnitId == Option.Command.TargetUnitId; });
            if (Tags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active")))
                && !Tags.HasTag(ProjectACombatTags::Skill_Repeatable)
                && !CanInterrupt(View, State, Entry, Option)
                && Target && IsValid(Target->Unit) && Target->Unit->GetAttributeSet())
            {
                const UAS_Unit* Stats = Target->Unit->GetAttributeSet();
                if (Stats->GetHP() + Stats->GetShield() > EquippedPower(Entry, *Option.Skill, Target)) Attack.RemoveAt(Repeat);
            }
        }
    }
    TArray<FAutoOption> Preferred;
    if (Urgent.IsEmpty() && !Context.Rules.IsEmpty())
    {
        int32 HighestPriority = 0;
        for (const TArray<FAutoOption>* Options : {&Attack, &Fallback})
        {
            for (const FAutoOption& Option : *Options)
            {
                const int32 Priority = TacticalPriority(View, State, UnitIndex, Context, Option);
                if (Priority <= 0 || Priority < HighestPriority) continue;
                if (Priority > HighestPriority) Preferred.Reset();
                HighestPriority = Priority;
                Preferred.Add(Option);
            }
        }
    }
    const TArray<FAutoOption>& Offensive = !Preferred.IsEmpty() ? Preferred : (!Attack.IsEmpty() ? Attack : Fallback);
    const TArray<FAutoOption>& Pool = !Urgent.IsEmpty() ? Urgent : Offensive;
    if (Pool.IsEmpty())
    {
        // Only support skills with nobody hurt: keep charging and wait.
        // 다친 아군이 없어 지원 스킬만 남으면 충전하며 기다립니다.
        bOutWaiting = !Support.IsEmpty();
        return Idle;
    }
    const FAutoOption* Chosen = nullptr;
    if (&Pool == &Attack || &Pool == &Preferred)
    {
        // Wait for the strongest attack: the longest charge, or the highest power for HighestDamage; authored order breaks ties.
        // 가장 강한 공격을 기다립니다. 충전이 가장 긴 스킬이며 HighestDamage는 위력이 가장 높은 스킬이고 같으면 작성 순서입니다.
        const bool bByDamage = Context.Rules.Contains(SkillHighestDamage)
            || (Context.Rules.Contains(SkillRevenge)
                && Context.Memory.RevengeTargetId != INDEX_NONE);
        const bool bQuick = Context.Rules.Contains(SkillQuickResponse) && !Preferred.IsEmpty();
        const auto Rank = [bQuick, bByDamage, &Entry, &View](const FAutoOption& Option)
        {
            if (bQuick) return -Option.Skill->WindupSeconds;
            if (!bByDamage) return Option.Skill->CooldownSeconds;
            const auto* Target = View.Units.FindByPredicate([&](const FCombatRoundUnitView& Unit) { return Unit.UnitId == Option.Command.TargetUnitId; });
            return EquippedPower(Entry, *Option.Skill, Target);
        };
        float BestRank = 0.f;
        for (const FAutoOption& Option : Pool)
        {
            const float Value = Rank(Option);
            if (Chosen && Value <= BestRank + KINDA_SMALL_NUMBER) continue;
            Chosen = &Option;
            BestRank = Value;
        }
    }
    else if (&Pool == &Fallback) Chosen = ChooseFallback(View, Entry, Pool);
    else Chosen = FindSoonest(Pool);
    if (Chosen->Remaining > 0.0)
    {
        bOutWaiting = true;
        return Idle;
    }
    return Chosen->Command;
}

FCombatRoundCommand CombatAIPlanning::ChooseRangeApproach(const FCombatRoundView& View, const CombatPlanValidation::FState& State, int32 UnitIndex, const FCombatAutoChoiceContext& Context,
    TFunctionRef<bool(const FCombatRoundCommand&)> IsLegal, TFunctionRef<bool(const FCombatRoundCommand&)> IsLegalInRange)
{
    const FCombatRoundUnitView& Entry = View.Units[UnitIndex];
    FCombatRoundCommand Best = CombatRoundRules::MakeIdleCommand(Entry);
    const FVector Origin = Entry.Unit->GetActorLocation();
    double BestDistance = TNumericLimits<double>::Max();
    for (FName SkillId : Entry.SkillIds)
    {
        const FCombatRoundSkill* Skill = CombatPlanValidation::FindSkill(State, SkillId, Entry.UnitId);
        if (!IsPlannableSkill(Skill) || IsHeldReaction(View, Entry, Context, *Skill)) continue;
        if (IsSupportSkill(*Skill))
        {
            // Hold still while a support skill charges for an ally in danger, so walking cannot leave its range.
            // 위험한 아군에게 쓸 지원 스킬이 충전되는 동안에는 걷다가 사거리를 벗어나지 않도록 멈춰 있습니다.
            FCombatRoundCommand Aid;
            float Ratio = 1.f;
            int32 Hits = 0;
            if (ChooseTarget(View, State, UnitIndex, SkillId, *Skill, Context, IsLegal, Aid, Ratio, Hits) && IsUrgent(Context, Ratio)) return CombatRoundRules::MakeIdleCommand(Entry);
            continue;
        }
        if (HasLegalTarget(View, UnitIndex, SkillId, *Skill, IsLegal)) return CombatRoundRules::MakeIdleCommand(Entry);
        // Basics have no positional condition, so reaching their range always leads to an attack.
        // 기본기에는 위치 조건이 없으므로 사거리에 들어가면 반드시 공격으로 이어집니다.
        if (Skill->Approach != ECombatRoundApproach::None || !Skill->EffectTags.HasTag(ProjectACombatTags::Skill_AI_Fallback)) continue;
        FCombatRoundCommand Nearest;
        double NearestDistance = TNumericLimits<double>::Max();
        for (const FCombatRoundUnitView& Target : View.Units)
        {
            if (!IsLiving(Target) || !CombatSkillExecution::IsValidEffectTarget(Entry.Unit, Target.Unit, *Skill)) continue;
            const double Distance = FVector::Dist2D(Origin, Target.Unit->GetActorLocation());
            const FCombatRoundCommand Command = BuildCommand(Entry, SkillId, Target);
            if (Distance >= NearestDistance || !IsLegalInRange(Command)) continue;
            Nearest = Command;
            NearestDistance = Distance;
        }
        // A returning shot turns back at its own length, which is shorter than the weapon range.
        // 되돌아오는 탄은 무기 사거리보다 짧은 자체 길이에서 돌아옵니다.
        const double Reach = Skill->Variant.bReturnOnly ? FMath::Min(Skill->HitRange, Skill->Variant.LengthCm) : Skill->HitRange;
        if (NearestDistance <= Reach || NearestDistance >= BestDistance) continue;
        Best = Nearest;
        BestDistance = NearestDistance;
    }
    return Best;
}
