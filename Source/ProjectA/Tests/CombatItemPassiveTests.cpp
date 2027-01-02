#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Combat/Round/CombatItemPassives.h"
#include "Game/Run/RunEquipmentTypes.h"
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
    const int32 Column = Rows[0].IndexOfByPredicate([](const TCHAR* Name) { return FCString::Strcmp(Name, TEXT("방어도")) == 0; });
    if (!TestTrue(TEXT("방어도 열 확인"), Column != INDEX_NONE)) return false;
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
    int32 CooldownOnly = 0;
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
        TestTrue(*Item.ItemId.ToString(), Motion->RangeCm > 0.f);
        if (Motion->Limit == 0)
        {
            ++CooldownOnly;
            TestTrue(*Item.ItemId.ToString(), Motion->Interval > 0.f && Motion->Cost == 0);
        }
        const int32 Uses = Motion->Limit > 0 ? Motion->Limit : 8;
        for (int32 Use = 0; Use < Uses; ++Use)
        {
            const double Now = Use * Motion->Interval;
            TestTrue(*Item.ItemId.ToString(), State.Use(State.Motion, Now));
            TestFalse(*Item.ItemId.ToString(), State.Use(State.Motion, Now + 0.1));
        }
        TestEqual(*Item.ItemId.ToString(), State.Use(State.Motion, 1000.0), Motion->Limit == 0);
        TestTrue(*Item.ItemId.ToString(), State.EvadePoints >= 0);
    }
    TestEqual(TEXT("상시 이동 속도"), Speed, 49);
    TestEqual(TEXT("조건 가속"), Boost, 8);
    TestEqual(TEXT("기동"), Maneuvers, 27);
    TestEqual(TEXT("재사용 시간만 적용하는 기동"), CooldownOnly, 14);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChillOnlyGearTest, "ProjectA.Combat.Round.Equipment.ChillOnly", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FChillOnlyGearTest::RunTest(const FString& Parameters)
{
    using namespace CombatItemPassives;
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("냉각 검증 월드"), World.Get())) return false;
    FCombatRoundUnitView Hero, Target;
    Hero.Unit = World->SpawnActor<AUnitBase>();
    Target.Unit = World->SpawnActor<AUnitBase>(FVector(200.f, 0.f, 0.f), FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("착용자"), Hero.Unit.Get()) || !TestNotNull(TEXT("공격 대상"), Target.Unit.Get())) return false;
    Hero.UnitId = 1;
    Hero.Command.TargetUnitId = Target.UnitId = 2;
    Target.Statuses.Add({ProjectACombatTags::Status_Chilled, 3, 2});
    FGameplayTagContainer Tags;
    RunItemPassives::AppendTags("Trade_Glacier", Tags);
    RunItemPassives::AppendTags("Accessory_Orange_FrostLord", Tags);
    FState Offense, Defense;
    Offense.Equip(Tags);
    FCombatRoundSkill Hit;
    Hit.Power = 10.f;
    Hit.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Melee);
    AdjustHit(Offense, Defense, Hero, Target, Hit, 0.0, true);
    TestTrue(TEXT("냉각된 적에게도 장화는 냉각 2만 부여한다"), Hit.StatusApplications.Num() == 1
        && Hit.StatusApplications[0].Status == ProjectACombatTags::Status_Chilled
        && Hit.StatusApplications[0].Value == 2);
    TestEqual(TEXT("냉기 외 피해에 불이익이 남지 않는다"), Hit.Power, 10.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemControlWindowTest, "ProjectA.Combat.Round.Equipment.ControlWindows", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemControlWindowTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    CombatItemPassives::FState State;
    const auto Apply = [&State](FGameplayTag Status, double Now, bool bEquipment = true)
    {
        return State.TryApplyControl(Status, bEquipment, Now, 2.f);
    };
    TestTrue(TEXT("첫 스턴이 적용된다"), Apply(Status_Stunned, 0.0));
    TestFalse(TEXT("스턴 보호 시간 중에는 재적용되지 않는다"), Apply(Status_Stunned, 4.99));
    TestTrue(TEXT("보호 시간 중에도 냉각은 적용된다"), Apply(Status_Chilled, 4.99));
    TestTrue(TEXT("스턴 지속시간에 3초를 더한 경계에서 다시 적용된다"), Apply(Status_Stunned, 5.0));
    TestTrue(TEXT("장비 조건이 없는 스턴의 갱신을 유지한다"), Apply(Status_Stunned, 5.1, false));

    CombatItemPassives::FState Guard;
    FGameplayTagContainer Tags;
    RunItemPassives::AppendTags("Armor_Head_Purple_Steadfast", Tags);
    Guard.Equip(Tags);
    TestFalse(TEXT("철가면은 처음 허용된 스턴을 차단한다"), Guard.TryApplyControl(Status_Stunned, true, 9.0, 2.f));
    TestTrue(TEXT("두 번째 스턴은 적용된다"), Guard.TryApplyControl(Status_Stunned, true, 10.0, 2.f));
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArmorGloveEffectTest, "ProjectA.Combat.Round.Equipment.ArmorAndGloves", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FArmorGloveEffectTest::RunTest(const FString& Parameters)
{
    using namespace CombatItemPassives;
    using namespace ProjectACombatTags;
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("갑옷·장갑 효과 검증 월드"), World.Get())) return false;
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
    const auto Wear = [](FState& State, std::initializer_list<FName> Items)
    {
        FGameplayTagContainer Tags;
        for (const FName Item : Items) RunItemPassives::AppendTags(Item, Tags);
        State.Equip(Tags);
        return !Tags.IsEmpty();
    };
    const auto Active = [](const TCHAR* Name) { return FGameplayTag::RequestGameplayTag(Name); };
    FState Nobody;
    FCombatRoundSkill Shot;
    Shot.SkillId = TEXT("Shot");
    Shot.Kind = ECombatRoundSkillKind::Projectile;
    Shot.EffectTags.AddTag(Skill_Shape_Projectile);
    FCombatRoundSkill Strike;
    Strike.SkillId = TEXT("Strike");
    Strike.EffectTags.AddTag(Skill_Attack_Melee);
    FCombatRoundSkill Thrust = Strike;
    Thrust.SkillId = TEXT("Thrust");
    FCombatRoundSkill Bolt;
    Bolt.SkillId = TEXT("Bolt");
    Bolt.Kind = ECombatRoundSkillKind::Projectile;
    Bolt.EffectTags.AddTag(Skill_Attack_Magic);
    Bolt.EffectTags.AddTag(Skill_Shape_Projectile);
    Bolt.EffectTags.AddTag(Active(TEXT("Skill.Active.Bolt")));
    FCombatRoundSkill Heal;
    Heal.SkillId = TEXT("Heal");
    Heal.EffectTags.AddTag(Skill_Effect_Heal);
    Heal.EffectTags.AddTag(Active(TEXT("Skill.Active.Heal")));
    // One cast: begin, optionally walk, land the first hit before or after the cast ends.
    // 시전 한 번: 시작하고, 필요하면 걷고, 시전이 끝나기 전이나 뒤에 첫 적중을 처리합니다.
    const auto Cast = [&](FState& State, const FCombatRoundSkill& Skill, float Walked = 0.f, bool bHitAfterCast = false)
    {
        FCombatRoundSkill Hit = Skill;
        Hit.Power = 10.f;
        BeginCast(State, Hero, Hit, 0.0);
        State.Walked = Walked;
        if (!bHitAfterCast) AdjustHit(State, Nobody, Hero, Target, Hit, 0.0, true);
        FinishCast(State, Hero, Hit, 0.0);
        if (bHitAfterCast) AdjustHit(State, Nobody, Hero, Target, Hit, 0.0, true);
        return Hit.Power;
    };

    FState Hunter;
    if (!TestTrue(TEXT("여름 사냥복 로드"), Wear(Hunter, {TEXT("Common_Body_Cloth")}))) return false;
    TestEqual(TEXT("2m 미만 도보는 보너스 없음"), Cast(Hunter, Shot, 199.f), 10.f);
    TestEqual(TEXT("2m 도보 후 직사 첫 직격 +5"), Cast(Hunter, Shot, 200.f), 15.f);
    TestEqual(TEXT("시전이 끝난 뒤 맞는 화살에도 적용"), Cast(Hunter, Shot, 250.f, true), 15.f);
    TestEqual(TEXT("공격하면 거리 초기화"), Cast(Hunter, Shot), 10.f);
    TestEqual(TEXT("근접 공격에는 적용하지 않음"), Cast(Hunter, Strike, 300.f), 10.f);

    FState Gladiator;
    if (!TestTrue(TEXT("검투사의 건틀릿 로드"), Wear(Gladiator, {TEXT("Armor_Hands_Blue_StrAgi")}))) return false;
    TestEqual(TEXT("첫 근접 액티브"), Cast(Gladiator, Strike), 10.f);
    TestEqual(TEXT("다른 근접 액티브로 교대하면 +6"), Cast(Gladiator, Thrust), 16.f);
    TestEqual(TEXT("같은 액티브 반복은 보너스 없음"), Cast(Gladiator, Thrust), 10.f);
    Cast(Gladiator, Shot);
    TestEqual(TEXT("근접이 아닌 액티브를 사이에 쓰면 끊김"), Cast(Gladiator, Strike), 10.f);

    FState Magician;
    if (!TestTrue(TEXT("마술사의 흰 장갑 로드"), Wear(Magician, {TEXT("Armor_Hands_Blue_IntAgi")}))) return false;
    Magician.Extra.SpellActives.AddTag(Active(TEXT("Skill.Active.Heal")));
    TestEqual(TEXT("첫 공격 주문"), Cast(Magician, Bolt), 10.f);
    BeginCast(Magician, Hero, Heal, 0.0);
    TestEqual(TEXT("공격 주문 다음 회복 주문의 첫 회복 +6"), SupportBonus(Magician, Heal, false), 6.f);
    TestEqual(TEXT("같은 시전의 두 번째 회복은 보너스 없음"), SupportBonus(Magician, Heal, false), 0.f);
    FinishCast(Magician, Hero, Heal, 0.0);
    TestEqual(TEXT("지원 주문 다음 공격 주문의 첫 피해 +6"), Cast(Magician, Bolt, 0.f, true), 16.f);
    TestEqual(TEXT("공격 주문 반복은 보너스 없음"), Cast(Magician, Bolt), 10.f);

    FState Rune;
    if (!TestTrue(TEXT("룬을 새긴 팔목대 로드"), Wear(Rune, {TEXT("Armor_Hands_Blue_IntHP")}))) return false;
    FCombatRoundSkill Empowered = Bolt;
    Empowered.Power = 10.f;
    Empowered.Variant.ProjectileCount = 3;
    Empowered.Variant.PierceCount = 1;
    Empowered.Variant.ChainCount = 2;
    Empowered.Variant.bFork = true;
    FocusBolt(Rune, Empowered);
    TestEqual(TEXT("MP가 충분하면 마력탄 경로 유지"), Empowered.Variant.ProjectileCount, 3);
    Rune.Extra.bRuneBolt = true;
    FocusBolt(Rune, Empowered);
    TestTrue(TEXT("강화된 마력탄은 추가 탄·관통·분열·연쇄를 잃음"), Empowered.Variant.ProjectileCount == 1
        && Empowered.Variant.PierceCount == 0
        && Empowered.Variant.ChainCount == 0
        && !Empowered.Variant.bFork);
    AdjustHit(Rune, Nobody, Hero, Target, Empowered, 0.0, false);
    TestEqual(TEXT("강화된 마력탄의 첫 직접 피해 +12"), Empowered.Power, 22.f);

    FState Grip;
    if (!TestTrue(TEXT("막음쇠 장갑 로드"), Wear(Grip, {TEXT("Common_Hands_Grip")}))) return false;
    FCombatRoundSkill Brace;
    Brace.EffectTags.AddTag(Skill_Effect_Shield);
    Brace.EffectTags.AddTag(Active(TEXT("Skill.Active.Brace")));
    FCombatRoundSkill Blow;
    Blow.Power = 100.f;
    const TArray<FRunEquipmentVisual> NoGear;
    MitigatePhysicalHit(NoGear, &Grip, Hero, Blow, 0.0);
    TestEqual(TEXT("방패가 없으면 피해 감소 없음"), Blow.Power, 100.f);
    TestEqual(TEXT("방패 액티브가 아니면 보호막 보너스 없음"), SupportBonus(Grip, Brace, true), 0.f);
    FGameplayTagContainer Shield;
    Shield.AddTag(Active(TEXT("Item.Weapon.Shield")));
    Shield.AddTag(Active(TEXT("Skill.Active.Brace")));
    Grip.EquipActives(Shield);
    MitigatePhysicalHit(NoGear, &Grip, Hero, Blow, 0.0);
    TestEqual(TEXT("방패 장착 시 방어도 +5"), Blow.Power, 100.f * RunArmorRules::DamageScale(5.f), 0.001f);
    TestEqual(TEXT("방패 지원 액티브로 자신에게 주는 보호막 +6"), SupportBonus(Grip, Brace, true), 6.f);
    TestEqual(TEXT("동료에게 주는 보호막에는 보너스 없음"), SupportBonus(Grip, Brace, false), 0.f);

    FState Dusk;
    if (!TestTrue(TEXT("저무는 태양 로드"), Wear(Dusk, {TEXT("Common_Body_Dusk")}))) return false;
    const UAS_Unit* Stats = Hero.Unit->GetAttributeSet();
    Leech(Dusk, Hero, 20.f, 1.0);
    TestEqual(TEXT("흡혈의 절반만 회복"), Stats->GetHP(), 60.f);
    TestEqual(TEXT("나머지 절반은 보호막"), Stats->GetShield(), 10.f);
    Leech(Dusk, Hero, 20.f, 2.0);
    TestEqual(TEXT("HP가 절반을 넘으면 전환하지 않음"), Stats->GetHP(), 80.f);
    Tick(Dusk, Hero, 5.9);
    TestEqual(TEXT("5초 전에는 보호막 유지"), Stats->GetShield(), 10.f);
    Tick(Dusk, Hero, 6.0);
    TestEqual(TEXT("5초 뒤 전환한 보호막 만료"), Stats->GetShield(), 0.f);
    return true;
}

#endif
