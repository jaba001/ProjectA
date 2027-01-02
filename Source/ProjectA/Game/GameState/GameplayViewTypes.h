#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunTypes.h"
#include "Game/Run/RunTownEncounters.h"
#include "Game/Run/RunEncounterTypes.h"
#include "Game/Run/RunSkillShopTypes.h"
#include "Game/Run/RunWeaponSkillTypes.h"
#include "Game/Run/RunGoldRewardTypes.h"
#include "Game/Run/RunPersonalTypes.h"
#include "Game/Run/RunInnTypes.h"
#include "Game/Run/RunPveDifficultyTypes.h"
#include "Game/Rating/PlayerRatingRules.h"
#include "Game/Snapshot/PartySnapshotTypes.h"
#include "Types/CombatResult.h"
#include "Combat/Round/CombatReport.h"
#include "GameplayViewTypes.generated.h"

class APlayerUnit;
class URunStateSubsystem;

USTRUCT()
struct PROJECTA_API FRunPartyPortraitView
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid CharacterId;

    UPROPERTY()
    TSubclassOf<APlayerUnit> CombatClass;

    UPROPERTY()
    float Strength = 0.f;

    UPROPERTY()
    float Agility = 0.f;

    UPROPERTY()
    float Intelligence = 0.f;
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

    UPROPERTY()
    int32 BathCount = 0;

    UPROPERTY()
    int32 HotSpringStacks = 0;

    UPROPERTY()
    FRunInnView Inn;

    UPROPERTY()
    FText CompanionStatus;

    UPROPERTY()
    FText CompanionQuote;

    // Special encounters of the current town as this character sees them.
    // 이 캐릭터가 보는 현재 마을의 특수 인카운터입니다.
    UPROPERTY()
    TArray<FRunTownEncounterView> Encounters;
};

// The server publishes only starts, stops and corrections; each machine counts down to the end time.
// 서버는 시작·정지·보정만 알리며 각 기기가 종료 시각까지 스스로 셉니다.
USTRUCT()
struct PROJECTA_API FTownClockView
{
    GENERATED_BODY()

    UPROPERTY()
    bool bInTown = false;

    UPROPERTY()
    bool bRunning = false;

    UPROPERTY()
    float SecondsLeft = 0.f;

    UPROPERTY()
    double EndServerTime = 0.0;
};

struct FGameplayViewState;

// One co-op character's own building, stock and reward. Only its owner receives it.
// 협동 캐릭터 한 명의 이용 중인 건물·진열·보상이며 소유자에게만 전달합니다.
USTRUCT()
struct PROJECTA_API FGameplayPersonalView
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid CharacterId;

    UPROPERTY()
    FName OpenEncounterId;

    UPROPERTY()
    bool bQuestBoard = false;

    UPROPERTY()
    FRunItemShopState ItemShopState;

    UPROPERTY()
    bool bCanRerollItemShop = false;

    UPROPERTY()
    int32 ServiceRevision = 0;

    UPROPERTY()
    FRunGoldRewardState Reward;

    UPROPERTY()
    FRunInnView Inn;

    UPROPERTY()
    TArray<FRunTownEncounterView> StockEvents;

    static FGameplayPersonalView FromRun(URunStateSubsystem* Run, FGuid CharacterId);
    void ApplyTo(FGameplayViewState& View) const;
};

USTRUCT()
struct PROJECTA_API FRunTownChoiceView
{
    GENERATED_BODY()

    UPROPERTY()
    FGameplayTag TownTag;
    UPROPERTY()
    FText Name;
    UPROPERTY()
    TSoftObjectPtr<UTexture2D> Preview;
    UPROPERTY()
    float PreviewFocusX = 0.5f;
    UPROPERTY()
    int32 Votes = 0;
    UPROPERTY()
    TArray<FGuid> Voters;
    bool bVoted = false;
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
    FCombatReport CombatReport;

    UPROPERTY()
    TArray<FRunTownChoiceView> TownChoices;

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

    // Each co-op participant uses buildings and rewards alone and votes on the quest.
    // 협동 참가자는 건물과 보상을 각자 이용하고 퀘스트는 투표로 정합니다.
    UPROPERTY()
    bool bPersonalTown = false;

    UPROPERTY()
    bool bTownPaused = false;

    UPROPERTY()
    TArray<int32> MissingTownOrdinals;

    UPROPERTY()
    TArray<FGuid> TownReadyCharacters;

    UPROPERTY()
    bool bStarterKitClaimed = false;

    // The quest board may return to its town before a monster is chosen.
    // 퀘스트 게시판은 몬스터를 고르기 전 마을로 돌아갈 수 있습니다.
    UPROPERTY()
    bool bCanReturnToTown = false;

    // Lives left for party wipes and the Run's total lives (-1 outside target Runs), and whether the shown result is a revive.
    // 전멸에 쓸 남은 목숨과 Run의 전체 목숨(목표 Run이 아니면 -1), 표시 중인 결과가 부활인지 여부입니다.
    UPROPERTY()
    int32 LivesRemaining = -1;

    UPROPERTY()
    int32 MaxLives = -1;

    UPROPERTY()
    bool bRevived = false;

    // PvP wins so far and the goal; a lost PvP passes without a win and adds a tier, so the route ends exactly at the goal.
    // 지금까지의 PvP 승수와 목표이며 진 PvP는 승수 없이 넘어가고 구간을 하나 늘려 경로가 정확히 목표 승수에서 끝납니다.
    UPROPERTY()
    int32 PvpWins = 0;

    UPROPERTY()
    int32 PvpWinsTarget = 0;

    // The final result shows the rating change applied to the profile.
    // 최종 결과창에서 프로필에 반영된 평점 변동을 표시합니다.
    UPROPERTY()
    FRunRatingView Rating;

    UPROPERTY()
    bool bSnapshotPreview = false;

    UPROPERTY()
    FSoftObjectPath SnapshotOpponentCatalog;

    UPROPERTY()
    TArray<FPartySnapshotMember> SnapshotOpponentMembers;

    UPROPERTY()
    FString SnapshotOpponentName;

    // Both the inventory and match preview use the party's current models and resolved attributes.
    // 인벤토리와 대전 미리보기에서 파티의 현재 외형과 최종 능력치를 함께 사용합니다.
    UPROPERTY()
    TArray<FRunPartyPortraitView> SnapshotPartyPortraits;

    UPROPERTY()
    FRunEncounterProgress EncounterProgress;

    // Special encounters open in the current town, in display order.
    // 현재 마을에서 열린 특수 인카운터이며 표시 순서대로입니다.
    UPROPERTY()
    TArray<FName> TownEncounters;

    // Town whose scenery the party sees.
    // 파티가 보는 풍경의 마을입니다.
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

    // Town Runs count every combat plus its town; other target Runs count every combat plus its three encounter choices.
    // 마을 Run은 전투마다 마을 한 곳을, 그 외 목표 Run은 전투마다 인카운터 선택 3회를 합산합니다.
    int32 GetTargetTotalSteps() const { return Nodes.Num() * (EncounterProgress.IsTownVisit() ? 2 : 4); }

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

    // Maximum HP and MP of every created character for bag and service displays.
    // 가방과 서비스 표시에 쓰는 모든 생성 캐릭터의 최대 HP·MP입니다.
    UPROPERTY()
    TArray<FRunShopBuyerView> ResourceViews;

    UPROPERTY()
    TArray<FGuid> EquipmentEditableCharacterIds;

    static FGameplayViewState FromRun(const URunStateSubsystem* Run, const FText& Message);

    // Keep the public roster and revision for targeting and synchronization, without personal bag contents.
    // 대상 선택과 동기화에 필요한 공개 명단과 버전만 유지하고 개인 가방 내용은 제외합니다.
    void HideInventories();

    const FRunPartyPortraitView* FindPartyPortrait(FGuid CharacterId) const
    {
        return SnapshotPartyPortraits.FindByPredicate([CharacterId](const FRunPartyPortraitView& Entry) { return Entry.CharacterId == CharacterId; });
    }

    // Find a created party member by id; returns null for an invalid id or an uncreated slot.
    // id로 생성된 파티원을 찾으며 잘못된 id나 생성되지 않은 슬롯이면 null을 반환합니다.
    const FRunPartyMember* FindCreatedMember(FGuid CharacterId) const
    {
        return CharacterId.IsValid() ? PartyMembers.FindByPredicate([CharacterId](const FRunPartyMember& Candidate) { return Candidate.CharacterId == CharacterId && Candidate.bCreated; }) : nullptr;
    }
};
