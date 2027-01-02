#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/CombatManager.h"
#include "Combat/Commands/CombatActionAuthority.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Combat/Round/CombatSkillEffectActor.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunWeaponActives.h"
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
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "Game/Run/RunLevelDesign.h"
#include "Engine/GameInstance.h"
#include "Tests/ProjectATestWorld.h"
#include "EngineUtils.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/GameModes/CombatDebugGameMode.h"
#include "Game/Run/RunParticipationLibrary.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/Ability/GA_DefaultAttack.h"
#include "GAS/Effect/GE_Damage.h"
#include "GAS/Effect/GE_Heal.h"
#include "Grid/Combat/CombatGridManager.h"
#include "Grid/Combat/CombatGridTile.h"
#include "Unit/UnitBase.h"
#include "Unit/PlayerUnit.h"
#include "Game/Run/RunTownEffects.h"
#include "UObject/StrongObjectPtr.h"
#include "Tests/CombatChainTestHelpers.h"
#include "Combat/Round/CombatConsumableRules.h"
#include "Combat/Round/CombatStatusRules.h"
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
        ProjectATests::FTestWorld World;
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
            World = ProjectATests::CreateWorld(ProjectATests::EWorldAI::Enabled);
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

        // Optional ordered loadout for the first human, registered under the aliases Loadout0, Loadout1, ...
        // 첫 인간 유닛의 선택적 장착 목록이며 Loadout0, Loadout1, ... 별칭으로 등록합니다.
        TArray<FCombatRoundSkill> FirstHumanLoadout;
        TFunction<bool(AUnitBase*)> ConfigureFirstHuman;
        TSubclassOf<AUnitBase> HumanClass = AUnitBase::StaticClass();
        TSubclassOf<AUnitBase> EnemyClass = AUnitBase::StaticClass();
        const FRunMonsterDefinition* EnemyStats = nullptr;
        bool bStartEnemyWithoutMP = false;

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
            return Unit->ConfigureProfession(100.0f, 2, Skills);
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
            Skill.Approach = ECombatRoundApproach::Location;
            Skill.TargetLoss = ECombatRoundTargetLoss::KeepLocation;
            Skill.Power = 20.0f;
            Skill.HitRange = 170.0f;
            Skill.WindupSeconds = 0.45f;
            Skills.Add(MakeSkill(Unit, TEXT("GroundStrike"), Skill));
            Skill = FCombatRoundSkill();
            Skill.Kind = ECombatRoundSkillKind::Projectile;
            Skill.Approach = ECombatRoundApproach::Location;
            Skill.TargetLoss = ECombatRoundTargetLoss::KeepLocation;
            Skill.Power = 15.0f;
            Skill.bTargetOnly = false;
            Skills.Add(MakeSkill(Unit, TEXT("MoveShot"), Skill));
            Skills.Add(MakeSkill(Unit, TEXT("Wait"), WaitDefinition()));
            // The only fixture skill that spends MP, for shortage checks; MP does not refill between rounds.
            // MP 부족 검사용으로 MP를 소모하는 유일한 시험 스킬이며 MP는 라운드 사이에 회복되지 않습니다.
            Skill = FCombatRoundSkill();
            Skill.Power = 20.0f;
            Skill.MPCost = 1;
            Skills.Add(MakeSkill(Unit, TEXT("Spell"), Skill));
            return Unit->ConfigureProfession(100.0f, 2, Skills);
        }

        bool Initialize(int32 HumanCount = 1, float EnemySpeed = 10.0f, const FCombatRoundSkill* EnemySkill = nullptr,
            FIntPoint EnemyCoord = FIntPoint(0, 3), int32 EnemyCount = 1, const FCombatRoundSkill* FirstHumanSkill = nullptr,
            float FirstHumanSpeed = 20.0f, bool bUseFixtureSkills = true, bool bKeepEnemyLoadout = false,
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
                AUnitBase* Unit = AddUnit(HumanPositions.IsValidIndex(Index) ? HumanPositions[Index] : FIntPoint(Index * 2, 0), ETeam::Player, HumanClass);
                APartyPlayerController* Controller = World->SpawnActor<APartyPlayerController>();
                if (!Unit || !Controller) return false;
                if (Index == 0 && FirstConsumables) Unit->Consumables = *FirstConsumables;
                if (Index == 0 && ConfigureFirstHuman)
                {
                    if (!ConfigureFirstHuman(Unit)) return false;
                }
                else if (Index == 0 && !FirstHumanLoadout.IsEmpty())
                {
                    TArray<TObjectPtr<USkillDefinitionDataAsset>> Loadout;
                    for (int32 SkillIndex = 0; SkillIndex < FirstHumanLoadout.Num(); ++SkillIndex) Loadout.Add(MakeSkill(Unit, FName(*FString::Printf(TEXT("Loadout%d"), SkillIndex)), FirstHumanLoadout[SkillIndex]));
                    if (!Unit->ConfigureProfession(100.0f, 2, Loadout)) return false;
                }
                else if (Index == 0 && FirstHumanSkill)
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
                AUnitBase* Enemy = AddUnit(EnemyPositions.IsValidIndex(Index) ? EnemyPositions[Index] : EnemyCoord + FIntPoint(Index, 0), ETeam::Enemy, EnemyClass);
                if (!Enemy) return false;
                if (EnemyStats)
                {
                    const auto Skills = Enemy->GetEquippedSkillDataAssets();
                    if (!Enemy->ConfigureProfession(EnemyStats->MaxHP, EnemyStats->MaxMP, Skills, EnemyStats->Speed, EnemyStats->Strength, EnemyStats->Intelligence)) return false;
                    Enemy->NaturalArmor = EnemyStats->Armor;
                    if (bStartEnemyWithoutMP && !Enemy->SetCurrentMP(0)) return false;
                }
                if (!bKeepEnemyLoadout && !GiveRoundSkill(Enemy, EnemySkill, EnemySkillId)) return false;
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
            Result.TargetUnitId = Target ? Target->UnitIndex : INDEX_NONE;
            return Result;
        }

        FCombatCheckpointData MakePlanCheckpoint() const
        {
        const FCombatRoundView& View = Round->GetView();
        FCombatCheckpointData Checkpoint;
        for (const FCombatRoundUnitView& Entry : View.Units)
        {
            FCombatCheckpointUnit& Unit = Checkpoint.Units.AddDefaulted_GetRef();
            Unit.RoundUnitId = Entry.UnitId;
            Unit.Team = Entry.Unit->GetTeam();
            Unit.bDead = !Entry.Unit->IsUnitAlive();
            Unit.MP = Entry.Unit->GetCurrentMP();
            Unit.GridCoord = Entry.HomeCoord;
            Unit.Transform = Entry.Unit->GetActorTransform();
            for (USkillDefinitionDataAsset* Definition : Entry.Unit->GetEquippedSkillDataAssets()) Unit.Skills.Add(FSoftObjectPath(Definition));
            FCombatCheckpointRoundPlan& Plan = Checkpoint.RoundPlans.AddDefaulted_GetRef();
            Plan.UnitId = Entry.UnitId;
            Plan.Command = Entry.Command;
        }
            return Checkpoint;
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
        bool InitializeUnconfiguredCombat(const FCombatRoundSkill* EnemySkill = nullptr)
        {
            if (!World.IsValid() || !Combat || !Arena || !Grid || Grid->TileMap.Num() != 16) return false;
            APartyPlayerController* Controller = World->SpawnActor<APartyPlayerController>();
            AUnitBase* Human = AddUnit(FIntPoint(0, 0), ETeam::Player, APlayerUnit::StaticClass());
            AUnitBase* Enemy = AddUnit(FIntPoint(0, 3), ETeam::Enemy);
            if (!Controller || !Human || !Enemy
                || !GiveFixtureSkills(Human) || !GiveRoundSkill(Enemy, EnemySkill, EnemySkillId)) return false;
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

#if WITH_EDITOR
#include "Tests/CombatBuildBalance.inl"
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterRosterBattleTest, "ProjectA.Combat.Round.MonsterRosterAttacks", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterRosterBattleTest::RunTest(const FString& Parameters)
{
    TArray<FRunMonsterDefinition> Catalog;
    if (!TestTrue(TEXT("몬스터 전투 목록"), RunLevelDesign::LoadMonsterCatalog(Catalog))) return false;
    UProjectAAutoBattleSettings* Settings = GetMutableDefault<UProjectAAutoBattleSettings>();
    TGuardValue<float> Intro(Settings->IntroSeconds, 0.f);
    // Hold MP still so each attack shows its exact cost and the empty trial keeps using the basic attack.
    // MP 회복을 멈춰 공격마다 정확한 비용을 확인하고 MP가 없는 전투는 기본 공격만 쓰게 합니다.
    TGuardValue<float> Mana(Settings->ManaPerSecond, 0.f);
    TGuardValue<float> ManaPercent(Settings->ManaMaxPercentPerSecond, 0.f);
    int32 Tested = 0;
    for (const FRunMonsterDefinition& Monster : Catalog)
    {
        if (Monster.Weight <= 0.f) continue;
        const FString Name = Monster.MonsterId.ToString();
        TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
        FText Error;
        if (!TestTrue(Name + TEXT(" 스킬 해석"), Monster.ResolveSkills(Skills, Error))) continue;
        // Verify two actions at full MP, then start a separate encounter at zero MP to test fallback without exhaustion.
        // MP가 가득 찬 전투에서 두 번 공격하고 별도 전투에서는 탈진 전에 MP가 없을 때의 기본 공격을 확인합니다.
        for (int32 Trial = 0; Trial < Skills.Num(); ++Trial)
        {
            CombatRoundTests::FFixture Fixture;
            Fixture.EnemyStats = &Monster;
            Fixture.bStartEnemyWithoutMP = Trial == 1;
            Fixture.UseAutoBattle();
            Fixture.EnemyClass = Monster.UnitClass.TryLoadClass<AUnitBase>();
            if (!TestNotNull(Name, Fixture.EnemyClass.Get())) continue;
            FCombatRoundSkill Wait = Fixture.WaitDefinition();
            if (!TestTrue(Name + TEXT(" 전투 시작"), Fixture.Initialize(1, Monster.Speed, nullptr, FIntPoint(0, 3), 1, &Wait, 10.f, false, true))) continue;
            Fixture.World->InitializeActorsForPlay(FURL(), false);
            AUnitBase* Enemy = Fixture.Enemies[0];
            AUnitBase* Target = Fixture.Humans[0];
            if (!TestTrue(Name + TEXT(" 원본 장착 순서"), Enemy->GetEquippedSkillDataAssets() == Skills)) continue;
            USkeletalMeshComponent* Body = Enemy->GetMesh();
            if (!TestNotNull(Name + TEXT(" 애니메이션 인스턴스"), Body->GetAnimInstance())) continue;
            Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
            Target->GetAttributeSet()->SetMaxHP(500.f);
            Target->GetAttributeSet()->SetHP(500.f);
            const FVector Start = Enemy->GetActorLocation();
            const FCombatReport& Report = Fixture.Round->GetCombatReport();
            int32 Frame = 0;
            // Count only direct damage attributed to the chosen skill before exhaustion can affect the target.
            // 탈진이 발생하기 전에 선택한 스킬이 적에게 직접 준 피해만 셉니다.
            const int32 Slot = Trial == 0 ? Skills.Num() - 1 : 0;
            const int32 StartMP = Trial == 0 ? Monster.MaxMP : 0;
            TestEqual(Name + TEXT(" 최대 MP"), Enemy->GetMaxMP(), Monster.MaxMP);
            TestEqual(Name + TEXT(" 힘"), Enemy->GetAttributeSet()->GetStrength(), Monster.Strength);
            TestEqual(Name + TEXT(" 지능"), Enemy->GetAttributeSet()->GetIntelligence(), Monster.Intelligence);
            const int32 AttackCount = Trial == 0 ? 2 : 1;
            for (int32 Turn = 0; Turn < AttackCount; ++Turn)
            {
                FCombatRoundSkill Attack;
                if (!TestTrue(Name + TEXT(" 전투 스킬"), Skills[Slot]->ResolveRoundSkill(Attack, Error))) break;
                const FString Action = Attack.Name.ToString();
                TestEqual(Action + TEXT(" MP 소모량"), Attack.MPCost, Slot == 0 ? 0 : 1);
                const auto CountHits = [&Report, &Action]()
                {
                    int32 Hits = 0;
                    for (const FCombatReportLine& Line : Report.Lines)
                    {
                        if (Line.Source != 1 || Line.Target != 0) continue;
                        if (Line.Kind != ECombatReportKind::Damage || Line.Amount <= 0.f) continue;
                        if (Line.Action == Action) Hits += Line.Count;
                    }
                    return Hits;
                };
                const int32 Before = CountHits();
                const float HP = Target->GetAttributeSet()->GetHP();
                bool bAnimated = false;
                bool bShot = false;
                while (Frame < 1499 && Fixture.Round->IsRoundSessionActive())
                {
                    ++Frame;
                    Body->TickAnimation(0.01f, false);
                    Body->RefreshBoneTransforms();
                    Fixture.Round->Tick(0.01f);
                    bAnimated |= Body->GetAnimInstance()->Montage_GetPosition(Attack.CastMontage) > 0.f;
                    bShot |= Fixture.Round->GetView().PendingProjectiles > 0;
                    if (CountHits() - Before >= FMath::Max(1, Attack.MeleeStrikes.Num())) break;
                }
                const float Damage = HP - Target->GetAttributeSet()->GetHP();
                const bool bCharge = CombatSkillExecution::IsChargeThrough(Attack);
                const bool bMoved = FVector::Dist2D(Enemy->GetActorLocation(), Start) > 1.f;
                const FString Label = Name + TEXT(" ") + Action;
                TestTrue(Label + TEXT(" 공격 동작"), bCharge ? bMoved : bAnimated);
                if (Attack.Kind == ECombatRoundSkillKind::Projectile) TestTrue(Label + TEXT(" 발사"), bShot);
                TestTrue(Label + TEXT(" 피해 확인"), Damage > 0.f && CountHits() > Before);
                if (!Attack.MeleeStrikes.IsEmpty()) TestEqual(Label + TEXT(" 연속 타격 횟수"), CountHits() - Before, Attack.MeleeStrikes.Num());
                TestEqual(Label + TEXT(" 잔여 MP"), Enemy->GetCurrentMP(), StartMP - (Turn + 1) * Attack.MPCost);
                const int32 HitIndex = Trial == 0 ? Turn + 1 : 3;
                AddInfo(FString::Printf(TEXT("MONSTER_HIT|%s|%d|%s|%.2f|%.2f|%d|%d|%d"), *Name, HitIndex, *Action, Frame * 0.01f, Damage, bAnimated, bShot, Enemy->GetCurrentMP()));
                if (CountHits() == Before) break;
            }
        }
        ++Tested;
    }
    return TestTrue(TEXT("출전 몬스터 전원 검사"), Tested > 0 && Tested == Catalog.FilterByPredicate([](const FRunMonsterDefinition& Monster) { return Monster.Weight > 0.f; }).Num());
}



IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterWeaponAttackTest, "ProjectA.Combat.Round.MonsterWeaponAttacks", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterWeaponAttackTest::RunTest(const FString& Parameters)
{
    FRunTargetState State;
    State.SchemaVersion = 1;
    State.Groups = GetDefault<UTargetRunDefinitionDataAsset>()->Groups;
    FText Error;
    if (!RunLevelDesign::Load(State, 1, Error))
    {
        AddError(Error.ToString());
        return false;
    }
    // Spawn each real Blueprint and verify that its weapons follow the body without adding a second damage source.
    // 실제 블루프린트를 출전시켜 무기가 몸을 따라가고 추가 충돌 피해를 만들지 않는지 검사합니다.
    const TSet<FName> Armed = {TEXT("Orc"), TEXT("Troll"), TEXT("Dwarf"), TEXT("Knight"), TEXT("Viking"), TEXT("Warrior"), TEXT("Barbarian"), TEXT("HoodedBarbarian"), TEXT("Assassin")};
    int32 Checked = 0;
    for (const FRunMonsterDefinition& Monster : State.LevelDesign.Catalog)
    {
        if (!Armed.Contains(Monster.MonsterId)) continue;
        const FString Name = Monster.DisplayName.ToString();
        CombatRoundTests::FFixture Fixture;
        Fixture.EnemyClass = Monster.UnitClass.TryLoadClass<AUnitBase>();
        if (!TestNotNull(Name, Fixture.EnemyClass.Get())) return false;
        if (!TestTrue(Name + TEXT(" 전투 시작"), Fixture.Initialize(1, 20.f, nullptr, FIntPoint(0, 2), 1, nullptr, 10.f, true, true))) return false;
        AUnitBase* Enemy = Fixture.Enemies[0];
        AUnitBase* Target = Fixture.Humans[0];
        int32 Weapons = 0;
        for (USceneComponent* Child : Enemy->GetMesh()->GetAttachChildren())
        {
            if (!Child || !Child->ComponentHasTag(TEXT("MonsterPart"))) continue;
            const UPrimitiveComponent* Weapon = Cast<UPrimitiveComponent>(Child);
            if (!TestTrue(Name + TEXT(" 무기 부착과 충돌 설정"), Weapon
                && Enemy->GetMesh()->DoesSocketExist(Child->GetAttachSocketName())
                && Weapon->GetCollisionEnabled() == ECollisionEnabled::NoCollision)) return false;
            ++Weapons;
        }
        if (!TestEqual(Name + TEXT(" 무기 수"), Weapons, Monster.MonsterId == TEXT("Assassin") ? 2 : 1)) return false;
        const auto& Loadout = Enemy->GetEquippedSkillDataAssets();
        FCombatRoundSkill Attack;
        if (!TestTrue(Name + TEXT(" 근접 무기 공격"), Loadout.Num() == 1
            && Loadout[0]
            && Loadout[0].Get() == Monster.Skill.TryLoad()
            && Loadout[0]->ResolveRoundSkill(Attack, Error)
            && Attack.Kind == ECombatRoundSkillKind::Melee
            && Attack.CastMontage)) return false;
        if (!Fixture.Submit(0, Fixture.Command(Target, TEXT("Wait"))) || !Fixture.Ready(0))
        {
            AddError(Fixture.Error.ToString());
            return false;
        }
        if (!TestTrue(Name + TEXT(" 공격 후 라운드 종료"), Fixture.AdvanceUntilNextRound(1))) return false;
        const int32 Hits = FMath::Max(1, Attack.MeleeStrikes.Num());
        TestEqual(Name + TEXT(" 타격 횟수에 맞게 피해 적용"), Target->GetAttributeSet()->GetHP(), 100.f - Attack.Power * Hits);
        ++Checked;
    }
    return TestEqual(TEXT("무장한 아홉 종 모두 출전"), Checked, Armed.Num());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterProjectileReleaseTest, "ProjectA.Combat.Round.MonsterProjectileRelease", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterProjectileReleaseTest::RunTest(const FString& Parameters)
{
    TArray<FRunMonsterDefinition> Monsters;
    if (!TestTrue(TEXT("몬스터 전투 목록"), RunLevelDesign::LoadMonsterCatalog(Monsters))) return false;
    int32 Checked = 0;
    for (const FRunMonsterDefinition& Monster : Monsters)
    {
        if (Monster.Weight <= 0.f) continue;
        const FString Name = Monster.DisplayName.ToString();
        const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Monster.Skill.TryLoad());
        FCombatRoundSkill Attack;
        FText Error;
        if (!TestTrue(Name + TEXT(" 공격 해석"), Skill && Skill->ResolveRoundSkill(Attack, Error))) return false;
        if (Attack.Kind != ECombatRoundSkillKind::Projectile || !Attack.CastMontage) continue;
        const int32 Section = Attack.CastMontage->GetSectionIndex(AUnitBase::SpellReleaseSection);
        if (Section == INDEX_NONE) continue;
        TestEqual(Name + TEXT(" 선딜과 발사 구간 일치"), Attack.CastMontage->CompositeSections[Section].GetTime(), Attack.WindupSeconds, 0.001f);
        CombatRoundTests::FFixture Fixture;
        Fixture.EnemyClass = Monster.UnitClass.TryLoadClass<AUnitBase>();
        if (!TestTrue(Name + TEXT(" 원거리 전투 시작"), Fixture.Initialize(1, 20.f, nullptr, FIntPoint(0, 3), 1, nullptr, 10.f, true, true))) return false;
        Fixture.World->InitializeActorsForPlay(FURL(), false);
        AUnitBase* Enemy = Fixture.Enemies[0];
        AUnitBase* Target = Fixture.Humans[0];
        USkeletalMeshComponent* Body = Enemy->GetMesh();
        if (!TestNotNull(Name + TEXT(" 애니메이션 인스턴스"), Body->GetAnimInstance())) return false;
        if (!TestTrue(Name + TEXT(" 전용 발사 소켓"), Body->DoesSocketExist(Enemy->ProjectileVisualSocket))) return false;
        Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        if (!Fixture.Submit(0, Fixture.Command(Target, TEXT("Wait"))) || !Fixture.Ready(0))
        {
            AddError(Name + Fixture.Error.ToString());
            return false;
        }
        int32 Steps = 0;
        while (Steps < 500 && !Fixture.Round->GetView().PendingProjectiles)
        {
            Body->TickAnimation(0.01f, false);
            if (Steps * 0.01f < Attack.WindupSeconds - 0.08f) Body->RefreshBoneTransforms();
            Fixture.Round->Tick(0.01f);
            ++Steps;
        }
        TActorIterator<ACombatRoundProjectile> Shot(Fixture.World.Get());
        if (!TestTrue(Name + TEXT(" 투사체 한 발 발사"), !!Shot && Fixture.Round->GetView().PendingProjectiles == 1)) return false;
        TestEqual(Name + TEXT(" 발사 시각"), Steps * 0.01f, Attack.WindupSeconds, 0.011f);
        TestEqual(Name + TEXT(" 발사 자세"), Body->GetAnimInstance()->Montage_GetPosition(Attack.CastMontage), Attack.WindupSeconds, 0.001f);
        const FVector Origin = Body->GetSocketTransform(Enemy->ProjectileVisualSocket).TransformPosition(Enemy->ProjectileVisualSocketOffset);
        const USceneComponent* Visual = Cast<USceneComponent>(Shot->GetDefaultSubobjectByName(TEXT("VisualOrigin")));
        TestTrue(Name + TEXT(" 투사체가 발동 자세의 소켓에서 출발"), Visual && Visual->GetComponentLocation().Equals(Origin, 0.1f));
        TestTrue(Name + TEXT(" 발사점이 시전자 앞에 위치"), Enemy->GetActorTransform().InverseTransformPosition(Origin).X > 0.f);
        for (USceneComponent* Part : Body->GetAttachChildren())
        {
            if (Part->ComponentHasTag(TEXT("MonsterAmmo"))) TestFalse(Name + TEXT(" 장전 화살 숨김"), Part->IsVisible());
            if (!Part->ComponentHasTag(TEXT("MonsterCast"))) continue;
            const USkeletalMeshComponent* Bow = Cast<USkeletalMeshComponent>(Part);
            TestTrue(Name + TEXT(" 활시위 동기화"), Bow && FMath::IsNearlyEqual(Bow->GetPosition(), Attack.WindupSeconds, 0.001f));
        }
        TestEqual(Name + TEXT(" 비행 전 피해 없음"), Target->GetAttributeSet()->GetHP(), 100.f);
        for (int32 Frame = 0; Frame < 1000 && Fixture.Round->GetView().RoundNumber == 1; ++Frame)
        {
            Body->TickAnimation(0.01f, false);
            Body->RefreshBoneTransforms();
            Fixture.Round->Tick(0.01f);
        }
        TestEqual(Name + TEXT(" 비행과 충돌 후 라운드 종료"), Fixture.Round->GetView().RoundNumber, 2);
        TestEqual(Name + TEXT(" 명중 피해 한 번 적용"), Target->GetAttributeSet()->GetHP(), 100.f - Attack.Power);
        ++Checked;
    }
    return TestTrue(TEXT("발사 구간이 있는 몬스터를 검사했다"), Checked > 0);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterVampireProjectileTest, "ProjectA.Combat.Round.VampireProjectile", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterVampireProjectileTest::RunTest(const FString& Parameters)
{
    CombatRoundTests::FFixture Fixture;
    Fixture.EnemyClass = LoadClass<AUnitBase>(nullptr, TEXT("/Game/User_JeHoon/Assets/Vampyr/Blueprints/BP_Monster_Vampire.BP_Monster_Vampire_C"));
    if (!TestNotNull(TEXT("흡혈귀 군주 블루프린트"), Fixture.EnemyClass.Get())) return false;
    // Keep the authored enemy loadout so the AI, GAS tags and projectile use the actual monster skill.
    // 적의 원래 장착 목록을 유지해 AI와 GAS 태그, 투사체가 실제 몬스터 스킬을 사용하도록 합니다.
    if (!TestTrue(TEXT("흡혈귀 군주와 6m 거리에서 전투 시작"), Fixture.Initialize(1, 20.f, nullptr, FIntPoint(0, 3), 1, nullptr, 10.f, true, true))) return false;
    AUnitBase* Enemy = Fixture.Enemies[0];
    AUnitBase* Target = Fixture.Humans[0];
    const FVector Start = Enemy->GetActorLocation();
    const auto& Loadout = Enemy->GetEquippedSkillDataAssets();
    FCombatRoundSkill Spell;
    if (!TestTrue(TEXT("흡혈귀 전용 주문을 해석한다"), Loadout.Num() == 2
        && Loadout[0]
        && Loadout[0]->ResolveRoundSkill(Spell, Fixture.Error))) return false;
    TestTrue(TEXT("장비나 MP 없이 쓰는 원거리 마법"), Spell.Kind == ECombatRoundSkillKind::Projectile
        && Spell.Approach == ECombatRoundApproach::None
        && Spell.MPCost == 0
        && Spell.AmmoCost == 0
        && Spell.EffectTags.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Skill.Attack.Magic"))));
    if (!Fixture.Submit(0, Fixture.Command(Target, TEXT("Wait"))) || !Fixture.Ready(0))
    {
        AddError(Fixture.Error.ToString());
        return false;
    }
    for (int32 Step = 0; Step < 500 && !Fixture.Round->GetView().PendingProjectiles; ++Step) Fixture.Round->Tick(0.01f);
    if (!TestEqual(TEXT("AI가 마력탄 한 발을 발사한다"), Fixture.Round->GetView().PendingProjectiles, 1)) return false;
    TestTrue(TEXT("접근하지 않고 마법을 시전한다"), Start.Equals(Enemy->GetActorLocation(), 1.f));
    TestEqual(TEXT("투사체 적중 전에는 피해를 주지 않는다"), Target->GetAttributeSet()->GetHP(), 100.f);
    if (!TestTrue(TEXT("마력탄 비행과 충돌 후 라운드 종료"), Fixture.AdvanceUntilNextRound(1))) return false;
    return TestEqual(TEXT("목표에게 주문 피해가 한 번만 적용된다"), Target->GetAttributeSet()->GetHP(), 100.f - Spell.Power);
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
    Ground.bHasTargetLocation = true;
    Ground.TargetLocation = Enemy->GetActorLocation();
    TestTrue(TEXT("Ground attack uses valid coordinates without a unit target"), Round->CanPlanCommand(Ground, Error));
    TestTrue(TEXT("Other units' equipped actions do not replace the passive enemy's internal wait"), Round->GetView().Units.Last().Command.SkillId.IsNone());
    const FCombatRoundCommand Attack = Fixture.Command(Source, TEXT("Strike"), Enemy);
    const FCombatRoundCommand Projectile = Fixture.Command(Source, TEXT("Arrow"), Enemy);
    Fixture.Arena->Grid = nullptr;
    TestTrue(TEXT("Melee planning needs no deployment data"), Round->CanPlanCommand(Attack, Error));
    TestTrue(TEXT("Direct projectile planning needs no deployment data"), Round->CanPlanCommand(Projectile, Error));
    TestTrue(TEXT("Free ground aim needs no deployment data"), Round->CanPlanCommand(Ground, Error));
    TestTrue(TEXT("Server accepts the same valid plan"), Fixture.Submit(0, Projectile));
    TestTrue(TEXT("Wait remains valid after deployment"), Round->CanPlanCommand(Fixture.Command(Source, TEXT("Wait")), Error));
    TestTrue(TEXT("Skipping an action needs no deployment data"), Round->CanPlanCommand(Fixture.Command(Source, NAME_None), Error));
    Fixture.Arena->Grid = Fixture.Grid;
    TestTrue(TEXT("Restoring deployment data leaves melee planning unchanged"), Round->CanPlanCommand(Attack, Error));
    TestTrue(TEXT("Restoring deployment data leaves projectile planning unchanged"), Round->CanPlanCommand(Projectile, Error));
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
        if (bWithoutSkills && !TestTrue(TEXT("An unarmed character can exhaust its MP"), Human->ConsumeMP(Human->GetCurrentMP()))) return false;
        const int32 MP = Human->GetCurrentMP();
        const int32 FriendAP = Friend->GetCurrentMP();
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
        TestEqual(TEXT("The other owner's skipped action consumes no MP"), Friend->GetCurrentMP(), FriendAP);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundClearSkillTest, "ProjectA.Combat.Round.ClearSkillPreservesOtherReadiness", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundClearSkillTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Attack;
    FFixture Fixture;
    if (!TestTrue(TEXT("Two owners initialize for cancelling a selected attack"), Fixture.Initialize(2, 10.0f, nullptr, FIntPoint(0, 3), 1, &Attack, 20.0f, false, true))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* Human = Fixture.Humans[0];
    AUnitBase* Enemy = Fixture.Enemies[0];
    ACombatGridTile* Home = Human->GetCurrentTile();
    const FCombatRoundCommand AppliedAttack = Fixture.Command(Human, Fixture.HumanSkillId, Enemy);
    const FCombatRoundCommand Skip = Fixture.Command(Human, NAME_None);
    const int32 MP = Human->GetCurrentMP();
    if (!TestTrue(TEXT("The owner applies an attack"), Fixture.Submit(0, AppliedAttack))) return false;
    if (!TestTrue(TEXT("The owner readies its attack before the other participant"), Fixture.Ready(0))) return false;
    if (!TestTrue(TEXT("A ready owner can replace its selected attack with an empty command"), Fixture.Submit(0, Skip))) return false;
    TestTrue(TEXT("Cancelling the selected skill clears its owner's ready state"), !Round->GetView().Units[0].bReady && Round->GetView().Phase == ECombatRoundPhase::Planning);
    if (!TestTrue(TEXT("The attack can be selected again while the teammate becomes ready"), Fixture.Submit(0, AppliedAttack) && Fixture.Ready(1))) return false;
    if (!TestTrue(TEXT("The owner can clear the attack while another owner remains ready"), Fixture.Submit(0, Skip))) return false;
    TestTrue(TEXT("Clearing the attack preserves the other participant's readiness"), !Round->GetView().Units[0].bReady && Round->GetView().Units[1].bReady);
    TestTrue(TEXT("Clearing the attack removes its skill and target"), SameCommand(Round->GetView().Units[0].Command, Skip));
    TestEqual(TEXT("Skill changes spend no MP during planning"), Human->GetCurrentMP(), MP);
    if (!TestTrue(TEXT("The final ready locks without requiring the teammate to ready again"), Fixture.Ready(0))) return false;
    TestTrue(TEXT("Readiness locks the plans"), Round->GetView().Phase == ECombatRoundPhase::Resolving);
    TestEqual(TEXT("The cancelled attack charges no MP"), Human->GetCurrentMP(), MP);
    if (!TestTrue(TEXT("The replacement skip completes the round"), Fixture.AdvanceUntilNextRound(1))) return false;
    TestTrue(TEXT("The skipped unit stays on its home tile"), Human->GetCurrentTile() == Home && Home->GetOccupyingUnit() == Human);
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
        FText PreviewError;
        TestFalse(Reason + TEXT(" fails preview"), Round->CanPlanCommand(Command, PreviewError));
        TestFalse(Reason + TEXT(" provides an explanation"), PreviewError.IsEmpty());
        TestFalse(Reason + TEXT(" fails server submission"), Fixture.Submit(0, Command));
        TestEqual(Reason + TEXT(" has the same preview and server explanation"), PreviewError.ToString(), Fixture.Error.ToString());
        TestEqual(Reason + TEXT(" preserves revision"), Round->GetView().PlanRevision, Revision);
        TestTrue(Reason + TEXT(" preserves the applied command"), SameCommand(Previous, Round->GetView().Units[0].Command));
        TestEqual(Reason + TEXT(" does not consume MP"), Source->GetCurrentMP(), MP);
    };
    const FCombatRoundCommand Attack = Fixture.Command(Source, TEXT("Strike"), Enemy);
    if (!TestTrue(TEXT("Fixture can spend its MP"), Source->ConsumeMP(Source->GetCurrentMP()))) return false;
    CheckRejected(TEXT("Insufficient MP"), Fixture.Command(Source, TEXT("Spell"), Enemy));
    FText Error;
    TestTrue(TEXT("Zero-cost wait remains available without MP"), Round->CanPlanCommand(Fixture.Command(Source, TEXT("Wait")), Error));
    TestTrue(TEXT("A physical skill without MP cost remains available at zero MP"), Round->CanPlanCommand(Attack, Error));
    Source->RestoreFullMP();

    FCombatRoundCommand Ground = Fixture.Command(Source, TEXT("GroundStrike"));
    CheckRejected(TEXT("Ground command missing an aim point"), Ground);
    Ground.TargetLocation = Enemy->GetActorLocation();
    CheckRejected(TEXT("An unmarked aim point is invalid"), Ground);
    Ground.bHasTargetLocation = true;
    Ground.TargetLocation = Enemy->GetActorLocation() + FVector(0, 0, 1000);
    CheckRejected(TEXT("Ground command off the combat plane"), Ground);
    Ground.TargetLocation = Enemy->GetActorLocation();
    Ground.TargetUnitId = Enemy->UnitIndex;
    CheckRejected(TEXT("Conflicting unit and ground targets"), Ground);
    const int32 MP = Source->GetCurrentMP();
    const int32 Revision = Round->GetView().PlanRevision;
    TestTrue(TEXT("A legal attack passes preview"), Round->CanPlanCommand(Attack, Error));
    TestEqual(TEXT("Successful preview does not spend MP"), Source->GetCurrentMP(), MP);
    TestEqual(TEXT("Successful preview does not apply the draft"), Round->GetView().PlanRevision, Revision);
    if (!TestTrue(TEXT("The same attack passes server submission"), Fixture.Submit(0, Attack)) || !TestTrue(TEXT("The legal plan can be locked"), Fixture.Ready(0))) return false;
    TestFalse(TEXT("Preview rejects edits after planning is locked"), Round->CanPlanCommand(Attack, Error));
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
        if (!TestTrue(TEXT("The first participant plans an attack"), Fixture.Submit(0, Fixture.Command(Source, TEXT("Strike"), Fixture.Enemies[0]))) || !TestTrue(TEXT("The second participant plans a wait"), Fixture.Submit(1, Fixture.Command(Friend, TEXT("Wait")))) || !TestTrue(TEXT("The first participant readies"), Fixture.Ready(0)) || !TestTrue(TEXT("The last participant starts resolution"), Fixture.Ready(1))) return false;
        Round->Tick(0.05f);
        TestTrue(TEXT("MP approach supplies both locomotion inputs"), Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching && HasMotionInputs(Source));
        TestTrue(TEXT("A waiting participant has stopped inputs"), HasStoppedInputs(Friend));
        for (int32 Step = 0; Step < 200 && Round->GetView().Units[0].ActionPhase != ECombatRoundActionPhase::Casting; ++Step) Round->Tick(0.01f);
        if (!TestTrue(TEXT("The attack reaches its windup"), Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Casting)) return false;
        TestTrue(TEXT("Casting clears velocity and acceleration together"), HasStoppedInputs(Source));
        if (!TestTrue(TEXT("The finished attack reaches the next planning phase"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestTrue(TEXT("The finished attack leaves both participants stopped"), HasStoppedInputs(Source) && HasStoppedInputs(Friend));
    }
    for (int32 Case = 0; Case < 2; ++Case)
    {
        FFixture Fixture;
        if (!TestTrue(TEXT("The interrupted locomotion fixture initializes"), Fixture.Initialize(2))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        if (!TestTrue(TEXT("The mover plans an attack before interruption"), Fixture.Submit(0, Fixture.Command(Source, TEXT("Strike"), Fixture.Enemies[0]))) || !TestTrue(TEXT("The other participant waits before interruption"), Fixture.Submit(1, Fixture.Command(Fixture.Humans[1], TEXT("Wait")))) || !TestTrue(TEXT("The mover readies before interruption"), Fixture.Ready(0)) || !TestTrue(TEXT("The other participant locks the plans"), Fixture.Ready(1))) return false;
        Fixture.Round->Tick(0.05f);
        if (!TestTrue(TEXT("Interruption happens with active movement inputs"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching && HasMotionInputs(Source))) return false;
        if (Case == 0) Fixture.Round->SuspendRound();
        else Source->Die();
        TestTrue(Case == 0 ? TEXT("Suspension immediately clears velocity and acceleration") : TEXT("Death immediately clears velocity and acceleration"), HasStoppedInputs(Source));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundAuthoredLocationAITest, "ProjectA.Combat.Round.AuthoredLocationAIPlan", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundAuthoredLocationAITest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Skill;
    Skill.Kind = ECombatRoundSkillKind::GroundAttack;
    Skill.Approach = ECombatRoundApproach::Location;
    Skill.TargetLoss = ECombatRoundTargetLoss::KeepLocation;
    Skill.Power = 10.0f;
    FFixture Fixture;
    if (!TestTrue(TEXT("An enemy with an authored ground attack initializes"), Fixture.Initialize(2, 10, &Skill, FIntPoint(2, 3)))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    const FCombatRoundCommand EnemyPlan = Round->GetView().Units.Last().Command;
    TestEqual(TEXT("AI chooses its equipped authored attack"), EnemyPlan.SkillId, Fixture.EnemySkillId);
    TestEqual(TEXT("AI chooses the nearest opponent"), EnemyPlan.TargetUnitId, Fixture.Humans[1]->UnitIndex);
    TestTrue(TEXT("AI plan is ready before human edits"), Round->GetView().Units.Last().bReady);
    FText Error;
    TestTrue(TEXT("The generated enemy plan passes the same planning validation"), Round->CanPlanCommand(EnemyPlan, Error));
    if (!TestTrue(TEXT("Host applies a human wait"), Fixture.Submit(0, Fixture.Command(Fixture.Humans[0], TEXT("Wait"))))) return false;
    TestTrue(TEXT("First human edit leaves the enemy plan fixed"), SameCommand(EnemyPlan, Round->GetView().Units.Last().Command));
    if (!TestTrue(TEXT("Guest applies a human wait"), Fixture.Submit(1, Fixture.Command(Fixture.Humans[1], TEXT("Wait"))))) return false;
    TestTrue(TEXT("Second human edit leaves the enemy plan fixed"), SameCommand(EnemyPlan, Round->GetView().Units.Last().Command));
    if (!TestTrue(TEXT("Host readies the plan"), Fixture.Ready(0)) || !TestTrue(TEXT("Guest readies the plan"), Fixture.Ready(1))) return false;
    TestTrue(TEXT("The AI ground attack locks with the human plans"), Round->GetView().Phase == ECombatRoundPhase::Resolving);
    TestTrue(TEXT("Locking preserves the target chosen by the AI"), SameCommand(EnemyPlan, Round->GetView().Units.Last().Command));
    TestEqual(TEXT("Locking charges the authored action cost once"), Fixture.Enemies[0]->GetCurrentMP(), 1);
    const FVector NearTarget(200, 185, 100);
    Fixture.Humans[0]->SetActorLocation(FVector(0, 650, 100));
    Fixture.Humans[1]->SetActorLocation(NearTarget);
    if (!TestTrue(TEXT("The next planning phase uses the moved opponents"), Fixture.AdvanceUntilNextRound(1))) return false;
    const FCombatRoundCommand& NextPlan = Round->GetView().Units.Last().Command;
    TestEqual(TEXT("The nearer world position determines the target"), NextPlan.TargetUnitId, Fixture.Humans[1]->UnitIndex);
    TestFalse(TEXT("The AI uses the actual target at lock time"), NextPlan.bHasTargetLocation);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundAuthoredAIScopeTest, "ProjectA.Combat.Round.AuthoredAIScope", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundAuthoredAIScopeTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Skill;
    Skill.Kind = ECombatRoundSkillKind::GroundAttack;
    Skill.Approach = ECombatRoundApproach::Location;
    FFixture Fixture;
    if (!TestTrue(TEXT("Location approach initializes"), Fixture.Initialize(1, 10, &Skill))) return false;
    TestEqual(TEXT("A ground approach anchors to the opposing unit"), Fixture.Round->GetView().Units.Last().Command.TargetUnitId, Fixture.Humans[0]->UnitIndex);
    Skill.SkillId = TEXT("RemovedSupport");
    Skill.Kind = static_cast<ECombatRoundSkillKind>(3);
    Skill.Approach = ECombatRoundApproach::None;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundMovementTest, "ProjectA.Combat.Round.ActualApproachAndStay", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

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
    TestEqual(TEXT("Deployment data stays unchanged during the attack excursion"), Source->GetCurrentTile(), Home);
    TestTrue(TEXT("Melee has not damaged a distant target before approach and windup"), FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 100.0f));
    if (!TestTrue(TEXT("The round waits through the attack"), Fixture.AdvanceUntilNextRound(1))) return false;
    TestTrue(TEXT("The survivor stays where it attacked instead of walking home"), FVector::Dist2D(Origin, Source->GetActorLocation()) > 50.0f);
    TestFalse(TEXT("The finished attack keeps its aimed facing"), Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
    TestTrue(TEXT("Finishing clears the movement velocity"), Source->GetVelocity().IsNearlyZero());
    TestEqual(TEXT("Deployment data stays unchanged after the attack"), Source->GetCurrentTile(), Home);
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
        // The ally stands behind the source: a body ahead would make the first step go around it instead of straight on.
        // 아군은 시전자 뒤에 둡니다. 앞에 몸이 있으면 첫 걸음이 직진하지 않고 그 몸을 돌아가기 때문입니다.
        Friend->SetActorLocation(Source->GetActorLocation() - FVector(15.f, 0.f, 0.f), false);
        OtherCombat->SetActorLocation(Source->GetActorLocation() + FVector(10.f, 0.f, 0.f), false);
        Original->Die();
        const float OriginalHP = Original->GetAttributeSet()->GetHP();
        const FVector BeforeRetarget = Source->GetActorLocation();
        Fixture.Round->Tick(0.01f);
        TestTrue(Context + TEXT(" preserves the locked command for replay"), SameCommand(OriginalCommand, Fixture.Round->GetView().Units[0].Command));
        TestTrue(Context + TEXT(" keeps the one paid MP"), Source->GetCurrentMP() == 1);
        TestEqual(Context + TEXT(" applies no remote damage at target replacement"), Nearest->GetAttributeSet()->GetHP(), 100.f);
        if (Case != 2)
        {
            TestTrue(Context + TEXT(" moves toward the replacement before restarting windup"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Approaching && Source->GetActorLocation().X > BeforeRetarget.X);
            TestEqual(Context + TEXT(" retains the initial placement"), Source->GetCurrentTile(), Home);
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
        if (!TestTrue(Context + TEXT(" completes"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestTrue(Context + TEXT(" keeps its initial placement and stays where the action ended"), Source->GetCurrentTile() == Home
            && Source->GetActorLocation().Equals(Origin, 2.f) == (Case == 2)
            && !Source->GetActorRotation().Equals(Facing, 0.1f));
        TestTrue(Context + TEXT(" excludes the corpse, ally and another combat roster"), Original->GetAttributeSet()->GetHP() == OriginalHP && Friend->GetAttributeSet()->GetHP() == 100.f && OtherCombat->GetAttributeSet()->GetHP() == 100.f);
        TestEqual(Context + TEXT(" never damages the farther or newly dead alternative"), (Case == 3 ? Nearest : Farther)->GetAttributeSet()->GetHP(), Case == 3 ? NearestHP : 100.f);
        TestEqual(Context + TEXT(" never repeats the final hit during recovery"), FinalTarget->GetAttributeSet()->GetHP(), 83.f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundDeadTargetWithoutReplacementTest, "ProjectA.Combat.Round.DeadTargetWithoutReplacementCancels", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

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
    TestTrue(TEXT("No eligible replacement cancels the unreleased attack in place"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Cancelled);
    TestEqual(TEXT("An unsuccessful replacement does not charge MP for the free Strike"), Source->GetCurrentMP(), 2);
    for (int32 Step = 0; Step < 200 && Fixture.Round->IsRoundSessionActive(); ++Step) Fixture.Round->Tick(0.01f);
    TestTrue(TEXT("Combat finishes with the surviving caster left where it stopped"), Fixture.Round->GetView().Phase == ECombatRoundPhase::Finished && FVector::Dist2D(Origin, Source->GetActorLocation()) > 50.f && Source->GetVelocity().IsNearlyZero());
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
            TestTrue(TEXT("Approach tracks the moving target"), Source->GetActorLocation().X > BeforeTracking.X && FMath::IsNearlyEqual(Source->GetActorLocation().Y, BeforeTracking.Y, 0.01));
            Target->SetActorLocation(Source->GetActorLocation() + FVector(80.f, 0.f, 0.f), false);
        }
        const FVector CastLocation = Source->GetActorLocation();
        Fixture.Round->Tick(0.01f);
        if (!TestTrue(Context + TEXT(" starts casting without retreating to a fixed separation"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Casting && Source->GetActorLocation().Equals(CastLocation, 0.01f))) return false;
        TestTrue(Context + TEXT(" stops locomotion and retains the initial placement"), Source->GetVelocity().IsNearlyZero() && Source->GetCurrentTile() == Home);
        TestEqual(Context + TEXT(" preserves windup before damage"), Target->GetAttributeSet()->GetHP(), 100.f);
        for (int32 Step = 0; Step < 30 && Target->GetAttributeSet()->GetHP() == 100.f; ++Step) Fixture.Round->Tick(0.01f);
        TestEqual(Context + TEXT(" releases exactly one close-range hit"), Target->GetAttributeSet()->GetHP(), 75.f);
        if (!TestTrue(Context + TEXT(" settles into the next round"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestTrue(Context + TEXT(" stays at its cast position and keeps its home tile without repeating damage"), Source->GetActorLocation().Equals(CastLocation, 2.f) && Source->GetCurrentTile() == Home && Target->GetAttributeSet()->GetHP() == 75.f);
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
    if (!TestTrue(TEXT("Mutual attacks settle through their separate windups"), Mutual.AdvanceUntilNextRound(1))) return false;
    TestTrue(TEXT("Both attacks release once and both survivors stay where they attacked"), Human->GetAttributeSet()->GetHP() == 75.f && Enemy->GetAttributeSet()->GetHP() == 75.f && Human->GetActorLocation().Equals(HumanOrigin, 2.f) && FVector::Dist2D(EnemyOrigin, Enemy->GetActorLocation()) > 500.f);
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
        const FString Context = bGroundAttack ? TEXT("Ground approach") : FString::Printf(TEXT("Melee speed %.0f"), RoundSpeeds[Case]);
        FCombatRoundSkill Skill;
        Skill.MoveSpeed = 700.0f;
        if (bGroundAttack)
        {
            Skill.Kind = ECombatRoundSkillKind::GroundAttack;
            Skill.Approach = ECombatRoundApproach::Location;
            Skill.HitRange = 300.0f;
        }
        FFixture Fixture;
        if (!TestTrue(Context + TEXT(" initializes"), Fixture.Initialize(1, 0.0f, nullptr, FIntPoint(0, 3), 1, &Skill, RoundSpeeds[Case]))) return false;
        ACombatRoundCoordinator* Round = Fixture.Round;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Target = Fixture.Enemies[0];
        ACombatGridTile* Home = Source->GetCurrentTile();
        const FVector Origin = Source->GetActorLocation();
        FCombatRoundCommand Command = Fixture.Command(Source, Fixture.HumanSkillId, Target);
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
        if (!TestTrue(Context + TEXT(" settles into the next round"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestTrue(Context + TEXT(" keeps its home tile and stays at the attack position with one damage application"), Source->GetCurrentTile() == Home && !Source->GetActorLocation().Equals(Origin, 2.0f) && Target->GetAttributeSet()->GetHP() == 75.0f);
        if (Case == 2)
        {
            TestEqual(TEXT("The next planning snapshot adopts the changed Speed"), Round->GetView().Units[0].Speed, 20.0f);
            // The unit stayed in reach, so move it back to give the next approach distance to cover.
            // 유닛이 사거리 안에 남아 있으므로 다음 접근에 이동 거리가 생기도록 시작 위치로 옮깁니다.
            Source->SetActorLocation(Origin, false);
            if (!TestTrue(TEXT("The next melee plan submits"), Fixture.Submit(0, Command)) || !TestTrue(TEXT("The next melee round locks"), Fixture.Ready(0))) return false;
            const FVector NextOrigin = Source->GetActorLocation();
            Round->Tick(0.1f);
            TestTrue(TEXT("The next round travels 52.5 units in 0.1 seconds at speed 20"), FMath::IsNearlyEqual(FVector::Dist2D(NextOrigin, Source->GetActorLocation()), 52.5, 0.01));
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundFinishFacingTest, "ProjectA.Combat.Round.FinishPositionAndFacing", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundFinishFacingTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (int32 Case = 0; Case < 3; ++Case)
    {
        const FString Context = Case == 0 ? TEXT("Enemy melee") : Case == 1 ? TEXT("Stationary projectile") : TEXT("Ground approach");
        FCombatRoundSkill Skill;
        Skill.Kind = Case == 1 ? ECombatRoundSkillKind::Projectile : Case == 2 ? ECombatRoundSkillKind::GroundAttack : ECombatRoundSkillKind::Melee;
        Skill.Approach = Case == 1 ? ECombatRoundApproach::None : Case == 2 ? ECombatRoundApproach::Location : ECombatRoundApproach::Unit;
        Skill.WindupSeconds = 0.2f;
        Skill.Power = 5.0f;
        Skill.HitRange = Case == 2 ? 500.0f : 150.0f;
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
        FCombatRoundCommand Command = Case == 0 ? Fixture.Command(Fixture.Humans[0], TEXT("Wait")) : Fixture.Command(Source, Fixture.HumanSkillId, Target);
        if (!TestTrue(Context + TEXT(" submits"), Fixture.Submit(0, Command)) || !TestTrue(Context + TEXT(" locks"), Fixture.Ready(0))) return false;

        if (Case == 1)
        {
            Fixture.Round->Tick(0.1f);
            TestTrue(TEXT("Stationary casting remains at its home position"), Source->GetActorLocation().Equals(Origin, 0.1f));
            TestFalse(TEXT("Stationary casting faces the target"), Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
            Fixture.Round->Tick(0.15f);
            TestTrue(TEXT("A released projectile completes before the projectile settles and keeps its aimed facing"), Fixture.Round->GetView().Units[SourceIndex].ActionPhase == ECombatRoundActionPhase::Complete && !Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
        }
        if (!TestTrue(Context + TEXT(" settles into the next planning round"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestTrue(Context + TEXT(" applies its attack before settling"), Target->GetAttributeSet()->GetHP() < 100.0f);
        if (Case == 2)
        {
            FVector Facing = Target->GetActorLocation() - Source->GetActorLocation();
            Facing.Z = 0.0f;
            TestEqual(TEXT("Approach preserves the initial placement"), Source->GetCurrentTile(), Home);
            TestTrue(TEXT("Ground approach stops within actual reach"), FVector::Dist(Source->GetActorLocation(), Target->GetActorLocation()) <= Skill.HitRange);
            TestTrue(TEXT("Ground approach preserves its aimed facing"), Source->GetActorRotation().Equals(Facing.Rotation(), 0.1f));
            TestFalse(TEXT("Ground approach does not restore the departed home's facing"), Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
        }
        else
        {
            TestTrue(Context + TEXT(" stops movement at completion"), Source->GetVelocity().IsNearlyZero());
            TestEqual(Context + TEXT(" keeps its initial placement"), Source->GetCurrentTile(), Home);
            // Melee stays beside its target; a stationary cast never left home. Neither turns back to the old facing.
            // 근접은 대상 곁에 남고 제자리 시전은 원위치를 떠난 적이 없으며, 둘 다 이전 방향으로 되돌아가지 않습니다.
            TestTrue(Context + TEXT(" stays where its action ended"), Case == 0 ? FVector::Dist2D(Origin, Source->GetActorLocation()) > 50.0f : Source->GetActorLocation().Equals(Origin, 0.1f));
            TestFalse(Context + TEXT(" keeps its aimed facing"), Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundSpellPoseTest, "ProjectA.Combat.Round.SpellReleasePose", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundSpellPoseTest::RunTest(const FString& Parameters)
{
    UClass* Mage = LoadClass<AUnitBase>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/Unit/BP_MageUnit.BP_MageUnit_C"));
    if (!TestNotNull(TEXT("Mage combat Blueprint"), Mage)) return false;
    const TCHAR* Projectile = TEXT("ProjectileHitVFX/DA_DrGame_ProjectileHitVFX_MagicLanceShuriken");
    const TCHAR* Area = TEXT("__AoeVFX/DA_DrGame_AoeVFX_AOE_LavaLotus");
    const TCHAR* Support = TEXT("__AoeVFX/DA_DrGame_AoeVFX_AOE_Guardian");
    for (const TCHAR* Path : {Projectile, Area, Support})
    {
        const FString AssetPath = FString(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/DrGame/")) + Path;
        const USkillDefinitionDataAsset* Asset = LoadObject<USkillDefinitionDataAsset>(nullptr, *AssetPath);
        FCombatRoundSkill Skill;
        FText Error;
        if (!TestNotNull(AssetPath, Asset)) return false;
        if (!TestTrue(AssetPath, Asset->ResolveRoundSkill(Skill, Error) && Skill.CastMontage)) return false;
        UAnimMontage* Montage = Skill.CastMontage;
        if (!TestTrue(TEXT("Spells have a release section"), Montage->GetSectionIndex(AUnitBase::SpellReleaseSection) == 1)) return false;
        for (int32 WindupSteps : {30, 70, 100})
        {
            CombatRoundTests::FFixture Fixture;
            Fixture.HumanClass = Mage;
            Skill.WindupSeconds = WindupSteps * 0.01f;
            Skill.MPCost = 1;
            if (!TestTrue(TEXT("Mage round initializes"), Fixture.Initialize(1, 10.f, nullptr, FIntPoint(0, 3), 1, &Skill))) return false;
            // Actor initialization enables the multicast that plays the montage in this isolated world.
            // 격리 월드에서 액터를 초기화해야 몽타주 재생 멀티캐스트가 실행됩니다.
            Fixture.World->InitializeActorsForPlay(FURL(), false);
            AUnitBase* Source = Fixture.Humans[0];
            AUnitBase* Target = Path == Support ? Source : Fixture.Enemies[0];
            if (!Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Target)) || !Fixture.Ready(0))
            {
                AddError(Fixture.Error.ToString());
                return false;
            }
            USkeletalMeshComponent* Body = Source->GetMesh();
            UAnimInstance* Anim = Body->GetAnimInstance();
            FAnimMontageInstance* Instance = Anim ? Anim->GetActiveInstanceForMontage(Montage) : nullptr;
            if (!TestNotNull(TEXT("Mage starts the authored cast"), Instance)) return false;
            const int32 Id = Instance->GetInstanceID();
            // Advance both clocks in lockstep and sample the actual skeletal pose on the first effect frame.
            // 두 시계를 함께 진행하고 효과가 처음 생성되는 프레임에 실제 스켈레탈 자세를 측정합니다.
            int32 Step = 0;
            while (Source->HasRoundCastMontageInstance() && Step < 300)
            {
                ++Step;
                Body->TickAnimation(0.01f, false);
                // Simulate a slow frame where the last evaluated socket still belongs to the windup.
                // 느린 프레임에서 직전 소켓 위치가 준비 자세에 남아 있는 경우도 재현합니다.
                if (Path != Projectile || Step <= WindupSteps - 10
                    || Step > WindupSteps) Body->RefreshBoneTransforms();
                if (Step == WindupSteps)
                {
                    Instance = Anim->GetMontageInstanceForID(Id);
                    if (!TestNotNull(TEXT("Cast is visible at release"), Instance)) return false;
                    TestTrue(TEXT("Windup reaches the pose marker before recovery"), FMath::IsNearlyEqual(Instance->GetPosition(), Montage->CompositeSections[1].GetTime(), 0.001f));
                }
                Fixture.Round->Tick(0.01f);
                const FCombatRoundView& View = Fixture.Round->GetView();
                if (Step < WindupSteps && !TestEqual(TEXT("No early spell"), View.PendingEffects + View.PendingProjectiles, 0)) return false;
                if (Step != WindupSteps) continue;
                TestEqual(TEXT("One spell appears at the configured windup"), View.PendingEffects + View.PendingProjectiles, 1);
                const FVector Right = Body->GetSocketTransform(TEXT("hand_r"), RTS_Component).GetLocation();
                const FVector Left = Body->GetSocketTransform(TEXT("hand_l"), RTS_Component).GetLocation();
                AddInfo(FString::Printf(TEXT("%s windup=%.2f pose=%.3f R=%s L=%s"), *Montage->GetName(), Skill.WindupSeconds, Instance->GetPosition(), *Right.ToString(), *Left.ToString()));
                if (Path == Area) TestTrue(TEXT("Both hands are raised"), FMath::Min(Left.Z, Right.Z) > 150.f);
                else TestTrue(TEXT("Casting hand is extended"), Right.Y > 60.f);
                if (Path == Projectile)
                {
                    TActorIterator<ACombatRoundProjectile> Shot(Fixture.World.Get());
                    if (!TestTrue(TEXT("The cast spawned a projectile"), !!Shot)) return false;
                    const FVector Hand = Body->GetSocketTransform(Source->ProjectileVisualSocket).TransformPosition(Source->ProjectileVisualSocketOffset);
                    const USceneComponent* Visual = Cast<USceneComponent>(Shot->GetDefaultSubobjectByName(TEXT("VisualOrigin")));
                    TestTrue(TEXT("The effect starts at the current release pose"), Visual && Visual->GetComponentLocation().Equals(Hand, 0.1f));
                }
            }
            TestEqual(TEXT("Retiming preserves the action length"), Step * 0.01f, Montage->GetPlayLength(), 0.03f);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundMontageRecoveryTest, "ProjectA.Combat.Round.MontageRecoveryBeforeFinish", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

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
        const auto HasEndedAction = [&Fixture]()
        {
            const FCombatRoundView& Now = Fixture.Round->GetView();
            return Now.RoundNumber > 1 || CombatRoundRules::IsTerminal(Now.Units[0].ActionPhase);
        };
        if (Case >= 5)
        {
            if (!TestTrue(TEXT("A looping or invalid-rate montage settles before the finite deadline."), Fixture.AdvanceUntilNextRound(1))) return false;
            TestTrue(TEXT("Bounded recovery settles in place without duplicate damage."), !Source->GetActorLocation().Equals(Origin, 2.f) && FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 83.f));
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
            TestTrue(TEXT("Actual elapsed montage time ends the action after the hitch"), HasEndedAction());
            if (!TestTrue(Context + TEXT(" settles into the next planning round"), Fixture.AdvanceUntilNextRound(1))) return false;
            TestTrue(Context + TEXT(" stays at the attack position with its aimed facing"), !Source->GetActorLocation().Equals(Origin, 2.0f) && !Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
            TestTrue(Context + TEXT(" applies no extra damage after the action ends"), FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 83.0f));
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
                TestTrue(TEXT("Released damage enters recovery before the action ends"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Recovery);
                for (; CastingSteps < 130; ++CastingSteps) Fixture.Round->Tick(0.01f);
                TestTrue(TEXT("Recovery includes the rate-adjusted montage, blend-out and grace from casting start"), Fixture.Round->GetView().Units[0].ActionPhase == ECombatRoundActionPhase::Recovery);
                TestTrue(TEXT("Recovery preserves the attack position and facing with zero movement"), Source->GetActorLocation().Equals(CastLocation, 0.1f) && Source->GetActorRotation().Equals(CastRotation, 0.1f) && Source->GetVelocity().IsNearlyZero());
                TestTrue(TEXT("Recovery ticks do not repeat the released damage"), FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), 83.0f));
                Fixture.Round->Tick(0.06f);
                TestTrue(TEXT("The finite no-AnimInstance deadline ends the action without restarting a full wait"), HasEndedAction());
            }
            else if (Case == 1)
            {
                Fixture.Round->Tick(0.02f);
                TestTrue(TEXT("A long windup does not add the montage duration again after damage"), HasEndedAction());
            }
            else
            {
                TestTrue(TEXT("A skill without a montage ends its action immediately"), HasEndedAction());
            }
        }
        if (!TestTrue(Context + TEXT(" settles into the next planning round"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestTrue(Context + TEXT(" stays at the attack position with its aimed facing"), !Source->GetActorLocation().Equals(Origin, 2.0f) && !Source->GetActorRotation().Equals(OriginalRotation, 0.1f));
        TestTrue(Context + TEXT(" applies no extra damage after the action ends"), FMath::IsNearlyEqual(Target->GetAttributeSet()->GetHP(), Case == 3 ? 100.0f : 83.0f));
        if (Case == 3) TestEqual(TEXT("Replacement recovery never repeats the damage"), Fixture.Enemies[1]->GetAttributeSet()->GetHP(), 83.f);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatHotSpringTest, "ProjectA.Combat.Round.HotSpring", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatHotSpringTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    for (const bool bVolley : {false, true})
    {
        FCombatRoundSkill Skill;
        Skill.Approach = ECombatRoundApproach::None;
        Skill.Power = 17.f;
        Skill.WindupSeconds = 0.05f;
        Skill.bUseMeleeAreaCollision = !bVolley;
        if (bVolley)
        {
            Skill.Kind = ECombatRoundSkillKind::Projectile;
            Skill.TargetLoss = ECombatRoundTargetLoss::KeepLocation;
            Skill.bTargetOnly = false;
            Skill.Variant.bRepeatShot = true;
        }
        FFixture Fixture;
        if (!TestTrue(TEXT("온천 효과 전투 시작"), Fixture.Initialize(1, 10.f, nullptr, FIntPoint(0, 3), 3, &Skill))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        Source->GetAbilitySystemComponent()->SetLooseGameplayTagCount(ProjectACombatTags::Buff_HotSpring, 2);
        Fixture.Enemies[0]->SetActorLocation(FVector(0, bVolley ? 500 : 100, 100));
        Fixture.Enemies[1]->SetActorLocation(FVector(200, 100, 100));
        Fixture.Enemies[2]->SetActorLocation(FVector(600, 100, 100));
        if (!Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Fixture.Enemies[0])) || !Fixture.Ready(0)) return false;
        if (!TestTrue(TEXT("온천 효과 적용 후 다음 라운드 진입"), Fixture.AdvanceUntilNextRound(1))) return false;
        TestEqual(TEXT("직접 적중마다 두 중첩의 고정 화염 피해 6 추가"), Fixture.Enemies[0]->GetAttributeSet()->GetHP(), bVolley ? 54.f : 77.f);
        TestEqual(TEXT("범위 안의 다른 적에도 화염 피해 적용"), Fixture.Enemies[1]->GetAttributeSet()->GetHP(), bVolley ? 100.f : 77.f);
        TestEqual(TEXT("빗나간 대상은 피해 없음"), Fixture.Enemies[2]->GetAttributeSet()->GetHP(), 100.f);
        TestEqual(TEXT("라운드가 바뀌어도 중첩 유지"), Source->GetAbilitySystemComponent()->GetTagCount(ProjectACombatTags::Buff_HotSpring), 2);
        Fixture.Round->StopRound();
        TestEqual(TEXT("전투 종료 시 온천 태그 제거"), Source->GetAbilitySystemComponent()->GetTagCount(ProjectACombatTags::Buff_HotSpring), 0);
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
        // Move the selected target and other units away from their deployment positions.
        // 선택한 대상과 다른 유닛을 시작 배치 위치에서 옮깁니다.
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
    if (!Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Fixture.Enemies[0])) || !Fixture.Ready(0)) return false;
    Fixture.Round->Tick(0.2f);
    TestFalse(TEXT("Wide melee still approaches physically"), Source->GetActorLocation().Equals(Origin, 1.f));
    TestTrue(TEXT("Wide melee completes its approach and attack"), Fixture.AdvanceUntilNextRound(1));
    TestEqual(TEXT("Approaching wide melee delivers the authored damage"), Fixture.Enemies[0]->GetAttributeSet()->GetHP(), 75.f);
    TestFalse(TEXT("Wide melee stays at its attack position instead of walking home"), Source->GetActorLocation().Equals(Origin, 2.f));
    Moving.SkillId = TEXT("InvalidArea");
    Moving.MeleeArea = ESkillAreaType::TargetAndSides;
    TestFalse(TEXT("Lateral sweep and box collision cannot be mixed implicitly"), CombatRoundRules::IsValidSkill(Moving));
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
    for (int32 Case = 0; Case < 15; ++Case)
    {
        FCombatRoundSkill Skill;
        Skill.MeleeArea = ESkillAreaType::TargetAndSides;
        Skill.Power = 17.f;
        Skill.WindupSeconds = 0.1f;
        if (Case == 11) Skill.MeleeAreaHalfExtent.Y = 80.f;
        if (Case == 12) Skill.MeleeAreaHalfExtent.Y = 450.f;
        FFixture Fixture;
        if (!TestTrue(TEXT("The melee side fixture initializes"), Fixture.Initialize(2, 10, nullptr, FIntPoint(0, 3), 4, &Skill))) return false;
        AUnitBase* Source = Fixture.Humans[0];
        AUnitBase* Friend = Fixture.Humans[1];
        const int32 SelectedIndex = Case == 1 ? 0 : Case == 2 ? 3 : 1;
        AUnitBase* Selected = Fixture.Enemies[SelectedIndex];
        const FVector Center = Selected->GetActorLocation();
        const FVector ApproachTarget = Case == 9 ? Fixture.Enemies[0]->GetActorLocation() : Center;
        Source->SetActorLocation(ApproachTarget - FVector(0, 600, 0));
        TArray<int32> ExpectedHits{0, 1, 2};
        // Both sides remain reachable even beyond the outermost starting column.
        // 시작 열의 양 끝에서도 열 바깥쪽을 포함해 양쪽 모두 타격할 수 있습니다.
        if (Case == 1)
        {
            Fixture.Enemies[3]->SetActorLocation(Center - FVector(200, 0, 0));
            ExpectedHits = {0, 1, 3};
        }
        if (Case == 2)
        {
            Fixture.Enemies[0]->SetActorLocation(Center + FVector(200, 0, 0));
            ExpectedHits = {0, 2, 3};
        }
        // Attack along X or from the target's position. Both require a Y sweep, leaving the enemy along X untouched.
        // X축으로 접근하거나 대상과 겹친 채 X축을 바라보면 Y축으로 휘둘러 X축 위의 적은 빗나갑니다.
        if (Case == 10 || Case == 13)
        {
            Source->SetActorLocation(Case == 10 ? Center - FVector(600, 0, 0) : Center);
            Source->SetActorRotation(FRotator::ZeroRotator);
            Fixture.Enemies[0]->SetActorLocation(Center - FVector(0, 200, 0));
            Fixture.Enemies[2]->SetActorLocation(Center + FVector(0, 200, 0));
            Fixture.Enemies[3]->SetActorLocation(Center + FVector(200, 0, 0));
        }
        if (Case == 14)
        {
            Source->SetActorLocation(Center - FVector(360, 480, 0));
            Fixture.Enemies[0]->SetActorLocation(Center - FVector(160, -120, 0));
            Fixture.Enemies[2]->SetActorLocation(Center + FVector(160, -120, 0));
            Fixture.Enemies[3]->SetActorLocation(Center + FVector(200, 0, 0));
        }
        if (Case == 3) ExpectedHits.Remove(0);
        if (Case == 4
            || Case == 5
            || Case == 8) ExpectedHits.Remove(2);
        if (Case == 9) ExpectedHits = {0};
        if (Case == 11) ExpectedHits = {1};
        if (Case == 12) ExpectedHits.Add(3);
        const FVector Origin = Source->GetActorLocation();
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
        for (int32 Step = 0; Step < 1000 && Fixture.Round->GetView().RoundNumber == 1; ++Step)
        {
            Fixture.Round->Tick(0.01f);
            bApproached |= !Source->GetActorLocation().Equals(Origin, 5.f);
        }
        const FString Context = FString::Printf(TEXT("Melee sides case %d"), Case);
        TestEqual(Context + TEXT(" settles at the next planning phase"), Fixture.Round->GetView().RoundNumber, 2);
        TestEqual(Context + TEXT(" approaches only when not already on the target"), bApproached, Case != 13);
        TestEqual(Context + TEXT(" stays at the attack position"), Source->GetActorLocation().Equals(Origin, 5.f), Case == 13);
        for (int32 Index = 0; Index < Fixture.Enemies.Num(); ++Index)
        {
            const bool bDead = (Case == 7 && Index == 2) || (Case == 9 && Index == SelectedIndex);
            const float Expected = bDead ? BeforeHP[Index] : ExpectedHits.Contains(Index) ? 83.f : 100.f;
            TestEqual(Context + FString::Printf(TEXT(" enemy %d takes one hit only on contact with the lateral sweep"), Index), Fixture.Enemies[Index]->GetAttributeSet()->GetHP(), Expected);
        }
        TestEqual(Context + TEXT(" excludes allies"), Friend->GetAttributeSet()->GetHP(), 100.f);
        TestEqual(Context + TEXT(" excludes another combat's same-index capsule"), OtherCombat->GetAttributeSet()->GetHP(), 100.f);
    }
    FCombatRoundSkill Invalid;
    Invalid.SkillId = TEXT("InvalidSides");
    Invalid.MeleeArea = ESkillAreaType::AllEnemies;
    TestFalse(TEXT("An unimplemented full row cannot silently become a single attack"), CombatRoundRules::IsValidSkill(Invalid));
    Invalid.MeleeArea = ESkillAreaType::TargetAndSides;
    Invalid.Approach = ECombatRoundApproach::None;
    TestFalse(TEXT("TargetAndSides requires melee approach"), CombatRoundRules::IsValidSkill(Invalid));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatGroundAimTest, "ProjectA.Combat.Round.GroundAimAtCurrentPosition", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatGroundAimTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Skill;
    Skill.Kind = ECombatRoundSkillKind::GroundAttack;
    Skill.Approach = ECombatRoundApproach::None;
    Skill.TargetRule = ESkillTargetRule::EnemyLocation;
    Skill.TargetLoss = ECombatRoundTargetLoss::KeepLocation;
    Skill.HitRange = 50.f;
    Skill.Power = 17.f;
    Skill.WindupSeconds = 0.1f;
    FFixture Fixture;
    if (!TestTrue(TEXT("A ground attack initializes"), Fixture.Initialize(1, 10.f, nullptr, FIntPoint(0, 3), 3, &Skill))) return false;
    AUnitBase* Caster = Fixture.Humans[0];
    AUnitBase* Target = Fixture.Enemies[0];
    AUnitBase* AtHome = Fixture.Enemies[1];
    AUnitBase* AtAim = Fixture.Enemies[2];
    const FVector Aim = Target->GetActorLocation() + FVector(350.f, -130.f, 0.f);
    AtHome->SetActorLocation(Target->GetActorLocation());
    Target->SetActorLocation(Aim);
    FText Error;
    TestFalse(TEXT("An enemy ground attack cannot use a friendly unit as its anchor"), Fixture.Round->CanPlanCommand(Fixture.Command(Caster, Fixture.HumanSkillId, Caster), Error));
    if (!TestTrue(TEXT("The caster locks the moving target's position"), Fixture.Submit(0, Fixture.Command(Caster, Fixture.HumanSkillId, Target)) && Fixture.Ready(0))) return false;
    Target->SetActorLocation(Aim + FVector(200.f, 0.f, 0.f));
    AtAim->SetActorLocation(Aim);
    if (!TestTrue(TEXT("The ground effect resolves"), Fixture.AdvanceUntilNextRound(1))) return false;
    TestEqual(TEXT("An enemy entering the locked area is hit"), AtAim->GetAttributeSet()->GetHP(), 83.f);
    TestEqual(TEXT("Leaving the area avoids the hit"), Target->GetAttributeSet()->GetHP(), 100.f);
    TestEqual(TEXT("The starting tile is not targeted"), AtHome->GetAttributeSet()->GetHP(), 100.f);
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
        Attack.bHasTargetLocation = true;
        Attack.TargetLocation = Center;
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
    FFixture Fixture;
    if (!TestTrue(TEXT("Equal-time lethal attacks initialize"), Fixture.Initialize(1, 20.0f, &Skill, FIntPoint(0, 3), 1, &Skill))) return false;
    AUnitBase* Human = Fixture.Humans[0];
    AUnitBase* Enemy = Fixture.Enemies[0];
    if (!TestTrue(TEXT("The human selects its lethal action"), Fixture.Submit(0, Fixture.Command(Human, Fixture.HumanSkillId, Enemy))) || !TestTrue(TEXT("Readiness locks both equal-time attacks"), Fixture.Ready(0))) return false;
    TestTrue(TEXT("All MP costs are paid before either release"), Human->GetCurrentMP() == 1 && Enemy->GetCurrentMP() == 1);
    for (int32 Step = 0; Step < 100 && Fixture.Round->IsRoundSessionActive(); ++Step) Fixture.Round->Tick(0.01f);
    TestTrue(TEXT("The first processed lethal hit immediately kills the later caster"), Human->IsUnitAlive() && !Enemy->IsUnitAlive() && FMath::IsNearlyEqual(Human->GetAttributeSet()->GetHP(), 100.0f));
    TestTrue(TEXT("The dead caster's unreleased action is cancelled"), Fixture.Round->GetView().Units[1].ActionPhase == ECombatRoundActionPhase::Cancelled);
    TestTrue(TEXT("Death does not refund the cancelled action's paid MP"), Enemy->GetCurrentMP() == 1);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatArrowFlightTest, "ProjectA.Combat.Round.ProjectileArrowFlight", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatArrowFlightTest::RunTest(const FString& Parameters)
{
    CombatRoundTests::FFixture Fixture;
    UClass* Mage = LoadClass<AUnitBase>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/Unit/BP_MageUnit.BP_MageUnit_C"));
    if (!TestNotNull(TEXT("머리 본이 있는 대상"), Mage)) return false;
    AUnitBase* Source = Fixture.AddUnit(FIntPoint(0, 0), ETeam::Player);
    AUnitBase* First = Fixture.AddUnit(FIntPoint(0, 2), ETeam::Enemy);
    AUnitBase* Second = Fixture.AddUnit(FIntPoint(0, 3), ETeam::Enemy, Mage);
    if (!Source || !First
        || !Second) return false;
    First->GetCapsuleComponent()->SetCapsuleHalfHeight(96.f);
    USkeletalMeshComponent* Mesh = Second->GetMesh();
    if (!TestTrue(TEXT("머리 본 확인"), Mesh && Mesh->DoesSocketExist(TEXT("head")))) return false;
    const double HeadZ = Mesh->GetSocketLocation(TEXT("head")).Z;
    FCombatRoundView View;
    for (AUnitBase* Unit : {Source, First, Second})
    {
        FCombatRoundUnitView& Entry = View.Units.AddDefaulted_GetRef();
        Entry.Unit = Unit;
        Entry.UnitId = Unit->UnitIndex = View.Units.Num();
        Entry.bEnemy = Unit != Source;
    }
    for (const FName SkillId : {FName(TEXT("Skill.Active.Shot")), FName(TEXT("Skill.Active.Aim")), FName(TEXT("Skill.Active.Bolt"))})
    {
        const bool bPierce = SkillId == TEXT("Skill.Active.Aim");
        const bool bMagic = SkillId == TEXT("Skill.Active.Bolt");
        FRunEquipmentVisual Weapon;
        Weapon.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(bMagic ? TEXT("Item.Weapon.StaffWand") : TEXT("Item.Weapon.Bow")));
        if (!TestTrue(TEXT("무기 태그"), RunWeaponActives::AppendTags(bMagic ? TEXT("Weapon_Staff_White") : TEXT("Common_Bow_Hold"), Weapon.ItemTags))) return false;
        TArray<FCombatRoundSkill> Skills;
        TSet<FSoftObjectPath> Replaced;
        FCombatRoundUnitView Caster = View.Units[0];
        if (!TestTrue(TEXT("무기 액티브 준비"), RunWeaponActives::Append({Weapon}, Caster, Skills, Replaced, Fixture.Error))) return false;
        const FCombatRoundSkill* Skill = CombatSkillVariants::Find(Skills, SkillId, Source->UnitIndex);
        if (!TestNotNull(SkillId.ToString(), Skill)) return false;
        CombatSkillExecution::FReleaseContext Context;
        Context.Owner = Fixture.Combat;
        Context.Source = Source;
        Context.Target = bPierce ? First : Second;
        Context.AimLocation = Context.Target->GetActorLocation();
        ACombatRoundProjectile* Shot = nullptr;
        TArray<AUnitBase*> Hits;
        CombatSkillExecution::Release(Context, View.Units, *Skill, [](AUnitBase*) {}, [&](ACombatRoundProjectile* Projectile)
        {
            Shot = Projectile;
            Projectile->OnImpact.AddLambda([&Hits](AUnitBase*, AUnitBase* Hit, float) { Hits.Add(Hit); });
        });
        if (!TestNotNull(TEXT("투사체 발사"), Shot)) return false;
        const FVector Start = Shot->GetActorLocation();
        Context.Target->SetActorLocation(Context.AimLocation + FVector(200.f, 0.f, 0.f));
        Shot->AdvanceProjectile(0.1f);
        const FVector Travel = Shot->GetActorLocation() - Start;
        TestTrue(TEXT("발사 후 옆으로 이동한 대상을 추적하지 않음"), FMath::IsNearlyZero(Travel.X, 0.01));
        Context.Target->SetActorLocation(Context.AimLocation);
        const double Speed = (bMagic ? 700.0 : 2100.0) * CombatSkillExecution::GetProjectileSpeedScale();
        TestTrue(TEXT("발사 속도에 공통 배율을 한 번만 적용"), FMath::IsNearlyEqual(Travel.Size(), Speed * 0.1, 0.01));
        if (!TestTrue(TEXT("목표를 향해 이동"), Travel.Size2D() > UE_SMALL_NUMBER)) return false;
        const double AimZ = Start.Z + Travel.Z * FVector::Dist2D(Start, Context.AimLocation) / Travel.Size2D();
        if (bMagic) TestTrue(TEXT("마력탄은 중앙 조준 유지"), FMath::IsNearlyEqual(AimZ, Context.AimLocation.Z, 0.1));
        else if (bPierce) TestTrue(TEXT("관통 화살은 첫 대상의 캡슐 상단을 조준"), FMath::IsNearlyEqual(AimZ, First->GetActorLocation().Z + 72.0, 0.1));
        else TestTrue(TEXT("실제 머리 높이를 조준"), FMath::IsNearlyEqual(AimZ, HeadZ, 0.1));
        Shot->AdvanceProjectile(10.f);
        TestEqual(TEXT("사격 한 명, 관통 두 명 적중"), Hits.Num(), bPierce ? 2 : 1);
        TestTrue(TEXT("뒤쪽 적까지 도달"), Hits.Contains(Second));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatVariantContactTest, "ProjectA.Combat.Round.Variants.Contacts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatVariantContactTest::RunTest(const FString& Parameters)
{
    CombatRoundTests::FFixture Fixture;
    AUnitBase* Source = Fixture.AddUnit(FIntPoint(0, 0), ETeam::Player);
    AUnitBase* First = Fixture.AddUnit(FIntPoint(0, 2), ETeam::Enemy);
    AUnitBase* Second = Fixture.AddUnit(FIntPoint(1, 2), ETeam::Enemy);
    AUnitBase* Behind = Fixture.AddUnit(FIntPoint(2, 2), ETeam::Enemy);
    if (!Source || !First
        || !Second
        || !Behind) return false;
    FCombatRoundView View;
    for (AUnitBase* Unit : { Source, First, Second, Behind })
    {
        FCombatRoundUnitView& Entry = View.Units.AddDefaulted_GetRef();
        Entry.Unit = Unit;
        Entry.UnitId = Unit->UnitIndex = View.Units.Num();
        Entry.bEnemy = Unit->GetTeam() == ETeam::Enemy;
    }
    const FVector Origin = Source->GetActorLocation();
    Source->SetActorRotation(FRotator::ZeroRotator);
    First->SetActorLocation(Origin + FVector(140, 0, 0));
    Second->SetActorLocation(Origin + FVector(145, 130, 0));
    Behind->SetActorLocation(Origin - FVector(160, 0, 0));
    FCombatRoundSkill Skill;
    Skill.SkillId = TEXT("Sweep");
    Skill.Kind = ECombatRoundSkillKind::Melee;
    Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Damage);
    Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Melee);
    Skill.Variant.Shape = FGameplayTag::RequestGameplayTag(TEXT("Skill.Shape.Slash.Fan"));
    Skill.Variant.LengthCm = 250.f;
    Skill.Variant.AngleDegrees = 100.f;
    Skill.Variant.MinimumTargets = 2;
    CombatSkillVariants::ApplyModifiers(Skill, {}, 1);
    int32 Count = 0;
    TestTrue(TEXT("AI가 최종 부채꼴 안의 두 명을 확인"), CombatSkillVariants::MeetsTargetRule(View, 0, 1, Skill, &Count));
    TestEqual(TEXT("후방 제외"), Count, 2);
    TArray<AUnitBase*> Hits;
    CombatSkillExecution::FReleaseContext Context;
    Context.Owner = Fixture.Combat;
    Context.Source = Source;
    Context.Target = First;
    Context.AimLocation = First->GetActorLocation();
    CombatSkillExecution::Release(Context, View.Units, Skill, [](AUnitBase*) {}, [](ACombatRoundProjectile*) {}, [&Hits](ACombatSkillEffectActor* Effect)
    {
        Effect->OnImpact.AddLambda([&Hits](AUnitBase*, AUnitBase* Unit, float) { Hits.Add(Unit); });
    });
    TestTrue(TEXT("서버 실충돌과 예측 일치"), Hits.Num() == 2 && Hits.Contains(First)
        && Hits.Contains(Second)
        && !Hits.Contains(Behind));
    Second->SetActorLocation(Origin + FVector(320, 0, 0));
    TestFalse(TEXT("산개 시 최소 인원 미달"), CombatSkillVariants::MeetsTargetRule(View, 0, 1, Skill));
    Skill = FCombatRoundSkill();
    Skill.Kind = ECombatRoundSkillKind::Projectile;
    Skill.Approach = ECombatRoundApproach::None;
    Skill.ProjectileSpeed = 1000.f;
    Skill.HitRange = 500.f;
    Skill.ProjectileLifetime = 0.5f;
    Skill.bTargetOnly = false;
    Skill.Variant.PierceCount = 1;
    TArray<ACombatRoundProjectile*> Projectiles;
    Hits.Reset();
    CombatSkillExecution::Release(Context, View.Units, Skill, [](AUnitBase*) {}, [&](ACombatRoundProjectile* Projectile)
    {
        Projectiles.Add(Projectile);
        Projectile->OnImpact.AddLambda([&Hits](AUnitBase*, AUnitBase* Unit, float) { Hits.Add(Unit); });
    });
    if (!TestEqual(TEXT("한 발 생성"), Projectiles.Num(), 1)) return false;
    Projectiles[0]->AdvanceProjectile(2.f);
    TestEqual(TEXT("같은 프레임 관통 적중"), Hits.Num(), 2);
    TestTrue(TEXT("접촉 순서 유지"), Hits.Num() == 2 && Hits[0] == First
        && Hits[1] == Second);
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
    Skill.Approach = ECombatRoundApproach::Location;
    FFixture Fixture;
    if (!Fixture.Initialize(2, 0.f, nullptr, FIntPoint(0, 3), 1, &Skill)) return false;
    const FCombatCheckpointData Checkpoint = Fixture.MakePlanCheckpoint();
    AUnitBase* Source = Fixture.Humans[0];
    FCombatRoundCommand Command = Fixture.Command(Source, Fixture.HumanSkillId, Fixture.Enemies[0]);
    for (int32 Case = 0; Case < 4; ++Case)
    {
        FCombatCheckpointData Candidate = Checkpoint;
        Command.bHasTargetLocation = Case == 1;
        Command.TargetLocation = Case == 1 ? Source->GetActorLocation() : FVector::ZeroVector;
        Command.TargetUnitId = Case == 2 ? Fixture.Humans[1]->UnitIndex : Fixture.Enemies[0]->UnitIndex;
        Command.SkillId = Case == 3 ? FName(TEXT("NotEquipped")) : Fixture.HumanSkillId;
        Candidate.RoundPlans[0].Command = Command;
        FText SavedError;
        const bool bLive = Fixture.Round->CanPlanCommand(Command, Fixture.Error);
        const bool bSaved = CombatPlanValidation::ValidateCheckpointPlans(Candidate, SavedError);
        TestEqual(TEXT("Live and saved plans agree on skill ownership, hostile targets and unambiguous aim"), bLive, bSaved);
        TestEqual(TEXT("Only the valid hostile action is accepted"), bLive, Case == 0);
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
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundDebugRevivePlanningTest, "ProjectA.Combat.Round.DebugRevivePlanningAndPlacement", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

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
    if (!TestTrue(TEXT("The owned unit spends its MP"), Unit->ConsumeMP(Unit->GetCurrentMP()))) return false;
    ASC->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), 0.f);
    ASC->SetNumericAttributeBase(UAS_Unit::GetShieldAttribute(), 17.f);
    Unit->Die();
    if (!TestTrue(TEXT("An owned dead ally revives during planning"), Round->ReviveDebugUnit(Fixture.Controllers[0], Unit->UnitIndex, Fixture.Error))) return false;
    TestTrue(TEXT("Planning revival preserves the actor, ability component and equipped skill assets"), Unit->IsUnitAlive() && Round->GetView().Units[0].Unit == Unit && Unit->GetAbilitySystemComponent() == ASC && Unit->GetEquippedSkillDataAssets() == Skills && Round->GetView().Units[0].SkillIds == SkillIds);
    TestEqual(TEXT("Revival restores full HP"), Unit->GetAttributeSet()->GetHP(), Unit->GetAttributeSet()->GetMaxHP());
    TestEqual(TEXT("Revival clears the old shield"), Unit->GetAttributeSet()->GetShield(), 0.f);
    TestEqual(TEXT("Revival restores MP"), Unit->GetCurrentMP(), Unit->GetMaxMP());
    TestTrue(TEXT("An available home remains the preferred revive tile"), Unit->GetCurrentTile() == Home && Home->GetOccupyingUnit() == Unit);
    TestTrue(TEXT("Planning revival preserves combat and round identities and clears the revived draft"), Round->GetView().CombatId == CombatId && Round->GetView().RoundNumber == RoundNumber && Round->GetView().Phase == ECombatRoundPhase::Planning && Round->GetView().Units[0].Command.SkillId.IsNone() && !Round->GetView().Units[0].bReady);
    TestTrue(TEXT("Revival restores capsule collision and the original mesh attachment and transform"), Unit->GetCapsuleComponent()->GetCollisionEnabled() == CapsuleCollision && Unit->GetMesh()->GetAttachParent() == Unit->GetCapsuleComponent() && Unit->GetMesh()->GetRelativeTransform().Equals(MeshTransform));
    TestTrue(TEXT("Movement stays under the round coordinator"), Unit->GetCharacterMovement()->MovementMode == MOVE_None && Unit->GetVelocity().IsNearlyZero());
    TestFalse(TEXT("A living ally cannot be revived twice"), Round->ReviveDebugUnit(Fixture.Controllers[0], Unit->UnitIndex, Fixture.Error));

    Unit->Die();
    const FCombatRoundCommand Approach = Fixture.Command(Other, TEXT("MoveShot"), Fixture.Enemies[0]);
    if (!TestTrue(TEXT("Another owner can still plan a shot"), Fixture.Submit(1, Approach))) return false;
    TArray<AUnitBase*> Blockers;
    for (FIntPoint Coord : {Home->GridCoord, FIntPoint(3, 0), FIntPoint(0, 1), FIntPoint(1, 1), FIntPoint(2, 1), FIntPoint(3, 1), FIntPoint(1, 0)})
    {
        AUnitBase* Blocker = Fixture.AddUnit(Coord, ETeam::Player);
        if (!TestNotNull(TEXT("Occupied fallback fixture tile exists"), Blocker)) return false;
        Blockers.Add(Blocker);
    }
    TestFalse(TEXT("Revival requires free deployment space"), Round->ReviveDebugUnit(Fixture.Controllers[0], Unit->UnitIndex, Fixture.Error));
    TestFalse(TEXT("No-space rejection leaves the same unit dead"), Unit->IsUnitAlive());
    ACombatGridTile* Fallback = Blockers[1]->GetCurrentTile();
    Fallback->SetOccupyingUnit(nullptr);
    Blockers[1]->Destroy();
    if (!TestTrue(TEXT("A free fallback position allows repeat revival"), Round->ReviveDebugUnit(Fixture.Controllers[0], Unit->UnitIndex, Fixture.Error))) return false;
    TestTrue(TEXT("Revival keeps the other owner's world action intact"), Unit->GetCurrentTile() == Fallback && SameCommand(Round->GetView().Units[1].Command, Approach));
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
    if (!TestTrue(TEXT("An approach can be planned before adding a character"), Fixture.Submit(0, Approach))) return false;
    const FCombatRoundUnitView OriginalHuman = Round->GetView().Units[0];
    const FCombatRoundUnitView OriginalEnemy = Round->GetView().Units[1];
    const FGuid CombatId = Round->GetView().CombatId;
    const FGuid ManagerCombatId = Fixture.Combat->GetCombatInstanceId();
    const FGuid HumanId = Fixture.Combat->GetRuntimeUnitId(Human);
    const FGuid EnemyId = Fixture.Combat->GetRuntimeUnitId(Enemy);
    const int32 RoundNumber = Round->GetView().RoundNumber;
    const int32 MP = Human->GetCurrentMP();
    const TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills = Human->GetEquippedSkillDataAssets();
    ACombatGridTile* AllyTile = Round->FindDebugSpawnTile(false);
    if (!TestNotNull(TEXT("An allied deployment position is free"), AllyTile)) return false;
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
    TestTrue(TEXT("Both additions preserve current HP, spent resources and equipped skill assets"), FMath::IsNearlyEqual(Human->GetAttributeSet()->GetHP(), 73.f) && Human->GetCurrentMP() == MP && Human->GetEquippedSkillDataAssets() == Skills && Round->GetView().Units[0].SkillIds == OriginalHuman.SkillIds);
    TestTrue(TEXT("Both plans remain intact"), SameCommand(Round->GetView().Units[0].Command, OriginalHuman.Command) && SameCommand(Round->GetView().Units[1].Command, OriginalEnemy.Command));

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
        const FCombatReport& Report = Round->GetCombatReport();
        if (!TestEqual(TEXT("추가한 유닛을 포함해 전투 결과와 참가 명단이 일치"), Report.Units.Num(), Round->GetView().Units.Num())) continue;
        TestEqual(TEXT("추가한 유닛의 소속 유지"), Report.Units.Last().bEnemy, !bDefeat);
        const FCombatReportTotals AddedTotals = Report.Totals().Last();
        const float Damage = TargetHP - Target->GetAttributeSet()->GetHP();
        TestEqual(TEXT("추가 아군이 가한 피해 또는 추가 적이 받은 피해 집계"), bDefeat ? AddedTotals.Dealt : AddedTotals.Taken, Damage);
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
        if (!TestTrue(TEXT("Consumables leave acquired slots free"), Fixture.Initialize(1, 10.f, nullptr, FIntPoint(0, 3), 1, nullptr, 20.f, true, false, &Stacks))) return false;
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
        Fixture.EnableDebugWorld() && Fixture.Initialize(2, 20.f, &Melee, FIntPoint(0, 3), 2, &Melee, 20.f, true, false, nullptr,
            {FIntPoint(0, 0), FIntPoint(0, 1)}, {FIntPoint(0, 3), FIntPoint(0, 2)}))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* HumanRear = Fixture.Humans[0];
    AUnitBase* HumanFront = Fixture.Humans[1];
    AUnitBase* EnemyRear = Fixture.Enemies[0];
    AUnitBase* EnemyFront = Fixture.Enemies[1];
    const FName EnemyRearSkill = Fixture.SkillId(EnemyRear, TEXT("Authored"));
    const auto CanSelectFromCheckpoint = [&Fixture, HumanRear, EnemyRear, EnemyRearSkill]()
    {
        FCombatCheckpointData Checkpoint = Fixture.MakePlanCheckpoint();
        for (FCombatCheckpointRoundPlan& Plan : Checkpoint.RoundPlans)
        {
            if (Plan.UnitId == EnemyRear->UnitIndex) Plan.Command = Fixture.Command(EnemyRear, EnemyRearSkill, HumanRear);
            else Plan.Command.SkillId = NAME_None;
        }
        FText Error;
        return CombatPlanValidation::ValidateCheckpointPlans(Checkpoint, Error);
    };
    TestFalse(TEXT("Checkpoint validation respects cover at the saved position"), CanSelectFromCheckpoint());
    TestTrue(TEXT("Both rear tiles display authoritative protection"), HumanRear->GetCurrentTile()->GetProtectedByFront() && EnemyRear->GetCurrentTile()->GetProtectedByFront());
    TestFalse(TEXT("The live target preview rejects a protected rear enemy"), Round->IsValidUnitTarget(HumanRear->UnitIndex, Fixture.HumanSkillId, EnemyRear->UnitIndex));
    TestFalse(TEXT("The server rejects a direct protected-target command"), Fixture.Submit(0, Fixture.Command(HumanRear, Fixture.HumanSkillId, EnemyRear)));
    TestTrue(TEXT("The enemy-side target preview applies the same protection"), !Round->IsValidUnitTarget(EnemyRear->UnitIndex, EnemyRearSkill, HumanRear->UnitIndex));
    TestTrue(TEXT("The front enemy remains selectable"), Round->IsValidUnitTarget(HumanRear->UnitIndex, Fixture.HumanSkillId, EnemyFront->UnitIndex));
    CombatPlanValidation::FState State;
    for (const FCombatRoundUnitView& Unit : Round->GetView().Units)
    {
        for (FName Id : Unit.SkillIds)
        {
            if (!CombatPlanValidation::FindSkill(State, Id)) State.Skills.Add(*Round->FindSkill(Id));
        }
    }
    const FVector HumanRearStart = HumanRear->GetActorLocation();
    HumanRear->SetActorLocation(EnemyRear->GetActorLocation() + FVector(10.f, 0.f, 0.f));
    Fixture.Combat->RefreshTileProtectedByFront();
    TestFalse(TEXT("Walking beyond cover clears the indicator despite the same starting tile"), HumanRear->GetCurrentTile()->GetProtectedByFront());
    TestTrue(TEXT("The same saved placement permits a target that moved out of cover"), CanSelectFromCheckpoint());
    TestTrue(TEXT("A rear ally that moves beyond cover becomes a legal enemy target"), Round->IsValidUnitTarget(EnemyRear->UnitIndex, EnemyRearSkill, HumanRear->UnitIndex));
    const int32 EnemyIndex = Round->GetView().Units.IndexOfByPredicate([EnemyRear](const FCombatRoundUnitView& Unit) { return Unit.Unit == EnemyRear; });
    const FCombatRoundCommand AICommand = CombatAIPlanning::ChooseCommand(Round->GetView(), State, EnemyIndex, [Round](const FCombatRoundCommand& Command)
    {
        FText Error;
        return Round->CanPlanCommand(Command, Error);
    });
    TestEqual(TEXT("AI selects the nearest exposed unit after movement"), AICommand.TargetUnitId, HumanRear->UnitIndex);
    HumanRear->SetActorLocation(HumanRearStart);
    Fixture.Combat->RefreshTileProtectedByFront();
    TestFalse(TEXT("Returning to cover restores the melee restriction"), Round->IsValidUnitTarget(EnemyRear->UnitIndex, EnemyRearSkill, HumanRear->UnitIndex));
    EnemyFront->Die();
    TestFalse(TEXT("Front death immediately clears the rear tile indicator"), EnemyRear->GetCurrentTile()->GetProtectedByFront());
    TestTrue(TEXT("Front death immediately unlocks live melee selection"), Round->IsValidUnitTarget(HumanRear->UnitIndex, Fixture.HumanSkillId, EnemyRear->UnitIndex));
    HumanFront->Die();
    TestFalse(TEXT("Ally front death clears ally rear protection"), HumanRear->GetCurrentTile()->GetProtectedByFront());
    Fixture.Controllers[1]->SetAsLocalPlayerController();
    if (!TestTrue(TEXT("The local owner's real debug revival restores the original front unit: ") + Fixture.Error.ToString(), Round->ReviveDebugUnit(Fixture.Controllers[1], HumanFront->UnitIndex, Fixture.Error))) return false;
    TestTrue(TEXT("Revival restores both the protection indicator and enemy selection restriction"),
        HumanRear->GetCurrentTile()->GetProtectedByFront() && !Round->IsValidUnitTarget(EnemyRear->UnitIndex, EnemyRearSkill, HumanRear->UnitIndex));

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
        Fixture.Initialize(1, 20.f, nullptr, FIntPoint(0, 3), 2, &Skill, 20.f, true, false, nullptr, {}, {FIntPoint(0, 3), FIntPoint(0, 2)}))) return false;
    AUnitBase* Source = Fixture.Humans[0];
    AUnitBase* Rear = Fixture.Enemies[0];
    AUnitBase* Front = Fixture.Enemies[1];
    Front->SetActorLocation(Source->GetActorLocation() + FVector(0.f, 110.f, 0.f));
    Rear->SetActorLocation(Source->GetActorLocation() + FVector(0.f, 130.f, 0.f));
    TestFalse(TEXT("The front unit prevents direct targeting of the rear unit"), Fixture.Round->IsValidUnitTarget(Source->UnitIndex, Fixture.HumanSkillId, Rear->UnitIndex));
    if (!TestTrue(TEXT("The cast legally selects the front unit and locks"), Fixture.Submit(0, Fixture.Command(Source, Fixture.HumanSkillId, Front)) && Fixture.Ready(0))) return false;
    for (int32 Step = 0; Step < 30 && Rear->GetAttributeSet()->GetHP() == 100.f; ++Step) Fixture.Round->Tick(0.01f);
    TestTrue(TEXT("Authoritative area collision can still damage the protected rear unit"), Rear->GetAttributeSet()->GetHP() < 100.f);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatStatusDamageTimingTest, "ProjectA.Combat.Round.AutoBattleStatusDamageTiming", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatStatusDamageTimingTest::RunTest(const FString& Parameters)
{
    UProjectAAutoBattleSettings* Settings = GetMutableDefault<UProjectAAutoBattleSettings>();
    TGuardValue<float> Intro(Settings->IntroSeconds, 0.f);
    TGuardValue<float> Charge(Settings->DefaultSkillCooldownSeconds, 0.3f);
    CombatRoundTests::FFixture Fixture;
    Fixture.UseAutoBattle();
    // Spend all MP on one early hit to isolate the two clocks.
    // 첫 타격에 MP를 모두 써서 피해 주기와 상태 펄스를 재부여 없이 확인합니다.
    FCombatRoundSkill Skill;
    Skill.Kind = ECombatRoundSkillKind::GroundAttack;
    Skill.Approach = ECombatRoundApproach::None;
    Skill.HitRange = 1000.f;
    Skill.Power = 1.f;
    Skill.WindupSeconds = 0.05f;
    Skill.MPCost = 2;
    Skill.StatusApplications = {{ProjectACombatTags::Status_Burning, 10}, {ProjectACombatTags::Status_Poisoned, 3}, {ProjectACombatTags::Status_Chilled, 1}};
    if (!TestTrue(TEXT("화상·중독과 냉각을 함께 거는 자동 전투 시작"), Fixture.Initialize(1, 10.f, nullptr, FIntPoint(0, 3), 1, &Skill, 20.f, false))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    Round->Tick(0.f);
    const FCombatRoundView& View = Round->GetView();
    const int32 FirstRound = View.RoundNumber;
    const int32 Target = View.Units.IndexOfByPredicate([&Fixture](const FCombatRoundUnitView& Unit) { return Unit.Unit == Fixture.Enemies[0]; });
    if (!TestTrue(TEXT("피격 대상 확인"), View.Units.IsValidIndex(Target))) return false;
    Round->Tick(0.5f);
    Round->Tick(0.49f);
    TestEqual(TEXT("0.99초에는 직격 피해만 적용"), View.Units[Target].HP, 99.f);
    const auto HasChill = [&View, Target]() { return CombatStatusRules::Has(View.Units[Target].Statuses, ProjectACombatTags::Status_Chilled); };
    const float BaseSpeed = Fixture.Enemies[0]->GetCombatSpeed();
    TestTrue(TEXT("냉각은 상태 펄스를 기다리지 않고 속도를 낮춤"), HasChill() && View.Units[Target].Speed == BaseSpeed - 1.f);
    Round->Tick(0.01f);
    TestEqual(TEXT("1초에 화상 10과 중독 3 적용"), View.Units[Target].HP, 86.f);
    Round->Tick(0.5f);
    Round->Tick(0.5f);
    TestEqual(TEXT("2초에 화상 4와 중독 2 적용"), View.Units[Target].HP, 80.f);
    TestEqual(TEXT("피해만으로 라운드가 진행되지 않음"), View.RoundNumber, FirstRound);
    TestTrue(TEXT("냉각은 1초 뒤 풀리고 속도가 돌아옴"), !HasChill() && View.Units[Target].Speed == BaseSpeed);
    Round->Tick(0.5f);
    Round->Tick(0.5f);
    TestEqual(TEXT("3초에 화상 1과 중독 1을 한 번만 적용"), View.Units[Target].HP, 78.f);
    TestEqual(TEXT("3초에 첫 상태 펄스 처리"), View.RoundNumber, FirstRound + 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundExhaustionTest, "ProjectA.Combat.Round.AutoBattleExhaustionTimingAndReport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundExhaustionTest::RunTest(const FString& Parameters)
{
    UProjectAAutoBattleSettings* Settings = GetMutableDefault<UProjectAAutoBattleSettings>();
    TGuardValue<float> Intro(Settings->IntroSeconds, 0.f);
    TGuardValue<float> Pulse(Settings->StatusPulseSeconds, 4.f);
    CombatRoundTests::FFixture Fixture;
    Fixture.UseAutoBattle();
    if (!TestTrue(TEXT("양쪽 두 명씩 공격 없이 자동 전투 시작"), Fixture.Initialize(2, 10.f, nullptr, FIntPoint(0, 3), 2, nullptr, 20.f, false, true))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    const FCombatReport& Report = Round->GetCombatReport();
    Round->Tick(0.f);
    Fixture.Humans[1]->GetAttributeSet()->SetShield(1.f);
    Fixture.Enemies[0]->GetAttributeSet()->SetMaxHP(200.f);
    Fixture.Enemies[0]->GetAttributeSet()->SetHP(200.f);
    Fixture.Enemies[1]->GetAttributeSet()->SetHP(1.f);

    for (int32 Step = 0; Step < 29; ++Step) Round->Tick(0.5f);
    Round->Tick(0.49f);
    TestEqual(TEXT("14.99초까지는 피해 없음"), Report.TotalEvents, 0);
    Round->Tick(0.01f);
    if (!TestEqual(TEXT("15초에 네 명 모두 첫 피해 기록"), Report.Events.Num(), 4)) return false;
    TestTrue(TEXT("자동 전투 상태에 탈진 안내 표시"), Round->GetView().Message.ToString().Contains(TEXT("탈진")));
    for (const FCombatReportEvent& Event : Report.Events)
    {
        TestEqual(TEXT("첫 피해 시각"), Event.Seconds, 15.f);
        TestEqual(TEXT("체력과 무관하게 고정 피해 1"), Event.Amount + Event.Absorbed, 1.f);
        if (!TestTrue(TEXT("시간순 기록이 집계 행을 참조"), Report.Lines.IsValidIndex(Event.Line))) return false;
        const FCombatReportLine& Line = Report.Lines[Event.Line];
        TestEqual(TEXT("공격·효과별 내역과 시간순 기록의 표시명"), Line.Action, FString(TEXT("탈진")));
        TestEqual(TEXT("공격자가 없는 피해"), Line.Source, INDEX_NONE);
        TestTrue(TEXT("피해로 분류"), Line.Kind == ECombatReportKind::Damage);
    }
    TestFalse(TEXT("체력 1인 적은 첫 탈진으로 사망"), Fixture.Enemies[1]->IsUnitAlive());
    for (int32 Step = 0; Step < 29; ++Step) Round->Tick(0.5f);
    Round->Tick(0.49f);
    TestEqual(TEXT("29.99초까지 15번 적용하고 사망자는 제외"), Report.TotalEvents, 4 + 14 * 3);
    TestEqual(TEXT("첫 15회는 매초 1 피해"), Fixture.Humans[0]->GetAttributeSet()->GetHP(), 85.f);
    Round->Tick(0.01f);
    TestEqual(TEXT("30초부터 2 피해"), Report.Events.Last().Amount, 2.f);
    Round->Tick(0.5f);
    Round->Tick(0.5f);
    TestEqual(TEXT("31초에는 3 피해"), Report.Events.Last().Amount, 3.f);
    const TArray<FCombatReportTotals> Totals = Report.Totals();
    TestEqual(TEXT("받은 피해 합계"), Totals[0].Taken, 20.f);
    TestEqual(TEXT("보호막으로 막은 피해는 별도 집계"), Totals[1].Absorbed, 1.f);
    TestEqual(TEXT("보호막을 제외한 체력 감소량"), Totals[1].Taken, 19.f);
    TestEqual(TEXT("최대 체력이 두 배인 적도 동일한 누적 피해"), Totals[2].Taken, 20.f);
    for (const FCombatReportTotals& Total : Totals) TestEqual(TEXT("탈진은 가한 피해에서 제외"), Total.Dealt, 0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatTownEffectsTest, "ProjectA.Combat.Round.TownEffects", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatTownEffectsTest::RunTest(const FString& Parameters)
{
    TGuardValue<float> Intro(GetMutableDefault<UProjectAAutoBattleSettings>()->IntroSeconds, 0.f);
    const auto Effect = [](const TCHAR* Leaf) { return FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("Town.Effect.")) + Leaf))); };
    CombatRoundTests::FFixture Fixture;
    Fixture.UseAutoBattle();
    if (!TestTrue(TEXT("공격 없는 자동 전투 시작"), Fixture.Initialize(2, 10.f, nullptr, FIntPoint(0, 3), 2, nullptr, 20.f, false, true))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* Hungry = Fixture.Humans[0];
    AUnitBase* Glass = Fixture.Humans[1];
    AUnitBase* Plain = Fixture.Enemies[0];
    Hungry->SetTownEffects(FGameplayTagContainer(Effect(TEXT("Constraint.Hunger"))));
    Glass->SetTownEffects(FGameplayTagContainer(Effect(TEXT("Constraint.Glass"))));
    Plain->OpeningPoison = 5;
    Round->Tick(0.f);
    Round->Tick(0.5f);
    Round->StartTownEffects();
    TestTrue(TEXT("버섯 중독은 전투 시작에 걸린다"), Plain->GetAbilitySystemComponent()->HasMatchingGameplayTag(ProjectACombatTags::Status_Poisoned));

    const float Start = Hungry->GetAttributeSet()->GetHP();
    Round->Tick(0.5f);
    TestEqual(TEXT("굶주린 심장은 매초 최대 HP 3% 감소"), Start - Hungry->GetAttributeSet()->GetHP(), Hungry->GetAttributeSet()->GetMaxHP() * 0.03f, 0.01f);

    const int32 HungryIndex = Round->View.Units.IndexOfByPredicate([Hungry](const FCombatRoundUnitView& Entry) { return Entry.Unit == Hungry; });
    const int32 GlassIndex = Round->View.Units.IndexOfByPredicate([Glass](const FCombatRoundUnitView& Entry) { return Entry.Unit == Glass; });
    const int32 PlainIndex = Round->View.Units.IndexOfByPredicate([Plain](const FCombatRoundUnitView& Entry) { return Entry.Unit == Plain; });
    TestEqual(TEXT("유리로 만든 몸은 주는 직접 피해 2배"), Round->ScaleTownDamage(GlassIndex, PlainIndex, 10.f), 20.f);
    TestEqual(TEXT("유리로 만든 몸은 받는 피해 2배"), Round->ScaleTownDamage(PlainIndex, GlassIndex, 10.f), 20.f);
    TestEqual(TEXT("효과가 없는 쪽은 그대로"), Round->ScaleTownDamage(HungryIndex, PlainIndex, 10.f), 10.f);

    Glass->SetTownEffects(FGameplayTagContainer(Effect(TEXT("Constraint.Madness"))));
    Hungry->SetTownEffects(FGameplayTagContainer(Effect(TEXT("Constraint.Oblivion"))));
    Round->StartTownEffects();
    TestEqual(TEXT("광인의 눈은 항상 치명타 1.5배"), Round->ScaleTownDamage(GlassIndex, PlainIndex, 10.f), 15.f);
    TestEqual(TEXT("망각의 왕관은 충전 시간 배율 절반"), Round->TownRules[HungryIndex].ChargeScale, 0.5f);
    TSet<int32> Chosen;
    for (int32 Try = 0; Try < 64; ++Try)
    {
        int32 Forced = INDEX_NONE;
        const bool bWaiting = true;
        Round->ChooseTownCommand(GlassIndex, []() { return FCombatRoundCommand(); }, bWaiting, Forced);
        Chosen.Add(Forced);
    }
    TestEqual(TEXT("광인의 눈은 두 적을 모두 고른다"), Chosen.Num(), 2);

    const float Feet = Plain->GetActorLocation().Z - Plain->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    Plain->SetTownEffects(FGameplayTagContainer(Effect(TEXT("Constraint.Giant"))));
    TestEqual(TEXT("거인화 크기 1.5배"), static_cast<float>(Plain->GetActorScale3D().X), 1.5f);
    TestEqual(TEXT("발은 지면에 그대로"), static_cast<float>(Plain->GetActorLocation().Z - Plain->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), Feet, 0.1f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatTownClassesTest, "ProjectA.Combat.Round.TownClasses", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatTownClassesTest::RunTest(const FString& Parameters)
{
    TGuardValue<float> Intro(GetMutableDefault<UProjectAAutoBattleSettings>()->IntroSeconds, 0.f);
    const auto Class = [](const TCHAR* Leaf) { return FGameplayTagContainer(FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("Town.Effect.Class.")) + Leaf)))); };
    CombatRoundTests::FFixture Fixture;
    Fixture.UseAutoBattle();
    if (!TestTrue(TEXT("공격 없는 자동 전투 시작"), Fixture.Initialize(2, 10.f, nullptr, FIntPoint(0, 3), 2, nullptr, 20.f, false, true))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* First = Fixture.Humans[0];
    AUnitBase* Second = Fixture.Humans[1];
    AUnitBase* Foe = Fixture.Enemies[0];
    Round->Tick(0.f);
    const auto IndexOf = [Round](const AUnitBase* Unit) { return Round->View.Units.IndexOfByPredicate([Unit](const FCombatRoundUnitView& Entry) { return Entry.Unit == Unit; }); };
    const int32 FirstIndex = IndexOf(First);
    const int32 SecondIndex = IndexOf(Second);
    const int32 FoeIndex = IndexOf(Foe);

    First->SetTownEffects(Class(TEXT("Cocoon")));
    First->OpeningPoison = 0;
    Second->SetTownEffects(Class(TEXT("Undead")));
    Second->OpeningPoison = 5;
    Round->StartTownEffects();
    TestTrue(TEXT("고치에 갇혀 시작"), Round->IsTownSealed(FirstIndex) && First->GetTownForm() == ETownForm::Cocoon && Round->TownStates[FirstIndex].SealUntil > 0.0);
    TestFalse(TEXT("언데드는 시작 중독에 걸리지 않는다"), Second->GetAbilitySystemComponent()->HasMatchingGameplayTag(ProjectACombatTags::Status_Poisoned));
    const double SealEnd = Round->TownStates[FirstIndex].SealUntil;
    TestEqual(TEXT("봉인은 15초"), SealEnd - Round->SimulationTime, 15.0, 0.01);
    for (int32 Step = 0; Step < 200 && Round->SimulationTime < SealEnd - 0.5; ++Step) Round->Tick(0.25f);
    TestTrue(TEXT("끝나기 직전에는 아직 고치"), Round->IsTownSealed(FirstIndex) && First->GetTownForm() == ETownForm::Cocoon);
    for (int32 Step = 0; Step < 5; ++Step) Round->Tick(0.25f);
    TestTrue(TEXT("15초가 지나면 고치에서 나온다"), !Round->IsTownSealed(FirstIndex) && First->GetTownForm() == ETownForm::None);
    Second->OpeningPoison = 0;

    First->SetTownEffects(Class(TEXT("Assassin")));
    Second->SetTownEffects(FGameplayTagContainer());
    Round->StartTownEffects();
    TestTrue(TEXT("암살자는 숨은 채 시작"), Round->IsTownHidden(FirstIndex) && First->IsTownStealthed());
    Round->SetTownAmbush(FirstIndex, true);
    TestTrue(TEXT("공격하면 은신이 풀린다"), !Round->IsTownHidden(FirstIndex) && !First->IsTownStealthed());
    TestEqual(TEXT("숨은 채 쓴 첫 공격은 직접 피해 2배"), Round->ScaleTownDamage(FirstIndex, FoeIndex, 10.f), 20.f);
    Round->SetTownAmbush(FirstIndex, true);
    TestEqual(TEXT("다음 공격은 그대로"), Round->ScaleTownDamage(FirstIndex, FoeIndex, 10.f), 10.f);
    Second->SetTownEffects(Class(TEXT("Assassin")));
    Round->StartTownEffects();
    TestFalse(TEXT("숨지 않은 아군이 없으면 은신이 풀린다"), Round->IsTownHidden(FirstIndex) || Round->IsTownHidden(SecondIndex));

    First->SetTownEffects(Class(TEXT("Knight")));
    Second->SetTownEffects(Class(TEXT("Treant")));
    Round->StartTownEffects();
    FCombatRoundSkill Fire;
    Fire.EffectTags.AddTag(ProjectACombatTags::Skill_Element_Fire);
    Fire.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Melee);
    TestEqual(TEXT("기사의 근접 공격은 직접 피해 +20%"), Round->ScaleTownDamage(FirstIndex, FoeIndex, 10.f, &Fire), 12.f, 0.001f);
    TestEqual(TEXT("나무정령은 화염 피해 2배"), Round->ScaleTownDamage(FoeIndex, SecondIndex, 10.f, &Fire), 20.f, 0.001f);
    UAS_Unit* Wood = Second->GetAttributeSet();
    Wood->SetHP(Wood->GetMaxHP() * 0.5f);
    const float Wounded = Wood->GetHP();
    Round->NextTownDrainSecond = 0;
    Round->AdvanceTownEffects();
    TestEqual(TEXT("나무정령은 매초 최대 HP 2% 회복"), Wood->GetHP() - Wounded, Wood->GetMaxHP() * 0.02f, 0.01f);

    First->SetTownEffects(Class(TEXT("Werewolf")));
    Second->SetTownEffects(Class(TEXT("Vampire")));
    Round->StartTownEffects();
    TestTrue(TEXT("HP가 많으면 변신하지 않는다"), First->GetTownForm() == ETownForm::None);
    UAS_Unit* Wolf = First->GetAttributeSet();
    const float Strength = Wolf->GetStrength();
    const float Speed = Wolf->GetSpeed();
    Wolf->SetHP(Wolf->GetMaxHP() * 0.5f);
    Round->UpdateTownForms();
    TestTrue(TEXT("HP 50%에서 변신"), First->GetTownForm() == ETownForm::Beast && Wolf->GetStrength() == Strength + 10.f && Wolf->GetSpeed() == Speed + 5.f);
    Wolf->SetHP(Wolf->GetMaxHP());
    Round->UpdateTownForms();
    TestTrue(TEXT("회복해도 변신과 능력치를 유지하고 다시 더하지 않는다"), First->GetTownForm() == ETownForm::Beast && Wolf->GetStrength() == Strength + 10.f);

    UAS_Unit* Blood = Second->GetAttributeSet();
    Blood->SetHP(Blood->GetMaxHP() * 0.5f);
    const float Thirsty = Blood->GetHP();
    CombatItemPassives::Grant(Round->View.Units[SecondIndex], 1.f, true);
    TestEqual(TEXT("뱀파이어는 일반 회복을 받지 못한다"), Blood->GetHP(), Thirsty);
    CombatItemPassives::Grant(Round->View.Units[SecondIndex], 1.f, true, nullptr, true);
    TestEqual(TEXT("뱀파이어는 흡혈로 회복한다"), Blood->GetHP(), Thirsty + 1.f, 0.001f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatTownConstraintsTest, "ProjectA.Combat.Round.TownConstraints", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatTownConstraintsTest::RunTest(const FString& Parameters)
{
    TGuardValue<float> Intro(GetMutableDefault<UProjectAAutoBattleSettings>()->IntroSeconds, 0.f);
    const auto Constraint = [](const TCHAR* Leaf) { return FGameplayTagContainer(FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("Town.Effect.Constraint.")) + Leaf)))); };
    const auto Fall = [](AUnitBase* Unit) { Unit->Die(); };
    {
        CombatRoundTests::FFixture Fixture;
        Fixture.UseAutoBattle();
        if (!TestTrue(TEXT("인연 전투 시작"), Fixture.Initialize(2, 10.f, nullptr, FIntPoint(0, 3), 2, nullptr, 20.f, false, true))) return false;
        ACombatRoundCoordinator* Round = Fixture.Round;
        AUnitBase* First = Fixture.Humans[0];
        AUnitBase* Second = Fixture.Humans[1];
        Round->Tick(0.f);
        const auto IndexOf = [Round](const AUnitBase* Unit) { return Round->View.Units.IndexOfByPredicate([Unit](const FCombatRoundUnitView& Entry) { return Entry.Unit == Unit; }); };
        const int32 FirstIndex = IndexOf(First);
        const int32 SecondIndex = IndexOf(Second);
        const int32 FoeIndex = IndexOf(Fixture.Enemies[0]);
        FCombatRoundSkill Prayer;
        Prayer.SkillId = TEXT("Skill.Active.Heal");
        Prayer.EffectTags.AddTag(ProjectACombatTags::Skill_Town_Teaching);
        Prayer.EffectTags.AddTag(ProjectACombatTags::Skill_Town_TeachingOnly);
        const auto Original = Round->CombatReport;
        for (int32 Use = 0; Use < 3; ++Use)
        {
            TestTrue(TEXT("가르침 첫 세 번 무료"), Round->IsFreeTownSkill(FirstIndex, Prayer));
            Round->CombatReport.RecordUse(FirstIndex, Prayer.SkillId, TEXT("치유"));
        }
        TestFalse(TEXT("가르침 무료 횟수 종료"), Round->IsFreeTownSkill(FirstIndex, Prayer));
        TestTrue(TEXT("다른 시전자의 횟수는 보존"), Round->IsFreeTownSkill(SecondIndex, Prayer));
        Prayer.EffectTags.RemoveTag(ProjectACombatTags::Skill_Town_TeachingOnly);
        TestFalse(TEXT("같은 무기 회복은 원래 비용으로 복귀"), Round->IsFreeTownSkill(FirstIndex, Prayer));
        Round->CombatReport = Original;
        First->SetTownEffects(Constraint(TEXT("Love")), 3);
        Second->SetTownEffects(Constraint(TEXT("Love")), 4);
        Round->StartTownEffects();
        TestEqual(TEXT("번호가 다르면 이어지지 않는다"), Round->GetTownActionSpeed(FirstIndex), 1.f);
        Second->SetTownEffects(Constraint(TEXT("Love")), 3);
        Round->StartTownEffects();
        TestTrue(TEXT("둘이 살아 있으면 공격 속도 +25%"), Round->GetTownActionSpeed(FirstIndex) == 1.25f && Round->GetTownActionSpeed(SecondIndex) == 1.25f);
        Fall(Second);
        Round->ResolveTownDeaths();
        TestEqual(TEXT("혼자 남으면 속도 증가가 사라진다"), Round->GetTownActionSpeed(FirstIndex), 1.f);
        TestEqual(TEXT("슬픔으로 3초 기절"), Round->ActionBlockedUntil[FirstIndex] - Round->SimulationTime, 3.0, 0.001);
        TestEqual(TEXT("기절한 동안은 피해가 그대로"), Round->ScaleTownDamage(FirstIndex, FoeIndex, 10.f), 10.f);
        Round->SimulationTime += 3.0;
        TestEqual(TEXT("깨어나면 직접 피해 +50%"), Round->ScaleTownDamage(FirstIndex, FoeIndex, 10.f), 15.f);
    }
    FCombatRoundSkill Attack;
    Attack.Power = 20.f;
    CombatRoundTests::FFixture Fixture;
    Fixture.UseAutoBattle();
    if (!TestTrue(TEXT("축제 전투 시작"), Fixture.Initialize(2, 10.f, nullptr, FIntPoint(0, 3), 3, &Attack, 20.f, false, true))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* Star = Fixture.Humans[0];
    Round->Tick(0.f);
    const auto IndexOf = [Round](const AUnitBase* Unit) { return Round->View.Units.IndexOfByPredicate([Unit](const FCombatRoundUnitView& Entry) { return Entry.Unit == Unit; }); };
    const int32 StarIndex = IndexOf(Star);
    const int32 A = IndexOf(Fixture.Enemies[0]);
    const int32 B = IndexOf(Fixture.Enemies[1]);
    const int32 C = IndexOf(Fixture.Enemies[2]);
    Star->SetTownEffects(Constraint(TEXT("Star")));
    Round->StartTownEffects();
    int32 Forced = INDEX_NONE;
    const bool bWaiting = true;
    Round->ChooseTownCommand(A, []() { return FCombatRoundCommand(); }, bWaiting, Forced);
    TestEqual(TEXT("적은 주인공을 먼저 노린다"), Forced, Round->View.Units[StarIndex].UnitId);
    Round->TownStates[StarIndex].bHidden = true;
    Round->ChooseTownCommand(A, []() { return FCombatRoundCommand(); }, bWaiting, Forced);
    TestEqual(TEXT("숨은 주인공은 노리지 않는다"), Forced, static_cast<int32>(INDEX_NONE));
    Round->TownStates[StarIndex].bHidden = false;

    const float Strongest = Round->GetTownStrongestAttack(StarIndex);
    TestTrue(TEXT("가장 강한 공격 피해"), Strongest > 0.f);
    for (AUnitBase* Foe : Fixture.Enemies)
    {
        Foe->GetAttributeSet()->SetMaxHP(10000.f);
        Foe->GetAttributeSet()->SetHP(10000.f);
    }
    const FVector Center = Fixture.Enemies[0]->GetActorLocation();
    Fixture.Enemies[1]->SetActorLocation(Center + FVector(0.0, 290.0, 0.0));
    Fixture.Enemies[2]->SetActorLocation(Center + FVector(0.0, 630.0, 0.0));
    // Let the second caster add the smaller stack last. The report and the firework must agree on the kill.
    // 두 번째 시전자가 작은 몫을 마지막에 더합니다. 전투 기록과 폭죽이 같은 유닛의 처치로 판정해야 합니다.
    const int32 Other = IndexOf(Fixture.Humans[1]);
    const auto Stack = [&](int32 Target, int32 Caster, FGameplayTag Status, int32 Amount)
    {
        FCombatRoundSkill Hit;
        FCombatStatusApplication& Application = Hit.StatusApplications.AddDefaulted_GetRef();
        Application.Status = Status;
        Application.Value = Amount;
        Round->ApplyStatusesFromHit(Target, Hit, Caster);
    };
    const auto KillByStatus = [&](int32 Target, FGameplayTag Status, int32 Kills)
    {
        Round->View.Units[Target].Unit->GetAttributeSet()->SetHP(5.f);
        Stack(Target, StarIndex, Status, 6);
        Stack(Target, Other, Status, 4);
        Round->ApplyRoundEndStatuses();
        if (!TestFalse(TEXT("중첩 피해로 사망"), Round->View.Units[Target].Unit->IsUnitAlive())) return false;
        if (!TestTrue(TEXT("처치 집계 확인"), Round->CombatReport.Totals().IsValidIndex(FMath::Max(StarIndex, Other)))) return false;
        TestEqual(TEXT("가장 큰 몫의 주인공에게 처치 기록"), Round->CombatReport.Totals()[StarIndex].Kills, Kills);
        TestEqual(TEXT("마지막 시전자는 처치 중복 없음"), Round->CombatReport.Totals()[Other].Kills, 0);
        return TestEqual(TEXT("폭죽도 가장 큰 몫의 주인공이 발동"), Round->TownStates[Target].Killer, StarIndex);
    };
    Stack(A, Other, ProjectACombatTags::Status_Poisoned, 20);
    if (!KillByStatus(A, ProjectACombatTags::Status_Burning, 1)) return false;
    TestTrue(TEXT("먼저 처리된 화상으로 사망하면 남은 중독도 제거"), Round->View.Units[A].Statuses.IsEmpty());
    Round->ResolveTownDeaths();
    TestEqual(TEXT("폭죽은 3m 안에 50% 피해"), 10000.f - Fixture.Enemies[1]->GetAttributeSet()->GetHP(), Strongest * 0.5f, 0.05f);
    TestEqual(TEXT("3m 밖은 맞지 않는다"), Fixture.Enemies[2]->GetAttributeSet()->GetHP(), 10000.f);
    Round->SimulationTime += 5.0;
    if (!KillByStatus(B, ProjectACombatTags::Status_Poisoned, 2)) return false;
    Round->ResolveTownDeaths();
    TestEqual(TEXT("5초 안의 연속 처치는 반경 3.5m와 75% 피해"), 10000.f - Fixture.Enemies[2]->GetAttributeSet()->GetHP(), Strongest * 0.75f, 0.05f);
    Fall(Star);
    Round->ResolveTownDeaths();
    TestEqual(TEXT("주인공이 쓰러지면 적도 2초 기절"), Round->ActionBlockedUntil[C] - Round->SimulationTime, 2.0, 0.001);
    TestEqual(TEXT("아군도 2초 기절"), Round->ActionBlockedUntil[IndexOf(Fixture.Humans[1])] - Round->SimulationTime, 2.0, 0.001);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatExhaustionHealingTest, "ProjectA.Combat.Round.AutoBattleExhaustionEndsHealingLoop", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatExhaustionHealingTest::RunTest(const FString& Parameters)
{
    TGuardValue<float> Intro(GetMutableDefault<UProjectAAutoBattleSettings>()->IntroSeconds, 0.f);
    CombatRoundTests::FFixture Fixture;
    Fixture.UseAutoBattle();
    if (!TestTrue(TEXT("양측이 매초 전부 회복하는 자동 전투 시작"), Fixture.Initialize(1, 10.f, nullptr, FIntPoint(0, 3), 1, nullptr, 20.f, false, true))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    Round->Tick(0.f);
    const FGameplayTagContainer HealTags(ProjectACombatTags::Skill_Effect_Heal);
    for (const FCombatRoundUnitView& Entry : Round->GetView().Units)
    {
        Entry.Unit->GetAttributeSet()->SetMaxHP(5.f);
        Entry.Unit->GetAttributeSet()->SetHP(5.f);
    }
    for (int32 Second = 1; Second <= 33; ++Second)
    {
        Round->Tick(0.5f);
        Round->Tick(0.5f);
        if (Second < 15 || Second == 33) continue;
        for (const FCombatRoundUnitView& Entry : Round->GetView().Units)
        {
            if (!TestTrue(TEXT("다음 탈진 전 전부 회복"), UCombatEffectLibrary::ApplyTaggedEffectToUnit(Entry.Unit, Entry.Unit, UGE_Heal::StaticClass(), 5.f, HealTags))) return false;
            TestEqual(TEXT("최대 체력 유지"), Entry.Unit->GetAttributeSet()->GetHP(), 5.f);
        }
    }
    TestFalse(TEXT("33초에 탈진 피해 5로 양측 전멸"), Fixture.Humans[0]->IsUnitAlive() || Fixture.Enemies[0]->IsUnitAlive());
    TestTrue(TEXT("양측 동시 전멸은 기존 패배 판정"), Fixture.Combat->GetCombatResult() == ECombatResult::Defeat);
    const int32 Events = Round->GetCombatReport().TotalEvents;
    for (int32 Step = 0; Step < 4; ++Step) Round->Tick(0.5f);
    TestEqual(TEXT("종료 후에는 탈진 기록을 추가하지 않음"), Round->GetCombatReport().TotalEvents, Events);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundFreeMovementTest, "ProjectA.Combat.Round.AutoBattleFreeMovement", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundFreeMovementTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    TGuardValue<float> Intro(GetMutableDefault<UProjectAAutoBattleSettings>()->IntroSeconds, 0.f);
    FFixture Fixture;
    Fixture.UseAutoBattle();
    Fixture.bFreeAuthoredSkills = true;
    Fixture.Grid->SetGridActive(false);
    if (!TestTrue(TEXT("A reused arena prepares its formation"), Fixture.Arena->PrepareArena(Fixture.Error))) return false;
    FCombatRoundSkill Skill;
    Skill.Kind = ECombatRoundSkillKind::GroundAttack;
    Skill.Approach = ECombatRoundApproach::Location;
    Skill.TargetLoss = ECombatRoundTargetLoss::KeepLocation;
    Skill.HitRange = 170.f;
    Skill.Power = 20.f;
    Skill.CooldownSeconds = 0.5f;
    if (!TestTrue(TEXT("Auto battle initializes with a ground approach"), Fixture.Initialize(1, 10.f, nullptr, FIntPoint(0, 3), 1, &Skill, 20.f, false))) return false;
    const auto GridMatches = [&Fixture](bool bVisible)
    {
        for (const auto& Pair : Fixture.Grid->TileMap)
        {
            if (Pair.Value->IsHidden() == bVisible || Pair.Value->GetActorEnableCollision() != bVisible) return false;
        }
        return Fixture.Grid->TileMap.Num() == 16;
    };
    TestTrue(TEXT("All deployment tiles are visible and selectable before resolution"), GridMatches(true));
    Fixture.Round->Tick(0.01f);
    if (!TestTrue(TEXT("The first action phase hides every tile and disables picking"), GridMatches(false))) return false;
    Fixture.Arena->ActivateArena(nullptr);
    TestTrue(TEXT("Camera activation cannot reveal the grid"), GridMatches(false));

    // Remove the arena grid after deployment and move the target beyond every possible tile and its attack radius.
    // 배치 후 아레나의 그리드 참조를 끊고 모든 칸에서 공격 반경보다 먼 지점으로 대상을 옮깁니다.
    Fixture.Arena->Grid = nullptr;
    AUnitBase* Source = Fixture.Humans[0];
    AUnitBase* Target = Fixture.Enemies[0];
    const FVector Aim(845.0, 975.0, 235.0);
    Target->SetActorLocation(Aim);
    for (int32 Step = 0; Step < 600 && Target->GetAttributeSet()->GetHP() == 100.f; ++Step) Fixture.Round->Tick(0.01f);
    TestTrue(TEXT("The caster walks beyond deployment into actual 3D reach"), Source->GetActorLocation().Y > 600.0 && FVector::Dist(Source->GetActorLocation(), Aim) <= Skill.HitRange);
    TestEqual(TEXT("The ground strike hits at the target's current location"), Target->GetAttributeSet()->GetHP(), 80.f);
    Fixture.Arena->Grid = Fixture.Grid;
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatCowChargeTest, "ProjectA.Combat.Round.CowChargeThrough", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatCowChargeTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    USkillDefinitionDataAsset* Asset = LoadObject<USkillDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/Monsters/DA_Monster_Cow.DA_Monster_Cow"));
    FCombatRoundSkill Skill;
    FText Error;
    if (!TestNotNull(TEXT("황소 스킬 에셋"), Asset) || !TestTrue(TEXT("황소 스킬 해석"), Asset->ResolveRoundSkill(Skill, Error))) return false;
    if (!TestTrue(TEXT("실제 스킬의 돌진 태그"), CombatSkillExecution::IsChargeThrough(Skill))) return false;
    TGuardValue<float> Intro(GetMutableDefault<UProjectAAutoBattleSettings>()->IntroSeconds, 0.f);
    for (int32 Case = 0; Case < 3; ++Case)
    {
        FFixture Fixture;
        Fixture.UseAutoBattle();
        Fixture.bFreeAuthoredSkills = true;
        const FCombatRoundSkill Wait = Fixture.WaitDefinition();
        if (!TestTrue(TEXT("황소와 대기 중인 캐릭터로 자동 전투 시작"), Fixture.Initialize(1, 10.f, &Skill, FIntPoint(0, 3), 1, &Wait, 20.f, false))) return false;
        AUnitBase* Cow = Fixture.Enemies[0];
        AUnitBase* Target = Fixture.Humans[0];
        Cow->SetActorLocation(FVector(0, 0, 100));
        Target->SetActorLocation(FVector(0, 500, 100));
        Cow->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
        if (Case == 2 && !Fixture.AddObstacle(FVector(0, 300, 100), FVector(120, 5, 120))) return false;
        const float Radius = Cow->GetCapsuleComponent()->GetScaledCapsuleRadius() + Target->GetCapsuleComponent()->GetScaledCapsuleRadius();
        double Contact = -1.0;
        bool bMoved = false;
        for (int32 Frame = 0; Frame < 1000; ++Frame)
        {
            const double Previous = Cow->GetActorLocation().Y;
            Fixture.Round->Tick(0.01f);
            const double Current = Cow->GetActorLocation().Y;
            if (Current > 0.0) bMoved = true;
            if (Case == 1 && Current > 100.0) Target->SetActorLocation(FVector(350, 500, 100));
            if (Contact < 0.0 && Target->GetAttributeSet()->GetHP() < 100.f) Contact = Current;
            if (bMoved && FMath::IsNearlyEqual(Current, Previous)) break;
        }
        TestTrue(TEXT("실제 돌진 이동"), bMoved);
        const double End = Cow->GetActorLocation().Y;
        if (Case == 0)
        {
            TestTrue(TEXT("캡슐이 닿는 스텝에 적중"), FMath::Abs(Contact - (500.0 - Radius)) <= Skill.MoveSpeed * 0.01 + 1.0);
            TestTrue(TEXT("캐릭터 반대편에서 몸통이 겹치지 않게 정지"), FMath::IsNearlyEqual(End, 500.0 + Radius, 1.0));
            TestEqual(TEXT("통과 중 추가 타격 없음"), Target->GetAttributeSet()->GetHP(), 100.f - Skill.Power);
        }
        else
        {
            TestEqual(TEXT("옆으로 피하거나 벽에 가려지면 피해 없음"), Target->GetAttributeSet()->GetHP(), 100.f);
            TestTrue(TEXT("목표를 재추적하지 않고 벽을 통과하지 않음"), Case == 1 ? End > 500.0 : End < 300.0);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatPlayerDeploymentGridTest, "ProjectA.Combat.Round.PlayerOnlyDeploymentGrid", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatPlayerDeploymentGridTest::RunTest(const FString& Parameters)
{
    CombatRoundTests::FFixture Fixture;
    ACombatGridManager* Grid = Fixture.Grid;
    if (!TestTrue(TEXT("배치용 격자 16칸을 준비함"), IsValid(Grid) && Grid->TileMap.Num() == 16)) return false;
    const auto Matches = [Grid](bool bPlayer, bool bEnemy)
    {
        for (const auto& Pair : Grid->TileMap)
        {
            const ACombatGridTile* Tile = Pair.Value;
            if (!IsValid(Tile)) return false;
            const bool bVisible = Tile->GetTerritory() == ETileTerritory::Player ? bPlayer : bEnemy;
            if (Tile->IsHidden() == bVisible || Tile->GetActorEnableCollision() != bVisible) return false;
        }
        return Grid->TileMap.Num() == 16;
    };
    Grid->SetGridActive(true);
    TestTrue(TEXT("기본 배치에서는 양 진영을 표시하고 선택할 수 있음"), Matches(true, true));
    ACombatGridTile* LateEnemy = Grid->GetTileAtCoord(FIntPoint(0, 3));
    if (!TestNotNull(TEXT("뒤늦게 등록할 적 진영 칸이 있음"), LateEnemy)) return false;
    Grid->UnregisterReplicatedTile(LateEnemy);
    Grid->SetGridActive(true, false);
    Grid->RegisterReplicatedTile(LateEnemy);
    TestTrue(TEXT("아군만 표시하면 늦게 등록된 적 칸도 숨기고 선택을 차단함"), Grid->IsGridActive() && Matches(true, false));
    LateEnemy->SetTerritory(ETileTerritory::Player);
    TestTrue(TEXT("등록 후 아군으로 바뀐 칸이 표시되고 선택 가능함"), Matches(true, false));
    LateEnemy->SetTerritory(ETileTerritory::Enemy);
    TestTrue(TEXT("적 진영으로 되돌리면 다시 숨기고 선택을 차단함"), Matches(true, false));
    Grid->SetGridActive(false);
    TestTrue(TEXT("전투 시작 시 모든 칸을 숨기고 선택을 차단함"), !Grid->IsGridActive() && Matches(false, false));
    Grid->SetGridActive(true);
    TestTrue(TEXT("다음 전투에서는 양 진영 배치 표시를 복원할 수 있음"), Matches(true, true));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatPvePositionsTest, "ProjectA.Combat.Round.WorldEnemyPositions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatPvePositionsTest::RunTest(const FString& Parameters)
{
    CombatRoundTests::FFixture Fixture;
    ACombatArena* Arena = Fixture.Arena;
    if (!TestNotNull(TEXT("전장 생성"), Arena)) return false;
    Arena->EnemyCoords.Reset();
    Arena->Grid = nullptr;
    TArray<FVector> Points;
    for (int32 Count = 1; Count <= CombatRoundRules::MaxPveEnemies; ++Count)
    {
        if (!TestTrue(TEXT("적 배치 칸 없이 월드 위치 계산"), Arena->BuildPveSpawnPositions(Count, 42.0, Points))) return false;
        TestEqual(TEXT("적 수만큼 시작 위치 생성"), Points.Num(), Count);
        const FVector Center = Arena->GetActorLocation() + Arena->PveSpawnCenter;
        if (Count == 1) TestTrue(TEXT("단독 강적은 중앙에서 출발"), Points[0].Equals(Center));
        for (int32 Index = 0; Index < Points.Num(); ++Index)
        {
            const FVector Offset = (Points[Index] - Center).GetAbs();
            TestTrue(TEXT("캡슐이 PvE 영역 안에 있음"), Offset.X + 42.0 <= Arena->PveSpawnExtent.X && Offset.Y + 42.0 <= Arena->PveSpawnExtent.Y);
            for (int32 Other = 0; Other < Index; ++Other) TestTrue(TEXT("출발 지점의 캡슐이 겹치지 않음"), FVector::Dist2D(Points[Index], Points[Other]) >= 84.0);
        }
    }
    TestFalse(TEXT("잘못된 편성 규모는 거부"), Arena->BuildPveSpawnPositions(CombatRoundRules::MaxPveEnemies + 1, 42.0, Points));
    TestFalse(TEXT("캡슐이 들어가지 않는 영역은 거부"), Arena->BuildPveSpawnPositions(3, 300.0, Points));
    Arena->Grid = Fixture.Grid;
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundDebugGridTest, "ProjectA.Combat.Round.DebugGridOnlyAtDeployment", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundDebugGridTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    TGuardValue<float> Intro(GetMutableDefault<UProjectAAutoBattleSettings>()->IntroSeconds, 0.f);
    FFixture Fixture;
    if (!TestTrue(TEXT("Debug planning starts"), Fixture.EnableDebugWorld() && Fixture.Initialize())) return false;
    if (!TestTrue(TEXT("Debug auto battle starts"), Fixture.Round->SetDebugAutoBattle(Fixture.Controllers[0], true, Fixture.Error))) return false;
    Fixture.Round->Tick(0.01f);
    TestFalse(TEXT("Auto battle disables the formation grid"), Fixture.Grid->IsGridActive());
    if (!TestTrue(TEXT("A return to planning is requested"), Fixture.Round->SetDebugAutoBattle(Fixture.Controllers[0], false, Fixture.Error))) return false;
    for (int32 Step = 0; Step < 500 && Fixture.Round->IsAutoBattle(); ++Step) Fixture.Round->Tick(0.01f);
    TestTrue(TEXT("Returning to planning does not repeat deployment"), !Fixture.Grid->IsGridActive() && Fixture.Round->GetView().Phase == ECombatRoundPhase::Planning);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundAutoBattleSharedCooldownTest, "ProjectA.Combat.Round.AutoBattleSharedCooldownFallsBackToStrike", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundAutoBattleSharedCooldownTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    UProjectAAutoBattleSettings* Settings = GetMutableDefault<UProjectAAutoBattleSettings>();
    const float SavedIntro = Settings->IntroSeconds;
    ON_SCOPE_EXIT { Settings->IntroSeconds = SavedIntro; };
    Settings->IntroSeconds = 0.f;
    FFixture Fixture;
    Fixture.UseAutoBattle(true);
    // A 1-MP spell listed first and a free fallback strike, both with a 1-second cooldown; MaxMP is 2.
    // 먼저 나열한 MP 1 주문과 비용 없는 대체 타격이며 둘 다 쿨타임 1초, 최대 MP는 2입니다.
    FCombatRoundSkill Spell;
    Spell.Power = 5.f;
    Spell.MPCost = 1;
    Spell.CooldownSeconds = 1.f;
    FCombatRoundSkill Strike;
    Strike.Power = 5.f;
    Strike.CooldownSeconds = 1.f;
    Strike.EffectTags.AddTag(ProjectACombatTags::Skill_AI_Fallback);
    Fixture.FirstHumanLoadout = {Spell, Strike};
    if (!TestTrue(TEXT("An auto battle fixture with a spell and a fallback strike initializes"), Fixture.Initialize(1, 10.f, nullptr, FIntPoint(0, 3), 1, nullptr, 20.f, false, true))) return false;
    ACombatRoundCoordinator* Round = Fixture.Round;
    AUnitBase* Source = Fixture.Humans[0];
    const FName SpellId = Fixture.SkillId(Source, TEXT("Loadout0"));
    const FName StrikeId = Fixture.SkillId(Source, TEXT("Loadout1"));
    TArray<FName> Used;
    TArray<double> Starts;
    float LastStart = -1.f;
    bool bSawSharedCooldown = false;
    float OpeningCooldown = -1.f;
    for (int32 Step = 0; Step < 3000 && Round->IsRoundSessionActive() && Used.Num() < 4; ++Step)
    {
        Round->Tick(0.01f);
        const FCombatRoundUnitView& Entry = Round->GetView().Units[0];
        if (Entry.Unit != Source) return TestTrue(TEXT("The first view entry is the fixture human"), false);
        if (OpeningCooldown < 0.f && Entry.SkillCooldowns.Num() == 2) OpeningCooldown = Entry.SkillCooldowns[0] + 0.01f;
        bSawSharedCooldown |= Entry.SkillCooldowns.Num() == 2 && Entry.SkillCooldowns[0] > 0.f && Entry.SkillCooldowns[1] > 0.f;
        if (!Entry.Command.SkillId.IsNone() && Entry.StartDelay != LastStart)
        {
            LastStart = Entry.StartDelay;
            Used.Add(Entry.Command.SkillId);
            Starts.Add(Entry.StartDelay);
        }
    }
    if (!TestTrue(TEXT("The unit starts at least three actions"), Used.Num() >= 3)) return false;
    TestTrue(TEXT("The spell is used while MP lasts"), Used[0] == SpellId && Used[1] == SpellId);
    TestEqual(TEXT("Both spells spend all MP"), Source->GetCurrentMP(), 0);
    TestTrue(TEXT("Without MP the unit falls back to the strike"), Used[2] == StrikeId);
    TestTrue(TEXT("One use puts every skill on the shared cooldown"), bSawSharedCooldown);
    // The view shows each skill's opening cooldown from the first step, and the first use waits it out.
    // 첫 단계부터 스킬별 시작 쿨타임을 표시하며 첫 사용은 그 시간이 지난 뒤입니다.
    TestTrue(FString::Printf(TEXT("The opening use waits out the skill's own cooldown (shown %.3f, started %.3f)"), OpeningCooldown, Starts[0]), OpeningCooldown > 0.3f && Starts[0] >= OpeningCooldown - 0.02 && Starts[0] < OpeningCooldown + 0.1);
    // The unit's speed 20 charges 20 per tick, so the shared 1-second cooldown (gauge 100) fills in five ticks.
    // 유닛 속도 20은 틱마다 20을 충전하므로 공유 쿨타임 1초(게이지 100)를 다섯 틱에 채웁니다.
    const double SharedCooldown = CombatRoundRules::SkillTimeScale(20.f);
    // Charge arrives on the unit's fixed 0.1-second ticks and a late use carries one tick of charge, so the next interval can be up to two ticks shorter.
    // 충전은 유닛의 고정된 0.1초 틱에 들어오고 늦게 쓴 스킬은 한 틱분의 충전을 이월하므로 다음 간격은 최대 두 틱까지 짧아질 수 있습니다.
    for (int32 Index = 1; Index < Starts.Num(); ++Index)
    {
        const double Interval = Starts[Index] - Starts[Index - 1];
        TestTrue(FString::Printf(TEXT("No skill starts more than two ticks before the shared cooldown ends (interval %.3f)"), Interval), Interval >= SharedCooldown - 2 * CombatRoundRules::ChargeTickSeconds - 0.02);
    }
    // Uses can never outrun the charge: every use spends a full gauge, so the tick offset does not add up over several uses.
    // 사용은 충전을 앞지를 수 없습니다. 사용마다 게이지 전체를 소모하므로 틱 오차는 여러 번 써도 누적되지 않습니다.
    TestTrue(FString::Printf(TEXT("All uses together take at least the charge they spend (%.3f over %d uses)"), Starts.Last() - Starts[0], Starts.Num()), Starts.Last() - Starts[0] >= (Starts.Num() - 1) * SharedCooldown - CombatRoundRules::ChargeTickSeconds - 0.02);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundShockImpactTest, "ProjectA.Combat.Round.ShockUsesPositionsAtImpact", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundShockImpactTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    FCombatRoundSkill Shock;
    Shock.Kind = ECombatRoundSkillKind::GroundAttack;
    Shock.Approach = ECombatRoundApproach::None;
    Shock.HitRange = 25.f;
    Shock.Power = 5.f;
    Shock.WindupSeconds = 0.1f;
    FCombatStatusApplication& Application = Shock.StatusApplications.AddDefaulted_GetRef();
    Application.Status = ProjectACombatTags::Status_Shocked;
    Application.Value = 7;
    FFixture Fixture;
    if (!TestTrue(TEXT("A shock caster faces three waiting enemies"), Fixture.Initialize(1, 10.f, nullptr, FIntPoint(0, 3), 3, &Shock))) return false;
    AUnitBase* Source = Fixture.Humans[0];
    AUnitBase* Target = Fixture.Enemies[0];
    AUnitBase* AdjacentStart = Fixture.Enemies[1];
    AUnitBase* DistantStart = Fixture.Enemies[2];
    const FCombatRoundCommand Attack = Fixture.Command(Source, Fixture.HumanSkillId, Target);
    if (!TestTrue(TEXT("The first attack locks"), Fixture.Submit(0, Attack) && Fixture.Ready(0))) return false;
    if (!TestTrue(TEXT("The first hit resolves"), Fixture.AdvanceUntilNextRound(1))) return false;
    TestEqual(TEXT("The first hit only deals direct damage"), Target->GetAttributeSet()->GetHP(), 95.f);
    if (!TestTrue(TEXT("The second attack locks"), Fixture.Submit(0, Attack) && Fixture.Ready(0))) return false;

    // Move after lock so both the starting tiles and the ground aim point give the opposite result from the impact positions.
    // 공격 확정 후 이동해 시작 칸과 지면 조준점 기준 판정이 모두 피격 순간 위치 기준과 반대가 되도록 합니다.
    const FVector ImpactCenter = Target->GetActorLocation() + FVector(20.f, 0.f, 0.f);
    Target->SetActorLocation(ImpactCenter);
    DistantStart->SetActorLocation(ImpactCenter + FVector(100.f, 0.f, 30.f));
    AdjacentStart->SetActorLocation(ImpactCenter - FVector(101.f, 0.f, 0.f));
    Source->SetActorLocation(ImpactCenter - FVector(0.f, 90.f, 0.f));
    if (!TestTrue(TEXT("The second hit resolves"), Fixture.AdvanceUntilNextRound(2))) return false;
    TestEqual(TEXT("The target receives two hits and one discharge"), Target->GetAttributeSet()->GetHP(), 83.f);
    TestEqual(TEXT("An ally exactly one horizontal metre away takes one discharge despite elevation"), DistantStart->GetAttributeSet()->GetHP(), 93.f);
    TestEqual(TEXT("An ally now 101 cm away takes no damage"), AdjacentStart->GetAttributeSet()->GetHP(), 100.f);
    TestEqual(TEXT("The nearby opposing caster takes no damage"), Source->GetAttributeSet()->GetHP(), 100.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundSkillHasteTimingTest, "ProjectA.Combat.Round.AutoBattleSkillHasteTiming", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundSkillHasteTimingTest::RunTest(const FString& Parameters)
{
    using namespace CombatRoundTests;
    UProjectAAutoBattleSettings* Settings = GetMutableDefault<UProjectAAutoBattleSettings>();
    TGuardValue<float> Intro(Settings->IntroSeconds, 0.f);
    TGuardValue<float> PerAgility(Settings->ChargePerAgility, 1.f);
    UAnimMontage* AuthoredMontage = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/Unit/Animation/Montage/MM_Attack_01_Montage.MM_Attack_01_Montage"));
    if (!TestNotNull(TEXT("실제 몽타주가 시전 메타데이터를 제공"), AuthoredMontage)) return false;
    TStrongObjectPtr<UAnimMontage> Montage(DuplicateObject<UAnimMontage>(AuthoredMontage, GetTransientPackage()));
    if (!TestTrue(TEXT("임시 몽타주의 길이가 유효"), Montage.IsValid() && FMath::IsFinite(Montage->GetPlayLength()) && Montage->GetPlayLength() > 0.f)) return false;
    // Normalize a transient copy to one second; with the 0.1s blend-out and 0.25s grace an action at time scale 1 lasts 1.35 seconds.
    // 임시 복사본을 1초 재생으로 맞추며 블렌드 아웃 0.1초와 여유 0.25초를 더해 시간 배율 1인 행동은 1.35초입니다.
    Montage->RateScale = Montage->GetPlayLength();
    Montage->BlendOut.SetBlendTime(0.1f);
    Montage->bEnableAutoBlendOut = true;
    for (FCompositeSection& Section : Montage->CompositeSections) Section.NextSectionName = NAME_None;
    FCombatRoundSkill Skill;
    Skill.Kind = ECombatRoundSkillKind::GroundAttack;
    Skill.Approach = ECombatRoundApproach::None;
    Skill.HitRange = 1000.f;
    Skill.Power = 5.f;
    Skill.WindupSeconds = 0.5f;
    Skill.CastMontage = Montage.Get();
    // Agility 10 and 20 charge 10 and 20 per tick, giving scales 1 and 0.5. A 1-second charge is shorter than the montage and a 2-second charge is longer.
    // 민첩 10과 20은 틱마다 10과 20을 충전해 배율이 1과 0.5입니다. 충전 1초는 몽타주보다 짧고 충전 2초는 몽타주보다 깁니다.
    for (const float Agility : {10.f, 20.f})
    {
        for (const float Cooldown : {1.f, 2.f})
        {
            const float Scale = CombatRoundRules::SkillTimeScale(Agility);
            const FString Case = FString::Printf(TEXT("민첩 %g 충전 %g초: "), Agility, Cooldown);
            // A skill outside the balance table charges for the default cooldown setting.
            // 밸런스 표에 없는 스킬은 기본 쿨타임 설정만큼 충전합니다.
            TGuardValue<float> Charge(Settings->DefaultSkillCooldownSeconds, Cooldown);
            FFixture Fixture;
            Fixture.UseAutoBattle(true);
            Fixture.bFreeAuthoredSkills = true;
            if (!TestTrue(Case + TEXT("자동 전투 시작"), Fixture.Initialize(1, 0.f, nullptr, FIntPoint(0, 3), 1, &Skill, Agility, false))) return false;
            ACombatRoundCoordinator* Round = Fixture.Round;
            AUnitBase* Target = Fixture.Enemies[0];
            TArray<double> Starts;
            double Hit = -1.0;
            float StartedScale = 0.f;
            float LastStart = -1.f;
            float LastHP = Target->GetAttributeSet()->GetHP();
            for (int32 Step = 0; Step < 800 && Round->IsRoundSessionActive() && Starts.Num() < 2; ++Step)
            {
                Round->Tick(0.01f);
                const FCombatRoundView& View = Round->GetView();
                const FCombatRoundUnitView& Entry = View.Units[0];
                if (Entry.Unit != Fixture.Humans[0]) return TestTrue(Case + TEXT("첫 유닛은 시험 아군"), false);
                if (!Entry.Command.SkillId.IsNone() && Entry.StartDelay != LastStart)
                {
                    LastStart = Entry.StartDelay;
                    Starts.Add(Entry.StartDelay);
                    if (Starts.Num() == 1) StartedScale = Entry.ActionTimeScale;
                }
                const float HP = Target->GetAttributeSet()->GetHP();
                if (Hit < 0.0 && HP < LastHP) Hit = View.ElapsedSeconds;
                LastHP = HP;
            }
            if (!TestTrue(Case + TEXT("두 번째 행동까지 시작하고 첫 공격 적중"), Starts.Num() == 2 && Hit >= 0.0)) return false;
            TestEqual(Case + TEXT("행동 시작 시 고정한 시간 배율"), StartedScale, Scale, 0.0001f);
            TestEqual(Case + TEXT("첫 행동은 게이지가 찬 틱에 시작"), Starts[0], static_cast<double>(Cooldown * Scale), 0.02);
            // The cast phase begins one simulation step after the action starts.
            // 시전 단계는 행동 시작 한 시뮬레이션 단계 뒤에 시작합니다.
            TestEqual(Case + TEXT("선딜 0.5초 × 배율 뒤 적중"), Hit - Starts[0], 0.01 + 0.5 * Scale, 0.025);
            TestEqual(Case + TEXT("행동 주기 = max(충전, 몽타주 대기) × 배율"), Starts[1] - Starts[0], static_cast<double>(FMath::Max(Cooldown, 1.36f) * Scale), 0.03);
        }
    }

    // The manual round flow keeps authored times at any agility.
    // 수동 라운드 흐름은 민첩과 무관하게 작성된 시간을 그대로 씁니다.
    FFixture Manual;
    if (!TestTrue(TEXT("수동 라운드 시작"), Manual.Initialize(1, 0.f, nullptr, FIntPoint(0, 3), 1, &Skill, 25.f))) return false;
    AUnitBase* ManualTarget = Manual.Enemies[0];
    if (!TestTrue(TEXT("수동 계획 제출과 잠금"), Manual.Submit(0, Manual.Command(Manual.Humans[0], Manual.HumanSkillId, ManualTarget)) && Manual.Ready(0))) return false;
    int32 ManualSteps = 0;
    for (; ManualSteps < 200 && ManualTarget->GetAttributeSet()->GetHP() == 100.f; ++ManualSteps) Manual.Round->Tick(0.01f);
    TestEqual(TEXT("수동 라운드의 시간 배율은 1"), Manual.Round->GetView().Units[0].ActionTimeScale, 1.f);
    TestEqual(TEXT("수동 라운드는 민첩 25에서도 선딜 0.5초 뒤 적중"), ManualSteps * 0.01f, 0.5f, 0.025f);
    return true;
}

#endif
