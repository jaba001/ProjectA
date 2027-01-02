#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Game/Run/RunItemShopTypes.h"
#include "RunInnTypes.generated.h"

UENUM()
enum class ERunInnAction : uint8
{
    Dine,
    Buy,
    TryShoes,
    ReturnShoes,
    Sell
};

USTRUCT()
struct PROJECTA_API FRunInnSelection
{
    GENERATED_BODY()

    UPROPERTY()
    ERunInnAction Action = ERunInnAction::Dine;

    UPROPERTY()
    FGameplayTag Option;

    UPROPERTY()
    FGameplayTag Meal;

    UPROPERTY()
    FGuid ItemId;

    UPROPERTY()
    FGuid OtherItemId;

    UPROPERTY()
    FName TargetId;

    bool operator==(const FRunInnSelection& Other) const = default;
};

USTRUCT()
struct PROJECTA_API FRunInnSeat
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    int32 Visit = 0;

    UPROPERTY(SaveGame)
    FGameplayTag Trade;

    UPROPERTY(SaveGame)
    FGameplayTag Story;

    UPROPERTY(SaveGame)
    FGameplayTag ExtraStory;

    UPROPERTY(SaveGame)
    FGameplayTag ExtraMeal;

    UPROPERTY(SaveGame)
    bool bPrepaid = false;

    UPROPERTY(SaveGame)
    FGameplayTag Chosen;

    UPROPERTY(SaveGame)
    int32 Paid = 0;

    UPROPERTY(SaveGame)
    FGameplayTag Active;

    UPROPERTY(SaveGame)
    FGuid ItemId;

    UPROPERTY(SaveGame)
    FGuid OtherItemId;

    UPROPERTY(SaveGame)
    FName MonsterId;

    UPROPERTY(SaveGame)
    int32 LootSlot = INDEX_NONE;

    UPROPERTY(SaveGame)
    FString Result;

    UPROPERTY(SaveGame)
    FGameplayTag NextMeal;

    UPROPERTY(SaveGame)
    bool bNextStory = false;

    UPROPERTY(SaveGame)
    FGameplayTagContainer UsedShops;

    UPROPERTY(SaveGame)
    FGameplayTagContainer RerolledShops;

    UPROPERTY(SaveGame)
    bool bCoupon = false;

    UPROPERTY(SaveGame)
    FName ExtraShop;

    UPROPERTY(SaveGame)
    TArray<FRunItemShopOffer> ExtraStock;

    UPROPERTY(SaveGame)
    bool bTrialOpen = false;

    bool Is(const TCHAR* Tag) const { return Active.IsValid() && Active.MatchesTag(FGameplayTag::RequestGameplayTag(FName(Tag), false)); }
};

// Separate the next-town transaction from the new seat, including at the hot spring.
// 다음 마을의 정산은 온천에서도 새 식탁과 별도로 유지합니다.
USTRUCT()
struct PROJECTA_API FRunInnDelivery
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGuid CharacterId;

    UPROPERTY(SaveGame)
    int32 Visit = 0;

    UPROPERTY(SaveGame)
    FGameplayTag Source;

    UPROPERTY(SaveGame)
    FGameplayTag Town;

    UPROPERTY(SaveGame)
    FRunItemShopOffer Reserved;

    UPROPERTY(SaveGame)
    FGuid ItemId;

    UPROPERTY(SaveGame)
    int32 Price = 0;

    bool Is(const TCHAR* Tag) const { return Source.IsValid() && Source.MatchesTag(FGameplayTag::RequestGameplayTag(FName(Tag), false)); }
};

USTRUCT()
struct PROJECTA_API FRunInnTable
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    TMap<FGuid, FRunInnSeat> Seats;

    UPROPERTY(SaveGame)
    TArray<FRunInnDelivery> Deliveries;
};

USTRUCT()
struct PROJECTA_API FRunInnOptionView
{
    GENERATED_BODY()

    UPROPERTY()
    FRunInnSelection Selection;

    UPROPERTY()
    FString Label;

    UPROPERTY()
    FString Detail;

    UPROPERTY()
    FString Blocked;
};

USTRUCT()
struct PROJECTA_API FRunInnView
{
    GENERATED_BODY()

    UPROPERTY()
    FGameplayTag Meal;

    UPROPERTY()
    FGameplayTag Trade;

    UPROPERTY()
    FGameplayTag Story;

    UPROPERTY()
    FString Status;

    UPROPERTY()
    bool bPrepaid = false;

    UPROPERTY()
    bool bUsed = false;

    UPROPERTY()
    TArray<FRunInnOptionView> Options;
};
