#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RunTownEffects.generated.h"

struct FRunPartyMember;

// Lasting changes one character received in towns. Tags name the effects and TOWN_EFFECTS.csv supplies their numbers.
// 캐릭터 한 명이 마을에서 얻은 영구 변화입니다. 태그로 효과를 구분하고 수치는 TOWN_EFFECTS.csv에서 읽습니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunTownGrowth
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    int32 Strength = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    int32 Agility = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    int32 Intelligence = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    int32 MaxHP = 0;

    // Poison this character starts the next combat with; the committed combat result clears it.
    // 다음 전투를 시작할 때 자신에게 걸리는 중독이며 전투 결과를 저장할 때 지웁니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    int32 OpeningPoison = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    FGameplayTagContainer Effects;

    // Number of the last town reached, for effects that grow with the zone.
    // 구간에 따라 강해지는 효과가 쓰는 마지막 도착 마을의 번호입니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    int32 Zone = 0;

    // Two characters of one party with the same number share a fate; zero means no tie.
    // 같은 파티에서 번호가 같은 두 캐릭터는 운명이 이어져 있으며 0이면 인연이 없습니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Run|Town")
    int32 Bond = 0;

    bool HasStats() const { return Strength != 0 || Agility != 0 || Intelligence != 0 || MaxHP != 0; }
};

namespace RunTownEffects
{
    enum class EStatShift : uint8
    {
        None,
        ToStrength,
        ToIntelligence
    };

    // Which parts of the character a class change replaces on screen.
    // 전직이 화면에서 캐릭터의 어느 부분을 바꾸는지 나타냅니다.
    enum class ELook : uint8
    {
        None,
        FullBody,
        KeepFace,
        KeepGear,
        // Small pieces worn on top of whatever the character already looks like.
        // 현재 모습 위에 덧붙이는 작은 장식입니다.
        Attached
    };

    // One effect row, or every effect of one character combined.
    // 효과 한 행 또는 한 캐릭터가 가진 모든 효과의 합계입니다.
    struct FRule
    {
        FGameplayTag Tag;
        FGameplayTag LessonSkill;
        FGameplayTag SoulSkill;
        FGameplayTag TeachingActive;
        FSoftObjectPath TeachingAsset;
        float TeachingCooldown = 0.f;

        bool IsTeaching() const { return TeachingActive.IsValid() || !TeachingAsset.IsNull(); }
        FText Name;
        FText Blessing;
        FText Curse;
        float MaxHPScale = 1.f;
        float Agility = 0.f;
        float Intelligence = 0.f;
        float SizeScale = 1.f;
        float Dealt = 0.f;
        float Taken = 0.f;
        float CriticalChance = 0.f;
        float Leech = 0.f;
        float DrainPerSecond = 0.f;
        float ChargeScale = 1.f;
        float MoveSpeed = 0.f;
        float OpeningSpeed = 0.f;
        float OpeningSeconds = 0.f;
        float FarDamage = 0.f;
        float FarCm = 0.f;
        float RewardGoldScale = 1.f;
        float RerollScale = 1.f;
        float InterestScale = 1.f;
        bool bUncappedInterest = false;
        bool bRandomTarget = false;
        bool bNoRepeat = false;

        // Columns of TOWN_CLASSES.csv, which only class changes fill in.
        // 전직만 작성하는 TOWN_CLASSES.csv의 열입니다.
        EStatShift Shift = EStatShift::None;
        FGameplayTagContainer Immunities;
        FGameplayTagContainer AllowedWeapons;
        FGameplayTagContainer BlockedItems;
        FGameplayTag FreeWeapon;
        FGameplayTagContainer Exclusive;
        FSoftObjectPath Skill;
        FSoftObjectPath FormSkill;
        ELook Look = ELook::None;
        TArray<FSoftObjectPath> LookMeshes;
        TArray<FName> HiddenMaterials;
        FSoftObjectPath FormMesh;
        float Strength = 0.f;
        float StatScale = 1.f;
        float RegenPerSecond = 0.f;
        float FireScale = 1.f;
        bool bLeechOnly = false;
        float SealSeconds = 0.f;
        float MeleeDealt = 0.f;
        float Armor = 0.f;
        float ActionSpeed = 1.f;
        float StealthSeconds = 0.f;
        float AmbushScale = 1.f;
        float SkillPower = 1.f;
        float FistDamage = 0.f;
        float FistGrowth = 0.f;
        float FormHP = 0.f;
        float FormStrength = 0.f;
        float FormAgility = 0.f;
        float LookPriority = 0.f;
        float LookScale = 1.f;
        // Material values painted over the character's own skin and eyes.
        // 캐릭터 본래의 피부와 눈에 덧입히는 재질 값입니다.
        TMap<FName, float> SkinValues;
        TMap<FName, FLinearColor> SkinColors;

        // Columns of TOWN_CONSTRAINTS.csv, for constraints that involve more than their owner.
        // 가진 사람 외의 유닛까지 영향을 주는 제약이 쓰는 TOWN_CONSTRAINTS.csv의 열입니다.
        bool bOnePerParty = false;
        float BondSpeed = 0.f;
        float GriefStunSeconds = 0.f;
        float GriefDealt = 0.f;
        bool bSpotlight = false;
        float FireworkPower = 0.f;
        float FireworkCm = 0.f;
        float ChainSeconds = 0.f;
        float ChainPower = 0.f;
        float ChainCm = 0.f;
        float FinaleStunSeconds = 0.f;

        float SpeedScale(double Now) const { return 1.f + MoveSpeed + (Now < OpeningSeconds ? OpeningSpeed : 0.f); }
        float DamageScale(float DistanceCm) const { return 1.f + Dealt + (FarDamage > 0.f && DistanceCm >= FarCm ? FarDamage : 0.f); }
        bool AllowsItem(const FGameplayTagContainer& ItemTags) const;
    };

    // Direct damage multiplier of a critical hit.
    // 치명타가 직접 피해에 곱하는 배율입니다.
    constexpr float CriticalScale = 1.5f;

    PROJECTA_API FGameplayTag GetEffectTag();
    PROJECTA_API FGameplayTag GetConstraintTag();
    PROJECTA_API const FRule* Find(FGameplayTag Effect);
    PROJECTA_API FRule Combine(const FGameplayTagContainer& Effects);
    // Some class changes can never be combined, such as two that allow different weapons.
    // 쓸 수 있는 무기가 서로 다른 전직처럼 함께 가질 수 없는 효과가 있습니다.
    PROJECTA_API bool CanReceive(const FGameplayTagContainer& Effects, FGameplayTag Effect);
    PROJECTA_API const FRule* Teaching(const FGameplayTagContainer& Effects);
    PROJECTA_API FGameplayTag Soul(const FGameplayTagContainer& Effects);
    PROJECTA_API FGameplayTag Lesson(const FGameplayTagContainer& Effects);
    // Vampires regain HP only by leeching, so rest, inns and springs restore nothing.
    // 뱀파이어는 흡혈로만 HP를 회복하므로 휴식·여관·온천으로는 회복하지 않습니다.
    PROJECTA_API bool CanRestoreHP(const FRunPartyMember& Member);
    // The HP that healing can reach before the next combat. HP already above it is kept.
    // 다음 전투 전까지 회복으로 채울 수 있는 HP이며 이미 그보다 높은 HP는 낮추지 않습니다.
    PROJECTA_API float RecoveryLimit(const FRunPartyMember& Member, float MaxHP);
    // Skills and meshes reached only through the table, for cooking.
    // 표에서만 참조하는 스킬과 메시를 쿠킹 목록에 넣습니다.
    PROJECTA_API void CollectAssets(TArray<FSoftObjectPath>& OutAssets);
    // Apply the effects that act on final stats, after growth and equipment.
    // 성장·장비·비약을 모두 더한 최종 능력치에 작용하는 효과를 적용합니다.
    PROJECTA_API void ApplyFinalStats(const FGameplayTagContainer& Effects, float& MaxHP, float& Strength, float& Agility, float& Intelligence);
    PROJECTA_API int32 GoldInterest(const FRunPartyMember& Member);
    PROJECTA_API int32 RewardGold(const FRunPartyMember* Member, int32 Amount);
    PROJECTA_API int32 RerollPrice(const FRunPartyMember* Member, int32 Price, bool bItemShop = true);
    PROJECTA_API bool Validate(const FRunTownGrowth& Growth);
    PROJECTA_API bool ValidateTags(const FGameplayTagContainer& Effects);
    // Names of the class changes or constraints for labels, joined by a separator.
    // 이름표에 표시할 전직과 제약의 이름을 구분자로 이은 문구입니다.
    PROJECTA_API FText DescribeTransformations(const FGameplayTagContainer& Effects);
}
