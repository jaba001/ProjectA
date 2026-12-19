#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Abilities/GameplayAbility.h"
#include "Combat/Checkpoint/CombatCheckpointLibrary.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/Authority/LocalRunAuthorityRecord.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/Run/RunParticipationLibrary.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Tests/RunRewardTestHelpers.h"
#include "Game/Snapshot/PartySnapshotSaveGame.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Unit/EnemyUnit.h"
#include "Unit/PlayerUnit.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    struct FManagedTestSession
    {
        TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>()};
        TStrongObjectPtr<URunStateSubsystem> Run{NewObject<URunStateSubsystem>(Instance.Get())};
    };

    struct FManagedFixture
    {
        FString Namespace = TEXT("M_") + FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(28);
        FString OrdinarySlot = TEXT("T14_ManagedOrdinary_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        FRunIdentityData Identity;
        TArray<FRunPartyMember> Party;
        TArray<TUniquePtr<FManagedTestSession>> Sessions;
        FText Error;

        explicit FManagedFixture(int32 Count = 4)
        {
            Identity.SchemaVersion = URunIdentityLibrary::CurrentSchemaVersion;
            Identity.Origin = ERunIdentityOrigin::LocalDevelopment;
            Identity.RunId = FGuid::NewGuid();
            Identity.HostEpoch = 1;
            for (int32 Index = 0; Index < Count; ++Index)
            {
                FRunParticipantData& Participant = Identity.OriginalParticipants.AddDefaulted_GetRef();
                Participant.AccountId.Provider = TEXT("Development");
                Participant.AccountId.Subject = FString::Printf(TEXT("ManagedOwner%d"), Index + 1);
                Participant.JoinOrdinal = Index + 1;
                FRunPartyMember& Member = Party.AddDefaulted_GetRef();
                Member.SlotIndex = Index;
                Member.CharacterName = FText::FromString(FString::Printf(TEXT("Managed Archer %d"), Index + 1));
                Member.ClassId = TEXT("Archer");
                Member.bCreated = true;
                Member.CharacterId = FGuid::NewGuid();
                Member.OwnerAccountId = Participant.AccountId;
            }
            Identity.HostAccountId = Account(1);
        }

        ~FManagedFixture()
        {
            for (const TUniquePtr<FManagedTestSession>& Session : Sessions)
            {
                Session->Run->OnRunStateChanged.Clear();
                Session->Run->CloseManagedRun();
            }
            const FString Slot = FLocalRunAuthorityStore(Namespace).GetSlotName(Identity.RunId);
            UGameplayStatics::DeleteGameInSlot(Slot, 0);
            UGameplayStatics::DeleteGameInSlot(OrdinarySlot, 0);
            const FString Path = FPaths::ProjectSavedDir() / TEXT("SaveGames") / (Slot + TEXT(".sav"));
            IFileManager::Get().Delete(*(Path + TEXT(".lease")), false, true);
            IFileManager::Get().Delete(*(Path + TEXT(".txn")), false, true);
        }

        const FRunAccountId& Account(int32 Ordinal) const { return Identity.OriginalParticipants[Ordinal - 1].AccountId; }

        URunStateSubsystem* NewSession(int32 Ordinal)
        {
            TUniquePtr<FManagedTestSession> Session = MakeUnique<FManagedTestSession>();
            URunStateSubsystem* Run = Session->Run.Get();
            Run->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
            FLocalDevelopmentCallerContext Context;
            Context.StoreNamespace = Namespace;
            Context.AccountId = Account(Ordinal);
            Sessions.Add(MoveTemp(Session));
            return Run->ConfigureLocalDevelopmentCaller(Context, Error) ? Run : nullptr;
        }

        TArray<uint8> FileBytes() const
        {
            TArray<uint8> Bytes;
            UGameplayStatics::LoadDataFromSlot(Bytes, FLocalRunAuthorityStore(Namespace).GetSlotName(Identity.RunId), 0);
            return Bytes;
        }

        TStrongObjectPtr<URunSaveGame> LoadPayload()
        {
            FRunAuthorityRecordData Record;
            if (FLocalRunAuthorityStore(Namespace).Read(Identity.RunId, Record, Error) != ERunAuthorityResult::Success) return TStrongObjectPtr<URunSaveGame>();
            return TStrongObjectPtr<URunSaveGame>(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Record.Payload)));
        }

        bool MakeCheckpoint(URunStateSubsystem* Run, FCombatCheckpointData& Checkpoint)
        {
            Checkpoint.AttemptId = FGuid::NewGuid();
            Checkpoint.Revision = 1;
            Checkpoint.CompletedTurnSerial = 7;
            Checkpoint.Identity = Run->GetRunIdentity();
            Checkpoint.NodeId = Run->GetCurrentNodeId();
            Checkpoint.EncounterId = Run->GetCurrentEncounterId();
            Checkpoint.SchemaVersion = 2;
            for (const FRunPartyMember& Member : Run->GetPartyMembers())
            {
                FProfessionDefinition Profession;
                TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
                if (!Run->PartyDefinition || !Run->PartyDefinition->ResolveProfession(Member.ClassId, Profession) || !Run->PartyDefinition->ResolveMemberSkills(Member, Skills, Error) || Skills.IsEmpty()) return false;
                FCombatCheckpointUnit& Unit = Checkpoint.Units.AddDefaulted_GetRef();
                Unit.UnitId = FGuid::NewGuid();
                Unit.CharacterId = Member.CharacterId;
                Unit.OwnerAccountId = Member.OwnerAccountId;
                Unit.PartySlot = Member.SlotIndex;
                Unit.UnitClass = FSoftObjectPath(Profession.CombatClass.Get());
                Unit.CharacterName = Member.CharacterName;
                Unit.HP = Profession.MaxHP - 5.0f;
                Unit.MaxHP = Profession.MaxHP;
                Unit.MaxMP = 2;
                Unit.MP = 1;
                Unit.GridCoord = FIntPoint(Member.SlotIndex, 0);
                if (!URunParticipationLibrary::ResolveControlMode(Run->GetParticipation(), Run->GetRunIdentity(), Run->GetPartyMembers(), Unit.CharacterId, Unit.PartyControlMode, Error)) return false;
                for (USkillDefinitionDataAsset* Skill : Skills)
                {
                    if (!Skill) return false;
                    Unit.Skills.Add(FSoftObjectPath(Skill));
                }
                Unit.DefaultAttackAbility = FSoftObjectPath(Skills[0]->AbilityClass.Get());
            }
            FCombatCheckpointUnit Enemy = Checkpoint.Units[0];
            Enemy.UnitId = FGuid::NewGuid();
            Enemy.CharacterId.Invalidate();
            Enemy.OwnerAccountId = FRunAccountId();
            Enemy.PartySlot = INDEX_NONE;
            Enemy.Team = ETeam::Enemy;
            Enemy.PartyControlMode = EPartyControlMode::Human;
            Enemy.UnitClass = FSoftObjectPath(AEnemyUnit::StaticClass());
            Enemy.GridCoord = FIntPoint(0, 2);
            Checkpoint.Units.Add(Enemy);
            return true;
        }

        bool StartCombatFixture(URunStateSubsystem* Run, FCombatCheckpointData& Checkpoint)
        {
            return Run->BeginEncounter(TEXT("Combat_01")) && Run->MarkCombatStarted() && MakeCheckpoint(Run, Checkpoint);
        }
    };

    bool ManagedSameIdentity(const FRunIdentityData& Left, const FRunIdentityData& Right) { return FRunIdentityData::StaticStruct()->CompareScriptStruct(&Left, &Right, 0); }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FManagedRunContextTest, "ProjectA.Run.Managed.ContextAndIsolation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FManagedRunContextTest::RunTest(const FString& Parameters)
{
    FManagedFixture Fixture(2);
    URunStateSubsystem* Host = Fixture.NewSession(1);
    if (!TestNotNull(TEXT("A dedicated C++ development caller configures"), Host)) return false;
    FLocalDevelopmentCallerContext Changed;
    Changed.StoreNamespace = Fixture.Namespace.ToUpper();
    Changed.AccountId = Fixture.Account(1);
    TestTrue(TEXT("Repeating the same normalized context is harmless"), Host->ConfigureLocalDevelopmentCaller(Changed, Fixture.Error));
    Changed.AccountId = Fixture.Account(2);
    TestFalse(TEXT("A GameInstance cannot change its assigned local caller"), Host->ConfigureLocalDevelopmentCaller(Changed, Fixture.Error));
    Changed.AccountId = Fixture.Account(1);
    Changed.StoreNamespace = TEXT("OtherStore");
    TestFalse(TEXT("A GameInstance cannot switch its authority namespace"), Host->ConfigureLocalDevelopmentCaller(Changed, Fixture.Error));
    TestTrue(TEXT("Failed context changes preserve the caller"), Host->GetLocalCaller() == Fixture.Account(1));

    int32 Events = 0;
    Host->OnRunStateChanged.AddLambda([&Events]() { ++Events; });
    TStrongObjectPtr<UPartyDefinitionDataAsset> Catalog(Host->PartyDefinition.Get());
    Host->PartyDefinition = nullptr;
    TestFalse(TEXT("Managed creation rejects a missing party catalog"), Host->CreateManagedRun(Fixture.Party, Fixture.Identity, Fixture.Error));
    TestFalse(TEXT("Failure after successful participation validation retains an explanation"), Fixture.Error.IsEmpty());
    TestTrue(TEXT("Missing catalog creates no lease or partial Run"), !Host->IsManagedRun() && !Host->HasManagedLease() && Host->GetPhase() == ERunPhase::None);
    Host->PartyDefinition = Catalog.Get();
    TArray<FRunPartyMember> ExtraCharacterParty = Fixture.Party;
    FRunPartyMember ExtraCharacter = Fixture.Party[0];
    ExtraCharacter.SlotIndex = 2;
    ExtraCharacter.CharacterId = FGuid::NewGuid();
    ExtraCharacterParty.Add(ExtraCharacter);
    TestTrue(TEXT("An older two-owner three-character identity remains structurally compatible"), URunIdentityLibrary::ValidateIdentity(Fixture.Identity, ExtraCharacterParty, Fixture.Error));
    TestFalse(TEXT("New managed cooperative creation rejects more than one character per original participant"), Host->CreateManagedRun(ExtraCharacterParty, Fixture.Identity, Fixture.Error));
    TestTrue(TEXT("Rejected creation publishes no memory, lease or authority record"), Host->GetPhase() == ERunPhase::None && !Host->HasManagedLease() && Fixture.FileBytes().IsEmpty());
    TestEqual(TEXT("Rejected roster emits no state change"), Events, 0);
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("Failed initial publication cannot create a managed session"), Host->CreateManagedRun(Fixture.Party, Fixture.Identity, Fixture.Error));
    TestTrue(TEXT("Failed creation preserves empty memory, target and lease"), !Host->IsManagedRun() && !Host->HasManagedLease() && Host->GetPhase() == ERunPhase::None && !Host->GetManagedResumeTarget().IsValid());
    TestEqual(TEXT("Failed creation emits no state change"), Events, 0);
    if (!TestTrue(TEXT("Two original owners create a managed v4 Run"), Host->CreateManagedRun(Fixture.Party, Fixture.Identity, Fixture.Error))) return false;
    TestTrue(TEXT("Creation acquires a lease and selects the new Run"), Host->HasManagedLease() && Host->IsManagedRun() && !Host->IsManagedResumePending() && Host->GetManagedResumeTarget() == Fixture.Identity.RunId);
    TestEqual(TEXT("Creation publishes once"), Events, 1);
    TestEqual(TEXT("Creation starts with all original humans"), Host->GetParticipation().HumanParticipants.Num(), 2);
    TStrongObjectPtr<URunSaveGame> Saved = Fixture.LoadPayload();
    if (!TestNotNull(TEXT("The authority record contains native RunSaveGame bytes"), Saved.Get())) return false;
    TestEqual(TEXT("Managed payload version is four"), Saved->Version, 4);
    TestTrue(TEXT("Creation preserves identity without authentication claims"), ManagedSameIdentity(Saved->Identity, Fixture.Identity));

    TStrongObjectPtr<UPartySnapshotSaveGame> Marker(NewObject<UPartySnapshotSaveGame>());
    if (!TestTrue(TEXT("An isolated ordinary-slot marker exists"), UGameplayStatics::SaveGameToSlot(Marker.Get(), Fixture.OrdinarySlot, 0))) return false;
    TArray<uint8> OrdinaryBefore;
    UGameplayStatics::LoadDataFromSlot(OrdinaryBefore, Fixture.OrdinarySlot, 0);
    Host->EnableCheckpointSaving(Fixture.OrdinarySlot);
    const FRunAuthorityStamp Before = Host->GetManagedStamp();
    TestTrue(TEXT("Managed saving uses the authority lease even after ordinary slot selection"), Host->SaveCheckpoint(Fixture.Error));
    TestTrue(TEXT("A managed save advances only its authority revision"), Host->GetManagedStamp().Revision == Before.Revision + 1 && Host->GetManagedStamp().SessionId == Before.SessionId);
    TArray<uint8> OrdinaryAfter;
    UGameplayStatics::LoadDataFromSlot(OrdinaryAfter, Fixture.OrdinarySlot, 0);
    TestTrue(TEXT("Managed saving leaves ordinary progress bytes untouched"), OrdinaryBefore == OrdinaryAfter);
    TestFalse(TEXT("Ordinary initialization cannot discard a held managed lease"), Host->InitializeRun(Fixture.Party, Fixture.Error));
    TestFalse(TEXT("Ordinary loading cannot replace an active managed Run"), Host->LoadCheckpoint(Fixture.Error));
    TestTrue(TEXT("Rejected replacement retains the managed identity and lease"), Host->HasManagedLease() && ManagedSameIdentity(Host->GetRunIdentity(), Fixture.Identity));

    URunStateSubsystem* Reader = Fixture.NewSession(2);
    if (!TestNotNull(TEXT("Another original owner has a separate development context"), Reader)) return false;
    FManagedRunPreview Preview;
    TestTrue(TEXT("An original owner can read the complete record while its Host is running"), Reader->ReadManagedRun(Fixture.Identity.RunId, Preview, Fixture.Error));
    TestTrue(TEXT("Read does not acquire a lease or initialize memory"), !Reader->HasManagedLease() && Reader->GetPhase() == ERunPhase::None);
    TestTrue(TEXT("A valid target can be selected without ownership entry fields"), Reader->SetManagedResumeTarget(Fixture.Identity.RunId, Fixture.Error));
    const FGuid Target = Reader->GetManagedResumeTarget();
    TestFalse(TEXT("Invalid target selection preserves the prior target"), Reader->SetManagedResumeTarget(FGuid(), Fixture.Error));
    TestTrue(TEXT("The previous target is retained"), Reader->GetManagedResumeTarget() == Target);
    const FRunAuthorityStamp PreviewStamp = Preview.Stamp;
    TestFalse(TEXT("Invalid read fails without overwriting the output preview"), Reader->ReadManagedRun(FGuid(), Preview, Fixture.Error));
    TestTrue(TEXT("Failed read preserves the preview stamp"), Preview.Stamp == PreviewStamp);
    Host->CloseManagedRun();
    TestTrue(TEXT("Closing releases active state but preserves caller and menu target"), !Host->IsManagedRun() && !Host->HasManagedLease() && Host->GetPhase() == ERunPhase::None && Host->GetLocalCaller() == Fixture.Account(1) && Host->GetManagedResumeTarget() == Fixture.Identity.RunId);
    TestTrue(TEXT("Closing retains the committed record"), Reader->ReadManagedRun(Target, Preview, Fixture.Error));
    Host->OnRunStateChanged.Clear();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FManagedRunSoloTest, "ProjectA.Run.Managed.SoloAndPermanentAI", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FManagedRunSoloTest::RunTest(const FString& Parameters)
{
    for (int32 Ordinal = 2; Ordinal <= 4; ++Ordinal)
    {
        FManagedFixture Fixture;
        URunStateSubsystem* Host = Fixture.NewSession(1);
        if (!Host || !TestTrue(TEXT("Original Host creates the four-owner Run"), Host->CreateManagedRun(Fixture.Party, Fixture.Identity, Fixture.Error))) return false;
        const FRunAuthorityStamp OriginalStamp = Host->GetManagedStamp();
        Host->CloseManagedRun();
        URunStateSubsystem* Solo = Fixture.NewSession(Ordinal);
        if (!TestNotNull(TEXT("The selected original member owns a fresh caller context"), Solo)) return false;
        if (!TestTrue(TEXT("Original member two, three or four can explicitly resume alone"), Solo->ResumeManagedRun(OriginalStamp, { Fixture.Account(Ordinal) }, Fixture.Error))) return false;
        TestTrue(TEXT("Solo resume changes Host epoch and execution nonce together"), Solo->GetRunIdentity().HostAccountId == Fixture.Account(Ordinal) && Solo->GetManagedStamp().HostEpoch == OriginalStamp.HostEpoch + 1 && Solo->GetManagedStamp().Revision == OriginalStamp.Revision + 1 && Solo->GetManagedStamp().SessionId != OriginalStamp.SessionId);
        TestTrue(TEXT("The resumed Run waits for successful gameplay restoration"), Solo->IsManagedResumePending() && Solo->HasManagedLease());
        TestTrue(TEXT("Solo resume keeps the supported Map boundary without a combat payload"), Solo->GetPhase() == ERunPhase::Map && !Solo->HasCombatCheckpoint());
        for (const FRunPartyMember& Member : Solo->GetPartyMembers())
        {
            EPartyControlMode Mode = EPartyControlMode::Human;
            TestTrue(TEXT("The permanent roster resolves each original character's control"), URunParticipationLibrary::ResolveControlMode(Solo->GetParticipation(), Solo->GetRunIdentity(), Solo->GetPartyMembers(), Member.CharacterId, Mode, Fixture.Error));
            TestTrue(TEXT("Only the selected original owner retains Human control"), Mode == (Member.OwnerAccountId == Fixture.Account(Ordinal) ? EPartyControlMode::Human : EPartyControlMode::ServerAI));
        }
        TStrongObjectPtr<URunSaveGame> Saved = Fixture.LoadPayload();
        if (!TestNotNull(TEXT("The resumed authority payload is readable"), Saved.Get())) return false;
        TestTrue(TEXT("Supported resume keeps the full outer identity and no nested combat state"), ManagedSameIdentity(Saved->Identity, Solo->GetRunIdentity()) && Saved->CombatCheckpoint.Revision == 0);
        TestTrue(TEXT("The persisted human roster contains only the selected caller"), Saved->Participation.HumanParticipants.Num() == 1 && Saved->Participation.HumanParticipants[0] == Fixture.Account(Ordinal));
        TestTrue(TEXT("Successful noncombat gameplay entry explicitly clears pending"), Solo->ConfirmManagedResumeStarted(Fixture.Error));
        TestFalse(TEXT("Gameplay entry is now confirmed"), Solo->IsManagedResumePending());
        const FRunAuthorityStamp Latest = Solo->GetManagedStamp();
        Solo->CloseManagedRun();

        URunStateSubsystem* ReturningOwner = Fixture.NewSession(1);
        const TArray<uint8> Before = Fixture.FileBytes();
        TestFalse(TEXT("An owner already converted to AI cannot restore Human control"), ReturningOwner->ResumeManagedRun(Latest, { Fixture.Account(1), Fixture.Account(Ordinal) }, Fixture.Error));
        TestTrue(TEXT("A rejected Human return acquires no lease and preserves the record"), !ReturningOwner->HasManagedLease() && Fixture.FileBytes() == Before);
        URunStateSubsystem* SameHost = Fixture.NewSession(Ordinal);
        TestTrue(TEXT("The current solo Host can resume again from a new menu session"), SameHost->ResumeManagedRun(Latest, { Fixture.Account(Ordinal) }, Fixture.Error));
        TestTrue(TEXT("Repeated solo resume retains permanent AI and advances the Host epoch"), SameHost->GetParticipation().HumanParticipants.Num() == 1 && SameHost->GetRunIdentity().HostEpoch == Latest.HostEpoch + 1);
        TestFalse(TEXT("The closed original Host cannot publish retired combat data"), Host->CommitCombatCheckpoint(FCombatCheckpointData(), Fixture.Error));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FManagedRunOrderedResumeTest, "ProjectA.Run.Managed.OrderedResumeAndProgression", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FManagedRunOrderedResumeTest::RunTest(const FString& Parameters)
{
    FManagedFixture Fixture(3);
    URunStateSubsystem* Host = Fixture.NewSession(1);
    if (!Host || !TestTrue(TEXT("Three original participants create a managed Run"), Host->CreateManagedRun(Fixture.Party, Fixture.Identity, Fixture.Error))) return false;
    const FRunAuthorityStamp Initial = Host->GetManagedStamp();
    URunStateSubsystem* Third = Fixture.NewSession(3);
    const TArray<FRunAccountId> Humans{ Fixture.Account(3), Fixture.Account(2) };
    TestFalse(TEXT("Member three cannot bypass the lower numbered resuming member two"), Third->ResumeManagedRun(Initial, Humans, Fixture.Error));
    URunStateSubsystem* Second = Fixture.NewSession(2);
    const TArray<uint8> BeforeBusy = Fixture.FileBytes();
    TestFalse(TEXT("A second execution cannot acquire the still-running Host's lease"), Second->ResumeManagedRun(Initial, Humans, Fixture.Error));
    TestTrue(TEXT("Busy acquisition preserves canonical bytes and empty caller state"), Fixture.FileBytes() == BeforeBusy && !Second->IsManagedRun());
    Host->CloseManagedRun();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("Failed resume publication leaves the old Host record intact"), Second->ResumeManagedRun(Initial, Humans, Fixture.Error));
    TestTrue(TEXT("Failed resume leaves no lease, pending state or partial Human roster"), !Second->HasManagedLease() && !Second->IsManagedResumePending() && Second->GetParticipation().HumanParticipants.IsEmpty() && Fixture.FileBytes() == BeforeBusy);
    if (!TestTrue(TEXT("Original three can resume as humans two and three with Host two"), Second->ResumeManagedRun(Initial, Humans, Fixture.Error))) return false;
    TestFalse(TEXT("Pending menu restoration blocks starting another node"), Second->BeginEncounter(TEXT("Combat_01")));
    TestTrue(TEXT("Map restoration confirms gameplay entry"), Second->ConfirmManagedResumeStarted(Fixture.Error));
    TestTrue(TEXT("The confirmed resumed Host can prepare an encounter"), Second->BeginEncounter(TEXT("Combat_01")));
    const FRunAuthorityStamp BeforeAbort = Second->GetManagedStamp();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("Failed preparation rollback save remains in its previous phase"), Second->AbortEncounter());
    TestTrue(TEXT("Failed abort retains phase, node and authority revision"), Second->GetPhase() == ERunPhase::Preparing && Second->GetCurrentNodeId() == TEXT("Combat_01") && Second->GetManagedStamp() == BeforeAbort);
    TestTrue(TEXT("Preparation rollback can retry"), Second->AbortEncounter());
    TestTrue(TEXT("A late preparation failure reaches combat before cancellation"), Second->BeginEncounter(TEXT("Combat_01")) && Second->MarkCombatStarted());
    const FRunAuthorityStamp BeforeLateAbort = Second->GetManagedStamp();
    const TArray<uint8> BeforeLateAbortBytes = Fixture.FileBytes();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("Failed late cancellation remains retryable from combat"), Second->AbortEncounter());
    TestTrue(TEXT("Failed late cancellation preserves phase, node, stamp and canonical bytes"), Second->GetPhase() == ERunPhase::Combat && Second->GetCurrentNodeId() == TEXT("Combat_01") && Second->GetManagedStamp() == BeforeLateAbort && Fixture.FileBytes() == BeforeLateAbortBytes);
    TestTrue(TEXT("Late cancellation retries without losing the original encounter"), Second->AbortEncounter() && Second->CanStartNode(TEXT("Combat_01")) && Second->GetManagedStamp().Revision == BeforeLateAbort.Revision + 1);
    FCombatCheckpointData Checkpoint;
    if (!TestTrue(TEXT("Resumed participation applies when the next timed battle begins"), Fixture.StartCombatFixture(Second, Checkpoint))) return false;
    for (const FCombatCheckpointUnit& Unit : Checkpoint.Units)
    {
        if (Unit.Team == ETeam::Player)
        {
            TestTrue(TEXT("The absent first owner remains AI without changing ownership"), Unit.PartyControlMode == (Unit.OwnerAccountId == Fixture.Account(1) ? EPartyControlMode::ServerAI : EPartyControlMode::Human));
            Second->UpdatePartyMemberHP(Unit.PartySlot, Unit.HP);
        }
    }
    const FRunAuthorityStamp BeforeResult = Second->GetManagedStamp();
    const TArray<uint8> BeforeResultBytes = Fixture.FileBytes();
    TestFalse(TEXT("An active managed lease cannot publish retired sequential checkpoints"), Second->CommitCombatCheckpoint(Checkpoint, Fixture.Error));
    TestTrue(TEXT("Rejected managed checkpoint keeps lease, phase, identity, stamp and bytes"), Second->HasManagedLease() && Second->GetPhase() == ERunPhase::Combat && ManagedSameIdentity(Second->GetRunIdentity(), Checkpoint.Identity) && Second->GetManagedStamp() == BeforeResult && Fixture.FileBytes() == BeforeResultBytes && !Second->HasCombatCheckpoint());
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("Failed terminal save does not publish a result"), Second->CompleteEncounter(ECombatResult::Victory));
    TestTrue(TEXT("Failed result keeps combat, checkpoint and revision unchanged"), Second->GetPhase() == ERunPhase::Combat && Second->GetLastResult() == ECombatResult::None && Second->GetCompletedNodes().IsEmpty() && !Second->HasCombatCheckpoint() && Second->GetManagedStamp() == BeforeResult && Fixture.FileBytes() == BeforeResultBytes);
    if (!TestTrue(TEXT("The same terminal result retries through its lease"), Second->CompleteEncounter(ECombatResult::Victory))) return false;
    TStrongObjectPtr<URunSaveGame> ResultSave = Fixture.LoadPayload();
    if (!TestNotNull(TEXT("Result payload remains available"), ResultSave.Get())) return false;
    TestTrue(TEXT("Result v4 persists participation outside combat"), ResultSave->Version == 4 && ResultSave->Phase == ERunPhase::Result && ResultSave->CombatCheckpoint.Revision == 0 && ResultSave->Participation.HumanParticipants == Humans);
    if (!TestTrue(TEXT("Current human participants collect their rewards before Continue"), RunRewardTests::CollectPendingGoldRewards(Second))) return false;
    const FRunAuthorityStamp ResultStamp = Second->GetManagedStamp();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("Failed Continue retains the result for retry"), Second->ContinueRun());
    TestTrue(TEXT("Failed Continue preserves the current encounter and authority stamp"), Second->GetPhase() == ERunPhase::Result && Second->GetCurrentEncounterId() == TEXT("DefaultEncounter") && Second->GetManagedStamp() == ResultStamp);
    TestTrue(TEXT("Continue succeeds without losing permanent AI state"), Second->ContinueRun());
    TestTrue(TEXT("Managed shop entry retains its lease"), Second->SelectRunEncounter(TEXT("Shop_02")) && Second->HasManagedLease());
    TestTrue(TEXT("Managed shop exit retains participation"), Second->LeaveRunEncounter());
    TestTrue(TEXT("The following node preserves the exact human roster"), Second->CanStartNode(TEXT("Combat_02")) && Second->GetParticipation().HumanParticipants == Humans);
    TestTrue(TEXT("The following encounter starts normally"), Second->BeginEncounter(TEXT("Combat_02")) && Second->MarkCombatStarted());
    FCombatCheckpointData Next;
    if (!Fixture.MakeCheckpoint(Second, Next)) return false;
    TestFalse(TEXT("Following timed battle also rejects sequential checkpoint publication"), Second->CommitCombatCheckpoint(Next, Fixture.Error));
    TestTrue(TEXT("Following combat keeps the resumed Host and original join numbers"), ManagedSameIdentity(Second->GetRunIdentity(), Checkpoint.Identity));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FManagedRunCompatibilityTest, "ProjectA.Run.Managed.RejectionAndCompatibility", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FManagedRunCompatibilityTest::RunTest(const FString& Parameters)
{
    FManagedFixture Fixture;
    URunStateSubsystem* Host = Fixture.NewSession(1);
    if (!TestNotNull(TEXT("The local caller is configured"), Host)) return false;
    FRunIdentityData AccountIdentity = Fixture.Identity;
    AccountIdentity.Origin = ERunIdentityOrigin::AccountProvider;
    TestFalse(TEXT("Managed storage never promotes an account-provider identity"), Host->CreateManagedRun(Fixture.Party, AccountIdentity, Fixture.Error));
    FRunIdentityData OldIdentity = Fixture.Identity;
    OldIdentity.SchemaVersion = 1;
    for (FRunParticipantData& Participant : OldIdentity.OriginalParticipants) Participant.JoinOrdinal = 0;
    TestFalse(TEXT("Old identity order is never inferred during managed creation"), Host->CreateManagedRun(Fixture.Party, OldIdentity, Fixture.Error));
    if (!TestTrue(TEXT("A valid managed Run creates"), Host->CreateManagedRun(Fixture.Party, Fixture.Identity, Fixture.Error))) return false;
    FManagedRunPreview OldPreview;
    TestTrue(TEXT("A preview captures the current CAS stamp"), Host->ReadManagedRun(Fixture.Identity.RunId, OldPreview, Fixture.Error));
    TestTrue(TEXT("A later legitimate save advances the authority revision"), Host->SaveCheckpoint(Fixture.Error));
    const FRunAuthorityStamp Latest = Host->GetManagedStamp();
    Host->CloseManagedRun();
    URunStateSubsystem* Second = Fixture.NewSession(2);
    const TArray<uint8> Before = Fixture.FileBytes();
    TestFalse(TEXT("A stale menu preview cannot overwrite a newer record"), Second->ResumeManagedRun(OldPreview.Stamp, { Fixture.Account(2) }, Fixture.Error));
    TestFalse(TEXT("Duplicate humans are rejected"), Second->ResumeManagedRun(Latest, { Fixture.Account(2), Fixture.Account(2) }, Fixture.Error));
    FRunAccountId Outsider = Fixture.Account(2);
    Outsider.Subject = TEXT("ReplacementOwner");
    TestFalse(TEXT("Replacement participants cannot enter an original Run"), Second->ResumeManagedRun(Latest, { Fixture.Account(2), Outsider }, Fixture.Error));
    TestFalse(TEXT("Empty Human selection cannot resume"), Second->ResumeManagedRun(Latest, {}, Fixture.Error));
    TestTrue(TEXT("Rejected resume requests leave memory, lease and disk unchanged"), !Second->IsManagedRun() && !Second->HasManagedLease() && Second->GetPhase() == ERunPhase::None && Fixture.FileBytes() == Before);

    TStrongObjectPtr<URunSaveGame> Managed = Fixture.LoadPayload();
    if (!TestNotNull(TEXT("The v4 payload is available for ordinary-load bypass checks"), Managed.Get())) return false;
    if (!TestTrue(TEXT("An isolated ordinary slot receives a valid v4 payload"), UGameplayStatics::SaveGameToSlot(Managed.Get(), Fixture.OrdinarySlot, 0))) return false;
    Second->EnableCheckpointSaving(Fixture.OrdinarySlot);
    TestFalse(TEXT("Generic Continue does not open managed v4 without a lease"), Second->CanContinueSavedRun(Fixture.Error));
    TestFalse(TEXT("Standalone Continue does not open managed v4 without a lease"), Second->CanContinueStandaloneSavedRun(Fixture.Error));
    TestFalse(TEXT("Generic load cannot bypass managed acquisition"), Second->LoadCheckpoint(Fixture.Error));
    TestFalse(TEXT("Standalone load cannot bypass managed acquisition"), Second->LoadStandaloneCheckpoint(Fixture.Error));
    TestTrue(TEXT("Bypass attempts leave current memory uninitialized"), Second->GetPhase() == ERunPhase::None && !Second->IsManagedRun());

    Managed->Version = 2;
    TestTrue(TEXT("A downgraded payload fixture writes"), UGameplayStatics::SaveGameToSlot(Managed.Get(), Fixture.OrdinarySlot, 0));
    TestFalse(TEXT("Older save versions cannot carry hidden managed participation"), Second->LoadCheckpoint(Fixture.Error));
    Managed->Participation = FRunParticipationData();
    TestTrue(TEXT("An ordinary v2 fixture without managed fields writes"), UGameplayStatics::SaveGameToSlot(Managed.Get(), Fixture.OrdinarySlot, 0));
    TestTrue(TEXT("Ordinary v2 identity/party saves remain loadable without managed conversion"), Second->LoadCheckpoint(Fixture.Error));
    TestTrue(TEXT("Ordinary loading preserves its identity and has no managed lease"), ManagedSameIdentity(Second->GetRunIdentity(), Managed->Identity) && !Second->IsManagedRun() && !Second->HasManagedLease());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FManagedRetiredCombatRejectionTest, "ProjectA.Run.Managed.RetiredCombatNoMutation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FManagedRetiredCombatRejectionTest::RunTest(const FString& Parameters)
{
    FManagedFixture Fixture(2);
    URunStateSubsystem* Host = Fixture.NewSession(1);
    if (!Host || !TestTrue(TEXT("An isolated managed fixture creates"), Host->CreateManagedRun(Fixture.Party, Fixture.Identity, Fixture.Error))) return false;
    FCombatCheckpointData Checkpoint;
    if (!TestTrue(TEXT("Real authored skills provide a historical combat fixture"), Fixture.StartCombatFixture(Host, Checkpoint))) return false;
    TStrongObjectPtr<URunSaveGame> Saved = Fixture.LoadPayload();
    if (!TestNotNull(TEXT("Supported canonical payload is readable for fixture preparation"), Saved.Get())) return false;
    Saved->Phase = ERunPhase::Combat;
    Saved->CurrentNode = Checkpoint.NodeId;
    Saved->CurrentEncounter = Checkpoint.EncounterId;
    Saved->CombatCheckpoint = Checkpoint;
    for (FRunPartyMember& Member : Saved->Party)
    {
        const FCombatCheckpointUnit* Unit = Checkpoint.Units.FindByPredicate([&Member](const FCombatCheckpointUnit& Entry) { return Entry.Team == ETeam::Player && Entry.CharacterId == Member.CharacterId; });
        if (!Unit) return false;
        Member.CurrentHP = Unit->HP;
    }
    const FString Slot = FLocalRunAuthorityStore(Fixture.Namespace).GetSlotName(Fixture.Identity.RunId);
    TStrongObjectPtr<ULocalRunAuthorityRecord> Record(Cast<ULocalRunAuthorityRecord>(UGameplayStatics::LoadGameFromSlot(Slot, 0)));
    if (!TestNotNull(TEXT("Native authority wrapper is readable"), Record.Get())) return false;
    Host->CloseManagedRun();
    // Install historical bytes after releasing the fixture lease, without the retired production writer.
    // 테스트 lease를 해제한 뒤 폐기한 제품 저장 API 대신 기존 바이트를 직접 준비합니다.
    if (!TestTrue(TEXT("Historical managed payload serializes"), UGameplayStatics::SaveGameToMemory(Saved.Get(), Record->Payload)) || !TestTrue(TEXT("Historical authority record is installed"), UGameplayStatics::SaveGameToSlot(Record.Get(), Slot, 0))) return false;
    URunStateSubsystem* Reader = Fixture.NewSession(2);
    if (!TestNotNull(TEXT("The second original owner has an independent caller"), Reader)) return false;
    FManagedRunPreview Preview;
    const bool bPreviewed = Reader->ReadManagedRun(Fixture.Identity.RunId, Preview, Fixture.Error);
    if (!TestTrue(FString::Printf(TEXT("Historical combat remains inspectable through the read-only preview: %s"), *Fixture.Error.ToString()), bPreviewed)) return false;
    TestTrue(TEXT("The preview identifies the original combat phase and stamp"), Preview.Phase == ERunPhase::Combat && Preview.Stamp == Record->Stamp);
    if (!TestTrue(TEXT("An original owner may select a record without acquiring it"), Reader->SetManagedResumeTarget(Fixture.Identity.RunId, Fixture.Error))) return false;
    const TArray<uint8> BeforeBytes = Fixture.FileBytes();
    const FRunIdentityData BeforeIdentity = Reader->GetRunIdentity();
    const FGuid BeforeTarget = Reader->GetManagedResumeTarget();
    const FRunAuthorityStamp BeforeStamp = Reader->GetManagedStamp();
    int32 Events = 0;
    Reader->OnRunStateChanged.AddLambda([&Events]() { ++Events; });
    TestFalse(TEXT("An otherwise valid solo takeover cannot resume retired combat"), Reader->ResumeManagedRun(Preview.Stamp, { Fixture.Account(2) }, Fixture.Error));
    TestTrue(TEXT("The error explicitly names the retired combat format"), Fixture.Error.ToString().Contains(TEXT("순차 턴")));
    TestTrue(TEXT("Rejection acquires no lease or partial resume"), !Reader->HasManagedLease() && !Reader->IsManagedRun() && !Reader->IsManagedResumePending());
    TestTrue(TEXT("Rejection preserves phase, identity, roster, target and execution stamp"), Reader->GetPhase() == ERunPhase::None && ManagedSameIdentity(Reader->GetRunIdentity(), BeforeIdentity) && Reader->GetParticipation().HumanParticipants.IsEmpty() && Reader->GetManagedResumeTarget() == BeforeTarget && Reader->GetManagedStamp() == BeforeStamp);
    TestTrue(TEXT("Rejection preserves every canonical byte"), Fixture.FileBytes() == BeforeBytes);
    TestEqual(TEXT("Rejected takeover emits no state transition"), Events, 0);
    FManagedRunPreview AfterPreview;
    TestTrue(TEXT("The original canonical stamp and ownership remain readable"), Reader->ReadManagedRun(Fixture.Identity.RunId, AfterPreview, Fixture.Error) && AfterPreview.Stamp == Preview.Stamp && ManagedSameIdentity(AfterPreview.Identity, Saved->Identity));
    Reader->OnRunStateChanged.Clear();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FManagedRoundReadyResumeTest, "ProjectA.Run.Managed.RoundReadyResume", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FManagedRoundReadyResumeTest::RunTest(const FString& Parameters)
{
    FManagedFixture Fixture(2);
    URunStateSubsystem* Host = Fixture.NewSession(1);
    if (!TestNotNull(TEXT("Original Host session initializes"), Host) || !TestTrue(TEXT("Managed Run is created"), Host->CreateManagedRun(Fixture.Party, Fixture.Identity, Fixture.Error))) return false;
    FCombatCheckpointData Checkpoint;
    if (!TestTrue(TEXT("Managed combat fixture starts"), Fixture.StartCombatFixture(Host, Checkpoint))) return false;
    Checkpoint.SchemaVersion = UCombatCheckpointLibrary::CurrentSchemaVersion;
    Checkpoint.RoundNumber = 3;
    Checkpoint.PlanRevision = 9;
    Checkpoint.CompletedTurnSerial = 0;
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
            const USkillDefinitionDataAsset* Definition = Cast<USkillDefinitionDataAsset>(Unit.Skills[0].TryLoad());
            FCombatRoundSkill Skill;
            if (!Definition || !Definition->ResolveRoundSkill(Skill, Fixture.Error)) return false;
            Plan.Command.SkillId = Skill.SkillId;
            Plan.Command.TargetUnitId = Checkpoint.Units.Num();
        }
    }
    if (!TestTrue(TEXT("Managed Ready boundary publishes under its lease"), Host->CommitCombatCheckpoint(Checkpoint, Fixture.Error))) return false;
    const FRunAuthorityStamp SavedStamp = Host->GetManagedStamp();
    const TArray<uint8> SavedBytes = Fixture.FileBytes();
    Host->CloseManagedRun();
    URunStateSubsystem* NextHost = Fixture.NewSession(2);
    if (!TestNotNull(TEXT("Original second participant session initializes"), NextHost)) return false;
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("Failed resume does not confirm new Host or converted readiness"), NextHost->ResumeManagedRun(SavedStamp, { Fixture.Account(2) }, Fixture.Error));
    TestTrue(TEXT("Failure preserves bytes without retaining a lease or partial combat"), Fixture.FileBytes() == SavedBytes && !NextHost->HasManagedLease() && !NextHost->HasCombatCheckpoint());
    if (!TestTrue(TEXT("Original participant resumes saved Ready boundary explicitly"), NextHost->ResumeManagedRun(SavedStamp, { Fixture.Account(2) }, Fixture.Error))) return false;
    const FCombatCheckpointData& Restored = NextHost->GetCombatCheckpoint();
    TestTrue(TEXT("New Host identity and snapshot identity agree"), NextHost->GetRunIdentity().HostAccountId == Fixture.Account(2) && ManagedSameIdentity(Restored.Identity, NextHost->GetRunIdentity()));
    TestTrue(TEXT("Round, draft revision and paid-before boundary persist"), Restored.RoundNumber == 3 && Restored.PlanRevision == 9 && Restored.Units[0].MP == Checkpoint.Units[0].MP);
    TestTrue(TEXT("Absent original owner remains fixed while control becomes permanent AI"), Restored.Units[0].OwnerAccountId == Fixture.Account(1) && Restored.Units[0].CharacterId == Checkpoint.Units[0].CharacterId && Restored.Units[0].PartyControlMode == EPartyControlMode::ServerAI);
    TStrongObjectPtr<URunSaveGame> Published = Fixture.LoadPayload();
    TestTrue(TEXT("AI readiness is durable before restore exposes it"), Published.IsValid() && Published->CombatCheckpoint.RoundPlans[0].bReady && Restored.RoundPlans[0].bReady);
    TestTrue(TEXT("Gameplay reconstruction remains pending with a valid lease"), NextHost->HasManagedLease() && NextHost->IsManagedResumePending());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FManagedRunBagGiveTest, "ProjectA.Run.BagItems.ManagedGiftAndAuthority", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FManagedRunBagGiveTest::RunTest(const FString& Parameters)
{
    FManagedFixture Fixture(2);
    URunStateSubsystem* Host = Fixture.NewSession(1);
    if (!Host
        || !Host->CreateManagedRun(Fixture.Party, Fixture.Identity, Fixture.Error)
        || !Host->BeginEncounter(TEXT("Combat_01"))
        || !Host->MarkCombatStarted()) return false;
    for (const FRunPartyMember& Member : Host->GetPartyMembers()) Host->UpdatePartyMemberHP(Member.SlotIndex, 70.f);
    if (!Host->CompleteEncounter(ECombatResult::Victory)
        || !RunRewardTests::CollectPendingGoldRewards(Host)
        || !Host->ContinueRun()
        || !Host->SelectRunEncounter(TEXT("Shop_02"))) return false;
    const FGuid Sender = Fixture.Party[1].CharacterId;
    const FGuid Receiver = Fixture.Party[0].CharacterId;
    const FRunPartyMember& Member = Host->GetPartyMembers()[1];
    if (Member.Equipment.Slots.IsEmpty()) return false;
    FRunEquipmentCommand Unequip;
    Unequip.CharacterId = Sender;
    Unequip.ItemIndex = Member.Equipment.Slots.Last().ItemIndex;
    Unequip.ExpectedRevision = Member.Equipment.Revision;
    if (!Host->ChangeEquipment(Fixture.Account(2), Unequip, Fixture.Error)) return false;
    const TArray<FRunPartyMember> Before = Host->GetPartyMembers();
    const FRunItemDefinition& Gift = Before[1].Items[Unequip.ItemIndex];
    const TArray<uint8> Bytes = Fixture.FileBytes();
    FRunBagItemCommand Command;
    Command.CharacterId = Sender;
    Command.RecipientId = Receiver;
    Command.ItemIndex = Unequip.ItemIndex;
    Command.ItemInstanceId = Gift.ItemInstanceId;
    Command.ExpectedRevision = Before[1].Equipment.Revision;
    TArray<FRunBagItemNotice> Notices;
    const auto Submit = [&](int32 Ordinal) { return Host->ChangeBagItem(Fixture.Account(Ordinal), Command, Notices, Fixture.Error); };
    TestFalse(TEXT("호스트도 상대방의 물건을 가져올 수 없다"), Submit(1));
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("저장 실패 시 전달은 확정되지 않는다"), Submit(2));
    TestTrue(TEXT("재시도 전에는 두 가방과 알림이 바뀌지 않는다"), Notices.IsEmpty()
        && Bytes == Fixture.FileBytes()
        && Before[0].Items.Num() == Host->GetPartyMembers()[0].Items.Num()
        && Before[1].Items.Num() == Host->GetPartyMembers()[1].Items.Num());
    if (!TestTrue(TEXT("게스트 본인의 전달은 즉시 확정된다"), Submit(2) && Notices.Num() == 1)) return false;
    TestTrue(TEXT("수신자 한 명에게만 전달자와 아이템을 알린다"), !Notices[0].bReturned
        && Notices[0].SenderId == Sender
        && Notices[0].RecipientId == Receiver
        && Notices[0].ItemName == Gift.DisplayName.ToString());
    TestFalse(TEXT("완료한 전달 요청은 반복할 수 없다"), Submit(2));
    FGameplayViewState Public = FGameplayViewState::FromRun(Host, FText::GetEmpty());
    Public.HideInventories();
    TestTrue(TEXT("공용 화면에는 개인 장비 외형을 복제하지 않는다"), Public.PartyMembers.Num() == 2 && Public.SnapshotPartyPortraits.IsEmpty());
    for (const FRunPartyMember& Entry : Public.PartyMembers)
    {
        TestTrue(TEXT("공용 화면에는 가방과 장비 목록을 복제하지 않는다"), Entry.Items.IsEmpty()
            && Entry.Equipment.Slots.IsEmpty()
            && Entry.Skills.IsEmpty()
            && Entry.InnateSkills.IsEmpty()
            && Entry.Consumables.IsEmpty()
            && Entry.Potions.IsEmpty());
    }
    const TStrongObjectPtr<URunSaveGame> Saved = Fixture.LoadPayload();
    if (!Saved || Saved->Party[0].Items.Num() != Before[0].Items.Num() + 1) return false;
    TestTrue(TEXT("양쪽 가방과 장비 버전을 저장하고 캐릭터 소유권과 골드는 보존한다"), Saved->Party[1].Items.Num() == Before[1].Items.Num() - 1
        && Saved->Party[0].Items.Last().ItemId == Gift.ItemId
        && Saved->Party[0].Equipment.Revision == Before[0].Equipment.Revision + 1
        && Saved->Party[1].Equipment.Revision == Before[1].Equipment.Revision + 1
        && Saved->Party[0].OwnerAccountId == Fixture.Account(1)
        && Saved->Party[1].OwnerAccountId == Fixture.Account(2)
        && Saved->Party[0].Gold == Before[0].Gold
        && Saved->Party[1].Gold == Before[1].Gold);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FManagedRunSkillShopTest, "ProjectA.Run.Managed.SkillShopOwnershipAndDurability", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FManagedRunSkillShopTest::RunTest(const FString& Parameters)
{
    FManagedFixture Fixture(2);
    URunStateSubsystem* Host = Fixture.NewSession(1);
    if (!Host || !TestTrue(TEXT("Two original humans create a shop-enabled Run"), Host->CreateManagedRun(Fixture.Party, Fixture.Identity, Fixture.Error))) return false;
    for (const FRunPartyMember& Member : Host->GetPartyMembers()) TestTrue(TEXT("Every original human starts with personal 10G and unarmed only"), Member.Gold == 10 && Member.bHasSkillLoadout && Member.Skills.Num() == 1);
    if (!Host->BeginEncounter(TEXT("Combat_01")) || !Host->MarkCombatStarted()) return false;
    for (const FRunPartyMember& Member : Host->GetPartyMembers()) Host->UpdatePartyMemberHP(Member.SlotIndex, 70.0f);
    if (!TestTrue(TEXT("The managed Run reaches a durable shop"), Host->CompleteEncounter(ECombatResult::Victory) && RunRewardTests::CollectPendingGoldRewards(Host) && Host->ContinueRun() && Host->SelectRunEncounter(TEXT("Shop_01")))) return false;
    const TArray<FRunPartyMember> Before = Host->GetPartyMembers();
    const FGuid FirstId = Host->GetPartyMembers()[0].CharacterId;
    const FGuid SecondId = Host->GetPartyMembers()[1].CharacterId;
    const FRunSkillShopOffer FirstOffer = Host->GetSkillShopState().Offers[0];
    const FRunSkillShopOffer SecondOffer = Host->GetSkillShopState().Offers[1];
    const FRunIdentityData BeforeIdentity = Host->GetRunIdentity();
    const FRunAuthorityStamp BeforeStamp = Host->GetManagedStamp();
    const TArray<uint8> BeforeBytes = Fixture.FileBytes();
    int32 Events = 0;
    Host->OnRunStateChanged.AddLambda([&Events]() { ++Events; });
    TestFalse(TEXT("Host authority cannot spend another character's balance"), Host->PurchaseShopOffer(Fixture.Account(1), SecondId, FirstOffer.OfferId, Fixture.Error, Host->GetSkillShopState().Revision));
    TestFalse(TEXT("A guest account cannot acquire skills for the Host character"), Host->PurchaseShopOffer(Fixture.Account(2), FirstId, FirstOffer.OfferId, Fixture.Error, Host->GetSkillShopState().Revision));
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("A failed canonical write rejects a managed purchase"), Host->PurchaseShopOffer(Fixture.Account(2), SecondId, FirstOffer.OfferId, Fixture.Error, Host->GetSkillShopState().Revision));
    TestTrue(TEXT("Rejected purchases preserve canonical bytes revision balances and notification count"), BeforeBytes == Fixture.FileBytes() && Host->GetManagedStamp() == BeforeStamp && Host->GetPartyMembers()[0].Gold == Before[0].Gold && Host->GetPartyMembers()[1].Gold == Before[1].Gold && Host->GetPartyMembers()[1].Skills.Num() == 1 && Events == 0);
    if (!TestTrue(TEXT("The authority processes the guest owner's own purchase"), Host->PurchaseShopOffer(Fixture.Account(2), SecondId, FirstOffer.OfferId, Fixture.Error, Host->GetSkillShopState().Revision))) return false;
    TestTrue(TEXT("A guest purchase debits only the guest and increments the canonical revision once"), Host->GetPartyMembers()[0].Gold == Before[0].Gold && Host->GetPartyMembers()[1].Gold == Before[1].Gold - 1 && Host->GetManagedStamp().Revision == BeforeStamp.Revision + 1 && Events == 1);
    TestTrue(TEXT("The same product is independently purchasable by the Host's own character"), Host->PurchaseShopOffer(Fixture.Account(1), FirstId, FirstOffer.OfferId, Fixture.Error, Host->GetSkillShopState().Revision));
    TestTrue(TEXT("Purchase ownership is per character and does not alter identity"), Host->GetPartyMembers()[0].Skills.Contains(FirstOffer.Skill) && Host->GetPartyMembers()[1].Skills.Contains(FirstOffer.Skill) && ManagedSameIdentity(BeforeIdentity, Host->GetRunIdentity()));
    const FRunAuthorityStamp ShopStamp = Host->GetManagedStamp();
    Host->OnRunStateChanged.Clear();
    Host->CloseManagedRun();
    URunStateSubsystem* NextHost = Fixture.NewSession(2);
    if (!NextHost || !TestTrue(TEXT("The original guest can resume the shop alone"), NextHost->ResumeManagedRun(ShopStamp, {Fixture.Account(2)}, Fixture.Error))) return false;
    TestFalse(TEXT("Purchasing waits for successful gameplay restoration"), NextHost->PurchaseShopOffer(Fixture.Account(2), SecondId, SecondOffer.OfferId, Fixture.Error, NextHost->GetSkillShopState().Revision));
    if (!TestTrue(TEXT("Shop restoration confirms the new Host's session"), NextHost->ConfirmManagedResumeStarted(Fixture.Error))) return false;
    const TArray<uint8> ResumedBytes = Fixture.FileBytes();
    TestFalse(TEXT("AI로 전환된 원소유자의 장비 변경 거절"), NextHost->CanChangeEquipment(Fixture.Account(1), FirstId, Fixture.Error));
    TestFalse(TEXT("장비 변경을 거절한 이유가 남는다"), Fixture.Error.IsEmpty());
    TestFalse(TEXT("승계한 호스트도 다른 캐릭터의 장비를 바꿀 수 없다"), NextHost->CanChangeEquipment(Fixture.Account(2), FirstId, Fixture.Error));
    TestTrue(TEXT("승계한 호스트가 자신의 장비를 변경할 수 있다"), NextHost->CanChangeEquipment(Fixture.Account(2), SecondId, Fixture.Error));
    TestTrue(TEXT("본인 장비 확인 후 오류 해제"), Fixture.Error.IsEmpty());
    TestFalse(TEXT("An absent original owner now controlled by AI cannot purchase"), NextHost->PurchaseShopOffer(Fixture.Account(1), FirstId, SecondOffer.OfferId, Fixture.Error, NextHost->GetSkillShopState().Revision));
    TestFalse(TEXT("AI purchase rejection retains a visible explanation after control-mode validation"), Fixture.Error.IsEmpty());
    TestFalse(TEXT("The new Host cannot buy for the absent owner's character"), NextHost->PurchaseShopOffer(Fixture.Account(2), FirstId, SecondOffer.OfferId, Fixture.Error, NextHost->GetSkillShopState().Revision));
    TestFalse(TEXT("An existing purchase remains owned after managed resume"), NextHost->PurchaseShopOffer(Fixture.Account(2), SecondId, FirstOffer.OfferId, Fixture.Error, NextHost->GetSkillShopState().Revision));
    TestTrue(TEXT("All rejected resumed requests preserve the canonical save"), ResumedBytes == Fixture.FileBytes());
    TestTrue(TEXT("The remaining human can spend only their preserved personal balance"), NextHost->PurchaseShopOffer(Fixture.Account(2), SecondId, SecondOffer.OfferId, Fixture.Error, NextHost->GetSkillShopState().Revision));
    TestTrue(TEXT("Host succession preserves both character identities and independent balances"), NextHost->GetPartyMembers()[0].CharacterId == FirstId && NextHost->GetPartyMembers()[1].CharacterId == SecondId && NextHost->GetPartyMembers()[0].OwnerAccountId == Fixture.Account(1) && NextHost->GetPartyMembers()[1].OwnerAccountId == Fixture.Account(2) && NextHost->GetPartyMembers()[0].Gold == Before[0].Gold - 1 && NextHost->GetPartyMembers()[1].Gold == Before[1].Gold - 2);
    TStrongObjectPtr<URunSaveGame> Durable = Fixture.LoadPayload();
    TestTrue(TEXT("Managed storage durably contains personal gold and acquired skills"), Durable && Durable->Party[0].Gold == Before[0].Gold - 1 && Durable->Party[1].Gold == Before[1].Gold - 2 && Durable->Party[1].Skills.Contains(SecondOffer.Skill));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FManagedRunRecoveryTest, "ProjectA.Run.Managed.RecoveryOwnershipAndDurability", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FManagedRunRecoveryTest::RunTest(const FString& Parameters)
{
    FManagedFixture Fixture(2);
    URunStateSubsystem* Host = Fixture.NewSession(1);
    if (!Host || !TestTrue(TEXT("Two original humans create a recovery-enabled Run"), Host->CreateManagedRun(Fixture.Party, Fixture.Identity, Fixture.Error))) return false;
    FProfessionDefinition Profession;
    if (!Host->PartyDefinition->ResolveProfession(Host->GetPartyMembers()[1].ClassId, Profession)) return false;
    const float WoundedHP = Profession.MaxHP * 0.2f;
    if (!Host->BeginEncounter(TEXT("Combat_01")) || !Host->MarkCombatStarted()) return false;
    for (const FRunPartyMember& Member : Host->GetPartyMembers()) Host->UpdatePartyMemberHP(Member.SlotIndex, WoundedHP);
    if (!TestTrue(TEXT("The wounded managed party reaches a shop"), Host->CompleteEncounter(ECombatResult::Victory) && RunRewardTests::CollectPendingGoldRewards(Host) && Host->ContinueRun() && Host->SelectRunEncounter(TEXT("Shop_01")))) return false;
    const FGuid FirstId = Host->GetPartyMembers()[0].CharacterId;
    const FGuid SecondId = Host->GetPartyMembers()[1].CharacterId;
    const FRunIdentityData BeforeIdentity = Host->GetRunIdentity();
    const FRunAuthorityStamp BeforeStamp = Host->GetManagedStamp();
    const TArray<uint8> BeforeBytes = Fixture.FileBytes();
    const TArray<FRunPartyMember> Before = Host->GetPartyMembers();
    int32 Events = 0;
    Host->OnRunStateChanged.AddLambda([&Events]() { ++Events; });
    TestFalse(TEXT("The Host cannot recover another owner's character"), Host->PurchaseShopOffer(Fixture.Account(1), SecondId, FRunSkillShopState::GetRecoveryOfferId(), Fixture.Error, Host->GetSkillShopState().Revision));
    TestFalse(TEXT("A guest cannot recover the Host character"), Host->PurchaseShopOffer(Fixture.Account(2), FirstId, FRunSkillShopState::GetRecoveryOfferId(), Fixture.Error, Host->GetSkillShopState().Revision));
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("A failed canonical write rejects managed recovery"), Host->PurchaseShopOffer(Fixture.Account(2), SecondId, FRunSkillShopState::GetRecoveryOfferId(), Fixture.Error, Host->GetSkillShopState().Revision));
    TestTrue(TEXT("Recovery failure preserves bytes revision gold HP skills and events"), BeforeBytes == Fixture.FileBytes() && Host->GetManagedStamp() == BeforeStamp && FRunPartyMember::StaticStruct()->CompareScriptStruct(&Before[0], &Host->GetPartyMembers()[0], 0) && FRunPartyMember::StaticStruct()->CompareScriptStruct(&Before[1], &Host->GetPartyMembers()[1], 0) && Events == 0);
    if (!TestTrue(TEXT("The authority can recover the guest owner's own character"), Host->PurchaseShopOffer(Fixture.Account(2), SecondId, FRunSkillShopState::GetRecoveryOfferId(), Fixture.Error, Host->GetSkillShopState().Revision))) return false;
    TestTrue(TEXT("Guest recovery changes only personal HP and gold once"), FRunPartyMember::StaticStruct()->CompareScriptStruct(&Before[0], &Host->GetPartyMembers()[0], 0) && Host->GetPartyMembers()[1].Gold == Before[1].Gold - 1 && Host->GetPartyMembers()[1].CurrentHP == Profession.MaxHP && Host->GetPartyMembers()[1].Skills == Before[1].Skills && Host->GetManagedStamp().Revision == BeforeStamp.Revision + 1 && Events == 1);
    TestTrue(TEXT("Recovery never transfers ownership or Host identity"), ManagedSameIdentity(BeforeIdentity, Host->GetRunIdentity()));
    TStrongObjectPtr<URunSaveGame> Durable = Fixture.LoadPayload();
    TestTrue(TEXT("The canonical payload commits HP and gold together"), Durable && Durable->Party[1].CurrentHP == Profession.MaxHP && Durable->Party[1].Gold == Before[1].Gold - 1 && Durable->Party[1].Skills == Before[1].Skills);
    const FRunAuthorityStamp ShopStamp = Host->GetManagedStamp();
    Host->OnRunStateChanged.Clear();
    Host->CloseManagedRun();
    URunStateSubsystem* NextHost = Fixture.NewSession(2);
    if (!NextHost || !TestTrue(TEXT("The original guest resumes the recovered shop alone"), NextHost->ResumeManagedRun(ShopStamp, {Fixture.Account(2)}, Fixture.Error))) return false;
    TestFalse(TEXT("Recovery waits for gameplay restoration"), NextHost->PurchaseShopOffer(Fixture.Account(2), SecondId, FRunSkillShopState::GetRecoveryOfferId(), Fixture.Error, NextHost->GetSkillShopState().Revision));
    if (!NextHost->ConfirmManagedResumeStarted(Fixture.Error)) return false;
    const TArray<uint8> ResumedBytes = Fixture.FileBytes();
    TestFalse(TEXT("An absent owner converted to AI cannot recover their wounded character"), NextHost->PurchaseShopOffer(Fixture.Account(1), FirstId, FRunSkillShopState::GetRecoveryOfferId(), Fixture.Error, NextHost->GetSkillShopState().Revision));
    TestFalse(TEXT("AI recovery rejection retains a visible explanation"), Fixture.Error.IsEmpty());
    TestFalse(TEXT("The new Host cannot recover the absent owner's character"), NextHost->PurchaseShopOffer(Fixture.Account(2), FirstId, FRunSkillShopState::GetRecoveryOfferId(), Fixture.Error, NextHost->GetSkillShopState().Revision));
    TestFalse(TEXT("A recovered guest cannot be charged again after resume"), NextHost->PurchaseShopOffer(Fixture.Account(2), SecondId, FRunSkillShopState::GetRecoveryOfferId(), Fixture.Error, NextHost->GetSkillShopState().Revision));
    TestTrue(TEXT("Resumed recovery rejections preserve canonical bytes and personal state"), ResumedBytes == Fixture.FileBytes() && NextHost->GetPartyMembers()[0].CurrentHP == WoundedHP && NextHost->GetPartyMembers()[0].Gold == Before[0].Gold && NextHost->GetPartyMembers()[1].CurrentHP == Profession.MaxHP && NextHost->GetPartyMembers()[1].Gold == Before[1].Gold - 1 && NextHost->GetPartyMembers()[1].CharacterId == SecondId && NextHost->GetPartyMembers()[1].OwnerAccountId == Fixture.Account(2));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FManagedRunGoldRewardTest, "ProjectA.Run.Managed.GoldRewardOwnershipAndResume", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FManagedRunGoldRewardTest::RunTest(const FString& Parameters)
{
    FManagedFixture Fixture(2);
    URunStateSubsystem* Host = Fixture.NewSession(1);
    if (!Host || !Host->CreateManagedRun(Fixture.Party, Fixture.Identity, Fixture.Error) || !Host->BeginEncounter(TEXT("Combat_01")) || !Host->MarkCombatStarted()) return false;
    for (const FRunPartyMember& Member : Host->GetPartyMembers()) Host->UpdatePartyMemberHP(Member.SlotIndex, 70.0f);
    if (!TestTrue(TEXT("Managed victory persists rewards for both original humans"), Host->CompleteEncounter(ECombatResult::Victory))) return false;
    const FRunGoldRewardState Offered = Host->GetGoldRewardState();
    const TArray<FRunPartyMember> Before = Host->GetPartyMembers();
    if (!TestEqual(TEXT("Both current humans must choose a reward"), Host->GetGoldRewardRecipientIds().Num(), 2) || !TestEqual(TEXT("Managed rewards expose three choices"), Offered.GoldChoices.Num(), 3)) return false;
    TestFalse(TEXT("Host authority cannot choose a reward for another owner"), Host->SelectGoldReward(Fixture.Account(1), Before[1].CharacterId, Offered.NodeId, 0, Fixture.Error));
    TestFalse(TEXT("A guest cannot redirect a claim to the Host"), Host->SelectGoldReward(Fixture.Account(2), Before[0].CharacterId, Offered.NodeId, 0, Fixture.Error));
    if (!TestTrue(TEXT("The Host can collect only its own character's choice"), Host->SelectGoldReward(Fixture.Account(1), Before[0].CharacterId, Offered.NodeId, 0, Fixture.Error))) return false;
    TestFalse(TEXT("One collected reward cannot bypass another human's pending choice"), Host->CanContinueAfterRewards());
    TestFalse(TEXT("The server also enforces the second human's pending reward"), Host->ContinueRun());
    const FRunAuthorityStamp BeforeClaim = Host->GetManagedStamp();
    const TArray<uint8> BeforeBytes = Fixture.FileBytes();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("A failed managed claim does not award the guest"), Host->SelectGoldReward(Fixture.Account(2), Before[1].CharacterId, Offered.NodeId, 2, Fixture.Error));
    TestTrue(TEXT("Failed managed claim preserves stamp bytes gold and the single existing claim"), Host->GetManagedStamp() == BeforeClaim && BeforeBytes == Fixture.FileBytes() && Host->GetPartyMembers()[1].Gold == Before[1].Gold && Host->GetGoldRewardState().Claims.Num() == 1);
    if (!TestTrue(TEXT("The guest's reward retries through the current Host authority"), Host->SelectGoldReward(Fixture.Account(2), Before[1].CharacterId, Offered.NodeId, 2, Fixture.Error))) return false;
    TestTrue(TEXT("Guest collection awards only its own chosen amount and advances one revision"), Host->GetPartyMembers()[0].Gold == Before[0].Gold + Offered.GoldChoices[0] && Host->GetPartyMembers()[1].Gold == Before[1].Gold + Offered.GoldChoices[2] && Host->GetManagedStamp().Revision == BeforeClaim.Revision + 1 && Host->CanContinueAfterRewards());
    TStrongObjectPtr<URunSaveGame> Durable = Fixture.LoadPayload();
    TestTrue(TEXT("Canonical storage commits both personal claims and balances"), Durable && Durable->GoldRewardState.Claims.Num() == 2 && Durable->Party[0].Gold == Host->GetPartyMembers()[0].Gold && Durable->Party[1].Gold == Host->GetPartyMembers()[1].Gold);
    const FRunAuthorityStamp ResultStamp = Host->GetManagedStamp();
    Host->CloseManagedRun();
    URunStateSubsystem* NextHost = Fixture.NewSession(2);
    if (!NextHost || !TestTrue(TEXT("A result resumes with the original guest as its only human"), NextHost->ResumeManagedRun(ResultStamp, {Fixture.Account(2)}, Fixture.Error))) return false;
    TestFalse(TEXT("A pending managed restoration cannot repeat a reward request"), NextHost->SelectGoldReward(Fixture.Account(2), Before[1].CharacterId, Offered.NodeId, 2, Fixture.Error));
    if (!NextHost->ConfirmManagedResumeStarted(Fixture.Error)) return false;
    TestTrue(TEXT("Host succession preserves the original frozen offers and claims"), FRunGoldRewardState::StaticStruct()->CompareScriptStruct(&Durable->GoldRewardState, &NextHost->GetGoldRewardState(), 0));
    TestFalse(TEXT("The absent owner now controlled by AI cannot make a claim"), NextHost->SelectGoldReward(Fixture.Account(1), Before[0].CharacterId, Offered.NodeId, 1, Fixture.Error));
    TestFalse(TEXT("The remaining human cannot replay its already collected reward"), NextHost->SelectGoldReward(Fixture.Account(2), Before[1].CharacterId, Offered.NodeId, 1, Fixture.Error));
    TestTrue(TEXT("A resumed paid result can continue normally"), NextHost->ContinueRun());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FManagedRunPendingRewardResumeTest, "ProjectA.Run.Managed.PendingRewardsFollowHumanRoster", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FManagedRunPendingRewardResumeTest::RunTest(const FString& Parameters)
{
    FManagedFixture Fixture(2);
    URunStateSubsystem* Host = Fixture.NewSession(1);
    if (!Host || !Host->CreateManagedRun(Fixture.Party, Fixture.Identity, Fixture.Error) || !Host->BeginEncounter(TEXT("Combat_01")) || !Host->MarkCombatStarted()) return false;
    for (const FRunPartyMember& Member : Host->GetPartyMembers()) Host->UpdatePartyMemberHP(Member.SlotIndex, 70.0f);
    if (!Host->CompleteEncounter(ECombatResult::Victory)) return false;
    const FRunGoldRewardState Offered = Host->GetGoldRewardState();
    const TArray<FRunPartyMember> Before = Host->GetPartyMembers();
    const FRunAuthorityStamp ResultStamp = Host->GetManagedStamp();
    Host->CloseManagedRun();
    URunStateSubsystem* NextHost = Fixture.NewSession(2);
    if (!NextHost || !NextHost->ResumeManagedRun(ResultStamp, {Fixture.Account(2)}, Fixture.Error) || !NextHost->ConfirmManagedResumeStarted(Fixture.Error)) return false;
    TestTrue(TEXT("An unpaid resumed result retains its exact original choices"), FRunGoldRewardState::StaticStruct()->CompareScriptStruct(&Offered, &NextHost->GetGoldRewardState(), 0));
    TestTrue(TEXT("Only the continuing human remains a required reward recipient"), NextHost->GetGoldRewardRecipientIds() == TArray<FGuid>{Before[1].CharacterId});
    TestFalse(TEXT("An absent original owner cannot collect through server AI"), NextHost->SelectGoldReward(Fixture.Account(1), Before[0].CharacterId, Offered.NodeId, 0, Fixture.Error));
    TestFalse(TEXT("The new Host cannot collect the absent character's reward"), NextHost->SelectGoldReward(Fixture.Account(2), Before[0].CharacterId, Offered.NodeId, 0, Fixture.Error));
    TestFalse(TEXT("The continuing human still must select its reward"), NextHost->ContinueRun());
    if (!TestTrue(TEXT("The continuing owner can collect its preserved offer"), NextHost->SelectGoldReward(Fixture.Account(2), Before[1].CharacterId, Offered.NodeId, 1, Fixture.Error))) return false;
    TestEqual(TEXT("The absent AI character receives no automatic gold"), NextHost->GetPartyMembers()[0].Gold, Before[0].Gold);
    TestTrue(TEXT("An absent AI character cannot block a resumed Run after its human is paid"), NextHost->CanContinueAfterRewards() && NextHost->ContinueRun());
    return true;
}

#endif
