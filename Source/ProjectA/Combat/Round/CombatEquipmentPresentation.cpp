#include "Combat/Round/CombatRoundCoordinator.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Combat/Round/CombatSkillPresentation.h"
#include "Combat/Round/CombatStatusSettings.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "NiagaraSystem.h"
#include "ProjectA.h"
#include "Unit/UnitBase.h"

void ACombatRoundCoordinator::MulticastEquipmentRoll_Implementation(AUnitBase* Unit, float Duration)
{
    if (GetNetMode() == NM_DedicatedServer
        || !IsValid(Unit)
        || !Unit->IsUnitAlive()
        || !FMath::IsFinite(Duration)
        || Duration <= KINDA_SMALL_NUMBER) return;
    USkeletalMeshComponent* Body = Unit->GetMesh();
    UAnimInstance* Anim = Body ? Body->GetAnimInstance() : nullptr;
    if (!Anim || !Body->GetSkeletalMeshAsset()) return;
    const UProjectAAutoBattleSettings& Settings = *GetDefault<UProjectAAutoBattleSettings>();
    UAnimSequence* Sequence = Settings.RollAnimation.LoadSynchronous();
    if (!Sequence
        || !FMath::IsFinite(Sequence->RateScale)
        || Sequence->RateScale <= KINDA_SMALL_NUMBER
        || Sequence->GetPlayLength() <= KINDA_SMALL_NUMBER)
    {
        UE_LOG(LogProjectA, Warning, TEXT("구르기 애니메이션을 재생할 수 없습니다. %s"), *Settings.RollAnimation.ToString());
        return;
    }
    USkeleton* Skeleton = Body->GetSkeletalMeshAsset()->GetSkeleton();
    USkeleton* Source = Sequence->GetSkeleton();
    if (!Skeleton || !Source) return;
    // The editor-only compatibility helper is unavailable in cooked builds. Either skeleton can declare the pair.
    // 패키징 빌드에는 에디터용 호환 판정 함수가 없어 양쪽 스켈레톤 중 하나라도 등록한 조합을 허용합니다.
    if (Skeleton != Source
        && !Skeleton->GetCompatibleSkeletons().Contains(TSoftObjectPtr<USkeleton>(Source))
        && !Source->GetCompatibleSkeletons().Contains(TSoftObjectPtr<USkeleton>(Skeleton))) return;
    // Fit only this instance to the server move. Leave the cast montage and its recovery clock alone.
    // 이번 재생만 서버 이동 시간에 맞추고 시전 몽타주와 후딜 시간은 건드리지 않습니다.
    const float Blend = FMath::Clamp(Settings.RollBlendSeconds, 0.f, Duration * 0.5f);
    const float Rate = Sequence->GetPlayLength() / (Duration * Sequence->RateScale);
    UAnimMontage* Roll = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Sequence, TEXT("DefaultSlot"), Blend, Blend, Rate);
    if (!Roll || Anim->Montage_Play(Roll, Rate, EMontagePlayReturnType::MontageLength, 0.f, false) <= 0.f)
    {
        UE_LOG(LogProjectA, Warning, TEXT("구르기 몽타주 재생 실패. %s"), *GetPathNameSafe(Unit));
        return;
    }
    if (FAnimMontageInstance* Playing = Anim->GetActiveInstanceForMontage(Roll)) Playing->PushDisableRootMotion();
}

void ACombatRoundCoordinator::MulticastEquipmentBlink_Implementation(FVector_NetQuantize StartFeet, FVector_NetQuantize EndFeet)
{
    if (GetNetMode() == NM_DedicatedServer || !FApp::CanEverRender()) return;
    const UProjectAAutoBattleSettings& Settings = *GetDefault<UProjectAAutoBattleSettings>();
    FCombatSkillVfx Visual;
    Visual.Niagara = Settings.BlinkEffect;
    Visual.RelativeTransform = Settings.BlinkTransform;
    if (!Visual.Niagara.LoadSynchronous())
    {
        UE_LOG(LogProjectA, Warning, TEXT("점멸 이펙트를 불러오지 못했습니다. %s"), *Settings.BlinkEffect.ToString());
        return;
    }
    CombatSkillPresentation::Impact(GetWorld(), Visual, FTransform(StartFeet));
    CombatSkillPresentation::Impact(GetWorld(), Visual, FTransform(EndFeet));
}
