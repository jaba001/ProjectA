#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/Round/CombatAIPlanning.h"
#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatPlanValidator.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Combat/Round/CombatStatusSettings.h"
#include "Components/SkeletalMeshComponent.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunItemPassives.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunWeaponActives.h"
#include "Tests/ProjectATestWorld.h"
#include "Unit/UnitBase.h"
#include <limits>

namespace CombatSkillHasteTests
{
    // A coordinator row without a running combat: enough for the charge and cast clocks, which only read the view and runtime arrays.
    // 전투를 시작하지 않은 조정자 행이며 뷰와 런타임 배열만 읽는 충전·시전 시계를 확인하기에 충분합니다.
    AUnitBase* SpawnUnit(UWorld* World, bool bEnemy, float Agility, FVector Location)
    {
        FActorSpawnParameters Args;
        Args.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AUnitBase* Unit = World->SpawnActor<AUnitBase>(Location, FRotator::ZeroRotator, Args);
        if (!Unit) return nullptr;
        Unit->SetTeam(bEnemy ? ETeam::Enemy : ETeam::Player);
        UAbilitySystemComponent* ASC = Unit->GetAbilitySystemComponent();
        ASC->InitAbilityActorInfo(Unit, Unit);
        ASC->AddAttributeSetSubobject(Unit->GetAttributeSet());
        Unit->GetAttributeSet()->InitMaxHP(100.f);
        Unit->GetAttributeSet()->InitHP(100.f);
        ASC->SetNumericAttributeBase(UAS_Unit::GetSpeedAttribute(), Agility);
        return Unit;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatSkillHasteChargeTest, "ProjectA.Combat.SkillHaste.ChargeFollowsCombatSpeed", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatSkillHasteChargeTest::RunTest(const FString& Parameters)
{
    // Pin the per-agility charge so a tuned config cannot move the expected numbers.
    // 설정값을 조정해도 기대 수치가 변하지 않도록 민첩 1당 틱 충전을 1로 고정합니다.
    UProjectAAutoBattleSettings* Settings = GetMutableDefault<UProjectAAutoBattleSettings>();
    TGuardValue<float> PerAgility(Settings->ChargePerAgility, 1.f);
    TestEqual(TEXT("민첩 5의 틱 충전"), CombatRoundRules::ChargePerTick(5.f), 5.f);
    TestEqual(TEXT("민첩 10의 틱 충전"), CombatRoundRules::ChargePerTick(10.f), 10.f);
    TestEqual(TEXT("틱 충전에는 상한이 없음"), CombatRoundRules::ChargePerTick(900.f), 900.f);
    TestEqual(TEXT("속도 0은 최소 틱 충전"), CombatRoundRules::ChargePerTick(0.f), 1.f);
    TestEqual(TEXT("음수 속도는 최소 틱 충전"), CombatRoundRules::ChargePerTick(-8.f), 1.f);
    TestEqual(TEXT("유한하지 않은 속도는 최소 틱 충전"), CombatRoundRules::ChargePerTick(std::numeric_limits<float>::quiet_NaN()), 1.f);
    TestEqual(TEXT("민첩 5의 시간 배율"), CombatRoundRules::SkillTimeScale(5.f), 2.f, 0.0001f);
    TestEqual(TEXT("민첩 7의 시간 배율"), CombatRoundRules::SkillTimeScale(7.f), 1.428571f, 0.0001f);
    TestEqual(TEXT("민첩 10의 시간 배율"), CombatRoundRules::SkillTimeScale(10.f), 1.f, 0.0001f);
    TestEqual(TEXT("민첩 20의 시간 배율"), CombatRoundRules::SkillTimeScale(20.f), 0.5f, 0.0001f);
    Settings->ChargePerAgility = 2.f;
    TestEqual(TEXT("민첩 1당 틱 충전은 설정값을 따름"), CombatRoundRules::ChargePerTick(10.f), 20.f);
    TestEqual(TEXT("설정값이 바뀌면 배율도 바뀜"), CombatRoundRules::SkillTimeScale(10.f), 0.5f, 0.0001f);
    Settings->ChargePerAgility = 1.f;
    // A use spends the gauge and carries at most one tick of the surplus.
    // 사용하면 게이지를 소모하고 남은 충전은 최대 한 틱분만 이월합니다.
    TestEqual(TEXT("게이지 100에 105가 쌓였으면 5 이월"), CombatRoundRules::ChargeAfterUse(105.f, 100.f, 7.f), 5.f);
    TestEqual(TEXT("오래 기다려도 이월은 한 틱분까지"), CombatRoundRules::ChargeAfterUse(300.f, 100.f, 7.f), 7.f);
    TestEqual(TEXT("게이지보다 적은 충전은 0으로"), CombatRoundRules::ChargeAfterUse(90.f, 100.f, 7.f), 0.f);

    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("충전 판정용 월드"), World.Get())) return false;
    ACombatRoundCoordinator* Coordinator = World->SpawnActor<ACombatRoundCoordinator>();
    if (!TestNotNull(TEXT("서버 조정자"), Coordinator)) return false;
    for (const bool bEnemy : {false, true})
    {
        AUnitBase* Unit = CombatSkillHasteTests::SpawnUnit(World.Get(), bEnemy, 10.f, FVector(bEnemy ? 600.f : 0.f, 0.f, 100.f));
        if (!TestNotNull(TEXT("충전 판정용 유닛"), Unit)) return false;
        FCombatRoundUnitView& Entry = Coordinator->View.Units.AddDefaulted_GetRef();
        Entry.UnitId = Coordinator->View.Units.Num();
        Entry.Unit = Unit;
        Entry.HP = 100.f;
        Entry.bEnemy = bEnemy;
        Entry.Speed = Unit->GetCombatSpeed();
        Coordinator->Actions.AddDefaulted();
        Coordinator->Passives.AddDefaulted();
        Coordinator->Charges.AddDefaulted_GetRef().NextTick = CombatRoundRules::ChargeTickSeconds;
    }
    Coordinator->StatusTuning = CombatStatusRules::FTuning();
    FCombatRoundUnitView& Hero = Coordinator->View.Units[0];
    FCombatRoundSkill Skill;
    Skill.CooldownSeconds = 1.2f;
    const auto Gauge = [&](int32 Index) { return Coordinator->GetChargeGauge(Index, Skill); };
    const auto Remaining = [&](int32 Index) { return static_cast<float>(Coordinator->GetRemainingCharge(Index, Skill)); };
    const auto Gathered = [&]() { return Coordinator->Charges[0].Value; };
    // Run the charge clock in simulation steps up to the given time.
    // 충전 시계를 시뮬레이션 단계로 주어진 시각까지 진행합니다.
    const auto AdvanceTo = [&](double Seconds)
    {
        while (Coordinator->SimulationTime + 0.000001 < Seconds)
        {
            Coordinator->SimulationTime += 0.01;
            Coordinator->UpdateChill(0);
            Coordinator->AdvanceSkillCharges();
        }
    };

    // A 1.2-second skill needs gauge 120; the wait is the number of whole ticks at each agility.
    // 1.2초 스킬은 게이지 120이 필요하며 대기 시간은 민첩별 틱 수를 올림한 값입니다.
    TestEqual(TEXT("1.2초 스킬의 게이지"), Gauge(0), 120.f, 0.001f);
    const TPair<float, float> Expected[] = {{0.f, 12.f}, {5.f, 2.4f}, {7.f, 1.8f}, {10.f, 1.2f}, {25.f, 0.5f}};
    for (const TPair<float, float>& Case : Expected)
    {
        Hero.Speed = Case.Key;
        TestEqual(FString::Printf(TEXT("민첩 %g의 남은 충전 시간"), Case.Key), Remaining(0), Case.Value, 0.0001f);
    }

    // Every tick adds the speed of that moment; chill reaches the speed at once and never rewrites gathered charge.
    // 틱마다 그 시점의 속도만큼 충전하며 냉각은 걸리는 즉시 속도에 반영되지만 이미 모은 충전은 바꾸지 않습니다.
    Coordinator->AdvanceUnitStatusBoundary(Hero);
    Coordinator->bAutoBattle = true;
    Coordinator->ChillStacks.SetNum(Coordinator->View.Units.Num());
    TestEqual(TEXT("냉각이 없으면 속도는 민첩 그대로"), Hero.Speed, 10.f);
    AdvanceTo(0.5);
    TestEqual(TEXT("민첩 10은 다섯 틱에 50 충전"), Gathered(), 50.f);
    TestEqual(TEXT("남은 70은 일곱 틱"), Remaining(0), 0.7f, 0.0001f);
    CombatStatusRules::AddValueStatus(Hero.Statuses, ProjectACombatTags::Status_Chilled, 4, Coordinator->StatusTuning);
    Coordinator->UpdateChill(0);
    TestEqual(TEXT("냉각 4가 즉시 속도를 6으로 낮춤"), Hero.Speed, 6.f);
    TestEqual(TEXT("속도가 내려가도 이미 모은 충전은 그대로"), Gathered(), 50.f);
    TestEqual(TEXT("남은 70을 틱 충전 6으로 채우면 열두 틱"), Remaining(0), 1.2f, 0.0001f);
    AdvanceTo(1.0);
    TestEqual(TEXT("냉각 중 다섯 틱은 30 충전"), Gathered(), 80.f);
    CombatStatusRules::AddValueStatus(Hero.Statuses, ProjectACombatTags::Status_Chilled, 20, Coordinator->StatusTuning);
    Coordinator->UpdateChill(0);
    TestEqual(TEXT("냉각이 민첩을 넘어도 속도는 최소값 1"), Hero.Speed, 1.f);
    TestEqual(TEXT("최소 속도는 남은 40에 마흔 틱"), Remaining(0), 4.f, 0.0001f);
    AdvanceTo(1.5);
    TestEqual(TEXT("최소 속도의 다섯 틱은 5 충전"), Gathered(), 85.f);
    TestEqual(TEXT("먼저 건 냉각 4만 1초 뒤 풀림"), CombatStatusRules::GetValue(Hero.Statuses, ProjectACombatTags::Status_Chilled), 20);
    AdvanceTo(2.0);
    TestTrue(TEXT("냉각이 끝나면 표식만 남고 속도가 바로 돌아옴"), CombatStatusRules::CountAilments(Hero.Statuses) == 0 && Hero.Speed == 10.f);
    TestTrue(TEXT("파쇄 표식의 GAS 태그 유지"), Hero.Unit->GetAbilitySystemComponent()->HasMatchingGameplayTag(ProjectACombatTags::Mark_Shatter));
    TestEqual(TEXT("최소 속도 네 틱과 돌아온 속도 한 틱"), Gathered(), 99.f);
    TestEqual(TEXT("돌아온 속도로 남은 21은 세 틱"), Remaining(0), 0.3f, 0.0001f);
    AdvanceTo(2.2);
    TestTrue(TEXT("게이지가 차기 전에는 남은 시간이 양수"), Gathered() == 119.f && Remaining(0) > 0.f);
    AdvanceTo(2.3);
    TestTrue(TEXT("게이지가 찬 틱부터 남은 시간은 0 이하"), Gathered() == 129.f && Remaining(0) <= 0.f);
    Coordinator->bAutoBattle = false;

    // Enemies scale the cooldown first; the clock shifts it in seconds and the equipment credit cuts a share of the result.
    // 적은 쿨타임에 배율을 먼저 적용하며 시계는 초 단위로 더하거나 빼고 장비 충전 보정은 그 결과의 일부를 줄입니다.
    Coordinator->EnemyAttack.ChargeScale = 1.5f;
    TestEqual(TEXT("적은 ChargeScale을 적용한 게이지"), Gauge(1), 180.f, 0.001f);
    TestEqual(TEXT("아군 게이지는 적 ChargeScale과 무관"), Gauge(0), 120.f, 0.001f);
    Coordinator->Passives[1].ChargeCredit = 0.25f;
    TestEqual(TEXT("ChargeCredit은 게이지에서 비율로 차감"), Gauge(1), 135.f, 0.001f);
    FGameplayTagContainer Clock;
    RunItemPassives::AppendTags(TEXT("Trade_GoblinJunk"), Clock);
    CombatItemPassives::FState& Gear = Coordinator->Passives[0];
    Gear.Equip(Clock);
    if (!TestTrue(TEXT("시계 패시브 실데이터 로드"), Gear.Has(TEXT("Clock")))) return false;
    Gear.AttackCount = 2;
    TestEqual(TEXT("시계의 +0.5초는 게이지 50"), Gauge(0), 170.f, 0.001f);
    Gear.AttackCount = 1;
    TestEqual(TEXT("시계의 −1초는 게이지 −100"), Gauge(0), 20.f, 0.001f);
    Skill.CooldownSeconds = 1.f;
    TestEqual(TEXT("시계의 −1초 뒤에도 최소 게이지 10"), Gauge(0), 10.f, 0.001f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatBleedBudgetTest, "ProjectA.Combat.SkillHaste.BleedBudget", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatBleedBudgetTest::RunTest(const FString& Parameters)
{
    using namespace CombatStatusRules;
    TestEqual(TEXT("한 자리 출혈 피해 보존"), BleedDamage(9), 9);
    TestEqual(TEXT("한 자리 출혈 소모"), BleedSpent(9), 1);
    TestEqual(TEXT("경계값 피해"), BleedDamage(10), 10);
    TestEqual(TEXT("경계값 소모"), BleedSpent(10), 2);
    TestEqual(TEXT("홀수 초과량 올림"), BleedDamage(13), 12);
    int32 Total = 0;
    int32 Value = 20;
    for (int32 Attack = 0; Attack < 5; ++Attack)
    {
        Total += BleedDamage(Value);
        Value -= BleedSpent(Value);
    }
    TestEqual(TEXT("재부여 없이 5번 공격한 총 출혈 피해"), Total, 65);
    TestEqual(TEXT("출혈 잔여량"), Value, 10);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatManaRegenTest, "ProjectA.Combat.Mana.RegeneratesFromZero", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatManaRegenTest::RunTest(const FString& Parameters)
{
    UProjectAAutoBattleSettings* Settings = GetMutableDefault<UProjectAAutoBattleSettings>();
    TGuardValue<float> Base(Settings->ManaPerSecond, 0.5f);
    TGuardValue<float> Percent(Settings->ManaMaxPercentPerSecond, 1.f);
    TestEqual(TEXT("최대 MP가 없으면 회복도 없음"), Settings->GetManaPerSecond(0), 0.f);
    TestEqual(TEXT("최대 MP 100은 초당 1.5"), Settings->GetManaPerSecond(100), 1.5f, 0.0001f);

    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("MP 회복용 월드"), World.Get())) return false;
    ACombatRoundCoordinator* Coordinator = World->SpawnActor<ACombatRoundCoordinator>();
    if (!TestNotNull(TEXT("서버 조정자"), Coordinator)) return false;
    // A caster, a small pool, no pool and a fallen caster, each starting the battle at zero.
    // 마법사, 적은 MP, MP 없음, 쓰러진 마법사가 모두 0에서 전투를 시작합니다.
    const int32 MaxMP[] = {100, 2, 0, 100};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(MaxMP); ++Index)
    {
        AUnitBase* Unit = CombatSkillHasteTests::SpawnUnit(World.Get(), Index == 1, 10.f, FVector(Index * 300.f, 0.f, 100.f));
        if (!TestNotNull(TEXT("MP 회복용 유닛"), Unit)) return false;
        if (!TestTrue(TEXT("MP 0에서 시작"), Unit->ConfigureProfession(100.f, MaxMP[Index], {}, 10.f) && Unit->SetCurrentMP(0))) return false;
        if (Index == 3) Unit->Die();
        FCombatRoundUnitView& Entry = Coordinator->View.Units.AddDefaulted_GetRef();
        Entry.UnitId = Index + 1;
        Entry.Unit = Unit;
        Entry.Speed = 10.f;
        Coordinator->Actions.AddDefaulted();
        Coordinator->Passives.AddDefaulted();
        Coordinator->Charges.AddDefaulted_GetRef().NextTick = CombatRoundRules::ChargeTickSeconds;
    }
    const auto AdvanceTo = [Coordinator](double Seconds)
    {
        while (Coordinator->SimulationTime + 0.000001 < Seconds)
        {
            Coordinator->SimulationTime += 0.01;
            Coordinator->AdvanceSkillCharges();
        }
    };
    const auto MP = [Coordinator](int32 Index) { return Coordinator->View.Units[Index].Unit->GetCurrentMP(); };
    AdvanceTo(0.6);
    TestEqual(TEXT("1점이 되기 전에는 0"), MP(0), 0);
    AdvanceTo(0.7);
    TestEqual(TEXT("0.7초에 첫 1점"), MP(0), 1);
    AdvanceTo(2.0);
    TestEqual(TEXT("2초에 3점"), MP(0), 3);
    TestTrue(TEXT("시전 비용 지불"), Coordinator->View.Units[0].Unit->ConsumeMP(3));
    AdvanceTo(4.0);
    TestEqual(TEXT("비용을 낸 뒤 다시 3점 회복"), MP(0), 3);
    AdvanceTo(20.0);
    TestEqual(TEXT("적은 MP는 최대치에서 멈춤"), MP(1), 2);
    TestEqual(TEXT("최대치에서는 다음 시전에 쓸 MP를 쌓지 않음"), Coordinator->Charges[1].Mana, 0.f);
    TestEqual(TEXT("최대 MP가 없으면 0 유지"), MP(2), 0);
    TestEqual(TEXT("쓰러진 유닛은 회복하지 않음"), MP(3), 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatShatterImpactTest, "ProjectA.Combat.Shatter.Impact", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatShatterImpactTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("파쇄 판정용 월드"), World.Get())) return false;
    FCombatRoundView View;
    View.Units.SetNum(3);
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        Entry.UnitId = Index + 1;
        Entry.HP = 100.f;
        Entry.bEnemy = Index != 0;
        Entry.Unit = CombatSkillHasteTests::SpawnUnit(World.Get(), Entry.bEnemy, 10.f, FVector(150.f * Index, 0.f, 100.f));
        if (!TestNotNull(TEXT("파쇄 판정용 유닛"), Entry.Unit.Get())) return false;
        Entry.Unit->UnitIndex = Entry.UnitId;
    }
    FCombatRoundUnitView& Caster = View.Units[0];
    FCombatRoundUnitView& Primary = View.Units[1];
    FCombatRoundUnitView& Nearby = View.Units[2];
    FRunEquipmentVisual Staff;
    TSet<FSoftObjectPath> Replaced;
    TArray<FCombatRoundSkill> Skills;
    FText Error;
    if (!TestTrue(TEXT("유리 겨울 장비 태그"), RunWeaponActives::AppendTags(TEXT("Common_Staff_Rime"), Staff.ItemTags))) return false;
    if (!TestTrue(TEXT("유리 겨울 액티브"), RunWeaponActives::Append({Staff}, Caster, Skills, Replaced, Error))) return false;
    const FCombatRoundSkill* Skill = CombatSkillVariants::Find(Skills, TEXT("Skill.Active.Shatter"), Caster.UnitId);
    if (!TestNotNull(TEXT("서리 파쇄"), Skill)) return false;
    const CombatStatusRules::FTuning Tuning;
    TArray<CombatStatusRules::FChillStack> Stacks;
    CombatStatusRules::AddValueStatus(Primary.Statuses, Status_Chilled, 2, Tuning);
    TestFalse(TEXT("냉각 2는 파쇄 불가"), RunWeaponActives::MeetsTargetRule(View, 0, 1, *Skill));
    CombatStatusRules::AddValueStatus(Primary.Statuses, Status_Chilled, 1, Tuning);
    CombatStatusRules::AddValueStatus(Primary.Statuses, Status_Chilled, 1, Tuning);
    TestEqual(TEXT("여러 번 걸어도 냉각과 표식 한 개씩"), Primary.Statuses.Num(), 2);
    CombatStatusRules::AdvanceChill(Primary.Statuses, Stacks, 0.0, 1.0);
    CombatStatusRules::AdvanceChill(Primary.Statuses, Stacks, 1.0, 1.0);
    CombatStatusRules::SyncOwnedTags(Primary.Unit, Primary.Statuses);
    TestTrue(TEXT("감속이 풀린 표적으로 파쇄 시작 가능"), RunWeaponActives::MeetsTargetRule(View, 0, 1, *Skill));
    CombatStatusRules::AddValueStatus(Nearby.Statuses, Status_Chilled, 3, Tuning);
    CombatStatusRules::Remove(Nearby.Statuses, Status_Chilled);
    CombatStatusRules::AddValueStatus(Nearby.Statuses, Status_Chilled, 2, Tuning);
    const auto Impact = [&](FCombatRoundUnitView& Target)
    {
        FCombatRoundSkill Hit = *Skill;
        Hit.Power = 100.f * Skill->Variant.PowerScale;
        RunWeaponActives::PrepareHit(View, Caster.Unit, Target, Hit);
        RunWeaponActives::AfterHit(View, Caster.Unit, Target, Hit);
        return Hit.Power;
    };
    TestEqual(TEXT("먼저 적중한 파쇄는 강화 위력"), Impact(Primary), 135.f, 0.001f);
    TestFalse(TEXT("소모한 표식은 GAS에서도 해제"), Primary.Unit->GetAbilitySystemComponent()->HasMatchingGameplayTag(Mark_Shatter));
    TestFalse(TEXT("표식 소모 후 같은 대상 재선택 불가"), RunWeaponActives::MeetsTargetRule(View, 0, 1, *Skill));
    TestEqual(TEXT("뒤늦게 적중한 파쇄는 기본 위력"), Impact(Primary), 75.f, 0.001f);
    TestEqual(TEXT("감속 만료 후 중복 적중해도 표식 한 번만 집계"), Primary.ConsumedStatuses.FindRef(Mark_Shatter), 1);
    TestEqual(TEXT("만료된 냉각은 소모량에서 제외"), Primary.ConsumedStatuses.FindRef(Status_Chilled), 0);
    TestEqual(TEXT("주변 적은 자기 표식으로 별도 강화"), Impact(Nearby), 135.f, 0.001f);
    TestEqual(TEXT("주변 적 표식은 별도 집계"), Nearby.ConsumedStatuses.FindRef(Mark_Shatter), 1);
    TestEqual(TEXT("주변 적에게 남은 냉각만 집계"), Nearby.ConsumedStatuses.FindRef(Status_Chilled), 2);
    TestTrue(TEXT("남은 냉각이 3 미만이어도 표식과 함께 소모"), Nearby.Statuses.IsEmpty());
    CombatStatusRules::AddValueStatus(Nearby.Statuses, Status_Chilled, 2, Tuning);
    TestEqual(TEXT("표식 없는 주변 적은 기본 위력"), Impact(Nearby), 75.f, 0.001f);
    TestEqual(TEXT("표식이 없는 적의 냉각은 유지"), CombatStatusRules::GetValue(Nearby.Statuses, Status_Chilled), 2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillPriorityPoisonTest, "ProjectA.Combat.AI.PriorityPoison", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillPriorityPoisonTest::RunTest(const FString& Parameters)
{
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("쌍수 연계 월드"), World.Get())) return false;
    FCombatRoundView View;
    View.Units.SetNum(2);
    CombatPlanValidation::FState State;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FCombatRoundUnitView& Entry = View.Units[Index];
        Entry.UnitId = Index + 1;
        Entry.HP = 100.f;
        Entry.bEnemy = Index != 0;
        Entry.Unit = CombatSkillHasteTests::SpawnUnit(World.Get(), Entry.bEnemy, 10.f, FVector(120.f * Index, 0.f, 100.f));
        if (!TestNotNull(TEXT("쌍수 연계 유닛"), Entry.Unit.Get())) return false;
        Entry.Unit->UnitIndex = Entry.UnitId;
        CombatPlanValidation::FUnit& Unit = State.Units.AddDefaulted_GetRef();
        Unit.UnitId = Entry.UnitId;
        Unit.bAlive = true;
        Unit.bEnemy = Entry.bEnemy;
        Unit.Location = Entry.Unit->GetActorLocation();
    }
    FRunEquipmentVisual Main, Off;
    Main.SlotTag = URunEquipmentCatalog::GetWeaponSlot(0);
    Off.SlotTag = URunEquipmentCatalog::GetWeaponSlot(1);
    Main.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Dagger")));
    Off.ItemTags = Main.ItemTags;
    if (!RunWeaponActives::AppendTags(TEXT("Common_Dagger_Lancet"), Main.ItemTags) || !RunWeaponActives::AppendTags(TEXT("Common_Dagger_Open"), Off.ItemTags)) return false;
    FCombatRoundUnitView& Source = View.Units[0];
    FCombatRoundUnitView& Target = View.Units[1];
    TSet<FSoftObjectPath> Replaced;
    FText Error;
    if (!TestTrue(TEXT("붉은 수술칼과 바늘날"), RunWeaponActives::Append({Main, Off}, Source, State.Skills, Replaced, Error))) return false;
    State.Units[0].SkillIds = Source.SkillIds;
    State.Units[0].MP = 5;
    FRunSkillPriority Setting;
    Setting.Mode = ERunSkillMode::Priority;
    Setting.Order = {TEXT("Skill.Active.Extract"), TEXT("Skill.Active.Cut"), TEXT("Skill.Active.Twin")};
    FCombatAutoChoiceContext Context;
    Context.SkillPriority = &Setting;
    const auto Legal = [&](const FCombatRoundCommand& Command)
    {
        const FCombatRoundSkill* Skill = CombatSkillVariants::Find(State.Skills, Command.SkillId, Source.UnitId);
        return Skill && Command.TargetUnitId == Target.UnitId
            && Skill->MPCost <= State.Units[0].MP
            && RunWeaponActives::MeetsTargetRule(View, 0, 1, *Skill);
    };
    bool bWaiting = false;
    const auto Choose = [&]() { return CombatAIPlanning::ChooseAutoCommand(View, State, 0, Context, Legal, bWaiting).SkillId; };
    if (!TestEqual(TEXT("중독이 없으면 핏줄 긋기부터 선택"), Choose(), Setting.Order[1])) return false;
    FCombatRoundSkill Hit = *CombatSkillVariants::Find(State.Skills, Setting.Order[1], Source.UnitId);
    FGameplayTagContainer Gloves;
    RunItemPassives::AppendTags(TEXT("Common_Hands_Miasma"), Gloves);
    CombatItemPassives::FState Gear;
    Gear.Equip(Gloves);
    CombatItemPassives::ConvertBaseStatuses(Gear, Hit);
    const CombatStatusRules::FTuning Tuning;
    for (const auto& Status : Hit.StatusApplications) CombatStatusRules::AddValueStatus(Target.Statuses, Status.Status, Status.Value, Tuning);
    TestEqual(TEXT("바늘장갑은 기본 출혈을 중독 2로 전환"), CombatStatusRules::GetValue(Target.Statuses, ProjectACombatTags::Status_Poisoned), 2);
    TestEqual(TEXT("중독 2에서 독 뽑기 우선"), Choose(), Setting.Order[0]);
    State.Units[0].MP = 0;
    TestEqual(TEXT("MP가 없으면 이중타격"), Choose(), Setting.Order[2]);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatSkillHasteCastTest, "ProjectA.Combat.SkillHaste.CastClockAndMontage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatSkillHasteCastTest::RunTest(const FString& Parameters)
{
    UProjectAAutoBattleSettings* Settings = GetMutableDefault<UProjectAAutoBattleSettings>();
    TGuardValue<float> PerAgility(Settings->ChargePerAgility, 1.f);
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("시전 시계용 월드"), World.Get())) return false;
    ACombatRoundCoordinator* Coordinator = World->SpawnActor<ACombatRoundCoordinator>();
    AUnitBase* Unit = CombatSkillHasteTests::SpawnUnit(World.Get(), false, 12.5f, FVector(0.f, 0.f, 100.f));
    if (!TestTrue(TEXT("서버 조정자와 유닛"), Coordinator && Unit)) return false;
    FCombatRoundUnitView& Entry = Coordinator->View.Units.AddDefaulted_GetRef();
    Entry.UnitId = 1;
    Entry.Unit = Unit;
    Entry.HP = 100.f;
    Entry.Speed = 12.5f;
    Entry.Command.UnitId = Entry.UnitId;
    Coordinator->Actions.AddDefaulted();
    Coordinator->Passives.AddDefaulted();

    // The action fixes its time scale when it starts and keeps it while the unit's speed changes.
    // 행동은 시작할 때 시간 배율을 고정하며 유닛 속도가 바뀌어도 유지합니다.
    Coordinator->bAutoBattle = true;
    Coordinator->PrepareActionRuntime(0);
    TestEqual(TEXT("민첩 12.5의 행동 시간 배율"), Entry.ActionTimeScale, 0.8f, 0.0001f);
    Entry.Speed = 5.f;
    TestEqual(TEXT("행동 중 속도가 바뀌어도 진행 중인 배율 유지"), Entry.ActionTimeScale, 0.8f, 0.0001f);

    // Authored 0.5s windup, a strike 0.25s later and a 0.2s weapon trace window are reached at real 0.4s, 0.6s and 0.56s.
    // 작성값 선딜 0.5초, 0.25초 뒤 타격, 0.2초 무기 판정 구간은 실제 0.4초, 0.6초, 0.56초에 도달합니다.
    Coordinator->Actions[0].PhaseStarted = 1.0;
    Coordinator->Actions[0].MontageStartedAt = 1.0;
    const auto CastElapsedAt = [&](double RealSeconds)
    {
        Coordinator->SimulationTime = 1.0 + RealSeconds;
        Coordinator->MontageClock = 1.0 + RealSeconds;
        return Coordinator->GetCastElapsed(0);
    };
    TestEqual(TEXT("실제 0.4초에 선딜 0.5초 도달"), CastElapsedAt(0.4), 0.5, 0.0001);
    TestEqual(TEXT("실제 0.6초에 선딜 + 타격 간격 0.75초 도달"), CastElapsedAt(0.6), 0.75, 0.0001);
    TestEqual(TEXT("실제 0.56초에 무기 판정 구간 끝 0.7초 도달"), CastElapsedAt(0.56), 0.7, 0.0001);
    Coordinator->SimulationTime = 3.0;
    Coordinator->MontageClock = 1.2;
    TestEqual(TEXT("누적 시뮬레이션은 보이는 몽타주 시간까지만 반영"), Coordinator->GetCastElapsed(0), 0.25, 0.0001);

    Coordinator->PrepareActionRuntime(0);
    TestEqual(TEXT("다음 행동은 바뀐 속도 5의 배율 2로 시작"), Entry.ActionTimeScale, 2.f, 0.0001f);
    Coordinator->bAutoBattle = false;
    Entry.Speed = 25.f;
    Coordinator->PrepareActionRuntime(0);
    TestEqual(TEXT("수동 라운드는 배율 1"), Entry.ActionTimeScale, 1.f);
    Coordinator->Actions[0].PhaseStarted = 1.0;
    Coordinator->Actions[0].MontageStartedAt = 1.0;
    TestEqual(TEXT("수동 라운드의 시전 시간은 실제 시간"), CastElapsedAt(0.4), 0.4, 0.0001);

    // The montage of one cast plays in length × scale: synced spells keep the release pose on the hasted windup.
    // 한 번의 시전 몽타주는 길이 × 배율 동안 재생하며 발동 자세를 맞추는 주문은 가속된 선딜에 발동 자세를 유지합니다.
    UClass* Mage = LoadClass<AUnitBase>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/Unit/BP_MageUnit.BP_MageUnit_C"));
    const USkillDefinitionDataAsset* Asset = LoadObject<USkillDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/DrGame/ProjectileHitVFX/DA_DrGame_ProjectileHitVFX_MagicLanceShuriken"));
    FCombatRoundSkill Spell;
    FText Error;
    if (!TestTrue(TEXT("마법사와 투사체 주문 에셋"), Mage && Asset && Asset->ResolveRoundSkill(Spell, Error) && Spell.CastMontage)) return false;
    UAnimMontage* Montage = Spell.CastMontage;
    const int32 Section = Montage->GetSectionIndex(AUnitBase::SpellReleaseSection);
    if (!TestTrue(TEXT("주문 몽타주의 발동 섹션"), Section > 0)) return false;
    const float Release = Montage->CompositeSections[Section].GetTime();
    const float Length = Montage->GetPlayLength();
    const float SavedRate = Montage->RateScale;
    const float Scale = 0.8f;
    const float Windup = 0.5f * Scale;
    for (const bool bSync : {true, false})
    {
        FActorSpawnParameters Args;
        Args.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AUnitBase* Caster = World->SpawnActor<AUnitBase>(Mage, FVector(bSync ? 400.f : 800.f, 0.f, 100.f), FRotator::ZeroRotator, Args);
        if (!TestNotNull(TEXT("마법사 유닛"), Caster)) return false;
        // Actor initialization enables the multicast that plays the montage in this isolated world.
        // 격리 월드에서 액터를 초기화해야 몽타주 재생 멀티캐스트가 실행됩니다.
        if (bSync) World->InitializeActorsForPlay(FURL(), false);
        Caster->SetRoundCastMontage(Montage, true, bSync ? Windup : -1.f, Scale);
        USkeletalMeshComponent* Body = Caster->GetMesh();
        UAnimInstance* Anim = Body ? Body->GetAnimInstance() : nullptr;
        FAnimMontageInstance* Instance = Anim ? Anim->GetActiveInstanceForMontage(Montage) : nullptr;
        if (!TestNotNull(TEXT("가속된 시전 몽타주 시작"), Instance)) return false;
        const float ExpectedRate = bSync ? Release / (Windup * SavedRate) : 1.f / Scale;
        TestEqual(bSync ? TEXT("주문은 가속된 선딜에 발동 자세를 맞춤") : TEXT("판정 시각을 따로 가진 공격은 재생 속도 1/배율"), Instance->GetPlayRate(), ExpectedRate, 0.001f);
        const int32 WindupSteps = FMath::RoundToInt(Windup * 100.f);
        int32 Steps = 0;
        while (Caster->HasRoundCastMontageInstance() && Steps < 400)
        {
            ++Steps;
            Body->TickAnimation(0.01f, false);
            if (!bSync || Steps != WindupSteps) continue;
            Instance = Anim->GetActiveInstanceForMontage(Montage);
            if (!TestNotNull(TEXT("발동 시각에 몽타주 재생 중"), Instance)) return false;
            TestEqual(TEXT("가속된 선딜에 발동 자세 도달"), Instance->GetPosition(), Release, 0.002f);
            Caster->BeginRoundSpellRecovery(Windup);
        }
        TestEqual(bSync ? TEXT("주문 몽타주 전체가 길이 × 배율 동안 재생") : TEXT("공격 몽타주 전체가 길이 × 배율 동안 재생"), Steps * 0.01f, Length * Scale / SavedRate, 0.03f);
        TestEqual(TEXT("공유 몽타주 에셋의 재생 속도는 그대로"), Montage->RateScale, SavedRate);
    }
    return true;
}

#endif
