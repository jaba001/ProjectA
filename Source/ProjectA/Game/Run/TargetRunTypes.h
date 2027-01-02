#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Game/Run/RunEncounterTypes.h"
#include "Game/Run/RunGladiators.h"
#include "Game/Run/RunLevelDesignTypes.h"
#include "Game/Run/RunPersonalTypes.h"
#include "Game/Run/RunPveDifficultyTypes.h"
#include "Game/Run/RunPvpMatchTypes.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Game/Run/RunTownEncounters.h"
#include "Game/Run/RunInnTypes.h"
#include "Game/Snapshot/PartySnapshotTypes.h"
#include "TargetRunTypes.generated.h"

USTRUCT(BlueprintType)
struct PROJECTA_API FTargetRunGroup
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FGameplayTagContainer Tags;
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TArray<FSoftClassPath> EnemyClasses;
    // New level policies freeze the selected monsters while keeping legacy class paths intact.
    // 새 레벨 정책은 기존 클래스 경로를 유지하면서 선택한 몬스터를 고정합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame)
    TArray<FRunMonsterDefinition> EnemyRoster;
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FPartySnapshot Opponent;
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    float MaxHPGrowth = 5.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    float SpeedGrowth = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TArray<int32> GoldChoices;

    void PostSerialize(const FArchive& Ar)
    {
        if (Ar.IsLoading() && AttributeGrowth_DEPRECATED != -MAX_flt)
        {
            SpeedGrowth = AttributeGrowth_DEPRECATED;
            AttributeGrowth_DEPRECATED = -MAX_flt;
        }
    }

private:
    // Carry only the former dexterity growth into speed while preserving the frozen Run table.
    // Run에 고정된 표를 유지하며 기존 공통 성장 중 민첩 성장분만 속도로 이관합니다.
    UPROPERTY(SaveGame)
    float AttributeGrowth_DEPRECATED = -MAX_flt;
};

template<>
struct TStructOpsTypeTraits<FTargetRunGroup> : public TStructOpsTypeTraitsBase2<FTargetRunGroup>
{
    enum
    {
        WithPostSerialize = true
    };
};

// One building slot accepts encounters whose resolved tag matches any listed tag.
// 건물 슬롯 하나는 해석된 태그가 목록 중 하나와 일치하는 인카운터를 받습니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunTownSlot
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame, meta = (Categories = "Encounter"))
    FGameplayTagContainer EncounterTags;
};

// One themed town frozen from TOWNS.csv with its building slots.
// TOWNS.csv에서 고정한 테마 마을 하나와 건물 슬롯입니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunTownDefinition
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame)
    FName TownId;

    UPROPERTY(BlueprintReadOnly, SaveGame)
    FText TownName;

    // Matches the level's building actors and overview camera for this theme.
    // 레벨의 이 테마 건물 액터와 전경 카메라에 대응합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, meta = (Categories = "Town"))
    FGameplayTag TownTag;

    UPROPERTY(BlueprintReadOnly, SaveGame)
    float Weight = 1.0f;

    // One town may participate in multiple visit phases.
    // 한 마을이 여러 방문 구간의 추첨에 참여할 수 있습니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, meta = (Categories = "Town.Visit"))
    FGameplayTagContainer VisitTags;

    UPROPERTY(BlueprintReadOnly, SaveGame)
    TArray<FRunTownSlot> Slots;
};

// The first bath lasts for the visit. Only the bonus expires when combat concludes.
// 첫 입욕 기록은 방문 내내 유지하고 화염 중첩만 전투 종료 시 소모합니다.
USTRUCT()
struct PROJECTA_API FRunHotSpringGuest
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    int32 Count = 0;

    UPROPERTY(SaveGame)
    int32 FireStacks = 0;
};

// Keep the displayed order even while a vote is pending.
// 투표가 끝나기 전에도 화면에 제시한 후보 순서를 유지합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunTownDestination
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    TArray<FGameplayTag> Candidates;

    UPROPERTY(SaveGame)
    FGameplayTag Selected;
};

// Freeze the trial table and chosen encounters in the Run, independent of external sample saves.
// 외부 샘플 저장과 분리하여 시험 수치와 선택한 인카운터를 Run에 고정합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunTargetState
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    int32 SchemaVersion = 0;
    UPROPERTY(BlueprintReadOnly)
    TArray<FTargetRunGroup> Groups;
    // Version zero preserves authored and older Runs without applying current CSV values.
    // 버전 0은 현재 CSV 값을 적용하지 않고 맞춤 정의와 이전 Run을 보존합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    FRunLevelDesignState LevelDesign;
    // Freeze the PvE choice policy and selected tags without altering the baseline groups.
    // 기준 편성을 변경하지 않고 PvE 선택 규칙과 선택한 태그를 고정합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    FRunPveDifficultyState PveDifficulty;
    UPROPERTY(BlueprintReadOnly)
    TArray<FRunEncounterOffer> EncounterPool;
    UPROPERTY(BlueprintReadOnly)
    FGameplayTagQuery EncounterQuery;

    // Version zero keeps saved fixed rotation; new Runs freeze a weighted policy and one original seed.
    // 버전 0은 저장된 고정 순환을 유지하며 새 Run은 가중치 정책과 최초 시드 하나를 고정합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 EncounterSelectionVersion = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 EncounterSeed = 0;

    UPROPERTY(BlueprintReadOnly)
    TArray<FName> CompletedEncounterChoices;
    UPROPERTY(BlueprintReadOnly)
    FSoftObjectPath OpponentCatalog;
    UPROPERTY()
    TMap<FName, FSoftClassPath> SnapshotClasses;
    UPROPERTY()
    TMap<FName, FSoftObjectPath> SnapshotSkills;
    UPROPERTY(BlueprintReadOnly)
    FRunRecoveryState Recovery;

    // Empty keeps the corridor route; frozen towns replace three-door visits with one weighted town per boundary.
    // 비어 있으면 통로 경로를 유지하며 마을을 고정하면 3문 방문을 경계마다 가중 추첨한 마을 한 곳으로 대체합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    TArray<FRunTownDefinition> Towns;

    // Zero preserves independent draws for Runs saved without visit tags.
    // 방문 구간 태그 없이 저장된 Run은 버전 0으로 독립 추첨을 유지합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 TownSelectionVersion = 0;

    // Each entry starts a new visit after the opening town. Only the final entry can await votes.
    // 첫 마을 이후 방문마다 하나씩 기록하고 마지막 기록만 투표를 기다릴 수 있습니다.
    UPROPERTY(SaveGame)
    TArray<FRunTownDestination> Destinations;

    UPROPERTY(SaveGame)
    FRunQuestVoteState DestinationVote;

    bool IsChoosingTown() const { return !Destinations.IsEmpty() && !Destinations.Last().Selected.IsValid(); }

    UPROPERTY(BlueprintReadOnly, SaveGame)
    bool bStarterKitClaimed = false;

    // Keep the last hot spring visit across quests, including repeat visits to a late town.
    // 퀘스트 복귀와 후반 마을 재방문을 구분하도록 마지막 온천 이용 구간을 보관합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 InnVisit = 0;

    UPROPERTY(SaveGame)
    FRunInnTable InnTable;

    UPROPERTY(SaveGame)
    TMap<FGuid, FRunHotSpringGuest> HotSpringGuests;

    // Special encounter uses in the current town visit.
    // 현재 마을 방문의 특수 인카운터 이용 기록입니다.
    UPROPERTY(SaveGame)
    FRunTownEncounterState TownEncounter;

    UPROPERTY(SaveGame)
    FRunGladiatorSeries Gladiators;

    int32 BathCount(FGuid Id, int32 Visit) const
    {
        const FRunHotSpringGuest* Guest = InnVisit == Visit ? HotSpringGuests.Find(Id) : nullptr;
        return Guest ? Guest->Count : 0;
    }

    int32 HotSpringStacks(FGuid Id) const
    {
        const FRunHotSpringGuest* Guest = HotSpringGuests.Find(Id);
        return Guest ? Guest->FireStacks : 0;
    }

    // Route indices of combats the party wiped in and passed; each spent one life and revived the party without reward.
    // The wipe that takes the last life ends the Run and is not recorded here.
    // 파티가 전멸하고 넘긴 전투의 경로 인덱스이며 전멸마다 목숨 하나를 쓰고 보상 없이 부활했습니다.
    // 마지막 목숨을 잃은 전멸은 Run을 끝내므로 여기에 기록하지 않습니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    TArray<int32> LostCombats;

    // Lives gained during this Run on top of the base life; items and other effects raise the count here.
    // 이 Run에서 기본 목숨에 더해 얻은 목숨이며 아이템 등의 효과는 이 값을 늘립니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    int32 BonusLives = 0;

    // Version zero keeps the group opponents; new Runs freeze a matching policy and record the opponent matched for each PvP round.
    // 버전 0은 묶음의 상대를 유지하며 새 Run은 매칭 정책을 고정하고 PvP 회차마다 배정한 상대를 기록합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame)
    FRunPvpMatchState PvpMatch;

    // Every Run starts with three lives, and losing the last one ends it.
    // 모든 Run은 목숨 세 개로 시작하며 마지막 목숨을 잃으면 끝납니다.
    static constexpr int32 BaseLives = 3;

    // Save sanity bound for BonusLives, not a balance value.
    // BonusLives의 저장 검증용 상한이며 밸런스 수치가 아닙니다.
    static constexpr int32 MaxBonusLives = 99;

    // The Run ends at this many PvP wins, and the route starts with one tier (a PvE and a Snapshot battle) per win.
    // Run은 PvP를 이만큼 이기면 끝나며 경로는 승리 하나마다 구간(PvE와 Snapshot 전투) 하나로 시작합니다.
    static constexpr int32 PvpWinGoal = 10;

    // Towns on the longest route without bonus lives, where every life but the last was spent on a lost PvP.
    // 추가 목숨 없이 마지막 하나를 뺀 모든 목숨을 진 PvP에 쓴 가장 긴 경로의 마을 수입니다.
    static constexpr int32 MaxBaseTiers = PvpWinGoal + BaseLives - 1;

    // Longest possible route including every bonus life.
    // 추가 목숨을 모두 포함한 가장 긴 경로입니다.
    static constexpr int32 MaxRouteNodeCount = (MaxBaseTiers + MaxBonusLives) * 2;

    bool IsTownRun() const { return !Towns.IsEmpty(); }
    int32 GetMaxLives() const { return BaseLives + FMath::Clamp(BonusLives, 0, MaxBonusLives); }
    int32 GetLivesRemaining() const { return FMath::Max(0, GetMaxLives() - LostCombats.Num()); }

    // A wipe is survivable only while another life remains after it.
    // 전멸한 뒤에도 목숨이 남을 때만 부활할 수 있습니다.
    bool CanRevive() const { return GetLivesRemaining() > 1; }
    bool IsLostCombat(int32 CombatIndex) const { return LostCombats.Contains(CombatIndex); }

    // Snapshot battles sit on the odd route indices, and a lost one passes without a win.
    // Snapshot 전투는 경로의 홀수 인덱스이며 진 전투는 승수 없이 지나갑니다.
    int32 GetPvpWins(int32 CompletedCombats) const
    {
        int32 Wins = CompletedCombats / 2;
        for (const int32 CombatIndex : LostCombats) if (CombatIndex % 2 != 0 && CombatIndex < CompletedCombats) --Wins;
        return FMath::Max(0, Wins);
    }

    // Each passed PvP loss adds one tier, so the route always ends exactly at the win goal.
    // 넘긴 PvP 패배마다 구간이 하나 늘어 경로는 항상 정확히 목표 승수에서 끝납니다.
    int32 GetExtraTiers() const
    {
        int32 Tiers = 0;
        for (const int32 CombatIndex : LostCombats) if (CombatIndex % 2 != 0) ++Tiers;
        return Tiers;
    }
    int32 GetRouteNodeCount() const { return (PvpWinGoal + GetExtraTiers()) * 2; }

    // Tiers past the frozen groups repeat the last group's monsters, PvP stage, reward, growth and rest.
    // 고정한 묶음을 넘는 구간은 마지막 묶음의 몬스터·PvP 회차·보상·성장·휴식을 반복합니다.
    int32 GetGroupIndex(int32 CombatIndex) const { return FMath::Min(CombatIndex / 2, Groups.Num() - 1); }

    // The stage a Snapshot battle is matched at is its tier, so a tier past the frozen groups is matched like the last one.
    // Snapshot 전투를 매칭하는 회차는 그 전투의 구간이므로 고정한 묶음을 넘는 구간은 마지막 구간처럼 매칭합니다.
    int32 GetPvpStage(int32 CombatIndex) const { return GetGroupIndex(CombatIndex) + 1; }

    // The opponent of the Snapshot battle at a route index: its matched round, or the group's frozen opponent in a Run that predates matching.
    // Null when the index is not a Snapshot battle or its round is not matched yet.
    // 경로 인덱스의 Snapshot 전투 상대이며 배정한 회차의 상대, 매칭 이전 Run에서는 묶음에 고정한 상대입니다.
    // Snapshot 전투가 아니거나 아직 회차를 배정하지 않았으면 null입니다.
    const FPartySnapshot* FindPvpOpponent(int32 CombatIndex) const
    {
        if (CombatIndex < 0 || CombatIndex % 2 == 0) return nullptr;
        if (PvpMatch.SchemaVersion != 0) return PvpMatch.Rounds.IsValidIndex(CombatIndex / 2) ? &PvpMatch.Rounds[CombatIndex / 2].Snapshot : nullptr;
        const int32 GroupIndex = GetGroupIndex(CombatIndex);
        return Groups.IsValidIndex(GroupIndex) ? &Groups[GroupIndex].Opponent : nullptr;
    }

    // How the Nth PvP of the Run (route index 2N - 1) ended, read from the facts that already count wins so no result is stored twice.
    // A finished Snapshot battle is won unless it is a passed loss, the wipe that ended the Run loses the round it happened in, and later rounds are pending.
    // Run의 N번째 PvP(경로 인덱스 2N - 1)가 어떻게 끝났는지이며 이미 승수를 세는 기록에서 읽으므로 결과를 따로 저장하지 않습니다.
    // 끝난 Snapshot 전투는 넘긴 패배가 아니면 승리이고, Run을 끝낸 전멸은 그 전멸이 일어난 회차의 패배이며, 그 뒤 회차는 미정입니다.
    ERunPvpRoundResult GetPvpRoundResult(int32 Round, int32 CompletedCombats, bool bRunDefeated) const
    {
        if (Round < 1 || Round > (CompletedCombats + 1) / 2) return ERunPvpRoundResult::Pending;
        const int32 CombatIndex = Round * 2 - 1;
        if (CombatIndex == CompletedCombats) return bRunDefeated ? ERunPvpRoundResult::Lost : ERunPvpRoundResult::Pending;
        return IsLostCombat(CombatIndex) ? ERunPvpRoundResult::Lost : ERunPvpRoundResult::Won;
    }
};
