#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemShopTypes.h"

// Current presentation of one design row, independent of the frozen Run catalog.
// Run에 고정한 카탈로그와 별개로 읽는 기획 행의 현재 표시 정보입니다.
struct PROJECTA_API FRunItemDesignEntry
{
    FName ItemId;
    FName IconSource;
    FSoftObjectPath VisualAsset;
    FText DisplayName;
    FString Category;
    FString EquipmentType;
    FString Slot;
    FString Hands;
    FString Rarity;
    FString Element;
    FString Status;
    FString Skills;
    FString Effect;
    FString Drawback;
    FString BuildAxis;
    FString Acquisition;
    FString Note;
    float PhysicalDamage = 0.f;
    float MagicDamage = 0.f;
    float Armor = 0.f;
    FRunItemStatBonus Stats;
    int32 Price = 0;
};

namespace RunItemCatalog
{
    // Tags shared by every design item and by equipment that occupies both hands.
    // 모든 기획 아이템과 양손을 점유하는 장비에 붙는 태그입니다.
    PROJECTA_API FGameplayTag GetEquipmentTag();
    PROJECTA_API FGameplayTag GetTwoHandedTag();
    PROJECTA_API FGameplayTag GetHeadTag();
    PROJECTA_API FGameplayTag GetFeetTag();
    PROJECTA_API FGameplayTag GetCommonTag();
    PROJECTA_API FGameplayTag GetDrawSuspendedTag();
    PROJECTA_API FGameplayTag GetTownSpecialtyTag();
    PROJECTA_API FGameplayTag GetMonsterUniqueTag();
    PROJECTA_API FGameplayTag GetTrophyTag();
    PROJECTA_API FGameplayTag GetCoreTag();

    // Reads DataCatalogs/ITEM_DESIGN_DRAFT.csv; every row becomes an equippable game item.
    // DataCatalogs/ITEM_DESIGN_DRAFT.csv를 읽어 모든 행을 장착 가능한 게임 아이템으로 만듭니다.
    PROJECTA_API bool Load(TArray<FRunItemDefinition>& OutItems, TArray<FRunItemDesignEntry>* OutEntries, FText& OutError);
    PROJECTA_API bool LoadFromString(FString CsvText, TArray<FRunItemDefinition>& OutItems, TArray<FRunItemDesignEntry>* OutEntries, FText& OutError);

    // Presentation data by item ID, loaded once per process.
    // 아이템 ID별 표시 정보이며 프로세스당 한 번 읽습니다.
    PROJECTA_API const FRunItemDesignEntry* FindEntry(FName ItemId);
    PROJECTA_API TConstArrayView<FRunItemDefinition> GetPresentationItems();
}
