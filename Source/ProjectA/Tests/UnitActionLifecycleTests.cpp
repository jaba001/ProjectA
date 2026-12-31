#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/Skeleton.h"
#include "Animation/Notify/AN_SkillRelease.h"
#include "Combat/Library/CombatWeaponTraceLibrary.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DataAsset/CharacterAppearanceCatalog.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Tests/ProjectATestWorld.h"
#include "GAS/Ability/GA_DefaultAttack.h"
#include "GAS/Ability/GA_AreaAttack.h"
#include "GAS/Effect/GE_Damage.h"
#include "Game/Run/RunTypes.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Grid/Combat/CombatGridTile.h"
#include "GroomBindingAsset.h"
#include "GroomComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Profession/ProfessionBase.h"
#include "Profession/WarriorProfession.h"
#include "Profession/MageProfession.h"
#include "Profession/ArcherProfession.h"
#include "Profession/RogueProfession.h"
#include "Unit/EnemyUnit.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "Unit/PlayerUnit.h"
#include "Unit/UnitBase.h"
#include <limits>

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#endif

namespace UnitActionLifecycleTests
{
    struct FScopedWorld
    {
        ProjectATests::FTestWorld World = ProjectATests::CreateWorld(ProjectATests::EWorldAI::Enabled);

        template <typename T>
        T* SpawnUnit(const FVector& Location)
        {
            FActorSpawnParameters Parameters;
            Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            T* Unit = World->SpawnActor<T>(Location, FRotator::ZeroRotator, Parameters);
            Unit->GetAbilitySystemComponent()->InitAbilityActorInfo(Unit, Unit);
            Unit->GetAbilitySystemComponent()->AddAttributeSetSubobject(Unit->GetAttributeSet());
            Unit->GetAttributeSet()->InitMaxHP(100.0f);
            Unit->GetAttributeSet()->InitHP(100.0f);
            Unit->RestoreFullMP();
            return Unit;
        }

        ACombatGridTile* SpawnTile(AUnitBase* Unit)
        {
            FActorSpawnParameters Parameters;
            Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            ACombatGridTile* Tile = World->SpawnActor<ACombatGridTile>(Unit->GetActorLocation(), FRotator::ZeroRotator, Parameters);
            Unit->SetCurrentTile(Tile);
            return Tile;
        }
    };

    USkillDefinitionDataAsset* MakeSkill(UObject* Outer, TSubclassOf<UGameplayAbility> AbilityClass)
    {
        USkillDefinitionDataAsset* Skill = NewObject<USkillDefinitionDataAsset>(Outer);
        Skill->AbilityClass = AbilityClass;
        Skill->MPCost = 1;
        Skill->TargetRule = ESkillTargetRule::EnemyUnit;
        Skill->AreaType = ESkillAreaType::Single;
        return Skill;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnitRetiredActionTest, "ProjectA.Combat.Actions.RetiredExecutionIsInert", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FUnitRetiredActionTest::RunTest(const FString& Parameters)
{
    using namespace UnitActionLifecycleTests;
    FScopedWorld Scope;
    AUnitBase* Unit = Scope.SpawnUnit<AUnitBase>(FVector(0.0f, 0.0f, 100.0f));
    AUnitBase* Target = Scope.SpawnUnit<AUnitBase>(FVector(500.0f, 0.0f, 100.0f));
    Target->SetTeam(ETeam::Enemy);
    Scope.SpawnTile(Unit);
    Scope.SpawnTile(Target);
    const int32 MP = Unit->GetCurrentMP();
    TestFalse(TEXT("Default legacy ability rejects activation"), GetDefault<UGA_DefaultAttack>()->CanActivateAbility(FGameplayAbilitySpecHandle(), nullptr));
    TestFalse(TEXT("Area legacy ability rejects activation"), GetDefault<UGA_AreaAttack>()->CanActivateAbility(FGameplayAbilitySpecHandle(), nullptr));

    // Prove the event observer works before verifying that cosmetic montage notifies cannot release attacks.
    // 표현용 몽타주 알림이 공격을 발동하지 못하는지 검사하기 전에 이벤트 관찰자가 동작하는지 확인합니다.
    const FGameplayTag ReleaseTag = FGameplayTag::RequestGameplayTag(FName(TEXT("Event.Attack.Release")));
    UAbilitySystemComponent* AbilitySystem = Unit->GetAbilitySystemComponent();
    int32 ReleaseEvents = 0;
    const FDelegateHandle ReleaseHandle = AbilitySystem->GenericGameplayEventCallbacks.FindOrAdd(ReleaseTag).AddLambda([&ReleaseEvents](const FGameplayEventData*) { ++ReleaseEvents; });
    FGameplayEventData ReleasePayload;
    ReleasePayload.Instigator = Unit;
    ReleasePayload.EventTag = ReleaseTag;
    UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(Unit, ReleaseTag, ReleasePayload);
    TestEqual(TEXT("The fixture observes a directly delivered release event"), ReleaseEvents, 1);
    ReleaseEvents = 0;
    UAN_SkillRelease* ReleaseNotify = NewObject<UAN_SkillRelease>(Unit);
    ReleaseNotify->Notify(Unit->GetMesh(), nullptr, FAnimNotifyEventReference());
    ReleaseNotify->Notify(Unit->GetMesh(), nullptr, FAnimNotifyEventReference());
    TestEqual(TEXT("Repeated legacy montage notifies emit no release events for round units"), ReleaseEvents, 0);
    TestEqual(TEXT("Legacy montage notifies preserve source HP"), Unit->GetAttributeSet()->GetHP(), 100.0f);
    TestEqual(TEXT("Legacy montage notifies preserve target HP"), Target->GetAttributeSet()->GetHP(), 100.0f);
    TestEqual(TEXT("Legacy montage notifies preserve MP"), Unit->GetCurrentMP(), MP);
    AbilitySystem->GenericGameplayEventCallbacks.FindChecked(ReleaseTag).Remove(ReleaseHandle);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundSkillMigrationTest, "ProjectA.Combat.Content.RoundSkillMigrationValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundSkillMigrationTest::RunTest(const FString& Parameters)
{
    using namespace UnitActionLifecycleTests;
    USkillDefinitionDataAsset* Skill = MakeSkill(GetTransientPackage(), UGA_DefaultAttack::StaticClass());
    FCombatRoundSkill Resolved;
    FText Error;
    TestTrue(TEXT("Supported old single enemy attack resolves"), Skill->ResolveRoundSkill(Resolved, Error));
    TestEqual(TEXT("Migration reads authored CDO damage"), Resolved.Power, GetDefault<UGA_DefaultAttack>()->GetAuthoredDamageAmount());
    TestNull(TEXT("Migration keeps an unauthored montage optional"), Resolved.CastMontage.Get());

    // Inspect saved ability defaults while changing only transient skill definitions.
    // 저장된 어빌리티 기본값을 읽으며 임시 스킬 정의만 변경합니다.
    const TPair<const TCHAR*, const TCHAR*> AuthoredMontages[] = {{TEXT("BPDA_DefaulatAttack"), TEXT("MM_Attack_01_Montage")}, {TEXT("BPDA_Strike"), TEXT("MM_Attack_01_Montage")}};
    for (const TPair<const TCHAR*, const TCHAR*>& Authored : AuthoredMontages)
    {
        const FString AssetPath = FString::Printf(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/%s.%s"), Authored.Key, Authored.Key);
        const USkillDefinitionDataAsset* AuthoredSkill = LoadObject<USkillDefinitionDataAsset>(nullptr, *AssetPath);
        if (!TestNotNull(TEXT("The authored skill data asset exists"), AuthoredSkill)) return false;
        const UGA_AttackBase* AuthoredAttack = AuthoredSkill->AbilityClass ? Cast<UGA_AttackBase>(AuthoredSkill->AbilityClass->GetDefaultObject()) : nullptr;
        if (!TestNotNull(TEXT("The authored skill retains its legacy attack metadata"), AuthoredAttack)) return false;
        const FString MontagePath = FString::Printf(TEXT("/Game/User_JeHoon/Blueprint/Unit/Animation/Montage/%s.%s"), Authored.Value, Authored.Value);
        UAnimMontage* AuthoredMontage = LoadObject<UAnimMontage>(nullptr, *MontagePath);
        if (!TestNotNull(TEXT("The authored attack montage exists"), AuthoredMontage)) return false;
        TestEqual(TEXT("Saved attack defaults reference the expected montage"), AuthoredAttack->GetAuthoredAttackMontage(), AuthoredMontage);
        if (!TestTrue(TEXT("The authored skill resolves without activating its ability"), AuthoredSkill->ResolveRoundSkill(Resolved, Error))) return false;
        TestEqual(TEXT("Migration retains the authored attack montage"), Resolved.CastMontage.Get(), AuthoredSkill->bUseRoundDefinition && AuthoredSkill->RoundDefinition.CastMontage ? AuthoredSkill->RoundDefinition.CastMontage.Get() : AuthoredMontage);
        // The weapon strike swings its weapon; only the unarmed attack keeps the punch.
        // 무기 타격은 무기를 휘두르며 주먹 동작은 비무장 공격만 사용합니다.
        if (FCString::Strcmp(Authored.Key, TEXT("BPDA_Strike")) == 0) TestNotEqual(TEXT("The weapon strike does not play the unarmed punch"), Resolved.CastMontage.Get(), AuthoredMontage);
        USkillDefinitionDataAsset* PresentationSkill = MakeSkill(GetTransientPackage(), AuthoredSkill->AbilityClass);
        PresentationSkill->bUseRoundDefinition = true;
        TestTrue(TEXT("An explicit profile can reuse the legacy montage"), PresentationSkill->ResolveRoundSkill(Resolved, Error));
        TestEqual(TEXT("An empty explicit montage falls back to the authored attack"), Resolved.CastMontage.Get(), AuthoredMontage);
        UAnimMontage* OverrideMontage = NewObject<UAnimMontage>(PresentationSkill);
        PresentationSkill->RoundDefinition.CastMontage = OverrideMontage;
        TestTrue(TEXT("An explicit montage override resolves"), PresentationSkill->ResolveRoundSkill(Resolved, Error));
        TestEqual(TEXT("The explicit montage takes precedence over the legacy montage"), Resolved.CastMontage.Get(), OverrideMontage);
        PresentationSkill->AbilityClass = nullptr;
        TestTrue(TEXT("An explicit montage needs no ability class"), PresentationSkill->ResolveRoundSkill(Resolved, Error));
        TestEqual(TEXT("The explicit montage remains active without a legacy class"), Resolved.CastMontage.Get(), OverrideMontage);
        PresentationSkill->RoundDefinition.CastMontage = nullptr;
        TestTrue(TEXT("A fully authored profile needs no montage"), PresentationSkill->ResolveRoundSkill(Resolved, Error));
        TestNull(TEXT("An omitted optional montage remains empty"), Resolved.CastMontage.Get());
        PresentationSkill->AbilityClass = UGameplayAbility::StaticClass();
        TestTrue(TEXT("An unrelated legacy ability does not invalidate an explicit profile"), PresentationSkill->ResolveRoundSkill(Resolved, Error));
        TestNull(TEXT("An unrelated legacy ability provides no attack montage"), Resolved.CastMontage.Get());
    }
    Skill->AreaType = ESkillAreaType::TargetAndSides;
    Skill->bMoveToTarget = true;
    TestTrue(TEXT("Target and adjacent sides migrate as an approaching melee attack"), Skill->ResolveRoundSkill(Resolved, Error));
    TestTrue(TEXT("Migration retains the side pattern and melee approach"), Resolved.Kind == ECombatRoundSkillKind::Melee && Resolved.MeleeArea == ESkillAreaType::TargetAndSides && Resolved.Approach == ECombatRoundApproach::Unit);
    Skill->bMoveToTarget = false;
    TestFalse(TEXT("A stationary legacy side attack requires an explicit profile"), Skill->ResolveRoundSkill(Resolved, Error));
    Skill->AreaType = ESkillAreaType::AroundSelf;
    TestFalse(TEXT("Legacy self-centered area requires explicit semantics"), Skill->ResolveRoundSkill(Resolved, Error));
    Skill->AreaType = ESkillAreaType::AroundTarget;
    TestTrue(TEXT("Legacy enemy unit areas remain supported"), Skill->ResolveRoundSkill(Resolved, Error));
    TestEqual(TEXT("기본 범위 반경은 150cm"), Resolved.HitRange, 150.f);
    Skill->TargetRule = ESkillTargetRule::EnemyLocation;
    Skill->AreaRadiusCm = 400.f;
    TestTrue(TEXT("적 위치를 대상으로 한 범위 공격은 별도 설정 없이 해석됨"), Skill->ResolveRoundSkill(Resolved, Error));
    TestEqual(TEXT("적 위치를 겨냥한 범위 공격은 지면 충돌 판정 사용"), Resolved.Kind, ECombatRoundSkillKind::GroundAttack);
    TestEqual(TEXT("제자리 지면 공격은 접근하지 않음"), Resolved.Approach, ECombatRoundApproach::None);
    TestEqual(TEXT("지면 공격은 선택한 위치를 유지함"), Resolved.TargetLoss, ECombatRoundTargetLoss::KeepLocation);
    TestEqual(TEXT("지면 공격은 cm로 작성한 반경을 유지함"), Resolved.HitRange, 400.f);
    Skill->AreaRadiusCm = 137.5f;
    TestTrue(TEXT("소수점 이하 반경을 지원함"), Skill->ResolveRoundSkill(Resolved, Error));
    TestEqual(TEXT("반경을 반올림하지 않고 유지함"), Resolved.HitRange, 137.5f);
    Skill->AreaRadiusCm = -1.f;
    TestFalse(TEXT("A negative physical radius is invalid"), Skill->ResolveRoundSkill(Resolved, Error));
    Skill->AreaRadiusCm = 0.f;
    TestFalse(TEXT("반경 0은 허용하지 않음"), Skill->ResolveRoundSkill(Resolved, Error));
    Skill->AreaRadiusCm = 400.f;
    Skill->bMoveToTarget = true;
    TestTrue(TEXT("접근이 필요한 지면 공격을 해석함"), Skill->ResolveRoundSkill(Resolved, Error));
    TestEqual(TEXT("접근형 지면 공격은 고정된 위치로 이동함"), Resolved.Approach, ECombatRoundApproach::Location);
    Skill->bMoveToTarget = false;
    Skill->MPCost = 0;
    TestTrue(TEXT("지면 공격은 MP 비용 0을 허용함"), Skill->ResolveRoundSkill(Resolved, Error));
    Skill->MPCost = 101;
    TestFalse(TEXT("지면 공격은 MP 비용 100 초과를 거절함"), Skill->ResolveRoundSkill(Resolved, Error));
    Skill->MPCost = 1;
    for (ESkillAreaType Area : {ESkillAreaType::Single, ESkillAreaType::AllEnemies, ESkillAreaType::AroundSelf})
    {
        Skill->AreaType = Area;
        TestFalse(TEXT("적 위치와 다른 범위 유형을 조합하려면 추가 설정이 필요함"), Skill->ResolveRoundSkill(Resolved, Error));
        TestTrue(TEXT("지원하지 않는 적 위치 조합은 RoundDefinition 설정을 안내함"), Error.ToString().Contains(TEXT("RoundDefinition")));
    }
    Skill->AreaType = ESkillAreaType::AroundTarget;
    for (ESkillTargetRule Target : {ESkillTargetRule::AllyLocation, ESkillTargetRule::AnyLocation})
    {
        Skill->TargetRule = Target;
        TestFalse(TEXT("다른 위치 대상 규칙에는 추가 설정이 필요함"), Skill->ResolveRoundSkill(Resolved, Error));
    }
    Skill->bUseRoundDefinition = true;
    Skill->AbilityClass = nullptr;
    TestTrue(TEXT("Explicit round definitions do not require an ability class"), Skill->ResolveRoundSkill(Resolved, Error));
    TestFalse(TEXT("Resolved explicit definition has a stable identifier"), Resolved.SkillId.IsNone());
    Skill->RoundDefinition.Kind = ECombatRoundSkillKind::Wait;
    Skill->RoundDefinition.Approach = ECombatRoundApproach::Location;
    TestFalse(TEXT("대기 행동은 지점으로 이동할 수 없음"), Skill->ResolveRoundSkill(Resolved, Error));
    Skill->RoundDefinition.Kind = ECombatRoundSkillKind::GroundAttack;
    Skill->RoundDefinition.Approach = ECombatRoundApproach::Unit;
    TestFalse(TEXT("Ground attack cannot silently track a unit"), Skill->ResolveRoundSkill(Resolved, Error));
    Skill->RoundDefinition = FCombatRoundSkill();
    Skill->RoundDefinition.Power = std::numeric_limits<float>::quiet_NaN();
    TestFalse(TEXT("Nonfinite damage is rejected before simulation"), Skill->ResolveRoundSkill(Resolved, Error));
    TestFalse(TEXT("Invalid definition reports the asset error"), Error.IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRoundRetargetPolicyTest, "ProjectA.Combat.Content.UnitTargetRetargetPolicy", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatRoundRetargetPolicyTest::RunTest(const FString& Parameters)
{
    using namespace UnitActionLifecycleTests;
    USkillDefinitionDataAsset* Skill = MakeSkill(GetTransientPackage(), UGA_DefaultAttack::StaticClass());
    FCombatRoundSkill Resolved;
    FText Error;
    for (bool bApproaching : {false, true})
    {
        Skill->bMoveToTarget = bApproaching;
        if (!TestTrue(TEXT("A legacy unit-targeted attack resolves"), Skill->ResolveRoundSkill(Resolved, Error))) return false;
        TestEqual(TEXT("Both legacy melee and projectile attacks use nearest-enemy fallback before release"), Resolved.TargetLoss, ECombatRoundTargetLoss::NearestEnemy);
    }
    Skill->bUseRoundDefinition = true;
    Skill->AbilityClass = nullptr;
    for (ECombatRoundSkillKind Kind : {ECombatRoundSkillKind::Melee, ECombatRoundSkillKind::Projectile, ECombatRoundSkillKind::GroundAttack, ECombatRoundSkillKind::Wait})
    {
        for (ECombatRoundTargetLoss Policy : {ECombatRoundTargetLoss::Cancel, ECombatRoundTargetLoss::KeepLocation, ECombatRoundTargetLoss::NearestEnemy})
        {
            Skill->RoundDefinition = FCombatRoundSkill();
            Skill->RoundDefinition.Kind = Kind;
            Skill->RoundDefinition.Approach = Kind == ECombatRoundSkillKind::Melee ? ECombatRoundApproach::Unit : ECombatRoundApproach::None;
            Skill->RoundDefinition.TargetLoss = Policy;
            if (!TestTrue(TEXT("A valid explicit target-loss profile resolves"), Skill->ResolveRoundSkill(Resolved, Error))) return false;
            const ECombatRoundTargetLoss Expected = Kind == ECombatRoundSkillKind::Melee || Kind == ECombatRoundSkillKind::Projectile ? ECombatRoundTargetLoss::NearestEnemy : Policy;
            TestEqual(TEXT("Unit attacks retarget while ground and wait policies remain authored"), Resolved.TargetLoss, Expected);
            TestEqual(TEXT("Resolving does not mutate the saved target-loss field"), Skill->RoundDefinition.TargetLoss, Policy);
        }
    }
    Skill->RoundDefinition = FCombatRoundSkill();
    Skill->RoundDefinition.TargetLoss = static_cast<ECombatRoundTargetLoss>(255);
    TestFalse(TEXT("An invalid serialized target-loss enum is rejected before normalization"), Skill->ResolveRoundSkill(Resolved, Error));
    TestFalse(TEXT("Invalid target-loss data reports the asset error"), Error.IsEmpty());

    for (const TCHAR* AssetName : {TEXT("BPDA_DefaulatAttack"), TEXT("BPDA_Strike")})
    {
        const FString AssetPath = FString::Printf(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/%s.%s"), AssetName, AssetName);
        const USkillDefinitionDataAsset* Authored = LoadObject<USkillDefinitionDataAsset>(nullptr, *AssetPath);
        if (!TestNotNull(AssetPath + TEXT(" exists"), Authored)) return false;
        const ECombatRoundTargetLoss SavedPolicy = Authored->RoundDefinition.TargetLoss;
        if (!TestTrue(AssetPath + TEXT(" resolves"), Authored->ResolveRoundSkill(Resolved, Error))) return false;
        TestEqual(AssetPath + TEXT(" remains a unit-targeted melee attack"), Resolved.Kind, ECombatRoundSkillKind::Melee);
        TestEqual(AssetPath + TEXT(" adopts the common retarget policy"), Resolved.TargetLoss, ECombatRoundTargetLoss::NearestEnemy);
        TestEqual(AssetPath + TEXT(" keeps its authored profile unchanged"), Authored->RoundDefinition.TargetLoss, SavedPolicy);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProfessionLoadoutTest, "ProjectA.Party.ProfessionLoadout", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProfessionLoadoutTest::RunTest(const FString& Parameters)
{
    using namespace UnitActionLifecycleTests;
    UPartyDefinitionDataAsset* Catalog = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    if (!TestNotNull(TEXT("Shared party catalog exists"), Catalog))
    {
        return false;
    }
    const TArray<FName> ExpectedIds = {TEXT("Warrior"), TEXT("Mage"), TEXT("Archer"), TEXT("Rogue")};
    const TArray<TSubclassOf<UProfessionBase>> ExpectedClasses = {UWarriorProfession::StaticClass(), UMageProfession::StaticClass(), UArcherProfession::StaticClass(), URogueProfession::StaticClass()};
    const TArray<TSubclassOf<UProfessionBase>> PlayableClasses = UProfessionBase::GetPlayableClasses();
    if (!TestTrue(TEXT("The playable catalog contains exactly the four ordered native professions"), PlayableClasses == ExpectedClasses && UProfessionBase::GetPlayableIds() == ExpectedIds && Catalog->Professions.Num() == 4)) return false;
    FScopedWorld Scope;
    const float Speeds[] = {5.f, 5.f, 7.f, 10.f};
    for (int32 Index = 0; Index < ExpectedIds.Num(); ++Index)
    {
        const FName Id = ExpectedIds[Index];
        const UProfessionBase* Profession = UProfessionBase::FindProfession(Id);
        if (!TestNotNull(TEXT("Each profession ID resolves a class default definition"), Profession)) return false;
        TestTrue(TEXT("Each profession is a concrete native UObject child instead of a combat actor"), Profession->GetClass() == ExpectedClasses[Index].Get() && Profession->GetClass()->HasAnyClassFlags(CLASS_Native) && !Profession->GetClass()->HasAnyClassFlags(CLASS_Abstract) && !Profession->GetClass()->IsChildOf(AActor::StaticClass()));
        TestTrue(TEXT("Every profession retains HP 100 and its authored agility"), Profession->MaxHP == 100.0f && Profession->Speed == Speeds[Index]);
        FProfessionDefinition Definition;
        if (!TestTrue(TEXT("Profession resolves combat defaults"), Catalog->ResolveProfession(Id, Definition)))
        {
            return false;
        }
        TestFalse(TEXT("Profession has a readable name"), Definition.DisplayName.IsEmpty());
        TestFalse(TEXT("Profession has a description"), Definition.Description.IsEmpty());
        TestTrue(TEXT("The authored catalog uses the matching native profession child"), Definition.ProfessionClass == ExpectedClasses[Index]);
        TestTrue(TEXT("Resolved starting HP and speed match the profession class"), Definition.MaxHP == Profession->MaxHP && Definition.Speed == Profession->Speed);
        const FString Details = Catalog->GetProfessionDetails(Id).ToString();
        TestTrue(TEXT("직업 정보에 시작 HP와 MP를 표시한다"), Details.Contains(FString::Printf(TEXT("HP 100 · MP %d"), Definition.MaxMP)));
        TestTrue(TEXT("직업 정보에 시작 민첩을 표시한다"), Details.Contains(FString::Printf(TEXT("민첩 %.0f"), Speeds[Index])));
        APlayerUnit* Unit = Scope.SpawnUnit<APlayerUnit>(FVector::ZeroVector);
        if (!TestTrue(TEXT("Spawn configuration accepts the resolved profession"), Unit->ConfigureProfession(Definition.MaxHP, Definition.MaxMP, Definition.StartingSkills, Definition.Speed))) return false;
        TestEqual(TEXT("Spawn HP equals preview"), Unit->GetAttributeSet()->GetHP(), Definition.MaxHP);
        TestEqual(TEXT("Spawn speed equals preview"), Unit->GetAttributeSet()->GetSpeed(), Definition.Speed);
        TestEqual(TEXT("Spawn MP equals preview"), Unit->GetMaxMP(), Definition.MaxMP);
        for (USkillDefinitionDataAsset* Skill : Definition.StartingSkills)
        {
            TestTrue(TEXT("Every displayed skill remains equipped as round data"), Unit->GetEquippedSkillDataAssets().Contains(Skill));
            FCombatRoundSkill RoundSkill;
            FText Error;
            TestTrue(TEXT("Every displayed skill has a valid round definition"), Skill->ResolveRoundSkill(RoundSkill, Error));
        }
    }
    UPartyDefinitionDataAsset* Custom = DuplicateObject<UPartyDefinitionDataAsset>(Catalog, GetTransientPackage());
    FProfessionDefinition& Override = Custom->Professions.FindChecked(TEXT("Mage"));
    FProfessionDefinition Base;
    Catalog->ResolveProfession(TEXT("Mage"), Base);
    AEnemyUnit* Enemy = Scope.SpawnUnit<AEnemyUnit>(FVector::ZeroVector);
    TestTrue(TEXT("The native enemy keeps its HP 150 default and starts without MP"), Enemy->GetInitialMaxHP() == 150.0f && Enemy->GetMaxMP() == 0);
    TestEqual(TEXT("The native enemy starts with speed five"), Enemy->GetAttributeSet()->GetSpeed(), 5.0f);
    TestEqual(TEXT("Native enemy combat speed uses its GAS speed directly"), Enemy->GetCombatSpeed(), 5.0f);
    if (!TestTrue(TEXT("Snapshot configuration replaces the native enemy defaults"), Enemy->ConfigureProfession(150.0f, 2, Base.StartingSkills, 17.0f))) return false;
    TestEqual(TEXT("Snapshot enemy preserves the supplied GAS speed"), Enemy->GetAttributeSet()->GetSpeed(), 17.0f);
    TestEqual(TEXT("Snapshot enemy combat speed uses its supplied value directly"), Enemy->GetCombatSpeed(), 17.0f);
    Override.bUseUnitClassDefaults = false;
    Override.StartingSkills = Base.StartingSkills;
    Override.MaxHP = 137.0f;
    Override.Speed = 0.0f;
    FProfessionDefinition Resolved;
    if (!TestTrue(TEXT("Explicit profession tuning resolves including zero speed"), Custom->ResolveProfession(TEXT("Mage"), Resolved))) return false;
    APlayerUnit* Tuned = Scope.SpawnUnit<APlayerUnit>(FVector::ZeroVector);
    TestTrue(TEXT("Spawn accepts explicit profession tuning"), Tuned->ConfigureProfession(Resolved.MaxHP, Resolved.MaxMP, Resolved.StartingSkills, Resolved.Speed));
    TestEqual(TEXT("Override applies HP"), Tuned->GetAttributeSet()->GetHP(), 137.0f);
    TestEqual(TEXT("MP follows the resolved Intelligence"), Tuned->GetMaxMP(), Resolved.MaxMP);
    TestEqual(TEXT("Explicit zero speed reaches GAS"), Tuned->GetAttributeSet()->GetSpeed(), 0.0f);
    TestTrue(TEXT("Override also changes preview HP and speed"), Custom->GetProfessionDetails(TEXT("Mage")).ToString().Contains(TEXT("민첩 0")));
    for (float InvalidValue : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -1.0f, 1000001.0f})
    {
        TestFalse(TEXT("Invalid runtime speed rejects the entire new loadout"), Tuned->ConfigureProfession(999.0f, 1, Resolved.StartingSkills, InvalidValue));
        TestTrue(TEXT("Rejected configuration preserves HP MP skills and speed"), Tuned->GetAttributeSet()->GetHP() == 137.0f && Tuned->GetMaxMP() == Resolved.MaxMP && Tuned->GetEquippedSkillDataAssets() == Resolved.StartingSkills && Tuned->GetAttributeSet()->GetSpeed() == 0.0f);
    }
    const TObjectPtr<USkillDefinitionDataAsset> DuplicateSkill = Override.StartingSkills[0];
    Override.StartingSkills.Add(DuplicateSkill);
    TestFalse(TEXT("Duplicate skill asset is rejected"), Custom->ResolveProfession(TEXT("Mage"), Resolved));
    Override.StartingSkills.Pop();
    Override.MaxHP = -1.0f;
    TestFalse(TEXT("Invalid tuning is rejected"), Custom->ResolveProfession(TEXT("Mage"), Resolved));
    for (FName PreviousId : {FName(TEXT("Hunter")), FName(TEXT("StableHand"))})
    {
        TestNull(TEXT("Previous test IDs are not in the playable profession hierarchy"), UProfessionBase::FindProfession(PreviousId));
        TestFalse(TEXT("Previous test professions do not silently use the combat fallback"), Custom->ResolveProfession(PreviousId, Resolved));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunStartingSkillLoadoutTest, "ProjectA.Party.RunStartingSkillLoadout", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunStartingSkillLoadoutTest::RunTest(const FString& Parameters)
{
    UPartyDefinitionDataAsset* Catalog = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    USkillDefinitionDataAsset* Unarmed = LoadObject<USkillDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_DefaulatAttack.BPDA_DefaulatAttack"));
    USkillDefinitionDataAsset* Purchased = LoadObject<USkillDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_Strike.BPDA_Strike"));
    if (!TestTrue(TEXT("Authored catalog, unarmed skill and purchasable skill exist"), Catalog && Unarmed && Purchased)) return false;
    FText Error;
    for (FName ClassId : UProfessionBase::GetPlayableIds())
    {
        TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
        if (!TestTrue(TEXT("Every new profession resolves the same unarmed-only loadout"), Catalog->ResolveStartingSkills(ClassId, Skills, Error) && Skills == TArray<TObjectPtr<USkillDefinitionDataAsset>>{Unarmed})) return false;
        TestFalse(TEXT("New-character preview excludes the purchasable sword skill"), Catalog->GetProfessionDetails(ClassId).ToString().Contains(Purchased->SkillName.ToString()));
        FRunPartyMember Member;
        Member.ClassId = ClassId;
        FProfessionDefinition Legacy;
        if (!TestTrue(TEXT("An older member preserves historical profession skills"), Catalog->ResolveProfession(ClassId, Legacy, Error) && Catalog->ResolveMemberSkills(Member, Skills, Error) && Skills == Legacy.StartingSkills)) return false;
        Member.bHasSkillLoadout = true;
        Member.Skills = {FSoftObjectPath(Unarmed), FSoftObjectPath(Purchased)};
        TestTrue(TEXT("An explicit saved loadout preserves bought skills and order"), Catalog->ResolveMemberSkills(Member, Skills, Error) && Skills == TArray<TObjectPtr<USkillDefinitionDataAsset>>{Unarmed, Purchased});
        Member.Skills.Add(FSoftObjectPath(Unarmed));
        TestFalse(TEXT("Duplicate saved skills are rejected atomically"), Catalog->ResolveMemberSkills(Member, Skills, Error));
        TestTrue(TEXT("Rejected skills do not expose a partial loadout"), Skills.IsEmpty());
        Member.Skills = {FSoftObjectPath()};
        TestFalse(TEXT("A missing saved skill is not replaced by a free starting skill"), Catalog->ResolveMemberSkills(Member, Skills, Error));
        Member.Skills.Reset();
        TestFalse(TEXT("An explicitly empty saved loadout is rejected"), Catalog->ResolveMemberSkills(Member, Skills, Error));
        Member.Skills = {FSoftObjectPath(Unarmed)};
        Member.bHasSkillLoadout = false;
        TestFalse(TEXT("Legacy data cannot carry an unmarked explicit skill list"), Catalog->ResolveMemberSkills(Member, Skills, Error));
    }
    TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
    TestTrue(TEXT("Pure Run initialization can resolve unarmed without a combat class catalog"), GetDefault<UPartyDefinitionDataAsset>()->ResolveStartingSkills(TEXT("Warrior"), Skills, Error) && Skills == TArray<TObjectPtr<USkillDefinitionDataAsset>>{Unarmed});
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHumanLoadoutTest, "ProjectA.Party.HumanLoadout", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHumanLoadoutTest::RunTest(const FString& Parameters)
{
    const UPartyDefinitionDataAsset* Party = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    if (!TestNotNull(TEXT("파티 정의"), Party)) return false;
    UnitActionLifecycleTests::FScopedWorld Scope;
    FText Error;
    for (FName ClassId : UProfessionBase::GetPlayableIds())
    {
        FProfessionDefinition Profession;
        if (!Party->ResolveProfession(ClassId, Profession, Error)) return false;
        UCharacterAppearanceCatalog* Catalog = Profession.AppearanceCatalog;
        if (!TestNotNull(TEXT("직업별 외형 카탈로그"), Catalog)) return false;
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        APlayerUnit* Unit = Scope.World->SpawnActor<APlayerUnit>(Profession.CombatClass, FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
        if (!Unit || !Unit->CharacterAppearance
            || !Unit->CharacterEquipment) return false;
        for (const FCharacterAppearanceBodyVariant& Body : Catalog->BodyVariants)
        {
            FCharacterAppearanceSelection Selection;
            Selection.BodyId = Body.BodyId;
            Selection.SkinToneId = TEXT("Tan");
            Selection.HairColorId = TEXT("Copper");
            TestEqual(TEXT("남녀 각 여섯 가지 얼굴"), Body.Faces.Num(), 6);
            TArray<FRunEquipmentVisual> Outfit;
            if (!TestTrue(TEXT("전투 캐릭터의 체형에 맞는 시작 의상"), RunEquipmentRules::BuildStartingOutfitVisuals(ClassId, Body.BodyId, Outfit, Error))) return false;
            for (const FCharacterFaceStyle& Face : Body.Faces)
            {
                TestTrue(TEXT("도시 군중 팩의 얼굴 원본을 사용한다"), Face.Face.Mesh.ToString().StartsWith(TEXT("/Game/CitySampleCrowd/Character/")));
                Selection.FaceId = Face.Id;
                Selection.HairId = TEXT("UnknownHair");
                TestFalse(TEXT("얼굴과 맞지 않는 헤어 거부"), Catalog->ValidateSelection(Selection, Error));
                if (!TestFalse(TEXT("얼굴별 헤어 목록"), Face.HairStyles.IsEmpty())) return false;
                const auto VisibleCount = [Unit](const FSoftObjectPath& Asset, const FCharacterStyleMesh* Style = nullptr)
                {
                    int32 Count = 0;
                    for (const USkeletalMeshComponent* Part : TInlineComponentArray<USkeletalMeshComponent*>(Unit))
                    {
                        if (!Part->IsVisible() || Part->LeaderPoseComponent.Get() != Unit->GetMesh()
                            || FSoftObjectPath(Part->GetSkeletalMeshAsset()) != Asset) continue;
                        if (Style && !Style->HeadFit.Equals(FTransform::Identity)
                            && !Part->GetRefPoseOverride()) continue;
                        ++Count;
                    }
                    return Count;
                };
                if (!TestTrue(TEXT("시작 의상 착용"), Unit->CharacterEquipment->SetEquipment(true, Outfit))) return false;
                if (ClassId == TEXT("Rogue"))
                {
                    const USkeletalMeshComponent* Shirt = nullptr;
                    for (const USkeletalMeshComponent* Part : TInlineComponentArray<USkeletalMeshComponent*>(Unit))
                    {
                        if (Part->GetSkeletalMeshAsset() && Part->GetSkeletalMeshAsset()->GetFName() == TEXT("S_shirt")) Shirt = Part;
                    }
                    if (!TestNotNull(TEXT("어쌔신 상의를 착용한다"), Shirt)) return false;
                    const int32 Chest = Shirt->GetBoneIndex(TEXT("spine_03"));
                    TestTrue(TEXT("어쌔신 상의의 가슴이 플레이어의 위쪽 척추를 따라간다"), Shirt->GetLeaderBoneMap().IsValidIndex(Chest)
                        && Shirt->GetLeaderBoneMap()[Chest] == Unit->GetMesh()->GetBoneIndex(TEXT("spine_05")));
                }
                for (const auto& Alias : Face.HairAliases)
                {
                    Selection.HairId = Alias.Key;
                    TestTrue(TEXT("저장된 머리를 같은 얼굴의 기본 파츠로 변환한다"), Catalog->ValidateSelection(Selection, Error)
                        && Face.ResolveHair(Alias.Key) == Face.ResolveHair(Alias.Value));
                }
                for (const FCharacterHairStyle& Hair : Face.HairStyles)
                {
                    for (const FCharacterStyleMesh& Part : Hair.Parts)
                    {
                        TestEqual(TEXT("머리와 수염은 얼굴과 같은 원본 캐릭터"), FPaths::GetPath(Part.Mesh.ToString()), FPaths::GetPath(Face.Face.Mesh.ToString()));
                        TestTrue(TEXT("얼굴과 같은 기준으로 보정한다"), Part.HeadFit.Equals(Face.Face.HeadFit));
                    }
                    Selection.HairId = Hair.Id;
                    if (!TestTrue(TEXT("전투 캐릭터에 선택한 얼굴과 머리 적용"), Unit->CharacterAppearance->SetAppearance(Catalog, Selection))) return false;
                    TestEqual(TEXT("보정된 얼굴 한 개만 몸체 포즈를 따라감"), VisibleCount(Face.Face.Mesh.ToSoftObjectPath(), &Face.Face), 1);
                    for (const FCharacterStyleMesh& Part : Hair.Parts) TestEqual(TEXT("선택한 머리와 수염이 몸체 포즈를 따라감"), VisibleCount(Part.Mesh.ToSoftObjectPath(), &Part), 1);
                    const TInlineComponentArray<UGroomComponent*> Grooms(Unit);
                    TestEqual(TEXT("외형 변경 시 이전 머리와 수염을 남기지 않는다"), Grooms.Num(), Hair.Grooms.Num());
                    for (const FCharacterGroomPart& Part : Hair.Grooms)
                    {
                        TestTrue(TEXT("선택한 얼굴에 맞는 머리·수염 바인딩"), Grooms.ContainsByPredicate([&Part, &Face](const UGroomComponent* Groom)
                        {
                            const auto* Parent = Cast<USkeletalMeshComponent>(Groom->GetAttachParent());
                            return Parent && Parent->GetSkeletalMeshAsset() == Face.Face.Mesh.Get()
                                && Groom->IsVisible() && Groom->BindingAsset
                                && Groom->BindingAsset.Get() == Part.Binding.Get();
                        }));
                    }
                }
                const USkeletalMesh* Head = Face.Face.Mesh.Get();
                if (!TestNotNull(TEXT("선택한 얼굴 메시"), Head)) return false;
#if WITH_EDITOR
                // The crowd's imported bounds are shared across faces. Measure the rendered vertices relative to the leader's head.
                // 군중 팩의 얼굴들은 같은 임포트 경계를 쓰므로 실제 정점을 리더의 머리 본 기준으로 측정합니다.
                const FReferenceSkeleton& Bones = Head->GetRefSkeleton();
                const FVector Pivot = Bones.GetBoneAbsoluteTransform(Bones.FindBoneIndex(TEXT("head"))).GetTranslation();
                const FReferenceSkeleton& LeaderBones = Unit->GetMesh()->GetSkeletalMeshAsset()->GetRefSkeleton();
                const double Height = LeaderBones.GetBoneAbsoluteTransform(LeaderBones.FindBoneIndex(TEXT("head"))).GetTranslation().Z;
                double FittedHeight = 0.0;
                for (const FSkelMeshSection& Section : Head->GetImportedModel()->LODModels[0].Sections)
                {
                    for (const FSoftSkinVertex& Vertex : Section.SoftVertices)
                    {
                        FittedHeight = FMath::Max(FittedHeight, Height + Face.Face.HeadFit.TransformPosition(FVector(Vertex.Position) - Pivot).Z);
                    }
                }
                const double BodyHeight = Unit->GetMesh()->GetSkeletalMeshAsset()->GetImportedBounds().GetBox().Max.Z;
                TestEqual(*FString::Printf(TEXT("%s 정수리와 체형 기준 높이 차이 2cm 이내"), *Face.Id.ToString()), FittedHeight, BodyHeight, 2.0);
#endif
                const FCharacterStyleColor* Tone = Catalog->FindSkinTone(Selection.SkinToneId);
                if (!Tone || !Tone->ScalarParameters.Contains(TEXT("AtlasSelector"))) return false;
                for (const USkeletalMeshComponent* Mesh : TInlineComponentArray<USkeletalMeshComponent*>(Unit))
                {
                    const bool bHands = Outfit.ContainsByPredicate([Mesh](const FRunEquipmentVisual& Part) { return Part.bUseSkinTone && Part.Asset.ResolveObject() == Mesh->GetSkeletalMeshAsset(); });
                    if (!bHands && Mesh->GetSkeletalMeshAsset() != Head) continue;
                    float Atlas = -1.f;
                    const UMaterialInterface* Material = Mesh->GetMaterial(0);
                    TestTrue(TEXT("얼굴과 노출된 손에 같은 피부색 적용"), Material && Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("AtlasSelector")), Atlas)
                        && Atlas == Tone->ScalarParameters.FindChecked(TEXT("AtlasSelector")));
                }
                TestFalse(TEXT("전투 중 마네킹 표면 숨김"), Unit->GetMesh()->IsVisible());
                for (const FRunEquipmentVisual& Piece : Outfit) TestEqual(TEXT("의상과 기본 옷이 중복되지 않음"), VisibleCount(Piece.Asset), 1);
                if (!Unit->CharacterEquipment->SetEquipment(true, {})) return false;
                for (const FCharacterStyleMesh& Layer : Body.BaseLayers) TestEqual(TEXT("탈의 시 기본 복장 복원"), VisibleCount(Layer.Mesh.ToSoftObjectPath()), 1);
            }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHelmetCustomizationTest, "ProjectA.Party.HelmetCustomization", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHelmetCustomizationTest::RunTest(const FString& Parameters)
{
    const UPartyDefinitionDataAsset* Party = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    UnitActionLifecycleTests::FScopedWorld Scope;
    FProfessionDefinition Profession;
    FText Error;
    if (!Party || !Party->ResolveProfession(TEXT("Rogue"), Profession, Error)) return false;
    UCharacterAppearanceCatalog* Catalog = Profession.AppearanceCatalog;
    if (!TestNotNull(TEXT("도적 외형 카탈로그"), Catalog)) return false;
    APlayerUnit* Unit = Scope.World->SpawnActor<APlayerUnit>(Profession.CombatClass);
    if (!TestNotNull(TEXT("투구를 착용할 전투 캐릭터"), Unit)) return false;
    const auto VisibleCount = [Unit](const FSoftObjectPath& Asset)
    {
        int32 Count = 0;
        for (const USkeletalMeshComponent* Part : TInlineComponentArray<USkeletalMeshComponent*>(Unit))
        {
            if (Part->IsVisible() && Part->LeaderPoseComponent.Get() == Unit->GetMesh()
                && FSoftObjectPath(Part->GetSkeletalMeshAsset()) == Asset) ++Count;
        }
        return Count;
    };
    for (const FCharacterAppearanceBodyVariant& Body : Catalog->BodyVariants)
    {
        FCharacterAppearanceSelection Selection;
        Selection.BodyId = Body.BodyId;
        TArray<FCharacterStyleOption> Choices;
        Catalog->GetStyleOptions(Selection, TEXT("Helmet"), Choices);
        if (!TestTrue(TEXT("기본값은 투구 미착용"), Choices.Num() == Body.Helmets.Num() + 1
            && Choices.Num() > 1 && Choices[0].Id.IsNone())) return false;
        Selection.HelmetId = TEXT("UnknownHelmet");
        TestFalse(TEXT("카탈로그에 없는 투구 거부"), Catalog->ValidateSelection(Selection, Error));
        const FCharacterHairStyle* Hair = Catalog->FindHair(Selection);
        if (!Hair || Hair->Grooms.IsEmpty()) return false;
        Selection.HairId = Hair->Id;
        FRunEquipmentVisual Equipped;
        Equipped.Asset = Body.Helmets[0].Part.Mesh.ToSoftObjectPath();
        Equipped.SlotTag = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Head"));
        Equipped.bFollowBodyPose = true;
        for (const FCharacterHelmetStyle& Helmet : Body.Helmets)
        {
            Selection.HelmetId = Helmet.Id;
            const FSoftObjectPath Style = Helmet.Part.Mesh.ToSoftObjectPath();
            if (!TestTrue(TEXT("선택한 투구 적용"), Unit->CharacterAppearance->SetAppearance(Catalog, Selection))) return false;
            TestEqual(TEXT("외형 투구 한 개만 표시"), VisibleCount(Style), 1);
            FCharacterAppearanceSelection Invalid = Selection;
            Invalid.HelmetId = TEXT("UnknownHelmet");
            TestFalse(TEXT("저장할 수 없는 투구는 적용하지 않는다"), Unit->CharacterAppearance->SetAppearance(Catalog, Invalid));
            TestTrue(TEXT("투구 적용 실패 후 기존 외형 선택을 보존한다"), Unit->CharacterAppearance->Selection == Selection);
            TestEqual(TEXT("이전 투구는 중복 없이 남는다"), VisibleCount(Style), 1);
            TestTrue(TEXT("외형 선택은 장비를 지급하지 않는다"), Unit->CharacterEquipment->GetEquipment().IsEmpty());
            const TInlineComponentArray<UGroomComponent*> Grooms(Unit);
            for (const FCharacterGroomPart& Groom : Hair->Grooms)
            {
                const bool bVisible = Grooms.ContainsByPredicate([&Groom](const UGroomComponent* Part) { return Part->IsVisible() && Part->BindingAsset.Get() == Groom.Binding.Get(); });
                TestEqual(TEXT("투구에 가려진 머리와 수염은 표시하지 않는다"), bVisible, !Helmet.bHideFacialHair && Groom.HiddenBySlot != Equipped.SlotTag);
            }
            if (!Unit->CharacterEquipment->SetEquipment(true, {Equipped})) return false;
            TestEqual(TEXT("실제 투구와 외형이 중복되지 않는다"), VisibleCount(Equipped.Asset), 1);
            if (Style != Equipped.Asset) TestEqual(TEXT("장착한 투구가 우선한다"), VisibleCount(Style), 0);
            if (!Unit->CharacterEquipment->SetEquipment(true, {})) return false;
            TestEqual(TEXT("장비를 벗으면 선택한 외형 복원"), VisibleCount(Style), 1);
        }
        Selection.HelmetId = NAME_None;
        if (!Unit->CharacterAppearance->SetAppearance(Catalog, Selection)) return false;
        TestEqual(TEXT("투구 미착용 시 선택한 머리와 수염 복원"), TInlineComponentArray<UGroomComponent*>(Unit).Num(), Hair->Grooms.Num());
        for (const FCharacterHelmetStyle& Helmet : Body.Helmets) TestEqual(TEXT("벗은 투구를 남기지 않는다"), VisibleCount(Helmet.Part.Mesh.ToSoftObjectPath()), 0);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FClothesCustomizationTest, "ProjectA.Party.ClothesCustomization", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FClothesCustomizationTest::RunTest(const FString& Parameters)
{
    const UPartyDefinitionDataAsset* Party = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    UnitActionLifecycleTests::FScopedWorld Scope;
    FProfessionDefinition Profession;
    FText Error;
    if (!Party || !Party->ResolveProfession(TEXT("Rogue"), Profession, Error)) return false;
    UCharacterAppearanceCatalog* Catalog = Profession.AppearanceCatalog;
    if (!TestNotNull(TEXT("도적 외형 카탈로그"), Catalog)) return false;
    APlayerUnit* Unit = Scope.World->SpawnActor<APlayerUnit>(Profession.CombatClass);
    if (!TestNotNull(TEXT("복장을 입을 전투 캐릭터"), Unit)) return false;
    const FGameplayTag BodySlot = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Body"));
    const auto VisibleCount = [Unit](const FSoftObjectPath& Asset)
    {
        int32 Count = 0;
        for (const USkeletalMeshComponent* Part : TInlineComponentArray<USkeletalMeshComponent*>(Unit))
        {
            if (Part->IsVisible() && Part->LeaderPoseComponent.Get() == Unit->GetMesh()
                && FSoftObjectPath(Part->GetSkeletalMeshAsset()) == Asset) ++Count;
        }
        return Count;
    };
    // A tone away from the material default proves exposed skin follows the selection.
    // 재질 기본값과 다른 피부색으로 드러난 피부가 선택을 따르는지 확인합니다.
    const FMaterialParameterInfo AtlasInfo(TEXT("AtlasSelector"));
    const FCharacterStyleColor* Tone = Catalog->SkinTones.FindByPredicate([&AtlasInfo](const FCharacterStyleColor& Candidate) { return Candidate.ScalarParameters.FindRef(AtlasInfo.Name) > 0.f; });
    if (!TestNotNull(TEXT("피부색 선택지"), Tone)) return false;
    const float SelectedAtlas = Tone->ScalarParameters.FindRef(AtlasInfo.Name);
    int32 BareSlots = 0;
    // Every slot of an underlayer keeps its authored material, and exposed skin carries the selected tone.
    // 언더레이어의 모든 슬롯은 지정한 재질을 유지하고, 드러난 피부는 선택한 피부색을 반영합니다.
    const auto CheckUnderlayer = [&](const FSoftObjectPath& Asset, const UMaterialInterface* Base, bool bSkinTone)
    {
        int32 TonedSlots = 0;
        for (const USkeletalMeshComponent* Part : TInlineComponentArray<USkeletalMeshComponent*>(Unit))
        {
            if (!Part->IsVisible()) continue;
            for (int32 Slot = 0; FSoftObjectPath(Part->GetSkeletalMeshAsset()) == Asset && Slot < Part->GetNumMaterials(); ++Slot)
            {
                const UMaterialInterface* Material = Part->GetMaterial(Slot);
                const UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Material);
                TestTrue(TEXT("언더레이어의 모든 슬롯에 지정한 재질 적용"), Base && (Dynamic ? Dynamic->Parent.Get() : Material) == Base);
                if (!bSkinTone || !Base) continue;
                float Atlas = -1.f;
                float DefaultAtlas = -1.f;
                TestTrue(TEXT("드러난 팔에 선택한 피부색 적용"), Material->GetScalarParameterValue(AtlasInfo, Atlas) && Atlas == SelectedAtlas
                    && Base->GetScalarParameterValue(AtlasInfo, DefaultAtlas) && DefaultAtlas != SelectedAtlas);
                ++TonedSlots;
            }
        }
        return TonedSlots;
    };
    TArray<FRunItemDefinition> Items;
    if (!TestTrue(TEXT("상점 장비 목록"), RunItemShopCatalog::Load(Items, Error))) return false;
    const FRunItemDefinition* Tunic = Items.FindByPredicate([](const FRunItemDefinition& Item) { return Item.ItemId == TEXT("Armor_Chest_White"); });
    if (!TestNotNull(TEXT("상점의 반소매 갑옷"), Tunic)) return false;
    for (const FCharacterAppearanceBodyVariant& Body : Catalog->BodyVariants)
    {
        FCharacterAppearanceSelection Selection;
        Selection.BodyId = Body.BodyId;
        Selection.SkinToneId = Tone->Id;
        TArray<FCharacterStyleOption> Choices;
        Catalog->GetStyleOptions(Selection, TEXT("Clothes"), Choices);
        if (!TestTrue(TEXT("기본값은 체형의 기본 복장"), Choices.Num() == Body.Clothes.Num() + 1
            && Choices.Num() > 1 && Choices[0].Id.IsNone())) return false;
        Selection.ClothesId = TEXT("UnknownClothes");
        TestFalse(TEXT("카탈로그에 없는 복장 거부"), Catalog->ValidateSelection(Selection, Error));
        const FCharacterStyleMesh* BaseChest = Body.BaseLayers.FindByPredicate([BodySlot](const FCharacterStyleMesh& Layer) { return Layer.HiddenBySlot == BodySlot; });
        if (!TestNotNull(TEXT("몸통 장비에 가려지는 기본 상의"), BaseChest)) return false;
        FRunEquipmentVisual Equipped;
        Equipped.Asset = BaseChest->Mesh.ToSoftObjectPath();
        Equipped.SlotTag = BodySlot;
        Equipped.bFollowBodyPose = true;
        const FGameplayTag ArmTag = FGameplayTag::RequestGameplayTag(TEXT("Appearance.Body.Arms"));
        const FCharacterStyleMesh* Skin = Body.SkinParts.FindByPredicate([ArmTag](const FCharacterStyleMesh& Part) { return Part.BodyPartTag == ArmTag; });
        if (!TestNotNull(TEXT("체형에 등록한 맨팔 메시"), Skin)) return false;
        const FSoftObjectPath ArmMesh = Skin->Mesh.ToSoftObjectPath();
        Selection.ClothesId = NAME_None;
        if (!Unit->CharacterAppearance->SetAppearance(Catalog, Selection)) return false;
        TestEqual(TEXT("기본 긴소매는 팔을 가린다"), VisibleCount(ArmMesh), 0);
        TWeakObjectPtr<USkeletalMeshComponent> OriginalArms;
        TWeakObjectPtr<USkeletalMeshComponent> OriginalFace;
        for (USkeletalMeshComponent* Part : TInlineComponentArray<USkeletalMeshComponent*>(Unit))
        {
            if (FSoftObjectPath(Part->GetSkeletalMeshAsset()) == ArmMesh) OriginalArms = Part;
            if (Part->GetSkeletalMeshAsset() == Body.Faces[0].Face.Mesh.Get()) OriginalFace = Part;
        }
        int32 ShortSleeves = 0;
        for (const FCharacterClothesStyle& Clothes : Body.Clothes)
        {
            Selection.ClothesId = Clothes.Id;
            if (!TestTrue(*FString::Printf(TEXT("%s %s 복장 적용"), *Body.BodyId.ToString(), *Clothes.Id.ToString()), Unit->CharacterAppearance->SetAppearance(Catalog, Selection))) return false;
            const auto Wears = [&Clothes](const FCharacterStyleMesh& Layer) { return Clothes.Layers.ContainsByPredicate([&Layer](const FCharacterStyleMesh& Other) { return Other.Mesh == Layer.Mesh; }); };
            TestFalse(TEXT("옷에는 체형의 맨팔을 중복 저장하지 않는다"), Wears(*Skin));
            TestTrue(TEXT("복장 교체 시 얼굴과 팔 컴포넌트 유지"), OriginalFace.IsValid() && OriginalArms.IsValid());
            const bool bBareArms = !Clothes.HiddenBodyParts.HasTagExact(ArmTag);
            TestEqual(TEXT("소매 길이에 따라 체형의 팔을 표시한다"), VisibleCount(ArmMesh), bBareArms ? 1 : 0);
            if (bBareArms)
            {
                ++ShortSleeves;
                BareSlots += CheckUnderlayer(ArmMesh, Skin->Material.Get(), true);
            }
            TestTrue(TEXT("몸통 장비에 가려지는 상의를 포함한다"), Clothes.Layers.ContainsByPredicate([BodySlot](const FCharacterStyleMesh& Layer) { return Layer.HiddenBySlot == BodySlot; }));
            for (const FCharacterStyleMesh& Layer : Clothes.Layers)
            {
                const FSoftObjectPath Asset = Layer.Mesh.ToSoftObjectPath();
                TestEqual(TEXT("복장 레이어를 한 개씩 표시"), VisibleCount(Asset), 1);
                if (Layer.bMaterialOnAllSlots) CheckUnderlayer(Asset, Layer.Material.Get(), false);
            }
            for (const FCharacterStyleMesh& Layer : Body.BaseLayers)
            {
                if (!Wears(Layer)) TestEqual(TEXT("바꾼 기본 복장을 남기지 않는다"), VisibleCount(Layer.Mesh.ToSoftObjectPath()), 0);
            }
            FCharacterAppearanceSelection Invalid = Selection;
            Invalid.ClothesId = TEXT("UnknownClothes");
            TestFalse(TEXT("저장할 수 없는 복장은 적용하지 않는다"), Unit->CharacterAppearance->SetAppearance(Catalog, Invalid));
            TestTrue(TEXT("복장 적용 실패 후 기존 외형 선택을 보존한다"), Unit->CharacterAppearance->Selection == Selection);
            TestTrue(TEXT("외형 선택은 장비를 지급하지 않는다"), Unit->CharacterEquipment->GetEquipment().IsEmpty());
            if (!Unit->CharacterEquipment->SetEquipment(true, {Equipped})) return false;
            TestEqual(TEXT("몸통 장비만 표시한다"), VisibleCount(Equipped.Asset), 1);
            TestEqual(TEXT("긴소매 갑옷이 체형의 맨팔을 가린다"), VisibleCount(ArmMesh), 0);
            for (const FCharacterStyleMesh& Layer : Clothes.Layers)
            {
                if (Layer.Mesh.ToSoftObjectPath() != Equipped.Asset) TestEqual(TEXT("몸통 장비가 상의와 맨팔 피부를 가린다"), VisibleCount(Layer.Mesh.ToSoftObjectPath()), Layer.HiddenBySlot == BodySlot ? 0 : 1);
            }
            if (!Unit->CharacterEquipment->SetEquipment(true, {})) return false;
            TestEqual(TEXT("갑옷을 벗으면 선택한 소매에 맞춰 맨팔 복원"), VisibleCount(ArmMesh), bBareArms ? 1 : 0);
            for (const FCharacterStyleMesh& Layer : Clothes.Layers) TestEqual(TEXT("장비를 벗으면 선택한 복장 복원"), VisibleCount(Layer.Mesh.ToSoftObjectPath()), 1);
        }
        TestEqual(TEXT("체형별 반소매 튜닉 다섯 벌"), ShortSleeves, 5);
        // A matching short-sleeve armor layer should expose the existing arms even over a long sleeve.
        // 반소매 갑옷이 체형과 같은 팔을 쓸 때는 긴소매 위에 입어도 기존 팔을 표시합니다.
        FRunPartyMember Wearer;
        Wearer.CharacterId = FGuid::NewGuid();
        Wearer.ClassId = TEXT("Rogue");
        Wearer.bCreated = Wearer.bHasSkillLoadout = Wearer.Equipment.bHasLoadout = true;
        Wearer.Appearance = Selection;
        FRunEquipmentCommand Wear;
        Wear.CharacterId = Wearer.CharacterId;
        Wear.ItemIndex = Wearer.Items.Add(*Tunic);
        Wear.TargetSlot = BodySlot;
        Wear.ExpectedRevision = Wearer.Equipment.Revision;
        TArray<FRunEquipmentVisual> Worn;
        if (!TestTrue(TEXT("반소매 갑옷 착용"), RunEquipmentRules::Apply(Wearer, Wear, Error) && RunEquipmentRules::BuildVisuals(Wearer, Worn, Error)
            && Unit->CharacterEquipment->SetEquipment(true, Worn))) return false;
        const FRunEquipmentVisual* Arms = Worn.FindByPredicate([](const FRunEquipmentVisual& Part) { return Part.bUseSkinTone; });
        if (!TestNotNull(TEXT("반소매 갑옷의 맨팔"), Arms)) return false;
        TestEqual(TEXT("갑옷의 맨팔을 한 벌만 표시한다"), VisibleCount(Arms->Asset), 1);
        TestTrue(TEXT("반소매 갑옷에 기존 체형의 팔을 사용한다"), OriginalArms.IsValid() && OriginalArms->IsVisible());
        int32 ArmCount = 0;
        for (const USkeletalMeshComponent* Part : TInlineComponentArray<USkeletalMeshComponent*>(Unit))
        {
            if (FSoftObjectPath(Part->GetSkeletalMeshAsset()) == ArmMesh) ++ArmCount;
        }
        TestEqual(TEXT("장비에 숨은 팔도 중복 생성하지 않는다"), ArmCount, 1);
        TestTrue(TEXT("갑옷의 맨팔도 체형의 피부 재질과 선택한 피부색을 쓴다"), CheckUnderlayer(Arms->Asset, Cast<UMaterialInterface>(Arms->MeshMaterial.ResolveObject()), true) > 0);
        Selection.ClothesId = NAME_None;
        if (!Unit->CharacterAppearance->SetAppearance(Catalog, Selection)) return false;
        TestEqual(TEXT("착용 중 기본 복장으로 바꿔도 갑옷의 팔만 표시한다"), VisibleCount(Arms->Asset), 1);
        if (!Unit->CharacterEquipment->SetEquipment(true, {})) return false;
        TestEqual(TEXT("갑옷 해제 시 기본 긴소매가 팔을 가린다"), VisibleCount(ArmMesh), 0);
        for (const FCharacterStyleMesh& Layer : Body.BaseLayers) TestEqual(TEXT("선택을 비우면 기본 복장 복원"), VisibleCount(Layer.Mesh.ToSoftObjectPath()), 1);
    }
    TestTrue(TEXT("반소매 복장은 피부색 맨팔을 표시한다"), BareSlots > 0);

    UCharacterAppearanceCatalog* InvalidCatalog = DuplicateObject<UCharacterAppearanceCatalog>(Catalog, GetTransientPackage());
    if (!TestFalse(TEXT("체형 목록이 비어 있지 않다"), InvalidCatalog->BodyVariants.IsEmpty())) return false;
    FCharacterAppearanceBodyVariant& EditedBody = InvalidCatalog->BodyVariants[0];
    FCharacterAppearanceSelection Edited;
    Edited.BodyId = EditedBody.BodyId;
    Edited.ClothesId = EditedBody.Clothes[0].Id;
    FCharacterStyleMesh DuplicateArm = EditedBody.SkinParts[0];
    DuplicateArm.BodyPartTag = FGameplayTag();
    EditedBody.Clothes[0].Layers.Add(DuplicateArm);
    TestFalse(TEXT("옷에 신체 메시를 중복 지정하면 거부한다"), InvalidCatalog->ValidateSelection(Edited, Error));
    EditedBody.Clothes[0].Layers.Pop();
    EditedBody.Clothes[0].HiddenBodyParts.AddTag(EditedBody.SkinParts[0].BodyPartTag);
    EditedBody.SkinParts.Reset();
    TestFalse(TEXT("가릴 부위가 체형에 없으면 거부한다"), InvalidCatalog->ValidateSelection(Edited, Error));

    // Random looks must always be startable and eventually reach every body, face and clothes choice.
    // 무작위 외형은 항상 게임을 시작할 수 있어야 하고 모든 체형·얼굴·복장이 나올 수 있어야 합니다.
    FRandomStream Random(20261226);
    TSet<FString> Rolled;
    for (int32 Index = 0; Index < 2000; ++Index)
    {
        const FCharacterAppearanceSelection Look = Catalog->MakeRandomSelection(Random);
        if (!TestTrue(TEXT("무작위 외형은 유효하다"), Catalog->ValidateSelection(Look, Error))) return false;
        if (!TestTrue(TEXT("무작위 외형은 투구를 씌우지 않는다"), Look.HelmetId.IsNone())) return false;
        Rolled.Add(Look.BodyId.ToString() + TEXT("/Face/") + Look.FaceId.ToString());
        Rolled.Add(Look.BodyId.ToString() + TEXT("/Clothes/") + Look.ClothesId.ToString());
    }
    int32 Expected = 0;
    for (const FCharacterAppearanceBodyVariant& Body : Catalog->BodyVariants) Expected += Body.Faces.Num() + Body.Clothes.Num() + 1;
    TestEqual(TEXT("모든 체형의 얼굴과 복장이 나온다"), Rolled.Num(), Expected);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShopSwordPresentationTest, "ProjectA.Party.ShopSwordPresentation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShopSwordPresentationTest::RunTest(const FString& Parameters)
{
    UPartyDefinitionDataAsset* Catalog = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    USkillDefinitionDataAsset* Sword = LoadObject<USkillDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_Strike.BPDA_Strike"));
    FCombatRoundSkill SwordDefinition;
    FText Error;
    if (!TestTrue(TEXT("The purchasable sword skill resolves"), Catalog && Sword && Sword->ResolveRoundSkill(SwordDefinition, Error))) return false;
    UnitActionLifecycleTests::FScopedWorld Scope;
    for (FName ClassId : UProfessionBase::GetPlayableIds())
    {
        FProfessionDefinition Profession;
        TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
        if (!TestTrue(TEXT("Every profession resolves its combat class and unarmed start"), Catalog->ResolveProfession(ClassId, Profession, Error) && Catalog->ResolveStartingSkills(ClassId, Skills, Error))) return false;
        FActorSpawnParameters SpawnParameters;
        SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        APlayerUnit* Unit = Scope.World->SpawnActor<APlayerUnit>(Profession.CombatClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
        if (!TestNotNull(TEXT("Every profession spawns its authored combat class"), Unit)) return false;
        Unit->GetAbilitySystemComponent()->InitAbilityActorInfo(Unit, Unit);
        Unit->GetAbilitySystemComponent()->AddAttributeSetSubobject(Unit->GetAttributeSet());
        const FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(Unit->GetClass(), SwordDefinition.WeaponComponentName);
        UStaticMeshComponent* Weapon = Property ? Cast<UStaticMeshComponent>(Property->GetObjectPropertyValue_InContainer(Unit)) : nullptr;
        if (!TestNotNull(TEXT("Every profession has the authored sword geometry"), Weapon)) return false;
        TestTrue(TEXT("Unarmed-only setup hides the sword"), Unit->ConfigureProfession(100.f, 2, Skills) && !Weapon->IsVisible());
        Skills.Add(Sword);
        TestTrue(TEXT("Purchasing sword reveals its geometry for any profession"), Unit->ConfigureProfession(100.f, 2, Skills) && Weapon->IsVisible());
        // Sample both authored body variants through the same appearance path used by live characters.
        // 실제 캐릭터와 같은 외형 적용 경로로 제작된 남녀 몸체 변형의 칼날을 모두 추출합니다.
        for (FName BodyId : {FName(TEXT("Male")), FName(TEXT("Female"))})
        {
            FCharacterAppearanceSelection Selection;
            Selection.BodyId = BodyId;
            UCharacterAppearanceComponent* Appearance = Unit->CharacterAppearance;
            const FCharacterAppearanceBodyVariant* Body = Profession.AppearanceCatalog ? Profession.AppearanceCatalog->FindBodyVariant(BodyId) : nullptr;
            if (!TestTrue(FString::Printf(TEXT("%s applies the authored %s body without changing the sword loadout"), *ClassId.ToString(), *BodyId.ToString()), Appearance && Body && Appearance->SetAppearance(Profession.AppearanceCatalog, Selection) && Unit->GetMesh()->GetSkeletalMeshAsset() == Body->Mesh.LoadSynchronous() && Weapon->IsVisible())) return false;
            UAnimMontage* Montage = Unit->ResolveRoundCastMontage(SwordDefinition.CastMontage);
            if (!TestNotNull(TEXT("Every body keeps its authored sword montage mapping"), Montage)) return false;
            for (double Seconds : {double(SwordDefinition.WindupSeconds), double(SwordDefinition.WindupSeconds + SwordDefinition.WeaponTraceDuration * 0.5f), double(SwordDefinition.WindupSeconds + SwordDefinition.WeaponTraceDuration)})
            {
                CombatWeaponTrace::FBladePose Pose;
                TestTrue(FString::Printf(TEXT("%s %s samples its compatible sword blade at %.3f seconds (%s, %.3fs)"), *ClassId.ToString(), *BodyId.ToString(), Seconds, *Montage->GetPathName(), Montage->GetPlayLength()), CombatWeaponTrace::SampleBlade(Unit, SwordDefinition, Montage, Seconds, Pose));
            }
            UAnimMontage* Incompatible = DuplicateObject<UAnimMontage>(Montage, GetTransientPackage());
            Incompatible->SetSkeleton(NewObject<USkeleton>(Incompatible));
            CombatWeaponTrace::FBladePose RejectedPose;
            TestFalse(TEXT("A montage with an incompatible skeleton cannot sample a blade"), CombatWeaponTrace::SampleBlade(Unit, SwordDefinition, Incompatible, SwordDefinition.WindupSeconds, RejectedPose));
        }
        Skills.Pop();
        TestTrue(TEXT("Restoring an unarmed-only loadout hides a previously visible sword"), Unit->ConfigureProfession(100.f, 2, Skills) && !Weapon->IsVisible());
    }
    return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProfessionDataValidationTest, "ProjectA.Party.ProfessionDataValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProfessionDataValidationTest::RunTest(const FString& Parameters)
{
    UPartyDefinitionDataAsset* Catalog = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    if (!TestNotNull(TEXT("Shared party catalog exists"), Catalog)) return false;
    FDataValidationContext ExistingContext;
    TestTrue(TEXT("Existing catalog passes editor validation"), Catalog->IsDataValid(ExistingContext) == EDataValidationResult::Valid);
    FProfessionDefinition Base;
    if (!TestTrue(TEXT("Existing Archer provides a valid loadout"), Catalog->ResolveProfession(TEXT("Archer"), Base))) return false;

    UPartyDefinitionDataAsset* Custom = NewObject<UPartyDefinitionDataAsset>();
    Custom->Professions.Reset();
    FProfessionDefinition& Definition = Custom->Professions.Add(TEXT("Archer"), Base);
    Definition.bUseUnitClassDefaults = false;
    Definition.CombatClass = nullptr;
    Custom->PlayerUnitClasses.Add(TEXT("Archer"), Base.CombatClass);
    const auto Validate = [this, Custom](const TCHAR* Label, bool bExpected, const TCHAR* ExpectedDetail = nullptr)
    {
        FDataValidationContext Context;
        const bool bValid = Custom->IsDataValid(Context) == EDataValidationResult::Valid;
        TestEqual(Label, bValid, bExpected);
        TestEqual(TEXT("Validation result agrees with error presence"), Context.GetNumErrors() == 0, bExpected);
        if (ExpectedDetail)
        {
            TestTrue(TEXT("Validation identifies the failed field or asset"), Context.GetIssues().ContainsByPredicate([ExpectedDetail](const FDataValidationContext::FIssue& Issue) { return Issue.Message.ToString().Contains(ExpectedDetail); }));
        }
    };
    Validate(TEXT("Legacy per-class mapping remains valid without a fallback"), true);
    Custom->PlayerUnitClasses.Reset();
    Custom->FallbackPlayerUnitClass = Base.CombatClass;
    Validate(TEXT("Legacy shared fallback remains valid"), true);
    Custom->FallbackPlayerUnitClass = nullptr;
    Validate(TEXT("Missing all class sources reports the profession"), false, TEXT("Archer"));
    Definition.CombatClass = Base.CombatClass;
    Validate(TEXT("Direct profession class needs no fallback"), true);
    Definition.ProfessionClass = nullptr;
    Validate(TEXT("A missing profession definition class is rejected"), false, TEXT("ProfessionClass"));
    Definition.ProfessionClass = UProfessionBase::StaticClass();
    Validate(TEXT("An abstract profession definition class is rejected"), false, TEXT("ProfessionClass"));
    Definition.ProfessionClass = UWarriorProfession::StaticClass();
    Validate(TEXT("A profession definition class must match the catalog ID"), false, TEXT("ClassId"));
    Definition.ProfessionClass = Base.ProfessionClass;
    Validate(TEXT("Restoring the matching profession class restores validity"), true);
    // Use transient class metadata without changing production classes or spawning an invalid actor.
    // 실제 클래스를 바꾸거나 잘못된 액터를 스폰하지 않고 임시 클래스 메타데이터를 사용합니다.
    UClass* UnspawnableClass = NewObject<UClass>();
    UnspawnableClass->SetSuperStruct(APlayerUnit::StaticClass());
    for (EClassFlags Flag : {CLASS_Abstract, CLASS_Deprecated})
    {
        UnspawnableClass->ClassFlags = Flag;
        Definition.CombatClass = UnspawnableClass;
        Custom->PlayerUnitClasses.Add(TEXT("Archer"), Base.CombatClass);
        Custom->FallbackPlayerUnitClass = Base.CombatClass;
        Validate(TEXT("An unspawnable direct class does not silently fall back"), false, *UnspawnableClass->GetPathName());
        FProfessionDefinition Rejected;
        FText ClassError;
        TestFalse(TEXT("Runtime profession resolution also rejects an unspawnable class"), Custom->ResolveProfession(TEXT("Archer"), Rejected, ClassError));
        Definition.CombatClass = nullptr;
        Custom->PlayerUnitClasses[TEXT("Archer")] = UnspawnableClass;
        Validate(TEXT("An unspawnable legacy mapping does not silently use shared fallback"), false, TEXT("CombatClass"));
        Custom->PlayerUnitClasses.Reset();
        Custom->FallbackPlayerUnitClass = UnspawnableClass;
        Validate(TEXT("An unspawnable shared fallback is rejected"), false, TEXT("CombatClass"));
        Custom->PlayerUnitClasses.Add(TEXT("Archer"), Base.CombatClass);
        Validate(TEXT("A valid legacy mapping takes precedence over an unused invalid fallback"), true);
        Custom->PlayerUnitClasses[TEXT("Archer")] = UnspawnableClass;
        Definition.CombatClass = Base.CombatClass;
        Validate(TEXT("A valid direct class takes precedence over unused invalid fallback sources"), true);
        Custom->PlayerUnitClasses.Reset();
        Custom->FallbackPlayerUnitClass = nullptr;
    }
    Definition.MaxHP = std::numeric_limits<float>::quiet_NaN();
    Validate(TEXT("Nonfinite explicit HP is rejected"), false, TEXT("MaxHP"));
    Definition.MaxHP = Base.MaxHP;
    for (float InvalidValue : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -1.0f, 1000001.0f})
    {
        Definition.Speed = InvalidValue;
        Validate(TEXT("Explicit profession speed must be finite and within range"), false, TEXT("Speed"));
    }
    Definition.Speed = 0.0f;
    Validate(TEXT("Zero speed is accepted"), true);
    Definition.Speed = 1000000.0f;
    Validate(TEXT("The maximum speed boundary is inclusive"), true);
    Definition.Speed = Base.Speed;
    const TObjectPtr<USkillDefinitionDataAsset> DuplicateSkill = Definition.StartingSkills[0];
    Definition.StartingSkills.Add(DuplicateSkill);
    Validate(TEXT("Duplicate starting skill IDs are rejected"), false, *Base.StartingSkills[0]->GetPrimaryAssetId().ToString());
    Definition.StartingSkills.Pop();
    Definition.StartingSkills[0] = nullptr;
    Validate(TEXT("Missing skill references identify the array entry"), false, TEXT("StartingSkills[0]"));
    Definition.StartingSkills.Reset();
    Validate(TEXT("An empty explicit loadout is rejected"), false);
    USkillDefinitionDataAsset* InvalidSkill = UnitActionLifecycleTests::MakeSkill(Custom, UGA_DefaultAttack::StaticClass());
    InvalidSkill->bUseRoundDefinition = true;
    InvalidSkill->RoundDefinition.WindupSeconds = -1.0f;
    Definition.StartingSkills.Add(InvalidSkill);
    Validate(TEXT("Invalid nested round profiles identify their skill asset"), false, *InvalidSkill->GetPathName());
    Definition.StartingSkills = Base.StartingSkills;

    // Compare against the same class defaults without treating unused authored overrides as active data.
    // 사용하지 않는 명시 설정을 실제 데이터로 취급하지 않고 동일한 클래스 기본값과 비교합니다.
    Definition.bUseUnitClassDefaults = true;
    FProfessionDefinition Resolved;
    const bool bClassDefaultsValid = Custom->ResolveProfession(TEXT("Archer"), Resolved);
    Definition.MaxHP = std::numeric_limits<float>::quiet_NaN();
    Definition.Speed = std::numeric_limits<float>::quiet_NaN();
    Definition.MaxMP = 0;
    Definition.StartingSkills.Reset();
    Validate(TEXT("Unused explicit overrides preserve class-default validation"), bClassDefaultsValid);
    Definition = Base;
    Definition.bUseUnitClassDefaults = false;
    Validate(TEXT("Restored explicit loadout passes again"), true);
    FText Error = FText::FromString(TEXT("stale error"));
    TestTrue(TEXT("Diagnostic resolver accepts a valid restored loadout"), Custom->ResolveProfession(TEXT("Archer"), Resolved, Error));
    TestTrue(TEXT("Successful resolution clears old diagnostics"), Error.IsEmpty());
    Custom->Professions.Add(TEXT("Hunter"), Base);
    Validate(TEXT("A previous test profession remains invalid even with a copied valid loadout"), false, TEXT("Hunter"));
    Custom->Professions.Remove(TEXT("Hunter"));
    Custom->Professions.Add(NAME_None, Base);
    Validate(TEXT("None profession IDs cannot be selected by a run"), false, TEXT("None"));
    Custom->Professions.Reset();
    Validate(TEXT("A catalog without professions is rejected"), false);
    return true;
}
#endif

#endif
