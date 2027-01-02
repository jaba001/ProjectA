#include "Combat/Round/CombatRoundCoordinator.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Game/Run/RunFirearms.h"
#include "ProjectA.h"
#include "Unit/UnitBase.h"

bool ACombatRoundCoordinator::UpdateFirearmReload(int32 Index)
{
    if (!Passives.IsValidIndex(Index)) return false;
    auto& Magazine = Passives[Index].Magazine;
    if (!Magazine.Reloading(SimulationTime)) return false;
    FCombatRoundUnitView& Entry = View.Units[Index];
    if (SimulationTime >= Magazine.ReloadStart && !Magazine.bAnimating)
    {
        Magazine.bAnimating = true;
        Entry.Status = FText::FromString(TEXT("재장전 중"));
        MulticastFirearmMotion(Entry.Unit, Magazine.Action, true, static_cast<float>(Magazine.ReloadEnd - SimulationTime));
    }
    return true;
}

void ACombatRoundCoordinator::ReleaseFirearm(int32 Index, const FCombatRoundSkill& Skill)
{
    const auto* Rule = RunFirearms::Find(Skill.SkillId);
    if (!Rule || !Passives.IsValidIndex(Index) || UpdateFirearmReload(Index))
    {
        StartRecovery(Index, true, FText::FromString(TEXT("총기를 발사할 수 없습니다.")));
        return;
    }
    // Freeze the bonus and nearby enemy check at release for every projectile in this volley.
    // 발사 순간의 강화와 주변 적 판정을 이번 연발의 모든 탄환에 동일하게 적용합니다.
    FCombatRoundSkill Shot = Skill;
    Shot.Variant.PowerScale *= Passives[Index].Magazine.DamageScale(*Rule, View.Units, Index);
    ReleaseSkill(Index, Shot);
}

void ACombatRoundCoordinator::RecordFirearmShot(int32 Index, const FCombatRoundSkill& Skill)
{
    const auto* Rule = RunFirearms::Find(Skill.SkillId);
    if (!Rule || !Passives.IsValidIndex(Index)) return;
    const FCombatRoundUnitView& Entry = View.Units[Index];
    auto& Magazine = Passives[Index].Magazine;
    if (!Magazine.Fire(*Rule, Rule->Shots, SimulationTime, Entry.ActionTimeScale)) return;
    const float Duration = Rule->Shots > 1 ? Rule->Interval * Rule->Shots : FMath::Max(0.08f, 0.3f * Entry.ActionTimeScale);
    MulticastFirearmMotion(Entry.Unit, Skill.SkillId, false, Duration);
}

void ACombatRoundCoordinator::SettleFirearm(int32 Index)
{
    auto& Gear = Passives[Index];
    if (Gear.Magazine.Action.IsNone() || Gear.Magazine.Action != View.Units[Index].Command.SkillId) return;
    if (const auto* Rule = RunFirearms::Find(Gear.Magazine.Action)) Gear.Magazine.Settle(*Rule, Rule->Shots, Gear.Contacts);
}

void ACombatRoundCoordinator::MulticastFirearmMotion_Implementation(AUnitBase* Unit, FName SkillId, bool bReload, float Duration)
{
    if (GetNetMode() == NM_DedicatedServer || !IsValid(Unit)
        || !Unit->IsUnitAlive() || !FMath::IsFinite(Duration) || Duration <= KINDA_SMALL_NUMBER) return;
    const auto* Rule = RunFirearms::Find(SkillId);
    USkeletalMeshComponent* Body = Unit->GetMesh();
    UAnimInstance* Anim = Body ? Body->GetAnimInstance() : nullptr;
    if (!Rule || !Anim || !Body->GetSkeletalMeshAsset()) return;
    const auto& Path = bReload ? Rule->ReloadAnimation : Rule->FireAnimation;
    UAnimSequence* Sequence = Cast<UAnimSequence>(Path.TryLoad());
    if (!Sequence || Sequence->RateScale <= KINDA_SMALL_NUMBER || Sequence->GetPlayLength() <= KINDA_SMALL_NUMBER)
    {
        UE_LOG(LogProjectA, Warning, TEXT("총기 동작을 불러올 수 없습니다. %s"), *Path.ToString());
        return;
    }
    USkeleton* Skeleton = Body->GetSkeletalMeshAsset()->GetSkeleton();
    USkeleton* Source = Sequence->GetSkeleton();
    if (!Skeleton || !Source) return;
    if (Skeleton != Source && !Skeleton->GetCompatibleSkeletons().Contains(TSoftObjectPtr<USkeleton>(Source))
        && !Source->GetCompatibleSkeletons().Contains(TSoftObjectPtr<USkeleton>(Skeleton))) return;
    const int32 Repeats = bReload ? 1 : Rule->Shots;
    const float Rate = Repeats * Sequence->GetPlayLength() / (Duration * Sequence->RateScale);
    const float Blend = FMath::Min(0.04f, Duration * 0.25f);
    UAnimMontage* Motion = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Sequence, TEXT("DefaultSlot"), Blend, Blend, Rate, Repeats);
    if (!Motion || Anim->Montage_Play(Motion, Rate, EMontagePlayReturnType::MontageLength, 0.f, false) <= 0.f)
    {
        UE_LOG(LogProjectA, Warning, TEXT("총기 동작을 재생할 수 없습니다. %s"), *Path.ToString());
        return;
    }
    if (FAnimMontageInstance* Playing = Anim->GetActiveInstanceForMontage(Motion)) Playing->PushDisableRootMotion();
}
