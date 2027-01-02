#include "Game/ProjectAAssetManager.h"

#if WITH_EDITOR
#include "Combat/Round/CombatStatusSettings.h"
#include "DataAsset/EncounterStageVisualCatalog.h"
#include "Game/Encounter/EncounterPrototypeStage.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Engine/Texture2D.h"
#include "LoadingScreenSettings.h"
#include "Misc/PackageName.h"
#include "UI/MainMenu/EncyclopediaCatalog.h"

DEFINE_LOG_CATEGORY_STATIC(LogProjectAAssetManager, Log, All);

void UProjectAAssetManager::ModifyCook(TConstArrayView<const ITargetPlatform*> TargetPlatforms, TArray<FName>& PackagesToCook, TArray<FName>& PackagesToNeverCook)
{
    Super::ModifyCook(TargetPlatforms, PackagesToCook, PackagesToNeverCook);
    // Keep every live encyclopedia definition available in packages without cooking source effect packs.
    // 원본 효과 팩 전체를 쿠킹하지 않고 사전의 유효 정의를 패키지에 포함합니다.
    TArray<FSoftObjectPath> EncyclopediaAssets;
    EncyclopediaCatalog::GetSkillPaths(EncyclopediaAssets);
    EncyclopediaAssets.AddUnique(EncyclopediaCatalog::DefaultPartyPath());
    for (const FEquipmentIntrinsicSkill& Rule : GetDefault<UEquipmentCombatRules>()->IntrinsicSkills) EncyclopediaAssets.AddUnique(Rule.Skill);
    for (const FSoftObjectPath& Asset : EncyclopediaAssets)
    {
        const FName Package = Asset.GetLongPackageFName();
        if (PackagesToNeverCook.Contains(Package) || !FPackageName::DoesPackageExist(Package.ToString()))
        {
            UE_LOG(LogProjectAAssetManager, Error, TEXT("Encyclopedia definition is missing or excluded from cooking: %s"), *Package.ToString());
            continue;
        }
        PackagesToCook.AddUnique(Package);
    }
    // Cook the configured loading backgrounds explicitly, without including the entire source pack.
    // 원본 팩 전체를 포함하지 않고 설정된 로딩 배경만 명시적으로 쿠킹합니다.
    const ULoadingScreenSettings* LoadingSettings = GetDefault<ULoadingScreenSettings>();
    for (const FALoadingScreenSettings* Screen : {&LoadingSettings->StartupLoadingScreen, &LoadingSettings->DefaultLoadingScreen})
    {
        for (const UTexture2D* Background : Screen->Background.Images)
        {
            if (!Background) continue;
            const FName Package = Background->GetOutermost()->GetFName();
            if (PackagesToNeverCook.Contains(Package))
            {
                UE_LOG(LogProjectAAssetManager, Error, TEXT("Loading background is excluded from cooking: %s"), *Package.ToString());
                continue;
            }
            PackagesToCook.AddUnique(Package);
        }
    }
    // The consumable uses a runtime path; cook only its authored package and normal dependencies.
    // 소모품은 런타임 경로를 사용하므로 작성된 패키지 하나와 일반 의존성만 쿠킹에 포함합니다.
    // Every stage below reports its own failure and lets the later stages run, so one missing source never hides the rest of the cook list.
    // 아래 각 단계는 자기 실패만 보고하고 뒤 단계를 계속 실행해 원본 하나가 없어도 나머지 쿠킹 목록이 빠지지 않게 합니다.
    const FName RecoveryPackage = RunRecoveryRules::GetHealingSkillPath().GetLongPackageFName();
    if (PackagesToNeverCook.Contains(RecoveryPackage) || !FPackageName::DoesPackageExist(RecoveryPackage.ToString()))
    {
        UE_LOG(LogProjectAAssetManager, Error, TEXT("Recovery skill package is missing or excluded from cooking: %s"), *RecoveryPackage.ToString());
    }
    else
    {
        PackagesToCook.AddUnique(RecoveryPackage);
    }
    // Include only the selected library scenery and its dependencies, never an entire source pack.
    // 원본 팩 전체가 아니라 선택한 라이브러리 무대 에셋과 해당 의존성만 포함합니다.
    TArray<FSoftObjectPath> StageAssets;
    if (const UEncounterStageVisualCatalog* StageCatalog = UEncounterStageVisualCatalog::LoadAuthoredDefault())
    {
        StageAssets.Add(UEncounterStageVisualCatalog::GetDefaultAssetPath());
        StageAssets.Add(GetDefault<AEncounterPrototypeStage>()->SignWidgetClass.ToSoftObjectPath());
        StageCatalog->GetReferencedAssets(StageAssets);
    }
    else
    {
        UE_LOG(LogProjectAAssetManager, Error, TEXT("The authored encounter visual catalog is missing; bake DA_EncounterStageVisuals before cooking."));
    }
    for (const FSoftObjectPath& Asset : StageAssets)
    {
        const FName Package = Asset.GetLongPackageFName();
        if (PackagesToNeverCook.Contains(Package) || !FPackageName::DoesPackageExist(Package.ToString()))
        {
            UE_LOG(LogProjectAAssetManager, Error, TEXT("Encounter stage package is missing or excluded from cooking: %s"), *Package.ToString());
            continue;
        }
        PackagesToCook.AddUnique(Package);
    }
    TArray<FRunItemDefinition> Catalog;
    FText Error;
    if (!RunItemShopCatalog::Load(Catalog, Error))
    {
        UE_LOG(LogProjectAAssetManager, Error, TEXT("Cannot collect item catalog packages for cooking: %s"), *Error.ToString());
        Catalog.Reset();
    }

    // Include the configured body variants of starter clothing alongside the standard catalog's runtime paths.
    // 일반 카탈로그의 런타임 경로와 함께 시작 의상의 체형별 메시와 재질을 포함합니다.
    TArray<FSoftObjectPath> ItemAssets;
    if (!RunEquipmentRules::GetStartingOutfitAssets(ItemAssets))
    {
        UE_LOG(LogProjectAAssetManager, Error, TEXT("STARTING_OUTFITS.csv에서 쿠킹할 시작 의상을 읽을 수 없습니다."));
        ItemAssets.Reset();
    }
    for (const FRunItemDefinition& Item : Catalog)
    {
        ItemAssets.Add(Item.Asset);
        ItemAssets.Append(Item.ExtraVisualAssets);
    }
    const URunEquipmentCatalog& Equipment = URunEquipmentCatalog::Get();
    for (const FRunEquipmentUnderlayer& Layer : Equipment.Underlayers)
    {
        ItemAssets.AddUnique(Layer.MeshAsset);
        if (!Layer.Material.IsNull()) ItemAssets.AddUnique(Layer.Material);
        for (const TPair<FName, FSoftObjectPath>& BodyMaterial : Layer.MaterialByBody) ItemAssets.AddUnique(BodyMaterial.Value);
    }
    RunTownEffects::CollectAssets(ItemAssets);
    ItemAssets.AddUnique(Equipment.StealthAllyMaterial);
    ItemAssets.AddUnique(Equipment.StealthEnemyMaterial);
    ItemAssets.AddUnique(Equipment.CocoonMaterial);
    const UProjectAAutoBattleSettings& Battle = *GetDefault<UProjectAAutoBattleSettings>();
    ItemAssets.AddUnique(Battle.RollAnimation.ToSoftObjectPath());
    ItemAssets.AddUnique(Battle.BlinkEffect.ToSoftObjectPath());
    for (const FSoftObjectPath& Path : {Equipment.ThreadMaterial, FSoftObjectPath(Equipment.StarVisual), Equipment.FireworkEffect}) ItemAssets.AddUnique(Path);
    RunEquipmentRules::CollectBodyVariants(ItemAssets);
    for (const FSoftObjectPath& Asset : ItemAssets)
    {
        const FName Package = Asset.GetLongPackageFName();
        if (PackagesToNeverCook.Contains(Package) || !FPackageName::DoesPackageExist(Package.ToString()))
        {
            UE_LOG(LogProjectAAssetManager, Error, TEXT("아이템 에셋이 없거나 쿠킹에서 제외되었습니다. %s"), *Package.ToString());
            continue;
        }
        PackagesToCook.AddUnique(Package);
    }

    // Cook every authored monster candidate, including candidates absent from this seed's roster.
    // 이 시드의 편성에 뽑히지 않은 후보까지 제작된 몬스터 카탈로그 전체를 쿠킹에 포함합니다.
    FRunTargetState Monsters;
    Monsters.SchemaVersion = 1;
    Monsters.Groups = GetDefault<UTargetRunDefinitionDataAsset>()->Groups;
    if (!RunLevelDesign::Load(Monsters, 4, Error) || !RunLevelDesign::LoadContent(Monsters.LevelDesign.Catalog, Error))
    {
        UE_LOG(LogProjectAAssetManager, Error, TEXT("Cannot collect monster catalog packages for cooking: %s"), *Error.ToString());
        Monsters.LevelDesign.Catalog.Reset();
    }
    for (const FRunMonsterDefinition& Monster : Monsters.LevelDesign.Catalog)
    {
        TArray<FName> Packages{Monster.UnitClass.GetLongPackageFName()};
        for (const FSoftObjectPath& Path : Monster.SkillPaths()) Packages.Add(Path.GetLongPackageFName());
        for (const FName Package : Packages)
        {
            if (PackagesToNeverCook.Contains(Package) || !FPackageName::DoesPackageExist(Package.ToString()))
            {
                UE_LOG(LogProjectAAssetManager, Error, TEXT("Monster catalog package is missing or excluded from cooking: %s"), *Package.ToString());
                continue;
            }
            PackagesToCook.AddUnique(Package);
        }
    }
}
#endif
