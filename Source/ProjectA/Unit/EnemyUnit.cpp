#include "Unit/EnemyUnit.h"
#include "Components/SkeletalMeshComponent.h"

AEnemyUnit::AEnemyUnit()
{
    InitMaxHP = 150.0f;
    // Training enemies use speed 5; snapshot configuration replaces it after spawning.
    // 테스트 적은 기본 속도 5를 사용하며 스냅샷 설정은 생성 후 저장된 값으로 교체합니다.
    AttributeSet->InitSpeed(5.0f);
}

void AEnemyUnit::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    // The Blueprint owns the modular shell. Bind its pose in both the editor and combat.
    // 블루프린트에 저장한 등껍질이 에디터와 전투에서 모두 본체의 동작을 따르게 합니다.
    for (USceneComponent* Child : GetMesh()->GetAttachChildren())
    {
        USkeletalMeshComponent* Part = Cast<USkeletalMeshComponent>(Child);
        if (Part
            && Part->GetAttachSocketName().IsNone()
            && Part->ComponentHasTag(TEXT("MonsterPart"))) Part->SetLeaderPoseComponent(GetMesh());
    }
}
