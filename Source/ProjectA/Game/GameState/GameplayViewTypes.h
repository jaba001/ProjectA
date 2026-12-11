#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunTypes.h"
#include "Game/Run/RunEncounterTypes.h"
#include "Game/Run/RunDungeonTypes.h"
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
    UPROPERTY()
    bool bSnapshotPreview = false;

    UPROPERTY()
    TArray<FPartySnapshotMember> SnapshotOpponentMembers;

    UPROPERTY()
    TArray<FRunPartyCombatStatsView> SnapshotPartyStats;

    UPROPERTY()
    int32 CombatEntranceDirection = INDEX_NONE;

    UPROPERTY()
    FRunEncounterProgress EncounterProgress;

    // Replicate the frozen presentation plan without granting clients progression authority.
    // 진행 권한을 클라이언트에 부여하지 않고 고정된 표시 계획을 복제합니다.
    UPROPERTY()
    FRunDungeonState DungeonState;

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
