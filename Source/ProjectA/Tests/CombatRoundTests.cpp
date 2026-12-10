#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Combat/CombatManager.h"
#include "Combat/Commands/CombatActionAuthority.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatChainEffectActor.h"
#include "Combat/Round/CombatPlanValidator.h"
#include "Combat/Round/CombatAIPlanning.h"
#include "GAS/CombatGameplayTags.h"
#include "Combat/Checkpoint/CombatCheckpointLibrary.h"
#include "GameplayEffect.h"
#include "Combat/Round/CombatRoundProjectile.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Controller/PartyPlayerController.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/GameModes/CombatDebugGameMode.h"
#include "Game/Run/RunParticipationLibrary.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/Ability/GA_DefaultAttack.h"
#include "GAS/Effect/GE_Damage.h"
#include "Grid/Combat/CombatGridManager.h"
#include "Grid/Combat/CombatGridTile.h"
#include "Unit/UnitBase.h"
#include "Unit/PlayerUnit.h"
#include "UObject/StrongObjectPtr.h"
#include "Tests/CombatChainTestHelpers.h"
#include "Combat/Round/CombatConsumableRules.h"
#include "Combat/Round/CombatStatusSettings.h"
#include "Misc/ScopeExit.h"
#include <limits>

namespace CombatRoundTests
{
    // Native fixtures exercise the actual server runtime without authored maps or gameplay startup.
    // 네이티브 픽스처로 제작 맵이나 게임 시작 흐름 없이 실제 서버 런타임을 검증합니다.
    struct FFixture
    {
        TStrongObjectPtr<UGameInstance> GameInstance;
        TStrongObjectPtr<UWorld> World;
        ACombatManager* Combat = nullptr;
        ACombatGridManager* Grid = nullptr;
        ACombatArena* Arena = nullptr;
        ACombatRoundCoordinator* Round = nullptr;
        TArray<AUnitBase*> Humans;
        TArray<AUnitBase*> Enemies;
        TArray<APartyPlayerController*> Controllers;
        FName EnemySkillId;
        FName HumanSkillId;
        TMap<TWeakObjectPtr<AUnitBase>, TMap<FName, FName>> SkillAliases;
        FText Error;

        // Planning-rule tests run with auto battle off, the supported DebugCombat/config mode; UseAutoBattle() opts back in.
        // 계획 규칙 시험은 DebugCombat·설정이 지원하는 자동 전투 꺼짐 모드로 실행하며 UseAutoBattle()로 다시 켭니다.
        bool bSavedAutoBattle = true;
        bool bFreeAuthoredSkills = false;

        void UseAutoBattle(bool bEnabled = true)
        {
            GetMutableDefault<UProjectAAutoBattleSettings>()->bEnableAutoBattle = bEnabled;
        }

        FFixture()
        {
            bSavedAutoBattle = GetDefault<UProjectAAutoBattleSettings>()->bEnableAutoBattle;
            UseAutoBattle(false);
            const UWorld::InitializationValues Values = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(true).ShouldSimulatePhysics(false);
            World.Reset(UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values));
            if (!World.IsValid()) return;
            Combat = World->SpawnActor<ACombatManager>();
            Grid = World->SpawnActor<ACombatGridManager>();
            Arena = World->SpawnActor<ACombatArena>();
            if (!Combat || !Grid || !Arena) return;
            Arena->Grid = Grid;
            Combat->SetCombatGrid(Grid);
            for (int32 Row = 0; Row < 4; ++Row)
            {
                for (int32 Column = 0; Column < 4; ++Column)
                {
                    FActorSpawnParameters Params;
                    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                    ACombatGridTile* Tile = World->SpawnActor<ACombatGridTile>(FVector(Row * 200.0f, Column * 200.0f, 0.0f), FRotator::ZeroRotator, Params);
                    if (!Tile) continue;
                    const FIntPoint Coord(Row, Column);
                    Tile->InitializeGridTile(Grid, Coord, Column < 2 ? ETileTerritory::Player : ETileTerritory::Enemy);
                    Tile->SetActorEnableCollision(false);
                    Grid->TileMap.Add(Coord, Tile);
                }
            }
        }

        ~FFixture()
        {
            UseAutoBattle(bSavedAutoBattle);
            if (!World.IsValid()) return;
            for (TActorIterator<ACombatRoundProjectile> It(World.Get()); It; ++It)
            {
                It->OnImpact.Clear();
                It->OnResolved.Clear();
            }
            if (IsValid(Combat)) Combat->ResetCombat();
            World->DestroyWorld(false);
        }

        // Install the native debug mode without starting gameplay, loading a map or initializing persistent subsystems.
        // 게임 플레이·맵 로드·영속 서브시스템 초기화 없이 네이티브 디버그 모드만 설치합니다.
        bool EnableDebugWorld()
        {
            if (!World.IsValid()) return false;
            GameInstance.Reset(NewObject<UGameInstance>());
            World->SetGameInstance(GameInstance.Get());
            FURL URL;
            URL.AddOption(TEXT("game=/Script/ProjectA.CombatDebugGameMode"));
            return World->SetGameMode(URL) && ACombatDebugGameMode::IsDebugWorld(World.Get());
        }

        AUnitBase* AddUnit(FIntPoint Coord, ETeam Team, TSubclassOf<AUnitBase> UnitClass = AUnitBase::StaticClass())
        {
            ACombatGridTile* Tile = Grid ? Grid->GetTileAtCoord(Coord) : nullptr;
            if (!Tile) return nullptr;
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            AUnitBase* Unit = World->SpawnActor<AUnitBase>(UnitClass, Tile->GetActorLocation() + FVector(0.0f, 0.0f, 100.0f), FRotator::ZeroRotator, Params);
            if (!Unit) return nullptr;
            Unit->SetTeam(Team);
            Unit->SetCurrentTile(Tile);
            Unit->GetCapsuleComponent()->SetCollisionObjectType(ECC_Pawn);
            Unit->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Unit->GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Ignore);
            Unit->GetAbilitySystemComponent()->InitAbilityActorInfo(Unit, Unit);
            Unit->GetAbilitySystemComponent()->AddAttributeSetSubobject(Unit->GetAttributeSet());
            Unit->GetAttributeSet()->InitMaxHP(100.0f);
            Unit->GetAttributeSet()->InitHP(100.0f);
            return Unit;
        }

        USkillDefinitionDataAsset* MakeSkill(AUnitBase* Unit, FName Alias, const FCombatRoundSkill& Definition)
        {
            USkillDefinitionDataAsset* Skill = NewObject<USkillDefinitionDataAsset>(Unit, FName(*(TEXT("RoundFixture_") + FGuid::NewGuid().ToString(EGuidFormats::Digits))));
            Skill->AbilityClass = UGA_DefaultAttack::StaticClass();
            Skill->SkillName = FText::FromName(Alias);
            Skill->bUseRoundDefinition = true;
            Skill->RoundDefinition = Definition;
            SkillAliases.FindOrAdd(Unit).Add(Alias, FName(*Skill->GetPrimaryAssetId().ToString()));
            return Skill;
        }

        FCombatRoundSkill WaitDefinition() const
        {
            FCombatRoundSkill Skill;
            Skill.Kind = ECombatRoundSkillKind::Wait;
            Skill.Approach = ECombatRoundApproach::None;
            Skill.MPCost = 0;
            Skill.Power = 0.0f;
            return Skill;
        }

        FName SkillId(AUnitBase* Unit, FName Alias) const
        {
            const TMap<FName, FName>* Aliases = SkillAliases.Find(Unit);
            const FName* Id = Aliases ? Aliases->Find(Alias) : nullptr;
            return Id ? *Id : Alias;
        }

        bool GiveRoundSkill(AUnitBase* Unit, const FCombatRoundSkill* Definition, FName& OutSkillId, bool bIncludeWait = false)
        {
            // Authored fixture attacks keep the former one-point action cost so "paid once" checks stay observable with 2 MP.
            // 작성된 시험 공격은 MP 2에서 "1회 지불" 검사가 보이도록 기존 1포인트 행동 비용을 유지합니다.
            FCombatRoundSkill Authored = Definition ? *Definition : WaitDefinition();
            if (Definition && !bFreeAuthoredSkills && Authored.MPCost == 0 && Authored.Kind != ECombatRoundSkillKind::Wait) Authored.MPCost = 1;
            USkillDefinitionDataAsset* Skill = MakeSkill(Unit, Definition ? FName(TEXT("Authored")) : FName(TEXT("Wait")), Authored);
            OutSkillId = FName(*Skill->GetPrimaryAssetId().ToString());
            TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills{Skill};
            if (Definition && bIncludeWait) Skills.Add(MakeSkill(Unit, TEXT("Wait"), WaitDefinition()));
            return Unit->ConfigureProfession(100.0f, 2, 2, Skills);
        }

        // Historical test actions are explicit equipped assets, never production coordinator defaults.
        // 기존 시험 행동은 실전 조정자 기본값이 아니라 명시적으로 장착한 에셋입니다.
        bool GiveFixtureSkills(AUnitBase* Unit)
        {
            TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
            FCombatRoundSkill Skill;
            Skills.Add(MakeSkill(Unit, TEXT("Strike"), Skill));
            Skill = FCombatRoundSkill();
            Skill.Kind = ECombatRoundSkillKind::Projectile;
            Skill.Approach = ECombatRoundApproach::None;
            Skill.TargetLoss = ECombatRoundTargetLoss::KeepLocation;
            Skill.bTargetOnly = false;
            Skill.Power = 20.0f;
            Skill.WindupSeconds = 0.2f;
            Skills.Add(MakeSkill(Unit, TEXT("Arrow"), Skill));
            Skill = FCombatRoundSkill();
            Skill.Kind = ECombatRoundSkillKind::GroundAttack;
            Skill.Approach = ECombatRoundApproach::Tile;
            Skill.TargetLoss = ECombatRoundTargetLoss::KeepLocation;
            Skill.Power = 20.0f;
            Skill.HitRange = 170.0f;
            Skill.WindupSeconds = 0.45f;
            Skills.Add(MakeSkill(Unit, TEXT("GroundStrike"), Skill));
            Skill = FCombatRoundSkill();
            Skill.Kind = ECombatRoundSkillKind::Projectile;
            Skill.Approach = ECombatRoundApproach::Tile;
            Skill.TargetLoss = ECombatRoundTargetLoss::KeepLocation;
            Skill.bRemainAtDestination = true;
            Skill.Power = 15.0f;
            Skill.bTargetOnly = false;
            Skill.SubActionPointCost = 1;
            Skills.Add(MakeSkill(Unit, TEXT("MoveShot"), Skill));
            Skills.Add(MakeSkill(Unit, TEXT("Wait"), WaitDefinition()));
            // The only fixture skill that spends MP, for shortage checks; MP does not refill between rounds.
            // MP 부족 검사용으로 MP를 소모하는 유일한 시험 스킬이며 MP는 라운드 사이에 회복되지 않습니다.
            Skill = FCombatRoundSkill();
            Skill.Power = 20.0f;
            Skill.MPCost = 1;
            Skills.Add(MakeSkill(Unit, TEXT("Spell"), Skill));
            return Unit->ConfigureProfession(100.0f, 2, 2, Skills);
        }

        bool Initialize(int32 HumanCount = 1, float EnemySpeed = 10.0f, const FCombatRoundSkill* EnemySkill = nullptr,
            FIntPoint EnemyCoord = FIntPoint(0, 3), int32 EnemyCount = 1, const FCombatRoundSkill* FirstHumanSkill = nullptr,
            float FirstHumanSpeed = 20.0f, bool bUseFixtureSkills = true, bool bEnemyWithoutSkills = false, int32 FirstHumanMoveRange = 1,
            const TArray<FRunConsumableStack>* FirstConsumables = nullptr, const TArray<FIntPoint>& HumanPositions = {}, const TArray<FIntPoint>& EnemyPositions = {})
        {
            if (!World.IsValid() || !Combat || !Arena || !Grid || Grid->TileMap.Num() != 16 || EnemyCount < 1 || EnemyCount > 4) return false;
            FRunIdentityData Identity;
            Identity.Origin = ERunIdentityOrigin::AccountProvider;
            Identity.RunId = FGuid::NewGuid();
            Identity.HostEpoch = 1;
            TArray<FRunPartyMember> Members;
            TMap<int32, TObjectPtr<AUnitBase>> PartyActors;
            TArray<AUnitBase*> Units;
            for (int32 Index = 0; Index < HumanCount; ++Index)
            {
                AUnitBase* Unit = AddUnit(HumanPositions.IsValidIndex(Index) ? HumanPositions[Index] : FIntPoint(Index * 2, 0), ETeam::Player);
                APartyPlayerController* Controller = World->SpawnActor<APartyPlayerController>();
                if (!Unit || !Controller) return false;
                if (Index == 0 && FirstConsumables) Unit->Consumables = *FirstConsumables;
                if (Index == 0 && !Unit->ConfigureMoveRange(FirstHumanMoveRange)) return false;
                if (Index == 0 && FirstHumanSkill)
                {
                    if (!GiveRoundSkill(Unit, FirstHumanSkill, HumanSkillId, bUseFixtureSkills)) return false;
                }
                else if (bUseFixtureSkills && !GiveFixtureSkills(Unit)) return false;
                Unit->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetSpeedAttribute(), FirstHumanSpeed - Index * 2.0f);
                World->AddController(Controller);
                Controller->SetCombatContext(Combat, true);
                if (Index == 0) Controller->SetAsLocalPlayerController();
                Humans.Add(Unit);
                Controllers.Add(Controller);
                Units.Add(Unit);
                FRunParticipantData& Participant = Identity.OriginalParticipants.AddDefaulted_GetRef();
                Participant.AccountId.Provider = TEXT("FixtureProvider");
                Participant.AccountId.Subject = FString::Printf(TEXT("round-owner-%d"), Index);
                FRunPartyMember& Member = Members.AddDefaulted_GetRef();
                Member.SlotIndex = Index;
                Member.bCreated = true;
                Member.ClassId = TEXT("Archer");
                Member.CharacterName = FText::FromString(Participant.AccountId.Subject);
                Member.CharacterId = FGuid::NewGuid();
                Member.OwnerAccountId = Participant.AccountId;
                PartyActors.Add(Index, Unit);
            }
            Identity.HostAccountId = Identity.OriginalParticipants[0].AccountId;
            for (int32 Index = 0; Index < EnemyCount; ++Index)
            {
                AUnitBase* Enemy = AddUnit(EnemyPositions.IsValidIndex(Index) ? EnemyPositions[Index] : EnemyCoord + FIntPoint(Index, 0), ETeam::Enemy);
                if (!Enemy || (!bEnemyWithoutSkills && !GiveRoundSkill(Enemy, EnemySkill, EnemySkillId))) return false;
                Enemy->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetSpeedAttribute(), EnemySpeed);
                Enemies.Add(Enemy);
                Units.Add(Enemy);
            }
            Combat->RegisterUnits(Units);
            UCombatActionAuthority* Authority = Combat->GetActionAuthority();
            if (!Authority->ConfigureRun(Identity, Members, PartyActors, Error)) return false;
            for (int32 Index = 0; Index < Controllers.Num(); ++Index)
            {
                if (!Authority->BindParticipant(Controllers[Index], Identity.OriginalParticipants[Index].AccountId)) return false;
            }
            Combat->StartCombat_Internal();
            Round = Combat->GetRoundCoordinator();
            return Round && Round->GetView().CombatId.IsValid() && Round->GetView().Phase == ECombatRoundPhase::Planning;
        }

        FCombatRoundCommand Command(AUnitBase* Unit, FName Skill, AUnitBase* Target = nullptr) const
        {
            FCombatRoundCommand Result;
            Result.UnitId = Unit->UnitIndex;
            Result.SkillId = SkillId(Unit, Skill);
            Result.DestinationCoord = Unit->GetCurrentTile()->GridCoord;
            Result.TargetCoord = Target ? Target->GetCurrentTile()->GridCoord : Result.DestinationCoord;
            Result.TargetUnitId = Target ? Target->UnitIndex : INDEX_NONE;
            return Result;
        }

        bool InitializeStandalone(bool bSelectedCharacterDead)
        {
            if (!World.IsValid() || !Combat || !Arena || !Grid || Grid->TileMap.Num() != 16) return false;
            APartyPlayerController* Controller = World->SpawnActor<APartyPlayerController>();
            if (!Controller) return false;
            World->AddController(Controller);
            Controller->SetAsLocalPlayerController();
            Controller->SetCombatContext(Combat, true);
            Controllers.Add(Controller);
            FRunIdentityData Identity;
            Identity.Origin = ERunIdentityOrigin::LocalDevelopment;
            Identity.RunId = FGuid::NewGuid();
            Identity.HostEpoch = 1;
            FRunParticipantData& Participant = Identity.OriginalParticipants.AddDefaulted_GetRef();
            Participant.AccountId.Provider = TEXT("Development");
            Participant.AccountId.Subject = TEXT("round-single-owner");
            Identity.HostAccountId = Participant.AccountId;
            FCombatRoundSkill Skill;
            Skill.Kind = ECombatRoundSkillKind::GroundAttack;
            Skill.Approach = ECombatRoundApproach::None;
            Skill.HitRange = 1000.0f;
            Skill.Power = 7.0f;
            Skill.WindupSeconds = 0.1f;
            TArray<FRunPartyMember> Members;
            TMap<int32, TObjectPtr<AUnitBase>> PartyActors;
            TArray<AUnitBase*> Units;
            Humans.SetNumZeroed(2);
            for (int32 Index = 0; Index < 2; ++Index)
            {
                FRunPartyMember& Member = Members.AddDefaulted_GetRef();
                Member.SlotIndex = Index;
                Member.bCreated = true;
                Member.bPlayerControlled = Index == 1;
                Member.ClassId = TEXT("Archer");
                Member.CharacterName = FText::FromString(FString::Printf(TEXT("Single party %d"), Index));
                Member.CharacterId = FGuid::NewGuid();
                Member.OwnerAccountId = Participant.AccountId;
                Member.CurrentHP = bSelectedCharacterDead && Member.bPlayerControlled ? 0.0f : 100.0f;
                if (Member.CurrentHP == 0.0f) continue;
                AUnitBase* Unit = AddUnit(FIntPoint(Index * 2, 0), ETeam::Player, APlayerUnit::StaticClass());
                if (!Unit || !GiveRoundSkill(Unit, &Skill, HumanSkillId, true)) return false;
                Unit->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetSpeedAttribute(), 20.0f);
                Humans[Index] = Unit;
                PartyActors.Add(Index, Unit);
                Units.Add(Unit);
            }
            AUnitBase* Enemy = AddUnit(FIntPoint(0, 3), ETeam::Enemy);
            if (!Enemy || !GiveRoundSkill(Enemy, nullptr, EnemySkillId)) return false;
            Enemy->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetSpeedAttribute(), 0.0f);
            Enemies.Add(Enemy);
            Units.Add(Enemy);
            Combat->RegisterUnits(Units);
            UCombatActionAuthority* Authority = Combat->GetActionAuthority();
            int32 SelectedSlot = INDEX_NONE;
            if (!URunParticipationLibrary::ResolveStandalonePlayerSlot(Members, SelectedSlot, Error) || !Authority->ConfigureRun(Identity, Members, PartyActors, Error)) return false;
            for (const TPair<int32, TObjectPtr<AUnitBase>>& Entry : PartyActors)
            {
                if (!Authority->SetPartyControlMode(Cast<APlayerUnit>(Entry.Value), Entry.Key == SelectedSlot ? EPartyControlMode::Human : EPartyControlMode::ServerAI, Error)) return false;
            }
            if (!Authority->BindParticipant(Controller, Participant.AccountId)) return false;
            Combat->StartCombat_Internal();
            Round = Combat->GetRoundCoordinator();
            return Round && Round->GetView().CombatId.IsValid() && Round->GetView().Phase == ECombatRoundPhase::Planning;
        }

        // Match the disposable debug session without configuring persistent Run ownership.
        // 영속 Run 소유권을 설정하지 않고 일회성 디버그 전투와 같은 실행 문맥을 구성합니다.
        bool InitializeUnconfiguredCombat()
        {
            if (!World.IsValid() || !Combat || !Arena || !Grid || Grid->TileMap.Num() != 16) return false;
            APartyPlayerController* Controller = World->SpawnActor<APartyPlayerController>();
            AUnitBase* Human = AddUnit(FIntPoint(0, 0), ETeam::Player, APlayerUnit::StaticClass());
            AUnitBase* Enemy = AddUnit(FIntPoint(0, 3), ETeam::Enemy);
            if (!Controller || !Human || !Enemy || !GiveFixtureSkills(Human) || !GiveRoundSkill(Enemy, nullptr, EnemySkillId)) return false;
            World->AddController(Controller);
            Controller->SetAsLocalPlayerController();
            Controller->SetCombatContext(Combat, true);
            Controllers.Add(Controller);
            Humans.Add(Human);
            Enemies.Add(Enemy);
            Human->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetSpeedAttribute(), 20.f);
            Enemy->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetSpeedAttribute(), 0.f);
            Combat->RegisterUnits({Human, Enemy});
            Combat->StartCombat_Internal();
            Round = Combat->GetRoundCoordinator();
            return Round && Round->GetView().CombatId.IsValid() && Round->GetView().Phase == ECombatRoundPhase::Planning;
        }

        UBoxComponent* AddObstacle(FVector Location, FVector HalfExtent, ECollisionResponse Response = ECR_Block, ECollisionChannel ObjectType = ECC_WorldStatic)
        {
            AActor* Actor = World->SpawnActor<AActor>();
            if (!Actor) return nullptr;
            UBoxComponent* Shape = NewObject<UBoxComponent>(Actor);
            Actor->SetRootComponent(Shape);
            Shape->SetBoxExtent(HalfExtent);
            Shape->SetCollisionObjectType(ObjectType);
            Shape->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Shape->SetCollisionResponseToAllChannels(ECR_Ignore);
            Shape->SetCollisionResponseToChannel(ECC_Pawn, Response);
            Shape->SetCollisionResponseToChannel(ECC_WorldDynamic, Response);
            Shape->RegisterComponent();
            Actor->SetActorLocation(Location);
            return Shape;
        }

        UBoxComponent* AddPawnSensor(AUnitBase* Unit, FVector RelativeLocation, FVector HalfExtent)
        {
            UBoxComponent* Sensor = NewObject<UBoxComponent>(Unit);
            Sensor->SetupAttachment(Unit->GetRootComponent());
            Sensor->SetRelativeLocation(RelativeLocation);
            Sensor->SetBoxExtent(HalfExtent);
            Sensor->SetCollisionObjectType(ECC_Pawn);
            Sensor->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Sensor->SetCollisionResponseToAllChannels(ECR_Block);
            Sensor->RegisterComponent();
            return Sensor;
        }

        bool Submit(int32 ControllerIndex, const FCombatRoundCommand& Command)
        {
            const FCombatRoundView& View = Round->GetView();
            return Round->SubmitPlan(Controllers[ControllerIndex], View.CombatId, View.RoundNumber, View.PlanRevision, Command, Error);
        }

        bool Ready(int32 ControllerIndex)
        {
            const FCombatRoundView& View = Round->GetView();
            return Round->SetParticipantReady(Controllers[ControllerIndex], View.CombatId, View.RoundNumber, View.PlanRevision, true, Error);
        }

        bool Move(int32 ControllerIndex, AUnitBase* Unit, FIntPoint Destination)
        {
            const FCombatRoundView& View = Round->GetView();
            return Round->SubmitMove(Controllers[ControllerIndex], View.CombatId, View.RoundNumber, View.PlanRevision, Unit->UnitIndex, Destination, Error);
        }

        bool CancelMove(int32 ControllerIndex, AUnitBase* Unit)
        {
            const FCombatRoundView& View = Round->GetView();
            return Round->CancelMove(Controllers[ControllerIndex], View.CombatId, View.RoundNumber, View.PlanRevision, Unit->UnitIndex, Error);
        }

        bool AdvanceUntilNextRound(int32 InitialRound)
        {
            float MaximumDelay = 0.f;
            for (const FCombatRoundUnitView& Unit : Round->GetView().Units) MaximumDelay = FMath::Max(MaximumDelay, Unit.StartDelay);
            for (int32 Step = 0;
                Step * 0.01f < MaximumDelay + 30.f && Round->GetView().RoundNumber == InitialRound && Round->IsRoundSessionActive();
                ++Step)
            {
                Round->Tick(0.01f);
            }
            return Round->GetView().RoundNumber == InitialRound + 1 && Round->GetView().Phase == ECombatRoundPhase::Planning;
        }

        void AdvanceSeconds(float Seconds)
        {
            const int32 Steps = FMath::RoundToInt(Seconds * 100.f);
            for (int32 Step = 0; Step < Steps; ++Step) Round->Tick(0.01f);
        }
    };

    bool SameCommand(const FCombatRoundCommand& Left, const FCombatRoundCommand& Right)
    {
        return FCombatRoundCommand::StaticStruct()->CompareScriptStruct(&Left, &Right, 0);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundPlanningTargetsTest, "ProjectA.Combat.Round.PlanningUnitTargets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundPlanningTargetsTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    if (!TestTrue(TEXT("Two-owner planning fixture initializes"), Fixture.Initialize(2))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* Source = Fixture.Humans[0];
    AUnitBase* Friend = Fixture.Humans[1];
    AUnitBase* Enemy = Fixture.Enemies[0];
    TestTrue(TEXT("Attack offers a living enemy"), Round->IsValidUnitTarget(Source->UnitIndex, Fixture.SkillId(Source, TEXT("Strike")), Enemy->UnitIndex));
    TestFalse(TEXT("Attack excludes a living ally"), Round->IsValidUnitTarget(Source->UnitIndex, Fixture.SkillId(Source, TEXT("Strike")), Friend->UnitIndex));
    TestFalse(TEXT("Removed support actions have no selectable targets"), Round->IsValidUnitTarget(Source->UnitIndex, TEXT("Guard"), Friend->UnitIndex));
    TestFalse(TEXT("Unknown source cannot produce target candidates"), Round->IsValidUnitTarget(INDEX_NONE, Fixture.SkillId(Source, TEXT("Strike")), Enemy->UnitIndex));
    TestFalse(TEXT("Unknown skill cannot produce target candidates"), Round->IsValidUnitTarget(Source->UnitIndex, TEXT("Unknown"), Enemy->UnitIndex));
    TestFalse(TEXT("Wait has no unit target choices"), Round->IsValidUnitTarget(Source->UnitIndex, Fixture.SkillId(Source, TEXT("Wait")), Enemy->UnitIndex));
    TestFalse(TEXT("Ground attacks have no unit target choices"), Round->IsValidUnitTarget(Source->UnitIndex, Fixture.SkillId(Source, TEXT("GroundStrike")), Enemy->UnitIndex));
    FText Error;
    TestTrue(TEXT("Wait is valid without a target"), Round->CanPlanCommand(Fixture.Command(Source, TEXT("Wait")), Error));
    FCombatRoundCommand Ground = Fixture.Command(Source, TEXT("GroundStrike"));
    Ground.TargetCoord = Enemy->GetCurrentTile()->GridCoord;
    Ground.DestinationCoord = FIntPoint(0, 2);
    TestTrue(TEXT("Ground attack uses valid coordinates without a unit target"), Round->CanPlanCommand(Ground, Error));
    TestTrue(TEXT("Other units' equipped actions do not replace the passive enemy's internal wait"), Round->GetView().Units.Last().Command.SkillId.IsNone());
    const FCombatRoundCommand Attack = Fixture.Command(Source, TEXT("Strike"), Enemy);
    const FCombatRoundCommand Projectile = Fixture.Command(Source, TEXT("Arrow"), Enemy);
    Fixture.Arena->Grid = nullptr;
    TestFalse(TEXT("Missing grid rejects melee commands even without tile approach"), Round->CanPlanCommand(Attack, Error));
    TestFalse(TEXT("Missing grid rejects direct projectiles"), Round->CanPlanCommand(Projectile, Error));
    TestFalse(TEXT("Missing grid also rejects ground attacks"), Round->CanPlanCommand(Ground, Error));
    TestFalse(TEXT("Server submission preserves the missing-grid rejection"), Fixture.Submit(0, Projectile));
    TestTrue(TEXT("Wait remains valid without a grid when no movement is reserved"), Round->CanPlanCommand(Fixture.Command(Source, TEXT("Wait")), Error));
    TestTrue(TEXT("An empty skipped command also remains valid without a grid"), Round->CanPlanCommand(Fixture.Command(Source, NAME_None), Error));
    Fixture.Arena->Grid = Fixture.Grid;
    TestTrue(TEXT("Restoring the grid restores ordinary melee planning"), Round->CanPlanCommand(Attack, Error));
    TestTrue(TEXT("Restoring the grid restores ordinary projectile planning"), Round->CanPlanCommand(Projectile, Error));
    Enemy->Die();
    TestFalse(TEXT("A dead enemy disappears from attack candidates before another plan is submitted"), Round->IsValidUnitTarget(Source->UnitIndex, Fixture.SkillId(Source, TEXT("Strike")), Enemy->UnitIndex));
    TestFalse(TEXT("A stale attack draft fails preview after target death"), Round->CanPlanCommand(Attack, Error));
    TestFalse(TEXT("The server also rejects the stale target"), Fixture.Submit(0, Attack));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundEquippedSkillsTest, "ProjectA.Combat.Round.OnlyEquippedSkillsAreSelectable", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundEquippedSkillsTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Authored;
    Authored.Kind = ECombatRoundSkillKind::GroundAttack;
    Authored.Approach = ECombatRoundApproach::None;
    Authored.HitRange = 1000.0f;
    Authored.Power = 7.0f;
    Authored.WindupSeconds = 0.1f;
    FFixture Fixture;
    if (!TestTrue(TEXT("The real-content fixture starts with one equipped attack and an unarmed AI"), Fixture.Initialize(1, 10.0f, nullptr, FIntPoint(0, 3), 1, &Authored, 20.0f, false, true))) return false;
    AUnitBase* Human = Fixture.Humans[0];
    AUnitBase* Enemy = Fixture.Enemies[0];
    ACombatRoundCoordinator* Round = Fixture.Round;
    TestEqual(TEXT("The coordinator publishes only the actually equipped definition"), Round->GetSkills().Num(), 1);
    TestEqual(TEXT("The human has exactly its one equipped selection"), Round->GetView().Units[0].SkillIds.Num(), 1);
    TestTrue(TEXT("The published skill ID is the equipped DataAsset's primary ID"), Round->GetView().Units[0].SkillIds.Contains(Fixture.HumanSkillId) && Round->FindSkill(Fixture.HumanSkillId));
    TestTrue(TEXT("An unarmed AI receives no synthetic selectable skill"), Round->GetView().Units[1].SkillIds.IsEmpty() && Enemy->GetEquippedSkillDataAssets().IsEmpty());
    TestNull(TEXT("The internal no-skill wait is absent from the selectable catalog"), Round->FindSkill(NAME_None));
    FText Error;
    const FCombatRoundCommand EnemyWait = Round->GetView().Units[1].Command;
    TestTrue(TEXT("The unarmed AI receives a ready internal wait"), EnemyWait.SkillId.IsNone() && Round->GetView().Units[1].bReady && Round->CanPlanCommand(EnemyWait, Error));
    TestTrue(TEXT("A human can explicitly skip without acquiring a selectable wait skill"), Fixture.Submit(0, Fixture.Command(Human, NAME_None)));
    for (const TCHAR* RemovedId : {TEXT("Strike"), TEXT("Arrow"), TEXT("Guard"), TEXT("Wait"), TEXT("MoveShot"), TEXT("GroundStrike")})
    {
        TestNull(FString::Printf(TEXT("No implicit %s definition exists"), RemovedId), Round->FindSkill(FName(RemovedId)));
        const FCombatRoundCommand Removed = Fixture.Command(Human, FName(RemovedId), Enemy);
        TestFalse(FString::Printf(TEXT("Preview rejects unequipped %s"), RemovedId), Round->CanPlanCommand(Removed, Error));
        TestFalse(FString::Printf(TEXT("The server rejects unequipped %s"), RemovedId), Fixture.Submit(0, Removed));
    }
    if (!TestTrue(TEXT("The actual equipped attack is accepted"), Fixture.Submit(0, Fixture.Command(Human, Fixture.HumanSkillId, Enemy))) || !TestTrue(TEXT("The real attack locks alongside the internal AI wait"), Fixture.Ready(0))) return false;
    if (!TestTrue(TEXT("An AI without any equipped skill still settles the round"), Fixture.AdvanceUntilNextRound(1))) return false;
    TestEqual(TEXT("The single equipped attack applies its authored damage once"), Enemy->GetAttributeSet()->GetHP(), 93.0f);
    TestEqual(TEXT("The unarmed AI does not acquire a hidden attack"), Human->GetAttributeSet()->GetHP(), 100.0f);
    TestTrue(TEXT("The next round still exposes no added human or AI actions"), Round->GetSkills().Num() == 1 && Round->GetView().Units[0].SkillIds.Num() == 1 && Round->GetView().Units[1].SkillIds.IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundNoSkillReadyTest, "ProjectA.Combat.Round.ReadyWithoutSkill", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundNoSkillReadyTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (const bool bWithoutSkills : {false, true})
    {
        FCombatRoundSkill Attack;
        FFixture Fixture;
        if (!TestTrue(TEXT("Two owners initialize without a synthetic wait skill"), Fixture.Initialize(2, 10.0f, nullptr, FIntPoint(0, 3), 1, bWithoutSkills ? nullptr : &Attack, 20.0f, false, true))) return false;
        ACombatRoundCoordinator* Round = Fixture.Round;
        AUnitBase* Human = Fixture.Humans[0];
        AUnitBase* Friend = Fixture.Humans[1];
        AUnitBase* Enemy = Fixture.Enemies[0];
        if (bWithoutSkills && !TestTrue(TEXT("An unarmed character can exhaust both action resources"), Human->ConsumeMP(Human->GetCurrentMP()) && Human->ConsumeSubActionPoint(Human->GetCurrentSubActionPoint()))) return false;
        const int32 MP = Human->GetCurrentMP();
        const int32 SAP = Human->GetCurrentSubActionPoint();
        const int32 FriendAP = Friend->GetCurrentMP();
        const int32 FriendSAP = Friend->GetCurrentSubActionPoint();
        const int32 SkillCount = Round->GetSkills().Num();
        FText Error;
        TestTrue(TEXT("A fresh human command has no selected skill or target"), Round->GetView().Units[0].Command.SkillId.IsNone() && Round->GetView().Units[0].Command.TargetUnitId == INDEX_NONE);
        TestTrue(TEXT("An untouched human plan passes preview without a skill"), Round->CanPlanCommand(Round->GetView().Units[0].Command, Error));
        TestFalse(TEXT("An unknown nonempty skill is not treated as a skipped action"), Fixture.Submit(0, Fixture.Command(Human, TEXT("Unknown"), Enemy)));
        TestTrue(TEXT("A rejected skill preserves the empty plan"), Round->GetView().Units[0].Command.SkillId.IsNone());
        if (!TestTrue(TEXT("The first owner can ready without submitting any skill"), Fixture.Ready(0))) return false;
        TestTrue(TEXT("A skipped action still waits for the other human owner"), Round->GetView().Phase == ECombatRoundPhase::Planning && Round->GetView().Units[0].bReady && !Round->GetView().Units[1].bReady);
        if (!TestTrue(TEXT("The unarmed second owner can ready its untouched plan"), Fixture.Ready(1))) return false;
        TestTrue(TEXT("Both empty human plans lock and resolve"), Round->GetView().Phase == ECombatRoundPhase::Resolving);
        TestEqual(TEXT("Skipping an MP action consumes no MP"), Human->GetCurrentMP(), MP);
        TestEqual(TEXT("Skipping without movement consumes no SAP"), Human->GetCurrentSubActionPoint(), SAP);
        TestEqual(TEXT("The other owner's skipped action consumes no MP"), Friend->GetCurrentMP(), FriendAP);
        TestEqual(TEXT("The other owner's skipped action consumes no SAP"), Friend->GetCurrentSubActionPoint(), FriendSAP);
        if (!TestTrue(TEXT("Only skipped actions still advance to the next planning round"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestEqual(TEXT("Skipping does not damage the enemy"), Enemy->GetAttributeSet()->GetHP(), 100.0f);
        TestEqual(TEXT("Skipping does not damage the first human"), Human->GetAttributeSet()->GetHP(), 100.0f);
        TestEqual(TEXT("Skipping does not damage the other human"), Friend->GetAttributeSet()->GetHP(), 100.0f);
        TestEqual(TEXT("Skipping does not inject a selectable skill"), Round->GetSkills().Num(), SkillCount);
        TestNull(TEXT("The internal wait remains absent from the selectable catalog"), Round->FindSkill(NAME_None));
        TestTrue(TEXT("The next round resets both human ready states"), !Round->GetView().Units[0].bReady && !Round->GetView().Units[1].bReady);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundMoveWithoutSkillTest, "ProjectA.Combat.Round.SAPMovementWithoutSkill", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundMoveWithoutSkillTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Attack;
    FFixture Fixture;
    if (!TestTrue(TEXT("A movement-only fixture initializes with an optional equipped attack"), Fixture.Initialize(1, 10.0f, nullptr, FIntPoint(0, 3), 1, &Attack, 20.0f, false, true))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* Human = Fixture.Humans[0];
    AUnitBase* Enemy = Fixture.Enemies[0];
    ACombatGridTile* Origin = Human->GetCurrentTile();
    ACombatGridTile* Destination = Fixture.Grid->GetTileAtCoord(FIntPoint(1, 1));
    if (!TestTrue(TEXT("The mover starts with no MP and exactly one SAP"), Human->ConsumeMP(2) && Human->ConsumeSubActionPoint(1))) return false;
    if (!TestTrue(TEXT("SAP movement can be reserved without selecting a skill"), Fixture.Move(0, Human, Destination->GridCoord))) return false;
    TestTrue(TEXT("Reserving movement keeps the MP action empty and defers its SAP charge"), Round->GetView().Units[0].Command.SkillId.IsNone() && Human->GetCurrentSubActionPoint() == 1);
    if (!TestTrue(TEXT("Ready accepts movement with no selected MP action"), Fixture.Ready(0))) return false;
    TestTrue(TEXT("The reserved SAP movement starts in the resolving phase"), Round->IsPlanningMoveInProgress() && Round->GetView().Phase == ECombatRoundPhase::Resolving);
    TestEqual(TEXT("Movement with a skipped action never charges MP"), Human->GetCurrentMP(), 0);
    TestEqual(TEXT("Movement with a skipped action charges exactly the reserved SAP"), Human->GetCurrentSubActionPoint(), 0);
    if (!TestTrue(TEXT("The movement-only round settles without an MP attack"), Fixture.AdvanceUntilNextRound(1))) return false;
    TestTrue(TEXT("Movement-only resolution transfers occupancy to the reserved tile"), Origin->GetOccupyingUnit() == nullptr && Destination->GetOccupyingUnit() == Human && Human->GetCurrentTile() == Destination && Round->GetView().Units[0].HomeCoord == Destination->GridCoord);
    TestEqual(TEXT("The equipped attack is not implicitly selected after movement"), Enemy->GetAttributeSet()->GetHP(), 100.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundClearSkillTest, "ProjectA.Combat.Round.ClearSkillPreservesMovementAndOtherReadiness", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundClearSkillTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Attack;
    FFixture Fixture;
    if (!TestTrue(TEXT("Two owners initialize for cancelling a selected attack"), Fixture.Initialize(2, 10.0f, nullptr, FIntPoint(0, 3), 1, &Attack, 20.0f, false, true))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* Human = Fixture.Humans[0];
    AUnitBase* Enemy = Fixture.Enemies[0];
    ACombatGridTile* Destination = Fixture.Grid->GetTileAtCoord(FIntPoint(1, 1));
    const FCombatRoundCommand AppliedAttack = Fixture.Command(Human, Fixture.HumanSkillId, Enemy);
    const FCombatRoundCommand Skip = Fixture.Command(Human, NAME_None);
    const int32 MP = Human->GetCurrentMP();
    const int32 SAP = Human->GetCurrentSubActionPoint();
    if (!TestTrue(TEXT("The owner applies an attack and reserves movement"), Fixture.Submit(0, AppliedAttack) && Fixture.Move(0, Human, Destination->GridCoord))) return false;
    if (!TestTrue(TEXT("The owner readies its attack before the other participant"), Fixture.Ready(0))) return false;
    if (!TestTrue(TEXT("A ready owner can replace its selected attack with an empty command"), Fixture.Submit(0, Skip))) return false;
    TestTrue(TEXT("Cancelling the selected skill clears its owner's ready state"), !Round->GetView().Units[0].bReady && Round->GetView().Phase == ECombatRoundPhase::Planning);
    if (!TestTrue(TEXT("The attack can be selected again while the teammate becomes ready"), Fixture.Submit(0, AppliedAttack) && Fixture.Ready(1))) return false;
    if (!TestTrue(TEXT("The owner can clear the attack while another owner remains ready"), Fixture.Submit(0, Skip))) return false;
    TestTrue(TEXT("Clearing the attack preserves the other participant's readiness"), !Round->GetView().Units[0].bReady && Round->GetView().Units[1].bReady);
    TestTrue(TEXT("Clearing the attack removes its skill and target while retaining the SAP reservation"), SameCommand(Round->GetView().Units[0].Command, Skip) && Round->GetView().Units[0].bHasMovePlan && Round->GetView().Units[0].MoveDestinationCoord == Destination->GridCoord);
    TestTrue(TEXT("Skill changes spend no resources during planning"), Human->GetCurrentMP() == MP && Human->GetCurrentSubActionPoint() == SAP);
    if (!TestTrue(TEXT("The final ready starts movement without requiring the teammate to ready again"), Fixture.Ready(0))) return false;
    TestTrue(TEXT("The retained SAP movement starts after readiness locks"), Round->IsPlanningMoveInProgress() && Round->GetView().Phase == ECombatRoundPhase::Resolving);
    TestEqual(TEXT("The cancelled attack charges no MP"), Human->GetCurrentMP(), MP);
    TestEqual(TEXT("The retained movement charges exactly one SAP"), Human->GetCurrentSubActionPoint(), SAP - 1);
    if (!TestTrue(TEXT("The replacement skip and retained movement complete the round"), Fixture.AdvanceUntilNextRound(1))) return false;
    TestTrue(TEXT("Cancelling the attack does not cancel its independent SAP destination"), Human->GetCurrentTile() == Destination && Destination->GetOccupyingUnit() == Human);
    TestEqual(TEXT("The cancelled attack never deals damage"), Enemy->GetAttributeSet()->GetHP(), 100.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundPlanningValidationTest, "ProjectA.Combat.Round.PreviewAndServerValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundPlanningValidationTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    if (!TestTrue(TEXT("Planning fixture initializes"), Fixture.Initialize())) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* Source = Fixture.Humans[0];
    AUnitBase* Enemy = Fixture.Enemies[0];
    const auto CheckRejected = [&](const FString& Reason, const FCombatRoundCommand& Command)
    {
        const int32 Revision = Round->GetView().PlanRevision;
        const FCombatRoundCommand Previous = Round->GetView().Units[0].Command;
        const int32 MP = Source->GetCurrentMP();
        const int32 SubAP = Source->GetCurrentSubActionPoint();
        FText PreviewError;
        TestFalse(Reason + TEXT(" fails preview"), Round->CanPlanCommand(Command, PreviewError));
        TestFalse(Reason + TEXT(" provides an explanation"), PreviewError.IsEmpty());
        TestFalse(Reason + TEXT(" fails server submission"), Fixture.Submit(0, Command));
        TestEqual(Reason + TEXT(" has the same preview and server explanation"), PreviewError.ToString(), Fixture.Error.ToString());
        TestEqual(Reason + TEXT(" preserves revision"), Round->GetView().PlanRevision, Revision);
        TestTrue(Reason + TEXT(" preserves the applied command"), SameCommand(Previous, Round->GetView().Units[0].Command));
        TestEqual(Reason + TEXT(" does not consume MP"), Source->GetCurrentMP(), MP);
        TestEqual(Reason + TEXT(" does not consume SubAP"), Source->GetCurrentSubActionPoint(), SubAP);
    };
    const FCombatRoundCommand Attack = Fixture.Command(Source, TEXT("Strike"), Enemy);
    if (!TestTrue(TEXT("Fixture can spend its MP"), Source->ConsumeMP(Source->GetCurrentMP()))) return false;
    CheckRejected(TEXT("Insufficient MP"), Fixture.Command(Source, TEXT("Spell"), Enemy));
    FText Error;
    TestTrue(TEXT("Zero-cost wait remains available without MP"), Round->CanPlanCommand(Fixture.Command(Source, TEXT("Wait")), Error));
    TestTrue(TEXT("A physical skill without MP cost remains available at zero MP"), Round->CanPlanCommand(Attack, Error));
    Source->RestoreFullMP();
    if (!TestTrue(TEXT("Fixture can spend its SubAP"), Source->ConsumeSubActionPoint(Source->GetCurrentSubActionPoint()))) return false;
    CheckRejected(TEXT("Insufficient SubAP"), Fixture.Command(Source, TEXT("MoveShot"), Enemy));
    Source->ResetSubActionPoint();
    FCombatRoundCommand Ground = Fixture.Command(Source, TEXT("GroundStrike"));
    Ground.TargetCoord = Enemy->GetCurrentTile()->GridCoord;
    Ground.DestinationCoord = FIntPoint(-1, 0);
    CheckRejected(TEXT("Invalid approach coordinate"), Ground);
    Ground.DestinationCoord = Source->GetCurrentTile()->GridCoord;
    Ground.TargetCoord = FIntPoint(4, 0);
    CheckRejected(TEXT("Invalid attack coordinate"), Ground);
    const int32 MP = Source->GetCurrentMP();
    const int32 Revision = Round->GetView().PlanRevision;
    TestTrue(TEXT("A legal attack passes preview"), Round->CanPlanCommand(Attack, Error));
    TestEqual(TEXT("Successful preview does not spend MP"), Source->GetCurrentMP(), MP);
    TestEqual(TEXT("Successful preview does not apply the draft"), Round->GetView().PlanRevision, Revision);
    if (!TestTrue(TEXT("The same attack passes server submission"), Fixture.Submit(0, Attack)) || !TestTrue(TEXT("The legal plan can be locked"), Fixture.Ready(0))) return false;
    TestFalse(TEXT("Preview rejects edits after planning is locked"), Round->CanPlanCommand(Attack, Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundPlanningMoveTest, "ProjectA.Combat.Round.PlanningSUPMovement", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundPlanningMoveTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    if (!TestTrue(TEXT("Two-owner movement fixture initializes"), Fixture.Initialize(2))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* Source = Fixture.Humans[0];
    AUnitBase* Friend = Fixture.Humans[1];
    AUnitBase* Enemy = Fixture.Enemies[0];
    ACombatGridTile* Origin = Source->GetCurrentTile();
    ACombatGridTile* Destination = Fixture.Grid->GetTileAtCoord(FIntPoint(1, 1));
    const FVector OriginalLocation = Source->GetActorLocation();
    const FRotator OriginalRotation = Source->GetActorRotation();
    if (!TestTrue(TEXT("Movement fixture starts with zero MP and one SAP"), Source->ConsumeMP(2) && Source->ConsumeSubActionPoint(1))) return false;
    FText Error;
    TestTrue(TEXT("A diagonal empty allied tile is reachable with the default one-tile range"), Round->CanMoveUnit(Source->UnitIndex, Destination->GridCoord, Error));
    TestFalse(TEXT("The current tile is not a movement destination"), Round->CanMoveUnit(Source->UnitIndex, Origin->GridCoord, Error));
    TestFalse(TEXT("An empty tile beyond movement range is rejected"), Round->CanMoveUnit(Source->UnitIndex, FIntPoint(3, 1), Error));
    TestFalse(TEXT("An empty enemy-territory tile is rejected"), Round->CanMoveUnit(Source->UnitIndex, FIntPoint(0, 2), Error));
    TestFalse(TEXT("An occupied allied tile is rejected"), Round->CanMoveUnit(Source->UnitIndex, Friend->GetCurrentTile()->GridCoord, Error));
    TestFalse(TEXT("Another participant cannot move the original owner's character"), Fixture.Move(1, Source, Destination->GridCoord));
    TestEqual(TEXT("Rejected requests preserve the movement resource"), Source->GetCurrentSubActionPoint(), 1);
    if (!TestTrue(TEXT("The mover applies a zero-cost wait"), Fixture.Submit(0, Fixture.Command(Source, TEXT("Wait")))) || !TestTrue(TEXT("The second owner applies a wait"), Fixture.Submit(1, Fixture.Command(Friend, TEXT("Wait")))) || !TestTrue(TEXT("The second owner can ready before repositioning"), Fixture.Ready(1))) return false;
    TestTrue(TEXT("The second owner is ready while the mover is still planning"), Round->GetView().Units[1].bReady && Round->GetView().Phase == ECombatRoundPhase::Planning);
    const int32 Revision = Round->GetView().PlanRevision;
    if (!TestTrue(TEXT("The original owner can reserve movement with zero MP and one SAP"), Fixture.Move(0, Source, Destination->GridCoord))) return false;
    TestTrue(TEXT("The reservation is published without starting movement"), Round->GetView().Units[0].bHasMovePlan && Round->GetView().Units[0].MoveDestinationCoord == Destination->GridCoord && !Round->IsPlanningMoveInProgress() && Round->GetView().PlanRevision > Revision);
    TestEqual(TEXT("Reserving movement never consumes MP"), Source->GetCurrentMP(), 0);
    TestEqual(TEXT("Reserving movement does not consume SAP"), Source->GetCurrentSubActionPoint(), 1);
    TestTrue(TEXT("Reserving movement clears only the editing owner's ready state"), !Round->GetView().Units[0].bReady && Round->GetView().Units[1].bReady);
    Round->Tick(0.5f);
    TestTrue(TEXT("An unready reservation leaves the actor and occupancy at its origin"), Source->GetActorLocation().Equals(OriginalLocation, 0.1f) && Source->GetCurrentTile() == Origin && Origin->GetOccupyingUnit() == Source && Round->GetView().Phase == ECombatRoundPhase::Planning);
    TestFalse(TEXT("A stale move request cannot replace the reservation"), Round->SubmitMove(Fixture.Controllers[0], Round->GetView().CombatId, Round->GetView().RoundNumber, Revision, Source->UnitIndex, FIntPoint(0, 1), Error));
    TestFalse(TEXT("Another participant cannot cancel the reservation"), Fixture.CancelMove(1, Source));
    if (!TestTrue(TEXT("The owner can edit the reservation"), Fixture.Move(0, Source, FIntPoint(0, 1)))) return false;
    TestTrue(TEXT("Editing changes only the destination, not the actor or resources"), Round->GetView().Units[0].MoveDestinationCoord == FIntPoint(0, 1) && Source->GetActorLocation().Equals(OriginalLocation, 0.1f) && Source->GetCurrentSubActionPoint() == 1);
    TestTrue(TEXT("Editing movement preserves the other participant's readiness"), Round->GetView().Units[1].bReady);
    TestFalse(TEXT("A stale cancellation cannot clear the edited reservation"), Round->CancelMove(Fixture.Controllers[0], Round->GetView().CombatId, Round->GetView().RoundNumber, Revision, Source->UnitIndex, Error));
    if (!TestTrue(TEXT("The owner can cancel before locking"), Fixture.CancelMove(0, Source))) return false;
    TestTrue(TEXT("Cancellation clears the reservation without moving or spending SAP"), !Round->GetView().Units[0].bHasMovePlan && Source->GetActorLocation().Equals(OriginalLocation, 0.1f) && Source->GetCurrentSubActionPoint() == 1);
    TestTrue(TEXT("Cancelling movement preserves the other participant's readiness"), Round->GetView().Units[1].bReady);
    if (!TestTrue(TEXT("The owner can reserve the original destination again"), Fixture.Move(0, Source, Destination->GridCoord)) || !TestTrue(TEXT("The first owner readies the reserved action"), Fixture.Ready(0))) return false;
    TestTrue(TEXT("Preserved teammate readiness lets the editing owner lock without another confirmation"), Round->IsPlanningMoveInProgress() && Source->GetActorLocation().Equals(OriginalLocation, 0.1f));
    TestTrue(TEXT("All participants ready starts the SAP stage inside resolving"), Round->IsPlanningMoveInProgress() && Round->GetView().Phase == ECombatRoundPhase::Resolving);
    TestEqual(TEXT("Locking consumes exactly one SAP for the move"), Source->GetCurrentSubActionPoint(), 0);
    TestEqual(TEXT("A movement and wait plan still works with zero MP"), Source->GetCurrentMP(), 0);
    TestFalse(TEXT("Commands cannot change after locking"), Fixture.Submit(0, Fixture.Command(Source, TEXT("Wait"))));
    TestFalse(TEXT("Ready cannot change after locking"), Fixture.Ready(0));
    TestFalse(TEXT("Movement cannot change after locking"), Fixture.Move(0, Source, FIntPoint(0, 1)));
    TestFalse(TEXT("Movement cannot be cancelled after locking"), Fixture.CancelMove(0, Source));
    Round->Tick(0.05f);
    TestTrue(TEXT("Movement advances through world space before reaching its destination"), !Source->GetActorLocation().Equals(OriginalLocation, 1.0f) && Round->IsPlanningMoveInProgress());
    TestTrue(TEXT("The origin remains occupied until movement completes"), Origin->GetOccupyingUnit() == Source && Source->GetCurrentTile() == Origin && Destination->GetOccupyingUnit() == nullptr);
    for (int32 Step = 0; Step < 200 && Round->IsPlanningMoveInProgress(); ++Step) Round->Tick(0.01f);
    if (!TestFalse(TEXT("The short movement finishes in bounded time"), Round->IsPlanningMoveInProgress())) return false;
    const FVector NewHome = Destination->GetActorLocation() + FVector(0.0f, 0.0f, OriginalLocation.Z);
    TestTrue(TEXT("Arrival transfers grid occupancy and the unit's tile together"), Origin->GetOccupyingUnit() == nullptr && Destination->GetOccupyingUnit() == Source && Source->GetCurrentTile() == Destination);
    TestTrue(TEXT("Arrival publishes the new home coordinate"), Round->GetView().Units[0].HomeCoord == Destination->GridCoord);
    TestTrue(TEXT("Arrival preserves height and restores the original facing"), Source->GetActorLocation().Equals(NewHome, 2.0f) && Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
    TestFalse(TEXT("A second move cannot be added during the MP stage"), Round->CanMoveUnit(Source->UnitIndex, Origin->GridCoord, Error));
    if (!TestTrue(TEXT("Repositioning does not prevent the round from settling"), Fixture.AdvanceUntilNextRound(1))) return false;
    TestEqual(TEXT("Planning movement does not deal attack damage"), Enemy->GetAttributeSet()->GetHP(), 100.0f);
    if (!TestTrue(TEXT("A later attack starts from the repositioned home"), Fixture.Submit(0, Fixture.Command(Source, TEXT("Strike"), Enemy))) || !TestTrue(TEXT("The second owner waits for the attack"), Fixture.Submit(1, Fixture.Command(Friend, TEXT("Wait")))) || !TestTrue(TEXT("The attacking owner readies"), Fixture.Ready(0)) || !TestTrue(TEXT("The waiting owner readies"), Fixture.Ready(1))) return false;
    if (!TestTrue(TEXT("The attack approaches, releases, and returns within a bounded round"), Fixture.AdvanceUntilNextRound(2))) return false;
    TestEqual(TEXT("The attack still applies its authored damage once"), Enemy->GetAttributeSet()->GetHP(), 75.0f);
    TestTrue(TEXT("The attack returns to the SAP destination rather than the previous home"), Source->GetActorLocation().Equals(NewHome, 2.0f) && Source->GetCurrentTile() == Destination && Round->GetView().Units[0].HomeCoord == Destination->GridCoord);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundPlanningMoveCancellationTest, "ProjectA.Combat.Round.PlanningSUPMovementCancellation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundPlanningMoveCancellationTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    if (!TestTrue(TEXT("Movement cancellation fixture initializes with a two-tile range"), Fixture.Initialize(1, 10.0f, nullptr, FIntPoint(0, 3), 1, nullptr, 20.0f, true, false, 2))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* Source = Fixture.Humans[0];
    ACombatGridTile* Origin = Source->GetCurrentTile();
    ACombatGridTile* Destination = Fixture.Grid->GetTileAtCoord(FIntPoint(2, 1));
    FText Error;
    TestTrue(TEXT("The destination is reachable through empty allied tiles"), Round->CanMoveUnit(Source->UnitIndex, Destination->GridCoord, Error));
    AUnitBase* BlockerA = Fixture.AddUnit(FIntPoint(1, 0), ETeam::Player);
    AUnitBase* BlockerB = Fixture.AddUnit(FIntPoint(1, 1), ETeam::Player);
    if (!TestNotNull(TEXT("The first occupied-path blocker exists"), BlockerA) || !TestNotNull(TEXT("The second occupied-path blocker exists"), BlockerB)) return false;
    TestFalse(TEXT("Occupied intermediate tiles block every BFS route to an empty destination"), Round->CanMoveUnit(Source->UnitIndex, Destination->GridCoord, Error));
    TestFalse(TEXT("The server also rejects the blocked route"), Fixture.Move(0, Source, Destination->GridCoord));
    BlockerB->SetCurrentTile(Fixture.Grid->GetTileAtCoord(FIntPoint(3, 1)));
    TestTrue(TEXT("Opening one diagonal route restores reachability"), Round->CanMoveUnit(Source->UnitIndex, Destination->GridCoord, Error));
    const FVector OriginalLocation = Source->GetActorLocation();
    const FRotator OriginalRotation = Source->GetActorRotation();
    const int32 OriginalSAP = Source->GetCurrentSubActionPoint();
    if (!TestTrue(TEXT("The mover applies its MP wait"), Fixture.Submit(0, Fixture.Command(Source, TEXT("Wait")))) || !TestTrue(TEXT("The reachable route can be reserved"), Fixture.Move(0, Source, Destination->GridCoord)) || !TestTrue(TEXT("Ready begins the reserved route"), Fixture.Ready(0))) return false;
    Round->Tick(0.05f);
    if (!TestTrue(TEXT("Suspension happens during real movement"), Round->IsPlanningMoveInProgress() && !Source->GetActorLocation().Equals(OriginalLocation, 1.0f))) return false;
    Round->SuspendRound();
    TestTrue(TEXT("Suspension ends the active move"), Round->GetView().Phase == ECombatRoundPhase::Suspended && !Round->IsPlanningMoveInProgress());
    TestTrue(TEXT("Interrupted movement restores the original position and facing"), Source->GetActorLocation().Equals(OriginalLocation, 0.1f) && Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
    TestTrue(TEXT("Interrupted movement retains its original home and occupancy"), Source->GetCurrentTile() == Origin && Origin->GetOccupyingUnit() == Source && Destination->GetOccupyingUnit() == nullptr && Round->GetView().Units[0].HomeCoord == Origin->GridCoord);
    TestEqual(TEXT("An interrupted locked move does not refund the spent SAP"), Source->GetCurrentSubActionPoint(), OriginalSAP - 1);
    FFixture Standalone;
    if (!TestTrue(TEXT("The standalone companion fixture initializes"), Standalone.InitializeStandalone(false))) return false;
    AUnitBase* Companion = Standalone.Humans[0];
    TestFalse(TEXT("An AI companion has no human SAP move preview"), Standalone.Round->CanMoveUnit(Companion->UnitIndex, FIntPoint(1, 1), Error));
    TestFalse(TEXT("The local owner cannot reserve movement for an AI companion"), Standalone.Move(0, Companion, FIntPoint(1, 1)));
    TestFalse(TEXT("The local owner cannot cancel an AI companion's movement"), Standalone.CancelMove(0, Companion));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundMoveBudgetTest, "ProjectA.Combat.Round.ReservedMovementBudgetsAndConflicts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundMoveBudgetTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Attack;
    Attack.SubActionPointCost = 1;
    FFixture Fixture;
    if (!TestTrue(TEXT("The movement budget fixture initializes"), Fixture.Initialize(2, 10.0f, nullptr, FIntPoint(0, 3), 1, &Attack))) return false;
    AUnitBase* Source = Fixture.Humans[0];
    AUnitBase* Friend = Fixture.Humans[1];
    AUnitBase* Enemy = Fixture.Enemies[0];
    ACombatRoundCoordinator* Round = Fixture.Round;
    const FIntPoint Destination(1, 1);
    const FCombatRoundCommand AuthoredAttack = Fixture.Command(Source, Fixture.HumanSkillId, Enemy);
    if (!TestTrue(TEXT("The fixture can retain only one SAP"), Source->ConsumeSubActionPoint(1)) || !TestTrue(TEXT("The authored SAP attack is affordable without a move"), Fixture.Submit(0, AuthoredAttack))) return false;
    FText Error;
    TestFalse(TEXT("Move preview includes the already planned attack's SAP cost"), Round->CanMoveUnit(Source->UnitIndex, Destination, Error));
    TestFalse(TEXT("The server rejects an attack-plus-move budget above available SAP"), Fixture.Move(0, Source, Destination));
    TestTrue(TEXT("An over-budget reservation preserves the existing attack and SAP"), !Round->GetView().Units[0].bHasMovePlan && SameCommand(Round->GetView().Units[0].Command, AuthoredAttack) && Source->GetCurrentSubActionPoint() == 1);
    if (!TestTrue(TEXT("A free wait releases the attack's reserved SAP budget"), Fixture.Submit(0, Fixture.Command(Source, TEXT("Wait")))) || !TestTrue(TEXT("The freed SAP can reserve movement"), Fixture.Move(0, Source, Destination))) return false;
    TestFalse(TEXT("Attack preview includes an existing movement reservation"), Round->CanPlanCommand(AuthoredAttack, Error));
    TestFalse(TEXT("The reverse submission order also rejects the combined excess cost"), Fixture.Submit(0, AuthoredAttack));
    Source->ResetSubActionPoint();
    if (!TestTrue(TEXT("Two SAP cover both the movement and authored attack"), Round->CanPlanCommand(AuthoredAttack, Error)) || !TestTrue(TEXT("The combined affordable plan is accepted"), Fixture.Submit(0, AuthoredAttack))) return false;
    TestTrue(TEXT("Planning reserves both costs without spending either resource"), Round->GetView().Units[0].bHasMovePlan && Source->GetCurrentMP() == 2 && Source->GetCurrentSubActionPoint() == 2);
    TestFalse(TEXT("A second participant cannot reserve the same SAP destination"), Fixture.Move(1, Friend, Destination));
    TestFalse(TEXT("The mover cannot exchange places with another unit's reserved home"), Fixture.Move(0, Source, Friend->GetCurrentTile()->GridCoord));
    TestFalse(TEXT("The other owner cannot reserve the mover's home while its move is pending"), Fixture.Move(1, Friend, Source->GetCurrentTile()->GridCoord));
    FCombatRoundCommand ReturningAttack = Fixture.Command(Friend, TEXT("GroundStrike"), Enemy);
    ReturningAttack.DestinationCoord = Source->GetCurrentTile()->GridCoord;
    TestFalse(TEXT("A returning tile attack cannot enter another unit's home"), Fixture.Submit(1, ReturningAttack));
    ReturningAttack.DestinationCoord = Destination;
    TestFalse(TEXT("A returning tile attack cannot enter another SAP destination"), Fixture.Submit(1, ReturningAttack));
    FCombatRoundCommand ResidentAttack = Fixture.Command(Friend, TEXT("MoveShot"), Enemy);
    ResidentAttack.DestinationCoord = Destination;
    TestFalse(TEXT("An MP action that remains on a reserved SAP destination is rejected"), Fixture.Submit(1, ResidentAttack));
    if (!TestTrue(TEXT("Cancelling the first move releases its destination"), Fixture.CancelMove(0, Source)) || !TestTrue(TEXT("A returning tile action can reserve the released empty tile"), Fixture.Submit(1, ReturningAttack))) return false;
    TestFalse(TEXT("A SAP move cannot enter another returning MP destination"), Fixture.Move(0, Source, Destination));
    if (!TestTrue(TEXT("The resident MP action can replace its owner's returning destination"), Fixture.Submit(1, ResidentAttack))) return false;
    TestFalse(TEXT("A SAP move cannot claim another unit's resident MP destination"), Fixture.Move(0, Source, Destination));
    if (!TestTrue(TEXT("Replacing the resident action releases its destination"), Fixture.Submit(1, Fixture.Command(Friend, TEXT("Wait")))) || !TestTrue(TEXT("The SAP destination becomes reservable again"), Fixture.Move(0, Source, Destination)) || !TestTrue(TEXT("The first participant readies both affordable costs"), Fixture.Ready(0)) || !TestTrue(TEXT("The second participant locks the round"), Fixture.Ready(1))) return false;
    TestEqual(TEXT("Locking charges the authored MP cost once"), Source->GetCurrentMP(), 1);
    TestEqual(TEXT("Locking charges movement SAP and attack SAP together"), Source->GetCurrentSubActionPoint(), 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundMoveBarrierTest, "ProjectA.Combat.Round.MovementBarrierBeforeAttacks", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundMoveBarrierTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    if (!TestTrue(TEXT("The two-owner movement barrier fixture initializes"), Fixture.Initialize(2))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* Source = Fixture.Humans[0];
    AUnitBase* Friend = Fixture.Humans[1];
    AUnitBase* Enemy = Fixture.Enemies[0];
    ACombatGridTile* SourceDestination = Fixture.Grid->GetTileAtCoord(FIntPoint(1, 1));
    ACombatGridTile* FriendDestination = Fixture.Grid->GetTileAtCoord(FIntPoint(3, 1));
    const FVector NewHome = SourceDestination->GetActorLocation() + FVector(0.0f, 0.0f, Source->GetActorLocation().Z);
    Source->GetCharacterMovement()->MaxWalkSpeed = 100.0f;
    if (!TestTrue(TEXT("The first participant applies an attack"), Fixture.Submit(0, Fixture.Command(Source, TEXT("Strike"), Enemy))) || !TestTrue(TEXT("The second participant applies a wait"), Fixture.Submit(1, Fixture.Command(Friend, TEXT("Wait")))) || !TestTrue(TEXT("The first participant reserves a move"), Fixture.Move(0, Source, SourceDestination->GridCoord)) || !TestTrue(TEXT("The second participant reserves a distinct move"), Fixture.Move(1, Friend, FriendDestination->GridCoord)) || !TestTrue(TEXT("The first participant readies"), Fixture.Ready(0)) || !TestTrue(TEXT("The last participant locks the staged round"), Fixture.Ready(1))) return false;
    TestTrue(TEXT("The round begins with its reserved SAP stage"), Round->IsPlanningMoveInProgress());
    TestEqual(TEXT("MP timing starts at zero before any SAP movement"), Round->GetView().ElapsedSeconds, 0.0f);
    const FVector MoveStart = Source->GetActorLocation();
    Round->Tick(0.1f);
    TestTrue(TEXT("SAP movement covers 35 centimeters in 0.1 seconds despite a different MaxWalkSpeed"), FMath::IsNearlyEqual(FVector::Dist2D(MoveStart, Source->GetActorLocation()), 35.0, 0.01));
    Source->GetCharacterMovement()->MaxWalkSpeed = 0.0f;
    Source->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetSpeedAttribute(), 40.0f);
    const FVector BeforeAttributeChange = Source->GetActorLocation();
    Round->Tick(0.1f);
    TestTrue(TEXT("Changing Speed and disabling MaxWalkSpeed keeps SAP movement at 350 centimeters per second"), FMath::IsNearlyEqual(FVector::Dist2D(BeforeAttributeChange, Source->GetActorLocation()), 35.0, 0.01) && FMath::IsNearlyEqual(Source->GetVelocity().Size2D(), 350.0, 0.01));
    bool bObservedFirstArrival = false;
    bool bAPClockPaused = true;
    bool bNoEarlyDamage = true;
    bool bFirstArrivalWaited = true;
    for (int32 Step = 0; Step < 600 && Round->IsPlanningMoveInProgress(); ++Step)
    {
        Round->Tick(0.01f);
        if (!Round->IsPlanningMoveInProgress()) break;
        bAPClockPaused &= Round->GetView().ElapsedSeconds == 0.0f;
        bNoEarlyDamage &= Enemy->GetAttributeSet()->GetHP() == 100.0f;
        if (Source->GetCurrentTile() == SourceDestination && Friend->GetCurrentTile() != FriendDestination)
        {
            bObservedFirstArrival = true;
            bFirstArrivalWaited &= Source->GetActorLocation().Equals(NewHome, 2.0f);
        }
    }
    TestTrue(TEXT("SAP movement does not advance the MP simulation clock"), bAPClockPaused);
    TestTrue(TEXT("No attack releases before every SAP movement ends"), bNoEarlyDamage);
    TestTrue(TEXT("The first arrival waits at its new home for the remaining move"), bFirstArrivalWaited);
    if (!TestTrue(TEXT("One participant arrives while the other is still moving"), bObservedFirstArrival) || !TestFalse(TEXT("Every reserved move finishes in bounded time"), Round->IsPlanningMoveInProgress())) return false;
    TestTrue(TEXT("The MP stage starts only after both new homes are occupied"), Source->GetCurrentTile() == SourceDestination && Friend->GetCurrentTile() == FriendDestination && SourceDestination->GetOccupyingUnit() == Source && FriendDestination->GetOccupyingUnit() == Friend);
    TestEqual(TEXT("Completing movement does not release the wound-up attack immediately"), Enemy->GetAttributeSet()->GetHP(), 100.0f);
    TestTrue(TEXT("MP speed delays remain based on the planned Speed values"), FMath::IsNearlyEqual(Round->GetView().Units[0].StartDelay, 0.0f) && FMath::IsNearlyEqual(Round->GetView().Units[1].StartDelay, 2.f) && FMath::IsNearlyEqual(Round->GetView().Units[2].StartDelay, 10.f));
    Round->Tick(0.05f);
    TestTrue(TEXT("The attack approaches its enemy only after the complete movement stage"), !Source->GetActorLocation().Equals(NewHome, 2.0f));
    if (!TestTrue(TEXT("The staged movement and attack round settles"), Fixture.AdvanceUntilNextRound(1))) return false;
    TestEqual(TEXT("The staged attack applies its damage exactly once"), Enemy->GetAttributeSet()->GetHP(), 75.0f);
    TestTrue(TEXT("The attack returns to the home established by its SAP move"), Source->GetActorLocation().Equals(NewHome, 2.0f) && Source->GetCurrentTile() == SourceDestination && Round->GetView().Units[0].HomeCoord == SourceDestination->GridCoord);
    TestTrue(TEXT("The next round clears both old movement reservations"), !Round->GetView().Units[0].bHasMovePlan && !Round->GetView().Units[1].bHasMovePlan);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundMoveFailureTest, "ProjectA.Combat.Round.MovementFailureDoesNotBlockSurvivors", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundMoveFailureTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (int32 Case = 0; Case < 2; ++Case)
    {
        FFixture Fixture;
        if (!TestTrue(TEXT("The failed-movement fixture initializes"), Fixture.Initialize(2))) return false;
        ACombatRoundCoordinator* Round = Fixture.Round;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Friend = Fixture.Humans[1];
        AUnitBase* Enemy = Fixture.Enemies[0];
        ACombatGridTile* Origin = Source->GetCurrentTile();
        const FVector OriginalLocation = Source->GetActorLocation();
        const FCombatRoundCommand FriendCommand = Fixture.Command(Friend, Case == 0 ? FName(TEXT("Wait")) : FName(TEXT("Strike")), Case == 0 ? nullptr : Enemy);
        if (!TestTrue(TEXT("The mover reserves an attack"), Fixture.Submit(0, Fixture.Command(Source, TEXT("Strike"), Enemy))) || !TestTrue(TEXT("The second participant applies its action"), Fixture.Submit(1, FriendCommand)) || !TestTrue(TEXT("The mover reserves an allied destination"), Fixture.Move(0, Source, FIntPoint(1, 1))) || !TestTrue(TEXT("The mover readies"), Fixture.Ready(0)) || !TestTrue(TEXT("The second participant locks the stage"), Fixture.Ready(1))) return false;
        Round->Tick(0.05f);
        if (!TestTrue(TEXT("The failure occurs during actual SAP movement"), Round->IsPlanningMoveInProgress() && !Source->GetActorLocation().Equals(OriginalLocation, 1.0f))) return false;
        if (Case == 0)
        {
            if (!TestNotNull(TEXT("A new occupant blocks the destination after movement starts"), Fixture.AddUnit(FIntPoint(1, 1), ETeam::Player))) return false;
        }
        else Source->Die();
        Round->Tick(0.01f);
        TestFalse(TEXT("A failed or dead mover does not block the MP stage"), Round->IsPlanningMoveInProgress());
        TestTrue(TEXT("The MP stage preserves the failed movement's no-refund explanation"), Round->GetView().Message.ToString().Contains(TEXT("환불")));
        if (Case == 0)
        {
            TestTrue(TEXT("A living failed mover returns to its reserved origin before its attack"), Source->GetActorLocation().Equals(OriginalLocation, 0.1f) && Source->GetCurrentTile() == Origin && Origin->GetOccupyingUnit() == Source);
            TestEqual(TEXT("Failure preserves the already charged movement SAP"), Source->GetCurrentSubActionPoint(), 1);
        }
        else TestTrue(TEXT("The dead mover's planned MP action is cancelled"), Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Cancelled);
        if (!TestTrue(TEXT("Surviving MP actions finish despite the movement failure"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestEqual(TEXT("Exactly the living planned attack applies damage"), Enemy->GetAttributeSet()->GetHP(), 75.0f);
        if (Case == 0) TestTrue(TEXT("The failed mover's attack returns to the restored original home"), Source->GetActorLocation().Equals(OriginalLocation, 2.0f) && Source->GetCurrentTile() == Origin && Round->GetView().Units[0].HomeCoord == Origin->GridCoord);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundLocomotionInputsTest, "ProjectA.Combat.Round.LocomotionAnimationInputs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundLocomotionInputsTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    // Verify the native inputs consumed by the animation blueprint, not animation playback or visual quality.
    // 애니메이션 재생이나 시각 품질이 아니라 애니메이션 블루프린트가 사용하는 네이티브 입력을 검증합니다.
    const auto HasMotionInputs = [](AUnitBase* Unit)
    {
        const UCharacterMovementComponent* Movement = Unit->GetCharacterMovement();
        return Movement->Velocity.SizeSquared2D() > 1.0f && Movement->GetCurrentAcceleration().SizeSquared2D() > 1.0f && FVector::DotProduct(Movement->Velocity, Movement->GetCurrentAcceleration()) > 0.0f;
    };
    const auto HasStoppedInputs = [](AUnitBase* Unit)
    {
        const UCharacterMovementComponent* Movement = Unit->GetCharacterMovement();
        return Movement->Velocity.IsNearlyZero(0.01f) && Movement->GetCurrentAcceleration().IsNearlyZero(0.01f);
    };
    {
        FFixture Fixture;
        if (!TestTrue(TEXT("The locomotion input fixture initializes"), Fixture.Initialize(2))) return false;
        ACombatRoundCoordinator* Round = Fixture.Round;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Friend = Fixture.Humans[1];
        if (!TestTrue(TEXT("The first participant plans an attack"), Fixture.Submit(0, Fixture.Command(Source, TEXT("Strike"), Fixture.Enemies[0]))) || !TestTrue(TEXT("The second participant plans a wait"), Fixture.Submit(1, Fixture.Command(Friend, TEXT("Wait")))) || !TestTrue(TEXT("The first participant reserves SAP movement"), Fixture.Move(0, Source, FIntPoint(1, 1))) || !TestTrue(TEXT("The second participant reserves SAP movement"), Fixture.Move(1, Friend, FIntPoint(3, 1))) || !TestTrue(TEXT("The first participant readies"), Fixture.Ready(0)) || !TestTrue(TEXT("The last participant starts resolution"), Fixture.Ready(1))) return false;
        Round->Tick(0.05f);
        if (!TestTrue(TEXT("SAP movement supplies velocity and forward acceleration together"), Round->IsSAPMovementInProgress() && HasMotionInputs(Source))) return false;
        TestTrue(TEXT("A participant still waiting for SAP movement has stopped inputs"), HasStoppedInputs(Friend));
        for (int32 Step = 0; Step < 200 && Source->GetCurrentTile()->GridCoord != FIntPoint(1, 1); ++Step) Round->Tick(0.01f);
        if (!TestTrue(TEXT("The first mover arrives while another SAP move is pending"), Source->GetCurrentTile()->GridCoord == FIntPoint(1, 1) && Round->IsSAPMovementInProgress())) return false;
        TestTrue(TEXT("Arrival clears both motion inputs while waiting for other movers"), HasStoppedInputs(Source));
        Round->Tick(0.05f);
        TestTrue(TEXT("The next SAP mover receives both motion inputs"), HasMotionInputs(Friend));
        TestTrue(TEXT("The next participant uses the same fixed SAP speed"), FMath::IsNearlyEqual(Friend->GetVelocity().Size2D(), 350.0, 0.01));
        TestTrue(TEXT("The arrived participant stays stopped during the next move"), HasStoppedInputs(Source));
        for (int32 Step = 0; Step < 600 && Round->IsSAPMovementInProgress(); ++Step) Round->Tick(0.01f);
        if (!TestFalse(TEXT("SAP motion settles before the attack phase"), Round->IsSAPMovementInProgress())) return false;
        Round->Tick(0.05f);
        TestTrue(TEXT("MP approach supplies both locomotion inputs"), Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching && HasMotionInputs(Source));
        for (int32 Step = 0; Step < 200 && Round->GetView().Units[0].ActionPhase != ECombatRoundActionPhase::Casting; ++Step) Round->Tick(0.01f);
        if (!TestTrue(TEXT("The attack reaches its windup"), Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Casting)) return false;
        TestTrue(TEXT("Casting clears velocity and acceleration together"), HasStoppedInputs(Source));
        for (int32 Step = 0; Step < 100 && Round->GetView().Units[0].ActionPhase != ECombatRoundActionPhase::Returning; ++Step) Round->Tick(0.01f);
        if (!TestTrue(TEXT("The released attack enters return movement"), Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Returning)) return false;
        Round->Tick(0.01f);
        TestTrue(TEXT("MP return supplies both locomotion inputs"), Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Returning && HasMotionInputs(Source));
        if (!TestTrue(TEXT("The completed return reaches the next planning phase"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestTrue(TEXT("Completed SAP and MP movement leave both participants stopped"), HasStoppedInputs(Source) && HasStoppedInputs(Friend));
    }
    for (int32 Case = 0; Case < 2; ++Case)
    {
        FFixture Fixture;
        if (!TestTrue(TEXT("The interrupted locomotion fixture initializes"), Fixture.Initialize(2))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        if (!TestTrue(TEXT("The mover plans an attack before interruption"), Fixture.Submit(0, Fixture.Command(Source, TEXT("Strike"), Fixture.Enemies[0]))) || !TestTrue(TEXT("The other participant waits before interruption"), Fixture.Submit(1, Fixture.Command(Fixture.Humans[1], TEXT("Wait")))) || !TestTrue(TEXT("The mover reserves its route before interruption"), Fixture.Move(0, Source, FIntPoint(1, 1))) || !TestTrue(TEXT("The mover readies before interruption"), Fixture.Ready(0)) || !TestTrue(TEXT("The other participant locks the movement"), Fixture.Ready(1))) return false;
        Fixture.Round->Tick(0.05f);
        if (!TestTrue(TEXT("Interruption happens with active movement inputs"), Fixture.Round->IsSAPMovementInProgress() && HasMotionInputs(Source))) return false;
        if (Case == 0) Fixture.Round->SuspendRound();
        else Source->Die();
        TestTrue(Case == 0 ? TEXT("Suspension immediately clears velocity and acceleration") : TEXT("Death immediately clears velocity and acceleration"), HasStoppedInputs(Source));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundAuthoredTileAITest, "ProjectA.Combat.Round.AuthoredTileAIPlan", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundAuthoredTileAITest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Skill;
    Skill.Kind = ECombatRoundSkillKind::GroundAttack;
    Skill.Approach = ECombatRoundApproach::Tile;
    Skill.TargetLoss = ECombatRoundTargetLoss::KeepLocation;
    Skill.Power = 10.0f;
    FFixture Fixture;
    if (!TestTrue(TEXT("An enemy with an authored returning tile attack initializes"), Fixture.Initialize(2, 10, &Skill, FIntPoint(2, 3)))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    const FCombatRoundCommand EnemyPlan = Round->GetView().Units.Last().Command;
    const FIntPoint NearestEnemyHome = Fixture.Humans[1]->GetCurrentTile()->GridCoord;
    TestEqual(TEXT("AI chooses its equipped authored attack"), EnemyPlan.SkillId, Fixture.EnemySkillId);
    TestTrue(TEXT("AI targets the nearest opponent rather than the first roster entry"), EnemyPlan.TargetCoord == NearestEnemyHome);
    ACombatGridTile* ApproachTile = Fixture.Grid->GetTileAtCoord(EnemyPlan.DestinationCoord);
    TestTrue(TEXT("AI approaches a vacant tile while preserving the target's return home"), ApproachTile && !ApproachTile->GetOccupyingUnit() && EnemyPlan.DestinationCoord != NearestEnemyHome);
    TestTrue(TEXT("AI plan is ready before human edits"), Round->GetView().Units.Last().bReady);
    FText Error;
    TestTrue(TEXT("The generated enemy plan passes the same planning validation"), Round->CanPlanCommand(EnemyPlan, Error));
    if (!TestTrue(TEXT("Host applies a human wait"), Fixture.Submit(0, Fixture.Command(Fixture.Humans[0], TEXT("Wait"))))) return false;
    TestTrue(TEXT("First human edit leaves the enemy plan fixed"), SameCommand(EnemyPlan, Round->GetView().Units.Last().Command));
    if (!TestTrue(TEXT("Guest applies a human wait"), Fixture.Submit(1, Fixture.Command(Fixture.Humans[1], TEXT("Wait"))))) return false;
    TestTrue(TEXT("Second human edit leaves the enemy plan fixed"), SameCommand(EnemyPlan, Round->GetView().Units.Last().Command));
    if (!TestTrue(TEXT("Host readies the plan"), Fixture.Ready(0)) || !TestTrue(TEXT("Guest readies the plan"), Fixture.Ready(1))) return false;
    TestTrue(TEXT("Authored tile AI command can be locked with the human plans"), Round->GetView().Phase == ECombatRoundPhase::Resolving);
    TestTrue(TEXT("Locking preserves the fixed enemy coordinates"), SameCommand(EnemyPlan, Round->GetView().Units.Last().Command));
    TestEqual(TEXT("Locking charges the authored action cost once"), Fixture.Enemies[0]->GetCurrentMP(), 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundAuthoredAIScopeTest, "ProjectA.Combat.Round.AuthoredAIScope", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundAuthoredAIScopeTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Skill;
    Skill.Kind = ECombatRoundSkillKind::GroundAttack;
    Skill.Approach = ECombatRoundApproach::Tile;
    Skill.bRemainAtDestination = true;
    FFixture Fixture;
    if (!TestTrue(TEXT("Deferred AI tactic fixture initializes"), Fixture.Initialize(1, 10, &Skill))) return false;
    TestTrue(TEXT("Authored resident movement leaves only an internal AI wait"), Fixture.Round->GetView().Units.Last().Command.SkillId.IsNone());
    Skill.SkillId = TEXT("RemovedSupport");
    Skill.Kind = static_cast<ECombatRoundSkillKind>(3);
    Skill.Approach = ECombatRoundApproach::None;
    Skill.bRemainAtDestination = false;
    TestFalse(TEXT("The removed support enum value cannot become a different valid action"), CombatRoundRules::IsValidSkill(Skill));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundPlanOwnershipTest, "ProjectA.Combat.Round.OwnershipRevisionAndLock", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundPlanOwnershipTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    if (!TestTrue(TEXT("Identified two-owner round initializes"), Fixture.Initialize(2))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    const FCombatRoundCommand EnemyPlan = Round->GetView().Units.Last().Command;
    const int32 InitialRevision = Round->GetView().PlanRevision;
    TestFalse(TEXT("Host cannot plan the guest character"), Fixture.Submit(0, Fixture.Command(Fixture.Humans[1], TEXT("Wait"))));
    TestEqual(TEXT("Rejected ownership does not change revision"), Round->GetView().PlanRevision, InitialRevision);
    TestFalse(TEXT("Unknown skills are rejected"), Fixture.Submit(0, Fixture.Command(Fixture.Humans[0], TEXT("UnregisteredSkill"))));
    const FCombatRoundCommand FirstPlan = Fixture.Command(Fixture.Humans[0], TEXT("Wait"));
    if (!TestTrue(TEXT("Owner applies own plan"), Fixture.Submit(0, FirstPlan))) return false;
    FText Error;
    TestFalse(TEXT("Stale revisions cannot overwrite a plan"), Round->SubmitPlan(Fixture.Controllers[0], Round->GetView().CombatId, Round->GetView().RoundNumber, InitialRevision, FirstPlan, Error));
    TestFalse(TEXT("Another combat identity is rejected"), Round->SubmitPlan(Fixture.Controllers[0], FGuid::NewGuid(), Round->GetView().RoundNumber, Round->GetView().PlanRevision, FirstPlan, Error));
    if (!TestTrue(TEXT("Guest applies own plan"), Fixture.Submit(1, Fixture.Command(Fixture.Humans[1], TEXT("Wait")))) || !TestTrue(TEXT("Host becomes ready"), Fixture.Ready(0))) return false;
    TestTrue(TEXT("Host readiness is visible"), Round->GetView().Units[0].bReady);
    if (!TestTrue(TEXT("A ready owner can edit its own plan"), Fixture.Submit(0, FirstPlan))) return false;
    TestFalse(TEXT("The editing owner's readiness is invalidated"), Round->GetView().Units[0].bReady);
    if (!TestTrue(TEXT("The editing owner can ready again"), Fixture.Ready(0)) || !TestTrue(TEXT("Guest edits its own plan"), Fixture.Submit(1, Fixture.Command(Fixture.Humans[1], TEXT("Wait"))))) return false;
    TestTrue(TEXT("Earlier teammate readiness is preserved"), Round->GetView().Units[0].bReady && !Round->GetView().Units[1].bReady);
    TestTrue(TEXT("Human edits never change the fixed enemy command"), SameCommand(EnemyPlan, Round->GetView().Units.Last().Command));
    if (!Fixture.Ready(1)) return false;
    TestTrue(TEXT("All ready transitions to real-time resolution"), Round->GetView().Phase == ECombatRoundPhase::Resolving);
    TestFalse(TEXT("Locked plans reject even current-revision edits"), Fixture.Submit(0, Fixture.Command(Fixture.Humans[0], TEXT("Strike"), Fixture.Enemies[0])));
    TestTrue(TEXT("Highest speed begins at zero"), Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Complete);
    Fixture.AdvanceSeconds(1.99f);
    TestTrue(TEXT("Two speed points preserve a two-second delay"), Round->GetView().Units[1].ActionPhase == ECombatRoundActionPhase::Waiting);
    Round->Tick(0.02f);
    TestTrue(TEXT("Slower action begins after its configured delay"), Round->GetView().Units[1].ActionPhase == ECombatRoundActionPhase::Complete);
    TestTrue(TEXT("Resolution does not mutate the locked command"), SameCommand(FirstPlan, Round->GetView().Units[0].Command));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundSpeedScheduleTest, "ProjectA.Combat.Round.SpeedSchedulesRoundActions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundSpeedScheduleTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    if (!TestTrue(TEXT("The ten versus five Speed fixture initializes"), Fixture.Initialize(1, 5.0f, nullptr, FIntPoint(0, 3), 1, nullptr, 10.0f))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* Human = Fixture.Humans[0];
    AUnitBase* Enemy = Fixture.Enemies[0];
    TestEqual(TEXT("One human Speed point provides one combat speed point"), Human->GetCombatSpeed(), 10.0f);
    TestEqual(TEXT("Enemy combat speed uses its own Speed"), Enemy->GetCombatSpeed(), 5.0f);
    TestEqual(TEXT("The planning view exposes human Speed as speed"), Round->GetView().Units[0].Speed, 10.0f);
    TestEqual(TEXT("The planning view exposes enemy Speed as speed"), Round->GetView().Units[1].Speed, 5.0f);
    TestEqual(TEXT("The fastest planned action starts immediately"), Round->GetView().Units[0].StartDelay, 0.0f);
    TestEqual(TEXT("A five-point Speed difference schedules five seconds"), Round->GetView().Units[1].StartDelay, 5.f);

    // Attribute changes take effect in the next planning snapshot, preserving already scheduled actions.
    // 어트리뷰트 변경은 다음 계획 스냅샷에 반영하여 이미 예약한 행동 시각을 유지합니다.
    Human->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetSpeedAttribute(), 21.25f);
    TestEqual(TEXT("Live combat speed preserves fractional Speed"), Human->GetCombatSpeed(), 21.25f);
    if (!TestTrue(TEXT("The owner submits a wait through the public planning API"), Fixture.Submit(0, Fixture.Command(Human, TEXT("Wait")))) || !TestTrue(TEXT("The owner locks the planned actions"), Fixture.Ready(0))) return false;
    TestEqual(TEXT("Planning edits do not replace the human speed snapshot"), Round->GetView().Units[0].Speed, 10.0f);
    TestTrue(TEXT("The scheduled fastest wait completes at time zero"), Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Complete);
    TestTrue(TEXT("The slower enemy remains scheduled"), Round->GetView().Units[1].ActionPhase == ECombatRoundActionPhase::Waiting);
    Enemy->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetSpeedAttribute(), 10.0f);
    Fixture.AdvanceSeconds(4.99f);
    TestEqual(TEXT("Resolution keeps the original enemy speed snapshot"), Round->GetView().Units[1].Speed, 5.0f);
    TestEqual(TEXT("Resolution keeps the original five-second start time"), Round->GetView().Units[1].StartDelay, 5.f);
    TestTrue(TEXT("The enemy has not started before its five-second deadline"), Round->GetView().RoundNumber == 1 && Round->GetView().Units[1].ActionPhase == ECombatRoundActionPhase::Waiting);
    Round->Tick(0.02f);
    if (!TestTrue(TEXT("The enemy wait settles the round immediately after its original deadline"), Round->GetView().RoundNumber == 2 && Round->GetView().Phase == ECombatRoundPhase::Planning)) return false;
    TestEqual(TEXT("The next planning snapshot keeps all fractional human Speed"), Round->GetView().Units[0].Speed, 21.25f);
    TestEqual(TEXT("The next planning snapshot includes the enemy Speed change"), Round->GetView().Units[1].Speed, 10.0f);
    TestEqual(TEXT("Fractional Speed contributes to the next scheduled delay"), Round->GetView().Units[1].StartDelay, 11.25f);
    if (!TestTrue(TEXT("The owner submits the next wait"), Fixture.Submit(0, Fixture.Command(Human, TEXT("Wait")))) || !TestTrue(TEXT("The next round locks successfully"), Fixture.Ready(0))) return false;
    Fixture.AdvanceSeconds(11.24f);
    TestTrue(TEXT("Fractional speed is not truncated to an earlier eleven-second action"), Round->GetView().RoundNumber == 2 && Round->GetView().Units[1].ActionPhase == ECombatRoundActionPhase::Waiting);
    Round->Tick(0.02f);
    TestTrue(TEXT("The next action starts on the simulation step after 11.25 seconds"), Round->GetView().RoundNumber == 3 && Round->GetView().Phase == ECombatRoundPhase::Planning);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundStandaloneCompanionsTest, "ProjectA.Combat.Round.StandaloneCompanionsKeepAIControl", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundStandaloneCompanionsTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    if (!TestTrue(TEXT("One local owner starts with a selected character and an AI companion"), Fixture.InitializeStandalone(false))) return false;
    AUnitBase* Companion = Fixture.Humans[0];
    AUnitBase* Human = Fixture.Humans[1];
    UCombatActionAuthority* Authority = Fixture.Combat->GetActionAuthority();
    const FGuid CompanionCharacter = Authority->GetCharacterId(Companion);
    const FRunAccountId CompanionOwner = Authority->GetOwnerAccountId(Companion);
    TestTrue(TEXT("Both characters retain the same original owner"), CompanionOwner == Authority->GetOwnerAccountId(Human));
    TestTrue(TEXT("Only the explicitly selected later slot is directly controllable"), Authority->CanControllerControl(Fixture.Controllers[0], Human) && !Authority->CanControllerControl(Fixture.Controllers[0], Companion));
    TestTrue(TEXT("The companion already has a ready AI plan before player input"), Fixture.Round->GetView().Units[0].OwnerSlot == 0 && Fixture.Round->GetView().Units[0].bReady);
    TestEqual(TEXT("The selected character belongs to the sole input participant"), Fixture.Round->GetView().Units[1].OwnerSlot, 1);
    const FCombatRoundCommand CompanionPlan = Fixture.Round->GetView().Units[0].Command;
    const int32 Revision = Fixture.Round->GetView().PlanRevision;
    TestFalse(TEXT("The original owner cannot submit commands for an AI companion"), Fixture.Submit(0, Fixture.Command(Companion, TEXT("Wait"))));
    TestTrue(TEXT("Rejected companion input preserves its AI plan and revision"), SameCommand(CompanionPlan, Fixture.Round->GetView().Units[0].Command) && Fixture.Round->GetView().PlanRevision == Revision);
    if (!TestTrue(TEXT("The player submits only the selected character's wait"), Fixture.Submit(0, Fixture.Command(Human, TEXT("Wait")))) || !TestTrue(TEXT("One human readiness resolves the entire party"), Fixture.Ready(0))) return false;
    if (!TestTrue(TEXT("The first round settles through the real AI action"), Fixture.AdvanceUntilNextRound(1))) return false;
    TestEqual(TEXT("The companion independently damages the opposing team once"), Fixture.Enemies[0]->GetAttributeSet()->GetHP(), 93.0f);

    Human->Die();
    Fixture.Round->Tick(0.01f);
    TestTrue(TEXT("Surviving AI starts the next round without readiness from the dead character"), Fixture.Round->GetView().Phase == ECombatRoundPhase::Resolving);
    TestFalse(TEXT("Death never transfers human input to the companion"), Authority->CanControllerControl(Fixture.Controllers[0], Companion));
    if (!TestTrue(TEXT("AI-only survivors complete another round without human input"), Fixture.AdvanceUntilNextRound(2))) return false;
    TestEqual(TEXT("The surviving companion continues attacking once per round"), Fixture.Enemies[0]->GetAttributeSet()->GetHP(), 86.0f);
    TestTrue(TEXT("Continued AI combat preserves original character ownership"), Authority->GetCharacterId(Companion) == CompanionCharacter && Authority->GetOwnerAccountId(Companion) == CompanionOwner && CastChecked<APlayerUnit>(Companion)->IsServerAIControlled());

    // A following encounter omits the dead selected actor but must not promote another party member.
    // 다음 전투에서 사망한 선택 액터가 생성되지 않아도 다른 파티원을 인간 조작으로 승격하지 않습니다.
    FFixture FollowingEncounter;
    if (!TestTrue(TEXT("A fresh encounter initializes with the chosen character already dead"), FollowingEncounter.InitializeStandalone(true))) return false;
    TestNull(TEXT("The dead selected character is not spawned"), FollowingEncounter.Humans[1]);
    TestTrue(TEXT("The fresh companion retains AI control with no input owner slot"), CastChecked<APlayerUnit>(FollowingEncounter.Humans[0])->IsServerAIControlled() && FollowingEncounter.Round->GetView().Units[0].OwnerSlot == 0);
    TestFalse(TEXT("The local owner still cannot command the fresh AI actor"), FollowingEncounter.Combat->GetActionAuthority()->CanControllerControl(FollowingEncounter.Controllers[0], FollowingEncounter.Humans[0]));
    if (!TestTrue(TEXT("The next encounter progresses with no living human input character"), FollowingEncounter.AdvanceUntilNextRound(1))) return false;
    TestEqual(TEXT("A fresh AI-only encounter still executes the companion's attack"), FollowingEncounter.Enemies[0]->GetAttributeSet()->GetHP(), 93.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundMovementTest, "ProjectA.Combat.Round.ActualApproachAndReturn", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundMovementTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    if (!TestTrue(TEXT("Round initializes"), Fixture.Initialize())) return false;
    AUnitBase* Source = Fixture.Humans[0];
    AUnitBase* Target = Fixture.Enemies[0];
    const FVector Origin = Source->GetActorLocation();
    const FRotator OriginalRotation(0.0f, 37.0f, 0.0f);
    Source->SetActorRotation(OriginalRotation);
    ACombatGridTile* Home = Source->GetCurrentTile();
    if (!Fixture.Submit(0, Fixture.Command(Source, TEXT("Strike"), Target)) || !Fixture.Ready(0)) return false;
    Fixture.Round->Tick(0.25f);
    TestTrue(TEXT("Approach changes the authoritative world position"), FVector::Dist2D(Origin, Source->GetActorLocation()) > 50.0f);
    TestFalse(TEXT("Approach turns away from the saved home facing"), Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
    TestFalse(TEXT("Approach exposes actual movement velocity"), Source->GetVelocity().IsNearlyZero());
    TestEqual(TEXT("Home remains reserved during the attack excursion"), Source->GetCurrentTile(), Home);
    TestTrue(TEXT("Melee has not damaged a distant target before approach and windup"), FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 100.0f));
    if (!TestTrue(TEXT("The round waits through attack and return"), Fixture.AdvanceUntilNextRound(1))) return false;
    TestTrue(TEXT("The survivor physically returns home"), FVector::Dist2D(Origin, Source->GetActorLocation()) <= 2.0f);
    TestTrue(TEXT("Returning restores the rotation captured when the plan was locked"), Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
    TestTrue(TEXT("Returning clears the movement velocity"), Source->GetVelocity().IsNearlyZero());
    TestTrue(TEXT("Actual close-range hit applies damage"), Target->GetAttributeSet()->GetHP() < 100.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundDeadTargetRetargetTest, "ProjectA.Combat.Round.DeadTargetRetargetBeforeRelease", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundDeadTargetRetargetTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (int32 Case = 0; Case < 4; ++Case)
    {
        const FString Context = Case == 0 ? TEXT("Death during approach") : Case == 1 ? TEXT("Death during casting") : Case == 2 ? TEXT("Death before projectile release") : TEXT("Repeated target death");
        FCombatRoundSkill Skill;
        Skill.Kind = Case == 2 ? ECombatRoundSkillKind::Projectile : ECombatRoundSkillKind::Melee;
        Skill.Approach = Case == 2 ? ECombatRoundApproach::None : ECombatRoundApproach::Unit;
        Skill.TargetLoss = Case == 2 ? ECombatRoundTargetLoss::KeepLocation : ECombatRoundTargetLoss::Cancel;
        Skill.WindupSeconds = 0.2f;
        Skill.Power = 17.f;
        FFixture Fixture;
        if (!TestTrue(Context + TEXT(" initializes"), Fixture.Initialize(2, 10.f, nullptr, FIntPoint(0, 3), 3, &Skill))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Friend = Fixture.Humans[1];
        AUnitBase* Original = Fixture.Enemies[0];
        AUnitBase* Farther = Fixture.Enemies[1];
        AUnitBase* Nearest = Fixture.Enemies[2];
        AUnitBase* OtherCombat = Fixture.AddUnit(FIntPoint(3, 2), ETeam::Enemy);
        if (!TestNotNull(Context + TEXT(" has an external combat enemy"), OtherCombat)) return false;
        OtherCombat->UnitIndex = Nearest->UnitIndex;
        const FVector Origin = Source->GetActorLocation();
        const FRotator Facing(0.f, 37.f, 0.f);
        Source->SetActorRotation(Facing);
        ACombatGridTile* Home = Source->GetCurrentTile();
        // Reverse roster and home-distance order so only the current world position selects the right replacement.
        // 명단과 홈 거리 순서를 뒤집어 현재 월드 좌표로만 올바른 대체 대상을 선택할 수 있게 합니다.
        Farther->SetActorLocation(Origin + FVector(1200.f, 100.f, 0.f), false);
        Nearest->SetActorLocation(Origin + FVector(650.f, 100.f, 0.f), false);
        const FCombatRoundCommand OriginalCommand = Fixture.Command(Source, Fixture.HumanSkillId, Original);
        if (!TestTrue(Context + TEXT(" submits"), Fixture.Submit(0, OriginalCommand)) || !TestTrue(Context + TEXT(" locks both owners"), Fixture.Ready(0) && Fixture.Ready(1))) return false;
        if (Case == 1)
        {
            for (int32 Step = 0; Step < 200 && Fixture.Round->GetView().Units[0].ActionPhase != ECombatRoundActionPhase::Casting; ++Step) Fixture.Round->Tick(0.01f);
            if (!TestTrue(Context + TEXT(" reaches the original casting position"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Casting)) return false;
            Fixture.Round->Tick(0.15f);
        }
        else
        {
            Fixture.Round->Tick(0.05f);
        }
        Friend->SetActorLocation(Source->GetActorLocation() + FVector(15.f, 0.f, 0.f), false);
        OtherCombat->SetActorLocation(Source->GetActorLocation() + FVector(10.f, 0.f, 0.f), false);
        Original->Die();
        const float OriginalHP = Original->GetAttributeSet()->GetHP();
        const FVector BeforeRetarget = Source->GetActorLocation();
        Fixture.Round->Tick(0.01f);
        TestTrue(Context + TEXT(" preserves the locked command for replay"), SameCommand(OriginalCommand, Fixture.Round->GetView().Units[0].Command));
        TestTrue(Context + TEXT(" keeps the one paid MP and untouched SAP"), Source->GetCurrentMP() == 1 && Source->GetCurrentSubActionPoint() == 2);
        TestEqual(Context + TEXT(" applies no remote damage at target replacement"), Nearest->GetAttributeSet()->GetHP(), 100.f);
        if (Case != 2)
        {
            TestTrue(Context + TEXT(" moves toward the replacement before restarting windup"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching && Source->GetActorLocation().X > BeforeRetarget.X);
            TestEqual(Context + TEXT(" retains the original home reservation"), Source->GetCurrentTile(), Home);
        }
        AUnitBase* FinalTarget = Nearest;
        float NearestHP = 100.f;
        if (Case == 3)
        {
            Nearest->Die();
            NearestHP = Nearest->GetAttributeSet()->GetHP();
            FinalTarget = Farther;
            Fixture.Round->Tick(0.01f);
            TestTrue(TEXT("A second target loss continues approach without a second cost"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching && Source->GetCurrentMP() == 1);
        }
        if (Case != 2)
        {
            for (int32 Step = 0; Step < 500 && Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching; ++Step) Fixture.Round->Tick(0.01f);
            if (!TestTrue(Context + TEXT(" reaches a new casting position"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Casting)) return false;
            Fixture.Round->Tick(0.15f);
            TestEqual(Context + TEXT(" waits a full new windup rather than reusing elapsed casting time"), FinalTarget->GetAttributeSet()->GetHP(), 100.f);
        }
        for (int32 Step = 0; Step < 200 && FinalTarget->GetAttributeSet()->GetHP() == 100.f; ++Step) Fixture.Round->Tick(0.01f);
        TestEqual(Context + TEXT(" damages the closest living valid enemy once"), FinalTarget->GetAttributeSet()->GetHP(), 83.f);
        if (!TestTrue(Context + TEXT(" completes and returns"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestTrue(Context + TEXT(" restores home position, reservation and facing"), Source->GetActorLocation().Equals(Origin, 2.f) && Source->GetCurrentTile() == Home && Source->GetActorRotation().Equals(Facing, 0.1f));
        TestTrue(Context + TEXT(" excludes the corpse, ally and another combat roster"), Original->GetAttributeSet()->GetHP() == OriginalHP && Friend->GetAttributeSet()->GetHP() == 100.f && OtherCombat->GetAttributeSet()->GetHP() == 100.f);
        TestEqual(Context + TEXT(" never damages the farther or newly dead alternative"), (Case == 3 ? Nearest : Farther)->GetAttributeSet()->GetHP(), Case == 3 ? NearestHP : 100.f);
        TestEqual(Context + TEXT(" never repeats the final hit during recovery or return"), FinalTarget->GetAttributeSet()->GetHP(), 83.f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundDeadTargetWithoutReplacementTest, "ProjectA.Combat.Round.DeadTargetWithoutReplacementReturns", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundDeadTargetWithoutReplacementTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    if (!TestTrue(TEXT("The final-target fixture initializes"), Fixture.Initialize())) return false;
    AUnitBase* Source = Fixture.Humans[0];
    AUnitBase* Target = Fixture.Enemies[0];
    const FVector Origin = Source->GetActorLocation();
    const FRotator Facing(0.f, 37.f, 0.f);
    Source->SetActorRotation(Facing);
    if (!Fixture.Submit(0, Fixture.Command(Source, TEXT("Strike"), Target)) || !Fixture.Ready(0)) return false;
    Fixture.Round->Tick(0.25f);
    if (!TestTrue(TEXT("The attack leaves home before the last target dies"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching && FVector::Dist2D(Origin, Source->GetActorLocation()) > 50.f)) return false;
    Target->Die();
    const float DeadHP = Target->GetAttributeSet()->GetHP();
    Fixture.Round->Tick(0.01f);
    TestTrue(TEXT("No eligible replacement cancels the unreleased attack and returns"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Returning);
    TestEqual(TEXT("An unsuccessful replacement does not charge MP for the free Strike"), Source->GetCurrentMP(), 2);
    for (int32 Step = 0; Step < 200 && Fixture.Round->IsRoundSessionActive(); ++Step) Fixture.Round->Tick(0.01f);
    TestTrue(TEXT("Combat finishes after the surviving caster returns"), Fixture.Round->GetView().Phase == ECombatRoundPhase::Finished && Source->GetActorLocation().Equals(Origin, 2.f) && Source->GetActorRotation().Equals(Facing, 0.1f));
    TestEqual(TEXT("The dead target never receives the cancelled damage"), Target->GetAttributeSet()->GetHP(), DeadHP);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundTargetLossPreservationTest, "ProjectA.Combat.Round.TargetLossPreservesGroundAndReleasedProjectile", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundTargetLossPreservationTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (int32 Case = 0; Case < 2; ++Case)
    {
        const bool bGround = Case == 0;
        const FString Context = bGround ? TEXT("Ground location") : TEXT("Released homing projectile");
        FCombatRoundSkill Skill;
        Skill.Kind = bGround ? ECombatRoundSkillKind::GroundAttack : ECombatRoundSkillKind::Projectile;
        Skill.Approach = ECombatRoundApproach::None;
        Skill.TargetLoss = ECombatRoundTargetLoss::KeepLocation;
        Skill.bHoming = !bGround;
        Skill.WindupSeconds = 0.2f;
        Skill.Power = 17.f;
        Skill.HitRange = 100.f;
        Skill.ProjectileSpeed = 200.f;
        FFixture Fixture;
        if (!TestTrue(Context + TEXT(" initializes"), Fixture.Initialize(1, 10.f, nullptr, FIntPoint(0, 3), 3, &Skill))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Original = Fixture.Enemies[0];
        AUnitBase* AtOriginalLocation = Fixture.Enemies[1];
        AUnitBase* Nearest = Fixture.Enemies[2];
        AtOriginalLocation->SetActorLocation(Original->GetActorLocation() + FVector(50.f, 0.f, 0.f), false);
        Nearest->SetActorLocation(Source->GetActorLocation() + FVector(100.f, 100.f, 0.f), false);
        if (!Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Original)) || !Fixture.Ready(0)) return false;
        if (bGround)
        {
            Fixture.Round->Tick(0.05f);
        }
        else
        {
            for (int32 Step = 0; Step < 30 && Fixture.Round->GetView().PendingProjectiles == 0; ++Step) Fixture.Round->Tick(0.01f);
            if (!TestEqual(TEXT("The projectile is already airborne before target death"), Fixture.Round->GetView().PendingProjectiles, 1)) return false;
        }
        Original->Die();
        const float DeadHP = Original->GetAttributeSet()->GetHP();
        if (!bGround)
        {
            Fixture.Round->Tick(0.1f);
            for (TActorIterator<ACombatRoundProjectile> It(Fixture.World.Get()); It; ++It)
            {
                TestTrue(TEXT("The released projectile continues along its original aim rather than turning to the nearby enemy"), FMath::IsNearlyZero(It->GetActorLocation().X, 0.01f) && It->GetActorLocation().Y > Source->GetActorLocation().Y);
            }
        }
        if (!TestTrue(Context + TEXT(" resolves into the next planning phase"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestEqual(Context + TEXT(" does not acquire the nearby replacement"), Nearest->GetAttributeSet()->GetHP(), 100.f);
        TestEqual(Context + TEXT(" preserves its original damage eligibility"), AtOriginalLocation->GetAttributeSet()->GetHP(), bGround ? 83.f : 100.f);
        TestEqual(Context + TEXT(" never damages the corpse"), Original->GetAttributeSet()->GetHP(), DeadHP);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundUnitApproachTrackingTest, "ProjectA.Combat.Round.UnitApproachStopsWithinReach", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundUnitApproachTrackingTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (int32 Case = 0; Case < 2; ++Case)
    {
        const FString Context = Case == 0 ? TEXT("Target already within reach") : TEXT("Moving target enters reach");
        FCombatRoundSkill Skill;
        Skill.WindupSeconds = 0.2f;
        FFixture Fixture;
        if (!TestTrue(Context + TEXT(" initializes"), Fixture.Initialize(1, 10.f, nullptr, FIntPoint(0, 3), 1, &Skill))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Target = Fixture.Enemies[0];
        const FVector Origin = Source->GetActorLocation();
        ACombatGridTile* Home = Source->GetCurrentTile();
        if (Case == 0) Target->SetActorLocation(Origin + FVector(0.f, 80.f, 0.f), false);
        if (!TestTrue(Context + TEXT(" submits"), Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Target))) || !TestTrue(Context + TEXT(" locks"), Fixture.Ready(0))) return false;
        if (Case == 1)
        {
            Fixture.Round->Tick(0.1f);
            if (!TestTrue(TEXT("The initial distant target requires approach"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching)) return false;
            Target->SetActorLocation(Source->GetActorLocation() + FVector(250.f, 0.f, 0.f), false);
            const FVector BeforeTracking = Source->GetActorLocation();
            Fixture.Round->Tick(0.05f);
            TestTrue(TEXT("Approach follows the target's current position instead of its reserved tile"), Source->GetActorLocation().X > BeforeTracking.X && FMath::IsNearlyEqual(Source->GetActorLocation().Y, BeforeTracking.Y, 0.01));
            Target->SetActorLocation(Source->GetActorLocation() + FVector(80.f, 0.f, 0.f), false);
        }
        const FVector CastLocation = Source->GetActorLocation();
        Fixture.Round->Tick(0.01f);
        if (!TestTrue(Context + TEXT(" starts casting without retreating to a fixed separation"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Casting && Source->GetActorLocation().Equals(CastLocation, 0.01f))) return false;
        TestTrue(Context + TEXT(" stops locomotion and retains the reserved home"), Source->GetVelocity().IsNearlyZero() && Source->GetCurrentTile() == Home);
        TestEqual(Context + TEXT(" preserves windup before damage"), Target->GetAttributeSet()->GetHP(), 100.f);
        for (int32 Step = 0; Step < 30 && Target->GetAttributeSet()->GetHP() == 100.f; ++Step) Fixture.Round->Tick(0.01f);
        TestEqual(Context + TEXT(" releases exactly one close-range hit before returning"), Target->GetAttributeSet()->GetHP(), 75.f);
        if (!TestTrue(Context + TEXT(" settles into the next round"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestTrue(Context + TEXT(" returns to the original home without repeating damage"), Source->GetActorLocation().Equals(Origin, 2.f) && Source->GetCurrentTile() == Home && Target->GetAttributeSet()->GetHP() == 75.f);
    }
    FCombatRoundSkill EnemySkill;
    EnemySkill.HitRange = 100.f;
    EnemySkill.WindupSeconds = 3.f;
    FCombatRoundSkill HumanSkill;
    HumanSkill.WindupSeconds = 0.2f;
    FFixture Mutual;
    if (!TestTrue(TEXT("Two melee attackers with different start delays initialize"), Mutual.Initialize(1, 20.f, &EnemySkill, FIntPoint(0, 3), 1, &HumanSkill, 18.f))) return false;
    AUnitBase* Human = Mutual.Humans[0];
    AUnitBase* Enemy = Mutual.Enemies[0];
    const FVector HumanOrigin = Human->GetActorLocation();
    const FVector EnemyOrigin = Enemy->GetActorLocation();
    if (!TestTrue(TEXT("The slower unit submits its attack"), Mutual.Submit(0, Mutual.Command(Human, Mutual.HumanSkillId, Enemy))) || !TestTrue(TEXT("Both melee plans lock"), Mutual.Ready(0))) return false;
    for (int32 Step = 0; Step < 210 && Mutual.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Waiting; ++Step) Mutual.Round->Tick(0.01f);
    TestTrue(TEXT("The faster opponent approaches and casts first"), Mutual.Round->GetView().Units[1].ActionPhase == ECombatRoundActionPhase::Casting && FVector::Dist2D(EnemyOrigin, Enemy->GetActorLocation()) > 500.f);
    TestTrue(TEXT("The delayed attacker casts in place when the opponent has already approached"), Mutual.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Casting && Human->GetActorLocation().Equals(HumanOrigin, 0.01f));
    if (!TestTrue(TEXT("Mutual attacks settle through their separate windups and returns"), Mutual.AdvanceUntilNextRound(1))) return false;
    TestTrue(TEXT("Both attacks release once and both survivors retain their original homes"), Human->GetAttributeSet()->GetHP() == 75.f && Enemy->GetAttributeSet()->GetHP() == 75.f && Human->GetActorLocation().Equals(HumanOrigin, 2.f) && Enemy->GetActorLocation().Equals(EnemyOrigin, 2.f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundMeleeSpeedTest, "ProjectA.Combat.Round.MeleeMovementUsesRoundSpeed", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundMeleeSpeedTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill BoundarySkill;
    TestEqual(TEXT("Fractional round speed preserves fractional melee movement"), CombatRoundRules::AttackMoveSpeed(BoundarySkill, 10.5f), 358.75f);
    TestEqual(TEXT("Extreme finite round speed is bounded before conversion to float"), CombatRoundRules::AttackMoveSpeed(BoundarySkill, std::numeric_limits<float>::max()), 100000.0f);
    for (float InvalidSpeed : {-1.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        TestEqual(TEXT("Negative or nonfinite round speed retains the zero-speed movement floor"), CombatRoundRules::AttackMoveSpeed(BoundarySkill, InvalidSpeed), 175.0f);
    }

    // Measure authoritative displacement over fixed elapsed time instead of reproducing the speed formula.
    // 속도 수식을 다시 계산하지 않고 정해진 경과 시간 동안의 서버 실제 이동 거리를 측정합니다.
    const float RoundSpeeds[] = {0.0f, 5.0f, 10.0f, 10.0f};
    const double ExpectedDistances[] = {17.5, 26.25, 35.0, 70.0};
    for (int32 Case = 0; Case < UE_ARRAY_COUNT(RoundSpeeds); ++Case)
    {
        const bool bGroundAttack = Case == 3;
        const FString Context = bGroundAttack ? TEXT("Non-melee tile movement") : FString::Printf(TEXT("Melee speed %.0f"), RoundSpeeds[Case]);
        FCombatRoundSkill Skill;
        Skill.MoveSpeed = 700.0f;
        if (bGroundAttack)
        {
            Skill.Kind = ECombatRoundSkillKind::GroundAttack;
            Skill.Approach = ECombatRoundApproach::Tile;
            Skill.HitRange = 1000.0f;
        }
        FFixture Fixture;
        if (!TestTrue(Context + TEXT(" initializes"), Fixture.Initialize(1, 0.0f, nullptr, FIntPoint(0, 3), 1, &Skill, RoundSpeeds[Case]))) return false;
        ACombatRoundCoordinator* Round = Fixture.Round;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Target = Fixture.Enemies[0];
        ACombatGridTile* Home = Source->GetCurrentTile();
        const FVector Origin = Source->GetActorLocation();
        FCombatRoundCommand Command = Fixture.Command(Source, Fixture.HumanSkillId, Target);
        if (bGroundAttack) Command.DestinationCoord = FIntPoint(0, 1);
        if (!TestTrue(Context + TEXT(" submits"), Fixture.Submit(0, Command)) || !TestTrue(Context + TEXT(" locks"), Fixture.Ready(0))) return false;
        Round->Tick(0.1f);
        TestTrue(Context + TEXT(" covers its expected approach distance in 0.1 seconds"), FMath::IsNearlyEqual(FVector::Dist2D(Origin, Source->GetActorLocation()), ExpectedDistances[Case], 0.01));
        TestTrue(Context + TEXT(" keeps damage behind approach and windup"), Target->GetAttributeSet()->GetHP() == 100.0f && Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching);
        if (Case == 2)
        {
            Source->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetSpeedAttribute(), 20.0f);
            const FVector BeforeChange = Source->GetActorLocation();
            Round->Tick(0.1f);
            TestEqual(TEXT("Live Speed changes immediately while the round snapshot stays fixed"), Source->GetCombatSpeed(), 20.0f);
            TestEqual(TEXT("The active round retains its planned speed"), Round->GetView().Units[0].Speed, 10.0f);
            TestTrue(TEXT("Changing Speed mid-approach does not accelerate the active movement"), FMath::IsNearlyEqual(FVector::Dist2D(BeforeChange, Source->GetActorLocation()), 35.0, 0.01));
        }
        for (int32 Step = 0; Step < 400 && Round->GetView().Phase == ECombatRoundPhase::Resolving && Round->GetView().Units[0].ActionPhase != ECombatRoundActionPhase::Returning; ++Step) Round->Tick(0.01f);
        if (!TestTrue(Context + TEXT(" releases one attack before returning"), Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Returning && Target->GetAttributeSet()->GetHP() == 75.0f)) return false;
        const FVector ReturnStart = Source->GetActorLocation();
        Round->Tick(0.1f);
        TestTrue(Context + TEXT(" uses the same planned speed for 0.1 seconds of return"), FMath::IsNearlyEqual(FVector::Dist2D(ReturnStart, Source->GetActorLocation()), ExpectedDistances[Case], 0.01));
        TestTrue(Context + TEXT(" moves toward its reserved home during return"), FVector::DistSquared2D(Origin, Source->GetActorLocation()) < FVector::DistSquared2D(Origin, ReturnStart));
        if (!TestTrue(Context + TEXT(" settles into the next round"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestTrue(Context + TEXT(" returns to the original tile with one damage application"), Source->GetCurrentTile() == Home && Source->GetActorLocation().Equals(Origin, 2.0f) && Target->GetAttributeSet()->GetHP() == 75.0f);
        if (Case == 2)
        {
            TestEqual(TEXT("The next planning snapshot adopts the changed Speed"), Round->GetView().Units[0].Speed, 20.0f);
            if (!TestTrue(TEXT("The next melee plan submits"), Fixture.Submit(0, Command)) || !TestTrue(TEXT("The next melee round locks"), Fixture.Ready(0))) return false;
            const FVector NextOrigin = Source->GetActorLocation();
            Round->Tick(0.1f);
            TestTrue(TEXT("The next round travels 52.5 units in 0.1 seconds at speed 20"), FMath::IsNearlyEqual(FVector::Dist2D(NextOrigin, Source->GetActorLocation()), 52.5, 0.01));
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundReturnFacingTest, "ProjectA.Combat.Round.ReturnFacingBoundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundReturnFacingTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (int32 Case = 0; Case < 4; ++Case)
    {
        const FString Context = Case == 0 ? TEXT("Enemy return") : Case == 1 ? TEXT("Stationary projectile") : Case == 2 ? TEXT("Return timeout") : TEXT("Resident movement");
        FCombatRoundSkill Skill;
        Skill.Kind = Case == 1 ? ECombatRoundSkillKind::Projectile : Case == 3 ? ECombatRoundSkillKind::GroundAttack : ECombatRoundSkillKind::Melee;
        Skill.Approach = Case == 1 ? ECombatRoundApproach::None : Case == 3 ? ECombatRoundApproach::Tile : ECombatRoundApproach::Unit;
        Skill.bRemainAtDestination = Case == 3;
        Skill.WindupSeconds = 0.2f;
        Skill.Power = 5.0f;
        Skill.HitRange = Case == 3 ? 500.0f : 150.0f;
        Skill.ProjectileSpeed = 1000.0f;
        FFixture Fixture;
        if (!TestTrue(Context + TEXT(" initializes"), Fixture.Initialize(1, 20, Case == 0 ? &Skill : nullptr, FIntPoint(0, 3), 1, Case == 0 ? nullptr : &Skill))) return false;
        AUnitBase* Source = Case == 0 ? Fixture.Enemies[0] : Fixture.Humans[0];
        AUnitBase* Target = Case == 0 ? Fixture.Humans[0] : Fixture.Enemies[0];
        const int32 SourceIndex = Case == 0 ? 1 : 0;
        const FVector Origin = Source->GetActorLocation();
        const FRotator OriginalRotation(0.0f, Case == 0 ? -143.0f : 37.0f, 0.0f);
        Source->SetActorRotation(OriginalRotation);
        ACombatGridTile* Home = Source->GetCurrentTile();
        ACombatGridTile* Destination = Fixture.Grid->GetTileAtCoord(FIntPoint(0, 1));
        FCombatRoundCommand Command = Case == 0 ? Fixture.Command(Fixture.Humans[0], TEXT("Wait")) : Fixture.Command(Source, Fixture.HumanSkillId, Target);
        if (Case == 3) Command.DestinationCoord = Destination->GridCoord;
        if (!TestTrue(Context + TEXT(" submits"), Fixture.Submit(0, Command)) || !TestTrue(Context + TEXT(" locks"), Fixture.Ready(0))) return false;

        if (Case == 0 || Case == 2)
        {
            for (int32 Step = 0; Step < 400 && Fixture.Round->GetView().Phase == ECombatRoundPhase::Resolving && Fixture.Round->GetView().Units[SourceIndex].ActionPhase != ECombatRoundActionPhase::Returning; ++Step) Fixture.Round->Tick(0.01f);
            if (!TestTrue(Context + TEXT(" reaches the return phase after attacking away from home"), Fixture.Round->GetView().Units[SourceIndex].ActionPhase == ECombatRoundActionPhase::Returning && FVector::Dist2D(Origin, Source->GetActorLocation()) > 50.0f)) return false;
            TestFalse(Context + TEXT(" has changed the original facing"), Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
        }
        if (Case == 1)
        {
            Fixture.Round->Tick(0.1f);
            TestTrue(TEXT("Stationary casting remains at its home position"), Source->GetActorLocation().Equals(Origin, 0.1f));
            TestFalse(TEXT("Stationary casting temporarily faces the target"), Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
            Fixture.Round->Tick(0.15f);
            TestTrue(TEXT("A released projectile restores facing before the projectile settles"), Fixture.Round->GetView().Units[SourceIndex].ActionPhase == ECombatRoundActionPhase::Complete && Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
        }
        if (Case == 2)
        {
            // Hold the unit away from home after each move so the real return timeout must recover it.
            // 매 이동 뒤 유닛을 원위치 밖에 유지하여 실제 복귀 제한 시간이 복구를 수행하게 합니다.
            AddExpectedError(TEXT("[Round] Return timeout"), EAutomationExpectedErrorFlags::Contains, 1, false);
            const FVector InterruptedReturnLocation = Source->GetActorLocation();
            for (int32 Step = 0; Step < 650 && Fixture.Round->GetView().RoundNumber == 1 && Fixture.Round->GetView().Phase == ECombatRoundPhase::Resolving; ++Step)
            {
                Source->SetActorLocation(InterruptedReturnLocation, false);
                Fixture.Round->Tick(0.01f);
            }
        }
        if (!TestTrue(Context + TEXT(" settles into the next planning round"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestTrue(Context + TEXT(" applies its attack before settling"), Target->GetAttributeSet()->GetHP() < 100.0f);
        if (Case == 3)
        {
            FVector Facing = Target->GetActorLocation() - Source->GetActorLocation();
            Facing.Z = 0.0f;
            TestEqual(TEXT("Successful resident movement updates the reserved tile"), Source->GetCurrentTile(), Destination);
            TestTrue(TEXT("Successful resident movement stays at the destination"), Source->GetActorLocation().Equals(Destination->GetActorLocation() + FVector(0.0f, 0.0f, 100.0f), 0.1f));
            TestTrue(TEXT("Resident movement preserves its aimed facing"), Source->GetActorRotation().Equals(Facing.Rotation(), 0.1f));
            TestFalse(TEXT("Resident movement does not restore the departed home's facing"), Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
        }
        else
        {
            TestTrue(Context + TEXT(" stops movement at completion"), Source->GetVelocity().IsNearlyZero());
            TestEqual(Context + TEXT(" keeps its reserved home"), Source->GetCurrentTile(), Home);
            TestTrue(Context + TEXT(" restores its original position"), Source->GetActorLocation().Equals(Origin, Case == 0 ? 2.0f : 0.1f));
            TestTrue(Context + TEXT(" restores its original facing"), Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundMontageRecoveryTest, "ProjectA.Combat.Round.MontageRecoveryBeforeReturn", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundMontageRecoveryTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    UAnimMontage* AuthoredMontage = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/Unit/Animation/Montage/MM_Attack_01_Montage.MM_Attack_01_Montage"));
    if (!TestNotNull(TEXT("The authored montage supplies real animation metadata"), AuthoredMontage)) return false;
    TStrongObjectPtr<UAnimMontage> Montage(DuplicateObject<UAnimMontage>(AuthoredMontage, GetTransientPackage()));
    if (!TestTrue(TEXT("The transient montage has a finite positive length"), Montage.IsValid() && FMath::IsFinite(Montage->GetPlayLength()) && Montage->GetPlayLength() > 0.0f)) return false;
    // Normalize a transient copy to one second; the server-only fixture has no animated mesh instance.
    // 임시 복사본을 1초 재생으로 맞추며 서버 픽스처에는 애니메이션 메시 인스턴스가 없습니다.
    Montage->RateScale = Montage->GetPlayLength();
    Montage->BlendOut.SetBlendTime(0.1f);
    Montage->bEnableAutoBlendOut = true;
    for (FCompositeSection& Section : Montage->CompositeSections) Section.NextSectionName = NAME_None;
    for (int32 Case = 0; Case < 7; ++Case)
    {
        Montage->RateScale = Case == 6 ? 0.f : Montage->GetPlayLength();
        for (FCompositeSection& Section : Montage->CompositeSections) Section.NextSectionName = Case == 5 ? Section.SectionName : NAME_None;
        const FString Context = Case == 0 ? TEXT("Montage recovery") : Case == 1 ? TEXT("Windup already consumes montage duration") : Case == 2 ? TEXT("No montage") : Case == 3 ? TEXT("Target dies before release") : TEXT("Hitch before montage starts");
        FCombatRoundSkill Skill;
        Skill.CastMontage = Case == 2 ? nullptr : Montage.Get();
        Skill.WindupSeconds = Case == 1 ? 1.5f : 0.1f;
        Skill.Power = 17.0f;
        FFixture Fixture;
        if (!TestTrue(Context + TEXT(" initializes"), Fixture.Initialize(1, 10, nullptr, FIntPoint(0, 3), Case == 3 ? 2 : 1, &Skill))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Target = Fixture.Enemies[0];
        const FVector Origin = Source->GetActorLocation();
        const FRotator OriginalRotation(0.0f, 37.0f, 0.0f);
        Source->SetActorRotation(OriginalRotation);
        if (!TestNull(Context + TEXT(" uses the no-AnimInstance recovery path"), Source->GetMesh()->GetAnimInstance())) return false;
        if (!TestTrue(Context + TEXT(" submits"), Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Target))) || !TestTrue(Context + TEXT(" locks"), Fixture.Ready(0))) return false;
        if (Case >= 5)
        {
            if (!TestTrue(TEXT("A looping or invalid-rate montage settles before the finite deadline."), Fixture.AdvanceUntilNextRound(1))) return false;
            TestTrue(TEXT("Bounded recovery restores home without duplicate damage."), Source->GetActorLocation().Equals(Origin, 2.f) && FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 83.f));
            continue;
        }
        if (Case == 4)
        {
            Fixture.Round->Tick(2.0f);
            if (!TestTrue(TEXT("The hitch leaves simulation debt while still approaching"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching && FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 100.0f))) return false;
            for (int32 Frame = 0; Frame < 3 && Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching; ++Frame) Fixture.Round->Tick(0.01f);
            if (!TestTrue(TEXT("Catching up debt starts the montage without consuming its windup"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Casting && FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 100.0f))) return false;
            for (int32 Frame = 0; Frame < 9; ++Frame) Fixture.Round->Tick(0.01f);
            TestEqual(TEXT("Simulation debt cannot release before visible windup has elapsed"), Target->GetAttributeSet()->GetHP(), 100.f);
            for (int32 Frame = 0; Frame < 2 && Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Casting; ++Frame) Fixture.Round->Tick(0.01f);
            if (!TestTrue(TEXT("Actual windup elapsed releases one hit into montage recovery"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Recovery && FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 83.0f))) return false;
            const FVector RecoveryLocation = Source->GetActorLocation();
            const FRotator RecoveryRotation = Source->GetActorRotation();
            for (int32 Step = 0; Step < 30; ++Step) Fixture.Round->Tick(0.01f);
            TestTrue(TEXT("Simulation debt does not consume the newly started montage recovery time"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Recovery);
            TestTrue(TEXT("The hitch recovery keeps the released attack stationary without repeating damage"), Source->GetActorLocation().Equals(RecoveryLocation, 0.1f) && Source->GetActorRotation().Equals(RecoveryRotation, 0.1f) && Source->GetVelocity().IsNearlyZero() && FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 83.0f));
            TestEqual(TEXT("The hitch still charges the action cost only once"), Source->GetCurrentMP(), 1);
            Fixture.Round->Tick(1.06f);
            TestTrue(TEXT("Actual elapsed montage time releases the return after the hitch"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Returning);
            if (!TestTrue(Context + TEXT(" settles into the next planning round"), Fixture.AdvanceUntilNextRound(1))) return false;
            TestTrue(Context + TEXT(" restores the home position and original facing"), Source->GetActorLocation().Equals(Origin, 2.0f) && Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
            TestTrue(Context + TEXT(" applies no extra damage while returning"), FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 83.0f));
            continue;
        }
        for (int32 Step = 0; Step < 200 && Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching; ++Step) Fixture.Round->Tick(0.01f);
        if (!TestTrue(Context + TEXT(" reaches casting after a real approach"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Casting && FVector::Dist2D(Origin, Source->GetActorLocation()) > 400.0f)) return false;
        const FVector CastLocation = Source->GetActorLocation();
        const FRotator CastRotation = Source->GetActorRotation();
        TestTrue(Context + TEXT(" has not delivered damage before windup"), FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 100.0f));
        TestFalse(Context + TEXT(" has no actual montage instance to drive completion"), Source->HasRoundCastMontageInstance());
        if (Case == 3)
        {
            Target->Die();
            Fixture.Round->Tick(0.01f);
            if (!TestTrue(TEXT("Target loss interrupts the unreleased montage and starts a new approach"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching)) return false;
            TestEqual(TEXT("The replacement has no damage during reapproach"), Fixture.Enemies[1]->GetAttributeSet()->GetHP(), 100.f);
            for (int32 Step = 0; Step < 200 && Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching; ++Step) Fixture.Round->Tick(0.01f);
            if (!TestTrue(TEXT("The replacement starts a fresh cast within reach"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Casting)) return false;
            for (int32 Step = 0; Step < 20 && Fixture.Enemies[1]->GetAttributeSet()->GetHP() == 100.f; ++Step) Fixture.Round->Tick(0.01f);
            TestTrue(TEXT("The replacement receives one hit followed by its own montage recovery"), Fixture.Enemies[1]->GetAttributeSet()->GetHP() == 83.f && Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Recovery);
            TestEqual(TEXT("Restarting the cast never charges another MP"), Source->GetCurrentMP(), 1);
        }
        else
        {
            int32 CastingSteps = 0;
            for (; CastingSteps < 200 && FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 100.0f); ++CastingSteps) Fixture.Round->Tick(0.01f);
            if (!TestTrue(Context + TEXT(" releases exactly one hit at windup rather than montage completion"), FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 83.0f) && FMath::IsNearlyEqual(CastingSteps * 0.01f, Skill.WindupSeconds, 0.02f))) return false;
            TestEqual(Context + TEXT(" charges the action cost once"), Source->GetCurrentMP(), 1);
            if (Case == 0)
            {
                TestTrue(TEXT("Released damage enters recovery before movement home"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Recovery);
                for (; CastingSteps < 130; ++CastingSteps) Fixture.Round->Tick(0.01f);
                TestTrue(TEXT("Recovery includes the rate-adjusted montage, blend-out and grace from casting start"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Recovery);
                TestTrue(TEXT("Recovery preserves the attack position and facing with zero movement"), Source->GetActorLocation().Equals(CastLocation, 0.1f) && Source->GetActorRotation().Equals(CastRotation, 0.1f) && Source->GetVelocity().IsNearlyZero());
                TestTrue(TEXT("Recovery ticks do not repeat the released damage"), FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 83.0f));
                Fixture.Round->Tick(0.06f);
                TestTrue(TEXT("The finite no-AnimInstance deadline releases the return without restarting a full wait"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Returning);
            }
            else if (Case == 1)
            {
                Fixture.Round->Tick(0.02f);
                TestTrue(TEXT("A long windup does not add the montage duration again after damage"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Returning);
            }
            else
            {
                TestTrue(TEXT("A skill without a montage keeps its immediate return behavior"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Returning);
            }
        }
        if (!TestTrue(Context + TEXT(" settles into the next planning round"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestTrue(Context + TEXT(" restores the home position and original facing"), Source->GetActorLocation().Equals(Origin, 2.0f) && Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
        TestTrue(Context + TEXT(" applies no extra damage while returning"), FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), Case == 3 ? 100.0f : 83.0f));
        if (Case == 3) TestEqual(TEXT("Replacement recovery and return never repeat the damage"), Fixture.Enemies[1]->GetAttributeSet()->GetHP(), 83.f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundHitchWindupTest, "ProjectA.Combat.Round.WindupUsesPresentationTimeAfterHitch", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundHitchWindupTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    UAnimMontage* AuthoredMontage = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/Unit/Animation/Montage/MM_Attack_01_Montage.MM_Attack_01_Montage"));
    if (!TestNotNull(TEXT("A real montage supplies the cast metadata"), AuthoredMontage)) return false;
    TStrongObjectPtr<UAnimMontage> Montage(DuplicateObject<UAnimMontage>(AuthoredMontage, GetTransientPackage()));
    if (!TestTrue(TEXT("The transient montage has a finite positive length"), Montage.IsValid() && FMath::IsFinite(Montage->GetPlayLength()) && Montage->GetPlayLength() > 0.f)) return false;
    Montage->RateScale = Montage->GetPlayLength();
    Montage->BlendOut.SetBlendTime(0.1f);
    Montage->bEnableAutoBlendOut = true;
    for (FCompositeSection& Section : Montage->CompositeSections) Section.NextSectionName = NAME_None;
    for (const bool bWithMontage : {false, true})
    {
        FCombatRoundSkill Skill;
        Skill.Kind = ECombatRoundSkillKind::GroundAttack;
        Skill.Approach = ECombatRoundApproach::None;
        Skill.CastMontage = bWithMontage ? Montage.Get() : nullptr;
        Skill.WindupSeconds = 0.2f;
        Skill.Power = 17.f;
        FFixture Fixture;
        if (!TestTrue(TEXT("A slower caster waits before starting its authored windup"), Fixture.Initialize(1, 20.2f, nullptr, FIntPoint(0, 3), 1, &Skill, 20.f))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Target = Fixture.Enemies[0];
        if (!TestTrue(TEXT("The delayed cast submits and locks"), Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Target)) && Fixture.Ready(0))) return false;
        if (!TestTrue(TEXT("The slower caster has not started at the ready boundary"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Waiting)) return false;
        Fixture.Round->Tick(2.f);
        TestTrue(TEXT("A slow first frame starts casting without instantly exhausting windup"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Casting && Target->GetAttributeSet()->GetHP() == 100.f);
        Fixture.Round->Tick(0.19f);
        TestEqual(TEXT("Catch-up steps still cannot hit before the original visible windup"), Target->GetAttributeSet()->GetHP(), 100.f);
        TestEqual(TEXT("The delayed cast charges its MP only at the ready boundary"), Source->GetCurrentMP(), 1);
        Fixture.Round->Tick(0.02f);
        TestEqual(TEXT("Passing the original windup applies exactly one authored hit"), Target->GetAttributeSet()->GetHP(), 83.f);
        if (!TestTrue(TEXT("The finite cast and recovery settle into the next planning round"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestEqual(TEXT("Remaining simulation debt and recovery cannot repeat the hit"), Target->GetAttributeSet()->GetHP(), 83.f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundMeleeCollisionTest, "ProjectA.Combat.Round.MeleePhysicalContacts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundMeleeCollisionTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (int32 Case = 0; Case < 9; ++Case)
    {
        FCombatRoundSkill Skill;
        Skill.Approach = ECombatRoundApproach::None;
        Skill.WindupSeconds = 0.05f;
        Skill.Power = 17.0f;
        FFixture Fixture;
        if (!TestTrue(TEXT("The physical melee fixture initializes"), Fixture.Initialize(2, 10, nullptr, FIntPoint(0, 3), 2, &Skill))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Friend = Fixture.Humans[1];
        AUnitBase* Selected = Fixture.Enemies[0];
        AUnitBase* Interceptor = Fixture.Enemies[1];
        AUnitBase* OtherCombat = Fixture.AddUnit(FIntPoint(3, 2), ETeam::Enemy);
        if (!OtherCombat) return false;
        OtherCombat->UnitIndex = Interceptor->UnitIndex;
        OtherCombat->SetActorLocation(FVector(0.0f, 75.0f, 100.0f), false);
        Friend->SetActorLocation(FVector(0.0f, 40.0f, 100.0f), false);
        Selected->SetActorLocation(FVector(0.0f, Case == 7 ? 145.0f : Case == 8 ? 130.0f : 600.0f, 100.0f), false);
        const float InterceptorDistance = Case == 1 ? Skill.HitRange + Interceptor->GetCapsuleComponent()->GetScaledCapsuleRadius() * 0.5f : Case == 8 ? 600.0f : 130.0f;
        Interceptor->SetActorLocation(FVector(0.0f, InterceptorDistance, Case == 2 ? 400.0f : 100.0f), false);
        Fixture.AddPawnSensor(Interceptor, FVector::ZeroVector, FVector(90.0f));
        if (Case == 3 || Case == 4)
        {
            if (!Fixture.AddObstacle(FVector(0.0f, Case == 3 ? 75.0f : 120.0f, 100.0f), FVector(120.0f, 2.0f, 120.0f))) return false;
        }
        if (Case == 5) Interceptor->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (Case == 6)
        {
            Interceptor->Die();
            Interceptor->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        }
        const float BeforeInterceptorHP = Interceptor->GetAttributeSet()->GetHP();
        const bool bExpectedHit = Case == 0 || Case == 1 || Case == 4 || Case == 7;
        if (!Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Selected)) || !Fixture.Submit(1, Fixture.Command(Friend, TEXT("Wait"))) || !Fixture.Ready(0) || !Fixture.Ready(1)) return false;
        if (Case == 8) Selected->SetActorLocation(FVector(0.0f, 600.0f, 100.0f), false);
        Fixture.Round->Tick(0.1f);
        const FString Context = FString::Printf(TEXT("Melee collision case %d"), Case);
        TestTrue(Context + TEXT(" damages only an intersecting living capsule before a wall"), FMath::IsNearlyEqual(Interceptor->GetAttributeSet()->GetHP(), BeforeInterceptorHP - (bExpectedHit ? Skill.Power : 0.0f)));
        TestTrue(Context + TEXT(" does not guarantee the selected target or pierce the first enemy"), FMath::IsNearlyEqual(Selected->GetAttributeSet()->GetHP(), 100.0f));
        TestTrue(Context + TEXT(" excludes the caster, ally and another combat's same-index enemy"), FMath::IsNearlyEqual(Source->GetAttributeSet()->GetHP(), 100.0f) && FMath::IsNearlyEqual(Friend->GetAttributeSet()->GetHP(), 100.0f) && FMath::IsNearlyEqual(OtherCombat->GetAttributeSet()->GetHP(), 100.0f));
        if (!TestTrue(Context + TEXT(" settles after the attack"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestTrue(Context + TEXT(" delivers at most one damage event despite multiple pawn components"), FMath::IsNearlyEqual(Interceptor->GetAttributeSet()->GetHP(), BeforeInterceptorHP - (bExpectedHit ? Skill.Power : 0.0f)));
    }
    FCombatRoundSkill Invalid;
    Invalid.SkillId = TEXT("InvalidMeleeRadius");
    for (float Radius : {-1.0f, 0.0f, 1001.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        Invalid.MeleeRadius = Radius;
        TestFalse(TEXT("Nonpositive, oversized and nonfinite melee collision radii are rejected"), CombatRoundRules::IsValidSkill(Invalid));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundMeleeAreaCollisionTest, "ProjectA.Combat.Round.MeleeAreaPhysicalContacts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundMeleeAreaCollisionTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (int32 Case = 0; Case < 9; ++Case)
    {
        FCombatRoundSkill Skill;
        Skill.bUseMeleeAreaCollision = true;
        Skill.Approach = ECombatRoundApproach::None;
        Skill.Power = 17.f;
        Skill.WindupSeconds = 0.05f;
        if (Case == 7) Skill.MeleeAreaHalfExtent.Y = 75.f;
        FFixture Fixture;
        if (!TestTrue(TEXT("Physical area melee initializes"), Fixture.Initialize(2, 10, nullptr, FIntPoint(0, 3), 4, &Skill))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Friend = Fixture.Humans[1];
        const FQuat Rotation = FRotator(0.f, Case == 1 ? 90.f : 0.f, 0.f).Quaternion();
        const auto Position = [&Rotation](float X, float Y, float Z = 100.f) { return Rotation.RotateVector(FVector(X, Y, Z)); };
        // World contacts deliberately differ from reserved tile locations, including for the selected target.
        // 선택 대상을 포함해 월드 충돌 위치를 예약 타일 위치와 다르게 배치합니다.
        Fixture.Enemies[0]->SetActorLocation(Position(0, 100), false);
        Fixture.Enemies[1]->SetActorLocation(Position(200, Case == 2 ? 300 : 100, Case == 3 ? 400 : 100), false);
        Fixture.Enemies[2]->SetActorLocation(Position(-200, 100), false);
        Fixture.Enemies[3]->SetActorLocation(Position(400, 100), false);
        Friend->SetActorLocation(Position(50, 100), false);
        AUnitBase* OtherCombat = Fixture.AddUnit(FIntPoint(3, 2), ETeam::Enemy);
        if (!OtherCombat) return false;
        OtherCombat->SetActorLocation(Position(100, 100), false);
        OtherCombat->UnitIndex = Fixture.Enemies[0]->UnitIndex;
        if (Case == 4 && !Fixture.AddObstacle(Position(100, 50), FVector(2, 25, 100))) return false;
        if (Case == 5) Fixture.Enemies[1]->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (Case == 6)
        {
            // Death handling consumes the zero-HP state established by damage rather than replacing it.
            // 사망 처리는 피해로 확정된 HP 0 상태를 사용하며 체력 값을 대신 설정하지 않습니다.
            Fixture.Enemies[1]->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), 0.f);
            Fixture.Enemies[1]->Die();
            if (!TestTrue(TEXT("The area fixture marks the enemy dead with zero GAS HP before release"), !Fixture.Enemies[1]->IsUnitAlive() && Fixture.Enemies[1]->GetAttributeSet()->GetHP() == 0.f)) return false;
        }
        Fixture.AddPawnSensor(Fixture.Enemies[0], FVector::ZeroVector, FVector(150));
        if (Case == 8) Fixture.AddPawnSensor(Fixture.Enemies[3], FVector(-200, 0, 0), FVector(150));
        if (!Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Fixture.Enemies[0])) || !Fixture.Submit(1, Fixture.Command(Friend, TEXT("Wait"))) || !Fixture.Ready(0) || !Fixture.Ready(1)) return false;
        TestEqual(TEXT("Multiple physical contacts still consume one MP"), Source->GetCurrentMP(), 1);
        if (!TestTrue(TEXT("Area melee settles after one release"), Fixture.AdvanceUntilNextRound(1))) return false;
        const FString Context = FString::Printf(TEXT("Physical melee area case %d"), Case);
        TestEqual(Context + TEXT(" hits the selected capsule exactly once"), Fixture.Enemies[0]->GetAttributeSet()->GetHP(), 83.f);
        const float RightHP = Case == 6 ? 0.f : Case >= 2 && Case <= 7 ? 100.f : 83.f;
        TestEqual(Context + TEXT(" respects depth, height, walls and capsule state"), Fixture.Enemies[1]->GetAttributeSet()->GetHP(), RightHP);
        TestEqual(Context + TEXT(" width alone controls the other side"), Fixture.Enemies[2]->GetAttributeSet()->GetHP(), Case == 7 ? 100.f : 83.f);
        TestEqual(Context + TEXT(" excludes out-of-volume capsules despite attached sensors"), Fixture.Enemies[3]->GetAttributeSet()->GetHP(), 100.f);
        TestEqual(Context + TEXT(" excludes allies"), Friend->GetAttributeSet()->GetHP(), 100.f);
        TestEqual(Context + TEXT(" excludes other combat rosters"), OtherCombat->GetAttributeSet()->GetHP(), 100.f);
    }
    FCombatRoundSkill Moving;
    Moving.bUseMeleeAreaCollision = true;
    FFixture Fixture;
    if (!Fixture.Initialize(1, 10, nullptr, FIntPoint(0, 3), 1, &Moving)) return false;
    AUnitBase* Source = Fixture.Humans[0];
    const FVector Origin = Source->GetActorLocation();
    const FRotator Facing = Source->GetActorRotation();
    if (!Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Fixture.Enemies[0])) || !Fixture.Ready(0)) return false;
    Fixture.Round->Tick(0.2f);
    TestFalse(TEXT("Wide melee still approaches physically"), Source->GetActorLocation().Equals(Origin, 1.f));
    TestTrue(TEXT("Wide melee completes its approach and return"), Fixture.AdvanceUntilNextRound(1));
    TestEqual(TEXT("Approaching wide melee delivers the authored damage"), Fixture.Enemies[0]->GetAttributeSet()->GetHP(), 75.f);
    TestTrue(TEXT("Wide melee restores its home and facing"), Source->GetActorLocation().Equals(Origin, 2.f) && Source->GetActorRotation().Equals(Facing, 0.1f));
    Moving.SkillId = TEXT("InvalidArea");
    Moving.MeleeArea = ESkillAreaType::TargetAndSides;
    TestFalse(TEXT("Tile coverage and physical area collision cannot be mixed implicitly"), CombatRoundRules::IsValidSkill(Moving));
    Moving.MeleeArea = ESkillAreaType::Single;
    for (double Extent : {0.0, -1.0, 1001.0, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()})
    {
        Moving.MeleeAreaHalfExtent.Y = Extent;
        TestFalse(TEXT("Invalid collision dimensions are rejected before execution"), CombatRoundRules::IsValidSkill(Moving));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundMeleeSidesTest, "ProjectA.Combat.Round.MeleeTargetAndSides", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundMeleeSidesTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (int32 Case = 0; Case < 10; ++Case)
    {
        FCombatRoundSkill Skill;
        Skill.MeleeArea = ESkillAreaType::TargetAndSides;
        Skill.Power = 17.f;
        Skill.WindupSeconds = 0.1f;
        FFixture Fixture;
        if (!TestTrue(TEXT("The melee side fixture initializes"), Fixture.Initialize(2, 10, nullptr, FIntPoint(0, 3), 4, &Skill))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Friend = Fixture.Humans[1];
        const int32 SelectedIndex = Case == 1 ? 0 : Case == 2 ? 3 : 1;
        AUnitBase* Selected = Fixture.Enemies[SelectedIndex];
        const FVector Origin = Source->GetActorLocation();
        const FRotator Facing = Source->GetActorRotation();
        Friend->SetActorLocation(Selected->GetActorLocation(), false);
        AUnitBase* OtherCombat = Fixture.AddUnit(FIntPoint(3, 2), ETeam::Enemy);
        if (!OtherCombat) return false;
        OtherCombat->SetActorLocation(Selected->GetActorLocation(), false);
        OtherCombat->UnitIndex = Selected->UnitIndex;
        if (Case == 3) Fixture.Enemies[0]->AddActorWorldOffset(FVector(0, -200, 0), false);
        if (Case == 4) Fixture.Enemies[2]->AddActorWorldOffset(FVector(0, 0, 400), false);
        if (Case == 5 && !Fixture.AddObstacle(FVector(300, 600, 100), FVector(2, 25, 90))) return false;
        if (Case == 6) Fixture.AddPawnSensor(Fixture.Enemies[3], FVector(-200, 0, 0), FVector(150));
        if (Case == 7) Fixture.Enemies[2]->Die();
        if (Case == 8) Fixture.Enemies[2]->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (!Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Selected)) || !Fixture.Submit(1, Fixture.Command(Friend, TEXT("Wait"))) || !Fixture.Ready(0) || !Fixture.Ready(1)) return false;
        TestEqual(TEXT("One melee sweep costs one MP regardless of target count"), Source->GetCurrentMP(), 1);
        if (Case == 9) Selected->Die();
        TArray<float> BeforeHP;
        for (AUnitBase* Enemy : Fixture.Enemies) BeforeHP.Add(Enemy->GetAttributeSet()->GetHP());
        bool bApproached = false;
        bool bReturned = false;
        for (int32 Step = 0; Step < 1000 && Fixture.Round->GetView().RoundNumber == 1; ++Step)
        {
            Fixture.Round->Tick(0.01f);
            bApproached |= !Source->GetActorLocation().Equals(Origin, 5.f);
            for (const auto& Unit : Fixture.Round->GetView().Units)
            {
                if (Unit.Unit == Source && Unit.ActionPhase == ECombatRoundActionPhase::Returning) bReturned = true;
            }
        }
        const FString Context = FString::Printf(TEXT("Melee sides case %d"), Case);
        TestEqual(Context + TEXT(" settles at the next planning phase"), Fixture.Round->GetView().RoundNumber, 2);
        TestTrue(Context + TEXT(" approaches and returns through the melee movement flow"), bApproached && bReturned);
        TestTrue(Context + TEXT(" restores the original position and facing"), Source->GetActorLocation().Equals(Origin, 2.f) && Source->GetActorRotation().Equals(Facing, 0.1f));
        for (int32 Index = 0; Index < Fixture.Enemies.Num(); ++Index)
        {
            const bool bDead = (Case == 7 && Index == 2) || (Case == 9 && Index == SelectedIndex);
            const bool bExcluded = (Case == 3 && Index == 0) || ((Case == 4 || Case == 5 || Case == 8) && Index == 2);
            const int32 EffectiveSelectedIndex = Case == 9 ? 0 : SelectedIndex;
            const bool bHit = !bExcluded && FMath::Abs(Index - EffectiveSelectedIndex) <= 1;
            const float Expected = bDead ? BeforeHP[Index] : bHit ? 83.f : 100.f;
            TestEqual(Context + FString::Printf(TEXT(" enemy %d gets one physical hit only inside the adjacent span"), Index), Fixture.Enemies[Index]->GetAttributeSet()->GetHP(), Expected);
        }
        TestEqual(Context + TEXT(" excludes allies"), Friend->GetAttributeSet()->GetHP(), 100.f);
        TestEqual(Context + TEXT(" excludes another combat's same-index capsule"), OtherCombat->GetAttributeSet()->GetHP(), 100.f);
    }
    FCombatRoundSkill Invalid;
    Invalid.SkillId = TEXT("InvalidSides");
    Invalid.MeleeArea = ESkillAreaType::Row;
    TestFalse(TEXT("An unimplemented full row cannot silently become a single attack"), CombatRoundRules::IsValidSkill(Invalid));
    Invalid.MeleeArea = ESkillAreaType::TargetAndSides;
    Invalid.Approach = ECombatRoundApproach::None;
    TestFalse(TEXT("TargetAndSides requires melee approach"), CombatRoundRules::IsValidSkill(Invalid));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundGroundCollisionTest, "ProjectA.Combat.Round.GroundPhysicalContacts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundGroundCollisionTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (int32 Case = 0; Case < 7; ++Case)
    {
        FCombatRoundSkill Skill;
        Skill.Kind = ECombatRoundSkillKind::GroundAttack;
        Skill.Approach = ECombatRoundApproach::None;
        Skill.TargetLoss = ECombatRoundTargetLoss::KeepLocation;
        Skill.HitRange = 100.0f;
        Skill.WindupSeconds = 0.05f;
        Skill.Power = 17.0f;
        FFixture Fixture;
        if (!TestTrue(TEXT("The physical ground attack fixture initializes"), Fixture.Initialize(2, 10, nullptr, FIntPoint(0, 3), 3, &Skill))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Friend = Fixture.Humans[1];
        AUnitBase* Boundary = Fixture.Enemies[0];
        AUnitBase* Second = Fixture.Enemies[1];
        AUnitBase* Dead = Fixture.Enemies[2];
        AUnitBase* OtherCombat = Fixture.AddUnit(FIntPoint(3, 2), ETeam::Enemy);
        if (!OtherCombat) return false;
        ACombatGridTile* AimTile = Fixture.Grid->GetTileAtCoord(FIntPoint(1, 2));
        const FVector Center = AimTile->GetActorLocation() + FVector(0.0f, 0.0f, 100.0f);
        AimTile->SetActorEnableCollision(true);
        Boundary->SetActorLocation(Center + FVector(125.0f, 0.0f, 0.0f), false);
        Second->SetActorLocation(Center + FVector(-60.0f, 0.0f, Case == 1 ? 350.0f : 0.0f), false);
        Friend->SetActorLocation(Center + FVector(0.0f, -30.0f, 0.0f), false);
        OtherCombat->SetActorLocation(Center + FVector(0.0f, 30.0f, 0.0f), false);
        OtherCombat->UnitIndex = Boundary->UnitIndex;
        Dead->SetActorLocation(Center, false);
        Dead->Die();
        Dead->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        const float DeadHP = Dead->GetAttributeSet()->GetHP();
        Fixture.AddPawnSensor(Boundary, FVector::ZeroVector, FVector(120.0f));
        if (Case >= 2 && Case <= 4)
        {
            if (!Fixture.AddObstacle(Center + FVector(60.0f, 0.0f, 0.0f), FVector(2.0f, 25.0f, 90.0f), Case == 4 ? ECR_Overlap : ECR_Block, Case == 3 ? ECC_WorldDynamic : ECC_WorldStatic)) return false;
        }
        if (Case == 5) Boundary->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (Case == 6 && !Fixture.AddObstacle(Center, FVector(10.0f))) return false;
        FCombatRoundCommand Attack = Fixture.Command(Source, Fixture.HumanSkillId);
        Attack.TargetCoord = AimTile->GridCoord;
        if (!Fixture.Submit(0, Attack) || !Fixture.Submit(1, Fixture.Command(Friend, TEXT("Wait"))) || !Fixture.Ready(0) || !Fixture.Ready(1)) return false;
        Fixture.Round->Tick(0.1f);
        const FString Context = FString::Printf(TEXT("Ground collision case %d"), Case);
        const float ExpectedBoundaryHP = Case == 2 || Case == 3 || Case == 5 || Case == 6 ? 100.0f : 83.0f;
        const float ExpectedSecondHP = Case == 1 || Case == 6 ? 100.0f : 83.0f;
        TestTrue(Context + TEXT(" uses the exposed capsule edge beyond the center-distance radius"), FMath::IsNearlyEqual(Boundary->GetAttributeSet()->GetHP(), ExpectedBoundaryHP));
        TestTrue(Context + TEXT(" overlaps a second capsule in three dimensions independently of the first"), FMath::IsNearlyEqual(Second->GetAttributeSet()->GetHP(), ExpectedSecondHP));
        TestTrue(Context + TEXT(" excludes allies, dead capsules and other combat rosters"), FMath::IsNearlyEqual(Friend->GetAttributeSet()->GetHP(), 100.0f) && FMath::IsNearlyEqual(Dead->GetAttributeSet()->GetHP(), DeadHP) && FMath::IsNearlyEqual(OtherCombat->GetAttributeSet()->GetHP(), 100.0f));
        if (!TestTrue(Context + TEXT(" settles after one attack"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestTrue(Context + TEXT(" does not repeat damage for extra pawn components or later steps"), FMath::IsNearlyEqual(Boundary->GetAttributeSet()->GetHP(), ExpectedBoundaryHP) && FMath::IsNearlyEqual(Second->GetAttributeSet()->GetHP(), ExpectedSecondHP));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundSequentialDeathTest, "ProjectA.Combat.Round.SequentialDeathCancelsUnreleasedAction", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundSequentialDeathTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Skill;
    Skill.Kind = ECombatRoundSkillKind::GroundAttack;
    Skill.Approach = ECombatRoundApproach::None;
    Skill.Power = 100.0f;
    Skill.HitRange = 1000.0f;
    Skill.WindupSeconds = 0.1f;
    Skill.SubActionPointCost = 1;
    FFixture Fixture;
    if (!TestTrue(TEXT("Equal-time lethal attacks initialize"), Fixture.Initialize(1, 20.0f, &Skill, FIntPoint(0, 3), 1, &Skill))) return false;
    AUnitBase* Human = Fixture.Humans[0];
    AUnitBase* Enemy = Fixture.Enemies[0];
    if (!TestTrue(TEXT("The human selects its lethal action"), Fixture.Submit(0, Fixture.Command(Human, Fixture.HumanSkillId, Enemy))) || !TestTrue(TEXT("Readiness locks both equal-time attacks"), Fixture.Ready(0))) return false;
    TestTrue(TEXT("All MP and SAP costs are paid before either release"), Human->GetCurrentMP() == 1 && Human->GetCurrentSubActionPoint() == 1 && Enemy->GetCurrentMP() == 1 && Enemy->GetCurrentSubActionPoint() == 1);
    for (int32 Step = 0; Step < 100 && Fixture.Round->IsRoundSessionActive(); ++Step) Fixture.Round->Tick(0.01f);
    TestTrue(TEXT("The first processed lethal hit immediately kills the later caster"), Human->IsUnitAlive() && !Enemy->IsUnitAlive() && FMath::IsNearlyEqual(Human->GetAttributeSet()->GetHP(), 100.0f));
    TestTrue(TEXT("The dead caster's unreleased action is cancelled"), Fixture.Round->GetView().Units[1].ActionPhase == ECombatRoundActionPhase::Cancelled);
    TestTrue(TEXT("Death does not refund the cancelled action's paid MP or SAP"), Enemy->GetCurrentMP() == 1 && Enemy->GetCurrentSubActionPoint() == 1);
    TestTrue(TEXT("The surviving team receives the normal victory result"), Fixture.Combat->GetCombatResult() == ECombatResult::Victory);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundDoubleWipeTest, "ProjectA.Combat.Round.ReleasedProjectilesDoubleWipeIsDefeat", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundDoubleWipeTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Skill;
    Skill.Kind = ECombatRoundSkillKind::Projectile;
    Skill.Approach = ECombatRoundApproach::None;
    Skill.Power = 100.0f;
    Skill.WindupSeconds = 0.1f;
    Skill.ProjectileSpeed = 1000.0f;
    FFixture Fixture;
    if (!TestTrue(TEXT("Opposing lethal projectile fixture initializes"), Fixture.Initialize(1, 20.0f, &Skill, FIntPoint(0, 3), 1, &Skill))) return false;
    int32 ResultCount = 0;
    ECombatResult Result = ECombatResult::None;
    Fixture.Combat->OnCombatResult.AddLambda([&ResultCount, &Result](ECombatResult NewResult)
    {
        ++ResultCount;
        Result = NewResult;
    });
    if (!TestTrue(TEXT("The human plans the lethal projectile"), Fixture.Submit(0, Fixture.Command(Fixture.Humans[0], Fixture.HumanSkillId, Fixture.Enemies[0]))) || !TestTrue(TEXT("The same-time projectiles are locked"), Fixture.Ready(0))) return false;
    Fixture.Round->Tick(0.15f);
    TestEqual(TEXT("Both projectiles are released while both casters live"), Fixture.Round->GetView().PendingProjectiles, 2);
    for (int32 Step = 0; Step < 200 && Fixture.Round->IsRoundSessionActive(); ++Step) Fixture.Round->Tick(0.01f);
    TestTrue(TEXT("Already released attacks may kill both teams"), !Fixture.Humans[0]->IsUnitAlive() && !Fixture.Enemies[0]->IsUnitAlive());
    TestTrue(TEXT("Double wipe finishes with defeat instead of suspending"), Fixture.Round->GetView().Phase == ECombatRoundPhase::Finished && Result == ECombatResult::Defeat && Fixture.Combat->GetCombatResult() == ECombatResult::Defeat);
    Fixture.Round->Tick(1.0f);
    TestEqual(TEXT("The defeat result is emitted exactly once"), ResultCount, 1);
    Fixture.Combat->OnCombatResult.Clear();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundPendingProjectileTest, "ProjectA.Combat.Round.PendingProjectileBlocksNextRound", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundPendingProjectileTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    if (!TestTrue(TEXT("Round initializes"), Fixture.Initialize(1, 20))) return false;
    if (!Fixture.Submit(0, Fixture.Command(Fixture.Humans[0], TEXT("Arrow"), Fixture.Enemies[0])) || !Fixture.Ready(0)) return false;
    Fixture.Round->Tick(0.25f);
    TestTrue(TEXT("Released missile remains in the world"), Fixture.Round->GetView().PendingProjectiles > 0);
    TestTrue(TEXT("Shooter action can complete before its missile"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Complete);
    TestTrue(TEXT("The other action is already complete"), Fixture.Round->GetView().Units.Last().ActionPhase == ECombatRoundActionPhase::Complete);
    TestTrue(TEXT("Resolution remains active while the missile is pending"), Fixture.Round->GetView().Phase == ECombatRoundPhase::Resolving);
    if (!TestTrue(TEXT("Settling all work advances the round"), Fixture.AdvanceUntilNextRound(1))) return false;
    TestEqual(TEXT("Next planning phase has no pending missile"), Fixture.Round->GetView().PendingProjectiles, 0);
    TestTrue(TEXT("The in-flight attack eventually applied its damage"), Fixture.Enemies[0]->GetAttributeSet()->GetHP() < 100.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundRevokedContextTest, "ProjectA.Combat.Round.RevokedSessionStopsSimulation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundRevokedContextTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    if (!TestTrue(TEXT("Round initializes"), Fixture.Initialize())) return false;
    if (!Fixture.Submit(0, Fixture.Command(Fixture.Humans[0], TEXT("Strike"), Fixture.Enemies[0])) || !Fixture.Ready(0)) return false;
    const FVector Before = Fixture.Humans[0]->GetActorLocation();
    Fixture.Combat->GetActionAuthority()->Reset();
    Fixture.Round->Tick(0.25f);
    TestTrue(TEXT("Revoked combat authority suspends resolution"), Fixture.Round->GetView().Phase == ECombatRoundPhase::Suspended);
    TestTrue(TEXT("No movement is executed under the old session"), Fixture.Humans[0]->GetActorLocation().Equals(Before));
    TestTrue(TEXT("No damage is executed under the old session"), FMath::IsNearlyEqual(Fixture.Enemies[0]->GetAttributeSet()->GetHP(), 100.0f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundProjectileCasterDeathTest, "ProjectA.Combat.Round.ProjectileSurvivesCasterDeath", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundProjectileCasterDeathTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    AUnitBase* Source = Fixture.AddUnit(FIntPoint(0, 0), ETeam::Player);
    AUnitBase* Target = Fixture.AddUnit(FIntPoint(0, 3), ETeam::Enemy);
    if (!TestNotNull(TEXT("Source exists"), Source) || !TestNotNull(TEXT("Target exists"), Target)) return false;
    ACombatRoundProjectile* Projectile = Fixture.World->SpawnActor<ACombatRoundProjectile>(Source->GetActorLocation(), FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("Projectile exists"), Projectile)) return false;
    int32 ImpactCount = 0;
    int32 ResolveCount = 0;
    bool bCasterWasDead = false;
    FVector ImpactLocation = FVector::ZeroVector;
    Projectile->OnImpact.AddLambda([&](AUnitBase* Caster, AUnitBase* Hit, float Damage)
    {
        ++ImpactCount;
        bCasterWasDead = !Caster->IsUnitAlive();
        ImpactLocation = Projectile->GetActorLocation();
        UCombatEffectLibrary::ApplyDamageToUnit(Caster, Hit, UGE_Damage::StaticClass(), Damage);
    });
    Projectile->OnResolved.AddLambda([&ResolveCount](ACombatRoundProjectile*) { ++ResolveCount; });
    Projectile->InitializeProjectile(Source, Target, Target->GetActorLocation(), 200.0f, 17.0f, 12.0f, 5.0f, false, true);
    Projectile->AdvanceProjectile(0.25f);
    TestFalse(TEXT("Missile is still in flight before caster death"), Projectile->HasResolved());
    Source->Die();
    for (int32 Step = 0; Step < 30 && !Projectile->HasResolved(); ++Step) Projectile->AdvanceProjectile(0.1f);
    TestTrue(TEXT("Released missile resolves after caster death"), Projectile->HasResolved());
    TestEqual(TEXT("Damage is delivered once"), ImpactCount, 1);
    TestEqual(TEXT("Completion is delivered once"), ResolveCount, 1);
    TestTrue(TEXT("The impact callback retained the dead caster"), bCasterWasDead);
    TestTrue(TEXT("Existing server damage accepts the released attack"), FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 83.0f));
    TestTrue(TEXT("Impact is at the swept contact before the target center"), ImpactLocation.Y < Target->GetActorLocation().Y);
    Projectile->AdvanceProjectile(0.1f);
    TestEqual(TEXT("Further steps cannot repeat impact"), ImpactCount, 1);
    TestEqual(TEXT("Further steps cannot repeat completion"), ResolveCount, 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundProjectileCollisionTest, "ProjectA.Combat.Round.ProjectileCollisionFilteringAndLifetime", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundProjectileCollisionTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    AUnitBase* Source = Fixture.AddUnit(FIntPoint(0, 0), ETeam::Player);
    AUnitBase* Friend = Fixture.AddUnit(FIntPoint(0, 1), ETeam::Player);
    AUnitBase* LowerId = Fixture.AddUnit(FIntPoint(0, 2), ETeam::Enemy);
    AUnitBase* HigherId = Fixture.AddUnit(FIntPoint(1, 2), ETeam::Enemy);
    if (!Source || !Friend || !LowerId || !HigherId) return false;
    LowerId->UnitIndex = 10;
    HigherId->UnitIndex = 20;
    HigherId->SetActorLocation(LowerId->GetActorLocation(), false);
    for (int32 Case = 0; Case < 3; ++Case)
    {
        const bool bStartOverlapping = Case == 1;
        const bool bTargetOnly = Case == 2;
        const FVector Start = bStartOverlapping ? LowerId->GetActorLocation() : Source->GetActorLocation();
        ACombatRoundProjectile* Projectile = Fixture.World->SpawnActor<ACombatRoundProjectile>(Start, FRotator::ZeroRotator);
        if (!TestNotNull(TEXT("Collision fixture missile exists"), Projectile)) return false;
        AUnitBase* HitUnit = nullptr;
        int32 Resolved = 0;
        Projectile->OnImpact.AddLambda([&HitUnit](AUnitBase*, AUnitBase* Hit, float) { HitUnit = Hit; });
        Projectile->OnResolved.AddLambda([&Resolved](ACombatRoundProjectile*) { ++Resolved; });
        Projectile->InitializeProjectile(Source, HigherId, FVector(0.0f, 700.0f, 100.0f), 1000.0f, 10.0f, 12.0f, 2.0f, false, bTargetOnly);
        Projectile->AdvanceProjectile(1.0f);
        TestEqual(TEXT("Friend is transparent and equal-time enemies use the declared target policy"), HitUnit, bTargetOnly ? HigherId : LowerId);
        TestEqual(TEXT("Initial overlap and swept collision both resolve once"), Resolved, 1);
    }
    ACombatRoundProjectile* Expiring = Fixture.World->SpawnActor<ACombatRoundProjectile>(Source->GetActorLocation(), FRotator::ZeroRotator);
    if (!Expiring) return false;
    int32 Expired = 0;
    int32 UnexpectedHits = 0;
    Expiring->OnImpact.AddLambda([&UnexpectedHits](AUnitBase*, AUnitBase*, float) { ++UnexpectedHits; });
    Expiring->OnResolved.AddLambda([&Expired](ACombatRoundProjectile*) { ++Expired; });
    Expiring->InitializeProjectile(Source, nullptr, FVector(-10000.0f, 0.0f, 100.0f), 100.0f, 10.0f, 12.0f, 0.1f, false, false);
    Expiring->AdvanceProjectile(1.0f);
    TestEqual(TEXT("Missed projectile has a bounded lifetime"), Expired, 1);
    TestEqual(TEXT("Expiration never fabricates a hit"), UnexpectedHits, 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundProjectileObstacleTest, "ProjectA.Combat.Round.ProjectileWorldObstacles", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundProjectileObstacleTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (int32 Case = 0; Case < 4; ++Case)
    {
        FFixture Fixture;
        AUnitBase* Source = Fixture.AddUnit(FIntPoint(0, 0), ETeam::Player);
        AUnitBase* Target = Fixture.AddUnit(FIntPoint(0, 3), ETeam::Enemy);
        if (!Source || !Target) return false;
        const bool bTargetBeforeWall = Case == 2;
        const bool bInitialWallOverlap = Case == 3;
        const FVector WallLocation(0.0f, bInitialWallOverlap ? 0.0f : bTargetBeforeWall ? 580.0f : 300.0f, 100.0f);
        if (!TestNotNull(TEXT("The physical obstacle exists"), Fixture.AddObstacle(WallLocation, FVector(120.0f, 5.0f, 120.0f), ECR_Block, Case == 1 ? ECC_WorldDynamic : ECC_WorldStatic))) return false;
        ACombatRoundProjectile* Projectile = Fixture.World->SpawnActor<ACombatRoundProjectile>(Source->GetActorLocation(), FRotator::ZeroRotator);
        if (!Projectile) return false;
        int32 Impacts = 0;
        int32 Resolutions = 0;
        Projectile->OnImpact.AddLambda([&Impacts](AUnitBase* Caster, AUnitBase* Hit, float Damage)
        {
            ++Impacts;
            UCombatEffectLibrary::ApplyDamageToUnit(Caster, Hit, UGE_Damage::StaticClass(), Damage);
        });
        Projectile->OnResolved.AddLambda([&Resolutions](ACombatRoundProjectile*) { ++Resolutions; });
        Projectile->InitializeProjectile(Source, Target, Target->GetActorLocation(), 1000.0f, 17.0f, 12.0f, 2.0f, false, false);
        Projectile->AdvanceProjectile(1.0f);
        TestEqual(TEXT("The earliest unit or world obstruction resolves the projectile once"), Resolutions, 1);
        TestEqual(TEXT("Only a capsule contact before the wall delivers damage"), Impacts, bTargetBeforeWall ? 1 : 0);
        TestTrue(TEXT("Static, dynamic and initial-overlap walls preserve the protected target's HP"), FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), bTargetBeforeWall ? 83.0f : 100.0f));
        if (bInitialWallOverlap) TestTrue(TEXT("A projectile already inside a wall does not advance"), Projectile->GetActorLocation().Equals(Source->GetActorLocation()));
        Projectile->AdvanceProjectile(1.0f);
        TestEqual(TEXT("Settled collision never repeats completion"), Resolutions, 1);
        TestEqual(TEXT("Settled collision never repeats damage"), Impacts, bTargetBeforeWall ? 1 : 0);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundProjectileShapeTest, "ProjectA.Combat.Round.ProjectileCapsuleAndNonblockingShapes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundProjectileShapeTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (int32 Case = 0; Case < 4; ++Case)
    {
        FFixture Fixture;
        AUnitBase* Source = Fixture.AddUnit(FIntPoint(0, 0), ETeam::Player);
        AUnitBase* Target = Fixture.AddUnit(FIntPoint(0, 3), ETeam::Enemy);
        if (!Source || !Target) return false;
        const bool bOnlySensorInPath = Case == 2;
        if (!Fixture.AddObstacle(FVector(0.0f, 200.0f, 100.0f), FVector(60.0f, 10.0f, 80.0f), Case == 0 ? ECR_Ignore : ECR_Overlap)) return false;
        ACombatGridTile* PickingTile = Fixture.Grid->GetTileAtCoord(FIntPoint(2, 2));
        PickingTile->SetActorLocation(FVector(0.0f, 300.0f, 100.0f));
        PickingTile->SetActorEnableCollision(true);
        if (bOnlySensorInPath)
        {
            Target->SetActorLocation(FVector(250.0f, 600.0f, 100.0f), false);
            Fixture.AddPawnSensor(Target, FVector(-250.0f, -200.0f, 0.0f), FVector(40.0f));
        }
        if (Case == 3) Fixture.AddPawnSensor(Target, FVector(0.0f, -200.0f, 0.0f), FVector(40.0f));
        ACombatRoundProjectile* Projectile = Fixture.World->SpawnActor<ACombatRoundProjectile>(Source->GetActorLocation(), FRotator::ZeroRotator);
        if (!Projectile) return false;
        AUnitBase* HitUnit = nullptr;
        int32 Resolutions = 0;
        Projectile->OnImpact.AddLambda([&HitUnit](AUnitBase*, AUnitBase* Hit, float) { HitUnit = Hit; });
        Projectile->OnResolved.AddLambda([&Resolutions](ACombatRoundProjectile*) { ++Resolutions; });
        Projectile->InitializeProjectile(Source, Target, FVector(0.0f, 700.0f, 100.0f), 1000.0f, 17.0f, 12.0f, 2.0f, false, false);
        Projectile->AdvanceProjectile(1.0f);
        TestEqual(TEXT("Ignored shapes, trigger overlaps and visibility-only tiles do not block a capsule hit"), HitUnit, bOnlySensorInPath ? nullptr : Target);
        TestEqual(TEXT("A sensor without a capsule intersection cannot create extra impacts"), Resolutions, 1);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundProjectileRosterTest, "ProjectA.Combat.Round.ProjectileRosterIsolation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundProjectileRosterTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (int32 Case = 0; Case < 3; ++Case)
    {
        FFixture Fixture;
        AUnitBase* Source = Fixture.AddUnit(FIntPoint(0, 0), ETeam::Player);
        AUnitBase* Friend = Fixture.AddUnit(FIntPoint(0, 1), ETeam::Player);
        AUnitBase* OtherCombat = Fixture.AddUnit(FIntPoint(0, 2), ETeam::Enemy);
        AUnitBase* Target = Fixture.AddUnit(FIntPoint(0, 3), ETeam::Enemy);
        AUnitBase* Dead = Fixture.AddUnit(FIntPoint(1, 2), ETeam::Enemy);
        if (!Source || !Friend || !OtherCombat || !Target || !Dead) return false;
        Target->UnitIndex = OtherCombat->UnitIndex = 10;
        Dead->SetActorLocation(FVector(0.0f, 300.0f, 100.0f), false);
        Dead->Die();
        Dead->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        OtherCombat->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
        Dead->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
        const float DeadHP = Dead->GetAttributeSet()->GetHP();
        ACombatRoundProjectile* Projectile = Fixture.World->SpawnActor<ACombatRoundProjectile>(Source->GetActorLocation(), FRotator::ZeroRotator);
        if (!Projectile) return false;
        TArray<AUnitBase*> Allowed;
        if (Case != 1) Allowed = {Source, Friend, Dead, Target};
        Projectile->SetAllowedTargets(Allowed);
        AUnitBase* HitUnit = nullptr;
        int32 Resolutions = 0;
        Projectile->OnImpact.AddLambda([&HitUnit](AUnitBase* Caster, AUnitBase* Hit, float Damage)
        {
            HitUnit = Hit;
            UCombatEffectLibrary::ApplyDamageToUnit(Caster, Hit, UGE_Damage::StaticClass(), Damage);
        });
        Projectile->OnResolved.AddLambda([&Resolutions](ACombatRoundProjectile*) { ++Resolutions; });
        Projectile->InitializeProjectile(Source, Target, FVector(0.0f, 700.0f, 100.0f), 1000.0f, 17.0f, 12.0f, 2.0f, false, false);
        if (Case == 2) Projectile->SetAllowedTargets({OtherCombat});
        Projectile->AdvanceProjectile(1.0f);
        TestEqual(TEXT("Only the frozen encounter roster can receive the projectile"), HitUnit, Case == 1 ? nullptr : Target);
        TestEqual(TEXT("A restricted or empty roster still resolves flight once"), Resolutions, 1);
        TestTrue(TEXT("A same-index external enemy and eligible-roster ally or corpse never absorb the attack"), FMath::IsNearlyEqual(OtherCombat->GetAttributeSet()->GetHP(), 100.0f) && FMath::IsNearlyEqual(Friend->GetAttributeSet()->GetHP(), 100.0f) && FMath::IsNearlyEqual(Dead->GetAttributeSet()->GetHP(), DeadHP));
        TestTrue(TEXT("The permitted capsule receives damage once and an empty roster receives none"), FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), Case == 1 ? 100.0f : 83.0f));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundTagEffectContractTest, "ProjectA.Combat.Round.TagAndEffectContract", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundTagEffectContractTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    const FGameplayTag SourceTag = FGameplayTag::RequestGameplayTag(TEXT("Attack.Ranged"));
    const FGameplayTag TargetTag = FGameplayTag::RequestGameplayTag(TEXT("Attack.Close"));
    const FGameplayTag BlockedTag = FGameplayTag::RequestGameplayTag(TEXT("Status.Stunned"));
    FCombatRoundSkill Skill;
    Skill.Kind = ECombatRoundSkillKind::Projectile;
    Skill.Approach = ECombatRoundApproach::None;
    Skill.WindupSeconds = 0.05f;
    Skill.ProjectileSpeed = 1000.f;
    Skill.SourceTagQuery = FGameplayTagQuery::MakeQuery_MatchTag(SourceTag);
    Skill.TargetTagQuery = FGameplayTagQuery::MakeQuery_MatchTag(TargetTag);
    Skill.SourceBlockedTags.AddTag(BlockedTag);
    Skill.EffectTags.AddTag(SourceTag);
    // A native empty instant effect proves execution uses the selected class instead of fixed damage.
    // 네이티브 빈 즉시 효과로 실행 시 고정 피해가 아니라 선택한 클래스를 사용하는지 확인합니다.
    Skill.EffectClass = UGameplayEffect::StaticClass();
    FFixture Fixture;
    if (!Fixture.Initialize(1, 0.f, nullptr, FIntPoint(0, 3), 1, &Skill)) return false;
    AUnitBase* Source = Fixture.Humans[0];
    AUnitBase* Target = Fixture.Enemies[0];
    UAbilitySystemComponent* SourceASC = Source->GetAbilitySystemComponent();
    UAbilitySystemComponent* TargetASC = Target->GetAbilitySystemComponent();
    const FCombatRoundCommand Command = Fixture.Command(Source, Fixture.HumanSkillId, Target);
    TestFalse(TEXT("Missing source and target tags prevent planning"), Fixture.Round->CanPlanCommand(Command, Fixture.Error));
    SourceASC->AddLooseGameplayTag(SourceTag);
    TestFalse(TEXT("Source tags alone do not bypass target conditions"), Fixture.Round->CanPlanCommand(Command, Fixture.Error));
    TargetASC->AddLooseGameplayTag(TargetTag);
    TestTrue(TEXT("Matching source and target tags permit planning"), Fixture.Round->CanPlanCommand(Command, Fixture.Error));
    SourceASC->AddLooseGameplayTag(BlockedTag);
    TestFalse(TEXT("Blocked source tags prevent planning"), Fixture.Round->CanPlanCommand(Command, Fixture.Error));
    SourceASC->RemoveLooseGameplayTag(BlockedTag);
    SourceASC->BlockAbilitiesWithTags(FGameplayTagContainer(SourceTag));
    TestFalse(TEXT("GAS ability tag blocking also prevents planning"), Fixture.Round->CanPlanCommand(Command, Fixture.Error));
    SourceASC->UnBlockAbilitiesWithTags(FGameplayTagContainer(SourceTag));
    bool bSawEffectTags = false;
    int32 AppliedEffects = 0;
    const FDelegateHandle Applied = TargetASC->OnGameplayEffectAppliedDelegateToSelf.AddLambda([&](UAbilitySystemComponent*, const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle)
    {
        FGameplayTagContainer Tags;
        Spec.GetAllAssetTags(Tags);
        bSawEffectTags = Tags.HasTag(SourceTag);
        ++AppliedEffects;
    });
    if (!TestTrue(TEXT("Tag-valid plan is accepted"), Fixture.Submit(0, Command)) || !TestTrue(TEXT("Tag-valid round starts"), Fixture.Ready(0))) return false;
    for (int32 Step = 0; Step < 50 && Fixture.Round->GetView().PendingProjectiles == 0; ++Step) Fixture.Round->Tick(0.01f);
    TestEqual(TEXT("Release creates one independent projectile"), Fixture.Round->GetView().PendingProjectiles, 1);
    SourceASC->AddLooseGameplayTag(BlockedTag);
    Source->Die();
    TestTrue(TEXT("Released projectile settles after source tag changes and death"), Fixture.AdvanceUntilNextRound(1) || Fixture.Round->GetView().Phase == ECombatRoundPhase::Finished);
    TestEqual(TEXT("Authored effect executes exactly once after the caster dies"), AppliedEffects, 1);
    TestTrue(TEXT("Skill tags reach the actual GAS effect spec"), bSawEffectTags);
    TestTrue(TEXT("Empty authored effect does not fall back to damage"), FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 100.f));
    TargetASC->OnGameplayEffectAppliedDelegateToSelf.Remove(Applied);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundPlanningParityTest, "ProjectA.Combat.Round.LiveAndCheckpointPlanningParity", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundPlanningParityTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Skill;
    Skill.Kind = ECombatRoundSkillKind::Projectile;
    Skill.Approach = ECombatRoundApproach::Tile;
    Skill.SubActionPointCost = 1;
    FFixture Fixture;
    if (!Fixture.Initialize(2, 0.f, nullptr, FIntPoint(0, 3), 1, &Skill)) return false;
    const FCombatRoundView& View = Fixture.Round->GetView();
    FCombatCheckpointData Checkpoint;
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        FCombatCheckpointUnit& Unit = Checkpoint.Units.AddDefaulted_GetRef();
        Unit.RoundUnitId = Entry.UnitId;
        Unit.Team = Entry.Unit->GetTeam();
        Unit.bDead = !Entry.Unit->IsUnitAlive();
        Unit.MP = Entry.Unit->GetCurrentMP();
        Unit.SubAP = Entry.Unit->GetCurrentSubActionPoint();
        Unit.GridCoord = Entry.HomeCoord;
        for (USkillDefinitionDataAsset* Definition : Entry.Unit->GetEquippedSkillDataAssets()) Unit.Skills.Add(FSoftObjectPath(Definition));
        FCombatCheckpointRoundPlan& Plan = Checkpoint.RoundPlans.AddDefaulted_GetRef();
        Plan.UnitId = Entry.UnitId;
        Plan.Command = Entry.Command;
    }
    AUnitBase* Source = Fixture.Humans[0];
    FCombatRoundCommand Command = Fixture.Command(Source, Fixture.HumanSkillId, Fixture.Enemies[0]);
    for (int32 Case = 0; Case < 4; ++Case)
    {
        FCombatCheckpointData Candidate = Checkpoint;
        Command.DestinationCoord = Case == 1 ? FIntPoint(2, 0) : FIntPoint(1, 0);
        Command.TargetUnitId = Case == 2 ? Fixture.Humans[1]->UnitIndex : Fixture.Enemies[0]->UnitIndex;
        Command.SkillId = Case == 3 ? FName(TEXT("NotEquipped")) : Fixture.HumanSkillId;
        Candidate.RoundPlans[0].Command = Command;
        FText SavedError;
        const bool bLive = Fixture.Round->CanPlanCommand(Command, Fixture.Error);
        const bool bSaved = CombatPlanValidation::ValidateCheckpointPlans(Candidate, SavedError);
        TestEqual(TEXT("Live and saved plans agree on skill ownership, hostile targets and occupied destinations"), bLive, bSaved);
        TestEqual(TEXT("Only the valid unoccupied hostile action is accepted"), bLive, Case == 0);
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundProjectileTagGateTest, "ProjectA.Combat.Round.ProjectileTargetTagChanges", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundProjectileTagGateTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    const FGameplayTag RequiredTag = FGameplayTag::RequestGameplayTag(TEXT("Attack.Close"));
    for (bool bRemoveTag : {false, true})
    {
        FFixture Fixture;
        AUnitBase* Source = Fixture.AddUnit(FIntPoint(0, 0), ETeam::Player);
        AUnitBase* Target = Fixture.AddUnit(FIntPoint(0, 3), ETeam::Enemy);
        if (!Source || !Target) return false;
        Target->GetAbilitySystemComponent()->AddLooseGameplayTag(RequiredTag);
        ACombatRoundProjectile* Projectile = Fixture.World->SpawnActor<ACombatRoundProjectile>(Source->GetActorLocation(), FRotator::ZeroRotator);
        if (!Projectile) return false;
        Projectile->SetAllowedTargets({Target});
        Projectile->SetTargetTagConditions(FGameplayTagQuery::MakeQuery_MatchTag(RequiredTag), FGameplayTagContainer(), FGameplayTagContainer());
        int32 Hits = 0;
        Projectile->OnImpact.AddLambda([&Hits](AUnitBase*, AUnitBase*, float) { ++Hits; });
        Projectile->InitializeProjectile(Source, Target, Target->GetActorLocation(), 1000.f, 10.f, 12.f, 2.f, false, true);
        if (bRemoveTag) Target->GetAbilitySystemComponent()->RemoveLooseGameplayTag(RequiredTag);
        Projectile->AdvanceProjectile(1.f);
        TestTrue(TEXT("Tagged projectile always has bounded completion"), Projectile->HasResolved());
        TestEqual(TEXT("Target eligibility is rechecked at collision after launch"), Hits, bRemoveTag ? 0 : 1);
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundDebugRevivePlanningTest, "ProjectA.Combat.Round.DebugRevivePlanningAndReservations", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundDebugRevivePlanningTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    {
        FFixture Ordinary;
        if (!TestTrue(TEXT("Ordinary planning fixture initializes"), Ordinary.Initialize())) return false;
        AUnitBase* Unit = Ordinary.Humans[0];
        ACombatGridTile* Home = Unit->GetCurrentTile();
        Unit->Die();
        TestFalse(TEXT("Ordinary worlds reject coordinator revival"), Ordinary.Round->ReviveDebugUnit(Ordinary.Controllers[0], Unit->UnitIndex, Ordinary.Error));
        TestFalse(TEXT("Ordinary worlds also reject direct unit revival"), Unit->ReviveForDebug(Home));
        TestFalse(TEXT("Rejected revival leaves the ordinary unit dead"), Unit->IsUnitAlive());
    }
    {
        FFixture RouteFixture;
        if (!TestTrue(TEXT("Debug revival route fixture initializes with a three-tile move range"), RouteFixture.EnableDebugWorld() && RouteFixture.Initialize(2, 10.f, nullptr, FIntPoint(0, 3), 1, nullptr, 20.f, true, false, 3))) return false;
        AUnitBase* Mover = RouteFixture.Humans[0];
        AUnitBase* DeadAlly = RouteFixture.Humans[1];
        ACombatGridTile* DeadHome = DeadAlly->GetCurrentTile();
        RouteFixture.Controllers[1]->SetAsLocalPlayerController();
        DeadAlly->Die();
        // Force the surviving unit's valid route through the dead ally's unreserved home tile.
        // 생존 유닛의 유효한 경로가 목적지로 예약되지 않은 사망 아군의 원래 칸을 지나도록 만듭니다.
        if (!TestNotNull(TEXT("First alternate route tile is occupied"), RouteFixture.AddUnit(FIntPoint(1, 1), ETeam::Player)) || !TestNotNull(TEXT("Second alternate route tile is occupied"), RouteFixture.AddUnit(FIntPoint(2, 1), ETeam::Player))) return false;
        const FIntPoint MoveDestination(3, 0);
        if (!TestTrue(TEXT("A surviving ally reserves a route through the dead ally's home"), RouteFixture.Move(0, Mover, MoveDestination))) return false;
        const int32 OriginalAP = Mover->GetCurrentMP();
        const int32 OriginalSAP = Mover->GetCurrentSubActionPoint();
        if (!TestTrue(TEXT("Revival chooses a fallback outside the existing SAP route"), RouteFixture.Round->ReviveDebugUnit(RouteFixture.Controllers[1], DeadAlly->UnitIndex, RouteFixture.Error))) return false;
        TestTrue(TEXT("Revival keeps the intermediate home empty and uses the first path-safe fallback"), !DeadHome->GetOccupyingUnit() && DeadAlly->GetCurrentTile() == RouteFixture.Grid->GetTileAtCoord(FIntPoint(0, 1)));
        TestTrue(TEXT("The original SAP reservation and resources remain unchanged"), RouteFixture.Round->GetView().Units[0].bHasMovePlan && RouteFixture.Round->GetView().Units[0].MoveDestinationCoord == MoveDestination && Mover->GetCurrentMP() == OriginalAP && Mover->GetCurrentSubActionPoint() == OriginalSAP);
        TestTrue(TEXT("The original SAP route is still valid after revival"), RouteFixture.Round->CanMoveUnit(Mover->UnitIndex, MoveDestination, RouteFixture.Error));
        TestTrue(TEXT("The surviving owner can ready without changing the preserved movement plan"), RouteFixture.Ready(0));
    }
    FFixture Fixture;
    if (!TestTrue(TEXT("Native debug world and two-owner battle initialize"), Fixture.EnableDebugWorld() && Fixture.Initialize(2))) return false;
    AUnitBase* Unit = Fixture.Humans[0];
    AUnitBase* Other = Fixture.Humans[1];
    ACombatRoundCoordinator* Round = Fixture.Round;
    ACombatGridTile* Home = Unit->GetCurrentTile();
    UAbilitySystemComponent* ASC = Unit->GetAbilitySystemComponent();
    const TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills = Unit->GetEquippedSkillDataAssets();
    const TArray<FName> SkillIds = Round->GetView().Units[0].SkillIds;
    const FGuid CombatId = Round->GetView().CombatId;
    const int32 RoundNumber = Round->GetView().RoundNumber;
    const FTransform MeshTransform = Unit->GetMesh()->GetRelativeTransform();
    const ECollisionEnabled::Type CapsuleCollision = Unit->GetCapsuleComponent()->GetCollisionEnabled();
    if (!TestTrue(TEXT("The owned unit spends both action resources"), Unit->ConsumeMP(Unit->GetCurrentMP()) && Unit->ConsumeSubActionPoint(Unit->GetCurrentSubActionPoint()))) return false;
    ASC->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), 0.f);
    ASC->SetNumericAttributeBase(UAS_Unit::GetShieldAttribute(), 17.f);
    Unit->Die();
    if (!TestTrue(TEXT("An owned dead ally revives during planning"), Round->ReviveDebugUnit(Fixture.Controllers[0], Unit->UnitIndex, Fixture.Error))) return false;
    TestTrue(TEXT("Planning revival preserves the actor, ability component and equipped skill assets"), Unit->IsUnitAlive() && Round->GetView().Units[0].Unit == Unit && Unit->GetAbilitySystemComponent() == ASC && Unit->GetEquippedSkillDataAssets() == Skills && Round->GetView().Units[0].SkillIds == SkillIds);
    TestEqual(TEXT("Revival restores full HP"), Unit->GetAttributeSet()->GetHP(), Unit->GetAttributeSet()->GetMaxHP());
    TestEqual(TEXT("Revival clears the old shield"), Unit->GetAttributeSet()->GetShield(), 0.f);
    TestEqual(TEXT("Revival restores MP"), Unit->GetCurrentMP(), Unit->GetMaxMP());
    TestEqual(TEXT("Revival restores SAP"), Unit->GetCurrentSubActionPoint(), Unit->GetMaxSubActionPoint());
    TestTrue(TEXT("An available home remains the preferred revive tile"), Unit->GetCurrentTile() == Home && Home->GetOccupyingUnit() == Unit);
    TestTrue(TEXT("Planning revival preserves combat and round identities and clears the revived draft"), Round->GetView().CombatId == CombatId && Round->GetView().RoundNumber == RoundNumber && Round->GetView().Phase == ECombatRoundPhase::Planning && Round->GetView().Units[0].Command.SkillId.IsNone() && !Round->GetView().Units[0].bReady);
    TestTrue(TEXT("Revival restores capsule collision and the original mesh attachment and transform"), Unit->GetCapsuleComponent()->GetCollisionEnabled() == CapsuleCollision && Unit->GetMesh()->GetAttachParent() == Unit->GetCapsuleComponent() && Unit->GetMesh()->GetRelativeTransform().Equals(MeshTransform));
    TestTrue(TEXT("Movement stays under the round coordinator"), Unit->GetCharacterMovement()->MovementMode == MOVE_None && Unit->GetVelocity().IsNearlyZero());
    TestFalse(TEXT("A living ally cannot be revived twice"), Round->ReviveDebugUnit(Fixture.Controllers[0], Unit->UnitIndex, Fixture.Error));

    // Reserve the dead unit's home for an MP approach and the next free tile for another unit's SAP move.
    // 사망 유닛의 원래 칸은 MP 접근에, 다음 빈 칸은 다른 유닛의 SAP 이동에 예약합니다.
    Unit->Die();
    FCombatRoundCommand Approach = Fixture.Command(Other, TEXT("MoveShot"), Fixture.Enemies[0]);
    Approach.DestinationCoord = Home->GridCoord;
    if (!TestTrue(TEXT("Another owner can reserve the vacant home and adjacent SAP tile"), Fixture.Submit(1, Approach) && Fixture.Move(1, Other, FIntPoint(1, 0)))) return false;
    TArray<AUnitBase*> Blockers;
    for (FIntPoint Coord : {FIntPoint(3, 0), FIntPoint(0, 1), FIntPoint(1, 1), FIntPoint(2, 1), FIntPoint(3, 1)})
    {
        AUnitBase* Blocker = Fixture.AddUnit(Coord, ETeam::Player);
        if (!TestNotNull(TEXT("Occupied fallback fixture tile exists"), Blocker)) return false;
        Blockers.Add(Blocker);
    }
    TestFalse(TEXT("Occupied tiles and both kinds of reservations prevent revival when no tile remains"), Round->ReviveDebugUnit(Fixture.Controllers[0], Unit->UnitIndex, Fixture.Error));
    TestFalse(TEXT("No-space rejection leaves the same unit dead"), Unit->IsUnitAlive());
    ACombatGridTile* Fallback = Blockers[0]->GetCurrentTile();
    Fallback->SetOccupyingUnit(nullptr);
    Blockers[0]->Destroy();
    if (!TestTrue(TEXT("A single unreserved fallback allows repeat revival"), Round->ReviveDebugUnit(Fixture.Controllers[0], Unit->UnitIndex, Fixture.Error))) return false;
    TestTrue(TEXT("Fallback revival leaves MP and SAP reservations untouched"), Unit->GetCurrentTile() == Fallback && Round->GetView().Units[0].HomeCoord == Fallback->GridCoord && !Home->GetOccupyingUnit() && !Fixture.Grid->GetTileAtCoord(FIntPoint(1, 0))->GetOccupyingUnit() && Round->GetView().Units[1].Command.DestinationCoord == Home->GridCoord && Round->GetView().Units[1].bHasMovePlan && Round->GetView().Units[1].MoveDestinationCoord == FIntPoint(1, 0));
    Other->Die();
    TestFalse(TEXT("A local controller cannot revive another owner's dead ally"), Round->ReviveDebugUnit(Fixture.Controllers[0], Other->UnitIndex, Fixture.Error));
    Fixture.Enemies[0]->Die();
    TestFalse(TEXT("A local controller cannot revive a dead enemy"), Round->ReviveDebugUnit(Fixture.Controllers[0], Fixture.Enemies[0]->UnitIndex, Fixture.Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundDebugReviveFinishedTest, "ProjectA.Combat.Round.DebugReviveFinishedAndReenterCombat", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundDebugReviveFinishedTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    int32 ResultCount = 0;
    FFixture Fixture;
    if (!TestTrue(TEXT("Native debug battle initializes"), Fixture.EnableDebugWorld() && Fixture.Initialize())) return false;
    AUnitBase* Unit = Fixture.Humans[0];
    AUnitBase* Enemy = Fixture.Enemies[0];
    ACombatRoundCoordinator* Round = Fixture.Round;
    const FGuid CombatId = Round->GetView().CombatId;
    const FGuid ManagerCombatId = Fixture.Combat->GetCombatInstanceId();
    const FGuid RuntimeUnitId = Fixture.Combat->GetRuntimeUnitId(Unit);
    const TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills = Unit->GetEquippedSkillDataAssets();
    Fixture.Combat->OnCombatResult.AddLambda([&ResultCount](ECombatResult) { ++ResultCount; });
    if (!TestTrue(TEXT("The original battle enters resolution"), Fixture.Ready(0))) return false;
    Unit->Die();
    for (int32 Step = 0; Step < 1000 && Round->IsRoundSessionActive(); ++Step) Round->Tick(0.01f);
    if (!TestTrue(TEXT("The original battle settles as a defeat"), Round->GetView().Phase == ECombatRoundPhase::Finished && Fixture.Combat->GetCombatResult() == ECombatResult::Defeat && !Fixture.Combat->IsCombatActive())) return false;
    TestEqual(TEXT("The first defeat publishes one result"), ResultCount, 1);
    const int32 FinishedRound = Round->GetView().RoundNumber;
    if (!TestTrue(TEXT("Finished revival reopens planning with a living enemy"), Round->ReviveDebugUnit(Fixture.Controllers[0], Unit->UnitIndex, Fixture.Error))) return false;
    TestTrue(TEXT("Revival keeps combat and runtime unit identities and the equipped assets"), Round->GetView().CombatId == CombatId && Fixture.Combat->GetCombatInstanceId() == ManagerCombatId && Fixture.Combat->GetRuntimeUnitId(Unit) == RuntimeUnitId && Unit->GetEquippedSkillDataAssets() == Skills);
    TestTrue(TEXT("The next planning round clears the old manager result and becomes active"), Round->GetView().Phase == ECombatRoundPhase::Planning && Round->GetView().RoundNumber == FinishedRound + 1 && Fixture.Combat->GetCombatResult() == ECombatResult::None && Fixture.Combat->IsCombatActive());
    const float EnemyHP = Enemy->GetAttributeSet()->GetHP();
    const int32 ResumedRound = Round->GetView().RoundNumber;
    if (!TestTrue(TEXT("The revived unit can submit and execute an existing equipped attack"), Fixture.Submit(0, Fixture.Command(Unit, TEXT("Arrow"), Enemy)) && Fixture.Ready(0))) return false;
    if (!TestTrue(TEXT("The revived unit completes another round"), Fixture.AdvanceUntilNextRound(ResumedRound))) return false;
    TestTrue(TEXT("The resumed attack applies damage through the normal execution path"), Enemy->GetAttributeSet()->GetHP() < EnemyHP);
    TestEqual(TEXT("Successful resumed rounds do not duplicate the defeat callback"), ResultCount, 1);
    if (!TestTrue(TEXT("A second defeat can start in the resumed combat"), Fixture.Ready(0))) return false;
    Unit->Die();
    for (int32 Step = 0; Step < 1000 && Round->IsRoundSessionActive(); ++Step) Round->Tick(0.01f);
    TestTrue(TEXT("The same combat can settle as defeat again"), Round->GetView().Phase == ECombatRoundPhase::Finished && Fixture.Combat->GetCombatResult() == ECombatResult::Defeat && Round->GetView().CombatId == CombatId);
    TestEqual(TEXT("Clearing the previous result permits exactly one second defeat callback"), ResultCount, 2);
    Round->Tick(1.f);
    TestEqual(TEXT("Finished ticks do not duplicate the second result"), ResultCount, 2);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundDebugAddGuardsTest, "ProjectA.Combat.Round.DebugAddWorldAndPhaseGuards", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundDebugAddGuardsTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (int32 Scenario = 0; Scenario < 3; ++Scenario)
    {
        FFixture Fixture;
        if (Scenario != 0 && !TestTrue(TEXT("Native debug mode installs for guarded scenarios"), Fixture.EnableDebugWorld())) return false;
        if (!TestTrue(TEXT("Ordinary, configured Run or disposable debug battle initializes"), Scenario == 1 ? Fixture.Initialize() : Fixture.InitializeUnconfiguredCombat())) return false;
        if (Scenario == 2 && !TestTrue(TEXT("Disposable debug battle enters resolution"), Fixture.Ready(0))) return false;
        if (Scenario == 2) TestEqual(TEXT("Phase guard is exercised during resolution"), Fixture.Round->GetView().Phase, ECombatRoundPhase::Resolving);
        const FGuid CombatId = Fixture.Round->GetView().CombatId;
        const FGuid HumanId = Fixture.Combat->GetRuntimeUnitId(Fixture.Humans[0]);
        AUnitBase* Candidate = Fixture.AddUnit(FIntPoint(2, 0), ETeam::Player, APlayerUnit::StaticClass());
        if (!TestTrue(TEXT("A valid unregistered candidate exists"), Candidate && Fixture.GiveFixtureSkills(Candidate))) return false;
        TestFalse(TEXT("Ordinary worlds, configured Runs and resolving rounds reject addition in advance"), Fixture.Round->CanAddDebugUnit(Fixture.Controllers[0], false, Fixture.Error));
        TestFalse(TEXT("Direct addition cannot bypass the world, ownership or phase guard"), Fixture.Round->AddDebugUnit(Fixture.Controllers[0], Candidate, Fixture.Error));
        TestTrue(TEXT("Rejected addition preserves roster and all existing runtime identities"), Fixture.Round->GetView().Units.Num() == 2 && Fixture.Combat->GetRegisteredUnits().Num() == 2 && Fixture.Round->GetView().CombatId == CombatId && Fixture.Combat->GetRuntimeUnitId(Fixture.Humans[0]) == HumanId && !Fixture.Combat->GetRuntimeUnitId(Candidate).IsValid());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundDebugAddPlanningTest, "ProjectA.Combat.Round.DebugAddPreservesPlanningAndLimits", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundDebugAddPlanningTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FFixture Fixture;
    if (!TestTrue(TEXT("An unconfigured standalone debug battle initializes"), Fixture.EnableDebugWorld() && Fixture.InitializeUnconfiguredCombat())) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* Human = Fixture.Humans[0];
    AUnitBase* Enemy = Fixture.Enemies[0];
    Human->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), 73.f);
    if (!TestTrue(TEXT("Existing ally spends MP before adding characters"), Human->ConsumeMP(1))) return false;
    FCombatRoundCommand Approach = Fixture.Command(Human, TEXT("MoveShot"), Enemy);
    Approach.DestinationCoord = FIntPoint(1, 0);
    if (!TestTrue(TEXT("Existing MP approach and SAP move reserve distinct vacant tiles"), Fixture.Submit(0, Approach) && Fixture.Move(0, Human, FIntPoint(0, 1)))) return false;
    const FCombatRoundUnitView OriginalHuman = Round->GetView().Units[0];
    const FCombatRoundUnitView OriginalEnemy = Round->GetView().Units[1];
    const FGuid CombatId = Round->GetView().CombatId;
    const FGuid ManagerCombatId = Fixture.Combat->GetCombatInstanceId();
    const FGuid HumanId = Fixture.Combat->GetRuntimeUnitId(Human);
    const FGuid EnemyId = Fixture.Combat->GetRuntimeUnitId(Enemy);
    const int32 RoundNumber = Round->GetView().RoundNumber;
    const int32 MP = Human->GetCurrentMP();
    const int32 SubAP = Human->GetCurrentSubActionPoint();
    const TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills = Human->GetEquippedSkillDataAssets();
    ACombatGridTile* AllyTile = Round->FindDebugSpawnTile(false);
    if (!TestNotNull(TEXT("An unoccupied and unreserved allied spawn tile exists"), AllyTile)) return false;
    TestTrue(TEXT("Automatic placement avoids both the MP and SAP destination"), AllyTile->GridCoord != Approach.DestinationCoord && AllyTile->GridCoord != FIntPoint(0, 1));
    AUnitBase* AddedAlly = Fixture.AddUnit(AllyTile->GridCoord, ETeam::Player, APlayerUnit::StaticClass());
    if (!TestTrue(TEXT("The new ally is appended to the existing battle"), AddedAlly && Fixture.GiveFixtureSkills(AddedAlly) && Round->AddDebugUnit(Fixture.Controllers[0], AddedAlly, Fixture.Error))) return false;
    const FCombatRoundUnitView& AllyEntry = Round->GetView().Units.Last();
    TestTrue(TEXT("The appended ally has a new stable ID and belongs to the local participant"), AllyEntry.Unit == AddedAlly && AllyEntry.UnitId > OriginalEnemy.UnitId && AllyEntry.OwnerSlot == Round->GetParticipantSlot(Fixture.Controllers[0]) && !AllyEntry.bEnemy && !AllyEntry.bReady && Fixture.Combat->GetActionAuthority()->CanControllerControl(Fixture.Controllers[0], AddedAlly));
    TestTrue(TEXT("An appended ally is immediately eligible for skill editing"), Round->CanEditDebugUnit(Fixture.Controllers[0], AddedAlly->UnitIndex, Fixture.Error));
    ACombatGridTile* EnemyTile = Round->FindDebugSpawnTile(true);
    if (!TestNotNull(TEXT("An enemy spawn tile exists"), EnemyTile)) return false;
    AUnitBase* AddedEnemy = Fixture.AddUnit(EnemyTile->GridCoord, ETeam::Enemy);
    FName AddedEnemySkill;
    if (!TestTrue(TEXT("The new enemy is appended to the same battle"), AddedEnemy && Fixture.GiveRoundSkill(AddedEnemy, nullptr, AddedEnemySkill) && Round->AddDebugUnit(Fixture.Controllers[0], AddedEnemy, Fixture.Error))) return false;
    const FCombatRoundUnitView& EnemyEntry = Round->GetView().Units.Last();
    TestTrue(TEXT("The appended enemy receives a ready AI plan and no human ownership"), EnemyEntry.Unit == AddedEnemy && EnemyEntry.bEnemy && EnemyEntry.OwnerSlot == 0 && EnemyEntry.bReady);
    TestTrue(TEXT("Both additions preserve the combat, round and original unit identifiers"), Round->GetView().CombatId == CombatId && Fixture.Combat->GetCombatInstanceId() == ManagerCombatId && Round->GetView().RoundNumber == RoundNumber && Human->UnitIndex == OriginalHuman.UnitId && Enemy->UnitIndex == OriginalEnemy.UnitId && Fixture.Combat->GetRuntimeUnitId(Human) == HumanId && Fixture.Combat->GetRuntimeUnitId(Enemy) == EnemyId);
    TestTrue(TEXT("Both additions preserve current HP, spent resources and equipped skill assets"), FMath::IsNearlyEqual(Human->GetAttributeSet()->GetHP(), 73.f) && Human->GetCurrentMP() == MP && Human->GetCurrentSubActionPoint() == SubAP && Human->GetEquippedSkillDataAssets() == Skills && Round->GetView().Units[0].SkillIds == OriginalHuman.SkillIds);
    TestTrue(TEXT("Existing human and enemy commands and the SAP reservation remain intact"), SameCommand(Round->GetView().Units[0].Command, OriginalHuman.Command) && SameCommand(Round->GetView().Units[1].Command, OriginalEnemy.Command) && Round->GetView().Units[0].bHasMovePlan && Round->GetView().Units[0].MoveDestinationCoord == OriginalHuman.MoveDestinationCoord && !Fixture.Grid->GetTileAtCoord(Approach.DestinationCoord)->GetOccupyingUnit() && !Fixture.Grid->GetTileAtCoord(OriginalHuman.MoveDestinationCoord)->GetOccupyingUnit());

    AddedAlly->Die();
    for (int32 Index = 0; Index < 4; ++Index)
    {
        ACombatGridTile* Tile = Round->FindDebugSpawnTile(true);
        if (!TestNotNull(TEXT("An enemy tile is available before the total roster limit"), Tile)) return false;
        AUnitBase* Candidate = Fixture.AddUnit(Tile->GridCoord, ETeam::Enemy);
        FName SkillId;
        if (!TestTrue(TEXT("The roster grows to the eight-character limit"), Candidate && Fixture.GiveRoundSkill(Candidate, nullptr, SkillId) && Round->AddDebugUnit(Fixture.Controllers[0], Candidate, Fixture.Error))) return false;
    }
    TestEqual(TEXT("Dead characters remain part of the total roster"), Round->GetView().Units.Num(), 8);
    TestFalse(TEXT("The roster limit prevents another ally"), Round->CanAddDebugUnit(Fixture.Controllers[0], false, Fixture.Error));
    TestFalse(TEXT("The same roster limit prevents another enemy"), Round->CanAddDebugUnit(Fixture.Controllers[0], true, Fixture.Error));
    AUnitBase* Overflow = Fixture.AddUnit(AllyTile->GridCoord, ETeam::Player, APlayerUnit::StaticClass());
    if (!TestTrue(TEXT("A valid overflow candidate exists on the dead ally's vacant tile"), Overflow && Fixture.GiveFixtureSkills(Overflow))) return false;
    TestFalse(TEXT("Direct addition cannot exceed the roster limit"), Round->AddDebugUnit(Fixture.Controllers[0], Overflow, Fixture.Error));
    TestTrue(TEXT("Overflow leaves the registered roster and existing identities intact"), Fixture.Combat->GetRegisteredUnits().Num() == 8 && !Fixture.Combat->GetRuntimeUnitId(Overflow).IsValid() && Fixture.Combat->GetRuntimeUnitId(Human) == HumanId && Fixture.Combat->GetRuntimeUnitId(Enemy) == EnemyId);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundDebugAddFinishedTest, "ProjectA.Combat.Round.DebugAddResumesFinishedBattle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundDebugAddFinishedTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (bool bDefeat : {false, true})
    {
        FFixture Fixture;
        if (!TestTrue(TEXT("A disposable debug battle initializes for finished addition"), Fixture.EnableDebugWorld() && Fixture.InitializeUnconfiguredCombat())) return false;
        ACombatRoundCoordinator* Round = Fixture.Round;
        const FGuid CombatId = Round->GetView().CombatId;
        const FGuid HumanId = Fixture.Combat->GetRuntimeUnitId(Fixture.Humans[0]);
        const FGuid EnemyId = Fixture.Combat->GetRuntimeUnitId(Fixture.Enemies[0]);
        if (!TestTrue(TEXT("The original battle enters resolution"), Fixture.Ready(0))) return false;
        AUnitBase* Dead = bDefeat ? Fixture.Humans[0] : Fixture.Enemies[0];
        Dead->Die();
        for (int32 Step = 0; Step < 4000 && Round->IsRoundSessionActive(); ++Step) Round->Tick(0.01f);
        if (!TestTrue(TEXT("The original battle finishes with one defeated side"), Round->GetView().Phase == ECombatRoundPhase::Finished && Fixture.Combat->GetCombatResult() == (bDefeat ? ECombatResult::Defeat : ECombatResult::Victory))) return false;
        const int32 FinishedRound = Round->GetView().RoundNumber;
        ACombatGridTile* Tile = Round->FindDebugSpawnTile(!bDefeat);
        if (!TestNotNull(TEXT("A vacant tile exists for the defeated side"), Tile)) return false;
        AUnitBase* Added = Fixture.AddUnit(Tile->GridCoord, bDefeat ? ETeam::Player : ETeam::Enemy, bDefeat ? APlayerUnit::StaticClass() : AUnitBase::StaticClass());
        if (!TestTrue(TEXT("Adding a living character replaces the defeated side without reviving its corpse"), Added && Fixture.GiveFixtureSkills(Added) && Round->AddDebugUnit(Fixture.Controllers[0], Added, Fixture.Error))) return false;
        TestTrue(TEXT("Both living sides resume the next planning round and clear the previous result"), Round->GetView().Phase == ECombatRoundPhase::Planning && Round->GetView().RoundNumber == FinishedRound + 1 && Fixture.Combat->GetCombatResult() == ECombatResult::None && Fixture.Combat->IsCombatActive());
        TestTrue(TEXT("Resuming preserves the original actors and runtime IDs, including the corpse"), !Dead->IsUnitAlive() && Round->GetView().Units.Num() == 3 && Round->GetView().CombatId == CombatId && Fixture.Combat->GetRuntimeUnitId(Fixture.Humans[0]) == HumanId && Fixture.Combat->GetRuntimeUnitId(Fixture.Enemies[0]) == EnemyId);
        AUnitBase* Attacker = bDefeat ? Added : Fixture.Humans[0];
        AUnitBase* Target = bDefeat ? Fixture.Enemies[0] : Added;
        const int32 ResumedRound = Round->GetView().RoundNumber;
        const float TargetHP = Target->GetAttributeSet()->GetHP();
        if (!TestTrue(TEXT("The resumed roster accepts a normal equipped attack"), Fixture.Submit(0, Fixture.Command(Attacker, TEXT("Arrow"), Target)) && Fixture.Ready(0))) return false;
        if (!TestTrue(TEXT("The resumed roster completes a normal round"), Fixture.AdvanceUntilNextRound(ResumedRound))) return false;
        TestTrue(TEXT("Normal combat execution can damage the newly added or surviving enemy"), Target->GetAttributeSet()->GetHP() < TargetHP);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundDebugSkillTimingTest, "ProjectA.Combat.Round.DebugSkillTimingPreservesDefinitionsAndRebuilds", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundDebugSkillTimingTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    {
        FCombatRoundSkill Authored;
        Authored.Kind = ECombatRoundSkillKind::GroundAttack;
        Authored.Approach = ECombatRoundApproach::None;
        Authored.bUseEffectCollision = true;
        Authored.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(FName(TEXT("Data.Damage"))));
        FFixture Fixture;
        if (!TestTrue(TEXT("A debug fixture with two planning owners initializes"), Fixture.EnableDebugWorld() && Fixture.Initialize(2, 10.f, nullptr, FIntPoint(0, 3), 1, &Authored))) return false;
        ACombatRoundCoordinator* Round = Fixture.Round;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Friend = Fixture.Humans[1];
        AUnitBase* Enemy = Fixture.Enemies[0];
        const TArray<TObjectPtr<USkillDefinitionDataAsset>> OriginalLoadout = Source->GetEquippedSkillDataAssets();
        USkillDefinitionDataAsset* Definition = OriginalLoadout[0];
        const FName SkillId(*Definition->GetPrimaryAssetId().ToString());
        const FCombatRoundSkill OriginalDefinition = Definition->RoundDefinition;
        Fixture.Controllers[1]->SetAsLocalPlayerController();
        if (!TestTrue(TEXT("A second debug owner can equip the same authored asset"), Round->SetDebugUnitSkills(Fixture.Controllers[1], Friend->UnitIndex, {Definition}, Fixture.Error))) return false;
        if (!TestNotNull(TEXT("The shared authored skill is present in the runtime cache"), Round->FindSkill(SkillId))) return false;
        const FCombatRoundSkill OriginalRuntime = *Round->FindSkill(SkillId);
        const FCombatRoundCommand EnemyCommand = Round->GetView().Units[2].Command;
        if (!TestTrue(TEXT("Both owners plan the shared skill while only the first is ready"), Fixture.Submit(0, Fixture.Command(Source, SkillId, Enemy)) && Fixture.Submit(1, Fixture.Command(Friend, SkillId, Enemy)) && Fixture.Ready(0))) return false;
        FCombatDebugSkillTiming Current;
        FCombatDebugSkillTiming Original;
        FSoftObjectPath Asset;
        if (!TestTrue(TEXT("The public timing read identifies the original authored asset"), Round->GetDebugSkillTiming(Source->UnitIndex, SkillId, Current, Original, Asset, Fixture.Error) && Asset == FSoftObjectPath(Definition))) return false;
        FCombatDebugSkillTiming Tuned = Current;
        Tuned.WindupSeconds = 0.4f;
        Tuned.EffectHitDelaySeconds = 0.25f;
        Tuned.EffectDuration = 0.75f;
        Tuned.ProjectileSpeed = 320.f;
        Tuned.WeaponTraceDuration = 0.3f;
        if (!TestTrue(TEXT("The owner can apply temporary timing to the shared skill"), Round->SetDebugSkillTiming(Fixture.Controllers[0], Source->UnitIndex, SkillId, Tuned, Fixture.Error))) return false;
        FCombatRoundSkill Expected = OriginalRuntime;
        Expected.WindupSeconds = Tuned.WindupSeconds;
        Expected.EffectHitDelaySeconds = Tuned.EffectHitDelaySeconds;
        Expected.EffectDuration = Tuned.EffectDuration;
        Expected.ProjectileSpeed = Tuned.ProjectileSpeed;
        Expected.WeaponTraceDuration = Tuned.WeaponTraceDuration;
        TestTrue(TEXT("Only the requested timing values change; tags costs references and policy remain identical"), FCombatRoundSkill::StaticStruct()->CompareScriptStruct(&Expected, Round->FindSkill(SkillId), 0));
        TestTrue(TEXT("Applying timing leaves the original data asset untouched"), FCombatRoundSkill::StaticStruct()->CompareScriptStruct(&OriginalDefinition, &Definition->RoundDefinition, 0));
        TestTrue(TEXT("All human holders lose their plans and readiness while the enemy command remains"), Round->GetView().Units[0].Command.SkillId.IsNone() && Round->GetView().Units[1].Command.SkillId.IsNone() && !Round->GetView().Units[0].bReady && !Round->GetView().Units[1].bReady && SameCommand(EnemyCommand, Round->GetView().Units[2].Command));
        const int32 Revision = Round->GetView().PlanRevision;
        for (int32 Case = 0; Case < 5; ++Case)
        {
            FCombatDebugSkillTiming Invalid = Tuned;
            if (Case == 0) Invalid.WindupSeconds = std::numeric_limits<float>::quiet_NaN();
            else if (Case == 1) Invalid.EffectHitDelaySeconds = 10.5f;
            else if (Case == 2) Invalid.EffectDuration = 0.f;
            else if (Case == 3) Invalid.ProjectileSpeed = -1.f;
            else Invalid.WeaponTraceDuration = std::numeric_limits<float>::infinity();
            TestFalse(TEXT("Nonfinite and out-of-range timing cannot replace a valid override"), Round->SetDebugSkillTiming(Fixture.Controllers[0], Source->UnitIndex, SkillId, Invalid, Fixture.Error));
        }
        TestFalse(TEXT("The caller cannot tune another owner's unit"), Round->SetDebugSkillTiming(Fixture.Controllers[0], Friend->UnitIndex, SkillId, Tuned, Fixture.Error));
        TestTrue(TEXT("Rejected requests preserve both runtime profile and planning revision"), Round->GetView().PlanRevision == Revision && FCombatRoundSkill::StaticStruct()->CompareScriptStruct(&Expected, Round->FindSkill(SkillId), 0));
        if (!TestTrue(TEXT("Changing the loadout rebuilds the shared skill cache"), Round->SetDebugUnitSkills(Fixture.Controllers[0], Source->UnitIndex, {Definition}, Fixture.Error))) return false;
        TestTrue(TEXT("Loadout reconstruction preserves the active temporary timing"), FCombatRoundSkill::StaticStruct()->CompareScriptStruct(&Expected, Round->FindSkill(SkillId), 0));
        if (!TestTrue(TEXT("The owner restores the original timing through the public reset API"), Round->ResetDebugSkillTiming(Fixture.Controllers[0], Source->UnitIndex, SkillId, Fixture.Error))) return false;
        TestTrue(TEXT("Reset restores the complete original runtime contract"), FCombatRoundSkill::StaticStruct()->CompareScriptStruct(&OriginalRuntime, Round->FindSkill(SkillId), 0));
        if (!TestTrue(TEXT("A later cache rebuild keeps the reset values"), Round->SetDebugUnitSkills(Fixture.Controllers[0], Source->UnitIndex, OriginalLoadout, Fixture.Error))) return false;
        TestTrue(TEXT("Reset removes the override instead of hiding it until rebuild"), FCombatRoundSkill::StaticStruct()->CompareScriptStruct(&OriginalRuntime, Round->FindSkill(SkillId), 0));
        if (!TestTrue(TEXT("The unchanged skill still starts normal resolution"), Fixture.Submit(0, Fixture.Command(Source, SkillId, Enemy)) && Fixture.Ready(0) && Fixture.Ready(1))) return false;
        TestFalse(TEXT("Timing changes are rejected after plans lock"), Round->SetDebugSkillTiming(Fixture.Controllers[0], Source->UnitIndex, SkillId, Tuned, Fixture.Error));
        TestFalse(TEXT("Reset cannot bypass the resolving-phase guard"), Round->ResetDebugSkillTiming(Fixture.Controllers[0], Source->UnitIndex, SkillId, Fixture.Error));
        TestTrue(TEXT("Resolving rejection preserves runtime and authored data"), FCombatRoundSkill::StaticStruct()->CompareScriptStruct(&OriginalRuntime, Round->FindSkill(SkillId), 0) && FCombatRoundSkill::StaticStruct()->CompareScriptStruct(&OriginalDefinition, &Definition->RoundDefinition, 0));
    }
    {
        FFixture Fixture;
        if (!TestTrue(TEXT("A disposable debug roster initializes for spawn reconstruction"), Fixture.EnableDebugWorld() && Fixture.InitializeUnconfiguredCombat())) return false;
        AUnitBase* Source = Fixture.Humans[0];
        const FName SkillId = Fixture.SkillId(Source, TEXT("Strike"));
        FCombatDebugSkillTiming Current;
        FCombatDebugSkillTiming Original;
        FSoftObjectPath Asset;
        if (!TestTrue(TEXT("The existing skill exposes its debug timing"), Fixture.Round->GetDebugSkillTiming(Source->UnitIndex, SkillId, Current, Original, Asset, Fixture.Error))) return false;
        Current.WindupSeconds += 0.125f;
        if (!TestTrue(TEXT("A temporary override is active before spawning"), Fixture.Round->SetDebugSkillTiming(Fixture.Controllers[0], Source->UnitIndex, SkillId, Current, Fixture.Error))) return false;
        ACombatGridTile* Tile = Fixture.Round->FindDebugSpawnTile(true);
        if (!TestNotNull(TEXT("The debug enemy has a legal free tile"), Tile)) return false;
        AUnitBase* Added = Fixture.AddUnit(Tile->GridCoord, ETeam::Enemy);
        FName AddedSkillId;
        if (!TestTrue(TEXT("Adding a debug enemy rebuilds the complete skill cache"), Added && Fixture.GiveRoundSkill(Added, nullptr, AddedSkillId) && Fixture.Round->AddDebugUnit(Fixture.Controllers[0], Added, Fixture.Error))) return false;
        if (!TestNotNull(TEXT("Roster reconstruction retains the existing skill"), Fixture.Round->FindSkill(SkillId))) return false;
        TestEqual(TEXT("Roster reconstruction retains existing timing overrides"), Fixture.Round->FindSkill(SkillId)->WindupSeconds, Current.WindupSeconds);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundChainLifecycleTest, "ProjectA.Combat.Chain.CoordinatorPowerCostsRoundLockAndStopCleanup", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundChainLifecycleTest::RunTest(const FString& Parameters)
{
    for (bool bStopDuringChain : {false, true})
    {
        CombatRoundTests::FFixture Fixture;
        FCombatRoundSkill Skill = CombatChainTests::Skill();
        Skill.Chain.JumpDistance = 250.f;
        Skill.Chain.JumpIntervalSeconds = 0.5f;
        if (!TestTrue(TEXT("The existing owned round fixture equips a transient chain with four passive enemies"), Fixture.Initialize(1, 20.f, nullptr, FIntPoint(0, 3), 4, &Skill, 20.f, false))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        ACombatRoundCoordinator* Round = Fixture.Round;
        const int32 InitialRound = Round->GetView().RoundNumber;
        bool bOriginalGasContext = true;
        int32 AppliedEffects = 0;
        const FDelegateHandle Applied = Source->GetAbilitySystemComponent()->OnGameplayEffectAppliedDelegateToTarget.AddLambda([&](UAbilitySystemComponent*, const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle)
        {
            bOriginalGasContext &= Spec.GetContext().GetOriginalInstigator() == Source && Spec.GetContext().GetSourceObject() == Source;
            ++AppliedEffects;
        });
        if (!TestTrue(TEXT("The server validates and locks the chain plan through the normal command API"), Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Fixture.Enemies[0])) && Fixture.Ready(0))) return false;
        TestEqual(TEXT("Locking a multi-target attack pays one action cost"), Source->GetCurrentMP(), 1);
        for (int32 Step = 0; Step < 100 && Fixture.Enemies[0]->GetAttributeSet()->GetHP() == 100.f; ++Step) Round->Tick(0.01f);
        TestTrue(TEXT("The first actual GAS hit leaves the next delayed target untouched"), Fixture.Enemies[0]->GetAttributeSet()->GetHP() == 80.f && Fixture.Enemies[1]->GetAttributeSet()->GetHP() == 100.f);
        bool bActionsSettled = true;
        for (const FCombatRoundUnitView& Unit : Round->GetView().Units) bActionsSettled &= CombatRoundRules::IsTerminal(Unit.ActionPhase);
        TestTrue(TEXT("The managed chain keeps a completed action set in the same resolving round"), bActionsSettled && Round->GetView().PendingEffects == 1 && Round->GetView().Phase == ECombatRoundPhase::Resolving && Round->GetView().RoundNumber == InitialRound);
        TestEqual(TEXT("The first jump does not charge another action point"), Source->GetCurrentMP(), 1);
        if (bStopDuringChain)
        {
            ACombatChainEffectActor* Chain = nullptr;
            for (TActorIterator<ACombatChainEffectActor> It(Fixture.World.Get()); It; ++It)
            {
                if (It->GetOwner() == Round && !It->HasResolved()) Chain = *It;
            }
            if (!TestNotNull(TEXT("The coordinator owns a live chain effect for cleanup"), Chain)) return false;
            // Initialize actors through the engine before routing EndPlay; BeginPlay alone does not initialize a native fixture actor.
            // BeginPlay만으로 네이티브 픽스처 액터가 초기화되지 않으므로 엔진 액터 초기화 후 EndPlay를 연결합니다.
            Fixture.World->InitializeActorsForPlay(FURL(), false);
            if (!TestTrue(TEXT("The engine initializes the disposable effect without beginning the world"), Chain->IsActorInitialized() && !Fixture.World->HasBegunPlay())) return false;
            Chain->DispatchBeginPlay();
            Round->StopRound();
            Chain->AdvanceEffect(10.f, 10.0);
            TestTrue(TEXT("Stopping the round destroys the effect and removes its pending lock"), Chain->IsActorBeingDestroyed() && Chain->HasResolved() && Round->GetView().PendingEffects == 0 && Round->GetView().Phase == ECombatRoundPhase::Finished);
            TestTrue(TEXT("Round cleanup prevents remaining chained GAS damage"), AppliedEffects == 1 && Fixture.Enemies[1]->GetAttributeSet()->GetHP() == 100.f && Fixture.Enemies[2]->GetAttributeSet()->GetHP() == 100.f);
            int32 RemainingHolders = 0;
            for (TActorIterator<AActor> It(Fixture.World.Get()); It; ++It)
            {
                if (It->GetOwner() == Chain && !It->IsActorBeingDestroyed()) ++RemainingHolders;
            }
            TestEqual(TEXT("EndPlay also destroys independent segment holders"), RemainingHolders, 0);
        }
        else
        {
            for (int32 Step = 0; Step < 1000 && Round->GetView().Phase == ECombatRoundPhase::Resolving; ++Step)
            {
                TestEqual(TEXT("Every delayed jump preserves the single paid action point"), Source->GetCurrentMP(), 1);
                Round->Tick(0.01f);
            }
            TestTrue(TEXT("The round resumes planning only after chain completion"), Round->GetView().Phase == ECombatRoundPhase::Planning && Round->GetView().RoundNumber == InitialRound + 1 && Round->GetView().PendingEffects == 0);
            TestTrue(TEXT("Coordinator OnImpact forwards actual cumulative power to GAS"), Fixture.Enemies[0]->GetAttributeSet()->GetHP() == 80.f && Fixture.Enemies[1]->GetAttributeSet()->GetHP() == 90.f && Fixture.Enemies[2]->GetAttributeSet()->GetHP() == 95.f);
            TestTrue(TEXT("The fourth eligible enemy remains untouched at the configured total limit"), AppliedEffects == 3 && Fixture.Enemies[3]->GetAttributeSet()->GetHP() == 100.f);
        }
        TestTrue(TEXT("Coordinator execution retains the original caster in every GAS context"), bOriginalGasContext);
        Source->GetAbilitySystemComponent()->OnGameplayEffectAppliedDelegateToTarget.Remove(Applied);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundConsumableLifecycleTest, "ProjectA.Combat.Consumable.AuthoredHealOwnershipCostsAndInterruptedRelease", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundConsumableLifecycleTest::RunTest(const FString& Parameters)
{
    for (bool bInterrupted : {false, true})
    {
        FRunConsumableStack Stack;
        Stack.ItemTag = RunRecoveryRules::GetHealingItemTag();
        Stack.Skill = RunRecoveryRules::GetHealingSkillPath();
        Stack.Quantity = 1;
        FCombatRoundSkill Skill;
        FText Error;
        if (!TestTrue(TEXT("The real saved healing DA resolves through registered item and GAS effect tags"), RunRecoveryRules::ResolveStack(Stack, Skill, Error))) return false;
        TestEqual(TEXT("Authored trial healing is25HP"), Skill.Power, 25.f);
        TestEqual(TEXT("The authored healing potion costs no MP"), Skill.MPCost, 0);
        const TArray<FRunConsumableStack> Stacks{Stack};
        CombatRoundTests::FFixture Fixture;
        if (!TestTrue(TEXT("Consumable stock adds a skill without consuming an acquired slot"), Fixture.Initialize(1, 10.f, nullptr, FIntPoint(0, 3), 1, nullptr, 20.f, true, false, 1, &Stacks))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        ACombatRoundCoordinator* Round = Fixture.Round;
        const FCombatRoundCommand Command = Fixture.Command(Source, Skill.SkillId, Source);
        TestFalse(TEXT("Full HP cannot reserve an item or MP"), Round->CanPlanCommand(Command, Error));
        Source->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), 40.f);
        TestFalse(TEXT("AI cannot use the human consumable action"), CombatConsumableRules::CanUse(Source, Source, Skill, false));
        TestFalse(TEXT("The owner cannot spend this consumable on another actor"), CombatConsumableRules::CanUse(Source, Fixture.Enemies[0], Skill, true));
        Source->GetAbilitySystemComponent()->BlockAbilitiesWithTags(Skill.EffectTags);
        TestFalse(TEXT("GAS blocking tags reject the normal planning command"), Round->CanPlanCommand(Command, Error));
        Source->GetAbilitySystemComponent()->UnBlockAbilitiesWithTags(Skill.EffectTags);
        Source->Consumables[0].Quantity = 0;
        TestFalse(TEXT("Zero stock rejects the normal planning command"), Round->CanPlanCommand(Command, Error));
        Source->Consumables[0].Quantity = 1;
        int32 Applied = 0;
        bool bContextAndTags = true;
        const FDelegateHandle Handle = Source->GetAbilitySystemComponent()->OnGameplayEffectAppliedDelegateToTarget.AddLambda([&](UAbilitySystemComponent* TargetASC, const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle)
        {
            FGameplayTagContainer Tags;
            Spec.GetAllAssetTags(Tags);
            ++Applied;
            bContextAndTags &= TargetASC == Source->GetAbilitySystemComponent() && Spec.GetContext().GetOriginalInstigator() == Source && Tags.HasTagExact(Stack.ItemTag);
        });
        const int32 MPBefore = Source->GetCurrentMP();
        const bool bPlanned = Fixture.Submit(0, Command) && Fixture.Ready(0);
        if (!TestTrue(FString::Printf(TEXT("A valid own-human plan uses the existing submit and Ready APIs: %s"), *Fixture.Error.ToString()), bPlanned)) return false;
        TestEqual(TEXT("Locking spends the normal MP cost once"), Source->GetCurrentMP(), MPBefore - Skill.MPCost);
        TestEqual(TEXT("Ready has not consumed the item before release"), Source->Consumables[0].Quantity, 1);
        if (bInterrupted) Round->StopRound();
        for (int32 Step = 0; Step < 250 && Round->GetView().Phase == ECombatRoundPhase::Resolving; ++Step) Round->Tick(.01f);
        TestEqual(TEXT("Only actual successful release consumes one item"), Source->Consumables[0].Quantity, bInterrupted ? 1 : 0);
        TestEqual(TEXT("Only actual release applies native Instant GAS healing"), Source->GetAttributeSet()->GetHP(), bInterrupted ? 40.f : 65.f);
        TestEqual(TEXT("Repeated ticks never repeat the GAS application"), Applied, bInterrupted ? 0 : 1);
        TestTrue(TEXT("The original caster self-target and item tag reach the GAS spec"), bContextAndTags);
        Source->GetAbilitySystemComponent()->OnGameplayEffectAppliedDelegateToTarget.Remove(Handle);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFrontProtectionRuntimeReviewTest, "ProjectA.Review.FrontProtectionRuntime", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFrontProtectionRuntimeReviewTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Melee;
    Melee.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Melee);
    Melee.Approach = ECombatRoundApproach::None;
    FFixture Fixture;
    if (!TestTrue(TEXT("Both formations initialize in a disposable debug world"),
        Fixture.EnableDebugWorld() && Fixture.Initialize(2, 20.f, &Melee, FIntPoint(0, 3), 2, &Melee, 20.f, true, false, 1, nullptr,
            {FIntPoint(0, 0), FIntPoint(0, 1)}, {FIntPoint(0, 3), FIntPoint(0, 2)}))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* HumanRear = Fixture.Humans[0];
    AUnitBase* HumanFront = Fixture.Humans[1];
    AUnitBase* EnemyRear = Fixture.Enemies[0];
    AUnitBase* EnemyFront = Fixture.Enemies[1];
    TestTrue(TEXT("Both rear tiles display authoritative protection"), HumanRear->GetCurrentTile()->GetProtectedByFront() && EnemyRear->GetCurrentTile()->GetProtectedByFront());
    TestFalse(TEXT("The live target preview rejects a protected rear enemy"), Round->IsValidUnitTarget(HumanRear->UnitIndex, Fixture.HumanSkillId, EnemyRear->UnitIndex));
    TestFalse(TEXT("The server rejects a direct protected-target command"), Fixture.Submit(0, Fixture.Command(HumanRear, Fixture.HumanSkillId, EnemyRear)));
    TestTrue(TEXT("The enemy-side target preview applies the same protection"), !Round->IsValidUnitTarget(EnemyRear->UnitIndex, Fixture.EnemySkillId, HumanRear->UnitIndex));
    TestTrue(TEXT("The front enemy remains selectable"), Round->IsValidUnitTarget(HumanRear->UnitIndex, Fixture.HumanSkillId, EnemyFront->UnitIndex));
    CombatPlanValidation::FState State;
    for (const FCombatRoundUnitView& Unit : Round->GetView().Units)
    {
        for (FName Id : Unit.SkillIds)
        {
            if (!CombatPlanValidation::FindSkill(State, Id)) State.Skills.Add(*Round->FindSkill(Id));
        }
    }
    HumanRear->SetActorLocation(EnemyRear->GetActorLocation() + FVector(10.f, 0.f, 0.f));
    const int32 EnemyIndex = Round->GetView().Units.IndexOfByPredicate([EnemyRear](const FCombatRoundUnitView& Unit) { return Unit.Unit == EnemyRear; });
    const FCombatRoundCommand AICommand = CombatAIPlanning::ChooseCommand(Round->GetView(), State, EnemyIndex, [Round](const FCombatRoundCommand& Command)
    {
        FText Error;
        return Round->CanPlanCommand(Command, Error);
    });
    TestEqual(TEXT("AI skips the nearest protected rear unit and still chooses an available attack"), AICommand.TargetUnitId, HumanFront->UnitIndex);
    EnemyFront->Die();
    TestFalse(TEXT("Front death immediately clears the rear tile indicator"), EnemyRear->GetCurrentTile()->GetProtectedByFront());
    TestTrue(TEXT("Front death immediately unlocks live melee selection"), Round->IsValidUnitTarget(HumanRear->UnitIndex, Fixture.HumanSkillId, EnemyRear->UnitIndex));
    HumanFront->Die();
    TestFalse(TEXT("Ally front death clears ally rear protection"), HumanRear->GetCurrentTile()->GetProtectedByFront());
    Fixture.Controllers[1]->SetAsLocalPlayerController();
    if (!TestTrue(TEXT("The local owner's real debug revival restores the original front unit: ") + Fixture.Error.ToString(), Round->ReviveDebugUnit(Fixture.Controllers[1], HumanFront->UnitIndex, Fixture.Error))) return false;
    TestTrue(TEXT("Revival restores both the protection indicator and enemy selection restriction"),
        HumanRear->GetCurrentTile()->GetProtectedByFront() && !Round->IsValidUnitTarget(EnemyRear->UnitIndex, Fixture.EnemySkillId, HumanRear->UnitIndex));
    if (!TestTrue(TEXT("The front unit can reserve a legal sideways SAP move"), Fixture.Move(1, HumanFront, FIntPoint(1, 1)))) return false;
    TestTrue(TEXT("An uncommitted SAP reservation keeps the original protection"), HumanRear->GetCurrentTile()->GetProtectedByFront());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFrontProtectionAreaReviewTest, "ProjectA.Review.FrontProtectionAreaCollision", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFrontProtectionAreaReviewTest::RunTest(const FString& Parameters)
{
    FCombatRoundSkill Skill;
    Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Melee);
    Skill.Approach = ECombatRoundApproach::None;
    Skill.bUseMeleeAreaCollision = true;
    Skill.WindupSeconds = 0.05f;
    CombatRoundTests::FFixture Fixture;
    if (!TestTrue(TEXT("A real melee area cast initializes against a protected formation"),
        Fixture.Initialize(1, 20.f, nullptr, FIntPoint(0, 3), 2, &Skill, 20.f, true, false, 1, nullptr, {}, {FIntPoint(0, 3), FIntPoint(0, 2)}))) return false;
    AUnitBase* Source = Fixture.Humans[0];
    AUnitBase* Rear = Fixture.Enemies[0];
    AUnitBase* Front = Fixture.Enemies[1];
    Front->SetActorLocation(Source->GetActorLocation() + FVector(0.f, 110.f, 0.f));
    Rear->SetActorLocation(Source->GetActorLocation() + FVector(0.f, 130.f, 0.f));
    if (!TestTrue(TEXT("The cast legally selects the front unit and locks"), Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Front)) && Fixture.Ready(0))) return false;
    for (int32 Step = 0; Step < 30 && Rear->GetAttributeSet()->GetHP() == 100.f; ++Step) Fixture.Round->Tick(0.01f);
    TestTrue(TEXT("Authoritative area collision can still damage the protected rear unit"), Rear->GetCurrentTile()->GetProtectedByFront() && Rear->GetAttributeSet()->GetHP() < 100.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCurrentAttackStatBonusReviewTest, "ProjectA.Review.AttackStatBonusesReachServerDamage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCurrentAttackStatBonusReviewTest::RunTest(const FString& Parameters)
{
    const TArray<FName> Tags = {TEXT("Skill.Attack.Melee"), TEXT("Skill.Attack.Magic"), NAME_None};
    const float ExpectedDamage[] = {20.f, 17.f, 10.f};
    for (int32 Index = 0; Index < Tags.Num(); ++Index)
    {
        FCombatRoundSkill Skill;
        Skill.Kind = ECombatRoundSkillKind::GroundAttack;
        Skill.Approach = ECombatRoundApproach::None;
        Skill.HitRange = 1000.f;
        Skill.Power = 10.f;
        Skill.WindupSeconds = 0.05f;
        if (!Tags[Index].IsNone()) Skill.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(Tags[Index]));
        CombatRoundTests::FFixture Fixture;
        if (!TestTrue(TEXT("The server damage review creates an isolated equal-speed encounter."), Fixture.Initialize(1, 20.f, nullptr, FIntPoint(0, 3), 1, &Skill, 20.f))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Target = Fixture.Enemies[0];
        Source->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetStrengthAttribute(), 10.f);
        Source->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetIntelligenceAttribute(), 7.f);
        if (!TestTrue(TEXT("The owner submits and locks the tagged attack through the actual coordinator."),
            Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Target)) && Fixture.Ready(0))) return false;
        for (int32 Step = 0; Step < 80 && Target->GetAttributeSet()->GetHP() == 100.f; ++Step) Fixture.Round->Tick(0.05f);
        TestEqual(TEXT("Actual server hit damage adds Strength for melee, Intelligence for magic and no bonus for unclassified attacks."),
            Target->GetAttributeSet()->GetHP(), 100.f - ExpectedDamage[Index]);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundAutoBattleCooldownTest, "ProjectA.Combat.Round.AutoBattleUsesSkillsOnCooldown", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundAutoBattleCooldownTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    // The native world clock does not advance here, so the opening top-view intro is skipped.
    // 네이티브 월드 시계가 흐르지 않으므로 시작 탑뷰 소개 시간을 0으로 둡니다.
    UProjectAAutoBattleSettings* Settings = GetMutableDefault<UProjectAAutoBattleSettings>();
    const float SavedIntro = Settings->IntroSeconds;
    ON_SCOPE_EXIT { Settings->IntroSeconds = SavedIntro; };
    Settings->IntroSeconds = 0.f;
    FFixture Fixture;
    Fixture.UseAutoBattle(true);
    Fixture.bFreeAuthoredSkills = true;
    FCombatRoundSkill Skill;
    Skill.Power = 30.f;
    Skill.CooldownSeconds = 1.5f;
    if (!TestTrue(TEXT("An auto battle fixture with one cooldown skill initializes"), Fixture.Initialize(1, 10.f, nullptr, FIntPoint(0, 3), 1, &Skill, 20.f, false))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* Source = Fixture.Humans[0];
    AUnitBase* Target = Fixture.Enemies[0];
    TestTrue(TEXT("Regular combat starts in auto battle"), Round->IsAutoBattle());
    TestTrue(TEXT("Every living unit is ready without manual planning"), !Round->GetView().Units.ContainsByPredicate([](const FCombatRoundUnitView& Entry) { return IsValid(Entry.Unit) && Entry.Unit->IsUnitAlive() && !Entry.bReady; }));
    TestFalse(TEXT("Manual skill submission is rejected in auto battle"), Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Target)));
    TestEqual(TEXT("The rejection explains auto battle"), Fixture.Error.ToString(), FString(TEXT("자동 전투에서는 행동을 직접 선택할 수 없습니다.")));
    bool bSawResolving = false;
    bool bSawCooldown = false;
    int32 Hits = 0;
    float LastHP = Target->GetAttributeSet()->GetHP();
    for (int32 Step = 0; Step < 3000 && Round->IsRoundSessionActive() && Target->IsUnitAlive(); ++Step)
    {
        Round->Tick(0.01f);
        bSawResolving |= Round->GetView().Phase == ECombatRoundPhase::Resolving;
        for (const FCombatRoundUnitView& Entry : Round->GetView().Units)
        {
            if (Entry.Unit == Source) bSawCooldown |= Entry.SkillCooldowns.ContainsByPredicate([](float Remaining) { return Remaining > 0.f; });
        }
        const float HP = Target->GetAttributeSet()->GetHP();
        if (HP < LastHP) ++Hits;
        LastHP = HP;
    }
    TestTrue(TEXT("Auto battle resolves without any ready input"), bSawResolving);
    TestTrue(TEXT("A used skill publishes its remaining cooldown"), bSawCooldown);
    TestTrue(TEXT("The skill is reused after its cooldown"), Hits >= 2);
    TestTrue(TEXT("Repeated cooldown attacks defeat the passive enemy"), !Target->IsUnitAlive());
    return true;
}

#endif
