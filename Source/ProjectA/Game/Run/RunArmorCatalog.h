#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemShopTypes.h"

// Retired trial armor and accessories, loaded only into the DebugCombat equipment list beside the design catalog.
// 퇴역한 시범 방어구·액세서리이며 기획 카탈로그 옆의 DebugCombat 장비 목록에만 불러옵니다.
namespace RunArmorCatalog
{
    PROJECTA_API bool Load(TArray<FRunItemDefinition>& OutCatalog, FText& OutError);
    PROJECTA_API bool LoadFromString(FString CsvText, TArray<FRunItemDefinition>& OutCatalog, FText& OutError);
}
