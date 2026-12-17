#include "UI/Gameplay/WheatShopArt.h"

#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Game/Run/RunItemShopTypes.h"
#include "ProjectA.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Theme/DemonicUITheme.h"

void WheatShopArt::SetTile(UImage* Image, int32 Index)
{
    static TWeakObjectPtr<UTexture2D> Atlas;
    if (!Atlas.IsValid()) Atlas = LoadObject<UTexture2D>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WheatField/T_WheatIcons.T_WheatIcons"));
    if (!Atlas.IsValid())
    {
        UE_LOG(LogProjectA, Warning, TEXT("황금밀밭 무기 상점 아이콘을 불러올 수 없습니다."));
        return;
    }
    // Each cell uses the same atlas in the editor and in live item rows.
    // 에디터와 실행 중 상품 행에서 같은 아이콘 시트를 사용합니다.
    const FVector2f Min(Index % 4 * 0.25f, Index / 4 * 0.25f);
    FSlateBrush Brush;
    Brush.SetResourceObject(Atlas.Get());
    Brush.SetImageSize(FVector2D(76.f, 76.f));
    Brush.DrawAs = ESlateBrushDrawType::Image;
    Brush.SetUVRegion(FBox2f(Min, Min + FVector2f(0.25f, 0.25f)));
    Image->SetBrush(Brush);
    Image->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void WheatShopArt::SetIcon(UImage* Image, const FRunItemDefinition& Item, const FRunWeaponRarityRule* Rarity)
{
    if (!Image || RunItemPresentation::TrySetIllustration(Image, Item.ItemId, Rarity)) return;
    static const FName IconTags[] =
    {
        TEXT("Item.Weapon.Sword"), TEXT("Item.Weapon.Shield"), TEXT("Item.Weapon.Bow"), TEXT("Item.Weapon.Dagger"),
        TEXT("Item.Weapon.StaffWand"), TEXT("Item.Weapon.Axe"), TEXT("Item.Weapon.MaceClub"), TEXT("Item.Weapon.Spear"),
        TEXT("Item.Armor.Head"), TEXT("Item.Armor.Body"), TEXT("Item.Armor.Hands"), TEXT("Item.Armor.Feet"), TEXT("Item.Accessory"), TEXT("Item.Weapon.ArrowBolt")
    };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(IconTags); ++Index)
    {
        if (!Item.Tags.HasTag(FGameplayTag::RequestGameplayTag(IconTags[Index], false))) continue;
        SetTile(Image, Index);
        return;
    }
    UDemonicUITheme::Get().SetItemIcon(Image, Item.Tags);
}

void WheatShopArt::SetEmptyIcon(UImage* Image, FName Slot)
{
    static const TMap<FName, int32> Tiles = {{TEXT("Weapon"), 0}, {TEXT("Shield"), 1}, {TEXT("Head"), 8}, {TEXT("Body"), 9}, {TEXT("Hands"), 10}, {TEXT("Feet"), 11}, {TEXT("Accessory"), 12}};
    if (const int32* Index = Tiles.Find(Slot)) SetTile(Image, *Index);
    else UDemonicUITheme::Get().SetEquipmentIcon(Image, Slot);
}
