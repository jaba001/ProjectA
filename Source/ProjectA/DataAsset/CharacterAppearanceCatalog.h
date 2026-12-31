#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Unit/CharacterAppearanceTypes.h"
#include "CharacterAppearanceCatalog.generated.h"

class USkeletalMesh;
class UMeshComponent;
class UGroomBindingAsset;
class UMaterialInterface;
class UAnimInstance;
class UTowerShieldAnimInstance;
class UAnimationAsset;

USTRUCT(BlueprintType)
struct PROJECTA_API FCharacterStyleOption
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FName Id;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FText DisplayName;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FCharacterStyleColor : public FCharacterStyleOption
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FLinearColor Tint = FLinearColor::White;

    // Shared material parameters keep exposed skin and face LODs in sync.
    // 노출된 피부와 얼굴의 각 LOD가 같은 재질 파라미터를 사용합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TMap<FName, float> ScalarParameters;

    void ApplyTo(UMeshComponent& Mesh) const;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FCharacterStyleMesh
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TSoftObjectPtr<USkeletalMesh> Mesh;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TSoftObjectPtr<UMaterialInterface> Material;

    // Body-part underlayers use one material on every slot; other parts replace only the first slot.
    // 신체 파츠 언더레이어는 모든 슬롯에 같은 재질을 쓰고, 그 밖의 파츠는 첫 슬롯만 교체합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    bool bMaterialOnAllSlots = false;

    // Only skin meshes owned by the body carry a region tag and receive the face's skin tone.
    // 체형에 속한 피부 메시만 부위 태그를 가지며 얼굴과 같은 피부색을 적용합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance", meta = (Categories = "Appearance.Body"))
    FGameplayTag BodyPartTag;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FGameplayTag HiddenBySlot;

    // Face and hair fits are measured around each mesh's reference head in mesh space.
    // 얼굴과 머리카락은 각 메시의 기준 포즈에서 머리 본을 중심으로 크기와 위치를 조정합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FTransform HeadFit = FTransform::Identity;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FCharacterHelmetStyle : public FCharacterStyleOption
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FCharacterStyleMesh Part;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    bool bHideFacialHair = false;

    bool CoversHair(FGameplayTag HiddenBySlot) const { return bHideFacialHair || Part.HiddenBySlot == HiddenBySlot; }
};

// Clothing replaces only garments and specifies which skin regions it covers.
// 복장은 옷만 교체하고 천이 가리는 신체 부위를 지정합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCharacterClothesStyle : public FCharacterStyleOption
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TArray<FCharacterStyleMesh> Layers;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance", meta = (Categories = "Appearance.Body"))
    FGameplayTagContainer HiddenBodyParts;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FCharacterGroomPart
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TSoftObjectPtr<UGroomBindingAsset> Binding;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FGameplayTag HiddenBySlot;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FCharacterHairStyle : public FCharacterStyleOption
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TArray<FCharacterStyleMesh> Parts;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TArray<FCharacterGroomPart> Grooms;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FCharacterFaceStyle : public FCharacterStyleOption
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FCharacterStyleMesh Face;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TArray<FCharacterHairStyle> HairStyles;

    // Resolve retired saved styles without exposing incompatible parts in the editor.
    // 저장된 이전 스타일은 호환되는 머리로 읽고 선택 목록에 맞지 않는 파츠를 노출하지 않습니다.
    UPROPERTY(EditAnywhere, Category = "Appearance")
    TMap<FName, FName> HairAliases;

    const FCharacterHairStyle* ResolveHair(FName HairId) const;
};

// Body identifiers are extensible catalog entries rather than a fixed gender enumeration.
// 몸체 식별자는 고정된 성별 열거형 대신 확장 가능한 카탈로그 항목으로 관리합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCharacterAppearanceBodyVariant
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FName BodyId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FText DisplayName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TSoftObjectPtr<USkeletalMesh> Mesh;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TSoftClassPtr<UAnimInstance> AnimationClass;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TSoftObjectPtr<UAnimationAsset> PreviewAnimation;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FTransform MeshTransform = FTransform::Identity;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FTransform PreviewMeshTransform = FTransform::Identity;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TArray<FCharacterFaceStyle> Faces;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TArray<FCharacterHelmetStyle> Helmets;

    const FCharacterHelmetStyle* FindHelmet(FName Id) const;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TArray<FCharacterStyleMesh> SkinParts;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TArray<FCharacterStyleMesh> BaseLayers;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance", meta = (Categories = "Appearance.Body"))
    FGameplayTagContainer BaseHiddenBodyParts;

    // Selectable alternatives to the base layers. An empty identifier keeps the base layers.
    // 기본 레이어 대신 고를 수 있는 복장입니다. 식별자가 비어 있으면 기본 레이어를 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TArray<FCharacterClothesStyle> Clothes;

    const FCharacterClothesStyle* FindClothes(FName Id) const;
    const TArray<FCharacterStyleMesh>& GetClothesLayers(FName Id) const;
    const FGameplayTagContainer& GetHiddenBodyParts(FName Id) const;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FCharacterAppearanceSlot
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance", meta = (Categories = "Appearance.Slot"))
    FGameplayTag SlotTag;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FText DisplayName;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FCharacterAppearanceItem
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FName ItemId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FText DisplayName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance", meta = (Categories = "Appearance.Slot"))
    FGameplayTag SlotTag;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TArray<TSoftObjectPtr<USkeletalMesh>> Meshes;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance", meta = (Categories = "Appearance.Body"))
    FGameplayTagContainer HiddenBodyParts;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FCharacterAppearanceBodyPart
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance", meta = (Categories = "Appearance.Body"))
    FGameplayTag PartTag;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TSoftObjectPtr<USkeletalMesh> Mesh;

    // Empty overrides retain the source part materials; populated entries follow material slot order.
    // 빈 재질 목록은 원본 파츠 재질을 유지하며 지정한 재질은 슬롯 순서대로 적용합니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    TArray<TSoftObjectPtr<UMaterialInterface>> MaterialOverrides;
};

UCLASS(BlueprintType)
class PROJECTA_API UCharacterAppearanceCatalog : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance")
    TArray<FCharacterAppearanceBodyVariant> BodyVariants;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance")
    FName DefaultBodyId;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance")
    TSubclassOf<UTowerShieldAnimInstance> TowerShieldPose;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance")
    TArray<FCharacterStyleColor> SkinTones;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance")
    TArray<FCharacterStyleColor> HairColors;

    // Retain saved outfit identifiers while temporarily hiding outfit controls and rendering.
    // 의상 선택 UI와 렌더링을 임시로 숨겨도 저장된 의상 식별자는 유지합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance")
    bool bEnableOutfits = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance")
    TArray<FCharacterAppearanceSlot> Slots;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance")
    TArray<FCharacterAppearanceItem> Items;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance")
    TArray<FCharacterAppearanceBodyPart> BodyParts;

    UFUNCTION(BlueprintPure, Category = "Appearance")
    bool ValidateSelection(const FCharacterAppearanceSelection& InSelection, FText& OutError) const;

    void GetStyleOptions(const FCharacterAppearanceSelection& Selection, FName Field, TArray<FCharacterStyleOption>& OutOptions) const;

    // Rolls the look of a new character. The helmet stays off so the rolled face and hair are visible.
    // 새 캐릭터의 외형을 무작위로 정합니다. 뽑은 얼굴과 머리가 보이도록 투구는 씌우지 않습니다.
    FCharacterAppearanceSelection MakeRandomSelection(FRandomStream& Random) const;

    void ForEachBodyMesh(const FCharacterAppearanceSelection& Selection, TFunctionRef<void(const FCharacterStyleMesh&, const FCharacterStyleColor*)> Visit) const;
    const FCharacterHairStyle* FindHair(const FCharacterAppearanceSelection& Selection) const;
    void GetVisibleGrooms(const FCharacterAppearanceSelection& Selection, TArray<FCharacterGroomPart>& OutGrooms) const;

    // Collects every asset the selection displays so callers can stream them before applying the appearance.
    // 외형을 적용하기 전에 비동기로 읽을 수 있도록 선택이 표시하는 모든 에셋을 모읍니다.
    void CollectAssets(const FCharacterAppearanceSelection& Selection, TArray<FSoftObjectPath>& OutAssets) const;
    // Loaded meshes and hair can still be building in the editor; applying them then blocks the game.
    // 에디터에서는 로드한 메시와 헤어가 아직 빌드 중일 수 있으며, 이때 적용하면 게임이 멈춥니다.
    bool IsCompilingAssets(const FCharacterAppearanceSelection& Selection) const;
    const FCharacterStyleColor* FindSkinTone(FName Id) const;
    const FCharacterStyleColor* FindHairColor(FName Id) const;
    const FCharacterAppearanceItem* FindItem(FName ItemId) const;
    const FCharacterAppearanceBodyVariant* FindBodyVariant(FName BodyId) const;

private:
    // Catalog and selection size limits shared by FindItem, FindBodyVariant and ValidateSelection.
    // FindItem, FindBodyVariant, ValidateSelection이 함께 쓰는 카탈로그·선택 크기 제한입니다.
    static constexpr int32 MaxBodyVariants = 64;
    static constexpr int32 MaxSlots = 16;
    static constexpr int32 MaxItems = 512;
    static constexpr int32 MaxBodyParts = 32;
    static constexpr int32 MaxSelectedItems = 16;
    static constexpr int32 MaxMaterialOverrides = 16;
    static constexpr int32 MaxMeshesPerItem = 8;
    static constexpr int32 MaxHiddenBodyParts = 32;
    static constexpr int32 MaxTotalMeshes = 64;
};
