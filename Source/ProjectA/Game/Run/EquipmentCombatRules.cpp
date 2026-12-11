#include "Game/Run/EquipmentCombatRules.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunItemShopCatalog.h"

namespace EquipmentCombatRules
{
    UE_DEFINE_GAMEPLAY_TAG(CommonBowTag, "Item.Weapon.Bow.Common");
    UE_DEFINE_GAMEPLAY_TAG(QuiverTag, "Item.Weapon.ArrowBolt.Quiver");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(ShieldTag, "Item.Weapon.Shield");
}

UEquipmentCombatRules::UEquipmentCombatRules()
{
    ConditionalSkills.Add(FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/Weapons/DA_DoubleStrike.DA_DoubleStrike")));
    FEquipmentIntrinsicSkill& DaggerSkill = IntrinsicSkills.AddDefaulted_GetRef();
    DaggerSkill.ItemQuery = FGameplayTagQuery::MakeQuery_MatchTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Dagger")));
    DaggerSkill.Skill = ConditionalSkills[0];
    FEquipmentIntrinsicSkill& BowSkill = IntrinsicSkills.AddDefaulted_GetRef();
    BowSkill.ItemQuery = FGameplayTagQuery::MakeQuery_MatchTag(EquipmentCombatRules::CommonBowTag);
    BowSkill.Skill = FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/Weapons/DA_BowShot.DA_BowShot"));
    BasicWeaponAttacks.Add(FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/Weapons/DA_MeleeAttack.DA_MeleeAttack")));
    BasicWeaponAttacks.Add(FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_Strike.BPDA_Strike")));
}

TArray<FSoftObjectPath> EquipmentCombatRules::GetIntrinsicSkills(const FGameplayTagContainer& ItemTags)
{
    TArray<FSoftObjectPath> Skills;
    for (const FEquipmentIntrinsicSkill& Rule : GetDefault<UEquipmentCombatRules>()->IntrinsicSkills)
    {
        if (!Rule.ItemQuery.IsEmpty() && Rule.ItemQuery.Matches(ItemTags)) Skills.AddUnique(Rule.Skill);
    }
    return Skills;
}

bool EquipmentCombatRules::Matches(const TArray<FRunEquipmentVisual>& Equipment, const TArray<FCombatEquipmentRequirement>& Requirements)
{
    for (const FCombatEquipmentRequirement& Requirement : Requirements)
    {
        if (!Requirement.Slot.IsValid() || Requirement.ItemQuery.IsEmpty()) return false;
        const FRunEquipmentVisual* Item = Equipment.FindByPredicate([&Requirement](const FRunEquipmentVisual& Visual) { return Visual.SlotTag == Requirement.Slot; });
        if (!Item || !Requirement.ItemQuery.Matches(Item->ItemTags)) return false;
    }
    return true;
}

bool EquipmentCombatRules::IsDamageWeapon(const FGameplayTagContainer& ItemTags)
{
    return ItemTags.HasTag(RunItemShopCatalog::GetWeaponTag()) && !ItemTags.HasTag(ShieldTag) && !ItemTags.HasTag(QuiverTag);
}

bool EquipmentCombatRules::ResolveDamage(const TArray<FRunEquipmentVisual>& Equipment, FGameplayTag Slot, float& OutDamage)
{
    OutDamage = 0.f;
    int32 Count = 0;
    for (const FRunEquipmentVisual& Item : Equipment)
    {
        if (Item.SlotTag != URunEquipmentCatalog::GetWeaponSlot(0) && Item.SlotTag != URunEquipmentCatalog::GetWeaponSlot(1)) continue;
        if ((Slot.IsValid() && Item.SlotTag != Slot) || !IsDamageWeapon(Item.ItemTags)) continue;
        if (!FMath::IsFinite(Item.WeaponDamage)
            || Item.WeaponDamage < 0.f
            || Item.WeaponDamage > 1000000.f)
        {
            return false;
        }
        OutDamage += Item.WeaponDamage;
        ++Count;
    }
    if (Count == 0) return false;
    OutDamage /= Count;
    return true;
}
