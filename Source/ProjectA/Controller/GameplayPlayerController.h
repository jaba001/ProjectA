#pragma once

#include "CoreMinimal.h"
#include "Controller/PartyPlayerController.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunBagItemTypes.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunTownEncounters.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunItemSaleTypes.h"
#include "Game/Run/RunTypes.h"
#include "GameplayTagContainer.h"
#include "GameplayPlayerController.generated.h"

class AEncounterManager;
class ATownBuilding;
class UGameplayRootWidget;
class UInventoryNoticeWidget;
class URunStateSubsystem;
class AGameplayGameState;
struct FGameplayViewState;

// Owns the Gameplay UI, town presentation and server-validated Run requests (shop, sale, equipment, reward).
// Gameplay UI, 마을 연출과 서버 검증 Run 요청(상점, 판매, 장비, 포션, 보상)을 소유합니다.
UCLASS()
class PROJECTA_API AGameplayPlayerController : public APartyPlayerController
{
    GENERATED_BODY()

public:
    AGameplayPlayerController();
    void InitializeGameplay(AEncounterManager* InEncounterManager);
    bool CanIssueRunCommands() const;
    bool IsEncounterPresentationTransitioning() const { return bEncounterPresentationTransition; }
    void RefreshRunFlowPermissions();
    void PublishPrivateInventory(const FGameplayViewState& View);
    DECLARE_MULTICAST_DELEGATE_TwoParams(FOnPartyGearPreview, FGuid, const TArray<FPartyGearPreview>&);
    FOnPartyGearPreview OnPartyGearPreview;

    UFUNCTION(Server, Reliable)
    void ServerPreviewPartyGear(FGuid RequestId, FGuid OwnerId, FName OfferId, int32 BagIndex, int32 Revision);

    UFUNCTION(Client, Reliable)
    void ClientPreviewPartyGear(FGuid RequestId, const TArray<FPartyGearPreview>& Results);

    virtual bool IsRoundInputEnabled() const override;
    FGuid GetInventoryCharacterId(const FGameplayViewState& View) const;

    UFUNCTION(BlueprintCallable, Category = "Gameplay")
    void RequestStartNode(FName NodeId, FGameplayTag DifficultyTag = FGameplayTag());

    UFUNCTION(BlueprintCallable, Category = "Gameplay")
    void RequestContinueRun();
    void RequestTownChoice(FGameplayTag TownTag);
    UFUNCTION(Server, Reliable)
    void ServerTownChoice(FName ExpectedNode, FGameplayTag TownTag);
    void RequestSelectRunEncounter(FName EncounterId);
    void RequestLeaveRunEncounter();
    void RequestSkipPveQuest();
    void RequestReturnToTown();
    // The town this participant's screen finished loading, as reported to the server.
    // 이 참가자의 화면에 불러오기를 마쳤다고 서버에 알린 마을입니다.
    FGameplayTag GetShownTown() const { return ShownTown; }
    bool IsRunParticipant() const { return !RunParticipantAccount.IsEmpty(); }
    UFUNCTION(Client, Reliable)
    void ClientReceiveCompanionReport(const FText& Report);
    // Leaves a lost Run for the main menu; ignored while the Run is still in progress.
    // 패배한 Run에서 메인 메뉴로 나가며 Run이 진행 중이면 무시합니다.
    void RequestReturnToMainMenu();
    // The town gate: skips an untaken PvE quest, otherwise departs.
    // 마을 성문: 받지 않은 PvE 퀘스트는 건너뛰고 아니면 출발합니다.
    void RequestTownDeparture();
    // Focus and enter the town building under a viewport position; false when no enterable building is there.
    // 뷰포트 위치 아래의 마을 건물에 포커스를 두고 들어가며 들어갈 수 있는 건물이 없으면 false를 반환합니다.
    bool SelectTownBuildingAtScreen(const FVector2D& ScreenPosition);
    // Enterable town building under a viewport position in the overview, or null.
    // 전경에서 뷰포트 위치 아래에 있는 들어갈 수 있는 마을 건물이며 없으면 null입니다.
    ATownBuilding* FindTownBuildingAtScreen(const FVector2D& ScreenPosition) const;
    void FocusTownBuildingAtScreen(const FVector2D& ScreenPosition);
    // Validate explicit focus requests from keyboard or gamepad. Null clears the current focus.
    // 키보드나 패드의 직접 포커스 요청을 검증하고 null이면 현재 포커스를 해제합니다.
    void SetFocusedTownBuilding(ATownBuilding* Building);
    ATownBuilding* GetFocusedTownBuilding() const { return FocusedTownBuilding.Get(); }
    // Enter the focused building the same way a click does; false when nothing enterable is focused.
    // 포커스된 건물에 클릭과 같은 방식으로 들어가며 들어갈 수 있는 포커스가 없으면 false를 반환합니다.
    bool ActivateFocusedTownBuilding();
    void RequestToggleInventory();
    // Combine the public state with this connection's private inventory on remote clients.
    // 원격 클라이언트에서는 공용 상태에 이 연결의 개인 인벤토리만 합칩니다.
    FGameplayViewState GetCurrentViewState() const;
    void RequestPurchaseShopOffer(FGuid CharacterId, FName OfferId, int32 ExpectedShopRevision = INDEX_NONE, FGuid RecipientId = FGuid());
    FGuid GetShopBuyerCharacterId(const FGameplayViewState& View) const;
    const FText& GetShopPurchaseMessage() const { return ShopPurchaseMessage; }
    bool IsShopPurchasePending() const
    {
        return bShopPurchasePending
            || bItemSalePending
            || bEquipmentChangePending
            || IsBagItemPending();
    }
    void RequestChangeBagItem(const FRunBagItemCommand& Command);
    bool CanChangeBagItems(const FGameplayViewState& View, FGuid CharacterId) const;
    bool IsBagItemPending() const { return PendingBagRequestId.IsValid(); }
    void RequestSellInventoryItem(const FRunItemSaleCommand& Command);
    bool CanSellInventoryItems(const FGameplayViewState& View, FGuid CharacterId) const;
    bool IsItemSalePending() const { return bItemSalePending; }
    const FText& GetItemSaleMessage() const { return ItemSaleMessage; }
    void RequestSkillPriority(const FRunSkillCommand& Command);
    void RequestTacticAlly(const FRunTacticAllyCommand& Command);
    void RequestChangeEquipment(const FRunEquipmentCommand& Command);
    bool CanChangeEquipment(const FGameplayViewState& View, FGuid CharacterId) const;
    bool IsEquipmentChangePending() const { return bEquipmentChangePending; }
    const FText& GetEquipmentMessage() const { return EquipmentMessage; }

    void RequestSelectGoldReward(FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex);
    FGuid GetRewardCharacterId(const FGameplayViewState& View) const;
    const FText& GetRewardSelectionMessage() const { return RewardSelectionMessage; }
    bool IsRewardSelectionPending() const { return bRewardSelectionPending; }

    void RequestRetryCombatCheckpoint();
    UFUNCTION(Server, Reliable)
    void ServerSetDevelopmentReady(bool bReady);
    UFUNCTION(Client, Reliable)
    void ClientRememberTownConnection(FGuid RunId, FGuid Key);
    UFUNCTION(Client, Reliable)
    void ClientRequestTownReconnect(FGuid RunId);
    UFUNCTION(Server, Reliable)
    void ServerReconnectTown(FGuid Key);
    void ManageTownConnection(int32 ConvertOrdinal);
    void RequestStartDevelopmentCoop();
    ATownBuilding* FindTownBuilding(FGameplayTag TownTag, int32 SlotIndex) const;
    ATownBuilding* FindTownDeparture(FGameplayTag TownTag) const;
    ATownBuilding* FindTownQuestGiver(FGameplayTag TownTag) const;
    ATownBuilding* FindTownService(FGameplayTag TownTag, bool bInn) const;
    ATownBuilding* FindTownEncounterSite(FGameplayTag TownTag) const;
    bool UsesTownEventMenu(FGameplayTag TownTag) const;
    bool OpenTownEvents();
    bool IsVisitingTownInn() const { return VisitedInn.IsValid() || bTownEventsOpen; }
    // The village chief shares the encounter screen, so IsVisitingTownEncounter is also true for the chief.
    // 촌장도 인카운터 화면을 함께 쓰므로 촌장을 만날 때도 IsVisitingTownEncounter가 참입니다.
    bool IsVisitingTownEncounter() const;
    bool IsVisitingVillageChief() const;
    void CloseTownInn();
    void RequestTownService(ETownService Service, int32 ExpectedBathCount = 0, const FRunInnSelection& Selection = {});
    // Fill in the visitor and the visit here; the widget only chooses the option, target and wager.
    // 방문자와 방문 정보는 여기서 채우며 화면은 선택지·대상·거는 금액만 정합니다.
    void RequestTownEncounter(FRunTownEncounterCommand Command);
    bool IsTownServicePending() const { return bTownServicePending; }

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
#endif

    void DispatchRunRequest(TFunctionRef<void()> Execute, TFunctionRef<void()> Send);
    void RefreshGameplayFlow();
    // Clears or unlocks pending shop, equipment, sale and reward requests from the current phase and confirmed revisions.
    // 현재 단계와 확정 리비전에 따라 대기 중인 상점·장비·판매·보상 요청을 해제하거나 잠금을 풉니다.
    void ReconcilePendingRequests();
    enum class ETownRequest : uint8
    {
        Enter,
        Exit,
        OpenQuestBoard,
        CloseQuestBoard,
        VoteQuest,
        ReadyForPvp
    };
    void RequestPersonalTown(ETownRequest Request, FName EncounterId = NAME_None, FGameplayTag Choice = FGameplayTag());
    void ExecutePersonalTown(ETownRequest Request, FName EncounterId, FGameplayTag Choice);
    UFUNCTION(Server, Reliable)
    void ServerPersonalTown(uint8 Request, FName EncounterId, FGameplayTag Choice);
    UFUNCTION(Client, Reliable)
    void ClientReceivePersonalTownError(const FText& Message);
    UFUNCTION(Server, Reliable)
    void ServerReportShownTown(FGameplayTag TownTag);
    void ReportShownTown(FGameplayTag TownTag);
    bool CanActInPersonalTown(const FGameplayViewState& View) const;
    void ApplyPersonalTown(FGameplayViewState& View) const;
    FGuid FindOwnCharacterId(const TArray<FRunPartyMember>& Members) const;
    void RefreshEncounterPresentation(const FGameplayViewState& View);
    void ResetEncounterPresentation();
    void FinishEncounterPresentation(uint32 Generation);
    void RefreshTownPresentation(const FGameplayViewState& View);
    // Building selection and inn payments both require a settled town camera.
    // 건물 선택과 여관 결제는 모두 마을 카메라 이동이 끝난 뒤에만 가능합니다.
    bool CanInteractInTown(const FGameplayViewState& View) const;
    // A shop needs an offer in its slot and the quest NPC needs an available quest; the exit is always enterable.
    // 상점은 해당 슬롯에 제안이, 퀘스트 NPC는 받을 수 있는 퀘스트가 있어야 하며 출구는 항상 들어갈 수 있습니다.
    bool CanEnterTownBuilding(const FGameplayViewState& View, const ATownBuilding* Building) const;
    void ApplyTownBuildingFocus(ATownBuilding* Building);
    void ExecuteShopPurchase(const FRunShopPurchaseCommand& Command);
    void ExecuteItemSale(FGuid RequestId, const FRunItemSaleCommand& Command);
    void ReconcileBagRequest();
    void RouteBagNotices(const TArray<FRunBagItemNotice>& Notices, const URunStateSubsystem& CurrentRun);
    void ShowBagMessage(const FText& Message);
    void ShowNotice(TObjectPtr<UInventoryNoticeWidget>& Notice, const TCHAR* WidgetPath, int32 ZOrder, const FText& Message);
    void RequestLoadoutChange(FGuid CharacterId, TFunctionRef<void()> Execute, TFunctionRef<void()> Send, const FRunEquipmentCommand* Equipment = nullptr);
    void ExecuteLoadoutChange(FGuid CharacterId, const FText& Success, TFunctionRef<bool(AEncounterManager&, const FRunAccountId&, FText&)> Apply);
    void ExecuteEquipmentChange(const FRunEquipmentCommand& Command);
    void ExecuteSkillPriority(const FRunSkillCommand& Command);
    void ExecuteTacticAlly(const FRunTacticAllyCommand& Command);
    void ExecuteGoldRewardSelection(FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex);
    bool IsDevelopmentLobbyBlockingRunCommands() const;
    ERunPhase GetViewedPhase() const;


    UFUNCTION(Server, Reliable)
    void ServerSelectGoldReward(FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex);

    UFUNCTION(Client, Reliable)
    void ClientReceiveGoldRewardResult(FGuid CharacterId, FName ExpectedNodeId, bool bSucceeded, const FText& Message);

    UFUNCTION(Server, Reliable)
    void ServerPurchaseShopOffer(const FRunShopPurchaseCommand& Command);

    UFUNCTION(Client, Reliable)
    void ClientReceiveShopPurchaseResult(bool bSucceeded, const FText& Message, int32 ConfirmedShopRevision);

    UFUNCTION(Server, Reliable)
    void ServerSellInventoryItem(FGuid RequestId, const FRunItemSaleCommand& Command);

    bool bTownServicePending = false;

    UFUNCTION(Server, Reliable)
    void ServerUseTownService(const FRunTownServiceCommand& Command);

    UFUNCTION(Server, Reliable)
    void ServerUseTownEncounter(const FRunTownEncounterCommand& Command);

    UFUNCTION(Client, Reliable)
    void ClientTownServiceResult(const FText& Message, bool bRequested, bool bSucceeded);

    UFUNCTION(Server, Reliable)
    void ServerChangeBagItem(FGuid RequestId, const FRunBagItemCommand& Command);

    UFUNCTION(Client, Reliable)
    void ClientReceiveBagResult(FGuid RequestId, int32 Revision, const FText& Error);

    UFUNCTION(Client, Reliable)
    void ClientReceiveBagNotice(const FText& Sender, const FString& ItemName, bool bReturned);

    UFUNCTION(Client, Reliable)
    void ClientReceiveItemSaleResult(FGuid RequestId, bool bSucceeded, const FText& Message, int32 ConfirmedEquipmentRevision, int32 ConfirmedShopRevision);

    UFUNCTION(Server, Reliable)
    void ServerChangeEquipment(const FRunEquipmentCommand& Command);

    UFUNCTION(Server, Reliable)
    void ServerSkillPriority(const FRunSkillCommand& Command);

    UFUNCTION(Server, Reliable)
    void ServerTacticAlly(const FRunTacticAllyCommand& Command);

    UFUNCTION(Client, Reliable)
    void ClientReceiveEquipmentResult(FGuid CharacterId, bool bSucceeded, const FText& Message, int32 ConfirmedRevision);

    UFUNCTION()
    void OnRep_RunParticipantAccount();

    // Presentation binding survives combat cleanup; purchase authority is resolved again on the server.
    // 표시용 연결은 전투 정리 이후에도 유지하며 구매 권한은 서버에서 다시 조회합니다.
    UPROPERTY(ReplicatedUsing = OnRep_RunParticipantAccount)
    FRunAccountId RunParticipantAccount;

    UPROPERTY(ReplicatedUsing = OnRep_RunParticipantAccount)
    FRunPartyMember PrivateInventory;

    UPROPERTY(ReplicatedUsing = OnRep_RunParticipantAccount)
    FRunPartyPortraitView PrivatePortrait;

    UPROPERTY(ReplicatedUsing = OnRep_RunParticipantAccount)
    FGameplayPersonalView PrivateTown;

    FGameplayTag ShownTown;
    FText PersonalTownMessage;

    FText ShopPurchaseMessage;
    bool bShopPurchasePending = false;
    bool bPendingItemShop = false;
    bool bPendingService = false;
    FName PendingPurchaseOffer;
    int32 PendingShopRevision = INDEX_NONE;
    FGuid PendingBagRequestId;
    FGuid PendingBagCharacterId;
    int32 PendingBagRevision = INDEX_NONE;

    UPROPERTY(Transient)
    TObjectPtr<UInventoryNoticeWidget> BagNotice;

    UPROPERTY(Transient)
    TObjectPtr<UInventoryNoticeWidget> CompanionLog;

    TSharedPtr<struct FStreamableHandle> TownPresentation;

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
    enum class ELoadoutFeedback : uint8
    {
        Select,
        Equip,
        Unequip
    };
    ELoadoutFeedback PendingLoadoutFeedback = ELoadoutFeedback::Select;
    int32 PendingEquipmentRevision = INDEX_NONE;
    FText RewardSelectionMessage;
    FGuid PendingRewardCharacterId;
    FName PendingRewardNodeId;
    bool bRewardSelectionPending = false;
    bool bAwaitingRewardReplication = false;
    bool CanRetryGameplayRecovery() const;
    void TryBindGameplayState();
    FTimerHandle BindStateTimer;
    FTimerHandle EncounterPresentationTimer;
    void HideTownLoadingScreen() const;
    TWeakObjectPtr<AActor> PresentationViewTarget;
    TWeakObjectPtr<ATownBuilding> FocusedTownBuilding;
    TWeakObjectPtr<ATownBuilding> VisitedInn;
    bool bTownEventsOpen = false;
    FDelegateHandle TownLevelShownHandle;
    ERunPhase PresentationPhase = ERunPhase::None;
    FName PresentedEncounterId;
    int32 PresentedCompletedCount = INDEX_NONE;
    int32 PresentedVisitIndex = INDEX_NONE;
    uint32 PresentationGeneration = 0;
    bool bWorldEncounterPresentation = false;
    bool bEncounterPresentationTransition = false;
    bool bPresentationEnding = false;
    bool bDeferringGameplayRefresh = false;

    UPROPERTY(Transient)
    TObjectPtr<AGameplayGameState> GameplayState;

    UPROPERTY(Transient)
    TObjectPtr<UGameplayRootWidget> GameplayRootWidget;

    UPROPERTY(Transient)
    TObjectPtr<URunStateSubsystem> RunState;

    UPROPERTY(Transient)
    TObjectPtr<AEncounterManager> EncounterManager;
};
