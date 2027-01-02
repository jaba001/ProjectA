#include "Game/Online/SteamDevelopmentSubsystem.h"

#include "Controller/MainMenuPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "Game/Development/DevelopmentCoopSubsystem.h"
#include "Game/Run/RunIdentityTypes.h"
#include "Game/Run/RunStateSubsystem.h"
#include "GameFramework/PlayerState.h"
#include "Interfaces/OnlineExternalUIInterface.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "Interfaces/OnlineFriendsInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "OnlineSubsystem.h"
#include "Online/OnlineSessionNames.h"
#include "TimerManager.h"
#if PROJECTA_WITH_STEAM_DEV
#include "OnlineAuthInterfaceUtilsSteam.h"
#include "OnlineSubsystemSteam.h"
#endif

namespace
{
    const FName RoomKey(TEXT("PROJECTA_ROOM"));
    const FString RoomValue(TEXT("ProjectA.SteamDev.480.v2"));
    const FString DriverPath(TEXT("/Script/SteamSockets.SteamSocketsNetDriver"));
    const FName MenuMap(TEXT("/Game/User_JeHoon/LEVEL/Core/MainMenu"));
    const FName TownMap(TEXT("/Game/User_JeHoon/LEVEL/Core/Town"));
    const FName SteamIdType(TEXT("STEAM"));
    const FString SearchFriendList = EFriendsLists::ToString(EFriendsLists::InGamePlayers);
}

bool USteamDevelopmentSubsystem::IsRequested()
{
#if PROJECTA_WITH_STEAM_DEV
    return !IsRunningCommandlet() && IsRunningGame() && FParse::Param(FCommandLine::Get(), TEXT("ProjectASteamDev")) && FConfigCacheIni::GetCustomConfigString() == TEXT("SteamDev");
#else
    return false;
#endif
}

void USteamDevelopmentSubsystem::SetStatus(const FString& Message)
{
    Status = FText::FromString(Message);
}

void USteamDevelopmentSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (!IsRequested()) return;
    SetStatus(TEXT("Steam 협동을 준비하지 못했습니다. Steam 로그인과 별도 개발 설정을 확인해 주세요."));
#if PROJECTA_WITH_STEAM_DEV
    Steam = IOnlineSubsystem::Get(TEXT("STEAM"));
    if (!Steam || Steam->GetAppId() != TEXT("480")) return;
    Sessions = Steam->GetSessionInterface();
    const IOnlineIdentityPtr Identity = Steam->GetIdentityInterface();
    if (!Sessions || !Identity || Identity->GetLoginStatus(0) != ELoginStatus::LoggedIn) return;
    LocalId = Identity->GetUniquePlayerId(0);
    if (!LocalId || !LocalId->IsValid() || LocalId->GetType() != SteamIdType) return;
    const FOnlineAuthSteamUtilsPtr Auth = static_cast<FOnlineSubsystemSteam*>(Steam)->GetAuthInterfaceUtils();
    if (!Auth || !Auth->IsSteamAuthEnabled() || Auth->OnAuthenticationResultDelegate.IsBound() || Auth->OnAuthenticationResultWithCodeDelegate.IsBound() || Auth->OverrideFailureDelegate.IsBound())
    {
        SetStatus(TEXT("SteamAuth가 꺼져 있거나 다른 인증 처리기가 사용 중이라 Steam 방을 열 수 없습니다."));
        return;
    }
    // Observe the official verdict without replacing SteamAuth's default failure kick.
    // SteamAuth의 기본 실패 추방을 대체하지 않고 공식 판정만 관측합니다.
    Auth->OnAuthenticationResultDelegate.BindUObject(this, &USteamDevelopmentSubsystem::HandleAuthentication);
    bOwnsAuthenticationDelegate = true;
    InviteHandle = Sessions->AddOnSessionUserInviteAcceptedDelegate_Handle(FOnSessionUserInviteAcceptedDelegate::CreateUObject(this, &USteamDevelopmentSubsystem::HandleInvite));
    if (GEngine)
    {
        NetworkHandle = GEngine->OnNetworkFailure().AddUObject(this, &USteamDevelopmentSubsystem::HandleNetworkFailure);
        TravelHandle = GEngine->OnTravelFailure().AddUObject(this, &USteamDevelopmentSubsystem::HandleTravelFailure);
    }
    SetStatus(TEXT("Steam 친구와 함께할 방을 만들거나 찾아 주세요."));
#endif
}

void USteamDevelopmentSubsystem::ClearSessionDelegates()
{
    if (!Sessions) return;
    Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
    Sessions->ClearOnFindFriendSessionCompleteDelegate_Handle(0, FindHandle);
    Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
    Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
    CreateHandle.Reset();
    FindHandle.Reset();
    JoinHandle.Reset();
    DestroyHandle.Reset();
}

// Reloading the menu while it is already open would close the multiplayer screen.
// 이미 메뉴에 있으면 다시 열지 않아 멀티플레이 화면을 유지합니다.
void USteamDevelopmentSubsystem::ReturnToMenu()
{
    if (GetWorld() && !Cast<AMainMenuPlayerController>(GetGameInstance()->GetFirstLocalPlayerController())) UGameplayStatics::OpenLevel(GetGameInstance(), MenuMap, true);
}

// Drop session ownership after a failed create/join and run any Leave deferred while busy.
// 생성·참가 실패 후 세션 소유를 해제하고 요청 중 보류된 나가기를 처리합니다.
void USteamDevelopmentSubsystem::ResetAfterRequestFailure()
{
    if (!HasSession())
    {
        bOwnsSession = false;
        SessionCapacity = 0;
    }
    if (bLeaveRequested) Leave();
}

void USteamDevelopmentSubsystem::Deinitialize()
{
    const bool bFinding = Operation == EOperation::Finding && bFriendRequestPending;
    Operation = EOperation::Idle;
    bFriendRequestPending = false;
    SearchFriends.Reset();
    ClearSessionDelegates();
    if (Sessions)
    {
        Sessions->ClearOnSessionUserInviteAcceptedDelegate_Handle(InviteHandle);
        if (bFinding) Sessions->CancelFindSessions();
        if (HasSession()) Sessions->DestroySession(NAME_GameSession);
    }
#if PROJECTA_WITH_STEAM_DEV
    if (bOwnsAuthenticationDelegate && Steam && IOnlineSubsystem::IsLoaded(TEXT("STEAM")))
    {
        const FOnlineAuthSteamUtilsPtr Auth = static_cast<FOnlineSubsystemSteam*>(Steam)->GetAuthInterfaceUtils();
        if (Auth && Auth->OnAuthenticationResultDelegate.IsBoundToObject(this)) Auth->OnAuthenticationResultDelegate.Unbind();
    }
#endif
    if (GEngine)
    {
        GEngine->OnNetworkFailure().Remove(NetworkHandle);
        GEngine->OnTravelFailure().Remove(TravelHandle);
    }
    Sessions.Reset();
    Steam = nullptr;
    Super::Deinitialize();
}

bool USteamDevelopmentSubsystem::IsReady() const
{
    if (!IsRequested() || !Steam || Steam->GetAppId() != TEXT("480") || !Sessions || !LocalId || !LocalId->IsValid() || !bOwnsAuthenticationDelegate || !GEngine) return false;
    const IOnlineIdentityPtr Identity = Steam->GetIdentityInterface();
    const FUniqueNetIdPtr CurrentId = Identity ? Identity->GetUniquePlayerId(0) : nullptr;
    const FNetDriverDefinition* Driver = GEngine->NetDriverDefinitions.FindByPredicate([](const FNetDriverDefinition& Entry) { return Entry.DefName == NAME_GameNetDriver; });
    return Identity && Identity->GetLoginStatus(0) == ELoginStatus::LoggedIn && CurrentId && *CurrentId == *LocalId && Driver && Driver->DriverClassName.ToString() == DriverPath && Driver->DriverClassNameFallback.ToString() == DriverPath;
}

FString USteamDevelopmentSubsystem::GetLocalNickname() const
{
    if (!IsReady()) return FString();
    return Steam->GetIdentityInterface()->GetPlayerNickname(0).TrimStartAndEnd();
}

bool USteamDevelopmentSubsystem::HasSession() const
{
    return bOwnsSession && Sessions && Sessions->GetNamedSession(NAME_GameSession);
}

bool USteamDevelopmentSubsystem::CanBegin(APlayerController* Controller)
{
    const URunStateSubsystem* Run = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    const UDevelopmentCoopSubsystem* LocalCoop = GetGameInstance()->GetSubsystem<UDevelopmentCoopSubsystem>();
    if (!IsReady() || IsBusy() || Sessions->GetNamedSession(NAME_GameSession) || !Cast<AMainMenuPlayerController>(Controller) || !Controller->IsLocalController() || Controller->GetGameInstance() != GetGameInstance() || Controller->GetNetMode() != NM_Standalone || !Run || Run->GetPhase() != ERunPhase::None || Run->IsManagedRun() || Run->HasManagedLease() || (LocalCoop && LocalCoop->IsPending()))
    {
        SetStatus(TEXT("Steam 로그인·480·SteamSockets 설정과 빈 메인메뉴가 필요합니다. 진행 중 Run이나 기존 방을 대체하지 않습니다."));
        return false;
    }
    RequestController = Controller;
    bLeaveRequested = false;
    EndReason.Reset();
    return true;
}

bool USteamDevelopmentSubsystem::Host(APlayerController* Controller, int32 Capacity)
{
    if (!CanBegin(Controller)) return false;
    if (Capacity < 2 || Capacity > 4)
    {
        SetStatus(TEXT("협동 인원은 2~4명입니다."));
        return false;
    }
    FOnlineSessionSettings Settings;
    Settings.NumPublicConnections = Capacity;
    Settings.bIsLANMatch = false;
    Settings.bShouldAdvertise = true;
    Settings.bAllowInvites = true;
    // Keep the lobby joinable after the Run starts so an original participant can return; PreLogin rejects everyone else.
    // Run 시작 뒤에도 원래 참가자가 돌아올 수 있게 로비를 열어 두며 그 외의 접속은 PreLogin에서 거절합니다.
    Settings.bAllowJoinInProgress = true;
    Settings.bUsesPresence = true;
    Settings.bAllowJoinViaPresence = false;
    Settings.bAllowJoinViaPresenceFriendsOnly = true;
    Settings.bUseLobbiesIfAvailable = true;
    Settings.Set(RoomKey, RoomValue, EOnlineDataAdvertisementType::ViaOnlineService);
    SessionCapacity = Capacity;
    AuthenticatedUsers.Reset();
    Operation = EOperation::Creating;
    bOwnsSession = true;
    SetStatus(TEXT("Steam 친구 전용 방을 만드는 중입니다."));
    CreateHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(FOnCreateSessionCompleteDelegate::CreateUObject(this, &USteamDevelopmentSubsystem::HandleCreated));
    if (Sessions->CreateSession(*LocalId, NAME_GameSession, Settings)) return true;
    HandleCreated(NAME_GameSession, false);
    return false;
}

void USteamDevelopmentSubsystem::HandleCreated(FName Name, bool bSuccess)
{
    if (Name != NAME_GameSession || Operation != EOperation::Creating) return;
    Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
    CreateHandle.Reset();
    Operation = EOperation::Idle;
    if (!bSuccess)
    {
        SetStatus(TEXT("Steam 방 생성에 실패했습니다. 로컬 방으로 대체하지 않습니다."));
        ResetAfterRequestFailure();
        return;
    }
    if (bLeaveRequested || !IsReady() || !RequestController.IsValid())
    {
        Leave();
        return;
    }
    SetStatus(TEXT("Steam 방으로 이동 중입니다."));
    UGameplayStatics::OpenLevel(RequestController.Get(), TownMap, true, FString::Printf(TEXT("listen?ProjectADevCoop=%d?ProjectASteamCoop=1"), SessionCapacity));
}

bool USteamDevelopmentSubsystem::Find(APlayerController* Controller)
{
    if (!CanBegin(Controller)) return false;
    Results.Reset();
    ResultLabels.Reset();
    SearchFriends.Reset();
    NextSearchFriend = 0;
    bFriendRequestPending = false;
    Operation = EOperation::ReadingFriends;
    const uint64 RequestId = ++FriendSearchRequestId;
    SetStatus(TEXT("Steam 친구의 방을 찾는 중입니다."));
    // Friends-only Steam lobbies are excluded from public lobby searches.
    // Steam 친구 전용 로비는 일반 로비 검색에서 제외되므로 친구별 세션을 조회합니다.
    const IOnlineFriendsPtr Friends = Steam->GetFriendsInterface();
    if (Friends && Friends->ReadFriendsList(0, SearchFriendList, FOnReadFriendsListComplete::CreateUObject(this, &USteamDevelopmentSubsystem::HandleFriendsRead, RequestId))) return true;
    if (Operation == EOperation::ReadingFriends && RequestId == FriendSearchRequestId) FinishFinding(false);
    return false;
}

bool USteamDevelopmentSubsystem::IsCompatible(const FOnlineSessionSearchResult& Result) const
{
    FString Marker;
    const FOnlineSessionSettings& Settings = Result.Session.SessionSettings;
    return Result.IsValid() && Result.Session.OwningUserId && IsAllowedFriend(*Result.Session.OwningUserId) && Settings.Get(RoomKey, Marker) && Marker == RoomValue && Settings.BuildUniqueId == GetBuildUniqueId() && !Settings.bIsLANMatch && Settings.bUseLobbiesIfAvailable && Settings.bUsesPresence && Settings.bAllowJoinViaPresenceFriendsOnly && Settings.NumPublicConnections >= 2 && Settings.NumPublicConnections <= 4 && Result.Session.NumOpenPublicConnections > 0;
}

void USteamDevelopmentSubsystem::HandleFriendsRead(int32 LocalUserNum, bool bSuccess, const FString& ListName, const FString&, uint64 RequestId)
{
    if (Operation != EOperation::ReadingFriends || LocalUserNum != 0 || ListName != SearchFriendList || RequestId != FriendSearchRequestId) return;
    if (bLeaveRequested || !bSuccess || !IsReady())
    {
        FinishFinding(false);
        return;
    }
    TArray<TSharedRef<FOnlineFriend>> Friends;
    const IOnlineFriendsPtr FriendsInterface = Steam->GetFriendsInterface();
    if (!FriendsInterface || !FriendsInterface->GetFriendsList(0, ListName, Friends))
    {
        FinishFinding(false);
        return;
    }
    for (const TSharedRef<FOnlineFriend>& Friend : Friends) if (IsAllowedFriend(*Friend->GetUserId())) SearchFriends.Add(Friend->GetUserId());
    Operation = EOperation::Finding;
    FindNextFriendSession();
}

void USteamDevelopmentSubsystem::FindNextFriendSession()
{
    if (Operation != EOperation::Finding || bFriendRequestPending) return;
    if (bLeaveRequested || !IsReady() || !RequestController.IsValid())
    {
        FinishFinding(false);
        return;
    }
    if (!SearchFriends.IsValidIndex(NextSearchFriend))
    {
        FinishFinding(true);
        return;
    }
    const FUniqueNetIdRef FriendId = SearchFriends[NextSearchFriend++];
    const uint64 RequestId = ++FriendSearchRequestId;
    bFriendRequestPending = true;
    FindHandle = Sessions->AddOnFindFriendSessionCompleteDelegate_Handle(0, FOnFindFriendSessionCompleteDelegate::CreateUObject(this, &USteamDevelopmentSubsystem::HandleFriendSessionFound, RequestId));
    if (!Sessions->FindFriendSession(0, *FriendId) && bFriendRequestPending && RequestId == FriendSearchRequestId) HandleFriendSessionFound(0, false, TArray<FOnlineSessionSearchResult>(), RequestId);
}

void USteamDevelopmentSubsystem::HandleFriendSessionFound(int32 LocalUserNum, bool bSuccess, const TArray<FOnlineSessionSearchResult>& FriendResults, uint64 RequestId)
{
    if (Operation != EOperation::Finding || LocalUserNum != 0 || !bFriendRequestPending || RequestId != FriendSearchRequestId) return;
    Sessions->ClearOnFindFriendSessionCompleteDelegate_Handle(0, FindHandle);
    FindHandle.Reset();
    bFriendRequestPending = false;
    if (bSuccess && !bLeaveRequested && IsReady())
    {
        for (const FOnlineSessionSearchResult& Result : FriendResults)
        {
            if (!IsCompatible(Result) || Results.ContainsByPredicate([&Result](const FOnlineSessionSearchResult& Existing) { return Existing.GetSessionIdStr() == Result.GetSessionIdStr(); })) continue;
            Results.Add(Result);
            ResultLabels.Add(FString::Printf(TEXT("%s · %d/%d명"), *Result.Session.OwningUserName.Left(40), Result.Session.SessionSettings.NumPublicConnections - Result.Session.NumOpenPublicConnections, Result.Session.SessionSettings.NumPublicConnections));
        }
    }
    // Advance after synchronous failure callbacks return to avoid recursive searches.
    // 동기 실패 콜백이 반환된 뒤 진행하여 검색이 재귀적으로 중첩되지 않게 합니다.
    if (GetWorld()) GetWorld()->GetTimerManager().SetTimerForNextTick(this, &USteamDevelopmentSubsystem::FindNextFriendSession);
    else FinishFinding(false);
}

void USteamDevelopmentSubsystem::FinishFinding(bool bSuccess)
{
    if (Operation != EOperation::ReadingFriends && Operation != EOperation::Finding) return;
    Sessions->ClearOnFindFriendSessionCompleteDelegate_Handle(0, FindHandle);
    FindHandle.Reset();
    SearchFriends.Reset();
    bFriendRequestPending = false;
    Operation = EOperation::Idle;
    SetStatus(bSuccess ? FString::Printf(TEXT("친구의 방 %d개를 찾았습니다. 친구 초대로도 참가할 수 있습니다."), Results.Num()) : TEXT("Steam 친구 방 검색에 실패했거나 취소되었습니다."));
    if (bLeaveRequested) Leave();
}

bool USteamDevelopmentSubsystem::Join(APlayerController* Controller, int32 ResultIndex)
{
    if (!Results.IsValidIndex(ResultIndex))
    {
        SetStatus(TEXT("검색 결과에서 방을 선택해 주세요."));
        return false;
    }
    return JoinResult(Controller, Results[ResultIndex]);
}

bool USteamDevelopmentSubsystem::JoinResult(APlayerController* Controller, const FOnlineSessionSearchResult& Result)
{
    if (!CanBegin(Controller)) return false;
    if (!IsCompatible(Result))
    {
        SetStatus(TEXT("참가할 수 없는 방입니다. 방장과 게임 버전이 같은지, 빈자리가 있는지 확인해 주세요."));
        return false;
    }
    SessionCapacity = Result.Session.SessionSettings.NumPublicConnections;
    AuthenticatedUsers.Reset();
    Operation = EOperation::Joining;
    bOwnsSession = true;
    SetStatus(TEXT("Steam 방에 참가하는 중입니다."));
    JoinHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(FOnJoinSessionCompleteDelegate::CreateUObject(this, &USteamDevelopmentSubsystem::HandleJoined));
    if (Sessions->JoinSession(*LocalId, NAME_GameSession, Result)) return true;
    HandleJoined(NAME_GameSession, EOnJoinSessionCompleteResult::UnknownError);
    return false;
}

void USteamDevelopmentSubsystem::HandleJoined(FName Name, EOnJoinSessionCompleteResult::Type Result)
{
    if (Name != NAME_GameSession || Operation != EOperation::Joining) return;
    Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
    JoinHandle.Reset();
    Operation = EOperation::Idle;
    if (Result != EOnJoinSessionCompleteResult::Success)
    {
        SetStatus(FString::Printf(TEXT("Steam 방 참가 실패 (%d). 로컬 계정으로 대체하지 않습니다."), static_cast<int32>(Result)));
        ResetAfterRequestFailure();
        return;
    }
    FString URL;
    if (bLeaveRequested || !IsReady() || !RequestController.IsValid() || !Sessions->GetResolvedConnectString(NAME_GameSession, URL) || URL.IsEmpty())
    {
        Leave();
        return;
    }
    SetStatus(TEXT("방장에게 연결 중입니다."));
    RequestController->ClientTravel(URL, TRAVEL_Absolute);
}

void USteamDevelopmentSubsystem::HandleInvite(bool bSuccess, int32 LocalUserNum, FUniqueNetIdPtr UserId, const FOnlineSessionSearchResult& Result)
{
    if (!bSuccess || LocalUserNum != 0 || !IsReady() || !UserId || *UserId != *LocalId)
    {
        SetStatus(TEXT("현재 로그인과 일치하는 유효한 Steam 초대가 아닙니다."));
        return;
    }
    JoinResult(GetGameInstance()->GetFirstLocalPlayerController(), Result);
}

bool USteamDevelopmentSubsystem::ShowInvites()
{
    if (!IsReady() || IsBusy() || !HasSession() || !GetWorld() || GetWorld()->GetNetMode() != NM_ListenServer) return false;
    const IOnlineExternalUIPtr ExternalUI = Steam->GetExternalUIInterface();
    const bool bOpened = ExternalUI && ExternalUI->ShowInviteUI(0, NAME_GameSession);
    if (!bOpened) SetStatus(TEXT("Steam 초대 창을 열지 못했습니다. Steam 오버레이 설정을 확인해 주세요."));
    return bOpened;
}

void USteamDevelopmentSubsystem::Leave()
{
    bLeaveRequested = true;
    if (IsBusy())
    {
        SetStatus(TEXT("진행 중인 Steam 요청이 끝나면 방에서 나갑니다."));
        return;
    }
    AuthenticatedUsers.Reset();
    if (!HasSession())
    {
        bOwnsSession = false;
        bLeaveRequested = false;
        SessionCapacity = 0;
        ReturnToMenu();
        return;
    }
    Operation = EOperation::Destroying;
    SetStatus(TEXT("Steam 방에서 나가는 중입니다."));
    DestroyHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(FOnDestroySessionCompleteDelegate::CreateUObject(this, &USteamDevelopmentSubsystem::HandleDestroyed));
    if (!Sessions->DestroySession(NAME_GameSession)) HandleDestroyed(NAME_GameSession, false);
}

void USteamDevelopmentSubsystem::HandleDestroyed(FName Name, bool bSuccess)
{
    if (Name != NAME_GameSession || Operation != EOperation::Destroying) return;
    Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
    DestroyHandle.Reset();
    Operation = EOperation::Idle;
    bLeaveRequested = false;
    if (!bSuccess)
    {
        SetStatus(TEXT("Steam 방 정리에 실패했습니다. 다시 나가기를 실행해 주세요."));
        ReturnToMenu();
        return;
    }
    SessionCapacity = 0;
    bOwnsSession = false;
    SetStatus(EndReason.IsEmpty() ? FString(TEXT("Steam 방에서 나왔습니다.")) : EndReason);
    EndReason.Reset();
    ReturnToMenu();
}

void USteamDevelopmentSubsystem::HandleAuthentication(const FUniqueNetId& UserId, bool bSuccess)
{
    if (!IsHostingRoom() || UserId.GetType() != SteamIdType) return;
    if (bSuccess) AuthenticatedUsers.Add(UserId.ToString());
    else AuthenticatedUsers.Remove(UserId.ToString());
    OnAuthenticationChanged.Broadcast();
}

FRunAccountId USteamDevelopmentSubsystem::MakeAccount(const FString& SteamId)
{
    FRunAccountId Account;
    Account.Provider = TEXT("Steam");
    Account.Subject = SteamId;
    return Account;
}

bool USteamDevelopmentSubsystem::IsSameIdentity(const FString& RemoteAddress, const FString& SteamId)
{
    return !SteamId.IsEmpty() && SteamId != TEXT("0") && SteamId.IsNumeric() && RemoteAddress == SteamId;
}

bool USteamDevelopmentSubsystem::GetLocalAccount(FRunAccountId& OutAccount) const
{
    if (!IsReady() || !HasSession()) return false;
    OutAccount = MakeAccount(LocalId->ToString());
    return true;
}

bool USteamDevelopmentSubsystem::CanAdmit(const FString& RemoteAddress, const FUniqueNetId& UserId) const
{
    return IsHostingRoom() && UserId != *LocalId && IsAllowedFriend(UserId) && IsSameIdentity(RemoteAddress, UserId.ToString());
}

bool USteamDevelopmentSubsystem::ResolveAuthenticatedAccount(const APlayerController* Controller, FRunAccountId& OutAccount) const
{
    UNetConnection* Connection = Controller ? Controller->GetNetConnection() : nullptr;
    const FUniqueNetIdPtr UserId = Connection && Controller->PlayerState ? Controller->PlayerState->GetUniqueId().GetUniqueNetId() : nullptr;
    if (!UserId || !CanAdmit(Connection->LowLevelGetRemoteAddress(false), *UserId) || !AuthenticatedUsers.Contains(UserId->ToString())) return false;
    OutAccount = MakeAccount(UserId->ToString());
    return true;
}

void USteamDevelopmentSubsystem::ForgetAuthentication(const FUniqueNetId& UserId)
{
    AuthenticatedUsers.Remove(UserId.ToString());
}

bool USteamDevelopmentSubsystem::IsAllowedFriend(const FUniqueNetId& UserId) const
{
    if (!IsReady() || !UserId.IsValid() || UserId.GetType() != SteamIdType) return false;
    if (UserId == *LocalId) return true;
    const IOnlineFriendsPtr Friends = Steam->GetFriendsInterface();
    return Friends && Friends->IsFriend(0, UserId, EFriendsLists::ToString(EFriendsLists::Default));
}

bool USteamDevelopmentSubsystem::IsHostingRoom() const
{
    const UWorld* World = GetWorld();
    return IsReady() && HasSession() && World && World->GetNetMode() == NM_ListenServer && World->GetNetDriver() && World->GetNetDriver()->GetClass()->GetPathName() == DriverPath;
}

void USteamDevelopmentSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver*, ENetworkFailure::Type, const FString& Message)
{
    // One participant's failure must not clear the verdicts a host keeps for the others.
    // 참가자 한 명의 연결 실패로 방장이 보관한 다른 참가자의 인증을 지우지 않습니다.
    if (!World || World->GetGameInstance() != GetGameInstance() || !HasSession() || World->GetNetMode() == NM_ListenServer) return;
    EndReason = TEXT("Steam 방과 연결이 끊겼습니다. ") + Message.Left(200);
    SetStatus(EndReason);
}

void USteamDevelopmentSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type, const FString&)
{
    if (!World || World->GetGameInstance() != GetGameInstance() || !HasSession()) return;
    EndReason = TEXT("Steam 방으로 이동하지 못했습니다.");
    SetStatus(EndReason);
}
