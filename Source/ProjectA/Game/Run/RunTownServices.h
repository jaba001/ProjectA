#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Game/Run/RunInnTypes.h"
#include "RunTownServices.generated.h"

class URunSaveGame;
struct FProfessionDefinition;
struct FRunPartyMember;

UENUM()
enum class ETownService : uint8
{
    StarterKit,
    Rest,
    Meditation,
    Treatment,
    HotSpring,
    InnTable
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

    UPROPERTY()
    FRunInnSelection Selection;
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

    // One row of INN_SERVICES.csv. The ratios are fractions of the guest's maximum HP and MP.
    // INN_SERVICES.csv의 한 행입니다. 비율은 손님의 최대 HP·MP에 대한 값입니다.
    struct FInnService
    {
        FString Name;
        int32 Price = 0;
        float HP = 0.f;
        float MP = 0.f;
    };

    PROJECTA_API const FInnService* FindInn(ETownService Service);
    PROJECTA_API int32 Price(ETownService Service);
    PROJECTA_API FRecovery Recovery(ETownService Service, const FRunPartyMember& Member, float MaxHP, float MaxMP);
    // Apply one paid inn service or one bath to a save candidate; people and AI companions share them.
    // 유료 여관 서비스나 입욕 한 번을 저장 후보에 적용하며 인간과 AI 동료가 함께 씁니다.
    PROJECTA_API bool UseInn(FRunPartyMember& Guest, ETownService Service, const FProfessionDefinition& Profession, FText& OutError);
    PROJECTA_API bool TakeBath(URunSaveGame& Save, int32 Index, const FProfessionDefinition& Profession, const FRunTownServiceCommand& Command, FText& OutError);
    PROJECTA_API bool Validate(const URunSaveGame& Save, FText& OutError);
}
