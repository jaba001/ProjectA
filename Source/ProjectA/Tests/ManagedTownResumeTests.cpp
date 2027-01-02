#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/Development/ManagedCoopProfile.h"
#include "Game/Run/Authority/LocalRunAuthorityStore.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/Run/RunStateSubsystem.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FManagedTownProfileTest, "ProjectA.Run.Managed.TownResume.Profile", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FManagedTownProfileTest::RunTest(const FString& Parameters)
{
    const FString Directory = FPaths::ProjectSavedDir() / TEXT("ManagedCoop");
    const FString Settings = Directory / (FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".ini"));
    FGuid First;
    FGuid Second;
    FRunAccountId Owner;
    FRunAccountId Restored;
    ON_SCOPE_EXIT
    {
        IFileManager::Get().Delete(*(Settings + TEXT(".party")));
        for (FGuid Profile : {First, Second})
        {
            if (Profile.IsValid()) IFileManager::Get().Delete(*(Directory / (Profile.ToString(EGuidFormats::Digits) + TEXT(".profile"))));
        }
    };
    if (!TestTrue(TEXT("격리된 개발 창에 프로필 배정"), ManagedCoopProfile::LoadOrCreate(Settings, First, Owner))) return false;
    if (!TestTrue(TEXT("설정을 다시 읽으면 같은 개발 프로필을 복구"), ManagedCoopProfile::LoadOrCreate(Settings, Second, Restored))) return false;
    TestTrue(TEXT("원래 계정과 프로필 보존"), First == Second && Owner == Restored);
    const FGuid RunId = FGuid::NewGuid();
    const FGuid Ticket = ManagedCoopProfile::Issue(Second, RunId);
    FRunAccountId Assigned;
    TestTrue(TEXT("방의 일회용 참가 정보로 원래 계정 확인"), ManagedCoopProfile::Consume(Ticket, RunId, Assigned) && Assigned == Owner);
    TestFalse(TEXT("같은 참가 정보를 다시 사용할 수 없음"), ManagedCoopProfile::Consume(Ticket, RunId, Assigned));
    const FGuid WrongRoom = ManagedCoopProfile::Issue(First, RunId);
    TestFalse(TEXT("다른 파티 방에서는 거절"), ManagedCoopProfile::Consume(WrongRoom, FGuid::NewGuid(), Assigned));
    TestFalse(TEXT("다른 방에서 거절된 참가 정보 재사용 불가"), ManagedCoopProfile::Consume(WrongRoom, RunId, Assigned));
    TestFalse(TEXT("임의 식별자로 원래 소유자 주장 거절"), ManagedCoopProfile::Consume(FGuid::NewGuid(), RunId, Assigned));
    ManagedCoopProfile::Discard(Ticket);
    ManagedCoopProfile::Discard(WrongRoom);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FManagedTownDiscoveryTest, "ProjectA.Run.Managed.TownResume.Discovery", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FManagedTownDiscoveryTest::RunTest(const FString& Parameters)
{
    const FString Namespace = TEXT("Town_") + FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(26);
    FRunIdentityData Identity;
    Identity.SchemaVersion = URunIdentityLibrary::CurrentSchemaVersion;
    Identity.Origin = ERunIdentityOrigin::LocalDevelopment;
    Identity.HostEpoch = 1;
    Identity.RunId = FGuid::NewGuid();
    TArray<FRunPartyMember> Party;
    for (int32 Index = 0; Index < 3; ++Index)
    {
        auto& Player = Identity.OriginalParticipants.AddDefaulted_GetRef();
        Player.AccountId.Provider = TEXT("Development");
        Player.AccountId.Subject = FGuid::NewGuid().ToString(EGuidFormats::Digits);
        Player.JoinOrdinal = Index + 1;
        auto& Member = Party.AddDefaulted_GetRef();
        Member.OwnerAccountId = Player.AccountId;
        Member.SlotIndex = Index;
        Member.CharacterId = FGuid::NewGuid();
        Member.CharacterName = FText::FromString(FString::Printf(TEXT("여행자 %d"), Index + 1));
        Member.ClassId = TEXT("Archer");
        Member.bCreated = true;
    }
    Identity.HostAccountId = Party[0].OwnerAccountId;
    FText Error;
    TArray<TStrongObjectPtr<UGameInstance>> Instances;
    TArray<TStrongObjectPtr<URunStateSubsystem>> Sessions;
    ON_SCOPE_EXIT
    {
        for (const auto& Run : Sessions) Run->CloseManagedRun();
        const FString Slot = FLocalRunAuthorityStore(Namespace).GetSlotName(Identity.RunId);
        const FString Path = FRunCheckpointStorage::GetSlotPath(Slot);
        for (const TCHAR* Suffix : {TEXT(""), TEXT(".lease"), TEXT(".txn")}) IFileManager::Get().Delete(*(Path + Suffix));
    };
    const auto Session = [&](const FRunAccountId& Account) -> URunStateSubsystem*
    {
        Instances.Emplace(NewObject<UGameInstance>());
        Sessions.Emplace(NewObject<URunStateSubsystem>(Instances.Last().Get()));
        auto* Run = Sessions.Last().Get();
        FLocalDevelopmentCallerContext Context;
        Context.AccountId = Account;
        Context.StoreNamespace = Namespace;
        return Run->ConfigureLocalDevelopmentCaller(Context, Error) ? Run : nullptr;
    };
    auto* Host = Session(Party[0].OwnerAccountId);
    if (!TestNotNull(TEXT("최초 방장"), Host)) return false;
    Host->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    if (!TestTrue(TEXT("세 원래 참가자의 협동 마을 저장 생성"), Host->PartyDefinition && Host->CreateManagedRun(Party, Identity, Error, true))) return false;
    auto* Second = Session(Party[1].OwnerAccountId);
    auto* Third = Session(Party[2].OwnerAccountId);
    FRunAccountId Stranger = Party[1].OwnerAccountId;
    Stranger.Subject = FGuid::NewGuid().ToString(EGuidFormats::Digits);
    auto* Other = Session(Stranger);
    if (!Second || !Third || !Other) return false;
    TestTrue(TEXT("원래 참가자가 아닌 계정의 목록은 비어 있음"), Other->FindManagedTownRuns().IsEmpty());
    const auto Visible = Second->FindManagedTownRuns();
    if (!TestEqual(TEXT("원래 참가자의 목록에 한 건 표시"), Visible.Num(), 1)) return false;
    const auto& Save = Visible[0];
    TestTrue(TEXT("본인 이름과 마을이 표시됨"), Save.CharacterName.EqualTo(Party[1].CharacterName) && !Save.TownName.IsEmpty());
    TestTrue(TEXT("목록 조회 중 실행 권한이나 재개 대상은 바뀌지 않음"), !Second->HasManagedLease() && !Second->GetManagedResumeTarget().IsValid());
    auto Reordered = Save;
    Reordered.Identity.OriginalParticipants.Swap(0, 2);
    const auto Choices = FManagedTownChoice::Build(Reordered, Second->GetLocalCaller(), true);
    if (!TestEqual(TEXT("2번은 참가, 2·3번 협동, 단독 재개를 선택할 수 있음"), Choices.Num(), 3)) return false;
    TestTrue(TEXT("방에 참가는 명단을 바꾸지 않음"), Choices[0].bJoin && Choices[0].Humans.IsEmpty());
    const TArray<FRunAccountId> Expected{Second->GetLocalCaller(), Third->GetLocalCaller()};
    TestTrue(TEXT("최초 번호 순서로 새 방장을 정하고 1번 AI 전환 경고"), Choices[1].Humans == Expected && Choices[1].bConvertsToAI);
    TestTrue(TEXT("단독 전환은 본인 한 명과 AI 전환 경고"), Choices[2].Humans.Num() == 1 && Choices[2].bConvertsToAI);
    TestFalse(TEXT("기존 방이 실행 중이면 승계 불가"), Second->ResumeManagedRun(Save.Stamp, Choices[1].Humans, Error));
    Host->CloseManagedRun();
    TestFalse(TEXT("참가 번호가 더 큰 3번은 같은 명단으로 승계 불가"), Third->ResumeManagedRun(Save.Stamp, Expected, Error));
    if (!TestTrue(TEXT("2번이 파티 저장에서 명시적으로 협동 재개"), Second->ResumeManagedRun(Save.Stamp, Choices[1].Humans, Error))) return false;
    TestTrue(TEXT("접속 완료 전에는 재개 대기"), Second->HasManagedLease() && Second->IsManagedResumePending());
    TestTrue(TEXT("새 방장도 원래 1번의 소유권을 받지 않음"), Second->GetPartyMembers()[0].OwnerAccountId == Party[0].OwnerAccountId);
    TestTrue(TEXT("본인과 원래 3번만 인간 참가"), Second->GetParticipation().HumanParticipants == Expected);
    if (!TestTrue(TEXT("협동 마을 재개 완료"), Second->ConfirmManagedResumeStarted(Error))) return false;
    Second->CloseManagedRun();
    TestFalse(TEXT("오래된 화면에서 새 명단 덮어쓰기 거절"), Host->ResumeManagedRun(Save.Stamp, {Host->GetLocalCaller()}, Error));
    const auto After = Host->FindManagedTownRuns();
    if (!TestEqual(TEXT("원래 소유자는 다시 조회 가능"), After.Num(), 1)) return false;
    TestTrue(TEXT("이미 AI가 된 소유자에게 재참가나 승계 제공 금지"), FManagedTownChoice::Build(After[0], Host->GetLocalCaller(), true).IsEmpty());
    TestFalse(TEXT("실제 저장에서도 AI 소유자의 재참가 거절"), Host->ResumeManagedRun(After[0].Stamp, {Host->GetLocalCaller()}, Error));
    return true;
}

#endif
