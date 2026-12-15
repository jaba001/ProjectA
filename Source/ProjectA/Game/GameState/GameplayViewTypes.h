#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunTypes.h"
#include "Game/Run/RunEncounterTypes.h"
#include "Game/Run/RunSkillShopTypes.h"
#include "Game/Run/RunWeaponSkillTypes.h"
#include "Game/Run/RunGoldRewardTypes.h"
#include "Game/Run/RunPveDifficultyTypes.h"
#include "Game/Snapshot/PartySnapshotTypes.h"
#include "Types/CombatResult.h"
#include "GameplayViewTypes.generated.h"

class URunStateSubsystem;

USTRUCT()
struct PROJECTA_API FRunPartyCombatStatsView
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid CharacterId;

    UPROPERTY()
    float MaxHP = 0.f;

    UPROPERTY()
    float Speed = 0.f;
};

USTRUCT()
struct PROJECTA_API FRunShopBuyerView
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid CharacterId;

    UPROPERTY()
    float MaxHP = 0.f;

    UPROPERTY()
    float MaxMP = 0.f;
};

// Read-only presentation values; clients never restore this projection into an authoritative Run.
// 읽기 전용 표시 값이며 클라이언트는 이 뷰를 권위 Run으로 복원하지 않습니다.
USTRUCT()
struct PROJECTA_API FGameplayViewState
{
    GENERATED_BODY()

    UPROPERTY()
    ERunPhase Phase = ERunPhase::None;

    UPROPERTY()
    ECombatResult LastResult = ECombatResult::None;

    UPROPERTY()
    FText FlowMessage;

    UPROPERTY()
    TArray<FRunPartyMember> PartyMembers;

    UPROPERTY()
    TArray<FRunNodeDefinition> Nodes;

    UPROPERTY()
    TArray<FName> CompletedNodes;

    UPROPERTY()
    TArray<FName> AvailableNodes;

    // Send derived difficulty previews without exposing editable Run rules to clients.
    // 클라이언트에 수정 가능한 Run 규칙을 노출하지 않고 파생 난이도 미리보기를 전달합니다.
    UPROPERTY()
    TArray<FRunPveDifficultyOffer> PveDifficultyOffers;

    // Preview only the assigned opponent; future groups remain on the authority.
    // 배정된 상대만 미리 표시하며 이후 묶음은 권위 측에 유지합니다.
    // The town quest NPC offers the next PvE; the gate skips it.
    // 마을 퀘스트 NPC가 다음 PvE를 제안하며 성문은 그것을 건너뜁니다.
    UPROPERTY()
    bool bPveQuestAvailable = false;

    // The quest board may return to its town before a monster is chosen.
    // 퀘스트 게시판은 몬스터를 고르기 전 마을로 돌아갈 수 있습니다.
    UPROPERTY()
    bool bCanReturnToTown = false;

    // Lives left for party wipes (-1 outside target Runs) and whether the shown result is a revive.
    // 전멸에 쓸 남은 목숨(목표 Run이 아니면 -1)과 표시 중인 결과가 부활인지 여부입니다.
    UPROPERTY()
    int32 LivesRemaining = -1;

    UPROPERTY()
    bool bRevived = false;

    // A lost PvP waits on its map for a retry against the same tier.
    // 진 PvP가 같은 구간 재도전을 지도에서 기다립니다.
    UPROPERTY()
    bool bPvpRetry = false;

    // PvP wins so far; the target Run ends at the last Snapshot node's win.
    // 지금까지의 PvP 승수이며 목표 Run은 마지막 Snapshot 노드 승리로 끝납니다.
    UPROPERTY()
    int32 PvpWins = 0;

    UPROPERTY()
    int32 PvpWinsTarget = 0;

    UPROPERTY()
    bool bSnapshotPreview = false;

    UPROPERTY()
    TArray<FPartySnapshotMember> SnapshotOpponentMembers;

    UPROPERTY()
    TArray<FRunPartyCombatStatsView> SnapshotPartyStats;

    UPROPERTY()
    FRunEncounterProgress EncounterProgress;

    // Town whose scenery the party sees; skipping a PvE quest keeps the town just left instead of the unseen PvP town.
    // 파티가 보는 풍경의 마을이며 PvE 퀘스트를 건너뛰면 보지 않은 PvP 마을 대신 방금 떠난 마을을 유지합니다.
    UPROPERTY()
    FGameplayTag PresentedTownTag;

    UPROPERTY()
    FText PresentedTownName;

    UPROPERTY()
    FRunSkillShopState SkillShopState;

    UPROPERTY()
    FRunItemShopState ItemShopState;

    UPROPERTY()
    bool bCanRerollItemShop = false;

    UPROPERTY()
    TArray<FRunWeaponRarityRule> ItemRarities;

    UPROPERTY()
    FRunRecoveryState RecoveryState;

    UPROPERTY()
    int32 TargetCompletedSteps = 0;

    UPROPERTY()
    bool bTargetRun = false;

    // Town Runs count twenty combats plus twenty towns; other target Runs count twenty combats plus sixty encounter choices.
    // 마을 Run은 전투 20회와 마을 20곳을, 그 외 목표 Run은 전투 20회와 인카운터 선택 60회를 합산합니다.
    int32 GetTargetTotalSteps() const { return EncounterProgress.IsTownVisit() ? 40 : 80; }

    UPROPERTY()
    FRunGoldRewardState GoldRewardState;

    // Show the completed party rest independently of the unclaimed item choice.
    // 아직 고르지 않은 아이템 보상과 별도로 완료된 파티 휴식을 표시합니다.
    UPROPERTY()
    float VictoryRestHP = 0.0f;

    UPROPERTY()
    TArray<FGuid> GoldRewardRecipientIds;

    UPROPERTY()
    bool bCanContinueAfterRewards = false;

    UPROPERTY()
    TArray<FGuid> ShopBuyerCharacterIds;

    UPROPERTY()
    TArray<FRunShopBuyerView> ShopBuyerViews;

    // Maximum HP and MP of every created character for bag and potion displays.
    // 가방과 물약 표시에 쓰는 모든 생성 캐릭터의 최대 HP·MP입니다.
    UPROPERTY()
    TArray<FRunShopBuyerView> ResourceViews;

    UPROPERTY()
    TArray<FGuid> EquipmentEditableCharacterIds;

    static FGameplayViewState FromRun(const URunStateSubsystem* Run, const FText& Message);

    // Find a created party member by id; returns null for an invalid id or an uncreated slot.
    // id로 생성된 파티원을 찾으며 잘못된 id나 생성되지 않은 슬롯이면 null을 반환합니다.
    const FRunPartyMember* FindCreatedMember(FGuid CharacterId) const
    {
        return CharacterId.IsValid() ? PartyMembers.FindByPredicate([CharacterId](const FRunPartyMember& Candidate) { return Candidate.CharacterId == CharacterId && Candidate.bCreated; }) : nullptr;
    }
};
