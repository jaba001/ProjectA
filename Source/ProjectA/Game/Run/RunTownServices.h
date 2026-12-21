#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RunTownServices.generated.h"

class URunSaveGame;
struct FRunPartyMember;

UENUM()
enum class ETownService : uint8
{
    StarterKit,
    Rest,
    Meditation,
    Treatment,
    HotSpring
};

USTRUCT()
struct PROJECTA_API FRunTownServiceCommand
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid CharacterId;

    UPROPERTY()
    FGameplayTag TownTag;

    UPROPERTY()
    int32 Visit = 0;

    UPROPERTY()
    ETownService Service = ETownService::StarterKit;

    UPROPERTY()
    int32 ExpectedBathCount = 0;
};

namespace RunTownServices
{
    struct FRecovery
    {
        float HP = 0.f;
        float MP = 0.f;
        bool HasEffect() const { return HP > 0.f || MP > 0.f; }
    };

    constexpr int32 StarterItemCount = 3;
    constexpr int32 FireDamagePerStack = 3;
    constexpr float BathDamage(float MaxHP) { return MaxHP / 10.f; }
    PROJECTA_API bool CanBathe(float CurrentHP, float MaxHP);
    PROJECTA_API bool IsHotSpring(FGameplayTag TownTag);
    constexpr int32 VisitNumber(int32 CompletedCombats) { return CompletedCombats / 2 + 1; }
    constexpr int32 GoldPerInterest = 10;
    constexpr int32 MaxInterest = 5;
    constexpr int32 GoldInterest(int32 Gold)
    {
        return Gold > 0 ? FMath::Min3(Gold / GoldPerInterest, MaxInterest, MAX_int32 - Gold) : 0;
    }

    PROJECTA_API int32 Price(ETownService Service, int32 Visit);
    PROJECTA_API FRecovery Recovery(ETownService Service, const FRunPartyMember& Member, float MaxHP, float MaxMP);
    PROJECTA_API bool Validate(const URunSaveGame& Save, FText& OutError);
}
