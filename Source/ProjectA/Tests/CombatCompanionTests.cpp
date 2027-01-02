#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/TargetRunTypes.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "Tests/ProjectATestWorld.h"
#include "Unit/UnitBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatCompanionsTest, "ProjectA.Combat.Companions.ShadowContracts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatCompanionsTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    const FGameplayTag Obey = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Shadow.Obey"));
    const FGameplayTag Rebel = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Shadow.Rebel"));
    const FGameplayTag Bond = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Constraint.Love"));
    const FGameplayTag Growth = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Lesson.Fire"));
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!World) return false;
    FCombatRoundSkill Melee;
    Melee.SkillId = TEXT("Skill.Active.Strike");
    Melee.Power = 20.f;
    Melee.Name = FText::FromString(TEXT("타격"));
    Melee.EffectTags.AddTag(Skill_Attack_Melee);
    Melee.EffectTags.AddTag(Skill_Effect_Damage);
    Melee.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(Melee.SkillId));
    auto Setup = [&](FGameplayTag Own, FGameplayTag Other) -> ACombatRoundCoordinator*
    {
        auto* Round = World->SpawnActor<ACombatRoundCoordinator>();
        if (!TestNotNull(TEXT("동반자 전투 조정자"), Round)) return nullptr;
        Round->View.Phase = ECombatRoundPhase::Resolving;
        Round->bAutoBattle = true;
        for (int32 Index = 0; Index < 2; ++Index)
        {
            FActorSpawnParameters Args;
            Args.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            AUnitBase* Actor = World->SpawnActor<AUnitBase>(FVector(Index * 300.f, 0.f, 100.f), FRotator::ZeroRotator, Args);
            if (!TestNotNull(TEXT("동반자 시험 유닛"), Actor)) return nullptr;
            Actor->UnitIndex = Index + 1;
            Actor->SetTacticSlots(Index, INDEX_NONE);
            Actor->SetTeam(Index % 2 == 0 ? ETeam::Player : ETeam::Enemy);
            UAbilitySystemComponent* ASC = Actor->GetAbilitySystemComponent();
            ASC->InitAbilityActorInfo(Actor, Actor);
            ASC->AddAttributeSetSubobject(Actor->GetAttributeSet());
            if (!TestTrue(TEXT("기본 능력치 설정"), Actor->ConfigureProfession(100.f, 10, {}))) return nullptr;
            auto& Entry = Round->View.Units.AddDefaulted_GetRef();
            Entry.Unit = Actor;
            Entry.UnitId = Actor->UnitIndex;
            Entry.bEnemy = Index % 2 != 0;
            Entry.HP = 100.f;
            Round->Actions.AddDefaulted_GetRef().OriginalLocation = Actor->GetActorLocation();
            Round->RegisterReportUnit(Index);
        }
        for (int32 Index = 0; Index < 2; ++Index)
        {
            auto& Entry = Round->View.Units[Index];
            const auto Contract = Index ? Other : Own;
            FGameplayTagContainer Effects;
            if (Contract.IsValid()) Effects.AddTag(Contract);
            if (Contract == Rebel)
            {
                Effects.AddTag(Bond);
                Effects.AddTag(Growth);
            }
            Entry.Unit->SetTownEffects(Effects, Contract == Rebel ? 10 : 0);
            Entry.Unit->SetCurrentMP(5);
            Entry.Ammo = 7;
            Entry.SkillIds.Add(Melee.SkillId);
            Entry.Speed = 10.f;
            FCombatRoundSkill Copy = Melee;
            Copy.Variant.UnitId = Entry.UnitId;
            Copy.Variant.OriginalTags = Copy.EffectTags;
            Round->Skills.Add(MoveTemp(Copy));
        }
        Round->View.Units[0].HP = 82.f;
        Round->View.Units[0].Unit->GetAttributeSet()->SetHP(82.f);
        Round->ResetAutoBattleRuntime();
        return Round;
    };

    const auto CheckMiddle = [&]() -> bool
    {
        auto* TrialRound = Setup({}, {});
        if (!TrialRound) return false;
        auto& Events = TrialRound->MiddleEvents;
        Events.Round = TrialRound;
        Events.Units.SetNum(2);
        Events.Axis = FVector::ForwardVector;
        Events.Center = FVector(150.f, 0.f, 100.f);
        const auto AddRule = [&](const TCHAR* Tag)
        {
            Events.Units[0].Tags.AddTag(FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("Town.Middle.")) + Tag))));
        };
        AddRule(TEXT("Day.Here"));
        AddRule(TEXT("Chain.Light"));
        AddRule(TEXT("Circle.Out"));
        AddRule(TEXT("Spring.Reverse"));
        AddRule(TEXT("Drum.Skin"));
        AddRule(TEXT("Scroll.Ink"));
        AddRule(TEXT("Band.March"));
        AddRule(TEXT("Wind.Early"));
        Events.Start();
        auto& Student = TrialRound->View.Units[0];
        TestEqual(TEXT("가벼운 사슬 보호막"), Student.Unit->GetAttributeSet()->GetShield(), 12.f);
        TestTrue(TEXT("사슬과 원 경계 3m 구속"), Events.Blocked(0) && Events.Blocked(1));
        TestEqual(TEXT("햇빛 흡혈 금지"), TrialRound->Passives[0].SunlightLeech, 0.f);
        TestEqual(TEXT("그늘 흡혈 증폭"), TrialRound->Passives[1].SunlightLeech, 1.5f);
        TestEqual(TEXT("첫 적중 전 가속"), Events.ActionSpeed(1), 1.25f);
        Events.Impact(1, 0, 0.f);
        TestTrue(TEXT("무효 타격 시 사슬 유지"), Events.Blocked(0));
        Events.Impact(1, 0, 4.f);
        TestFalse(TEXT("첫 실피격 시 해제"), Events.Blocked(0));
        TestEqual(TEXT("적중 후 북 가속 종료"), Events.ActionSpeed(1), 1.f);
        TestEqual(TEXT("역방향 태엽 한 번 지연"), Events.Charge(1, 2.f), 3.f);
        Events.Cast(1, Melee, 0.f, 0);
        Events.Impact(1, 0, 4.f);
        TestEqual(TEXT("태엽 일회성"), Events.Charge(1, 2.f), 2.f);
        TrialRound->SimulationTime += 2.;
        Events.Advance();
        TestFalse(TEXT("원 경계 구속 2초에 해제"), Events.Blocked(1));
        TestEqual(TEXT("첫 충전 절반"), Events.Charge(0, 2.f), 1.f);
        Events.Cast(0, Melee, CombatRoundRules::ChargeGaugePerSecond, 0);
        TestTrue(TEXT("무료 사용은 잉크 보존"), Events.Has(0, TEXT("Scroll.Ink")));
        TestEqual(TEXT("둘째 충전 이월"), Events.Charge(0, 2.f), 3.f);
        const int32 BeforeInk = Student.Unit->GetCurrentMP();
        Events.Cast(0, Melee, 0.f, 2);
        TestEqual(TEXT("최초 유료 사용 MP 반환"), Student.Unit->GetCurrentMP(), BeforeInk + 2);
        TestEqual(TEXT("셋째 충전은 정상"), Events.Charge(0, 2.f), 2.f);
        Events.Cast(0, Melee, 0.f, 1);
        TestEqual(TEXT("잉크는 한 번만 반환"), Student.Unit->GetCurrentMP(), BeforeInk + 2);
        float Power = 100.f;
        Events.Damage(0, 1, Power);
        TestTrue(TEXT("세 번째 공격은 행진곡"), FMath::IsNearlyEqual(Power, 130.f));
        Events.Cleanup();
        TestEqual(TEXT("다음 전투에 이월하지 않음"), Events.Units.Num(), 0);
        return true;
    };
    if (!CheckMiddle()) return false;

    auto* Bound = Setup(Obey, {});
    if (!Bound || !TestEqual(TEXT("복종 분신은 자리를 차지하지 않음"), Bound->View.Units.Num(), 2)) return false;
    auto& Original = Bound->View.Units[0];
    auto& Victim = Bound->View.Units[1];
    Bound->ApplyHit(Original.Unit, Victim.Unit, Melee);
    TestEqual(TEXT("20과 반 위력 10이 한 번씩 적중"), Victim.Unit->GetAttributeSet()->GetHP(), 70.f);
    TestTrue(TEXT("복제 공격에 추가 소모 없음"), Original.Ammo == 7 && Original.Unit->GetCurrentMP() == 5);
    FCombatRoundSkill Heal;
    Heal.EffectTags.AddTag(Skill_Effect_Heal);
    TestFalse(TEXT("회복은 복제하지 않음"), FCombatCompanions::Echo(Original.Unit, Heal));
    Original.Unit->GetAttributeSet()->SetShield(200.f);
    Bound->SimulationTime = 14.99;
    Bound->Companions.Advance(*Bound);
    TestTrue(TEXT("15초 직전 생존"), Original.Unit->IsUnitAlive() && Bound->Companions.Countdown(Original, Bound->SimulationTime) == 1);
    Bound->SimulationTime = 15.;
    Bound->Companions.Advance(*Bound);
    TestTrue(TEXT("보호막을 무시하고 15초에 쓰러짐"), !Original.Unit->IsUnitAlive() && Original.Unit->GetAttributeSet()->GetHP() == 0.f);
    TestTrue(TEXT("마지막 본체 사망으로 패배"), Bound->GetSurvivalResult() == ECombatResult::Defeat);

    auto* Early = Setup(Obey, {});
    if (!Early) return false;
    Early->View.Units[1].Unit->Die();
    Early->SimulationTime = 15.;
    Early->Companions.Advance(*Early);
    TestTrue(TEXT("적이 먼저 전멸했으면 생존"), Early->View.Units[0].Unit->IsUnitAlive() && Early->GetSurvivalResult() == ECombatResult::Victory);

    auto* Twins = Setup(Rebel, Rebel);
    if (!Twins || !TestEqual(TEXT("양측 분신 한 명씩"), Twins->View.Units.Num(), 4)) return false;
    auto& Allies = Twins->View.Units;
    TestEqual(TEXT("반역 분신은 본체와 별도 체력으로 완전 회복"), Allies[2].HP, 100.f);
    TestTrue(TEXT("분신에 원본 장비 스킬과 독립 잔탄"), Twins->FindSkill(Melee.SkillId, Allies[2].UnitId) && Allies[2].Ammo == 7);
    const auto& Tags = Allies[2].Unit->GetTownEffects();
    TestTrue(TEXT("효과 승계에서 사랑과 그림자 계약 제거"), Tags.HasTagExact(Growth) && !Tags.HasTagExact(Bond)
        && !Tags.HasTagExact(Rebel) && Allies[2].Unit->GetTownBond() == 0);
    TestTrue(TEXT("분신은 소유 슬롯·약탈 슬롯이 없음"), Allies[2].OwnerSlot == 0 && Allies[2].Unit->GetTacticSlot() == INDEX_NONE);
    TestTrue(TEXT("원본 양측과 분신 진영 일치"), !Allies[2].bEnemy && Allies[3].bEnemy);
    Twins->Companions.Start(*Twins);
    TestEqual(TEXT("재초기화해도 분신 중복 없음"), Allies.Num(), 4);
    Twins->SimulationTime = 15.;
    Twins->Companions.Advance(*Twins);
    Twins->Companions.Advance(*Twins);
    TestTrue(TEXT("15초에 양쪽 분신이 한 번만 전향"), Allies[2].bEnemy && !Allies[3].bEnemy
        && Allies[2].Unit->GetTeam() == ETeam::Enemy && Allies[3].Unit->GetTeam() == ETeam::Player);
    Allies[1].Unit->Die();
    TestTrue(TEXT("적 본체가 쓰러져도 돌아선 그림자 처치 필요"), Twins->GetSurvivalResult() == ECombatResult::None);
    Allies[2].Unit->Die();
    TestTrue(TEXT("반역한 분신까지 쓰러지면 승리"), Twins->GetSurvivalResult() == ECombatResult::Victory);
    auto* Alone = Setup(Rebel, {});
    if (!Alone || !TestEqual(TEXT("내 분신 한 명"), Alone->View.Units.Num(), 3)) return false;
    Alone->View.Units[0].Unit->Die();
    TestTrue(TEXT("반역 전에 내 분신만 남으면 패배"), Alone->GetSurvivalResult() == ECombatResult::Defeat);
    Alone->CleanupUnits();
    TestTrue(TEXT("전투 종료 후 임시 유닛 목록 정리"), Alone->View.Units.IsEmpty());

    FRunTargetState State;
    if (!TestTrue(TEXT("동반자 몬스터 원본 목록"), RunLevelDesign::LoadMonsterCatalog(State.LevelDesign.Catalog))) return false;
    FText Error;
    auto* Squad = Setup({}, {});
    if (!Squad) return false;
    const auto Drum = FGameplayTag::RequestGameplayTag(TEXT("Town.Companion.Orc.Drum"));
    const auto Knight = FGameplayTag::RequestGameplayTag(TEXT("Town.Crate.Companion"));
    if (!TestTrue(TEXT("북 치는 용병 참가"), Squad->Companions.JoinMonster(*Squad, nullptr, State, Drum, 0, Error))
        || !TestTrue(TEXT("봉인 동료 동시 참가"), Squad->Companions.JoinMonster(*Squad, nullptr, State, Knight, 0, Error))) return false;
    TestTrue(TEXT("같은 전투에서 용병과 봉인 동료를 구분"), Squad->CombatReport.Mercenary == Drum && Squad->CombatReport.bFreedCompanion);
    TestEqual(TEXT("나르바시 체력은 파티 평균의 125%"), Squad->View.Units[2].HP, 125.f);
    TestTrue(TEXT("동료는 몬스터의 실제 스킬을 사용"), !Squad->View.Units[2].SkillIds.IsEmpty() && !Squad->View.Units[3].SkillIds.IsEmpty());
    Squad->SimulationTime = 7.99;
    Squad->Companions.UpdateDrum(*Squad);
    TestEqual(TEXT("8초 직전 북 없음"), Squad->View.Units[0].Speed, 10.f);
    Squad->SimulationTime = 8.;
    Squad->Companions.UpdateDrum(*Squad);
    Squad->Companions.UpdateDrum(*Squad);
    TestEqual(TEXT("8초에 단 한 번 속도 +3"), Squad->View.Units[0].Speed, 13.f);
    TestEqual(TEXT("북은 적에게 적용되지 않음"), Squad->View.Units[1].Speed, 10.f);
    Squad->SimulationTime = 11.;
    Squad->Companions.UpdateDrum(*Squad);
    TestEqual(TEXT("3초에 북 만료"), Squad->View.Units[0].Speed, 10.f);
    Squad->View.Units[2].Unit->Die();
    Squad->Companions.Finish(*Squad);
    TestTrue(TEXT("용병 전사 보고"), Squad->CombatReport.bMercenaryFell);
    Squad->Companions.AvengerSlot = 0;
    Squad->Companions.Nemesis = TEXT("Wolf");
    Squad->CombatReport.Units[1].MonsterId = TEXT("Wolf");
    float Revenge = 10.f;
    Squad->Companions.Damage(*Squad, 0, 1, true, Revenge);
    TestEqual(TEXT("고용한 본인이 원수 종을 때릴 때 두 배"), Revenge, 20.f);
    Squad->CombatReport.Units[1].MonsterId = TEXT("Knight");
    Squad->Companions.Damage(*Squad, 0, 1, true, Revenge);
    TestEqual(TEXT("다른 종에는 복수 미발동"), Revenge, 20.f);

    auto* Machines = Setup({}, {});
    if (!Machines) return false;
    FRunRobotLoadout Body;
    Body.Role = FGameplayTag::RequestGameplayTag(TEXT("Town.Robot.Unit.Crunch"));
    Body.Model = TEXT("GearBoxerGold");
    Body.BonusHP = 10;
    Body.OwnerSlot = 0;
    Body.bAwake = true;
    if (!TestTrue(TEXT("원본 로봇 참가"), Machines->Companions.JoinMonster(*Machines, nullptr, State, Body.Role, 0, Error, &Body))
        || !TestTrue(TEXT("상대 로봇 참가"), Machines->Companions.JoinMonster(*Machines, nullptr, State, Body.Role, 1, Error, &Body, true))) return false;
    const auto Pairs = Machines->Companions.Robots;
    Machines->ResetAutoBattleRuntime();
    Machines->Companions.Robots = Pairs;
    Machines->CombatReport.Robot = Body.Role;
    TestEqual(TEXT("크런치의 외형과 무관하게 성장 체력 적용"), Machines->View.Units[2].HP, 165.f);
    TestEqual(TEXT("크런치 외형 이름 비공개"), Machines->View.Units[2].Unit->RuntimeCharacterName.ToString(), FString(TEXT("크런치")));
    Machines->View.Units[2].Unit->SetActorLocation(Machines->View.Units[1].Unit->GetActorLocation() + FVector(120.f, 0.f, 0.f));
    TestFalse(TEXT("근처 적은 시작 시 크런치를 우선"), Machines->Companions.Allows(*Machines, 1, 0));
    TestTrue(TEXT("근처 적의 크런치 공격은 허용"), Machines->Companions.Allows(*Machines, 1, 2));
    Machines->SimulationTime = 2.;
    TestTrue(TEXT("도발 시간 만료"), Machines->Companions.Allows(*Machines, 1, 0));
    float Damage = 81.f;
    TestFalse(TEXT("치명상이 아니면 보호하지 않음"), Machines->PreventFatal(0, Damage));
    Damage = 1000.f;
    TestTrue(TEXT("복제 측 로봇이 대신 받음"), Machines->PreventFatal(1, Damage));
    Machines->Companions.Finish(*Machines);
    TestTrue(TEXT("상대편의 희생은 본인 정산에서 제외"), Damage == 0.f && !Machines->CombatReport.bRobotSacrificed
        && !Machines->CombatReport.bRobotBroken && Machines->View.Units[2].Unit->IsUnitAlive());
    Damage = 82.f;
    TestTrue(TEXT("본인 치명상과 정확히 일치해도 대신 받음"), Machines->PreventFatal(0, Damage));
    Machines->Companions.Finish(*Machines);
    TestTrue(TEXT("본인 HP 그대로 기체만 완전 파괴"), Damage == 0.f && Machines->CombatReport.bRobotSacrificed
        && Machines->CombatReport.bRobotBroken && Machines->View.Units[0].Unit->GetAttributeSet()->GetHP() == 82.f);
    Damage = 1000.f;
    TestFalse(TEXT("로봇 재희생 불가"), Machines->PreventFatal(0, Damage));
    Machines->Companions.HeartShields.Add(0, 20);
    TestTrue(TEXT("이식 후 첫 치명상에 보호막"), Machines->PreventFatal(0, Damage) && Damage == 0.f
        && Machines->View.Units[0].Unit->GetAttributeSet()->GetShield() == 20.f);
    Damage = 1000.f;
    TestFalse(TEXT("한 전투에 두 번째 이식 보호막 없음"), Machines->PreventFatal(0, Damage));

    return true;
}

#endif
