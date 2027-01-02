#pragma once

#include "CoreMinimal.h"
#include "RunBagItemTypes.generated.h"

USTRUCT()
struct PROJECTA_API FPartyGearPreview
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid CharacterId;

    UPROPERTY()
    FString Summary;
};

USTRUCT()
struct PROJECTA_API FRunShopPurchaseCommand
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid CharacterId;

    UPROPERTY()
    FName OfferId;

    UPROPERTY()
    int32 ExpectedShopRevision = INDEX_NONE;

    // Only an equipment purchase can name a recipient. An empty ID keeps the purchase with the buyer.
    // 장비를 구매할 때만 수신자를 지정할 수 있고 비워 두면 구매자가 받습니다.
    UPROPERTY()
    FGuid RecipientId;
};

USTRUCT()
struct PROJECTA_API FRunBagItemCommand
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid CharacterId;

    UPROPERTY()
    FGuid ItemInstanceId;

    // Prototype co-op stores ungenerated copies. Only those use the index bound to ExpectedRevision.
    // 협동 시제품의 미생성 사본에만 ExpectedRevision에 묶인 인덱스를 사용합니다.
    UPROPERTY()
    int32 ItemIndex = INDEX_NONE;

    // An empty recipient means discard. A gift always names a specific character.
    // 수신자가 비어 있으면 버리고, 전달할 때는 반드시 대상 캐릭터를 지정합니다.
    UPROPERTY()
    FGuid RecipientId;

    UPROPERTY()
    int32 ExpectedRevision = INDEX_NONE;
};

USTRUCT()
struct PROJECTA_API FRunBagItemNotice
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid RecipientId;

    UPROPERTY()
    FGuid SenderId;

    UPROPERTY()
    FString ItemName;

    UPROPERTY()
    bool bReturned = false;
};
