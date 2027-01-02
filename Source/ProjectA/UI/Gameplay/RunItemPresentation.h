#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemShopTypes.h"
#include "Game/Run/RunWeaponSkillTypes.h"

class UImage;
class FSlateWindowElementList;
struct FSlateBrush;
class USkillDefinitionDataAsset;
struct FRunPartyMember;
struct FGameplayViewState;

namespace RunItemPresentation
{
    TArray<FText> Cargo(const FGameplayViewState& View, const FRunPartyMember& Member);
    void SetInscriptionBrush(FSlateBrush& Brush, const FRunItemDefinition& Item);
    int32 PaintInscription(const UImage* Icon, const FSlateBrush& Brush, FSlateWindowElementList& Elements, int32 Layer);
    struct FEquipmentComparison
    {
        FText Before;
        FText After;
        FText Warning;
    };

    // Compare a shop offer or the exact owned copy, including removal when TargetSlot is empty.
    // 상점 상품이나 보유한 사본의 교체 결과를 비교하며 대상 칸이 비어 있으면 장착 해제를 비교합니다.
    PROJECTA_API FEquipmentComparison CompareEquipment(const FRunPartyMember& Member, const FRunItemDefinition& Item, FGameplayTag TargetSlot, int32 ItemIndex = INDEX_NONE);

    struct FItemSkillDetails
    {
        FSoftObjectPath SkillAsset;
        FText Name;
        FText Description;
        FText Stats;
        FLinearColor Color = FLinearColor::White;
    };

    inline constexpr float IconSize = 44.f;
    void StreamCatalogIcon(UImage* Image, FName ItemId, const FGameplayTagContainer& Tags);
    bool TrySetIllustration(UImage* Image, FName ItemId, const FRunWeaponRarityRule* Rarity);
    void SetItemIcon(UImage* Image, const FRunItemDefinition& Item, const FRunWeaponRarityRule* Rarity = nullptr);
    FText SlotName(FGameplayTag Slot);
    const FRunWeaponRarityRule* FindRarity(const FRunItemDefinition& Item, const TArray<FRunWeaponRarityRule>& Rarities);
    // Localized display name of an item rarity rule; the single owner of the ItemRarity.<Tag>.Name key format.
    // 아이템 등급 규칙의 현지화 표시 이름이며 ItemRarity.<Tag>.Name 키 형식을 한 곳에서 관리합니다.
    FText RarityName(const FRunWeaponRarityRule& Rule);
    FText Name(const FRunItemDefinition& Item, const TArray<FRunWeaponRarityRule>& Rarities);
    // Item name without the rarity prefix, for narrow cards that show rarity through color.
    // 등급을 색으로 보여 주는 좁은 카드용 등급 접두어 없는 아이템 이름입니다.
    FText BaseName(const FRunItemDefinition& Item);
    FText SkillName(const USkillDefinitionDataAsset* Skill);
    FText SkillDescription(const USkillDefinitionDataAsset* Skill);
    PROJECTA_API FText GrantedSkills(const FRunItemDefinition& Item, bool bIncludeStats = true);
    FText Description(const FRunItemDefinition& Item);
    FText Tooltip(const FRunItemDefinition& Item, const TArray<FRunWeaponRarityRule>& Rarities);
    // Slot placement and ammo text shared by every item of the same equipment profile; excludes per-item weapon damage.
    // 같은 장비 프로필의 모든 아이템에 공통인 장착 위치·탄약 문구이며 아이템별 무기 피해량은 제외합니다.
    FText EquipmentSlotDescription(const FRunItemDefinition& Item);
    FText EquipmentDescription(const FRunItemDefinition& Item);
    FText EquipmentDetails(const FRunItemDefinition& Item);
    // Applied combat numbers and stat bonuses of an item, one line per group; empty when it has none.
    // 아이템에 적용되는 전투 수치와 능력치 보너스를 묶음별 한 줄로 표시하며 없으면 비어 있습니다.
    FText DesignStats(const FRunItemDefinition& Item);
    // Build display values during a view refresh, never from a hover tick or a new random selection.
    // hover Tick이나 새 추첨 대신 화면 갱신 시 표시할 값을 작성합니다.
    PROJECTA_API TArray<FItemSkillDetails> SkillDetails(const FRunItemDefinition& Item);
}
