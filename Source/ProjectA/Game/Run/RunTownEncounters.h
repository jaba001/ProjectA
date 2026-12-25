#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RunTownEncounters.generated.h"

class URunSaveGame;
struct FRunEncounterOffer;
struct FRunPartyMember;

// One character's use of the current town's special encounter.
// 현재 마을의 특수 인카운터를 이용한 캐릭터 한 명의 기록입니다.
USTRUCT()
struct PROJECTA_API FRunTownEncounterGuest
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    int32 Uses = 0;

    UPROPERTY(SaveGame)
    FName LastOption;

    // Dice face of the last wager.
    // 마지막 내기에서 나온 주사위 눈입니다.
    UPROPERTY(SaveGame)
    int32 LastRoll = 0;

    UPROPERTY(SaveGame)
    int32 LastGold = 0;

    UPROPERTY(SaveGame)
    FText LastItem;
};

// The visit number separates a repeat visit from a return after the town's quest.
// 방문 번호로 같은 마을의 재방문과 퀘스트 후 복귀를 구분합니다.
USTRUCT()
struct PROJECTA_API FRunTownEncounterState
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    int32 Visit = 0;

    UPROPERTY(SaveGame)
    TMap<FGuid, FRunTownEncounterGuest> Guests;
};

USTRUCT()
struct PROJECTA_API FRunTownEncounterCommand
{
    GENERATED_BODY()

    // The directly controlled character that uses the encounter.
    // 인카운터를 이용하는 직접 조작 캐릭터입니다.
    UPROPERTY()
    FGuid CharacterId;

    // Receives the effect; companions are allowed only when the encounter targets the party.
    // 효과를 받는 캐릭터이며 파티가 대상인 인카운터에서만 동료를 고를 수 있습니다.
    UPROPERTY()
    FGuid TargetId;

    // The second character of an encounter that ties two together.
    // 두 명을 잇는 인카운터의 두 번째 캐릭터입니다.
    UPROPERTY()
    FGuid PartnerId;

    UPROPERTY()
    FGameplayTag TownTag;

    UPROPERTY()
    int32 Visit = 0;

    // Chosen option; empty for a draw.
    // 고른 선택지이며 뽑기에서는 비웁니다.
    UPROPERTY()
    FName OptionId;

    UPROPERTY()
    int32 Wager = 0;

    // Uses the client saw, so a repeated request cannot spend a second use.
    // 요청 시점에 본 이용 횟수이며 중복 요청이 한 번 더 쓰지 못하게 합니다.
    UPROPERTY()
    int32 ExpectedUses = 0;
};

namespace RunTownEncounters
{
    enum class EMode : uint8
    {
        Choose,
        Draw,
        Wager
    };

    struct FOption
    {
        FName Id;
        FText Name;
        FText Description;
        float Weight = 1.f;
        int32 Strength = 0;
        int32 Agility = 0;
        int32 Intelligence = 0;
        int32 MaxHP = 0;
        int32 Poison = 0;
        int32 HealHP = 0;
        bool bRestoreMP = false;
        int32 Gold = 0;
        TArray<FGameplayTag> Rarities;
        FGameplayTag Effect;
        TArray<int32> WinningFaces;
    };

    struct FEncounter
    {
        FGameplayTag TownTag;
        FText Name;
        EMode Mode = EMode::Choose;
        int32 Uses = 1;
        bool bPartyTarget = false;
        // Ties two characters; it also counts as a party target.
        // 두 캐릭터를 잇는 인카운터이며 파티 대상으로도 취급합니다.
        bool bPairTarget = false;
        FText ActionLabel;
        FText ConfirmLabel;
        FText Guide;
        TArray<FOption> Options;

        const FOption* FindOption(FName Id) const { return Options.FindByPredicate([Id](const FOption& Option) { return Option.Id == Id; }); }
        float GetChance(const FOption& Option) const;
    };

    struct FStats
    {
        float HP = 0.f;
        float MaxHP = 0.f;
        float MaxMP = 0.f;
        float Strength = 0.f;
        float Agility = 0.f;
        float Intelligence = 0.f;
    };

    // Unneeded fish and other recoveries with nothing to restore turn into this much gold.
    // 회복할 것이 없는 회복 보상은 이 골드로 바꿔 줍니다.
    constexpr int32 UnusedRecoveryGold = 1;

    PROJECTA_API const FEncounter* Find(FGameplayTag TownTag);
    // The fifth town slot is a site for the town's special encounter; it sells nothing and stays closed without one.
    // 마을의 다섯 번째 슬롯은 특수 인카운터 부지이며, 아무것도 팔지 않고 사건이 없으면 닫아 둡니다.
    PROJECTA_API bool IsSite(const FRunEncounterOffer& Offer);
    PROJECTA_API const FEncounter* FindAt(FGameplayTag TownTag, const FRunEncounterOffer& Offer);
    // Uses already spent this visit, counted for the whole party when the encounter targets the party.
    // 이번 방문에 쓴 횟수이며 파티가 대상이면 파티 전체로 셉니다.
    PROJECTA_API int32 GetUses(const FRunTownEncounterState& State, const FEncounter& Encounter, const FGuid& CharacterId, int32 Visit);
    // Display-only estimate of the stats after an option; the server resolves the committed values.
    // 선택지를 고른 뒤의 능력치를 화면에 표시하는 계산이며 실제 값은 서버가 확정합니다.
    PROJECTA_API FStats Preview(const FRunPartyMember& Member, const FOption& Option, const FStats& Current);
    PROJECTA_API bool Validate(const URunSaveGame& Save, FText& OutError);
}
