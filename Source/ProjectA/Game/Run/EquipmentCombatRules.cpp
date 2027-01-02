#include "Game/Run/EquipmentCombatRules.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatStatusRules.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemPassives.h"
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

namespace EquipmentCombatRules
{
    static bool IsHandWeapon(const FRunEquipmentVisual& Item)
    {
        return (Item.SlotTag == URunEquipmentCatalog::GetWeaponSlot(0) || Item.SlotTag == URunEquipmentCatalog::GetWeaponSlot(1)) && IsDamageWeapon(Item.ItemTags);
    }
}

static float CollectChannelPower(const TArray<FRunEquipmentVisual>& Equipment, FGameplayTag Slot, FGameplayTag Channel, bool bSumWeapons)
{
    float Weapons = 0.f;
    float Others = 0.f;
    int32 Count = 0;
    for (const FRunEquipmentVisual& Item : Equipment)
    {
        const bool bWeapon = EquipmentCombatRules::IsHandWeapon(Item);
        float Value = 0.f;
        if (Channel == ProjectACombatTags::Skill_Element_Physical)
        {
            // Only design items author a physical value outside the hands; legacy and layer entries keep a default that is not a bonus.
            // 손 밖의 물리 수치는 기획 아이템만 작성하며, 기존 저장·추가 메시 항목의 기본값은 보너스가 아닙니다.
            if (bWeapon || Item.ItemTags.HasTag(RunItemCatalog::GetEquipmentTag())) Value = Item.WeaponDamage;
            if (bWeapon && Item.OpeningGold > 0)
            {
                const FGameplayTag Tag = RunItemPassives::Effect("TreasureBlade");
                const RunItemPassives::FRule* Rule = Item.ItemTags.HasTagExact(Tag) ? RunItemPassives::Find(Tag) : nullptr;
                if (Rule && Rule->Extra >= 1.f) Value += FMath::FloorToDouble(static_cast<double>(Item.OpeningGold) / Rule->Extra) * Rule->Amount;
            }
        }
        else if (Channel == ProjectACombatTags::Skill_Attack_Magic) Value = Item.MagicDamage;
        else if (const FRunItemStatusPower* Status = Item.StatusPower.FindByPredicate([Channel](const FRunItemStatusPower& Entry) { return Entry.Status == Channel; })) Value = Status->Value;
        if (!bWeapon)
        {
            Others += Value;
            continue;
        }
        if (Slot.IsValid() && Item.SlotTag != Slot) continue;
        Weapons += Value;
        ++Count;
    }
    return (Count > 0 && !bSumWeapons ? Weapons / Count : Weapons) + Others;
}

float EquipmentCombatRules::ChannelPower(const TArray<FRunEquipmentVisual>& Equipment, FGameplayTag Slot, FGameplayTag Channel)
{
    return CollectChannelPower(Equipment, Slot, Channel, false);
}

float EquipmentCombatRules::LessonPower(const TArray<FRunEquipmentVisual>& Equipment)
{
    const float Physical = CollectChannelPower(Equipment, FGameplayTag(), ProjectACombatTags::Skill_Element_Physical, true);
    const float Magic = CollectChannelPower(Equipment, FGameplayTag(), ProjectACombatTags::Skill_Attack_Magic, true);
    return FMath::Max(Physical, Magic);
}

bool EquipmentCombatRules::ResolveDamage(const TArray<FRunEquipmentVisual>& Equipment, FGameplayTag Slot, float& OutDamage)
{
    OutDamage = 0.f;
    bool bFound = false;
    for (const FRunEquipmentVisual& Item : Equipment)
    {
        if (!IsHandWeapon(Item) || (Slot.IsValid() && Item.SlotTag != Slot)) continue;
        if (!FMath::IsFinite(Item.WeaponDamage)
            || Item.WeaponDamage < 0.f
            || Item.WeaponDamage > 1000000.f)
        {
            return false;
        }
        bFound = true;
    }
    if (!bFound) return false;
    OutDamage = ChannelPower(Equipment, Slot, ProjectACombatTags::Skill_Element_Physical);
    return true;
}

void EquipmentCombatRules::AddStatusPower(const TArray<FRunEquipmentVisual>& Equipment, FCombatRoundSkill& Hit)
{
    for (const FGameplayTag& Status : CombatStatusRules::EquipmentStatuses())
    {
        const FCombatStatusScale* Scale = Hit.EquipmentStatusScales.FindByPredicate([&Status](const FCombatStatusScale& Entry) { return Entry.Status == Status; });
        const float Amount = ChannelPower(Equipment, Hit.DamageWeaponSlot, Status) * Hit.Variant.PowerScale * (Scale ? Scale->Scale : 1.f);
        if (!FMath::IsFinite(Amount) || Amount <= 0.f) continue;
        const int32 Value = FMath::Clamp(FMath::RoundToInt32(Amount), 1, 9999);
        FCombatStatusApplication* Existing = Hit.StatusApplications.FindByPredicate([&Status](const FCombatStatusApplication& Entry) { return Entry.Status == Status; });
        if (!Existing)
        {
            Existing = &Hit.StatusApplications.AddDefaulted_GetRef();
            Existing->Status = Status;
            Existing->Value = 0;
        }
        Existing->Value = FMath::Min(9999, Existing->Value + Value);
    }
}
