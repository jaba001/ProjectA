#include "Combat/Round/CombatRoundCoordinator.h"
#include "Game/Run/RunItemHitRules.h"
#include "Unit/UnitBase.h"

namespace
{
    // Every push lasts this long, so a longer push only slides faster.
    // 모든 밀려남은 이 시간 동안 진행하며 거리가 길면 더 빠르게 미끄러집니다.
    constexpr float KnockbackSeconds = 0.2f;
}

void ACombatRoundCoordinator::StartKnockback(int32 Index, const AUnitBase* Source, float DistanceCm)
{
    AUnitBase* Target = View.Units[Index].Unit;
    FVector Direction = (Target->GetActorLocation() - Source->GetActorLocation()).GetSafeNormal2D();
    if (Direction.IsNearlyZero()) Direction = Source->GetActorForwardVector().GetSafeNormal2D();
    if (Direction.IsNearlyZero()) return;
    const int32 InstigatorIndex = View.Units.IndexOfByPredicate([Source](const auto& Entry) { return Entry.Unit == Source; });
    if (bAutoBattle && TriggerMonsterRules(RunItemHitRules::EEvent::Shove, Index))
    {
        TriggerMonsterRules(RunItemHitRules::EEvent::PushFail, InstigatorIndex, Index);
        if (Passives.IsValidIndex(InstigatorIndex)) Passives[InstigatorIndex].PendingPushDamage = 0.f;
        return;
    }
    if (DistanceCm < 0.f && Passives.IsValidIndex(Index))
    {
        const int32 Puller = InstigatorIndex;
        if (Passives.IsValidIndex(Puller))
        {
            Passives[Index].LastPuller = View.Units[Puller].UnitId;
            TriggerMonsterRules(RunItemHitRules::EEvent::Pull, Puller, Index);
            TriggerMonsterRules(RunItemHitRules::EEvent::Pulled, Index, Puller);
        }
    }
    // A new push replaces the one in progress instead of adding to it.
    // 새 밀려남은 진행 중인 밀려남에 더하지 않고 대체합니다.
    FKnockback& Push = Knockbacks.FindOrAdd(View.Units[Index].UnitId);
    Push = FKnockback();
    Push.SourceIndex = InstigatorIndex;
    if (Passives.IsValidIndex(InstigatorIndex))
    {
        Push.PerMeter = Passives[InstigatorIndex].PendingPushDamage;
        Passives[InstigatorIndex].PendingPushDamage = 0.f;
    }
    Push.Direction = DistanceCm < 0.f ? -Direction : Direction;
    Push.Distance = FMath::Abs(DistanceCm);
    // Hold the walking pose still while the unit slides.
    // 유닛이 미끄러지는 동안 보행 자세를 멈춥니다.
    Target->SetRoundMovementVelocity(FVector::ZeroVector);
}

void ACombatRoundCoordinator::AdvanceKnockbacks(float StepSeconds)
{
    if (StepSeconds <= 0.f) return;
    for (auto It = Knockbacks.CreateIterator(); It; ++It)
    {
        const int32 Index = FindUnitIndex(It.Key());
        AUnitBase* Unit = View.Units.IsValidIndex(Index) ? View.Units[Index].Unit.Get() : nullptr;
        if (!IsValid(Unit) || !Unit->IsUnitAlive())
        {
            It.RemoveCurrent();
            continue;
        }
        FKnockback& Push = It.Value();
        Push.Elapsed += StepSeconds;
        // Decelerate to a stop: most of the distance is covered right after the hit.
        // 감속하며 멈추므로 피격 직후에 대부분의 거리를 이동합니다.
        const float Alpha = FMath::Min(1.f, Push.Elapsed / KnockbackSeconds);
        const float Reached = Push.Distance * (1.f - FMath::Square(1.f - Alpha));
        const FVector Before = Unit->GetActorLocation();
        // Another unit in the way stops the slide like a wall does.
        // 밀려나는 길에 다른 유닛이 있으면 벽과 마찬가지로 미끄러짐이 멈춥니다.
        const FVector Requested = Push.Direction * (Reached - Push.Moved);
        const FVector Allowed = Actions.IsValidIndex(Index) ? LimitStepToBodies(Index, Requested) : Requested;
        FHitResult Hit;
        Unit->SetActorLocation(Before + Allowed, true, &Hit);
        Push.Traveled += FVector::Dist2D(Before, Unit->GetActorLocation());
        Push.Moved = Reached;
        // Being pushed breaks a standing stance but never counts as walking distance.
        // 밀려남은 정지 자세를 깨지만 도보 거리로는 세지 않습니다.
        if (!Before.Equals(Unit->GetActorLocation())) View.Units[Index].LastMovementSeconds = static_cast<float>(SimulationTime);
        if (Hit.bBlockingHit || !Allowed.Equals(Requested) || Alpha >= 1.f)
        {
            const FKnockback Done = Push;
            It.RemoveCurrent();
            if (Done.Traveled < 1.f) TriggerMonsterRules(RunItemHitRules::EEvent::PushFail, Done.SourceIndex, Index);
            if (Done.PerMeter > 0.f) TriggerMonsterRules(RunItemHitRules::EEvent::PushEnd, Done.SourceIndex, Index, FGameplayTag(), FMath::RoundToInt(Done.Traveled));
        }
    }
}
