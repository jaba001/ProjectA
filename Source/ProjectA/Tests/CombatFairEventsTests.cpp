#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatRoundProjectile.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunTownFair.h"
#include "Misc/AutomationTest.h"
#include "Tests/ProjectATestWorld.h"
#include "Unit/UnitBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatFairEventsTest, "ProjectA.Combat.FairEvents", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatFairEventsTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    auto World = ProjectATests::CreateWorld();
    if (!World) return false;
    auto* Round = World->SpawnActor<ACombatRoundCoordinator>();
    if (!Round) return false;
    Round->View.Phase = ECombatRoundPhase::Resolving;
    Round->bAutoBattle = true;
    auto& Units = Round->View.Units;
    auto& Fair = Round->FairEvents;
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const bool bEnemy = Index >= 2;
        const FVector Position(bEnemy ? 900.f : 0.f, (Index % 2) * 220.f, 100.f);
        auto* Actor = World->SpawnActor<AUnitBase>(Position, FRotator::ZeroRotator, Spawn);
        if (!Actor) return false;
        Actor->UnitIndex = Index + 1;
        Actor->SetTacticSlots(Index, INDEX_NONE);
        Actor->SetTeam(bEnemy ? ETeam::Enemy : ETeam::Player);
        auto* ASC = Actor->GetAbilitySystemComponent();
        ASC->InitAbilityActorInfo(Actor, Actor);
        ASC->AddAttributeSetSubobject(Actor->GetAttributeSet());
        if (!Actor->ConfigureProfession(100.f, 10, {})) return false;
        auto& Unit = Units.AddDefaulted_GetRef();
        Unit.Unit = Actor;
        Unit.UnitId = Actor->UnitIndex;
        Unit.HP = 100.f;
        Unit.bEnemy = bEnemy;
        Round->Actions.AddDefaulted_GetRef().OriginalLocation = Position;
        Round->RegisterReportUnit(Index);
    }
    const auto Start = [&](std::initializer_list<const TCHAR*> Names)
    {
        FGameplayTagContainer Tags;
        for (const auto* Name : Names) Tags.AddTag(RunTownFair::Tag(Name));
        Units[0].Unit->SetTownEffects(Tags);
        Round->SimulationTime = 0.0;
        Round->ResetAutoBattleRuntime();
    };
    const auto HP = [&](int32 Index) { return Units[Index].Unit->GetAttributeSet()->GetHP(); };
    Start({TEXT("Guard.Close"), TEXT("Flag.Carry")});
    float Damage = 20.f;
    Fair.Share(2, 0, Damage);
    TestEqual(TEXT("첫 직격 절반 분담"), Damage, 10.f);
    TestEqual(TEXT("가까운 아군의 실제 HP 손실"), HP(1), 90.f);
    Fair.Share(2, 0, Damage);
    TestEqual(TEXT("두 번째는 분담 없음"), HP(1), 90.f);
    TestEqual(TEXT("기수 이동 속도"), Fair.Walk(0), 0.85f);
    TestEqual(TEXT("주변 아군 이동 속도"), Fair.Walk(1), 1.2f);
    Fair.Death(0);
    TestEqual(TEXT("기수 교체"), Fair.Walk(1), 0.85f);
    Start({TEXT("Flood.Narrow"), TEXT("Current.Swap")});
    if (!TestTrue(TEXT("수문이 양쪽 진형을 조정"), Round->Knockbacks.Contains(1) && Round->Knockbacks.Contains(3))) return false;
    TestTrue(TEXT("양쪽 전열이 중앙을 향함"), Round->Knockbacks[1].Direction.X > 0.0 && Round->Knockbacks[3].Direction.X < 0.0);
    Round->SimulationTime = 4.0;
    Fair.Advance();
    const FVector First = Round->Knockbacks[1].Direction;
    Round->SimulationTime = 8.0;
    Fair.Advance();
    TestTrue(TEXT("두 번째 물살은 반대 방향"), FVector::DotProduct(First, Round->Knockbacks[1].Direction) < -0.99);
    Start({TEXT("Eclipse.Start"), TEXT("Paper.Wing"), TEXT("Bell.Dawn")});
    FCombatRoundSkill Shot;
    Shot.SkillId = TEXT("Skill.Active.Shot");
    Shot.Kind = ECombatRoundSkillKind::Projectile;
    Shot.HitRange = 1000.f;
    Shot.ProjectileLifetime = 2.f;
    Shot.Power = 15.f;
    Shot.EffectTags.AddTag(Skill_Shape_Projectile);
    Shot.EffectTags.AddTag(Skill_Effect_Damage);
    Fair.Prepare(Shot);
    TestEqual(TEXT("일식 중 원거리 사거리 감소"), Shot.HitRange, 700.f);
    Round->SimulationTime = 5.0;
    Fair.Prepare(Shot);
    TestEqual(TEXT("5초 뒤 사거리 추가 감소 없음"), Shot.HitRange, 700.f);
    TestTrue(TEXT("편마다 첫 상태 한 번 차단"), Fair.BlockStatus(0, Status_Burning) && Fair.BlockStatus(2, Status_Stunned));
    TestFalse(TEXT("같은 편 두 번째 상태 허용"), Fair.BlockStatus(1, Status_Poisoned));
    const auto Launch = [&]()
    {
        auto* Source = Units[2].Unit.Get();
        auto* Target = Units[0].Unit.Get();
        auto* Arrow = World->SpawnActor<ACombatRoundProjectile>(Source->GetActorLocation(), FRotator::ZeroRotator, Spawn);
        if (!Arrow) return false;
        Round->RegisterRoundProjectile(Arrow, 2, Shot);
        Arrow->InitializeProjectile(Source, Target, Target->GetActorLocation(), 1000.f, 15.f, 10.f, 2.f, false, true);
        for (int32 Step = 0; Step < 60 && IsValid(Arrow) && !Arrow->HasResolved(); ++Step) Arrow->AdvanceProjectile(0.05f);
        return Round->Actions[2].PendingSkillImpacts == 0;
    };
    if (!TestTrue(TEXT("종이 용이 적의 첫 사격을 제거"), Launch())) return false;
    TestEqual(TEXT("아군 HP 유지"), HP(0), 100.f);
    TestEqual(TEXT("사수 HP 유지"), HP(2), 100.f);
    TestTrue(TEXT("후속 사격은 통과"), Fair.Projectile(2) == FCombatFairEvents::EShot::Normal);
    Start({TEXT("Books.Reverse")});
    if (!TestTrue(TEXT("첫 사격 반사가 종료됨"), Launch())) return false;
    TestTrue(TEXT("사수에게 실제 피해"), HP(2) < 100.f && HP(0) == 100.f);
    TestTrue(TEXT("다른 편의 첫 발도 반사"), Fair.Projectile(0) == FCombatFairEvents::EShot::Reverse);
    Start({TEXT("Glass.Thin"), TEXT("Bell.Dusk"), TEXT("Fuel.Pure")});
    TestEqual(TEXT("동료에게도 보호막 지급"), Units[1].Unit->GetAttributeSet()->GetShield(), 10.f);
    TestEqual(TEXT("처음 이동 가속"), Fair.Walk(0), 1.4f);
    FCombatRoundSkill Carrier;
    CombatItemPassives::Add(Carrier, Status_Poisoned, 4);
    Round->ApplyStatusesFromHit(2, Carrier, 0);
    Round->SimulationTime = 5.0;
    Fair.Advance();
    TestFalse(TEXT("저녁종으로 양쪽 상태 해제"), CombatStatusRules::Has(Units[2].Statuses, Status_Poisoned));
    TestEqual(TEXT("가속 종료"), Fair.Walk(0), 1.f);
    return true;
}

#endif
