#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "Tests/ProjectATestWorld.h"
#include "Unit/UnitBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatFixedEventsTest, "ProjectA.Combat.Town.FixedChoices", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatFixedEventsTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!World) return false;
    auto* Round = World->SpawnActor<ACombatRoundCoordinator>();
    if (!Round) return false;
    Round->View.Phase = ECombatRoundPhase::Resolving;
    Round->bAutoBattle = true;
    auto& Units = Round->View.Units;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        FActorSpawnParameters Args;
        Args.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Actor = World->SpawnActor<AUnitBase>(FVector(Index * 130.f, 0.f, 100.f), FRotator::ZeroRotator, Args);
        if (!Actor) return false;
        Actor->UnitIndex = Index + 1;
        Actor->SetTacticSlots(Index, INDEX_NONE);
        Actor->SetTeam(Index % 2 == 0 ? ETeam::Player : ETeam::Enemy);
        auto* ASC = Actor->GetAbilitySystemComponent();
        ASC->InitAbilityActorInfo(Actor, Actor);
        ASC->AddAttributeSetSubobject(Actor->GetAttributeSet());
        if (!Actor->ConfigureProfession(100.f, 10, {})) return false;
        auto& Entry = Units.AddDefaulted_GetRef();
        Entry.Unit = Actor;
        Entry.UnitId = Actor->UnitIndex;
        Entry.bEnemy = Index % 2 != 0;
        Entry.HP = 100.f;
        Round->Actions.AddDefaulted_GetRef().OriginalLocation = Actor->GetActorLocation();
        Round->RegisterReportUnit(Index);
    }
    Round->ResetAutoBattleRuntime();
    auto& Events = Round->FixedEvents;
    FCombatRoundSkill Hit;
    Hit.SkillId = TEXT("Skill.Active.Bolt");
    Hit.Power = 20.f;
    Hit.EffectTags.AddTag(Skill_Effect_Damage);
    Hit.EffectTags.AddTag(Skill_Attack_Magic);
    FCombatRoundSkill Shot = Hit;
    Shot.Kind = ECombatRoundSkillKind::Projectile;
    Shot.EffectTags.AddTag(Skill_Shape_Projectile);
    FCombatRoundSkill Heal;
    Heal.EffectTags.AddTag(Skill_Effect_Heal);
    const auto Stats = [&](int32 Index) { return Units[Index].Unit->GetAttributeSet(); };
    const auto Give = [&](const TCHAR* Effect)
    {
        Events.Configure(0, FGameplayTagContainer(FGameplayTag::RequestGameplayTag(FName(Effect))));
    };
    const auto Strike = [&](int32 Source, int32 Target)
    {
        Events.Cast(Source, Target, Hit);
        Round->ApplyHit(Units[Source].Unit, Units[Target].Unit, Hit);
        Events.Settled(Source);
    };
    Give(TEXT("Town.Fixed.Straw.Front"));
    TestFalse(TEXT("첫 공격은 다른 동료보다 앞의 허수아비 우선"), Events.Allows(1, 2, Hit, true));
    Strike(1, 0);
    TestEqual(TEXT("앞의 허수아비가 첫 공격 흡수"), Stats(0)->GetHP(), 100.f);
    TestTrue(TEXT("첫 공격 후 유인 해제"), Events.Allows(1, 2, Hit, true));
    Give(TEXT("Town.Fixed.Straw.Back"));
    TestFalse(TEXT("등에 멘 허수아비는 근접 공격을 막지 않음"), Events.Intercept(1, 0, Hit));
    TestTrue(TEXT("첫 투사체만 방어"), Events.Intercept(1, 0, Shot) && !Events.Intercept(1, 0, Shot));
    Give(TEXT("Town.Fixed.Cat.Name"));
    TestFalse(TEXT("공격 전에는 적의 표적에서 제외"), Events.Allows(1, 0, Hit, false));
    TestFalse(TEXT("공격 전에는 아군 치유 대상에서 제외"), Events.Allows(2, 0, Heal, false));
    Events.Cast(0, 1, Hit);
    TestTrue(TEXT("공격 시 이름 반환"), Events.Allows(1, 0, Hit, true) && Events.Allows(2, 0, Heal, false));
    Give(TEXT("Town.Fixed.Doll.Hair"));
    Strike(1, 0);
    TestEqual(TEXT("인형이 첫 직접 피해를 대신 받음"), Stats(0)->GetHP(), 100.f);
    Give(TEXT("Town.Fixed.Doll.Thorn"));
    Strike(1, 0);
    TestEqual(TEXT("가시 인형 반사"), Stats(1)->GetHP(), 80.f);
    Strike(1, 0);
    TestEqual(TEXT("두 번째 피해는 반사하지 않음"), Stats(1)->GetHP(), 80.f);
    Give(TEXT("Town.Fixed.Petal.Late"));
    Strike(1, 0);
    TestEqual(TEXT("절반 아래가 되면 보호막"), Stats(0)->GetShield(), 20.f);
    Give(TEXT("Town.Fixed.Petal.Early"));
    Strike(0, 1);
    TestEqual(TEXT("이른 꽃 첫 공격 150%"), Stats(1)->GetHP(), 50.f);
    Strike(0, 1);
    TestEqual(TEXT("후속 공격은 원래 피해"), Stats(1)->GetHP(), 30.f);
    Give(TEXT("Town.Fixed.Prism.Split"));
    Strike(0, 3);
    TestEqual(TEXT("프리즘 첫 표적의 절반 피해"), Stats(3)->GetHP(), 90.f);
    TestEqual(TEXT("근처 다른 적에게 절반 피해"), Stats(1)->GetHP(), 20.f);
    Give(TEXT("Town.Fixed.Prism.Focus"));
    Strike(0, 3);
    Round->SimulationTime += 0.5;
    Events.Advance();
    TestEqual(TEXT("집중 중 피해 보류"), Stats(3)->GetHP(), 90.f);
    Round->SimulationTime += 0.5;
    Events.Advance();
    TestEqual(TEXT("1초 뒤 집중 피해 150%"), Stats(3)->GetHP(), 60.f);
    Give(TEXT("Town.Fixed.Crack.Shield"));
    TestEqual(TEXT("온전한 결정 보호막 20 추가"), Stats(0)->GetShield(), 40.f);
    Give(TEXT("Town.Fixed.Cat.Cry"));
    Events.Impact(1, 0, 1.f);
    TestEqual(TEXT("울음소리가 가해자를 1초 기절"), Round->ActionBlockedUntil[1], Round->SimulationTime + 1.0);
    return true;
}

#endif
