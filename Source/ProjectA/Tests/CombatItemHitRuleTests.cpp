#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatStatusRules.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemHitRules.h"
#include "Game/Run/RunItemPassives.h"
#include "Misc/AutomationTest.h"
#include "Tests/ProjectATestWorld.h"
#include "Unit/PlayerUnit.h"

namespace CombatItemHitRuleTests
{
    using namespace CombatItemPassives;

    // One wearer of a single item and the hits it lands, without the rest of the combat pipeline.
    // 아이템 하나를 착용한 유닛과 그 적중만을 전투 흐름 없이 재현합니다.
    struct FWearer
    {
        FState State;
        FCombatRoundUnitView Unit;
        FCombatRoundSkill Skill;
        double Now = 0.0;

        FWearer(FName ItemId, const TCHAR* SkillTag, int32 Ammo, FGameplayTag Slot)
        {
            FGameplayTagContainer Tags;
            RunItemHitRules::AppendTags(ItemId, Tags);
            State.EquipHitRules(Tags, URunEquipmentCatalog::GetWeaponSlot(0));
            Unit.UnitId = 1;
            Skill.Power = 10.f;
            Skill.AmmoCost = Ammo;
            Skill.DamageWeaponSlot = Slot;
            Skill.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(SkillTag));
        }

        void Cast()
        {
            BeginCast(State, Unit, Skill, ++Now);
        }

        // Returns the direct damage after the item's rows and reports the status this hit adds.
        // 아이템 효과를 거친 직접 피해를 돌려주고 이 적중이 더하는 상태를 알려 줍니다.
        float Hit(FCombatRoundUnitView& Target, FGameplayTag Status, int32& Added)
        {
            TArray<FCombatStatusApplication> Riders;
            float Damage = Skill.Power;
            ApplyHitRules(State, Unit, Target, Skill, Riders, Damage, Now);
            Added = 0;
            for (const FCombatStatusApplication& Rider : Riders)
            {
                if (Rider.Status == Status) Added += Rider.Value;
            }
            return Damage;
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemHitRuleCatalogTest, "ProjectA.Combat.Round.Equipment.HitRuleCatalog", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemHitRuleCatalogTest::RunTest(const FString& Parameters)
{
    if (!TestTrue(TEXT("장비 적중 효과 표를 읽음"), RunItemHitRules::IsLoaded())) return false;
    TArray<FRunItemDefinition> Items;
    FText Error;
    if (!RunItemCatalog::Load(Items, nullptr, Error))
    {
        AddError(Error.ToString());
        return false;
    }
    TestEqual(TEXT("적중 효과를 가진 장비 수"), RunItemHitRules::Items().Num(), 41);
    for (const TPair<FName, FGameplayTag>& Entry : RunItemHitRules::Items())
    {
        const FRunItemDefinition* Item = Items.FindByPredicate([&Entry](const FRunItemDefinition& Candidate) { return Candidate.ItemId == Entry.Key; });
        const FString Label = Entry.Key.ToString();
        if (!TestNotNull(*FString::Printf(TEXT("%s: 장비 카탈로그에 있는 아이템"), *Label), Item)) continue;
        TestTrue(*FString::Printf(TEXT("%s: 아이템이 효과 태그를 가짐"), *Label), Item->Tags.HasTagExact(Entry.Value));
        const TConstArrayView<RunItemHitRules::FRule> Rules = RunItemHitRules::Find(Entry.Value);
        TestTrue(*FString::Printf(TEXT("%s: 효과 행이 있음"), *Label), !Rules.IsEmpty());
        for (const RunItemHitRules::FRule& Rule : Rules)
        {
            const FString Text = RunItemHitRules::Description(Rule).ToString();
            TestTrue(*FString::Printf(TEXT("%s: 설명의 수치가 모두 채워짐"), *Label), !Text.IsEmpty() && !Text.Contains(TEXT("{")));
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemHitRuleTimingTest, "ProjectA.Combat.Round.Equipment.HitRuleTiming", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemHitRuleTimingTest::RunTest(const FString& Parameters)
{
    using namespace CombatItemHitRuleTests;
    using namespace ProjectACombatTags;
    if (!TestTrue(TEXT("장비 적중 효과 표를 읽음"), RunItemHitRules::IsLoaded())) return false;
    const FGameplayTag Main = URunEquipmentCatalog::GetWeaponSlot(0);
    const FGameplayTag Off = URunEquipmentCatalog::GetWeaponSlot(1);
    FCombatRoundUnitView First, Second;
    First.UnitId = 2;
    Second.UnitId = 3;
    int32 Added = 0;

    // The fang quiver poisons an enemy heavily once, then lightly on each later cast.
    // 독니 화살통은 적마다 한 번 크게, 그 뒤로는 시전마다 조금씩 중독을 겁니다.
    FWearer Fang("Drop_Spider_Weapon", TEXT("Skill.Active.Shot"), 1, FGameplayTag());
    Fang.Cast();
    Fang.Hit(First, Status_Poisoned, Added);
    TestEqual(TEXT("독니: 처음 맞힌 적"), Added, 4);
    Fang.Hit(First, Status_Poisoned, Added);
    TestEqual(TEXT("독니: 같은 시전의 같은 적은 다시 걸지 않음"), Added, 0);
    Fang.Cast();
    Fang.Hit(First, Status_Poisoned, Added);
    TestEqual(TEXT("독니: 다음 시전부터 이미 맞힌 적"), Added, 1);
    Fang.Hit(Second, Status_Poisoned, Added);
    TestEqual(TEXT("독니: 새로 맞힌 다른 적"), Added, 4);
    Fang.Skill.AmmoCost = 0;
    Fang.Cast();
    Fang.Hit(First, Status_Poisoned, Added);
    TestEqual(TEXT("독니: 화살을 쓰지 않는 스킬은 제외"), Added, 0);

    // The tide quiver alternates by casts that actually landed, so a miss does not flip the order.
    // 밀물 화살통은 실제로 적중한 시전만 세므로 빗나간 시전이 순서를 바꾸지 않습니다.
    FWearer Tide("Common_Quiver_Tide", TEXT("Skill.Active.Shot"), 1, FGameplayTag());
    Tide.Cast();
    TestEqual(TEXT("밀물: 첫 적중 시전은 피해를 늘리지 않음"), Tide.Hit(First, Status_Chilled, Added), 10.f);
    TestEqual(TEXT("밀물: 첫 적중 시전은 냉각"), Added, 3);
    Tide.Hit(Second, Status_Chilled, Added);
    TestEqual(TEXT("밀물: 같은 시전의 두 번째 적중은 제외"), Added, 0);
    Tide.Cast();
    Tide.Cast();
    First.Statuses.Add({Status_Chilled, 3, 2});
    TestEqual(TEXT("밀물: 두 번째 적중 시전은 냉각된 적에게 추가 피해"), Tide.Hit(First, Status_Chilled, Added), 34.f);
    TestEqual(TEXT("밀물: 두 번째 적중 시전은 냉각을 걸지 않음"), Added, 0);
    Tide.Cast();
    Tide.Hit(Second, Status_Chilled, Added);
    TestEqual(TEXT("밀물: 세 번째 적중 시전은 다시 냉각"), Added, 3);
    Tide.Cast();
    TestEqual(TEXT("밀물: 냉각되지 않은 적에게는 추가 피해 없음"), Tide.Hit(Second, Status_Chilled, Added), 10.f);
    First.Statuses.Reset();

    // The toad gland spends existing poison for damage only when enough of it is left.
    // 두꺼비 독샘은 기존 중독이 충분할 때만 소모해 피해로 바꿉니다.
    FWearer Toad("Drop_Toad_Weapon", TEXT("Skill.Active.Toxin"), 0, FGameplayTag());
    First.Statuses.Add({Status_Poisoned, 2, 0});
    Toad.Cast();
    TestEqual(TEXT("독샘: 중독이 부족하면 그대로"), Toad.Hit(First, Status_Poisoned, Added), 10.f);
    TestEqual(TEXT("독샘: 부족한 중독은 소모하지 않음"), CombatStatusRules::GetValue(First.Statuses, Status_Poisoned), 2);
    First.Statuses[0].Value = 5;
    Toad.Cast();
    TestEqual(TEXT("독샘: 중독 3을 소모해 추가 피해"), Toad.Hit(First, Status_Poisoned, Added), 28.f);
    TestEqual(TEXT("독샘: 남은 중독"), CombatStatusRules::GetValue(First.Statuses, Status_Poisoned), 2);
    First.Statuses.Reset();

    // The lancet only strengthens the hand that holds it.
    // 붉은 란셋은 그것을 든 손의 근접 피해만 키웁니다.
    FWearer Lancet("Common_Dagger_Lancet", TEXT("Skill.Attack.Melee"), 0, Main);
    Lancet.Cast();
    TestEqual(TEXT("란셋: 출혈이 없으면 그대로"), Lancet.Hit(First, Status_Bleeding, Added), 10.f);
    First.Statuses.Add({Status_Bleeding, 1, 0});
    TestEqual(TEXT("란셋: 출혈 중인 적에게 피해 증가"), Lancet.Hit(First, Status_Bleeding, Added), 11.5f);
    Lancet.Skill.DamageWeaponSlot = Off;
    TestEqual(TEXT("란셋: 다른 손 무기의 타격은 제외"), Lancet.Hit(First, Status_Bleeding, Added), 10.f);
    First.Statuses.Reset();

    // The parade blade burns a crowd and weakens a sweep that reaches a single enemy.
    // 축제 행렬의 검은 여럿을 쓸면 불태우고 하나만 닿으면 약해집니다.
    FWearer Parade("Trade_Festival", TEXT("Skill.Active.Sweep"), 0, Main);
    Parade.Cast();
    Parade.State.CastReach = 2;
    TestEqual(TEXT("행렬: 둘 이상이면 피해 유지"), Parade.Hit(First, Status_Burning, Added), 10.f);
    TestEqual(TEXT("행렬: 둘 이상이면 맞은 적마다 화상"), Added, 6);
    Parade.Hit(Second, Status_Burning, Added);
    TestEqual(TEXT("행렬: 두 번째 적도 화상"), Added, 6);
    Parade.Cast();
    Parade.State.CastReach = 1;
    TestEqual(TEXT("행렬: 하나뿐이면 피해 감소"), Parade.Hit(First, Status_Burning, Added), 8.5f);
    TestEqual(TEXT("행렬: 하나뿐이면 화상 없음"), Added, 0);

    // The storm string needs a lone enemy.
    // 폭풍 시위는 남은 적이 하나일 때만 감전을 겁니다.
    FWearer Storm("Common_Bow_Thread", TEXT("Skill.Active.Shot"), 1, FGameplayTag());
    Storm.Cast();
    Storm.State.LivingFoes = 2;
    Storm.Hit(First, Status_Shocked, Added);
    TestEqual(TEXT("폭풍 시위: 적이 둘이면 없음"), Added, 0);
    Storm.Cast();
    Storm.State.LivingFoes = 1;
    Storm.Hit(First, Status_Shocked, Added);
    TestEqual(TEXT("폭풍 시위: 적이 하나면 감전"), Added, 6);

    // The pin quiver strengthens the first arrow that reaches each enemy.
    // 깃표 화살통은 적마다 처음 닿는 화살만 강화합니다.
    FWearer Pin("Common_Quiver_Pin", TEXT("Skill.Active.Shot"), 1, FGameplayTag());
    Pin.Cast();
    TestEqual(TEXT("깃표: 처음 맞힌 적"), Pin.Hit(First, Status_Poisoned, Added), 16.f);
    TestEqual(TEXT("깃표: 같은 적은 다시 강화하지 않음"), Pin.Hit(First, Status_Poisoned, Added), 10.f);
    Pin.Cast();
    TestEqual(TEXT("깃표: 다음 시전에도 같은 적은 그대로"), Pin.Hit(First, Status_Poisoned, Added), 10.f);
    TestEqual(TEXT("깃표: 다른 적은 처음"), Pin.Hit(Second, Status_Poisoned, Added), 16.f);

    // The silver whisker surprises each enemy once, and every later hit on that enemy is weaker.
    // 은수염은 적마다 한 번 기습하고 그 적에게 가는 이후 타격은 모두 약해집니다.
    FWearer Cat("Trade_Cat", TEXT("Skill.Active.Twin"), 0, Main);
    Cat.Cast();
    TestEqual(TEXT("은수염: 처음 맞힌 적"), Cat.Hit(First, Status_Poisoned, Added), 15.f);
    TestEqual(TEXT("은수염: 같은 시전의 다음 타격부터 감소"), Cat.Hit(First, Status_Poisoned, Added), 9.f);
    Cat.Cast();
    TestEqual(TEXT("은수염: 이후 시전도 감소"), Cat.Hit(First, Status_Poisoned, Added), 9.f);
    TestEqual(TEXT("은수염: 새로 맞힌 적"), Cat.Hit(Second, Status_Poisoned, Added), 15.f);

    // The hunt bow strengthens only the first shot cast that lands.
    // 사냥 단궁은 처음 적중한 사격 시전만 강화합니다.
    FWearer Scout("Common_Bow_Scout", TEXT("Skill.Active.Shot"), 1, FGameplayTag());
    Scout.Cast();
    TestEqual(TEXT("사냥 단궁: 첫 사격"), Scout.Hit(First, Status_Poisoned, Added), 18.f);
    Scout.Cast();
    TestEqual(TEXT("사냥 단궁: 두 번째 사격"), Scout.Hit(First, Status_Poisoned, Added), 10.f);

    // The duel rapier rewards a second cast on the same enemy and starts over on another.
    // 결투용 세검은 같은 적을 이어서 공격한 두 번째 시전부터 강해지고 대상이 바뀌면 다시 셉니다.
    FWearer Rapier("Common_Sword_Point", TEXT("Skill.Attack.Melee"), 0, Main);
    Rapier.Cast();
    TestEqual(TEXT("세검: 첫 시전"), Rapier.Hit(First, Status_Poisoned, Added), 10.f);
    Rapier.Cast();
    TestEqual(TEXT("세검: 같은 적의 두 번째 시전"), Rapier.Hit(First, Status_Poisoned, Added), 15.f);
    TestEqual(TEXT("세검: 첫 타격에만 적용"), Rapier.Hit(First, Status_Poisoned, Added), 10.f);
    Rapier.Cast();
    TestEqual(TEXT("세검: 대상이 바뀌면 초기화"), Rapier.Hit(Second, Status_Poisoned, Added), 10.f);
    Rapier.Cast();
    TestEqual(TEXT("세검: 바뀐 적의 두 번째 시전"), Rapier.Hit(Second, Status_Poisoned, Added), 15.f);

    // The crescent claw counts its own consecutive hits on one enemy across casts.
    // 초승달 발톱은 한 적에게 이어진 자신의 적중을 시전을 넘어 셉니다.
    FWearer Claw("Drop_Werewolf_Weapon", TEXT("Skill.Active.Twin"), 0, Main);
    Claw.Cast();
    TestEqual(TEXT("발톱: 첫 적중"), Claw.Hit(First, Status_Poisoned, Added), 10.f);
    Claw.Skill.DamageWeaponSlot = Off;
    TestEqual(TEXT("발톱: 다른 손의 타격은 세지 않음"), Claw.Hit(First, Status_Poisoned, Added), 10.f);
    Claw.Skill.DamageWeaponSlot = Main;
    TestEqual(TEXT("발톱: 두 번째 적중"), Claw.Hit(First, Status_Poisoned, Added), 10.f);
    Claw.Cast();
    TestEqual(TEXT("발톱: 세 번째 적중"), Claw.Hit(First, Status_Poisoned, Added), 34.f);
    TestEqual(TEXT("발톱: 네 번째 적중"), Claw.Hit(First, Status_Poisoned, Added), 10.f);
    TestEqual(TEXT("발톱: 다른 적을 맞히면 초기화"), Claw.Hit(Second, Status_Poisoned, Added), 10.f);
    Claw.Hit(Second, Status_Poisoned, Added);
    TestEqual(TEXT("발톱: 새 적의 세 번째 적중"), Claw.Hit(Second, Status_Poisoned, Added), 34.f);

    // The crocodile jaw ignores armor on every second consecutive strike.
    // 늪악어 턱검은 이어진 타격의 짝수 번째마다 방어를 무시합니다.
    FWearer Jaw("Drop_Crocodile_Weapon", TEXT("Skill.Active.Strike"), 0, Main);
    Jaw.Cast();
    TestEqual(TEXT("턱검: 피해는 그대로"), Jaw.Hit(First, Status_Poisoned, Added), 10.f);
    TestEqual(TEXT("턱검: 첫 타격은 방어 무시 없음"), Jaw.State.ArmorIgnore, 0.f);
    Jaw.Cast();
    Jaw.Hit(First, Status_Poisoned, Added);
    TestEqual(TEXT("턱검: 두 번째 타격은 방어도 33 무시"), Jaw.State.ArmorIgnore, 33.f);
    Jaw.State.ArmorIgnore = 0.f;
    Jaw.Cast();
    Jaw.Hit(Second, Status_Poisoned, Added);
    TestEqual(TEXT("턱검: 대상이 바뀌면 첫 번째부터"), Jaw.State.ArmorIgnore, 0.f);

    // The challenger's awl answers the enemy that hit its wearer last, once per cast.
    // 도전자의 송곳은 착용자를 마지막으로 때린 적에게 시전당 한 번 강해집니다.
    FWearer Awl("Local_Colosseum", TEXT("Skill.Active.Twin"), 0, Main);
    Awl.Cast();
    TestEqual(TEXT("송곳: 맞은 적이 없으면 그대로"), Awl.Hit(First, Status_Poisoned, Added), 10.f);
    Awl.Unit.LastAttackerId = First.UnitId;
    Awl.Cast();
    TestEqual(TEXT("송곳: 마지막 공격자"), Awl.Hit(First, Status_Poisoned, Added), 18.f);
    TestEqual(TEXT("송곳: 시전당 한 번"), Awl.Hit(First, Status_Poisoned, Added), 10.f);
    Awl.Cast();
    TestEqual(TEXT("송곳: 다른 적"), Awl.Hit(Second, Status_Poisoned, Added), 10.f);

    // The sentry bow needs two still seconds, and waits again after it triggers or the wearer moves.
    // 보초의 장궁은 2초 정지가 필요하며 발동하거나 움직이면 다시 기다립니다.
    FWearer Sentry("Common_Bow_Hold", TEXT("Skill.Active.Shot"), 1, FGameplayTag());
    Sentry.Cast();
    TestEqual(TEXT("장궁: 1초 정지"), Sentry.Hit(First, Status_Poisoned, Added), 10.f);
    Sentry.Cast();
    TestEqual(TEXT("장궁: 2초 정지"), Sentry.Hit(First, Status_Poisoned, Added), 15.f);
    Sentry.Cast();
    TestEqual(TEXT("장궁: 발동 1초 뒤"), Sentry.Hit(First, Status_Poisoned, Added), 10.f);
    Sentry.Cast();
    TestEqual(TEXT("장궁: 발동 2초 뒤"), Sentry.Hit(First, Status_Poisoned, Added), 15.f);
    Sentry.State.StillSince = 5.5;
    Sentry.Cast();
    Sentry.Cast();
    TestEqual(TEXT("장궁: 이동하면 대기 초기화"), Sentry.Hit(First, Status_Poisoned, Added), 10.f);

    // A blocked shock becomes Intelligence for the insulated wearer, once per combat.
    // 절연 장비가 막은 감전은 전투당 한 번 착용자의 지능이 됩니다.
    FState Attacker, Insulated;
    FGameplayTagContainer Guard;
    RunItemPassives::AppendTags("Common_Body_Insulate", Guard);
    Insulated.Equip(Guard);
    for (const int32 Expected : {0, 1})
    {
        TArray<FCombatStatusApplication> Shock;
        FCombatStatusApplication& Application = Shock.AddDefaulted_GetRef();
        Application.Status = Status_Shocked;
        Application.Value = 6;
        LimitStatuses(Attacker, Insulated, First, Shock, 0.0);
        TestEqual(TEXT("절연: 첫 감전만 막음"), Shock.Num(), Expected);
        TestEqual(TEXT("절연: 막은 감전은 지능 3"), Insulated.GainedIntelligence, 3.f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemHitRuleConditionTest, "ProjectA.Combat.Round.Equipment.HitRuleConditions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemHitRuleConditionTest::RunTest(const FString& Parameters)
{
    using namespace CombatItemHitRuleTests;
    using namespace ProjectACombatTags;
    if (!TestTrue(TEXT("장비 적중 효과 표를 읽음"), RunItemHitRules::IsLoaded())) return false;
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("조건 검증 월드"), World.Get())) return false;
    const auto Spawn = [&World](const FVector& Location) -> APlayerUnit*
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        APlayerUnit* Unit = World->SpawnActor<APlayerUnit>(Location, FRotator::ZeroRotator, Params);
        if (!Unit) return nullptr;
        Unit->GetAbilitySystemComponent()->InitAbilityActorInfo(Unit, Unit);
        Unit->GetAbilitySystemComponent()->AddAttributeSetSubobject(Unit->GetAttributeSet());
        Unit->GetAttributeSet()->InitMaxHP(100.f);
        Unit->GetAttributeSet()->InitHP(100.f);
        return Unit;
    };
    APlayerUnit* Hero = Spawn(FVector::ZeroVector);
    APlayerUnit* Foe = Spawn(FVector(400.f, 0.f, 0.f));
    if (!TestNotNull(TEXT("착용자"), Hero) || !TestNotNull(TEXT("공격 대상"), Foe)) return false;
    const FGameplayTag Main = URunEquipmentCatalog::GetWeaponSlot(0);
    FCombatRoundUnitView Target;
    Target.UnitId = 2;
    Target.Unit = Foe;
    Target.HP = 100.f;
    int32 Added = 0;

    // The sail bow measures the distance when the shot lands.
    // 순풍의 돛활은 사격이 맞는 순간의 거리를 잽니다.
    FWearer Sail("Trade_PirateHarbor", TEXT("Skill.Active.Shot"), 1, FGameplayTag());
    Sail.Unit.Unit = Hero;
    Sail.Cast();
    TestEqual(TEXT("돛활: 4m 경계부터 증가"), Sail.Hit(Target, Status_Poisoned, Added), 13.5f);
    Foe->SetActorLocation(FVector(399.f, 0.f, 0.f));
    Sail.Cast();
    TestEqual(TEXT("돛활: 4m 미만은 감소"), Sail.Hit(Target, Status_Poisoned, Added), 8.5f);

    // The last fang reads the target's HP share at the moment of the hit.
    // 마지막 이빨은 적중 순간 대상의 HP 비율을 봅니다.
    FWearer Fang("Common_Dagger_End", TEXT("Skill.Active.Strike"), 0, Main);
    Fang.Unit.Unit = Hero;
    Fang.Cast();
    Target.HP = 51.f;
    TestEqual(TEXT("마지막 이빨: 절반 초과"), Fang.Hit(Target, Status_Poisoned, Added), 10.f);
    Target.HP = 50.f;
    TestEqual(TEXT("마지막 이빨: 절반 이하"), Fang.Hit(Target, Status_Poisoned, Added), 15.f);

    // The royal blade is stronger only while its wearer still holds a shield.
    // 왕실 의장검은 착용자에게 보호막이 남아 있는 동안에만 강해집니다.
    FWearer Royal("Local_Capital", TEXT("Skill.Active.Strike"), 0, Main);
    Royal.Unit.Unit = Hero;
    Royal.Cast();
    TestEqual(TEXT("의장검: 보호막 없음"), Royal.Hit(Target, Status_Poisoned, Added), 10.f);
    Hero->GetAttributeSet()->SetShield(8.f);
    Royal.Cast();
    TestEqual(TEXT("의장검: 보호막 보유"), Royal.Hit(Target, Status_Poisoned, Added), 12.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatGearStatusTickTest, "ProjectA.Combat.Effects.GearStatusTicks", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatGearStatusTickTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("상태 피해 검증 월드"), World.Get())) return false;
    ACombatRoundCoordinator* Coordinator = World->SpawnActor<ACombatRoundCoordinator>();
    if (!TestNotNull(TEXT("전투 조정자"), Coordinator)) return false;
    Coordinator->bAutoBattle = true;
    Coordinator->View.Phase = ECombatRoundPhase::Resolving;
    for (const bool bEnemy : {false, true, true, false})
    {
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        APlayerUnit* Unit = World->SpawnActor<APlayerUnit>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
        if (!TestNotNull(TEXT("전투 유닛"), Unit)) return false;
        Unit->GetAbilitySystemComponent()->InitAbilityActorInfo(Unit, Unit);
        Unit->GetAbilitySystemComponent()->AddAttributeSetSubobject(Unit->GetAttributeSet());
        Unit->GetAttributeSet()->InitMaxHP(100.f);
        Unit->GetAttributeSet()->InitHP(100.f);
        FCombatRoundUnitView& Entry = Coordinator->View.Units.AddDefaulted_GetRef();
        Entry.Unit = Unit;
        Entry.UnitId = Coordinator->View.Units.Num();
        Entry.HP = 100.f;
        Entry.bEnemy = bEnemy;
    }
    Coordinator->ResetAutoBattleRuntime();
    FGameplayTagContainer Tags;
    RunItemPassives::AppendTags("Common_Body_Kindle", Tags);
    RunItemPassives::AppendTags("Accessory_Purple_VenomRing", Tags);
    Coordinator->Passives[0].Equip(Tags);
    FCombatRoundSkill Hit;
    const auto AddStatus = [&Hit](FGameplayTag Status, int32 Value)
    {
        FCombatStatusApplication& Application = Hit.StatusApplications.AddDefaulted_GetRef();
        Application.Status = Status;
        Application.Value = Value;
    };
    AddStatus(Status_Burning, 4);
    AddStatus(Status_Poisoned, 2);
    Coordinator->SimulationTime = 0.0;
    Coordinator->ApplyStatusesFromHit(1, Hit, 0);
    const FCombatRoundUnitView& Target = Coordinator->View.Units[1];

    // Burn 4 deals 4 x 1.25 and would fall to 1, but the wearer's first tick keeps 3. Held poison deals 2 and stays at 2.
    // 화상 4는 4 x 1.25 피해 후 1로 줄어야 하지만 착용자가 건 첫 피해는 3을 남깁니다. 유예된 중독은 2 피해 후 2를 유지합니다.
    Coordinator->ApplyRoundEndStatuses();
    TestEqual(TEXT("강화된 화상과 중독 피해"), Target.HP, 93.f);
    TestEqual(TEXT("첫 화상 피해 뒤 최소 3 유지"), CombatStatusRules::GetValue(Target.Statuses, Status_Burning), 3);
    TestEqual(TEXT("중독 감소 유예"), CombatStatusRules::GetValue(Target.Statuses, Status_Poisoned), 2);

    // The floor applies to the first tick only, and the poison hold ends after its catalog seconds.
    // 최소 수치는 첫 피해에만 적용되며 중독 유예는 표의 시간이 지나면 끝납니다.
    Coordinator->ApplyRoundEndStatuses();
    TestEqual(TEXT("두 번째 화상 피해는 정상 감소"), CombatStatusRules::GetValue(Target.Statuses, Status_Burning), 0);
    TestEqual(TEXT("유예 시간 안에서는 중독 유지"), CombatStatusRules::GetValue(Target.Statuses, Status_Poisoned), 2);
    Coordinator->SimulationTime = 3.0;
    Coordinator->ApplyRoundEndStatuses();
    TestEqual(TEXT("유예가 끝나면 중독 감소"), CombatStatusRules::GetValue(Target.Statuses, Status_Poisoned), 1);

    // Stagger the first reapplication on two enemies. The second caster has no cloak.
    // 두 적에게 냉각을 다시 거는 시점을 달리하고 망토가 없는 동료도 냉각을 겁니다.
    FGameplayTagContainer Cloak;
    RunItemPassives::AppendTags("Accessory_Orange_FrostLord", Cloak);
    Coordinator->Passives[0].Equip(Cloak);
    TestEqual(TEXT("서리 군주의 망토 시험 연장 시간"), Coordinator->Passives[0].Amount("ChillExtension"), 0.5f);
    Hit.StatusApplications.Reset();
    AddStatus(Status_Chilled, 1);
    const auto ChillAt = [&](double Time, int32 SecondCaster)
    {
        Coordinator->SimulationTime = Time;
        Coordinator->ApplyStatusesFromHit(1, Hit, 0);
        Coordinator->ApplyStatusesFromHit(2, Hit, SecondCaster);
    };
    const auto CheckChill = [&](double Time, int32 First, int32 Second)
    {
        Coordinator->SimulationTime = Time;
        for (int32 Index : {1, 2})
        {
            Coordinator->UpdateChill(Index);
            const FCombatRoundUnitView& Unit = Coordinator->View.Units[Index];
            const int32 Expected = Index == 1 ? First : Second;
            const FString Label = FString::Printf(TEXT("서리 군주 %.2f초 대상 %d"), Time, Index);
            TestEqual(Label + TEXT(" 냉각"), CombatStatusRules::GetValue(Unit.Statuses, Status_Chilled), Expected);
            TestEqual(Label + TEXT(" 상태 태그"), Unit.Unit->GetAbilitySystemComponent()->HasMatchingGameplayTag(Status_Chilled), Expected > 0);
            TestEqual(Label + TEXT(" 전투 속도"), Unit.Speed, CombatStatusRules::ChilledSpeed(Coordinator->GetEquippedSpeed(Index), Unit.Statuses, Coordinator->StatusTuning));
        }
    };
    ChillAt(4.0, 0);
    ChillAt(4.25, 3);
    ChillAt(4.5, 0);
    CheckChill(4.99, 3, 3);
    CheckChill(5.0, 2, 2);
    CheckChill(5.25, 2, 1);
    CheckChill(5.5, 1, 1);
    CheckChill(5.75, 0, 1);
    CheckChill(6.0, 0, 0);
    ChillAt(6.25, 0);
    ChillAt(6.5, 0);
    CheckChill(7.5, 0, 0);
    Coordinator->CleanupUnits();
    return true;
}

#endif
