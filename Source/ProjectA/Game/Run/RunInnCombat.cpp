#include "Game/Run/RunInnCombat.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunInnTypes.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemPassives.h"
#include "Game/Run/RunWeaponActives.h"
#include "GAS/CombatGameplayTags.h"

namespace
{
    bool IsInnOption(FGameplayTag Option, const TCHAR* Tag)
    {
        return Option.IsValid() && Option == FGameplayTag::RequestGameplayTag(Tag);
    }

    bool IsAccessoryPassive(FGameplayTag Tag)
    {
        return Tag.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Passive")))
            || Tag.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Hit")))
            || Tag.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Variant")));
    }
}

FGameplayTag RunInnCombat::WornSlot(const FRunPartyMember& Member, FGuid ItemId)
{
    if (!ItemId.IsValid()) return {};
    for (const FRunEquipmentSlot& Slot : Member.Equipment.Slots)
    {
        if (Member.Items.IsValidIndex(Slot.ItemIndex) && Member.Items[Slot.ItemIndex].ItemInstanceId == ItemId) return Slot.SlotTag;
    }
    return {};
}

bool RunInnCombat::TuneSlash(FCombatRoundSkill& Skill, FGameplayTag WeaponSlot, FGameplayTag Option)
{
    FCombatSkillVariant& Variant = Skill.Variant;
    if (!WeaponSlot.IsValid() || Skill.DamageWeaponSlot != WeaponSlot
        || !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Slash)
        || Variant.Shape != FGameplayTag::RequestGameplayTag(TEXT("Skill.Shape.Slash.Fan"))
        || Variant.AngleDegrees <= 0.f || Variant.AngleDegrees >= 360.f) return false;
    if (IsInnOption(Option, TEXT("Town.Guest.Tan.Wide")))
    {
        Variant.AngleDegrees = FMath::Min(360.f, Variant.AngleDegrees + 40.f);
        Variant.LengthCm *= 0.85f;
        Skill.HitRange *= 0.85f;
        return true;
    }
    if (!IsInnOption(Option, TEXT("Town.Guest.Tan.Sharp")) || Variant.AngleDegrees <= 25.f) return false;
    Variant.AngleDegrees -= 25.f;
    Variant.PowerScale *= 1.15f;
    return true;
}

bool RunInnCombat::CanTune(const FRunPartyMember& Member, const FRunItemDefinition& Item, FGameplayTag Option, FText& Description)
{
    Description = FText::GetEmpty();
    if (IsInnOption(Option, TEXT("Town.Guest.Eunha.Passive")) || IsInnOption(Option, TEXT("Town.Guest.Eunha.Base")))
    {
        if (!Item.Tags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Accessory")))) return false;
        const bool bWorn = WornSlot(Member, Item.ItemInstanceId).IsValid();
        if (bWorn == IsInnOption(Option, TEXT("Town.Guest.Eunha.Passive"))) return true;
        for (FGameplayTag Tag : Item.Tags) if (IsAccessoryPassive(Tag)) return true;
        return false;
    }
    const FGameplayTag Slot = WornSlot(Member, Item.ItemInstanceId);
    if (!Slot.IsValid()) return false;
    if (IsInnOption(Option, TEXT("Town.Guest.Isol.Loose")) || IsInnOption(Option, TEXT("Town.Guest.Isol.Tight")))
    {
        if (!Item.Tags.HasTag(RunItemCatalog::GetFeetTag())) return false;
        for (FGameplayTag Tag : Item.Tags)
        {
            const auto* Rule = RunItemPassives::Find(Tag);
            if (Rule && Rule->Cost > 0 && Rule->RangeCm > 0.f) return true;
        }
        return false;
    }
    if (!IsInnOption(Option, TEXT("Town.Guest.Tan.Wide")) && !IsInnOption(Option, TEXT("Town.Guest.Tan.Sharp"))) return false;
    TArray<FRunEquipmentVisual> Gear;
    TArray<FCombatRoundSkill> Skills;
    TSet<FSoftObjectPath> Replaced;
    FCombatRoundUnitView Unit;
    Unit.UnitId = 1;
    FText Error;
    if (!RunEquipmentRules::BuildVisuals(Member, Gear, Error, false) || !RunWeaponActives::Append(Gear, Unit, Skills, Replaced, Error, Member.TownGrowth.Effects)) return false;
    TArray<FString> Lines;
    for (FCombatRoundSkill& Skill : Skills)
    {
        const FCombatSkillVariant Before = Skill.Variant;
        if (!TuneSlash(Skill, Slot, Option)) continue;
        const FCombatSkillVariant& After = Skill.Variant;
        Lines.Add(FString::Printf(TEXT("%s %.0f° → %.0f° · %.2fm → %.2fm · 위력 %.1f%% → %.1f%%"), *Skill.Name.ToString(), Before.AngleDegrees, After.AngleDegrees,
            Before.LengthCm / 100.f, After.LengthCm / 100.f, Before.PowerScale * 100.f, After.PowerScale * 100.f));
    }
    Description = FText::FromString(FString::Join(Lines, TEXT("\n")));
    return !Lines.IsEmpty();
}

// Work on a combat copy. Inventory, trade locks, and possible plunder sources always use the original two items.
// 전투용 사본만 조정하며 보유품·거래 제한·약탈 후보는 두 원본을 그대로 사용합니다.
bool RunInnCombat::AccessoryLoadout(const FRunPartyMember& Member, const FRunInnSeat* Seat, FRunPartyMember& Out)
{
    if (!Seat || (!Seat->Is(TEXT("Town.Guest.Eunha.Passive")) && !Seat->Is(TEXT("Town.Guest.Eunha.Base")))) return false;
    const FGameplayTag Slot = WornSlot(Member, Seat->ItemId);
    if (!Slot.IsValid() || !Seat->OtherItemId.IsValid() || WornSlot(Member, Seat->OtherItemId).IsValid()) return false;
    const FRunItemDefinition* Bag = Member.Items.FindByPredicate([Seat](const FRunItemDefinition& Item) { return Item.ItemInstanceId == Seat->OtherItemId; });
    const int32 Index = Member.Items.IndexOfByPredicate([Seat](const FRunItemDefinition& Item) { return Item.ItemInstanceId == Seat->ItemId; });
    FText Ignored;
    if (!Bag || !Member.Items.IsValidIndex(Index)
        || !CanTune(Member, Member.Items[Index], Seat->Active, Ignored)
        || !CanTune(Member, *Bag, Seat->Active, Ignored)) return false;
    Out = Member;
    FRunItemDefinition& Worn = Out.Items[Index];
    if (Seat->Is(TEXT("Town.Guest.Eunha.Base")))
    {
        Worn.Stats = Bag->Stats;
        Worn.WeaponDamage = Bag->WeaponDamage;
        Worn.MagicDamage = Bag->MagicDamage;
        Worn.StatusPower = Bag->StatusPower;
        Worn.Armor = Bag->Armor;
    }
    else
    {
        const FGameplayTagContainer Original = Worn.Tags;
        for (FGameplayTag Tag : Original) if (IsAccessoryPassive(Tag)) Worn.Tags.RemoveTag(Tag);
        for (FGameplayTag Tag : Bag->Tags) if (IsAccessoryPassive(Tag)) Worn.Tags.AddTag(Tag);
    }
    return true;
}
