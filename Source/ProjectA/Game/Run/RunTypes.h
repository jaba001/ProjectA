#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunIdentityTypes.h"
#include "Game/Run/RunSkillPriority.h"
#include "Game/Run/RunItemShopTypes.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Game/Run/RunTownEffects.h"
#include "Unit/CharacterAppearanceTypes.h"
#include "RunTypes.generated.h"

UENUM(BlueprintType)
enum class ERunNodeType : uint8
{
    Combat
};

UENUM(BlueprintType)
enum class ERunPhase : uint8
{
    None,
    Map,
    Preparing,
    Combat,
    Result,
    Complete,
    Defeat,
    EncounterChoice,
    Shop
};

// Runtime party data survives level travel without keeping combat actors alive.
// 전투 액터를 유지하지 않고 레벨 이동 동안 보존하는 런타임 파티 데이터입니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunPartyMember
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Run")
    int32 SlotIndex = INDEX_NONE;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Run")
    FText CharacterName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Run")
    FName ClassId;

    // Missing cosmetic fields in older saves retain the class default appearance.
    // 이전 저장에 외형 필드가 없으면 클래스 기본 외형을 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Run")
    FCharacterAppearanceSelection Appearance;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Run")
    bool bCreated = false;

    // Selects direct control only in ordinary single-player runs without changing the original owner.
    // 원래 소유자를 변경하지 않고 일반 싱글플레이에서 직접 조작할 캐릭터만 선택합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Run")
    bool bPlayerControlled = false;

    // Ownership survives travel and does not change when a host or controller changes.
    // 소유권은 레벨 이동 후에도 유지하며 Host나 조작 주체가 바뀌어도 변경하지 않습니다.
    UPROPERTY(BlueprintReadOnly, Category = "Run|Identity")
    FGuid CharacterId;

    UPROPERTY(BlueprintReadOnly, Category = "Run|Identity")
    FRunAccountId OwnerAccountId;

    // Negative HP means that the first spawn uses the unit class default.
    // 음수 HP는 첫 스폰에서 유닛 클래스의 기본값을 사용함을 뜻합니다.
    UPROPERTY(BlueprintReadOnly, Category = "Run")
    float CurrentHP = -1.0f;

    // HP paid to shops lowers how far this character can heal until the next combat starts.
    // 상점에 낸 HP만큼 다음 전투가 시작될 때까지 이 캐릭터의 회복 상한이 낮아집니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    int32 PaidHP = 0;

    // A PvP win without plunder covers this character's first equipment reroll across all shops in the next town.
    // 약탈할 수 없는 PvP에서 승리하면 다음 마을의 모든 장비 상점을 통틀어 캐릭터마다 첫 리롤이 무료입니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    bool bFreeTownReroll = false;

    // Gold belongs to this character for the current Run and is never shared with companions.
    // 골드는 현재 Run의 이 캐릭터에게 귀속되며 동료와 공유하지 않습니다.
    UPROPERTY(BlueprintReadOnly, Category = "Run|Shop")
    int32 Gold = 0;

    // Starting and purchased copies remain in this array when equipped or unequipped.
    // 시작 및 구매 아이템 사본은 장착·해제 후에도 이 배열에 유지됩니다.
    UPROPERTY(BlueprintReadOnly, Category = "Run|Items")
    TArray<FRunItemDefinition> Items;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Items")
    FRunEquipmentState Equipment;

    // New runs persist their acquired skills; older saves retain the historical profession defaults.
    // 새 Run은 획득한 스킬을 저장하며 이전 저장은 기존 직업 기본 장착을 유지합니다.
    UPROPERTY(BlueprintReadOnly, Category = "Run|Skills")
    bool bHasSkillLoadout = false;

    UPROPERTY(BlueprintReadOnly, Category = "Run|Skills")
    TArray<FSoftObjectPath> Skills;

    UPROPERTY(SaveGame)
    FRunSkillPriority SkillPriority;

    // Preserve innate skills while equipped item copies retain each grant's source in Items and ItemIndex.
    // 기본 스킬을 보존하며 장착 사본의 부여 출처는 Items와 ItemIndex에 유지합니다.
    // Missing innate data keeps historical acquired-skill rules for older Runs.
    // 기본 스킬 데이터가 없는 이전 Run은 기존 습득 스킬 규칙을 유지합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Skills")
    TArray<FSoftObjectPath> InnateSkills;

    UPROPERTY(BlueprintReadOnly, Category = "Run|Consumables")
    TArray<FRunConsumableStack> Consumables;

    // Negative MP means the Run predates MP; current Runs start at maximum MP.
    // 음수 MP는 MP 도입 전 Run을 뜻하며 현재 Run은 최대 MP로 시작합니다.
    UPROPERTY(BlueprintReadOnly, Category = "Run")
    float CurrentMP = -1.0f;

    // Lasting changes received from special town encounters.
    // 마을 특수 인카운터에서 얻은 영구 변화입니다.
    UPROPERTY(BlueprintReadOnly, Category = "Run|Town")
    FRunTownGrowth TownGrowth;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunNodeDefinition
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Run")
    FName NodeId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Run")
    FText DisplayName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Run")
    FName EncounterId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Run")
    ERunNodeType NodeType = ERunNodeType::Combat;
};
