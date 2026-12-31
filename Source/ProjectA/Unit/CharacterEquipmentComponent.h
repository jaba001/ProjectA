#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "CharacterEquipmentComponent.generated.h"

class UMeshComponent;
class UAnimInstance;
class UMaterialInterface;
class USkeletalMeshComponent;
class USkeletalMesh;

// Replicate the loadout marker and its visual entries as one coherent property.
// 장착 여부와 표시 항목을 하나의 일관된 속성으로 복제합니다.
USTRUCT()
struct FCharacterEquipmentPresentation
{
    GENERATED_BODY()

    UPROPERTY()
    bool bHasLoadout = false;

    UPROPERTY()
    TArray<FRunEquipmentVisual> Visuals;
};

// How much of the character's own body stays visible.
// 캐릭터 본래의 몸을 어디까지 보여 줄지 나타냅니다.
enum class EBodyLook : uint8
{
    Normal,
    KeepFace,
    Hidden
};

USTRUCT()
struct FStealthMesh
{
    GENERATED_BODY()

    UPROPERTY()
    TObjectPtr<UMeshComponent> Mesh;

    UPROPERTY()
    TArray<TObjectPtr<UMaterialInterface>> Materials;
};

// Equipment meshes are instance-only visuals; combat traces retain their authored components.
// 장비 메시는 인스턴스 표시 전용이며 전투 판정은 기존 작성된 컴포넌트를 유지합니다.
UCLASS(ClassGroup = (Equipment), meta = (BlueprintSpawnableComponent))
class PROJECTA_API UCharacterEquipmentComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UCharacterEquipmentComponent();

    bool SetEquipment(bool bHasLoadout, const TArray<FRunEquipmentVisual>& Visuals);
    bool RefreshEquipment();
    // Show the meshes of the current body and combat form without rebuilding them.
    // 메시를 다시 만들지 않고 현재 몸과 전투 형태에 맞는 메시만 표시합니다.
    void RefreshForm();
    EBodyLook GetBodyLook() const;
    bool ExposesSkin(FGameplayTag Part) const { return ExposedSkin.HasTagExact(Part); }
    bool HasEquipmentLoadout() const { return Presentation.bHasLoadout; }
    const TArray<FRunEquipmentVisual>& GetEquipment() const { return Presentation.Visuals; }
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
    virtual void OnRegister() override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void OnUnregister() override;

private:
    UPROPERTY(ReplicatedUsing = OnRep_Presentation)
    FCharacterEquipmentPresentation Presentation;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UMeshComponent>> EquipmentMeshes;

    FGameplayTagContainer ExposedSkin;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInterface>> OriginalBodyMaterials;

    TWeakObjectPtr<USkeletalMeshComponent> MaterialBody;
    TWeakObjectPtr<USkeletalMesh> MaterialBodyAsset;

    UFUNCTION()
    void OnRep_Presentation();

    void RemoveEquipmentMeshes();
    void RestoreBodyMaterials();
    void RestoreStealth();
    ERunVisualRole GetWornRole() const;

    UPROPERTY(Transient)
    TArray<FStealthMesh> StealthMeshes;
    void UpdateShieldPose(USkeletalMeshComponent* Body);

    TWeakObjectPtr<USkeletalMeshComponent> ShieldBody;

    UPROPERTY(Transient)
    TSubclassOf<UAnimInstance> PreviousPostProcess;
};
