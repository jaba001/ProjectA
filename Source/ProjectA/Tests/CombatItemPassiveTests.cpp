#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Combat/Round/CombatItemPassives.h"
#include "Game/Run/RunItemCatalog.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "Tests/ProjectATestWorld.h"
#include "Types/ProjectACsv.h"
#include "Unit/UnitBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemStatColumnTest, "ProjectA.Run.Shop.ItemStatColumns", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemStatColumnTest::RunTest(const FString& Parameters)
{
    FString Csv;
    if (!TestTrue(TEXT("아이템 수치 열 읽기"), ProjectACsv::LoadDataCatalog(TEXT("ITEM_DESIGN_DRAFT.csv"), Csv))) return false;
    const FCsvParser Parser(MoveTemp(Csv));
    const auto& Rows = Parser.GetRows();
    if (!TestTrue(TEXT("첫 상품이 헤더와 같은 열 수를 가짐"), Rows.Num() > 1 && Rows[1].Num() == Rows[0].Num())) return false;
    const int32 Column = Rows[0].IndexOfByPredicate([](const TCHAR* Name) { return FCString::Strcmp(Name, TEXT("물리 피해 감소")) == 0; });
    if (!TestTrue(TEXT("물리 피해 감소 열 확인"), Column != INDEX_NONE)) return false;
    const auto MakeRow = [](const TArray<const TCHAR*>& Fields)
    {
        return FString::JoinBy(Fields, TEXT(","), [](const TCHAR* Field)
        {
            return TEXT("\"") + FString(Field).Replace(TEXT("\""), TEXT("\"\"")) + TEXT("\"");
        });
    };
    TArray<const TCHAR*> Row = Rows[1];
    TArray<FRunItemDefinition> Items;
    FText Error;
    Row[Column] = TEXT("1%2");
    TestFalse(TEXT("중간에 들어간 백분율 기호를 제거해 12로 해석하지 않음"), RunItemCatalog::LoadFromString(MakeRow(Rows[0]) + TEXT("\n") + MakeRow(Row), Items, nullptr, Error));
    TestTrue(TEXT("수치 형식 오류를 알림"), Error.ToString().Contains(TEXT("수치 열")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemPassiveBudgetTest, "ProjectA.Combat.Round.Equipment.PassiveBudget", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemPassiveBudgetTest::RunTest(const FString& Parameters)
{
    using namespace CombatItemPassives;
    TArray<FRunItemDefinition> Items;
    FText Error;
    if (!RunItemCatalog::Load(Items, nullptr, Error))
    {
        AddError(Error.ToString());
        return false;
    }
    int32 Speed = 0;
    int32 Boost = 0;
    int32 Evasion = 0;
    int32 Maneuvers = 0;
    for (const auto& Item : Items)
    {
        FState State;
        State.Equip(Item.Tags);
        if (State.BaseSpeed > 0.f) ++Speed;
        if (State.Boost > 0.f) ++Boost;
        const FRule* Motion = RunItemPassives::Find(State.Motion);
        if (!Motion) continue;
        if (Motion->Cost > 0) ++Evasion;
        else ++Maneuvers;
        TestTrue(*Item.ItemId.ToString(), Motion->Limit > 0 && Motion->RangeCm > 0.f);
        for (int32 Use = 0; Use < Motion->Limit; ++Use)
        {
            const double Now = Use * Motion->Interval;
            TestTrue(*Item.ItemId.ToString(), State.Use(State.Motion, Now));
            TestFalse(*Item.ItemId.ToString(), State.Use(State.Motion, Now + 0.1));
        }
        TestFalse(*Item.ItemId.ToString(), State.Use(State.Motion, 1000.0));
        TestTrue(*Item.ItemId.ToString(), State.EvadePoints >= 0);
    }
    TestEqual(TEXT("상시 이동 속도"), Speed, 49);
    TestEqual(TEXT("조건 가속"), Boost, 8);
    TestEqual(TEXT("기동"), Maneuvers, 17);
    TestEqual(TEXT("회피"), Evasion, 9);
    FGameplayTagContainer Tags;
    RunItemPassives::AppendTags("Common_Feet_Roll", Tags);
    RunItemPassives::AppendTags("Common_Feet_Blink", Tags);
    FState Changes;
    Changes.Equip(Tags);
    TestTrue(TEXT("첫 구르기"), Changes.Use("Roll", 0.0));
    TestFalse(TEXT("신발 교체로 점수를 충전할 수 없음"), Changes.Use("Blink", 10.0));
    TestFalse(TEXT("구르기 5초 제한"), Changes.Use("Roll", 4.99));
    TestTrue(TEXT("두 번째 구르기"), Changes.Use("Roll", 5.0));
    TestEqual(TEXT("남은 회피 점수"), Changes.EvadePoints, 0);
    TestTrue(TEXT("첫 반격 기회"), Changes.ConfirmEvade(7, true, 1.0));
    TestFalse(TEXT("다른 적을 피해도 6초 동안 재충전 불가"), Changes.ConfirmEvade(9, false, 5.0));
    TestEqual(TEXT("반격 대상 유지"), Changes.EvadedCasterId, 7);
    TestEqual(TEXT("기회 연장 금지"), Changes.EvadedUntil, 6.0);
    TestTrue(TEXT("공유 쿨타임 이후 다시 반격"), Changes.ConfirmEvade(9, false, 7.0));
    TestFalse(TEXT("30초 전투의 세 번째 구르기 차단"), Changes.Use("Roll", 30.0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemControlWindowTest, "ProjectA.Combat.Round.Equipment.ControlWindows", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemControlWindowTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    CombatItemPassives::FState State;
    const auto Apply = [&State](FGameplayTag Status, double Now, bool bEquipment = true)
    {
        return State.TryApplyControl(Status, bEquipment, Now, 2.f, 5.f);
    };
    TestTrue(TEXT("빙결이 적용된다"), Apply(Status_Frozen, 0.0));
    TestFalse(TEXT("빙결 후 공통 제한 중에는 스턴을 막는다"), Apply(Status_Stunned, 7.99));
    TestFalse(TEXT("공통 제한이 끝나도 빙결 자체의 제한을 지킨다"), State.CanFreeze(8.0));
    TestTrue(TEXT("빙결 후 9초 경계에서 다시 적용된다"), Apply(Status_Frozen, 9.0));
    TestTrue(TEXT("빙결 후 공통 제한이 끝나면 스턴을 허용한다"), Apply(Status_Stunned, 17.0));
    TestFalse(TEXT("스턴 후 공통 제한은 냉각으로 인한 빙결도 막는다"), State.CanFreeze(21.99));
    TestTrue(TEXT("스턴 지속시간에 3초를 더한 경계에서 빙결이 가능하다"), State.CanFreeze(22.0));
    TestTrue(TEXT("공통 제한은 화상을 막지 않는다"), Apply(Status_Burning, 21.99));
    TestTrue(TEXT("장비 조건이 없는 스턴의 갱신을 유지한다"), Apply(Status_Stunned, 21.99, false));

    CombatItemPassives::FState Guard;
    FGameplayTagContainer Tags;
    RunItemPassives::AppendTags("Armor_Head_Purple_Steadfast", Tags);
    Guard.Equip(Tags);
    TestTrue(TEXT("철가면은 빙결을 막지 않는다"), Guard.TryApplyControl(Status_Frozen, true, 0.0, 2.f, 5.f));
    TestFalse(TEXT("철가면은 처음 허용된 스턴을 차단한다"), Guard.TryApplyControl(Status_Stunned, true, 9.0, 2.f, 5.f));
    TestTrue(TEXT("두 번째 스턴은 적용된다"), Guard.TryApplyControl(Status_Stunned, true, 10.0, 2.f, 5.f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemPassiveContactTest, "ProjectA.Combat.Round.Equipment.Contact", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemPassiveContactTest::RunTest(const FString& Parameters)
{
    using namespace CombatItemPassives;
    using namespace ProjectACombatTags;
    FState State;
    FGameplayTagContainer Tags;
    RunItemPassives::AppendTags("Common_Feet_Rush", Tags);
    RunItemPassives::AppendTags("Common_Hands_Wick", Tags);
    State.Equip(Tags);
    State.WalkStart = 3.0;
    TestEqual(TEXT("첫 접근 가속"), State.SpeedScale(3.0), 1.35f);
    TestEqual(TEXT("2초 후 도보"), State.SpeedScale(5.0), 1.08f);
    State.ChargeCredit = 0.3f;
    TestTrue(TEXT("첫 물리 적중"), State.Use("BurnHit", 1.0));
    TestFalse(TEXT("재발동 제한"), State.Use("BurnHit", 6.9));
    TestTrue(TEXT("내부 쿨타임 경과"), State.Use("BurnHit", 7.0));
    TestEqual(TEXT("무기 충전 유지"), State.ChargeCredit, 0.3f);
    FCombatRoundSkill Skill;
    Add(Skill, Status_Burning, 3);
    Add(Skill, Status_Burning, 1);
    TestEqual(TEXT("같은 태그 한 번 적용"), Skill.StatusApplications.Num(), 1);
    TestEqual(TEXT("화상 합계"), Skill.StatusApplications[0].Value, 4);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWheatFieldSpecialtyTest, "ProjectA.Combat.Round.Equipment.WheatFieldSpecialties", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWheatFieldSpecialtyTest::RunTest(const FString& Parameters)
{
    using namespace CombatItemPassives;
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("황금밀밭 특산품 검증 월드"), World.Get())) return false;
    FCombatRoundUnitView Hero, Target;
    Hero.Unit = World->SpawnActor<AUnitBase>();
    Target.Unit = World->SpawnActor<AUnitBase>(FVector(200.f, 0.f, 0.f), FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("착용자"), Hero.Unit.Get()) || !TestNotNull(TEXT("공격 대상"), Target.Unit.Get())) return false;
    Hero.UnitId = 1;
    Hero.Command.TargetUnitId = Target.UnitId = 2;
    Hero.HP = 50.f;
    UAbilitySystemComponent* ASC = Hero.Unit->GetAbilitySystemComponent();
    ASC->InitAbilityActorInfo(Hero.Unit, Hero.Unit);
    ASC->AddAttributeSetSubobject(Hero.Unit->GetAttributeSet());
    Hero.Unit->GetAttributeSet()->InitMaxHP(100.f);
    Hero.Unit->GetAttributeSet()->InitHP(Hero.HP);
    FGameplayTagContainer Tags;
    RunItemPassives::AppendTags("Local_Basic", Tags);
    RunItemPassives::AppendTags("Trade_Basic", Tags);
    FState Offense, Defense;
    Offense.Equip(Tags);

    // The first cast misses. The ring counts casts, the gloves count successful casts only.
    // 첫 공격은 빗나갑니다. 반지는 시전 횟수를, 장갑은 적중한 공격 횟수만 셉니다.
    for (int32 CastIndex = 1; CastIndex <= 10; ++CastIndex)
    {
        FCombatRoundSkill Hit;
        Hit.Power = 10.f;
        Hit.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Melee);
        BeginCast(Offense, Hero, Hit, CastIndex);
        if (CastIndex > 1) AdjustHit(Offense, Defense, Hero, Target, Hit, CastIndex, true);
        FinishCast(Offense, Hero, Hit, CastIndex);
        ResolveAttackHits(Offense, Hero, CastIndex);
        TestEqual(FString::Printf(TEXT("%d번째 공격의 반지 피해 보정"), CastIndex), Hit.Power, CastIndex == 4 || CastIndex == 8 ? 12.f : 10.f);
        TestEqual(FString::Printf(TEXT("%d번째 공격 후 장갑 회복과 횟수 제한"), CastIndex), Hero.HP, CastIndex < 4 ? 50.f : CastIndex < 7 ? 55.f : 60.f);
    }
    return true;
}

#endif
