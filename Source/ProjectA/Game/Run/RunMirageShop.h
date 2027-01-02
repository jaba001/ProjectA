#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemShopTypes.h"

class URunSaveGame;
struct FRunPartyMember;
struct FRunTownEncounterCommand;
namespace RunItemShopCatalog
{
    class FCatalogIndex;
}

namespace RunMirageShop
{
    constexpr int32 StockSize = 3;
    constexpr int32 RerollPrice = 1;

    int32 Price(const FRunItemDefinition& Item);
    const FRunMirageStock* FindStock(const FRunItemShopState& Shop, FGuid CharacterId, FName EncounterId, int32 Visit);
    bool Apply(URunSaveGame& Save, FRunPartyMember& Buyer, const FRunTownEncounterCommand& Command, FText& OutError);
    bool Validate(const URunSaveGame& Save, const RunItemShopCatalog::FCatalogIndex& Index, FText& OutError);
}
