#include "UI/Gameplay/InventoryWidget.h"

#include "Combat/Round/CombatItemPassives.h"
#include "Components/TextBlock.h"
#include "GAS/CombatGameplayTags.h"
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
    const float MagicDamage = EquipmentCombatRules::ChannelPower(Equipment, FGameplayTag(), ProjectACombatTags::Skill_Attack_Magic);
    const RunTownEffects::FRule Town = RunTownEffects::Combine(Member.TownGrowth.Effects);
    float Reduction = Town.Armor;
    int32 Ammo = 0;
    CombatItemPassives::FState Passives;
    for (const FRunEquipmentVisual& Item : Equipment)
    {
        Reduction += Item.Armor;
        Passives.Equip(Item.ItemTags);
        if (Item.SlotTag == URunEquipmentCatalog::GetWeaponSlot(1)) Ammo = FMath::Clamp(Item.GetRemainingAmmo(), 0, CombatRoundRules::MaximumAmmo);
    }
    const FRunEquipmentVisual* Fist = Equipment.FindByPredicate([](const FRunEquipmentVisual& Item) { return Item.ItemTags.HasTagExact(ProjectACombatTags::Skill_Town_Fist); });
    const float FistDamage = Fist ? Fist->WeaponDamage + EquipmentCombatRules::ChannelPower(Equipment, FGameplayTag(), ProjectACombatTags::Skill_Element_Physical) : 0.f;
    DetailMainDamage->SetText(Fist ? FText::Format(FText::FromString(TEXT("맨손 {0}")), FText::AsNumber(FistDamage)) : HandDamage(Equipment, 0));
    DetailOffDamage->SetText(HandDamage(Equipment, 1));
    DetailMagicDamage->SetText(FText::AsNumber(MagicDamage));
    DetailMeleeBonus->SetText(SignedBonus(Profile.Strength));
    DetailMagicBonus->SetText(SignedBonus(Profile.Intelligence));
    DetailAmmo->SetText(Ammo == CombatRoundRules::MaximumAmmo ? FText::FromString(TEXT("제한 없음")) : FText::AsNumber(Ammo));
    DetailReduction->SetText(FText::AsNumber(FMath::RoundToInt(Reduction)));
    // The saved layout still carries the old label; show the current stat name over it.
    // 저장된 배치에 예전 이름이 남아 있어 현재 능력치 이름으로 덮어씁니다.
    if (UTextBlock* Label = Cast<UTextBlock>(GetWidgetFromName(TEXT("ReductionLabel")))) Label->SetText(FText::FromString(TEXT("방어도")));

    // Use standard melee movement and only the permanent equipment bonus between battles.
    // 기본 근접 이동속도에 장비의 상시 보너스만 반영합니다.
    const float SpeedBonus = (1.f + FMath::Clamp(Passives.BaseSpeed, 0.f, 0.5f)) * (1.f + Town.MoveSpeed) - 1.f;
    const float Speed = CombatRoundRules::AttackMoveSpeed(FCombatRoundSkill{}, Profile.Agility) * (1.f + SpeedBonus);
    const FNumberFormattingOptions SpeedFormat = FNumberFormattingOptions().SetMaximumFractionalDigits(2);
    DetailMoveSpeed->SetText(FText::Format(FText::FromString(TEXT("{0} (+{1})")), FText::AsNumber(Speed, &SpeedFormat), FText::AsPercent(SpeedBonus)));

    const FRunItemStatBonus Bonus = RunEquipmentRules::StatBonuses(Member);
    DetailHealthBonus->SetText(FText::Format(FText::FromString(TEXT("{0}  /  {1}%")), SignedBonus(Bonus.MaxHP), SignedBonus(Bonus.MaxHPPercent)));
    DetailManaBonus->SetText(SignedBonus(Bonus.MaxMP));
    DetailStrengthBonus->SetText(SignedBonus(Bonus.Strength));
    DetailAgilityBonus->SetText(SignedBonus(Bonus.Agility));
    DetailIntelligenceBonus->SetText(SignedBonus(Bonus.Intelligence));
}
