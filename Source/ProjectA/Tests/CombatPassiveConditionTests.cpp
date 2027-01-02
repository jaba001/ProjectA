#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Components/SkeletalMeshComponent.h"
#include "DataAsset/RunWeaponSkillRulesDataAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemAiRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "Serialization/Csv/CsvParser.h"
#include "Tests/ProjectATestWorld.h"
#include "Types/ProjectACsv.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"

// Resolve every row through the live item catalog. Each trial isolates one equipped rule and actual GAS attributes.
// 게임 장비 목록에서 표의 모든 행을 찾습니다. 각 시험은 착용 효과 하나와 실제 GAS 능력치만 사용합니다.
struct FCombatPassiveConditionFixture
{
    using FState = CombatItemPassives::FState;
    struct FCase
    {
        const FRunItemDefinition* Item;
        const RunItemPassives::FRule* Rule;
    };

    FAutomationTestBase& Test;
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    ACombatRoundCoordinator* Round = nullptr;
    TArray<FRunItemDefinition> Catalog;
    TMap<FName, FCase> Cases;
    TSet<FName> Checked;
    FString Label;
    FCombatRoundSkill Melee;
    FCombatRoundSkill Shot;
    FCombatRoundSkill Magic;
    FCombatRoundSkill Heal;

    explicit FCombatPassiveConditionFixture(FAutomationTestBase& InTest) : Test(InTest) {}

    FCombatRoundUnitView& Unit(int32 Index) const { return Round->View.Units[Index]; }
    UAS_Unit* Stats(int32 Index) const { return Unit(Index).Unit->GetAttributeSet(); }
    FState& Gear(int32 Index) const { return Round->Passives[Index]; }
    void HP(int32 Index, float Value) const
    {
        Stats(Index)->SetHP(Value);
        Unit(Index).HP = Value;
    }

    void Expect(const TCHAR* Check, float Actual, float Expected) const
    {
        Test.TestEqual(Label + Check, Actual, Expected, 0.001f);
    }

    bool Init()
    {
        using namespace ProjectACombatTags;
        FText Error;
        FString Text;
        if (!World || !RunItemCatalog::Load(Catalog, nullptr, Error)
            || !ProjectACsv::LoadDataCatalog(TEXT("ITEM_PASSIVES.csv"), Text))
        {
            Test.AddError(TEXT("패시브 시험 자료 준비 실패 ") + Error.ToString());
            return false;
        }
        const FCsvParser Parser(MoveTemp(Text));
        const auto& Rows = Parser.GetRows();
        TSet<FName> ItemIds;
        for (int32 Index = 1; Index < Rows.Num(); ++Index)
        {
            if (!Test.TestEqual(TEXT("패시브 열 수"), Rows[Index].Num(), 12)) return false;
            const FName Id(Rows[Index][0]);
            const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(Rows[Index][1]), false);
            const auto* Item = Catalog.FindByPredicate([Id](const FRunItemDefinition& Entry) { return Entry.ItemId == Id; });
            const auto* Rule = RunItemPassives::Find(Tag);
            if (!Test.TestTrue(Id.ToString() + TEXT(" 패시브 태그와 장비 연결"), Item && Rule
                && Item->Tags.HasTagExact(Tag) && !ItemIds.Contains(Id))) return false;
            const FName Leaf = Tag.GetTagLeafName();
            if (!Test.TestTrue(Id.ToString() + TEXT(" 효과 조회 키가 고유함"), !Cases.Contains(Leaf) && RunItemPassives::Effect(Leaf) == Tag)) return false;
            Cases.Add(Leaf, FCase{Item, Rule});
            ItemIds.Add(Id);
        }
        if (!Test.TestEqual(TEXT("모든 패시브 행을 한 번씩 확인"), Cases.Num(), Rows.Num() - 1)) return false;
        Round = World->SpawnActor<ACombatRoundCoordinator>();
        if (!Test.TestNotNull(TEXT("패시브 전투 조정자"), Round)) return false;
        Round->View.Phase = ECombatRoundPhase::Resolving;
        Round->bAutoBattle = true;
        for (int32 Index = 0; Index < 4; ++Index)
        {
            FActorSpawnParameters Args;
            Args.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            AUnitBase* Actor = World->SpawnActor<AUnitBase>(FVector(Index * 300.f, 0.f, 100.f), FRotator::ZeroRotator, Args);
            if (!Test.TestNotNull(TEXT("패시브 시험 유닛"), Actor)) return false;
            Actor->UnitIndex = Index + 1;
            Actor->SetTeam(Index % 2 == 0 ? ETeam::Player : ETeam::Enemy);
            UAbilitySystemComponent* ASC = Actor->GetAbilitySystemComponent();
            ASC->InitAbilityActorInfo(Actor, Actor);
            ASC->AddAttributeSetSubobject(Actor->GetAttributeSet());
            if (!Test.TestTrue(TEXT("기본 능력치 설정"), Actor->ConfigureProfession(100.f, 10, {}))) return false;
            auto& Entry = Round->View.Units.AddDefaulted_GetRef();
            Entry.Unit = Actor;
            Entry.UnitId = Actor->UnitIndex;
            Entry.bEnemy = Index % 2 != 0;
            Entry.HP = 100.f;
            Round->Actions.AddDefaulted_GetRef().OriginalLocation = Actor->GetActorLocation();
            Round->RegisterReportUnit(Index);
        }
        Round->ResetAutoBattleRuntime();
        Melee.SkillId = TEXT("Skill.Active.Strike");
        Melee.Power = 20.f;
        Melee.EffectTags.AddTag(Skill_Attack_Melee);
        Melee.EffectTags.AddTag(Skill_Effect_Damage);
        Melee.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(Melee.SkillId));
        Shot.SkillId = TEXT("Skill.Active.Shot");
        Shot.Kind = ECombatRoundSkillKind::Projectile;
        Shot.Power = 20.f;
        Shot.AmmoCost = 1;
        Shot.EffectTags.AddTag(Skill_Shape_Projectile);
        Shot.EffectTags.AddTag(Skill_Effect_Damage);
        Shot.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(Shot.SkillId));
        Magic.SkillId = TEXT("Skill.Active.Bolt");
        Magic.Power = 20.f;
        Magic.MPCost = 3;
        Magic.EffectTags.AddTag(Skill_Attack_Magic);
        Magic.EffectTags.AddTag(Skill_Effect_Damage);
        Magic.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(Magic.SkillId));
        Heal.SkillId = TEXT("Heal");
        Heal.TargetRule = ESkillTargetRule::AllyUnit;
        Heal.Power = 10.f;
        Heal.EffectTags.AddTag(Skill_Effect_Heal);
        return true;
    }

    void Reset(FName Effect, int32 Wearer = 0)
    {
        Round->Skills.Reset();
        Round->VariantStates.Reset();
        Round->SimulationTime = 0.0;
        for (int32 Index = 0; Index < Round->View.Units.Num(); ++Index)
        {
            Gear(Index) = FState();
            Round->ClearStatuses(Index);
            Round->ChillStacks[Index].Reset();
            Unit(Index).Unit->SetActorLocation(Round->Actions[Index].OriginalLocation);
            Unit(Index).SkillIds.Reset();
            Unit(Index).Unit->NaturalArmor = 0.f;
            Stats(Index)->SetStrength(0.f);
            Stats(Index)->SetIntelligence(0.f);
            Unit(Index).Command.TargetUnitId = INDEX_NONE;
            Unit(Index).bEnemy = Index % 2 != 0;
            Stats(Index)->SetShield(0.f);
            HP(Index, 100.f);
            Round->ActionBlockedUntil[Index] = 0.0;
            Gear(Index).LastPosition = Unit(Index).Unit->GetActorLocation();
        }
        Label = Effect.ToString() + TEXT(" · ");
        const FCase* Row = Cases.Find(Effect);
        if (!Row)
        {
            Test.AddError(Label + TEXT("패시브 행 누락"));
            return;
        }
        Checked.Add(Effect);
        FState& State = Gear(Wearer);
        State.Equip(Row->Item->Tags);
        State.EquipHands(Row->Item->Tags, URunEquipmentCatalog::GetWeaponSlot(0));
        State.EquipActives(Row->Item->Tags);
        for (const FGameplayTag& Tag : Row->Item->AiRules) State.Tags.AddTag(Tag);
    }

    FCombatRoundSkill Hit(FCombatRoundSkill Skill, double Time = 1.0, bool bFresh = true)
    {
        Round->SimulationTime = Time;
        if (bFresh) Gear(0).Contacts.Reset();
        const bool bPhysical = !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic);
        Round->ModifyEquipmentHit(0, 1, Skill, bPhysical);
        CombatItemPassives::AdjustHit(Gear(0), Gear(1), Unit(0), Unit(1), Skill, Time, bPhysical);
        return Skill;
    }

    static int32 Stack(const FCombatRoundSkill& Hit, FGameplayTag Status)
    {
        const auto* Entry = Hit.StatusApplications.FindByPredicate([Status](const FCombatStatusApplication& App) { return App.Status == Status; });
        return Entry ? Entry->Value : 0;
    }

    void Status(int32 Index, FGameplayTag Tag, int32 Value = 2)
    {
        CombatStatusRules::AddValueStatus(Unit(Index).Statuses, Tag, Value, Round->StatusTuning);
    }

    void Impact(FCombatRoundSkill Skill, float BeforeHP, float BeforeShield = 0.f, double Time = 1.0)
    {
        Round->SimulationTime = Time;
        CombatItemPassives::AfterHit(Gear(0), Gear(1), Unit(0), Unit(1), Skill, Time, BeforeHP, BeforeShield);
    }

    void Until(int32 Index, double Time) const
    {
        const FState& State = Gear(Index);
        Test.TestTrue(Label + TEXT("종료 직전 가속"), State.SpeedScale(Time - 0.001) > 1.f + State.BaseSpeed);
        Expect(TEXT("종료 시각 기본 속도"), State.SpeedScale(Time), 1.f + State.BaseSpeed);
    }

    static FCombatRoundSkill WithActive(FCombatRoundSkill Skill, const TCHAR* Id)
    {
        Skill.SkillId = Id;
        Skill.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(Skill.SkillId));
        return Skill;
    }

    void AllRules();
    void Impacts();
    void Debuffs();
    void Timers();
    void Casts();
    void Reactions();
    void Team();
    void Support();
    void SpecialHits();
    void MovementMemory();
    void StatusTimers();
    void Equipment();
    void Cleanup() { Round->CleanupUnits(); }
};

void FCombatPassiveConditionFixture::AllRules()
{
    using namespace CombatItemPassives;
    for (const auto& Pair : Cases)
    {
        const FName Name = Pair.Key;
        const FRule& Rule = *Pair.Value.Rule;
        const FString Id = Pair.Value.Item->ItemId.ToString() + TEXT(" · ");
        FState Unworn;
        Test.TestFalse(Id + TEXT("가방 장비의 일반·시전별·대상별 발동 거절"), Unworn.Use(Name, 1.0)
            || Unworn.UseInCast(Name) || Unworn.UseOnTarget(Name, 2, 1.0));
        Test.TestTrue(Id + TEXT("거절된 효과는 기록을 남기지 않음"), Unworn.Cooldowns.IsEmpty()
            && Unworn.CastEffects.IsEmpty() && Unworn.Extra.TargetCooldowns.IsEmpty());

        // Exercise the cast and target gates independently of the item's own trigger path.
        // 각 효과의 실제 발동 조건과 별개로 시전·대상 공통 제한을 검사합니다.
        FState State;
        State.Equip(Pair.Value.Item->Tags);
        Test.TestTrue(Id + TEXT("한 시전에서 중복 발동 방지"), State.UseInCast(Name) && !State.UseInCast(Name));
        BeginCast(State, Unit(0), Melee, 1.0);
        Test.TestTrue(Id + TEXT("새 시전으로 구분"), State.UseInCast(Name));
        Test.TestFalse(Id + TEXT("대상 없음"), State.UseOnTarget(Name, INDEX_NONE, 1.0));
        Test.TestTrue(Id + TEXT("대상별 첫 기회"), State.UseOnTarget(Name, 2, 1.0) && State.UseOnTarget(Name, 3, 1.0));
        if (Rule.Interval > 0.f) Test.TestFalse(Id + TEXT("대상별 재사용 직전 차단"), State.UseOnTarget(Name, 2, 1.0 + Rule.Interval - 0.001));
        Test.TestEqual(Id + TEXT("대상별 재사용 경계"), State.UseOnTarget(Name, 2, 1.0 + Rule.Interval), Rule.Limit != 1);
        const auto* Targets = State.Extra.TargetCooldowns.Find(Rule.Tag);
        Test.TestTrue(Id + TEXT("다른 대상의 횟수 보존"), Targets && Targets->FindRef(3).Count == 1);
        if (Rule.Cost > 0)
        {
            State.EvadePoints = Rule.Cost - 1;
            Test.TestFalse(Id + TEXT("회피 비용이 모자라면 미발동"), State.Use(Name, 100.0));
            Test.TestEqual(Id + TEXT("거절 시 회피점 보존"), State.EvadePoints, Rule.Cost - 1);
        }

        const bool bReaction = Rule.Tag.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Passive.Reaction")));
        if (Rule.RangeCm > 0.f || Rule.DescriptionTemplate.IsEmpty())
        {
            Reset(Name);
            Unit(2).bEnemy = true;
            Test.TestFalse(Id + TEXT("조건을 만들지 않은 첫 대기 중 이동 없음"), bReaction ? Round->TrySleepwalk(0) : Round->TryEquipmentMove(0, nullptr));
            Test.TestTrue(Id + TEXT("이동 기회 보존"), Gear(0).Cooldowns.IsEmpty() && !Gear(0).bMoving);
            Expect(TEXT("정지 중 기본 속도"), Gear(0).SpeedScale(0.0), 1.f + Rule.Speed);
            if (Name == "Retreat") Test.TestTrue(Id + TEXT("후퇴 전술 연결"), Gear(0).Tags.HasTag(RunItemAiTags::MoveRetreat));
            if (Name == "Regroup") Test.TestTrue(Id + TEXT("합류 전술 연결"), Gear(0).Tags.HasTag(RunItemAiTags::MoveRegroup));
        }
    }
}

void FCombatPassiveConditionFixture::Impacts()
{
    using namespace CombatItemPassives;
    using namespace ProjectACombatTags;
    const auto At = [&](float Distance) { Unit(1).Unit->SetActorLocation(Unit(0).Unit->GetActorLocation() + FVector(Distance, 0.f, 0.f)); };
    const auto WithTag = [](FCombatRoundSkill Skill, const TCHAR* Name)
    {
        Skill.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(Name));
        return Skill;
    };
    for (const FName Name : {FName("RunningBlow"), FName("RunStrike"), FName("WalkShot")})
    {
        Reset(Name);
        const bool bShot = Name == "WalkShot";
        const float Required = Name == "RunStrike" ? 300.f : 200.f;
        Gear(0).Walked = Required - 1.f;
        Expect(TEXT("거리 미달"), Hit(bShot ? Shot : Melee).Power, 20.f);
        Gear(0).Walked = Required;
        Expect(TEXT("공격 유형 불일치"), Hit(bShot ? Melee : Shot).Power, 20.f);
        Expect(TEXT("거리 경계 첫 타"), Hit(bShot ? Shot : Melee).Power, bShot ? 25.f : 26.f);
        Expect(TEXT("같은 시전 두 번째 타격"), Hit(bShot ? Shot : Melee, 1.0, false).Power, 20.f);
    }
    Reset("LongShot");
    At(400.f);
    Expect(TEXT("4m 이하"), Hit(Shot).Power, 20.f);
    At(401.f);
    Expect(TEXT("근접 제외"), Hit(Melee).Power, 20.f);
    Expect(TEXT("4m 초과"), Hit(Shot).Power, 26.f);
    Reset("FarGuard", 1);
    At(200.f);
    Expect(TEXT("2m 이내 약점"), Hit(Shot).Power, 23.f);
    At(201.f);
    Expect(TEXT("근거리 약점 해제"), Hit(Shot).Power, 20.f);
    At(399.f);
    Expect(TEXT("4m 미만"), Hit(Shot).Power, 20.f);
    At(400.f);
    Expect(TEXT("4m부터 감소"), Hit(Shot).Power, 20.f * (1.f - Gear(1).Amount("FarGuard")));
    Reset("Aim");
    Expect(TEXT("정지 3초 직전"), Hit(Shot, 2.999).Power, 20.f);
    Expect(TEXT("정지 경계"), Hit(Shot, 3.0).Power, 28.f);
    Expect(TEXT("재사용 전"), Hit(Shot, 3.01).Power, 20.f);
    Reset("Heavy");
    Expect(TEXT("보통 타격"), Hit(Melee).Power, 20.f);
    Expect(TEXT("일기토"), Hit(WithTag(Melee, TEXT("Skill.Active.Duel"))).Power, 24.f);
    Reset("Duel");
    Expect(TEXT("범위 근접 제외"), Hit(WithTag(Melee, TEXT("Skill.Shape.Area"))).Power, 20.f);
    Expect(TEXT("단일 근접"), Hit(Melee).Power, 23.6f);
    Reset("NewTarget");
    Gear(0).bChangedAttackTarget = true;
    Gear(0).LastTarget = Unit(3).UnitId;
    Expect(TEXT("주 대상과 다른 적"), Hit(Melee).Power, 20.f);
    Gear(0).LastTarget = Unit(1).UnitId;
    Expect(TEXT("교체한 주 대상"), Hit(Melee).Power, 28.f);
    Expect(TEXT("같은 적 후속 타격"), Hit(Melee, 1.0, false).Power, 20.f);
    Reset("Alternate");
    Gear(0).LastMelee = Unit(1).UnitId;
    Gear(0).Extra.LastMeleeSkill = Melee.SkillId;
    Expect(TEXT("같은 액티브 반복"), Hit(Melee).Power, 20.f);
    Gear(0).Extra.LastMeleeSkill = TEXT("Skill.Active.Twin");
    Expect(TEXT("다른 액티브로 연결"), Hit(Melee).Power, 20.f + Gear(0).Amount("Alternate"));
    Reset("Double");
    Expect(TEXT("첫 타"), Hit(Melee).Power, 20.f);
    Expect(TEXT("두 번째만 증가"), Hit(Melee, 1.0, false).Power, 32.f);
    Expect(TEXT("세 번째 복귀"), Hit(Melee, 1.0, false).Power, 20.f);
    Reset("Fourth");
    for (int32 Cast = 1; Cast <= 5; ++Cast)
    {
        BeginCast(Gear(0), Unit(0), Melee, Cast);
        Expect(TEXT("네 번째 공격만 강화"), Hit(Melee).Power, Cast == 4 ? 20.f * (1.f + Gear(0).Amount("Fourth")) : 20.f);
    }
    Reset("Stagger");
    Expect(TEXT("첫 타는 기절 없음"), Stack(Hit(Melee), Status_Stunned), 0);
    Expect(TEXT("같은 대상 연속 근접"), Stack(Hit(Melee), Status_Stunned), 1);
    Expect(TEXT("같은 대상에게는 한 번"), Stack(Hit(Melee), Status_Stunned), 0);
    Reset("CasterBane");
    Stats(1)->SetStrength(10.f);
    Stats(1)->SetIntelligence(10.f);
    Expect(TEXT("힘과 지능 동률"), Hit(Magic).Power, 20.f);
    Stats(1)->SetIntelligence(11.f);
    Expect(TEXT("지능 우위"), Hit(Magic).Power, 20.f * (1.f + Gear(0).Amount("CasterBane")));
    Reset("PoisonFirst");
    Expect(TEXT("미중독 대상"), Hit(Shot).Power, 20.f);
    Status(1, Status_Poisoned);
    Expect(TEXT("중독 대상 첫 타"), Hit(Shot).Power, 28.f);
    Expect(TEXT("다음 공격 재발동 불가"), Hit(Shot).Power, 20.f);
    Reset("Afflictions");
    Expect(TEXT("상태 없음"), Hit(Melee).Power, 20.f);
    Status(1, Status_Burning, 10);
    Expect(TEXT("중첩 수와 무관하게 한 종류"), Hit(Melee).Power, 22.4f);
    for (FGameplayTag Tag : {Status_Poisoned.GetTag(), Status_Shocked.GetTag(), Status_Bleeding.GetTag()}) Status(1, Tag);
    Expect(TEXT("종류 수 상한"), Hit(Melee).Power, 20.f * (1.f + 0.12f * Gear(0).Amount("Afflictions")));
    Reset("MissingLife");
    HP(0, 91.f);
    Expect(TEXT("잃은 HP 10 미만"), Hit(Melee).Power, 20.f);
    HP(0, 90.f);
    Expect(TEXT("잃은 HP 10 경계"), Hit(Melee).Power, 21.f);
    HP(0, 1.f);
    Expect(TEXT("잃은 HP 상한"), Hit(Melee).Power, 20.f + Gear(0).Amount("MissingLife"));
    Reset("Berserk");
    HP(0, 51.f);
    Expect(TEXT("절반 초과"), Hit(Melee).Power, 20.f);
    HP(0, 50.f);
    Expect(TEXT("마법 제외"), Hit(Magic).Power, 20.f);
    Expect(TEXT("절반 이하 근접"), Hit(Melee).Power, 25.f);
    Expect(TEXT("회복량 감소"), AdjustHealing(Gear(1), Gear(0), Unit(0), 20.f, 1.0), 15.f);
    Reset("Desperate");
    HP(0, 41.f);
    Expect(TEXT("HP 40% 초과"), Hit(Melee).Power, 20.f);
    HP(0, 40.f);
    Expect(TEXT("HP 40% 공격 증가"), Hit(Melee).Power, 27.f);
    Reset("Desperate", 1);
    HP(1, 40.f);
    Expect(TEXT("HP 40% 받는 피해 증가"), Hit(Melee).Power, 22.f);
    Reset("HeavyGuard", 1);
    FCombatRoundSkill Heavy = Melee;
    Heavy.Power = 24.f;
    Expect(TEXT("큰 피해 직전"), Hit(Heavy).Power, 24.f);
    Heavy.Power = 25.f;
    Expect(TEXT("큰 피해 경계"), Hit(Heavy).Power, 25.f - Gear(1).Amount("HeavyGuard"));
    Reset("FirstArrowGuard", 1);
    Expect(TEXT("근접은 기회를 소진하지 않음"), Hit(Melee).Power, 20.f);
    Expect(TEXT("첫 발 방어"), Hit(Shot).Power, 20.f - Gear(1).Amount("FirstArrowGuard"));
    Expect(TEXT("둘째 발 제외"), Hit(Shot).Power, 20.f);
    Reset("PerEnemy", 1);
    Expect(TEXT("첫 공격자"), Hit(Melee).Power, 5.f);
    Expect(TEXT("같은 공격자 반복"), Hit(Melee).Power, 20.f);
    FCombatRoundSkill Another = Melee;
    AdjustHit(Gear(3), Gear(1), Unit(3), Unit(1), Another, 1.0, true);
    Expect(TEXT("다른 공격자"), Another.Power, 5.f);
    Reset("Winch", 1);
    Expect(TEXT("첫 스킬"), Hit(Melee).Power, 20.f);
    Expect(TEXT("같은 스킬 두 번째 타격 제외"), Hit(Melee, 1.0, false).Power, 20.f);
    Expect(TEXT("둘째 스킬"), Hit(Melee).Power, 20.f);
    Expect(TEXT("셋째 스킬"), Hit(Melee).Power, 20.f - Gear(1).Amount("Winch"));
    for (const FName Name : {FName("Hive"), FName("TwinStatues"), FName("FirstGuard")})
    {
        Reset(Name, 1);
        const auto* Rule = Gear(1).FindEquippedRule(Name);
        if (!Rule) continue;
        for (int32 Index = 0; Index <= Rule->Limit; ++Index)
        {
            const float Reduction = Name == "Hive" ? 8.f : Rule->Amount;
            Expect(TEXT("한도 직후 다시 원래 피해"), Hit(Melee, Index * 10.0).Power, Index < Rule->Limit ? 20.f - Reduction : 20.f);
        }
    }
}

void FCombatPassiveConditionFixture::Debuffs()
{
    using namespace CombatItemPassives;
    using namespace ProjectACombatTags;
    struct FCondition
    {
        FName Name;
        FGameplayTag StatusTag;
        const FCombatRoundSkill* Wrong;
        const FCombatRoundSkill* Right;
        int32 Amount;
    };
    for (const FCondition& Case : TArray<FCondition>{
        {"BurnHit", Status_Burning, &Magic, &Melee, 3},
        {"BloodVenom", Status_Poisoned, &Magic, &Melee, 2},
        {"MagicBurn", Status_Burning, &Melee, &Magic, 3},
        {"PoisonHit", Status_Poisoned, &Melee, &Shot, 2},
        {"RedBlade", Status_Bleeding, &Shot, &Melee, 1}})
    {
        Reset(Case.Name);
        Expect(TEXT("다른 공격 유형에는 상태 없음"), Stack(Hit(*Case.Wrong), Case.StatusTag), 0);
        Test.TestTrue(Label + TEXT("불발 시 재사용 제한 미소모"), Gear(0).Cooldowns.IsEmpty());
        const FCombatRoundSkill First = Hit(*Case.Right);
        Expect(TEXT("일치하는 첫 타의 부여량"), Stack(First, Case.StatusTag), Case.Amount);
        if (Case.Name == "BloodVenom") Expect(TEXT("출혈 동시 부여"), Stack(First, Status_Bleeding), 1);
        Expect(TEXT("재사용 시간이 지난 같은 시전은 미발동"), Stack(Hit(*Case.Right, 20.0, false), Case.StatusTag), 0);
    }
    struct FConversion
    {
        FName Name;
        FGameplayTag From;
        FGameplayTag To;
        int32 Amount;
    };
    for (const FConversion& Case : TArray<FConversion>{
        {"BleedToPoison", Status_Bleeding, Status_Poisoned, 2},
        {"PoisonToBurn", Status_Poisoned, Status_Burning, 6},
        {"BurnToChill", Status_Burning, Status_Chilled, 3}})
    {
        Reset(Case.Name);
        FCombatRoundSkill HitSkill = Magic;
        Add(HitSkill, Status_Shocked, 4);
        Expect(TEXT("다른 상태를 변환하지 않음"), Stack(Hit(HitSkill), Status_Shocked), 4);
        Add(HitSkill, Case.From, 11);
        const FCombatRoundSkill Converted = Hit(HitSkill);
        Expect(TEXT("변환 전 상태 제거"), Stack(Converted, Case.From), 0);
        Expect(TEXT("변환 상한"), Stack(Converted, Case.To), Case.Amount);
    }
    const auto Apply = [&](FGameplayTag StatusTag, int32 Value, double Now = 1.0)
    {
        FCombatRoundSkill HitSkill = Magic;
        Add(HitSkill, StatusTag, Value);
        return Stack(Hit(HitSkill, Now), StatusTag);
    };
    for (const FConversion& Case : TArray<FConversion>{
        {"BurnAmount", Status_Burning, Status_Chilled, 2},
        {"ChillAmount", Status_Chilled, Status_Poisoned, 1},
        {"PoisonAmount", Status_Poisoned, Status_Burning, 1},
        {"ShockAmount", Status_Shocked, Status_Burning, 2},
        {"BleedAmount", Status_Bleeding, Status_Burning, 1}})
    {
        Reset(Case.Name);
        Expect(TEXT("다른 상태에 추가량 없음"), Apply(Case.To, 2), 2);
        Expect(TEXT("기본 상태가 없으면 부여하지 않음"), Stack(Hit(Magic), Case.From), 0);
        Expect(TEXT("해당 상태만 증가"), Apply(Case.From, 2), 2 + Case.Amount);
    }
    Reset("Infuse");
    Expect(TEXT("출혈 제외"), Apply(Status_Bleeding, 3), 3);
    Expect(TEXT("홀수 중첩은 내림"), Apply(Status_Burning, 3), 4);
    Expect(TEXT("직격 감소"), Hit(Magic).Power, 15.f);
    Reset("PoisonGuard", 1);
    Expect(TEXT("중독 완전 차단"), Apply(Status_Poisoned, 2), 0);
    Expect(TEXT("중독 초과분"), Apply(Status_Poisoned, 3), 1);
    Reset("BurnWard", 1);
    Expect(TEXT("냉각은 차단 기회 소진 안 함"), Apply(Status_Chilled, 2), 2);
    Expect(TEXT("첫 화상 차단"), Apply(Status_Burning, 5), 0);
    Expect(TEXT("다음 화상 그대로"), Apply(Status_Burning, 5), 5);
    Reset("ChillGuard", 1);
    Expect(TEXT("첫 냉각 감소"), Apply(Status_Chilled, 4), 1);
    Expect(TEXT("재부여는 감소 없음"), Apply(Status_Chilled, 4), 4);
    Reset("ShockGuard", 1);
    Expect(TEXT("첫 감전 방어"), Apply(Status_Shocked, 4), 0);
    Expect(TEXT("두 번째 감전 통과"), Apply(Status_Shocked, 4), 4);
    Expect(TEXT("지능 획득 한 번"), Gear(1).GainedIntelligence, Gear(1).Amount("ShockGuard"));
    Reset("Detox", 1);
    Expect(TEXT("출혈은 해독 제외"), Apply(Status_Bleeding, 2), 2);
    Expect(TEXT("첫 중독 해독"), Apply(Status_Poisoned, 2), 0);
    Expect(TEXT("화상과 같은 방어 기회 사용"), Apply(Status_Burning, 2), 2);
    Reset("Winter", 1);
    Expect(TEXT("냉각 감소"), Apply(Status_Chilled, 2), 1);
    Expect(TEXT("냉각되지 않은 공격자"), Hit(Melee).Power, 20.f);
    Status(0, Status_Chilled);
    Expect(TEXT("냉각된 공격자의 피해 감소"), Hit(Melee).Power, 17.f);
    Reset("BleedGuard", 1);
    Expect(TEXT("공격자 출혈 없음"), Hit(Melee).Power, 20.f);
    Status(0, Status_Bleeding);
    Expect(TEXT("출혈 적의 첫 타"), Hit(Melee).Power, 8.f);
    Expect(TEXT("후속 타격은 감소 없음"), Hit(Melee, 1.0, false).Power, 20.f);
    Reset("Frost");
    Status(1, Status_Chilled);
    Gear(1).ChillSource = Unit(2).UnitId;
    Expect(TEXT("동료가 건 냉각"), Hit(Shot).Power, 20.f);
    Gear(1).ChillSource = Unit(0).UnitId;
    Expect(TEXT("본인이 건 냉각"), Hit(Shot).Power, 24.f);
    Expect(TEXT("근접 제외"), Hit(Melee).Power, 20.f);
    Reset("FirstPoison");
    Expect(TEXT("적마다 첫 중독"), Stack(Hit(Melee), Status_Poisoned), 2);
    Expect(TEXT("같은 대상 중복 금지"), Stack(Hit(Melee), Status_Poisoned), 0);
    Reset("ColdPoison");
    Expect(TEXT("중독 없는 대상"), Stack(Hit(Melee), Status_Chilled), 0);
    Status(1, Status_Poisoned);
    Expect(TEXT("중독 대상"), Stack(Hit(Melee), Status_Chilled), 2);
    Status(1, Status_Chilled);
    Expect(TEXT("대상별 재사용 전"), Hit(Melee, 3.99).Power, 20.f);
    Expect(TEXT("대상별 재사용 경계"), Hit(Melee, 4.0).Power, 30.f);
    Reset("Catalyst");
    Test.TestTrue(Label + TEXT("두 상태 모두 없을 때 미발동"), Hit(Shot).StatusApplications.IsEmpty());
    Status(1, Status_Poisoned);
    Expect(TEXT("중독만 있으면 화상 추가"), Stack(Hit(Shot), Status_Burning), 4);
    Status(1, Status_Burning, 4);
    Expect(TEXT("두 상태 합산"), Hit(Shot, 10.0).Power, 26.f);
    Reset("FireWalk");
    Gear(0).Distance = 299.f;
    Expect(TEXT("이동량 미달"), Stack(Hit(Melee), Status_Burning), 0);
    Gear(0).Distance = 301.f;
    Expect(TEXT("근접 첫 타 화상"), Stack(Hit(Melee), Status_Burning), 5);
    Expect(TEXT("필요 거리만 소비"), Gear(0).Distance, 1.f);
    Reset("FirstBurn");
    Expect(TEXT("첫 화상 부여"), Stack(Hit(Melee), Status_Burning), 8);
    Expect(TEXT("첫 화상 소모"), Stack(Hit(Melee), Status_Burning), 0);
    Status(1, Status_Burning);
    Expect(TEXT("화상 적 피해 증가"), Hit(Melee).Power, 25.f);
    Reset("ShockOpening");
    Expect(TEXT("첫 타 감전"), Stack(Hit(Shot), Status_Shocked), 8);
    Expect(TEXT("두 번째 공격 미발동"), Stack(Hit(Shot, 10.0), Status_Shocked), 0);
    Reset("ShockResist", 1);
    Expect(TEXT("감전 없는 공격자"), Hit(Shot).Power, 20.f);
    Status(0, Status_Shocked);
    Expect(TEXT("감전된 공격자"), Hit(Shot).Power, 17.f);
    for (const FName Name : {FName("BurnCounter"), FName("FireResist")})
    {
        Reset(Name, 1);
        FCombatRoundSkill Fire;
        Add(Fire, Status_Burning, 5);
        Add(Fire, Status_Poisoned, 5);
        Round->ApplyStatusesFromHit(1, Fire, 0);
        Expect(TEXT("홀수 화상 올림 절반"), CombatStatusRules::GetValue(Unit(1).Statuses, Status_Burning), 3);
        Expect(TEXT("중독 감소 없음"), CombatStatusRules::GetValue(Unit(1).Statuses, Status_Poisoned), 5);
    }
}


void FCombatPassiveConditionFixture::Timers()
{
    using namespace CombatItemPassives;
    using namespace ProjectACombatTags;
    const auto Advance = [&](double Time) { Tick(Gear(0), Unit(0), Time); };
    Reset("Survive");
    HP(0, 50.f);
    Advance(0.0);
    HP(0, 51.f);
    Advance(2.99);
    HP(0, 50.f);
    Advance(3.0);
    Advance(5.999);
    Expect(TEXT("한 번 회복해 위험 시간 초기화"), Unit(0).HP, 50.f);
    Advance(6.0);
    Expect(TEXT("위험 3초 유지"), Unit(0).HP, 62.f);
    Reset("Twice");
    Advance(2.999);
    Expect(TEXT("첫 예약 전"), Stats(0)->GetShield(), 0.f);
    Advance(3.0);
    Advance(5.999);
    Expect(TEXT("재사용 직전"), Stats(0)->GetShield(), 8.f);
    Advance(6.0);
    Advance(9.0);
    Expect(TEXT("두 번 제한"), Stats(0)->GetShield(), 16.f);
    Reset("Root");
    Advance(1.999);
    Expect(TEXT("정지 시간 부족"), Stats(0)->GetShield(), 0.f);
    Advance(2.0);
    Gear(0).WalkTotal = 199.f;
    Advance(8.0);
    Expect(TEXT("재발동 이동 부족"), Stats(0)->GetShield(), 25.f);
    Gear(0).WalkTotal = 200.f;
    Advance(8.0);
    Expect(TEXT("재발동 이동 충족"), Stats(0)->GetShield(), 50.f);
    for (const FName Name : {FName("WalkShield"), FName("WalkHeal")})
    {
        Reset(Name);
        HP(0, 50.f);
        Gear(0).Distance = Name == "WalkHeal" ? 399.f : 299.f;
        Advance(1.0);
        Expect(TEXT("이동량 부족"), Unit(0).HP + Stats(0)->GetShield(), 50.f);
        ++Gear(0).Distance;
        Advance(2.0);
        Expect(TEXT("이동량 충족"), Unit(0).HP + Stats(0)->GetShield(), 50.f + Gear(0).Amount(Name));
    }
    for (const FName Name : {FName("Renew"), FName("Rewind")})
    {
        Reset(Name);
        HP(0, 60.f);
        Advance(5.999);
        Expect(TEXT("회복 예약 전"), Unit(0).HP, 60.f);
        Advance(6.0);
        Expect(TEXT("부족한 HP 기준 회복"), Unit(0).HP, Name == "Renew" ? 70.f : 80.f);
        Expect(TEXT("다음 피해 경감"), Gear(0).NextReduction, Name == "Renew" ? 0.f : 20.f);
    }
    for (const FName Name : {FName("Purify"), FName("FirstAid")})
    {
        Reset(Name);
        const bool bAid = Name == "FirstAid";
        for (auto Tag : TArray<FGameplayTag>{Status_Burning, Status_Poisoned, Status_Bleeding, Status_Chilled}) Status(0, Tag);
        HP(0, 51.f);
        Advance(5.999);
        Expect(TEXT("정화 전"), CombatStatusRules::CountAilments(Unit(0).Statuses), 4);
        HP(0, 50.f);
        Advance(6.0);
        Expect(TEXT("지정된 3종 정화"), CombatStatusRules::CountAilments(Unit(0).Statuses), 1);
        Test.TestTrue(Label + TEXT("제외 상태 유지"), CombatStatusRules::Has(Unit(0).Statuses, bAid ? Status_Chilled : Status_Bleeding));
        Expect(TEXT("제거 종류 수에 따른 보호막"), Stats(0)->GetShield(), bAid ? 0.f : 30.f);
    }
    Reset("Crisis");
    HP(0, 30.f);
    Advance(1.0);
    Until(0, 1.1);
    HP(0, 31.f);
    Advance(1.05);
    Expect(TEXT("회복 즉시 가속 중단"), Gear(0).SpeedScale(1.05), 1.f + Gear(0).BaseSpeed);
    Reset("Dusk");
    HP(0, 51.f);
    Leech(Gear(0), Unit(0), 10.f, 0.0);
    Expect(TEXT("변환 조건 밖"), Stats(0)->GetShield(), 0.f);
    HP(0, 50.f);
    Stats(0)->SetShield(7.f);
    Leech(Gear(0), Unit(0), 10.f, 1.0);
    Advance(5.999);
    Expect(TEXT("흡혈 보호막 추가"), Stats(0)->GetShield(), 12.f);
    Advance(6.0);
    Expect(TEXT("흡혈 보호막만 종료"), Stats(0)->GetShield(), 7.f);
    Reset("WoundHealer");
    Hit(Melee);
    Expect(TEXT("회복 스킬 없는 적"), AdjustHealing(Gear(1), Gear(1), Unit(1), 20.f, 1.0), 20.f);
    Gear(1).bHealer = true;
    Hit(Melee, 2.0);
    Expect(TEXT("치유 방해 종료 직전"), AdjustHealing(Gear(1), Gear(1), Unit(1), 20.f, 5.999), 12.f);
    Expect(TEXT("치유 방해 종료"), AdjustHealing(Gear(1), Gear(1), Unit(1), 20.f, 6.0), 20.f);
    Reset("Tide", 1);
    Expect(TEXT("초반 방어"), Hit(Melee, 5.999).Power, 15.f);
    Expect(TEXT("초반 방어 종료"), Hit(Melee, 6.0).Power, 20.f);
    Reset("Tide");
    Expect(TEXT("중반 전"), Hit(Melee, 5.999).Power, 20.f);
    Expect(TEXT("중반 공격"), Hit(Melee, 6.0).Power, 25.f);
    Expect(TEXT("중반 공격 종료"), Hit(Melee, 12.0).Power, 20.f);
    Reset("InitialGuard", 1);
    Expect(TEXT("시작 경감"), Hit(Shot, 4.999).Power, 20.f - Gear(1).Amount("InitialGuard"));
    Expect(TEXT("시작 경감 종료"), Hit(Shot, 5.0).Power, 20.f);
    Reset("ControlGuard", 1);
    Test.TestTrue(Label + TEXT("냉각 무관"), Gear(1).TryApplyControl(Status_Chilled, true, 1.0, 1.f));
    Test.TestFalse(Label + TEXT("첫 스턴 무효"), Gear(1).TryApplyControl(Status_Stunned, true, 1.0, 1.f));
    Test.TestTrue(Label + TEXT("두 번째 스턴 유효"), Gear(1).TryApplyControl(Status_Stunned, true, 1.0, 1.f));
    for (const bool bExpired : {false, true})
    {
        Reset("ControlHit");
        Expect(TEXT("스턴 없음"), Hit(Melee).Power, 20.f);
        Gear(1).TryApplyControl(Status_Stunned, true, 1.0, 1.f);
        Expect(TEXT("스턴 후 유효 시간"), Hit(Melee, bExpired ? 5.0 : 4.999).Power, bExpired ? 20.f : 40.f);
    }
    struct FStill
    {
        FName Name;
        double Delay;
        float Damage;
    };
    for (const FStill& Row : TArray<FStill>{{"Anchor", 3.0, 16.f}, {"Root", 2.0, 17.f}, {"Ambush", 2.0, 2.f}, {"Brace", 3.0, 8.f}})
    {
        Reset(Row.Name, 1);
        Expect(TEXT("정지 시간 부족"), Hit(Melee, Row.Delay - 0.001).Power, 20.f);
        Expect(TEXT("정지 효과"), Hit(Melee, Row.Delay).Power, Row.Damage);
        Unit(1).Unit->AddActorWorldOffset(FVector(10.f, 0.f, 0.f));
        Tick(Gear(1), Unit(1), Row.Delay + 0.1);
        Expect(TEXT("이동 후 정지 효과 해제"), Hit(Melee, Row.Delay + 0.1).Power, 20.f);
    }
    const auto Physical = [&](double Time)
    {
        FCombatRoundSkill Attack = Melee;
        MitigatePhysicalHit({}, &Gear(1), Unit(1), Attack, Time);
        return Attack.Power;
    };
    for (const FName Name : {FName("Paving"), FName("Fortify")})
    {
        Reset(Name, 1);
        Expect(TEXT("방어도 상승 전"), Physical(1.999), 20.f);
        Test.TestTrue(Label + TEXT("정지 방어도"), Physical(2.0) < 20.f);
        Unit(1).Unit->AddActorWorldOffset(FVector(10.f, 0.f, 0.f));
        Tick(Gear(1), Unit(1), 3.0);
        Expect(TEXT("이동 후 방어도"), Physical(3.0), 20.f);
    }
    Reset("Harden", 1);
    Expect(TEXT("첫 중첩 전"), Physical(3.999), 20.f);
    Test.TestTrue(Label + TEXT("시간마다 방어도 증가"), Physical(12.0) < Physical(8.0) && Physical(8.0) < Physical(4.0));
    Expect(TEXT("최대 중첩"), Physical(16.0), Physical(12.0));
    Reset("Sprint");
    Gear(0).WalkStart = 1.0;
    Until(0, 3.0);
    Gear(0).Walked = 100.f;
    FinishCast(Gear(0), Unit(0), Melee, 2.0);
    Expect(TEXT("첫 이동을 마치면 종료"), Gear(0).SpeedScale(2.0), 1.f + Gear(0).BaseSpeed);
    Reset("Comet");
    Gear(0).Walked = 100.f;
    Gear(0).LastTarget = Unit(1).UnitId;
    Expect(TEXT("첫 접근"), Hit(Melee).Power, 26.f);
    FinishCast(Gear(0), Unit(0), Melee, 1.0);
    Gear(0).Walked = 100.f;
    Expect(TEXT("같은 대상 재접근"), Hit(Melee).Power, 20.f);
    Reset("Thaw", 1);
    FCombatRoundSkill Cold = Magic;
    Add(Cold, Status_Chilled, 2);
    Expect(TEXT("냉각 즉시 제거"), Stack(Hit(Cold), Status_Chilled), 0);
    Until(1, 5.0);
}

void FCombatPassiveConditionFixture::Casts()
{
    using namespace CombatItemPassives;
    using namespace ProjectACombatTags;
    FState& State = Gear(0);
    auto& Caster = Unit(0);
    const auto Begin = [&](const FCombatRoundSkill& Skill, double Time = 1.0) { BeginCast(State, Caster, Skill, Time); };
    const auto Finish = [&](const FCombatRoundSkill& Skill) { FinishCast(State, Caster, Skill, 1.0); };
    for (const FName Name : {FName("Miss"), FName("SoloImpact"), FName("CrowdShield"), FName("Momentum")})
    {
        for (int32 Hits = 0; Hits <= 2; ++Hits)
        {
            Reset(Name);
            Begin(Melee);
            if (Hits >= 1) State.Contacts.Add(Unit(1).UnitId, 2);
            if (Hits >= 2) State.Contacts.Add(Unit(3).UnitId, 1);
            ResolveAttackHits(State, Caster, 1.0);
            float Bonus = 0.f;
            if (Name == "Miss" && Hits == 0) Bonus = 20.f;
            if (Name == "SoloImpact" && Hits == 1) Bonus = 5.f;
            float Ward = 0.f;
            if (Name == "CrowdShield" && Hits == 2) Ward = 16.f;
            if (Name == "Momentum" && Hits == 1) Ward = 10.f;
            Expect(TEXT("피격자 수 기준 보호막"), Stats(0)->GetShield(), Ward);
            Expect(TEXT("다음 공격 강화"), Hit(Melee).Power, (20.f + Bonus) * (Name == "Momentum" && Hits == 2 ? 1.5f : 1.f));
            Expect(TEXT("후속 공격 강화 없음"), Hit(Melee).Power, 20.f);
        }
    }
    Reset("ThirdHeal");
    HP(0, 50.f);
    ResolveAttackHits(State, Caster, 0.0);
    for (int32 Count = 1; Count <= 3; ++Count)
    {
        Begin(Melee, Count);
        State.Contacts.Add(Unit(1).UnitId, 3);
        ResolveAttackHits(State, Caster, Count);
        Expect(TEXT("빗나감·다단 중복 제외"), Caster.HP, 50.f + (Count == 3 ? State.Amount("ThirdHeal") : 0.f));
    }
    Reset("SpellRecharge");
    Begin(Melee);
    Begin(Magic);
    Expect(TEXT("비마법 제외"), State.ChargeCredit, 0.f);
    Begin(Magic);
    Expect(TEXT("두 번째 주문"), State.ChargeCredit, 0.25f);
    Begin(Magic);
    Expect(TEXT("다음 시전 초기화"), State.ChargeCredit, 0.f);
    Reset("Petal");
    Begin(Melee);
    Begin(Heal, 3.999);
    Expect(TEXT("재사용 중"), Stats(0)->GetShield(), 8.f);
    Begin(Heal, 4.0);
    Expect(TEXT("재사용 경계"), Stats(0)->GetShield(), 16.f);
    Reset("Odd");
    Begin(Heal);
    Expect(TEXT("지원 제외"), Stats(0)->GetShield(), 0.f);
    Begin(Melee);
    Expect(TEXT("홀수 번째"), Stats(0)->GetShield(), 6.f);
    Begin(Melee, 4.0);
    Expect(TEXT("짝수 번째"), Hit(Melee, 4.0).Power, 28.f);
    Expect(TEXT("후속 타격"), Hit(Melee).Power, 20.f);
    Reset("AidShield");
    Finish(Melee);
    Expect(TEXT("공격 제외"), Stats(0)->GetShield(), 0.f);
    Finish(Heal);
    Expect(TEXT("지원 후"), Stats(0)->GetShield(), 8.f);
    Reset("ChangeTarget");
    Caster.Command.TargetUnitId = Unit(1).UnitId;
    Begin(Melee);
    Begin(Melee);
    Caster.Command.TargetUnitId = Unit(2).UnitId;
    Begin(Heal);
    Expect(TEXT("같은 적·아군 지원 무관"), Stats(0)->GetShield(), 0.f);
    Caster.Command.TargetUnitId = Unit(3).UnitId;
    Begin(Melee);
    Expect(TEXT("다른 적 공격"), Stats(0)->GetShield(), 5.f);
    Until(0, 4.0);
    for (const FName Name : {FName("AnswerShot"), FName("MoonRoll"), FName("Dive"), FName("FirstGuard")})
    {
        for (const bool bExpired : {true, false})
        {
            Reset(Name);
            const FCombatRoundSkill& Skill = Name == "AnswerShot" ? Shot : Melee;
            const double Time = bExpired ? 6.0 : 5.999;
            Test.TestTrue(Label + TEXT("회피 기록"), State.ConfirmEvade(Unit(1).UnitId, true, 1.0));
            Begin(Heal, 2.0);
            Begin(Skill, Time);
            const float Power = Name == "AnswerShot" ? 20.f + State.Amount(Name) : (Name == "MoonRoll" ? 28.f : 20.f);
            const float Shield = Name == "Dive" ? 18.f : (Name == "FirstGuard" ? 20.f : 0.f);
            Expect(TEXT("회피 직후 첫 공격 피해"), Hit(Skill, Time).Power, bExpired ? 20.f : Power);
            Expect(TEXT("회피 직후 첫 공격 보호막"), Stats(0)->GetShield(), bExpired ? 0.f : Shield);
            Begin(Skill, Time);
            Expect(TEXT("같은 회피 중복 사용 금지"), Hit(Skill, Time).Power, 20.f);
            Expect(TEXT("보호막 중복 없음"), Stats(0)->GetShield(), bExpired ? 0.f : Shield);
        }
    }
    Reset("AnswerShot");
    State.ConfirmEvade(Unit(3).UnitId, true, 1.0);
    Begin(Shot);
    Expect(TEXT("발사자가 아닌 적"), Hit(Shot).Power, 20.f);
    Reset("FirstSpell");
    Expect(TEXT("물리 공격 제외"), Hit(Shot).Power, 20.f);
    Expect(TEXT("첫 주문"), Hit(Magic).Power, 25.f);
    Expect(TEXT("두 번째 주문"), Hit(Magic).Power, 20.f);
    Reset("TripleKnot");
    FCombatRoundSkill Volley = Shot;
    Volley.AmmoCost = 3;
    Begin(Volley);
    Expect(TEXT("세 발 소비한 시전에는 미적용"), Hit(Volley).Power, 20.f);
    Begin(Melee);
    Expect(TEXT("탄약 없는 공격 제외"), Hit(Melee).Power, 20.f);
    Begin(Shot);
    Expect(TEXT("다음 화살 공격"), Hit(Shot).Power, 20.f * (1.f + State.Amount("TripleKnot")));
    Expect(TEXT("다단 중복 없음"), Hit(Shot, 1.0, false).Power, 20.f);
    Reset("Endless");
    Begin(Volley);
    Begin(Melee);
    Begin(Shot);
    Test.TestFalse(Label + TEXT("화살 수가 아닌 시전 수"), State.bExtraArrow);
    Begin(Shot);
    Test.TestTrue(Label + TEXT("세 번째 화살 시전"), State.bExtraArrow);
    Round->ResolveQuiverHit(1, 0, Caster.Unit, 20.f);
    Round->ResolveQuiverHit(1, 0, Caster.Unit, 20.f);
    Expect(TEXT("다른 적 한 번만 피해"), Stats(3)->GetHP(), 100.f - 20.f * State.Amount("Endless"));
    Reset("Starfall");
    const FCombatRoundSkill Meteor = WithActive(Melee, TEXT("Skill.Active.Meteor"));
    State.Contacts.Add(Unit(1).UnitId, 2);
    ResolveBoltBurst(State, Meteor);
    Expect(TEXT("운석 단일 대상"), ResolveBoltBurst(State, Magic), 0.f);
    State.Contacts.Add(Unit(3).UnitId, 1);
    ResolveBoltBurst(State, Meteor);
    Expect(TEXT("마력탄 이외 발동 없음"), ResolveBoltBurst(State, Shot), 0.f);
    Expect(TEXT("다음 마력탄"), ResolveBoltBurst(State, Magic), 20.f * State.Amount("Starfall"));
    Expect(TEXT("한 번만 소모"), ResolveBoltBurst(State, Magic), 0.f);
    for (const FName Name : {FName("Gong"), FName("Edict")})
    {
        Reset(Name);
        Expect(TEXT("시전 방해 전"), Hit(Melee).Power + Stats(0)->GetShield(), 20.f);
        ResolveInterrupt(State, Caster);
        Expect(TEXT("시전 방해 후"), Hit(Melee).Power, 20.f + State.Amount("Edict"));
        Expect(TEXT("시전 방해 보호막"), Stats(0)->GetShield(), State.Amount("Gong"));
        Expect(TEXT("강화 재사용 없음"), Hit(Melee).Power, 20.f);
    }
    Reset("SunWheel");
    const FCombatRoundSkill Throw = WithActive(Shot, TEXT("Skill.Active.Throw"));
    Finish(Melee);
    Expect(TEXT("돌진하지 않음"), Hit(Throw).Power, 20.f);
    Finish(WithActive(Melee, TEXT("Skill.Active.Charge")));
    Expect(TEXT("일반 사격 제외"), Hit(Shot).Power, 20.f);
    Expect(TEXT("첫 투척"), Hit(Throw).Power, 20.f + State.Amount("SunWheel"));
    Expect(TEXT("다음 투척"), Hit(Throw).Power, 20.f);
    Reset("SpellSwap");
    FCombatRoundSkill Restore = WithActive(Heal, TEXT("Skill.Active.Heal"));
    State.Extra.SpellActives.AddTag(FGameplayTag::RequestGameplayTag(Restore.SkillId));
    Finish(Melee);
    Begin(Restore);
    Expect(TEXT("비주문에서 교대"), SupportBonus(State, Restore, false), 0.f);
    Finish(Restore);
    Begin(Magic);
    Expect(TEXT("지원 다음 공격 주문"), Hit(Magic).Power, 20.f + State.Amount("SpellSwap"));
    Finish(Magic);
    Begin(Restore);
    Expect(TEXT("공격 다음 지원 주문"), SupportBonus(State, Restore, false), State.Amount("SpellSwap"));
    Expect(TEXT("두 번째 회복 제외"), SupportBonus(State, Restore, false), 0.f);
    Reset("RuneBolt");
    for (const int32 MP : {5, 4})
    {
        Test.TestTrue(Label + TEXT("시전자 MP 설정"), Caster.Unit->SetCurrentMP(MP));
        FCombatRoundSkill Bolt = Magic;
        Bolt.Variant.ProjectileCount = 3;
        Bolt.Variant.PierceCount = 2;
        Bolt.Variant.ChainCount = 1;
        Bolt.Variant.bFork = Bolt.Variant.bRepeatShot = true;
        Begin(Bolt);
        FocusBolt(State, Bolt);
        const bool bFocus = MP < 5;
        Expect(TEXT("발사 수"), Bolt.Variant.ProjectileCount, bFocus ? 1 : 3);
        Expect(TEXT("관통"), Bolt.Variant.PierceCount, bFocus ? 0 : 2);
        Expect(TEXT("연쇄"), Bolt.Variant.ChainCount, bFocus ? 0 : 1);
        Test.TestEqual(Label + TEXT("분열"), Bolt.Variant.bFork, !bFocus);
        Test.TestEqual(Label + TEXT("추가탄"), Bolt.Variant.bRepeatShot, !bFocus);
        Expect(TEXT("MP 경계의 첫 타"), Hit(Bolt).Power, 20.f + (bFocus ? State.Amount("RuneBolt") : 0.f));
        Expect(TEXT("다단 중복 없음"), Hit(Bolt, 1.0, false).Power, 20.f);
    }
}

void FCombatPassiveConditionFixture::Reactions()
{
    using namespace CombatItemPassives;
    using namespace ProjectACombatTags;
    Reset("Overtake");
    HP(0, 70.f);
    HP(1, 70.f);
    Impact(Melee, 80.f);
    Expect(TEXT("같은 HP 제외"), Stats(0)->GetShield(), 0.f);
    HP(1, 69.f);
    Impact(Melee, 70.f);
    Impact(Melee, 70.f, 0.f, 10.0);
    Expect(TEXT("역전은 대상마다 한 번"), Stats(0)->GetShield(), 25.f);
    Reset("FarShield");
    Unit(1).Unit->SetActorLocation(Unit(0).Unit->GetActorLocation() + FVector(400.f, 0.f, 0.f));
    Impact(Shot, 100.f);
    Expect(TEXT("4m 이내"), Stats(0)->GetShield(), 0.f);
    Unit(1).Unit->AddActorWorldOffset(FVector(1.f, 0.f, 0.f));
    Impact(Shot, 100.f);
    Expect(TEXT("4m 초과"), Stats(0)->GetShield(), 20.f);
    Reset("RevengeSpeed");
    Gear(0).LastHit = Unit(3).UnitId;
    Impact(Melee, 100.f);
    Expect(TEXT("다른 적 반격"), Stats(0)->GetShield(), 0.f);
    Gear(0).LastHit = Unit(1).UnitId;
    Impact(Melee, 100.f);
    Until(0, 5.0);
    Impact(Melee, 100.f, 0.f, 10.0);
    Expect(TEXT("같은 적 반격 한 번"), Stats(0)->GetShield(), 18.f);
    Reset("MoonHeal");
    HP(0, 50.f);
    Gear(0).LastHit = Unit(1).UnitId;
    Impact(Shot, 100.f);
    Expect(TEXT("원거리 반격"), Unit(0).HP, 50.f);
    Impact(Melee, 100.f);
    Expect(TEXT("근접 반격"), Unit(0).HP, 50.f + Gear(0).Amount("MoonHeal"));
    Reset("HitHaste", 1);
    Impact(Shot, 100.f);
    Until(1, 4.0);
    Reset("Reprisal", 1);
    HP(1, 51.f);
    Impact(Shot, 60.f);
    Expect(TEXT("절반 초과"), Hit(Melee).Power, 20.f);
    HP(1, 50.f);
    Impact(Shot, 51.f);
    Expect(TEXT("반격 종료 직전"), Hit(Melee, 4.999).Power, 13.f);
    Expect(TEXT("반격 종료"), Hit(Melee, 5.0).Power, 20.f);
    Expect(TEXT("경감량만 저장"), Gear(1).NextDamage, 7.f);
    for (const FName Name : {FName("GuardBreak"), FName("Regenerate"), FName("BreakPower")})
    {
        Reset(Name, 1);
        Stats(1)->SetShield(1.f);
        Impact(Shot, 100.f, 20.f);
        Test.TestTrue(Label + TEXT("보호막이 남으면 대기"), Gear(1).Cooldowns.IsEmpty());
        Stats(1)->SetShield(0.f);
        Impact(Shot, 100.f, 1.f);
        Expect(TEXT("소진 후 피해 가산"), Gear(1).NextDamage, Name == "GuardBreak" ? 10.f : 0.f);
        Expect(TEXT("소진 후 피해 배율"), Gear(1).NextMultiplier, Name == "BreakPower" ? 1.35f : 1.f);
        Tick(Gear(1), Unit(1), 3.999);
        Expect(TEXT("재생 전"), Stats(1)->GetShield(), 0.f);
        Tick(Gear(1), Unit(1), 4.0);
        Tick(Gear(1), Unit(1), 7.0);
        Expect(TEXT("재생 한 번"), Stats(1)->GetShield(), Name == "Regenerate" ? 15.f : 0.f);
    }
    Reset("CrisisShield", 1);
    HP(1, 30.f);
    Impact(Melee, 30.f);
    Expect(TEXT("HP 손실 없음"), Stats(1)->GetShield(), 0.f);
    Impact(Melee, 31.f);
    Expect(TEXT("HP 30% 경계"), Stats(1)->GetShield(), Gear(1).Amount("CrisisShield"));
    Reset("HeavyCounter", 1);
    HP(1, 80.f);
    Impact(Melee, 99.f);
    Expect(TEXT("19 피해"), Gear(1).MeleeBonus, 0.f);
    Impact(Melee, 100.f);
    Expect(TEXT("20 피해"), Gear(1).MeleeBonus, 22.f);
    Reset("Survival", 1);
    HP(1, 41.f);
    Impact(Melee, 50.f);
    Expect(TEXT("40% 초과"), Unit(1).HP, 41.f);
    HP(1, 40.f);
    Impact(Melee, 41.f);
    Expect(TEXT("40% 이하 결손의 35%"), Unit(1).HP, 61.f);
    for (const FName Name : {FName("Drain"), FName("Overflow")})
    {
        Reset(Name);
        HP(0, 50.f);
        Impact(Melee, 100.f, 5.f);
        Expect(TEXT("방어막만 소진"), Unit(0).HP, 50.f);
        HP(1, 99.f);
        Impact(Melee, 100.f);
        Expect(TEXT("HP 손실 시 회복"), Unit(0).HP, 60.f);
    }
    for (const FName Name : {FName("LastLife"), FName("FatalGuard")})
    {
        Reset(Name, 1);
        Stats(1)->SetShield(10.f);
        float Damage = 109.f;
        Test.TestFalse(Label + TEXT("치명상 미만은 기회 유지"), Round->PreventFatal(1, Damage));
        Damage = 110.f;
        Test.TestTrue(Label + TEXT("치명상 경계"), Round->PreventFatal(1, Damage));
        Expect(TEXT("치명상 조정"), Damage, Name == "LastLife" ? 109.f : 0.f);
        Expect(TEXT("치명상 보호막"), Stats(1)->GetShield(), 10.f + Gear(1).Amount("FatalGuard"));
        Damage = 200.f;
        Test.TestFalse(Label + TEXT("치명상 중복 방지"), Round->PreventFatal(1, Damage));
    }
    const auto Direct = [&](FCombatRoundSkill Skill, float Before = 100.f)
    {
        Round->HandleEquipmentImpact(1, 0, Skill, Before, 0.f, true);
        return Skill;
    };
    for (const FName Name : {FName("BurnCounter"), FName("ChillCounter"), FName("FrostCounter"), FName("Tusk"), FName("Quills")})
    {
        Reset(Name, 1);
        Direct(Shot);
        Test.TestTrue(Label + TEXT("원거리 피격 제외"), Unit(0).Statuses.IsEmpty() && Gear(1).Cooldowns.IsEmpty());
        Expect(TEXT("원거리 반사 없음"), Stats(0)->GetHP(), 100.f);
        Direct(Melee);
        if (Name == "BurnCounter") Expect(TEXT("근접 화상"), CombatStatusRules::GetValue(Unit(0).Statuses, Status_Burning), 5);
        if (Name == "ChillCounter") Expect(TEXT("근접 냉각"), CombatStatusRules::GetValue(Unit(0).Statuses, Status_Chilled), 3);
        if (Name == "FrostCounter")
        {
            Expect(TEXT("근접 냉각"), CombatStatusRules::GetValue(Unit(0).Statuses, Status_Chilled), 2);
            Expect(TEXT("냉각 공격자 근접 경감"), Hit(Melee).Power, 8.f);
            Expect(TEXT("냉각 공격자 원거리 제외"), Hit(Shot).Power, 20.f);
        }
        if (Name == "Tusk") Expect(TEXT("근접 보호막"), Stats(1)->GetShield(), Gear(1).Amount("Tusk"));
        if (Name == "Quills")
        {
            Direct(Melee);
            Expect(TEXT("동일 공격자 연속 반사 차단"), Stats(0)->GetHP(), 100.f - Gear(1).Amount("Quills"));
        }
    }
    Reset("PoisonCounter", 1);
    Direct(Melee);
    Expect(TEXT("무피해"), CombatStatusRules::GetValue(Unit(0).Statuses, Status_Poisoned), 0);
    HP(1, 99.f);
    Direct(Melee);
    Expect(TEXT("HP 감소 시 반격"), CombatStatusRules::GetValue(Unit(0).Statuses, Status_Poisoned), Gear(1).Amount("PoisonCounter"));
    Reset("HitWard", 1);
    FCombatRoundSkill Zero = Melee;
    Zero.Power = 0.f;
    Direct(Zero);
    Expect(TEXT("피해 0"), Stats(1)->GetShield(), 0.f);
    Direct(Melee);
    Expect(TEXT("유효 직격"), Stats(1)->GetShield(), Gear(1).Amount("HitWard"));
    Reset("SelfIgnite");
    Direct(Hit(Melee));
    Direct(Hit(Melee, 1.0, false));
    Expect(TEXT("연속 타격 자기 화상 한 번"), CombatStatusRules::GetValue(Unit(0).Statuses, Status_Burning), 1);
    Reset("Mirror", 1);
    Direct(Melee);
    FCombatRoundSkill Two = Magic;
    Add(Two, Status_Poisoned, 3);
    Add(Two, Status_Burning, 5);
    const FCombatRoundSkill Left = Direct(Two);
    Expect(TEXT("첫 상태 반사"), CombatStatusRules::GetValue(Unit(0).Statuses, Status_Poisoned), 3);
    Expect(TEXT("나머지 상태 유지"), Stack(Left, Status_Burning), 5);
    Expect(TEXT("두 번째 직격은 반사 없음"), Stack(Direct(Two), Status_Poisoned), 3);
    Reset("Spore");
    Direct(Melee);
    Test.TestTrue(Label + TEXT("중독되지 않은 적"), Gear(0).CastEffects.IsEmpty());
    Status(1, Status_Poisoned);
    Unit(3).Unit->SetActorLocation(Unit(1).Unit->GetActorLocation() + FVector(300.f, 0.f, 0.f));
    Direct(Melee);
    Direct(Melee);
    Expect(TEXT("3m 경계 한 번 확산"), CombatStatusRules::GetValue(Unit(3).Statuses, Status_Poisoned), Gear(0).Amount("Spore"));
    Reset("MendBolt");
    HP(2, 50.f);
    Direct(Magic);
    Expect(TEXT("보호막까지 막힌 타격"), Unit(2).HP, 50.f);
    HP(1, 99.f);
    Direct(Magic);
    Direct(Magic);
    Expect(TEXT("한 시전 한 번 회복"), Unit(2).HP, 50.f + Gear(0).Amount("MendBolt"));
    Reset("ShieldBefore", 1);
    Hit(Melee);
    Hit(Melee);
    Expect(TEXT("첫 피격만 보호막"), Stats(1)->GetShield(), Gear(1).Amount("ShieldBefore"));
    Reset("Reflect", 1);
    FCombatRoundSkill Attack = Shot;
    Expect(TEXT("비근접 제외"), MitigatePhysicalHit({}, &Gear(1), Unit(1), Attack, 1.0, 0.f, 50.f), 0.f);
    Attack = Melee;
    Expect(TEXT("방어도 0"), MitigatePhysicalHit({}, &Gear(1), Unit(1), Attack, 1.0), 0.f);
    Attack = Melee;
    Attack.Power = 200.f;
    Expect(TEXT("반사 상한"), MitigatePhysicalHit({}, &Gear(1), Unit(1), Attack, 1.0, 0.f, 50.f), Gear(1).Amount("Reflect"));
}

void FCombatPassiveConditionFixture::Team()
{
    using namespace CombatItemPassives;
    using namespace ProjectACombatTags;
    for (const FName Name : {FName("SoloGuard"), FName("SoloArmor"), FName("AllyShield"), FName("StartAid"), FName("Lone")})
    {
        float Paired = 0.f;
        for (const bool bSolo : {false, true})
        {
            Reset(Name);
            Unit(2).bEnemy = bSolo;
            Unit(0).Unit->NaturalArmor = 1.f;
            Round->ApplyOpeningPassives();
            const FState& State = Gear(0);
            Expect(TEXT("단독 시작 피해 경감"), State.NextReduction, bSolo ? State.Amount("SoloGuard") + State.Amount("SoloArmor") : 0.f);
            Expect(TEXT("아군 보호막"), Stats(2)->GetShield(), bSolo ? 0.f : State.Amount("AllyShield") + State.Amount("StartAid"));
            Expect(TEXT("동료가 없을 때 자신 보호"), Stats(0)->GetShield(), bSolo && Name == "StartAid" ? 10.f : 0.f);
            if (Name != "Lone") continue;
            FCombatRoundSkill Attack = Melee;
            Round->MitigateNormalHit(0, Attack, 0.f);
            if (bSolo) Test.TestTrue(Label + TEXT("단독 방어도 증가"), Attack.Power < Paired);
            else Paired = Attack.Power;
        }
    }
    for (const bool bHealer : {false, true})
    {
        Reset("HealerlessWard");
        Round->Skills.Add(Heal);
        Unit(bHealer ? 1 : 2).SkillIds.Add(Heal.SkillId);
        Round->ApplyOpeningPassives();
        Expect(TEXT("적 진영 회복사만 검사"), Stats(0)->GetShield(), bHealer ? 0.f : Gear(0).Amount("HealerlessWard"));
    }
    Reset("Banner");
    Gear(2).Equip(Gear(0).Tags);
    Round->ApplyOpeningPassives();
    Expect(TEXT("중복 장착 시 한 번"), Gear(2).Extra.SpeedBonus, Gear(0).Amount("Banner"));
    Expect(TEXT("상대 진영 제외"), Gear(1).Extra.SpeedBonus, 0.f);
    Reset("BalanceStats");
    Stats(0)->SetStrength(30.f);
    Round->StartAdditionalEquipment(0);
    Expect(TEXT("공격 스킬 없음"), Gear(0).Extra.StatBonus, 0.f);
    Unit(0).SkillIds.Add(Magic.SkillId);
    Round->Skills.Add(Magic);
    Round->StartAdditionalEquipment(0);
    Expect(TEXT("전환량 상한"), Gear(0).Extra.StatBonus, Gear(0).Amount("BalanceStats"));
    Test.TestTrue(Label + TEXT("최고 위력 주문으로 전환"), Gear(0).Extra.BonusStat == Skill_Attack_Magic);
    Reset("Clock");
    FCombatRoundSkill Attack = Melee;
    Attack.CooldownSeconds = 4.f;
    const float Base = Round->GetChargeGauge(0, Attack);
    BeginCast(Gear(0), Unit(0), Heal, 1.0);
    Expect(TEXT("첫 공격 전 지원은 무관"), Round->GetChargeGauge(0, Attack), Base);
    BeginCast(Gear(0), Unit(0), Melee, 2.0);
    Expect(TEXT("홀수 공격 후 1초 단축"), Round->GetChargeGauge(0, Attack), Base * 0.75f);
    BeginCast(Gear(0), Unit(0), Melee, 3.0);
    Expect(TEXT("짝수 공격 후 0.5초 증가"), Round->GetChargeGauge(0, Attack), Base * 1.125f);
    const auto Aura = [&](double Time)
    {
        Round->SimulationTime = Time;
        Round->UpdateEquipmentAuras(0);
    };
    Reset("Release");
    Aura(1.0);
    Round->ActionBlockedUntil[0] = 2.0;
    Aura(1.999);
    Expect(TEXT("제어 중"), Stats(0)->GetShield(), 0.f);
    Aura(2.0);
    Aura(3.0);
    Expect(TEXT("제어 종료 한 번"), Stats(0)->GetShield(), 18.f);
    Reset("Permafrost");
    Status(2, Status_Chilled);
    Aura(1.0);
    Expect(TEXT("아군 냉각 무관"), Gear(0).SpeedScale(1.0), 1.f + Gear(0).BaseSpeed);
    Status(1, Status_Chilled);
    Aura(2.0);
    Round->ClearStatuses(1);
    Aura(2.1);
    Until(0, 4.0);
    Reset("March");
    Gear(0).Distance = 399.f;
    Aura(1.0);
    Expect(TEXT("이동 부족"), Stats(2)->GetShield(), 0.f);
    Gear(0).Distance = 400.f;
    Aura(2.0);
    Expect(TEXT("본인과 동료 보호"), Stats(0)->GetShield() + Stats(2)->GetShield(), 24.f);
    Expect(TEXT("거리 소비"), Gear(0).Distance, 0.f);
    Reset("HoldGround");
    Unit(2).Unit->SetActorLocation(Unit(0).Unit->GetActorLocation() + FVector(300.f, 0.f, 0.f));
    Aura(1.999);
    Expect(TEXT("정지 시간 부족"), Stats(2)->GetShield(), 0.f);
    Aura(2.0);
    Aura(10.0);
    Expect(TEXT("3m 경계 아군, 재이동 전 중복 불가"), Stats(2)->GetShield(), 20.f);
    Expect(TEXT("적은 보호하지 않음"), Stats(1)->GetShield(), 0.f);
    Reset("IgniteDeath");
    Round->SpreadBurnOnDeath(1);
    Expect(TEXT("화상 없이 사망"), Stats(0)->GetShield(), 0.f);
    Status(1, Status_Burning);
    Round->SpreadBurnOnDeath(1);
    Expect(TEXT("같은 사망을 두 번 처리하지 않음"), Stats(0)->GetShield(), 0.f);
    Reset("IgniteDeath");
    Status(1, Status_Burning);
    Round->SpreadBurnOnDeath(1);
    Expect(TEXT("근처 적이 없으면 보호막"), Stats(0)->GetShield(), 8.f);
    for (const FName Name : {FName("Rescue"), FName("PartyHeal")})
    {
        Reset(Name, 3);
        const float Edge = Name == "Rescue" ? 30.f : 25.f;
        HP(1, Edge + 1.f);
        Round->HandleEquipmentImpact(1, 0, Melee, 50.f, 0.f, true);
        Expect(TEXT("동료 HP 경계 이전"), Unit(1).HP + Stats(1)->GetShield(), Edge + 1.f);
        HP(1, Edge);
        Round->HandleEquipmentImpact(1, 0, Melee, Edge + 1.f, 0.f, true);
        Expect(TEXT("동료 위기 발생"), Unit(1).HP + Stats(1)->GetShield(), Edge + 25.f);
    }
    Reset("Sharing", 3);
    HP(3, 1.f);
    float Damage = 20.f;
    Round->ShareEquipmentDamage(1, Unit(0).Unit, Damage);
    Expect(TEXT("분담자가 HP 1이면 제외"), Damage, 20.f);
    HP(3, 4.f);
    Round->ShareEquipmentDamage(1, Unit(0).Unit, Damage);
    Expect(TEXT("HP 1까지 분담"), Damage, 17.f);
    Expect(TEXT("분담 생존"), Stats(3)->GetHP(), 1.f);
    Reset("Pincer");
    Expect(TEXT("협공 동료 없음"), Hit(Melee).Power, 20.f);
    Unit(2).Unit->SetActorLocation(Unit(1).Unit->GetActorLocation() + FVector(PincerRangeCm, 0.f, 0.f));
    Expect(TEXT("협공 원거리 제외"), Hit(Shot).Power, 20.f);
    Expect(TEXT("협공 범위 경계"), Hit(Melee).Power, 20.f + Gear(0).Amount("Pincer"));
    Expect(TEXT("협공 두 번째 타격 제외"), Hit(Melee, 1.0, false).Power, 20.f);
}

void FCombatPassiveConditionFixture::Support()
{
    using namespace CombatItemPassives;
    using namespace ProjectACombatTags;
    Reset("HealBonus");
    Expect(TEXT("착용자는 받는 회복 무관"), AdjustHealing(Gear(2), Gear(0), Unit(0), 10.f, 1.0), 10.f);
    Expect(TEXT("시전자로 회복량 가산"), AdjustHealing(Gear(0), Gear(2), Unit(2), 10.f, 1.0), 14.f);
    for (const FName Name : {FName("HealShield"), FName("Overflow")})
    {
        Reset(Name, 2);
        const auto Record = [&](float Healed, float Excess) { Round->HandleEquipmentHealing(Unit(0).UnitId, Heal.SkillId, Healed, Excess, 2); };
        Record(Name == "Overflow" ? 20.f : 0.f, Name == "Overflow" ? 0.f : 20.f);
        Expect(TEXT("실제 회복·초과 회복 구분"), Stats(2)->GetShield(), 0.f);
        Record(100.f, 100.f);
        Record(100.f, 100.f);
        Expect(TEXT("전환량 상한"), Stats(2)->GetShield(), Gear(2).Amount(Name));
    }
    for (const bool bExpired : {false, true})
    {
        Reset("StoreHealing");
        Gear(0).HealingSpell = Heal.SkillId;
        Round->HandleEquipmentHealing(Unit(0).UnitId, NAME_None, 20.f, 0.f, 2);
        Expect(TEXT("패시브 회복 제외"), Gear(0).StoredHealing, 0.f);
        Round->HandleEquipmentHealing(Unit(0).UnitId, Heal.SkillId, 20.f, 0.f, 2);
        const double Time = bExpired ? 8.0 : 7.999;
        BeginCast(Gear(0), Unit(0), Magic, Time);
        Expect(TEXT("저장 회복 만료 경계"), Hit(Magic, Time).Power, bExpired ? 20.f : 30.f);
        Expect(TEXT("보관량 재사용 없음"), Hit(Magic, Time).Power, 20.f);
    }
    Reset("StoreMagic");
    Round->HandleShieldAbsorbed(1000.f, 0);
    Expect(TEXT("물리 공격에 미사용"), Hit(Melee).Power, 20.f);
    Expect(TEXT("저장량 상한"), Hit(Magic).Power, 20.f + Gear(0).Amount("StoreMagic"));
    Expect(TEXT("한 번만 사용"), Hit(Magic).Power, 20.f);
    Reset("Alms");
    Round->RememberEquipmentHit(0, 2, Heal, 91.f, false);
    Expect(TEXT("실회복 9"), Gear(0).SpellCost(Magic), 3);
    Round->RememberEquipmentHit(0, 2, Heal, 99.f, false);
    Expect(TEXT("누적 실회복 10"), Gear(0).SpellCost(Magic), 1);
    Reset("Verdure");
    Expect(TEXT("일반 주문"), Gear(0).SpellCost(Magic), 3);
    Expect(TEXT("맹독 주문"), Gear(0).SpellCost(WithActive(Magic, TEXT("Skill.Active.Toxin"))), 2);
    Reset("Cleanse");
    Status(2, Status_Burning, 3);
    Status(2, Status_Poisoned, 4);
    Round->HandleEquipmentImpact(2, 0, Heal, 100.f, 0.f, false);
    Expect(TEXT("최대 수치 상태만 정화"), CombatStatusRules::GetValue(Unit(2).Statuses, Status_Burning), 3);
    Expect(TEXT("최대 수치 상태 제거"), CombatStatusRules::GetValue(Unit(2).Statuses, Status_Poisoned), 0);
    Expect(TEXT("정화 시 보조 보호막 제외"), Stats(2)->GetShield(), 0.f);
    Reset("Hymn");
    Round->HandleEquipmentImpact(2, 0, Heal, 100.f, 0.f, false);
    Expect(TEXT("다른 회복 주문 제외"), Hit(Magic).Power, 20.f);
    FCombatRoundSkill Cure = WithActive(Heal, TEXT("Skill.Active.Heal"));
    Round->HandleEquipmentImpact(2, 0, Cure, 100.f, 0.f, false);
    Expect(TEXT("다음 마력탄 강화"), Hit(Magic).Power, 20.f + Gear(0).Amount("Hymn"));
    Expect(TEXT("단일 강화"), Hit(Magic).Power, 20.f);
    Reset("Gate");
    HP(0, 50.f);
    HP(2, 50.f);
    FCombatRoundSkill Cover = WithActive(Heal, TEXT("Skill.Active.Cover"));
    Round->HandleEquipmentImpact(0, 0, Cover, 50.f, 0.f, false);
    Expect(TEXT("자기 엄호 제외"), Unit(0).HP, 50.f);
    Round->HandleEquipmentImpact(2, 0, Cover, 50.f, 0.f, false);
    Expect(TEXT("동료와 함께 회복"), Unit(0).HP + Unit(2).HP, 100.f + 2.f * Gear(0).Amount("Gate"));
    Reset("SpringShare");
    HP(0, 50.f);
    HP(2, 40.f);
    const FCombatRoundSkill Relay = WithActive(Heal, TEXT("Skill.Active.RelayHeal"));
    Round->ApplyHit(Unit(0).Unit, Unit(2).Unit, Relay);
    Expect(TEXT("이어받을 아군 거리 초과"), Stats(0)->GetShield(), 0.f);
    Unit(2).Unit->SetActorLocation(Unit(0).Unit->GetActorLocation() + FVector(400.f, 0.f, 0.f));
    Round->ApplyHit(Unit(0).Unit, Unit(2).Unit, Relay);
    Expect(TEXT("4m 경계 연계 대상 보호막"), Stats(0)->GetShield(), Gear(0).Amount("SpringShare"));
    FCombatRoundSkill Shield;
    Shield.EffectTags.AddTag(Skill_Effect_Shield);
    Shield = WithActive(Shield, TEXT("Skill.Active.Aegis"));
    for (const FName Name : {FName("Bastion"), FName("Mend")})
    {
        Reset(Name);
        HP(2, 50.f);
        Round->HandleEquipmentImpact(2, 0, Shield, 50.f, 0.f, false);
        Stats(2)->SetShield(1.f);
        Round->HandleEquipmentImpact(2, 1, Melee, 50.f, 10.f, true);
        Expect(TEXT("아군 보호막 잔여"), Unit(2).HP, 50.f);
        Stats(2)->SetShield(0.f);
        Round->HandleEquipmentImpact(2, 1, Melee, 50.f, 1.f, true);
        Expect(TEXT("아군 보호막 소진"), Unit(2).HP, 50.f + Gear(0).Amount(Name));
    }
    Reset("Grip");
    Expect(TEXT("방패 없이 시전"), SupportBonus(Gear(0), Shield, true), 0.f);
    Gear(0).Extra.ShieldActives.AddTag(FGameplayTag::RequestGameplayTag(Shield.SkillId));
    Expect(TEXT("방패로 동료 보호"), SupportBonus(Gear(0), Shield, false), 0.f);
    Expect(TEXT("방패로 자신 보호"), SupportBonus(Gear(0), Shield, true), Gear(0).Amount("Grip"));
    Reset("BlessedTwin");
    const FCombatRoundSkill Twin = WithActive(Melee, TEXT("Skill.Active.Twin"));
    Grant(Unit(0), 5.f);
    Round->BeginShieldLinkCast(0, Twin);
    Test.TestTrue(Label + TEXT("자기 보호막 제외"), Gear(0).ShieldLinks.Boosts.IsEmpty());
    Grant(Unit(0), 5.f, false, Unit(2).Unit);
    Round->BeginShieldLinkCast(0, Melee);
    Test.TestTrue(Label + TEXT("일반 공격 제외"), Gear(0).ShieldLinks.Boosts.IsEmpty());
    Round->BeginShieldLinkCast(0, Twin);
    Expect(TEXT("다음 이중타격 강화"), Gear(0).ShieldLinks.Boosts.Num(), 1);
    Round->BeginShieldLinkCast(0, Twin);
    Expect(TEXT("다시 강화 없음"), Gear(0).ShieldLinks.Boosts.Num(), 0);
    Reset("GuardianGloves");
    Grant(Unit(2), 25.f, false, Unit(0).Unit);
    Round->ApplyHit(Unit(1).Unit, Unit(2).Unit, Melee);
    Round->BeginShieldLinkCast(0, Melee);
    Expect(TEXT("잔여 보호막은 대기"), Gear(0).ShieldLinks.Boosts.Num(), 0);
    Round->ApplyHit(Unit(1).Unit, Unit(2).Unit, Melee);
    Round->BeginShieldLinkCast(0, Heal);
    Expect(TEXT("지원 시전은 대기"), Gear(0).ShieldLinks.Boosts.Num(), 0);
    Round->BeginShieldLinkCast(0, Melee);
    Expect(TEXT("소진 후 첫 공격"), Gear(0).ShieldLinks.Boosts.Num(), 1);
    Round->BeginShieldLinkCast(0, Melee);
    Expect(TEXT("새 공격 중복 없음"), Gear(0).ShieldLinks.Boosts.Num(), 0);
}

void FCombatPassiveConditionFixture::SpecialHits()
{
    using namespace CombatItemPassives;
    using namespace ProjectACombatTags;
    const auto Strike = [&]()
    {
        BeginCast(Gear(0), Unit(0), Melee, Round->SimulationTime);
        Round->ApplyHit(Unit(0).Unit, Unit(1).Unit, Melee);
    };
    for (const FName Name : {FName("ShockShield"), FName("ShockHaste"), FName("Conduct"), FName("FocusedShock"), FName("EchoShock")})
    {
        Reset(Name);
        Strike();
        Expect(TEXT("감전이 없으면 일반 피해만"), Unit(1).HP, 80.f);
        Expect(TEXT("방전 전 보호막·다음 공격 보너스 없음"), Stats(0)->GetShield() + Gear(0).NextDamage, 0.f);
        HP(1, 100.f);
        Unit(3).Unit->SetActorLocation(Unit(1).Unit->GetActorLocation() + FVector(Name == "Conduct" ? 150.f : 100.f, 0.f, 0.f));
        FCombatRoundSkill Shock;
        Add(Shock, Status_Shocked, 8);
        Round->ApplyStatusesFromHit(1, Shock, 0);
        Strike();
        const float Damage = Name == "FocusedShock" ? 14.f : (Name == "EchoShock" ? 12.8f : 8.f);
        Expect(TEXT("주 대상 방전"), Unit(1).HP, 80.f - Damage);
        Expect(TEXT("주변 대상 방전"), Unit(3).HP, Name == "FocusedShock" ? 100.f : 100.f - Damage);
        Expect(TEXT("감전 소진"), CombatStatusRules::GetValue(Unit(1).Statuses, Status_Shocked), 0);
        Expect(TEXT("방전 보호막"), Stats(0)->GetShield(), Gear(0).Amount("ShockShield"));
        Expect(TEXT("다음 공격 가산"), Gear(0).NextDamage, Gear(0).Amount("ShockHaste"));
        if (Name == "ShockHaste") Until(0, 4.0);
    }
    Reset("Splash");
    Strike();
    Expect(TEXT("다른 적이 멀면 주 대상 온전한 피해"), Unit(1).HP, 80.f);
    Unit(3).Unit->SetActorLocation(Unit(1).Unit->GetActorLocation() + FVector(300.f, 0.f, 0.f));
    Strike();
    Expect(TEXT("3m 경계 주 대상 피해 조정"), Unit(1).HP, 63.f);
    Expect(TEXT("두 번째 적 피해"), Unit(3).HP, 91.f);
    Reset("PaperBird");
    Strike();
    Expect(TEXT("탄약 없는 공격 제외"), Unit(1).HP, 80.f);
    BeginCast(Gear(0), Unit(0), Shot, 1.0);
    Round->ApplyHit(Unit(0).Unit, Unit(1).Unit, Shot);
    Expect(TEXT("사거리 내 다른 적 없음"), Unit(1).HP, 60.f - PaperBirdSoloDamage);
    for (const FName Name : {FName("BloodDrink"), FName("Sip")})
    {
        Reset(Name);
        HP(0, 50.f);
        HP(1, 50.f);
        FCombatRoundSkill Blow = Melee;
        Blow.DamageWeaponSlot = URunEquipmentCatalog::GetWeaponSlot(1);
        Impact(Blow, 100.f);
        Expect(TEXT("다른 손 타격 제외"), Unit(0).HP, 50.f);
        Blow.DamageWeaponSlot = URunEquipmentCatalog::GetWeaponSlot(0);
        Impact(Blow, 50.f);
        Expect(TEXT("보호막 피해 제외"), Unit(0).HP, 50.f);
        Impact(Blow, 100.f);
        Impact(Blow, 100.f);
        Expect(TEXT("시전당 흡혈 상한"), Unit(0).HP, Name == "Sip" ? 58.f : 65.f);
    }
    Reset("CrossGuard");
    const FCombatRoundSkill Twin = WithActive(Melee, TEXT("Skill.Active.Twin"));
    Gear(0).Contacts.Add(Unit(1).UnitId, 1);
    Gear(0).Contacts.Add(Unit(3).UnitId, 1);
    Impact(Twin, 100.f);
    Expect(TEXT("두 적에게 한 번씩"), Stats(0)->GetShield(), 0.f);
    Gear(0).Contacts.Add(Unit(1).UnitId, 2);
    Impact(Twin, 100.f);
    Impact(Twin, 100.f);
    Expect(TEXT("같은 적 두 타에만 한 번"), Stats(0)->GetShield(), Gear(0).Amount("CrossGuard"));
    Reset("Scrap");
    for (int32 Count = 1; Count <= 3; ++Count)
    {
        BeginCast(Gear(0), Unit(0), Shot, Count);
        Impact(Shot, 100.f);
        Impact(Shot, 100.f);
        Expect(TEXT("화살 적중 시전 수만 누적"), Stats(0)->GetShield(), Count == 3 ? Gear(0).Amount("Scrap") : 0.f);
    }
    Reset("ArrowBonus");
    TMap<int32, CombatSkillVariants::FState> States;
    const auto Arrow = [&](FCombatRoundSkill Skill, bool bFirst)
    {
        Skill.Variant.UnitId = Unit(0).UnitId;
        Skill.Variant.Modifiers = Gear(0).Tags;
        States.FindOrAdd(Unit(0).UnitId).bFirstHit = bFirst;
        CombatSkillVariants::BeforeHit(States, Round->View, Unit(0).UnitId, 1, Skill, 1.0);
        return Skill.Power;
    };
    Expect(TEXT("탄약 소모 없음"), Arrow(Magic, true), 20.f);
    Expect(TEXT("첫 화살 적중"), Arrow(Shot, true), 22.f);
    Expect(TEXT("후속 화살 적중"), Arrow(Shot, false), 20.f);
    Reset("StripWard");
    Hit(Melee);
    Stats(1)->SetShield(30.f);
    Hit(Melee);
    Hit(Melee, 4.999);
    Expect(TEXT("보호막 없을 때 기회 보존, 재사용 직전"), Stats(1)->GetShield(), 18.f);
    Hit(Melee, 5.0);
    Expect(TEXT("재사용 경계"), Stats(1)->GetShield(), 6.f);
    const FCombatRoundSkill Bash = WithActive(Melee, TEXT("Skill.Power.Shield"));
    for (const FName Name : {FName("ShieldSmith"), FName("ShieldStrike")})
    {
        Reset(Name);
        Expect(TEXT("일반 근접"), Hit(Melee).Power, 20.f);
        Expect(TEXT("보호막 없음"), Hit(Bash).Power, 20.f + Gear(0).Amount("ShieldSmith"));
        Stats(0)->SetShield(1.f);
        Expect(TEXT("보호막이 있는 방패 공격"), Hit(Bash).Power, (20.f + Gear(0).Amount("ShieldSmith")) * (1.f + Gear(0).Amount("ShieldStrike")));
    }
    Reset("PackHunt");
    Round->RememberEquipmentHit(0, 1, Melee, 100.f, true);
    Expect(TEXT("같은 시전"), Hit(Melee).Power, 20.f);
    Round->RememberEquipmentHit(2, 1, Melee, 100.f, true);
    Expect(TEXT("아군 직격 후 5초 경계"), Hit(Melee, 6.0).Power, 20.f + Gear(0).Amount("PackHunt"));
    Expect(TEXT("아군 직격 후 5초 초과"), Hit(Melee, 6.001).Power, 20.f);
    Reset("AnvilShock");
    const FCombatRoundSkill Heavy = WithActive(Melee, TEXT("Skill.Active.Duel"));
    Unit(3).Unit->SetActorLocation(Unit(1).Unit->GetActorLocation() + FVector(150.f, 0.f, 0.f));
    Gear(0).Contacts.Add(Unit(1).UnitId, 1);
    Round->RememberEquipmentHit(0, 1, Heavy, 100.f, true);
    Gear(0).Contacts.Add(Unit(3).UnitId, 1);
    Round->FinishAdditionalEquipment(0, Heavy);
    Expect(TEXT("강타 자체에 둘이 맞으면 추가타 없음"), Unit(3).HP, 100.f);
    Gear(0).Contacts.Remove(Unit(3).UnitId);
    Round->FinishAdditionalEquipment(0, Heavy);
    Expect(TEXT("강타 단일 대상의 뒤쪽 적"), Unit(3).HP, 100.f - Heavy.Power * Gear(0).Amount("AnvilShock"));
}

void FCombatPassiveConditionFixture::MovementMemory()
{
    using namespace CombatItemPassives;
    const FVector Start = Round->Actions[0].OriginalLocation;
    const auto Remember = [&]()
    {
        Gear(0).Contacts.Add(Unit(1).UnitId, 1);
        Round->RememberEquipmentHit(0, 1, Melee, 100.f, true);
    };
    for (const bool bExpired : {false, true})
    {
        Reset("Distance");
        Remember();
        Round->SimulationTime = bExpired ? 4.001 : 4.0;
        Round->TrackEquipmentMovement(0, Start, Start - FVector(200.f, 0.f, 0.f));
        Expect(TEXT("이격 2m와 4초 경계"), Hit(Shot, 5.0).Power, bExpired ? 20.f : 25.f);
        Expect(TEXT("재적용 없음"), Hit(Shot, 5.0).Power, 20.f);
    }
    Reset("SideStrike");
    Remember();
    const FVector Side = Start + FVector(0.f, 149.f, 0.f);
    Round->TrackEquipmentMovement(0, Start, Side);
    Expect(TEXT("측면 이동 부족"), Hit(Melee).Power, 20.f);
    Round->TrackEquipmentMovement(0, Side, Side + FVector(0.f, 1.f, 0.f));
    Expect(TEXT("원거리 공격 제외"), Hit(Shot).Power, 20.f);
    Expect(TEXT("측면 이동 1.5m"), Hit(Melee).Power, 20.f + Gear(0).Amount("SideStrike"));
    Expect(TEXT("추가타 중복 없음"), Hit(Melee).Power, 20.f);
    const auto Walk = [&](double Time)
    {
        Round->SimulationTime = Time;
        const FVector Before = Unit(1).Unit->GetActorLocation();
        Round->MoveUnitToward(1, Before + FVector(0.f, 300.f, 0.f), 100.f, 0.5f);
        return static_cast<float>(FVector::Dist2D(Before, Unit(1).Unit->GetActorLocation()));
    };
    Reset("Homecoming");
    SlowOnReturn(Gear(0), Gear(1), 1.0);
    Expect(TEXT("귀환 감속 유효"), Walk(3.999), 37.5f);
    Expect(TEXT("귀환 3초 감속 종료"), Walk(4.0), 50.f);
    Reset("Web");
    Unit(1).Unit->AddActorWorldOffset(FVector(-1.f, 0.f, 0.f));
    Remember();
    Expect(TEXT("3m 미만 제외"), Gear(1).Extra.SlowFraction, 0.f);
    Unit(1).Unit->AddActorWorldOffset(FVector(1.f, 0.f, 0.f));
    Remember();
    Expect(TEXT("3m 경계 유효"), Walk(1.999), 30.f);
    Expect(TEXT("2초 감속 종료"), Walk(2.0), 50.f);
}

void FCombatPassiveConditionFixture::StatusTimers()
{
    using namespace CombatItemPassives;
    using namespace ProjectACombatTags;
    const auto Apply = [&](FGameplayTag Tag, int32 Amount, double Time)
    {
        Round->SimulationTime = Time;
        FCombatRoundSkill Carrier;
        Add(Carrier, Tag, Amount);
        Round->ApplyStatusesFromHit(1, Carrier, 0);
    };
    const auto Pulse = [&](FGameplayTag Tag, double Time)
    {
        Round->SimulationTime = Time;
        Round->ApplyRoundEndStatuses();
        return CombatStatusRules::GetValue(Unit(1).Statuses, Tag);
    };
    Reset("PoisonHold");
    Apply(Status_Poisoned, 4, 0.0);
    Expect(TEXT("중독 유지 종료 직전"), Pulse(Status_Poisoned, 2.999), 4);
    Expect(TEXT("중독 유지 종료"), Pulse(Status_Poisoned, 3.0), 3);
    Apply(Status_Poisoned, 1, 5.999);
    Expect(TEXT("재사용 직전 연장 금지"), Pulse(Status_Poisoned, 6.0), 3);
    Apply(Status_Poisoned, 1, 6.0);
    Expect(TEXT("재사용 경계 다시 유지"), Pulse(Status_Poisoned, 7.0), 4);
    Reset("BurnShield", 1);
    Round->ApplyStatusDamage(1, Unit(0).Unit, Status_Poisoned, 1.f);
    Expect(TEXT("중독 피해 제외"), Stats(1)->GetShield(), 0.f);
    Round->ApplyStatusDamage(1, Unit(0).Unit, Status_Burning, 1.f);
    Expect(TEXT("화상 피해 보호막"), Stats(1)->GetShield(), 8.f);
    Reset("Kindle");
    Apply(Status_Burning, 4, 0.0);
    Expect(TEXT("첫 피해 후 화상 하한"), Pulse(Status_Burning, 1.0), 3);
    Expect(TEXT("화상 피해 증가"), Unit(1).HP, 95.f);
    Test.TestTrue(Label + TEXT("다음 피해 하한 해제"), Pulse(Status_Burning, 2.0) < 3);
    Reset("Kindle", 1);
    Expect(TEXT("냉각 전"), Hit(Melee).Power, 20.f);
    Status(1, Status_Chilled);
    Expect(TEXT("냉각 중 취약"), Hit(Melee).Power, 24.f);
    Reset("SustainBleed");
    HP(0, 50.f);
    Status(1, Status_Bleeding);
    Test.TestFalse(Label + TEXT("다른 시전자의 출혈"), Round->TriggerCastPassives(1, Melee));
    FCombatRoundSkill Wound = Melee;
    Add(Wound, Status_Bleeding, 2);
    Round->RememberEquipmentHit(0, 1, Wound, 100.f, true);
    Test.TestFalse(Label + TEXT("적 지원 행동"), Round->TriggerCastPassives(1, Heal));
    Test.TestTrue(Label + TEXT("내가 출혈을 준 적 공격"), Round->TriggerCastPassives(1, Melee));
    Test.TestFalse(Label + TEXT("같은 적 재사용 중"), Round->TriggerCastPassives(1, Melee));
    Expect(TEXT("회복 한 번"), Unit(0).HP, 50.f + Gear(0).Amount("SustainBleed"));
    Reset("ChillExtension");
    Apply(Status_Chilled, 1, 0.0);
    Apply(Status_Chilled, 1, 0.1);
    Apply(Status_Chilled, 1, 0.2);
    const double Base = Round->StatusTuning.ChillSeconds;
    const auto Cold = [&](double Time)
    {
        Round->SimulationTime = Time;
        Round->UpdateChill(1);
        return CombatStatusRules::GetValue(Unit(1).Statuses, Status_Chilled);
    };
    Expect(TEXT("첫 냉각과 세 번째는 기본 시간"), Cold(Base + 0.3), 1);
    Expect(TEXT("두 번째만 0.5초 연장"), Cold(Base + 0.599), 1);
    Expect(TEXT("냉각 연장 종료"), Cold(Base + 0.601), 0);
}

void FCombatPassiveConditionFixture::Equipment()
{
    using namespace CombatItemPassives;
    Reset("TreasureBlade");
    FRunEquipmentVisual Sword;
    Sword.SlotTag = URunEquipmentCatalog::GetWeaponSlot(0);
    Sword.ItemTags = Gear(0).Tags;
    Sword.WeaponDamage = 12.f;
    for (const int32 Gold : {0, 4, 5, 9, 10})
    {
        Sword.OpeningGold = Gold;
        float Power = 0.f;
        Test.TestTrue(Label + TEXT("착용 무기 판정"), EquipmentCombatRules::ResolveDamage({Sword}, Sword.SlotTag, Power));
        Expect(TEXT("시작 골드 경계"), Power, 12.f + Gold / 5);
    }
    Sword.ItemTags.RemoveTag(RunItemPassives::Effect("TreasureBlade"));
    Expect(TEXT("다른 무기 골드 무관"), EquipmentCombatRules::LessonPower({Sword}), 12.f);
    Reset("SpendShield");
    Expect(TEXT("보호막 없음"), Hit(Melee).Power, 20.f);
    Stats(0)->SetShield(20.f);
    Expect(TEXT("원거리 소모 없음"), Hit(Shot).Power, 20.f);
    Expect(TEXT("첫 근접 소모 상한"), Hit(Melee).Power, 50.f);
    Expect(TEXT("잔여 보호막"), Stats(0)->GetShield(), 5.f);
    Expect(TEXT("재사용 직전"), Hit(Melee, 3.999).Power, 20.f);
    Expect(TEXT("재사용 시 남은 만큼 소모"), Hit(Melee, 4.0).Power, 30.f);

    // Resolve the actual equipment slots and visuals before running the opening passives.
    // 실제 장비 슬롯과 착용 정보를 구성한 뒤 전투 시작 효과를 실행합니다.
    FRunWeaponSkillRulesState Rules;
    FRandomStream Random(127);
    FText Error;
    auto* Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/ROG_Modular_Armor/Characters/UE5_Mannequins/Quinn/SK_Quinn.SK_Quinn"));
    if (!Test.TestNotNull(TEXT("장비 착용자 메시"), Body) || !Test.TestTrue(TEXT("장비 생성 규칙"), GetDefault<URunWeaponSkillRulesDataAsset>()->BuildState(Rules, Error))) return;
    Unit(0).Unit->GetMesh()->SetSkeletalMeshAsset(Body);
    const auto Wear = [&](const FRunItemDefinition& Base, TArray<FRunEquipmentVisual>& Visuals)
    {
        FRunPartyMember Member;
        Member.bCreated = true;
        Member.bHasSkillLoadout = true;
        Member.CharacterId = FGuid::NewGuid();
        Member.Appearance.BodyId = TEXT("Female");
        FRunItemDefinition Item;
        if (!RunWeaponSkillRules::Generate(Base, Rules, Random, Item, Error)) return false;
        FRunEquipmentCommand Command;
        Command.CharacterId = Member.CharacterId;
        Command.ExpectedRevision = Member.Equipment.Revision;
        Command.ItemIndex = Member.Items.Add(MoveTemp(Item));
        Command.TargetSlot = RunEquipmentRules::FindQuickEquipSlot(Member, Command.ItemIndex, Error);
        return Command.TargetSlot.IsValid() && RunEquipmentRules::Apply(Member, Command, Error)
            && RunEquipmentRules::BuildVisuals(Member, Visuals, Error)
            && Unit(0).Unit->CharacterEquipment->SetEquipment(true, Visuals);
    };
    const TArray<FName> Opening = {"StartWard", "StartBulwark", "Regenerate", "BreakPower", "SpendShield", "Lining", "Regalia", "FirstCharge", "LifeShield", "RuneArmor"};
    for (const FName Name : Opening)
    {
        Reset(Name);
        const FCase* Row = Cases.Find(Name);
        if (!Row) continue;
        TArray<FRunEquipmentVisual> Visuals;
        if (!Wear(*Row->Item, Visuals))
        {
            Test.AddError(Label + TEXT("착용 불가 ") + Error.ToString());
            continue;
        }
        Gear(0) = FState();
        Start(Gear(0), Unit(0));
        Test.TestTrue(Label + TEXT("착용 태그 적용"), Gear(0).Has(Name));
        const bool bWard = Name != "FirstCharge" && Name != "RuneArmor";
        const float Amount = Name == "LifeShield" ? 15.f : Row->Rule->Amount;
        Expect(TEXT("시작 보호막"), Stats(0)->GetShield(), bWard ? Amount : 0.f);
        Expect(TEXT("시작 충전량"), Gear(0).ChargeCredit, Name == "FirstCharge" ? Amount : 0.f);
        if (Name == "RuneArmor" && !Visuals.IsEmpty())
        {
            for (const float Armor : {5.f, 6.f, 60.f})
            {
                Visuals[0].Armor = Armor;
                Test.TestTrue(Label + TEXT("방어도 경계 구성"), Unit(0).Unit->CharacterEquipment->SetEquipment(true, Visuals));
                Gear(0) = FState();
                Start(Gear(0), Unit(0));
                Expect(TEXT("방어도 6당 힘 1과 상한"), Gear(0).Extra.GainedStrength, FMath::Min(Amount, FMath::FloorToFloat(Armor / 6.f)));
            }
        }
        Test.TestTrue(Label + TEXT("해제"), Unit(0).Unit->CharacterEquipment->SetEquipment(false, {}));
        Gear(0) = FState();
        Stats(0)->SetShield(0.f);
        Start(Gear(0), Unit(0));
        Test.TestFalse(Label + TEXT("벗은 효과 비활성"), Gear(0).Has(Name));
        Expect(TEXT("벗은 뒤 시작 보너스 없음"), Stats(0)->GetShield() + Gear(0).ChargeCredit + Gear(0).Extra.GainedStrength, 0.f);
    }

    // Use a single actual death as the transition for the four direct-kill rules.
    // 살아 있는 대상과 실제 사망한 대상의 결과를 네 가지 직접 처치 효과에서 비교합니다.
    const TArray<FName> Kills = {"KillHeal", "Harvest", "KillPower", "KillGuard"};
    for (const FName Name : Kills)
    {
        Reset(Name);
        HP(0, 50.f);
        Impact(Melee, 100.f);
        Test.TestTrue(Label + TEXT("생존 대상은 처치 기회 유지"), !Gear(0).bKilled && Gear(0).Cooldowns.IsEmpty());
        Expect(TEXT("처치 보상 없음"), Unit(0).HP + Gear(0).NextReduction, 50.f);
    }
    HP(1, 0.f);
    Unit(1).Unit->Die(Unit(0).Unit);
    for (const FName Name : Kills)
    {
        Reset(Name);
        HP(0, 50.f);
        HP(1, 0.f);
        Impact(Melee, 20.f);
        Test.TestTrue(Label + TEXT("직접 처치 인정"), Gear(0).bKilled);
        Expect(TEXT("처치 회복"), Unit(0).HP, 50.f + Gear(0).Amount("KillHeal") + Gear(0).Amount("Harvest"));
        Expect(TEXT("처치 후 경감"), Gear(0).NextReduction, Name == "KillGuard" ? 15.f : 0.f);
        if (Name != "KillPower") continue;
        FState Expired = Gear(0);
        const auto Attack = [&](FState& State, double Time)
        {
            FCombatRoundSkill Strike = Melee;
            State.Contacts.Reset();
            AdjustHit(State, Gear(3), Unit(0), Unit(3), Strike, Time, true);
            return Strike.Power;
        };
        Expect(TEXT("처치 후 5초 이내"), Attack(Gear(0), 5.999), 28.f);
        Expect(TEXT("추가 공격 중복 없음"), Attack(Gear(0), 5.999), 20.f);
        Expect(TEXT("5초 경과 시 미사용 효과 만료"), Attack(Expired, 6.0), 20.f);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatPassiveConditionTest, "ProjectA.Combat.Equipment.PassiveConditions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatPassiveConditionTest::RunTest(const FString& Parameters)
{
    FCombatPassiveConditionFixture Fixture(*this);
    if (!Fixture.Init()) return false;
    Fixture.AllRules();
    Fixture.Impacts();
    Fixture.Debuffs();
    Fixture.Timers();
    Fixture.Casts();
    Fixture.Reactions();
    Fixture.Team();
    Fixture.Support();
    Fixture.SpecialHits();
    Fixture.MovementMemory();
    Fixture.StatusTimers();
    Fixture.Equipment();
    for (const auto& Pair : Fixture.Cases)
    {
        if (!Fixture.Checked.Contains(Pair.Key)) AddError(Pair.Value.Item->ItemId.ToString() + TEXT(" 장비별 조건 시험 누락 ") + Pair.Key.ToString());
    }
    AddInfo(FString::Printf(TEXT("장비 패시브 %d종 중 %d종의 발동 조건·경계 확인"), Fixture.Cases.Num(), Fixture.Checked.Num()));
    Fixture.Cleanup();
    return !HasAnyErrors();
}

#endif
