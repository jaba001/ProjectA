#include "Combat/Audio/CombatAudio.h"
#include "Combat/Round/CombatReport.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Engine/World.h"
#include "GAS/CombatGameplayTags.h"
#include "Kismet/GameplayStatics.h"
#include "ProjectA.h"
#include "Sound/SoundBase.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"

UCombatSoundSet* UCombatSoundSet::Load()
{
    return LoadObject<UCombatSoundSet>(nullptr, TEXT("/Game/User_JeHoon/Audio/Combat/DA_CombatSounds.DA_CombatSounds"));
}

const FCombatSoundProfile* UCombatSoundSet::Resolve(FName SkillId, const FGameplayTagContainer& Tags, FGameplayTag WeaponSlot, const TArray<FRunEquipmentVisual>& Equipment) const
{
    const FCombatSoundProfile* Profile = nullptr;
    for (const FGameplayTag& Tag : Tags)
    {
        Profile = Actions.Find(Tag);
        if (Profile) break;
    }
    if (!Profile)
    {
        const FPrimaryAssetId Id = FPrimaryAssetId::FromString(SkillId.ToString());
        Profile = Skills.Find(Id.IsValid() ? Id.PrimaryAssetName : SkillId);
    }
    if (Profile && Profile->bUseWeapon)
    {
        for (const FRunEquipmentVisual& Item : Equipment)
        {
            if (WeaponSlot.IsValid() && Item.SlotTag != WeaponSlot) continue;
            for (const auto& Weapon : Weapons)
            {
                if (Item.ItemTags.HasTag(Weapon.Key)) return &Weapon.Value;
            }
        }
    }
    return Profile;
}

void UCombatSoundSet::Prepare(FCombatRoundSkill& Skill) const
{
    if (Resolve(Skill.SkillId, Skill.EffectTags, Skill.DamageWeaponSlot, {})) CombatAudio::MuteOriginal(Skill);
}

UCombatSoundSet* UCombatAudioSubsystem::GetSounds(UWorld* World)
{
    UCombatAudioSubsystem* Audio = World ? World->GetSubsystem<UCombatAudioSubsystem>() : nullptr;
    if (!Audio) return nullptr;
    if (!Audio->bLoaded)
    {
        Audio->bLoaded = true;
        Audio->Sounds = UCombatSoundSet::Load();
        if (!Audio->Sounds) UE_LOG(LogProjectA, Warning, TEXT("전투 효과음 설정을 찾지 못했습니다. DA_CombatSounds"));
    }
    return Audio->Sounds;
}

void UCombatAudioSubsystem::Play(FName Cue, float Pitch, bool bHurt, bool bKill)
{
    UWorld* World = GetWorld();
    if (World->GetNetMode() == NM_DedicatedServer || !GetSounds(World)) return;
    // A simultaneous volley shares the hit layers. Cosmetic variation never consumes combat random numbers.
    // 동시에 적중하는 공격은 피격음을 공유하고 전투 난수를 소비하지 않도록 순서대로 음색을 바꿉니다.
    const double Now = World->GetRealTimeSeconds();
    if (Now - BurstStart >= 0.055)
    {
        BurstStart = Now;
        BurstCount = 0;
    }
    const auto Layer = [this, Now, World](FName Key, float Volume, float Rate, double Interval)
    {
        if (Key.IsNone() || BurstCount >= 6) return;
        const double* Last = LastPlayed.Find(Key);
        if (Last && Now - *Last < Interval) return;
        USoundBase* Sound = Sounds->Sounds.FindRef(Key);
        if (!Sound)
        {
            UE_LOG(LogProjectA, Warning, TEXT("전투 효과음 누락 %s"), *Key.ToString());
            return;
        }
        LastPlayed.Add(Key, Now);
        static constexpr float Variation[] = {1.f, 0.972f, 1.021f, 0.99f, 1.035f};
        const float Gain = Volume / FMath::Sqrt(1.f + 0.38f * BurstCount++);
        UGameplayStatics::PlaySound2D(World, Sound, Gain, Rate * Variation[Voice++ % UE_ARRAY_COUNT(Variation)], 0.f, nullptr, nullptr, false);
    };
    Layer(Cue, 0.68f, Pitch, 0.055);
    if (bHurt)
    {
        static const FName Hits[] = {TEXT("BodyA"), TEXT("BodyB"), TEXT("BodyC")};
        const double* Last = LastPlayed.Find(TEXT("Hurt"));
        if (!Last || Now - *Last >= 0.075)
        {
            LastPlayed.Add(TEXT("Hurt"), Now);
            Layer(Hits[Hurt++ % UE_ARRAY_COUNT(Hits)], 0.74f, bKill ? 0.89f : 1.f, 0.075);
        }
    }
    if (bKill) Layer(TEXT("Fall"), 0.56f, 1.f, 0.22);
}

void AUnitBase::MulticastCombatSound_Implementation(FName Cue, float Pitch, bool bHurt, bool bKill)
{
    if (UCombatAudioSubsystem* Audio = GetWorld()->GetSubsystem<UCombatAudioSubsystem>()) Audio->Play(Cue, Pitch, bHurt, bKill);
}

void CombatAudio::MuteOriginal(FCombatRoundSkill& Skill)
{
    for (FCombatSkillVfx* Visual : {&Skill.Vfx, &Skill.ImpactVfx})
    {
        Visual->Sound.Reset();
        for (FName Parameter : {FName(TEXT("User.AudioOn")), FName(TEXT("User.Audio2On")), FName(TEXT("User.RemainAudioOn"))})
        {
            if (bool* Enabled = Visual->BoolParameters.Find(Parameter)) *Enabled = false;
        }
    }
}

namespace
{
    const FCombatSoundProfile* ProfileFor(AUnitBase* Source, FName Id, const FGameplayTagContainer& Tags, FGameplayTag Slot)
    {
        UCombatSoundSet* Sounds = UCombatAudioSubsystem::GetSounds(Source->GetWorld());
        if (!Sounds) return nullptr;
        static const TArray<FRunEquipmentVisual> Empty;
        return Sounds->Resolve(Id, Tags, Slot, Source->CharacterEquipment ? Source->CharacterEquipment->GetEquipment() : Empty);
    }

    FName ElementHit(const FGameplayTagContainer& Tags)
    {
        using namespace ProjectACombatTags;
        if (Tags.HasTag(Skill_Element_Fire) || Tags.HasTag(Status_Burning)) return TEXT("Flare");
        if (Tags.HasTag(Skill_Element_Cold) || Tags.HasTag(Status_Chilled)) return TEXT("Shatter");
        if (Tags.HasTag(Skill_Element_Lightning) || Tags.HasTag(Status_Shocked)) return TEXT("Thunder");
        if (Tags.HasTag(Skill_Element_Chaos) || Tags.HasTag(Status_Poisoned)) return TEXT("Acid");
        if (Tags.HasTag(Status_Bleeding)) return TEXT("Claw");
        if (Tags.HasTag(Skill_Attack_Magic)) return TEXT("ArcHit");
        return TEXT("Blunt");
    }
}

void CombatAudio::Release(AUnitBase* Source, const FCombatRoundSkill& Skill)
{
    if (const FCombatSoundProfile* Profile = ProfileFor(Source, Skill.SkillId, Skill.EffectTags, Skill.DamageWeaponSlot))
    {
        Source->MulticastCombatSound(Profile->Release, Profile->Pitch, false, false);
    }
}

void CombatAudio::Resolved(AUnitBase* Source, AUnitBase* Target, const FGameplayTagContainer& Tags, FGameplayTag WeaponSlot,
    const FCombatReportSource& Origin, ECombatReportKind Kind, const FCombatReportEvent& Effect)
{
    if (Origin.Origin == ECombatReportOrigin::Environment
        || (Effect.Amount <= 0.f && Effect.Absorbed <= 0.f)) return;
    const bool bDirect = Origin.Origin == ECombatReportOrigin::Skill || Origin.Origin == ECombatReportOrigin::BasicAttack;
    const FCombatSoundProfile* Profile = bDirect ? ProfileFor(Source, Origin.Id, Tags, WeaponSlot) : nullptr;
    const bool bDamage = Kind == ECombatReportKind::Damage;
    FName Cue;
    if (!bDamage)
    {
        Cue = Kind == ECombatReportKind::Heal ? TEXT("Heal") : TEXT("Ward");
        if (Profile && !Tags.HasTag(ProjectACombatTags::Skill_Effect_Heal_Leech)) Cue = Profile->Impact;
    }
    else if (Effect.Amount <= 0.f || Origin.Origin == ECombatReportOrigin::Reflect) Cue = TEXT("Block");
    else Cue = Profile ? Profile->Impact : ElementHit(Tags);
    const bool bHurt = bDirect && bDamage
        && Effect.Amount > 0.f;
    Target->MulticastCombatSound(Cue, Profile ? Profile->Pitch : 1.f, bHurt, Effect.bKill);
}
