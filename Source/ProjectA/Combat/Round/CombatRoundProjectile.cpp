#include "Combat/Round/CombatRoundProjectile.h"
#include "Game/Run/RunFirearms.h"
#include "Combat/Library/CombatCollisionPolicy.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "GAS/Effect/GE_Damage.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Combat/Round/CombatSkillPresentation.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Particles/ParticleSystemComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Unit/UnitBase.h"

namespace
{
    struct FProjectileCandidate
    {
        AUnitBase* Unit = nullptr;
        FVector Location = FVector::ZeroVector;
        float Time = 0.0f;
    };

    double ArrowHeadZ(const AUnitBase& Target)
    {
        const double Center = Target.GetActorLocation().Z;
        const double HalfHeight = Target.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const USkeletalMeshComponent* Mesh = Target.GetMesh();
        if (Mesh && Mesh->DoesSocketExist(TEXT("head")))
        {
            const double Head = Mesh->GetSocketLocation(TEXT("head")).Z;
            if (FMath::IsFinite(Head) && Head > Center) return FMath::Min(Head, Center + HalfHeight);
        }
        return Center + HalfHeight * 0.75;
    }
}

ACombatRoundProjectile::ACombatRoundProjectile()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    bReplicates = true;
    bAlwaysRelevant = true;
    SetReplicateMovement(true);
    SourceTeam = ETeam::Player;

    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("ProjectileOrigin")));
    VisualOrigin = CreateDefaultSubobject<USceneComponent>(TEXT("VisualOrigin"));
    VisualOrigin->SetupAttachment(GetRootComponent());
    ProjectileMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ProjectileMesh"));
    ProjectileMesh->SetupAttachment(VisualOrigin);
    ProjectileMesh->SetMobility(EComponentMobility::Movable);
    ProjectileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ProjectileMesh->SetGenerateOverlapEvents(false);
    ProjectileMesh->SetCanEverAffectNavigation(false);
    ProjectileMesh->SetCastShadow(false);

    // Reference the engine mesh for temporary presentation without modifying the asset.
    // 에셋을 수정하지 않고 엔진 메시를 임시 표현에 참조합니다.
    static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (SphereMesh.Succeeded())
    {
        ProjectileMesh->SetStaticMesh(SphereMesh.Object);
    }
    OnRep_VisualRadius();
}

void ACombatRoundProjectile::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACombatRoundProjectile, VisualRadius);
    DOREPLIFETIME(ACombatRoundProjectile, VisualMesh);
    DOREPLIFETIME(ACombatRoundProjectile, VisualMeshTransform);
    DOREPLIFETIME(ACombatRoundProjectile, Visual);
    DOREPLIFETIME(ACombatRoundProjectile, VisualVelocity);
    DOREPLIFETIME(ACombatRoundProjectile, VisualLifetime);
    DOREPLIFETIME(ACombatRoundProjectile, VisualSourcePosition);
    DOREPLIFETIME(ACombatRoundProjectile, VisualLaunchOffset);
    DOREPLIFETIME(ACombatRoundProjectile, CollisionLaunchPosition);
    DOREPLIFETIME(ACombatRoundProjectile, VisualTargetPosition);
    DOREPLIFETIME(ACombatRoundProjectile, bPresentationReady);
}

void ACombatRoundProjectile::ConfigurePresentation(const FCombatRoundSkill& Skill)
{
    if (!HasAuthority() || bInitialized || bResolved) return;
    Definition = Skill;
    bNativeReturn = Skill.Variant.bReturnOnly && Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Return")));
    RemainingPierces = bNativeReturn ? CombatRoundRules::MaxCombatUnits : Skill.Variant.PierceCount;
    if (!SharedCast)
    {
        SharedCast = MakeShared<FCombatProjectileCast>();
        SharedCast->RemainingChains = Skill.Variant.ChainCount;
        SharedCast->bCanFork = Skill.Variant.bFork;
    }
    Visual = Skill.Vfx;
    ImpactVisual = Skill.ImpactVfx;
    VisualMesh = Skill.ProjectileMesh;
    VisualMeshTransform = Skill.ProjectileMeshTransform;
    OnRep_VisualRadius();
    ForceNetUpdate();
}

void ACombatRoundProjectile::SetAllowedTargets(const TArray<AUnitBase*>& Targets)
{
    if (!HasAuthority() || bInitialized || bResolved) return;
    bRestrictTargets = true;
    AllowedTargets.Reset();
    for (AUnitBase* Unit : Targets)
    {
        if (IsValid(Unit) && Unit->GetWorld() == GetWorld()) AllowedTargets.Add(Unit);
    }
}

void ACombatRoundProjectile::InitializeProjectile(AUnitBase* Source, AUnitBase* Target, FVector AimPoint, float Speed, float Damage, float Radius, float Lifetime, bool bHoming, bool bTargetOnly, double PresentationTime)
{
    if (!HasAuthority() || bInitialized || bResolved)
    {
        return;
    }
    bInitialized = true;
    if (!IsValid(Source) || Source->GetWorld() != GetWorld() || !Source->IsUnitAlive() || AimPoint.ContainsNaN() || !FMath::IsFinite(Speed) || Speed <= 0.0f || !FMath::IsFinite(Damage) || Damage < 0.0f || !FMath::IsFinite(Radius) || Radius <= 0.0f || !FMath::IsFinite(Lifetime) || Lifetime <= 0.0f)
    {
        ResolveProjectile();
        return;
    }
    SourceUnit = Source;
    SourceTeam = Source->GetTeam();
    if (bFairCancel)
    {
        bPrimary = false;
        SetActorHiddenInGame(true);
        return;
    }
    if (bFairReverse)
    {
        // A reflected shot travels out of the caster capsule before it turns. Both legs retain the world sweep.
        // 반사탄은 발사자의 캡슐 바깥까지 나간 뒤 되돌아오며 양쪽 경로 모두 월드 충돌을 판정합니다.
        bOnlyTarget = bTargetOnly = false;
        bHoming = false;
        bTerminalBranch = true;
        bPrimary = false;
        SplitScale = BonusScale = RepeatScale = 0.f;
        RemainingPierces = 0;
        bKillPierce = false;
        TryMealPierce = nullptr;
        SharedCast.Reset();
        const FVector Outbound = (AimPoint - GetActorLocation()).GetSafeNormal();
        AimPoint = GetActorLocation() + Outbound * 150.f;
        Lifetime = FMath::Max(Lifetime, 300.f / Speed);
    }
    TargetUnit = IsValid(Target) && Target->GetWorld() == GetWorld() ? Target : nullptr;
    bOnlyTarget = bTargetOnly;
    if (bOnlyTarget && !IsEligibleTarget(TargetUnit.Get()))
    {
        ResolveProjectile();
        return;
    }
    const FVector Origin = GetActorLocation();
    const bool bFromCaster = Source->GetActorLocation().Equals(Origin, 1.f);
    if ((Definition.AmmoCost > 0 || Definition.bAimAtHead)
        && !bHoming
        && TargetUnit.IsValid())
    {
        // Extend the shot through the head height at the target's distance, even when piercing or spreading out to full range.
        // 관통·산개로 사거리 끝까지 쏠 때도 대상과의 거리에서 머리 높이를 지나도록 궤적을 연장합니다.
        if (bFromCaster) SetActorLocation(Source->GetPawnViewLocation());
        const double HeadZ = ArrowHeadZ(*TargetUnit.Get());
        const double TargetDistance = FVector::Dist2D(Origin, TargetUnit->GetActorLocation());
        const double FlightDistance = FVector::Dist2D(Origin, AimPoint);
        AimPoint.Z = TargetDistance > UE_SMALL_NUMBER ? FMath::Lerp(GetActorLocation().Z, HeadZ, FlightDistance / TargetDistance) : HeadZ;
    }
    TargetPoint = AimPoint;
    const FVector Direction = TargetPoint - GetActorLocation();
    if (!Direction.IsNearlyZero()) SetActorRotation(Direction.Rotation());
    FlightSpeed = Speed;
    DamageAmount = Damage;
    CollisionRadius = Radius;
    VisualRadius = Radius;
    RemainingLifetime = Lifetime;
    bTrackTarget = bHoming;
    VisualVelocity = Direction.GetSafeNormal() * FlightSpeed;
    // Resolve the cosmetic socket once on the authority; remote peers receive the same launch point.
    // 권위 측에서 표현 소켓을 한 번 결정하고 원격 피어도 같은 발사점을 받습니다.
    const USkeletalMeshComponent* SourceMesh = Source->GetMesh();
    const bool bHasSocket = SourceMesh
        && !Source->ProjectileVisualSocket.IsNone()
        && SourceMesh->DoesSocketExist(Source->ProjectileVisualSocket);
    const FTransform LaunchTransform = bHasSocket ? SourceMesh->GetSocketTransform(Source->ProjectileVisualSocket) : Source->GetActorTransform();
    const FVector LaunchOffset = bHasSocket ? Source->ProjectileVisualSocketOffset : Source->ProjectileVisualFallbackOffset;
    // A skill can launch from its own socket so one unit fires different shots from different places.
    // 한 유닛이 스킬마다 다른 위치에서 발사할 수 있도록 스킬에 지정한 소켓을 우선합니다.
    VisualSourcePosition = CombatSkillPresentation::CastOrigin(Source, Definition, LaunchTransform.TransformPosition(LaunchOffset));
    if (VisualSourcePosition.ContainsNaN()) VisualSourcePosition = Source->GetActorLocation();
    CollisionLaunchPosition = GetActorLocation();
    if (bTerminalBranch || bReturning
        || !bFromCaster) VisualSourcePosition = CollisionLaunchPosition;
    VisualLaunchOffset = VisualSourcePosition - CollisionLaunchPosition;
    VisualTargetPosition = AimPoint;
    // Straight-flight parameters describe actual travel; homing systems retain their authored behavior.
    // 직선 비행 파라미터는 실제 이동을 나타내며 유도 시스템은 원본 동작을 유지합니다.
    VisualLifetime = bHoming ? 0.f : FMath::Min(Lifetime, static_cast<float>(Direction.Size() / FlightSpeed));
    if (!bHoming && VisualLifetime > UE_SMALL_NUMBER) VisualVelocity = (AimPoint - VisualSourcePosition) / VisualLifetime;
    PresentationStartedAt = FMath::IsFinite(PresentationTime) && PresentationTime >= 0.0 ? PresentationTime : -1.0;
    bPresentationReady = true;
    // Activate particles only after the launch direction is final, including world-space burst emitters.
    // 월드 공간 Burst 이미터도 올바른 발사 방향으로 생성되도록 방향 확정 후 파티클을 활성화합니다.
    OnRep_Visual();
    OnRep_VisualRadius();
    ForceNetUpdate();
}

bool ACombatRoundProjectile::IsEligibleTarget(AUnitBase* Unit) const
{
    if (bFairReverse) return bFairReturn && IsValid(Unit) && Unit == SourceUnit.Get() && Unit->IsUnitAlive();
    if (!CombatCollisionPolicy::IsLivingEnemy(GetWorld(), SourceUnit.Get(), SourceTeam, Unit) || (bOnlyTarget && Unit != TargetUnit.Get()) || (bRestrictTargets && !AllowedTargets.Contains(TWeakObjectPtr<AUnitBase>(Unit)))) return false;
    if (Definition.Variant.bReturnOnly && !bReturning
        && !bNativeReturn) return false;
    const bool bCanRepeat = bRepeatedShot && !bHasPierced
        && Unit == TargetUnit.Get();
    if (!bCanRepeat && SharedCast
        && SharedCast->Hits.Contains(Unit)) return false;
    return CombatSkillExecution::MatchesOwnedTags(Unit, TargetTagQuery, TargetRequiredTags, TargetBlockedTags);
}

void ACombatRoundProjectile::SetTargetTagConditions(const FGameplayTagQuery& Query, const FGameplayTagContainer& RequiredTags, const FGameplayTagContainer& BlockedTags)
{
    if (!HasAuthority() || bInitialized || bResolved) return;
    TargetTagQuery = Query;
    TargetRequiredTags = RequiredTags;
    TargetBlockedTags = BlockedTags;
}

void ACombatRoundProjectile::DelayRepeat(float DelaySeconds)
{
    bRepeatedShot = true;
    RepeatDelay = DelaySeconds;
    SetActorHiddenInGame(true);
}

void ACombatRoundProjectile::SetEquipmentShot(float SplitAt, float ForkScale, float ImpactScale, float ExtraScale, float ReplayScale, bool bPierceOnKill)
{
    if (bTerminalBranch || bReturning) return;
    SplitDistance = SplitAt;
    SplitScale = ForkScale;
    BranchScale = ImpactScale;
    BonusScale = ExtraScale;
    RepeatScale = ReplayScale;
    bKillPierce = bPierceOnKill;
}

void ACombatRoundProjectile::AdvanceProjectile(float DeltaSeconds, double PresentationTime)
{
    if (!HasAuthority() || !bInitialized || bResolved || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.0f)
    {
        return;
    }
    if (bFairCancel)
    {
        ResolveProjectile();
        return;
    }
    if (RepeatDelay > 0.f)
    {
        RepeatDelay -= DeltaSeconds;
        if (RepeatDelay > 0.f) return;
        SetActorHiddenInGame(false);
        PresentationStartedAt = PresentationTime;
    }
    if (!SourceUnit.IsValid() || !GetWorld())
    {
        ResolveProjectile();
        return;
    }

    if (BonusScale > 0.f)
    {
        SpawnBranch(TargetPoint, BonusScale, true, false, true);
        BonusScale = 0.f;
    }
    if (RepeatScale > 0.f)
    {
        SpawnBranch(TargetPoint, RepeatScale, true, false, true, 0.5f);
        RepeatScale = 0.f;
    }
    // A dead caster does not cancel a launched projectile; a dead target leaves the last aim point.
    // 사망한 시전자는 발사체를 취소하지 않으며 대상 사망 후에는 마지막 조준점을 유지합니다.
    if (bTrackTarget && IsEligibleTarget(TargetUnit.Get()))
    {
        TargetPoint = TargetUnit->GetActorLocation();
    }
    const FVector Start = GetActorLocation();
    if (Start.ContainsNaN() || TargetPoint.ContainsNaN())
    {
        ResolveProjectile();
        return;
    }
    float StepSeconds = FMath::Min(DeltaSeconds, RemainingLifetime);
    // Simulation debt from before launch must not consume a newly visible projectile in one rendered frame.
    // 발사 전부터 쌓인 시뮬레이션 시간이 새 투사체를 한 렌더링 프레임 안에 소진하지 않도록 합니다.
    if (PresentationStartedAt >= 0.0 && FMath::IsFinite(PresentationTime) && PresentationTime >= 0.0) StepSeconds = FMath::Min(StepSeconds, static_cast<float>(FMath::Max(0.0, PresentationTime - PresentationStartedAt - ElapsedFlightSeconds)));
    if (StepSeconds <= 0.f) return;
    ElapsedFlightSeconds += StepSeconds;
    const FVector Offset = TargetPoint - Start;
    const double Distance = Offset.Size();
    if (!FMath::IsFinite(Distance))
    {
        ResolveProjectile();
        return;
    }
    const double Travel = FMath::Min(static_cast<double>(FlightSpeed) * StepSeconds, Distance);
    FVector End = Distance > UE_SMALL_NUMBER ? Start + Offset * (Travel / Distance) : Start;
    const bool bSplit = SplitScale > 0.f && SplitDistance > 0.f
        && FVector::Dist2D(CollisionLaunchPosition, End) >= SplitDistance;
    if (bSplit) End = Start + Offset.GetSafeNormal() * FMath::Max(0.0, SplitDistance - FVector::Dist2D(CollisionLaunchPosition, Start));
    if (!Offset.IsNearlyZero()) SetActorRotation(Offset.Rotation());

    FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(CombatRoundProjectile), false, this);
    QueryParams.bFindInitialOverlaps = true;
    const FCollisionQueryParams WorldQueryParams = CombatCollisionPolicy::WorldQuery(GetWorld(), this);
    const FCollisionResponseParams WorldResponses = CombatCollisionPolicy::WorldResponses();
    FCollisionObjectQueryParams ObjectParams;
    ObjectParams.AddObjectTypesToQuery(ECC_Pawn);
    const FCollisionShape Shape = FCollisionShape::MakeSphere(CollisionRadius);
    int32 CandidateLimit = 0;

    // Ignore ineligible pawns before the sweep so they cannot hide a valid hit behind them.
    // 부적격 폰이 뒤쪽 유효 피격을 가리지 않도록 스윕 전에 제외합니다.
    for (TActorIterator<APawn> It(GetWorld()); It; ++It)
    {
        if (IsEligibleTarget(Cast<AUnitBase>(*It)))
        {
            ++CandidateLimit;
        }
        else
        {
            QueryParams.AddIgnoredActor(*It);
        }
    }

    // World geometry must block WorldDynamic; visibility-only grid boxes and overlap sensors are not walls.
    // 월드 지형은 WorldDynamic을 Block해야 하며 Visibility 전용 그리드 박스와 Overlap 센서는 벽이 아닙니다.
    if (GetWorld()->OverlapBlockingTestByChannel(Start, FQuat::Identity, ECC_WorldDynamic, Shape, WorldQueryParams, WorldResponses))
    {
        if (CombatSkillPresentation::HasAny(ImpactVisual)) MulticastImpact(ImpactVisual, FTransform(GetActorQuat(), Start));
        ResolveProjectile();
        return;
    }
    FHitResult WorldHit;
    bool bHitWorld = GetWorld()->SweepSingleByChannel(WorldHit, Start, End, FQuat::Identity, ECC_WorldDynamic, Shape, WorldQueryParams, WorldResponses);
    if (MiddleStone.IsSet())
    {
        // Use the first intersection so a nearer unit can still intercept the projectile.
        // 돌보다 앞에 있는 유닛의 피격을 보존하기 위해 최초 교차점만 사용합니다.
        const FVector StoneOffset = Start - *MiddleStone;
        const FVector StoneTravel = End - Start;
        const double A = StoneTravel.SizeSquared2D();
        const double B = StoneOffset.X * StoneTravel.X + StoneOffset.Y * StoneTravel.Y;
        const double C = StoneOffset.SizeSquared2D() - 125. * 125.;
        const double D = B * B - A * C;
        if (D >= 0. && A > SMALL_NUMBER)
        {
            const double ContactTime = C <= 0. ? 0. : (-B - FMath::Sqrt(D)) / A;
            if (ContactTime >= 0. && ContactTime <= 1.
                && (!bHitWorld || ContactTime < WorldHit.Time))
            {
                bHitWorld = true;
                WorldHit.bStartPenetrating = C <= 0.;
                WorldHit.Time = static_cast<float>(ContactTime);
                WorldHit.Location = FMath::Lerp(Start, End, ContactTime);
            }
        }
    }

    // Only the combat capsule receives hits; character meshes and attached sensors do not expand the target.
    // 전투 캡슐만 피격되며 캐릭터 메시와 부착 센서는 대상의 피격 범위를 넓히지 않습니다.
    TArray<FProjectileCandidate> Candidates;
    TArray<FOverlapResult> InitialOverlaps;
    GetWorld()->OverlapMultiByObjectType(InitialOverlaps, Start, FQuat::Identity, ObjectParams, Shape, QueryParams);
    for (const FOverlapResult& Overlap : InitialOverlaps)
    {
        AUnitBase* Unit = Cast<AUnitBase>(Overlap.GetActor());
        if (IsEligibleTarget(Unit) && Overlap.GetComponent() == Unit->GetCapsuleComponent())
        {
            Candidates.Add({Unit, Start, 0.0f});
            QueryParams.AddIgnoredActor(Unit);
        }
    }

    // Collect contacts before resolving and ignore each accepted unit in subsequent bounded queries.
    // 종료 전에 접촉을 수집하고 유닛 수로 제한한 후속 조회에서 이미 수집한 유닛을 제외합니다.
    for (int32 QueryIndex = 0; QueryIndex < CandidateLimit; ++QueryIndex)
    {
        TArray<FHitResult> Hits;
        GetWorld()->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, ObjectParams, Shape, QueryParams);
        bool bFoundCandidate = false;
        for (const FHitResult& Hit : Hits)
        {
            AUnitBase* Unit = Cast<AUnitBase>(Hit.GetActor());
            if (IsEligibleTarget(Unit) && Hit.GetComponent() == Unit->GetCapsuleComponent())
            {
                Candidates.Add({Unit, Hit.bStartPenetrating ? Start : FVector(Hit.Location), Hit.bStartPenetrating ? 0.0f : Hit.Time});
                QueryParams.AddIgnoredActor(Unit);
                bFoundCandidate = true;
            }
        }
        if (!bFoundCandidate)
        {
            break;
        }
    }
    Candidates.Sort([](const FProjectileCandidate& Left, const FProjectileCandidate& Right)
    {
        if (Left.Time != Right.Time)
        {
            return Left.Time < Right.Time;
        }
        if (Left.Unit->UnitIndex != Right.Unit->UnitIndex)
        {
            return Left.Unit->UnitIndex < Right.Unit->UnitIndex;
        }
        return Left.Unit->GetFName().LexicalLess(Right.Unit->GetFName());
    });
    // A blocking wall wins an equal-time contact so an overlapping capsule cannot receive damage through it.
    // 차단 벽은 동시 접촉에서 우선하므로 겹친 캡슐이 벽 너머 피해를 받지 않습니다.
    const float WorldHitTime = WorldHit.bStartPenetrating ? 0.0f : WorldHit.Time;
    for (const FProjectileCandidate& Hit : Candidates)
    {
        if (CombatCollisionPolicy::IsBlockedByWorld(bHitWorld, WorldHitTime, Hit.Time)) break;
        if (!IsEligibleTarget(Hit.Unit)) continue;
        if (!bHasPierced && RunFirearms::PrefersFarthest(Definition.EffectTags)
            && Hit.Unit != TargetUnit.Get()) continue;
        SetActorLocation(Hit.Location, false, nullptr, ETeleportType::TeleportPhysics);
        const bool bGrantPierce = TryMealPierce && !bMealContact
            && FVector::DistSquared2D(CollisionLaunchPosition, Hit.Location) >= 160000.0
            && TryMealPierce();
        if (bGrantPierce)
        {
            ++RemainingPierces;
            bOnlyTarget = false;
        }
        if (RemainingPierces <= 0)
        {
            ResolveProjectile(Hit.Unit);
            return;
        }
        --RemainingPierces;
        RecordHit(Hit.Unit);
        bMealContact = bGrantPierce;
        bHasPierced = true;
        if (bResolved || IsActorBeingDestroyed()) return;
    }
    if (bHitWorld)
    {
        SetActorLocation(WorldHit.bStartPenetrating ? Start : FVector(WorldHit.Location), false, nullptr, ETeleportType::TeleportPhysics);
        if (Definition.Variant.bReturnOnly && !bReturning)
        {
            SetActorLocation(GetActorLocation() - GetActorForwardVector() * 2.f);
            BeginReturn();
        }
        if (CombatSkillPresentation::HasAny(ImpactVisual)) MulticastImpact(ImpactVisual, FTransform(GetActorQuat(), GetActorLocation()));
        ResolveProjectile();
        return;
    }

    SetActorLocation(End, false, nullptr, ETeleportType::TeleportPhysics);
    if (bSplit)
    {
        const FVector Axis = GetActorForwardVector() * FMath::Max(400.f, Definition.HitRange - SplitDistance);
        SpawnBranch(End + Axis.RotateAngleAxis(-15.f, FVector::UpVector), SplitScale, true, false);
        SpawnBranch(End + Axis.RotateAngleAxis(15.f, FVector::UpVector), SplitScale, true, false);
        ResolveProjectile();
        return;
    }
    RemainingLifetime = FMath::Max(0.0f, RemainingLifetime - StepSeconds);
    if (Travel >= Distance || RemainingLifetime <= 0.0f)
    {
        if (bFairReverse && !bFairReturn && SourceUnit->IsUnitAlive())
        {
            bFairReturn = true;
            TargetUnit = SourceUnit;
            bTrackTarget = true;
            TargetPoint = SourceUnit->GetActorLocation();
            RemainingLifetime = FMath::Max(1.f, RemainingLifetime);
            VisualSourcePosition = End;
            VisualTargetPosition = TargetPoint;
            VisualVelocity = (TargetPoint - End).GetSafeNormal() * FlightSpeed;
            VisualLifetime = 0.f;
            ForceNetUpdate();
            return;
        }
        if (bFairReturn && Travel >= Distance)
        {
            ResolveProjectile(SourceUnit.Get());
            return;
        }
        if (Definition.Variant.bReturnOnly && !bReturning) BeginReturn();
        ResolveProjectile();
    }
}

bool ACombatRoundProjectile::bReportingReturnHit = false;

void ACombatRoundProjectile::RecordHit(AUnitBase* Unit)
{
    if (bPrimary) FinalContact = Unit->GetActorLocation();
    if ((!bResolved || !HasFinalBlast()) && CombatSkillPresentation::HasAny(ImpactVisual)) MulticastImpact(ImpactVisual, FTransform(GetActorQuat(), GetActorLocation()));
    float Scale = bHasPierced ? Definition.Variant.PiercedHitScale : 1.f;
    // A unit the outgoing leg already hit does not count as hit only on the return.
    // 나가는 구간에서 이미 맞은 유닛은 귀환 중에만 맞은 것으로 보지 않습니다.
    const bool bReturnOnly = bReturning && SharedCast && !SharedCast->Hits.Contains(Unit);
    const bool bFirstHit = SharedCast && SharedCast->Hits.IsEmpty();
    if (SharedCast)
    {
        const FGameplayTagContainer& Gear = Definition.Variant.Modifiers;
        const double Distance = FVector::Dist2D(CollisionLaunchPosition, Unit->GetActorLocation());
        if (bFirstHit)
        {
            Scale *= Definition.Variant.FirstHitScale;
            if (Gear.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Variant.Hunter"))))
            {
                if (Distance <= 200.0) Scale *= 1.3f;
                if (Distance > 400.0) Scale *= 0.8f;
            }
        }
        if (!Definition.Variant.bReturnOnly && Distance >= 400.0
            && Gear.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Variant.Lens")))) Scale *= 1.12f;
        SharedCast->Hits.Add(Unit);
    }
    const TGuardValue<bool> ReturnHit(bReportingReturnHit, bReturnOnly);
    if (bMealContact)
    {
        OnMealImpact.Broadcast(SourceUnit.Get(), Unit, DamageAmount * 0.5f);
        return;
    }
    OnImpact.Broadcast(SourceUnit.Get(), Unit, DamageAmount * Scale);
    if (bKillPierce && IsValid(Unit) && !Unit->IsUnitAlive())
    {
        bKillPierce = false;
        SpawnBranch(GetActorLocation() + GetActorForwardVector() * Definition.HitRange, 1.f, true, false);
    }
    // Only the first contact of the cast sends Hex back, even when equipment adds shots or piercing.
    // 장비로 투사체나 관통이 늘어나도 뒤바뀐 길은 한 시전의 첫 적중 지점에서 한 번만 돌아옵니다.
    if (bFirstHit
        && !Definition.Variant.bReturnOnly
        && Definition.EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Hex")))) BeginReturn();
}

void ACombatRoundProjectile::SpawnBranch(FVector Aim, float Scale, bool bTerminal, bool bReturn, bool bIndependent, float Delay)
{
    if (!OnBranch.IsBound() || !SourceUnit.IsValid()
        || !GetWorld()
        || IsActorBeingDestroyed()) return;
    const FVector Origin = GetActorLocation();
    if (Origin.Equals(Aim, 1.f)) return;
    FActorSpawnParameters Params;
    Params.Owner = GetOwner();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ACombatRoundProjectile* Child = GetWorld()->SpawnActor<ACombatRoundProjectile>(Origin, GetActorRotation(), Params);
    if (!Child) return;
    if (bIndependent) Child->SharedCast = MakeShared<FCombatProjectileCast>();
    else Child->SharedCast = SharedCast;
    Child->ConfigurePresentation(Definition);
    Child->bTerminalBranch = bTerminal;
    Child->bReturning = bReturn;
    Child->RemainingPierces = bReturn && Definition.Variant.bReturnOnly ? (bNativeReturn ? CombatRoundRules::MaxCombatUnits : 2) : 0;
    Child->AllowedTargets = AllowedTargets;
    Child->bRestrictTargets = bRestrictTargets;
    Child->SetTargetTagConditions(TargetTagQuery, TargetRequiredTags, TargetBlockedTags);
    OnBranch.Broadcast(Child);
    float Radius = CollisionRadius;
    if (bReturn && Definition.Variant.Modifiers.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Variant.Acrobat")))) Radius += 35.f;
    const float Lifetime = static_cast<float>(FVector::Dist(Origin, Aim) / FlightSpeed);
    Child->InitializeProjectile(SourceUnit.Get(), nullptr, Aim, FlightSpeed, DamageAmount * Scale, Radius, Lifetime, false, false);
    if (Delay > 0.f) Child->DelayRepeat(Delay);
}

bool ACombatRoundProjectile::HasFinalBlast() const
{
    return bPrimary && FinalContact.IsSet()
        && SharedCast && SourceUnit.IsValid()
        && !Definition.Variant.bReturnOnly
        && Definition.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Fire"), false));
}

void ACombatRoundProjectile::FinalBlast()
{
    if (!HasFinalBlast()) return;
    constexpr float Radius = 150.f;
    AUnitBase* Source = SourceUnit.Get();
    const FVector Center = *FinalContact;
    const FCombatSkillFootprint Footprint = FCombatSkillFootprint::MakeCircle(Radius);
    FCombatSkillVfx Blast = ImpactVisual;
    FVector Launch = Center;
    const float VisibleSeconds = CombatSkillVariants::FitVisual(Footprint, Blast, Launch, Center);
    Source->MulticastSkillFootprint(Footprint, Center, 0.f, FMath::Max(0.25f, VisibleSeconds));
    if (CombatSkillPresentation::HasAny(Blast)) MulticastImpact(Blast, FTransform(GetActorQuat(), Center));
    float BasePower = Definition.Power;
    if (Source->CharacterEquipment)
    {
        const auto& Gear = Source->CharacterEquipment->GetEquipment();
        if (Definition.EffectTags.HasTagExact(ProjectACombatTags::Skill_Town_Lesson)) BasePower = EquipmentCombatRules::LessonPower(Gear);
        else BasePower = FMath::Max(BasePower, EquipmentCombatRules::ChannelPower(Gear, FGameplayTag(), ProjectACombatTags::Skill_Attack_Magic));
    }
    const float Power = (BasePower + Source->GetAttackStatBonus(Definition.Variant.OriginalTags)) * Definition.Variant.PowerScale * 0.35f / 0.9f;
    const auto Params = CombatCollisionPolicy::WorldQuery(GetWorld(), this);
    for (const TWeakObjectPtr<AUnitBase>& Candidate : AllowedTargets)
    {
        AUnitBase* Unit = Candidate.Get();
        if (SharedCast->Hits.Contains(Candidate) || !CombatSkillExecution::IsValidEffectTarget(Source, Unit, Definition)) continue;
        const FVector Position = Unit->GetActorLocation();
        if (FVector::DistSquared2D(Center, Position) > FMath::Square(Radius)) continue;
        if (GetWorld()->LineTraceTestByChannel(Center, Position, ECC_WorldDynamic, Params, CombatCollisionPolicy::WorldResponses())) continue;
        SharedCast->Hits.Add(Candidate);
        UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Unit, UGE_Damage::StaticClass(), Power, Definition.EffectTags, Definition.Name, false, {ECombatReportOrigin::Skill, Definition.SkillId});
    }
}

void ACombatRoundProjectile::BeginReturn()
{
    if (!SourceUnit.IsValid()) return;
    const FVector Destination = bNativeReturn ? CollisionLaunchPosition : SourceUnit->GetActorLocation();
    const bool bAcrobat = Definition.Variant.Modifiers.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Variant.Acrobat")));
    const float Scale = bNativeReturn ? 0.65f * (bAcrobat ? 0.9f : 1.f) : 1.f;
    SpawnBranch(Destination, Scale, true, true);
}

void ACombatRoundProjectile::PropagateHit(AUnitBase* Unit)
{
    if (!SharedCast || bTerminalBranch) return;
    const FVector Origin = GetActorLocation();
    if (SharedCast->bCanFork)
    {
        SharedCast->bCanFork = false;
        const FVector Axis = GetActorForwardVector() * FMath::Max(400.f, Definition.HitRange);
        SpawnBranch(Origin + Axis.RotateAngleAxis(-30.f, FVector::UpVector), 0.55f, true, false);
        SpawnBranch(Origin + Axis.RotateAngleAxis(30.f, FVector::UpVector), 0.55f, true, false);
        return;
    }
    if (SharedCast->RemainingChains <= 0 && BranchScale <= 0.f) return;
    const FVector LastTarget = IsValid(Unit) ? Unit->GetActorLocation() : Origin;
    AUnitBase* Nearest = nullptr;
    double Best = FMath::Square(400.0);
    for (const TWeakObjectPtr<AUnitBase>& Candidate : AllowedTargets)
    {
        AUnitBase* Other = Candidate.Get();
        if (!IsEligibleTarget(Other)) continue;
        const double Dist = FVector::DistSquared2D(LastTarget, Other->GetActorLocation());
        if (Dist > Best
            || (Nearest
                && Dist == Best
                && Other->UnitIndex > Nearest->UnitIndex)) continue;
        Best = Dist;
        Nearest = Other;
    }
    if (!Nearest) return;
    if (BranchScale <= 0.f) --SharedCast->RemainingChains;
    FVector Aim = Nearest->GetActorLocation();
    if (Definition.AmmoCost > 0 || Definition.bAimAtHead) Aim.Z = ArrowHeadZ(*Nearest);
    SpawnBranch(Aim, BranchScale > 0.f ? BranchScale : 0.7f, BranchScale > 0.f, false);
}

void ACombatRoundProjectile::ResolveProjectile(AUnitBase* HitUnit, bool bDestroyActor)
{
    if (!HasAuthority() || bResolved)
    {
        return;
    }

    // Mark terminal state first because damage and completion listeners can trigger reentrant cleanup.
    // 피해와 완료 수신자가 정리를 재진입할 수 있으므로 종료 상태를 먼저 기록합니다.
    bResolved = true;
    if (SourceUnit.IsValid() && IsEligibleTarget(HitUnit))
    {
        RecordHit(HitUnit);
        if (!IsActorBeingDestroyed()) PropagateHit(HitUnit);
    }
    if (bDestroyActor && bPrimary
        && !IsActorBeingDestroyed()) FinalBlast();
    OnImpact.Clear();
    OnMealImpact.Clear();
    TryMealPierce = nullptr;
    MiddleStone.Reset();
    OnBranch.Clear();
    OnResolved.Broadcast(this);
    OnResolved.Clear();
    if (bDestroyActor && !IsActorBeingDestroyed())
    {
        Destroy();
    }
}

void ACombatRoundProjectile::OnRep_VisualRadius()
{
    if (!ProjectileMesh) return;
    // The actor faces its flight direction, so the authored transform alone aims the mesh tip along +X.
    // 액터가 비행 방향을 바라보므로 작성된 변환만으로 메시 끝을 +X로 향하게 합니다.
    UStaticMesh* AuthoredMesh = VisualMesh.IsNull() ? nullptr : VisualMesh.LoadSynchronous();
    if (AuthoredMesh)
    {
        ProjectileMesh->SetStaticMesh(AuthoredMesh);
        ProjectileMesh->SetRelativeTransform(VisualMeshTransform);
        ProjectileMesh->SetVisibility(true);
        return;
    }
    ProjectileMesh->SetRelativeScale3D(FVector(VisualRadius / 50.0f));
}

void ACombatRoundProjectile::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ResolveProjectile(nullptr, false);
    CombatSkillPresentation::Destroy(VisualComponents);
    CombatSkillPresentation::StopAudio(VisualAudio);
    Super::EndPlay(EndPlayReason);
}

void ACombatRoundProjectile::OnRep_Visual()
{
    // Wait for initialization and suppress duplicate notifies so embedded Niagara audio cannot replay at release.
    // 초기화를 기다리고 중복 Notify를 차단하여 Niagara 내부 오디오가 발동 때 다시 재생되지 않도록 합니다.
    if (IsActorBeingDestroyed() || !bPresentationReady || bPresentationAttached) return;
    bPresentationAttached = true;
    const CombatSkillPresentation::FProjectileParameters Parameters{VisualVelocity, VisualLifetime};
    const CombatSkillPresentation::FEndpointParameters Endpoints{VisualSourcePosition, VisualTargetPosition};
    UpdateVisualOrigin();
    SetActorTickEnabled(GetNetMode() != NM_DedicatedServer);
    CombatSkillPresentation::Attach(this, Visual, VisualComponents, VisualAudio, Endpoints, false, &Parameters, VisualOrigin);
    if (ProjectileMesh) ProjectileMesh->SetVisibility(!VisualMesh.IsNull() || VisualComponents.IsEmpty());
}

void ACombatRoundProjectile::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdateVisualOrigin();
}

void ACombatRoundProjectile::UpdateVisualOrigin()
{
    if (!VisualOrigin || !bPresentationReady) return;
    // Converge the separate visual anchor onto the authoritative aim point without changing actor movement.
    // 액터 이동을 바꾸지 않고 분리된 시각 부착점을 권위 조준점으로 수렴시킵니다.
    const double FlightDistance = FVector::Distance(CollisionLaunchPosition, VisualTargetPosition);
    const double Remaining = FVector::Distance(GetActorLocation(), VisualTargetPosition);
    const double Weight = FlightDistance > UE_SMALL_NUMBER ? FMath::Clamp(Remaining / FlightDistance, 0.0, 1.0) : 0.0;
    VisualOrigin->SetWorldLocation(GetActorLocation() + VisualLaunchOffset * Weight);
}

void ACombatRoundProjectile::MulticastImpact_Implementation(const FCombatSkillVfx& ImpactDefinition, const FTransform& Transform)
{
    CombatSkillPresentation::Impact(GetWorld(), ImpactDefinition, Transform);
}
