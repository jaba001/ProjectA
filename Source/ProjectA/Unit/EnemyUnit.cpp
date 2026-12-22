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

void AEnemyUnit::MulticastSetRoundCastMontage_Implementation(UAnimMontage* Montage, bool bImmediateStop, float WindupSeconds, float TimeScale)
{
    Super::MulticastSetRoundCastMontage_Implementation(Montage, bImmediateStop, WindupSeconds, TimeScale);
    if (GetNetMode() == NM_DedicatedServer) return;
    // The string follows the cast and the bolt stays on its rail until the authoritative release.
    // 시전 속도에 맞춰 활시위를 당기고 서버 발동 전까지 쇠뇌에 화살을 장전합니다.
    const bool bCasting = RoundSpellReleaseTime > 0.f && HasRoundCastMontageInstance();
    for (USceneComponent* Part : GetMesh()->GetAttachChildren())
    {
        if (Part->ComponentHasTag(TEXT("MonsterAmmo"))) Part->SetVisibility(bCasting);
        if (!Part->ComponentHasTag(TEXT("MonsterCast"))) continue;
        USkeletalMeshComponent* Weapon = Cast<USkeletalMeshComponent>(Part);
        if (!Weapon) continue;
        Weapon->Stop();
        Weapon->SetPosition(0.f, false);
        if (!bCasting) continue;
        Weapon->SetPlayRate(WindupSeconds > UE_KINDA_SMALL_NUMBER ? RoundSpellReleaseTime / WindupSeconds : 1.f / RoundMontageTimeScale);
        Weapon->Play(false);
    }
}

void AEnemyUnit::MulticastBeginRoundSpellRecovery_Implementation(float ElapsedSeconds)
{
    Super::MulticastBeginRoundSpellRecovery_Implementation(ElapsedSeconds);
    if (GetNetMode() == NM_DedicatedServer) return;
    for (USceneComponent* Part : GetMesh()->GetAttachChildren())
    {
        if (Part->ComponentHasTag(TEXT("MonsterAmmo"))) Part->SetVisibility(false);
        if (!Part->ComponentHasTag(TEXT("MonsterCast"))) continue;
        if (USkeletalMeshComponent* Weapon = Cast<USkeletalMeshComponent>(Part))
        {
            Weapon->SetPosition(RoundSpellReleaseTime, false);
            Weapon->SetPlayRate(1.f / RoundMontageTimeScale);
        }
    }
}
