#include "Combat/Round/CombatSkillEffectActor.h"
#include "Combat/Library/CombatCollisionPolicy.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Combat/Round/CombatSkillPresentation.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "DataAsset/CombatMeleeVfxCatalog.h"
#include "GAS/CombatGameplayTags.h"
#include "GAS/Attribute/AS_Unit.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Particles/ParticleSystemComponent.h"
#include "Unit/UnitBase.h"

namespace
{
    struct FEffectContact
    {
        TWeakObjectPtr<AUnitBase> Unit;
        FVector Point = FVector::ZeroVector;
        float Time = 0.f;
        int32 UnitId = INDEX_NONE;
    };
}

ACombatSkillEffectActor::ACombatSkillEffectActor()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    bReplicates = true;
    bAlwaysRelevant = true;
    SetReplicateMovement(true);
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("EffectOrigin")));
}

void ACombatSkillEffectActor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!HasAuthority() || !bResolved) return;
    // Auto-destroyed components signal actual completion, including deferred Niagara activation.
    // 자동 삭제된 컴포넌트로 지연된 Niagara 활성화를 포함한 실제 재생 완료를 확인합니다.
    if (GetNetMode() == NM_Standalone && !CombatSkillPresentation::HasActiveAudio(VisualAudio) && !VisualComponents.ContainsByPredicate([](const UFXSystemComponent* Component) { return IsValid(Component); })) Destroy();
}

void ACombatSkillEffectActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACombatSkillEffectActor, Visual);
    DOREPLIFETIME(ACombatSkillEffectActor, VisualSourcePosition);
    DOREPLIFETIME(ACombatSkillEffectActor, VisualTargetPosition);
    DOREPLIFETIME(ACombatSkillEffectActor, bPresentationReady);
}

void ACombatSkillEffectActor::InitializeEffect(AUnitBase* Source, AUnitBase* Target, FVector AimLocation, const FCombatRoundSkill& Skill, const TArray<FCombatRoundUnitView>& Units, double PresentationTime)
{
    if (!HasAuthority() || bInitialized || bResolved) return;
    bInitialized = true;
    if (!IsValid(Source) || Source->GetWorld() != GetWorld() || !Source->IsUnitAlive() || !Skill.bUseEffectCollision || AimLocation.ContainsNaN() || Skill.EffectHalfExtent.ContainsNaN() || Skill.EffectHalfExtent.GetMin() <= 0.f || Skill.EffectOffset.ContainsNaN() || Skill.EffectTravel.ContainsNaN() || !FMath::IsFinite(Skill.EffectHitDelaySeconds) || Skill.EffectHitDelaySeconds < 0.f || Skill.EffectHitDelaySeconds > 10.f || !FMath::IsFinite(Skill.EffectDuration) || Skill.EffectDuration <= 0.f || Skill.EffectDuration > 10.f || !FMath::IsFinite(Skill.Power) || Skill.Power < 0.f)
    {
        ResolveEffect();
        return;
    }
    Definition = Skill;
    SourceUnit = Source;
    const FVector SourceLocation = Source->GetCapsuleComponent()->GetComponentLocation();
    InitialSourceLocation = SourceLocation;
    PresentationStartedAt = FMath::IsFinite(PresentationTime) && PresentationTime >= 0.0 ? PresentationTime : -1.0;
    const bool bUnitTarget = Skill.TargetRule == ESkillTargetRule::EnemyUnit || Skill.TargetRule == ESkillTargetRule::AllyUnit || Skill.TargetRule == ESkillTargetRule::AnyUnit;
    TargetUnit = Target;
    bOnlyTarget = bUnitTarget && Skill.bTargetOnly;
    if (bOnlyTarget && !CombatSkillExecution::IsValidEffectTarget(Source, Target, Skill))
    {
        ResolveEffect();
        return;
    }
    const bool bTrackAim = bUnitTarget && !CombatSkillVariants::LocksDirection(Skill)
        && !(Skill.Variant.Shape.IsValid()
            && Skill.Kind == ECombatRoundSkillKind::GroundAttack)
        && IsValid(Target)
        && Target->GetWorld() == GetWorld();
    const FVector AimPoint = bTrackAim ? Target->GetCapsuleComponent()->GetComponentLocation() : AimLocation;
    FVector Direction = AimPoint - SourceLocation;
    Direction.Z = 0.f;
    const FQuat Rotation = Direction.IsNearlyZero() ? Source->GetActorQuat() : Direction.Rotation().Quaternion();
    const FVector Origin = Skill.Kind == ECombatRoundSkillKind::GroundAttack ? AimPoint : SourceLocation;
    StartLocation = Origin + Rotation.RotateVector(Skill.EffectOffset);
    EndLocation = StartLocation + Rotation.RotateVector(Skill.EffectTravel);
    if (StartLocation.ContainsNaN() || EndLocation.ContainsNaN())
    {
        ResolveEffect();
        return;
    }
    // Melee occlusion starts at the captured caster origin, independently of the volume center offset.
    // 근접 차폐는 볼륨 중심 오프셋과 별개로 저장한 시전자 초기 원점에서 시작합니다.
    InitialOcclusionOrigin = Skill.Kind == ECombatRoundSkillKind::Melee ? SourceLocation : StartLocation;
    SetActorLocationAndRotation(StartLocation, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
    for (const FCombatRoundUnitView& Entry : Units)
    {
        if (IsValid(Entry.Unit) && Entry.Unit->GetWorld() == GetWorld()) AllowedTargets.AddUnique(Entry.Unit);
    }
    // Resolve the unit's actual montage before applying presentation-only corrections to the replicated visual copy.
    // 유닛의 실제 몽타주를 해석한 뒤 복제할 시각 사본에만 표현 보정을 적용합니다.
    Visual = GetDefault<UCombatMeleeVfxCatalog>()->Resolve(Skill, Source->ResolveRoundCastMontage(Skill.CastMontage));
    VisualSourcePosition = SourceLocation;
    VisualTargetPosition = AimPoint;
    const FCombatSkillFootprint Footprint = FCombatSkillFootprint::FromSkill(Skill);
    if (Footprint.IsValid())
    {
        // Keep the footprint through the main landing without extending the server's damage window.
        // 서버 피해 판정 시간은 유지하고 주요 착탄까지 경계만 표시합니다.
        const float VisibleSeconds = CombatSkillVariants::FitVisual(Footprint, Visual, VisualSourcePosition, StartLocation);
        const float ActiveSeconds = Skill.Variant.Shape.IsValid() && !Skill.Variant.bPersistentArea ? 0.25f : Skill.EffectDuration;
        Source->MulticastSkillFootprint(Footprint, StartLocation, Rotation.Rotator().Yaw, Skill.EffectHitDelaySeconds + FMath::Max(ActiveSeconds, VisibleSeconds));
    }
    if (!Skill.CastOriginSocket.IsNone())
    {
        VisualSourcePosition = CombatSkillPresentation::CastOrigin(Source, Skill, SourceLocation);
        const FVector Forward = (AimPoint - VisualSourcePosition).GetSafeNormal();
        const FQuat Facing = Forward.IsNearlyZero() ? Rotation : Forward.Rotation().Quaternion();
        Visual.RelativeTransform *= FTransform(Facing, VisualSourcePosition).GetRelativeTransform(GetActorTransform());
    }
    bPresentationReady = true;
    OnRep_Visual();
    if (IsValid(GetOwner())) GetOwner()->OnDestroyed.AddUniqueDynamic(this, &ACombatSkillEffectActor::HandleOwnerDestroyed);
    ForceNetUpdate();
    // Zero-delay effects retain their initial overlap; delayed effects show VFX before enabling any contacts.
    // 지연이 없으면 최초 겹침을 유지하며 지연 효과는 모든 접촉 판정에 앞서 VFX를 표시합니다.
    if (Skill.EffectHitDelaySeconds == 0.f) AdvanceEffect(0.f, PresentationTime);
}

void ACombatSkillEffectActor::AdvanceEffect(float DeltaSeconds, double PresentationTime)
{
    if (!HasAuthority() || !bInitialized || bResolved || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds < 0.f) return;
    AUnitBase* Source = SourceUnit.Get();
    UWorld* World = GetWorld();
    if (!IsValid(Source) || !Source->IsUnitAlive() || !World)
    {
        ResolveEffect();
        return;
    }
    const double TotalDuration = static_cast<double>(Definition.EffectHitDelaySeconds) + Definition.EffectDuration;
    double StepSeconds = FMath::Min(static_cast<double>(DeltaSeconds), TotalDuration - ElapsedSeconds);
    const bool bHasPresentationClock = PresentationStartedAt >= 0.0 && FMath::IsFinite(PresentationTime) && PresentationTime >= 0.0;
    // Old simulation debt cannot consume the visual lead-in or active window before presentation time advances.
    // 표현 시간이 진행되기 전에 누적된 시뮬레이션 시간이 연출 선행 구간이나 활성 판정 구간을 소진하지 못하게 합니다.
    if (bHasPresentationClock) StepSeconds = FMath::Min(StepSeconds, FMath::Max(0.0, PresentationTime - PresentationStartedAt - ElapsedSeconds));
    if (StepSeconds <= 0.0 && ((bHitWindowStarted && bHasPresentationClock) || ElapsedSeconds < Definition.EffectHitDelaySeconds)) return;
    ElapsedSeconds = FMath::Min(ElapsedSeconds + StepSeconds, TotalDuration);
    if (ElapsedSeconds < Definition.EffectHitDelaySeconds) return;
    const double ActiveSeconds = ElapsedSeconds - Definition.EffectHitDelaySeconds;
    const float PulseSeconds = Definition.Variant.PulseSeconds;
    int32 PulseCount = 1;
    if (PulseSeconds > 0.f)
    {
        // Emit at the beginning of each interval, including intervals crossed in a long simulation step.
        // 각 구간 시작에 한 차례 타격하며 긴 시뮬레이션 스텝으로 건너뛴 구간도 반영합니다.
        const int32 Limit = FMath::CeilToInt(Definition.EffectDuration / PulseSeconds);
        const int32 Due = FMath::Min(Limit, 1 + FMath::FloorToInt((ActiveSeconds + UE_SMALL_NUMBER) / PulseSeconds));
        PulseCount = Due - DeliveredPulses;
        if (PulseCount <= 0)
        {
            if (ElapsedSeconds >= TotalDuration) ResolveEffect();
            return;
        }
        DeliveredPulses = Due;
        HitOnceUnits.Reset();
    }
    const FVector Start = GetActorLocation();
    FVector End = FMath::Lerp(StartLocation, EndLocation, ActiveSeconds / Definition.EffectDuration);
    const FQuat Rotation = GetActorQuat();
    const FCollisionShape Shape = Definition.bEffectSphere ? FCollisionShape::MakeSphere(Definition.EffectHalfExtent.X) : FCollisionShape::MakeBox(Definition.EffectHalfExtent);
    const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(World, this);
    const FCollisionResponseParams Responses = CombatCollisionPolicy::WorldResponses();
    if (!bHitWindowStarted)
    {
        bHitWindowStarted = true;
        // Check the current world at activation, retaining the captured launch origin and no pre-delay sweep.
        // 지연 전 궤적을 검사하지 않고 저장한 발동 원점에서 활성화 시점의 현재 월드를 검사합니다.
        if (Definition.Kind != ECombatRoundSkillKind::Melee && World->LineTraceTestByChannel(InitialSourceLocation, StartLocation, ECC_WorldDynamic, Params, Responses))
        {
            ResolveEffect();
            return;
        }
    }
    const FVector OcclusionStart = InitialOcclusionOrigin + Start - StartLocation;
    const FVector OcclusionEnd = InitialOcclusionOrigin + End - StartLocation;
    if (World->OverlapBlockingTestByChannel(OcclusionStart, FQuat::Identity, ECC_WorldDynamic, FCollisionShape::MakeSphere(0.1f), Params, Responses))
    {
        ResolveEffect();
        return;
    }
    // Clip travel at the occlusion origin while the authored volume and VFX retain the same displacement.
    // 차폐 원점에서 이동을 벽에 제한하며 작성된 볼륨과 VFX는 같은 변위를 유지합니다.
    FHitResult WallHit;
    const bool bHitWall = World->SweepSingleByChannel(WallHit, OcclusionStart, OcclusionEnd, FQuat::Identity, ECC_WorldDynamic, FCollisionShape::MakeSphere(0.1f), Params, Responses);
    if (bHitWall) End = WallHit.bStartPenetrating ? Start : Start + FVector(WallHit.Location) - OcclusionStart;
    TArray<FEffectContact> Contacts;
    bTestedCollision = true;
    for (const TWeakObjectPtr<AUnitBase>& WeakTarget : AllowedTargets)
    {
        AUnitBase* Target = WeakTarget.Get();
        if (HitOnceUnits.Contains(WeakTarget) || (bOnlyTarget && Target != TargetUnit.Get()) || !CombatSkillExecution::IsValidEffectTarget(Source, Target, Definition) || !Target->GetActorEnableCollision()) continue;
        if (Definition.Variant.TargetLimit > 0 && Definition.TargetRule == ESkillTargetRule::AllyUnit)
        {
            const UAS_Unit* Stats = Target->GetAttributeSet();
            if (!Stats) continue;
            if (Definition.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal) && Stats->GetHP() >= Stats->GetMaxHP()) continue;
            if (Definition.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Shield) && Stats->GetShield() > 0.f) continue;
            if (Definition.Variant.ExtraTargetId != INDEX_NONE && Target != TargetUnit.Get()
                && Target->UnitIndex != Definition.Variant.ExtraTargetId) continue;
        }
        UCapsuleComponent* Capsule = Target->GetCapsuleComponent();
        if (!IsValid(Capsule) || !Capsule->IsQueryCollisionEnabled()) continue;
        FHitResult Hit;
        const bool bVariant = Definition.Variant.Shape.IsValid();
        const FVector LocalCenter = Rotation.UnrotateVector(Capsule->GetComponentLocation() - Start);
        const bool bOverlap = bVariant
            ? CombatSkillVariants::Intersects(Definition.Variant, LocalCenter, Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight())
            : Capsule->OverlapComponent(Start, Rotation, Shape);
        if (!bOverlap
            && (bVariant
                || !Capsule->SweepComponent(Hit, Start, End, Rotation, Shape))) continue;
        const float HitTime = bOverlap || Hit.bStartPenetrating ? 0.f : Hit.Time;
        const FVector ContactOrigin = OcclusionStart + (End - Start) * HitTime;
        FVector Contact;
        if (Capsule->GetClosestPointOnCollision(ContactOrigin, Contact) < 0.f) continue;
        if (World->LineTraceTestByChannel(ContactOrigin, Contact, ECC_WorldDynamic, Params, Responses)) continue;
        Contacts.Add({WeakTarget, Contact, HitTime, Target->UnitIndex});
    }
    Contacts.Sort([](const FEffectContact& Left, const FEffectContact& Right)
    {
        return CombatCollisionPolicy::IsEarlierContact(Left.Time, Left.UnitId, Right.Time, Right.UnitId);
    });
    if (Definition.Variant.TargetLimit > 0)
    {
        const bool bSelf = Definition.Variant.AngleDegrees == 360.f && Definition.Kind == ECombatRoundSkillKind::Melee;
        const FVector Focus = bSelf ? InitialSourceLocation : VisualTargetPosition;
        Contacts.StableSort([Focus](const FEffectContact& A, const FEffectContact& B)
        {
            return FVector::DistSquared2D(A.Unit->GetActorLocation(), Focus) < FVector::DistSquared2D(B.Unit->GetActorLocation(), Focus);
        });
    }
    SetActorLocation(End, false, nullptr, ETeleportType::TeleportPhysics);
    for (int32 Pulse = 0; Pulse < PulseCount; ++Pulse)
    {
        if (Pulse > 0) HitOnceUnits.Reset();
        for (const FEffectContact& Contact : Contacts)
        {
            if (bResolved || IsActorBeingDestroyed()) return;
            if (Definition.Variant.TargetLimit > 0 && HitOnceUnits.Num() >= Definition.Variant.TargetLimit) break;
            AUnitBase* Target = Contact.Unit.Get();
            if (!SourceUnit.IsValid() || !SourceUnit->IsUnitAlive())
            {
                ResolveEffect();
                return;
            }
            if (!CombatSkillExecution::IsValidEffectTarget(SourceUnit.Get(), Target, Definition)) continue;
            // Record the unit before callbacks because effect application may reenter combat cleanup.
            // 효과 적용이 전투 정리에 재진입할 수 있으므로 콜백 전에 피격 유닛을 기록합니다.
            HitOnceUnits.Add(Contact.Unit);
            if (CombatSkillPresentation::HasAny(Definition.ImpactVfx)) MulticastImpact(Definition.ImpactVfx, FTransform(Rotation, Contact.Point));
            OnImpact.Broadcast(SourceUnit.Get(), Target, Definition.Power);
        }
    }
    if ((Definition.Variant.Shape.IsValid() && !Definition.Variant.bPersistentArea)
        || bHitWall
        || ElapsedSeconds >= TotalDuration) ResolveEffect();
}

void ACombatSkillEffectActor::ResolveEffect(bool bDestroyActor)
{
    if (!HasAuthority() || bResolved) return;
    bResolved = true;
    OnImpact.Clear();
    OnResolved.Broadcast(this);
    OnResolved.Clear();
    if (bDestroyActor && !IsActorBeingDestroyed())
    {
        // Collision completion must not cut off the authored effect before its first rendered frame.
        // 충돌 판정 완료가 작성된 효과의 첫 렌더링 프레임 이전에 표현을 끊지 않도록 합니다.
        if (!CombatSkillPresentation::HasAny(Visual)) Destroy();
        else
        {
            // Natural completion releases one-shot systems; cap imported loops without extending damage or round locks.
            // 단발 시스템은 자연 완료로 해제하며 피해나 라운드 잠금을 연장하지 않고 임포트한 반복 효과를 제한합니다.
            SetLifeSpan(CombatSkillPresentation::NaturalLifetime(Visual));
            SetActorTickEnabled(GetNetMode() == NM_Standalone);
        }
    }
}

void ACombatSkillEffectActor::OnRep_Visual()
{
    // Activate once after all launch data exists, even when replicated configuration arrived in an earlier frame.
    // 복제된 설정이 앞선 프레임에 도착했더라도 모든 발동 데이터가 준비된 뒤 한 번만 활성화합니다.
    if (IsActorBeingDestroyed() || !bPresentationReady || bPresentationAttached) return;
    bPresentationAttached = true;
    const CombatSkillPresentation::FEndpointParameters Endpoints{VisualSourcePosition, VisualTargetPosition};
    CombatSkillPresentation::Attach(this, Visual, VisualComponents, VisualAudio, Endpoints, true);
}

void ACombatSkillEffectActor::HandleOwnerDestroyed(AActor* DestroyedActor)
{
    // Resolved visuals are no longer in the active hit list, so explicitly clean them up with their battle owner.
    // 종료된 표현은 활성 판정 목록에서 빠지므로 소유 전투가 제거될 때 명시적으로 함께 정리합니다.
    Destroy();
}

void ACombatSkillEffectActor::MulticastImpact_Implementation(const FCombatSkillVfx& ImpactVisual, const FTransform& Transform)
{
    CombatSkillPresentation::Impact(GetWorld(), ImpactVisual, Transform);
}

void ACombatSkillEffectActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ResolveEffect(false);
    if (IsValid(GetOwner())) GetOwner()->OnDestroyed.RemoveDynamic(this, &ACombatSkillEffectActor::HandleOwnerDestroyed);
    CombatSkillPresentation::Destroy(VisualComponents);
    CombatSkillPresentation::StopAudio(VisualAudio);
    Super::EndPlay(EndPlayReason);
}
