#pragma once

#include "CoreMinimal.h"
#include "GAS/Ability/GA_AttackBase.h"
#include "GA_DefaultAttack.generated.h"

// Preserve the class referenced by authored Blueprints.
// 기존 블루프린트가 참조하는 클래스를 유지합니다.
UCLASS()
class PROJECTA_API UGA_DefaultAttack : public UGA_AttackBase
{
    GENERATED_BODY()

public:
    UGA_DefaultAttack();
};
