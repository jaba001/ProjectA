#include "UI/Gameplay/InventoryWidget.h"

#include "Combat/Round/CombatItemPassives.h"
#include "Components/TextBlock.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"

namespace
{
    FText SignedBonus(float Value)
    {
        const FNumberFormattingOptions Format = FNumberFormattingOptions().SetAlwaysSign(Value > 0.f);
        return FText::AsNumber(Value, &Format);
    }

    FText HandDamage(const TArray<FRunEquipmentVisual>& Equipment, int32 Hand)
    {
        float Damage = 0.f;
        if (!EquipmentCombatRules::ResolveDamage(Equipment, URunEquipmentCatalog::GetWeaponSlot(Hand), Damage)) return FText::FromString(TEXT("—"));
        return FText::AsNumber(Damage);
    }
}

void UInventoryWidget::RefreshDetails(const FRunPartyMember& Member, const FRunPartyPortraitView& Profile, const TArray<FRunEquipmentVisual>& Equipment)
{
    float MagicDamage = 0.f;
    float Reduction = 0.f;
    int32 Ammo = 0;
    CombatItemPassives::FState Passives;
    for (const FRunEquipmentVisual& Item : Equipment)
    {
        MagicDamage = FMath::Max(MagicDamage, Item.MagicDamage);
        Reduction += Item.PhysicalReduction;
        Passives.Equip(Item.ItemTags);
        if (Item.SlotTag == URunEquipmentCatalog::GetWeaponSlot(1)) Ammo = FMath::Clamp(Item.AmmoCapacity, 0, CombatRoundRules::MaximumAmmo);
    }
    DetailMainDamage->SetText(HandDamage(Equipment, 0));
    DetailOffDamage->SetText(HandDamage(Equipment, 1));
    DetailMagicDamage->SetText(FText::AsNumber(MagicDamage));
    DetailMeleeBonus->SetText(SignedBonus(Profile.Strength));
    DetailMagicBonus->SetText(SignedBonus(Profile.Intelligence));
    DetailAmmo->SetText(Ammo == CombatRoundRules::MaximumAmmo ? FText::FromString(TEXT("제한 없음")) : FText::AsNumber(Ammo));
    DetailReduction->SetText(FText::AsPercent(FMath::Clamp(Reduction, -1.f, 0.9f)));

    // Use a unit base speed to show the agility multiplier independently of a skill's movement speed.
    // 기본 속도를 1로 두고 스킬별 이동 속도와 분리해 민첩에 따른 접근 배율을 표시합니다.
    FCombatRoundSkill Approach;
    Approach.Kind = ECombatRoundSkillKind::Melee;
    Approach.MoveSpeed = 1.f;
    DetailApproach->SetText(FText::Format(FText::FromString(TEXT("×{0}")), FText::AsNumber(CombatRoundRules::AttackMoveSpeed(Approach, Profile.Agility))));
    DetailWalkBonus->SetText(FText::AsPercent(FMath::Clamp(Passives.BaseSpeed, 0.f, 0.5f)));

    const FRunItemStatBonus Bonus = RunEquipmentRules::StatBonuses(Member);
    DetailHealthBonus->SetText(FText::Format(FText::FromString(TEXT("{0}  /  {1}%")), SignedBonus(Bonus.MaxHP), SignedBonus(Bonus.MaxHPPercent)));
    DetailManaBonus->SetText(SignedBonus(Bonus.MaxMP));
    DetailStrengthBonus->SetText(SignedBonus(Bonus.Strength));
    DetailAgilityBonus->SetText(SignedBonus(Bonus.Agility));
    DetailIntelligenceBonus->SetText(SignedBonus(Bonus.Intelligence));
}
