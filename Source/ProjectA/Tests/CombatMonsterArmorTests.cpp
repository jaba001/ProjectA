#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunItemHitRules.h"
#include "Tests/ProjectATestWorld.h"
#include "Unit/UnitBase.h"

namespace CombatMonsterArmorTests
{
    AUnitBase* SpawnUnit(UWorld& World, const FVector& Position, bool bEnemy)
    {
        FActorSpawnParameters Args;
        Args.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AUnitBase* Unit = World.SpawnActor<AUnitBase>(Position, FRotator::ZeroRotator, Args);
        if (!Unit) return nullptr;
        Unit->SetTeam(bEnemy ? ETeam::Enemy : ETeam::Player);
        UAbilitySystemComponent* ASC = Unit->GetAbilitySystemComponent();
        ASC->InitAbilityActorInfo(Unit, Unit);
        ASC->AddAttributeSetSubobject(Unit->GetAttributeSet());
        Unit->GetAttributeSet()->InitMaxHP(10000.f);
        Unit->GetAttributeSet()->InitHP(10000.f);
        return Unit;
    }

    FCombatRoundUnitView MakeEntry(AUnitBase& Unit, int32 UnitId, bool bEnemy)
    {
        FCombatRoundUnitView Entry;
        Entry.UnitId = UnitId;
        Entry.Unit = &Unit;
        Entry.HP = 10000.f;
        Entry.bEnemy = bEnemy;
        Unit.UnitIndex = UnitId;
        return Entry;
    }

    FCombatRoundSkill MakeHit(const FGameplayTag& Attack)
    {
        FCombatRoundSkill Hit;
        Hit.Power = 100.f;
        Hit.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Damage);
        Hit.EffectTags.AddTag(Attack);
        return Hit;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatMonsterArmorTest, "ProjectA.Combat.Monster.Armor", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatMonsterArmorTest::RunTest(const FString& Parameters)
{
    using namespace CombatMonsterArmorTests;
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("방어도 판정용 월드"), World.Get())) return false;
    ACombatRoundCoordinator* Round = World->SpawnActor<ACombatRoundCoordinator>();
    AUnitBase* Hero = SpawnUnit(*World.Get(), FVector(0.f, 0.f, 100.f), false);
    AUnitBase* Golem = SpawnUnit(*World.Get(), FVector(150.f, 0.f, 100.f), true);
    if (!TestTrue(TEXT("조정자와 전투 유닛"), Round && Hero && Golem)) return false;
    Round->bAutoBattle = true;
    Round->View.Phase = ECombatRoundPhase::Resolving;
    Round->View.Units = {MakeEntry(*Hero, 1, false), MakeEntry(*Golem, 2, true)};
    Round->Actions.SetNum(2);
    Round->ResetAutoBattleRuntime();
    double Now = 1.0;
    const auto Damage = [&](const FCombatRoundSkill& Hit)
    {
        Now += 1.0;
        Round->SimulationTime = Now;
        CombatItemPassives::BeginCast(Round->Passives[0], Round->View.Units[0], Hit, Now);
        const float Before = Golem->GetAttributeSet()->GetHP();
        Round->ApplyHit(Hero, Golem, Hit);
        return Before - Golem->GetAttributeSet()->GetHP();
    };

    const float Physical = Damage(MakeHit(ProjectACombatTags::Skill_Attack_Melee));
    const float Magic = Damage(MakeHit(ProjectACombatTags::Skill_Attack_Magic));
    if (!TestTrue(TEXT("방어도 없는 몬스터가 피해를 받는다"), Physical > 0.f && Magic > 0.f)) return false;
    Golem->NaturalArmor = 60.f;
    TestEqual(TEXT("방어도 60은 일반 피해를 100/160으로 줄인다"), Damage(MakeHit(ProjectACombatTags::Skill_Attack_Melee)), Physical * 100.f / 160.f, 0.6f);
    TestEqual(TEXT("방어도는 마법 피해를 줄이지 않는다"), Damage(MakeHit(ProjectACombatTags::Skill_Attack_Magic)), Magic, 0.6f);
    // The crocodile jaw ignores 33 armor on every second strike in a row. Each hit resolves its own armor ignore.
    // 늪악어 턱검은 이어진 타격의 짝수 번째마다 방어도 33을 무시합니다. 방어 무시는 적중마다 새로 정합니다.
    FGameplayTagContainer Jaw;
    RunItemHitRules::AppendTags(TEXT("Drop_Crocodile_Weapon"), Jaw);
    Round->Passives[0].EquipHitRules(Jaw, URunEquipmentCatalog::GetWeaponSlot(0));
    const auto Strike = [&]()
    {
        FCombatRoundSkill Hit = MakeHit(ProjectACombatTags::Skill_Attack_Melee);
        Hit.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Strike")));
        Hit.DamageWeaponSlot = URunEquipmentCatalog::GetWeaponSlot(0);
        return Damage(Hit);
    };
    TestEqual(TEXT("첫 타격에는 방어 무시가 없다"), Strike(), Physical * 100.f / 160.f, 0.6f);
    TestEqual(TEXT("방어 무시는 몬스터 방어도에도 적용된다"), Strike(), Physical * 100.f / 127.f, 0.6f);
    Golem->NaturalArmor = 20.f;
    TestEqual(TEXT("낮은 방어도도 무시 전에는 피해를 줄인다"), Strike(), Physical * 100.f / 120.f, 0.6f);
    TestEqual(TEXT("방어 무시는 추가 피해로 바뀌지 않는다"), Strike(), Physical, 0.6f);
    Round->CleanupUnits();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatTownEnemyStatusTest, "ProjectA.Combat.Monster.TownStatus", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatTownEnemyStatusTest::RunTest(const FString& Parameters)
{
    using namespace CombatMonsterArmorTests;
    using namespace ProjectACombatTags;
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("마을 상태이상 판정용 월드"), World.Get())) return false;
    ACombatRoundCoordinator* Round = World->SpawnActor<ACombatRoundCoordinator>();
    AUnitBase* Units[4] = {};
    for (int32 Index = 0; Index < 4; ++Index) Units[Index] = SpawnUnit(*World.Get(), FVector(200.f * Index, 0.f, 100.f), Index >= 2);
    if (!TestTrue(TEXT("조정자와 전투 유닛"), Round && Units[0] && Units[1] && Units[2] && Units[3])) return false;
    Round->bAutoBattle = true;
    Round->View.Phase = ECombatRoundPhase::Resolving;
    for (int32 Index = 0; Index < 4; ++Index) Round->View.Units.Add(MakeEntry(*Units[Index], Index + 1, Index >= 2));
    Round->Actions.SetNum(4);
    Round->ResetAutoBattleRuntime();
    // Returns the burn that this one hit left on its target.
    // 이번 적중 한 번이 대상에게 남긴 화상을 돌려줍니다.
    const auto Burn = [&](int32 Source, int32 Target, double Now, float Power = 100.f)
    {
        FCombatRoundSkill Hit = MakeHit(Skill_Attack_Melee);
        Hit.Power = Power;
        Round->SimulationTime = Now;
        Round->View.Units[Target].Statuses.Reset();
        CombatItemPassives::BeginCast(Round->Passives[Source], Round->View.Units[Source], Hit, Now);
        Round->ApplyHit(Units[Source], Units[Target], Hit);
        return CombatStatusRules::GetValue(Round->View.Units[Target].Statuses, Status_Burning);
    };

    TestEqual(TEXT("규칙이 없는 전투의 적은 상태이상을 걸지 않는다"), Burn(2, 0, 1.0), 0);
    FRunTownEnemyStatus Rule;
    Rule.StatusTag = Status_Burning;
    Rule.Value = 4;
    Rule.IntervalSeconds = 3.f;
    Round->EnemyHitStatuses = {Rule};
    Round->ResetAutoBattleRuntime();
    TestEqual(TEXT("피해가 없는 적중은 상태이상을 걸지 않는다"), Burn(2, 0, 1.5, 0.f), 0);
    TestEqual(TEXT("적의 직접 적중이 화상을 건다"), Burn(2, 0, 2.0), 4);
    TestEqual(TEXT("다른 적이 맞혀도 같은 대상에게는 간격을 공유한다"), Burn(3, 0, 4.9), 0);
    TestEqual(TEXT("다른 대상은 간격을 따로 센다"), Burn(3, 1, 4.9), 4);
    TestEqual(TEXT("간격이 지나면 다시 건다"), Burn(3, 0, 5.0), 4);
    TestEqual(TEXT("영웅의 적중에는 마을 상태이상이 없다"), Burn(0, 2, 9.0), 0);
    Round->CleanupUnits();
    return true;
}

#endif
