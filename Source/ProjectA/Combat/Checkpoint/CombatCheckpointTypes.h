#pragma once

#include "CoreMinimal.h"
#include "Combat/AI/PartyControlTypes.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatReport.h"
#include "Game/Run/RunIdentityTypes.h"
#include "Game/Run/RunSkillPriority.h"
#include "Game/Snapshot/PartySnapshotTypes.h"
#include "Unit/UnitBase.h"
#include "CombatCheckpointTypes.generated.h"

// Checkpoint IDs describe saved units and are never reused as live command IDs.
// 체크포인트 ID는 저장 유닛을 나타내며 실행 중 명령 ID로 재사용하지 않습니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatCheckpointUnit
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FGuid UnitId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    int32 RoundUnitId = INDEX_NONE;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FGuid CharacterId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FRunAccountId OwnerAccountId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    int32 PartySlot = INDEX_NONE;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    ETeam Team = ETeam::Player;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    EPartyControlMode PartyControlMode = EPartyControlMode::Human;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FSoftObjectPath UnitClass;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FText CharacterName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FCharacterAppearanceSelection Appearance;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    float HP = 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    float MaxHP = 100.0f;

    // Checkpoints predating primary stats retain the original speed baseline.
    // 기본 능력치 도입 이전 체크포인트는 기존 속도 기준값을 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    float Speed = 10.0f;

    // Checkpoints saved before primary stats returned load zero Strength and Intelligence.
    // 기본 능력치 재도입 이전 체크포인트는 힘·지능 0으로 읽습니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    float Strength = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    float Intelligence = 0.0f;

    // Checkpoints saved with AP load MP 0 / MaxMP 0, matching their MP-free skill costs.
    // AP로 저장된 체크포인트는 MP 0·최대 MP 0으로 읽어 MP 비용 없는 스킬과 맞춥니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    int32 MP = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    int32 MaxMP = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    int32 HealingItemCount = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    float HealingItemAmount = 40.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    TArray<FRunConsumableStack> Consumables;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    int32 Ammo = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    bool bDead = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    bool bHasTile = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FIntPoint GridCoord = FIntPoint::ZeroValue;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FTransform Transform = FTransform::Identity;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    TArray<FSoftObjectPath> Skills;

    UPROPERTY(SaveGame)
    FRunSkillPriority SkillPriority;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FSoftObjectPath DefaultAttackAbility;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FGameplayTagContainer TownEffects;

    UPROPERTY(SaveGame)
    int32 TownBond = 0;

    // Armor of a quest monster. Older checkpoints load zero, matching the roster their Run froze.
    // 퀘스트 몬스터의 방어도이며 이전 체크포인트는 당시 Run이 고정한 편성과 같은 0으로 읽습니다.
    UPROPERTY(SaveGame)
    float NaturalArmor = 0.f;

    // Older checkpoints load an empty list, which matches the absence of statuses at the time.
    // 이전 체크포인트는 빈 목록으로 읽히며 당시 상태이상이 없던 것과 같습니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    TArray<FCombatStatusEntry> Statuses;

    void PostSerialize(const FArchive& Ar)
    {
        if (Ar.IsLoading() && Dexterity_DEPRECATED != -MAX_flt)
        {
            Speed = Dexterity_DEPRECATED;
            Dexterity_DEPRECATED = -MAX_flt;
        }
    }

private:
    // Preserve old checkpoint speed without serializing retired stats into new saves.
    // 기존 체크포인트의 속도를 보존하며 새 저장에는 폐기된 능력치를 기록하지 않습니다.
    UPROPERTY(SaveGame)
    float Dexterity_DEPRECATED = -MAX_flt;
};

template<>
struct TStructOpsTypeTraits<FCombatCheckpointUnit> : public TStructOpsTypeTraitsBase2<FCombatCheckpointUnit>
{
    enum
    {
        WithPostSerialize = true
    };
};

// Commands reference round-local identifiers instead of live actors or network authority tokens.
// 명령은 실행 액터나 네트워크 권위 토큰 대신 라운드 내부 식별자를 참조합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatCheckpointRoundPlan
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    int32 UnitId = INDEX_NONE;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FCombatRoundCommand Command;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    bool bReady = false;
};

// Schema 3 stores a planning boundary before costs; older sequential schemas remain identifiable.
// 스키마 3은 비용 차감 전 계획 경계를 저장하며 이전 순차 턴 스키마와 구분합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatCheckpointData
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    int32 SchemaVersion = 1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    int32 ContentVersion = 1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FGuid AttemptId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    int64 Revision = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FRunIdentityData Identity;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FName NodeId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FName EncounterId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    int32 CompletedTurnSerial = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    int32 NextTurnIndex = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    TArray<FCombatCheckpointUnit> Units;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    int32 RoundNumber = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    int32 PlanRevision = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    TArray<FCombatCheckpointRoundPlan> RoundPlans;

    UPROPERTY(SaveGame)
    FCombatReport Report;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    bool bHasOpponentSnapshot = false;

    // World-deployed PvE enemies restore their exact transforms without occupying a formation slot.
    // 월드에 배치한 PvE 적은 시작 칸을 점유하지 않고 저장한 위치와 회전으로 복구합니다.
    UPROPERTY(SaveGame)
    bool bWorldPveEnemies = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FPartySnapshot OpponentSnapshot;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Combat|Checkpoint")
    FSoftObjectPath OpponentCatalog;
};
