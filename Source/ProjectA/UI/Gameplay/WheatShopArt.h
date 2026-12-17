#pragma once

#include "CoreMinimal.h"

class UImage;
struct FRunItemDefinition;
struct FRunWeaponRarityRule;

namespace WheatShopArt
{
    PROJECTA_API void SetTile(UImage* Image, int32 Index);
    void SetIcon(UImage* Image, const FRunItemDefinition& Item, const FRunWeaponRarityRule* Rarity = nullptr);
    void SetEmptyIcon(UImage* Image, FName Slot);
}
