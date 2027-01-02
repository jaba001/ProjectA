#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "SteamDevelopmentSubsystem.generated.h"

class APlayerController;
class IOnlineSubsystem;
struct FRunAccountId;

// Open and find friends-only rooms and report which Steam accounts the server verified. The lobby owns the Run.
// 친구 전용 방을 열고 찾으며 서버가 확인한 Steam 계정을 알려 줍니다. Run은 로비가 만듭니다.
UCLASS()
class PROJECTA_API USteamDevelopmentSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    static bool IsRequested();
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    bool Host(APlayerController* Controller, int32 Capacity);
    bool Find(APlayerController* Controller);
    bool Join(APlayerController* Controller, int32 ResultIndex);
    bool ShowInvites();
    void Leave();
    bool IsBusy() const { return Operation != EOperation::Idle; }
    bool HasSession() const;
    bool IsReady() const;
    FString GetLocalNickname() const;
    static FRunAccountId MakeAccount(const FString& SteamId);
    // The transport reports the remote Steam identity, so a login cannot claim another player's id.
    // 전송 계층이 상대의 Steam 신원을 알려 주므로 로그인에서 다른 사람의 ID를 주장할 수 없습니다.
    static bool IsSameIdentity(const FString& RemoteAddress, const FString& SteamId);
    bool GetLocalAccount(FRunAccountId& OutAccount) const;
    bool CanAdmit(const FString& RemoteAddress, const FUniqueNetId& UserId) const;
    bool ResolveAuthenticatedAccount(const APlayerController* Controller, FRunAccountId& OutAccount) const;
    void ForgetAuthentication(const FUniqueNetId& UserId);
    FSimpleMulticastDelegate OnAuthenticationChanged;
    const FText& GetStatus() const { return Status; }
    const TArray<FString>& GetResultLabels() const { return ResultLabels; }

private:
    enum class EOperation : uint8 { Idle, Creating, ReadingFriends, Finding, Joining, Destroying };
    bool CanBegin(APlayerController* Controller);
    bool JoinResult(APlayerController* Controller, const FOnlineSessionSearchResult& Result);
    bool IsCompatible(const FOnlineSessionSearchResult& Result) const;
    void SetStatus(const FString& Message);
    void HandleCreated(FName Name, bool bSuccess);
    void HandleFriendsRead(int32 LocalUserNum, bool bSuccess, const FString& ListName, const FString& Error, uint64 RequestId);
    void FindNextFriendSession();
    void HandleFriendSessionFound(int32 LocalUserNum, bool bSuccess, const TArray<FOnlineSessionSearchResult>& FriendResults, uint64 RequestId);
    void FinishFinding(bool bSuccess);
    void HandleJoined(FName Name, EOnJoinSessionCompleteResult::Type Result);
    void HandleDestroyed(FName Name, bool bSuccess);
    void HandleInvite(bool bSuccess, int32 LocalUserNum, FUniqueNetIdPtr UserId, const FOnlineSessionSearchResult& Result);
    void HandleAuthentication(const FUniqueNetId& UserId, bool bSuccess);
    void HandleNetworkFailure(UWorld* World, class UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Message);
    void HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Message);
    void ClearSessionDelegates();
    void ReturnToMenu();
    bool IsAllowedFriend(const FUniqueNetId& UserId) const;
    bool IsHostingRoom() const;
    void ResetAfterRequestFailure();

    IOnlineSubsystem* Steam = nullptr;
    IOnlineSessionPtr Sessions;
    FUniqueNetIdPtr LocalId;
    TArray<FUniqueNetIdRef> SearchFriends;
    TArray<FOnlineSessionSearchResult> Results;
    TArray<FString> ResultLabels;
    TSet<FString> AuthenticatedUsers;
    TWeakObjectPtr<APlayerController> RequestController;
    FDelegateHandle CreateHandle;
    FDelegateHandle FindHandle;
    FDelegateHandle JoinHandle;
    FDelegateHandle DestroyHandle;
    FDelegateHandle InviteHandle;
    FDelegateHandle NetworkHandle;
    FDelegateHandle TravelHandle;
    EOperation Operation = EOperation::Idle;
    int32 SessionCapacity = 0;
    int32 NextSearchFriend = 0;
    uint64 FriendSearchRequestId = 0;
    bool bFriendRequestPending = false;
    bool bLeaveRequested = false;
    bool bOwnsAuthenticationDelegate = false;
    bool bOwnsSession = false;
    FText Status;
    FString EndReason;
};
