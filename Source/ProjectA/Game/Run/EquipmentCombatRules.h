#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"
#include "UObject/Object.h"
#include "EquipmentCombatRules.generated.h"

struct FCombatEquipmentRequirement;
struct FCombatRoundSkill;
struct FRunEquipmentVisual;

// Grant an intrinsic skill from item tags while its execution requirements remain on the skill.
// 아이템 태그로 기본 스킬을 부여하며 실제 사용 조건은 스킬에 유지합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FEquipmentIntrinsicSkill
{
    GENERATED_BODY()

    UPROPERTY(EditDefaultsOnly, Category = "Equipment|Skills")
    FGameplayTagQuery ItemQuery;

    UPROPERTY(EditDefaultsOnly, Category = "Equipment|Skills")
    FSoftObjectPath Skill;
};

// Authored references connect equipment combinations and basic attacks without name-based combat branches.
// 작성 가능한 참조로 이름별 전투 분기 없이 장비 조합과 기본 공격을 연결합니다.
UCLASS(Config = Game, DefaultConfig)
class PROJECTA_API UEquipmentCombatRules : public UObject
{
    GENERATED_BODY()

public:
    UEquipmentCombatRules();

    UPROPERTY(Config, EditDefaultsOnly, Category = "Equipment|Skills")
    TArray<FEquipmentIntrinsicSkill> IntrinsicSkills;

    UPROPERTY(Config, EditDefaultsOnly, Category = "Equipment|Skills")
    TArray<FSoftObjectPath> ConditionalSkills;

    UPROPERTY(Config, EditDefaultsOnly, Category = "Equipment|Skills")
    TArray<FSoftObjectPath> BasicWeaponAttacks;
};

namespace EquipmentCombatRules
{
    UE_DECLARE_GAMEPLAY_TAG_EXTERN(CommonBowTag);
    UE_DECLARE_GAMEPLAY_TAG_EXTERN(QuiverTag);

    // Weapon-tagged items that contribute weapon damage: not shields or quivers.
    // 무기 피해에 기여하는 무기 태그 아이템이며 방패와 화살통은 제외합니다.
    PROJECTA_API bool IsDamageWeapon(const FGameplayTagContainer& ItemTags);

    PROJECTA_API TArray<FSoftObjectPath> GetIntrinsicSkills(const FGameplayTagContainer& ItemTags);
    PROJECTA_API bool Matches(const TArray<FRunEquipmentVisual>& Equipment, const TArray<FCombatEquipmentRequirement>& Requirements);
    // Total of one damage channel over the whole loadout. The channel is Skill.Element.Physical, Skill.Attack.Magic or an equipment status tag.
    // A damage weapon in a hand counts only for the slot the skill uses, both hands are averaged when it names none, and every other item is added.
    // 착용 장비 전체에서 한 피해 채널을 합산합니다. 채널은 Skill.Element.Physical, Skill.Attack.Magic 또는 장비 상태 태그입니다.
    // 손에 든 피해 무기는 스킬이 쓰는 슬롯의 것만 세고 슬롯을 지정하지 않으면 양손을 평균하며, 나머지 장비는 모두 더합니다.
    PROJECTA_API float ChannelPower(const TArray<FRunEquipmentVisual>& Equipment, FGameplayTag Slot, FGameplayTag Channel);
    PROJECTA_API float LessonPower(const TArray<FRunEquipmentVisual>& Equipment);

    // Physical channel total for a skill that needs a damage weapon; false when the slot holds none.
    // 피해 무기가 필요한 스킬의 물리 채널 합계이며 해당 슬롯에 피해 무기가 없으면 false입니다.
    PROJECTA_API bool ResolveDamage(const TArray<FRunEquipmentVisual>& Equipment, FGameplayTag Slot, float& OutDamage);

    // Add each equipment status total times the hit's power scale to the statuses the hit applies, rounded and at least 1.
    // 장비 상태 수치 합계에 적중의 위력 배율을 곱해 적중이 부여하는 상태에 더합니다. 반올림하며 0보다 크면 최소 1입니다.
    PROJECTA_API void AddStatusPower(const TArray<FRunEquipmentVisual>& Equipment, FCombatRoundSkill& Hit);
}
