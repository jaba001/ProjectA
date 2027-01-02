#include "Combat/Round/CombatSkillExecutor.h"
#include "Game/Run/RunFirearms.h"
#include "Combat/Audio/CombatAudio.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Combat/Library/CombatCollisionPolicy.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "Combat/Library/CombatWeaponTraceLibrary.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunTownServices.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Combat/Round/CombatRoundProjectile.h"
#include "Combat/Round/CombatChainEffectActor.h"
#include "Combat/Round/CombatSkillEffectActor.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameplayEffect.h"
#include "GAS/Effect/GE_Damage.h"
#include "GAS/CombatGameplayTags.h"
#include "GAS/Effect/GE_Heal.h"
#include "GAS/Effect/GE_Shield.h"
#include "HAL/IConsoleManager.h"
#include "Unit/UnitBase.h"

namespace
{
    TAutoConsoleVariable<float> CVarProjectileSpeedScale(TEXT("projecta.Combat.ProjectileSpeedScale"), 0.5f, TEXT("Projectile flight speed scale (0.1-2.0); lifetime preserves travel range. / 투사체 비행 속도 배율(0.1~2.0), 수명을 보정하여 이동 거리를 유지합니다."));

    // Sub-step in montage seconds between consecutive blade sweep samples; RunRoundPIETests and editor sword-trace scripts mirror this value.
    // 연속된 칼날 스윕 샘플 사이의 몽타주 시간 간격(초)이며, RunRoundPIETests와 에디터 검 궤적 스크립트가 같은 값을 사용한다.
    constexpr double WeaponTraceSampleSeconds = 0.005;

    AUnitBase* FirstEnemyContact(AUnitBase* Source, const TArray<FCombatRoundUnitView>& Units, FVector Start, FVector End, const FCollisionShape& Shape, bool bHitWall, float WallTime)
    {
        UWorld* World = Source->GetWorld();
        AUnitBase* FirstUnit = nullptr;
        int32 FirstUnitId = MAX_int32;
        float FirstTime = 1.f;

        // Query registered capsules directly so pawn movement responses and cosmetic meshes cannot change a hit.
        // 등록된 캡슐을 직접 조회하여 폰 이동 응답이나 표현용 메시가 피격 판정을 바꾸지 않도록 합니다.
        for (const FCombatRoundUnitView& Candidate : Units)
        {
            UCapsuleComponent* Capsule = CombatCollisionPolicy::TargetCapsule(World, Source, Source->GetTeam(), Candidate.Unit);
            if (!Capsule) continue;
            FHitResult Hit;
            const bool bInitialOverlap = Capsule->OverlapComponent(Start, FQuat::Identity, Shape);
            if (!bInitialOverlap && !Capsule->SweepComponent(Hit, Start, End, FQuat::Identity, Shape)) continue;
            const float HitTime = bInitialOverlap || Hit.bStartPenetrating ? 0.f : Hit.Time;
            if (CombatCollisionPolicy::IsBlockedByWorld(bHitWall, WallTime, HitTime)) continue;
            if (!FirstUnit || CombatCollisionPolicy::IsEarlierContact(HitTime, Candidate.UnitId, FirstTime, FirstUnitId))
            {
                FirstUnit = Candidate.Unit;
                FirstUnitId = Candidate.UnitId;
                FirstTime = HitTime;
            }
        }
        return FirstUnit;
    }

    AUnitBase* FindMeleeCollision(UWorld* World, AUnitBase* Source, const TArray<FCombatRoundUnitView>& Units, const FCombatRoundSkill& Skill)
    {
        const float Radius = FMath::Min(Skill.MeleeRadius, Skill.HitRange * 0.5f);
        const FVector Origin = Source->GetCapsuleComponent()->GetComponentLocation();
        const FVector Forward = Source->GetActorForwardVector();
        const FVector Start = Origin + Forward * Radius;
        const FVector End = Origin + Forward * (Skill.HitRange - Radius);
        const FCollisionShape Shape = FCollisionShape::MakeSphere(Radius);
        const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(World, Source);
        const FCollisionResponseParams Responses = CombatCollisionPolicy::WorldResponses();
        if (World->OverlapBlockingTestByChannel(Start, FQuat::Identity, ECC_WorldDynamic, Shape, Params, Responses)) return nullptr;
        FHitResult WallHit;
        const bool bHitWall = World->SweepSingleByChannel(WallHit, Start, End, FQuat::Identity, ECC_WorldDynamic, Shape, Params, Responses);
        return FirstEnemyContact(Source, Units, Start, End, Shape, bHitWall, WallHit.bStartPenetrating ? 0.f : WallHit.Time);
    }

    TArray<AUnitBase*> FindMeleeAreaCollisions(UWorld* World, AUnitBase* Source, const TArray<FCombatRoundUnitView>& Units, const FCombatRoundSkill& Skill)
    {
        TArray<AUnitBase*> Hits;
        const FVector Origin = Source->GetCapsuleComponent()->GetComponentLocation();
        const FQuat Rotation = Source->GetActorQuat();
        const FVector Center = Origin + Source->GetActorForwardVector() * Skill.MeleeAreaHalfExtent.X;
        const FCollisionShape Shape = FCollisionShape::MakeBox(Skill.MeleeAreaHalfExtent);
        const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(World, Source);
        const FCollisionResponseParams Responses = CombatCollisionPolicy::WorldResponses();
        if (World->OverlapBlockingTestByChannel(Origin, FQuat::Identity, ECC_WorldDynamic, FCollisionShape::MakeSphere(0.1f), Params, Responses)) return Hits;
        for (const FCombatRoundUnitView& Candidate : Units)
        {
            UCapsuleComponent* Capsule = CombatCollisionPolicy::TargetCapsule(World, Source, Source->GetTeam(), Candidate.Unit);
            if (!Capsule || !Capsule->OverlapComponent(Center, Rotation, Shape)) continue;
            FVector Contact;
            if (Capsule->GetClosestPointOnCollision(Origin, Contact) < 0.f) continue;
            if (World->LineTraceTestByChannel(Origin, Contact, ECC_WorldDynamic, Params, Responses)) continue;
            Hits.AddUnique(Candidate.Unit);
        }
        return Hits;
    }

    TArray<AUnitBase*> FindMeleeSideCollisions(UWorld* World, AUnitBase* Source, const TArray<FCombatRoundUnitView>& Units, const FCombatRoundSkill& Skill, FVector Center)
    {
        TArray<AUnitBase*> Hits;
        const FVector Aim = Center - Source->GetActorLocation();
        if (Aim.SizeSquared2D() > FMath::Square(Skill.HitRange)) return Hits;
        // Sweep perpendicular to the horizontal aim, using the attacker's facing when both positions coincide.
        // 수평 조준 방향에 수직으로 휘두르며 두 위치가 겹치면 공격자가 바라보는 방향을 사용합니다.
        FVector Forward = Aim.GetSafeNormal2D();
        if (Forward.IsNearlyZero()) Forward = Source->GetActorForwardVector().GetSafeNormal2D();
        const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward) * Skill.MeleeAreaHalfExtent.Y;
        const FVector Start = Center - Side;
        const FVector End = Center + Side;
        const FCollisionShape Shape = FCollisionShape::MakeSphere(FMath::Min(Skill.MeleeRadius, Skill.HitRange * 0.5f));
        const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(World, Source);
        const FCollisionResponseParams Responses = CombatCollisionPolicy::WorldResponses();
        if (World->OverlapBlockingTestByChannel(Center, FQuat::Identity, ECC_WorldDynamic, FCollisionShape::MakeSphere(0.1f), Params, Responses)) return Hits;
        if (World->LineTraceTestByChannel(Source->GetCapsuleComponent()->GetComponentLocation(), Center, ECC_WorldDynamic, Params, Responses)) return Hits;
        for (const FCombatRoundUnitView& Candidate : Units)
        {
            UCapsuleComponent* Capsule = CombatCollisionPolicy::TargetCapsule(World, Source, Source->GetTeam(), Candidate.Unit);
            if (!Capsule) continue;
            FHitResult Hit;
            if (!Capsule->OverlapComponent(Start, FQuat::Identity, Shape) && !Capsule->SweepComponent(Hit, Start, End, FQuat::Identity, Shape)) continue;
            FVector Contact;
            if (Capsule->GetClosestPointOnCollision(Center, Contact) < 0.f) continue;
            if (World->LineTraceTestByChannel(Center, Contact, ECC_WorldDynamic, Params, Responses)) continue;
            Hits.AddUnique(Candidate.Unit);
        }
        return Hits;
    }

    TArray<AUnitBase*> FindGroundCollisions(UWorld* World, AUnitBase* Source, const TArray<FCombatRoundUnitView>& Units, FVector Center, float Radius)
    {
        TArray<AUnitBase*> Hits;
        const FCollisionShape Shape = FCollisionShape::MakeSphere(Radius);
        const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(World, Source);
        const FCollisionResponseParams Responses = CombatCollisionPolicy::WorldResponses();
        if (World->OverlapBlockingTestByChannel(Center, FQuat::Identity, ECC_WorldDynamic, FCollisionShape::MakeSphere(0.1f), Params, Responses)) return Hits;
        for (const FCombatRoundUnitView& Candidate : Units)
        {
            UCapsuleComponent* Capsule = CombatCollisionPolicy::TargetCapsule(World, Source, Source->GetTeam(), Candidate.Unit);
            if (!Capsule || !Capsule->OverlapComponent(Center, FQuat::Identity, Shape)) continue;
            FVector Contact;
            if (Capsule->GetClosestPointOnCollision(Center, Contact) < 0.f) continue;
            // Occlude the real capsule contact, not its actor center, so exposed capsule edges remain hittable.
            // 실제 캡슐 접촉점까지 차폐를 검사하여 노출된 캡슐 가장자리는 피격될 수 있게 합니다.
            if (World->LineTraceTestByChannel(Center, Contact, ECC_WorldDynamic, Params, Responses)) continue;
            Hits.AddUnique(Candidate.Unit);
        }
        return Hits;
    }
}

bool CombatSkillExecution::IsChargeThrough(const FCombatRoundSkill& Skill)
{
    static const FGameplayTag Charge = FGameplayTag::RequestGameplayTag(TEXT("Skill.Attack.ChargeThrough"));
    return Skill.Kind == ECombatRoundSkillKind::Melee && Skill.EffectTags.HasTagExact(Charge);
}

CombatSkillExecution::FChargeState CombatSkillExecution::BeginCharge(const AUnitBase* Source, FVector Aim, float Reach)
{
    const FVector Offset = Aim - Source->GetActorLocation();
    FChargeState State;
    State.Direction = Offset.GetSafeNormal2D();
    if (State.Direction.IsNearlyZero()) State.Direction = Source->GetActorForwardVector().GetSafeNormal2D();
    State.Remaining = Offset.Size2D() + Reach;
    return State;
}

AUnitBase* CombatSkillExecution::AdvanceCharge(AUnitBase* Source, const TArray<FCombatRoundUnitView>& Units, FChargeState& Charge, float Speed, float StepSeconds)
{
    const FVector Start = Source->GetActorLocation();
    const double Step = FMath::Min(Charge.Remaining, static_cast<double>(Speed) * StepSeconds);
    const FVector End = Start + Charge.Direction * Step;
    FHitResult Wall;
    Source->SetActorLocation(End, true, &Wall);
    Source->SetRoundMovementVelocity((Source->GetActorLocation() - Start) / StepSeconds);
    Charge.Remaining = Wall.bBlockingHit ? 0.0 : Charge.Remaining - Step;
    if (Charge.bContact) return nullptr;

    // Pawns pass through each other. Sweep the whole body once per step and stop testing after the first impact.
    // 폰끼리는 이동을 막지 않으므로 매 스텝 몸통 전체를 쓸어 검사하고 첫 충돌 이후에는 타격을 검사하지 않습니다.
    const UCapsuleComponent* Body = Source->GetCapsuleComponent();
    AUnitBase* Target = FirstEnemyContact(Source, Units, Start, End, Body->GetCollisionShape(), Wall.bBlockingHit, Wall.bStartPenetrating ? 0.f : Wall.Time);
    if (!Target) return nullptr;
    Charge.bContact = true;
    if (!Wall.bBlockingHit)
    {
        // Clear the struck capsule along the locked direction even if the target moves or dies.
        // 대상이 이동하거나 사망해도 충돌 시점의 캡슐을 벗어날 때까지 같은 방향으로 진행합니다.
        const float Clearance = Body->GetScaledCapsuleRadius() + Target->GetCapsuleComponent()->GetScaledCapsuleRadius();
        Charge.Remaining = FMath::Max(0.0, FVector::DotProduct(Target->GetActorLocation() - End, Charge.Direction) + Clearance);
    }
    return Target;
}

float CombatSkillExecution::GetProjectileSpeedScale()
{
    const float RequestedScale = CVarProjectileSpeedScale.GetValueOnGameThread();
    return FMath::IsFinite(RequestedScale) ? FMath::Clamp(RequestedScale, 0.1f, 2.f) : 0.5f;
}

bool CombatSkillExecution::IsDirectDamage(const FCombatRoundSkill& Skill)
{
    return Skill.Power > 0.f
        && !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal)
        && !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Shield);
}

bool CombatSkillExecution::IsPhysical(const FGameplayTagContainer& EffectTags)
{
    using namespace ProjectACombatTags;
    return !EffectTags.HasTag(Skill_Attack_Magic)
        && !EffectTags.HasTag(Skill_Element_Fire)
        && !EffectTags.HasTag(Skill_Element_Cold)
        && !EffectTags.HasTag(Skill_Element_Lightning)
        && !EffectTags.HasTag(Skill_Element_Chaos);
}

bool CombatSkillExecution::ResolveEquippedPower(const TArray<FRunEquipmentVisual>& Equipment, FCombatRoundSkill& Hit)
{
    if (Hit.EffectTags.HasTagExact(ProjectACombatTags::Skill_Town_Lesson))
    {
        Hit.Power = EquipmentCombatRules::LessonPower(Equipment);
        return true;
    }
    if (Hit.EffectTags.HasTag(ProjectACombatTags::Skill_Town_Claw))
    {
        // Claws use the stronger of the worn physical and magic damage, whatever weapon the character holds.
        // 발톱은 들고 있는 무기와 관계없이 장비의 일반 피해와 마법 피해 중 큰 값을 씁니다.
        float Physical = EquipmentCombatRules::ChannelPower(Equipment, FGameplayTag(), ProjectACombatTags::Skill_Element_Physical);
        for (const FRunEquipmentVisual& Item : Equipment) if (Item.ItemTags.HasTagExact(ProjectACombatTags::Skill_Town_Fist)) Physical += Item.WeaponDamage;
        const float Magic = EquipmentCombatRules::ChannelPower(Equipment, FGameplayTag(), ProjectACombatTags::Skill_Attack_Magic);
        if (Physical > 0.f || Magic > 0.f) Hit.Power = FMath::Max(Physical, Magic);
        return true;
    }
    if (Hit.EffectTags.HasTag(ProjectACombatTags::Skill_Town_Fist))
    {
        // The bandages carry the bare-hand damage of the current zone.
        // 현재 구간의 맨손 피해는 손에 감은 붕대에 담겨 있습니다.
        Hit.Power = EquipmentCombatRules::ChannelPower(Equipment, FGameplayTag(), ProjectACombatTags::Skill_Element_Physical);
        for (const FRunEquipmentVisual& Item : Equipment) if (Item.ItemTags.HasTagExact(ProjectACombatTags::Skill_Town_Fist)) Hit.Power += Item.WeaponDamage;
        return true;
    }
    // A required weapon must be present even when a staff would override the base power.
    // 스태프의 마법 피해가 기본 위력을 대체하더라도 필수 무기는 먼저 확인합니다.
    if (Hit.bUseEquippedWeaponDamage)
    {
        float WeaponDamage = 0.f;
        if (EquipmentCombatRules::ResolveDamage(Equipment, Hit.DamageWeaponSlot, WeaponDamage)) Hit.Power = WeaponDamage;
        else if (Hit.DamageWeaponSlot.IsValid() || !Hit.RequiredEquipment.IsEmpty()) return false;
    }
    if (Hit.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic))
    {
        const float MagicDamage = EquipmentCombatRules::ChannelPower(Equipment, Hit.DamageWeaponSlot, ProjectACombatTags::Skill_Attack_Magic);
        if (MagicDamage > 0.f) Hit.Power = MagicDamage;
    }
    return true;
}

bool CombatSkillExecution::CanUseSkill(const AUnitBase* Source, const FCombatRoundSkill& Skill)
{
    if (!IsValid(Source) || !Source->IsUnitAlive()) return false;
    if (!Skill.RequiredEquipment.IsEmpty()
        && (!Source->CharacterEquipment || !Source->CharacterEquipment->HasEquipmentLoadout() || !EquipmentCombatRules::Matches(Source->CharacterEquipment->GetEquipment(), Skill.RequiredEquipment)))
    {
        return false;
    }
    const UAbilitySystemComponent* ASC = Source->GetAbilitySystemComponent();
    return ASC && MatchesOwnedTags(Source, Skill.SourceTagQuery, Skill.SourceRequiredTags, Skill.SourceBlockedTags) && !ASC->AreAbilityTagsBlocked(Skill.EffectTags);
}

bool CombatSkillExecution::CanAffectTarget(const AUnitBase* Target, const FCombatRoundSkill& Skill)
{
    if (!IsValid(Target) || !Target->IsUnitAlive()) return false;
    return MatchesOwnedTags(Target, Skill.TargetTagQuery, Skill.TargetRequiredTags, Skill.TargetBlockedTags);
}

bool CombatSkillExecution::IsValidEffectTarget(const AUnitBase* Source, const AUnitBase* Target, const FCombatRoundSkill& Skill)
{
    // Released projectiles may outlive the source; ally effects may explicitly target their caster.
    // 발사된 투사체는 시전자보다 오래 유지될 수 있으며 아군 효과는 시전자 자신을 대상으로 삼을 수 있습니다.
    if (!IsValid(Source) || !IsValid(Target) || Source->GetWorld() != Target->GetWorld() || !CanAffectTarget(Target, Skill)) return false;
    // A heal without statuses does nothing for a unit that recovers only by leeching.
    // 흡혈로만 회복하는 유닛에게 상태 효과 없는 회복 스킬은 아무 효과가 없습니다.
    if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal)
        && Skill.StatusApplications.IsEmpty()
        && !Target->GetTownEffects().IsEmpty()
        && RunTownEffects::Combine(Target->GetTownEffects()).bLeechOnly) return false;
    switch (Skill.TargetRule)
    {
    case ESkillTargetRule::EnemyUnit:
    case ESkillTargetRule::EnemyLocation:
        return Source != Target && Source->GetTeam() != Target->GetTeam();
    case ESkillTargetRule::AllyUnit:
    case ESkillTargetRule::AllyLocation:
        return Source->GetTeam() == Target->GetTeam();
    case ESkillTargetRule::AnyUnit:
    case ESkillTargetRule::AnyLocation:
        return true;
    default:
        return false;
    }
}

bool CombatSkillExecution::MatchesOwnedTags(const AUnitBase* Unit, const FGameplayTagQuery& Query, const FGameplayTagContainer& Required, const FGameplayTagContainer& Blocked)
{
    const UAbilitySystemComponent* ASC = IsValid(Unit) ? Unit->GetAbilitySystemComponent() : nullptr;
    if (!ASC) return false;
    FGameplayTagContainer Tags;
    ASC->GetOwnedGameplayTags(Tags);
    return Tags.HasAll(Required) && !Tags.HasAny(Blocked) && (Query.IsEmpty() || Query.Matches(Tags));
}

void CombatSkillExecution::ApplyHotSpringDamage(AUnitBase* Source, AUnitBase* Target)
{
    using namespace ProjectACombatTags;
    const int32 Stacks = Source->GetAbilitySystemComponent()->GetTagCount(Buff_HotSpring);
    if (Stacks <= 0
        || !Target->IsUnitAlive()
        || Source->GetTeam() == Target->GetTeam()) return;
    // A separate fire effect preserves the weapon's element and cannot trigger another direct hit or burning.
    // 별도 화염 효과로 무기의 기존 속성을 보존하고 직격이나 화상을 다시 발동하지 않습니다.
    static const FGameplayTagContainer Tags = FGameplayTagContainer::CreateFromArray(TArray<FGameplayTag>{Skill_Effect_Damage, Skill_Element_Fire, Buff_HotSpring});
    const float Damage = static_cast<float>(Stacks) * RunTownServices::FireDamagePerStack * RunTownEffects::Combine(Target->GetTownEffects()).FireScale;
    UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target, UGE_Damage::StaticClass(), Damage, Tags, FText::FromString(TEXT("온천의 열기")), false, {ECombatReportOrigin::Passive});
}

bool CombatSkillExecution::ApplyEffect(AUnitBase* Source, AUnitBase* Target, const FCombatRoundSkill& Skill)
{
    if (!IsValid(Source) || !Source->HasAuthority() || !IsValidEffectTarget(Source, Target, Skill)) return false;
    // Source requirements are checked at release, never after launch when the caster may have died.
    // 시전자가 사망할 수 있는 발사 이후가 아니라 발동 시점에 시전자 조건을 검사합니다.
    if (!Skill.EffectClass && Skill.Power <= 0.f) return true;
    TSubclassOf<UGameplayEffect> EffectClass = Skill.EffectClass;
    if (!EffectClass)
    {
        if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal)) EffectClass = UGE_Heal::StaticClass();
        else if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Shield)) EffectClass = UGE_Shield::StaticClass();
        else EffectClass = UGE_Damage::StaticClass();
    }
    return UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target, EffectClass, Skill.Power, Skill.EffectTags, Skill.Name, false,
        {ECombatReportOrigin::Skill, Skill.SkillId}, Skill.DamageWeaponSlot);
}

CombatSkillExecution::FReleaseResult CombatSkillExecution::Release(const FReleaseContext& Context, const TArray<FCombatRoundUnitView>& Units, const FCombatRoundSkill& Skill, TFunctionRef<void(AUnitBase*)> OnHit, TFunctionRef<void(ACombatRoundProjectile*)> RegisterProjectile, TFunction<void(ACombatSkillEffectActor*)> RegisterEffect)
{
    FReleaseResult Result;
    Result.Status = NSLOCTEXT("CombatSkillExecutorText", "M_062F86D8", "공격 충돌 없음 또는 장애물에 차단됨");
    if (!IsValid(Context.Owner) || !Context.Owner->HasAuthority() || !CanUseSkill(Context.Source, Skill))
    {
        Result.Status = NSLOCTEXT("CombatSkillExecutorText", "M_9D704113", "스킬 발동 태그 조건 불충족");
        return Result;
    }
    UWorld* World = Context.Owner->GetWorld();
    if (!World || Context.Source->GetWorld() != World) return Result;
    if (Skill.bUseEffectCollision)
    {
        if (!RegisterEffect)
        {
            Result.Status = NSLOCTEXT("CombatSkillExecutorText", "M_0D5D69E0", "효과 충돌 수명 관리 연결 누락");
            return Result;
        }
        FActorSpawnParameters Params;
        Params.Owner = Context.Owner;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        // Chain content follows its gameplay tag into a dedicated executor while retaining the shared round lifecycle.
        // 체인 콘텐츠는 GameplayTag로 전용 실행기에 연결하며 공통 라운드 생명주기는 유지합니다.
        const bool bChain = CombatRoundRules::UsesChain(Skill) && Skill.Chain.MaxTargets > 1;
        ACombatSkillEffectActor* Effect = bChain ? World->SpawnActor<ACombatChainEffectActor>(Context.Source->GetActorLocation(), FRotator::ZeroRotator, Params) : World->SpawnActor<ACombatSkillEffectActor>(Context.Source->GetActorLocation(), FRotator::ZeroRotator, Params);
        if (!Effect)
        {
            Result.Status = NSLOCTEXT("CombatSkillExecutorText", "M_A30BFD0D", "효과 충돌 액터 생성 실패");
            return Result;
        }
        CombatAudio::Release(Context.Source, Skill);
        RegisterEffect(Effect);
        Effect->InitializeEffect(Context.Source, Context.Target, Context.AimLocation, Skill, Units, Context.PresentationTime);
        Result.bSucceeded = true;
        Result.Status = NSLOCTEXT("CombatSkillExecutorText", "M_0B387988", "효과 충돌 발동");
        return Result;
    }
    if (Skill.Kind == ECombatRoundSkillKind::Projectile)
    {
        FActorSpawnParameters Params;
        Params.Owner = Context.Owner;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        TArray<AUnitBase*> AllowedTargets;
        for (const FCombatRoundUnitView& Candidate : Units) AllowedTargets.Add(Candidate.Unit);
        const FVector Origin = Context.TrapOrigin.IsSet() ? *Context.TrapOrigin : CombatSkillVariants::LaunchOrigin(Skill, Units, Context.Source, Context.AimLocation);
        const float FlightScale = GetProjectileSpeedScale() * FMath::Clamp(Context.FlightScale, 0.1f, 2.f);
        const float Speed = Skill.ProjectileSpeed * FlightScale;
        const int32 Count = FMath::Clamp(Skill.Variant.ProjectileCount, 1, 5);
        const auto* Firearm = RunFirearms::IsFirearm(Skill.EffectTags) ? RunFirearms::Find(Skill.SkillId) : nullptr;
        const TSharedPtr<FCombatProjectileCast> CastState = MakeShared<FCombatProjectileCast>();
        CastState->RemainingChains = Skill.Variant.ChainCount;
        CastState->bCanFork = Skill.Variant.bFork;
        for (int32 Index = 0; Index < Count + static_cast<int32>(Skill.Variant.bRepeatShot); ++Index)
        {
            const bool bRepeat = Index == Count;
            AUnitBase* Target = Context.Target;
            if (bRepeat && Skill.Variant.ExtraTargetId != INDEX_NONE)
            {
                const auto* Other = Units.FindByPredicate([&Skill](const auto& Entry) { return Entry.UnitId == Skill.Variant.ExtraTargetId; });
                if (!Other || !IsValidEffectTarget(Context.Source, Other->Unit, Skill)) continue;
                Target = Other->Unit;
            }
            ACombatRoundProjectile* Projectile = World->SpawnActor<ACombatRoundProjectile>(Origin, FRotator::ZeroRotator, Params);
            if (!Projectile) continue;
            RegisterProjectile(Projectile);
            if (Index == 0)
            {
                CombatAudio::Release(Context.Source, Skill);
                Projectile->MarkPrimary();
            }
            Projectile->SharedCast = CastState;
            Projectile->SetAllowedTargets(AllowedTargets);
            Projectile->SetTargetTagConditions(Skill.TargetTagQuery, Skill.TargetRequiredTags, Skill.TargetBlockedTags);
            Projectile->ConfigurePresentation(Skill);
            FVector Aim = bRepeat && IsValid(Target) ? Target->GetActorLocation() : Context.AimLocation;
            float Lifetime = Skill.ProjectileLifetime / FlightScale;
            if (Count > 1 || Skill.Variant.PierceCount > 0
                || Skill.Variant.bReturnOnly || Projectile->TryMealPierce)
            {
                const float Spread = Skill.Variant.SpreadDegrees > 0.f ? Skill.Variant.SpreadDegrees : 30.f;
                const int32 Side = Index % 2 == 1 ? -1 : 1;
                const bool bStraight = bRepeat || Index == 0;
                const float Angle = bStraight || (Firearm && Index < Firearm->Shots) ? 0.f : Side * Spread * 0.5f * ((Index + 1) / 2) / (Count / 2);
                const float Distance = Skill.Variant.bReturnOnly ? Skill.Variant.LengthCm : FMath::Max(Skill.HitRange, Speed * Lifetime);
                Aim = Origin + (Aim - Origin).GetSafeNormal2D().RotateAngleAxis(Angle, FVector::UpVector) * Distance;
                if (Skill.Variant.bReturnOnly)
                {
                    Lifetime = Distance / Speed;
                    if (!Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Return")))) Lifetime = FMath::Min(0.5f, Lifetime);
                }
            }
            const bool bProxy = !Context.TrapOrigin.IsSet() && !Context.Source->GetActorLocation().Equals(Origin, 1.f);
            const float Power = bProxy ? Skill.Power * 0.9f : Skill.Power;
            if (bRepeat) Projectile->DelayRepeat(0.15f);
            else if (Firearm && Index > 0
                && Index < Firearm->Shots) Projectile->DelayRepeat(Firearm->Interval * Index);
            Projectile->InitializeProjectile(Context.Source, Target, Aim, Speed, Power, Skill.ProjectileRadius, Lifetime, Skill.bHoming, Skill.bTargetOnly, Context.PresentationTime);
            Result.bSucceeded |= !Projectile->HasResolved();
        }
        Result.Status = (Result.bSucceeded ? NSLOCTEXT("CombatSkillExecutorText", "M_ADDD92E2", "발사 완료") : NSLOCTEXT("CombatSkillExecutorText", "M_81331848", "발사 대상 또는 투사체 설정이 유효하지 않습니다."));
        return Result;
    }
    CombatAudio::Release(Context.Source, Skill);
    TArray<FCombatRoundUnitView> EligibleUnits;
    for (const FCombatRoundUnitView& Unit : Units)
    {
        if (CanAffectTarget(Unit.Unit, Skill)) EligibleUnits.Add(Unit);
    }
    TArray<AUnitBase*> Hits;
    if (Skill.Kind == ECombatRoundSkillKind::GroundAttack)
    {
        if (Skill.Approach == ECombatRoundApproach::None || FVector::Dist(Context.Source->GetActorLocation(), Context.AimLocation) <= Skill.HitRange) Hits = FindGroundCollisions(World, Context.Source, EligibleUnits, Context.AimLocation, Skill.HitRange);
    }
    else if (Skill.Kind == ECombatRoundSkillKind::Melee)
    {
        if (Skill.bUseMeleeAreaCollision) Hits = FindMeleeAreaCollisions(World, Context.Source, EligibleUnits, Skill);
        else if (Skill.MeleeArea == ESkillAreaType::TargetAndSides) Hits = FindMeleeSideCollisions(World, Context.Source, EligibleUnits, Skill, Context.AimLocation);
        else if (AUnitBase* Hit = FindMeleeCollision(World, Context.Source, EligibleUnits, Skill)) Hits.Add(Hit);
    }
    for (AUnitBase* Hit : Hits)
    {
        if (!CanAffectTarget(Hit, Skill)) continue;
        OnHit(Hit);
        Result.bSucceeded = true;
    }
    if (Result.bSucceeded) Result.Status = NSLOCTEXT("CombatSkillExecutorText", "M_A1AC4136", "타격 완료");
    return Result;
}

CombatSkillExecution::ETraceResult CombatSkillExecution::AdvanceWeaponTrace(AUnitBase* Source, const TArray<FCombatRoundUnitView>& Units, const FCombatRoundSkill& Skill, double Elapsed, FWeaponTraceState& State, AUnitBase*& OutHit, FText& OutStatus)
{
    OutHit = nullptr;
    if (!IsValid(Source) || !Source->HasAuthority() || !CanUseSkill(Source, Skill))
    {
        OutStatus = NSLOCTEXT("CombatSkillExecutorText", "M_9D704113", "스킬 발동 태그 조건 불충족");
        return ETraceResult::Invalid;
    }
    UAnimMontage* Montage = Source->ResolveRoundCastMontage(Skill.CastMontage);
    if (!IsValid(Montage) || !FMath::IsFinite(Montage->RateScale) || Montage->RateScale <= 0.f)
    {
        OutStatus = NSLOCTEXT("CombatSkillExecutorText", "M_7E79B654", "근접 공격 애니메이션 설정 누락");
        return ETraceResult::Invalid;
    }
    const double WindowEnd = Skill.WindupSeconds + Skill.WeaponTraceDuration;
    if (Elapsed + UE_DOUBLE_SMALL_NUMBER < Skill.WindupSeconds) return ETraceResult::Pending;
    const double SampleUntil = FMath::Min(Elapsed, WindowEnd);
    const bool bFirstSample = State.SampleTime < 0.0;
    if (!bFirstSample && SampleUntil <= State.SampleTime + UE_DOUBLE_SMALL_NUMBER) return ETraceResult::Pending;
    double SampleTime = bFirstSample ? Skill.WindupSeconds : FMath::Min(State.SampleTime + WeaponTraceSampleSeconds, SampleUntil);
    TArray<FCombatRoundUnitView> EligibleUnits;
    for (const FCombatRoundUnitView& Unit : Units)
    {
        if (CanAffectTarget(Unit.Unit, Skill)) EligibleUnits.Add(Unit);
    }
    for (;;)
    {
        CombatWeaponTrace::FBladePose Current;
        if (!CombatWeaponTrace::SampleBlade(Source, Skill, Montage, SampleTime * Montage->RateScale, Current))
        {
            OutStatus = NSLOCTEXT("CombatSkillExecutorText", "M_3C610B82", "검 장착 또는 칼날 소켓 설정 누락");
            return ETraceResult::Invalid;
        }
        if (State.SampleTime < 0.0) CombatAudio::Release(Source, Skill);
        const CombatWeaponTrace::FBladePose Previous = State.SampleTime < 0.0 ? Current : CombatWeaponTrace::FBladePose{State.PreviousBase, State.PreviousTip};
        State.SampleTime = SampleTime;
        State.PreviousBase = Current.Base;
        State.PreviousTip = Current.Tip;
        OutHit = CombatWeaponTrace::FindFirstHit(Source->GetWorld(), Source, EligibleUnits, Previous, Current, Skill.WeaponTraceRadius);
        if (OutHit)
        {
            OutStatus = NSLOCTEXT("CombatSkillExecutorText", "M_35D4B0A1", "검 타격 완료");
            return ETraceResult::Hit;
        }
        if (SampleTime + UE_DOUBLE_SMALL_NUMBER >= SampleUntil) break;
        SampleTime = FMath::Min(SampleTime + WeaponTraceSampleSeconds, SampleUntil);
    }
    if (Elapsed + UE_DOUBLE_SMALL_NUMBER < WindowEnd) return ETraceResult::Pending;
    OutStatus = NSLOCTEXT("CombatSkillExecutorText", "M_799CF3EB", "칼날 충돌 없음 또는 장애물에 차단됨");
    return ETraceResult::Miss;
}
