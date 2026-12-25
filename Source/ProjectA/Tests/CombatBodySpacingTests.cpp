#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "Combat/Library/CombatBodySpacing.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Components/CapsuleComponent.h"
#include "GAS/Attribute/AS_Unit.h"
#include "Tests/ProjectATestWorld.h"
#include "Unit/UnitBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatBodySpacingTest, "ProjectA.Combat.Spacing.Geometry", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatBodySpacingTest::RunTest(const FString& Parameters)
{
    using namespace CombatBodySpacing;
    const float Radius = 42.f;
    const TArray<FBody> One{{FVector2D(0.0, 0.0), Radius}};
    TestFalse(TEXT("맞닿은 몸은 겹침이 아님"), Overlaps(FVector2D(84.0, 0.0), Radius, One));
    TestTrue(TEXT("허용치보다 깊으면 겹침"), Overlaps(FVector2D(82.0, 0.0), Radius, One));

    // A free ring keeps the preferred angle, and a taken one yields the nearest angle that still leaves the gap.
    // 빈 고리는 원하는 각도를 그대로 쓰고, 자리가 찬 고리는 간격을 지키는 가장 가까운 각도를 줍니다.
    float Angle = 0.f;
    TestTrue(TEXT("빈 고리"), FindRingAngle(FVector2D::ZeroVector, 105.f, Radius, 0.3f, {}, StandGapCm, Angle) && FMath::IsNearlyEqual(Angle, 0.3f));
    const TArray<FBody> Front{{FVector2D(105.0, 0.0), Radius}};
    TestTrue(TEXT("찬 자리 옆"), FindRingAngle(FVector2D::ZeroVector, 105.f, Radius, 0.1f, Front, StandGapCm, Angle));
    const FVector2D Beside(105.0 * FMath::Cos(Angle), 105.0 * FMath::Sin(Angle));
    TestTrue(TEXT("가까운 쪽 옆자리"), Angle > 0.f && Angle < 1.f);
    TestEqual(TEXT("옆자리는 간격을 유지"), static_cast<float>(FVector2D::Distance(Beside, Front[0].Location)), 2.f * Radius + StandGapCm, 0.1f);
    TArray<FBody> Full;
    for (int32 Slot = 0; Slot < 8; ++Slot) Full.Add({FVector2D(105.0 * FMath::Cos(Slot * UE_PI / 4.0), 105.0 * FMath::Sin(Slot * UE_PI / 4.0)), Radius});
    TestFalse(TEXT("가득 찬 고리"), FindRingAngle(FVector2D::ZeroVector, 105.f, Radius, 0.f, Full, StandGapCm, Angle));
    TestFalse(TEXT("몸이 고리를 덮음"), FindRingAngle(FVector2D::ZeroVector, 40.f, Radius, 0.f, One, StandGapCm, Angle));

    // A plain step loses only the part that closes in; a steering step keeps its length and goes around.
    // 일반 걸음은 파고드는 성분만 잃고, 조향 걸음은 길이를 유지한 채 돌아갑니다.
    int32 Side = 0;
    bool bDeflected = false;
    const double Contact = 2.0 * Radius - ContactSlackCm;
    const FVector2D Start(-Contact, 0.0);
    TestTrue(TEXT("막히지 않은 걸음"), ResolveStep(Start, Radius, FVector2D(-5.0, 0.0), One, false, Side, bDeflected).Equals(FVector2D(-5.0, 0.0)) && !bDeflected);
    TestTrue(TEXT("정면으로 막힌 걸음"), ResolveStep(Start, Radius, FVector2D(5.0, 0.0), One, false, Side, bDeflected).IsNearlyZero() && bDeflected);
    const FVector2D Reached = ResolveStep(FVector2D(-100.0, 0.0), Radius, FVector2D(30.0, 0.0), One, false, Side, bDeflected);
    TestTrue(TEXT("맞닿는 곳까지는 전진"), bDeflected && FMath::IsNearlyEqual(Reached.X, 100.0 - Contact, 0.05) && FMath::IsNearlyZero(Reached.Y));
    const FVector2D Slid = ResolveStep(Start, Radius, FVector2D(4.0, 3.0), One, false, Side, bDeflected);
    TestTrue(TEXT("비스듬한 걸음은 옆으로 미끄러짐"), bDeflected && FMath::IsNearlyZero(Slid.X) && FMath::IsNearlyEqual(Slid.Y, 3.0));
    const FVector2D Around = ResolveStep(Start, Radius, FVector2D(5.0, 0.0), One, true, Side, bDeflected);
    TestTrue(TEXT("조향 걸음은 돌아감"), bDeflected && Side != 0 && FMath::IsNearlyEqual(Around.Size(), 5.0) && FVector2D::Distance(Start + Around, One[0].Location) >= Contact);
    // A steering walker follows a body walking its way and stands for a crossing body that has the way, instead of turning around either.
    // 조향하는 유닛은 같은 방향으로 걷는 몸은 뒤따르고 길을 먼저 쓰는 가로지르는 몸 앞에서는 서 있으며, 어느 쪽도 돌아가지 않습니다.
    Side = 0;
    const TArray<FBody> Ahead{{FVector2D(0.0, 0.0), Radius, FVector2D(300.0, 0.0)}};
    TestTrue(TEXT("같은 방향 몸은 뒤따름"), ResolveStep(Start, Radius, FVector2D(5.0, 0.0), Ahead, true, Side, bDeflected).IsNearlyZero() && bDeflected && Side == 0);
    const TArray<FBody> Flow{{FVector2D(20.0, 80.6), Radius, FVector2D(300.0, 0.0)}, {FVector2D(20.0, -80.6), Radius, FVector2D(300.0, 0.0)}};
    TestTrue(TEXT("같은 방향 두 몸 사이에서 뒤로 걷지 않음"), ResolveStep(FVector2D::ZeroVector, Radius, FVector2D(5.0, 0.0), Flow, true, Side, bDeflected).X >= -0.001 && bDeflected);
    const TArray<FBody> Crossing{{FVector2D(0.0, 0.0), Radius, FVector2D(0.0, 300.0), true}};
    TestTrue(TEXT("길을 먼저 쓰는 몸 앞에서 멈춤"), ResolveStep(Start, Radius, FVector2D(5.0, 0.0), Crossing, true, Side, bDeflected).IsNearlyZero() && bDeflected);
    const TArray<FBody> Yielding{{FVector2D(0.0, 0.0), Radius, FVector2D(0.0, 300.0), false}};
    TestTrue(TEXT("길을 내준 몸은 돌아감"), FMath::IsNearlyEqual(ResolveStep(Start, Radius, FVector2D(5.0, 0.0), Yielding, true, Side, bDeflected).Size(), 5.0));
    // Between two standing bodies the first way around is blocked, which is reported so the caller can pick the turn.
    // 서 있는 두 몸 사이에서는 처음 돌아가는 길이 막히며, 호출자가 회전 방향을 고를 수 있도록 이를 알립니다.
    bool bCornered = false;
    const TArray<FBody> Pocket{{FVector2D(20.0, 80.6), Radius}, {FVector2D(20.0, -80.6), Radius}};
    Side = 0;
    ResolveStep(FVector2D::ZeroVector, Radius, FVector2D(5.0, 0.0), Pocket, true, Side, bDeflected, &bCornered);
    TestTrue(TEXT("두 몸 사이에 몰림"), bCornered);
    Side = 0;
    ResolveStep(Start, Radius, FVector2D(5.0, 0.0), One, true, Side, bDeflected, &bCornered);
    TestFalse(TEXT("몸 하나는 몰림이 아님"), bCornered);
    // Bodies that already overlap may part but not sink deeper.
    // 이미 겹친 몸은 벌어질 수 있지만 더 깊이 겹칠 수는 없습니다.
    const FVector2D Inside(-30.0, 0.0);
    TestTrue(TEXT("겹친 몸에서 벗어남"), ResolveStep(Inside, Radius, FVector2D(-5.0, 0.0), One, false, Side, bDeflected).Equals(FVector2D(-5.0, 0.0)));
    TestTrue(TEXT("겹친 몸으로 더 파고들지 않음"), ResolveStep(Inside, Radius, FVector2D(5.0, 0.0), One, false, Side, bDeflected).IsNearlyZero());

    // A walker crossing a body in its way reaches the far side without ever entering it.
    // 길을 막은 몸을 만난 유닛은 한 번도 파고들지 않고 반대편에 도착합니다.
    FVector2D Walker(-300.0, 0.0);
    const FVector2D Goal(300.0, 0.0);
    double Closest = TNumericLimits<double>::Max();
    int32 Steps = 0;
    Side = 0;
    for (; Steps < 400 && FVector2D::Distance(Walker, Goal) > 5.0; ++Steps)
    {
        Walker += ResolveStep(Walker, Radius, (Goal - Walker).GetSafeNormal() * 5.0, One, true, Side, bDeflected);
        Closest = FMath::Min(Closest, FVector2D::Distance(Walker, One[0].Location));
    }
    TestTrue(TEXT("몸을 돌아 도착"), Steps < 400 && Closest >= Contact - 0.01);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatSurroundTest, "ProjectA.Combat.Spacing.MeleeSurround", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatSurroundTest::RunTest(const FString& Parameters)
{
    const float Radius = 42.f;
    const FVector Origin(0.f, 0.f, 100.f);
    for (int32 Case = 0; Case < 4; ++Case)
    {
        const FString Context = Case == 0 ? TEXT("둘러싸기") : Case == 1 ? TEXT("자리 대기") : Case == 2 ? TEXT("겹침 해소") : TEXT("넉백 차단");
        ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
        if (!TestNotNull(Context + TEXT(" 월드"), World.Get())) return false;
        ACombatRoundCoordinator* Coordinator = World->SpawnActor<ACombatRoundCoordinator>();
        if (!TestNotNull(Context + TEXT(" 조정자"), Coordinator)) return false;
        Coordinator->bAutoBattle = true;
        Coordinator->View.Phase = ECombatRoundPhase::Resolving;
        const auto Spawn = [&](const FVector& Position, bool bEnemy) -> AUnitBase*
        {
            FActorSpawnParameters Args;
            Args.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            AUnitBase* Unit = World->SpawnActor<AUnitBase>(Position, FRotator::ZeroRotator, Args);
            if (!Unit) return nullptr;
            Unit->SetTeam(bEnemy ? ETeam::Enemy : ETeam::Player);
            Unit->GetCapsuleComponent()->SetCapsuleSize(Radius, 88.f);
            Unit->GetCapsuleComponent()->SetCollisionObjectType(ECC_Pawn);
            Unit->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Unit->GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Ignore);
            UAbilitySystemComponent* ASC = Unit->GetAbilitySystemComponent();
            ASC->InitAbilityActorInfo(Unit, Unit);
            ASC->AddAttributeSetSubobject(Unit->GetAttributeSet());
            Unit->GetAttributeSet()->InitMaxHP(100.f);
            Unit->GetAttributeSet()->InitHP(100.f);
            FCombatRoundUnitView& Entry = Coordinator->View.Units.AddDefaulted_GetRef();
            Entry.UnitId = Coordinator->View.Units.Num();
            Entry.Unit = Unit;
            Entry.HP = 100.f;
            Entry.Speed = 20.f;
            Entry.bEnemy = bEnemy;
            Entry.ActionPhase = ECombatRoundActionPhase::Complete;
            Unit->UnitIndex = Entry.UnitId;
            Coordinator->Actions.AddDefaulted_GetRef().OriginalLocation = Position;
            return Unit;
        };
        // Deepest overlap among living units, in cm; zero or less means every body is apart.
        // 생존 유닛 사이의 가장 깊은 겹침(cm)이며 0 이하면 모든 몸이 떨어져 있습니다.
        const auto DeepestOverlap = [&]()
        {
            double Deepest = -TNumericLimits<double>::Max();
            const TArray<FCombatRoundUnitView>& Units = Coordinator->View.Units;
            for (int32 First = 0; First < Units.Num(); ++First)
            {
                for (int32 Second = First + 1; Second < Units.Num(); ++Second) Deepest = FMath::Max(Deepest, 2.0 * Radius - FVector::Dist2D(Units[First].Unit->GetActorLocation(), Units[Second].Unit->GetActorLocation()));
            }
            return Deepest;
        };
        const auto Step = [&]()
        {
            Coordinator->SimulationTime += 0.01;
            Coordinator->MontageClock += 0.01;
            Coordinator->AdvanceKnockbacks(0.01f);
            for (int32 Index = 0; Index < Coordinator->View.Units.Num(); ++Index) Coordinator->AdvanceAction(Index, 0.01f);
            Coordinator->SeparateBodies(0.01f);
        };
        AUnitBase* Hero = Spawn(Origin, false);
        if (!TestNotNull(Context + TEXT(" 대상"), Hero)) return false;

        if (Case < 2)
        {
            // Ten attackers start in one pack on the same side, as an encounter spawns them.
            // 공격자 열 명은 전투 시작 배치처럼 같은 쪽에 한 무리로 모여 출발합니다.
            for (int32 Enemy = 0; Enemy < 10; ++Enemy)
            {
                if (!TestNotNull(Context + TEXT(" 공격자"), Spawn(Origin + FVector(600.f + 110.f * (Enemy / 5), 110.f * (Enemy % 5 - 2), 0.f), true))) return false;
            }
            Coordinator->ResetAutoBattleRuntime();
            FCombatRoundSkill Skill;
            // A side sweep must stand on the front ring, so it shows what happens once that ring is full.
            // 좌우 휩쓸기는 앞줄에 서야 하므로 앞줄이 가득 찬 뒤의 동작을 확인하는 데 씁니다.
            if (Case == 1) Skill.MeleeArea = ESkillAreaType::TargetAndSides;
            for (int32 Index = 1; Index < Coordinator->View.Units.Num(); ++Index)
            {
                Coordinator->Actions[Index].PreparedVariant = Skill;
                Coordinator->Actions[Index].EffectiveTargetUnitId = 1;
                Coordinator->Actions[Index].PhaseStarted = Coordinator->SimulationTime;
                Coordinator->View.Units[Index].ActionPhase = ECombatRoundActionPhase::Approaching;
            }
            double Deepest = -TNumericLimits<double>::Max();
            // Walked distance per unit and the last step any attacker was still on its way, to catch circling or shuffling in front of the crowd.
            // 유닛별 걸은 거리와 마지막 공격자가 자리를 잡은 스텝이며, 무리 앞에서 맴돌거나 서성이는 것을 잡아냅니다.
            TArray<FVector> Starts;
            TArray<double> Walked;
            for (const FCombatRoundUnitView& Entry : Coordinator->View.Units) Starts.Add(Entry.Unit->GetActorLocation());
            TArray<FVector> Previous = Starts;
            Walked.SetNumZeroed(Starts.Num());
            int32 LastMoving = 0;
            for (int32 Tick = 0; Tick < 450; ++Tick)
            {
                Step();
                Deepest = FMath::Max(Deepest, DeepestOverlap());
                for (int32 Index = 1; Index < Coordinator->View.Units.Num(); ++Index)
                {
                    const FVector Now = Coordinator->View.Units[Index].Unit->GetActorLocation();
                    Walked[Index] += FVector::Dist2D(Previous[Index], Now);
                    if (!Now.Equals(Previous[Index], 0.01)) LastMoving = Tick + 1;
                    Previous[Index] = Now;
                }
            }
            double Detour = 0.0;
            for (int32 Index = 1; Index < Starts.Num(); ++Index) Detour = FMath::Max(Detour, Walked[Index] / FMath::Max(1.0, FVector::Dist2D(Starts[Index], Previous[Index])));
            TestTrue(Context + FString::Printf(TEXT(" 헤매지 않고 자리로 감 (직선의 최대 %.2f배)"), Detour), Detour <= 1.6);
            TestTrue(Context + FString::Printf(TEXT(" 3초 안에 모두 자리 잡음 (%d스텝)"), LastMoving), LastMoving <= 300);
            TestTrue(Context + FString::Printf(TEXT(" 이동 중 겹침 없음 (최대 %.2fcm)"), Deepest), Deepest <= CombatBodySpacing::ContactSlackCm + 0.1);
            TestTrue(Context + FString::Printf(TEXT(" 정지 후 겹침 없음 (%.2fcm)"), DeepestOverlap()), DeepestOverlap() <= CombatBodySpacing::ContactSlackCm + 0.1);
            int32 Casting = 0;
            int32 Waiting = 0;
            int32 Landed = 0;
            int32 Behind = 0;
            double Farthest = 0.0;
            // Where every attacker ended up, reported only when a count below is off.
            // 공격자마다 멈춘 위치이며 아래 인원 검사가 어긋날 때만 보고합니다.
            FString Layout;
            for (int32 Index = 1; Index < Coordinator->View.Units.Num(); ++Index)
            {
                const FCombatRoundUnitView& Entry = Coordinator->View.Units[Index];
                const FVector Offset = Entry.Unit->GetActorLocation() - Hero->GetActorLocation();
                Farthest = FMath::Max(Farthest, Offset.Size2D());
                Layout += FString::Printf(TEXT(" [%d: %.0fcm %.0f° %s]"), Entry.UnitId, Offset.Size2D(), FMath::RadiansToDegrees(FMath::Atan2(Offset.Y, Offset.X)), Entry.ActionPhase == ECombatRoundActionPhase::Casting ? TEXT("공격") : Coordinator->Actions[Index].bHolding ? TEXT("대기") : TEXT("이동"));
                if (Entry.ActionPhase == ECombatRoundActionPhase::Approaching && Coordinator->Actions[Index].bHolding) ++Waiting;
                if (Entry.ActionPhase != ECombatRoundActionPhase::Casting) continue;
                ++Casting;
                if (Offset.X < -20.0) ++Behind;
                // Release the real attack from where the unit stopped to prove the place is within reach.
                // 유닛이 멈춘 자리에서 실제 공격을 발동해 그 자리가 사거리 안임을 확인합니다.
                CombatSkillExecution::FReleaseContext Release;
                Release.Owner = Coordinator;
                Release.Source = Entry.Unit;
                Release.Target = Hero;
                Release.AimLocation = Hero->GetActorLocation();
                bool bHit = false;
                CombatSkillExecution::Release(Release, Coordinator->View.Units, Skill, [&bHit, Hero](AUnitBase* Hit) { bHit |= Hit == Hero; }, [](ACombatRoundProjectile*) {});
                if (bHit) ++Landed;
            }
            TestEqual(Context + TEXT(" 선 자리에서 모두 적중"), Landed, Casting);
            TestTrue(Context + FString::Printf(TEXT(" 대상 뒤쪽까지 둘러쌈 (%d명)"), Behind), Behind >= 1);
            bool bPlaced = true;
            if (Case == 0)
            {
                bPlaced &= TestEqual(Context + TEXT(" 열 명 모두 공격 자리 확보"), Casting, 10);
            }
            else
            {
                bPlaced &= TestTrue(Context + FString::Printf(TEXT(" 앞줄만 공격 (%d명)"), Casting), Casting >= 5 && Casting <= 7);
                bPlaced &= TestEqual(Context + TEXT(" 나머지는 뒤에서 대기"), Waiting, 10 - Casting);
                bPlaced &= TestTrue(Context + FString::Printf(TEXT(" 대기 유닛도 대상 가까이 (%.0fcm)"), Farthest), Farthest <= 260.0);
            }
            if (!bPlaced) AddInfo(Context + TEXT(" 배치:") + Layout);
        }
        else if (Case == 2)
        {
            // The casting hero keeps its place against Near; of Still and Mover the one that moved last gives way.
            // 시전 중인 대상은 Near에게 자리를 내주지 않고, Still과 Mover 중에서는 마지막에 움직인 쪽이 비킵니다.
            const FVector StillStart = Origin + FVector(400.f, 0.f, 0.f);
            const FVector MoverStart = StillStart + FVector(0.f, 30.f, 0.f);
            AUnitBase* Near = Spawn(Origin + FVector(30.f, 0.f, 0.f), true);
            AUnitBase* Still = Spawn(StillStart, true);
            AUnitBase* Mover = Spawn(MoverStart, true);
            if (!TestTrue(Context + TEXT(" 유닛"), Near && Still && Mover)) return false;
            Coordinator->ResetAutoBattleRuntime();
            Coordinator->View.Units[0].ActionPhase = ECombatRoundActionPhase::Casting;
            Coordinator->View.Units[3].LastMovementSeconds = 2.f;
            Coordinator->SimulationTime = 3.0;
            Coordinator->SeparateBodies(0.01f);
            TestTrue(Context + TEXT(" 한 스텝에 순간이동하지 않음"), !Mover->GetActorLocation().Equals(MoverStart) && FVector::Dist2D(Mover->GetActorLocation(), MoverStart) <= CombatBodySpacing::SeparationSpeedCm * 0.01 + 0.01);
            for (int32 Tick = 0; Tick < 200; ++Tick) Coordinator->SeparateBodies(0.01f);
            TestTrue(Context + FString::Printf(TEXT(" 겹침 해소 (%.2fcm)"), DeepestOverlap()), DeepestOverlap() <= CombatBodySpacing::ContactSlackCm + 0.1);
            TestTrue(Context + TEXT(" 시전 중인 유닛은 제자리"), Hero->GetActorLocation().Equals(Origin) && Near->GetActorLocation().X > Origin.X + 80.0);
            TestTrue(Context + TEXT(" 먼저 서 있던 유닛은 제자리"), Still->GetActorLocation().Equals(StillStart) && Coordinator->View.Units[2].LastMovementSeconds == 0.f);
            TestTrue(Context + TEXT(" 비켜난 이동은 이동 시각을 갱신"), Coordinator->View.Units[3].LastMovementSeconds == 3.f && Coordinator->View.Units[1].LastMovementSeconds == 3.f);
        }
        else
        {
            AUnitBase* Foe = Spawn(Origin + FVector(120.f, 0.f, 0.f), true);
            AUnitBase* Back = Spawn(Origin + FVector(230.f, 0.f, 0.f), true);
            if (!TestTrue(Context + TEXT(" 유닛"), Foe && Back)) return false;
            Coordinator->ResetAutoBattleRuntime();
            Coordinator->SimulationTime = 1.0;
            Coordinator->StartKnockback(1, Hero, 200.f);
            for (int32 Tick = 0; Tick < 30; ++Tick)
            {
                Coordinator->SimulationTime += 0.01;
                Coordinator->AdvanceKnockbacks(0.01f);
            }
            // The unit behind stops the slide: the pushed unit ends at contact instead of passing through.
            // 뒤에 선 유닛이 미끄러짐을 막아 밀려난 유닛은 통과하지 않고 맞닿는 곳에서 멈춥니다.
            TestTrue(Context + TEXT(" 넉백 종료"), Coordinator->Knockbacks.IsEmpty());
            TestTrue(Context + FString::Printf(TEXT(" 뒤 유닛 앞에서 정지 (%.1fcm)"), Foe->GetActorLocation().X), Foe->GetActorLocation().X > 125.0 && Foe->GetActorLocation().X <= 230.0 - 2.0 * Radius + CombatBodySpacing::ContactSlackCm + 0.1);
            TestTrue(Context + TEXT(" 뒤 유닛은 밀리지 않음"), Back->GetActorLocation().Equals(Origin + FVector(230.f, 0.f, 0.f)));
        }
        Coordinator->CleanupUnits();
    }
    return true;
}

#endif
