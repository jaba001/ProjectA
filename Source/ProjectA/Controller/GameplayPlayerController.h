#pragma once

#include "CoreMinimal.h"
#include "Controller/PartyPlayerController.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunItemSaleTypes.h"
#include "Game/Run/RunTypes.h"
#include "GameplayTagContainer.h"
#include "GameplayPlayerController.generated.h"

class AEncounterManager;
class AEncounterPrototypeStage;
class AEncounterDungeonRoute;
class ATownBuilding;
class UGameplayRootWidget;
class URunStateSubsystem;
class AGameplayGameState;
struct FGameplayViewState;

// Owns the Gameplay UI, encounter/dungeon/town presentation and server-validated Run requests (shop, sale, equipment, potion, reward).
// Gameplay UI, 조우/던전/마을 연출과 서버 검증 Run 요청(상점, 판매, 장비, 포션, 보상)을 소유합니다.
UCLASS()
class PROJECTA_API AGameplayPlayerController : public APartyPlayerController
{
    GENERATED_BODY()

public:
    AGameplayPlayerController();
    void InitializeGameplay(AEncounterManager* InEncounterManager);
    bool CanIssueRunCommands() const;
    bool IsEncounterPresentationTransitioning() const { return bEncounterPresentationTransition; }
    int32 GetResidentDungeonRouteCount() const { return (DungeonRoute.IsValid() ? 1 : 0) + (PreparedDungeonRoute.IsValid() ? 1 : 0); }
    int32 GetPreparedDungeonVisitIndex() const { return PreparedDungeonVisitIndex; }
    void RefreshRunFlowPermissions();
    virtual bool IsRoundInputEnabled() const override;
    FGuid GetInventoryCharacterId(const FGameplayViewState& View) const;

    UFUNCTION(BlueprintCallable, Category = "Gameplay")
    void RequestStartNode(FName NodeId, FGameplayTag DifficultyTag = FGameplayTag());

    UFUNCTION(BlueprintCallable, Category = "Gameplay")
    void RequestContinueRun();
    void RequestSelectRunEncounter(FName EncounterId);
    void RequestLeaveRunEncounter();
    // Select the town building under a viewport position; false when no building slot is there.
    // 뷰포트 위치 아래의 마을 건물을 선택하며 건물 슬롯이 없으면 false를 반환합니다.
    bool SelectTownBuildingAtScreen(const FVector2D& ScreenPosition);
    void RequestToggleInventory();
    void RequestPurchaseShopOffer(FGuid CharacterId, FName OfferId, int32 ExpectedShopRevision = INDEX_NONE);
    FGuid GetShopBuyerCharacterId(const FGameplayViewState& View) const;
    const FText& GetShopPurchaseMessage() const { return ShopPurchaseMessage; }
    bool IsShopPurchasePending() const { return bShopPurchasePending || bItemSalePending || bEquipmentChangePending || IsPotionUsePending(); }
    void RequestSellInventoryItem(const FRunItemSaleCommand& Command);
    bool CanSellInventoryItems(const FGameplayViewState& View, FGuid CharacterId) const;
    bool IsItemSalePending() const { return bItemSalePending; }
    const FText& GetItemSaleMessage() const { return ItemSaleMessage; }
    void RequestChangeEquipment(const FRunEquipmentCommand& Command);
    bool CanChangeEquipment(const FGameplayViewState& View, FGuid CharacterId) const;
    bool IsEquipmentChangePending() const { return bEquipmentChangePending; }
    const FText& GetEquipmentMessage() const { return EquipmentMessage; }
    void RequestUsePotion(FGuid CharacterId, FName PotionId);
    bool CanUsePotions(const FGameplayViewState& View, FGuid CharacterId) const;
    bool IsPotionUsePending() const;
    const FText& GetPotionMessage() const { return PotionMessage; }

    void RequestSelectGoldReward(FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex);
    FGuid GetRewardCharacterId(const FGameplayViewState& View) const;
    const FText& GetRewardSelectionMessage() const { return RewardSelectionMessage; }
    bool IsRewardSelectionPending() const { return bRewardSelectionPending; }

    void RequestRetryCombatCheckpoint();
    UFUNCTION(Server, Reliable)
    void ServerSetDevelopmentReady(bool bReady);
    void RequestStartDevelopmentCoop();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual bool CanActivateRoundCamera() const override;

    UPROPERTY(EditDefaultsOnly, Category = "Gameplay|UI")
    TSubclassOf<UGameplayRootWidget> GameplayRootWidgetClass;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FEncounterPreparationRetryTest;
    friend class FEncounterDungeonDoorLifecycleTest;
#endif

    void RefreshGameplayFlow();
    // Clears or unlocks pending shop, equipment, sale and reward requests from the current phase and confirmed revisions.
    // 현재 단계와 확정 리비전에 따라 대기 중인 상점·장비·판매·보상 요청을 해제하거나 잠금을 풉니다.
    void ReconcilePendingRequests();
    void RefreshEncounterPresentation(const FGameplayViewState& View);
    void ResetEncounterPresentation();
    void FinishEncounterPresentation(uint32 Generation);
    void FadeEncounterExit(uint32 Generation);
    void FinishEncounterExit(uint32 Generation);
    void FinishCombatTravel(uint32 Generation);
    void TryRevealCombat(uint32 Generation);
    void RevealCombat(uint32 Generation);
    bool PrepareDungeonRoutes(const FGameplayViewState& View);
    void RefreshTownPresentation(const FGameplayViewState& View);
    ATownBuilding* FindTownBuilding(FGameplayTag TownTag, int32 SlotIndex) const;
    AActor* FindTownOverview(FGameplayTag TownTag) const;
    void ExecuteShopPurchase(FGuid CharacterId, FName OfferId, int32 ExpectedShopRevision);
    void ExecuteItemSale(FGuid RequestId, const FRunItemSaleCommand& Command);
    void ExecuteEquipmentChange(const FRunEquipmentCommand& Command);
    void ExecuteGoldRewardSelection(FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex);
    void ExecutePotionUse(FGuid CharacterId, FName PotionId, int32 ExpectedRevision);
    bool IsDevelopmentLobbyBlockingRunCommands() const;
    int32 GetViewedRecoveryRevision() const;
    // Returns the authoritative run view on the server and the replicated view on clients.
    // 서버에서는 권위 런 뷰를, 클라이언트에서는 복제된 뷰를 반환합니다.
    FGameplayViewState GetCurrentViewState() const;
    ERunPhase GetViewedPhase() const;

    UFUNCTION(Server, Reliable)
    void ServerUsePotion(FGuid CharacterId, FName PotionId, int32 ExpectedRevision);

    UFUNCTION(Client, Reliable)
    void ClientReceivePotionResult(bool bSucceeded, const FText& Message, int32 ConfirmedRevision);

    UFUNCTION(Server, Reliable)
    void ServerSelectGoldReward(FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex);

    UFUNCTION(Client, Reliable)
    void ClientReceiveGoldRewardResult(FGuid CharacterId, FName ExpectedNodeId, bool bSucceeded, const FText& Message);

    UFUNCTION(Server, Reliable)
    void ServerPurchaseShopOffer(FGuid CharacterId, FName OfferId, int32 ExpectedShopRevision);

    UFUNCTION(Client, Reliable)
    void ClientReceiveShopPurchaseResult(bool bSucceeded, const FText& Message, int32 ConfirmedShopRevision);

    UFUNCTION(Server, Reliable)
    void ServerSellInventoryItem(FGuid RequestId, const FRunItemSaleCommand& Command);

    UFUNCTION(Client, Reliable)
    void ClientReceiveItemSaleResult(FGuid RequestId, bool bSucceeded, const FText& Message, int32 ConfirmedEquipmentRevision, int32 ConfirmedShopRevision);

    UFUNCTION(Server, Reliable)
    void ServerChangeEquipment(const FRunEquipmentCommand& Command);

    UFUNCTION(Client, Reliable)
    void ClientReceiveEquipmentResult(FGuid CharacterId, bool bSucceeded, const FText& Message, int32 ConfirmedRevision);

    UFUNCTION()
    void OnRep_RunParticipantAccount();

    // Presentation binding survives combat cleanup; purchase authority is resolved again on the server.
    // 표시용 연결은 전투 정리 이후에도 유지하며 구매 권한은 서버에서 다시 조회합니다.
    UPROPERTY(ReplicatedUsing = OnRep_RunParticipantAccount)
    FRunAccountId RunParticipantAccount;

    FText ShopPurchaseMessage;
    bool bShopPurchasePending = false;
    bool bPendingItemShop = false;
    bool bPendingService = false;
    int32 PendingShopRevision = INDEX_NONE;
    FText ItemSaleMessage;
    bool bItemSalePending = false;
    FGuid PendingItemSaleRequestId;
    FGuid PendingItemSaleCharacterId;
    FName PendingItemSaleEncounterId;
    int32 PendingItemSaleEquipmentRevision = INDEX_NONE;
    int32 PendingItemSaleShopRevision = INDEX_NONE;
    FText EquipmentMessage;
    bool bEquipmentChangePending = false;
    FGuid PendingEquipmentCharacterId;
    int32 PendingEquipmentRevision = INDEX_NONE;
    FText PotionMessage;
    bool bPotionPending = false;
    int32 PendingPotionRevision = INDEX_NONE;
    FText RewardSelectionMessage;
    FGuid PendingRewardCharacterId;
    FName PendingRewardNodeId;
    bool bRewardSelectionPending = false;
    bool bAwaitingRewardReplication = false;
    bool CanRetryGameplayRecovery() const;
    void TryBindGameplayState();
    FTimerHandle BindStateTimer;
    FTimerHandle EncounterPresentationTimer;
    TWeakObjectPtr<AEncounterPrototypeStage> PresentedStage;
    TWeakObjectPtr<AEncounterDungeonRoute> DungeonRoute;
    TWeakObjectPtr<AEncounterDungeonRoute> PreparedDungeonRoute;
    int32 PreparedDungeonVisitIndex = INDEX_NONE;
    int32 CachedDungeonSeed = 0;
    int32 CachedDungeonVersion = 0;
    int32 PresentedDungeonSeed = 0;
    int32 PresentedDungeonVersion = 0;
    TWeakObjectPtr<AActor> PresentationViewTarget;
    TArray<FName> PresentedOfferIds;
    ERunPhase PresentationPhase = ERunPhase::None;
    FName PresentedEncounterId;
    int32 PresentedCompletedCount = INDEX_NONE;
    int32 PresentedVisitIndex = INDEX_NONE;
    uint32 PresentationGeneration = 0;
    bool bWorldEncounterPresentation = false;
    bool bEncounterPresentationTransition = false;
    bool bEncounterExitTransition = false;
    bool bNeedsLoopEntrance = false;
    bool bCombatEntryTransition = false;
    bool bCombatTravelFinished = false;
    bool bCombatEntryFading = false;
    bool bPresentationEnding = false;

    UPROPERTY(Transient)
    TObjectPtr<AGameplayGameState> GameplayState;

    UPROPERTY(Transient)
    TObjectPtr<UGameplayRootWidget> GameplayRootWidget;

    UPROPERTY(Transient)
    TObjectPtr<URunStateSubsystem> RunState;

    UPROPERTY(Transient)
    TObjectPtr<AEncounterManager> EncounterManager;
};
