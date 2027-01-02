#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Components/SkeletalMeshComponent.h"
#include "DataAsset/RunWeaponSkillRulesDataAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Tests/ProjectATestWorld.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "GAS/Effect/GE_Damage.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunWeaponActives.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"

namespace EquippedCombatTests
{
    struct FFixture
    {
        ProjectATests::FTestWorld World;
        USkeletalMesh* Body = nullptr;
        FRunWeaponSkillRulesState Rules;
        FRandomStream Random{817};
        TArray<FRunItemDefinition> Catalog;
        FText Error;

        bool Initialize(FAutomationTestBase& Test)
        {
            if (!RunItemShopCatalog::Load(Catalog, Error) || !GetDefault<URunWeaponSkillRulesDataAsset>()->BuildState(Rules, Error))
            {
                Test.AddError(Error.ToString());
                return false;
            }
            World = ProjectATests::CreateWorld();
            if (!Test.TestNotNull(TEXT("장비 전투 검증 월드"), World.Get())) return false;
            Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/ROG_Modular_Armor/Characters/UE5_Mannequins/Quinn/SK_Quinn.SK_Quinn"));
            return Test.TestNotNull(TEXT("착용자 메시"), Body);
        }

        AUnitBase* Spawn(bool bEnemy = false)
        {
            FActorSpawnParameters Args;
            Args.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            const FVector Location(bEnemy ? 450.f : 0.f, 0.f, 100.f);
            AUnitBase* Unit = World->SpawnActor<AUnitBase>(Location, FRotator::ZeroRotator, Args);
            if (!Unit || !Unit->CharacterEquipment) return nullptr;
            Unit->UnitIndex = bEnemy ? 2 : 1;
            Unit->SetTeam(bEnemy ? ETeam::Enemy : ETeam::Player);
            Unit->GetMesh()->SetSkeletalMeshAsset(Body);
            UAbilitySystemComponent* ASC = Unit->GetAbilitySystemComponent();
            ASC->InitAbilityActorInfo(Unit, Unit);
            ASC->AddAttributeSetSubobject(Unit->GetAttributeSet());
            Unit->GetAttributeSet()->InitMaxHP(1000.f);
            Unit->GetAttributeSet()->InitHP(1000.f);
            return Unit;
        }

        // Use inventory commands and the actual worn meshes so hidden or displaced items cannot contribute tags.
        // 실제 장착 명령과 착용 메시를 사용해 가방에 있는 장비나 밀려난 장비가 태그를 부여하지 않도록 검사합니다.
        bool Wear(AUnitBase* Unit, std::initializer_list<FName> Ids)
        {
            FRunPartyMember Member;
            Member.bCreated = true;
            Member.bHasSkillLoadout = true;
            Member.CharacterId = FGuid::NewGuid();
            Member.Appearance.BodyId = TEXT("Female");
            for (const FName Id : Ids)
            {
                const FRunItemDefinition* Base = Catalog.FindByPredicate([Id](const FRunItemDefinition& Item) { return Item.ItemId == Id; });
                FRunItemDefinition Item;
                if (!Base || !RunWeaponSkillRules::Generate(*Base, Rules, Random, Item, Error)) return false;
                const FRunEquipmentProfile* Profile = URunEquipmentCatalog::Get().ResolveProfile(Item);
                if (!Profile || Profile->AllowedSlots.IsEmpty()) return false;
                FRunEquipmentCommand Command;
                Command.CharacterId = Member.CharacterId;
                Command.ExpectedRevision = Member.Equipment.Revision;
                Command.ItemIndex = Member.Items.Add(MoveTemp(Item));
                for (const FGameplayTag Slot : Profile->AllowedSlots)
                {
                    if (RunEquipmentRules::FindItemIndexAtSlot(Member, Slot) != INDEX_NONE) continue;
                    Command.TargetSlot = Slot;
                    break;
                }
                if (!RunEquipmentRules::Apply(Member, Command, Error)) return false;
            }
            TArray<FRunEquipmentVisual> Visuals;
            return Member.Equipment.Slots.Num() == Member.Items.Num()
                && RunEquipmentRules::BuildVisuals(Member, Visuals, Error)
                && Unit->CharacterEquipment->SetEquipment(true, Visuals);
        }
    };

    // Probe the common activation gate on an isolated copy. The actual hit checks must retain all charges.
    // 공통 발동 제한은 복사본에서 검사해 실제 적중 검증의 발동 횟수를 보존합니다.
    void CheckBudget(FAutomationTestBase& Test, const FString& Id, const RunItemPassives::FRule& Rule, CombatItemPassives::FState State)
    {
        const FName Effect = Rule.Tag.GetTagLeafName();
        Test.TestTrue(Id + TEXT(" 효과 이름으로 착용 태그 조회"), State.Has(Effect));
        Test.TestEqual(Id + TEXT(" 착용 효과량"), State.Amount(Effect), Rule.Amount);
        Test.TestEqual(Id + TEXT(" 이동 속도"), State.BaseSpeed, Rule.Speed);
        Test.TestEqual(Id + TEXT(" 조건부 이동 속도"), State.Boost, Rule.Boost);
        Test.TestTrue(Id + TEXT(" 이동기 등록"), Rule.RangeCm > 0.f && !Rule.Tag.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Passive.Reaction"))) ? State.Motion == Rule.Tag : !State.Motion.IsValid());
        const int32 Uses = Rule.Limit > 0 ? Rule.Limit : 2;
        for (int32 Index = 0; Index < Uses; ++Index)
        {
            const double Now = 1.0 + Index * Rule.Interval;
            if (!Test.TestTrue(Id + TEXT(" 발동 가능 시각에 사용"), State.Use(Effect, Now))) return;
            if (Rule.Interval > 0.f) Test.TestFalse(Id + TEXT(" 재사용 직전에는 발동 거부"), State.Use(Rule.Tag, Now + Rule.Interval - 0.01));
            const CombatItemPassives::FActivation* Activation = State.Cooldowns.Find(Rule.Tag);
            if (!Test.TestNotNull(Id + TEXT(" 발동 기록"), Activation)) return;
            Test.TestEqual(Id + TEXT(" 발동 횟수"), Activation->Count, Index + 1);
            Test.TestEqual(Id + TEXT(" 재사용 시각"), Activation->ReadyAt, Now + Rule.Interval);
            Test.TestEqual(Id + TEXT(" 남은 회피 점수"), State.EvadePoints, 2 - (Index + 1) * Rule.Cost);
        }
        if (Rule.Limit > 0) Test.TestFalse(Id + TEXT(" 전투 횟수 소진 후 재사용 금지"), State.Use(Rule.Tag, 1000.0));
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEquipmentHitPowerTest, "ProjectA.Combat.Equipment.HitPower", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEquipmentHitPowerTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    FCombatRoundSkill Hit;
    Hit.Power = 25.f;
    Hit.EffectTags.AddTag(Skill_Attack_Melee);
    TestTrue(TEXT("근접 직격은 일반 피해"), CombatSkillExecution::IsDirectDamage(Hit) && CombatSkillExecution::IsPhysical(Hit.EffectTags));
    for (const FGameplayTag Tag : {Skill_Effect_Heal.GetTag(), Skill_Effect_Shield.GetTag()})
    {
        Hit.EffectTags.AddTag(Tag);
        TestFalse(TEXT("회복과 보호막은 위력이 있어도 직접 피해에서 제외한다"), CombatSkillExecution::IsDirectDamage(Hit));
        Hit.EffectTags.RemoveTag(Tag);
    }
    for (const FGameplayTag Tag : {Skill_Attack_Magic.GetTag(), Skill_Element_Fire.GetTag(), Skill_Element_Cold.GetTag(), Skill_Element_Lightning.GetTag(), Skill_Element_Chaos.GetTag()})
    {
        Hit.EffectTags.AddTag(Tag);
        TestFalse(TEXT("근접이라도 마법 또는 속성이 있으면 방어도를 무시한다"), CombatSkillExecution::IsPhysical(Hit.EffectTags));
        Hit.EffectTags.RemoveTag(Tag);
    }
    TArray<FRunEquipmentVisual> Gear;
    Hit.bUseEquippedWeaponDamage = true;
    TestTrue(TEXT("무기가 선택 사항이면 기본 위력 유지"), CombatSkillExecution::ResolveEquippedPower(Gear, Hit) && Hit.Power == 25.f);
    Hit.DamageWeaponSlot = URunEquipmentCatalog::GetWeaponSlot(0);
    FRunEquipmentVisual& Weapon = Gear.AddDefaulted_GetRef();
    Weapon.SlotTag = Hit.DamageWeaponSlot;
    Weapon.WeaponDamage = 12.f;
    Weapon.MagicDamage = 8.f;
    Hit.EffectTags.AddTag(Skill_Attack_Magic);
    TestFalse(TEXT("마법 피해가 있어도 필수 무기 태그가 없으면 취소"), CombatSkillExecution::ResolveEquippedPower(Gear, Hit));
    TestEqual(TEXT("취소한 타격은 위력을 바꾸지 않는다"), Hit.Power, 25.f);
    Weapon.ItemTags.AddTag(RunItemShopCatalog::GetWeaponTag());
    TestTrue(TEXT("마법 위력이 무기 피해보다 작아도 우선한다"), CombatSkillExecution::ResolveEquippedPower(Gear, Hit) && Hit.Power == 8.f);
    Hit.EffectTags.RemoveTag(Skill_Attack_Magic);
    TestTrue(TEXT("일반 공격은 지정한 무기의 피해 사용"), CombatSkillExecution::ResolveEquippedPower(Gear, Hit) && Hit.Power == 12.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEquipmentImpactBoundaryTest, "ProjectA.Combat.Equipment.ImpactBoundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEquipmentImpactBoundaryTest::RunTest(const FString& Parameters)
{
    EquippedCombatTests::FFixture Fixture;
    if (!Fixture.Initialize(*this)) return false;
    FCombatRoundUnitView Recipient;
    Recipient.Unit = Fixture.Spawn();
    if (!TestNotNull(TEXT("타격과 회복 대상"), Recipient.Unit.Get())) return false;
    CombatItemPassives::FState Source;
    CombatItemPassives::FState Defense;
    Source.Tags.AddTag(RunItemPassives::Effect("HealBonus"));
    Defense.Tags.AddTag(RunItemPassives::Effect("Berserk"));
    Defense.WoundUntil = 2.0;
    Recipient.HP = 500.f;
    TestEqual(TEXT("절반 체력에서 보너스 후 상처와 회복 감소 적용"), CombatItemPassives::AdjustHealing(Source, Defense, Recipient, 16.f, 1.99), 9.f);
    TestEqual(TEXT("상처 종료 시각에는 절반 체력 보정만 남는다"), CombatItemPassives::AdjustHealing(Source, Defense, Recipient, 16.f, 2.0), 15.f);
    Recipient.HP = 501.f;
    TestEqual(TEXT("절반 초과 시 회복 보너스만 적용"), CombatItemPassives::AdjustHealing(Source, Defense, Recipient, 16.f, 2.0), 20.f);
    Defense.Tags.AddTag(RunItemPassives::Effect("Reflect"));
    Defense.Tags.AddTag(RunItemPassives::Effect("Fortify"));
    TArray<FRunEquipmentVisual> Gear;
    Gear.AddDefaulted_GetRef().Armor = 25.f;
    FCombatRoundSkill Hit;
    Hit.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Melee);
    Hit.Power = 35.f;
    TestEqual(TEXT("감소 전 위력으로 계산한 반사량의 소수점 버림"), CombatItemPassives::MitigatePhysicalHit(Gear, &Defense, Recipient, Hit, 1.99), 3.f);
    TestEqual(TEXT("정지 2초 전에는 장비 방어도 25만 적용"), Hit.Power, 28.f, 0.001f);
    Hit.Power = 35.f;
    TestEqual(TEXT("정지 2초 경계부터 방어도 +25로 막은 양도 반사"), CombatItemPassives::MitigatePhysicalHit(Gear, &Defense, Recipient, Hit, 2.0), 5.f);
    TestEqual(TEXT("방어도 50은 일반 피해를 3분의 2로 줄임"), Hit.Power, 35.f * 100.f / 150.f, 0.001f);
    TestTrue(TEXT("피해 적용 전에는 반사 횟수를 쓰지 않는다"), Defense.Cooldowns.IsEmpty());
    Gear[0].Armor = 875.f;
    Hit.Power = 100.f;
    TestEqual(TEXT("반사 피해 상한"), CombatItemPassives::MitigatePhysicalHit(Gear, &Defense, Recipient, Hit, 2.0), 10.f);
    TestTrue(TEXT("방어도 900은 일반 피해를 10분의 1로 줄임"), FMath::IsNearlyEqual(Hit.Power, 10.f, 0.001f));
    Gear[0].Armor = -100.f;
    Hit.Power = 100.f;
    CombatItemPassives::MitigatePhysicalHit(Gear, nullptr, Recipient, Hit, 0.0);
    TestEqual(TEXT("방어도 -100은 일반 피해를 1.5배로 늘림"), Hit.Power, 150.f, 0.001f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEquipmentAttackTargetTest, "ProjectA.Combat.Equipment.AttackTarget", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEquipmentAttackTargetTest::RunTest(const FString& Parameters)
{
    EquippedCombatTests::FFixture Fixture;
    if (!Fixture.Initialize(*this)) return false;
    FCombatRoundUnitView Hero;
    FCombatRoundUnitView First;
    FCombatRoundUnitView Second;
    Hero.Unit = Fixture.Spawn();
    First.Unit = Fixture.Spawn(true);
    Second.Unit = Fixture.Spawn(true);
    if (!TestNotNull(TEXT("장비 착용자"), Hero.Unit.Get())
        || !TestNotNull(TEXT("첫 번째 적"), First.Unit.Get())
        || !TestNotNull(TEXT("두 번째 적"), Second.Unit.Get())) return false;
    Hero.UnitId = 1;
    First.UnitId = 2;
    Second.UnitId = 3;
    Second.Unit->UnitIndex = Second.UnitId;
    First.bEnemy = Second.bEnemy = true;
    Hero.HP = First.HP = Second.HP = 1000.f;
    if (!TestTrue(TEXT("소매치기의 장갑과 긴 추적화 장착"), Fixture.Wear(Hero.Unit, {TEXT("Armor_Hands_Blue_AgiStr"), TEXT("Common_Feet_Trail")}))) return false;
    CombatItemPassives::FState Gear;
    CombatItemPassives::FState Defense;
    CombatItemPassives::Start(Gear, Hero);
    FCombatRoundSkill Melee;
    Melee.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Melee);
    Melee.Power = 10.f;
    const auto CastAt = [&](int32 Target, const FCombatRoundSkill& Skill, double Time)
    {
        Hero.Command.TargetUnitId = Target;
        CombatItemPassives::BeginCast(Gear, Hero, Skill, Time);
    };
    const auto Strike = [&](FCombatRoundUnitView& Target, double Time)
    {
        FCombatRoundSkill Hit = Melee;
        CombatItemPassives::AdjustHit(Gear, Defense, Hero, Target, Hit, Time, true);
        return Hit.Power;
    };
    CastAt(First.UnitId, Melee, 0.0);
    TestEqual(TEXT("최초 지정은 대상 전환에서 제외"), Strike(First, 0.0), 10.f);
    CastAt(First.UnitId, Melee, 1.0);
    TestEqual(TEXT("다른 적이 먼저 맞아도 주 대상은 그대로"), Strike(Second, 1.0), 10.f);
    TestEqual(TEXT("동일 대상을 다시 공격"), Strike(First, 1.0), 10.f);
    FCombatRoundSkill Heal;
    Heal.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Heal);
    CastAt(Hero.UnitId, Heal, 2.0);
    TestEqual(TEXT("회복은 추적화 보호막을 발동하지 않음"), Hero.Unit->GetAttributeSet()->GetShield(), 0.f);
    CastAt(First.UnitId, Melee, 3.0);
    TestEqual(TEXT("회복 전후 같은 공격 대상"), Strike(First, 3.0), 10.f);
    CastAt(Second.UnitId, Melee, 4.0);
    TestEqual(TEXT("전환 순간부터 추적화 가속"), Gear.BoostUntil, 7.0);
    TestEqual(TEXT("첫 전환에 추적화 보호막 획득"), Hero.Unit->GetAttributeSet()->GetShield(), 5.f);
    TestEqual(TEXT("부 대상이 먼저 맞아도 전환 보너스 없음"), Strike(First, 4.0), 10.f);
    TestEqual(TEXT("전환한 주 대상의 첫 타만 강화"), Strike(Second, 4.0), 18.f);
    TestEqual(TEXT("주 대상 연속 타격에는 추가 피해 없음"), Strike(Second, 4.0), 10.f);
    CastAt(First.UnitId, Melee, 5.0);
    TestEqual(TEXT("반대로 전환해도 첫 타 강화"), Strike(First, 5.0), 18.f);
    TestEqual(TEXT("추적화 재사용 대기 중에는 보호막 유지"), Hero.Unit->GetAttributeSet()->GetShield(), 5.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatPassiveCapTest, "ProjectA.Combat.Equipment.PassiveCaps", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatPassiveCapTest::RunTest(const FString& Parameters)
{
    EquippedCombatTests::FFixture Fixture;
    if (!Fixture.Initialize(*this)) return false;
    FCombatRoundUnitView Attacker;
    FCombatRoundUnitView Defender;
    Attacker.Unit = Fixture.Spawn();
    Defender.Unit = Fixture.Spawn(true);
    if (!TestNotNull(TEXT("신발 착용자"), Attacker.Unit.Get()) || !TestNotNull(TEXT("일반 피해 대상"), Defender.Unit.Get())) return false;
    Attacker.UnitId = 1;
    Defender.UnitId = 2;
    Attacker.HP = Defender.HP = 1000.f;
    if (!TestTrue(TEXT("혜성의 궤적 장착"), Fixture.Wear(Attacker.Unit, {TEXT("Common_Feet_Pursuit")}))) return false;
    const auto Strike = [&](float Walked, bool bApproached)
    {
        CombatItemPassives::FState Offense;
        CombatItemPassives::FState Defense;
        CombatItemPassives::Start(Offense, Attacker);
        Offense.Walked = Walked;
        if (bApproached) Offense.Approached.Add(Defender.UnitId);
        FCombatRoundSkill Hit;
        Hit.Power = 10.f;
        Hit.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Melee);
        CombatItemPassives::AdjustHit(Offense, Defense, Attacker, Defender, Hit, 1.0, true);
        return Hit.Power;
    };
    TestEqual(TEXT("접근 거리 1m 미만은 추가 피해 없음"), Strike(99.f, false), 10.f);
    TestEqual(TEXT("접근 거리 1m마다 첫 타 피해 6 증가"), Strike(499.f, false), 34.f);
    TestEqual(TEXT("접근 거리 5m에서 상한 도달"), Strike(500.f, false), 40.f);
    TestEqual(TEXT("장거리 접근도 최대 30만 증가"), Strike(800.f, false), 40.f);
    TestEqual(TEXT("이미 접근한 적에게 다시 발동하지 않음"), Strike(800.f, true), 10.f);
    CombatItemPassives::FState Armor;
    Armor.Tags.AddTag(RunItemPassives::Effect("Harden"));
    const auto Taken = [&](double Now)
    {
        FCombatRoundSkill Hit;
        Hit.Power = 100.f;
        CombatItemPassives::MitigatePhysicalHit({}, &Armor, Defender, Hit, Now);
        return Hit.Power;
    };
    TestEqual(TEXT("4초 전에는 방어도 없음"), Taken(3.99), 100.f);
    TestEqual(TEXT("4초에 방어도 5 적용"), Taken(4.0), 100.f * RunArmorRules::DamageScale(5.f), 0.001f);
    TestEqual(TEXT("세 번 누적되면 더 이상 늘지 않음"), Taken(20.0), 100.f * RunArmorRules::DamageScale(15.f), 0.001f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatLifeShieldTest, "ProjectA.Combat.Equipment.LifeShield", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatLifeShieldTest::RunTest(const FString& Parameters)
{
    EquippedCombatTests::FFixture Fixture;
    if (!Fixture.Initialize(*this)) return false;
    AUnitBase* Unit = Fixture.Spawn();
    if (!TestNotNull(TEXT("거인의 술통 고리 착용자"), Unit)) return false;
    FCombatRoundUnitView Entry;
    Entry.Unit = Unit;
    const auto Check = [&](float MaxHP, float Expected)
    {
        UAS_Unit* Stats = Unit->GetAttributeSet();
        Unit->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetMaxHPAttribute(), MaxHP);
        Unit->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), MaxHP);
        Entry.HP = MaxHP;
        CombatItemPassives::FState State;
        CombatItemPassives::Start(State, Entry);
        TestEqual(FString::Printf(TEXT("최대 HP %.0f의 시작 보호막"), MaxHP), Stats->GetShield(), Expected);
        TestEqual(TEXT("보호막은 HP를 변경하지 않음"), Stats->GetHP(), MaxHP);
        TestTrue(TEXT("전투 종료 시 시작 보호막 제거"), UCombatEffectLibrary::ClearRoundShield(Unit));
    };
    if (!TestTrue(TEXT("거인의 술통 고리 단독 장착"), Fixture.Wear(Unit, {TEXT("Local_Giant")}))) return false;
    Check(6.f, 0.f);
    Check(7.f, 1.f);
    Check(199.f, 29.f);
    Check(200.f, 30.f);
    Check(400.f, 30.f);
    if (!TestTrue(TEXT("고리와 시작 보호막 갑옷 동시 장착"), Fixture.Wear(Unit, {TEXT("Local_Giant"), TEXT("Common_Body_Bark")}))) return false;
    Check(199.f, 41.f);
    Check(400.f, 42.f);
    if (!TestTrue(TEXT("고리를 벗고 갑옷만 유지"), Fixture.Wear(Unit, {TEXT("Common_Body_Bark")}))) return false;
    Check(400.f, 12.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatEquippedCatalogTest, "ProjectA.Combat.Equipment.EquippedCatalog", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatEquippedCatalogTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    using namespace CombatItemPassives;
    EquippedCombatTests::FFixture Fixture;
    if (!Fixture.Initialize(*this)) return false;
    ACombatRoundCoordinator* Round = Fixture.World->SpawnActor<ACombatRoundCoordinator>();
    AUnitBase* Enemy = Fixture.Spawn(true);
    if (!TestNotNull(TEXT("전투 조정자"), Round) || !TestNotNull(TEXT("피격 상대"), Enemy)) return false;
    Round->bAutoBattle = true;
    Round->View.Phase = ECombatRoundPhase::Resolving;
    const auto Begin = [&](AUnitBase* Wearer, AUnitBase* Ally = nullptr)
    {
        Round->CleanupUnits();
        Round->Skills.Reset();
        Round->SimulationTime = 0.0;
        Round->View.ElapsedSeconds = 0.f;
        for (AUnitBase* Unit : {Wearer, Enemy, Ally})
        {
            if (!Unit) continue;
            FCombatRoundUnitView& Entry = Round->View.Units.AddDefaulted_GetRef();
            Entry.UnitId = Unit->UnitIndex;
            Entry.Unit = Unit;
            Entry.bEnemy = Unit == Enemy;
            Entry.HP = Entry.bEnemy ? 1000.f : 250.f;
            Unit->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), Entry.HP);
            Round->Actions.AddDefaulted_GetRef().OriginalLocation = Unit->GetActorLocation();
        }
        if (!Round->AppendUnitSkills(Wearer, nullptr, FSoftObjectPath(), 3.f, Round->View.Units[0], Fixture.Error)) return false;
        Round->ResetAutoBattleRuntime();
        return true;
    };
    // Drive confirmed hits through the server and GAS. Target selection, travel and collision are tested separately.
    // 명중이 확정된 뒤의 서버 판정과 GAS를 실행합니다. 대상 선택·이동·충돌은 별도 테스트에서 검사합니다.
    const auto Impact = [&](int32 Source, int32 Target, const FCombatRoundSkill& Skill, double Time, int32 Hits = 1)
    {
        Round->SimulationTime = Time;
        Round->View.ElapsedSeconds = static_cast<float>(Time);
        FCombatRoundUnitView& Caster = Round->View.Units[Source];
        FCombatRoundUnitView& Recipient = Round->View.Units[Target];
        Caster.Command.UnitId = Caster.UnitId;
        Caster.Command.TargetUnitId = Recipient.UnitId;
        Caster.Command.SkillId = Skill.SkillId;
        Round->Actions[Source].bHasSkillImpact = false;
        Round->TriggerCastPassives(Source, Skill);
        BeginCast(Round->Passives[Source], Caster, Skill, Time);
        for (int32 Hit = 0; Hit < Hits; ++Hit) Round->ApplyHit(Caster.Unit, Recipient.Unit, Skill);
        FinishCast(Round->Passives[Source], Caster, Skill, Time);
        Round->FinishAdditionalEquipment(Source, Skill);
        if (IsAttack(Skill)) ResolveAttackHits(Round->Passives[Source], Caster, Time);
        return Round->Actions[Source].bHasSkillImpact;
    };
    FCombatRoundSkill Strike;
    Strike.Power = 35.f;
    Strike.EffectTags.AddTag(Skill_Effect_Damage);
    Strike.EffectTags.AddTag(Skill_Attack_Melee);
    Strike.EffectTags.AddTag(Skill_Element_Physical);
    FCombatRoundSkill Shot;
    Shot.Kind = ECombatRoundSkillKind::Projectile;
    Shot.Power = 20.f;
    Shot.EffectTags.AddTag(Skill_Effect_Damage);
    Shot.EffectTags.AddTag(Skill_Attack_Magic);
    Shot.EffectTags.AddTag(Skill_Shape_Projectile);
    FCombatRoundSkill Heal;
    Heal.TargetRule = ESkillTargetRule::AllyUnit;
    Heal.Power = 18.f;
    Heal.EffectTags.AddTag(Skill_Effect_Heal);
    const FGameplayTag Dagger = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Dagger"));
    TSet<FName> Items;
    TSet<FName> Actives;
    TSet<FGameplayTag> Passives;
    const bool bAudit = FParse::Param(FCommandLine::Get(), TEXT("ProjectAEquipmentAudit"));
    FString Audit = TEXT("아이템 ID,장비,효과 태그,효과량,재사용 초,전투 한도,개인 발동 기록,대상별 발동 기록,직격 피해,근접 피해,투사체 피해,회복 후 HP,회복 후 보호막,장비 설명\r\n");
    int32 WeaponCount = 0;
    for (const FRunItemDefinition& Base : Fixture.Catalog)
    {
        const FString Id = Base.ItemId.ToString();
        if (Base.Tags.HasTagExact(RunItemCatalog::GetCoreTag())) continue;
        AUnitBase* Wearer = Fixture.Spawn();
        if (!TestNotNull(Id + TEXT(" 착용자"), Wearer)) return false;
        const bool bDagger = Base.Tags.HasTag(Dagger);
        for (int32 Hands = 1; Hands <= (bDagger ? 2 : 1); ++Hands)
        {
            const bool bEquipped = Hands == 1 ? Fixture.Wear(Wearer, {Base.ItemId}) : Fixture.Wear(Wearer, {Base.ItemId, Base.ItemId});
            if (!bEquipped || !Begin(Wearer))
            {
                AddError(Id + TEXT(" 실제 장착 및 전투 초기화 실패 ") + Fixture.Error.ToString());
                return false;
            }
            FState& State = Round->Passives[0];
            FGameplayTagContainer Expected = Base.Tags;
            for (const FGameplayTag Tag : Base.AiRules) Expected.AddTag(Tag);
            TestTrue(Id + TEXT(" 전투에 실제 착용 태그와 투구 AI만 전달"), State.Tags == Expected);
            TestTrue(Id + TEXT(" 비착용 상대에게 효과가 전파되지 않음"), Round->Passives[1].Tags.IsEmpty());
            for (const FGameplayTag Tag : Base.Tags)
            {
                const FRule* Rule = RunItemPassives::Find(Tag);
                if (!Rule) continue;
                Passives.Add(Tag);
                TestFalse(Id + TEXT(" 미착용자는 패시브 발동 불가"), Round->Passives[1].Use(Tag, 0.0));
                EquippedCombatTests::CheckBudget(*this, Id, *Rule, State);
            }
            if (Hands == 1 && !Round->Skills.IsEmpty()) ++WeaponCount;
            for (const FCombatRoundSkill& Skill : Round->Skills)
            {
                const FString Label = Id + TEXT(" / ") + Skill.SkillId.ToString();
                TestTrue(Label + TEXT(" 착용자별 액티브"), Skill.Variant.UnitId == Wearer->UnitIndex && Skill.Variant.Modifiers.HasAllExact(Base.Tags));
                const bool bAttack = IsAttack(Skill);
                AUnitBase* Target = bAttack ? Enemy : Wearer;
                const UAS_Unit* Attributes = Target->GetAttributeSet();
                const float Before = Attributes->GetHP() + Attributes->GetShield();
                if (!TestTrue(Label + TEXT(" 액티브 적중 처리"), Impact(0, bAttack ? 1 : 0, Skill, Round->SimulationTime + 1.0))) continue;
                const float After = Attributes->GetHP() + Attributes->GetShield();
                TestTrue(Label + TEXT(" 공격은 생명력 감소, 지원은 회복 또는 보호막 증가"), bAttack ? After < Before : After > Before);
                Actives.Add(Skill.SkillId);
            }
        }
        // Every wearer receives a real incoming hit and casts both attack and support effects before the lethal boundary.
        // 모든 착용자가 실제 직격을 받고 공격과 지원 효과를 사용한 다음 치명상 경계를 확인합니다.
        FCombatRoundSkill Melee = Strike;
        FCombatRoundSkill Projectile = Shot;
        const TArray<FRunEquipmentVisual>& Worn = Wearer->CharacterEquipment->GetEquipment();
        CombatSkillVariants::ApplyModifiers(Melee, Worn, Wearer->UnitIndex);
        CombatSkillVariants::ApplyModifiers(Projectile, Worn, Wearer->UnitIndex);
        TestTrue(Id + TEXT(" 근접·투사체에 장착 옵션 전달"), Melee.Variant.Modifiers == Base.Tags && Projectile.Variant.Modifiers == Base.Tags);
        const auto LifeAndShield = [](const UAS_Unit* Stats) { return Stats->GetHP() + Stats->GetShield(); };
        const float BeforeHit = LifeAndShield(Wearer->GetAttributeSet());
        TestTrue(Id + TEXT(" 피격"), Impact(1, 0, Strike, 8.0));
        const float Taken = BeforeHit - LifeAndShield(Wearer->GetAttributeSet());
        const float BeforeStrike = LifeAndShield(Enemy->GetAttributeSet());
        TestTrue(Id + TEXT(" 근접 적중"), Impact(0, 1, Melee, 9.0));
        const float BeforeShot = LifeAndShield(Enemy->GetAttributeSet());
        TestTrue(Id + TEXT(" 투사체 적중"), Impact(0, 1, Projectile, 10.0));
        const float AfterShot = LifeAndShield(Enemy->GetAttributeSet());
        TestTrue(Id + TEXT(" 지원 적용"), Impact(0, 0, Heal, 11.0));
        FCombatRoundUnitView& Hero = Round->View.Units[0];
        FState& State = Round->Passives[0];
        Tick(State, Hero, 12.0);
        const FString Details = RunItemPresentation::EquipmentDetails(Base).ToString();
        const FRule* Passive = nullptr;
        int32 Uses = 0;
        int32 TargetUses = 0;
        for (const FGameplayTag Tag : Base.Tags)
        {
            const FRule* Rule = RunItemPassives::Find(Tag);
            if (!Rule) continue;
            Passive = Rule;
            const FString Description = RunItemPassives::Description(*Rule).ToString();
            if (!Description.IsEmpty()) TestTrue(Id + TEXT(" 실제 장착 규칙의 수치와 설명 표시"), Details.Contains(Description));
            const auto CheckRecord = [&](const FActivation& Use)
            {
                TestTrue(Id + TEXT(" 실제 발동 한도"), Use.Count > 0
                    && (Rule->Limit == 0 || Use.Count <= Rule->Limit));
                TestTrue(Id + TEXT(" 실제 재사용 시각"), Use.ReadyAt >= Rule->Interval && Use.ReadyAt <= 12.0 + Rule->Interval);
                if (Rule->Interval > 0.f) TestFalse(Id + TEXT(" 실제 발동 직후 재사용 제한"), Use.CanActivate(*Rule, Use.ReadyAt - 0.001));
                TestEqual(Id + TEXT(" 재사용 경계와 잔여 횟수"), Use.CanActivate(*Rule, Use.ReadyAt), Rule->Limit == 0 || Use.Count < Rule->Limit);
            };
            if (const FActivation* Use = State.Cooldowns.Find(Tag))
            {
                CheckRecord(*Use);
                Uses += Use->Count;
            }
            if (const auto* Records = State.Extra.TargetCooldowns.Find(Tag))
            {
                for (const auto& Pair : *Records)
                {
                    CheckRecord(Pair.Value);
                    TargetUses += Pair.Value.Count;
                }
            }
        }
        if (bAudit)
        {
            // Counts are observations from these combat inputs. A zero can also indicate a continuous modifier or an unmet condition.
            // 발동 횟수는 이 전투 입력에서 관찰한 값입니다. 상시 효과나 조건 미충족도 0으로 기록됩니다.
            const FString RuleText = Passive ? FString::Printf(TEXT("%s,%g,%g,%d"), *Passive->Tag.ToString(), Passive->Amount, Passive->Interval, Passive->Limit) : TEXT(",,,");
            const FString Escaped = Details.Replace(TEXT("\""), TEXT("\"\"")).Replace(TEXT("\n"), TEXT(" / "));
            Audit += FString::Printf(TEXT("%s,\"%s\",%s,%d,%d,%g,%g,%g,%g,%g,\"%s\"\r\n"), *Id, *Base.DisplayName.ToString().Replace(TEXT("\""), TEXT("\"\"")), *RuleText, Uses, TargetUses,
                Taken, BeforeStrike - BeforeShot, BeforeShot - AfterShot, Hero.HP, Wearer->GetAttributeSet()->GetShield(), *Escaped);
        }
        TestEqual(Id + TEXT(" GAS와 전투 체력 일치"), Hero.HP, Wearer->GetAttributeSet()->GetHP());
        for (const FCombatRoundUnitView& Unit : Round->View.Units)
        {
            const UAbilitySystemComponent* ASC = Unit.Unit->GetAbilitySystemComponent();
            for (const FGameplayTag Status : CombatStatusRules::SupportedStatuses())
            {
                const FString Context = Id + (Unit.bEnemy ? TEXT(" 상대 상태 ") : TEXT(" 착용자 상태 ")) + Status.ToString();
                TestEqual(Context, ASC->HasMatchingGameplayTag(Status), CombatStatusRules::Has(Unit.Statuses, Status));
            }
        }
        TestTrue(Id + TEXT(" 치명상 경계 검사 직전 생존"), Hero.HP > 0.f && Wearer->IsUnitAlive());
        const bool bGuard = Base.ItemId == TEXT("Drop_Golem_Accessory");
        const bool bPhoenix = Base.ItemId == TEXT("Armor_Chest_Orange_Phoenix");
        const float Fatal = Hero.HP + Wearer->GetAttributeSet()->GetShield();
        Round->ApplyStatusDamage(0, Enemy, Status_Poisoned, Fatal);
        TestEqual(Id + TEXT(" 치명상 방지 발동 여부"), State.bSpentLife, bGuard || bPhoenix);
        TestEqual(Id + TEXT(" 체력과 보호막 합만큼 피해를 받은 뒤 생존 여부"), Wearer->IsUnitAlive(), bGuard || bPhoenix);
        if (bGuard || bPhoenix) Round->ApplyStatusDamage(0, Enemy, Status_Poisoned, Fatal + 100.f);
        TestFalse(Id + TEXT(" 치명상 방지 소진 후 사망"), Wearer->IsUnitAlive());
        Grant(Hero, 20.f, true);
        Grant(Hero, 20.f);
        TestEqual(Id + TEXT(" 패시브가 사망자를 되살리지 않음"), Wearer->GetAttributeSet()->GetHP(), 0.f);
        TestEqual(Id + TEXT(" 사망 시 보호막 제거 및 재부여 차단"), Wearer->GetAttributeSet()->GetShield(), 0.f);
        Round->CleanupUnits();
        TestFalse(Id + TEXT(" 전투 종료 시 생존 판정 해제"), Wearer->GetAttributeSet()->OnLethalDamage.IsBound());
        TestFalse(Id + TEXT(" 전투 종료 시 회복 판정 해제"), Wearer->GetAttributeSet()->OnHealingResolved.IsBound());
        TestFalse(Id + TEXT(" 전투 종료 시 흡수 판정 해제"), Wearer->GetAttributeSet()->OnShieldAbsorbed.IsBound());
        for (const FGameplayTag Status : CombatStatusRules::SupportedStatuses())
        {
            TestFalse(Id + TEXT(" 다음 장비 검사에 상대 상태가 남지 않음 ") + Status.ToString(), Enemy->GetAbilitySystemComponent()->HasMatchingGameplayTag(Status));
        }
        if (!TestTrue(Id + TEXT(" 전투 종료 후 착용자 제거"), Wearer->Destroy())) return false;
        TestFalse(Id + TEXT(" 다음 장비 검사에 이전 착용자가 남지 않음"), IsValid(Wearer));
        Items.Add(Base.ItemId);
    }
    TestEqual(TEXT("동력핵을 제외하고 장착부터 사망까지 확인한 장비"), Items.Num(), 869);
    TestEqual(TEXT("실제 장착 시 액티브를 제공하는 장비"), WeaponCount, 218);
    TestEqual(TEXT("쌍수 전용을 포함해 적중한 무기 액티브"), Actives.Num(), 66);
    TestEqual(TEXT("발동 제한을 확인한 패시브"), Passives.Num(), 241);
    if (bAudit)
    {
        const FString Path = FPaths::ProjectSavedDir() / TEXT("BalanceProbes") / TEXT("EquipmentAudit.csv");
        TestTrue(TEXT("장비별 실측 결과 저장"), FFileHelper::SaveStringToFile(Audit, *Path, FFileHelper::EEncodingOptions::ForceUTF8));
    }

    AUnitBase* Hero = Fixture.Spawn();
    if (!TestNotNull(TEXT("조합 검사 착용자"), Hero)) return false;
    if (!TestTrue(TEXT("화상 장갑·중독 액세서리·지원 신발 동시 장착"), Fixture.Wear(Hero, {TEXT("Common_Hands_Wick"), TEXT("Common_Acc_Pool"), TEXT("Common_Feet_Silk")}) && Begin(Hero))) return false;
    FCombatRoundSkill Arrow = Shot;
    Arrow.EffectTags.RemoveTag(Skill_Attack_Magic);
    Arrow.EffectTags.AddTag(Skill_Element_Physical);
    Add(Arrow, Status_Burning, 4);
    Add(Arrow, Status_Poisoned, 1);
    Add(Arrow, Status_Bleeding, 2);
    CombatSkillVariants::ApplyModifiers(Arrow, Hero->CharacterEquipment->GetEquipment(), Hero->UnitIndex);
    const auto CheckStacks = [&](double Time, int32 Fire, int32 Poison, int32 Bleed)
    {
        const FString Label = FString::Printf(TEXT("%.2f초 연속 적중"), Time);
        TestTrue(Label, Impact(0, 1, Arrow, Time, 2));
        TestEqual(Label + TEXT(" 단일 시전 2연타"), Round->Passives[0].Contacts.FindRef(Enemy->UnitIndex), 2);
        TestEqual(Label + TEXT(" 화상 중첩"), CombatStatusRules::GetValue(Round->View.Units[1].Statuses, Status_Burning), Fire);
        TestEqual(Label + TEXT(" 중독 중첩"), CombatStatusRules::GetValue(Round->View.Units[1].Statuses, Status_Poisoned), Poison);
        TestEqual(Label + TEXT(" 출혈 중첩"), CombatStatusRules::GetValue(Round->View.Units[1].Statuses, Status_Bleeding), Bleed);
    };
    // No status pulse between casts. Each contact pair applies the base stacks once, plus bonuses on independent timers.
    // 시전 사이 상태 갱신 없이 각 연타의 기본 중첩은 한 번만 주고 장비 보너스는 각 재사용 시각에 더합니다.
    CheckStacks(1.0, 7, 3, 2);
    CheckStacks(3.99, 11, 4, 4);
    CheckStacks(4.0, 15, 7, 6);
    CheckStacks(7.0, 22, 10, 8);
    // Burn, poison and bleed have no per-cast or held limit.
    // 화상·중독·출혈은 시전당·보유 상한이 없습니다.
    for (FCombatStatusApplication& Application : Arrow.StatusApplications)
    {
        if (Application.Status == Status_Burning) Application.Value = 20;
        if (Application.Status == Status_Poisoned) Application.Value = 9;
        if (Application.Status == Status_Bleeding) Application.Value = 10;
    }
    CheckStacks(7.5, 42, 19, 18);
    TestTrue(TEXT("지원 신발 첫 발동"), Impact(0, 0, Heal, 8.0));
    TestEqual(TEXT("지원 시 보호막 획득"), Hero->GetAttributeSet()->GetShield(), 8.f);
    TestTrue(TEXT("지원 신발 재사용 전 회복"), Impact(0, 0, Heal, 13.99));
    TestEqual(TEXT("재사용 전 중첩 차단"), Hero->GetAttributeSet()->GetShield(), 8.f);
    TestTrue(TEXT("지원 신발 6초 경계 회복"), Impact(0, 0, Heal, 14.0));
    TestEqual(TEXT("재사용 후 보호막 중첩"), Hero->GetAttributeSet()->GetShield(), 16.f);

    AUnitBase* Ally = Fixture.Spawn();
    if (!TestNotNull(TEXT("정화 장갑의 지원 대상"), Ally)) return false;
    Ally->UnitIndex = 3;
    if (!TestTrue(TEXT("정화 장갑을 장착하고 아군을 지원"), Fixture.Wear(Hero, {TEXT("Common_Hands_Cure")}) && Begin(Hero, Ally))) return false;
    int32 ShieldSource = INDEX_NONE;
    float ShieldAmount = 0.f;
    Ally->GetAttributeSet()->OnCombatEffectResolved.BindLambda([&](int32 SourceId, const FText&, ECombatReportKind Kind, const FCombatReportEvent& Event, const FCombatReportSource&)
    {
        if (Kind != ECombatReportKind::Shield) return;
        ShieldSource = SourceId;
        ShieldAmount += Event.Amount;
    });
    TestTrue(TEXT("해로운 상태가 없는 아군에게 지원 적중"), Impact(0, 2, Heal, 1.0));
    Ally->GetAttributeSet()->OnCombatEffectResolved.Unbind();
    TestEqual(TEXT("정화 대신 부여한 보호막 수치"), ShieldAmount, 12.f);
    TestEqual(TEXT("정화 보호막의 제공자는 장갑 착용자"), ShieldSource, Hero->UnitIndex);

    if (!TestTrue(TEXT("골렘의 핵과 불사조 갑옷 동시 장착"), Fixture.Wear(Hero, {TEXT("Drop_Golem_Accessory"), TEXT("Armor_Chest_Orange_Phoenix")}) && Begin(Hero))) return false;
    FCombatRoundSkill Lethal = Strike;
    Lethal.Power = 10000.f;
    TestTrue(TEXT("치명적 직격 적중"), Impact(1, 0, Lethal, 1.0));
    TestEqual(TEXT("골렘의 핵이 직격을 무효화"), Hero->GetAttributeSet()->GetHP(), 250.f);
    TestEqual(TEXT("직격 방어 보호막"), Hero->GetAttributeSet()->GetShield(), 25.f);
    TestTrue(TEXT("후속 GAS 피해 적용"), UCombatEffectLibrary::ApplyDamageToUnit(Enemy, Hero, UGE_Damage::StaticClass(), 275.f));
    TestFalse(TEXT("직격과 부가 피해에 서로 다른 생존 장비를 중복 발동하지 않음"), Hero->IsUnitAlive());

    AUnitBase* Victim = Fixture.Spawn();
    AUnitBase* Neighbor = Fixture.Spawn();
    if (!TestNotNull(TEXT("직격 대상"), Victim) || !TestNotNull(TEXT("방전 대상"), Neighbor)) return false;
    Neighbor->UnitIndex = 3;
    if (!TestTrue(TEXT("화상 전파 장비와 대상 준비"), Fixture.Wear(Enemy, {TEXT("Common_Acc_Cinder")}) && Fixture.Wear(Victim, {TEXT("Weapon_Dagger_White")})
        && Begin(Victim, Neighbor))) return false;
    FCombatRoundSkill Debuffs;
    Add(Debuffs, Status_Bleeding, 2);
    Add(Debuffs, Status_Burning, 3);
    Add(Debuffs, Status_Shocked, 4);
    Round->ApplyStatusesFromHit(0, Debuffs, 1);
    UAbilitySystemComponent* VictimASC = Victim->GetAbilitySystemComponent();
    if (!TestTrue(TEXT("피격 전 출혈 태그"), VictimASC->HasMatchingGameplayTag(Status_Bleeding))) return false;
    TestTrue(TEXT("상태 보유 중 치명적 직격"), Impact(1, 0, Lethal, 1.0));
    TestFalse(TEXT("직격으로 사망"), Victim->IsUnitAlive());
    TestEqual(TEXT("주변 아군에 한 번만 방전"), Neighbor->GetAttributeSet()->GetHP(), 246.f);
    TestEqual(TEXT("사망 직전의 화상 전파"), CombatStatusRules::GetValue(Round->View.Units[2].Statuses, Status_Burning), 6);
    TestTrue(TEXT("직격 사망 직후 상태 목록 정리"), Round->View.Units[0].Statuses.IsEmpty());
    for (const FGameplayTag Status : {Status_Bleeding.GetTag(), Status_Burning.GetTag(), Status_Shocked.GetTag()})
    {
        TestFalse(Status.ToString(), VictimASC->HasMatchingGameplayTag(Status));
    }

    // The star scepter: a meteor that reaches two enemies charges one bolt, which bursts around its first target.
    // 별을 떨구는 홀: 운석이 적 둘을 맞히면 마력탄 한 번분이 충전되어 첫 대상 주변에서 터집니다.
    AUnitBase* Mage = Fixture.Spawn();
    AUnitBase* Close = Fixture.Spawn(true);
    AUnitBase* Distant = Fixture.Spawn(true);
    if (!TestNotNull(TEXT("운석 시전자"), Mage) || !TestNotNull(TEXT("폭발 범위 안의 적"), Close) || !TestNotNull(TEXT("폭발 범위 밖의 적"), Distant)) return false;
    Close->UnitIndex = 4;
    Distant->UnitIndex = 5;
    Close->SetActorLocation(Enemy->GetActorLocation() + FVector(150.f, 0.f, 0.f));
    Distant->SetActorLocation(Enemy->GetActorLocation() + FVector(0.f, 350.f, 0.f));
    if (!TestTrue(TEXT("별을 떨구는 홀 장착"), Fixture.Wear(Mage, {TEXT("Weapon_Staff_Orange")}) && Begin(Mage))) return false;
    const auto AddNearbyFoes = [&]()
    {
        for (AUnitBase* Foe : {Close, Distant})
        {
            FCombatRoundUnitView& Entry = Round->View.Units.AddDefaulted_GetRef();
            Entry.UnitId = Foe->UnitIndex;
            Entry.Unit = Foe;
            Entry.bEnemy = true;
            Entry.HP = Foe->GetAttributeSet()->GetHP();
            Round->Actions.AddDefaulted_GetRef().OriginalLocation = Foe->GetActorLocation();
        }
        Round->ResetAutoBattleRuntime();
    };
    AddNearbyFoes();
    const FCombatRoundSkill* Meteor = Round->FindSkill(TEXT("Skill.Active.Meteor"), Mage->UnitIndex);
    const FCombatRoundSkill* Bolt = Round->FindSkill(TEXT("Skill.Active.Bolt"), Mage->UnitIndex);
    if (!TestNotNull(TEXT("홀의 낙하 운석"), Meteor) || !TestNotNull(TEXT("홀의 마력탄"), Bolt)) return false;
    const auto HealthOf = [&](int32 Index) { return Round->View.Units[Index].Unit->GetAttributeSet()->GetHP(); };
    // Returns how much HP the first target, the close enemy and the distant enemy lost to one cast.
    // 한 번의 시전으로 첫 대상, 가까운 적, 먼 적이 잃은 HP를 돌려줍니다.
    const auto CastAt = [&](const FCombatRoundSkill& Skill, std::initializer_list<int32> Targets, double Time)
    {
        const FVector Before(HealthOf(1), HealthOf(2), HealthOf(3));
        Round->SimulationTime = Time;
        Round->View.ElapsedSeconds = static_cast<float>(Time);
        FCombatRoundUnitView& Caster = Round->View.Units[0];
        Caster.Command.UnitId = Caster.UnitId;
        Caster.Command.TargetUnitId = Round->View.Units[*Targets.begin()].UnitId;
        Caster.Command.SkillId = Skill.SkillId;
        BeginCast(Round->Passives[0], Caster, Skill, Time);
        for (const int32 Target : Targets) Round->ApplyHit(Caster.Unit, Round->View.Units[Target].Unit, Skill);
        FinishCast(Round->Passives[0], Caster, Skill, Time);
        return Before - FVector(HealthOf(1), HealthOf(2), HealthOf(3));
    };
    FVector Lost = CastAt(*Bolt, {1}, 1.0);
    TestTrue(TEXT("충전 없는 마력탄은 주 대상만 피해"), Lost.X > 0.0 && Lost.Y == 0.0 && Lost.Z == 0.0);
    CastAt(*Meteor, {1}, 2.0);
    TestFalse(TEXT("적 하나만 맞힌 운석은 충전하지 않음"), Round->Passives[0].bBoltBurst);
    CastAt(*Meteor, {1, 2}, 3.0);
    TestTrue(TEXT("적 둘을 맞힌 운석은 마력탄을 충전"), Round->Passives[0].bBoltBurst);
    Lost = CastAt(*Bolt, {1}, 4.0);
    TestTrue(TEXT("충전된 마력탄은 2m 안의 다른 적에게 절반 피해"), Lost.X > 0.0 && FMath::IsNearlyEqual(Lost.Y, Lost.X * 0.5, 0.01));
    TestEqual(TEXT("2m 밖의 적은 폭발 피해 없음"), Lost.Z, 0.0);
    TestFalse(TEXT("충전은 한 번만 사용"), Round->Passives[0].bBoltBurst);
    Lost = CastAt(*Bolt, {1}, 5.0);
    TestTrue(TEXT("다음 마력탄은 다시 주 대상만 피해"), Lost.X > 0.0 && Lost.Y == 0.0);

    // A thousand nights: the dagger's own option reaches the fan of knives it grants.
    // 천 갈래의 밤: 단검에 붙은 옵션이 그 단검이 주는 부채칼 던지기에 적용됩니다.
    AUnitBase* Rogue = Fixture.Spawn();
    if (!TestNotNull(TEXT("부채칼 시전자"), Rogue)) return false;
    if (!TestTrue(TEXT("천 갈래의 밤 장착"), Fixture.Wear(Rogue, {TEXT("Common_Dagger_Silk")}) && Begin(Rogue))) return false;
    const FCombatRoundSkill* Knives = Round->FindSkill(TEXT("Skill.Active.Fan"), Rogue->UnitIndex);
    if (TestNotNull(TEXT("천 갈래의 밤의 부채칼 던지기"), Knives)) TestEqual(TEXT("부채칼 관통 1회"), Knives->Variant.PierceCount, 1);

    // Weapon effects: each wearer uses its own actives through the server hit path.
    // 무기 고유 효과: 착용자가 자기 액티브를 서버 적중 경로로 사용합니다.
    AUnitBase* Friend = Fixture.Spawn();
    if (!TestNotNull(TEXT("무기 효과의 지원 대상"), Friend)) return false;
    Friend->UnitIndex = 6;
    if (!TestTrue(TEXT("이전 검사의 상대 장비 해제"), Fixture.Wear(Enemy, {}))) return false;
    const auto Arm = [&](std::initializer_list<FName> Ids, AUnitBase* Partner = nullptr) -> AUnitBase*
    {
        AUnitBase* Unit = Fixture.Spawn();
        if (Unit && Fixture.Wear(Unit, Ids) && Begin(Unit, Partner)) return Unit;
        AddError(Ids.begin()->ToString() + TEXT(" 장착 및 전투 초기화 실패 ") + Fixture.Error.ToString());
        return nullptr;
    };
    const auto Find = [&](const TCHAR* Name)
    {
        const FCombatRoundSkill* Found = Round->FindSkill(Name, Round->View.Units[0].UnitId);
        TestNotNull(Name, Found);
        return Found;
    };
    const auto LifeOf = [](AUnitBase* Unit) { return Unit->GetAttributeSet()->GetHP(); };
    const auto WardOf = [](AUnitBase* Unit) { return Unit->GetAttributeSet()->GetShield(); };
    // Returns the HP and shield the target lost to one cast.
    // 한 번의 시전으로 대상이 잃은 HP와 보호막의 합을 돌려줍니다.
    const auto Dealt = [&](int32 Source, int32 Target, const FCombatRoundSkill& Skill, double Time, int32 Hits = 1)
    {
        AUnitBase* Unit = Round->View.Units[Target].Unit;
        const float Before = LifeOf(Unit) + WardOf(Unit);
        Impact(Source, Target, Skill, Time, Hits);
        return Before - LifeOf(Unit) - WardOf(Unit);
    };

    // Check the received damage at both distance boundaries.
    // 거리 경계 두 곳의 실제 피해를 확인합니다.
    AUnitBase* Shawl = Arm({TEXT("Trade_DesertOasis")});
    if (!Shawl) return false;
    const FVector EnemyOrigin = Enemy->GetActorLocation();
    const auto DamageAt = [&](float Distance, double Time)
    {
        Enemy->SetActorLocation(Shawl->GetActorLocation() + FVector(Distance, 0.f, 0.f));
        return Dealt(1, 0, Shot, Time);
    };
    TestEqual(TEXT("신기루 숄: 정확히 2m에서 직격 피해 15% 증가"), DamageAt(200.f, 1.0), 23.f, 0.01f);
    TestEqual(TEXT("신기루 숄: 2m 초과 시 근거리 약점 없음"), DamageAt(201.f, 2.0), 20.f, 0.01f);
    TestEqual(TEXT("신기루 숄: 4m 미만에서 감소 없음"), DamageAt(399.f, 3.0), 20.f, 0.01f);
    TestEqual(TEXT("신기루 숄: 정확히 4m에서 직격 피해 30% 감소"), DamageAt(400.f, 4.0), 14.f, 0.01f);
    Enemy->SetActorLocation(EnemyOrigin);
    AUnitBase* Veil = Arm({TEXT("Local_Crystal")});
    if (!Veil) return false;
    Round->ApplyStatusDamage(0, Enemy, Status_Poisoned, 5.f);
    TestEqual(TEXT("자수정 장막: 상태 피해에는 발동하지 않음"), WardOf(Veil), 0.f);
    Impact(1, 0, Shot, 1.0);
    TestEqual(TEXT("자수정 장막: 마법 직격은 경감 없이 모두 받음"), LifeOf(Veil), 225.f, 0.01f);
    TestEqual(TEXT("자수정 장막: 직격을 받은 뒤 보호막 6"), WardOf(Veil), 6.f);
    Impact(1, 0, Strike, 4.99);
    TestEqual(TEXT("자수정 장막: 4초 전에는 다시 얻지 않음"), WardOf(Veil), 0.f);
    Impact(1, 0, Strike, 5.0);
    TestEqual(TEXT("자수정 장막: 4초 뒤 일반 직격에도 보호막 6"), WardOf(Veil), 6.f);

    // The opening shield depends on whether any enemy carries a healing skill.
    // 시작 보호막은 적이 회복 스킬을 가졌는지에 따라 달라집니다.
    AUnitBase* Mask = Arm({TEXT("Armor_Head_Green_PriestHunter")});
    if (!Mask) return false;
    TestEqual(TEXT("성가를 끊는 가면: 적 회복사가 없으면 시작 보호막 8"), WardOf(Mask), 8.f);
    Mask->GetAttributeSet()->SetShield(0.f);
    Heal.SkillId = TEXT("Test.EnemyHeal");
    Round->Skills.Add(Heal);
    Round->View.Units[1].SkillIds = {Heal.SkillId};
    Round->ResetAutoBattleRuntime();
    TestEqual(TEXT("성가를 끊는 가면: 적 회복사가 있으면 보호막 없음"), WardOf(Mask), 0.f);
    Heal.SkillId = NAME_None;

    if (!Arm({TEXT("Armor_Head_Purple_Sage")})) return false;
    const auto SetStats = [&](float Strength, float Intelligence)
    {
        UAbilitySystemComponent* ASC = Enemy->GetAbilitySystemComponent();
        ASC->SetNumericAttributeBase(UAS_Unit::GetStrengthAttribute(), Strength);
        ASC->SetNumericAttributeBase(UAS_Unit::GetIntelligenceAttribute(), Intelligence);
    };
    SetStats(5.f, 5.f);
    const float EvenStrike = Dealt(0, 1, Strike, 1.0);
    SetStats(5.f, 6.f);
    TestEqual(TEXT("심문관의 은관: 지능이 더 높은 적에게 모든 직격 피해 10% 증가"), Dealt(0, 1, Strike, 2.0, 2), EvenStrike * 2.2f, 0.01f);
    SetStats(6.f, 5.f);
    TestEqual(TEXT("심문관의 은관: 힘이 더 높은 적에게는 증가 없음"), Dealt(0, 1, Strike, 3.0), EvenStrike, 0.01f);
    SetStats(0.f, 0.f);

    // A prayer heals two units. The rosary and the robe each have their own cap and spend at different times.
    // 기도 한 번으로 두 명을 회복하고 묵주와 법의의 개별 상한과 서로 다른 소모 시점을 검사합니다.
    AUnitBase* Robe = Arm({TEXT("Common_Staff_Spring"), TEXT("Accessory_Blue_Pilgrim"), TEXT("Common_Body_Silk")}, Friend);
    if (!Robe) return false;
    const FCombatRoundSkill* LinkedPrayer = Find(TEXT("Skill.Active.RelayHeal"));
    const FCombatRoundSkill* SinglePrayer = Find(TEXT("Skill.Active.Heal"));
    const FCombatRoundSkill* MagicBolt = Find(TEXT("Skill.Active.Bolt"));
    if (!LinkedPrayer
        || !SinglePrayer
        || !MagicBolt) return false;
    const float PlainBolt = Dealt(0, 1, *MagicBolt, 0.5);
    Impact(0, 2, *LinkedPrayer, 1.0);
    TestEqual(TEXT("묵주: 두 대상 회복 16과 10의 절반을 최대 12까지 저장"), Round->Passives[0].StoredHealing, 12.f);
    // The staff shields the second ally its linked prayer heals, which is the wearer here.
    // 스태프는 이어지는 기도가 두 번째로 치유한 아군에게 보호막을 주며 여기서는 착용자입니다.
    TestEqual(TEXT("샘물의 두 갈래: 두 번째로 치유한 착용자에게 보호막 6"), WardOf(Robe), 6.f);
    Robe->GetAttributeSet()->SetShield(0.f);
    TestEqual(TEXT("법의: 마법 직격을 경감하지 않음"), Dealt(1, 0, Shot, 2.0), 20.f, 0.01f);
    TestEqual(TEXT("법의: 보호막 없이 받은 피해는 저장하지 않음"), Round->Passives[0].StoredMagic, 0.f);
    Robe->GetAttributeSet()->SetShield(10.f);
    Impact(1, 0, Shot, 2.5);
    TestEqual(TEXT("법의: 보호막이 흡수한 10의 30%만 저장"), Round->Passives[0].StoredMagic, 3.f, 0.01f);
    Robe->GetAttributeSet()->SetShield(10.f);
    Round->ApplyStatusDamage(0, Enemy, Status_Poisoned, 10.f);
    TestEqual(TEXT("법의: 상태 피해를 흡수한 양도 저장"), Round->Passives[0].StoredMagic, 6.f, 0.01f);
    Robe->GetAttributeSet()->SetShield(100.f);
    Round->ApplyStatusDamage(0, Enemy, Status_Poisoned, 100.f);
    TestEqual(TEXT("법의: 흡수량은 최대 30까지 저장"), Round->Passives[0].StoredMagic, 30.f);
    TestEqual(TEXT("법의: 일반 직격 피해 10% 증가"), Dealt(1, 0, Strike, 4.0), 38.5f, 0.01f);
    Impact(0, 2, *SinglePrayer, 6.0);
    TestEqual(TEXT("묵주: 작은 회복이 큰 저장값의 만료를 연장하지 않음"), Round->Passives[0].StoredHealingUntil, 9.0);
    TestEqual(TEXT("묵주와 법의: 첫 직격에만 두 저장값을 합산"), Dealt(0, 1, *MagicBolt, 8.99, 2), PlainBolt * 2.f + 42.f, 0.01f);
    Impact(0, 2, *SinglePrayer, 11.0);
    TestEqual(TEXT("묵주: 정확히 8초가 지나면 추가 피해 없음"), Dealt(0, 1, *MagicBolt, 19.0), PlainBolt, 0.01f);
    FCombatRoundSkill SmallPrayer = *SinglePrayer;
    SmallPrayer.Power = 7.f;
    Impact(0, 2, SmallPrayer, 20.0);
    Impact(0, 2, *SinglePrayer, 24.99);
    TestEqual(TEXT("묵주: 소수점 버림, 5초 전에 다시 회복해도 저장하지 않음"), Dealt(0, 1, *MagicBolt, 25.0), PlainBolt + 3.f, 0.01f);
    Impact(0, 2, *SinglePrayer, 26.0);
    Robe->GetAttributeSet()->SetShield(20.f);
    Impact(1, 0, Shot, 26.1);
    Impact(0, 1, *MagicBolt, 26.2, 0);
    TestEqual(TEXT("공격 주문이 빗나가면 묵주만 소모하고 법의의 저장량은 유지"), Dealt(0, 1, *MagicBolt, 27.0), PlainBolt + 6.f, 0.01f);

    AUnitBase* Ring = Arm({TEXT("Trade_Vampire"), TEXT("Drop_Troll_Body")});
    if (!Ring) return false;
    Impact(0, 1, Strike, 1.0);
    TestEqual(TEXT("혈석 반지: 첫 직접 HP 피해 시 10 회복"), LifeOf(Ring), 260.f);
    TestEqual(TEXT("동굴 트롤의 돌가죽: 반지로 회복한 양의 절반을 보호막으로 획득"), WardOf(Ring), 5.f);
    Impact(0, 1, Strike, 2.0);
    TestEqual(TEXT("혈석 반지: 직접 피해 회복은 한 번만 발동"), LifeOf(Ring), 260.f);
    Grant(Round->View.Units[0], Life(Round->View.Units[0]) - LifeOf(Ring) - 5.f, true);
    TestEqual(TEXT("동굴 트롤의 돌가죽: 실제 회복 보호막 한도 40"), WardOf(Ring), 40.f);
    Impact(0, 0, Heal, 3.0);
    TestEqual(TEXT("혈석 반지: 실제 회복 5를 제외한 초과량 13만 전환"), WardOf(Ring), 53.f);
    Impact(0, 0, Heal, 4.0);
    TestEqual(TEXT("혈석 반지: 최대 체력에서도 한도 25 중 남은 12 전환"), WardOf(Ring), 65.f);
    Ring->GetAttributeSet()->SetShield(0.f);
    Impact(0, 0, Heal, 5.0);
    TestEqual(TEXT("혈석 반지: 보호막이 사라져도 전투당 한도 유지"), WardOf(Ring), 0.f);

    if (!TestTrue(TEXT("상대가 불티막이 외투 착용"), Fixture.Wear(Enemy, {TEXT("Common_Body_Lining")}))) return false;
    AUnitBase* Crown = Arm({TEXT("Armor_Head_Orange_BurningCrown")});
    if (!Crown) return false;
    const auto StacksOn = [&](int32 Index, FGameplayTag Status) { return CombatStatusRules::GetValue(Round->View.Units[Index].Statuses, Status); };
    // The coat shields before GAS resolves the incoming hit, so the same hit spends the ward.
    // 외투가 직격 피해 판정 전에 보호막을 부여하므로 같은 직격이 보호막을 소모합니다.
    TestEqual(TEXT("불타는 왕관: 외투의 보호막 10이 직격 35를 흡수해 HP 25 감소"), Dealt(0, 1, Strike, 1.0), 25.f);
    TestEqual(TEXT("불타는 왕관: 상대 외투가 첫 화상을 차단"), StacksOn(1, Status_Burning), 0);
    TestEqual(TEXT("불타는 왕관: 직격에 소모된 보호막은 남지 않음"), WardOf(Enemy), 0.f);
    TestEqual(TEXT("불타는 왕관: 자기 화상은 적 방어와 무관"), StacksOn(0, Status_Burning), 1);
    const auto SelfShares = CombatStatusRules::GetShares(Round->View.Units[0].Statuses, Status_Burning);
    TestTrue(TEXT("불타는 왕관: 자기 화상의 부여자는 착용자"), SelfShares.Num() == 1 && SelfShares[0].UnitId == Crown->UnitIndex);
    Impact(0, 1, Strike, 3.99);
    TestEqual(TEXT("불타는 왕관: 쿨타임 중 자기 화상 없음"), StacksOn(0, Status_Burning), 1);
    Impact(0, 1, Strike, 4.0, 2);
    TestEqual(TEXT("불타는 왕관: 3초 경계에 두 타 중 첫 타만 화상 부여"), StacksOn(1, Status_Burning), 2);
    TestEqual(TEXT("불타는 왕관: 자기 화상도 시전당 한 번"), StacksOn(0, Status_Burning), 2);

    if (!TestTrue(TEXT("상대 외투 해제"), Fixture.Wear(Enemy, {}))) return false;
    AUnitBase* ProtectedCrown = Arm({TEXT("Armor_Head_Orange_BurningCrown"), TEXT("Common_Body_Lining"), TEXT("Armor_Hands_Purple_Fire")});
    if (!ProtectedCrown) return false;
    Impact(0, 1, Strike, 1.0);
    TestEqual(TEXT("불티막이 외투: 왕관의 첫 자기 화상도 차단"), StacksOn(0, Status_Burning), 0);
    TestEqual(TEXT("불티막이 외투: 자기 화상을 막으면 직격을 받지 않은 착용자에게 보호막 10 유지"), WardOf(ProtectedCrown), 10.f);
    TestEqual(TEXT("불타는 왕관: 적에게 거는 화상은 장갑의 추가량 포함"), StacksOn(1, Status_Burning), 4);
    Impact(0, 1, Strike, 4.0);
    TestEqual(TEXT("불타는 왕관: 두 번째 자기 화상에는 외투와 장갑의 추가량 모두 미적용"), StacksOn(0, Status_Burning), 1);
    TestEqual(TEXT("불티막이 외투: 전투 중 한 번만 보호막 부여"), WardOf(ProtectedCrown), 10.f);

    if (!TestTrue(TEXT("상대가 해독 앞치마 착용"), Fixture.Wear(Enemy, {TEXT("Common_Body_Toxin")}))) return false;
    if (!Arm({TEXT("Trade_Mushroom")})) return false;
    FCombatRoundSkill SeedPoison;
    Add(SeedPoison, Status_Poisoned, 3);
    Round->ApplyStatusesFromHit(1, SeedPoison, 0);
    Impact(0, 1, Strike, 1.0);
    TestEqual(TEXT("포자 밟는 장화: 단독 대상의 추가 중독도 해독 앞치마로 방어"), StacksOn(1, Status_Poisoned), 3);
    if (!TestTrue(TEXT("상대 해독 앞치마 해제"), Fixture.Wear(Enemy, {}))) return false;
    AUnitBase* SporeOwner = Arm({TEXT("Trade_Mushroom")});
    if (!SporeOwner) return false;
    Round->ApplyStatusesFromHit(1, SeedPoison, 0);
    Impact(0, 1, Strike, 1.0);
    TestEqual(TEXT("포자 밟는 장화: 다른 적이 없으면 같은 적에게 중독 1"), StacksOn(1, Status_Poisoned), 4);
    Round->SimulationTime = 5.0;
    Round->ApplyHit(SporeOwner, Enemy, Strike);
    TestEqual(TEXT("포자 밟는 장화: 4초 뒤 같은 시전의 후속 타격에는 발동하지 않음"), StacksOn(1, Status_Poisoned), 4);
    Impact(0, 1, Strike, 5.0);
    TestEqual(TEXT("포자 밟는 장화: 4초 뒤 새 시전에는 재발동"), StacksOn(1, Status_Poisoned), 5);

    if (!Begin(SporeOwner)) return false;
    AddNearbyFoes();
    Round->ApplyStatusesFromHit(1, SeedPoison, 0);
    Close->SetActorLocation(EnemyOrigin + FVector(300.f, 0.f, 100.f));
    Distant->SetActorLocation(EnemyOrigin + FVector(301.f, 0.f, 0.f));
    Impact(0, 1, Strike, 1.0, 2);
    TestEqual(TEXT("포자 밟는 장화: 높이와 무관하게 수평 3m 경계에 중독 2 한 번 전파"), StacksOn(2, Status_Poisoned), 2);
    TestEqual(TEXT("포자 밟는 장화: 전파 대상이 있으면 원래 대상은 추가 중독 없음"), StacksOn(1, Status_Poisoned), 3);
    TestEqual(TEXT("포자 밟는 장화: 3m 초과 대상 제외"), StacksOn(3, Status_Poisoned), 0);
    Distant->SetActorLocation(EnemyOrigin + FVector(150.f, 0.f, 0.f));
    Impact(0, 1, Strike, 5.0);
    TestEqual(TEXT("포자 밟는 장화: 범위 안 두 대상 중 가까운 대상에게 전파"), StacksOn(3, Status_Poisoned), 2);
    TestEqual(TEXT("포자 밟는 장화: 더 먼 대상의 중독은 그대로 유지"), StacksOn(2, Status_Poisoned), 2);
    const auto SporeShares = CombatStatusRules::GetShares(Round->View.Units[3].Statuses, Status_Poisoned);
    TestTrue(TEXT("포자 밟는 장화: 전파한 중독을 착용자에게 귀속"), SporeShares.Num() == 1 && SporeShares[0].UnitId == SporeOwner->UnitIndex);

    AUnitBase* Guard = Arm({TEXT("Shield_Thorns")});
    if (!Guard) return false;
    float Mark = LifeOf(Enemy);
    Impact(1, 0, Strike, 1.0);
    TestEqual(TEXT("고슴도치 방패: 근접 공격자에게 10 반사"), Mark - LifeOf(Enemy), 10.f);
    Impact(1, 0, Strike, 4.99);
    TestEqual(TEXT("고슴도치 방패: 같은 공격자는 4초에 한 번"), Mark - LifeOf(Enemy), 10.f);
    Impact(1, 0, Strike, 5.0);
    TestEqual(TEXT("고슴도치 방패: 4초 뒤 다시 반사"), Mark - LifeOf(Enemy), 20.f);

    Guard = Arm({TEXT("Common_Shield_Ward")});
    if (!Guard) return false;
    TestEqual(TEXT("안감 댄 방패: 전투 시작 시 보호막 18"), WardOf(Guard), 18.f);
    float Opening = Dealt(1, 0, Shot, 1.0);
    float Usual = Dealt(1, 0, Shot, 2.0);
    TestEqual(TEXT("안감 댄 방패: 첫 마법 피해를 따로 줄이지 않음"), Opening, Usual, 0.01f);

    if (!Arm({TEXT("Local_KnightFortress")})) return false;
    // Two hits of one kind spend both blocks, so a later hit of the other kind is not reduced.
    // 같은 종류의 직격 두 번이 횟수를 모두 쓰므로 뒤에 오는 다른 종류의 직격은 줄지 않습니다.
    Opening = Dealt(1, 0, Strike, 1.0, 2);
    Usual = Dealt(1, 0, Strike, 2.0, 2);
    TestEqual(TEXT("쌍둥이 석상: 처음 받는 직격 두 번을 각 14 감소 후 방패 방어도 11 적용"), Usual - Opening, 28.f * RunArmorRules::DamageScale(11.f), 0.01f);
    TestEqual(TEXT("쌍둥이 석상: 두 번을 모두 쓰면 마법 직격도 그대로"), Dealt(1, 0, Shot, 3.0), 20.f, 0.01f);

    if (!Arm({TEXT("Local_DwarfMine")})) return false;
    Usual = Dealt(1, 0, Strike, 1.0);
    TestEqual(TEXT("권양기 방패: 두 번째 스킬은 그대로"), Dealt(1, 0, Strike, 2.0), Usual, 0.01f);
    TestEqual(TEXT("권양기 방패: 세 번째 스킬 18 차단"), Usual - Dealt(1, 0, Strike, 3.0), 18.f * RunArmorRules::DamageScale(14.f), 0.01f);
    TestEqual(TEXT("권양기 방패: 네 번째 스킬은 그대로"), Dealt(1, 0, Strike, 4.0), Usual, 0.01f);

    Guard = Arm({TEXT("Drop_Boar_Weapon")});
    if (!Guard) return false;
    Impact(1, 0, Strike, 1.0);
    TestEqual(TEXT("멧돼지 방패: 첫 근접 피격에 보호막 15"), WardOf(Guard), 15.f);
    // A stun is not stored as a status value; it records the control window on the stunned unit.
    // 스턴은 상태 수치로 남지 않고 스턴에 걸린 유닛의 제어 시간으로 기록됩니다.
    TestEqual(TEXT("멧돼지 방패: 공격자 기절"), Round->Passives[1].ControlHitUntil, 5.0);
    TestFalse(TEXT("멧돼지 방패: 전투당 한 번"), Round->Passives[0].Use("Tusk", 2.0));

    Guard = Arm({TEXT("Common_Shield_Bell")});
    if (!Guard) return false;
    Impact(1, 0, Strike, 1.0);
    Impact(1, 0, Strike, 2.0);
    TestTrue(TEXT("성문의 종: 30 넘게 잃음"), 250.f - LifeOf(Guard) > 30.f);
    TestEqual(TEXT("성문의 종: 잃은 HP는 30까지만 저장"), Round->View.Units[0].StoredDirectLoss, 30.f);

    AUnitBase* Blade = Arm({TEXT("Weapon_Sword_Orange")});
    const FCombatRoundSkill* Cut = Blade ? Find(TEXT("Skill.Active.Strike")) : nullptr;
    if (!Cut) return false;
    Mark = LifeOf(Blade);
    Usual = Dealt(0, 1, *Cut, 1.0);
    TestEqual(TEXT("피를 마시는 검: 준 피해의 20% 회복"), LifeOf(Blade) - Mark, Usual * 0.2f, 0.01f);
    FCombatRoundSkill Wound;
    Add(Wound, Status_Bleeding, 3);
    Round->ApplyStatusesFromHit(1, Wound, 0);
    Mark = LifeOf(Blade);
    Usual = Dealt(0, 1, *Cut, 2.0);
    TestEqual(TEXT("피를 마시는 검: 출혈 중인 적에게는 35%"), LifeOf(Blade) - Mark, Usual * 0.35f, 0.01f);

    Blade = Arm({TEXT("Local_Vampire")});
    Cut = Blade ? Find(TEXT("Skill.Active.Strike")) : nullptr;
    if (!Cut) return false;
    Mark = LifeOf(Blade);
    Usual = Dealt(0, 1, *Cut, 1.0);
    TestEqual(TEXT("포도주빛 송곳니: 잃은 HP의 20%를 버림해 최대 8 회복"), LifeOf(Blade) - Mark, FMath::Min(8.f, FMath::FloorToFloat(Usual * 0.2f)));

    Blade = Arm({TEXT("Common_Dagger_Link"), TEXT("Common_Dagger_Link")});
    Cut = Blade ? Find(TEXT("Skill.Active.Twin")) : nullptr;
    if (!Cut) return false;
    Impact(0, 1, *Cut, 1.0, 2);
    TestEqual(TEXT("엇갈린 쌍날: 두 타격이 같은 적에게 맞으면 보호막 8"), WardOf(Blade), 8.f);
    Impact(0, 1, *Cut, 2.0);
    TestEqual(TEXT("엇갈린 쌍날: 한 번만 맞으면 없음"), WardOf(Blade), 8.f);

    Blade = Arm({TEXT("Common_Sword_Edict")});
    Cut = Blade ? Find(TEXT("Skill.Active.Strike")) : nullptr;
    const FCombatRoundSkill* Silence = Blade ? Find(TEXT("Skill.Active.Silence")) : nullptr;
    if (!Cut || !Silence) return false;
    Usual = Dealt(0, 1, *Cut, 1.0);
    Round->View.Units[1].ActionPhase = ECombatRoundActionPhase::Casting;
    Impact(0, 1, *Silence, 2.0);
    TestTrue(TEXT("마지막 발언권: 칼등 치기가 시전을 차단"), Round->View.Units[1].ActionPhase == ECombatRoundActionPhase::Cancelled);
    TestEqual(TEXT("마지막 발언권: 차단 뒤 다음 공격 +20"), Dealt(0, 1, *Cut, 3.0), Usual + 20.f, 0.01f);
    TestEqual(TEXT("마지막 발언권: 한 번분만 보관"), Dealt(0, 1, *Cut, 4.0), Usual, 0.01f);

    Guard = Arm({TEXT("Common_Shield_Gong")});
    const FCombatRoundSkill* Bash = Guard ? Find(TEXT("Skill.Active.Bash")) : nullptr;
    if (!Bash) return false;
    Impact(0, 1, *Bash, 1.0);
    TestEqual(TEXT("경종의 방패: 차단하지 못하면 보호막 없음"), WardOf(Guard), 0.f);
    Round->View.Units[1].ActionPhase = ECombatRoundActionPhase::Casting;
    Impact(0, 1, *Bash, 2.0);
    TestEqual(TEXT("경종의 방패: 차단 성공 시 보호막 12"), WardOf(Guard), 12.f);

    Guard = Arm({TEXT("Common_Shield_Wheel")});
    const FCombatRoundSkill* Throw = Guard ? Find(TEXT("Skill.Active.Throw")) : nullptr;
    const FCombatRoundSkill* Charge = Guard ? Find(TEXT("Skill.Active.Charge")) : nullptr;
    if (!Throw || !Charge) return false;
    TestEqual(TEXT("태양의 수레바퀴: 방패 투사체 연쇄 2회"), Throw->Variant.ChainCount, 2);
    Usual = Dealt(0, 1, *Throw, 1.0);
    Impact(0, 1, *Charge, 2.0);
    TestEqual(TEXT("태양의 수레바퀴: 돌진 뒤 투척 +12"), Dealt(0, 1, *Throw, 3.0), Usual + 12.f, 0.01f);
    TestEqual(TEXT("태양의 수레바퀴: 한 번분만 보관"), Dealt(0, 1, *Throw, 4.0), Usual, 0.01f);
    Guard = Arm({TEXT("Common_Shield_Disc")});
    Throw = Guard ? Find(TEXT("Skill.Active.Throw")) : nullptr;
    if (!Throw) return false;
    TestEqual(TEXT("돌팔매 원반: 기본 연쇄 1회"), Throw->Variant.ChainCount, 1);

    AUnitBase* Sage = Arm({TEXT("Common_Staff_Mend")});
    const FCombatRoundSkill* Spell = Sage ? Find(TEXT("Skill.Active.Bolt")) : nullptr;
    if (!Spell) return false;
    Mark = LifeOf(Sage);
    Impact(0, 1, *Spell, 1.0);
    TestEqual(TEXT("약초꾼의 지팡이: 마력탄 적중 시 HP 5 회복"), LifeOf(Sage) - Mark, 5.f);

    Sage = Arm({TEXT("Common_Staff_Hymn")});
    Spell = Sage ? Find(TEXT("Skill.Active.Bolt")) : nullptr;
    const FCombatRoundSkill* Prayer = Sage ? Find(TEXT("Skill.Active.Heal")) : nullptr;
    if (!Spell || !Prayer) return false;
    Usual = Dealt(0, 1, *Spell, 1.0);
    Mark = LifeOf(Sage);
    Impact(0, 0, *Prayer, 2.0);
    TestEqual(TEXT("새벽 성가대: 치유 24"), LifeOf(Sage) - Mark, 24.f);
    TestEqual(TEXT("새벽 성가대: 치유 뒤 마력탄 +18"), Dealt(0, 1, *Spell, 3.0), Usual + 18.f, 0.01f);
    TestEqual(TEXT("새벽 성가대: 한 번분만 보관"), Dealt(0, 1, *Spell, 4.0), Usual, 0.01f);

    Sage = Arm({TEXT("Common_Staff_Verdure")});
    Spell = Sage ? Find(TEXT("Skill.Active.Toxin")) : nullptr;
    if (!Spell) return false;
    TestEqual(TEXT("약초원의 등잔: 독침 MP 비용 1 감소"), Round->Passives[0].SpellCost(*Spell), Spell->MPCost - 1);

    Guard = Arm({TEXT("Common_Shield_Bridge")}, Friend);
    const FCombatRoundSkill* Cover = Guard ? Find(TEXT("Skill.Active.Cover")) : nullptr;
    if (!Cover) return false;
    Mark = LifeOf(Guard) + LifeOf(Friend);
    Impact(0, 2, *Cover, 1.0);
    TestEqual(TEXT("두 사람의 성문: 둘 다 HP 5 회복"), LifeOf(Guard) + LifeOf(Friend) - Mark, 10.f);
    TestTrue(TEXT("두 사람의 성문: 둘 다 보호막"), WardOf(Guard) > 0.f && WardOf(Friend) > 0.f);

    Guard = Arm({TEXT("Shield_Orange")}, Friend);
    const FCombatRoundSkill* Aegis = Guard ? Find(TEXT("Skill.Active.Aegis")) : nullptr;
    if (!Aegis) return false;
    Friend->GetAttributeSet()->SetShield(0.f);
    Impact(0, 2, *Aegis, 1.0);
    TestEqual(TEXT("최후의 보루: 결계 보호막 25"), WardOf(Friend), 25.f);
    Mark = LifeOf(Friend);
    Impact(1, 2, Strike, 2.0);
    Opening = Mark - LifeOf(Friend);
    Impact(0, 2, *Aegis, 3.0);
    Mark = LifeOf(Friend);
    Impact(1, 2, Strike, 4.0);
    TestEqual(TEXT("최후의 보루: 결계가 깨지면 대상별 한 번 HP 10 회복"), Mark - LifeOf(Friend) - Opening, 10.f, 0.01f);

    Blade = Arm({TEXT("Local_Capital")});
    Cut = Blade ? Find(TEXT("Skill.Active.Strike")) : nullptr;
    if (!Cut) return false;
    TestEqual(TEXT("왕실 의장검: 보호막 8로 시작"), WardOf(Blade), 8.f);
    Opening = Dealt(0, 1, *Cut, 1.0);
    Blade->GetAttributeSet()->SetShield(0.f);
    Usual = Dealt(0, 1, *Cut, 2.0);
    TestEqual(TEXT("왕실 의장검: 보호막이 남아 있으면 타격 20% 증가"), Opening, Usual * 1.2f, 0.01f);

    AUnitBase* Archer = Arm({TEXT("Weapon_Bow_White"), TEXT("Quiver_Blue")});
    const FCombatRoundSkill* Arrows = Archer ? Find(TEXT("Skill.Active.Shot")) : nullptr;
    if (!Arrows) return false;
    Usual = Dealt(0, 1, *Arrows, 1.0);
    Dealt(0, 1, *Arrows, 2.0);
    TestEqual(TEXT("세 줄 매듭: 세 발째는 그대로"), Dealt(0, 1, *Arrows, 3.0), Usual, 0.01f);
    TestEqual(TEXT("세 줄 매듭: 세 발을 쓴 다음 사격 15% 증가"), Dealt(0, 1, *Arrows, 4.0), Usual * 1.15f, 0.01f);
    TestEqual(TEXT("세 줄 매듭: 강화는 한 번"), Dealt(0, 1, *Arrows, 5.0), Usual, 0.01f);

    Archer = Arm({TEXT("Weapon_Bow_White"), TEXT("Quiver_Orange")});
    Arrows = Archer ? Find(TEXT("Skill.Active.Shot")) : nullptr;
    if (!Arrows) return false;
    Usual = Dealt(0, 1, *Arrows, 1.0);
    TestEqual(TEXT("끝없는 화살통: 두 번째 시전은 그대로"), Dealt(0, 1, *Arrows, 2.0), Usual, 0.01f);
    TestEqual(TEXT("끝없는 화살통: 세 번째 시전은 보조 화살 50%"), Dealt(0, 1, *Arrows, 3.0), Usual * 1.5f, 0.01f);
    TestEqual(TEXT("끝없는 화살통: 네 번째 시전은 그대로"), Dealt(0, 1, *Arrows, 4.0), Usual, 0.01f);

    Archer = Arm({TEXT("Weapon_Bow_White"), TEXT("Local_PopupBook")});
    Arrows = Archer ? Find(TEXT("Skill.Active.Shot")) : nullptr;
    if (!Arrows) return false;
    Opening = Dealt(0, 1, *Arrows, 1.0);
    Usual = Dealt(0, 1, *Arrows, 2.0);
    TestEqual(TEXT("접어 둔 종이새: 다른 적이 없으면 같은 적에게 8"), Opening - Usual, 8.f, 0.01f);

    Archer = Arm({TEXT("Weapon_Bow_White"), TEXT("Local_GoblinJunk")});
    Arrows = Archer ? Find(TEXT("Skill.Active.Shot")) : nullptr;
    if (!Arrows) return false;
    Round->View.Units[0].Ammo = 10;
    Impact(0, 1, *Arrows, 1.0);
    Impact(0, 1, *Arrows, 2.0);
    TestTrue(TEXT("고철 회수통: 고철 둘로는 교환 없음"), Round->View.Units[0].Ammo == 10 && WardOf(Archer) == 0.f);
    Impact(0, 1, *Arrows, 3.0);
    TestEqual(TEXT("고철 회수통: 고철 셋으로 탄약 2발"), Round->View.Units[0].Ammo, 12);
    TestEqual(TEXT("고철 회수통: 보호막 8"), WardOf(Archer), 8.f);
    Round->View.Units[0].Ammo = 29;
    for (const double Time : {4.0, 5.0, 6.0}) Impact(0, 1, *Arrows, Time);
    TestEqual(TEXT("고철 회수통: 탄약은 화살통 용량까지"), Round->View.Units[0].Ammo, 30);

    Archer = Arm({TEXT("Common_Bow_Orbit")});
    if (!Archer) return false;
    SlowOnReturn(Round->Passives[1], Round->Passives[0], 5.0);
    TestEqual(TEXT("돌아오는 계절: 착용하지 않은 쪽은 감속을 걸지 않음"), Round->Passives[0].Extra.SlowedUntil, 0.0);
    SlowOnReturn(Round->Passives[0], Round->Passives[1], 5.0);
    TestEqual(TEXT("돌아오는 계절: 3초 감속"), Round->Passives[1].Extra.SlowedUntil, 8.0);
    TestEqual(TEXT("돌아오는 계절: 이동 속도 25% 감소"), Round->Passives[1].Extra.SlowFraction, 0.25f);

    // Armor, glove and cloak effects that depend on allies, shields or the worn reduction.
    // 아군·보호막·착용한 피해 감소에 따라 달라지는 갑옷·장갑·망토 효과입니다.
    const FVector Rear = Friend->GetActorLocation();
    Blade = Arm({TEXT("Armor_Chest_Blue_Str")}, Friend);
    if (!Blade) return false;
    Usual = Dealt(0, 1, Strike, 1.0);
    Friend->SetActorLocation(Enemy->GetActorLocation() - FVector(150.f, 0.f, 0.f));
    TestEqual(TEXT("용병의 사슬갑옷: 대상 2m 안에 다른 아군이 있으면 근접 첫 타 +5"), Dealt(0, 1, Strike, 2.0), Usual + 5.f, 0.01f);
    Friend->SetActorLocation(Rear);
    TestEqual(TEXT("용병의 사슬갑옷: 아군이 멀면 그대로"), Dealt(0, 1, Strike, 3.0), Usual, 0.01f);

    Guard = Arm({TEXT("Shield_Blue")});
    const FCombatRoundSkill* GuardHit = Guard ? Find(TEXT("Skill.Active.GuardHit")) : nullptr;
    if (!GuardHit) return false;
    Usual = Dealt(0, 1, *GuardHit, 1.0);
    Guard = Arm({TEXT("Shield_Blue"), TEXT("Armor_Hands_Blue_StrHP")});
    GuardHit = Guard ? Find(TEXT("Skill.Active.GuardHit")) : nullptr;
    if (!GuardHit) return false;
    TestEqual(TEXT("대장장이의 쇠장갑: 방패 공격 위력 +5"), Dealt(0, 1, *GuardHit, 1.0), Usual + 5.f, 0.01f);

    Sage = Arm({TEXT("Common_Staff_Ward"), TEXT("Common_Body_Loom")}, Friend);
    const FCombatRoundSkill* Ward = Sage ? Find(TEXT("Skill.Active.Ward")) : nullptr;
    if (!Ward) return false;
    // Returns the HP the ally lost to a strike that broke a fresh shield.
    // 새로 받은 보호막을 깨뜨린 타격에 아군이 잃은 HP를 돌려줍니다.
    const auto BreakWard = [&](double Time)
    {
        Friend->GetAttributeSet()->SetShield(0.f);
        Impact(0, 2, *Ward, Time);
        const float Before = LifeOf(Friend);
        Impact(1, 2, Strike, Time + 0.5);
        return Before - LifeOf(Friend);
    };
    Opening = BreakWard(1.0);
    Usual = BreakWard(3.0);
    TestEqual(TEXT("수선공의 예복: 보호막이 피해로 소진되면 HP 10 회복, 6초 안에는 한 번"), Usual - Opening, 10.f, 0.01f);
    TestEqual(TEXT("수선공의 예복: 6초 뒤 다시 회복"), BreakWard(8.0), Opening, 0.01f);

    Guard = Arm({TEXT("Common_Body_Sharing")}, Friend);
    if (!Guard) return false;
    Friend->GetAttributeSet()->SetShield(0.f);
    Mark = LifeOf(Guard);
    Opening = Dealt(1, 2, Strike, 1.0);
    const float Taken = Mark - LifeOf(Guard);
    FCombatRoundSkill Heavy = Strike;
    Heavy.Power = 200.f;
    Impact(1, 2, Heavy, 2.0);
    TestEqual(TEXT("수호대장의 판금: 전투당 40까지만 분담"), Mark - LifeOf(Guard), 40.f, 0.01f);
    Usual = Dealt(1, 2, Strike, 3.0);
    TestEqual(TEXT("수호대장의 판금: 한도를 채우면 분담하지 않음"), Mark - LifeOf(Guard), 40.f, 0.01f);
    TestEqual(TEXT("수호대장의 판금: 가장 가까운 아군의 직접 피해 25%를 대신 받음"), Taken, Usual * 0.25f, 0.01f);
    TestEqual(TEXT("수호대장의 판금: 아군은 나머지만 받음"), Opening, Usual * 0.75f, 0.01f);
    Usual = Dealt(1, 0, Strike, 4.0);
    Guard = Arm({TEXT("Common_Body_Sharing")});
    if (!Guard) return false;
    TestEqual(TEXT("수호대장의 판금: 혼자 남으면 방어도 +18"), Dealt(1, 0, Strike, 4.0), Usual * RunArmorRules::DamageScale(18.f), 0.01f);
    Guard = Arm({TEXT("Common_Head_Warden")});
    if (!Guard) return false;
    TestEqual(TEXT("곁지기의 철가면: 혼자면 방어도 +9"), Dealt(1, 0, Strike, 4.0), Usual * RunArmorRules::DamageScale(9.f), 0.01f);

    Guard = Arm({TEXT("Accessory_Purple_Banner")}, Friend);
    if (!Guard) return false;
    TestEqual(TEXT("기수의 행군 망토: 착용자 민첩 +1"), Round->View.Units[0].Speed, Guard->GetCombatSpeed() + 1.f);
    TestEqual(TEXT("기수의 행군 망토: 아군 민첩 +1"), Round->View.Units[2].Speed, Friend->GetCombatSpeed() + 1.f);
    TestEqual(TEXT("기수의 행군 망토: 적에게는 적용하지 않음"), Round->Passives[1].Extra.SpeedBonus, 0.f);

    Guard = Arm({TEXT("Trade_DwarfMine")});
    if (!Guard) return false;
    TestEqual(TEXT("룬 각인 갑옷: 방어도 6마다 힘 1이라 18이면 힘 3"), Round->Passives[0].Extra.GainedStrength, 3.f);

    // Options that reshape the weapon's own projectile are compared with a weapon that grants the same skill.
    // 무기 자신의 투사체를 바꾸는 옵션은 같은 스킬을 주는 다른 무기와 비교합니다.
    const auto Shape = [&](FName Item, const TCHAR* Name, TFunctionRef<float(const FCombatRoundSkill&)> Read)
    {
        const FCombatRoundSkill* Found = Arm({Item}) ? Find(Name) : nullptr;
        return Found ? Read(*Found) : -1.f;
    };
    const auto Speed = [](const FCombatRoundSkill& Skill) { return Skill.ProjectileSpeed; };
    const auto Spread = [](const FCombatRoundSkill& Skill) { return Skill.Variant.SpreadDegrees; };
    const float PlainKnife = Shape(TEXT("Trade_Cat"), TEXT("Skill.Active.Fan"), Speed);
    TestEqual(TEXT("소매 속 칼날: 던진 칼날 속도 25% 증가"), Shape(TEXT("Common_Dagger_KnifeRain"), TEXT("Skill.Active.Fan"), Speed), PlainKnife * 1.25f, 0.01f);
    const float PlainSpread = Shape(TEXT("Common_Bow_Spark"), TEXT("Skill.Active.Scatter"), Spread);
    TestEqual(TEXT("솔개 단궁: 산개 사격 펼침각 15도 증가"), Shape(TEXT("Common_Bow_Spread"), TEXT("Skill.Active.Scatter"), Spread), PlainSpread + 15.f, 0.01f);

    // The crocodile jaw ignores part of the armor on every second consecutive strike.
    // 늪악어 턱검은 이어진 타격의 짝수 번째마다 방어 일부를 무시합니다.
    if (!TestTrue(TEXT("상대에게 방어도 43 방패 장착"), Fixture.Wear(Enemy, {TEXT("Common_Shield_Bell")}))) return false;
    Blade = Arm({TEXT("Drop_Crocodile_Weapon")});
    Cut = Blade ? Find(TEXT("Skill.Active.Strike")) : nullptr;
    if (!Cut) return false;
    Opening = Dealt(0, 1, *Cut, 1.0);
    TestEqual(TEXT("늪악어 턱검: 두 번째 타격은 방어도 33 무시"), Dealt(0, 1, *Cut, 2.0), Opening * RunArmorRules::DamageScale(10.f) / RunArmorRules::DamageScale(43.f), 0.01f);
    TestEqual(TEXT("늪악어 턱검: 세 번째 타격은 그대로"), Dealt(0, 1, *Cut, 3.0), Opening, 0.01f);
    TestEqual(TEXT("반사·충격파: 받는 쪽의 방어도 43 적용"), Round->ScaleNormalDamage(1, 100.f), 100.f * RunArmorRules::DamageScale(43.f), 0.01f);
    Guard = Arm({TEXT("Accessory_Blue_EmberCape")});
    if (!Guard) return false;
    FCombatRoundSkill Ember;
    Ember.StatusApplications.Add({Status_Burning, 5});
    Round->ApplyStatusesFromHit(0, Ember, 1);
    TestEqual(TEXT("화로지기의 망토: 받는 화상 5는 올림한 절반 3"), CombatStatusRules::GetValue(Round->View.Units[0].Statuses, Status_Burning), 3);
    Round->CleanupUnits();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEquipmentStatusPowerHitTest, "ProjectA.Combat.Equipment.StatusPowerHit", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEquipmentStatusPowerHitTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    EquippedCombatTests::FFixture Fixture;
    if (!Fixture.Initialize(*this)) return false;
    ACombatRoundCoordinator* Round = Fixture.World->SpawnActor<ACombatRoundCoordinator>();
    AUnitBase* Hero = Fixture.Spawn();
    AUnitBase* Foe = Fixture.Spawn(true);
    if (!TestTrue(TEXT("조정자와 전투 유닛"), Round && Hero && Foe)) return false;
    if (!TestTrue(TEXT("보병 장검과 누비 갑옷 장착"), Fixture.Wear(Hero, {TEXT("Weapon_Sword_White"), TEXT("Armor_Chest_White")}))) return false;

    // Use larger numbers on worn copies to check scaling and rounding independently from balance changes.
    // 밸런스 변경과 별개로 배율과 반올림을 검증하기 위해 장착한 사본의 수치를 높입니다.
    TArray<FRunEquipmentVisual> Gear = Hero->CharacterEquipment->GetEquipment();
    FGameplayTag Hand;
    float Sword = 0.f;
    for (FRunEquipmentVisual& Item : Gear)
    {
        if (EquipmentCombatRules::IsDamageWeapon(Item.ItemTags))
        {
            Hand = Item.SlotTag;
            Sword = Item.WeaponDamage;
            Item.StatusPower = {{Status_Burning, 50.f}};
        }
        else if (Item.ItemTags.HasTag(RunItemCatalog::GetEquipmentTag()))
        {
            Item.WeaponDamage = 4.f;
            Item.StatusPower = {{Status_Burning, 10.f}};
        }
    }
    if (!TestTrue(TEXT("수치를 넣은 장비 적용"), Sword > 0.f && Hero->CharacterEquipment->SetEquipment(true, Gear))) return false;
    Round->bAutoBattle = true;
    Round->View.Phase = ECombatRoundPhase::Resolving;
    for (AUnitBase* Unit : {Hero, Foe})
    {
        FCombatRoundUnitView& Entry = Round->View.Units.AddDefaulted_GetRef();
        Entry.UnitId = Round->View.Units.Num();
        Entry.Unit = Unit;
        Entry.HP = 1000.f;
        Entry.bEnemy = Unit == Foe;
        Unit->UnitIndex = Entry.UnitId;
        Round->Actions.AddDefaulted_GetRef().OriginalLocation = Unit->GetActorLocation();
    }
    Round->ResetAutoBattleRuntime();

    // Physical (sword + 4) and burn (50 + 10) both take the 80% power scale; the skill's own burn 5 is added as authored.
    // 물리(검 + 4)와 화상(50 + 10)은 모두 위력 80%를 곱하고, 스킬 고정 화상 5는 작성한 값 그대로 더합니다.
    FCombatRoundSkill Hit;
    Hit.Power = 1.f;
    Hit.bUseEquippedWeaponDamage = true;
    Hit.DamageWeaponSlot = Hand;
    Hit.EffectTags.AddTag(Skill_Effect_Damage);
    Hit.EffectTags.AddTag(Skill_Element_Physical);
    Hit.EffectTags.AddTag(Skill_Attack_Melee);
    Hit.Variant.PowerScale = 0.8f;
    Hit.StatusApplications.Add({Status_Burning, 5});
    const float Bonus = Hero->GetAttackStatBonus(Hit.EffectTags);
    Round->SimulationTime = 1.0;
    Round->ApplyHit(Hero, Foe, Hit);
    TestEqual(TEXT("일반 피해: 무기와 갑옷 합산에 위력 80%"), 1000.f - Foe->GetAttributeSet()->GetHP(), (Sword + 4.f + Bonus) * 0.8f, 0.6f);
    TestEqual(TEXT("화상: 스킬 고정 5 + 장비 60의 80%"), CombatStatusRules::GetValue(Round->View.Units[1].Statuses, Status_Burning), 53);
    Round->ApplyHit(Hero, Foe, Hit);
    TestEqual(TEXT("같은 시전이 같은 대상을 다시 맞혀도 상태는 첫 적중에만 부여"), CombatStatusRules::GetValue(Round->View.Units[1].Statuses, Status_Burning), 53);

    // A status scale on the skill replaces the power scale for that status only.
    // 스킬의 상태 배율은 그 상태에서만 위력 배율을 대신합니다.
    FCombatStatusScale Scale;
    Scale.Status = Status_Burning;
    Scale.Scale = 0.f;
    Hit.EquipmentStatusScales = {Scale};
    Round->View.Units[1].Statuses.Reset();
    Round->SimulationTime = 2.0;
    // A repeated contact within one cast drops its statuses, so the second hit starts a new cast.
    // 같은 시전의 반복 접촉은 상태를 걸지 않으므로 두 번째 적중은 새 시전으로 시작합니다.
    CombatItemPassives::BeginCast(Round->Passives[0], Round->View.Units[0], Hit, Round->SimulationTime);
    Round->ApplyHit(Hero, Foe, Hit);
    TestEqual(TEXT("화상 0% 스킬은 고정 수치만 부여"), CombatStatusRules::GetValue(Round->View.Units[1].Statuses, Status_Burning), 5);
    Round->CleanupUnits();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEquipmentCatalogChannelsTest, "ProjectA.Combat.Equipment.CatalogChannels", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEquipmentCatalogChannelsTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    EquippedCombatTests::FFixture Fixture;
    if (!Fixture.Initialize(*this)) return false;
    AUnitBase* Hero = Fixture.Spawn();
    if (!TestNotNull(TEXT("장비 수치 검사 착용자"), Hero)) return false;
    const auto Check = [&](std::initializer_list<FName> Items, FGameplayTag Channel, float Total, FName Active = NAME_None, int32 Expected = 0)
    {
        if (!TestTrue(Items.begin()->ToString() + TEXT(" 조합 장착"), Fixture.Wear(Hero, Items))) return;
        const TArray<FRunEquipmentVisual>& Gear = Hero->CharacterEquipment->GetEquipment();
        TestEqual(Items.begin()->ToString() + TEXT(" 장비 수치 합계"), EquipmentCombatRules::ChannelPower(Gear, FGameplayTag(), Channel), Total);
        if (Active.IsNone()) return;
        TArray<FCombatRoundSkill> Skills;
        FCombatRoundUnitView Unit;
        Unit.UnitId = Hero->UnitIndex;
        TSet<FSoftObjectPath> Replaced;
        if (!TestTrue(Active.ToString() + TEXT(" 액티브 구성"), RunWeaponActives::Append(Gear, Unit, Skills, Replaced, Fixture.Error))) return;
        FCombatRoundSkill* Hit = Skills.FindByPredicate([Active](const FCombatRoundSkill& Skill) { return Skill.SkillId == Active; });
        if (!TestNotNull(Active.ToString(), Hit)) return;
        EquipmentCombatRules::AddStatusPower(Gear, *Hit);
        const FCombatStatusApplication* Applied = Hit->StatusApplications.FindByPredicate([Channel](const FCombatStatusApplication& Entry) { return Entry.Status == Channel; });
        TestEqual(Active.ToString() + TEXT(" 고정 수치와 장비 배율 합산"), Applied ? Applied->Value : 0, Expected);
    };

    // Each real loadout supplies one tenth of the reference amount for its channel.
    // 실제로 함께 입을 수 있는 조합별로 각 수치의 기준량 10분의 1을 맞춥니다.
    Check({"Armor_Head_Blue_Hunter", "Armor_Chest_Blue_Str", "Armor_Hands_Blue_StrAgi", "Armor_Feet_Blue_HPStr", "Accessory_Blue_Warrior"}, Skill_Element_Physical, 15.f);
    Check({"Armor_Head_Blue_Sage", "Armor_Chest_Blue_Int", "Armor_Hands_Blue_IntHP", "Armor_Feet_Blue_AgiInt", "Accessory_Blue_Wisdom"}, Skill_Attack_Magic, 10.f);
    Check({"Weapon_Staff_Blue_Fire", "Common_Body_Crucible", "Accessory_Blue_EmberCape"}, Status_Burning, 5.f, "Skill.Active.Fire", 10);
    Check({"Weapon_Staff_Blue_Chaos", "Accessory_Purple_VenomRing"}, Status_Poisoned, 1.f, "Skill.Active.Toxin", 4);
    Check({"Weapon_Sword_Orange", "Common_Body_Blood", "Common_Acc_Blood"}, Status_Bleeding, 3.f, "Skill.Active.BloodEdge", 7);
    Check({"Weapon_Staff_Blue_Lightning", "Common_Body_Arc", "Accessory_Purple_Capacitor"}, Status_Shocked, 5.f, "Skill.Active.Spark", 12);

    // A consumer cannot refill the spent channel. Conditional on-hit rules remain separate from equipment power.
    // 소모기는 소모한 상태를 다시 채우지 않으며 조건부 적중 효과는 장비 수치에 중복 합산하지 않습니다.
    Check({"Common_Sword_Cinder", "Common_Body_Crucible"}, Status_Burning, 3.f, "Skill.Active.Bank", 0);
    Check({"Common_Sword_Wound", "Common_Acc_Blood"}, Status_Bleeding, 2.f, "Skill.Active.Rend", 0);
    Check({"Common_Dagger_Open", "Accessory_Purple_VenomRing"}, Status_Poisoned, 1.f, "Skill.Active.Extract", 0);
    Check({"Common_Staff_VenomBloom", "Accessory_Purple_VenomRing"}, Status_Poisoned, 1.f, "Skill.Active.Drain", 0);
    Check({"Common_Sword_Wound", "Common_Body_Crucible"}, Status_Burning, 3.f, "Skill.Active.Rend", 3);
    Check({"Quiver_Purple_Fire", "Armor_Hands_Purple_Fire"}, Status_Burning, 0.f);
    Check({"Quiver_Purple_Chaos", "Armor_Hands_Purple_Chaos"}, Status_Poisoned, 0.f);
    Check({"Common_Sword_Wound", "Armor_Hands_Purple_Bleed"}, Status_Bleeding, 0.f);
    Check({"Quiver_Purple_Lightning", "Armor_Hands_Purple_Lightning"}, Status_Shocked, 0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatShieldLinksTest, "ProjectA.Combat.Equipment.ShieldLinks", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatShieldLinksTest::RunTest(const FString& Parameters)
{
    using namespace CombatItemPassives;
    EquippedCombatTests::FFixture Fixture;
    if (!Fixture.Initialize(*this)) return false;
    ACombatRoundCoordinator* Round = Fixture.World->SpawnActor<ACombatRoundCoordinator>();
    AUnitBase* Rogue = Fixture.Spawn();
    AUnitBase* Guardian = Fixture.Spawn();
    AUnitBase* Enemy = Fixture.Spawn(true);
    if (!Round || !Rogue
        || !Guardian || !Enemy) return false;
    Guardian->UnitIndex = 17;
    if (!TestTrue(TEXT("축복받은 단검 두 자루 장착"), Fixture.Wear(Rogue, {"Common_Dagger_Blessed", "Common_Dagger_Blessed"}))) return false;
    if (!TestTrue(TEXT("수호자의 장갑과 보호막 지팡이 장착"), Fixture.Wear(Guardian, {"Common_Hands_Guardian", "Common_Staff_Ward"}))) return false;
    Round->bAutoBattle = true;
    Round->View.Phase = ECombatRoundPhase::Resolving;
    for (AUnitBase* Unit : {Rogue, Guardian, Enemy})
    {
        FCombatRoundUnitView& Entry = Round->View.Units.AddDefaulted_GetRef();
        Entry.Unit = Unit;
        Entry.UnitId = Unit->UnitIndex;
        Entry.bEnemy = Unit == Enemy;
        Entry.HP = Unit->GetAttributeSet()->GetHP();
        Round->Actions.AddDefaulted_GetRef().OriginalLocation = Unit->GetActorLocation();
        Round->RegisterReportUnit(Round->View.Units.Num() - 1);
        if (Unit != Enemy && !Round->AppendUnitSkills(Unit, nullptr, FSoftObjectPath(), 3.f, Entry, Fixture.Error)) return false;
    }
    Round->ResetAutoBattleRuntime();
    const FCombatRoundSkill* Twin = Round->FindSkill("Skill.Active.Twin", Rogue->UnitIndex);
    const FCombatRoundSkill* Bolt = Round->FindSkill("Skill.Active.Bolt", Guardian->UnitIndex);
    const FCombatRoundSkill* Ward = Round->FindSkill("Skill.Active.Ward", Guardian->UnitIndex);
    if (!Twin || !Bolt
        || !Ward || Twin->MeleeStrikes.Num() != 2) return false;
    const auto Cast = [&](int32 Source, int32 Target, const FCombatRoundSkill& Skill, int32 Hits = 1)
    {
        FCombatRoundUnitView& Caster = Round->View.Units[Source];
        FCombatRoundUnitView& Recipient = Round->View.Units[Target];
        const float Before = Recipient.Unit->GetAttributeSet()->GetHP();
        Caster.Command.SkillId = Skill.SkillId;
        Caster.Command.TargetUnitId = Recipient.UnitId;
        BeginCast(Round->Passives[Source], Caster, Skill, Round->SimulationTime);
        Round->BeginShieldLinkCast(Source, Skill);
        for (int32 Index = 0; Index < Hits; ++Index)
        {
            FCombatRoundSkill Contact = Skill;
            if (Skill.MeleeStrikes.IsValidIndex(Index)) Contact.DamageWeaponSlot = Skill.MeleeStrikes[Index].WeaponSlot;
            Round->ApplyHit(Caster.Unit, Recipient.Unit, Contact);
        }
        return Before - Recipient.Unit->GetAttributeSet()->GetHP();
    };
    const auto Damage = [&](float Amount)
    {
        const FGameplayTagContainer Tags(ProjectACombatTags::Skill_Effect_Damage);
        return UCombatEffectLibrary::ApplyTaggedEffectToUnit(Enemy, Rogue, UGE_Damage::StaticClass(), Amount, Tags);
    };
    const auto Credit = [&](ECombatLinkKind Kind)
    {
        for (const FCombatPartyLink& Link : Round->CombatReport.PartyLinks)
        {
            if (Link.Source == 1 && Link.Target == 0
                && Link.Kind == Kind) return Link.Amount;
        }
        return 0.f;
    };
    const float NormalTwin = Cast(0, 2, *Twin, 2);
    const float NormalBolt = Cast(1, 2, *Bolt);
    if (!TestTrue(TEXT("이중타격과 마력탄 직접 피해"), NormalTwin > 0.f && NormalBolt > 0.f)) return false;
    FShieldLinks& Receiver = Round->Passives[0].ShieldLinks;
    FShieldLinks& Sender = Round->Passives[1].ShieldLinks;
    Grant(Round->View.Units[0], 3.f);
    TestEqual(TEXT("자신의 보호막은 단검 강화 제외"), Receiver.PendingGiver, INDEX_NONE);
    Grant(Round->View.Units[0], 8.f, false, Guardian);
    Grant(Round->View.Units[0], 5.f, false, Guardian);
    TestEqual(TEXT("동료 부여자 추적"), Receiver.PendingGiver, Guardian->UnitIndex);
    if (!Damage(7.f)) return false;
    TestEqual(TEXT("자기 보호막을 제외한 동료의 흡수량"), Credit(ECombatLinkKind::Absorbed), 4.f);
    TestEqual(TEXT("부분 흡수로는 장갑 강화 없음"), Sender.PendingRecipient, INDEX_NONE);
    if (!Damage(4.f)) return false;
    TestEqual(TEXT("뒤에 받은 보호막이 남아도 첫 부여분이 소진되면 장갑 강화"), Sender.PendingRecipient, Rogue->UnitIndex);
    TestEqual(TEXT("두 단검과 두 번의 부여에도 한 타만 강화"), Cast(0, 2, *Twin, 2), NormalTwin + 6.f, 0.01f);
    TestEqual(TEXT("다음 이중타격은 일반 피해"), Cast(0, 2, *Twin, 2), NormalTwin, 0.01f);
    Cast(1, 1, *Ward);
    TestEqual(TEXT("지원 스킬은 장갑 강화를 보존"), Sender.PendingRecipient, Rogue->UnitIndex);
    TestEqual(TEXT("부여자의 첫 공격 강화"), Cast(1, 2, *Bolt), NormalBolt + 6.f, 0.01f);
    TestEqual(TEXT("장갑 강화 재진입 없음"), Cast(1, 2, *Bolt), NormalBolt, 0.01f);
    TestEqual(TEXT("둘의 실제 추가 피해 합계"), Credit(ECombatLinkKind::BonusDamage), 12.f, 0.01f);
    TestEqual(TEXT("단검 강화 한 번"), Credit(ECombatLinkKind::TwinBoost), 1.f);
    TestEqual(TEXT("장갑 강화 한 번"), Credit(ECombatLinkKind::GuardianBoost), 1.f);
    if (!UCombatEffectLibrary::ClearRoundShield(Rogue) || !Damage(1.f)) return false;
    TestEqual(TEXT("해제는 장갑 강화 제외"), Sender.PendingRecipient, INDEX_NONE);
    TestEqual(TEXT("해제는 흡수 집계 제외"), Credit(ECombatLinkKind::Absorbed), 8.f);
    Cast(1, 0, *Ward);
    if (!TestEqual(TEXT("실제 보호막 스킬도 연계"), Receiver.PendingGiver, Guardian->UnitIndex)) return false;
    if (!Damage(Rogue->GetAttributeSet()->GetShield())) return false;
    Cast(0, 2, *Twin, 0);
    Cast(1, 2, *Bolt, 0);
    TestEqual(TEXT("빗나간 강화가 다음 타격으로 넘어가지 않음"), Cast(0, 2, *Twin, 2), NormalTwin, 0.01f);
    TestEqual(TEXT("빗나간 적중은 추가 피해 없음"), Credit(ECombatLinkKind::BonusDamage), 12.f, 0.01f);
    Grant(Round->View.Units[0], 2.f, false, Guardian);
    if (!Damage(2.f)) return false;
    TestEqual(TEXT("단검 전투당 두 번"), Receiver.PendingGiver, INDEX_NONE);
    TestEqual(TEXT("장갑 전투당 두 번"), Sender.PendingRecipient, INDEX_NONE);
    Round->CleanupUnits();
    return true;
}

#endif
