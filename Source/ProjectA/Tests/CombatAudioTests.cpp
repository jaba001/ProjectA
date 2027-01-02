#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "ActiveSound.h"
#include "AudioDevice.h"
#include "AudioThread.h"
#include "Combat/Audio/CombatAudio.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Misc/ScopeExit.h"
#include "Unit/UnitBase.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Sound/SoundBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatAudioSetTest, "ProjectA.Combat.Audio.Catalog", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCombatAudioSetTest::RunTest(const FString& Parameters)
{
    const UCombatSoundSet* Set = UCombatSoundSet::Load();
    if (!TestNotNull(TEXT("전투 효과음 설정"), Set)) return false;
    for (const TCHAR* Cue : {TEXT("BodyA"), TEXT("BodyB"), TEXT("BodyC"), TEXT("Fall"), TEXT("Heal"), TEXT("Ward"), TEXT("Block"),
        TEXT("Flare"), TEXT("Shatter"), TEXT("Thunder"), TEXT("Acid"), TEXT("Claw"), TEXT("ArcHit"), TEXT("Blunt")})
    {
        TestTrue(FString(TEXT("공통 전투음 등록 ")) + Cue, Set->Sounds.Contains(FName(Cue)));
    }
    for (const auto& Entry : Set->Sounds)
    {
        const USoundBase* Sound = Entry.Value.Get();
        if (!TestNotNull(Entry.Key.ToString(), Sound)) continue;
        TestTrue(Entry.Key.ToString() + TEXT(" 재생 길이"), Sound->GetDuration() > 0.f && FMath::IsFinite(Sound->GetDuration()));
        TestFalse(Entry.Key.ToString() + TEXT(" 반복 재생"), Sound->IsLooping());
    }
    const auto CheckProfiles = [this, Set](const auto& Profiles)
    {
        for (const auto& Entry : Profiles)
        {
            const FCombatSoundProfile& Profile = Entry.Value;
            TestTrue(Entry.Key.ToString() + TEXT(" 음높이"), FMath::IsWithinInclusive(Profile.Pitch, 0.5f, 2.f));
            for (FName Cue : {Profile.Release, Profile.Impact})
            {
                if (!Cue.IsNone()) TestTrue(Entry.Key.ToString() + TEXT(" 효과음 연결 ") + Cue.ToString(), Set->Sounds.Contains(Cue));
            }
        }
    };
    CheckProfiles(Set->Actions);
    CheckProfiles(Set->Weapons);
    CheckProfiles(Set->Skills);

    const FGameplayTagContainer Strike(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Strike")));
    const FGameplayTag Sword = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Sword"));
    const FGameplayTag Dagger = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Dagger"));
    TArray<FRunEquipmentVisual> Gear;
    Gear.SetNum(2);
    Gear[0].SlotTag = URunEquipmentCatalog::GetWeaponSlot(0);
    Gear[0].ItemTags.AddTag(Sword);
    Gear[1].SlotTag = URunEquipmentCatalog::GetWeaponSlot(1);
    Gear[1].ItemTags.AddTag(Dagger);
    const FCombatSoundProfile* Main = Set->Resolve(NAME_None, Strike, Gear[0].SlotTag, Gear);
    const FCombatSoundProfile* Off = Set->Resolve(NAME_None, Strike, Gear[1].SlotTag, Gear);
    TestTrue(TEXT("주 무기 타격은 검"), Main && Main == Set->Weapons.Find(Sword));
    TestTrue(TEXT("보조 무기 타격은 단검"), Off && Off == Set->Weapons.Find(Dagger));

    FCombatRoundSkill Skill;
    Skill.Vfx.Sound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Test/OriginalSound.OriginalSound")));
    const FName AudioFlags[] = {TEXT("User.AudioOn"), TEXT("User.Audio2On"), TEXT("User.RemainAudioOn")};
    for (FName Flag : AudioFlags) Skill.Vfx.BoolParameters.Add(Flag, true);
    Skill.Vfx.BoolParameters.Add(TEXT("User.ShowTrail"), true);
    Skill.Vfx.FloatParameters.Add(TEXT("User.RotateSpeed"), 2.f);
    Skill.ImpactVfx = Skill.Vfx;
    Skill.SkillId = TEXT("SkillDefinitionDataAsset:DA_MeleeAttack");
    Set->Prepare(Skill);
    for (const FCombatSkillVfx* Visual : {&Skill.Vfx, &Skill.ImpactVfx})
    {
        TestTrue(TEXT("원본 사운드 참조 제거"), Visual->Sound.IsNull());
        for (FName Flag : AudioFlags) TestFalse(Flag.ToString(), Visual->BoolParameters.FindRef(Flag, true));
        TestTrue(TEXT("궤적 표시 유지"), Visual->BoolParameters.FindRef(TEXT("User.ShowTrail")));
        TestEqual(TEXT("회전 속도 유지"), Visual->FloatParameters.FindRef(TEXT("User.RotateSpeed")), 2.f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatAudioPlaybackTest, "ProjectA.Combat.Audio.Playback", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FCombatAudioPlaybackTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.WorldType == EWorldType::Game) World = Context.World();
    }
    const UCombatSoundSet* Set = UCombatAudioSubsystem::GetSounds(World);
    if (!World || !Set) return false;
    FAudioDeviceHandle Device = World->GetAudioDevice();
    if (!Device || !GEngine->UseSound())
    {
        AddWarning(TEXT("오디오 재생 검증에는 사운드가 켜진 게임 월드가 필요합니다."));
        return true;
    }
    FActorSpawnParameters Args;
    Args.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AUnitBase* Source = World->SpawnActor<AUnitBase>(FVector(0, 0, 5000), FRotator::ZeroRotator, Args);
    AUnitBase* Target = World->SpawnActor<AUnitBase>(FVector(200, 0, 5000), FRotator::ZeroRotator, Args);
    ON_SCOPE_EXIT
    {
        if (IsValid(Source)) Source->Destroy();
        if (IsValid(Target)) Target->Destroy();
    };
    if (!Source || !Target) return false;
    Source->SetTeam(ETeam::Player);
    Target->SetTeam(ETeam::Enemy);
    for (AUnitBase* Unit : {Source, Target})
    {
        Unit->GetAbilitySystemComponent()->AddAttributeSetSubobject(Unit->GetAttributeSet());
        Unit->GetAttributeSet()->InitMaxHP(100.f);
        Unit->GetAttributeSet()->InitHP(100.f);
    }

    // Inspect the audio thread in the same frame as the GAS resolution.
    // GAS가 판정을 확정한 프레임에 오디오 스레드의 재생 목록을 검사합니다.
    const auto Count = [&](FName Cue)
    {
        int32 Matches = 0;
        USoundBase* Expected = Set->Sounds.FindRef(Cue);
        FAudioThread::RunCommandOnAudioThread([&Device, &Matches, Expected]()
        {
            for (const FActiveSound* Sound : Device->GetActiveSounds())
            {
                if (Sound->GetSound() == Expected && !Sound->bIsUISound
                    && !Sound->bAllowSpatialization) ++Matches;
            }
        });
        FAudioCommandFence Fence;
        Fence.BeginFence();
        Fence.Wait();
        return Matches;
    };

    const auto Hits = [&]()
    {
        return Count(TEXT("BodyA")) + Count(TEXT("BodyB")) + Count(TEXT("BodyC"));
    };
    FCombatRoundSkill Skill;
    Skill.Kind = ECombatRoundSkillKind::Melee;
    Skill.TargetRule = ESkillTargetRule::EnemyUnit;
    Skill.SkillId = TEXT("Skill.Active.Strike");
    Skill.Power = 8.f;
    Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Damage);
    Skill.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(Skill.SkillId));
    CombatSkillExecution::FReleaseContext Context;
    Context.Owner = Source;
    Context.Source = Source;
    Context.AimLocation = Target->GetActorLocation();
    CombatSkillExecution::Release(Context, {}, Skill, [](AUnitBase*) {}, [](ACombatRoundProjectile*) {});
    TestEqual(TEXT("빗나간 검의 발동음"), Count(TEXT("Sword")), 1);
    TestEqual(TEXT("빗나가면 피격음 없음"), Hits(), 0);
    Target->GetAttributeSet()->SetShield(Skill.Power);
    TestTrue(TEXT("보호막 흡수 판정"), CombatSkillExecution::ApplyEffect(Source, Target, Skill));
    TestEqual(TEXT("보호막 방어음"), Count(TEXT("Block")), 1);
    TestEqual(TEXT("전부 흡수하면 피격음 없음"), Hits(), 0);
    TestTrue(TEXT("체력 피해 판정"), CombatSkillExecution::ApplyEffect(Source, Target, Skill));
    TestTrue(TEXT("동시 타격 판정"), CombatSkillExecution::ApplyEffect(Source, Target, Skill));
    TestEqual(TEXT("효과음을 합쳐도 피해는 두 번 반영"), Target->GetAttributeSet()->GetHP(), 84.f);
    TestEqual(TEXT("검 적중음"), Count(TEXT("Stab")), 1);
    TestEqual(TEXT("동시 피격음은 한 번만 재생"), Hits(), 1);
    return true;
}

#endif
