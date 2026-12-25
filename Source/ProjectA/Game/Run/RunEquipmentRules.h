#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunTypes.h"

struct FCharacterStyleOption;
struct FProfessionDefinition;

namespace RunEquipmentRules
{
    PROJECTA_API bool Validate(const FRunPartyMember& Member, FText& OutError);
    PROJECTA_API bool RestoreBowLoadout(const FRunPartyMember& Member, TOptional<FRunPartyMember>& OutRestored, FText& OutError);
    PROJECTA_API int32 FindItemIndexAtSlot(const FRunPartyMember& Member, FGameplayTag Slot);
    PROJECTA_API int32 GetQuiverCapacity(const FRunItemDefinition& Item);
    PROJECTA_API bool SetEquippedAmmo(FRunPartyMember& Member, int32 Remaining);
    PROJECTA_API void RefillQuivers(FRunPartyMember& Member);
    PROJECTA_API bool IsItemEquipped(const FRunPartyMember& Member, int32 ItemIndex);
    PROJECTA_API FRunItemStatBonus StatBonuses(const FRunPartyMember& Member);
    PROJECTA_API bool ApplyStatBonuses(const FRunPartyMember& Member, FProfessionDefinition& Profession);
    PROJECTA_API bool RemoveBagItem(FRunPartyMember& Member, int32 ItemIndex, FText& OutError);
    PROJECTA_API FGameplayTag FindQuickEquipSlot(const FRunPartyMember& Member, int32 ItemIndex, FText& OutError);
    PROJECTA_API bool CanDrop(const FRunPartyMember& Member, int32 ItemIndex, FGameplayTag TargetSlot, FText& OutError);
    PROJECTA_API bool Apply(FRunPartyMember& Member, const FRunEquipmentCommand& Command, FText& OutError);
    PROJECTA_API bool BuildEquippedSkills(const FRunPartyMember& Member, TArray<FSoftObjectPath>& OutSkills, FText& OutError);
    // Move equipment the member's town classes forbid to the bag and rebuild the skills.
    // 마을 전직으로 쓸 수 없게 된 장비를 가방으로 옮기고 스킬을 다시 구성합니다.
    PROJECTA_API bool StowDisallowed(FRunPartyMember& Member, FText& OutError);
    PROJECTA_API bool AppendIntrinsicSkills(const FRunPartyMember& Member, TArray<FSoftObjectPath>& Skills, FText& OutError);
    // Pass bLoadMeshes false when only the result is checked or the paths are queued for streaming; the meshes are then not loaded if the asset registry confirms them.
    // 결과만 확인하거나 경로를 스트리밍에 넘길 때는 bLoadMeshes를 false로 넘기며, 에셋 레지스트리가 확인해 주면 메시를 로드하지 않습니다.
    PROJECTA_API bool BuildVisuals(const FRunPartyMember& Member, TArray<FRunEquipmentVisual>& OutVisuals, FText& OutError, bool bLoadMeshes = true);
    PROJECTA_API void InitializeStartingEquipment(FRunPartyMember& Member, const TArray<FRunItemDefinition>& Items);
#if WITH_DEV_AUTOMATION_TESTS
    // Build complete outfit fixtures for saved equipment validation.
    // 저장된 장비 검증에 사용할 온전한 의상 세트를 구성합니다.
    PROJECTA_API bool EquipStartingOutfit(FRunPartyMember& Member, FText& OutError);
    PROJECTA_API void GetStartingOutfitOptions(TArray<FCharacterStyleOption>& OutOptions);
    PROJECTA_API bool BuildStartingOutfitVisuals(FName OutfitId, FName BodyId, TArray<FRunEquipmentVisual>& OutVisuals, FText& OutError);
#endif
    PROJECTA_API TArray<FRunItemDefinition> GetStartingItemPreviews(FName ClassId);
    PROJECTA_API bool IsStartingOutfitId(FName OutfitId);
    PROJECTA_API bool IsStartingOutfit(const FRunItemDefinition& Item);
    PROJECTA_API bool ValidateStartingOutfit(const FRunPartyMember& Member, FText& OutError);
    PROJECTA_API FName GetStartingOutfitIcon(FName ItemId);
    PROJECTA_API void CollectBodyVariants(TArray<FSoftObjectPath>& OutAssets);
    PROJECTA_API bool GetStartingOutfitAssets(TArray<FSoftObjectPath>& OutAssets);
}
