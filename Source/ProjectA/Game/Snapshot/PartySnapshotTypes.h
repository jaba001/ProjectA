#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunSkillPriority.h"
#include "Game/Run/RunRobotTypes.h"
#include "GameplayTagContainer.h"
#include "Serialization/Archive.h"
#include "Unit/CharacterAppearanceTypes.h"
#include "PartySnapshotTypes.generated.h"

USTRUCT(BlueprintType)
struct PROJECTA_API FPartySnapshotStats
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    float MaxHP = 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    float CurrentHP = 100.0f;

    // Snapshots predating primary stats retain the original speed baseline.
    // 기본 능력치 도입 이전 스냅샷은 기존 속도 기준값을 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    float Speed = 10.0f;

    // Snapshots saved before primary stats returned load zero Strength and Intelligence.
    // 기본 능력치 재도입 이전 스냅샷은 힘·지능 0으로 읽습니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    float Strength = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    float Intelligence = 0.0f;

    // Zero means the snapshot predates MP; spawning then derives a full Intelligence x10 pool.
    // 0은 MP 도입 이전 스냅샷이며 생성 시 지능 × 10의 가득 찬 MP를 사용합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    int32 MaxMP = 0;

    // MP at publication time; the opponent starts the battle with this value.
    // 게시 시점의 MP이며 상대는 이 값으로 전투를 시작합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    int32 CurrentMP = 0;

    void PostSerialize(const FArchive& Ar)
    {
        if (Ar.IsLoading() && Dexterity_DEPRECATED != -MAX_flt)
        {
            Speed = Dexterity_DEPRECATED;
            Dexterity_DEPRECATED = -MAX_flt;
        }
    }

private:
    // Load legacy values even when cooked SaveGame archives do not apply property redirects; never write them again.
    // cooked SaveGame이 프로퍼티 리디렉션을 적용하지 않아도 기존 값을 읽으며 새 저장에는 기록하지 않습니다.
    UPROPERTY(SaveGame)
    float Dexterity_DEPRECATED = -MAX_flt;
};

template<>
struct TStructOpsTypeTraits<FPartySnapshotStats> : public TStructOpsTypeTraitsBase2<FPartySnapshotStats>
{
    enum
    {
        WithPostSerialize = true
    };
};

// Stable identifiers describe a build without owning actors or loading arbitrary assets.
// 액터를 소유하거나 임의 에셋을 로드하지 않고 고정 식별자로 빌드를 표현합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FPartySnapshotMember
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FName MemberId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FName ClassId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FString CharacterName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FPartySnapshotStats Stats;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    TArray<FName> SkillIds;

    UPROPERTY(SaveGame)
    FRunSkillPriority SkillPriority;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    TArray<FName> EquipmentIds;

    // Only local mirrors resolve skills and worn slots from the validated Run party. No inventory or asset paths are imported.
    // 로컬 복제 상대만 검증된 Run 파티에서 스킬과 착용 슬롯을 해석합니다. 가방이나 에셋 경로는 가져오지 않습니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Snapshot")
    bool bPartyMirror = false;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Snapshot")
    TArray<FGameplayTag> EquipmentSlots;

    // Town effects of the member; their numbers, look and names come from the current effect table.
    // 파티원이 가진 마을 효과이며 수치·모습·이름은 현재 효과 표에서 읽습니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FGameplayTagContainer TownEffects;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot", meta = (ClampMin = "0"))
    int32 OpeningGold = 0;

    UPROPERTY(SaveGame)
    FGameplayTag RobotHeart;

    // Number of the last town reached, for town effects that grow with the zone.
    // 구간에 따라 강해지는 마을 효과가 쓰는 마지막 도착 마을의 번호입니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot", meta = (ClampMin = 0))
    int32 TownZone = 0;

    // Two members with the same nonzero number entered combat tied together.
    // 0이 아닌 번호가 같은 두 파티원은 서로 이어진 채 전투에 나섭니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot", meta = (ClampMin = 0))
    int32 TownBond = 0;

    // Cosmetics are independent of equipment effects and use trusted catalog identifiers.
    // 외형은 장비 효과와 별개이며 신뢰된 목록의 식별자를 사용합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FCharacterAppearanceSelection Appearance;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FName TacticsId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    int32 FormationSlot = 0;

    // A teammate in this snapshot, never an account or a character of the original Run.
    // 원래 Run의 계정이나 캐릭터 대신 이 스냅샷 안의 동료 위치를 저장합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Snapshot")
    int32 TacticAllySlot = INDEX_NONE;

    // A four-member mirror can draw several positions from the same party slot.
    // 네 명을 편성할 때 같은 아군 슬롯을 여러 상대 위치에 배정할 수 있습니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Snapshot")
    int32 MirrorSourceSlot = INDEX_NONE;

    int32 GetMirrorSourceSlot() const { return MirrorSourceSlot == INDEX_NONE ? FormationSlot : MirrorSourceSlot; }

    FName GetMirrorId(const FGuid& CharacterId) const
    {
        const FString Id = CharacterId.ToString();
        return GetMirrorSourceSlot() == FormationSlot ? FName(*Id) : FName(*FString::Printf(TEXT("%s_%d"), *Id, FormationSlot));
    }
};

USTRUCT(BlueprintType)
struct PROJECTA_API FPartySnapshot
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    int32 SchemaVersion = 1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    int32 ContentVersion = 1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FName SnapshotId;

    // Name of the player who owns the party; empty for a local mirror and older snapshots.
    // 파티 주인의 유저 이름이며 로컬 복제 상대와 이전 스냅샷은 비어 있습니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FString OwnerName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    TArray<FPartySnapshotMember> Members;

    UPROPERTY(SaveGame)
    FRunRobotLoadout Robot;
};

// Local candidate metadata is value data and does not establish remote publication authority.
// 로컬 후보 메타데이터는 값 데이터이며 원격 게시의 권위를 증명하지 않습니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FPartySnapshotCandidate
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FPartySnapshot Snapshot;

    // For rating-based matching: the 1-based ordinal of the PvP battle within the publisher's Run.
    // 평점 기반 매칭에서는 게시자의 Run 안에서 몇 번째 PvP인지(1부터)입니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    int32 ProgressStage = INDEX_NONE;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    FGameplayTagContainer Tags;

    // Publisher's rating at publication; only rating-based matching reads it.
    // 게시 시점의 게시자 평점이며 평점 기반 매칭만 읽습니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Snapshot")
    int32 Rating = 0;
};

// The opponent chosen for one PvP battle and how it was found.
// PvP 한 판의 상대와 그 상대를 구한 방법입니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FPartySnapshotMatch
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Snapshot")
    FPartySnapshot Snapshot;

    // The stage the opponent was matched at.
    // 상대를 매칭한 회차입니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Snapshot")
    int32 ProgressStage = INDEX_NONE;

    // A local mirror uses the rating of its own Run.
    // 로컬 복제 상대는 해당 Run의 평점을 사용합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Snapshot")
    int32 Rating = 0;

    // Read the marker of an old generated round so a pending preview can be replaced safely.
    // 기존 자동 생성 회차 표시를 읽어 아직 전투 전인 미리보기만 안전하게 교체합니다.
    UPROPERTY(SaveGame)
    bool bDummy = false;

    bool IsPartyMirror() const { return !Snapshot.Members.IsEmpty() && Snapshot.Members[0].bPartyMirror; }
};
