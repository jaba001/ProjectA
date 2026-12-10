#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "Combat/AI/PartyAutoCombatComponent.h"
#include "Combat/CombatManager.h"
#include "Combat/Commands/CombatActionAuthority.h"
#include "Combat/Round/CombatAIPlanning.h"
#include "Combat/Round/CombatPlanValidator.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Controller/PartyPlayerController.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/World.h"
#include "GAS/Ability/GA_DefaultAttack.h"
#include "GAS/CombatGameplayTags.h"
#include "Grid/Combat/CombatGridManager.h"
#include "Grid/Combat/CombatGridTile.h"
#include "Unit/PlayerUnit.h"
#include "UObject/StrongObjectPtr.h"

namespace PartyAITests
{
    struct FFixture
    {
        TStrongObjectPtr<UWorld> World;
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
            const UWorld::InitializationValues Values = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(true).ShouldSimulatePhysics(false);
            World.Reset(UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values));
            Combat = World->SpawnActor<ACombatManager>();
            Grid = World->SpawnActor<ACombatGridManager>();
            Combat->SetCombatGrid(Grid);
        }

        ~FFixture()
        {
            Combat->ResetCombat();
            World->DestroyWorld(false);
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
            if (!First->ConfigureProfession(100.0f, 4, 2, { Skill })) return false;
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
        UPartyAutoCombatComponent* Brain() const { return First->FindComponentByClass<UPartyAutoCombatComponent>(); }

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
    TestNull(TEXT("Old sequential AI component is no longer instantiated"), Fixture.Brain());
    const float HP = Fixture.Enemy->GetAttributeSet()->GetHP();
    Fixture.First->OnTurnStart();
    TestFalse(TEXT("Legacy OnTurnStart cannot start sequential AI"), Fixture.First->IsActiveTurn());
    TestEqual(TEXT("Legacy AI entry causes no immediate damage"), Fixture.Enemy->GetAttributeSet()->GetHP(), HP);
    FCombatActionRequest Request;
    Request.UnitId = Fixture.Authority()->GetUnitId(Fixture.First);
    Request.Kind = ECombatActionKind::Skill;
    TestEqual(TEXT("Legacy AI execution API rejects"), Fixture.Authority()->ExecuteServerAI(Fixture.First, Request, Session).Result, ECombatRequestResult::InvalidRequest);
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
            Unit.SAP = 2;
            Unit.HomeCoord = Entry.HomeCoord;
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

#endif
