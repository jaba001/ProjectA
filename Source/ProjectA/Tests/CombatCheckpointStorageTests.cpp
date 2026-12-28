#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Combat/Checkpoint/CombatCheckpointLibrary.h"
#include "DataAsset/OpponentSnapshotCatalogDataAsset.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunContentMigration.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Tests/RunRewardTestHelpers.h"
#include "Game/Snapshot/PartySnapshotSaveGame.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Unit/EnemyUnit.h"
#include "Unit/PlayerUnit.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include <limits>

namespace
{
    struct FCheckpointStorageFixture
    {
        TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>()};
        TStrongObjectPtr<URunStateSubsystem> Run{NewObject<URunStateSubsystem>(Instance.Get())};
        FString Slot = TEXT("T14_CombatCheckpoint_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        FProfessionDefinition Profession;
        TArray<TObjectPtr<USkillDefinitionDataAsset>> MemberSkills;

        FCheckpointStorageFixture()
        {
            Run->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
            Run->EnableCheckpointSaving(Slot);
        }

        ~FCheckpointStorageFixture()
        {
            FRunCheckpointStorage::ClearFailuresForTesting();
            UGameplayStatics::DeleteGameInSlot(Slot, 0);
        }

        bool Initialize(FText& OutError)
        {
            FRunPartyMember Member;
            Member.SlotIndex = 0;
            Member.CharacterName = FText::FromString(TEXT("Checkpoint Archer"));
            Member.ClassId = TEXT("Archer");
            Member.bCreated = true;
            return Run->PartyDefinition && Run->PartyDefinition->ResolveProfession(Member.ClassId, Profession) && Run->InitializeRun({ Member }, OutError) && Run->PartyDefinition->ResolveMemberSkills(Run->GetPartyMembers()[0], MemberSkills, OutError) && !MemberSkills.IsEmpty() && Run->GetSaveError().IsEmpty() && Run->BeginEncounter(TEXT("Combat_01")) && Run->MarkCombatStarted();
        }

        FCombatCheckpointData MakeCheckpoint() const
        {
            FCombatCheckpointData Checkpoint;
            Checkpoint.AttemptId = FGuid::NewGuid();
            Checkpoint.Revision = 1;
            Checkpoint.Identity = Run->GetRunIdentity();
            Checkpoint.NodeId = Run->GetCurrentNodeId();
            Checkpoint.EncounterId = Run->GetCurrentEncounterId();
            Checkpoint.CompletedTurnSerial = 7;
            Checkpoint.NextTurnIndex = 1;
            FCombatCheckpointUnit& Player = Checkpoint.Units.AddDefaulted_GetRef();
            Player.UnitId = FGuid::NewGuid();
            Player.CharacterId = Run->GetPartyMembers()[0].CharacterId;
            Player.OwnerAccountId = Run->GetPartyMembers()[0].OwnerAccountId;
            Player.PartySlot = 0;
            Player.UnitClass = FSoftObjectPath(Profession.CombatClass.Get());
            Player.CharacterName = Run->GetPartyMembers()[0].CharacterName;
            Player.HP = 73.0f;
            Player.MaxHP = FMath::Max(100.0f, Profession.MaxHP);
            Player.Speed = 21.25f;
            Player.MaxMP = Profession.MaxMP;
            Player.MP = 0;
            Player.HealingItemCount = 1;
            Player.HealingItemAmount = 35.0f;
            Player.GridCoord = FIntPoint(2, 1);
            Player.Transform = FTransform(FRotator(0.0f, 90.0f, 0.0f), FVector(-400.0f, 200.0f, 98.15f));
            for (USkillDefinitionDataAsset* Skill : MemberSkills)
            {
                Player.Skills.Add(FSoftObjectPath(Skill));
            }
            Player.DefaultAttackAbility = FSoftObjectPath(MemberSkills[0]->AbilityClass.Get());
            FCombatCheckpointUnit Enemy = Player;
            Enemy.UnitId = FGuid::NewGuid();
            Enemy.CharacterId.Invalidate();
            Enemy.OwnerAccountId = FRunAccountId();
            Enemy.PartySlot = INDEX_NONE;
            Enemy.Team = ETeam::Enemy;
            Enemy.UnitClass = FSoftObjectPath(AEnemyUnit::StaticClass());
            Enemy.CharacterName = FText::FromString(TEXT("Checkpoint Enemy"));
            Enemy.HP = 42.0f;
            Enemy.Speed = 5.25f;
            Enemy.GridCoord = FIntPoint(1, 2);
            Enemy.Transform = FTransform(FRotator(0.0f, -90.0f, 0.0f), FVector(-200.0f, 400.0f, 98.15f));
            Enemy.HealingItemCount = 0;
            Checkpoint.Units.Add(Enemy);
            return Checkpoint;
        }

        FCombatCheckpointData MakeRoundCheckpoint() const
        {
            FCombatCheckpointData Checkpoint = MakeCheckpoint();
            Checkpoint.SchemaVersion = UCombatCheckpointLibrary::CurrentSchemaVersion;
            Checkpoint.RoundNumber = 2;
            Checkpoint.PlanRevision = 7;
            Checkpoint.CompletedTurnSerial = 0;
            Checkpoint.NextTurnIndex = 0;
            for (int32 Index = 0; Index < Checkpoint.Units.Num(); ++Index)
            {
                FCombatCheckpointUnit& Unit = Checkpoint.Units[Index];
                Unit.RoundUnitId = Index + 1;
                Unit.MP = Unit.MaxMP;
                FCombatCheckpointRoundPlan& Plan = Checkpoint.RoundPlans.AddDefaulted_GetRef();
                Plan.UnitId = Unit.RoundUnitId;
                Plan.Command.UnitId = Unit.RoundUnitId;
                Plan.bReady = Index != 0;
                if (Unit.Team == ETeam::Player)
                {
                    FCombatRoundSkill Skill;
                    FText Error;
                    if (MemberSkills[0]->ResolveRoundSkill(Skill, Error)) Plan.Command.SkillId = Skill.SkillId;
                    Plan.Command.TargetUnitId = 2;
                }
            }
            return Checkpoint;
        }

        // Install an old serialized payload directly; production code must never publish it again.
        // 이전 직렬화 본문을 직접 준비하며 제품 코드는 이 형식을 다시 저장하면 안 됩니다.
        bool WriteRetiredCombat(const FCombatCheckpointData& Checkpoint, FText& OutError) const
        {
            TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0)));
            if (!Save) return false;
            Save->Version = 3;
            Save->Phase = ERunPhase::Combat;
            Save->Identity = Checkpoint.Identity;
            Save->CurrentNode = Checkpoint.NodeId;
            Save->CurrentEncounter = Checkpoint.EncounterId;
            Save->CombatCheckpoint = Checkpoint;
            for (FRunPartyMember& Member : Save->Party)
            {
                const FCombatCheckpointUnit* Unit = Checkpoint.Units.FindByPredicate([&Member](const FCombatCheckpointUnit& Entry) { return Entry.Team == ETeam::Player && Entry.PartySlot == Member.SlotIndex; });
                if (!Unit) return false;
                Member.CurrentHP = Unit->HP;
            }
            return FRunCheckpointStorage::Save(Save.Get(), Slot, OutError);
        }

        TArray<uint8> ReadBytes() const
        {
            TArray<uint8> Bytes;
            FFileHelper::LoadFileToArray(Bytes, *(FPaths::ProjectSavedDir() / TEXT("SaveGames") / (Slot + TEXT(".sav"))));
            return Bytes;
        }
    };

    bool SameCheckpoint(const FCombatCheckpointData& Left, const FCombatCheckpointData& Right)
    {
        return FCombatCheckpointData::StaticStruct()->CompareScriptStruct(&Left, &Right, 0);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatCheckpointValueTest, "ProjectA.Checkpoint.ValueValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCombatCheckpointValueTest::RunTest(const FString& Parameters)
{
    FCheckpointStorageFixture Fixture;
    FText Error;
    if (!TestTrue(TEXT("Real profession fixture initializes"), Fixture.Initialize(Error)))
    {
        return false;
    }
    FCombatCheckpointData Pack = Fixture.MakeRoundCheckpoint();
    Pack.bWorldPveEnemies = true;
    Pack.Units[1].bHasTile = false;
    Pack.Units[1].GridCoord = FIntPoint::ZeroValue;
    for (int32 Index = 1; Index < CombatRoundRules::MaxPveEnemies; ++Index)
    {
        FCombatCheckpointUnit Enemy = Pack.Units[1];
        Enemy.UnitId = FGuid::NewGuid();
        Enemy.RoundUnitId = Index + 2;
        Enemy.Transform.SetLocation(FVector(50.0 + Index * 123.5, 785.0, 95.0));
        Pack.Units.Add(Enemy);
        FCombatCheckpointRoundPlan Plan = Pack.RoundPlans[1];
        Plan.UnitId = Enemy.RoundUnitId;
        Plan.Command.UnitId = Enemy.RoundUnitId;
        Pack.RoundPlans.Add(Plan);
    }
    const auto IsValidPack = [&]() { return UCombatCheckpointLibrary::Validate(Pack, Fixture.Run->GetPartyMembers(), Error); };
    TestTrue(TEXT("시작 칸 없이 최대 규모의 PvE 무리를 저장 가능"), IsValidPack());
    Pack.bHasOpponentSnapshot = true;
    TestFalse(TEXT("스냅샷은 무리 배치를 사용할 수 없음"), IsValidPack());
    Pack.bHasOpponentSnapshot = false;
    Pack.Units[0].bHasTile = false;
    TestFalse(TEXT("아군은 PvE에서도 시작 배치가 필요함"), IsValidPack());
    Pack.Units[0].bHasTile = true;
    Pack.Units[1].bHasTile = true;
    TestFalse(TEXT("자유 배치된 적은 시작 칸을 점유할 수 없음"), IsValidPack());
    const FCombatCheckpointData Valid = Fixture.MakeCheckpoint();
    TestTrue(TEXT("Actor-free boundary validates against original ownership"), UCombatCheckpointLibrary::Validate(Valid, Fixture.Run->GetPartyMembers(), Error));
    FCombatCheckpointData WithDeadUnit = Valid;
    FCombatCheckpointUnit Dead = Valid.Units[1];
    Dead.UnitId = FGuid::NewGuid();
    Dead.HP = 0.0f;
    Dead.bDead = true;
    Dead.bHasTile = false;
    WithDeadUnit.Units.Add(Dead);
    TestTrue(TEXT("A dead unit remains in turn order without occupying a tile"), UCombatCheckpointLibrary::Validate(WithDeadUnit, Fixture.Run->GetPartyMembers(), Error));
    FCombatCheckpointData Invalid = Valid;
    const auto Reject = [this, &Fixture, &Valid, &Invalid, &Error](const TCHAR* Label)
    {
        TestFalse(Label, UCombatCheckpointLibrary::Validate(Invalid, Fixture.Run->GetPartyMembers(), Error));
        TestFalse(FString(Label) + TEXT(" reports why"), Error.IsEmpty());
        Invalid = Valid;
    };
    Invalid.SchemaVersion = UCombatCheckpointLibrary::CurrentSchemaVersion + 1;
    Reject(TEXT("Unknown checkpoint schema is rejected"));
    Invalid.ContentVersion = 2;
    Reject(TEXT("Unknown content version is rejected"));
    Invalid.Revision = 0;
    Reject(TEXT("Uncommitted data is rejected"));
    Invalid.Identity.HostEpoch = 0;
    Reject(TEXT("Missing Host epoch is rejected"));
    Invalid.Units[0].OwnerAccountId.Subject += TEXT("_replacement");
    Reject(TEXT("A replacement owner is rejected"));
    Invalid.Units[0].CharacterId = FGuid::NewGuid();
    Reject(TEXT("A replacement character is rejected"));
    Invalid.Units[1].UnitId = Invalid.Units[0].UnitId;
    Reject(TEXT("Duplicate persistent unit IDs are rejected"));
    Invalid.Units[1].GridCoord = Invalid.Units[0].GridCoord;
    Reject(TEXT("Conflicting tile occupancy is rejected"));
    Invalid.Units[0].UnitClass = FSoftObjectPath(AEnemyUnit::StaticClass());
    Reject(TEXT("Wrong team class is rejected"));
    Invalid.Units[0].UnitClass = FSoftObjectPath(TEXT("/Temp/Injected.Injected_C"));
    Reject(TEXT("Non-content object paths are rejected before load"));
    Invalid.Units[0].MP = Invalid.Units[0].MaxMP + 1;
    Reject(TEXT("MP above its maximum is rejected"));
    Invalid.Units[0].HP = -1.0f;
    Reject(TEXT("Uninitialized or negative battle HP is rejected"));
    for (float InvalidSpeed : {-1.0f, 1000001.0f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()})
    {
        Invalid.Units[0].Speed = InvalidSpeed;
        Reject(TEXT("Invalid checkpoint speed is rejected before restoration"));
    }
    Invalid.Units[0].bDead = true;
    Reject(TEXT("Death must agree with zero HP"));
    const FSoftObjectPath DuplicateSkill = Invalid.Units[0].Skills[0];
    Invalid.Units[0].Skills.Add(DuplicateSkill);
    Reject(TEXT("Duplicate equipped skills are rejected"));
    Invalid.Units[0].DefaultAttackAbility.Reset();
    Reject(TEXT("Missing default ability is rejected"));
    Invalid.Units[1].HP = 0.0f;
    Invalid.Units[1].bDead = true;
    Invalid.Units[1].bHasTile = false;
    Reject(TEXT("Terminal combat and a dead next turn are rejected"));
    Invalid.OpponentSnapshot.SnapshotId = TEXT("UnmarkedSnapshot");
    Reject(TEXT("Unmarked opponent metadata is rejected"));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatCheckpointUnlimitedSkillsTest, "ProjectA.Checkpoint.UnlimitedOrderedSkills", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCombatCheckpointUnlimitedSkillsTest::RunTest(const FString& Parameters)
{
    FCheckpointStorageFixture Fixture;
    FText Error;
    if (!TestTrue(TEXT("The unlimited-skill checkpoint fixture initializes"), Fixture.Initialize(Error))) return false;
    FCombatCheckpointData Checkpoint = Fixture.MakeRoundCheckpoint();
    const FString PackageName = TEXT("/Game/User_JeHoon/Validation/T12/UnlimitedSkillTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    TStrongObjectPtr<UPackage> SkillPackage(CreatePackage(*PackageName));
    SkillPackage->SetFlags(RF_Transient);
    TArray<TStrongObjectPtr<USkillDefinitionDataAsset>> Skills;
    for (int32 Index = 0; Index < 6; ++Index)
    {
        USkillDefinitionDataAsset* Skill = NewObject<USkillDefinitionDataAsset>(SkillPackage.Get(), FName(*FString::Printf(TEXT("Skill_%d"), Index)), RF_Transient);
        Skill->bUseRoundDefinition = true;
        Skills.Emplace(Skill);
        Checkpoint.Units[0].Skills.Add(FSoftObjectPath(Skill));
    }
    if (!TestTrue(TEXT("A round checkpoint accepts every unique skill beyond the former five-skill cap"), UCombatCheckpointLibrary::Validate(Checkpoint, Fixture.Run->GetPartyMembers(), Error))) return false;
    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    Save->CombatCheckpoint = Checkpoint;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("The expanded checkpoint serializes through Unreal SaveGame"), UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Restored(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!TestNotNull(TEXT("The expanded checkpoint deserializes through Unreal SaveGame"), Restored.Get())) return false;
    TestTrue(TEXT("Every ordered skill and checkpoint field survives serialization"), SameCheckpoint(Restored->CombatCheckpoint, Checkpoint));
    TestTrue(TEXT("The restored expanded loadout remains valid"), UCombatCheckpointLibrary::Validate(Restored->CombatCheckpoint, Fixture.Run->GetPartyMembers(), Error));
    const FSoftObjectPath DuplicateSkill = Checkpoint.Units[0].Skills[0];
    Checkpoint.Units[0].Skills.Add(DuplicateSkill);
    TestFalse(TEXT("An expanded checkpoint still rejects duplicate skill paths"), UCombatCheckpointLibrary::Validate(Checkpoint, Fixture.Run->GetPartyMembers(), Error));
    Checkpoint.Units[0].Skills.Last() = FSoftObjectPath(TEXT("/Game/User_JeHoon/Validation/T12/MissingSkill.MissingSkill"));
    TestFalse(TEXT("An expanded checkpoint still rejects missing skill assets"), UCombatCheckpointLibrary::Validate(Checkpoint, Fixture.Run->GetPartyMembers(), Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnapshotEquipmentRestoreTest, "ProjectA.Checkpoint.SnapshotEquipment", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnapshotEquipmentRestoreTest::RunTest(const FString& Parameters)
{
    FCheckpointStorageFixture Fixture;
    FText Error;
    if (!TestTrue(TEXT("전투 저장 준비"), Fixture.Initialize(Error))) return false;
    FCombatCheckpointData Checkpoint = Fixture.MakeRoundCheckpoint();
    Checkpoint.bHasOpponentSnapshot = true;
    Checkpoint.OpponentCatalog = FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Snapshots/DA_OpponentSnapshotCatalog.DA_OpponentSnapshotCatalog"));
    const auto* Catalog = Cast<UOpponentSnapshotCatalogDataAsset>(Checkpoint.OpponentCatalog.TryLoad());
    if (!TestNotNull(TEXT("상대 목록"), Catalog)) return false;
    Checkpoint.OpponentSnapshot.SnapshotId = TEXT("EquippedOpponent");
    Checkpoint.OpponentSnapshot.ContentVersion = Catalog->ContentVersion;
    FPartySnapshotMember& Opponent = Checkpoint.OpponentSnapshot.Members.AddDefaulted_GetRef();
    Opponent.MemberId = TEXT("Opponent_01");
    Opponent.ClassId = TEXT("Archer");
    Opponent.CharacterName = TEXT("상대 궁수");
    Opponent.SkillIds.Add(TEXT("DefaultAttack"));
    Opponent.SkillPriority.Mode = ERunSkillMode::Priority;
    Opponent.SkillPriority.Order = {TEXT("Skill.Active.Shot"), TEXT("Skill.Active.Barrage")};
    Opponent.EquipmentIds = {TEXT("Weapon_Bow_White"), TEXT("Quiver_White"), TEXT("Armor_Chest_White"), TEXT("Armor_Hands_Blue_AgiHP")};
    FSnapshotResolvedBuild Build;
    if (!TestTrue(TEXT("신규 전투 장비 해석"), Catalog->ResolveBuild(Opponent, Build, Error))) return false;
    FCombatCheckpointUnit& Enemy = Checkpoint.Units[1];
    Enemy.SkillPriority = Opponent.SkillPriority;
    Enemy.UnitClass = FSoftObjectPath(Catalog->EnemyClasses.FindRef(Opponent.ClassId).Get());
    Enemy.CharacterName = FText::FromString(Opponent.CharacterName);
    Enemy.MaxHP = Build.Stats.MaxHP;
    Enemy.Speed = Build.Stats.Speed;
    Enemy.MaxMP = Enemy.MP = Build.Stats.MaxMP;
    Enemy.Skills.Reset();
    for (const USkillDefinitionDataAsset* Skill : Build.Skills) Enemy.Skills.Add(FSoftObjectPath(Skill));
    Enemy.DefaultAttackAbility = FSoftObjectPath(Build.Skills[0]->AbilityClass.Get());
    TMap<int32, TArray<FRunEquipmentVisual>> Restored;
    if (!UCombatCheckpointLibrary::Validate(Checkpoint, Fixture.Run->GetPartyMembers(), Error, nullptr, &Restored))
    {
        AddError(Error.ToString());
        return false;
    }
    const TArray<FRunEquipmentVisual>* Worn = Restored.Find(Enemy.RoundUnitId);
    if (!TestTrue(TEXT("행동 예약이 없어도 상대의 모든 장비를 복구한다"), Worn && Worn->Num() == Build.Visuals.Num())) return false;
    for (int32 Index = 0; Index < Worn->Num(); ++Index)
    {
        TestTrue(TEXT("장비 외형과 태그, 탄약이 새 전투와 일치한다"), FRunEquipmentVisual::StaticStruct()->CompareScriptStruct(&(*Worn)[Index], &Build.Visuals[Index], 0));
    }
    TestTrue(TEXT("화살통의 탄약이 남는다"), Worn->ContainsByPredicate([](const FRunEquipmentVisual& Part) { return Part.AmmoCapacity > 0; }));
    Enemy.SkillPriority.Order.Swap(0, 1);
    TestFalse(TEXT("상대의 스킬 순서가 출발 시점과 다르면 복구 거절"), UCombatCheckpointLibrary::Validate(Checkpoint, Fixture.Run->GetPartyMembers(), Error));
    Enemy.SkillPriority = Opponent.SkillPriority;
    Checkpoint.Units[0].SkillPriority = Opponent.SkillPriority;
    TestFalse(TEXT("아군의 스킬 순서가 저장된 파티와 다르면 복구 거절"), UCombatCheckpointLibrary::Validate(Checkpoint, Fixture.Run->GetPartyMembers(), Error));
    Checkpoint.Units[0].SkillPriority = Fixture.Run->GetPartyMembers()[0].SkillPriority;
    ++Enemy.MaxHP;
    TestFalse(TEXT("고정된 상대와 달라진 저장을 거부한다"), UCombatCheckpointLibrary::Validate(Checkpoint, Fixture.Run->GetPartyMembers(), Error, nullptr, &Restored));
    TestTrue(TEXT("검증 실패 시 복구할 장비를 남기지 않는다"), Restored.IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatCheckpointRoundTripTest, "ProjectA.Checkpoint.RetiredCombatReadRejection", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCombatCheckpointRoundTripTest::RunTest(const FString& Parameters)
{
    FCheckpointStorageFixture Fixture;
    FText Error;
    if (!TestTrue(TEXT("Fixture initializes"), Fixture.Initialize(Error)))
    {
        return false;
    }
    FCombatCheckpointData Checkpoint = Fixture.MakeCheckpoint();
    TStrongObjectPtr<UOpponentSnapshotCatalogDataAsset> OpponentCatalog(LoadObject<UOpponentSnapshotCatalogDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Snapshots/DA_OpponentSnapshotCatalog.DA_OpponentSnapshotCatalog")));
    if (!TestTrue(TEXT("Frozen opponent uses real catalog content"), OpponentCatalog.IsValid() && !OpponentCatalog->EnemyClasses.IsEmpty() && !OpponentCatalog->Skills.IsEmpty()))
    {
        return false;
    }
    const auto ClassEntry = OpponentCatalog->EnemyClasses.CreateConstIterator();
    const auto SkillEntry = OpponentCatalog->Skills.CreateConstIterator();
    USkillDefinitionDataAsset* Skill = SkillEntry.Value();
    Checkpoint.bHasOpponentSnapshot = true;
    Checkpoint.OpponentCatalog = FSoftObjectPath(OpponentCatalog.Get());
    Checkpoint.OpponentSnapshot.SnapshotId = TEXT("FrozenOpponent");
    Checkpoint.OpponentSnapshot.ContentVersion = OpponentCatalog->ContentVersion;
    FPartySnapshotMember& Opponent = Checkpoint.OpponentSnapshot.Members.AddDefaulted_GetRef();
    Opponent.MemberId = TEXT("Enemy_01");
    Opponent.ClassId = ClassEntry.Key();
    Opponent.CharacterName = TEXT("Frozen Enemy");
    Opponent.SkillIds.Add(SkillEntry.Key());
    FCombatCheckpointUnit& Enemy = Checkpoint.Units[1];
    Enemy.UnitClass = FSoftObjectPath(ClassEntry.Value().Get());
    Enemy.CharacterName = FText::FromString(Opponent.CharacterName);
    Enemy.MaxHP = Opponent.Stats.MaxHP;
    Enemy.Speed = Opponent.Stats.Speed;
    Enemy.MaxMP = Opponent.Stats.MaxMP;
    Enemy.Skills = { FSoftObjectPath(Skill) };
    Enemy.DefaultAttackAbility = FSoftObjectPath(Skill->AbilityClass.Get());
    FCombatCheckpointData MismatchedOpponent = Checkpoint;
    MismatchedOpponent.Units[1].MaxHP += 1.0f;
    TestFalse(TEXT("Frozen opponent maximum stats cannot diverge from the Snapshot"), UCombatCheckpointLibrary::Validate(MismatchedOpponent, Fixture.Run->GetPartyMembers(), Error));
    TestFalse(TEXT("Frozen build mismatch explains why"), Error.IsEmpty());
    MismatchedOpponent = Checkpoint;
    MismatchedOpponent.Units[1].Speed += 0.25f;
    TestFalse(TEXT("Frozen opponent speed cannot diverge from its Snapshot"), UCombatCheckpointLibrary::Validate(MismatchedOpponent, Fixture.Run->GetPartyMembers(), Error));
    MismatchedOpponent = Checkpoint;
    MismatchedOpponent.Units[1].MaxMP += 1;
    TestFalse(TEXT("저장된 상대 최대 MP는 스냅샷과 같아야 함"), UCombatCheckpointLibrary::Validate(MismatchedOpponent, Fixture.Run->GetPartyMembers(), Error));
    MismatchedOpponent = Checkpoint;
    const FPartySnapshotMember ExtraOpponent = MismatchedOpponent.OpponentSnapshot.Members[0];
    MismatchedOpponent.OpponentSnapshot.Members.Add(ExtraOpponent);
    TestFalse(TEXT("Frozen opponent count must match saved enemy entries"), UCombatCheckpointLibrary::Validate(MismatchedOpponent, Fixture.Run->GetPartyMembers(), Error));
    TestFalse(TEXT("Frozen opponent count mismatch explains why"), Error.IsEmpty());
    if (!TestTrue(TEXT("Historical v3 bytes are installed without the retired production commit API"), Fixture.WriteRetiredCombat(Checkpoint, Error))) return false;
    const TArray<uint8> BeforeBytes = Fixture.ReadBytes();
    const FRunIdentityData BeforeIdentity = Fixture.Run->GetRunIdentity();
    const FCombatCheckpointData BeforeCheckpoint = Fixture.Run->GetCombatCheckpoint();
    int32 Events = 0;
    Fixture.Run->OnRunStateChanged.AddLambda([&Events]() { ++Events; });
    TStrongObjectPtr<URunSaveGame> Disk(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromSlot(Fixture.Slot, 0)));
    if (!TestTrue(TEXT("Native serialization still reads retired data without executing it"), Disk.IsValid())) return false;
    TestEqual(TEXT("Historical bytes retain version three"), Disk->Version, 3);
    TestTrue(TEXT("Native serialization preserves the frozen opponent and original Host"), SameCheckpoint(Disk->CombatCheckpoint, Checkpoint) && FRunIdentityData::StaticStruct()->CompareScriptStruct(&Disk->Identity, &Checkpoint.Identity, 0));
    TestEqual(TEXT("Checkpoint serialization preserves fractional player speed"), Disk->CombatCheckpoint.Units[0].Speed, 21.25f);
    TestFalse(TEXT("General Continue rejects retired sequential combat"), Fixture.Run->CanContinueSavedRun(Error));
    TestTrue(TEXT("The rejection identifies the retired combat contract"), Error.ToString().Contains(TEXT("순차 턴")));
    TestFalse(TEXT("Standalone Continue rejects the same payload"), Fixture.Run->CanContinueStandaloneSavedRun(Error));
    TestFalse(TEXT("General load cannot execute the old battle"), Fixture.Run->LoadCheckpoint(Error));
    TestFalse(TEXT("Standalone load cannot execute the old battle"), Fixture.Run->LoadStandaloneCheckpoint(Error));
    TestTrue(TEXT("Rejections preserve current identity, phase and checkpoint"), FRunIdentityData::StaticStruct()->CompareScriptStruct(&Fixture.Run->GetRunIdentity(), &BeforeIdentity, 0) && Fixture.Run->GetPhase() == ERunPhase::Combat && SameCheckpoint(Fixture.Run->GetCombatCheckpoint(), BeforeCheckpoint));
    TestEqual(TEXT("Rejections preserve encounter-local runtime HP"), Fixture.Run->GetPartyMembers()[0].CurrentHP, -1.0f);
    TestTrue(TEXT("Rejections never rewrite historical bytes"), Fixture.ReadBytes() == BeforeBytes);
    TestEqual(TEXT("Read and rejection publish no Run events"), Events, 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatCheckpointAtomicTest, "ProjectA.Checkpoint.RetiredCommitPreservesNoncombat", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCombatCheckpointAtomicTest::RunTest(const FString& Parameters)
{
    FCheckpointStorageFixture Fixture;
    FText Error;
    if (!TestTrue(TEXT("Fixture initializes with a durable Map and active unsaved battle"), Fixture.Initialize(Error))) return false;
    const FCombatCheckpointData Candidate = Fixture.MakeCheckpoint();
    const FCombatCheckpointData BeforeCheckpoint = Fixture.Run->GetCombatCheckpoint();
    const FRunIdentityData BeforeIdentity = Fixture.Run->GetRunIdentity();
    const TArray<uint8> BeforeBytes = Fixture.ReadBytes();
    TestFalse(TEXT("A valid sequential checkpoint cannot be published by the retired API"), Fixture.Run->CommitCombatCheckpoint(Candidate, Error));
    TestFalse(TEXT("The retired publication API explains the unsupported contract"), Error.IsEmpty());
    TestFalse(TEXT("Ordinary saving cannot bypass unsupported midcombat persistence"), Fixture.Run->SaveCheckpoint(Error));
    TestTrue(TEXT("Rejected writes preserve identity, current phase and all checkpoint values"), FRunIdentityData::StaticStruct()->CompareScriptStruct(&Fixture.Run->GetRunIdentity(), &BeforeIdentity, 0) && Fixture.Run->GetPhase() == ERunPhase::Combat && SameCheckpoint(Fixture.Run->GetCombatCheckpoint(), BeforeCheckpoint));
    TestTrue(TEXT("Rejected writes preserve the last durable noncombat file"), Fixture.ReadBytes() == BeforeBytes);
    TestEqual(TEXT("Rejected writes preserve current party HP"), Fixture.Run->GetPartyMembers()[0].CurrentHP, -1.0f);
    TStrongObjectPtr<URunSaveGame> Disk(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromSlot(Fixture.Slot, 0)));
    TestTrue(TEXT("The retained file is a v2 Map without a battle payload"), Disk.IsValid() && Disk->Version == 2 && Disk->Phase == ERunPhase::Map && SameCheckpoint(Disk->CombatCheckpoint, FCombatCheckpointData()));
    for (const FString& Slot : { FString(), FString(TEXT("../Outside")), FString(TEXT("C:\\Outside")), FString(TEXT("Account/Subject")), FString(TEXT("name.sav")), FString(TEXT("CON")), FString(TEXT("nul")), FString(TEXT("COM1")), FString(TEXT("LPT9")), FString::ChrN(129, TEXT('a')) })
    {
        TestFalse(TEXT("Unsafe slot names are rejected before file access"), FRunCheckpointStorage::IsSafeSlotName(Slot));
    }
    TestTrue(TEXT("Existing GUID slots remain supported"), FRunCheckpointStorage::IsSafeSlotName(TEXT("T11_Test_00000000-0000-0000-0000-000000000000")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatCheckpointCorruptLoadTest, "ProjectA.Checkpoint.CorruptLoadAndLegacy", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCombatCheckpointCorruptLoadTest::RunTest(const FString& Parameters)
{
    FCheckpointStorageFixture Fixture;
    FText Error;
    if (!TestTrue(TEXT("Fixture initializes"), Fixture.Initialize(Error)))
    {
        return false;
    }
    const FCombatCheckpointData Checkpoint = Fixture.MakeCheckpoint();
    if (!TestTrue(TEXT("Historical boundary fixture is installed"), Fixture.WriteRetiredCombat(Checkpoint, Error)))
    {
        return false;
    }
    TStrongObjectPtr<URunSaveGame> Disk(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromSlot(Fixture.Slot, 0)));
    if (!TestTrue(TEXT("Fixture disk record is readable"), Disk.IsValid()))
    {
        return false;
    }
    int32 Events = 0;
    Fixture.Run->OnRunStateChanged.AddLambda([&Events]() { ++Events; });
    const auto RejectLoad = [this, &Fixture, &Disk, &Checkpoint, &Error, &Events](const TCHAR* Label)
    {
        TestTrue(TEXT("Write deliberately damaged semantic fixture"), UGameplayStatics::SaveGameToSlot(Disk.Get(), Fixture.Slot, 0));
        TestFalse(Label, Fixture.Run->CanContinueSavedRun(Error));
        TestFalse(Label, Fixture.Run->LoadCheckpoint(Error));
        TestFalse(TEXT("Rejected load explains the error"), Error.IsEmpty());
        TestTrue(TEXT("Rejected load preserves the current battle"), SameCheckpoint(Fixture.Run->GetCombatCheckpoint(), FCombatCheckpointData()));
        TestTrue(TEXT("Rejected load preserves combat phase"), Fixture.Run->GetPhase() == ERunPhase::Combat);
        TestTrue(TEXT("Rejected load preserves original Run identity"), FRunIdentityData::StaticStruct()->CompareScriptStruct(&Fixture.Run->GetRunIdentity(), &Checkpoint.Identity, 0));
        TestEqual(TEXT("Rejected load preserves unsaved runtime party HP"), Fixture.Run->GetPartyMembers()[0].CurrentHP, -1.0f);
        TestEqual(TEXT("Rejected load publishes no state event"), Events, 0);
    };
    Disk->Version = 2;
    RejectLoad(TEXT("Version two cannot contain a combat payload"));
    Disk->Version = 3;
    Disk->CombatCheckpoint = FCombatCheckpointData();
    RejectLoad(TEXT("Version three requires a complete combat payload"));
    Disk->CombatCheckpoint = Checkpoint;
    Disk->CombatCheckpoint.Identity.HostEpoch += 1;
    RejectLoad(TEXT("Save and checkpoint Host metadata must agree"));
    Disk->CombatCheckpoint = Checkpoint;
    Disk->Party[0].CurrentHP += 1.0f;
    RejectLoad(TEXT("Saved party HP must agree with checkpoint HP"));
    Disk->Party[0].CurrentHP = Checkpoint.Units[0].HP;
    Disk->CurrentNode = TEXT("Combat_02");
    RejectLoad(TEXT("Checkpoint progression must match the next unfinished node"));

    // A legacy save stays explicitly offline, and cannot smuggle a v3 payload through version one.
    // 기존 저장은 명시적인 오프라인 상태를 유지하며 v1에 v3 데이터를 숨길 수 없습니다.
    Disk->Version = 1;
    Disk->EncounterProgress = FRunEncounterProgress();
    Disk->ItemShopState = FRunItemShopState();
    for (FRunPartyMember& Member : Disk->Party)
    {
        Member.Items.Reset();
        Member.Equipment = FRunEquipmentState();
    }
    Disk->Identity = FRunIdentityData();
    Disk->Party[0].CharacterId.Invalidate();
    Disk->Party[0].OwnerAccountId = FRunAccountId();
    Disk->Phase = ERunPhase::Map;
    Disk->CurrentNode = NAME_None;
    Disk->CurrentEncounter = NAME_None;
    RejectLoad(TEXT("Version one cannot contain identified combat metadata"));
    Disk->CombatCheckpoint = FCombatCheckpointData();
    TestTrue(TEXT("Write metadata-free legacy fixture"), UGameplayStatics::SaveGameToSlot(Disk.Get(), Fixture.Slot, 0));
    TestTrue(TEXT("Version one remains loadable outside combat"), Fixture.Run->LoadCheckpoint(Error));
    TestTrue(TEXT("Legacy load clears the prior combat record"), !Fixture.Run->HasCombatCheckpoint());
    TestTrue(TEXT("Legacy load remains offline"), Fixture.Run->GetRunIdentity().Origin == ERunIdentityOrigin::LegacyOffline);
    TestTrue(TEXT("Legacy save remains writable through the atomic adapter"), Fixture.Run->SaveCheckpoint(Error));
    Disk.Reset(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromSlot(Fixture.Slot, 0)));
    TestTrue(TEXT("Legacy resave retains version one"), Disk.IsValid() && Disk->Version == 1);
    TStrongObjectPtr<UPartySnapshotSaveGame> WrongSave(NewObject<UPartySnapshotSaveGame>());
    TestTrue(TEXT("Write a different native SaveGame class"), UGameplayStatics::SaveGameToSlot(WrongSave.Get(), Fixture.Slot, 0));
    TestFalse(TEXT("Wrong SaveGame type cannot load as a Run"), Fixture.Run->LoadCheckpoint(Error));
    TestFalse(TEXT("Wrong SaveGame type reports an error"), Error.IsEmpty());
    TestEqual(TEXT("Only the valid legacy load emitted an event"), Events, 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatCheckpointTerminalTest, "ProjectA.Checkpoint.TerminalCommitRollback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCombatCheckpointTerminalTest::RunTest(const FString& Parameters)
{
    FCheckpointStorageFixture Fixture;
    FText Error;
    if (!TestTrue(TEXT("Fixture initializes"), Fixture.Initialize(Error)))
    {
        return false;
    }
    const FCombatCheckpointData Checkpoint = Fixture.Run->GetCombatCheckpoint();
    const TArray<uint8> CombatBytes = Fixture.ReadBytes();
    Fixture.Run->UpdatePartyMemberHP(0, 61.0f);
    FCombatReport Report;
    Report.Units.SetNum(2);
    Report.CombatId = FGuid::NewGuid();
    FCombatReportPortrait& Portrait = Report.Portraits.AddDefaulted_GetRef();
    Portrait.UnitIndex = 0;
    Portrait.CombatClass = FSoftClassPath(APlayerUnit::StaticClass());
    Portrait.Appearance.HairId = TEXT("ResultHair");
    Portrait.bHasLoadout = true;
    Portrait.Equipment.AddDefaulted_GetRef().WeaponDamage = 47.f;
    FCombatReportEvent Impact;
    Impact.Amount = 39.f;
    Report.Units[1].MonsterId = TEXT("Slime");
    Report.Record(1, 0, TEXT("강타"), ECombatReportKind::Damage, Impact, ECombatReportOrigin::BasicAttack, TEXT("Skill.Test.Strike"));
    Report.RecordUse(1, TEXT("Skill.Test.Strike"), TEXT("강타"));
    Report.Duration = 12.5;
    int32 Events = 0;
    Fixture.Run->OnRunStateChanged.AddLambda([&Events]() { ++Events; });
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("Failed terminal write does not complete the encounter"), Fixture.Run->CompleteEncounter(ECombatResult::Victory, {}, {}, nullptr, &Report));
    TestTrue(TEXT("Failed terminal write retains combat phase"), Fixture.Run->GetPhase() == ERunPhase::Combat);
    TestTrue(TEXT("Failed terminal write retains no published result"), Fixture.Run->GetLastResult() == ECombatResult::None);
    TestTrue(TEXT("Failed terminal write rolls back node completion"), Fixture.Run->GetCompletedNodes().IsEmpty());
    TestTrue(TEXT("Failed terminal write preserves the last committed checkpoint"), SameCheckpoint(Fixture.Run->GetCombatCheckpoint(), Checkpoint));
    TestTrue(TEXT("Failed terminal write preserves the precombat file"), Fixture.ReadBytes() == CombatBytes);
    TestFalse(TEXT("Terminal storage error is retained"), Fixture.Run->GetSaveError().IsEmpty());
    TestEqual(TEXT("Failed result publishes no event"), Events, 0);
    TestTrue(TEXT("결과 저장 전에는 전투 기록을 공개하지 않는다"), Fixture.Run->GetCombatReport().Events.IsEmpty());
    TestTrue(TEXT("The same terminal result retries successfully"), Fixture.Run->CompleteEncounter(ECombatResult::Victory, {}, {}, nullptr, &Report));
    TestFalse(TEXT("Confirmed terminal result clears combat recovery metadata"), Fixture.Run->HasCombatCheckpoint());
    TestEqual(TEXT("Successful result publishes exactly once"), Events, 1);
    TestFalse(TEXT("Duplicate terminal callback is rejected"), Fixture.Run->CompleteEncounter(ECombatResult::Victory));
    TStrongObjectPtr<URunSaveGame> Disk(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromSlot(Fixture.Slot, 0)));
    if (!TestTrue(TEXT("Terminal result file is readable"), Disk.IsValid()))
    {
        return false;
    }
    TestEqual(TEXT("재시도 후 기록을 한 번만 저장한다"), Disk->CombatReport.Events.Num(), 1);
    if (!TestEqual(TEXT("저장된 기록의 유닛 수"), Disk->CombatReport.Units.Num(), 2)) return false;
    TestEqual(TEXT("저장된 피해량"), Disk->CombatReport.Totals()[0].Taken, 39.f);
    // The analysis reads these after a restart, so the save must hold them.
    // 다시 시작한 뒤에도 전투 분석이 읽는 값이므로 저장에 들어 있어야 합니다.
    TestTrue(TEXT("저장된 누적 합계"), Disk->CombatReport.UnitTotals.Num() == 2 && Disk->CombatReport.UnitTotals[1].Dealt == 39.f);
    TestTrue(TEXT("저장된 피해 출처"), Disk->CombatReport.Lines.Num() == 1 && Disk->CombatReport.Lines[0].Origin == ECombatReportOrigin::BasicAttack && Disk->CombatReport.Lines[0].MaxHit == 39.f);
    TestTrue(TEXT("저장된 스킬 사용 횟수"), Disk->CombatReport.Uses.Num() == 1 && Disk->CombatReport.Uses[0].Count == 1);
    TestEqual(TEXT("저장된 전투 시간"), Disk->CombatReport.Duration, 12.5);
    TestEqual(TEXT("저장된 몬스터 종"), Disk->CombatReport.Units[1].MonsterId, FName(TEXT("Slime")));
    TestEqual(TEXT("결과 사진의 전투 식별자"), Disk->CombatReport.CombatId, Report.CombatId);
    if (!TestEqual(TEXT("외형 복원 자료 개수"), Disk->CombatReport.Portraits.Num(), 1)) return false;
    const FCombatReportPortrait& Loaded = Disk->CombatReport.Portraits[0];
    TestTrue(TEXT("결과 캐릭터 종류와 순서"), Loaded.CombatClass == Portrait.CombatClass && Loaded.UnitIndex == 0);
    TestEqual(TEXT("저장된 머리 모양"), Loaded.Appearance.HairId, Portrait.Appearance.HairId);
    if (!TestTrue(TEXT("저장된 장착 상태"), Loaded.bHasLoadout && Loaded.Equipment.Num() == 1)) return false;
    TestEqual(TEXT("저장된 장비 구성"), Loaded.Equipment[0].WeaponDamage, 47.f);
    TestEqual(TEXT("Terminal result retains noncombat version two"), Disk->Version, 2);
    TestTrue(TEXT("Terminal file contains no resumable battle"), SameCheckpoint(Disk->CombatCheckpoint, FCombatCheckpointData()));
    TestEqual(TEXT("Terminal file contains final actual HP"), Disk->Party[0].CurrentHP, 61.0f);
    if (!TestTrue(TEXT("Continue retry starts after collecting the terminal reward"), RunRewardTests::CollectPendingGoldRewards(Fixture.Run.Get()))) return false;
    const int32 EventsBeforeContinue = Events;
    const TArray<uint8> ResultBytes = Fixture.ReadBytes();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("Failed Continue write keeps the result screen retryable"), Fixture.Run->ContinueRun());
    TestTrue(TEXT("Failed Continue restores result phase"), Fixture.Run->GetPhase() == ERunPhase::Result);
    TestEqual(TEXT("Failed Continue restores the encounter ID"), Fixture.Run->GetCurrentEncounterId(), FName(TEXT("DefaultEncounter")));
    TestTrue(TEXT("Failed Continue keeps the result file"), Fixture.ReadBytes() == ResultBytes);
    TestEqual(TEXT("Failed Continue publishes no event"), Events, EventsBeforeContinue);
    TestEqual(TEXT("보상 수령과 계속 진행 실패 시 기록 유지"), Fixture.Run->GetCombatReport().TotalEvents, 1);
    TestTrue(TEXT("Continue retries successfully"), Fixture.Run->ContinueRun());
    TestTrue(TEXT("결과 화면을 떠나면 이전 기록 제거"), Fixture.Run->GetCombatReport().Units.IsEmpty());
    TestEqual(TEXT("Committed Continue publishes once"), Events, EventsBeforeContinue + 1);
    TestTrue(TEXT("Encounter entry and exit commit after retry"), Fixture.Run->SelectRunEncounter(TEXT("Shop_02")) && Fixture.Run->LeaveRunEncounter());
    TestTrue(TEXT("Committed Continue exposes the next node"), Fixture.Run->CanStartNode(TEXT("Combat_02")));
    TestEqual(TEXT("Shop entry and exit each publish once"), Events, EventsBeforeContinue + 3);
    TestTrue(TEXT("Next encounter begins after terminal commit"), Fixture.Run->BeginEncounter(TEXT("Combat_02")) && Fixture.Run->MarkCombatStarted());
    const TArray<uint8> NextMapBytes = Fixture.ReadBytes();
    TestFalse(TEXT("The following timed battle also rejects sequential checkpoints"), Fixture.Run->CommitCombatCheckpoint(Fixture.MakeCheckpoint(), Error));
    TestTrue(TEXT("The following battle keeps its last noncombat record"), Fixture.ReadBytes() == NextMapBytes && !Fixture.Run->HasCombatCheckpoint());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatCheckpointAIControlTest, "ProjectA.Checkpoint.AIControlCompatibility", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCombatCheckpointAIControlTest::RunTest(const FString& Parameters)
{
    FCheckpointStorageFixture Fixture;
    FText Error;
    if (!TestTrue(TEXT("Real-content fixture initializes"), Fixture.Initialize(Error)))
    {
        return false;
    }
    const FCombatCheckpointData Human = Fixture.MakeCheckpoint();
    TestEqual(TEXT("Default checkpoint schema preserves existing empty-payload compatibility"), Human.SchemaVersion, 1);
    TestTrue(TEXT("Historical schema one Human data remains recognizable"), UCombatCheckpointLibrary::Validate(Human, Fixture.Run->GetPartyMembers(), Error));
    if (!TestTrue(TEXT("Historical Human fixture is installed"), Fixture.WriteRetiredCombat(Human, Error))) return false;
    TStrongObjectPtr<URunStateSubsystem> Restored(NewObject<URunStateSubsystem>(Fixture.Instance.Get()));
    Restored->EnableCheckpointSaving(Fixture.Slot);
    TestFalse(TEXT("Recognizable schema one data cannot resume retired combat"), Restored->LoadCheckpoint(Error));
    TestTrue(TEXT("Rejected Human recovery preserves empty runtime"), Restored->GetPhase() == ERunPhase::None && !Restored->HasCombatCheckpoint());

    FCombatCheckpointData ValidAI = Human;
    ValidAI.Units[0].PartyControlMode = EPartyControlMode::ServerAI;
    TestFalse(TEXT("Schema one cannot smuggle an unsupported AI mode"), UCombatCheckpointLibrary::Validate(ValidAI, Fixture.Run->GetPartyMembers(), Error));
    ValidAI.SchemaVersion = 2;
    TestTrue(TEXT("Schema two supports AI without the original owner's prior consent"), UCombatCheckpointLibrary::Validate(ValidAI, Fixture.Run->GetPartyMembers(), Error));
    for (const ERunAIConsent Consent : { ERunAIConsent::Unknown, ERunAIConsent::Granted, ERunAIConsent::Declined })
    {
        FCombatCheckpointData Compatible = ValidAI;
        Compatible.Identity.OriginalParticipants[0].AIConsent = Consent;
        Compatible.Identity.OriginalParticipants[0].ConsentPolicyVersion = Consent == ERunAIConsent::Unknown ? 0 : 1;
        TestTrue(TEXT("Every valid legacy consent value permits stored AI control"), UCombatCheckpointLibrary::Validate(Compatible, Fixture.Run->GetPartyMembers(), Error));
    }
    FCombatCheckpointData Invalid = ValidAI;
    const auto Reject = [this, &Fixture, &ValidAI, &Invalid, &Error](const TCHAR* Label)
    {
        TestFalse(Label, UCombatCheckpointLibrary::Validate(Invalid, Fixture.Run->GetPartyMembers(), Error));
        TestFalse(FString(Label) + TEXT(" reports why"), Error.IsEmpty());
        Invalid = ValidAI;
    };
    Invalid.Identity.OriginalParticipants[0].AIConsent = ERunAIConsent::Granted;
    Invalid.Identity.OriginalParticipants[0].ConsentPolicyVersion = 0;
    Reject(TEXT("Legacy Granted metadata still requires a valid serialized policy version"));
    Invalid.Identity.OriginalParticipants[0].ConsentPolicyVersion = 1;
    Reject(TEXT("Legacy Unknown metadata still requires its zero policy version"));
    Invalid.Units[0].PartyControlMode = static_cast<EPartyControlMode>(255);
    Reject(TEXT("Unknown control mode is rejected"));
    Invalid.Units[1].PartyControlMode = EPartyControlMode::ServerAI;
    Reject(TEXT("Party AI mode cannot be assigned to an enemy entry"));

    // Native historical data stays inspectable while both Human and AI recovery remain retired.
    // 기존 데이터는 네이티브로 조회할 수 있지만 인간·AI 전투 복구는 모두 폐기합니다.
    for (const ERunAIConsent Consent : { ERunAIConsent::Unknown, ERunAIConsent::Declined })
    {
        FCombatCheckpointData AI = ValidAI;
        AI.Identity.OriginalParticipants[0].AIConsent = Consent;
        AI.Identity.OriginalParticipants[0].ConsentPolicyVersion = Consent == ERunAIConsent::Unknown ? 0 : 1;
        if (!TestTrue(TEXT("Historical AI fixture is installed"), Fixture.WriteRetiredCombat(AI, Error))) return false;
        const TArray<uint8> BeforeBytes = Fixture.ReadBytes();
        TStrongObjectPtr<URunSaveGame> Disk(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromSlot(Fixture.Slot, 0)));
        TestTrue(TEXT("Native reading retains AI mode, ownership and consent fields"), Disk.IsValid() && SameCheckpoint(Disk->CombatCheckpoint, AI));
        TestFalse(TEXT("AI historical battle is unavailable to Continue"), Restored->CanContinueSavedRun(Error));
        TestFalse(TEXT("AI historical battle cannot replace a current Run"), Restored->LoadCheckpoint(Error));
        TestTrue(TEXT("Rejected AI load preserves empty runtime and exact file bytes"), Restored->GetPhase() == ERunPhase::None && !Restored->HasCombatCheckpoint() && Fixture.ReadBytes() == BeforeBytes);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundCheckpointReadyCommitTest, "ProjectA.Checkpoint.RoundReadyAtomicCommit", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundCheckpointReadyCommitTest::RunTest(const FString& Parameters)
{
    FCheckpointStorageFixture Fixture;
    FText Error;
    if (!TestTrue(TEXT("Round fixture initializes"), Fixture.Initialize(Error))) return false;
    FCombatCheckpointData Draft = Fixture.MakeRoundCheckpoint();
    if (!TestTrue(TEXT("Planning checkpoint commits"), Fixture.Run->CommitCombatCheckpoint(Draft, Error))) return false;
    const TArray<uint8> DraftBytes = Fixture.ReadBytes();
    FCombatCheckpointData Ready = Draft;
    ++Ready.Revision;
    ++Ready.PlanRevision;
    Ready.RoundPlans[0].bReady = true;
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("Failed storage cannot confirm ready"), Fixture.Run->CommitCombatCheckpoint(Ready, Error));
    TestTrue(TEXT("Failure keeps exact previous bytes and in-memory planning state"), Fixture.ReadBytes() == DraftBytes && SameCheckpoint(Fixture.Run->GetCombatCheckpoint(), Draft));
    if (!TestTrue(TEXT("Retry commits ready and the complete unit state"), Fixture.Run->CommitCombatCheckpoint(Ready, Error))) return false;
    TStrongObjectPtr<URunStateSubsystem> Restored(NewObject<URunStateSubsystem>(Fixture.Instance.Get()));
    Restored->EnableCheckpointSaving(Fixture.Slot);
    TestTrue(TEXT("Standalone Continue recognizes round readiness"), Restored->CanContinueStandaloneSavedRun(Error));
    TestTrue(TEXT("A fresh Run loads committed readiness after process loss"), Restored->LoadStandaloneCheckpoint(Error));
    TestTrue(TEXT("Readiness, plans, HP, costs and round numbers round-trip together"), SameCheckpoint(Restored->GetCombatCheckpoint(), Ready));
    TestEqual(TEXT("Snapshot retains MP before Ready-end payment"), Restored->GetCombatCheckpoint().Units[0].MP, Ready.Units[0].MaxMP);
    TestFalse(TEXT("A stale revision cannot overwrite saved readiness"), Fixture.Run->CommitCombatCheckpoint(Draft, Error));
    FCombatCheckpointData Invalidated = Ready;
    ++Invalidated.Revision;
    ++Invalidated.PlanRevision;
    Invalidated.RoundPlans[0].bReady = false;
    TestTrue(TEXT("Editing readiness commits its invalidation"), Fixture.Run->CommitCombatCheckpoint(Invalidated, Error));
    TestTrue(TEXT("Reload sees the invalidation instead of an obsolete ready plan"), Restored->LoadStandaloneCheckpoint(Error) && !Restored->GetCombatCheckpoint().RoundPlans[0].bReady);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoStartCheckpointTest, "ProjectA.Checkpoint.AutoStartConfirmation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FAutoStartCheckpointTest::RunTest(const FString& Parameters)
{
    FCheckpointStorageFixture Fixture;
    FText Error;
    if (!TestTrue(TEXT("자동 전투 저장 준비"), Fixture.Initialize(Error))) return false;
    FCombatCheckpointData Ready = Fixture.MakeRoundCheckpoint();
    for (FCombatCheckpointRoundPlan& Plan : Ready.RoundPlans)
    {
        Plan.bReady = true;
        Plan.Command.SkillId = NAME_None;
        Plan.Command.TargetUnitId = INDEX_NONE;
    }
    if (!TestTrue(TEXT("전원 준비 상태를 처음 저장"), Fixture.Run->CommitCombatCheckpoint(Ready, Error))) return false;
    TArray<uint8> Original = Fixture.ReadBytes();
    if (!TestFalse(TEXT("최초 파일이 비어 있지 않음"), Original.IsEmpty())) return false;
    FCombatCheckpointData Confirmation = Ready;
    ++Confirmation.Revision;
    if (!TestTrue(TEXT("변경 없는 자동 전투 시작 확인"), Fixture.Run->CommitCombatCheckpoint(Confirmation, Error, true))) return false;
    if (GIsEditor)
    {
        if (!TestTrue(TEXT("에디터에서는 새 파일과 다음 번호로 확정"), Original != Fixture.ReadBytes() && SameCheckpoint(Fixture.Run->GetCombatCheckpoint(), Confirmation))) return false;
        Original = Fixture.ReadBytes();
        Ready = Confirmation;
        ++Confirmation.Revision;
    }
    else if (!TestTrue(TEXT("기존 파일과 확정 번호를 유지"), Original == Fixture.ReadBytes() && SameCheckpoint(Fixture.Run->GetCombatCheckpoint(), Ready))) return false;
    AddExpectedMessagePlain(TEXT("Checkpoint save failed by test injection"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
    FCombatCheckpointData Changed = Confirmation;
    --Changed.Units[0].HP;
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("체력이 달라지면 기록 실패를 무시하지 않음"), Fixture.Run->CommitCombatCheckpoint(Changed, Error, true));
    TestTrue(TEXT("실패한 변경은 디스크와 메모리에 반영하지 않음"), Original == Fixture.ReadBytes() && SameCheckpoint(Fixture.Run->GetCombatCheckpoint(), Ready));
    if (!TestTrue(TEXT("체력 변경을 다시 기록"), Fixture.Run->CommitCombatCheckpoint(Changed, Error, true))) return false;
    TestTrue(TEXT("재시도 뒤 다음 번호로 확정"), SameCheckpoint(Fixture.Run->GetCombatCheckpoint(), Changed) && Fixture.Run->GetSaveError().IsEmpty());
    const TArray<uint8> Updated = Fixture.ReadBytes();
    if (!TestTrue(TEXT("같은 시험 슬롯에 이전 상태를 복원"), FFileHelper::SaveArrayToFile(Original, *FRunCheckpointStorage::GetSlotPath(Fixture.Slot)))) return false;
    FCombatCheckpointData Retry = Changed;
    ++Retry.Revision;
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("메모리와 달라진 파일을 그대로 승인하지 않음"), Fixture.Run->CommitCombatCheckpoint(Retry, Error, true));
    TestTrue(TEXT("쓰기 실패 시 이전 파일 유지"), Fixture.ReadBytes() == Original && Updated != Original);
    if (!TestTrue(TEXT("시험 슬롯 제거"), UGameplayStatics::DeleteGameInSlot(Fixture.Slot, 0))) return false;
    TestTrue(TEXT("파일이 없으면 같은 계획도 다시 기록"), Fixture.Run->CommitCombatCheckpoint(Retry, Error, true) && !Fixture.ReadBytes().IsEmpty());
    TestTrue(TEXT("복원한 파일에 새 저장 번호 반영"), SameCheckpoint(Fixture.Run->GetCombatCheckpoint(), Retry));
    ++Retry.Revision;
    TestTrue(TEXT("일반 저장은 동일한 계획도 새로 기록"), Fixture.Run->CommitCombatCheckpoint(Retry, Error) && SameCheckpoint(Fixture.Run->GetCombatCheckpoint(), Retry));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundCheckpointSkipReadyTest, "ProjectA.Checkpoint.RoundSkipReadyRecovery", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundCheckpointSkipReadyTest::RunTest(const FString& Parameters)
{
    FCheckpointStorageFixture Fixture;
    FText Error;
    if (!TestTrue(TEXT("Skip fixture initializes"), Fixture.Initialize(Error))) return false;
    FCombatCheckpointData Ready = Fixture.MakeRoundCheckpoint();
    Ready.RoundPlans[0].bReady = true;
    Ready.RoundPlans[0].Command.SkillId = NAME_None;
    Ready.RoundPlans[0].Command.TargetUnitId = INDEX_NONE;
    Ready.Units[0].MP = 0;
    if (!TestTrue(TEXT("Ready without a skill or MP commits"), Fixture.Run->CommitCombatCheckpoint(Ready, Error))) return false;
    TStrongObjectPtr<URunStateSubsystem> Restored(NewObject<URunStateSubsystem>(Fixture.Instance.Get()));
    Restored->EnableCheckpointSaving(Fixture.Slot);
    TestTrue(TEXT("Standalone Continue recognizes a ready skip"), Restored->CanContinueStandaloneSavedRun(Error));
    TestTrue(TEXT("A ready skip survives process loss without an invented skill"), Restored->LoadStandaloneCheckpoint(Error) && SameCheckpoint(Restored->GetCombatCheckpoint(), Ready));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatLegacyRoundCheckpointTest, "ProjectA.Checkpoint.LegacyOfflineReadyRecovery", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCombatLegacyRoundCheckpointTest::RunTest(const FString& Parameters)
{
    FCheckpointStorageFixture Fixture;
    FText Error;
    if (!TestTrue(TEXT("Legacy fixture initializes"), Fixture.Initialize(Error))) return false;
    TStrongObjectPtr<URunSaveGame> Legacy(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromSlot(Fixture.Slot, 0)));
    if (!TestNotNull(TEXT("The existing map save loads"), Legacy.Get())) return false;
    Legacy->Version = 1;
    Legacy->Identity = FRunIdentityData();
    Legacy->EncounterProgress = FRunEncounterProgress();
    Legacy->ItemShopState = FRunItemShopState();
    for (FRunPartyMember& Member : Legacy->Party)
    {
        Member.CharacterId.Invalidate();
        Member.OwnerAccountId = FRunAccountId();
        Member.Items.Reset();
        Member.Equipment = FRunEquipmentState();
    }
    if (!TestTrue(TEXT("A metadata-free map checkpoint is installed"), FRunCheckpointStorage::Save(Legacy.Get(), Fixture.Slot, Error)) || !TestTrue(TEXT("Legacy Continue retains offline identity"), Fixture.Run->LoadStandaloneCheckpoint(Error)) || !TestTrue(TEXT("Legacy progression enters a new encounter"), Fixture.Run->BeginEncounter(TEXT("Combat_01")) && Fixture.Run->MarkCombatStarted())) return false;
    FCombatCheckpointData Ready = Fixture.MakeRoundCheckpoint();
    Ready.RoundPlans[0].bReady = true;
    const TArray<uint8> Before = Fixture.ReadBytes();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("Failed conversion does not confirm legacy readiness"), Fixture.Run->CommitCombatCheckpoint(Ready, Error));
    TestTrue(TEXT("Failed conversion preserves the original v1 file"), Fixture.ReadBytes() == Before && !Fixture.Run->HasCombatCheckpoint());
    if (!TestTrue(TEXT("Legacy ready state commits without inventing owners"), Fixture.Run->CommitCombatCheckpoint(Ready, Error))) return false;
    Legacy.Reset(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromSlot(Fixture.Slot, 0)));
    if (!TestNotNull(TEXT("Legacy combat save loads"), Legacy.Get())) return false;
    TestEqual(TEXT("Legacy round payload has a distinct combat-only outer version"), Legacy->Version, 6);
    TestTrue(TEXT("Legacy identity and player ownership remain absent"), FRunIdentityData::StaticStruct()->CompareScriptStruct(&Legacy->Identity, &Ready.Identity, 0) && !Legacy->Party[0].CharacterId.IsValid() && Legacy->Party[0].OwnerAccountId.IsEmpty());
    TStrongObjectPtr<URunStateSubsystem> Restored(NewObject<URunStateSubsystem>(Fixture.Instance.Get()));
    Restored->EnableCheckpointSaving(Fixture.Slot);
    TestTrue(TEXT("Standalone Continue recognizes durable legacy readiness"), Restored->CanContinueStandaloneSavedRun(Error));
    TestTrue(TEXT("Legacy round state survives process loss"), Restored->LoadStandaloneCheckpoint(Error) && SameCheckpoint(Restored->GetCombatCheckpoint(), Ready));
    FCombatCheckpointData Invalid = Ready;
    Invalid.Units[0].CharacterId = FGuid::NewGuid();
    TestFalse(TEXT("Legacy payload cannot acquire an inferred character identity"), UCombatCheckpointLibrary::Validate(Invalid, Restored->GetPartyMembers(), Error));
    Invalid = Ready;
    Invalid.Units[0].PartyControlMode = EPartyControlMode::ServerAI;
    TestFalse(TEXT("Legacy restore cannot silently transfer human control to AI"), UCombatCheckpointLibrary::Validate(Invalid, Restored->GetPartyMembers(), Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLegacyMonsterSpellCheckpointTest, "ProjectA.Checkpoint.LegacyMonsterSpell", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FLegacyMonsterSpellCheckpointTest::RunTest(const FString& Parameters)
{
    FCheckpointStorageFixture Fixture;
    FText Error;
    if (!TestTrue(TEXT("전투 저장 검증 준비"), Fixture.Initialize(Error))) return false;
    FCombatCheckpointData Saved = Fixture.MakeRoundCheckpoint();
    FCombatCheckpointUnit& Monster = Saved.Units[1];
    Monster.UnitClass = FSoftObjectPath(TEXT("/Game/User_JeHoon/Assets/InfinityBladeAdversaries/Enemy/Enemy_Gruntling/Blueprints/BP_Monster_HexGrunt.BP_Monster_HexGrunt_C"));
    Monster.Skills.Reset();
    Monster.Skills.Add(FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/Monsters/DA_Monster_HexGrunt.DA_Monster_HexGrunt")));
    Monster.Skills.Add(FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/Monsters/DA_MonsterMagic_HexGrunt.DA_MonsterMagic_HexGrunt")));
    Monster.MaxMP = 0;
    Monster.MP = 0;
    FCombatCheckpointRoundPlan& Plan = Saved.RoundPlans[1];
    Plan.Command.SkillId = TEXT("SkillDefinitionDataAsset:DA_MonsterMagic_HexGrunt");
    Plan.Command.TargetUnitId = Saved.Units[0].RoundUnitId;
    const auto Valid = [&]() { return UCombatCheckpointLibrary::Validate(Saved, Fixture.Run->GetPartyMembers(), Error); };
    TestTrue(TEXT("과거 최대 MP 0인 몬스터의 수동 주문 계획 허용"), Valid());
    TestTrue(TEXT("검증 후에도 저장된 MP와 주문 계획 유지"), Monster.MP == 0 && !Plan.Command.SkillId.IsNone());
    Monster.MaxMP = 10;
    TestFalse(TEXT("현재 전투에서 MP를 소진한 주문은 거부"), Valid());
    Monster.MP = 1;
    TestTrue(TEXT("비용을 지불할 수 있는 주문은 정상 검증"), Valid());
    Monster.MaxMP = 0;
    Monster.MP = 0;
    Saved.Report.bAutoBattle = true;
    TestFalse(TEXT("자동 전투의 잘못된 주문 계획은 거부"), Valid());
    Saved.Report.bAutoBattle = false;
    Plan.Command.TargetUnitId = Monster.RoundUnitId;
    TestFalse(TEXT("과거 주문도 잘못된 대상은 거부"), Valid());
    Plan.Command.TargetUnitId = Saved.Units[0].RoundUnitId;
    Monster.Skills.RemoveAt(0);
    TestFalse(TEXT("기본 공격이 누락된 장착 정보는 예외에서 제외"), Valid());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundCheckpointValidationTest, "ProjectA.Checkpoint.RoundPlanValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundCheckpointValidationTest::RunTest(const FString& Parameters)
{
    FCheckpointStorageFixture Fixture;
    FText Error;
    if (!TestTrue(TEXT("Round fixture initializes"), Fixture.Initialize(Error))) return false;
    const FCombatCheckpointData Valid = Fixture.MakeRoundCheckpoint();
    TestTrue(TEXT("Actor-free round boundary validates"), UCombatCheckpointLibrary::Validate(Valid, Fixture.Run->GetPartyMembers(), Error));
    FCombatCheckpointData Invalid = Valid;
    Invalid.RoundPlans[0].Command.TargetUnitId = 8;
    TestFalse(TEXT("Missing command target is rejected"), UCombatCheckpointLibrary::Validate(Invalid, Fixture.Run->GetPartyMembers(), Error));
    Invalid = Valid;
    Invalid.RoundPlans[1].UnitId = Invalid.RoundPlans[0].UnitId;
    TestFalse(TEXT("Duplicate command ownership is rejected"), UCombatCheckpointLibrary::Validate(Invalid, Fixture.Run->GetPartyMembers(), Error));

    Invalid = Valid;
    Invalid.RoundPlans[0].Command.SkillId = TEXT("UnknownSkill");
    TestFalse(TEXT("An unequipped action cannot be recovered"), UCombatCheckpointLibrary::Validate(Invalid, Fixture.Run->GetPartyMembers(), Error));
    FCombatCheckpointData Skip = Valid;
    Skip.RoundPlans[0].bReady = true;
    Skip.RoundPlans[0].Command.SkillId = NAME_None;
    Skip.RoundPlans[0].Command.TargetUnitId = INDEX_NONE;
    Skip.Units[0].MP = 0;
    Skip.Units[0].Skills.Reset();
    Skip.Units[0].DefaultAttackAbility.Reset();
    TestTrue(TEXT("A ready human may skip without skills, targets or MP"), UCombatCheckpointLibrary::Validate(Skip, Fixture.Run->GetPartyMembers(), Error));
    FCombatCheckpointData IdleEnemy = Valid;
    IdleEnemy.Units[1].Skills.Reset();
    IdleEnemy.Units[1].DefaultAttackAbility.Reset();
    TestTrue(TEXT("A native idle enemy does not require retired GAS ability metadata"), UCombatCheckpointLibrary::Validate(IdleEnemy, Fixture.Run->GetPartyMembers(), Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundCheckpointRemovedSkillTest, "ProjectA.Checkpoint.RemovedSkillMigration", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundCheckpointRemovedSkillTest::RunTest(const FString& Parameters)
{
    const FName CommandIds[] = {FName(TEXT("SkillDefinitionDataAsset:DA_SweepingStrike")), FName(TEXT("SkillDefinitionDataAsset:BPDA_AreaAttack")), FName(TEXT("SkillDefinitionDataAsset:BPDA_RangedAttack"))};
    const FSoftObjectPath CurrentPaths[] = {FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_SweepingStrike.BPDA_SweepingStrike")), FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_AreaAttack.BPDA_AreaAttack")), FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_RangedAttack.BPDA_RangedAttack"))};
    const FSoftObjectPath SavedPaths[] = {FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/DA_SweepingStrike.DA_SweepingStrike")), FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/BPDA_AreaAttack.BPDA_AreaAttack")), CurrentPaths[2]};
    for (FName CommandId : CommandIds) TestTrue(TEXT("Each prototype command identity identifies deleted content"), RunContentMigration::IsRemovedSkillId(CommandId));
    TestFalse(TEXT("Internal wait and human skip are not removed content"), RunContentMigration::IsRemovedSkillId(NAME_None));
    const FName UnrelatedId(TEXT("SkillDefinitionDataAsset:BPDA_DefaulatAttack"));
    TestEqual(TEXT("Other existing skill identifiers are preserved"), UCombatCheckpointLibrary::ResolveSavedSkillId(UnrelatedId), UnrelatedId);
    TestEqual(TEXT("A saved Strike command follows the renamed asset"), UCombatCheckpointLibrary::ResolveSavedSkillId(TEXT("SkillDefinitionDataAsset:BPDA_swoard_attack")), FName(TEXT("SkillDefinitionDataAsset:BPDA_Strike")));
    TestEqual(TEXT("A saved Double Strike command follows the renamed asset"), UCombatCheckpointLibrary::ResolveSavedSkillId(TEXT("SkillDefinitionDataAsset:DA_DoubleAttack")), FName(TEXT("SkillDefinitionDataAsset:DA_DoubleStrike")));
    for (const FSoftObjectPath& Path : CurrentPaths) TestTrue(TEXT("Current paths identify deleted content without loading it"), RunContentMigration::IsRemovedSkill(Path));
    for (const FSoftObjectPath& Path : SavedPaths) TestTrue(TEXT("Historical paths identify deleted content without loading it"), RunContentMigration::IsRemovedSkill(Path));
    for (int32 Case = 0; Case < UE_ARRAY_COUNT(CommandIds); ++Case)
    {
        FCheckpointStorageFixture Fixture;
        FText Error;
        if (!TestTrue(TEXT("A real-content checkpoint fixture initializes"), Fixture.Initialize(Error))) return false;
        FCombatCheckpointData Checkpoint = Fixture.MakeRoundCheckpoint();
        const TArray<FSoftObjectPath> RemainingSkills = Checkpoint.Units[0].Skills;
        for (const FSoftObjectPath& Path : SavedPaths) Checkpoint.Units[0].Skills.Add(Path);
        Checkpoint.RoundPlans[0].Command.SkillId = CommandIds[Case];
        Checkpoint.RoundPlans[0].Command.TargetUnitId = Checkpoint.Units[1].RoundUnitId;
        Checkpoint.RoundPlans[0].bReady = true;
        TStrongObjectPtr<UOpponentSnapshotCatalogDataAsset> OpponentCatalog(LoadObject<UOpponentSnapshotCatalogDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Snapshots/DA_OpponentSnapshotCatalog.DA_OpponentSnapshotCatalog")));
        if (!TestTrue(TEXT("The retained opponent catalog has a trusted class and default attack"), OpponentCatalog.IsValid() && !OpponentCatalog->EnemyClasses.IsEmpty() && IsValid(OpponentCatalog->Skills.FindRef(TEXT("DefaultAttack"))))) return false;
        const auto ClassEntry = OpponentCatalog->EnemyClasses.CreateConstIterator();
        const USkillDefinitionDataAsset* DefaultAttack = OpponentCatalog->Skills.FindRef(TEXT("DefaultAttack"));
        Checkpoint.bHasOpponentSnapshot = true;
        Checkpoint.OpponentCatalog = FSoftObjectPath(OpponentCatalog.Get());
        Checkpoint.OpponentSnapshot.SnapshotId = TEXT("FrozenDeletedPrototypes");
        Checkpoint.OpponentSnapshot.ContentVersion = OpponentCatalog->ContentVersion;
        FPartySnapshotMember& Opponent = Checkpoint.OpponentSnapshot.Members.AddDefaulted_GetRef();
        Opponent.MemberId = TEXT("Enemy_01");
        Opponent.ClassId = ClassEntry.Key();
        Opponent.CharacterName = TEXT("Frozen Enemy");
        Opponent.SkillIds = {TEXT("DefaultAttack"), TEXT("SweepingStrike"), TEXT("AOE"), TEXT("RangedAttack")};
        FCombatCheckpointUnit& Enemy = Checkpoint.Units[1];
        Enemy.UnitClass = FSoftObjectPath(ClassEntry.Value().Get());
        Enemy.CharacterName = FText::FromString(Opponent.CharacterName);
        Opponent.Stats.MaxHP = Enemy.MaxHP;
        Opponent.Stats.CurrentHP = Enemy.HP;
        Opponent.Stats.Speed = Enemy.Speed;
        Opponent.Stats.MaxMP = Enemy.MaxMP;
        Enemy.Skills = {FSoftObjectPath(DefaultAttack)};
        for (const FSoftObjectPath& Path : SavedPaths) Enemy.Skills.Add(Path);
        Enemy.DefaultAttackAbility = FSoftObjectPath(DefaultAttack->AbilityClass.Get());
        Checkpoint.RoundPlans[1].Command.SkillId = CommandIds[(Case + 1) % UE_ARRAY_COUNT(CommandIds)];
        FPartySnapshot ExpectedOpponent = Checkpoint.OpponentSnapshot;
        ExpectedOpponent.Members[0].SkillIds = {TEXT("DefaultAttack")};
        TStrongObjectPtr<URunSaveGame> Original(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromSlot(Fixture.Slot, 0)));
        if (!TestNotNull(TEXT("The fixture has a stored Run"), Original.Get())) return false;
        Original->Version = 5;
        Original->Phase = ERunPhase::Combat;
        Original->Identity = Checkpoint.Identity;
        Original->CurrentNode = Checkpoint.NodeId;
        Original->CurrentEncounter = Checkpoint.EncounterId;
        Original->Party[0].CurrentHP = Checkpoint.Units[0].HP;
        for (const FSoftObjectPath& Path : CurrentPaths) Original->Party[0].Skills.Add(Path);
        Original->CombatCheckpoint = Checkpoint;
        FRunSkillShopState& Shop = Original->SkillShopState;
        const TArray<FRunSkillShopOffer> RetainedStock = Shop.Offers;
        const int32 OriginalRevision = Shop.Revision;
        const int32 OriginalRerollPrice = Shop.RerollPrice;
        const int32 OriginalCatalogCount = Shop.Catalog.Num();
        for (int32 Index = 0; Index < 2; ++Index)
        {
            FRunSkillShopOffer DeletedOffer = RetainedStock[0];
            DeletedOffer.Skill = CurrentPaths[Index + 1];
            DeletedOffer.OfferId = FName(*FString::Printf(TEXT("RemovedPrototypeStock_%d"), Index));
            Shop.Catalog.Add(DeletedOffer);
            Shop.Offers.Add(DeletedOffer);
        }
        if (!TestTrue(TEXT("Install a historical payload without loading deleted assets"), FRunCheckpointStorage::Save(Original.Get(), Fixture.Slot, Error))) return false;
        const TArray<uint8> Bytes = Fixture.ReadBytes();
        FString Token;
        TStrongObjectPtr<URunSaveGame> Loaded(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Error, &Token)));
        if (!TestNotNull(TEXT("Storage normalizes the loaded candidate"), Loaded.Get())) return false;
        TestTrue(TEXT("Removing all three owned prototypes preserves other skills"), Loaded->Party[0].Skills == RemainingSkills);
        TestEqual(TEXT("Gold is never charged during migration"), Loaded->Party[0].Gold, Original->Party[0].Gold);
        TestTrue(TEXT("The current route and completed progress are preserved"), Loaded->CurrentNode == Original->CurrentNode && Loaded->CompletedNodes == Original->CompletedNodes);
        TestTrue(TEXT("Ownership and Run identity are preserved"), FRunIdentityData::StaticStruct()->CompareScriptStruct(&Loaded->Identity, &Original->Identity, 0));
        TestTrue(TEXT("The checkpoint retains its other equipped skills"), Loaded->CombatCheckpoint.Units[0].Skills == RemainingSkills && Loaded->CombatCheckpoint.Units[1].Skills == TArray<FSoftObjectPath>{FSoftObjectPath(DefaultAttack)});
        TestTrue(TEXT("The frozen opponent loses only the three deleted aliases"), FPartySnapshot::StaticStruct()->CompareScriptStruct(&Loaded->CombatCheckpoint.OpponentSnapshot, &ExpectedOpponent, 0));
        TestTrue(TEXT("Every removed human command is cleared and its readiness is released"), Loaded->CombatCheckpoint.RoundPlans[0].Command.SkillId.IsNone() && Loaded->CombatCheckpoint.RoundPlans[0].Command.UnitId == Checkpoint.RoundPlans[0].UnitId && !Loaded->CombatCheckpoint.RoundPlans[0].bReady);
        TestTrue(TEXT("Removed enemy commands become ready skips without affecting human ownership"), Loaded->CombatCheckpoint.RoundPlans[1].Command.SkillId.IsNone() && Loaded->CombatCheckpoint.RoundPlans[1].bReady);
        for (int32 Index = 0; Index < Checkpoint.Units.Num(); ++Index) TestTrue(TEXT("No MP is charged for cancelled reservations"), Loaded->CombatCheckpoint.Units[Index].MP == Checkpoint.Units[Index].MP);
        TestEqual(TEXT("All unit snapshot and command removals change the planning revision once"), Loaded->CombatCheckpoint.PlanRevision, Checkpoint.PlanRevision + 1);
        if (!TestEqual(TEXT("Removing injected deleted stock preserves the original current offers"), Loaded->SkillShopState.Offers.Num(), RetainedStock.Num())) return false;
        TestEqual(TEXT("Frozen candidates preserve their original count after removing injected deleted stock"), Loaded->SkillShopState.Catalog.Num(), OriginalCatalogCount);
        for (int32 Index = 0; Index < RetainedStock.Num(); ++Index) TestTrue(TEXT("Retained real products keep every price identity and metadata field"), FRunSkillShopOffer::StaticStruct()->CompareScriptStruct(&RetainedStock[Index], &Loaded->SkillShopState.Offers[Index], 0));
        TestTrue(TEXT("Repairing two real stock holes changes one shop revision without a reroll charge"), Loaded->SkillShopState.Revision == OriginalRevision + 1 && Loaded->SkillShopState.RerollPrice == OriginalRerollPrice);
        TestTrue(TEXT("Normalized round state validates before publication"), UCombatCheckpointLibrary::Validate(Loaded->CombatCheckpoint, Loaded->Party, Error));
        const FRunSkillShopState RepairedStock = Loaded->SkillShopState;
        TestTrue(TEXT("Migration is idempotent for the complete Run candidate"), RunContentMigration::RemoveDeletedSkills(*Loaded, Error) && Loaded->CombatCheckpoint.PlanRevision == Checkpoint.PlanRevision + 1 && FRunSkillShopState::StaticStruct()->CompareScriptStruct(&Loaded->SkillShopState, &RepairedStock, 0));
        TStrongObjectPtr<URunStateSubsystem> Restored(NewObject<URunStateSubsystem>(Fixture.Instance.Get()));
        Restored->EnableCheckpointSaving(Fixture.Slot);
        TestTrue(TEXT("Standalone Continue accepts the migrated full Run"), Restored->CanContinueStandaloneSavedRun(Error));
        TestTrue(TEXT("Standalone loading publishes matching normalized party planning and deterministic stock"), Restored->LoadStandaloneCheckpoint(Error) && SameCheckpoint(Restored->GetCombatCheckpoint(), Loaded->CombatCheckpoint) && Restored->GetPartyMembers()[0].Skills == Loaded->CombatCheckpoint.Units[0].Skills && Restored->GetPartyMembers()[0].CurrentHP == Loaded->CombatCheckpoint.Units[0].HP && FRunSkillShopState::StaticStruct()->CompareScriptStruct(&Restored->GetSkillShopState(), &RepairedStock, 0));
        TestTrue(TEXT("Loading never rewrites the original save bytes"), Fixture.ReadBytes() == Bytes && !Token.IsEmpty());
    }
    return true;
}

#endif
