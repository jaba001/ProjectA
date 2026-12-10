#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemShopTypes.h"

// Display text of one design row, kept beside the game item for the encyclopedia and tooltips.
// 백과사전과 툴팁을 위해 게임 아이템 옆에 보관하는 기획 행의 표시 문구입니다.
struct PROJECTA_API FRunItemDesignEntry
{
    FName ItemId;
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
    float PhysicalReduction = 0.f;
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

    // Reads DataCatalogs/ITEM_DESIGN_DRAFT.csv; every row becomes an equippable game item.
    // DataCatalogs/ITEM_DESIGN_DRAFT.csv를 읽어 모든 행을 장착 가능한 게임 아이템으로 만듭니다.
    PROJECTA_API bool Load(TArray<FRunItemDefinition>& OutItems, TArray<FRunItemDesignEntry>* OutEntries, FText& OutError);
    PROJECTA_API bool LoadFromString(FString CsvText, TArray<FRunItemDefinition>& OutItems, TArray<FRunItemDesignEntry>* OutEntries, FText& OutError);

    // Design text for an item id, loaded once per process.
    // 아이템 ID의 기획 문구이며 프로세스당 한 번 읽습니다.
    PROJECTA_API const FRunItemDesignEntry* FindEntry(FName ItemId);
}
