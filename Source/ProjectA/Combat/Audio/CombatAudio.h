#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Subsystems/WorldSubsystem.h"
#include "CombatAudio.generated.h"

class AUnitBase;
class USoundBase;
struct FCombatRoundSkill;
struct FCombatReportEvent;
struct FCombatReportSource;
struct FRunEquipmentVisual;
enum class ECombatReportKind : uint8;

USTRUCT(BlueprintType)
struct PROJECTA_API FCombatSoundProfile
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Audio")
    FName Release;

    UPROPERTY(EditAnywhere, Category = "Audio")
    FName Impact;

    UPROPERTY(EditAnywhere, Category = "Audio", meta = (ClampMin = "0.5", ClampMax = "2.0"))
    float Pitch = 1.f;

    UPROPERTY(EditAnywhere, Category = "Audio")
    bool bUseWeapon = false;
};

UCLASS(BlueprintType)
class PROJECTA_API UCombatSoundSet : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category = "Audio")
    TMap<FName, TObjectPtr<USoundBase>> Sounds;

    UPROPERTY(EditAnywhere, Category = "Audio")
    TMap<FGameplayTag, FCombatSoundProfile> Actions;

    UPROPERTY(EditAnywhere, Category = "Audio")
    TMap<FName, FCombatSoundProfile> Skills;

    UPROPERTY(EditAnywhere, Category = "Audio")
    TMap<FGameplayTag, FCombatSoundProfile> Weapons;

    static UCombatSoundSet* Load();
    void Prepare(FCombatRoundSkill& Skill) const;
    const FCombatSoundProfile* Resolve(FName SkillId, const FGameplayTagContainer& Tags, FGameplayTag WeaponSlot, const TArray<FRunEquipmentVisual>& Equipment) const;
};

UCLASS()
class PROJECTA_API UCombatAudioSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    static UCombatSoundSet* GetSounds(UWorld* World);
    void Play(FName Cue, float Pitch, bool bHurt, bool bKill);

private:
    UPROPERTY(Transient)
    TObjectPtr<UCombatSoundSet> Sounds;

    TMap<FName, double> LastPlayed;
    double BurstStart = -1.0;
    int32 BurstCount = 0;
    uint32 Voice = 0;
    uint32 Hurt = 0;
    bool bLoaded = false;
};

namespace CombatAudio
{
    PROJECTA_API void MuteOriginal(FCombatRoundSkill& Skill);
    void Release(AUnitBase* Source, const FCombatRoundSkill& Skill);
    void Resolved(AUnitBase* Source, AUnitBase* Target, const FGameplayTagContainer& Tags, FGameplayTag WeaponSlot,
        const FCombatReportSource& Origin, ECombatReportKind Kind, const FCombatReportEvent& Effect);
}
