#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "DevelopmentCoopSubsystem.generated.h"

class UNetDriver;

// The local development profile is separate from Steam authentication and ordinary in-memory reconnect keys.
// 로컬 개발 프로필은 Steam 인증이나 일반 방의 메모리 재접속 키와 분리합니다.
UCLASS()
class PROJECTA_API UDevelopmentCoopSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    static bool IsAvailable();
    static bool NormalizeAddress(const FString& Input, FString& Output);
    bool Host(APlayerController* Controller, int32 Capacity, FText& Error);
    bool Join(APlayerController* Controller, const FString& Address, FText& Error);
    bool JoinManaged(APlayerController* Controller, FGuid RunId, FText& Error);
    bool UsesManagedRooms() const { return Profile.IsValid(); }
    static bool WantsManagedRooms();
    FSimpleMulticastDelegate OnManagedJoinFailed;
    void Leave(APlayerController* Controller);
    void ArriveAtMenu();
    void Connected();
    void RememberTownConnection(FGuid RunId, FGuid Key);
    FGuid TownConnectionKey(FGuid RunId);
    bool IsPending() const { return bPending; }
    const FText& GetStatus() const { return Status; }

private:
    bool CanTravel(APlayerController* Controller, FText& Error) const;
    void HandleNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Message);
    void HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Message);
    void RecordFailure(UWorld* World, const FString& Message);
    bool bPending = false;
    bool bActive = false;
    bool bResetAtMenu = false;
    FText Status;
    FString ServerAddress;
    FString SavedServerAddress;
    FGuid TownRunId;
    FGuid TownKey;
    FGuid Profile;
    FGuid PendingTicket;
    FGuid RequestedRun;
    FDelegateHandle NetworkFailureHandle;
    FDelegateHandle TravelFailureHandle;
};
