#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UObject/Object.h"
#include "RunEquipmentCatalog.generated.h"

struct FRunItemDefinition;

// Resolve body-specific source meshes without changing the owned item's stable identity.
// 보유 아이템의 고정 식별자를 바꾸지 않고 몸체별 원본 메시를 선택합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunEquipmentBodyMesh
{
    GENERATED_BODY()

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FName BodyId;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FSoftObjectPath ItemAsset;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FSoftObjectPath MeshAsset;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    TArray<FSoftObjectPath> BodyMaterials;
};

// Match bones whose names refer to different joints on the garment and body rigs.
// 의상과 몸체에서 같은 이름이 서로 다른 관절을 가리킬 때 대응할 본을 지정합니다.
USTRUCT()
struct FRunEquipmentPoseMap
{
    GENERATED_BODY()

    UPROPERTY()
    FSoftObjectPath GarmentSkeleton;

    UPROPERTY()
    FSoftObjectPath BodySkeleton;

    UPROPERTY()
    TMap<FName, FName> Bones;
};

// Partial garments need a body part or clothing underneath when the full mannequin is hidden.
// 전신 마네킹이 숨겨지므로 일부만 덮는 장비에는 해당 신체 부위나 안쪽 옷이 필요합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunEquipmentUnderlayer
{
    GENERATED_BODY()

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    TArray<FSoftObjectPath> ItemAssets;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FSoftObjectPath MeshAsset;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FSoftObjectPath Material;

    // Skin differs between bodies, so a body can replace the shared material.
    // 피부는 체형마다 다르므로 체형별로 공용 재질을 대신할 재질을 지정합니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    TMap<FName, FSoftObjectPath> MaterialByBody;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    bool bUseSkinTone = false;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunEquipmentAttachment
{
    GENERATED_BODY()

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FGameplayTag SlotTag;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FName SocketName;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FTransform RelativeTransform = FTransform::Identity;

    // Worn skeletal garments follow the animated body pose instead of a socket.
    // 착용형 스켈레탈 의상은 소켓 대신 애니메이션되는 몸체 포즈를 따릅니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    bool bFollowBodyPose = false;

    // A set asset limits this grip to one source mesh and overrides the profile's general grip for the slot.
    // 에셋을 지정하면 이 그립은 해당 원본 메시에만 적용되며 슬롯의 일반 그립보다 우선합니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FSoftObjectPath ItemAsset;
};

// Profiles classify catalog tags and keep asset-specific attachment corrections in authored data.
// 프로필은 카탈로그 태그를 분류하고 에셋별 장착 보정을 작성 가능한 데이터로 보관합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunEquipmentProfile
{
    GENERATED_BODY()

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FName ProfileId;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    bool bEnabled = true;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FGameplayTagQuery RequiredTags;

    // An empty asset list accepts every matching tagged item; specific entries override general profiles.
    // 에셋 목록이 비어 있으면 태그가 맞는 모든 아이템을 허용하며 특정 에셋 설정을 일반 프로필보다 우선합니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    TArray<FSoftObjectPath> ItemAssets;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FGameplayTagContainer AllowedSlots;

    // An empty occupancy list occupies only the resolved anchor slot.
    // 점유 목록이 비어 있으면 결정된 기준 슬롯 하나만 점유합니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FGameplayTagContainer OccupiedSlots;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    FGameplayTag PreferredSlot;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment", meta = (ClampMin = "0", ClampMax = "100"))
    int32 AmmoCapacity = 0;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    TArray<FRunEquipmentAttachment> Attachments;
};

UCLASS(BlueprintType, Blueprintable, Config = Game, DefaultConfig)
class PROJECTA_API URunEquipmentCatalog : public UObject
{
    GENERATED_BODY()

public:
    URunEquipmentCatalog();

    UPROPERTY(Config, EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    TArray<FRunEquipmentProfile> Profiles;

    UPROPERTY(Config, EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    TArray<FRunEquipmentBodyMesh> BodyMeshes;

    UPROPERTY(Config, EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    TArray<FRunEquipmentUnderlayer> Underlayers;

    UPROPERTY(Config)
    TArray<FRunEquipmentPoseMap> PoseMaps;

    // Materials that replace every mesh of a stealthed unit, for its own side and for the other side.
    // 은신한 유닛의 모든 메시에 입히는 재질이며 같은 편과 상대편에게 다르게 보입니다.
    UPROPERTY(Config)
    FSoftObjectPath StealthAllyMaterial;

    UPROPERTY(Config)
    FSoftObjectPath StealthEnemyMaterial;

    // Silk surface of the cocoon that a sealed character waits in.
    // 봉인된 캐릭터가 갇혀 있는 고치의 거미줄 재질입니다.
    UPROPERTY(Config, EditAnywhere, Category = "Town", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
    FSoftObjectPath CocoonMaterial;

    // Looks of the constraints: the red thread between two lovers, the festival star's light and the firework burst.
    // 제약의 연출로, 이어진 두 명 사이의 붉은 실·축제 주인공의 조명·폭죽 폭발입니다.
    UPROPERTY(Config, EditAnywhere, Category = "Town", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
    FSoftObjectPath ThreadMaterial;

    UPROPERTY(Config, EditAnywhere, Category = "Town", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
    FSoftClassPath StarVisual;

    UPROPERTY(Config, EditAnywhere, Category = "Town", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
    FSoftObjectPath FireworkEffect;

    static const URunEquipmentCatalog& Get();
    static FGameplayTag GetWeaponSlot(int32 Index);
    static FTransform GetShieldHand(bool bLeft);
    static TArray<FGameplayTag> GetSlotTags();
    const FRunEquipmentProfile* ResolveProfile(const FRunItemDefinition& Item) const;
    FSoftObjectPath ResolveBodyMesh(const FSoftObjectPath& ItemAsset, FName BodyId) const;
    TArray<FSoftObjectPath> ResolveBodyMaterials(const FSoftObjectPath& ItemAsset, FName BodyId) const;
    static FGameplayTag ResolveSlot(const FRunEquipmentProfile& Profile, FGameplayTag RequestedSlot);
    static FGameplayTagContainer GetOccupiedSlots(const FRunEquipmentProfile& Profile, FGameplayTag AnchorSlot);
    static bool GetAttachment(const FRunEquipmentProfile& Profile, FGameplayTag SlotTag, FName& OutSocketName, FTransform& OutRelativeTransform);
    static bool GetAttachment(const FRunEquipmentProfile& Profile, FGameplayTag SlotTag, FName& OutSocketName, FTransform& OutRelativeTransform, bool& bOutFollowBodyPose);
    static bool GetAttachment(const FRunEquipmentProfile& Profile, const FSoftObjectPath& ItemAsset, FGameplayTag SlotTag, FName& OutSocketName, FTransform& OutRelativeTransform, bool& bOutFollowBodyPose);
};
