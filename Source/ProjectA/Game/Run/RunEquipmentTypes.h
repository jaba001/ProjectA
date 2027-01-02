#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Game/Run/RunItemShopTypes.h"
#include "RunEquipmentTypes.generated.h"

namespace RunArmorRules
{
    // Range one item or rule may hold.
    // 장비나 규칙 하나가 가질 수 있는 범위입니다.
    inline constexpr float Lowest = -1000.f;
    inline constexpr float Highest = 1000.f;

    // Share of normal damage that gets through; negative armor adds up to double damage.
    // 방어도를 거쳐 들어오는 일반 피해의 비율이며 음수 방어도는 피해를 최대 두 배까지 늘립니다.
    inline float DamageScale(float Armor) { return Armor >= 0.f ? 100.f / (100.f + Armor) : 2.f - 100.f / (100.f - Armor); }

    // Share of normal damage that armor removes.
    // 방어도가 줄이는 일반 피해의 비율입니다.
    inline float Rate(float Armor) { return 1.f - DamageScale(Armor); }
}

// Inventory indices identify owned copies; selling a copy shifts later indices in the same transaction.
// 인덱스로 보유 사본을 식별하며 판매 시 같은 트랜잭션에서 뒤의 인덱스를 이동합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunEquipmentSlot
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Equipment")
    FGameplayTag SlotTag;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Equipment")
    int32 ItemIndex = INDEX_NONE;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunEquipmentState
{
    GENERATED_BODY()

    // Older saves retain skill-driven visuals until their first explicit equipment change.
    // 이전 저장은 최초 명시적 장비 변경 전까지 기존 스킬 기반 표시를 유지합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Equipment")
    bool bHasLoadout = false;

    // Equipment changes and item removal invalidate pending drags and sale requests together.
    // 장비 변경과 아이템 삭제는 대기 중인 드래그와 판매 요청을 함께 무효화합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Equipment")
    int32 Revision = 0;

    // Keep the wearer's choice across swaps. Only compatible helmet rules can use it.
    // 장비를 교체해도 착용자의 선택을 유지하고 호환되는 투구 전술만 사용합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Equipment")
    FGuid TacticAllyId;

    // Older loadouts keep their saved skill list until an explicit equipment transaction upgrades it.
    // 이전 장비 상태는 명시적 장비 변경으로 갱신하기 전까지 저장된 스킬 목록을 유지합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Equipment")
    int32 ConditionalSkillVersion = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Equipment")
    TArray<FRunEquipmentSlot> Slots;
};

USTRUCT()
struct PROJECTA_API FRunTacticAllyCommand
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid CharacterId;

    UPROPERTY()
    FGuid AllyId;

    UPROPERTY()
    int32 ExpectedRevision = INDEX_NONE;
};

// An empty target slot moves an equipped item back into its owner's inventory.
// 대상 슬롯이 비어 있으면 장착 아이템을 소유자의 인벤토리로 돌려놓습니다.
USTRUCT()
struct PROJECTA_API FRunEquipmentCommand
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid CharacterId;

    UPROPERTY()
    int32 ItemIndex = INDEX_NONE;

    UPROPERTY()
    FGameplayTag TargetSlot;

    UPROPERTY()
    int32 ExpectedRevision = INDEX_NONE;
};

// Which part of the character this mesh stands for once town classes change the body.
// 마을 전직이 몸을 바꿨을 때 이 메시가 맡는 역할입니다.
UENUM()
enum class ERunVisualRole : uint8
{
    Gear,
    FullBody,
    KeepFace,
    KeepGear,
    Cocoon,
    Beast
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunEquipmentVisual
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    FGameplayTag SlotTag;

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    FGameplayTagContainer ItemTags;

    // Only assets supplied by this weapon may be replaced by its tagged actions.
    // 이 무기가 부여한 에셋만 태그로 선택한 액티브로 교체할 수 있습니다.
    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    TArray<FSoftObjectPath> WeaponSkillAssets;

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    float WeaponDamage = 10.f;

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    int32 OpeningGold = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    int32 AmmoCapacity = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    int32 AmmoSpent = 0;

    int32 GetRemainingAmmo() const { return AmmoCapacity - AmmoSpent; }

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    float MagicDamage = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    TArray<FRunItemStatusPower> StatusPower;

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    float Armor = 0.f;

    // Helmet AI lines in authored order, read by the auto battle AI.
    // 자동 전투 AI가 읽는 투구 AI 줄이며 작성 순서를 유지합니다.
    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    TArray<FGameplayTag> AiRules;

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    FSoftObjectPath Asset;

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    FName SocketName;

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    FTransform RelativeTransform;

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    bool bFollowBodyPose = false;

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    FSoftObjectPath MeshMaterial;

    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    bool bUseSkinTone = false;

    // Authored skin masks apply only while the corresponding garment is worn.
    // 작성된 신체 가림 재질은 해당 의상을 착용하는 동안에만 적용합니다.
    UPROPERTY(BlueprintReadOnly, Category = "Equipment")
    TArray<FSoftObjectPath> BodyMaterials;

    UPROPERTY()
    ERunVisualRole Role = ERunVisualRole::Gear;

    // Thickness of a body from another pack while its joints stay on this character.
    // 관절은 이 캐릭터에 맞춘 채 다른 팩에서 온 몸의 굵기만 조절합니다.
    UPROPERTY()
    float BodyScale = 1.f;

    // Material slots of parts built into the mesh that must stay hidden, such as its own weapon.
    // 메시에 내장된 무기처럼 보이면 안 되는 부분의 재질 슬롯입니다.
    UPROPERTY()
    TArray<FName> HiddenMaterials;

    // Bone the mesh was made for when it is mirrored onto the opposite socket.
    // 반대쪽 소켓에 좌우를 뒤집어 붙일 때 원래 기준이 되는 본입니다.
    UPROPERTY()
    FName MirroredBone;

    void CollectMeshAssets(TArray<FSoftObjectPath>& Paths) const
    {
        if (!Asset.IsNull()) Paths.AddUnique(Asset);
        if (!MeshMaterial.IsNull()) Paths.AddUnique(MeshMaterial);
        for (const FSoftObjectPath& Material : BodyMaterials) if (!Material.IsNull()) Paths.AddUnique(Material);
    }
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunStartingEquipment
{
    GENERATED_BODY()

    // Only catalogs without design IDs need the original mesh to identify a starting item.
    // 기획 ID가 없는 카탈로그에서만 원본 메시로 시작 아이템을 식별합니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FSoftObjectPath Asset;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FGameplayTag SlotTag;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FName ItemId;

    bool Matches(FName CandidateId, const FSoftObjectPath& CandidateAsset) const
    {
        return ItemId.IsNone() || CandidateId.IsNone() ? CandidateAsset == Asset : CandidateId == ItemId;
    }
};
