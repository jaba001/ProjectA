#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatRoundProjectile.h"
#include "Combat/Round/CombatSkillEffectActor.h"
#include "Engine/World.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunItemAiRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Misc/ScopeExit.h"
#include "Unit/UnitBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatEquipmentMovementTest, "ProjectA.Combat.Equipment.MotionAndThreats", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatEquipmentMovementTest::RunTest(const FString& Parameters)
{
    TArray<FRunItemDefinition> Catalog;
    FText Error;
    if (!RunItemCatalog::Load(Catalog, nullptr, Error))
    {
        AddError(Error.ToString());
        return false;
    }
    const UWorld::InitializationValues Values = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
        .CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
    if (!TestNotNull(TEXT("이동 판정용 월드"), World)) return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    ACombatRoundCoordinator* Coordinator = World->SpawnActor<ACombatRoundCoordinator>();
    if (!TestNotNull(TEXT("서버 조정자"), Coordinator)) return false;
    const FVector Origin(0.f, 0.f, 100.f);
    const auto Spawn = [&](const FVector& Position, bool bEnemy)
    {
        FActorSpawnParameters Args;
        Args.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AUnitBase* Unit = World->SpawnActor<AUnitBase>(Position, FRotator::ZeroRotator, Args);
        Unit->SetTeam(bEnemy ? ETeam::Enemy : ETeam::Player);
        UAbilitySystemComponent* ASC = Unit->GetAbilitySystemComponent();
        ASC->InitAbilityActorInfo(Unit, Unit);
        ASC->AddAttributeSetSubobject(Unit->GetAttributeSet());
        Unit->GetAttributeSet()->InitMaxHP(100.f);
        Unit->GetAttributeSet()->InitHP(100.f);
        FCombatRoundUnitView& Entry = Coordinator->View.Units.AddDefaulted_GetRef();
        Entry.UnitId = Coordinator->View.Units.Num();
        Entry.Unit = Unit;
        Entry.HP = 100.f;
        Entry.bEnemy = bEnemy;
        Coordinator->Actions.AddDefaulted_GetRef().OriginalLocation = Position;
        Coordinator->Passives.AddDefaulted();
        return Unit;
    };
    AUnitBase* Hero = Spawn(Origin, false);
    AUnitBase* Enemy = Spawn(Origin + FVector(300.f, 0.f, 0.f), true);
    CombatItemPassives::FState& State = Coordinator->Passives[0];
    const auto Equip = [&](FName Id)
    {
        const FRunItemDefinition* Boots = Catalog.FindByPredicate([Id](const FRunItemDefinition& Item) { return Item.ItemId == Id; });
        if (!Boots) return false;
        State = CombatItemPassives::FState();
        State.LastPosition = Origin;
        State.Equip(Boots->Tags);
        Hero->SetActorLocation(Origin);
        return State.Motion.IsValid();
    };
    const auto Advance = [&](int32 Steps)
    {
        for (int32 Step = 0; Step < Steps; ++Step)
        {
            Coordinator->SimulationTime += 0.01;
            Coordinator->UpdateEquipment(0, 0.01f);
        }
    };
    if (!TestTrue(TEXT("구르기 신발 실데이터 로드"), Equip(TEXT("Common_Feet_Roll")))) return false;
    TestFalse(TEXT("근접 공격 전에는 구르지 않음"), Coordinator->TryEquipmentMove(0, nullptr));
    State.bAfterMelee = true;
    State.LastTarget = 2;
    State.Tags.AddTag(RunItemAiTags::MoveHoldPosition);
    TestFalse(TEXT("자리 고수 전술은 불필요한 구르기 억제"), Coordinator->TryEquipmentMove(0, nullptr));
    State.Tags.RemoveTag(RunItemAiTags::MoveHoldPosition);
    TestTrue(TEXT("근접 공격 후 구르기 시작"), Coordinator->TryEquipmentMove(0, nullptr));
    TestTrue(TEXT("구르기는 즉시 이동하지 않음"), Hero->GetActorLocation().Equals(Origin) && State.bMoving);
    Advance(37);
    TestTrue(TEXT("구르기는 공격한 대상 반대편 2.5m에 정지"), !State.bMoving && Hero->GetActorLocation().Equals(Origin - FVector(250.f, 0.f, 0.f), 2.f));

    if (!TestTrue(TEXT("옆걸음 신발 실데이터 로드"), Equip(TEXT("Common_Feet_Sidestep")))) return false;
    const auto SpawnShot = [&](bool bHoming)
    {
        ACombatRoundProjectile* Shot = World->SpawnActor<ACombatRoundProjectile>(Enemy->GetActorLocation(), FRotator::ZeroRotator);
        Shot->SetAllowedTargets({Hero});
        Shot->InitializeProjectile(Enemy, Hero, Origin, 800.f, 5.f, 10.f, 2.f, bHoming, true);
        Coordinator->Projectiles.Add(Shot);
        return Shot;
    };
    SpawnShot(true);
    TestFalse(TEXT("유도탄에는 옆걸음 미발동"), Coordinator->TryEquipmentMove(0, nullptr));
    ACombatRoundProjectile* Shot = SpawnShot(false);
    TestTrue(TEXT("곧 맞을 직선 투사체에 옆걸음 발동"), Coordinator->TryEquipmentMove(0, nullptr));
    for (int32 Step = 0; Step < 42; ++Step)
    {
        if (IsValid(Shot) && !Shot->HasResolved()) Shot->AdvanceProjectile(0.01f);
        Advance(1);
    }
    TestTrue(TEXT("실제 탄도에서 이탈 후 시전자를 반격 대상으로 기록"), FMath::Abs(Hero->GetActorLocation().Y) >= 178.f
        && State.EvadedCasterId == 2
        && State.bEvadedProjectile);

    if (!TestTrue(TEXT("점멸 신발 실데이터 로드"), Equip(TEXT("Common_Feet_Blink")))) return false;
    FCombatRoundSkill Area;
    Area.Kind = ECombatRoundSkillKind::GroundAttack;
    Area.TargetRule = ESkillTargetRule::EnemyUnit;
    Area.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Damage);
    Area.bUseEffectCollision = true;
    Area.bEffectSphere = true;
    Area.bTargetOnly = false;
    Area.EffectHalfExtent = FVector(150.f);
    Area.EffectOffset = FVector::ZeroVector;
    Area.EffectHitDelaySeconds = 0.5f;
    ACombatSkillEffectActor* Effect = World->SpawnActor<ACombatSkillEffectActor>();
    Effect->InitializeEffect(Enemy, Hero, Origin, Area, Coordinator->View.Units);
    Coordinator->ActiveEffects.Add(Effect);
    TestFalse(TEXT("0.35초보다 이른 예고에 점멸 보존"), Coordinator->TryEquipmentMove(0, nullptr));
    Effect->AdvanceEffect(0.2f);
    TestTrue(TEXT("예고된 범위 밖으로 즉시 점멸"), Coordinator->TryEquipmentMove(0, nullptr)
        && !State.bMoving
        && FVector::Dist2D(Origin, Hero->GetActorLocation()) > 300.f);

    // Exercise actual catalog IDs through the same hit and movement callbacks used by auto battle.
    // 자동 전투와 같은 적중·이동 경로에 실제 카탈로그 ID를 전달합니다.
    const auto Wear = [&](FName Id)
    {
        const FRunItemDefinition* Gear = Catalog.FindByPredicate([Id](const FRunItemDefinition& Item) { return Item.ItemId == Id; });
        if (!Gear) return false;
        State = CombatItemPassives::FState();
        State.Equip(Gear->Tags);
        return true;
    };
    if (!TestTrue(TEXT("염호 특산품 로드"), Wear(TEXT("Local_SaltLake")))) return false;
    TestTrue(TEXT("보호막 제거는 다른 대상에게 독립적으로 발동"), State.UseOnTarget("StripWard", 2, 1.0) && State.UseOnTarget("StripWard", 3, 1.0));
    TestFalse(TEXT("같은 대상에게 4초 안에 재발동 불가"), State.UseOnTarget("StripWard", 2, 4.9));
    TestTrue(TEXT("대상별 4초 후 다시 사용 가능"), State.UseOnTarget("StripWard", 2, 5.0));
    if (!TestTrue(TEXT("회복 후 주문 할인 장비 로드"), Wear(TEXT("Common_Acc_Alms")))) return false;
    FCombatRoundSkill Heal;
    Heal.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Heal);
    Coordinator->RememberEquipmentHit(0, 0, Heal, 94.f, false);
    FCombatRoundSkill Spell;
    Spell.MPCost = 3;
    Spell.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Magic);
    TestEqual(TEXT("실제 회복이 10보다 작으면 원래 MP 유지"), State.SpellCost(Spell), 3);
    Coordinator->RememberEquipmentHit(0, 0, Heal, 96.f, false);
    TestEqual(TEXT("같은 시전의 회복량을 합산하고 MP 2 할인"), State.SpellCost(Spell), 1);
    if (!TestTrue(TEXT("이탈 후 추가 피해 장비 로드"), Wear(TEXT("Common_Acc_Distance")))) return false;
    Hero->SetActorLocation(Origin);
    State.Contacts.Add(2, 1);
    Coordinator->RememberEquipmentHit(0, 1, Area, 100.f, true);
    Coordinator->TrackEquipmentMovement(0, Origin, Origin - FVector(201.f, 0.f, 0.f));
    State.Contacts.Reset();
    Area.Power = 20.f;
    Coordinator->ModifyEquipmentHit(0, 1, Area, false);
    TestEqual(TEXT("직접 2m 이탈 시 다음 공격 첫 타 25% 증가"), Area.Power, 25.f);
    Coordinator->ModifyEquipmentHit(0, 1, Area, false);
    TestEqual(TEXT("이탈 보너스는 한 번만 적용"), Area.Power, 25.f);
    return true;
}

#endif
