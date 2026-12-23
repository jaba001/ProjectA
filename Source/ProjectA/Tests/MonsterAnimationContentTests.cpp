#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "DataAsset/EncounterDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Game/Run/RunLevelDesign.h"
#include "GAS/CombatGameplayTags.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "Unit/EnemyUnit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterAttackMontageSkeletonTest, "ProjectA.Content.Monster.AttackMontageMatchesSkeleton", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterAttackMontageSkeletonTest::RunTest(const FString& Parameters)
{
    // A lost montage reference silently falls back to the Manny ability montage, which plays as a distorted pose on monster skeletons.
    // 몽타주 참조가 끊기면 Manny용 어빌리티 몽타주로 조용히 대체되어 몬스터 골격에서 자세가 깨지므로 골격 일치를 검사합니다.
    const UEncounterDefinitionDataAsset* Encounter = LoadObject<UEncounterDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Encounters/DA_DefaultEncounter.DA_DefaultEncounter"));
    if (!TestNotNull(TEXT("Default encounter loads"), Encounter)) return false;
    FRunTargetState State;
    State.SchemaVersion = 1;
    State.Groups = GetDefault<UTargetRunDefinitionDataAsset>()->Groups;
    FText LoadError;
    if (!TestTrue(TEXT("몬스터 전투 카탈로그 읽기"), RunLevelDesign::Load(State, 4, LoadError))) return false;
    TSet<FSoftClassPath> Checked;
    for (const TSoftClassPtr<AEnemyUnit>& SoftClass : Encounter->EnemyCatalogClasses)
    {
        const UClass* Class = SoftClass.LoadSynchronous();
        if (!TestNotNull(*FString::Printf(TEXT("Monster class loads: %s"), *SoftClass.ToString()), Class)) continue;
        const AEnemyUnit* Unit = GetDefault<AEnemyUnit>(const_cast<UClass*>(Class));
        const USkeletalMeshComponent* Mesh = Unit->GetMesh();
        const USkeleton* Skeleton = Mesh && Mesh->GetSkeletalMeshAsset() ? Mesh->GetSkeletalMeshAsset()->GetSkeleton() : nullptr;
        if (!TestNotNull(*FString::Printf(TEXT("%s has a skeleton"), *Class->GetName()), Skeleton)) continue;
        TArray<FSoftObjectPath> Equipped;
        const UAnimMontage* BasicAttack = nullptr;
        for (const USkillDefinitionDataAsset* SkillAsset : Unit->GetEquippedSkillDataAssets())
        {
            // Only dedicated monster attacks own a monster montage; shared player skills use per-unit overrides instead.
            // 몬스터 전용 공격만 몬스터 몽타주를 가지며 공유 플레이어 스킬은 유닛별 대체를 사용합니다.
            if (!SkillAsset || !SkillAsset->GetPathName().Contains(TEXT("/Skills/Monsters/"))) continue;
            Equipped.Add(FSoftObjectPath(SkillAsset));
            TestNotNull(*FString::Printf(TEXT("%s 전투용 물리 에셋"), *Class->GetName()), Mesh->GetPhysicsAsset());
            FCombatRoundSkill Skill;
            FText Error;
            if (!TestTrue(*FString::Printf(TEXT("%s resolves: %s"), *SkillAsset->GetName(), *Error.ToString()), SkillAsset->ResolveRoundSkill(Skill, Error))) continue;
            if (SkillAsset->GetName().StartsWith(TEXT("DA_MonsterMagic_")))
            {
                TestTrue(SkillAsset->GetName() + TEXT(" 지능 보정"), Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic));
                TestFalse(SkillAsset->GetName() + TEXT(" 힘 중복 보정 방지"), Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee));
            }
            const UAnimMontage* Montage = Unit->ResolveRoundCastMontage(Skill.CastMontage);
            if (Equipped.Num() == 1) BasicAttack = Montage;
            else TestTrue(SkillAsset->GetName() + TEXT(" 전용 시전 동작"), Montage != BasicAttack);
            if (!TestNotNull(*FString::Printf(TEXT("%s has an attack montage"), *SkillAsset->GetName()), Montage)) continue;
            TestEqual(*FString::Printf(TEXT("%s montage %s uses the unit skeleton"), *SkillAsset->GetName(), *Montage->GetName()), static_cast<const USkeleton*>(Montage->GetSkeleton()), Skeleton);
            TestTrue(*FString::Printf(TEXT("%s releases before its montage ends"), *SkillAsset->GetName()), Skill.WindupSeconds < Montage->GetPlayLength());
            for (const FCombatMeleeStrike& Strike : Skill.MeleeStrikes)
            {
                TestTrue(SkillAsset->GetName() + TEXT(" 연타가 동작 안에 끝남"), Skill.WindupSeconds + Strike.DelaySeconds < Montage->GetPlayLength());
            }
            if (!Skill.CastOriginSocket.IsNone())
            {
                TestTrue(SkillAsset->GetName() + TEXT(" 시전 위치의 본 또는 소켓"), Mesh->DoesSocketExist(Skill.CastOriginSocket));
            }
            if (!Skill.CastOriginSocket.IsNone() || (Equipped.Num() > 1 && Skill.Kind == ECombatRoundSkillKind::Projectile))
            {
                const int32 Release = Montage->GetSectionIndex(AUnitBase::SpellReleaseSection);
                if (!TestTrue(SkillAsset->GetName() + TEXT(" 발동 구간 존재"), Release != INDEX_NONE)) continue;
                TestEqual(SkillAsset->GetName() + TEXT(" 발동 구간과 선딜 일치"), Montage->CompositeSections[Release].GetTime(), Skill.WindupSeconds, 0.001f);
                if (Skill.Kind == ECombatRoundSkillKind::Projectile) TestTrue(SkillAsset->GetName() + TEXT(" 투사체 발사 위치"), Mesh->DoesSocketExist(Unit->ProjectileVisualSocket));
            }
        }
        if (Equipped.IsEmpty()) continue;
        const FSoftClassPath Path(Class);
        TestFalse(TEXT("전용 공격이 중복 등록되지 않음"), Checked.Contains(Path));
        Checked.Add(Path);
        const FRunMonsterDefinition* Definition = State.LevelDesign.Catalog.FindByPredicate([&Path](const FRunMonsterDefinition& Entry) { return Entry.UnitClass == Path; });
        if (!TestNotNull(TEXT("전용 몬스터 등록"), Definition)) return false;
        TestTrue(TEXT("실제 전투에서 같은 스킬 사용"), Definition->SkillPaths() == Equipped);
        const FString Name = TEXT("T_MonsterPortrait_") + Definition->MonsterId.ToString();
        const FString Portrait = FString::Printf(TEXT("/Game/User_JeHoon/UI/MonsterPortraits/%s.%s"), *Name, *Name);
        TestNotNull(TEXT("퀘스트 카드의 몬스터 초상화"), LoadObject<UTexture2D>(nullptr, *Portrait));
    }
    for (const FRunMonsterDefinition& Entry : State.LevelDesign.Catalog)
    {
        TestEqual(Entry.DisplayName.ToString() + TEXT("의 전투 후보와 전용 공격 등록 일치"), Checked.Contains(Entry.UnitClass), Entry.Weight > 0.f);
    }
    return true;
}

#endif
