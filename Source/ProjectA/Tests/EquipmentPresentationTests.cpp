#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/Round/CombatSkillPresentation.h"
#include "Components/Image.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Game/Encounter/EncounterPresentationAssets.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunFirearms.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemHitRules.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunWeaponActives.h"
#include "Misc/AutomationTest.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEquipmentPresentationTest, "ProjectA.Run.Reward.Items.GearPresentation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEquipmentPresentationTest::RunTest(const FString& Parameters)
{
    const auto Catalog = RunItemCatalog::GetPresentationItems();
    TStrongObjectPtr<UImage> Image(NewObject<UImage>());
    TSet<FSoftObjectPath> Textures;
    TSet<FSoftObjectPath> Models;
    TArray<FSoftObjectPath> Actions;
    TArray<FSoftObjectPath> Effects;
    int32 Items = 0;
    int32 Weapons = 0;
    int32 Quivers = 0;
    const auto LoadModel = [&](const FSoftObjectPath& Path)
    {
        if (Models.Contains(Path)) return;
        Models.Add(Path);
        const auto* Asset = Path.TryLoad();
        TestTrue(TEXT("외형 메시 · ") + Path.ToString(), Asset && (Asset->IsA<UStaticMesh>() || Asset->IsA<USkeletalMesh>()));
    };
    for (const auto& Item : Catalog)
    {
        const auto* Design = RunItemCatalog::FindEntry(Item.ItemId);
        const auto* Gun = RunFirearms::ByItem(Item.ItemId);
        if (!Gun && (!Design || Design->IconSource.IsNone())
            && RunItemHitRules::IconSource(Item.ItemId) == Item.ItemId) continue;
        ++Items;
        const auto Name = Item.ItemId.ToString();
        if (!TestTrue(Name + TEXT(" · 인벤토리 일러스트 표시"), RunItemPresentation::TrySetIllustration(Image.Get(), Item.ItemId, nullptr))) continue;
        const auto* Icon = Cast<UTexture2D>(Image->GetBrush().GetResourceObject());
        if (TestNotNull(Name + TEXT(" · 텍스처"), Icon)) Textures.Add(FSoftObjectPath(Icon));
        LoadModel(Item.Asset);
        for (const auto& Path : Item.ExtraVisualAssets) LoadModel(Path);
        if (!Item.Tags.HasTag(RunItemShopCatalog::GetWeaponTag())) continue;
        if (Item.Tags.HasTagExact(EquipmentCombatRules::QuiverTag))
        {
            ++Quivers;
            continue;
        }
        ++Weapons;
        TArray<FSoftObjectPath> Skills;
        RunWeaponActives::CollectPresentationAssets(Item.Tags, Skills);
        TestFalse(Name + TEXT(" · 무기 동작 연출"), Skills.IsEmpty());
        for (const auto& Path : Skills) Actions.AddUnique(Path);
        for (const auto& Path : Item.FixedSkills) Actions.AddUnique(Path);
        if (Gun)
        {
            EncounterPresentationAssets::Equipment(Item.Tags, Effects);
            TestTrue(Name + TEXT(" · 사격과 재장전 미리 읽기"), Effects.Contains(Gun->FireAnimation) && Effects.Contains(Gun->ReloadAnimation));
        }
    }
    TestTrue(TEXT("고유 장비와 특산·기념품 일러스트 462종 이상"), Items >= 462);
    TestTrue(TEXT("액티브 보유 무기 130종 이상"), Weapons >= 130);
    TestTrue(TEXT("화살통 21종 이상"), Quivers >= 21);
    for (const auto& Path : Actions)
    {
        const auto* Asset = Cast<USkillDefinitionDataAsset>(Path.TryLoad());
        if (!TestNotNull(TEXT("스킬 연출 · ") + Path.ToString(), Asset)) continue;
        FCombatRoundSkill Skill;
        FText Error;
        if (!Asset->ResolveRoundSkill(Skill, Error))
        {
            AddError(Path.ToString() + TEXT(" · ") + Error.ToString());
            continue;
        }
        CombatSkillPresentation::CollectAssetPaths(Skill, Effects);
    }
    for (const auto& Path : Effects) TestNotNull(TEXT("전투 연출 · ") + Path.ToString(), Path.TryLoad());
    AddInfo(FString::Printf(TEXT("장비 %d · 무기 %d · 화살통 %d · 아이콘 %d · 메시 %d · 기술 원본 %d · 연출 참조 %d"), Items, Weapons, Quivers, Textures.Num(), Models.Num(), Actions.Num(), Effects.Num()));
    return true;
}

#endif
