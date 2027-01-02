#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Combat/CombatManager.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatStatusSettings.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Controller/PartyPlayerController.h"
#include "DataAsset/CharacterAppearanceCatalog.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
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

namespace ArmorBalance
{
    struct FTrial
    {
        const TCHAR* Group;
        TArray<FName> Gear;
        bool bSweep = false;
    };

    struct FOutcome
    {
        float Physical = 0.f;
        float Magic = 0.f;
        float IncomingMagic = 0.f;
        float PeakPhysical = 0.f;
        float PeakMagic = 0.f;
        float AfterAbsorb = 0.f;
        float Absorbed = 0.f;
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

    bool Measure(const FProfessionDefinition& Profession, const FPartySnapshotMember& Member, const FSnapshotResolvedBuild& Build,
        const FRunMonsterDefinition& Monster, int32 Armor, const FString& Key, FAutomationTestBase& Test, FOutcome& Out)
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
        AUnitBase* Hero = SpawnUnit(Grid, Profession.CombatClass.Get(), {1, 0}, ETeam::Player);
        const FPartySnapshotStats& Stats = Build.Stats;
        if (!Hero || !Hero->CharacterAppearance
            || !Hero->CharacterAppearance->SetAppearance(Profession.AppearanceCatalog, Member.Appearance)
            || !Hero->ConfigureProfession(Stats.MaxHP, Stats.MaxMP, Build.Skills, Stats.Speed, Stats.Strength, Stats.Intelligence)
            || !Hero->CharacterEquipment || !Hero->CharacterEquipment->SetEquipment(Build.bHasLoadout, Build.Visuals)
            || !Hero->SetCurrentMP(0)) return false;

        TArray<TObjectPtr<USkillDefinitionDataAsset>> EnemySkills;
        FText Error;
        if (!Monster.ResolveSkills(EnemySkills, Error)) return Test.TestTrue(Error.ToString(), false);
        AUnitBase* Enemy = SpawnUnit(Grid, Monster.UnitClass.TryLoadClass<AUnitBase>(), {1, 3}, ETeam::Enemy);
        if (!Enemy || !Enemy->ConfigureProfession(Monster.MaxHP, Monster.MaxMP, EnemySkills, Monster.Speed, Monster.Strength, Monster.Intelligence)
            || !Enemy->SetCurrentMP(Monster.MaxMP)) return false;
        // Only natural armor changes between the three runs of a given weapon matchup.
        // 같은 무기와 적의 세 전투에서는 타고난 방어도만 바꿉니다.
        Enemy->NaturalArmor = Armor;
        TArray<AUnitBase*> Units{Hero, Enemy};
        Combat->RegisterUnits(Units);
        Combat->StartCombat_Internal();
        ACombatRoundCoordinator* Round = Combat->GetRoundCoordinator();
        if (!Round || !Round->IsAutoBattle()) return false;
        Hero->SetActorLocation(FVector(300, 0, 100));
        Enemy->SetActorLocation(FVector(300, 600, 100));
        const int32 HeroIndex = Round->GetView().Units.IndexOfByPredicate([Hero](const FCombatRoundUnitView& Entry) { return Entry.Unit == Hero; });
        if (HeroIndex == INDEX_NONE) return false;
        World->InitializeActorsForPlay(FURL(), false);
        for (AUnitBase* Unit : Units)
        {
            if (!Unit->GetMesh()->GetAnimInstance()) return false;
            Unit->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        }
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
        }
        const FCombatReport& Report = Round->GetCombatReport();
        if (Combat->GetCombatResult() == ECombatResult::None
            || Round->GetView().Phase != ECombatRoundPhase::Finished
            || Report.UnitTotals.Num() != Units.Num()) return false;
        if (Report.TotalEvents != Report.Events.Num() || Report.Duration <= 0.f) return false;
        const FCombatReportTotals& Totals = Report.UnitTotals[HeroIndex];
        Out.Absorbed = Totals.Absorbed;
        int32 DirectHits = 0;
        float IncomingPhysical = 0.f;
        float Status = 0.f;
        float Exhaustion = 0.f;
        bool bAfterShield = false;
        // Keep status and fatigue separate. The next magic hit after absorption includes its normal base damage.
        // 상태 피해와 탈진은 구분하고 보호막 흡수 직후 첫 마법 직격은 기본 피해까지 포함해 기록합니다.
        for (const FCombatReportEvent& Event : Report.Events)
        {
            if (!Report.Lines.IsValidIndex(Event.Line)) return false;
            const FCombatReportLine& Line = Report.Lines[Event.Line];
            if (Line.Kind != ECombatReportKind::Damage) continue;
            const bool bDealt = Line.Source == HeroIndex;
            if (Line.Target == HeroIndex && Event.Absorbed > 0.f) bAfterShield = true;
            if (Line.Origin == ECombatReportOrigin::Environment && Line.Target == HeroIndex) Exhaustion += Event.Amount;
            if (Line.Origin == ECombatReportOrigin::Status && bDealt) Status += Event.Amount;
            if (Line.Origin != ECombatReportOrigin::Skill && Line.Origin != ECombatReportOrigin::BasicAttack) continue;
            const FCombatRoundSkill* Skill = Round->FindSkill(Line.OriginId, bDealt ? Hero->UnitIndex : Enemy->UnitIndex);
            if (!Skill || Line.Source == Line.Target) continue;
            const bool bMagic = Skill->EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic);
            const bool bPhysical = CombatSkillExecution::IsPhysical(Skill->EffectTags);
            if (!bDealt)
            {
                if (bPhysical) IncomingPhysical += Event.Amount;
                if (bMagic) Out.IncomingMagic += Event.Amount;
                continue;
            }
            ++DirectHits;
            if (bPhysical)
            {
                Out.Physical += Event.Amount;
                Out.PeakPhysical = FMath::Max(Out.PeakPhysical, Event.Amount);
            }
            if (bMagic)
            {
                Out.Magic += Event.Amount;
                Out.PeakMagic = FMath::Max(Out.PeakMagic, Event.Amount);
                if (bAfterShield && Out.AfterAbsorb == 0.f) Out.AfterAbsorb = Event.Amount;
                bAfterShield = false;
            }
        }
        const TCHAR* Result = Combat->GetCombatResult() == ECombatResult::Victory ? TEXT("승리") : TEXT("패배");
        Test.AddInfo(FString::Printf(TEXT("ArmorBalance %s %s %.2f초 HP %.1f/%.1f 적HP %.1f 총피해 %.2f 직격 %d회 일반 %.2f 마법 %.2f 최대일반 %.2f 최대마법 %.2f 상태 %.2f ")
            TEXT("받은피해 %.2f 일반피격 %.2f 마법피격 %.2f 탈진 %.2f 회복 %.2f 보호막 %.2f 흡수 %.2f 흡수후첫마법 %.2f"),
            *Key, Result, Report.Duration, Hero->GetAttributeSet()->GetHP(), Hero->GetAttributeSet()->GetMaxHP(), Enemy->GetAttributeSet()->GetHP(),
            Totals.Dealt, DirectHits, Out.Physical, Out.Magic, Out.PeakPhysical, Out.PeakMagic, Status,
            Totals.Taken, IncomingPhysical, Out.IncomingMagic, Exhaustion, Totals.Healing, Totals.Shield, Totals.Absorbed, Out.AfterAbsorb));
        return FMath::IsFinite(Totals.Dealt) && FMath::IsFinite(Totals.Taken)
            && Totals.Absorbed >= 0.f && Totals.Taken >= 0.f;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArmorBalanceTest, "ProjectA.Balance.Armor", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FArmorBalanceTest::RunTest(const FString& Parameters)
{
    using namespace ArmorBalance;
    const UPartyDefinitionDataAsset* Party = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    FText Error;
    FProfessionDefinition Profession;
    TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
    TArray<FRunMonsterDefinition> Monsters;
    FPartySnapshotMember Member;
    Member.ClassId = TEXT("Mage");
    if (!Party || !Party->ResolveProfession(Member.ClassId, Profession, Error)
        || !Party->ResolveStartingSkills(Member.ClassId, Skills, Error)
        || !RunLevelDesign::LoadMonsterCatalog(Monsters)) return TestTrue(TEXT("마법사와 몬스터 목록 ") + Error.ToString(), false);
    // Use a balanced training profile so a profession's starting stat bias does not decide the weapon comparison.
    // 직업 기본 능력치에 따른 무기 편향을 줄이기 위해 같은 훈련용 능력치를 적용합니다.
    Member.Stats.MaxHP = Member.Stats.CurrentHP = 150.f;
    Member.Stats.Speed = Member.Stats.Strength = Member.Stats.Intelligence = 10.f;
    if (Profession.AppearanceCatalog) Member.Appearance.BodyId = Profession.AppearanceCatalog->DefaultBodyId;
    TGuardValue<bool> AutoBattle(GetMutableDefault<UProjectAAutoBattleSettings>()->bEnableAutoBattle, true);
    TGuardValue<float> Intro(GetMutableDefault<UProjectAAutoBattleSettings>()->IntroSeconds, 0.f);
    FSnapshotItemCatalog Catalog;
    // The robe reuses the mask trial as its control so both loadouts have the same starting barrier.
    // 법의는 가면 단독 시험을 대조군으로 삼아 시작 보호막을 맞춥니다.
    const TArray<FTrial> Trials =
    {
        {TEXT("초록"), {"Common_Sword_Point"}, true},
        {TEXT("초록"), {"Common_Staff_Ward"}, true},
        {TEXT("파랑"), {"Weapon_Sword_Blue"}, true},
        {TEXT("파랑"), {"Weapon_Staff_Blue_Fire"}, true},
        {TEXT("보라"), {"Common_Sword_Fault"}, true},
        {TEXT("보라"), {"Common_Staff_Rime"}, true},
        {TEXT("주황"), {"Common_Sword_Dawn"}, true},
        {TEXT("주황"), {"Weapon_Staff_Orange"}, true},
        {TEXT("방패 기준"), {"Weapon_Sword_White"}},
        {TEXT("안감 댄 방패"), {"Weapon_Sword_White", "Common_Shield_Ward"}},
        {TEXT("쌍둥이 석상 방패"), {"Weapon_Sword_White", "Local_KnightFortress"}},
        {TEXT("지팡이 기준"), {"Weapon_Staff_White"}},
        {TEXT("성가를 끊는 가면"), {"Weapon_Staff_White", "Armor_Head_Green_PriestHunter"}},
        {TEXT("심문관의 은관"), {"Weapon_Staff_White", "Armor_Head_Purple_Sage"}},
        {TEXT("자수정 장막"), {"Weapon_Staff_White", "Local_Crystal"}},
        {TEXT("유리비단 법의"), {"Weapon_Staff_White", "Armor_Head_Green_PriestHunter", "Common_Body_Silk"}}
    };
    int32 Completed = 0;
    bool bMelee = false;
    bool bSpell = false;
    bool bLichSpell = false;
    bool bRobe = false;
    for (const FName Id : {FName(TEXT("GraveArcher")), FName(TEXT("Lich"))})
    {
        const FRunMonsterDefinition* Monster = Monsters.FindByPredicate([Id](const FRunMonsterDefinition& Entry) { return Entry.MonsterId == Id && Entry.Weight > 0.f; });
        if (!TestNotNull(Id.ToString(), Monster)) return false;
        for (const FTrial& Trial : Trials)
        {
            Member.EquipmentIds = Trial.Gear;
            FSnapshotResolvedBuild Build;
            if (!SnapshotLoadout::Resolve(Member, Skills, Build, Error, &Catalog)) return TestTrue(Error.ToString(), false);
            TSet<FGameplayTag> Slots;
            for (const FRunEquipmentVisual& Visual : Build.Visuals) Slots.Add(Visual.SlotTag);
            if (!TestEqual(FString(Trial.Group) + TEXT(" 지정 장비 착용"), Slots.Num(), Trial.Gear.Num())) return false;
            for (const int32 Armor : {0, 18, 60})
            {
                if (!Trial.bSweep && Armor != 18) continue;
                FOutcome Outcome;
                const FString Key = FString::Printf(TEXT("[%s] [%s] [%s] 방어도%d"), Trial.Group, *Trial.Gear[0].ToString(), *Id.ToString(), Armor);
                if (!TestTrue(Key, Measure(Profession, Member, Build, *Monster, Armor, Key, *this, Outcome))) return false;
                ++Completed;
                bMelee |= Trial.bSweep && Outcome.Physical > 0.f;
                bSpell |= Trial.bSweep && Outcome.Magic > 0.f;
                bLichSpell |= Id == TEXT("Lich") && Outcome.IncomingMagic > 0.f;
                if (Trial.Gear.Contains(FName(TEXT("Common_Body_Silk"))) && Outcome.Absorbed > 0.f) bRobe |= Outcome.AfterAbsorb > 0.f;
            }
        }
    }
    TestEqual(TEXT("동급 무기 48전과 장비 16전"), Completed, 64);
    TestTrue(TEXT("일반 직격 실측"), bMelee);
    TestTrue(TEXT("마법 직격 실측"), bSpell);
    TestTrue(TEXT("리치의 마법 피격 실측"), bLichSpell);
    TestTrue(TEXT("유리비단 법의의 보호막 흡수 후 마법 적중"), bRobe);
    return !HasAnyErrors();
}

#endif
