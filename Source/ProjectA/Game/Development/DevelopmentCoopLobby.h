#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "Game/Run/RunIdentityTypes.h"
#include "DevelopmentCoopLobby.generated.h"

class AGameplayPlayerController;

USTRUCT()
struct FDevelopmentCoopMember
{
    GENERATED_BODY()
    UPROPERTY()
    int32 PlayerId = INDEX_NONE;
    UPROPERTY()
    bool bAssigned = false;
    UPROPERTY()
    bool bConnected = false;
    UPROPERTY()
    bool bReady = false;
};

// Replicate presentation data; server connection references stay outside the serialized roster.
// 표시 데이터만 복제하며 서버 연결 참조는 직렬화된 참가 목록 밖에 둡니다.
UCLASS(NotBlueprintable)
class PROJECTA_API ADevelopmentCoopLobby : public AInfo
{
    GENERATED_BODY()

public:
    ADevelopmentCoopLobby();
    void InitializeLobby(int32 Capacity);
    bool AddParticipant(AGameplayPlayerController* Controller);
    bool RejoinTown(AGameplayPlayerController* Controller, FGuid Key);
    void RemoveParticipant(AGameplayPlayerController* Controller);
    bool CanAdmit() const;
    bool CanStart() const;
    void SetReady(AGameplayPlayerController* Controller, bool bReady);
    bool Start(AGameplayPlayerController* Controller);
    const TArray<FDevelopmentCoopMember>& GetMembers() const { return Members; }
    const FText& GetMessage() const { return Message; }
    bool HasStarted() const { return bStarted; }
    bool IsManagedRoom() const { return !Accounts.IsEmpty(); }
    void RefreshManagedWait();
    bool IsClosed() const { return bClosed; }
    // A host may resume town activities while a seat still awaits its original owner.
    // 방장이 마을을 재개하면 원래 참가자를 기다리는 중에도 마을을 이용할 수 있습니다.
    bool IsRunPlayable() const;

protected:
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    void Publish();
    UFUNCTION()
    void OnRep_Lobby();
    int32 FindParticipant(const AGameplayPlayerController* Controller) const;
    TArray<TWeakObjectPtr<AGameplayPlayerController>> Connections;
    TArray<FGuid> ConnectionKeys;
    TArray<FRunAccountId> Accounts;
    bool AcceptManagedProfile(AGameplayPlayerController* Controller, FGuid Ticket);
    int32 NextOrdinal = 2;
    UPROPERTY(ReplicatedUsing = OnRep_Lobby)
    bool bClosed = false;
    UPROPERTY(ReplicatedUsing = OnRep_Lobby)
    TArray<FDevelopmentCoopMember> Members;
    UPROPERTY(ReplicatedUsing = OnRep_Lobby)
    bool bStarted = false;
    UPROPERTY(ReplicatedUsing = OnRep_Lobby)
    FText Message;
};
