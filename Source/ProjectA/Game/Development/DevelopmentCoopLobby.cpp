#include "Game/Development/DevelopmentCoopLobby.h"

#include "Controller/GameplayPlayerController.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/Development/DevelopmentCoopSubsystem.h"
#include "Game/Development/ManagedCoopProfile.h"
#include "Game/Encounter/EncounterManager.h"
#include "Game/GameModes/GameplayGameModeBase.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Game/GameState/GameplayGameState.h"
#include "Game/Run/RunStateSubsystem.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"

ADevelopmentCoopLobby::ADevelopmentCoopLobby()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    SetNetUpdateFrequency(10.0f);
}

void ADevelopmentCoopLobby::Publish()
{
    ForceNetUpdate();
    OnRep_Lobby();
}

void ADevelopmentCoopLobby::OnRep_Lobby()
{
    if (AGameplayGameState* State = GetWorld()->GetGameState<AGameplayGameState>()) State->OnGameplayViewChanged.Broadcast();
}

void ADevelopmentCoopLobby::InitializeLobby(int32 Capacity, const FRunAccountId& SteamHost)
{
    if (!HasAuthority() || !UDevelopmentCoopSubsystem::IsAvailable() || Capacity < 2 || Capacity > 4 || !Members.IsEmpty()) return;
    Members.SetNum(Capacity);
    Connections.SetNum(Capacity);
    Message = NSLOCTEXT("DevelopmentCoopLobbyText", "M_155696C3", "모든 참가자가 준비하면 Host가 시작합니다. 캐릭터는 각자 궁수 1명입니다.");
    if (!SteamHost.IsEmpty())
    {
        bSteamRoom = true;
        Accounts.SetNum(Capacity);
        Accounts[0] = SteamHost;
        Message = FText::FromString(TEXT("Steam 친구를 초대해 주세요. 모두 준비하면 방장이 시작합니다. 캐릭터는 각자 궁수 1명입니다."));
    }
    else if (GetGameInstance()->GetSubsystem<UDevelopmentCoopSubsystem>()->UsesManagedRooms())
    {
        URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
        Accounts.SetNum(Capacity);
        Accounts[0] = Run->GetLocalCaller();
        Message = FText::FromString(TEXT("파티 저장 사용 중 · 각자 다른 개발 프로필로 참가해 준비해 주세요."));
        if (Run->IsManagedResumePending() && Run->HasManagedLease())
        {
            bStarted = true;
            for (const FRunParticipantData& Entry : Run->GetRunIdentity().OriginalParticipants)
            {
                const int32 Index = Entry.JoinOrdinal - 1;
                if (!Accounts.IsValidIndex(Index)) continue;
                Accounts[Index] = Entry.AccountId;
                Members[Index].bAssigned = Run->GetParticipation().HumanParticipants.Contains(Entry.AccountId);
            }
            Message = FText::FromString(TEXT("저장된 파티의 원래 참가자를 기다리고 있습니다."));
        }
    }
    Publish();
}

int32 ADevelopmentCoopLobby::FindParticipant(const AGameplayPlayerController* Controller) const
{
    if (!Controller) return INDEX_NONE;
    return Connections.IndexOfByPredicate([Controller](const TWeakObjectPtr<AGameplayPlayerController>& Entry) { return Entry.Get() == Controller; });
}

bool ADevelopmentCoopLobby::CanAdmit() const
{
    if (!UDevelopmentCoopSubsystem::IsAvailable() || bClosed) return false;
    if (!bStarted) return NextOrdinal <= Members.Num();
    const URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    if (Run && Run->IsManagedResumePending())
    {
        return Members.ContainsByPredicate([](const FDevelopmentCoopMember& Member) { return Member.bAssigned && !Member.bConnected; });
    }
    return Run && !Run->GetMissingTownAccounts().IsEmpty();
}

bool ADevelopmentCoopLobby::AddParticipant(AGameplayPlayerController* Controller)
{
    if (!HasAuthority() || !UDevelopmentCoopSubsystem::IsAvailable() || bClosed
        || !Controller || Controller->GetWorld() != GetWorld() || !Controller->PlayerState) return false;
    if (FindParticipant(Controller) != INDEX_NONE) return true;
    if (bStarted && (!IsManagedRoom() || !Controller->IsLocalController())) return false;
    const int32 HostIndex = IsManagedRoom() ? Accounts.IndexOfByKey(GetGameInstance()->GetSubsystem<URunStateSubsystem>()->GetLocalCaller()) : 0;
    const int32 Index = Controller->IsLocalController() ? HostIndex : NextOrdinal - 1;
    if (!Members.IsValidIndex(Index) || Members[Index].bConnected) return false;
    if (!Controller->IsLocalController()) ++NextOrdinal;
    Connections[Index] = Controller;
    Members[Index].PlayerId = Controller->PlayerState->GetPlayerId();
    Members[Index].bAssigned = Members[Index].bConnected = true;
    Members[Index].bVerified = bSteamRoom && Controller->IsLocalController();
    if (IsManagedRoom() && !Controller->IsLocalController()) Controller->ClientRequestTownReconnect(FGuid());
    Publish();
    return true;
}

bool ADevelopmentCoopLobby::HasSteamAccount(const AGameplayPlayerController* Controller) const
{
    const int32 Index = FindParticipant(Controller);
    return bSteamRoom && Accounts.IsValidIndex(Index) && !Accounts[Index].IsEmpty();
}

bool ADevelopmentCoopLobby::CanAdmitSteam(const FRunAccountId& Account) const
{
    if (!bSteamRoom || Account.IsEmpty() || !CanAdmit()) return false;
    return bStarted ? GetGameInstance()->GetSubsystem<URunStateSubsystem>()->GetMissingTownAccounts().Contains(Account) : !Accounts.Contains(Account);
}

bool ADevelopmentCoopLobby::AcceptSteamAccount(AGameplayPlayerController* Controller, const FRunAccountId& Account)
{
    if (!HasAuthority() || !Controller
        || !Controller->PlayerState || Controller->IsLocalController()) return false;
    int32 Index = FindParticipant(Controller);
    if (HasSteamAccount(Controller)) return Accounts[Index] == Account;
    if (!bSteamRoom || bClosed || Account.IsEmpty()) return false;
    if (!bStarted)
    {
        if (Index == INDEX_NONE || Accounts.Contains(Account)) return false;
        Accounts[Index] = Account;
        Members[Index].bVerified = true;
        Publish();
        return true;
    }
    // Return to the seat this account owned when the Run started, whatever the arrival order is.
    // 도착 순서와 관계없이 Run 시작 때 이 계정이 소유한 자리로 돌아갑니다.
    Index = Accounts.IndexOfByKey(Account);
    AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
    if (!Mode || !CanAdmitSteam(Account)
        || !Connections.IsValidIndex(Index) || Connections[Index].IsValid()
        || !Mode->AssignRunParticipant(Controller, Account)) return false;
    Connections[Index] = Controller;
    Members[Index].PlayerId = Controller->PlayerState->GetPlayerId();
    Members[Index].bConnected = Members[Index].bVerified = true;
    Publish();
    return true;
}

bool ADevelopmentCoopLobby::RejoinTown(AGameplayPlayerController* Controller, FGuid Key)
{
    if (bSteamRoom) return false;
    if (IsManagedRoom()) return AcceptManagedProfile(Controller, Key);
    if (!HasAuthority()
        || !bStarted
        || !CanAdmit()
        || !Controller
        || !Controller->PlayerState
        || Controller->IsLocalController()
        || !Key.IsValid()) return false;
    const int32 Index = ConnectionKeys.IndexOfByKey(Key);
    URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
    if (!Members.IsValidIndex(Index)
        || Connections[Index].IsValid()
        || !Mode
        || !Run->GetRunIdentity().OriginalParticipants.IsValidIndex(Index)) return false;
    const FRunAccountId& Account = Run->GetRunIdentity().OriginalParticipants[Index].AccountId;
    if (!Run->GetMissingTownAccounts().Contains(Account) || !Mode->AssignRunParticipant(Controller, Account)) return false;
    Members[Index].PlayerId = Controller->PlayerState->GetPlayerId();
    Members[Index].bConnected = true;
    Connections[Index] = Controller;
    Publish();
    return true;
}

bool ADevelopmentCoopLobby::AcceptManagedProfile(AGameplayPlayerController* Controller, FGuid Ticket)
{
    if (!HasAuthority() || bClosed || !Controller
        || !Controller->PlayerState || Controller->IsLocalController()) return false;
    URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    FRunAccountId Account;
    const FGuid RunId = bStarted ? Run->GetRunIdentity().RunId : FGuid();
    if (!ManagedCoopProfile::Consume(Ticket, RunId, Account)) return false;
    if (!bStarted)
    {
        const int32 Index = FindParticipant(Controller);
        if (!Accounts.IsValidIndex(Index) || !Accounts[Index].IsEmpty() || Accounts.Contains(Account)) return false;
        Accounts[Index] = Account;
        Publish();
        return true;
    }
    // Rejoin by the approved original account. Arrival order does not select a character or a Host.
    // 승인된 원래 계정으로 복귀합니다. 접속 순서로 캐릭터나 방장을 정하지 않습니다.
    const int32 Index = Accounts.IndexOfByKey(Account);
    AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
    if (!Mode || !Run->HasManagedLease() || !Connections.IsValidIndex(Index)
        || Connections[Index].IsValid() || !Run->GetParticipation().HumanParticipants.Contains(Account)
        || (!Run->IsManagedResumePending() && !Run->GetMissingTownAccounts().Contains(Account))
        || !Mode->AssignRunParticipant(Controller, Account)) return false;
    Connections[Index] = Controller;
    Members[Index].PlayerId = Controller->PlayerState->GetPlayerId();
    Members[Index].bConnected = true;
    Publish();
    return true;
}

void ADevelopmentCoopLobby::RefreshManagedWait()
{
    URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    if (!HasAuthority() || !IsManagedRoom() || !Run->IsManagedResumePending()) return;
    AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
    if (!Mode || !Mode->GetEncounterManager()) return;
    FText Error;
    if (Mode->ValidateManagedRunConnections(Error))
    {
        Message = Mode->GetEncounterManager()->ResumeManagedGameplay(Error) ? FText::FromString(TEXT("파티 저장에서 이어갑니다.")) : Error;
    }
    else
    {
        TArray<FString> Missing;
        for (int32 Index = 0; Index < Members.Num(); ++Index)
        {
            if (Members[Index].bAssigned && !Members[Index].bConnected) Missing.Add(FString::Printf(TEXT("%d번"), Index + 1));
        }
        Message = FText::FromString(TEXT("파티 저장에서 참가 대기 중 · ") + FString::Join(Missing, TEXT(", ")));
    }
    Publish();
}

void ADevelopmentCoopLobby::RemoveParticipant(AGameplayPlayerController* Controller)
{
    if (!HasAuthority()) return;
    const int32 Index = FindParticipant(Controller);
    if (Index == INDEX_NONE) return;
    if (bSteamRoom && !bStarted && Index > 0)
    {
        // No Run exists yet, so free the seat and keep the remaining join order for later friends.
        // 아직 Run이 없으므로 자리를 비우고 남은 합류 순서를 유지해 다른 친구를 받을 수 있게 합니다.
        Connections.RemoveAt(Index);
        Connections.AddDefaulted();
        Accounts.RemoveAt(Index);
        Accounts.AddDefaulted();
        Members.RemoveAt(Index);
        Members.AddDefaulted();
        --NextOrdinal;
        Publish();
        return;
    }
    Connections[Index].Reset();
    Members[Index].bConnected = Members[Index].bReady = false;
    if (IsManagedRoom() && GetGameInstance()->GetSubsystem<URunStateSubsystem>()->IsManagedResumePending())
    {
        RefreshManagedWait();
        return;
    }
    if (bStarted && GetGameInstance()->GetSubsystem<URunStateSubsystem>()->IsTownPaused())
    {
        Publish();
        return;
    }
    bClosed = true;
    Message = NSLOCTEXT("DevelopmentCoopLobbyText", "M_6CD158B5", "참가자가 나갔습니다. 자동 Host 승계·AI 전환·대체 참가는 하지 않습니다. 메뉴로 나가 새 방을 만들어 주세요.");
    Publish();
}

bool ADevelopmentCoopLobby::CanStart() const
{
    if (Accounts.ContainsByPredicate([](const FRunAccountId& Account) { return Account.IsEmpty(); })) return false;
    return !bStarted && !bClosed && Members.Num() >= 2 && Members.Num() <= 4 && !Members.ContainsByPredicate([](const FDevelopmentCoopMember& Member) { return !Member.bConnected || !Member.bReady; });
}

bool ADevelopmentCoopLobby::IsRunPlayable() const
{
    if (!bStarted || bClosed) return false;
    const URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    return Run && !Run->IsTownPaused() && !Run->IsManagedResumePending();
}

void ADevelopmentCoopLobby::SetReady(AGameplayPlayerController* Controller, bool bReady)
{
    if (!HasAuthority() || !UDevelopmentCoopSubsystem::IsAvailable() || bStarted || bClosed) return;
    const int32 Index = FindParticipant(Controller);
    if (Index == INDEX_NONE || !Members[Index].bConnected) return;
    Members[Index].bReady = bReady;
    Publish();
}

bool ADevelopmentCoopLobby::Start(AGameplayPlayerController* Controller)
{
    if (!HasAuthority() || !UDevelopmentCoopSubsystem::IsAvailable() || !Controller || !Controller->IsLocalController() || FindParticipant(Controller) != 0 || !CanStart() || GetNetMode() != NM_ListenServer) return false;
    AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
    URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    FProfessionDefinition Profession;
    // Development co-op gives every participant this one class; the validation and the party share it.
    // 개발용 협동은 모든 참가자에게 이 직업 하나를 주며 검증과 파티 구성이 같은 값을 씁니다.
    const FName DevelopmentCoopClassId(TEXT("Archer"));
    if (!Mode || !Mode->GetEncounterManager() || !Mode->PartyDefinition || !Mode->PartyDefinition->ResolveProfession(DevelopmentCoopClassId, Profession) || !Run || Run->IsManagedRun())
    {
        Message = NSLOCTEXT("DevelopmentCoopLobbyText", "M_6B8877D5", "Gameplay와 궁수 파티 설정을 확인해 주세요.");
        Publish();
        return false;
    }
    for (const TWeakObjectPtr<AGameplayPlayerController>& Connection : Connections) if (!Connection.IsValid()) return false;
    FRunIdentityData Identity;
    Identity.SchemaVersion = URunIdentityLibrary::CurrentSchemaVersion;
    Identity.Origin = bSteamRoom ? ERunIdentityOrigin::AccountProvider : ERunIdentityOrigin::LocalDevelopment;
    Identity.RunId = FGuid::NewGuid();
    Identity.HostEpoch = 1;
    TArray<FRunPartyMember> Party;
    for (int32 Index = 0; Index < Members.Num(); ++Index)
    {
        FRunParticipantData& Participant = Identity.OriginalParticipants.AddDefaulted_GetRef();
        Participant.JoinOrdinal = Index + 1;
        if (bSteamRoom || IsManagedRoom()) Participant.AccountId = Accounts[Index];
        else
        {
            Participant.AccountId.Provider = TEXT("Development");
            Participant.AccountId.Subject = Identity.RunId.ToString(EGuidFormats::Digits) + FString::Printf(TEXT("_%d"), Index + 1);
        }
        FRunPartyMember& Member = Party.AddDefaulted_GetRef();
        Member.SlotIndex = Index;
        Member.bCreated = true;
        Member.CharacterId = FGuid::NewGuid();
        Member.OwnerAccountId = Participant.AccountId;
        Member.ClassId = DevelopmentCoopClassId;
        Member.CharacterName = FText::FromString(FString::Printf(TEXT("Player %d"), Index + 1));
    }
    Identity.HostAccountId = Identity.OriginalParticipants[0].AccountId;
    Run->PartyDefinition = Mode->PartyDefinition;
    if (!IsManagedRoom()) Run->EnableCheckpointSaving((bSteamRoom ? TEXT("ProjectA_SteamCoop_") : TEXT("ProjectA_DevCoop_")) + Identity.RunId.ToString(EGuidFormats::Digits));
    const bool bCreated = IsManagedRoom() ? Run->CreateManagedRun(Party, Identity, Message, true) : Run->InitializeRunWithIdentity(Party, Identity, Message, true);
    if (!bCreated)
    {
        Publish();
        return false;
    }
    for (int32 Index = 0; Index < Members.Num(); ++Index)
    {
        if (!Mode->AssignRunParticipant(Connections[Index].Get(), Identity.OriginalParticipants[Index].AccountId))
        {
            bClosed = true;
            Message = NSLOCTEXT("DevelopmentCoopLobbyText", "M_E9A0FBDC", "참가자 배정에 실패했습니다. 메뉴로 나가 새 방을 만들어 주세요.");
            Publish();
            return false;
        }
    }
    bStarted = true;
    ConnectionKeys.SetNum(Members.Num());
    for (int32 Index = 1; !bSteamRoom && !IsManagedRoom() && Index < Members.Num(); ++Index)
    {
        ConnectionKeys[Index] = FGuid::NewGuid();
        Connections[Index]->ClientRememberTownConnection(Identity.RunId, ConnectionKeys[Index]);
    }
    Message = FText::FromString(TEXT("건물과 보상은 각자 · 퀘스트는 투표 · PvP 조기 출발은 전원 준비"));
    Publish();
    return true;
}

void ADevelopmentCoopLobby::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ADevelopmentCoopLobby, Members);
    DOREPLIFETIME(ADevelopmentCoopLobby, bStarted);
    DOREPLIFETIME(ADevelopmentCoopLobby, Message);
    DOREPLIFETIME(ADevelopmentCoopLobby, bClosed);
    DOREPLIFETIME(ADevelopmentCoopLobby, bSteamRoom);
}
