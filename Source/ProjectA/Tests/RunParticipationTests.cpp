#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/Run/RunParticipationLibrary.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunParticipationValidationTest, "ProjectA.Recovery.ParticipationValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunParticipationValidationTest::RunTest(const FString& Parameters)
{
    FRunIdentityData Identity;
    Identity.Origin = ERunIdentityOrigin::AccountProvider;
    Identity.RunId = FGuid::NewGuid();
    Identity.HostEpoch = 1;
    TArray<FRunPartyMember> Members;
    FRunParticipationData Participation;
    FText Error;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FRunParticipantData& Participant = Identity.OriginalParticipants.AddDefaulted_GetRef();
        Participant.AccountId.Provider = TEXT("RecoveryFixture");
        Participant.AccountId.Subject = FString::Printf(TEXT("Owner%d"), Index);
        Participation.HumanParticipants.Add(Participant.AccountId);
        FRunPartyMember& Member = Members.AddDefaulted_GetRef();
        Member.SlotIndex = Index;
        Member.CharacterId = FGuid::NewGuid();
        Member.OwnerAccountId = Participant.AccountId;
        Member.bCreated = true;
    }
    Identity.HostAccountId = Identity.OriginalParticipants[0].AccountId;
    TestTrue(TEXT("An all-human roster is structurally valid with Unknown legacy consent"), URunParticipationLibrary::Validate(Participation, Identity, Members, Error));
    Participation.HumanParticipants.Pop();
    TestTrue(TEXT("An omitted original owner needs no prior consent in the AI roster data"), URunParticipationLibrary::Validate(Participation, Identity, Members, Error));
    EPartyControlMode Mode = EPartyControlMode::Human;
    TestTrue(TEXT("Unknown legacy consent resolves the omitted owner's character as AI"), URunParticipationLibrary::ResolveControlMode(Participation, Identity, Members, Members[1].CharacterId, Mode, Error) && Mode == EPartyControlMode::ServerAI);
    Members[1].bPlayerControlled = true;
    TestTrue(TEXT("A single-player selection flag cannot restore an absent cooperative owner to Human"), URunParticipationLibrary::ResolveControlMode(Participation, Identity, Members, Members[1].CharacterId, Mode, Error) && Mode == EPartyControlMode::ServerAI);
    TestTrue(TEXT("An unselected cooperative host retains Human control from the participant roster"), URunParticipationLibrary::ResolveControlMode(Participation, Identity, Members, Members[0].CharacterId, Mode, Error) && Mode == EPartyControlMode::Human);
    Identity.OriginalParticipants[1].AIConsent = ERunAIConsent::Granted;
    Identity.OriginalParticipants[1].ConsentPolicyVersion = 1;
    TestTrue(TEXT("Legacy Granted metadata remains compatible with the AI roster"), URunParticipationLibrary::Validate(Participation, Identity, Members, Error));
    const FRunIdentityData OriginalIdentity = Identity;
    const TArray<FRunPartyMember> OriginalMembers = Members;
    TestTrue(TEXT("AI mode resolves from the original character owner"), URunParticipationLibrary::ResolveControlMode(Participation, Identity, Members, Members[1].CharacterId, Mode, Error) && Mode == EPartyControlMode::ServerAI);
    TestTrue(TEXT("Host character remains Human"), URunParticipationLibrary::ResolveControlMode(Participation, Identity, Members, Members[0].CharacterId, Mode, Error) && Mode == EPartyControlMode::Human);
    Members[0].CurrentHP = 0.0f;
    TestTrue(TEXT("Death does not remove a Human participant from the approved roster"), URunParticipationLibrary::Validate(Participation, Identity, Members, Error) && Participation.HumanParticipants.Contains(Identity.HostAccountId));
    FRunControlModes Modes;
    if (!TestTrue(TEXT("사망한 원주인과 이탈한 동료를 함께 판정"), URunParticipationLibrary::ResolveControlModes(Participation, Identity, Members, Modes, Error))) return false;
    TestEqual(TEXT("생성한 캐릭터마다 조작 방식 하나"), Modes.Num(), 2);
    TestTrue(TEXT("사망한 호스트의 인간 조작 유지"), Modes.Contains(Members[0].CharacterId) && Modes[Members[0].CharacterId] == EPartyControlMode::Human);
    TestTrue(TEXT("싱글 선택 표시가 있는 이탈자는 AI 유지"), Modes.Contains(Members[1].CharacterId) && Modes[Members[1].CharacterId] == EPartyControlMode::ServerAI);
    Members = OriginalMembers;
    FRunParticipationData Invalid = Participation;
    const FRunAccountId DuplicateHuman = Invalid.HumanParticipants[0];
    Invalid.HumanParticipants.Add(DuplicateHuman);
    TestFalse(TEXT("중복 참가자의 조작 방식 일괄 조회 거절"), URunParticipationLibrary::ResolveControlModes(Invalid, Identity, Members, Modes, Error));
    TestTrue(TEXT("검증 실패 시 직전 조작 방식도 폐기"), Modes.IsEmpty() && !Error.IsEmpty());
    TestFalse(TEXT("Duplicate Human entries are rejected"), URunParticipationLibrary::Validate(Invalid, Identity, Members, Error));
    Invalid = Participation;
    Invalid.HumanParticipants[0] = Identity.OriginalParticipants[1].AccountId;
    TestFalse(TEXT("An AI Host cannot own the active session"), URunParticipationLibrary::Validate(Invalid, Identity, Members, Error));
    Invalid = Participation;
    Invalid.HumanParticipants[0].Subject = TEXT("ReplacementPlayer");
    TestFalse(TEXT("A replacement player is not an original participant"), URunParticipationLibrary::Validate(Invalid, Identity, Members, Error));
    Invalid = Participation;
    Invalid.SchemaVersion = 2;
    TestFalse(TEXT("An unsupported participation schema is rejected"), URunParticipationLibrary::Validate(Invalid, Identity, Members, Error));
    Identity.OriginalParticipants[1].AIConsent = ERunAIConsent::Declined;
    TestTrue(TEXT("Legacy Declined metadata also permits the AI roster"), URunParticipationLibrary::Validate(Participation, Identity, Members, Error));
    TestTrue(TEXT("Declined legacy consent resolves the original owner's character as AI"), URunParticipationLibrary::ResolveControlMode(Participation, Identity, Members, Members[1].CharacterId, Mode, Error) && Mode == EPartyControlMode::ServerAI);
    Identity.OriginalParticipants[1].ConsentPolicyVersion = 0;
    TestFalse(TEXT("Legacy consent metadata must still have a valid serialized form"), URunParticipationLibrary::Validate(Participation, Identity, Members, Error));
    Identity = OriginalIdentity;
    Mode = EPartyControlMode::ServerAI;
    TestFalse(TEXT("Unknown character lookup fails"), URunParticipationLibrary::ResolveControlMode(Participation, Identity, Members, FGuid::NewGuid(), Mode, Error));
    TestTrue(TEXT("Failed lookup does not publish a replacement mode"), Mode == EPartyControlMode::ServerAI);

    TArray<uint8> Bytes;
    {
        FMemoryWriter Writer(Bytes);
        FObjectAndNameAsStringProxyArchive Archive(Writer, false);
        FRunParticipationData::StaticStruct()->SerializeItem(Archive, &Participation, nullptr);
    }
    FRunParticipationData Restored;
    {
        FMemoryReader Reader(Bytes);
        FObjectAndNameAsStringProxyArchive Archive(Reader, true);
        FRunParticipationData::StaticStruct()->SerializeItem(Archive, &Restored, nullptr);
    }
    TestTrue(TEXT("Native struct serialization preserves the complete participation roster"), FRunParticipationData::StaticStruct()->CompareScriptStruct(&Restored, &Participation, 0));
    TestTrue(TEXT("The restored AI roster retains the same owner mapping"), URunParticipationLibrary::ResolveControlMode(Restored, Identity, Members, Members[1].CharacterId, Mode, Error) && Mode == EPartyControlMode::ServerAI);
    TestTrue(TEXT("Validation and serialization do not change Run, Host or legacy consent metadata"), FRunIdentityData::StaticStruct()->CompareScriptStruct(&Identity, &OriginalIdentity, 0));
    for (int32 Index = 0; Index < Members.Num(); ++Index)
    {
        TestTrue(TEXT("Validation and serialization never transfer a character"), FRunPartyMember::StaticStruct()->CompareScriptStruct(&Members[Index], &OriginalMembers[Index], 0));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunNewCoopRosterTest, "ProjectA.Recovery.NewCoopRoster", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunNewCoopRosterTest::RunTest(const FString& Parameters)
{
    FText Error;
    for (int32 ParticipantCount = 1; ParticipantCount <= 4; ++ParticipantCount)
    {
        FRunIdentityData Identity;
        Identity.SchemaVersion = URunIdentityLibrary::CurrentSchemaVersion;
        Identity.Origin = ERunIdentityOrigin::LocalDevelopment;
        Identity.RunId = FGuid::NewGuid();
        Identity.HostEpoch = 1;
        FRunParticipationData Participation;
        TArray<FRunPartyMember> Members;
        for (int32 Index = 0; Index < ParticipantCount; ++Index)
        {
            FRunParticipantData& Participant = Identity.OriginalParticipants.AddDefaulted_GetRef();
            Participant.AccountId.Provider = TEXT("Development");
            Participant.AccountId.Subject = FString::Printf(TEXT("NewRosterOwner%d"), Index + 1);
            Participant.JoinOrdinal = Index + 1;
            Participation.HumanParticipants.Add(Participant.AccountId);
            FRunPartyMember& Member = Members.AddDefaulted_GetRef();
            Member.SlotIndex = 3 - Index;
            Member.CharacterId = FGuid::NewGuid();
            Member.OwnerAccountId = Participant.AccountId;
            Member.bCreated = true;
        }
        Identity.HostAccountId = Identity.OriginalParticipants[0].AccountId;
        const FRunIdentityData OriginalIdentity = Identity;
        const TArray<FRunPartyMember> OriginalMembers = Members;
        TestTrue(TEXT("One character per original participant is accepted regardless of slot order"), URunParticipationLibrary::ValidateNewRunRoster(Identity, Members, Error));
        TestTrue(TEXT("Creation validation preserves original participant numbers and Host"), FRunIdentityData::StaticStruct()->CompareScriptStruct(&Identity, &OriginalIdentity, 0));
        for (int32 Index = 0; Index < Members.Num(); ++Index)
        {
            TestTrue(TEXT("Creation validation never remaps character ownership or slots"), FRunPartyMember::StaticStruct()->CompareScriptStruct(&Members[Index], &OriginalMembers[Index], 0));
        }
        if (ParticipantCount < 4)
        {
            for (int32 Slot = 0; Slot < 4 - ParticipantCount; ++Slot)
            {
                FRunPartyMember& Empty = Members.AddDefaulted_GetRef();
                Empty.SlotIndex = Slot;
            }
            TestTrue(TEXT("Unoccupied character slots remain empty instead of requiring extra AI"), URunParticipationLibrary::ValidateNewRunRoster(Identity, Members, Error));
            for (int32 Index = ParticipantCount; Index < Members.Num(); ++Index)
            {
                Members[Index].bCreated = true;
                Members[Index].CharacterId = FGuid::NewGuid();
                Members[Index].OwnerAccountId = Identity.HostAccountId;
            }
            TestTrue(TEXT("Older identity validation continues to accept additional characters owned by an original participant"), URunIdentityLibrary::ValidateIdentity(Identity, Members, Error));
            TestTrue(TEXT("Existing participation validation preserves compatible older roster layouts"), URunParticipationLibrary::Validate(Participation, Identity, Members, Error));
            TestEqual(TEXT("New cooperative runs reject extra characters while standalone parties retain up to four"), URunParticipationLibrary::ValidateNewRunRoster(Identity, Members, Error), ParticipantCount == 1);
        }
        Members = OriginalMembers;
        if (ParticipantCount > 1)
        {
            Members[1].OwnerAccountId = Identity.HostAccountId;
            TestFalse(TEXT("Matching counts cannot hide a missing original character owner"), URunParticipationLibrary::ValidateNewRunRoster(Identity, Members, Error));
            Members = OriginalMembers;
            Members[1].CharacterId = Members[0].CharacterId;
            TestFalse(TEXT("One character per participant still requires unique character identities"), URunParticipationLibrary::ValidateNewRunRoster(Identity, Members, Error));
        }
    }
    return true;
}

#endif
