#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Game/Run/RunIdentityTypes.h"
#include "GameplayGameModeBase.generated.h"

class ACombatArena;
class ACombatManager;
class AEncounterManager;
class UPartyDefinitionDataAsset;
class UEncounterDefinitionDataAsset;
class UOpponentSnapshotCatalogDataAsset;
class APartyPlayerController;
class AGameplayPlayerController;
class UCombatActionAuthority;
class ADevelopmentCoopLobby;
class URunStateSubsystem;
struct FStreamableHandle;

UCLASS()
class PROJECTA_API AGameplayGameModeBase : public AGameModeBase
{
    GENERATED_BODY()

public:
    AGameplayGameModeBase();
    // Trusted server integration point, never exposed as a client account-claim RPC.
    // 신뢰된 서버 연동 지점이며 클라이언트 계정 주장 RPC로 노출하지 않습니다.
    bool AssignRunParticipant(APartyPlayerController* Controller, const FRunAccountId& AccountId);
    bool ResolveRunParticipant(const APartyPlayerController* Controller, FRunAccountId& OutAccountId) const;
    bool ApplyCombatParticipantBindings(UCombatActionAuthority* Authority);
    bool CanControlRunFlow(const APartyPlayerController* Controller, bool bAllowResumePending = false) const;
    bool ValidateManagedRunConnections(FText& OutError) const;
    void CompleteTownReconnect(AGameplayPlayerController* Controller, FGuid Key);
    bool HandleTownInterruption(APartyPlayerController* Controller, int32 ConvertOrdinal, FText& OutError);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay")
    TSubclassOf<ACombatManager> CombatManagerClass;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay")
    TSubclassOf<AEncounterManager> EncounterManagerClass;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay")
    TObjectPtr<UPartyDefinitionDataAsset> PartyDefinition;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay")
    TMap<FName, TObjectPtr<UEncounterDefinitionDataAsset>> EncounterDefinitions;

    // The command-line Snapshot selection uses this trusted catalog and a separate run checkpoint.
    // 명령줄 Snapshot 선택은 이 신뢰 목록과 별도 진행 체크포인트를 사용합니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|Snapshot")
    TObjectPtr<UOpponentSnapshotCatalogDataAsset> LocalOpponentCatalog;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay")
    FName ArenaTag = TEXT("GameplayArena");

    UFUNCTION(BlueprintPure, Category = "Gameplay")
    AEncounterManager* GetEncounterManager() const { return EncounterManager; }

protected:
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void InitGameState() override;
    virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
    virtual void InitializeHUDForPlayer_Implementation(APlayerController* NewPlayer) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void PostLogin(APlayerController* NewPlayer) override;
    virtual void Logout(AController* Exiting) override;

private:
    int32 DevelopmentCoopCapacity = 0;
    bool bSteamCoop = false;
    void AwaitSteamAccount(AGameplayPlayerController* Controller);
    void QueueSteamRefresh();
    void RefreshSteamAccounts();
    UPROPERTY(Transient)
    TObjectPtr<ADevelopmentCoopLobby> DevelopmentLobby;
    void InitializeGameplay();
    TMap<TWeakObjectPtr<APartyPlayerController>, FRunAccountId> RunParticipants;
    // Shared participant and managed-lease lookups so authority rules have a single source.
    // 권한 규칙이 한 곳에서 관리되도록 참가자와 관리 lease 조회를 공유합니다.
    APartyPlayerController* FindParticipantController(const FRunAccountId& AccountId) const;
    const FRunAccountId* FindParticipantAccount(const APartyPlayerController* Controller) const;
    static bool HasHostManagedLease(const URunStateSubsystem& Run);

    UPROPERTY(Transient)
    TObjectPtr<AEncounterManager> EncounterManager;

#if WITH_EDITOR
    TSharedPtr<FStreamableHandle> FirstBattleEffects;
#endif
    FTimerHandle InitializeTimer;
};
