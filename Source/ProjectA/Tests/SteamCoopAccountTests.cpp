#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/Online/SteamDevelopmentSubsystem.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSteamCoopAccountTest, "ProjectA.Run.Coop.SteamAccounts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSteamCoopAccountTest::RunTest(const FString& Parameters)
{
    const FString First(TEXT("76561197960265729"));
    const FString Second(TEXT("76561197960265730"));
    TestTrue(TEXT("전송 계층과 로그인의 Steam ID가 같으면 허용"), USteamDevelopmentSubsystem::IsSameIdentity(First, First));
    TestFalse(TEXT("다른 사람의 Steam ID 주장 거절"), USteamDevelopmentSubsystem::IsSameIdentity(First, Second));
    TestFalse(TEXT("IP 연결의 Steam ID 주장 거절"), USteamDevelopmentSubsystem::IsSameIdentity(TEXT("127.0.0.1"), First));
    TestFalse(TEXT("빈 신원 거절"), USteamDevelopmentSubsystem::IsSameIdentity(FString(), FString()));
    TestFalse(TEXT("무효 Steam ID 거절"), USteamDevelopmentSubsystem::IsSameIdentity(TEXT("0"), TEXT("0")));

    FRunIdentityData Identity;
    Identity.SchemaVersion = URunIdentityLibrary::CurrentSchemaVersion;
    Identity.Origin = ERunIdentityOrigin::AccountProvider;
    Identity.RunId = FGuid::NewGuid();
    Identity.HostEpoch = 1;
    TArray<FRunPartyMember> Party;
    for (const FString& SteamId : {First, Second})
    {
        FRunParticipantData& Participant = Identity.OriginalParticipants.AddDefaulted_GetRef();
        Participant.AccountId = USteamDevelopmentSubsystem::MakeAccount(SteamId);
        Participant.JoinOrdinal = Identity.OriginalParticipants.Num();
        FRunPartyMember& Member = Party.AddDefaulted_GetRef();
        Member.SlotIndex = Party.Num() - 1;
        Member.CharacterName = FText::FromString(TEXT("Steam Archer"));
        Member.ClassId = TEXT("Archer");
        Member.bCreated = true;
        Member.CharacterId = FGuid::NewGuid();
        Member.OwnerAccountId = Participant.AccountId;
    }
    const FRunAccountId Host = Identity.OriginalParticipants[0].AccountId;
    const FRunAccountId Guest = Identity.OriginalParticipants[1].AccountId;
    Identity.HostAccountId = Host;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
    TStrongObjectPtr<URunStateSubsystem> Run(NewObject<URunStateSubsystem>(Instance.Get()));
    Run->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    const FString Slot = TEXT("ProjectA_Automation_SteamCoop_") + Identity.RunId.ToString(EGuidFormats::Digits);
    ON_SCOPE_EXIT
    {
        UGameplayStatics::DeleteGameInSlot(Slot, 0);
    };
    Run->EnableCheckpointSaving(Slot);
    FText Error;
    if (!TestTrue(TEXT("Steam 계정 두 명의 협동 마을 시작과 저장"), Run->PartyDefinition && Run->InitializeRunWithIdentity(Party, Identity, Error, true)))
    {
        AddError(Error.ToString());
        return false;
    }
    TestTrue(TEXT("개인 마을과 인간 참가자 명단 적용"), Run->UsesPersonalTown() && Run->GetParticipation().HumanParticipants == TArray<FRunAccountId>({Host, Guest}));
    TestTrue(TEXT("연결이 끊기면 마을 대기"), Run->SuspendTownFor(Guest) && Run->IsTownPaused());
    TestTrue(TEXT("AI 전환 전까지 원래 계정의 자리를 유지"), Run->GetMissingTownAccounts().Contains(Guest));
    TestFalse(TEXT("방장이 아닌 계정의 AI 전환 거절"), Run->ConvertMissingToAI(Guest, Guest, Error));
    if (!TestTrue(TEXT("방장이 AI 전환을 확정"), Run->ConvertMissingToAI(Host, Guest, Error))) AddError(Error.ToString());
    TestTrue(TEXT("전환 후 방장만 인간으로 남고 소유권은 유지"), Run->GetParticipation().HumanParticipants == TArray<FRunAccountId>({Host}) && Run->GetPartyMembers()[1].OwnerAccountId == Guest);
    return true;
}

#endif
