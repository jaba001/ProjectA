#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AS_Unit.generated.h"

enum class ECombatReportKind : uint8;
struct FCombatReportEvent;
struct FCombatReportSource;

#define ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

// Attribute set containing combat stats for units.
// 유닛의 전투 스탯을 담는 어트리뷰트 세트입니다.
UCLASS()
class PROJECTA_API UAS_Unit : public UAttributeSet
{
    GENERATED_BODY()

public:
    UAS_Unit();

    // The active battle can intercept a lethal damage effect before any shield is consumed.
    // 현재 전투에서 보호막을 소모하기 전에 치명적인 피해 효과를 처리할 수 있습니다.
    DECLARE_DELEGATE_TwoParams(FOnLethalDamage, const UAS_Unit*, float&);
    FOnLethalDamage OnLethalDamage;

    // Report actual and excess healing separately, even when the recipient was already at full HP.
    // 대상이 이미 최대 HP여도 실제 회복량과 초과 회복량을 따로 알립니다.
    DECLARE_DELEGATE_FourParams(FOnHealingResolved, int32, FName, float, float);
    FOnHealingResolved OnHealingResolved;

    // The recipient tracks only the shield actually granted by GAS, using the caster's combat ID.
    // 보호막을 받은 쪽에서 시전자의 전투 ID로 GAS가 실제 부여한 양만 추적합니다.
    DECLARE_DELEGATE_TwoParams(FOnShieldGranted, int32, float);
    FOnShieldGranted OnShieldGranted;
    DECLARE_DELEGATE_OneParam(FBeforeShieldGranted, float&);
    FBeforeShieldGranted BeforeShieldGranted;

    // Report the damage a shield actually absorbed.
    // 보호막이 실제로 흡수한 피해를 알립니다.
    DECLARE_DELEGATE_OneParam(FOnShieldAbsorbed, float);
    FOnShieldAbsorbed OnShieldAbsorbed;

    DECLARE_DELEGATE_FiveParams(FOnCombatEffectResolved, int32, const FText&, ECombatReportKind, const FCombatReportEvent&, const FCombatReportSource&);
    FOnCombatEffectResolved OnCombatEffectResolved;

    // Current hit points.
    // 현재 체력입니다.
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_HP, Category = "Attributes")
    FGameplayAttributeData HP;
    ATTRIBUTE_ACCESSORS(UAS_Unit, HP)

    // Maximum hit points.
    // 최대 체력입니다.
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxHP, Category = "Attributes")
    FGameplayAttributeData MaxHP;
    ATTRIBUTE_ACCESSORS(UAS_Unit, MaxHP)

    // Remaining damage absorption is authoritative and expires at the round boundary.
    // 남은 피해 흡수량은 서버 권위로 관리하며 라운드 경계에서 만료됩니다.
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Shield, Category = "Attributes")
    FGameplayAttributeData Shield;
    ATTRIBUTE_ACCESSORS(UAS_Unit, Shield)

    // Speed directly controls round timing.
    // 속도는 라운드 실행 시간을 직접 결정합니다.
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Speed, Category = "Attributes")
    FGameplayAttributeData Speed;
    ATTRIBUTE_ACCESSORS(UAS_Unit, Speed)

    // Each point adds one to direct damage of skills tagged Skill.Attack.Melee.
    // 1당 Skill.Attack.Melee 태그 스킬의 직접 피해를 1 더합니다.
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Strength, Category = "Attributes")
    FGameplayAttributeData Strength;
    ATTRIBUTE_ACCESSORS(UAS_Unit, Strength)

    // Each point adds one to direct damage of skills tagged Skill.Attack.Magic.
    // 1당 Skill.Attack.Magic 태그 스킬의 직접 피해를 1 더합니다.
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Intelligence, Category = "Attributes")
    FGameplayAttributeData Intelligence;
    ATTRIBUTE_ACCESSORS(UAS_Unit, Intelligence)

public:
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    // Absorb incoming HP damage before GAS applies it and reject revival effects.
    // GAS의 HP 피해 적용 전에 흡수량을 차감하고 부활 효과를 거부합니다.
    virtual bool PreGameplayEffectExecute(FGameplayEffectModCallbackData& Data) override;
    virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;

    // Reacts after gameplay effects modify attributes.
    // 게임플레이 이펙트가 어트리뷰트를 변경한 뒤 후처리합니다.
    virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

protected:
    // Notify GAS observers when authoritative attributes arrive.
    // 서버 어트리뷰트가 도착하면 GAS 관찰자에게 알립니다.
    UFUNCTION()
    void OnRep_HP(const FGameplayAttributeData& PreviousHP);

    UFUNCTION()
    void OnRep_MaxHP(const FGameplayAttributeData& PreviousMaxHP);

    UFUNCTION()
    void OnRep_Shield(const FGameplayAttributeData& PreviousShield);

    UFUNCTION()
    void OnRep_Speed(const FGameplayAttributeData& PreviousSpeed);

    UFUNCTION()
    void OnRep_Strength(const FGameplayAttributeData& PreviousStrength);

    UFUNCTION()
    void OnRep_Intelligence(const FGameplayAttributeData& PreviousIntelligence);
};
