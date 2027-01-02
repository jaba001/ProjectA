#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RunRobotTypes.generated.h"

// Only the deployed body crosses the snapshot boundary, never repairs or inventory ownership.
// 스냅샷에는 출전한 기체만 넘기고 수리 기록이나 소유자의 가방 정보는 넘기지 않습니다.
USTRUCT()
struct PROJECTA_API FRunRobotLoadout
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGameplayTag Role;

    UPROPERTY(SaveGame)
    FName Model;

    UPROPERTY(SaveGame)
    int32 OwnerSlot = INDEX_NONE;

    UPROPERTY(SaveGame)
    int32 BonusHP = 0;

    UPROPERTY(SaveGame)
    bool bAwake = false;

    bool Matches(const FRunRobotLoadout& Other) const
    {
        return Role == Other.Role && Model == Other.Model
            && OwnerSlot == Other.OwnerSlot && BonusHP == Other.BonusHP
            && bAwake == Other.bAwake;
    }
};

USTRUCT()
struct PROJECTA_API FRunRobotCore
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGuid Owner;

    UPROPERTY(SaveGame)
    FGuid Instance;

    UPROPERTY(SaveGame)
    FRunRobotLoadout Body;
};

USTRUCT()
struct PROJECTA_API FRunRobotState
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGuid Owner;

    UPROPERTY(SaveGame)
    FRunRobotLoadout Body;

    UPROPERTY(SaveGame)
    bool bBroken = false;

    UPROPERTY(SaveGame)
    int32 Wins = 0;

    UPROPERTY(SaveGame)
    int32 Awakening = 0;

    UPROPERTY(SaveGame)
    int32 ShopVisit = 0;

    UPROPERTY(SaveGame)
    FName ShopModel;

    UPROPERTY(SaveGame)
    TArray<FRunRobotCore> Cores;

    UPROPERTY(SaveGame)
    TArray<FRunRobotCore> Hearts;

    FGameplayTag Heart(FGuid CharacterId) const
    {
        const auto* Core = Hearts.FindByPredicate([&](const auto& Entry) { return Entry.Owner == CharacterId; });
        return Core ? Core->Body.Role : FGameplayTag();
    }

    bool Deployed() const { return Body.Role.IsValid() && !bBroken; }
};
