#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/CombatManager.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatStatusSettings.h"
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
    // Share tile occupancy, capsule collision and GAS setup with the footwear probe.
    // 신발 시험과 같은 칸 점유·캡슐 충돌·GAS 초기화를 사용합니다.
    AUnitBase* SpawnUnit(ACombatGridManager* Grid, UClass* UnitClass, FIntPoint Coord, ETeam Team);
}

namespace PartyLinkBalance
{
    constexpr int32 PartySize = 4;
    constexpr int32 Warrior = 0;
    constexpr int32 Mage = 2;
    const TCHAR* const Roles[] = {TEXT("전사"), TEXT("도적"), TEXT("마법사"), TEXT("궁수")};
    const FIntPoint Positions[] = {{1, 1}, {2, 1}, {1, 0}, {2, 0}, {1, 2}, {1, 3}, {2, 3}};

    struct FSetup
    {
        const TCHAR* Name;
        TArray<FName> Equipment[PartySize];
        bool bBlessed = false;
        bool bGuardian = false;
    };

    TArray<FSetup> Setups()
    {
        // Keep the support AI and slot assignments fixed. The dagger swap also changes base damage.
        // 지원 전술과 지정 동료를 고정합니다. 단검을 바꾸면 기본 피해도 달라집니다.
        FSetup Base{TEXT("정찰용 쌍단검"), {
            {TEXT("Common_Dagger_Hide"), TEXT("Common_Dagger_Hide")},
            {TEXT("Common_Dagger_Hide"), TEXT("Common_Dagger_Hide")},
            {TEXT("Common_Staff_Ward"), TEXT("Common_Head_Triage")},
            {TEXT("Common_Bow_Scout"), TEXT("Common_Quiver_Pin")}
        }};
        FSetup Blessed = Base;
        Blessed.Name = TEXT("축복받은 쌍단검");
        Blessed.Equipment[Warrior] = {TEXT("Common_Dagger_Blessed"), TEXT("Common_Dagger_Blessed")};
        Blessed.bBlessed = true;
        FSetup Linked = Blessed;
        Linked.Name = TEXT("축복받은 쌍단검과 수호자의 장갑");
        Linked.Equipment[Mage].Add(TEXT("Common_Hands_Guardian"));
        Linked.bGuardian = true;
        FSetup Cover = Base;
        Cover.Name = TEXT("쌍단검 전사 호위");
        Cover.Equipment[Warrior] = {TEXT("Common_Dagger_Link"), TEXT("Common_Dagger_Link")};
        Cover.Equipment[1].Append({TEXT("Armor_Head_Green_Bodyguard"), TEXT("Common_Feet_Shield")});
        Cover.Equipment[Mage].Add(TEXT("Common_Hands_Bridge"));
        Cover.Equipment[3] = {TEXT("Common_Bow_Snare"), TEXT("Quiver_Purple_Cold")};
        FSetup Focus = Base;
        Focus.Name = TEXT("한 적에 집중");
        Focus.Equipment[Warrior].Add(TEXT("Armor_Chest_Blue_Str"));
        Focus.Equipment[1].Append({TEXT("Common_Head_ScoutRelay"), TEXT("Drop_Wolf_Accessory")});
        Focus.Equipment[Mage][0] = TEXT("Common_Staff_Mend");
        Focus.Equipment[3].Add(TEXT("Common_Acc_Hunt"));
        return {Base, Blessed, Linked, Cover, Focus};
    }

    struct FOutcome
    {
        float Twin = 0.f;
        float Guardian = 0.f;
        float Added = 0.f;
        float Shared = 0.f;
        float AllyAbsorbed = 0.f;
    };

    bool Measure(FAutomationTestBase& Test, const FSetup& Setup, const UPartyDefinitionDataAsset& Party, FSnapshotItemCatalog& Catalog,
        const TArray<const FRunMonsterDefinition*>& Enemies, FOutcome& Outcome)
    {
        using SentryBootsBalance::SpawnUnit;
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
        const FName Classes[] = {TEXT("Warrior"), TEXT("Rogue"), TEXT("Mage"), TEXT("Archer")};
        TArray<AUnitBase*> Units;
        FText Error;
        for (int32 Slot = 0; Slot < PartySize; ++Slot)
        {
            FProfessionDefinition Profession;
            TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
            FPartySnapshotMember Member;
            Member.ClassId = Classes[Slot];
            if (!Party.ResolveProfession(Member.ClassId, Profession, Error) || !Party.ResolveStartingSkills(Member.ClassId, Skills, Error)) return Test.TestTrue(Error.ToString(), false);
            Member.Stats.CurrentHP = Member.Stats.MaxHP = Profession.MaxHP;
            Member.Stats.Speed = Profession.Speed;
            Member.Stats.Strength = Profession.Strength;
            Member.Stats.Intelligence = Profession.Intelligence;
            if (Profession.AppearanceCatalog) Member.Appearance.BodyId = Profession.AppearanceCatalog->DefaultBodyId;
            Member.EquipmentIds = Setup.Equipment[Slot];
            FSnapshotResolvedBuild Build;
            if (!SnapshotLoadout::Resolve(Member, Skills, Build, Error, &Catalog)) return Test.TestTrue(Error.ToString(), false);
            TSet<FGameplayTag> Slots;
            for (const FRunEquipmentVisual& Visual : Build.Visuals) Slots.Add(Visual.SlotTag);
            if (!Test.TestEqual(FString::Printf(TEXT("%s %s 장착 부위"), Setup.Name, Roles[Slot]), Slots.Num(), Member.EquipmentIds.Num())) return false;
            AUnitBase* Unit = SpawnUnit(Grid, Profession.CombatClass.Get(), Positions[Slot], ETeam::Player);
            const FPartySnapshotStats& Stats = Build.Stats;
            if (!Unit || !Unit->CharacterAppearance
                || !Unit->CharacterAppearance->SetAppearance(Profession.AppearanceCatalog, Member.Appearance)
                || !Unit->ConfigureProfession(Stats.MaxHP, Stats.MaxMP, Build.Skills, Stats.Speed, Stats.Strength, Stats.Intelligence)
                || !Unit->CharacterEquipment || !Unit->CharacterEquipment->SetEquipment(Build.bHasLoadout, Build.Visuals)
                || !Unit->SetCurrentMP(0)) return false;
            Unit->SetTacticSlots(Slot, Slot == Warrior ? INDEX_NONE : Warrior);
            Units.Add(Unit);
        }
        TArray<FString> Names;
        for (const FRunMonsterDefinition* Monster : Enemies)
        {
            TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
            if (!Monster->ResolveSkills(Skills, Error)) return Test.TestTrue(Error.ToString(), false);
            AUnitBase* Unit = SpawnUnit(Grid, Monster->UnitClass.TryLoadClass<AUnitBase>(), Positions[Units.Num()], ETeam::Enemy);
            if (!Unit
                || !Unit->ConfigureProfession(Monster->MaxHP, Monster->MaxMP, Skills, Monster->Speed, Monster->Strength, Monster->Intelligence)
                || !Unit->SetCurrentMP(0)) return false;
            Unit->NaturalArmor = Monster->Armor;
            Units.Add(Unit);
            Names.Add(Monster->MonsterId.ToString());
        }
        Combat->RegisterUnits(Units);
        Combat->StartCombat_Internal();
        ACombatRoundCoordinator* Round = Combat->GetRoundCoordinator();
        if (!Round || !Round->IsAutoBattle()) return false;
        World->InitializeActorsForPlay(FURL(), false);
        TArray<int32> Indices;
        for (AUnitBase* Unit : Units)
        {
            if (!Unit->GetMesh()->GetAnimInstance()) return false;
            Unit->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
            const int32 Index = Round->GetView().Units.IndexOfByPredicate([Unit](const FCombatRoundUnitView& Entry) { return Entry.Unit == Unit; });
            if (Index == INDEX_NONE) return false;
            Indices.Add(Index);
        }
        // Advance the real cast and collision clocks. No forced hits, shield grants or manual skill calls.
        // 실제 시전과 충돌 시계를 진행합니다. 적중·보호막·스킬 발동을 강제하지 않습니다.
        constexpr float Step = 1.f / 60.f;
        for (int32 Frame = 0; Frame < 9000 && Round->IsRoundSessionActive(); ++Frame)
        {
            for (AUnitBase* Unit : Units)
            {
                if (!Unit->IsUnitAlive()) continue;
                Unit->GetMesh()->TickAnimation(Step, false);
                Unit->GetMesh()->RefreshBoneTransforms();
            }
            Round->Tick(Step);
        }
        const FCombatReport& Report = Round->GetCombatReport();
        if (Combat->GetCombatResult() == ECombatResult::None
            || Round->GetView().Phase != ECombatRoundPhase::Finished
            || Report.UnitTotals.Num() != Units.Num()
            || Report.Duration <= 0.0) return false;
        for (const FCombatPartyLink& Link : Report.PartyLinks)
        {
            const int32 Source = Indices.IndexOfByKey(Link.Source);
            const int32 Target = Indices.IndexOfByKey(Link.Target);
            if (Source == INDEX_NONE || Target == INDEX_NONE) return false;
            if (Source >= PartySize || Target >= PartySize) continue;
            if (Link.Kind == ECombatLinkKind::Absorbed) Outcome.AllyAbsorbed += Link.Amount;
            if (Link.Kind == ECombatLinkKind::SharedDamage) Outcome.Shared += Link.Amount;
            if (Link.Kind == ECombatLinkKind::BonusDamage) Outcome.Added += Link.Amount;
            if (Link.Kind == ECombatLinkKind::TwinBoost)
            {
                if (!Setup.bBlessed || Source != Mage || Target != Warrior) return false;
                Outcome.Twin += Link.Amount;
            }
            if (Link.Kind == ECombatLinkKind::GuardianBoost)
            {
                if (!Setup.bGuardian || Source != Mage) return false;
                Outcome.Guardian += Link.Amount;
            }
        }
        float HP = 0.f;
        float MaxHP = 0.f;
        float EnemyHP = 0.f;
        FCombatReportTotals Totals;
        FString Details;
        for (int32 Slot = 0; Slot < Units.Num(); ++Slot)
        {
            const UAS_Unit* Stats = Units[Slot]->GetAttributeSet();
            if (Slot >= PartySize)
            {
                EnemyHP += Stats->GetHP();
                continue;
            }
            const FCombatReportTotals& Part = Report.UnitTotals[Indices[Slot]];
            HP += Stats->GetHP();
            MaxHP += Stats->GetMaxHP();
            Totals.Dealt += Part.Dealt;
            Totals.Taken += Part.Taken;
            Totals.Healing += Part.Healing;
            Totals.Shield += Part.Shield;
            Totals.Absorbed += Part.Absorbed;
            Details += FString::Printf(TEXT(" %s HP%.0f/%.0f 피해%.1f 회복%.1f 보호막%.1f 흡수%.1f"), Roles[Slot], Stats->GetHP(), Stats->GetMaxHP(), Part.Dealt, Part.Healing, Part.Shield, Part.Absorbed);
        }
        const TCHAR* Result = Combat->GetCombatResult() == ECombatResult::Victory ? TEXT("승리") : TEXT("패배");
        const FString Key = FString::Printf(TEXT("PartyLinks [%s] [%s]"), *FString::Join(Names, TEXT("+")), Setup.Name);
        Test.AddInfo(FString::Printf(TEXT("%s %s %.2f초 4인 HP %.1f/%.1f 적 HP %.1f 피해 %.1f 피격 %.1f 회복 %.1f 보호막 %.1f 흡수 %.1f 동료흡수 %.1f 분담 %.1f 단검 %.0f회 장갑 %.0f회 연계추가피해 %.2f"),
            *Key, Result, Report.Duration, HP, MaxHP, EnemyHP, Totals.Dealt, Totals.Taken, Totals.Healing, Totals.Shield, Totals.Absorbed,
            Outcome.AllyAbsorbed, Outcome.Shared, Outcome.Twin, Outcome.Guardian, Outcome.Added));
        Test.AddInfo(Key + Details);
        return Totals.Dealt > 0.f && Outcome.AllyAbsorbed <= Totals.Absorbed + 0.01f
            && Outcome.Twin <= 2.f && Outcome.Guardian <= 2.f
            && (Setup.bBlessed || Outcome.Added == 0.f);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPartyLinkBalanceTest, "ProjectA.Balance.PartyLinks", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPartyLinkBalanceTest::RunTest(const FString& Parameters)
{
    using namespace PartyLinkBalance;
    const UPartyDefinitionDataAsset* Party = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    TArray<FRunMonsterDefinition> Monsters;
    if (!TestNotNull(TEXT("직업 목록"), Party) || !TestTrue(TEXT("몬스터 목록"), RunLevelDesign::LoadMonsterCatalog(Monsters))) return false;
    TGuardValue<bool> AutoBattle(GetMutableDefault<UProjectAAutoBattleSettings>()->bEnableAutoBattle, true);
    TGuardValue<float> Intro(GetMutableDefault<UProjectAAutoBattleSettings>()->IntroSeconds, 0.f);
    FSnapshotItemCatalog Catalog;
    const TArray<FSetup> Builds = Setups();
    FOutcome Observed;
    for (const bool bHeavy : {false, true})
    {
        const FName Opponents[] = {bHeavy ? TEXT("Knight") : TEXT("Wolf"), bHeavy ? TEXT("Troll") : TEXT("Orc"), TEXT("GraveArcher")};
        TArray<const FRunMonsterDefinition*> Enemies;
        for (const FName Id : Opponents)
        {
            const auto* Monster = Monsters.FindByPredicate([Id](const FRunMonsterDefinition& Entry) { return Entry.MonsterId == Id && Entry.Weight > 0.f; });
            if (!TestNotNull(Id.ToString(), Monster)) return false;
            Enemies.Add(Monster);
        }
        for (const FSetup& Setup : Builds)
        {
            FOutcome Result;
            if (!TestTrue(FString::Printf(TEXT("%s / %s"), *Opponents[0].ToString(), Setup.Name), Measure(*this, Setup, *Party, Catalog, Enemies, Result))) return false;
            if (!Setup.bGuardian) continue;
            Observed.Twin += Result.Twin;
            Observed.Guardian += Result.Guardian;
            Observed.Added += Result.Added;
        }
    }
    TestTrue(TEXT("실전 중 축복받은 단검이 동료의 보호막으로 발동"), Observed.Twin > 0.f);
    TestTrue(TEXT("실전 중 수호자의 장갑이 동료의 보호막 소진으로 발동"), Observed.Guardian > 0.f);
    TestTrue(TEXT("연계 강화가 실제 추가 피해를 냄"), Observed.Added > 0.f);
    return true;
}

#endif
