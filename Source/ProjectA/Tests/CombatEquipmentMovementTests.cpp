#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatRoundProjectile.h"
#include "Combat/Round/CombatSkillEffectActor.h"
#include "Tests/ProjectATestWorld.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunItemAiRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunWeaponActives.h"
#include "Grid/Combat/CombatGridManager.h"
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
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("이동 판정용 월드"), World.Get())) return false;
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
    // Exercise the completed cast, not individual hits or projectiles from that cast.
    // 시전 중의 개별 타격이나 투사체가 아니라 시전 완료를 기준으로 검사합니다.
    {
        TGuardValue<bool> AutoBattle(Coordinator->bAutoBattle, true);
        TGuardValue<double> Clock(Coordinator->SimulationTime, 0.0);
        FCombatRoundUnitView& Wearer = Coordinator->View.Units[0];
        TGuardValue<int32> Victim(Wearer.Command.TargetUnitId, 2);
        FCombatRoundSkill Melee, Shot, Support;
        Melee.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Melee);
        Shot.Kind = ECombatRoundSkillKind::Projectile;
        Support = Shot;
        Support.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Heal);
        const auto Cast = [&](const FCombatRoundSkill& Skill)
        {
            CombatItemPassives::BeginCast(State, Wearer, Skill, Coordinator->SimulationTime);
            TestFalse(TEXT("시전 도중에는 이전 공격의 이동을 반복하지 않음"), Coordinator->TryEquipmentMove(0, nullptr));
            CombatItemPassives::FinishCast(State, Wearer, Skill, Coordinator->SimulationTime);
        };
        const auto CheckStep = [&](FName Id, const FCombatRoundSkill& Attack, bool bRetreat = false)
        {
            const FString Label = Id.ToString();
            if (!TestTrue(Label + TEXT(" 이동기 등록"), Equip(Id))) return;
            TestEqual(Label + TEXT(" 전투당 이동 횟수 제한 없음"), RunItemPassives::Find(State.Motion)->Limit, 0);
            Enemy->SetActorLocation(Origin + FVector(bRetreat ? 200.f : 160.f, 0.f, 0.f));
            Cast(Support);
            TestFalse(Label + TEXT(" 지원 투사체로 공격 후 이동 불가"), Coordinator->TryEquipmentMove(0, nullptr));
            Cast(Attack);
            if (!TestTrue(Label + TEXT(" 공격 후 이동 시작"), Coordinator->TryEquipmentMove(0, nullptr))) return;
            const FVector Goal = State.Destination;
            Advance(45);
            TestTrue(Label + TEXT(" 검사한 경로 끝에서 정지"), !State.bMoving && Hero->GetActorLocation().Equals(Goal, 0.5f));
            if (bRetreat) TestTrue(Label + TEXT(" 2m 경계에서 적 반대쪽으로 후퇴"), Goal.X < Origin.X && Goal.Y == Origin.Y);
            else TestTrue(Label + TEXT(" 적과 간격을 유지하며 측면 이동"), FMath::IsNearlyEqual(FVector::Dist2D(Goal, Enemy->GetActorLocation()), 160.0, 0.01) && FMath::Abs(Goal.Y) > 50.f);
            TestEqual(Label + TEXT(" 회피 점수 보존"), State.EvadePoints, 2);
            TestEqual(Label + TEXT(" 도보 보상 제외"), State.WalkTotal, 0.f);
            Coordinator->SimulationTime += 3.0;
            TestFalse(Label + TEXT(" 재사용 시간이 지나도 같은 시전에서는 한 번만 이동"), Coordinator->TryEquipmentMove(0, nullptr));
        };
        CheckStep("Armor_Feet_White_Agi", Melee);
        CheckStep("Armor_Feet_White_HP", Shot, true);
        CheckStep("Common_Feet_Guard", Melee);
        CheckStep("Common_Feet_Str", Melee);
        CheckStep("Common_Feet_Int", Shot);
        CheckStep("Common_Feet_Road", Shot);
        CheckStep("Common_Feet_Rush", Melee);
        CheckStep("Common_Feet_Sprint", Melee, true);
        CheckStep("Common_Feet_Stride", Melee);
        CheckStep("Common_Feet_Scout", Shot);
        CheckStep("Armor_Feet_Blue_AgiInt", Shot);
        CheckStep("Armor_Feet_Blue_Swift", Melee);
        CheckStep("Common_Feet_Bow", Shot, true);
        CheckStep("Common_Feet_Pivot", Melee);
        Enemy->SetActorLocation(Origin + FVector(300.f, 0.f, 0.f));
        if (!Equip("Common_Feet_Int")) return false;
        Cast(Melee);
        TestFalse(TEXT("서고 실내화는 근접 공격에 미발동"), Coordinator->TryEquipmentMove(0, nullptr));
        Cast(Shot);
        TGuardValue<ECombatRoundActionPhase> Finished(Wearer.ActionPhase, ECombatRoundActionPhase::Complete);
        Coordinator->Actions[0].PendingSkillImpacts = 1;
        Coordinator->TryStartAutoAction(0);
        TestFalse(TEXT("투사체 판정 중에는 이동 대기"), State.bMoving);
        Coordinator->Actions[0].PendingSkillImpacts = 0;
        Coordinator->TryStartAutoAction(0);
        TestTrue(TEXT("마지막 투사체 판정 뒤 자동 이동"), State.bMoving);
        const double ReadyAt = Coordinator->SimulationTime + 2.0;
        Advance(25);
        Cast(Shot);
        TestFalse(TEXT("이후 사격도 재사용 시간 안에는 이동 불가"), Coordinator->TryEquipmentMove(0, nullptr));
        Coordinator->SimulationTime = ReadyAt;
        TestTrue(TEXT("다음 공격 전 충전 대기 중 두 번째 이동"), Coordinator->TryEquipmentMove(0, nullptr));
        Advance(25);
        for (int32 Step = 1; Step <= 30; ++Step)
        {
            Coordinator->SimulationTime = ReadyAt + 2.0 * Step;
            Cast(Shot);
            const FVector Before = Hero->GetActorLocation();
            if (!TestTrue(TEXT("장기전에도 재사용 시간마다 사격 후 이동"), Coordinator->TryEquipmentMove(0, nullptr))) return false;
            Advance(25);
            TestTrue(TEXT("반복 기동도 매번 1m 원호 이동"), FVector::Dist2D(Before, Hero->GetActorLocation()) > 99.0);
        }
        TestEqual(TEXT("장기전에도 회피 점수 보존"), State.EvadePoints, 2);
    }
    if (!TestTrue(TEXT("구르기 신발 실데이터 로드"), Equip(TEXT("Common_Feet_Roll")))) return false;
    TestFalse(TEXT("근접 공격 전에는 구르지 않음"), Coordinator->TryEquipmentMove(0, nullptr));
    Coordinator->bAutoBattle = true;
    State.bAfterMelee = true;
    State.LastTarget = 2;
    State.Tags.AddTag(RunItemAiTags::MoveHoldPosition);
    TestFalse(TEXT("자리 고수 전술은 불필요한 구르기 억제"), Coordinator->TryEquipmentMove(0, nullptr));
    State.Tags.RemoveTag(RunItemAiTags::MoveHoldPosition);
    TestTrue(TEXT("근접 공격 후 구르기 시작"), Coordinator->TryEquipmentMove(0, nullptr));
    TestTrue(TEXT("구르기는 즉시 이동하지 않음"), Hero->GetActorLocation().Equals(Origin) && State.bMoving);
    Advance(37);
    TestTrue(TEXT("구르기는 공격한 대상 반대편 2.5m에 정지"), !State.bMoving && Hero->GetActorLocation().Equals(Origin - FVector(250.f, 0.f, 0.f), 2.f));

    TestEqual(TEXT("구르기는 첫 도보 접근을 시작하지 않음"), State.WalkStart, -1.0);
    TestEqual(TEXT("구르기는 이번 접근 거리에서 제외"), State.Walked, 0.f);
    TestEqual(TEXT("구르기는 누적 도보 보상에서 제외"), State.Distance, 0.f);
    TestEqual(TEXT("구르기는 정지 후 재발동 거리에서 제외"), State.WalkTotal, 0.f);
    TestTrue(TEXT("구르기도 이동 시각은 갱신"), Coordinator->View.Units[0].LastMovementSeconds > 0.f);
    Coordinator->MoveUnitToward(0, Origin, 100.f, 0.5f);
    TestTrue(TEXT("구르기 뒤 실제 도보만 누적"), State.Walked > 0.f
        && State.WalkTotal == State.Walked
        && State.Distance == State.Walked
        && State.WalkStart == Coordinator->SimulationTime);
    Coordinator->bAutoBattle = false;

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
    ACombatRoundProjectile* Late = SpawnShot(false);
    Late->SetActorLocation(Origin + FVector(50.f, 0.f, 0.f));
    TestFalse(TEXT("지금 출발해도 맞을 투사체에는 옆걸음 보존"), Coordinator->TryEquipmentMove(0, nullptr));
    TestEqual(TEXT("늦은 투사체 회피 점수 보존"), State.EvadePoints, 2);
    ACombatRoundProjectile* Shot = SpawnShot(false);
    TestTrue(TEXT("피할 수 있는 다음 직선 투사체에 옆걸음 발동"), Coordinator->TryEquipmentMove(0, nullptr));
    Late->Destroy();
    for (int32 Step = 0; Step < 42; ++Step)
    {
        if (IsValid(Shot) && !Shot->HasResolved()) Shot->AdvanceProjectile(0.01f);
        Advance(1);
    }
    TestTrue(TEXT("실제 탄도에서 이탈 후 시전자를 반격 대상으로 기록"), FMath::Abs(Hero->GetActorLocation().Y) >= 178.f
        && State.EvadedCasterId == 2
        && State.bEvadedProjectile);

    if (!Equip(TEXT("Common_Feet_Sidestep"))) return false;
    Shot = SpawnShot(false);
    Shot->SharedCast = MakeShared<FCombatProjectileCast>();
    ACombatRoundProjectile* Sibling = SpawnShot(true);
    Sibling->SharedCast = Shot->SharedCast;
    TestTrue(TEXT("동시 발사된 직선 탄에 반응"), Coordinator->TryEquipmentMove(0, nullptr));
    Advance(45);
    TestEqual(TEXT("예상 피격 시각이 지나도 판정 전 보상 없음"), State.EvadedCasterId, INDEX_NONE);
    Shot->AdvanceProjectile(0.5f);
    Advance(1);
    TestEqual(TEXT("먼저 지나간 탄만으로 반격 불가"), State.EvadedCasterId, INDEX_NONE);
    Sibling->AdvanceProjectile(0.6f);
    Advance(1);
    TestTrue(TEXT("같은 시전의 나머지 탄에 실제 피격"), Sibling->SharedCast->Hits.Contains(Hero));
    TestTrue(TEXT("다른 탄에 맞으면 반격 없이 대기 종료"), State.PendingEvades.IsEmpty() && State.EvadedCasterId == INDEX_NONE);
    TSharedPtr<FCombatProjectileCast> Blast = MakeShared<FCombatProjectileCast>();
    State.PendingEvades.Add(Blast, 2);
    Blast->SplashHits.Add(Hero);
    Advance(1);
    TestTrue(TEXT("직격을 피해도 같은 시전의 폭발 피격 시 반격 제외"), State.PendingEvades.IsEmpty() && State.EvadedCasterId == INDEX_NONE);
    TestTrue(TEXT("폭발만 맞으면 다음 탄의 직접 충돌 대상 유지"), Blast->Hits.IsEmpty());

    if (!Equip(TEXT("Common_Feet_Sidestep"))) return false;
    AUnitBase* Blocker = World->SpawnActor<AUnitBase>(Origin + FVector(160.f, 0.f, 0.f), FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("가로막는 아군"), Blocker)) return false;
    Blocker->SetTeam(ETeam::Player);
    Blocker->GetAbilitySystemComponent()->InitAbilityActorInfo(Blocker, Blocker);
    Blocker->GetAbilitySystemComponent()->AddAttributeSetSubobject(Blocker->GetAttributeSet());
    Blocker->GetAttributeSet()->InitMaxHP(100.f);
    Blocker->GetAttributeSet()->InitHP(100.f);
    Shot = World->SpawnActor<ACombatRoundProjectile>(Enemy->GetActorLocation(), FRotator::ZeroRotator);
    Shot->SetAllowedTargets({Hero, Blocker});
    Shot->InitializeProjectile(Enemy, Hero, Origin, 800.f, 5.f, 10.f, 2.f, false, false);
    Coordinator->Projectiles.Add(Shot);
    TestTrue(TEXT("직선 탄 회피 시작 후 아군이 가로막음"), Coordinator->TryEquipmentMove(0, nullptr));
    Advance(25);
    Shot->AdvanceProjectile(0.5f);
    Advance(20);
    TestTrue(TEXT("원래 자리 전에 다른 유닛에게 막힌 탄은 반격 제외"), Shot->SharedCast
        && Shot->SharedCast->Hits.Contains(Blocker)
        && State.EvadedCasterId == INDEX_NONE);
    Blocker->Destroy();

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
    Effect->Destroy();
    Advance(40);
    TestEqual(TEXT("발동 전에 취소된 범위 공격은 반격 제외"), State.EvadedCasterId, INDEX_NONE);
    if (!Equip(TEXT("Common_Feet_Blink"))) return false;
    Effect = World->SpawnActor<ACombatSkillEffectActor>();
    Effect->InitializeEffect(Enemy, Hero, Origin, Area, Coordinator->View.Units);
    Coordinator->ActiveEffects.Add(Effect);
    Effect->AdvanceEffect(0.2f);
    TestTrue(TEXT("실제 발동할 범위 공격에 점멸"), Coordinator->TryEquipmentMove(0, nullptr));
    Effect->AdvanceEffect(1.f);
    TestTrue(TEXT("범위 판정 종료 후에만 반격"), State.EvadedCasterId == 2 && !State.bEvadedProjectile);

    if (!Equip(TEXT("Common_Feet_Thread"))) return false;
    Effect = World->SpawnActor<ACombatSkillEffectActor>();
    Effect->InitializeEffect(Enemy, Hero, Origin + FVector(100.f, 0.f, 0.f), Area, Coordinator->View.Units);
    Coordinator->ActiveEffects.Add(Effect);
    TestFalse(TEXT("빈 공간 없는 원형 공격에는 파고들기 보존"), Coordinator->TryEquipmentMove(0, nullptr));
    Effect->Destroy();
    if (!Equip(TEXT("Common_Feet_Gale"))) return false;
    FCombatRoundSkill Beam = Area;
    Beam.bEffectSphere = false;
    Beam.EffectHalfExtent = FVector(300.f, 70.f, 100.f);
    Effect = World->SpawnActor<ACombatSkillEffectActor>();
    Effect->InitializeEffect(Enemy, Hero, Origin, Beam, Coordinator->View.Units);
    Coordinator->ActiveEffects.Add(Effect);
    Effect->AdvanceEffect(0.45f);
    TestFalse(TEXT("착지점만 안전하고 피격 순간에는 닿는 질주 거절"), Coordinator->TryEquipmentMove(0, nullptr));
    TestEqual(TEXT("피하지 못할 예고는 회피 점수를 쓰지 않음"), State.EvadePoints, 2);
    Effect->Destroy();
    Effect = World->SpawnActor<ACombatSkillEffectActor>();
    Effect->InitializeEffect(Enemy, Hero, Origin, Beam, Coordinator->View.Units);
    Coordinator->ActiveEffects.Add(Effect);
    TestTrue(TEXT("0.5초 남은 직선 예고에서는 질주 가능"), Coordinator->TryEquipmentMove(0, nullptr));
    TestEqual(TEXT("안전한 질주에만 1점 사용"), State.EvadePoints, 1);
    Effect->Destroy();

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
    if (!TestTrue(TEXT("반격 투구 로드"), Wear(TEXT("Common_Head_Duel")))) return false;
    FGameplayTagContainer Shoes;
    RunItemPassives::AppendTags("Local_Bamboo", Shoes);
    State.Equip(Shoes);
    CombatItemPassives::FState& Foe = Coordinator->Passives[1];
    FCombatRoundUnitView& PlayerView = Coordinator->View.Units[0];
    FCombatRoundUnitView& EnemyView = Coordinator->View.Units[1];
    FCombatRoundSkill Strike;
    Strike.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Melee);
    CombatItemPassives::AfterHit(Foe, State, EnemyView, PlayerView, Strike, 1.0, PlayerView.HP, 0.f);
    TestEqual(TEXT("피격만으로 반격 투구가 발동하지 않음"), State.SpeedScale(1.0), 1.25f);
    CombatItemPassives::AfterHit(State, Foe, PlayerView, EnemyView, Strike, 2.0, EnemyView.HP, 0.f);
    TestEqual(TEXT("피격 가속과 반격 가속 동시 적용 시 상한 유지"), State.SpeedScale(2.0), 1.5f);
    TestEqual(TEXT("피격 가속부터 만료되고 신발의 기본 속도와 반격 가속 유지"), State.SpeedScale(4.0), 1.38f);
    TestEqual(TEXT("반격 가속까지 만료"), State.SpeedScale(6.0), 1.08f);
    if (!TestTrue(TEXT("혜성의 궤적 로드"), Wear(TEXT("Common_Feet_Pursuit")))) return false;
    State.Walked = 600.f;
    Strike.Power = 10.f;
    CombatItemPassives::AdjustHit(State, Foe, PlayerView, EnemyView, Strike, 7.0, true);
    TestEqual(TEXT("6m 접근해도 첫 근접 타격 추가 피해는 최대 30"), Strike.Power, 40.f);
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
    Coordinator->bAutoBattle = true;
    {
        TGuardValue<double> MovementTime(Coordinator->SimulationTime, 10.0);
        const FVector EnemyStart = Origin + FVector(300.f, 0.f, 0.f);
        Enemy->SetActorLocation(EnemyStart);
        const auto StartDistance = [&]()
        {
            State.Contacts.Add(EnemyView.UnitId, 1);
            Coordinator->RememberEquipmentHit(0, 1, Area, 100.f, true);
            State.Contacts.Reset();
        };
        StartDistance();
        Coordinator->SimulationTime = 13.99;
        const FVector ShortStep = Origin - FVector(199.f, 0.f, 0.f);
        Coordinator->TrackEquipmentMovement(0, Origin, ShortStep);
        TestFalse(TEXT("2m를 못 채우면 이탈 보너스 없음"), State.Extra.bDistancePrimed);
        Coordinator->SimulationTime = 14.0;
        Coordinator->TrackEquipmentMovement(0, ShortStep, Origin - FVector(200.f, 0.f, 0.f));
        Area.Power = 20.f;
        Coordinator->ModifyEquipmentHit(0, 1, Area, false);
        TestEqual(TEXT("4초 경계에 2m 이탈 시 다음 공격 첫 타 25% 증가"), Area.Power, 25.f);
        Coordinator->ModifyEquipmentHit(0, 1, Area, false);
        TestEqual(TEXT("이탈 보너스는 한 번만 적용"), Area.Power, 25.f);
        StartDistance();
        Coordinator->SimulationTime = 18.01;
        Coordinator->TrackEquipmentMovement(0, Origin, Origin - FVector(201.f, 0.f, 0.f));
        Area.Power = 20.f;
        Coordinator->ModifyEquipmentHit(0, 1, Area, false);
        TestEqual(TEXT("4초를 넘겨 벌린 거리는 추가 피해 없음"), Area.Power, 20.f);

        // Measure actual walking distance for half a second on either side of the slow's expiry.
        // 감속 종료 전과 종료 시점에 각각 0.5초 동안 실제 걸은 거리를 비교합니다.
        if (!TestTrue(TEXT("거미줄 감속 장비 로드"), Wear(TEXT("Local_Spider")))) return false;
        Coordinator->SimulationTime = 20.0;
        Enemy->SetActorLocation(Origin + FVector(299.f, 0.f, 0.f));
        Coordinator->RememberEquipmentHit(0, 1, Area, 100.f, true);
        TestEqual(TEXT("3m 미만 직격은 감속 기회를 쓰지 않음"), Foe.Extra.SlowedUntil, 0.0);
        Enemy->SetActorLocation(EnemyStart);
        Coordinator->RememberEquipmentHit(0, 1, Area, 100.f, true);
        const auto Walk = [&](double Now)
        {
            Coordinator->SimulationTime = Now;
            const FVector Start = Enemy->GetActorLocation();
            Coordinator->MoveUnitToward(1, Start + FVector(300.f, 0.f, 0.f), 100.f, 0.5f);
            return FVector::Dist2D(Start, Enemy->GetActorLocation());
        };
        TestEqual(TEXT("3m 직격 후 이동 속도 40% 감소"), Walk(21.5), 30.0, 0.01);
        TestEqual(TEXT("2초 감속이 끝나는 순간 원래 속도 회복"), Walk(22.0), 50.0, 0.01);
        Coordinator->RememberEquipmentHit(0, 1, Area, 100.f, true);
        TestEqual(TEXT("같은 대상에게 재적중해도 감속 재발동 없음"), Walk(22.5), 50.0, 0.01);
        Enemy->SetActorLocation(EnemyStart);
        Enemy->SetRoundMovementVelocity(FVector::ZeroVector);
        Foe = CombatItemPassives::FState();
        Area.Power = 25.f;
    }
    for (const bool bHit : {true, false})
    {
        if (!TestTrue(TEXT("빗나감 보상 장비 로드"), Wear(TEXT("Trade_MagicSchool")))) return false;
        auto& Action = Coordinator->Actions[0];
        Action.PreparedVariant = Area;
        Action.PendingSkillImpacts = 2;
        Coordinator->FinishAction(0, false, FText::GetEmpty());
        TestEqual(TEXT("후딜이 끝나도 비행 중이면 미적중 보상 없음"), State.NextDamage, 0.f);
        Action.PendingSkillImpacts = 1;
        Coordinator->ResolvePendingAttackHits(0);
        TestEqual(TEXT("마지막 판정까지 대기"), State.NextDamage, 0.f);
        if (bHit) State.Contacts.Add(2, 1);
        Action.PendingSkillImpacts = 0;
        Coordinator->ResolvePendingAttackHits(0);
        Coordinator->ResolvePendingAttackHits(0);
        TestEqual(TEXT("전부 빗나간 경우만 다음 공격 강화"), State.NextDamage, bHit ? 0.f : 20.f);
        TestEqual(TEXT("적중한 시전을 한 번만 집계"), State.SuccessfulCasts, bHit ? 1 : 0);
    }
    // The cloak answers only the first stun, beside a shoe that keeps its own action.
    // 망토는 첫 스턴에만 반응하며 함께 신은 신발의 동작은 그대로 남습니다.
    const FVector EnemyHome = Enemy->GetActorLocation();
    const auto Doze = [&]()
    {
        const FRunItemDefinition* Cloak = Catalog.FindByPredicate([](const FRunItemDefinition& Item) { return Item.ItemId == TEXT("Common_Acc_Dream"); });
        if (!Cloak || !Equip(TEXT("Common_Feet_Roll"))) return false;
        State.Equip(Cloak->Tags);
        State.LastAttackTarget = 2;
        Enemy->SetActorLocation(Origin + FVector(300.f, 0.f, 0.f));
        Coordinator->ActionBlockedUntil.Init(0.0, Coordinator->View.Units.Num());
        return State.Has("Sleepwalk");
    };
    const auto Stun = [&]()
    {
        Coordinator->ActionBlockedUntil[0] = Coordinator->SimulationTime + 0.05;
        Advance(10);
    };
    if (!TestTrue(TEXT("몽유병자의 망토 패시브 장착"), Doze())) return false;
    TestTrue(TEXT("망토는 신발의 동작을 대신하지 않음"), State.Motion == RunItemPassives::Effect("Roll"));
    TestFalse(TEXT("스턴이 없으면 이동하지 않음"), Coordinator->TrySleepwalk(0));
    FCombatRoundSkill StunHit;
    FCombatStatusApplication& StunStatus = StunHit.StatusApplications.AddDefaulted_GetRef();
    StunStatus.Status = ProjectACombatTags::Status_Stunned;
    StunStatus.Value = 1;
    PlayerView.ActionPhase = ECombatRoundActionPhase::Complete;
    Coordinator->ApplyStatusesFromHit(0, StunHit, 1);
    Advance(FMath::RoundToInt(Coordinator->StunSeconds * 100.f) - 1);
    Coordinator->TryStartAutoAction(0);
    TestTrue(TEXT("맞은 스턴이 풀리기 전까지 이동 대기"), !State.bMoving && Hero->GetActorLocation().Equals(Origin));
    Advance(2);
    Coordinator->TryStartAutoAction(0);
    TestTrue(TEXT("첫 스턴이 끝나면 자동 행동이 망토 이동 시작"), State.bMoving && FMath::IsNearlyEqual(State.MoveEnd - Coordinator->SimulationTime, 0.35, 0.00001));
    Advance(34);
    TestTrue(TEXT("0.34초 시점에는 이동 중"), State.bMoving);
    Advance(2);
    TestTrue(TEXT("직전 공격 대상의 반대 방향 2.5m에 정지"), !State.bMoving && Hero->GetActorLocation().Equals(Origin - FVector(250.f, 0.f, 0.f), 2.f));
    TestTrue(TEXT("회피 점수를 쓰지 않고 회피 보상도 없음"), State.EvadePoints == 2 && State.EvadedCasterId == INDEX_NONE && State.PendingEvades.IsEmpty());
    TestEqual(TEXT("망토 이동은 도보 거리에서 제외"), State.Walked, 0.f);
    Stun();
    TestFalse(TEXT("두 번째 스턴에는 이동하지 않음"), Coordinator->TrySleepwalk(0) || State.bMoving);

    if (!TestTrue(TEXT("새 전투의 망토"), Doze())) return false;
    State.LastAttackTarget = INDEX_NONE;
    Stun();
    TestFalse(TEXT("공격한 적이 없으면 제자리에 머묾"), Coordinator->TrySleepwalk(0) || State.bMoving);
    State.LastAttackTarget = 2;
    Stun();
    TestFalse(TEXT("첫 스턴에 쓴 기회는 돌아오지 않음"), Coordinator->TrySleepwalk(0));

    if (!TestTrue(TEXT("자리 고수 검사의 망토"), Doze())) return false;
    State.Tags.AddTag(RunItemAiTags::MoveHoldPosition);
    Stun();
    TestFalse(TEXT("자리 고수 전술이면 이동하지 않음"), Coordinator->TrySleepwalk(0) || State.bMoving);
    State.Tags.RemoveTag(RunItemAiTags::MoveHoldPosition);
    Stun();
    TestFalse(TEXT("자리 고수를 풀어도 첫 스턴 기회는 소진"), Coordinator->TrySleepwalk(0));

    if (!TestTrue(TEXT("고치 검사의 망토"), Doze())) return false;
    Coordinator->TownStates.SetNum(Coordinator->View.Units.Num());
    Coordinator->TownStates[0].SealUntil = Coordinator->SimulationTime + 0.05;
    Stun();
    TestFalse(TEXT("고치에서 나온 것은 스턴 종료가 아님"), Coordinator->TrySleepwalk(0) || State.bMoving);
    Coordinator->TownStates.Reset();
    Coordinator->ActionBlockedUntil.Reset();
    Enemy->SetActorLocation(EnemyHome);

    if (!TestTrue(TEXT("제비꼬리 장화 실데이터"), Equip(TEXT("Common_Feet_Riposte")))) return false;
    FRunEquipmentVisual Sword;
    Sword.SlotTag = URunEquipmentCatalog::GetWeaponSlot(0);
    TSet<FSoftObjectPath> Replaced;
    if (!RunWeaponActives::AppendTags(TEXT("Common_Sword_Point"), Sword.ItemTags)
        || !RunWeaponActives::Append({Sword}, EnemyView, Coordinator->Skills, Replaced, Error)) return TestTrue(Error.ToString(), false);
    const FCombatRoundSkill* Needle = Coordinator->FindSkill(TEXT("Skill.Active.Needle"), EnemyView.UnitId);
    if (!TestNotNull(TEXT("꿰뚫는 찌르기"), Needle)) return false;
    Enemy->SetActorLocation(Origin + FVector(240.f, 0.f, 0.f));
    Enemy->SetActorRotation(FRotator(0.f, 180.f, 0.f));
    EnemyView.Command.SkillId = Needle->SkillId;
    EnemyView.ActionPhase = ECombatRoundActionPhase::Casting;
    EnemyView.ActionTimeScale = 2.f;
    auto& CastAction = Coordinator->Actions[1];
    CastAction.bMontageStarted = true;
    CastAction.PreparedVariant = *Needle;
    const auto Predict = [&](float Remaining)
    {
        const double Elapsed = Needle->WindupSeconds * EnemyView.ActionTimeScale - Remaining;
        CastAction.PhaseStarted = Coordinator->SimulationTime - Elapsed;
        CastAction.MontageStartedAt = Coordinator->MontageClock - Elapsed;
        return Coordinator->TryEquipmentMove(0, nullptr);
    };
    const auto Slash = [&]() -> int32
    {
        ACombatSkillEffectActor* SlashEffect = World->SpawnActor<ACombatSkillEffectActor>();
        if (!SlashEffect) return INDEX_NONE;
        int32 Hits = 0;
        SlashEffect->OnImpact.AddLambda([&](AUnitBase*, AUnitBase* Unit, float) { if (Unit == Hero) ++Hits; });
        for (const auto& Step : CastAction.Backsteps) Coordinator->WatchAreaEvade(SlashEffect, Step.Key, EnemyView.UnitId, Step.Value);
        CastAction.Backsteps.Reset();
        SlashEffect->InitializeEffect(Enemy, Hero, Origin, *Needle, Coordinator->View.Units);
        return Hits;
    };
    TestEqual(TEXT("이동 전 직선 참격 실제 적중"), Slash(), 1);
    TestFalse(TEXT("0.4초 밖의 직선 참격은 대기"), Predict(0.5f));
    TestFalse(TEXT("남은 시간에 벗어날 수 없는 참격은 회피하지 않음"), Predict(0.05f));
    CastAction.PreparedVariant.GetValue().Variant.Shape = FGameplayTag::RequestGameplayTag(TEXT("Skill.Shape.Slash.Fan"));
    CastAction.PreparedVariant.GetValue().Variant.AngleDegrees = 100.f;
    TestFalse(TEXT("시전 중 방향을 추적하는 부채꼴은 제외"), Predict(0.3f));
    CastAction.PreparedVariant = *Needle;
    TestTrue(TEXT("방향이 고정된 직선 참격에서만 회피 1점 사용"), Predict(0.3f) && State.EvadePoints == 1);
    Advance(30);
    TestTrue(TEXT("제비꼬리 장화로 1.6m 후퇴"), Hero->GetActorLocation().Equals(Origin - FVector(160.f, 0.f, 0.f), 2.f));
    TestEqual(TEXT("이동 후 같은 직선 참격 실제 적중 없음"), Slash(), 0);
    TestEqual(TEXT("원래 위치에서 맞을 참격을 피하면 반격 기회 획득"), State.EvadedCasterId, EnemyView.UnitId);
    EnemyView.ActionPhase = ECombatRoundActionPhase::Complete;
    EnemyView.Command = CombatRoundRules::MakeIdleCommand(EnemyView);
    EnemyView.ActionTimeScale = 1.f;
    CastAction.PreparedVariant.Reset();
    CastAction.bMontageStarted = false;
    Enemy->SetActorLocation(EnemyHome);

    if (!TestTrue(TEXT("왕진 구두 로드"), Equip(TEXT("Common_Feet_Salve")))) return false;
    Coordinator->Arena = World->SpawnActor<ACombatArena>();
    Coordinator->Arena->Grid = World->SpawnActor<ACombatGridManager>();
    FCombatRoundSkill& Support = Coordinator->Skills.AddDefaulted_GetRef();
    Support.SkillId = TEXT("Skill.Active.Heal");
    Support.TargetRule = ESkillTargetRule::AllyUnit;
    Support.Approach = ECombatRoundApproach::None;
    Support.HitRange = 800.f;
    Support.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Heal);
    Support.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(Support.SkillId));
    PlayerView.SkillIds = {Support.SkillId};
    PlayerView.ActionPhase = ECombatRoundActionPhase::Complete;
    Coordinator->Actions[0].PreparedVariant.Reset();
    AUnitBase* Patient = Spawn(Origin + FVector(0.f, 1050.f, 0.f), false);
    Patient->GetAttributeSet()->InitHP(30.f);
    Coordinator->View.Units[2].HP = 30.f;
    Coordinator->TryStartAutoAction(0);
    TestFalse(TEXT("한 번의 왕진으로 닿지 않으면 이동하지 않음"), Coordinator->Passives[0].bMoving);
    Patient->SetActorLocation(Origin + FVector(0.f, 950.f, 0.f));
    TestFalse(TEXT("이동 전에는 사거리 밖 시전 불가"), Coordinator->IsValidUnitTarget(1, Support.SkillId, 3));
    Coordinator->Passives[0].Tags.AddTag(RunItemAiTags::MoveHoldPosition);
    Coordinator->TryStartAutoAction(0);
    TestFalse(TEXT("위치 고정 중에는 사거리 밖으로 왕진하지 않음"), Coordinator->Passives[0].bMoving);
    Coordinator->Passives[0].Tags.RemoveTag(RunItemAiTags::MoveHoldPosition);
    Coordinator->TryStartAutoAction(0);
    TestTrue(TEXT("사거리보다 1.5m 먼 부상자에게 자동 접근"), Coordinator->Passives[0].bMoving);
    Advance(40);
    TestEqual(TEXT("부상자의 지원 사거리 경계에서 정지"), FVector::Dist2D(Hero->GetActorLocation(), Patient->GetActorLocation()), 800.0);
    TestTrue(TEXT("접근 후 원래 사거리에서만 지원 가능"), Coordinator->IsValidUnitTarget(1, Support.SkillId, 3));
    TestEqual(TEXT("왕진으로 시전 사거리가 늘어나지 않음"), Support.HitRange, 800.f);
    Patient->SetActorLocation(Origin + FVector(0.f, 1000.f, 0.f));
    TestFalse(TEXT("부상자가 다시 멀어지면 지원 불가"), Coordinator->IsValidUnitTarget(1, Support.SkillId, 3));
    const FRunItemDefinition* Tether = Catalog.FindByPredicate([](const FRunItemDefinition& Item) { return Item.ItemId == TEXT("Common_Feet_Tether"); });
    if (!TestNotNull(TEXT("동행 이동기 실데이터"), Tether)) return false;
    AUnitBase* Near = Spawn(Origin + FVector(-350.f, 0.f, 0.f), false);
    Near->SetTacticSlots(1, INDEX_NONE);
    Patient->SetTacticSlots(2, INDEX_NONE);
    Hero->SetTacticSlots(0, 2);
    Hero->SetActorLocation(Origin);
    Enemy->SetActorLocation(Origin + FVector(500.f, 0.f, 0.f));
    FCombatRoundCommand Proposed;
    Proposed.SkillId = Support.SkillId;
    Proposed.TargetUnitId = 3;
    CombatItemPassives::FState& Follower = Coordinator->Passives[0];
    const auto Follow = [&]()
    {
        Follower = CombatItemPassives::FState();
        Follower.Equip(Tether->Tags);
        Follower.Tags.AddTag(RunItemAiTags::MoveStayNearAlly);
        return Coordinator->TryEquipmentMove(0, &Proposed);
    };
    TestTrue(TEXT("가까운 동료 대신 지정 동료 쪽으로 신발 이동"), Follow() && Follower.Destination.Y > Origin.Y);
    Enemy->SetActorLocation(Origin + FVector(0.f, 150.f, 0.f));
    TestTrue(TEXT("지정 동료까지 경로가 막히면 가까운 동료 쪽으로 이동"), Follow() && Follower.Destination.X < Origin.X);
    FCombatRoundSkill& Bolt = Coordinator->Skills.AddDefaulted_GetRef();
    Bolt.SkillId = TEXT("Skill.Active.Bolt");
    Bolt.Kind = ECombatRoundSkillKind::Projectile;
    Bolt.TargetRule = ESkillTargetRule::EnemyUnit;
    Bolt.Approach = ECombatRoundApproach::None;
    Bolt.HitRange = 800.f;
    Bolt.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Damage);
    Bolt.EffectTags.AddTag(ProjectACombatTags::Skill_Shape_Projectile);
    Proposed.SkillId = Bolt.SkillId;
    Proposed.TargetUnitId = 2;
    Enemy->SetActorLocation(Origin + FVector(795.f, 0.f, 0.f));
    TestFalse(TEXT("동료 합류로 선택한 적이 사거리를 벗어나면 이동 생략"), Follow());
    TestTrue(TEXT("생략한 합류는 이동 횟수를 소비하지 않음"), Follower.Ready(Follower.Motion, Coordinator->SimulationTime) && !Follower.bMoved);
    Near->SetActorLocation(Origin + FVector(300.f, -300.f, 0.f));
    TestTrue(TEXT("표적을 놓치지 않는 차선 동료가 있으면 그쪽으로 합류"), Follow() && Follower.Destination.Y < Origin.Y);

    Follower = CombatItemPassives::FState();
    FGameplayTagContainer Straw;
    RunItemPassives::AppendTags("Armor_Feet_White_Agi", Straw);
    Follower.Equip(Straw);
    FCombatRoundUnitView& Archer = Coordinator->View.Units[0];
    Archer.Command.TargetUnitId = 2;
    CombatItemPassives::BeginCast(Follower, Archer, Bolt, Coordinator->SimulationTime);
    CombatItemPassives::FinishCast(Follower, Archer, Bolt, Coordinator->SimulationTime);
    Near->SetActorLocation(Origin + FVector(0.f, -110.f, 0.f));
    Patient->SetActorLocation(Origin + FVector(0.f, 110.f, 0.f));
    TestFalse(TEXT("양쪽 원호가 막히면 이동 생략"), Coordinator->TryEquipmentMove(0, nullptr));
    TestFalse(TEXT("막힌 원호는 재사용 시간 미적용"), Follower.Cooldowns.Contains(Follower.Motion));
    Patient->SetActorLocation(Origin + FVector(0.f, 500.f, 0.f));
    TestTrue(TEXT("반대쪽 원호가 열리면 그쪽으로 이동"), Coordinator->TryEquipmentMove(0, nullptr) && Follower.Destination.Y > Origin.Y);
    Advance(25);
    TestTrue(TEXT("검사한 반대 방향으로 실제 이동"), Hero->GetActorLocation().Equals(Follower.Destination, 0.5f));
    return true;
}

#endif
