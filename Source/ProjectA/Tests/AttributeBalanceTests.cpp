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
#include "GAS/CombatGameplayTags.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunLevelDesignTypes.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Grid/Combat/CombatGridManager.h"
#include "Grid/Combat/CombatGridTile.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "Tests/ProjectATestWorld.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/PlayerUnit.h"
#include "Unit/UnitBase.h"

namespace AttributeBalance
{
    struct FTrial
    {
        const TCHAR* Name;
        float Strength = 0.f;
        float Agility = 0.f;
        float Intelligence = 0.f;
        FGameplayTag Effect;
        int32 Poison = 0;
    };

    AUnitBase* Spawn(ACombatGridManager* Grid, UClass* Class, FIntPoint Coord, ETeam Team)
    {
        ACombatGridTile* Tile = Grid->GetTileAtCoord(Coord);
        if (!Tile || !Class) return nullptr;
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AUnitBase* Unit = Grid->GetWorld()->SpawnActor<AUnitBase>(Class, Tile->GetActorLocation() + FVector(0, 0, 100), FRotator::ZeroRotator, Params);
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

    bool Fight(FAutomationTestBase& Test, const FPartySnapshotMember& Member, const FProfessionDefinition& Profession, const FSnapshotResolvedBuild& Build,
        const FRunMonsterDefinition& Monster, const FTrial& Trial)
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
        AUnitBase* Hero = Spawn(Grid, Profession.CombatClass.Get(), {1, 0}, ETeam::Player);
        AUnitBase* Enemy = Spawn(Grid, Monster.UnitClass.TryLoadClass<AUnitBase>(), {1, 3}, ETeam::Enemy);
        const FPartySnapshotStats& Stats = Build.Stats;
        if (!Hero || !Hero->CharacterAppearance
            || !Hero->CharacterAppearance->SetAppearance(Profession.AppearanceCatalog, Member.Appearance)
            || !Hero->ConfigureProfession(Stats.MaxHP, Stats.MaxMP, Build.Skills, Stats.Speed, Stats.Strength, Stats.Intelligence)
            || !Hero->CharacterEquipment || !Hero->CharacterEquipment->SetEquipment(Build.bHasLoadout, Build.Visuals)
            || !Hero->SetCurrentMP(0)) return false;
        // Snapshot resolution applies the stats. The unit applies size and immunities at battle start.
        // 스냅샷 해석에서 능력치를 적용하고 유닛에서 전투 시작 시 크기와 면역을 적용합니다.
        Hero->OpeningPoison = Trial.Poison;
        Hero->SetTownEffects(Member.TownEffects);
        FText Error;
        TArray<TObjectPtr<USkillDefinitionDataAsset>> EnemySkills;
        if (!Enemy || !Monster.ResolveSkills(EnemySkills, Error)
            || !Enemy->ConfigureProfession(Monster.MaxHP, Monster.MaxMP, EnemySkills, Monster.Speed, Monster.Strength, Monster.Intelligence)
            || !Enemy->SetCurrentMP(0)) return false;
        Enemy->NaturalArmor = Monster.Armor;
        TArray<AUnitBase*> Units{Hero, Enemy};
        Combat->RegisterUnits(Units);
        Combat->StartCombat_Internal();
        ACombatRoundCoordinator* Round = Combat->GetRoundCoordinator();
        if (!Round || !Round->IsAutoBattle()) return false;
        const int32 Index = Round->GetView().Units.IndexOfByPredicate([Hero](const FCombatRoundUnitView& Entry) { return Entry.Unit == Hero; });
        if (Index == INDEX_NONE) return false;
        World->InitializeActorsForPlay(FURL(), false);
        for (AUnitBase* Unit : Units)
        {
            if (!Unit->GetMesh()->GetAnimInstance()) return false;
            Unit->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        }
        Round->Tick(0.f);
        if (Trial.Poison > 0)
        {
            const bool bPoisoned = Hero->GetAbilitySystemComponent()->HasMatchingGameplayTag(ProjectACombatTags::Status_Poisoned);
            if (!Test.TestEqual(TEXT("언데드는 시작 중독 면역"), bPoisoned, !Trial.Effect.IsValid())) return false;
        }
        // Advance the authoritative clock and attack poses at the same fixed rate under NullRHI.
        // 화면 출력이 없어도 서버 전투 시계와 공격 자세를 같은 고정 간격으로 진행합니다.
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
        }
        const FCombatReport& Report = Round->GetCombatReport();
        if (Combat->GetCombatResult() == ECombatResult::None || Round->GetView().Phase != ECombatRoundPhase::Finished
            || Report.UnitTotals.Num() != Units.Num() || Report.Duration <= 0.0) return false;
        int32 Uses = 0;
        int32 Hits = 0;
        int32 Received = 0;
        float Status = 0.f;
        float Exhaustion = 0.f;
        for (const FCombatReportUse& Use : Report.Uses) if (Use.Unit == Index) Uses += Use.Count;
        for (const FCombatReportLine& Line : Report.Lines)
        {
            if (Line.Kind != ECombatReportKind::Damage) continue;
            if (Line.Target == Index && Line.Origin == ECombatReportOrigin::Status) Status += Line.Amount;
            if (Line.Target == Index && Line.Origin == ECombatReportOrigin::Environment) Exhaustion += Line.Amount;
            if (Line.Origin != ECombatReportOrigin::Skill && Line.Origin != ECombatReportOrigin::BasicAttack) continue;
            if (Line.Source == Index && Line.Target != Index) Hits += Line.Count;
            if (Line.Source != Index && Line.Target == Index) Received += Line.Count;
        }
        const FCombatReportTotals& Totals = Report.UnitTotals[Index];
        const float HP = Hero->IsUnitAlive() ? Hero->GetAttributeSet()->GetHP() : 0.f;
        const float EnemyHP = Enemy->IsUnitAlive() ? Enemy->GetAttributeSet()->GetHP() : 0.f;
        const TCHAR* Result = Combat->GetCombatResult() == ECombatResult::Victory ? TEXT("승리") : TEXT("패배");
        Test.AddInfo(FString::Printf(TEXT("AttributeBalance %s %s %s 힘=%.0f 민첩=%.0f 지능=%.0f 최대MP=%d %s 시간=%.2f HP=%.1f/%.1f 적HP=%.1f 사용=%d 적중=%d 피격=%d 피해=%.1f DPS=%.2f 받은피해=%.1f 상태=%.1f 탈진=%.1f"),
            *Member.ClassId.ToString(), *Monster.MonsterId.ToString(), Trial.Name, Stats.Strength, Stats.Speed, Stats.Intelligence, Stats.MaxMP, Result, Report.Duration,
            HP, Stats.MaxHP, EnemyHP, Uses, Hits, Received, Totals.Dealt, Totals.Dealt / Report.Duration, Totals.Taken, Status, Exhaustion));
        return FMath::IsFinite(Totals.Dealt) && FMath::IsFinite(Totals.Taken);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAttributeBalanceTest, "ProjectA.Balance.Attributes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAttributeBalanceTest::RunTest(const FString& Parameters)
{
    using namespace AttributeBalance;
    const auto* Party = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    TArray<FRunMonsterDefinition> Monsters;
    if (!TestTrue(TEXT("직업과 몬스터 목록"), Party && RunLevelDesign::LoadMonsterCatalog(Monsters))) return false;
    TGuardValue<bool> AutoBattle(GetMutableDefault<UProjectAAutoBattleSettings>()->bEnableAutoBattle, true);
    TGuardValue<float> Intro(GetMutableDefault<UProjectAAutoBattleSettings>()->IntroSeconds, 0.f);
    int32 Growth = 0;
    FParse::Value(FCommandLine::Get(), TEXT("ProjectAAttributeGrowth="), Growth);
    if (!TestTrue(TEXT("공통 성장량은 0~30"), FMath::IsWithinInclusive(Growth, 0, 30))) return false;
    const FGameplayTag Giant = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Constraint.Giant"));
    const FGameplayTag Undead = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Class.Undead"));
    const FTrial Trials[] =
    {
        {TEXT("기준")}, {TEXT("힘+3"), 3.f}, {TEXT("민첩+3"), 0.f, 3.f}, {TEXT("지능+3"), 0.f, 0.f, 3.f},
        {TEXT("거인화"), 0.f, 0.f, 0.f, Giant}, {TEXT("언데드"), 0.f, 0.f, 0.f, Undead},
        {TEXT("중독10"), 0.f, 0.f, 0.f, {}, 10}, {TEXT("언데드+중독10"), 0.f, 0.f, 0.f, Undead, 10}
    };
    FSnapshotItemCatalog Catalog;
    for (const FName ClassId : {FName(TEXT("Warrior")), FName(TEXT("Mage")), FName(TEXT("Archer")), FName(TEXT("Rogue"))})
    {
        FText Error;
        FProfessionDefinition Profession;
        TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
        if (!Party->ResolveProfession(ClassId, Profession, Error) || !Party->ResolveStartingSkills(ClassId, Skills, Error)) return TestTrue(Error.ToString(), false);
        FPartySnapshotMember Base;
        Base.ClassId = ClassId;
        Base.Stats.MaxHP = Base.Stats.CurrentHP = Profession.MaxHP;
        Base.Stats.Strength = Profession.Strength + Growth;
        Base.Stats.Speed = Profession.Speed + Growth;
        Base.Stats.Intelligence = Profession.Intelligence + Growth;
        if (Profession.AppearanceCatalog) Base.Appearance.BodyId = Profession.AppearanceCatalog->DefaultBodyId;
        for (const FRunItemDefinition& Item : RunEquipmentRules::GetStartingItemPreviews(ClassId)) Base.EquipmentIds.Add(Item.ItemId);
        if (!TestFalse(TEXT("시작 장비 누락"), Base.EquipmentIds.IsEmpty())) return false;
        for (const FName EnemyId : {FName(TEXT("Wolf")), FName(TEXT("AlloyHunter"))})
        {
            const auto* Monster = Monsters.FindByPredicate([EnemyId](const FRunMonsterDefinition& Entry) { return Entry.MonsterId == EnemyId && Entry.Weight > 0.f; });
            if (!TestNotNull(EnemyId.ToString(), Monster)) return false;
            FPartySnapshotStats Control;
            for (const FTrial& Trial : Trials)
            {
                FPartySnapshotMember Member = Base;
                Member.Stats.Strength += Trial.Strength;
                Member.Stats.Speed += Trial.Agility;
                Member.Stats.Intelligence += Trial.Intelligence;
                if (Trial.Effect.IsValid()) Member.TownEffects.AddTag(Trial.Effect);
                FSnapshotResolvedBuild Build;
                if (!SnapshotLoadout::Resolve(Member, Skills, Build, Error, &Catalog)) return TestTrue(Error.ToString(), false);
                const FString Name = ClassId.ToString() + TEXT(" / ") + EnemyId.ToString() + TEXT(" / ") + Trial.Name;
                if (&Trial == &Trials[0]) Control = Build.Stats;
                if (Trial.Effect == Giant)
                {
                    TestEqual(Name + TEXT(" 최대 HP"), Build.Stats.MaxHP, FMath::RoundToFloat(Control.MaxHP * 1.5f));
                    TestEqual(Name + TEXT(" 민첩"), Build.Stats.Speed, FMath::Max(1.f, Control.Speed - 3.f));
                    TestEqual(Name + TEXT(" 지능"), Build.Stats.Intelligence, FMath::Max(FMath::Min(1.f, Control.Intelligence), Control.Intelligence - 3.f));
                }
                if (Trial.Effect == Undead) TestEqual(Name + TEXT(" 최대 HP"), Build.Stats.MaxHP, FMath::RoundToFloat(Control.MaxHP * 0.75f));
                if (!TestTrue(Name, Fight(*this, Member, Profession, Build, *Monster, Trial))) return false;
            }
        }
    }
    return true;
}

#endif
