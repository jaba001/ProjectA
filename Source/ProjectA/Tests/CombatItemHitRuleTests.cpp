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
            ApplyHitRules(State, Target, Skill, Riders, Damage);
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
    TestEqual(TEXT("적중 효과를 가진 장비 수"), RunItemHitRules::Items().Num(), 28);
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
    for (const bool bEnemy : {false, true})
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
    Coordinator->CleanupUnits();
    return true;
}

#endif
