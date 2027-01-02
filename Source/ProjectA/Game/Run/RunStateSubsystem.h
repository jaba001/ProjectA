#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Game/Run/RunTypes.h"
#include "Game/Run/RunEncounterTypes.h"
#include "Game/Run/RunSkillShopTypes.h"
#include "Game/Run/RunWeaponSkillTypes.h"
#include "Game/Run/RunGoldRewardTypes.h"
#include "Game/Run/RunItemSaleTypes.h"
#include "Game/Run/RunBagItemTypes.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/TargetRunTypes.h"
#include "Game/Run/ManagedRunTypes.h"
#include "Game/Run/RunChoiceLogTypes.h"
#include "Game/Run/Authority/LocalRunAuthorityStore.h"
#include "Game/Rating/PlayerRatingProfile.h"
#include "Combat/Checkpoint/CombatCheckpointTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UObject/StrongObjectPtr.h"
#include "Types/CombatResult.h"
#include "Game/Run/RunPersonalTypes.h"
#include "RunStateSubsystem.generated.h"

class UPartyDefinitionDataAsset;
class URunEncounterPoolDataAsset;
class URunSaveGame;
class UEngine;
struct FProfessionDefinition;

DECLARE_MULTICAST_DELEGATE(FOnRunStateChanged);

// What one AI companion did in town, with the reason of each action, in a single line.
// AI 동료 한 명이 마을에서 한 행동과 이유를 한 줄로 담습니다.
struct FRunCompanionReport
{
    FGuid CharacterId;
    FText Text;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnCompanionsActed, const TArray<FRunCompanionReport>&);

// Owns one in-memory run; encounter actors and UI remain world-scoped.
// 하나의 메모리 내 진행을 소유하며 인카운터 액터와 UI는 월드에 속합니다.
UCLASS()
class PROJECTA_API URunStateSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    URunStateSubsystem();
    virtual void Deinitialize() override;
    // Resolve the checkpoint before menu initialization so local Snapshot runs cannot overwrite PvE progress.
    // 로컬 Snapshot 진행이 PvE 기록을 덮어쓰지 않도록 메뉴 초기화 전에 체크포인트를 결정합니다.
    static FString ResolveCheckpointSlot(const TCHAR* CommandLine);
    // Keep the selected catalog across travel so previews and spawning use the same data.
    // 미리보기와 스폰이 같은 데이터를 쓰도록 선택한 목록을 레벨 이동 동안 유지합니다.
    UPROPERTY(Transient)
    TObjectPtr<UPartyDefinitionDataAsset> PartyDefinition;

    UFUNCTION(BlueprintCallable, Category = "Run")
    bool InitializeRun(const TArray<FRunPartyMember>& Members, FText& OutError);
    bool InitializeTargetRun(const TArray<FRunPartyMember>& Members, FText& OutError);
    bool StartSavedStandaloneRun(const TArray<FRunPartyMember>& Members, bool bTarget, FText& OutError);
    bool IsTargetRun() const { return TargetRun.SchemaVersion == 1; }
    const FRunTargetState& GetTargetRunState() const { return TargetRun; }
    FGuid GetNoonDuelParticipant() const { return RunNoonDuel::Participant(TargetRun, CompletedNodes.Num()); }
    // The local candidate pool is never saved. An empty draw mirrors the departing party.
    // 로컬 후보 목록은 저장하지 않습니다. 추첨 후보가 없으면 출전 파티를 복제합니다.
    void SetLocalSnapshotCandidates(TArray<FPartySnapshotCandidate> Candidates) { LocalSnapshotCandidates = MoveTemp(Candidates); }
    // Dummy players join only real play on the default save slot; tests can opt in.
    // 더미 유저는 기본 저장 슬롯의 실제 플레이에만 나오며 테스트에서는 따로 켤 수 있습니다.
    void EnablePvpDummies() { bPvpDummies = true; }
    // How the Nth PvP of the current Run ended; the opponent it met is GetTargetRunState().PvpMatch.Rounds[N - 1].
    // 현재 Run의 N번째 PvP가 어떻게 끝났는지이며 그때 만난 상대는 GetTargetRunState().PvpMatch.Rounds[N - 1]입니다.
    ERunPvpRoundResult GetPvpRoundResult(int32 Round) const { return TargetRun.GetPvpRoundResult(Round, CompletedNodes.Num(), Phase == ERunPhase::Defeat); }
    // The local profile a single-player Run takes its starting rating from and settles into once when it ends. Empty leaves Runs unrated.
    // The real profile is used only with the default save slot, so isolated development slots never move it.
    // 싱글플레이 Run이 시작 평점을 가져오고 끝날 때 한 번 정산하는 로컬 프로필입니다. 비어 있으면 Run에 평점을 매기지 않습니다.
    // 실제 프로필은 기본 저장 슬롯에서만 쓰므로 분리한 개발용 슬롯은 프로필을 바꾸지 않습니다.
    void SetRatingProfileSlot(const FString& Slot);
    FString GetLocalRatingProfileSlot() const { return SaveSlot == TEXT("ProjectA_Run") ? PlayerRatingProfile::DefaultSlot : TEXT(""); }
    void UseLocalRatingProfile() { SetRatingProfileSlot(GetLocalRatingProfileSlot()); }
    bool ReadPlayerRating(int32& OutRating, FText& OutError) const;
    FRunRatingView GetRunRatingView() const;
    // Apply the settlement the saved Run still owes, by Run ID, without loading or continuing that Run.
    // True when nothing is owed any more. A failure keeps the save, so the menu can try again and must not start a Run over it.
    // 저장된 Run이 남긴 정산을 그 Run을 불러오거나 이어가지 않고 Run ID로 반영합니다.
    // 남은 정산이 없으면 true입니다. 실패하면 저장을 유지하므로 메뉴에서 다시 시도할 수 있으며 그 위에 새 Run을 시작하지 않습니다.
    bool RetryPendingRating(FText& OutError);
    // Choices recorded so far; they are saved with the Run and exported as one JSON history per Run.
    // 지금까지 기록한 선택이며 Run과 함께 저장하고 Run마다 JSON 기록 하나로 내보냅니다.
    const FRunChoiceLog& GetChoiceLog() const { return ChoiceLog; }
    // Empty keeps the default: only real play on the default save slot or a managed Run exports, to Saved/RunHistory.
    // 비어 있으면 기본 동작이며 기본 저장 슬롯의 실제 플레이와 관리 Run만 Saved/RunHistory로 내보냅니다.
    void SetChoiceHistoryDirectory(const FString& Directory, const FString& Source = TEXT("Play"));
    bool GetCurrentCombatArenaId(FName& OutArenaId, FText& OutError) const;
    bool ResolveMemberProfession(const FRunPartyMember& Member, FProfessionDefinition& OutProfession, FText& OutError) const;
    // Resolve a member's grown and equipped profession for an explicit Run state, such as a save candidate.
    // 저장 후보 같은 명시적인 Run 상태에서 캐릭터의 성장·장착 반영 직업 값을 해석합니다.
    static bool ResolveProfessionAt(const UPartyDefinitionDataAsset& Catalog, const FRunTargetState& Target, int32 CompletedCombats, const FRunPartyMember& Member, FProfessionDefinition& OutProfession, FText& OutError);
    const FRunRecoveryState& GetRecoveryState() const { return TargetRun.Recovery; }
    bool PurchaseRecoveryOffer(const FRunAccountId& AccountId, FGuid CharacterId, FName OfferId, FText& OutError, int32 ExpectedRevision);

    // Accept validated data from a future authority layer; this API does not authenticate accounts.
    // 향후 권위 계층의 데이터를 검증해 받으며 이 API 자체는 계정을 인증하지 않습니다.
    bool InitializeRunWithIdentity(const TArray<FRunPartyMember>& Members, const FRunIdentityData& Identity, FText& OutError, bool bTarget = false);

    // Managed development runs use an immutable caller context and a separate canonical store.
    // 관리 개발 Run은 변경할 수 없는 호출자 문맥과 별도 기준 저장소를 사용합니다.
    bool ConfigureLocalDevelopmentCaller(const FLocalDevelopmentCallerContext& Context, FText& OutError);
    bool CreateManagedRun(const TArray<FRunPartyMember>& Members, const FRunIdentityData& Identity, FText& OutError, bool bTarget = false);
    bool ReadManagedRun(FGuid RunId, FManagedRunPreview& OutPreview, FText& OutError) const;
    TArray<FManagedRunPreview> FindManagedTownRuns() const;
    bool ResumeManagedRun(const FRunAuthorityStamp& ExpectedStamp, const TArray<FRunAccountId>& HumanParticipants, FText& OutError);
    bool SetManagedResumeTarget(FGuid RunId, FText& OutError);
    FGuid GetManagedResumeTarget() const { return ManagedResumeTarget; }
    // The world owner must stop encounter execution before releasing the lease and active memory.
    // 월드 소유자는 lease와 활성 메모리를 해제하기 전에 인카운터 실행을 멈춰야 합니다.
    void CloseManagedRun();
    bool ConfirmManagedResumeStarted(FText& OutError);
    // Arm only the pending menu travel; its failure handler survives destruction of the old controller.
    // 대기 중인 메뉴 이동만 감시하며 실패 처리는 이전 컨트롤러가 파괴된 뒤에도 유지됩니다.
    bool BeginManagedMenuTravel(FText& OutError);
    const FRunParticipationData& GetParticipation() const { return Participation; }
    const FRunAccountId& GetLocalCaller() const { return LocalCallerContext.AccountId; }
    const FRunAuthorityStamp& GetManagedStamp() const { return ManagedStamp; }
    bool IsManagedRun() const { return bManagedRun; }
    bool HasManagedLease() const;
    bool IsManagedResumePending() const { return bManagedResumePending; }

    UFUNCTION(BlueprintPure, Category = "Run|Identity")
    const FRunIdentityData& GetRunIdentity() const { return RunIdentity; }

    UFUNCTION(BlueprintPure, Category = "Run")
    const TArray<FRunPartyMember>& GetPartyMembers() const { return PartyMembers; }

    UFUNCTION(BlueprintPure, Category = "Run")
    const TArray<FRunNodeDefinition>& GetNodes() const { return Nodes; }

    UFUNCTION(BlueprintPure, Category = "Run")
    const TArray<FName>& GetCompletedNodes() const { return CompletedNodes; }

    UFUNCTION(BlueprintPure, Category = "Run")
    ERunPhase GetPhase() const { return Phase; }

    UFUNCTION(BlueprintPure, Category = "Run")
    ECombatResult GetLastResult() const { return LastResult; }
    const FCombatReport& GetCombatReport() const { return CombatReport; }

    UFUNCTION(BlueprintPure, Category = "Run")
    FName GetCurrentNodeId() const { return CurrentNodeId; }

    UFUNCTION(BlueprintPure, Category = "Run")
    FName GetCurrentEncounterId() const { return CurrentEncounterId; }

    UFUNCTION(BlueprintPure, Category = "Run")
    bool CanStartNode(FName NodeId) const;

    bool BeginEncounter(FName NodeId, FGameplayTag DifficultyTag = FGameplayTag());
    bool MarkCombatStarted();
    bool CompleteEncounter(ECombatResult Result);
    // Publish final party HP in the same durable transaction as the encounter result.
    // 전투 결과와 같은 저장 트랜잭션에서 파티의 최종 HP를 공개합니다.
    bool CompleteEncounter(ECombatResult Result, const TMap<int32, float>& FinalPartyHP);
    bool CompleteEncounter(ECombatResult Result, const TMap<int32, float>& FinalPartyHP, const TMap<int32, TArray<FRunConsumableStack>>& FinalConsumables,
        const TMap<int32, float>* FinalPartyMP = nullptr, const FCombatReport* Report = nullptr, const TMap<int32, int32>& FinalPartyAmmo = {});
    bool AbortEncounter();
    bool ContinueRun();
    bool VoteTown(const FRunAccountId& Account, FName ExpectedNode, FGameplayTag Destination);
    bool CanContinueAfterRewards() const;
    bool SelectGoldReward(const FRunAccountId& AccountId, FGuid CharacterId, FName ExpectedNodeId, int32 ChoiceIndex, FText& OutError);
    const FRunGoldRewardState& GetGoldRewardState() const { return GoldRewardState; }
    TArray<FGuid> GetGoldRewardRecipientIds() const;
    bool SelectRunEncounter(FName EncounterId);
    // In a town, leaving a building returns to the overview; leaving the overview departs for the next combat.
    // 마을에서는 건물을 나오면 전경으로 돌아가고 전경에서 나가면 다음 전투로 출발합니다.
    bool LeaveRunEncounter();
    // The town quest NPC offers the next PvE; departing without it skips that PvE (no combat, reward or growth).
    // 마을 퀘스트 NPC가 다음 PvE를 제안하며 받지 않고 출발하면 그 PvE를 건너뜁니다(전투·보상·성장 없음).
    bool IsPveQuestAvailable() const;
    bool SkipPveQuest();
    // The quest board can go back to its town before a monster is chosen; the visit reopens with the same shop stock.
    // 몬스터를 고르기 전 퀘스트 게시판에서 마을로 돌아갈 수 있으며 같은 상점 진열로 방문을 다시 엽니다.
    bool CanReturnToTown() const;
    bool ReturnToTown();
    // The stay covers the town, its buildings and the quest board; the quest itself does not consume it.
    // 체류 시간은 마을·건물·퀘스트 게시판에서 흐르며 퀘스트 전투 중에는 흐르지 않습니다.
    bool IsTownStayOpen() const;
    float GetTownSecondsLeft() const;
    // Returns true once no time is left. The value is stored with the next checkpoint.
    // 남은 시간이 없으면 true를 반환하며 값은 다음 저장에 함께 기록합니다.
    bool AdvanceTownStay(float Seconds);
    // Close the open building and depart for the PvP battle, skipping a quest that was not taken.
    // 열린 건물을 닫고 PvP로 출발하며 받지 않은 퀘스트는 건너뜁니다.
    bool EndTownStay();
    bool PurchaseShopOffer(const FRunAccountId& BuyerAccountId, FGuid CharacterId, FName OfferId, FText& OutError, int32 ExpectedShopRevision = INDEX_NONE);
    bool PurchaseShopOffer(const FRunAccountId& BuyerAccountId, const FRunShopPurchaseCommand& Command, TArray<FRunBagItemNotice>& OutNotices, FText& OutError);
    bool CanChangeEquipment(const FRunAccountId& AccountId, FGuid CharacterId, FText& OutError) const;
    bool ChangeEquipment(const FRunAccountId& AccountId, const FRunEquipmentCommand& Command, FText& OutError);
    bool ChangeTacticAlly(const FRunAccountId& AccountId, const FRunTacticAllyCommand& Command, FText& OutError);
    bool ChangeSkillPriority(const FRunAccountId& AccountId, const FRunSkillCommand& Command, FText& OutError);
    bool ChangeBagItem(const FRunAccountId& AccountId, const FRunBagItemCommand& Command, TArray<FRunBagItemNotice>& OutNotices, FText& OutError);
    bool UseTownService(const FRunAccountId& AccountId, const FRunTownServiceCommand& Command, FText& OutError);
    bool UseTownEncounter(const FRunAccountId& AccountId, const FRunTownEncounterCommand& Command, FText& OutError);
    bool CanSellItem(const FRunAccountId& AccountId, const FRunItemSaleCommand& Command, FText& OutError) const;
    bool SellItem(const FRunAccountId& AccountId, const FRunItemSaleCommand& Command, FText& OutError);
    const FRunSkillShopState& GetSkillShopState() const { return SkillShopState; }
    const FRunItemShopState& GetItemShopState() const { return ItemShopState; }
    bool CanShowItemShopReroll() const;
    const FRunWeaponSkillRulesState& GetWeaponSkillRules() const { return WeaponSkillRules; }
    bool UsesWeaponSkills() const { return WeaponSkillAcquisitionVersion == 1; }
    // Monster loot and plunder go to a lone human, or to each human separately in a co-op town Run.
    // 몬스터 전리품과 약탈은 인간이 한 명이면 그 사람에게, 협동 마을 Run에서는 인간마다 따로 지급합니다.
    bool UsesPersonalSpoils() const { return UsesPersonalTown() || GetHumanLoadoutCharacterIds().Num() == 1; }
    // Co-op characters use buildings, shops and rewards on their own while the party phase stays in town.
    // 협동 캐릭터는 파티 단계가 마을에 머무는 동안 건물·상점·보상을 각자 이용합니다.
    bool UsesPersonalTown() const;
    bool HasParticipationRoster() const { return bManagedRun || !Participation.HumanParticipants.IsEmpty(); }
    bool IsTownPaused() const { return bTownPaused; }
    const TArray<FRunAccountId>& GetMissingTownAccounts() const { return MissingTownAccounts; }
    bool SuspendTownFor(const FRunAccountId& AccountId);
    bool ConfirmTownReturn(const FRunAccountId& AccountId);
    bool ResumeTown(const FRunAccountId& Host);
    bool ConvertMissingToAI(const FRunAccountId& Host, const FRunAccountId& AccountId, FText& OutError);
    bool ReadyForTownPvp(const FRunAccountId& AccountId, FName ExpectedNodeId, FText& OutError);
    bool IsTownPartyReady() const;
    const FRunPersonalState* FindPersonalState(FGuid CharacterId) const;
    // Run the reader while the subsystem shows this character's own building, stock and reward.
    // 서브시스템이 이 캐릭터의 건물·진열·보상을 보여 주는 동안 읽기 함수를 실행합니다.
    bool ReadPersonal(FGuid CharacterId, TFunctionRef<void()> Reader);
    bool EnterTownBuilding(const FRunAccountId& AccountId, FGuid CharacterId, FName EncounterId, FText& OutError);
    bool ExitTownBuilding(const FRunAccountId& AccountId, FGuid CharacterId, FText& OutError);
    bool ShowQuestBoard(const FRunAccountId& AccountId, FGuid CharacterId, bool bOpen, FText& OutError);
    // Every current human votes once and may change it until the last vote decides the quest.
    // 현재 인간 참가자가 한 표씩 가지며 마지막 표로 확정되기 전까지 바꿀 수 있습니다.
    bool VoteQuest(const FRunAccountId& AccountId, FGameplayTag Choice, FText& OutError);
    // Carry out a stored decision: skip the quest, or depart so its battle can start.
    // 저장한 결정에 따라 퀘스트를 건너뛰거나 전투를 시작하도록 출발합니다.
    bool ApplyQuestDecision(bool bTimeUp = false);
    const FRunQuestVoteState& GetQuestVote() const { return QuestVote; }
    TArray<FRunAccountId> GetHumanAccounts() const;
    const FRunEncounterProgress& GetEncounterProgress() const { return EncounterProgress; }
    void UpdatePartyMemberHP(int32 SlotIndex, float CurrentHP);

    FOnRunStateChanged OnRunStateChanged;
    // Sent once after the departure that includes the companions' actions is saved.
    // 동료의 행동이 담긴 출발을 저장한 뒤 한 번 알립니다.
    FOnCompanionsActed OnCompanionsActed;

    bool SaveCheckpoint(FText& OutError);
    bool LoadCheckpoint(FText& OutError);
    bool CanContinueSavedRun(FText& OutError) const;
    bool HasCheckpointFile() const;
    // The menu opens Standalone and cannot bind accounts from a cooperative or authenticated session.
    // 메뉴는 Standalone으로 열리며 협동 또는 인증 세션의 계정을 연결할 수 없습니다.
    bool CanContinueStandaloneSavedRun(FText& OutError) const;
    bool LoadStandaloneCheckpoint(FText& OutError);
    // Confirmation binds surrender to the currently eligible Standalone save, including its exact contents.
    // 확인은 현재 이어갈 수 있는 싱글플레이 저장의 정확한 내용에 진행 포기를 연결합니다.
    bool GetStandaloneSurrenderToken(FString& OutToken, FText& OutError) const;
    bool SurrenderStandaloneSavedRun(const FString& ExpectedToken, FText& OutError);
    void EnableCheckpointSaving(const FString& Slot = FString());
    // Clear only transient development-room state without writing or deleting any save.
    // 저장을 기록하거나 삭제하지 않고 개발용 방의 일시적인 상태만 비웁니다.
    void ResetDevelopmentRun();
    const FText& GetSaveError() const { return SaveError; }
    bool CommitCombatCheckpoint(const FCombatCheckpointData& Checkpoint, FText& OutError, bool bConfirmAutoStart = false);
    const FCombatCheckpointData& GetCombatCheckpoint() const { return CombatCheckpoint; }
    bool HasCombatCheckpoint() const { return CombatCheckpoint.Revision > 0; }
    bool IsCheckpointSavingEnabled() const { return bCheckpointSaving; }
    bool ValidateCheckpointHost(const FRunAccountId& AccountId, FText& OutError) const;

private:
    struct FPersonalScope;
    struct FCompanionTurn;
#if WITH_DEV_AUTOMATION_TESTS
    friend class FRunCandidatePublicationTest;
#endif

    bool ValidateSave(const URunSaveGame* Save, FText& OutError) const;
    // Resolve the selected catalog or the native default; never returns null.
    // 선택한 목록 또는 기본 목록을 반환하며 null을 반환하지 않습니다.
    const UPartyDefinitionDataAsset* GetPartyCatalog() const;
    // Resolve the catalog's encounter pool or the native default; never returns null.
    // 목록의 인카운터 풀 또는 기본 풀을 반환하며 null을 반환하지 않습니다.
    const URunEncounterPoolDataAsset* GetEncounterPool() const;
    bool LeaveTownBuilding();
    bool SkipQuest(bool bTimeUp);
    bool BuildSpoils(FRunGoldRewardState& Pending, FRunGoldRewardState& OutReward, int32 InnTarget = INDEX_NONE);
    // Match the opponent of the Snapshot battle a save candidate is setting out for; a PvE departure changes nothing.
    // 저장 후보가 출발하려는 Snapshot 전투의 상대를 배정하며 PvE 출발에는 아무것도 바꾸지 않습니다.
    bool AssignPvpOpponent(URunSaveGame& Save, FText& OutError) const;
    bool CanRateRun(const FRunIdentityData& Identity, const FRunTargetState& Target) const;
    static int32 GetRunRatingDelta(const URunSaveGame& Save);
    // Record in a save candidate that decides the Run what the profile is about to take.
    // Run의 결과를 정하는 저장 후보에 프로필이 반영할 변동을 기록합니다.
    void StageRatingSettlement(URunSaveGame& Save) const;
    void SettleRunRating(URunSaveGame& Save);
    bool SettleSavedRating(const URunSaveGame& Save, FText& OutError);
    void ClearSavedRating(URunSaveGame& Save, bool bWrite);
    FString ResolveChoiceHistoryDirectory() const;
    // Rewrite the Run's history file when its records or outcome changed since the last export.
    // 마지막 내보내기 이후 기록이나 결과가 바뀌었을 때 Run의 기록 파일을 다시 씁니다.
    void PublishChoiceHistory(const URunSaveGame& Save, const FString& Outcome);
    static void StashTownShopStock(URunSaveGame& Save);
    static bool OpenTownShopStock(URunSaveGame& Save, const FRunEncounterOffer& Offer, FText& OutError);
    TArray<FGuid> GetHumanLoadoutCharacterIds() const;
    // Let every living character without a human recover, equip, buy and use personal encounters in the departure save.
    // 인간이 조작하지 않는 생존 캐릭터가 출발 저장 안에서 회복·장착·구매하고 개인 사건을 이용합니다.
    void ActTownCompanions(URunSaveGame& Save, TArray<FRunCompanionReport>& OutReports) const;
    // Give each of them its own loot or plunder of the won battle once, in the save that brings the party to town.
    // 전투에서 이기고 마을에 도착하는 저장에서 각자의 전리품이나 약탈 장비를 한 번만 지급합니다.
    void SettleCompanionSpoils(URunSaveGame& Save) const;
    // Validate and apply one use to a save candidate; people and companions share it.
    // 인카운터 이용 한 번을 검증해 저장 후보에 적용하며 인간과 동료가 함께 씁니다.
    bool ApplyTownEncounter(URunSaveGame& Save, const FRunAccountId& AccountId, const FRunTownEncounterCommand& Command, FText& OutError) const;
    TStrongObjectPtr<URunSaveGame> ReadContinuableSave(bool bStandaloneOnly, FText& OutError, FString* OutToken = nullptr) const;
    TStrongObjectPtr<URunSaveGame> ReadSurrenderCandidate(FString& OutToken, FText& OutError) const;
    bool LoadCheckpointInternal(bool bStandaloneOnly, FText& OutError);
    URunSaveGame* CreateSaveData(const FCombatCheckpointData* PendingCheckpoint = nullptr) const;
    URunSaveGame* CreateInitialSaveData(const TArray<FRunPartyMember>& Members, const FRunIdentityData& Identity, FText& OutError) const;
    enum class ESavePolicy : uint8
    {
        FollowRun,
        RequireWrite,
        ConfirmAutoStart,
        ConvertTownParticipant
    };

    bool WriteSaveData(URunSaveGame* Save, FText& OutError, ESavePolicy Policy = ESavePolicy::FollowRun);
    bool CommitSaveCandidate(URunSaveGame* Save, FText& OutError, ESavePolicy Policy = ESavePolicy::FollowRun);
    void ApplySaveData(const URunSaveGame* Save, bool bResetPendingReward = true);
    void RetainValidationAssets();
    // Reset every in-memory Run field shared by all Run teardown paths; callers broadcast.
    // 모든 Run 종료 경로가 공유하는 메모리 Run 필드를 초기화하며 브로드캐스트는 호출자가 합니다.
    void ClearRunMemory();
    bool ReadManagedSave(FGuid RunId, FRunAuthorityRecordData& OutRecord, TStrongObjectPtr<URunSaveGame>& OutSave, FText& OutError) const;
    bool CanMutateManagedRun() const;
    bool ContinueToVisit(URunSaveGame* Save);
    bool PrepareVisit(URunSaveGame* Save);
    void ClearManagedMenuTravel();
    void HandleManagedTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString);
    bool InitializeStandaloneRun(const TArray<FRunPartyMember>& Members, bool bTarget, FText& OutError, bool bRequirePersistence = false);
    bool InitializeIdentifiedRun(const TArray<FRunPartyMember>& Members, const FRunIdentityData& Identity, bool bTarget, FText& OutError, bool bRequirePersistence = false);
    bool ConfigureTargetRun(URunSaveGame* Save, FText& OutError) const;
    // Append the route nodes the Run still lacks: its starting tiers, then one repeated tier per passed PvP loss.
    // Run에 아직 없는 경로 노드를 덧붙입니다. 시작 구간들, 그 뒤로는 넘긴 PvP 패배마다 반복 구간 하나입니다.
    static void ExtendTargetRoute(URunSaveGame& Save);
    bool ConfigureRecoveryRun(URunSaveGame* Save, FText& OutError) const;
    bool ValidateRecoverySave(const URunSaveGame* Save, FText& OutError) const;
    const FRunPartyMember* ResolveInventoryActor(const FRunAccountId& AccountId, FGuid CharacterId, FText& InOutError) const;
    bool ValidateEquipmentChange(const URunSaveGame& Save, FRunPartyMember& Member, bool bLoadMeshes, FText& OutError) const;
    bool CommitBagItem(URunSaveGame& Save, const FRunBagItemCommand& Command, TArray<FRunBagItemNotice>& OutNotices, FText& OutError);
    const FRunPartyMember* ResolveRecoveryActor(const FRunAccountId& AccountId, FGuid CharacterId, FText& OutError) const;
    FString SaveSlot = TEXT("ProjectA_Run");
    bool bCheckpointSaving = false;
    FText SaveError;
    FLocalDevelopmentCallerContext LocalCallerContext;
    FRunAuthorityStamp ManagedStamp;
    FGuid ManagedResumeTarget;
    TUniquePtr<FLocalRunAuthorityLease> ManagedLease;
    bool bHasLocalCallerContext = false;
    bool bManagedRun = false;
    bool bManagedResumePending = false;
    FGuid ManagedTravelSessionId;
    FName ManagedTravelContextHandle;
    TWeakObjectPtr<UEngine> ManagedTravelEngine;
    FDelegateHandle ManagedTravelFailureHandle;

    UPROPERTY(Transient)
    FRunParticipationData Participation;

    UPROPERTY(Transient)
    FRunEncounterProgress EncounterProgress;

    UPROPERTY(Transient)
    FRunTargetState TargetRun;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UObject>> ValidationAssets;

    UPROPERTY(Transient)
    TArray<FPartySnapshotCandidate> LocalSnapshotCandidates;
    bool bPvpDummies = false;
    FString RatingSlot;
    // The profile as last settled by this subsystem; its latest settlement tells whether the current Run is already applied.
    // 이 서브시스템이 마지막으로 정산한 프로필이며 최근 정산으로 현재 Run을 이미 반영했는지 알 수 있습니다.
    FPlayerRatingProfile SettledRatingProfile;

    UPROPERTY(Transient)
    FRunRatingSettlement PendingRating;
    FString ChoiceHistoryDirectory;
    FString ChoiceHistorySource = TEXT("Play");
    // Run, record count and outcome of the last export.
    // 마지막으로 내보낸 Run·기록 수·결과입니다.
    FString ExportedChoiceHistory;

    UPROPERTY(Transient)
    FRunChoiceLog ChoiceLog;

    UPROPERTY(Transient)
    FRunSkillShopState SkillShopState;

    UPROPERTY(Transient)
    FRunItemShopState ItemShopState;

    mutable TOptional<bool> CachedItemShopReroll;

    UPROPERTY(Transient)
    int32 WeaponSkillAcquisitionVersion = 0;

    UPROPERTY(Transient)
    FRunWeaponSkillRulesState WeaponSkillRules;

    UPROPERTY(Transient)
    FRunGoldRewardState GoldRewardState;

    // Retain unpublished rolls while a terminal checkpoint write is retried.
    // 종료 체크포인트 저장을 재시도하는 동안 공개하지 않은 추첨 결과를 유지합니다.
    UPROPERTY(Transient)
    FRunGoldRewardState PendingGoldRewardState;

    UPROPERTY(Transient)
    TMap<FGuid, FRunGoldRewardState> PendingPersonalRewards;

    UPROPERTY(Transient)
    TArray<FRunPersonalState> PersonalStates;

    UPROPERTY(Transient)
    FRunQuestVoteState QuestVote;

    // The live server owns disconnections. Checkpoints preserve the clock, votes, readiness and control modes.
    // 연결 여부는 실행 중인 서버가 관리하고 남은 시간·표·준비·조작 상태는 체크포인트에 보관합니다.
    TArray<FRunAccountId> MissingTownAccounts;
    bool bTownPaused = false;

    // The character whose personal state is laid over the shared fields right now.
    // 지금 공용 값 위에 개인 상태를 덧씌운 캐릭터입니다.
    FGuid ActivePersonalId;
    mutable TMap<FGuid, TPair<int32, bool>> CachedPersonalRerolls;

    UPROPERTY(Transient)
    FCombatCheckpointData CombatCheckpoint;

    UPROPERTY(Transient)
    FRunIdentityData RunIdentity;

    UPROPERTY(Transient)
    TArray<FRunPartyMember> PartyMembers;

    UPROPERTY(Transient)
    TArray<FRunNodeDefinition> Nodes;

    UPROPERTY(Transient)
    TArray<FName> CompletedNodes;

    UPROPERTY(Transient)
    FName CurrentNodeId;

    UPROPERTY(Transient)
    FName CurrentEncounterId;

    UPROPERTY(Transient)
    float TownSecondsLeft = -1.f;

    UPROPERTY(Transient)
    ERunPhase Phase = ERunPhase::None;

    UPROPERTY(Transient)
    ECombatResult LastResult = ECombatResult::None;

    UPROPERTY(Transient)
    FCombatReport CombatReport;
};
