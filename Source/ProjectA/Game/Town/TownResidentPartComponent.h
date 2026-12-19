#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "TownResidentPartComponent.generated.h"

class UCharacterAppearanceCatalog;

// The level owns the complete costume. Restore only pose links and per-instance colors when loading it.
// 완성된 복장은 레벨에 저장한다. 불러올 때는 본 연결과 개별 색상만 복원한다.
UCLASS()
class PROJECTA_API UTownResidentPartComponent : public USkeletalMeshComponent
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category = "Town")
    FTransform HeadFit = FTransform::Identity;

    UPROPERTY(EditAnywhere, Category = "Town")
    TObjectPtr<UCharacterAppearanceCatalog> Palette;

    UPROPERTY(EditAnywhere, Category = "Town")
    FName SkinToneId;

    UPROPERTY(EditAnywhere, Category = "Town")
    FName HairColorId;

protected:
    virtual void OnRegister() override;
    virtual void BeginPlay() override;
};
