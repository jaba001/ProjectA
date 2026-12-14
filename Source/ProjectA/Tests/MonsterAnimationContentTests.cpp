#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "DataAsset/EncounterDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Unit/EnemyUnit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterAttackMontageSkeletonTest, "ProjectA.Content.Monster.AttackMontageMatchesSkeleton", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterAttackMontageSkeletonTest::RunTest(const FString& Parameters)
{
    // A lost montage reference silently falls back to the Manny ability montage, which plays as a distorted pose on monster skeletons.
    // 몽타주 참조가 끊기면 Manny용 어빌리티 몽타주로 조용히 대체되어 몬스터 골격에서 자세가 깨지므로 골격 일치를 검사합니다.
    const UEncounterDefinitionDataAsset* Encounter = LoadObject<UEncounterDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Encounters/DA_DefaultEncounter.DA_DefaultEncounter"));
    if (!TestNotNull(TEXT("Default encounter loads"), Encounter)) return false;
    int32 Checked = 0;
    for (const TSoftClassPtr<AEnemyUnit>& SoftClass : Encounter->EnemyCatalogClasses)
    {
        const UClass* Class = SoftClass.LoadSynchronous();
        if (!TestNotNull(*FString::Printf(TEXT("Monster class loads: %s"), *SoftClass.ToString()), Class)) continue;
        const AEnemyUnit* Unit = GetDefault<AEnemyUnit>(const_cast<UClass*>(Class));
        const USkeletalMeshComponent* Mesh = Unit->GetMesh();
        const USkeleton* Skeleton = Mesh && Mesh->GetSkeletalMeshAsset() ? Mesh->GetSkeletalMeshAsset()->GetSkeleton() : nullptr;
        if (!TestNotNull(*FString::Printf(TEXT("%s has a skeleton"), *Class->GetName()), Skeleton)) continue;
        for (const USkillDefinitionDataAsset* SkillAsset : Unit->GetEquippedSkillDataAssets())
        {
            // Only dedicated monster attacks own a monster montage; shared player skills use per-unit overrides instead.
            // 몬스터 전용 공격만 몬스터 몽타주를 가지며 공유 플레이어 스킬은 유닛별 대체를 사용합니다.
            if (!SkillAsset || !SkillAsset->GetPathName().Contains(TEXT("/Skills/Monsters/"))) continue;
            FCombatRoundSkill Skill;
            FText Error;
            if (!TestTrue(*FString::Printf(TEXT("%s resolves: %s"), *SkillAsset->GetName(), *Error.ToString()), SkillAsset->ResolveRoundSkill(Skill, Error))) continue;
            const UAnimMontage* Montage = Unit->ResolveRoundCastMontage(Skill.CastMontage);
            if (!TestNotNull(*FString::Printf(TEXT("%s has an attack montage"), *SkillAsset->GetName()), Montage)) continue;
            TestEqual(*FString::Printf(TEXT("%s montage %s uses the unit skeleton"), *SkillAsset->GetName(), *Montage->GetName()), static_cast<const USkeleton*>(Montage->GetSkeleton()), Skeleton);
            TestTrue(*FString::Printf(TEXT("%s releases before its montage ends"), *SkillAsset->GetName()), Skill.WindupSeconds < Montage->GetPlayLength());
            ++Checked;
        }
    }
    TestEqual(TEXT("Every catalog monster attack is checked"), Checked, 12);
    return true;
}

#endif
