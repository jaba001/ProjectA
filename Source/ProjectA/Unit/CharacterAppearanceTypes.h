#pragma once

#include "CoreMinimal.h"
#include "CharacterAppearanceTypes.generated.h"

// Persist catalog item identifiers instead of user-provided asset paths.
// 사용자가 제공한 에셋 경로 대신 카탈로그 항목 식별자를 저장합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCharacterAppearanceSelection
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Appearance")
    FName BodyId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Appearance")
    FName FaceId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Appearance")
    FName HairId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Appearance")
    FName SkinToneId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Appearance")
    FName HairColorId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Appearance")
    FName HelmetId;

    // Cosmetic base clothes of the selected body. None keeps the body's default layers.
    // 선택한 체형의 외형 전용 기본 복장입니다. 비어 있으면 체형의 기본 레이어를 씁니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Appearance")
    FName ClothesId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Appearance")
    FName OutfitId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Appearance")
    TArray<FName> ItemIds;

    bool IsEmpty() const { return *this == FCharacterAppearanceSelection(); }

    bool operator==(const FCharacterAppearanceSelection& Other) const
    {
        return BodyId == Other.BodyId && FaceId == Other.FaceId && HairId == Other.HairId
            && SkinToneId == Other.SkinToneId && HairColorId == Other.HairColorId
            && HelmetId == Other.HelmetId && ClothesId == Other.ClothesId && OutfitId == Other.OutfitId && ItemIds == Other.ItemIds;
    }
    bool operator!=(const FCharacterAppearanceSelection& Other) const { return !(*this == Other); }
};
