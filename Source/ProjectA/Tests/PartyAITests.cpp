#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "Combat/CombatManager.h"
#include "Combat/Commands/CombatActionAuthority.h"
#include "Combat/Round/CombatAIPlanning.h"
#include "Combat/Round/CombatPlanValidator.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Combat/Round/CombatStatusSettings.h"
#include "Controller/PartyPlayerController.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Tests/ProjectATestWorld.h"
#include "GAS/Ability/GA_DefaultAttack.h"
#include "GAS/Attribute/AS_Unit.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunItemAiRules.h"
#include "Game/Run/RunWeaponActives.h"
#include "GAS/CombatGameplayTags.h"
#include "Grid/Combat/CombatGridManager.h"
#include "Grid/Combat/CombatGridTile.h"
#include "Unit/PlayerUnit.h"

namespace PartyAITests
{
    struct FFixture
    {
        ProjectATests::FTestWorld World;
        ACombatManager* Combat = nullptr;
        ACombatGridManager* Grid = nullptr;
        APlayerUnit* First = nullptr;
        APlayerUnit* Second = nullptr;
        AUnitBase* Enemy = nullptr;
        ACombatGridTile* FirstTile = nullptr;
        ACombatGridTile* EnemyTile = nullptr;
        ACombatGridTile* MoveTile = nullptr;
        APartyPlayerController* Host = nullptr;
        APartyPlayerController* Guest = nullptr;
        USkillDefinitionDataAsset* Skill = nullptr;
        FRunIdentityData Identity;
        TArray<FRunPartyMember> Party;
        TMap<int32, TObjectPtr<AUnitBase>> PartyActors;
        FText Error;

        FFixture()
        {
            World = ProjectATests::CreateWorld(ProjectATests::EWorldAI::Enabled);
            Combat = World->SpawnActor<ACombatManager>();
            Grid = World->SpawnActor<ACombatGridManager>();
            Combat->SetCombatGrid(Grid);
        }

        ~FFixture()
        {
            Combat->ResetCombat();
        }

        ACombatGridTile* AddTile(FIntPoint Coord, ETileTerritory Territory)
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            ACombatGridTile* Tile = World->SpawnActor<ACombatGridTile>(FVector(Coord.X * 200.0f, Coord.Y * 200.0f, 0.0f), FRotator::ZeroRotator, Params);
            Tile->InitializeGridTile(Grid, Coord, Territory);
            return Tile;
        }

        template <typename T>
        T* AddUnit(ACombatGridTile* Tile, ETeam Team)
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            T* Unit = World->SpawnActor<T>(Tile->GetActorLocation() + FVector(0.0f, 0.0f, 100.0f), FRotator::ZeroRotator, Params);
            Unit->SetTeam(Team);
            Unit->SetCurrentTile(Tile);
            UAbilitySystemComponent* ASC = Unit->GetAbilitySystemComponent();
            ASC->InitAbilityActorInfo(Unit, Unit);
            ASC->AddAttributeSetSubobject(Unit->GetAttributeSet());
            Unit->GetAttributeSet()->InitMaxHP(100.0f);
            Unit->GetAttributeSet()->InitHP(100.0f);
            return Unit;
        }

        APartyPlayerController* AddController(bool bLocal)
        {
            APartyPlayerController* Controller = World->SpawnActor<APartyPlayerController>();
            World->AddController(Controller);
            if (bLocal) Controller->SetAsLocalPlayerController();
            Controller->SetCombatContext(Combat, true);
            return Controller;
        }

        bool Initialize(ERunAIConsent Consent = ERunAIConsent::Unknown)
        {
            FirstTile = AddTile(FIntPoint(0, 0), ETileTerritory::Player);
            First = AddUnit<APlayerUnit>(FirstTile, ETeam::Player);
            Second = AddUnit<APlayerUnit>(AddTile(FIntPoint(2, 0), ETileTerritory::Player), ETeam::Player);
            EnemyTile = AddTile(FIntPoint(0, 3), ETileTerritory::Enemy);
            Enemy = AddUnit<AUnitBase>(EnemyTile, ETeam::Enemy);
            MoveTile = AddTile(FIntPoint(0, 1), ETileTerritory::Player);
            Skill = NewObject<USkillDefinitionDataAsset>(First);
            Skill->AbilityClass = UGA_DefaultAttack::StaticClass();
            Skill->TargetRule = ESkillTargetRule::EnemyUnit;
            Skill->MPCost = 1;
            if (!First->ConfigureProfession(100.0f, 4, { Skill })) return false;
            Host = AddController(true);
            Guest = AddController(false);
            Identity.Origin = ERunIdentityOrigin::AccountProvider;
            Identity.RunId = FGuid::NewGuid();
            Identity.HostEpoch = 1;
            for (int32 Index = 0; Index < 2; ++Index)
            {
                FRunParticipantData& Participant = Identity.OriginalParticipants.AddDefaulted_GetRef();
                Participant.AccountId.Provider = TEXT("PartyAIFixture");
                Participant.AccountId.Subject = Index == 0 ? TEXT("OriginalHost") : TEXT("OriginalGuest");
                Participant.AIConsent = Consent;
                Participant.ConsentPolicyVersion = Consent == ERunAIConsent::Unknown ? 0 : 1;
                FRunPartyMember& Member = Party.AddDefaulted_GetRef();
                Member.SlotIndex = Index;
                Member.CharacterName = FText::FromString(Participant.AccountId.Subject);
                Member.ClassId = TEXT("Archer");
                Member.bCreated = true;
                Member.CharacterId = FGuid::NewGuid();
                Member.OwnerAccountId = Participant.AccountId;
                PartyActors.Add(Index, Index == 0 ? First : Second);
            }
            Identity.HostAccountId = Identity.OriginalParticipants[0].AccountId;
            Combat->RegisterUnits({ First, Second, Enemy });
            return Reconfigure();
        }

        bool Reconfigure()
        {
            return Authority()->ConfigureRun(Identity, Party, PartyActors, Error) && Authority()->BindParticipant(Host, Identity.OriginalParticipants[0].AccountId) && Authority()->BindParticipant(Guest, Identity.OriginalParticipants[1].AccountId);
        }

        UCombatActionAuthority* Authority() const { return Combat->GetActionAuthority(); }

    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPartyAIControlTest, "ProjectA.Coop.PartyAI.ControlAndOwnership", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPartyAIControlTest::RunTest(const FString& Parameters)
{
    using namespace PartyAITests;
    FFixture Fixture;
    if (!TestTrue(TEXT("Identified ownership fixture initializes"), Fixture.Initialize(ERunAIConsent::Unknown))) return false;
    const FRunAccountId Owner = Fixture.Authority()->GetOwnerAccountId(Fixture.First);
    const FGuid Character = Fixture.Authority()->GetCharacterId(Fixture.First);
    TestTrue(TEXT("Server can prepare AI with Unknown legacy consent"), Fixture.Authority()->SetPartyControlMode(Fixture.First, EPartyControlMode::ServerAI, Fixture.Error));
    TestTrue(TEXT("Idle preparation can restore Human before combat starts"), Fixture.Authority()->SetPartyControlMode(Fixture.First, EPartyControlMode::Human, Fixture.Error));
    Fixture.Identity.OriginalParticipants[0].AIConsent = ERunAIConsent::Declined;
    Fixture.Identity.OriginalParticipants[0].ConsentPolicyVersion = 1;
    TestTrue(TEXT("Declined legacy consent remains valid ownership data"), Fixture.Reconfigure());
    Fixture.Combat->SetRole(ROLE_SimulatedProxy);
    TestFalse(TEXT("Client manager cannot change control mode"), Fixture.Authority()->SetPartyControlMode(Fixture.First, EPartyControlMode::ServerAI, Fixture.Error));
    Fixture.Combat->SetRole(ROLE_Authority);
    TestTrue(TEXT("Server can prepare AI with Declined legacy consent"), Fixture.Authority()->SetPartyControlMode(Fixture.First, EPartyControlMode::ServerAI, Fixture.Error));
    const FGuid Session = Fixture.First->GetAIControlSessionId();
    TestTrue(TEXT("AI mode carries a distinct server control session"), Session.IsValid());
    TestEqual(TEXT("AI keeps original character identity"), Fixture.Authority()->GetCharacterId(Fixture.First), Character);
    TestTrue(TEXT("AI keeps original owner"), Fixture.Authority()->GetOwnerAccountId(Fixture.First) == Owner);
    TestEqual(TEXT("AI remains on player team"), Fixture.First->GetTeam(), ETeam::Player);
    TestFalse(TEXT("Original owner cannot directly command its AI character"), Fixture.Authority()->CanControllerControl(Fixture.Host, Fixture.First));
    TestFalse(TEXT("Another participant cannot directly command the AI character"), Fixture.Authority()->CanControllerControl(Fixture.Guest, Fixture.First));
    Fixture.Combat->SuspendCombatForRecovery();
    TestFalse(TEXT("Suspended combat cannot change AI mode"), Fixture.Authority()->SetPartyControlMode(Fixture.First, EPartyControlMode::Human, Fixture.Error));
    TestFalse(TEXT("Suspended combat cannot rewrite Run ownership"), Fixture.Authority()->ConfigureRun(Fixture.Identity, Fixture.Party, Fixture.PartyActors, Fixture.Error));
    TestTrue(TEXT("Rejected changes preserve original owner"), Fixture.Authority()->GetOwnerAccountId(Fixture.First) == Owner);
    TestEqual(TEXT("Rejected changes preserve AI session"), Fixture.First->GetAIControlSessionId(), Session);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPartyAISkillFallbackTest, "ProjectA.Combat.AI.PreferOtherSkillsBeforeUnarmed", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPartyAISkillFallbackTest::RunTest(const FString& Parameters)
{
    PartyAITests::FFixture Fixture;
    if (!TestTrue(TEXT("The isolated AI fixture initializes"), Fixture.Initialize())) return false;
    for (bool bEnemy : {false, true})
    {
        Fixture.First->SetTeam(bEnemy ? ETeam::Enemy : ETeam::Player);
        Fixture.Enemy->SetTeam(bEnemy ? ETeam::Player : ETeam::Enemy);
        FCombatRoundView View;
        FCombatRoundUnitView& Source = View.Units.AddDefaulted_GetRef();
        Source.UnitId = 1;
        Source.Unit = Fixture.First;
        Source.bEnemy = bEnemy;
        Source.HomeCoord = FIntPoint(0, bEnemy ? 2 : 1);
        Source.SkillIds = {TEXT("Fallback"), TEXT("FirstSpecial"), TEXT("SecondSpecial")};
        Source.Command.UnitId = Source.UnitId;
        FCombatRoundUnitView& Target = View.Units.AddDefaulted_GetRef();
        Target.UnitId = 2;
        Target.Unit = Fixture.Enemy;
        Target.bEnemy = !bEnemy;
        Target.HomeCoord = FIntPoint(0, bEnemy ? 1 : 2);
        CombatPlanValidation::FState State;
        for (const FCombatRoundUnitView& Entry : View.Units)
        {
            CombatPlanValidation::FUnit& Unit = State.Units.AddDefaulted_GetRef();
            Unit.UnitId = Entry.UnitId;
            Unit.bAlive = true;
            Unit.bEnemy = Entry.bEnemy;
            Unit.MP = 2;
            Unit.Location = Entry.Unit->GetActorLocation();
            Unit.SkillIds = Entry.SkillIds;
        }
        for (FName SkillId : View.Units[0].SkillIds)
        {
            FCombatRoundSkill& Skill = State.Skills.AddDefaulted_GetRef();
            Skill.SkillId = SkillId;
        }
        State.Skills[0].EffectTags.AddTag(ProjectACombatTags::Skill_AI_Fallback);
        State.Skills[1].MPCost = 2;
        const auto Choose = [&]()
        {
            return CombatAIPlanning::ChooseCommand(View, State, 0, [&](const FCombatRoundCommand& Command)
            {
                const FCombatRoundSkill* Skill = CombatPlanValidation::FindSkill(State, Command.SkillId);
                FText Error;
                return Skill && CombatSkillExecution::CanUseSkill(Fixture.First, *Skill) && CombatPlanValidation::ValidateCommand(State, Command, Error);
            });
        };
        TestEqual(TEXT("Both teams prefer the first legal ordinary skill even when unarmed is first"), Choose().SkillId, FName(TEXT("FirstSpecial")));
        State.Units[0].MP = 1;
        TestEqual(TEXT("An unaffordable first skill cannot hide a later affordable skill"), Choose().SkillId, FName(TEXT("SecondSpecial")));
        State.Skills[2].SourceRequiredTags.AddTag(ProjectACombatTags::Status_Stunned);
        TestEqual(TEXT("Unarmed remains available when all other skills fail cost or source tag requirements"), Choose().SkillId, FName(TEXT("Fallback")));
        State.Units[0].MP = 2;
        State.Skills[1].TargetRequiredTags.AddTag(ProjectACombatTags::Status_Stunned);
        TestEqual(TEXT("Missing valid targets also permits the unarmed fallback"), Choose().SkillId, FName(TEXT("Fallback")));
        // Unarmed costs 0 MP, so only a source restriction can make it illegal as well.
        // 비무장 공격은 MP 0이므로 근원 조건으로만 함께 막을 수 있습니다.
        State.Units[0].MP = 0;
        TestEqual(TEXT("Without MP the free unarmed fallback remains"), Choose().SkillId, FName(TEXT("Fallback")));
        State.Skills[0].SourceRequiredTags.AddTag(ProjectACombatTags::Status_Stunned);
        TestTrue(TEXT("No legal skill produces the existing no-action command"), Choose().SkillId.IsNone());
        State.Skills[0].SourceRequiredTags.Reset();
        State.Units[0].MP = 1;
        View.Units[0].SkillIds = {TEXT("Fallback")};
        TestEqual(TEXT("An unarmed-only unit still attacks"), Choose().SkillId, FName(TEXT("Fallback")));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterMagicPriorityTest, "ProjectA.Combat.AI.MonsterMagicPriority", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterMagicPriorityTest::RunTest(const FString& Parameters)
{
    PartyAITests::FFixture Fixture;
    if (!TestTrue(TEXT("몬스터 전투 준비"), Fixture.Initialize())) return false;
    const FName Basic(TEXT("SkillDefinitionDataAsset:DA_Monster_TestMage"));
    const FName Magic(TEXT("SkillDefinitionDataAsset:DA_MonsterMagic_TestMage"));
    FCombatRoundView View;
    View.Units.SetNum(2);
    FCombatRoundUnitView& Monster = View.Units[0];
    Monster.Unit = Fixture.Enemy;
    Monster.UnitId = 1;
    Monster.bEnemy = true;
    Monster.SkillIds = {Basic, Magic};
    View.Units[1].Unit = Fixture.First;
    View.Units[1].UnitId = 2;
    CombatPlanValidation::FState State;
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        CombatPlanValidation::FUnit& Unit = State.Units.AddDefaulted_GetRef();
        Unit.UnitId = Entry.UnitId;
        Unit.bAlive = true;
        Unit.bEnemy = Entry.bEnemy;
        Unit.SkillIds = Entry.SkillIds;
        Unit.Location = Entry.Unit->GetActorLocation();
    }
    for (FName Id : Monster.SkillIds)
    {
        FCombatRoundSkill& Skill = State.Skills.AddDefaulted_GetRef();
        Skill.SkillId = Id;
        Skill.MPCost = Id == Magic ? 1 : 0;
        Skill.CooldownSeconds = Id == Magic ? 1.f : 3.f;
    }
    double MagicCharge = 0.0;
    bool bWaiting = false;
    FCombatAutoChoiceContext Context;
    Context.RemainingCharge = [&](FName Id) { return Id == Magic ? MagicCharge : 0.0; };
    const auto Allowed = [&State](const FCombatRoundCommand& Command)
    {
        FText Error;
        return CombatPlanValidation::ValidateCommand(State, Command, Error);
    };
    const auto Manual = [&]() { return CombatAIPlanning::ChooseCommand(View, State, 0, Allowed).SkillId; };
    const auto Auto = [&]() { return CombatAIPlanning::ChooseAutoCommand(View, State, 0, Context, Allowed, bWaiting).SkillId; };
    State.Units[0].MP = 2;
    TestEqual(TEXT("수동 전투는 기본 공격보다 마법 우선"), Manual(), Magic);
    TestEqual(TEXT("자동 전투는 충전 시간이 더 긴 기본 공격보다 마법 우선"), Auto(), Magic);
    State.Units[0].MP = 1;
    MagicCharge = 1.0;
    TestTrue(TEXT("마지막 1 MP로 쓸 마법을 충전하는 동안 기본 공격 보류"), Auto().IsNone() && bWaiting);
    MagicCharge = 0.0;
    TestEqual(TEXT("남은 1 MP로 수동 전투에서 다시 마법 선택"), Manual(), Magic);
    TestEqual(TEXT("남은 1 MP로 자동 전투에서 다시 마법 선택"), Auto(), Magic);
    State.Units[0].MP = 0;
    MagicCharge = 1.0;
    TestEqual(TEXT("수동 전투에서 MP 소진 시 기본 공격"), Manual(), Basic);
    TestTrue(TEXT("자동 전투에서 MP 소진 시 마법 충전 대기 없이 기본 공격"), Auto() == Basic && !bWaiting);
    MagicCharge = 0.0;
    TestEqual(TEXT("충전이 끝나도 MP가 부족하면 기본 공격"), Auto(), Basic);
    State.Units[0].MP = 1;
    State.Skills[1].TargetRequiredTags.AddTag(ProjectACombatTags::Status_Stunned);
    TestEqual(TEXT("수동 전투에서 마법 대상 조건 불충족 시 기본 공격"), Manual(), Basic);
    TestEqual(TEXT("자동 전투에서 마법 대상 조건 불충족 시 기본 공격"), Auto(), Basic);
    State.Skills[1].TargetRequiredTags.Reset();
    TestEqual(TEXT("조건 회복 시 다시 마법 우선"), Auto(), Magic);
    Monster.OwnerSlot = 1;
    TestEqual(TEXT("플레이어 소유 유닛의 작성 순서 유지"), Manual(), Basic);
    TestEqual(TEXT("플레이어 소유 유닛의 긴 충전 우선순위 유지"), Auto(), Basic);
    Monster.OwnerSlot = 0;
    State.Skills[1].SkillId = TEXT("SkillDefinitionDataAsset:DA_MonsterMagic_Other");
    Monster.SkillIds[1] = State.Skills[1].SkillId;
    State.Units[0].SkillIds = Monster.SkillIds;
    TestEqual(TEXT("다른 몬스터의 마법은 작성 순서 유지"), Manual(), Basic);
    TestEqual(TEXT("다른 몬스터의 마법은 기존 자동 전투 우선순위 유지"), Auto(), Basic);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillPriorityOrderTest, "ProjectA.Combat.AI.SkillPriorityOrder", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillPriorityOrderTest::RunTest(const FString& Parameters)
{
    FRunSkillPriority Setting;
    FRunSkillCommand Command;
    Command.Mode = ERunSkillMode::Priority;
    const TArray<FName> First = {TEXT("Extract"), TEXT("Cut"), TEXT("Twin")};
    TestTrue(TEXT("현재 순서를 기억한다"), Setting.Apply(Command, First));
    const TArray<FName> Changed = {TEXT("Twin"), TEXT("Extract"), TEXT("Strike")};
    const TArray<FName> Visible = {TEXT("Extract"), TEXT("Twin"), TEXT("Strike")};
    TestTrue(TEXT("빠진 스킬은 숨기고 새 스킬은 아래에 붙인다"), Setting.Arrange(Changed) == Visible);
    Command.Source = TEXT("Strike");
    Command.Destination = TEXT("Extract");
    TestTrue(TEXT("마지막 행을 처음으로 옮긴다"), Setting.Apply(Command, Changed));
    const TArray<FName> Restored = {TEXT("Strike"), TEXT("Cut"), TEXT("Extract"), TEXT("Twin")};
    TestTrue(TEXT("다시 장착하면 이전 위치를 복원한다"), Setting.Order == Restored);
    Command.Source = TEXT("Cut");
    TestFalse(TEXT("숨겨진 스킬은 이동할 수 없다"), Setting.Apply(Command, Changed));
    TestTrue(TEXT("거절된 요청은 순서를 바꾸지 않는다"), Setting.Order == Restored);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPartyAITacticAllyTest, "ProjectA.Combat.AI.TacticAlly", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPartyAITacticAllyTest::RunTest(const FString& Parameters)
{
    PartyAITests::FFixture Fixture;
    if (!TestTrue(TEXT("전술 대상 검증용 파티 생성"), Fixture.Initialize())) return false;
    AUnitBase* FarEnemy = Fixture.AddUnit<AUnitBase>(Fixture.AddTile(FIntPoint(3, 3), ETileTerritory::Enemy), ETeam::Enemy);
    AUnitBase* Assigned = Fixture.AddUnit<AUnitBase>(Fixture.AddTile(FIntPoint(4, 0), ETileTerritory::Player), ETeam::Player);
    FCombatRoundView View;
    const auto Add = [&View](AUnitBase* Unit, int32 Slot)
    {
        FCombatRoundUnitView& Entry = View.Units.AddDefaulted_GetRef();
        Entry.UnitId = View.Units.Num();
        Entry.Unit = Unit;
        Entry.bEnemy = Unit->GetTeam() == ETeam::Enemy;
        Unit->SetTacticSlots(Slot, INDEX_NONE);
    };
    Add(Fixture.First, 0);
    Add(Fixture.Second, 1);
    Add(Fixture.Enemy, 2);
    Add(FarEnemy, 3);
    Add(Assigned, 2);
    Fixture.First->SetTacticSlots(0, 2);
    TestEqual(TEXT("같은 슬롯 번호의 적을 건너뛰고 지정 동료를 찾는다"), CombatAIPlanning::FindTacticAlly(View, 0), 4);
    CombatPlanValidation::FState State;
    View.Units[0].SkillIds = {TEXT("Strike"), TEXT("Heal")};
    State.Skills.AddDefaulted_GetRef().SkillId = TEXT("Strike");
    FCombatRoundSkill& Heal = State.Skills.AddDefaulted_GetRef();
    Heal.SkillId = TEXT("Heal");
    Heal.TargetRule = ESkillTargetRule::AllyUnit;
    Heal.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Heal);
    const auto Target = [&](FGameplayTag Rule, int32 Blocked = INDEX_NONE)
    {
        FCombatAutoChoiceContext Context;
        Context.Rules.Add(Rule);
        bool bWaiting = false;
        return CombatAIPlanning::ChooseAutoCommand(View, State, 0, Context, [Blocked](const FCombatRoundCommand& Command) { return Command.TargetUnitId != Blocked; }, bWaiting).TargetUnitId;
    };
    const auto Attack = [&View](int32 Index, int32 Victim, ECombatRoundActionPhase Phase)
    {
        View.Units[Index].Command.TargetUnitId = Victim;
        View.Units[Index].Command.SkillId = TEXT("Strike");
        View.Units[Index].ActionPhase = Phase;
    };
    Attack(2, 2, ECombatRoundActionPhase::Casting);
    Attack(3, 5, ECombatRoundActionPhase::Casting);
    TestEqual(TEXT("호위는 가까운 동료보다 지정 동료의 공격자 우선"), Target(RunItemAiTags::FilterGuardedAllyAttacker), 4);
    TestEqual(TEXT("공격자를 노릴 수 없으면 다른 유효 표적으로 복귀"), Target(RunItemAiTags::FilterGuardedAllyAttacker, 4), 3);
    TestEqual(TEXT("엄호는 접근 중이 아닌 적에게 기본 조건 사용"), Target(RunItemAiTags::FilterAllyAttacker), 3);
    Attack(3, 5, ECombatRoundActionPhase::Approaching);
    TestEqual(TEXT("엄호는 지정 동료에게 다가오는 적 우선"), Target(RunItemAiTags::FilterAllyAttacker), 4);
    Attack(1, 3, ECombatRoundActionPhase::Casting);
    Attack(4, 4, ECombatRoundActionPhase::Casting);
    TestEqual(TEXT("협공은 지정 동료와 같은 적 우선"), Target(RunItemAiTags::PartyShareTarget), 4);
    TestEqual(TEXT("협공이 불가능하면 가능한 동료의 표적 우선"), Target(RunItemAiTags::PartyShareTarget, 4), 3);
    Fixture.Second->GetAttributeSet()->InitHP(20.f);
    Assigned->GetAttributeSet()->InitHP(80.f);
    TestEqual(TEXT("지원은 다친 지정 동료 우선"), Target(RunItemAiTags::SkillProtectAlly), 5);
    TestEqual(TEXT("지정 동료에게 지원이 닿지 않으면 다른 아군을 회복한다"), Target(RunItemAiTags::SkillProtectAlly, 5), 2);
    Assigned->GetAttributeSet()->InitHP(100.f);
    TestEqual(TEXT("지정 동료가 건강하면 다친 아군을 돕는다"), Target(RunItemAiTags::SkillProtectAlly), 2);
    Fixture.Second->GetAttributeSet()->InitHP(100.f);
    Assigned->Die();
    TestEqual(TEXT("지정 동료 사망 시 기존 호위 전술로 복귀"), Target(RunItemAiTags::FilterGuardedAllyAttacker), 3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPartyAIChargeChoiceTest, "ProjectA.Combat.AI.ChargeWaitsForStrongestAndProtectsAllies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPartyAIChargeChoiceTest::RunTest(const FString& Parameters)
{
    PartyAITests::FFixture Fixture;
    if (!TestTrue(TEXT("The isolated AI fixture initializes"), Fixture.Initialize())) return false;
    // A second, farther enemy lets the target lines choose between two enemies.
    // 더 먼 두 번째 적으로 대상 줄이 두 적 중 하나를 고르게 합니다.
    AUnitBase* FarEnemy = Fixture.AddUnit<AUnitBase>(Fixture.AddTile(FIntPoint(3, 3), ETileTerritory::Enemy), ETeam::Enemy);
    FCombatRoundView View;
    const auto AddEntry = [&View](int32 UnitId, AUnitBase* Unit, bool bEnemy, FIntPoint Coord)
    {
        FCombatRoundUnitView& Entry = View.Units.AddDefaulted_GetRef();
        Entry.UnitId = UnitId;
        Entry.Unit = Unit;
        Entry.bEnemy = bEnemy;
        Entry.HomeCoord = Coord;
        Entry.Command.UnitId = UnitId;
    };
    AddEntry(1, Fixture.First, false, FIntPoint(0, 0));
    AddEntry(2, Fixture.Second, false, FIntPoint(2, 0));
    AddEntry(3, Fixture.Enemy, true, FIntPoint(0, 3));
    AddEntry(4, FarEnemy, true, FIntPoint(3, 3));
    View.Units[0].SkillIds = {TEXT("Quick"), TEXT("Heavy"), TEXT("Heal")};
    CombatPlanValidation::FState State;
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        CombatPlanValidation::FUnit& Unit = State.Units.AddDefaulted_GetRef();
        Unit.UnitId = Entry.UnitId;
        Unit.bAlive = true;
        Unit.bEnemy = Entry.bEnemy;
        Unit.MP = 5;
        Unit.Location = Entry.Unit->GetActorLocation();
        Unit.SkillIds = Entry.SkillIds;
    }
    // Quick charges in 1 second, Heavy in 3; Heal is a 2-second ally skill.
    // Quick은 1초, Heavy는 3초에 충전되며 Heal은 2초짜리 아군 스킬입니다.
    const auto AddSkill = [&State](FName SkillId, float Cooldown, float Power)
    {
        FCombatRoundSkill& Skill = State.Skills.AddDefaulted_GetRef();
        Skill.SkillId = SkillId;
        Skill.CooldownSeconds = Cooldown;
        Skill.Power = Power;
    };
    AddSkill(TEXT("Quick"), 1.f, 50.f);
    AddSkill(TEXT("Heavy"), 3.f, 20.f);
    AddSkill(TEXT("Heal"), 2.f, 20.f);
    State.Skills[2].TargetRule = ESkillTargetRule::AllyUnit;
    State.Skills[2].EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Heal);
    TMap<FName, double> Remaining = {{TEXT("Quick"), 0.0}, {TEXT("Heavy"), 1.5}, {TEXT("Heal"), 0.0}};
    int32 LastAttacker = INDEX_NONE;
    FCombatAutoChoiceContext Context;
    Context.RemainingCharge = [&Remaining](FName SkillId) { return Remaining.FindRef(SkillId); };
    Context.LastAttacker = [&LastAttacker](int32 ViewIndex) { return ViewIndex == 0 ? LastAttacker : INDEX_NONE; };
    Context.IsDisabled = [](int32) { return false; };
    bool bWaiting = false;
    FName OrderedChoice;
    int32 LegalCalls = 0;
    const auto Choose = [&]()
    {
        return CombatAIPlanning::ChooseAutoCommand(View, State, 0, Context, [&](const FCombatRoundCommand& Command)
        {
            ++LegalCalls;
            const FCombatRoundSkill* Skill = CombatPlanValidation::FindSkill(State, Command.SkillId);
            FText Error;
            return Skill && CombatSkillExecution::CanUseSkill(Fixture.First, *Skill) && CombatPlanValidation::ValidateCommand(State, Command, Error);
        }, bWaiting, &OrderedChoice);
    };
    FCombatRoundCommand Command = Choose();
    TestTrue(TEXT("A charged quick skill is held while the stronger skill charges"), Command.SkillId.IsNone() && bWaiting);
    Remaining[TEXT("Heavy")] = 0.0;
    Command = Choose();
    TestEqual(TEXT("The longest-charging skill fires once charged"), Command.SkillId, FName(TEXT("Heavy")));
    TestEqual(TEXT("Without helmet lines the nearest enemy is the target"), Command.TargetUnitId, 3);
    // An ally at 40% HP outranks the ready attack; the unit waits for the heal rather than resetting it.
    // HP 40% 아군이 준비된 공격보다 우선하며 충전을 날리지 않도록 회복을 기다립니다.
    Fixture.Second->GetAttributeSet()->InitHP(40.f);
    Remaining[TEXT("Heal")] = 1.0;
    Command = Choose();
    TestTrue(TEXT("An ally in danger makes the unit wait for its heal"), Command.SkillId.IsNone() && bWaiting);
    Remaining[TEXT("Heal")] = 0.0;
    Command = Choose();
    TestTrue(TEXT("The charged heal goes to the hurt ally"), Command.SkillId == FName(TEXT("Heal")) && Command.TargetUnitId == 2);
    // A lightly hurt ally is ignored by default but protected by the ProtectAlly line.
    // 조금 다친 아군은 기본 AI가 무시하지만 ProtectAlly 줄은 보호합니다.
    Fixture.Second->GetAttributeSet()->InitHP(80.f);
    TestEqual(TEXT("The default AI keeps attacking a lightly hurt party"), Choose().SkillId, FName(TEXT("Heavy")));
    Context.Rules = {RunItemAiTags::SkillProtectAlly};
    Command = Choose();
    TestTrue(TEXT("ProtectAlly heals any hurt ally first"), Command.SkillId == FName(TEXT("Heal")) && Command.TargetUnitId == 2);
    Fixture.Second->GetAttributeSet()->InitHP(100.f);
    TestEqual(TEXT("ProtectAlly attacks when nobody is hurt"), Choose().SkillId, FName(TEXT("Heavy")));
    Fixture.Second->GetAttributeSet()->InitMaxHP(1000.f);
    Fixture.Second->GetAttributeSet()->InitHP(999.f);
    TestEqual(TEXT("구호대는 HP 1만 잃어도 지원"), Choose().TargetUnitId, 2);
    Fixture.Second->GetAttributeSet()->InitMaxHP(100.f);
    Fixture.Second->GetAttributeSet()->InitShield(10.f);
    Context.Rules = {RunItemAiTags::SkillSpreadShield};
    State.Skills[2].EffectTags.RemoveTag(ProjectACombatTags::Skill_Effect_Heal);
    State.Skills[2].EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Shield);
    Fixture.Second->GetAttributeSet()->InitHP(30.f);
    Command = Choose();
    TestTrue(TEXT("보호막이 남은 HP 30% 아군도 우선 지원"), Command.SkillId == FName(TEXT("Heal")) && Command.TargetUnitId == 2);
    Fixture.Second->GetAttributeSet()->InitHP(31.f);
    Fixture.First->GetAttributeSet()->InitHP(40.f);
    TestEqual(TEXT("HP 30%를 넘으면 보호막이 없는 아군 우선"), Choose().TargetUnitId, 1);
    Fixture.First->GetAttributeSet()->InitHP(100.f);
    Fixture.Second->GetAttributeSet()->InitHP(100.f);
    Fixture.Second->GetAttributeSet()->InitShield(0.f);
    State.Skills[2].EffectTags.RemoveTag(ProjectACombatTags::Skill_Effect_Shield);
    State.Skills[2].EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Heal);
    Context.Rules = {RunItemAiTags::SkillHighestDamage};
    TestEqual(TEXT("HighestDamage prefers the highest power over the longest charge"), Choose().SkillId, FName(TEXT("Quick")));
    State.Skills[0].EffectTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Cut")));
    Context.PreviousSkill = TEXT("Quick");
    TestEqual(TEXT("자동에서만 직전 전용기 다음에 다른 공격을 우선한다"), Choose().SkillId, FName(TEXT("Heavy")));
    Context.PreviousSkill = NAME_None;
    State.Skills[0].EffectTags.RemoveTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Cut")));
    State.Skills[0].Variant.PowerScale = 0.1f;
    TestEqual(TEXT("자동 최고 위력은 장비 스킬의 실제 배율을 반영한다"), Choose().SkillId, FName(TEXT("Heavy")));
    State.Skills[0].Variant.PowerScale = 1.f;
    FRunSkillPriority Setting;
    Setting.Mode = ERunSkillMode::Priority;
    Setting.Order = {TEXT("Missing"), TEXT("Heavy"), TEXT("Quick"), TEXT("Heal")};
    Context.SkillPriority = &Setting;
    Context.Rules.Add(RunItemAiTags::SortFarthest);
    Command = Choose();
    TestEqual(TEXT("지정 순서가 투구의 최고 위력 선호보다 우선한다"), Command.SkillId, FName(TEXT("Heavy")));
    TestEqual(TEXT("투구의 먼 대상 선택은 유지한다"), Command.TargetUnitId, 4);
    TestEqual(TEXT("실제 공격을 선택한 경우만 다음 순번 후보가 생긴다"), OrderedChoice, Command.SkillId);
    Context.Memory.LastPrioritySkill = OrderedChoice;
    TestEqual(TEXT("지정은 직전 스킬을 반복할 수 있다"), Choose().SkillId, FName(TEXT("Heavy")));
    Setting.Mode = ERunSkillMode::Cycle;
    TestEqual(TEXT("순환은 직전 공격 다음부터 찾는다"), Choose().SkillId, FName(TEXT("Quick")));
    Context.Memory.LastPrioritySkill = TEXT("Quick");
    Remaining[TEXT("Heavy")] = 1.0;
    TestTrue(TEXT("순환 중 느린 전용기만 충전이 부족하면 기다린다"), Choose().SkillId.IsNone() && bWaiting && OrderedChoice.IsNone());
    State.Skills[1].MPCost = 6;
    TestEqual(TEXT("MP 부족 스킬을 건너뛰고 한 바퀴 안에서 선택한다"), Choose().SkillId, FName(TEXT("Quick")));
    State.Skills[1].MPCost = 0;
    Fixture.Second->GetAttributeSet()->InitHP(40.f);
    TestTrue(TEXT("회복이 먼저 끼어들어도 공격 순번은 그대로다"), Choose().SkillId == TEXT("Heal") && OrderedChoice.IsNone());
    Fixture.Second->GetAttributeSet()->InitHP(100.f);
    Remaining[TEXT("Heavy")] = 0.0;
    TestEqual(TEXT("위기 해소 뒤 기다리던 공격을 선택한다"), Choose().SkillId, FName(TEXT("Heavy")));
    Context.Memory.LastPrioritySkill = NAME_None;
    Context.SkillPriority = nullptr;

    // Target lines: the last attacker beats the nearest enemy, and a filter with no match falls through to the sort.
    // 대상 줄: 마지막 공격자가 가장 가까운 적보다 우선하며 맞는 적이 없는 조건은 정렬로 넘어갑니다.
    Context.Rules = {RunItemAiTags::FilterLastAttacker};
    LastAttacker = 4;
    TestEqual(TEXT("LastAttacker targets the enemy that last hit the unit"), Choose().TargetUnitId, 4);
    LastAttacker = INDEX_NONE;
    TestEqual(TEXT("Without a last attacker the nearest enemy remains"), Choose().TargetUnitId, 3);
    Context.Rules = {RunItemAiTags::FilterHealer, RunItemAiTags::SortFarthest};
    TestEqual(TEXT("An unmatched filter is skipped and the sort picks the farthest enemy"), Choose().TargetUnitId, 4);
    Context.Rules = {RunItemAiTags::PartyShareTarget};
    View.Units[1].Command.SkillId = TEXT("Quick");
    View.Units[1].Command.TargetUnitId = 4;
    View.Units[1].ActionPhase = ECombatRoundActionPhase::Casting;
    TestEqual(TEXT("공격을 집중할 때 먼 적이라도 아군이 시전 중인 대상을 고른다"), Choose().TargetUnitId, 4);
    View.Units[1].ActionPhase = ECombatRoundActionPhase::Complete;
    TestEqual(TEXT("아군의 시전이 끝나면 가장 가까운 적으로 돌아간다"), Choose().TargetUnitId, 3);
    View.Units[1].Command = CombatRoundRules::MakeIdleCommand(View.Units[1]);
    View.Units[1].ActionPhase = ECombatRoundActionPhase::Planned;
    Fixture.Enemy->GetAttributeSet()->InitHP(30.f);
    Context.Rules = {RunItemAiTags::SortLowestHealth};
    TestEqual(TEXT("LowestHealth targets the enemy with the least HP"), Choose().TargetUnitId, 3);
    FCombatStatusEntry& Poison = View.Units[3].Statuses.AddDefaulted_GetRef();
    Poison.Status = ProjectACombatTags::Status_Poisoned;
    Poison.Value = 3;
    Context.Rules = {RunItemAiTags::FilterPoisoned};
    TestEqual(TEXT("거리가 멀어도 중독된 대상 우선"), Choose().TargetUnitId, 4);
    View.Units[3].Statuses.Reset();
    TestEqual(TEXT("중독이 사라지면 가장 가까운 적으로 복귀"), Choose().TargetUnitId, 3);
    Context.Rules = {RunItemAiTags::FilterPursue};
    Context.Memory.PursuitTargetId = 4;
    TestEqual(TEXT("직전 공격 대상을 한 번 더 추적"), Choose().TargetUnitId, 4);
    Context.Rules = {RunItemAiTags::FilterRevenge, RunItemAiTags::SkillRevenge};
    Context.Memory.RevengeTargetId = 4;
    Command = Choose();
    TestTrue(TEXT("첫 전사자의 처치자에게 가장 강한 일격"), Command.TargetUnitId == 4 && Command.SkillId == FName(TEXT("Quick")));
    Context.Rules = {RunItemAiTags::FilterEvadedCaster, RunItemAiTags::SkillQuickResponse};
    Context.EvadedCasterId = 4;
    State.Skills[0].WindupSeconds = 0.1f;
    Command = Choose();
    TestTrue(TEXT("회피한 시전자에게 준비된 기술 중 가장 짧은 선딜로 응수"), Command.TargetUnitId == 4 && Command.SkillId == FName(TEXT("Quick")));
    // An unaffordable strongest skill no longer holds the unit back.
    // 비용이 부족한 가장 강한 스킬은 더 이상 유닛을 붙잡지 않습니다.
    Context.Rules.Reset();
    State.Skills[1].MPCost = 10;
    TestEqual(TEXT("When the strongest skill cannot be used the next strongest fires"), Choose().SkillId, FName(TEXT("Quick")));
    // With every plannable skill charging, one legal skill and target settles the wait without ranking the rest.
    // 계획 가능한 스킬이 모두 충전 중이면 합법 스킬·대상 하나로 대기를 정하고 나머지는 평가하지 않습니다.
    State.Skills[1].MPCost = 0;
    Remaining = {{TEXT("Quick"), 0.5}, {TEXT("Heavy"), 1.5}, {TEXT("Heal"), 1.0}};
    LegalCalls = 0;
    Command = Choose();
    const int32 ChargingCalls = LegalCalls;
    TestTrue(TEXT("모든 스킬이 충전 중이면 대기"), Command.SkillId.IsNone() && bWaiting);
    Remaining[TEXT("Quick")] = 0.0;
    LegalCalls = 0;
    Command = Choose();
    TestTrue(TEXT("일부만 준비되면 기존 선택대로 강한 스킬을 기다림"), Command.SkillId.IsNone() && bWaiting);
    TestTrue(TEXT("모두 충전 중일 때는 검증 호출이 줄어듦"), ChargingCalls > 0 && ChargingCalls < LegalCalls);
    // Healing priority and the exact charge boundary still follow the normal choice.
    // 회복 우선과 충전 경계는 기존 선택을 그대로 따릅니다.
    Fixture.Second->GetAttributeSet()->InitHP(40.f);
    Remaining = {{TEXT("Quick"), 0.5}, {TEXT("Heavy"), 1.5}, {TEXT("Heal"), 1.0}};
    TestTrue(TEXT("위험한 아군이 있어도 모두 충전 중이면 대기"), Choose().SkillId.IsNone() && bWaiting);
    Remaining[TEXT("Heal")] = 0.0;
    Command = Choose();
    TestTrue(TEXT("충전이 정확히 0인 회복은 위험한 아군에게 사용"), Command.SkillId == FName(TEXT("Heal")) && Command.TargetUnitId == 2);
    Remaining[TEXT("Heal")] = 0.001;
    TestTrue(TEXT("충전이 조금이라도 남으면 대기"), Choose().SkillId.IsNone() && bWaiting);
    Fixture.Second->GetAttributeSet()->InitHP(100.f);
    // Unaffordable skills: another legal charging skill still means a wait, none at all means no usable skill.
    // 자원 부족: 다른 충전 중 스킬이 합법이면 대기이고 하나도 없으면 사용할 스킬 없음입니다.
    Remaining = {{TEXT("Quick"), 0.5}, {TEXT("Heavy"), 1.5}, {TEXT("Heal"), 1.0}};
    State.Skills[1].MPCost = 10;
    TestTrue(TEXT("비용이 부족한 스킬이 있어도 다른 충전 중 스킬이 유효하면 대기"), Choose().SkillId.IsNone() && bWaiting);
    for (FCombatRoundSkill& Skill : State.Skills)
    {
        Skill.MPCost = 10;
    }
    TestTrue(TEXT("충전 중인 스킬이 모두 무효면 대기가 아님"), Choose().SkillId.IsNone() && !bWaiting);
    Remaining = {{TEXT("Quick"), 0.0}, {TEXT("Heavy"), 0.0}, {TEXT("Heal"), 0.0}};
    TestTrue(TEXT("준비된 스킬이 모두 무효여도 대기가 아님"), Choose().SkillId.IsNone() && !bWaiting);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatAutoTacticsTest, "ProjectA.Combat.AI.AutoBattleTactics", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatAutoTacticsTest::RunTest(const FString& Parameters)
{
    PartyAITests::FFixture Fixture;
    if (!TestTrue(TEXT("자동 전투 판단 환경 초기화"), Fixture.Initialize())) return false;
    // Hold MP still so waiting for a charge never pays for a skill the test left unaffordable.
    // 충전을 기다리는 동안 MP가 차서 비용이 부족한 스킬을 쓰게 되지 않도록 MP 회복을 멈춥니다.
    UProjectAAutoBattleSettings* Settings = GetMutableDefault<UProjectAAutoBattleSettings>();
    TGuardValue<float> Mana(Settings->ManaPerSecond, 0.f);
    TGuardValue<float> ManaPercent(Settings->ManaMaxPercentPerSecond, 0.f);
    AUnitBase* FarEnemy = Fixture.AddUnit<AUnitBase>(Fixture.AddTile(FIntPoint(2, 3), ETileTerritory::Enemy), ETeam::Enemy);
    ACombatRoundCoordinator* Coordinator = Fixture.World->SpawnActor<ACombatRoundCoordinator>();
    Coordinator->bAutoBattle = true;
    Coordinator->Arena = Fixture.World->SpawnActor<ACombatArena>();
    Coordinator->Arena->Grid = Fixture.Grid;
    TArray<FCombatRoundUnitView>& Units = Coordinator->View.Units;
    for (AUnitBase* Unit : TArray<AUnitBase*>{Fixture.First, Fixture.Second, Fixture.Enemy, FarEnemy})
    {
        FCombatRoundUnitView& Entry = Units.AddDefaulted_GetRef();
        Entry.UnitId = Units.Num();
        Entry.Unit = Unit;
        Entry.bEnemy = Unit->GetTeam() == ETeam::Enemy;
        Entry.HP = Unit->GetAttributeSet()->GetHP();
        Entry.HomeCoord = Unit->GetCurrentTile()->GridCoord;
        // Speed 10 charges one tick of gauge per tick, so a skill charges for its authored seconds rounded up to the next tick.
        // 속도 10은 틱마다 게이지 한 틱분을 충전하므로 스킬은 작성된 초를 다음 틱으로 올림한 시간 동안 충전합니다.
        Entry.Speed = 10.f;
        Entry.Command = CombatRoundRules::MakeIdleCommand(Entry);
        Entry.ActionPhase = ECombatRoundActionPhase::Complete;
    }
    Coordinator->Actions.SetNum(Units.Num());
    FCombatRoundUnitView& Hero = Units[0];
    const auto SetHP = [&Units](int32 Index, float HP)
    {
        Units[Index].HP = HP;
        Units[Index].Unit->GetAttributeSet()->InitHP(HP);
    };
    const auto Equip = [&](FName ItemId, FName ExtraTag = NAME_None)
    {
        Hero.SkillIds.Reset();
        Coordinator->Skills.Reset();
        FRunEquipmentVisual Weapon;
        Weapon.SlotTag = URunEquipmentCatalog::GetWeaponSlot(0);
        if (!ExtraTag.IsNone()) Weapon.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(ExtraTag));
        TSet<FSoftObjectPath> Replaced;
        if (!RunWeaponActives::AppendTags(ItemId, Weapon.ItemTags) || !RunWeaponActives::Append({Weapon}, Hero, Coordinator->Skills, Replaced, Fixture.Error))
        {
            AddError(Fixture.Error.ToString());
            return false;
        }
        Coordinator->ResetAutoBattleRuntime();
        return !Hero.SkillIds.IsEmpty();
    };
    // Drive the actual selection and charge clocks while skipping animation and hit resolution.
    // 연출과 적중 판정만 건너뛰고 실제 스킬 선택과 충전 시계를 사용합니다.
    const auto DecideAt = [Coordinator](double Seconds)
    {
        Coordinator->SimulationTime = Seconds;
        Coordinator->View.ElapsedSeconds = static_cast<float>(Seconds);
        Coordinator->AdvanceSkillCharges();
        Coordinator->TryStartAutoAction(0);
    };
    const auto Finish = [Coordinator]() { Coordinator->FinishAction(0, false, FText::GetEmpty()); };
    // Seconds from the battle start to the tick that fills a skill's gauge; call it right after equipping, before any charge is gathered.
    // 전투 시작부터 스킬 게이지가 차는 틱까지의 초이며 충전이 쌓이기 전인 장착 직후에 호출합니다.
    const auto ChargeTime = [Coordinator](const FCombatRoundSkill& Skill)
    {
        Coordinator->SimulationTime = 0.0;
        return Coordinator->GetRemainingCharge(0, Skill);
    };
    if (!TestTrue(TEXT("치유와 마력탄을 지팡이 목록에서 로드"), Equip(TEXT("Common_Staff_Hymn")))) return false;
    constexpr double BasicCharge = 1.0;
    const FCombatRoundSkill* Heal = Coordinator->FindSkill(TEXT("Skill.Active.Heal"), Hero.UnitId);
    if (!TestNotNull(TEXT("치유 충전 확인"), Heal)) return false;
    const double HealCharge = ChargeTime(*Heal);
    TestTrue(TEXT("마력탄이 치유보다 먼저 충전됨"), BasicCharge < HealCharge);
    SetHP(1, 40.f);
    DecideAt(HealCharge - 0.01);
    TestTrue(TEXT("위급한 동료가 있으면 먼저 충전된 마력탄을 아낌"), Hero.Command.SkillId.IsNone());
    TestEqual(TEXT("충전 중 MP 미소모"), Fixture.First->GetCurrentMP(), 4);
    DecideAt(HealCharge);
    TestEqual(TEXT("충전 완료 시 치유 시전"), Hero.Command.SkillId, FName(TEXT("Skill.Active.Heal")));
    TestEqual(TEXT("부상 아군에게 치유"), Hero.Command.TargetUnitId, 2);
    TestEqual(TEXT("시전 시작 시 MP 차감"), Fixture.First->GetCurrentMP(), 2);
    DecideAt(HealCharge + 0.1);
    TestEqual(TEXT("진행 중인 시전의 MP 중복 차감 방지"), Fixture.First->GetCurrentMP(), 2);
    Finish();
    SetHP(1, 100.f);
    DecideAt(HealCharge + BasicCharge - 0.01);
    TestTrue(TEXT("치유 사용으로 마력탄 충전도 초기화"), Hero.Command.SkillId.IsNone());
    DecideAt(HealCharge + BasicCharge);
    TestEqual(TEXT("모두 건강하면 치유를 낭비하지 않음"), Hero.Command.SkillId, FName(TEXT("Skill.Active.Bolt")));
    TestEqual(TEXT("가까운 아군을 건너뛰고 가장 가까운 적을 공격"), Hero.Command.TargetUnitId, 3);
    TestEqual(TEXT("마력탄은 MP를 소모하지 않음"), Fixture.First->GetCurrentMP(), 2);
    Finish();

    // Give the nearest enemy a blocked GAS tag and leave the farther enemy in range.
    // 가까운 적만 GAS 제외 태그를 보유하고 먼 적도 사거리 안에 있게 합니다.
    for (FCombatRoundSkill& Skill : Coordinator->Skills) Skill.TargetBlockedTags.AddTag(ProjectACombatTags::Status_Bleeding);
    Fixture.Enemy->GetAbilitySystemComponent()->AddLooseGameplayTag(ProjectACombatTags::Status_Bleeding);
    SetHP(1, 40.f);
    TestTrue(TEXT("치유 비용 미만으로 MP 설정"), Fixture.First->SetCurrentMP(1));
    DecideAt(HealCharge + 2 * BasicCharge);
    TestEqual(TEXT("MP 부족 시 치유를 기다리지 않고 대체 공격"), Hero.Command.SkillId, FName(TEXT("Skill.Active.Bolt")));
    TestEqual(TEXT("태그 조건을 만족하는 먼 적에게 전환"), Hero.Command.TargetUnitId, 4);
    TestEqual(TEXT("사용 불가능한 치유 비용 보존"), Fixture.First->GetCurrentMP(), 1);
    Finish();
    Fixture.Enemy->GetAbilitySystemComponent()->RemoveLooseGameplayTag(ProjectACombatTags::Status_Bleeding);
    SetHP(1, 100.f);

    // Equal fallback charges must not make a staff user walk into melee when the bolt already reaches the same target.
    // 기본기 충전이 같아도 마력탄 사거리 안의 적에게 근접하려고 걸어가지 않아야 합니다.
    if (!TestTrue(TEXT("시작 지팡이의 타격과 마력탄 로드"), Equip(TEXT("Weapon_Staff_White")))) return false;
    const FVector EnemyStart = Fixture.Enemy->GetActorLocation();
    DecideAt(BasicCharge);
    TestEqual(TEXT("떨어진 상대에게 마력탄 사용"), Hero.Command.SkillId, FName(TEXT("Skill.Active.Bolt")));
    TestEqual(TEXT("원거리 기본기로도 기존 표적 유지"), Hero.Command.TargetUnitId, 3);
    Finish();
    Fixture.Enemy->SetActorLocation(Fixture.First->GetActorLocation() + FVector(0.f, 100.f, 0.f));
    DecideAt(2 * BasicCharge - 0.01);
    TestTrue(TEXT("타격 충전 직전에는 대기"), Hero.Command.SkillId.IsNone());
    DecideAt(2 * BasicCharge);
    TestEqual(TEXT("가까이 붙은 적에게 지팡이 타격"), Hero.Command.SkillId, FName(TEXT("Skill.Active.Strike")));
    Finish();
    Fixture.Enemy->SetActorLocation(EnemyStart);

    if (!TestTrue(TEXT("연사와 기본기를 활 목록에서 로드"), Equip(TEXT("Weapon_Bow_Blue")))) return false;
    const FCombatRoundSkill* Barrage = Coordinator->FindSkill(TEXT("Skill.Active.Barrage"), Hero.UnitId);
    if (!TestNotNull(TEXT("연사 비용 확인"), Barrage) || !TestTrue(TEXT("연사 MP 비용 설정"), Barrage->MPCost > 0)) return false;
    if (!TestTrue(TEXT("연사 한 번에 필요한 MP 보유"), Fixture.First->SetCurrentMP(Barrage->MPCost))) return false;
    const double BarrageCharge = ChargeTime(*Barrage);
    Hero.Ammo = 2;
    DecideAt(BasicCharge);
    TestTrue(TEXT("연사 탄약이 충분하면 단발 사격 대신 연사 충전을 기다림"), Hero.Command.SkillId.IsNone());
    TestEqual(TEXT("충전 중 연사 비용 보존"), Fixture.First->GetCurrentMP(), Barrage->MPCost);
    DecideAt(BarrageCharge);
    TestEqual(TEXT("두 발이 있으면 연사 선택"), Hero.Command.SkillId, FName(TEXT("Skill.Active.Barrage")));
    TestEqual(TEXT("두 발의 연사 비용은 시전 시 한 번 지불"), Fixture.First->GetCurrentMP(), 0);
    Finish();
    Hero.Ammo = 2;
    DecideAt(BarrageCharge + BasicCharge);
    TestEqual(TEXT("탄약이 충분해도 MP가 없으면 즉시 사격"), Hero.Command.SkillId, FName(TEXT("Skill.Active.Shot")));
    Finish();

    // A blocked one-shot retreat must not delay the attack or fire later when the ally moves away.
    // 한 번뿐인 후퇴가 막혀도 즉시 공격하고 동료가 비켜도 다시 후퇴하지 않습니다.
    const FVector AllyStart = Fixture.Second->GetActorLocation();
    const FVector Start = Fixture.First->GetActorLocation();
    Fixture.Second->SetActorLocation(Start + FVector(0.f, -150.f, 0.f));
    Coordinator->Passives[0].Tags.AddTag(RunItemAiTags::MoveRetreat);
    SetHP(0, 30.f);
    if (!TestTrue(TEXT("탄약만 부족한 연사 조건"), Fixture.First->SetCurrentMP(Barrage->MPCost))) return false;
    Hero.Ammo = 1;
    DecideAt(BarrageCharge + 2 * BasicCharge);
    TestFalse(TEXT("동료가 막은 방향으로 후퇴하지 않음"), Coordinator->Passives[0].bMoving);
    TestTrue(TEXT("막힌 후퇴 기회도 소진"), Coordinator->Passives[0].bRetreated);
    TestEqual(TEXT("한 발이면 연사를 기다리지 않고 즉시 사격"), Hero.Command.SkillId, FName(TEXT("Skill.Active.Shot")));
    TestEqual(TEXT("기본 사격은 MP 보존"), Fixture.First->GetCurrentMP(), Barrage->MPCost);
    Finish();
    Fixture.Second->SetActorLocation(AllyStart);
    Hero.Ammo = 0;
    DecideAt(BarrageCharge + 3 * BasicCharge);
    TestFalse(TEXT("길이 열려도 지난 후퇴를 재시도하지 않음"), Coordinator->Passives[0].bMoving);
    TestEqual(TEXT("탄약 소진 시 활몸 치기로 전환"), Hero.Command.SkillId, FName(TEXT("Skill.Active.BowBash")));
    Finish();
    Coordinator->ResetAutoBattleRuntime();
    Coordinator->Passives[0].Tags.AddTag(RunItemAiTags::MoveRetreat);
    DecideAt(0.0);
    TestTrue(TEXT("새 전투에서 길이 열리면 위기 후퇴 시작"), Coordinator->Passives[0].bMoving);
    TestEqual(TEXT("가장 가까운 적의 반대 방향으로 2m 후퇴"), Coordinator->Passives[0].Destination, Start + FVector(0.f, -200.f, 0.f));

    // With every enemy beyond a ranged basic's reach the unit walks in, stops at the range boundary and shoots from there.
    // 모든 적이 원거리 기본기의 사거리 밖이면 걸어가 사거리 경계에서 멈춘 뒤 그 자리에서 쏩니다.
    const auto Advance = [&](int32 Steps)
    {
        for (int32 Step = 0; Step < Steps; ++Step)
        {
            Coordinator->SimulationTime += 0.01;
            Coordinator->View.ElapsedSeconds = static_cast<float>(Coordinator->SimulationTime);
            Coordinator->AdvanceSkillCharges();
            Coordinator->TryStartAutoAction(0, 0.01f);
        }
    };
    const auto Place = [&](double EnemyDistance)
    {
        Fixture.First->SetActorLocation(Start);
        Fixture.Second->SetActorLocation(Start + FVector(-300.f, 0.f, 0.f));
        Fixture.Enemy->SetActorLocation(Start + FVector(0.f, EnemyDistance, 0.f));
        FarEnemy->SetActorLocation(Start + FVector(0.f, EnemyDistance + 400.f, 0.f));
        Coordinator->SimulationTime = 0.0;
        Coordinator->ResetAutoBattleRuntime();
    };
    const auto Gap = [&]() { return FVector::Dist2D(Fixture.First->GetActorLocation(), Fixture.Enemy->GetActorLocation()); };
    SetHP(0, 100.f);
    Hero.Ammo = 2;
    Fixture.First->SetCurrentMP(0);
    Place(1000.0);
    Advance(1);
    TestTrue(TEXT("탄약이 남은 궁수는 사거리 밖 적에게 충전 중에도 접근"), Coordinator->Actions[0].bEnteringRange && Gap() < 1000.0 && !Fixture.First->GetVelocity().IsNearlyZero());
    TestTrue(TEXT("접근은 스킬 사용이 아님"), Hero.Command.SkillId.IsNone() && Hero.Ammo == 2);
    const FVector Stunned = Fixture.First->GetActorLocation();
    Coordinator->ActionBlockedUntil[0] = Coordinator->SimulationTime + 0.05;
    Advance(3);
    TestTrue(TEXT("스턴 중에는 접근과 걷는 자세 중지"), Fixture.First->GetActorLocation().Equals(Stunned) && Fixture.First->GetVelocity().IsNearlyZero());
    Coordinator->ActionBlockedUntil[0] = 0.0;
    Advance(80);
    TestTrue(TEXT("사거리에 들어오면 경계에서 정지"), Gap() <= 800.0 && Gap() > 790.0 && Fixture.First->GetVelocity().IsNearlyZero() && !Coordinator->Actions[0].bEnteringRange);
    Advance(20);
    TestTrue(TEXT("충전이 끝나면 가장 가까운 적에게 사격"), Hero.Command.SkillId == FName(TEXT("Skill.Active.Shot")) && Hero.Command.TargetUnitId == 3);
    Finish();

    if (!TestTrue(TEXT("마력탄만 있는 지팡이 로드"), Equip(TEXT("Common_Staff_Hymn")))) return false;
    if (!TestTrue(TEXT("치유 MP 보유"), Fixture.First->SetCurrentMP(4))) return false;
    Place(1500.0);
    SetHP(1, 40.f);
    Advance(1);
    TestTrue(TEXT("위험한 아군의 치유를 충전하는 동안 제자리 유지"), Fixture.First->GetActorLocation().Equals(Start) && !Coordinator->Actions[0].bEnteringRange);
    SetHP(1, 80.f);
    Advance(130);
    TestTrue(TEXT("가벼운 부상은 접근을 막지 않음"), Hero.Command.SkillId.IsNone() && Coordinator->Actions[0].bEnteringRange && Gap() < 1200.0);
    Advance(120);
    TestTrue(TEXT("사거리에 들어오면 마력탄 사용"), Hero.Command.SkillId == FName(TEXT("Skill.Active.Bolt")) && Gap() <= 800.0 && Gap() > 790.0);
    Finish();

    // A returning shot only flies 5 m, so the unit must keep walking inside the weapon's 8 m range.
    // 되돌아오는 탄은 5m만 날아가므로 무기 사거리 8m 안에서도 계속 걸어야 합니다.
    if (!TestTrue(TEXT("귀환 마력탄 로드"), Equip(TEXT("Common_Staff_Hymn"), TEXT("Item.Variant.Kite")))) return false;
    SetHP(1, 100.f);
    Place(700.0);
    Advance(1);
    TestTrue(TEXT("귀환 탄이 닿지 않으면 8m 안에서도 접근"), Coordinator->Actions[0].bEnteringRange && Gap() < 700.0);
    Advance(130);
    TestTrue(TEXT("귀환 탄이 닿는 곳에서 멈춰 사용"), Hero.Command.SkillId == FName(TEXT("Skill.Active.Bolt")) && Gap() < 600.0 && Gap() > 490.0);
    Finish();

    // The battle can end in the very step a unit walks, and nothing runs afterwards to stop it.
    // 걷는 바로 그 스텝에 전투가 끝날 수 있으며 이후에는 유닛을 멈출 처리가 없습니다.
    Place(1500.0);
    Advance(1);
    TestTrue(TEXT("종료 직전 접근 중"), Coordinator->Actions[0].bEnteringRange && !Fixture.First->GetVelocity().IsNearlyZero());
    for (int32 Index = 0; Index < Units.Num(); ++Index) if (Units[Index].bEnemy) Units[Index].Unit->Die();
    Coordinator->View.Phase = ECombatRoundPhase::Resolving;
    Coordinator->FinishRoundIfSettled();
    TestTrue(TEXT("전투가 끝나면 걷는 자세 정지"), Coordinator->View.Phase == ECombatRoundPhase::Finished && Fixture.First->GetVelocity().IsNearlyZero());
    return true;
}

#endif
