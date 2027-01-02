#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Combat/CombatManager.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatStatusSettings.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Controller/PartyPlayerController.h"
#include "DataAsset/CharacterAppearanceCatalog.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "GAS/Attribute/AS_Unit.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunLevelDesignTypes.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Grid/Combat/CombatGridManager.h"
#include "Grid/Combat/CombatGridTile.h"
#include "Misc/ScopeExit.h"
#include "Tests/ProjectATestWorld.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/PlayerUnit.h"
#include "Unit/UnitBase.h"

namespace SentryBootsBalance
{
    struct FLayout
    {
        const TCHAR* Name;
        TArray<FVector> Enemies;
    };

    AUnitBase* SpawnUnit(ACombatGridManager* Grid, UClass* UnitClass, FIntPoint Coord, ETeam Team)
    {
        ACombatGridTile* Tile = Grid->GetTileAtCoord(Coord);
        if (!Tile || !UnitClass) return nullptr;
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AUnitBase* Unit = Grid->GetWorld()->SpawnActor<AUnitBase>(UnitClass, Tile->GetActorLocation() + FVector(0, 0, 100), FRotator::ZeroRotator, Params);
        if (!Unit) return nullptr;
        Unit->SetTeam(Team);
        Unit->SetCurrentTile(Tile);
        Unit->GetCapsuleComponent()->SetCollisionObjectType(ECC_Pawn);
        Unit->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Unit->GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Ignore);
        Unit->GetAbilitySystemComponent()->InitAbilityActorInfo(Unit, Unit);
        Unit->GetAbilitySystemComponent()->AddAttributeSetSubobject(Unit->GetAttributeSet());
        return Unit;
    }

    bool Measure(const FProfessionDefinition& Profession, const FPartySnapshotMember& Member, const FSnapshotResolvedBuild& Build, const FRunMonsterDefinition& Monster,
        const FLayout& Layout, FAutomationTestBase& Test, const FSnapshotResolvedBuild* AllyBuild)
    {
        ProjectATests::FTestWorld World = ProjectATests::CreateWorld(ProjectATests::EWorldAI::Enabled);
        if (!World) return false;
        ACombatManager* Combat = World->SpawnActor<ACombatManager>();
        ACombatGridManager* Grid = World->SpawnActor<ACombatGridManager>();
        ACombatArena* Arena = World->SpawnActor<ACombatArena>();
        APartyPlayerController* Controller = World->SpawnActor<APartyPlayerController>();
        if (!Combat || !Grid
            || !Arena || !Controller) return false;
        ON_SCOPE_EXIT
        {
            Combat->ResetCombat();
        };
        Arena->Grid = Grid;
        Combat->SetCombatGrid(Grid);
        for (int32 X = 0; X < 4; ++X)
        {
            for (int32 Y = 0; Y < 4; ++Y)
            {
                ACombatGridTile* Tile = World->SpawnActor<ACombatGridTile>(FVector(X * 200, Y * 200, 0), FRotator::ZeroRotator);
                if (!Tile) return false;
                Tile->InitializeGridTile(Grid, FIntPoint(X, Y), Y < 2 ? ETileTerritory::Player : ETileTerritory::Enemy);
                Tile->SetActorEnableCollision(false);
                Grid->TileMap.Add(FIntPoint(X, Y), Tile);
            }
        }
        World->AddController(Controller);
        Controller->SetAsLocalPlayerController();
        Controller->SetCombatContext(Combat, true);
        const auto SpawnArcher = [&](const FSnapshotResolvedBuild& ArcherBuild, FIntPoint Coord) -> AUnitBase*
        {
            AUnitBase* Archer = SpawnUnit(Grid, Profession.CombatClass.Get(), Coord, ETeam::Player);
            const FPartySnapshotStats& Stats = ArcherBuild.Stats;
            if (!Archer || !Archer->CharacterAppearance
                || !Archer->CharacterAppearance->SetAppearance(Profession.AppearanceCatalog, Member.Appearance)
                || !Archer->ConfigureProfession(Stats.MaxHP, Stats.MaxMP, ArcherBuild.Skills, Stats.Speed, Stats.Strength, Stats.Intelligence)
                || !Archer->CharacterEquipment || !Archer->CharacterEquipment->SetEquipment(ArcherBuild.bHasLoadout, ArcherBuild.Visuals)
                || !Archer->SetCurrentMP(0)) return nullptr;
            return Archer;
        };
        AUnitBase* Hero = SpawnArcher(Build, {1, 0});
        if (!Hero) return false;
        TArray<AUnitBase*> Units{Hero};
        if (AllyBuild)
        {
            AUnitBase* Ally = SpawnArcher(*AllyBuild, {0, 0});
            if (!Ally) return false;
            Units.Add(Ally);
        }
        const int32 EnemyStart = Units.Num();
        TArray<TObjectPtr<USkillDefinitionDataAsset>> EnemySkills;
        FText Error;
        if (!Monster.ResolveSkills(EnemySkills, Error)) return Test.TestTrue(Error.ToString(), false);
        for (int32 Index = 0; Index < Layout.Enemies.Num(); ++Index)
        {
            AUnitBase* Enemy = SpawnUnit(Grid, Monster.UnitClass.TryLoadClass<AUnitBase>(), {1 + Index, 3}, ETeam::Enemy);
            if (!Enemy
                || !Enemy->ConfigureProfession(Monster.MaxHP, Monster.MaxMP, EnemySkills, Monster.Speed, Monster.Strength, Monster.Intelligence)
                || !Enemy->SetCurrentMP(0)) return false;
            Enemy->NaturalArmor = Monster.Armor;
            Units.Add(Enemy);
        }
        Combat->RegisterUnits(Units);
        Combat->StartCombat_Internal();
        ACombatRoundCoordinator* Round = Combat->GetRoundCoordinator();
        if (!Round || !Round->IsAutoBattle()) return false;
        Hero->SetActorLocation(FVector(300, 0, 100));
        if (AllyBuild) Units[1]->SetActorLocation(FVector(0, 0, 100));
        for (int32 Index = 0; Index < Layout.Enemies.Num(); ++Index) Units[Index + EnemyStart]->SetActorLocation(Layout.Enemies[Index]);
        const int32 HeroIndex = Round->GetView().Units.IndexOfByPredicate([Hero](const FCombatRoundUnitView& Entry) { return Entry.Unit == Hero; });
        if (HeroIndex == INDEX_NONE) return false;
        World->InitializeActorsForPlay(FURL(), false);
        for (AUnitBase* Unit : Units)
        {
            if (!Unit->GetMesh()->GetAnimInstance()) return false;
            Unit->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        }
        double Travel = 0.0;
        FVector Previous = Hero->GetActorLocation();
        // Advance animation and the authoritative battle together even under NullRHI.
        // 화면 출력이 없어도 애니메이션과 서버 전투를 같은 간격으로 진행합니다.
        for (int32 Frame = 0; Frame < 9000 && Round->IsRoundSessionActive(); ++Frame)
        {
            constexpr float Step = 1.f / 60.f;
            for (AUnitBase* Unit : Units)
            {
                if (!Unit->IsUnitAlive()) continue;
                Unit->GetMesh()->TickAnimation(Step, false);
                Unit->GetMesh()->RefreshBoneTransforms();
            }
            Round->Tick(Step);
            Travel += FVector::Dist2D(Previous, Hero->GetActorLocation());
            Previous = Hero->GetActorLocation();
        }
        const FCombatReport& Report = Round->GetCombatReport();
        if (Combat->GetCombatResult() == ECombatResult::None
            || Round->GetView().Phase != ECombatRoundPhase::Finished
            || Report.UnitTotals.Num() != Units.Num()) return false;
        // Count actual projectile contacts separately from bow bashes, status ticks and exhaustion.
        // 활몸 치기와 상태 피해, 탈진을 제외하고 실제 화살 적중만 따로 집계합니다.
        int32 ArrowHits = 0;
        float ArrowDamage = 0.f;
        int32 IncomingHits = 0;
        for (const FCombatReportLine& Line : Report.Lines)
        {
            if (Line.Kind != ECombatReportKind::Damage
                || (Line.Origin != ECombatReportOrigin::Skill && Line.Origin != ECombatReportOrigin::BasicAttack)) continue;
            if (Line.Source != HeroIndex && Line.Target == HeroIndex) IncomingHits += Line.Count;
            if (Line.Source != HeroIndex || Line.Target == HeroIndex) continue;
            const FCombatRoundSkill* Skill = Round->FindSkill(Line.OriginId, Hero->UnitIndex);
            if (!Skill || Skill->Kind != ECombatRoundSkillKind::Projectile) continue;
            ArrowHits += Line.Count;
            ArrowDamage += Line.Amount;
        }
        const FCombatReportTotals& Totals = Report.UnitTotals[HeroIndex];
        const TCHAR* Result = Combat->GetCombatResult() == ECombatResult::Victory ? TEXT("승리") : TEXT("패배");
        const TCHAR* Series = AllyBuild ? TEXT("MovementBoots") : TEXT("SentryBoots");
        const FString Boots = Member.EquipmentIds.Num() == 7 ? Member.EquipmentIds.Last().ToString() : TEXT("신발없음");
        Test.AddInfo(FString::Printf(TEXT("%s %s %s %s %s %.2f초 화살 %d회 %.2f 총피해 %.2f 직접피격 %d회 받은피해 %.2f 이동 %.2fm"),
            Series, *Boots, *Monster.MonsterId.ToString(), Layout.Name, Result, Report.Duration, ArrowHits, ArrowDamage, Totals.Dealt, IncomingHits, Totals.Taken, Travel * 0.01));
        if (AllyBuild) return ArrowDamage <= Totals.Dealt + KINDA_SMALL_NUMBER;
        return ArrowHits > 0 && ArrowDamage > 0.f
            && ArrowDamage <= Totals.Dealt + KINDA_SMALL_NUMBER;
    }
}

static bool RunBootsBalance(FAutomationTestBase& Test, bool bWithAlly)
{
    using namespace SentryBootsBalance;
    const UPartyDefinitionDataAsset* Party = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    FText Error;
    FProfessionDefinition Profession;
    TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
    TArray<FRunMonsterDefinition> Monsters;
    FPartySnapshotMember Member;
    Member.ClassId = TEXT("Archer");
    if (!Party || !Party->ResolveProfession(Member.ClassId, Profession, Error)
        || !Party->ResolveStartingSkills(Member.ClassId, Skills, Error)
        || !RunLevelDesign::LoadMonsterCatalog(Monsters)) return Test.TestTrue(TEXT("궁수와 몬스터 목록 ") + Error.ToString(), false);
    Member.Stats.MaxHP = Member.Stats.CurrentHP = Profession.MaxHP;
    Member.Stats.Speed = Profession.Speed;
    Member.Stats.Strength = Profession.Strength;
    Member.Stats.Intelligence = Profession.Intelligence;
    if (Profession.AppearanceCatalog) Member.Appearance.BodyId = Profession.AppearanceCatalog->DefaultBodyId;
    FSnapshotItemCatalog Catalog;
    TGuardValue<bool> AutoBattle(GetMutableDefault<UProjectAAutoBattleSettings>()->bEnableAutoBattle, true);
    TGuardValue<float> Intro(GetMutableDefault<UProjectAAutoBattleSettings>()->IntroSeconds, 0.f);
    TArray<FLayout> Layouts =
    {
        {TEXT("단독"), {FVector(300, 600, 100)}},
        {TEXT("일렬"), {FVector(300, 450, 100), FVector(300, 600, 100)}},
        {TEXT("분산"), {FVector(100, 600, 100), FVector(500, 600, 100)}}
    };
    TArray<FName> Footwear = {TEXT("Common_Feet_Aim"), TEXT("Common_Feet_Sidestep")};
    FSnapshotResolvedBuild AllyBuild;
    if (bWithAlly)
    {
        Member.EquipmentIds = {TEXT("Common_Bow_Hold"), TEXT("Common_Quiver_Pin")};
        if (!SnapshotLoadout::Resolve(Member, Skills, AllyBuild, Error, &Catalog)) return Test.TestTrue(Error.ToString(), false);
        Layouts[1] = {TEXT("사선차단"), {FVector(300, 250, 100), FVector(300, 600, 100)}};
        Footwear = {NAME_None, TEXT("Common_Feet_Int"), TEXT("Common_Feet_Rush"), TEXT("Common_Feet_Sidestep"), TEXT("Common_Feet_Lane"), TEXT("Common_Feet_Bow"), TEXT("Common_Feet_Tether")};
    }
    // Only swap the footwear of the distant-target archer build.
    // 먼 표적 선점 빌드에서 신발만 바꿉니다.
    for (const FName Boots : Footwear)
    {
        Member.EquipmentIds = {TEXT("Common_Bow_Hold"), TEXT("Common_Quiver_Pin"), TEXT("Armor_Head_Green_Sniper"), TEXT("Common_Body_Lens"), TEXT("Common_Hands_Shot"), TEXT("Common_Acc_Shot")};
        if (!Boots.IsNone()) Member.EquipmentIds.Add(Boots);
        FSnapshotResolvedBuild Build;
        if (!SnapshotLoadout::Resolve(Member, Skills, Build, Error, &Catalog)) return Test.TestTrue(Error.ToString(), false);
        TSet<FGameplayTag> Slots;
        for (const FRunEquipmentVisual& Visual : Build.Visuals) Slots.Add(Visual.SlotTag);
        if (!Test.TestEqual(TEXT("누락 없이 지정 부위 장착"), Slots.Num(), Member.EquipmentIds.Num())) return false;
        for (const FName Id : {FName(TEXT("Wolf")), FName(TEXT("GraveArcher"))})
        {
            const FRunMonsterDefinition* Monster = Monsters.FindByPredicate([Id](const FRunMonsterDefinition& Entry) { return Entry.MonsterId == Id && Entry.Weight > 0.f; });
            if (!Test.TestNotNull(Id.ToString(), Monster)) return false;
            for (const FLayout& Layout : Layouts)
            {
                const FString Title = Boots.ToString() + TEXT(" / ") + Id.ToString() + TEXT(" / ") + Layout.Name;
                if (!Test.TestTrue(Title, Measure(Profession, Member, Build, *Monster, Layout, Test, bWithAlly ? &AllyBuild : nullptr))) return false;
            }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSentryBootsBalanceTest, "ProjectA.Balance.SentryBoots", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSentryBootsBalanceTest::RunTest(const FString& Parameters)
{
    return RunBootsBalance(*this, false);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMovementBootsBalanceTest, "ProjectA.Balance.MovementBoots", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMovementBootsBalanceTest::RunTest(const FString& Parameters)
{
    return RunBootsBalance(*this, true);
}

#endif
