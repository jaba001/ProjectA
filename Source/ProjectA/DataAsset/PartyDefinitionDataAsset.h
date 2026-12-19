#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "PartyDefinitionDataAsset.generated.h"

class APlayerUnit;
class UTexture2D;
class USkillDefinitionDataAsset;
class URunEncounterPoolDataAsset;
class UTargetRunDefinitionDataAsset;
class URunWeaponSkillRulesDataAsset;
class UProfessionBase;
class UCharacterAppearanceCatalog;
struct FCharacterAppearanceSelection;
struct FRunPartyMember;

USTRUCT(BlueprintType)
struct PROJECTA_API FProfessionDefinition
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TSubclassOf<UProfessionBase> ProfessionClass;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FText DisplayName;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (MultiLine = "true"))
    FText Description;
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TObjectPtr<UTexture2D> Icon;
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TSubclassOf<APlayerUnit> CombatClass;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TObjectPtr<UCharacterAppearanceCatalog> AppearanceCatalog;
    // Reuse the unit's starting skills with the profession's initial HP and stats.
    // 직업의 초기 HP·능력치와 유닛의 시작 스킬 기본값을 사용합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    bool bUseUnitClassDefaults = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1", ClampMax = "1000000"))
    float MaxHP = 100.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", ClampMax = "1000000"))
    float Speed = 10.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", ClampMax = "1000000"))
    float Strength = 0.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", ClampMax = "1000000"))
    float Intelligence = 0.0f;
    // Always derived from Intelligence x10 when the profession resolves.
    // 직업을 해석할 때 항상 지능 × 10으로 계산합니다.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
    int32 MaxMP = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TArray<TObjectPtr<USkillDefinitionDataAsset>> StartingSkills;

    bool ValidateAppearance(const FCharacterAppearanceSelection& Appearance, FText& OutError) const;
    bool ResolveMemberSkills(const FRunPartyMember& Member, TArray<TObjectPtr<USkillDefinitionDataAsset>>& OutSkills, FText& OutError) const;
};

UCLASS(BlueprintType)
class PROJECTA_API UPartyDefinitionDataAsset : public UDataAsset
{
    GENERATED_BODY()

public:
    UPartyDefinitionDataAsset();
    // New characters receive only this shared starting skill; combat and Snapshot defaults remain separate.
    // 새 캐릭터는 이 공통 시작 스킬만 받으며 전투 클래스와 Snapshot 기본 장착은 별도로 유지합니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Party")
    TSoftObjectPtr<USkillDefinitionDataAsset> UnarmedStartingSkill;
    // An unset pool uses the native three-shop prototype without requiring generated content assets.
    // 풀 미지정 시 별도 에셋 생성 없이 native 상점 3개 시험 구성을 사용합니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run")
    TObjectPtr<URunEncounterPoolDataAsset> RunEncounterPool;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run")
    TObjectPtr<UTargetRunDefinitionDataAsset> TargetRunDefinition;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run")
    TObjectPtr<URunWeaponSkillRulesDataAsset> WeaponSkillRules;
    // Kept only for asset compatibility; runtime code does not read this pool and no encounter skill is drawn from it.
    // 에셋 호환을 위해서만 유지하며 런타임 코드는 이 풀을 읽지 않고 전투 스킬도 추첨하지 않습니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Party")
    TObjectPtr<class USkillPoolDataAsset> EncounterSkillPool;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Party")
    TMap<FName, FProfessionDefinition> Professions;

    bool ResolveProfession(FName ClassId, FProfessionDefinition& OutDefinition) const;
    bool ResolveProfession(FName ClassId, FProfessionDefinition& OutDefinition, FText& OutError) const;
    bool ResolveStartingSkills(FName ClassId, TArray<TObjectPtr<USkillDefinitionDataAsset>>& OutSkills, FText& OutError) const;
    bool ResolveMemberSkills(const FRunPartyMember& Member, TArray<TObjectPtr<USkillDefinitionDataAsset>>& OutSkills, FText& OutError) const;
    bool ValidateMemberAppearance(const FRunPartyMember& Member, FText& OutError) const;
    FText GetProfessionSummary(FName ClassId) const;
    FText GetProfessionDetails(FName ClassId) const;

#if WITH_EDITOR
    // Validate the resolved runtime loadout, including legacy class fallbacks.
    // 기존 클래스 대체 경로를 포함한 실제 런타임 장착 구성을 검증합니다.
    virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Party")
    TMap<FName, TSubclassOf<APlayerUnit>> PlayerUnitClasses;

    // Temporary shared combat class until each profession has its own content.
    // 직업별 콘텐츠가 준비되기 전까지 사용하는 임시 공통 전투 클래스입니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Party")
    TSubclassOf<APlayerUnit> FallbackPlayerUnitClass;

    TSubclassOf<APlayerUnit> ResolvePlayerClass(FName ClassId) const;
};
