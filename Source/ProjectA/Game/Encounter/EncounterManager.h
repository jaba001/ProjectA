#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "GameFramework/Actor.h"
#include "Game/Run/RunIdentityTypes.h"
#include "Types/CombatResult.h"
#include "EncounterManager.generated.h"

class ACombatArena;
class ACombatManager;
class AUnitBase;
class UPartyDefinitionDataAsset;
class UEncounterDefinitionDataAsset;
class URunStateSubsystem;
struct FRunEquipmentCommand;
struct FRunTacticAllyCommand;
struct FRunSkillCommand;
struct FRunBagItemCommand;
struct FRunShopPurchaseCommand;
struct FRunTownServiceCommand;
struct FRunTownEncounterCommand;
struct FRunBagItemNotice;
struct FRunItemSaleCommand;
struct FRunPartyMember;
struct FStreamableHandle;

DECLARE_MULTICAST_DELEGATE(FOnEncounterFlowChanged);

UCLASS()
class PROJECTA_API AEncounterManager : public AActor
{
    GENERATED_BODY()

public:
    AEncounterManager();
    void InitializeEncounter(ACombatArena* InArena, ACombatManager* InCombatManager, UPartyDefinitionDataAsset* InPartyDefinition, const TMap<FName, TObjectPtr<UEncounterDefinitionDataAsset>>& InDefinitions);

    UFUNCTION(BlueprintCallable, Category = "Run")
    bool RequestStartNode(FName NodeId, FGameplayTag DifficultyTag = FGameplayTag(), bool bBackgroundPreparation = false);

    UFUNCTION(BlueprintCallable, Category = "Run")
    bool ContinueRun();
    bool VoteTown(const FRunAccountId& Account, FName ExpectedNode, FGameplayTag Destination);
    bool SelectRunEncounter(FName EncounterId);
    bool LeaveRunEncounter();
    bool SkipPveQuest();
    bool ReturnToTown();
    // Run one co-op participant's town request, then carry out the quest once the last vote decided it.
    // 협동 참가자 한 명의 마을 요청을 실행하고 마지막 표로 퀘스트가 정해지면 바로 진행합니다.
    bool RequestPersonalTown(TFunctionRef<bool(URunStateSubsystem&, FText&)> Request, FText& OutError);
    bool PurchaseShopOffer(const FRunAccountId& BuyerAccountId, FGuid CharacterId, FName OfferId, FText& OutError, int32 ExpectedShopRevision = INDEX_NONE);
    bool PurchaseShopOffer(const FRunAccountId& BuyerAccountId, const FRunShopPurchaseCommand& Command, TArray<FRunBagItemNotice>& OutNotices, FText& OutError);
    bool ChangeEquipment(const FRunAccountId& AccountId, const FRunEquipmentCommand& Command, FText& OutError);
    bool ChangeTacticAlly(const FRunAccountId& AccountId, const FRunTacticAllyCommand& Command, FText& OutError);
    bool ChangeSkillPriority(const FRunAccountId& AccountId, const FRunSkillCommand& Command, FText& OutError);
    bool SellItem(const FRunAccountId& AccountId, const FRunItemSaleCommand& Command, FText& OutError);
    bool ChangeBagItem(const FRunAccountId& AccountId, const FRunBagItemCommand& Command, TArray<FRunBagItemNotice>& OutNotices, FText& OutError);
    bool UseTownService(const FRunAccountId& AccountId, const FRunTownServiceCommand& Command, FText& OutError);
    bool UseTownEncounter(const FRunAccountId& AccountId, const FRunTownEncounterCommand& Command, FText& OutError);
    bool SelectGoldReward(const FRunAccountId& AccountId, FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex, FText& OutError);

    // Rebuild units and ownership from a durable round planning boundary.
    // 확정 저장된 라운드 계획 경계에서 유닛과 소유권을 재구성합니다.
    bool RestoreSavedCombat(const FRunAccountId& HostAccount, FText& OutError);
    bool ResumeManagedGameplay(FText& OutError);
    bool RetryCombatCheckpoint(FText& OutError);
    bool CanRetryCombatCheckpoint() const;
    void SuspendForDisconnectedParticipant();
    void ShutdownGameplay();

    FText GetFlowMessage() const { return FlowMessage; }
    ACombatManager* GetCombatManager() const { return CombatManager; }
    const TArray<TObjectPtr<AUnitBase>>& GetSpawnedUnits() const { return SpawnedUnits; }
    FOnEncounterFlowChanged OnFlowChanged;

protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FEncounterPreparationRetryTest;
    friend class FEncounterDeferredStartTest;
    friend class FEncounterContinueRetryTest;
#endif

    struct FSpawnPlan;
    bool PrepareSpawnPlan(UEncounterDefinitionDataAsset* Definition, FSpawnPlan& Plan);
    bool SpawnNextBatch(FSpawnPlan& Plan);
    bool SpawnPartyMember(const FRunPartyMember& Member, const FActorSpawnParameters& Params);
    bool SpawnEnemy(const FSpawnPlan& Plan, int32 Index, const FActorSpawnParameters& Params);
    bool FailSpawn();
    bool CompletePreparation(bool bBackground);
    bool StartPreparedCombat(double ArenaMs, double SpawnMs);
    bool CheckBackgroundPreparation(uint32 Generation);
    void StartBackgroundPreparation(uint32 Generation);
    void FinishBackgroundPreparation(uint32 Generation);
    void FinishBackgroundEffectPreparation(uint32 Generation);
    void SchedulePreparationStep(double ArenaMs, double SpawnMs);
    void CompleteBackgroundPreparation(uint32 Generation, double ArenaMs, double SpawnMs);
    void CancelBackgroundPreparation();
    void HandleCombatViewChanged();
    void HandleCombatResult(ECombatResult Result);
    // Show every participant what the AI companions did before the party departed.
    // 파티가 출발하기 전에 AI 동료가 한 행동을 모든 참가자에게 보여 줍니다.
    void HandleCompanionsActed(const TArray<struct FRunCompanionReport>& Reports);
    void FinishEncounter();
    void CleanupEncounter();
    bool FailPreparation(const FText& Message);
    bool TryAbortPreparation();
    void SetPlayerCombatInput(bool bEnabled);
    void UpdateTownClock();
    void ResolveQuestDecision();
    // Every connected participant must see the town before its clock runs.
    // 연결된 참가자 모두에게 마을이 보여야 시계가 흐릅니다.
    bool IsTownShownToAll(FGameplayTag TownTag) const;
    bool EndTownStay();
    bool ConfigureCombatParticipants(FText& OutError);
    bool ValidateManagedExecution(FText& OutError, bool bAllowResumePending = false) const;

    UPROPERTY(Transient)
    TObjectPtr<URunStateSubsystem> RunState;

    UPROPERTY(Transient)
    TObjectPtr<ACombatArena> Arena;

    UPROPERTY(Transient)
    TObjectPtr<ACombatManager> CombatManager;

    UPROPERTY(Transient)
    TObjectPtr<UPartyDefinitionDataAsset> PartyDefinition;

    UPROPERTY(Transient)
    TMap<FName, TObjectPtr<UEncounterDefinitionDataAsset>> Definitions;

    UPROPERTY(Transient)
    TArray<TObjectPtr<AUnitBase>> SpawnedUnits;

    UPROPERTY(Transient)
    TMap<int32, TObjectPtr<AUnitBase>> PartyActors;

    FText FlowMessage;
    FText PreparationFailureMessage;
    ECombatResult PendingResult = ECombatResult::None;
    FTimerHandle FinishTimer;
    FTimerHandle PreparationTimer;
    FTimerHandle TownClockTimer;
    double TownClockTime = 0.0;
    double TownDepartureRetryTime = 0.0;
    TSharedPtr<FStreamableHandle> PreparationLoad;
    TSharedPtr<FStreamableHandle> PreparationEffectLoad;
    TSharedPtr<FSpawnPlan> PendingSpawns;
    uint32 PreparationGeneration = 0;
    bool bPreparing = false;
    bool bPreparationAbortPending = false;
    bool bPlanningCheckpointRetryAvailable = false;
    bool bShuttingDown = false;
};
