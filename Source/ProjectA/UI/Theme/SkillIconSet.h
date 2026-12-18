#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "SkillIconSet.generated.h"

class USkillDefinitionDataAsset;
class UTexture2D;

USTRUCT(BlueprintType)
struct PROJECTA_API FSkillIconTile
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Icon")
    TObjectPtr<UTexture2D> Texture;

    UPROPERTY(EditAnywhere, Category = "Icon")
    FVector2D UVMin = FVector2D::ZeroVector;

    UPROPERTY(EditAnywhere, Category = "Icon")
    FVector2D UVMax = FVector2D::UnitVector;
};

// Weapon actions can share a visual skill definition and still need distinct artwork.
// 연출용 스킬 정의가 같은 무기 액티브도 서로 다른 그림을 사용합니다.
UCLASS(BlueprintType)
class PROJECTA_API USkillIconSet : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category = "Icons", meta = (Categories = "Skill.Active"))
    TMap<FGameplayTag, FSkillIconTile> ActiveIcons;

    UPROPERTY(EditAnywhere, Category = "Icons")
    TMap<TSoftObjectPtr<USkillDefinitionDataAsset>, FSkillIconTile> DefinitionIcons;

    const FSkillIconTile* Find(FGameplayTag ActiveTag, const FSoftObjectPath& Definition) const;
    static const FSoftObjectPath& DefaultPath();
};
