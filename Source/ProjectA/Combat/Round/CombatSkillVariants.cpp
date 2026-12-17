#include "Combat/Round/CombatSkillVariants.h"
#include "Combat/Library/CombatCollisionPolicy.h"
#include "AbilitySystemComponent.h"
#include "Combat/Library/CombatEffectLibrary.h"
#include "GAS/Effect/GE_Heal.h"
#include "GAS/Effect/GE_Damage.h"
#include "GAS/Effect/GE_Shield.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Components/CapsuleComponent.h"
#include "Components/LineBatchComponent.h"
#include "Engine/World.h"
#include "GAS/Attribute/AS_Unit.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunWeaponActives.h"
#include "Unit/UnitBase.h"

namespace
{
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipStarRobe, "Item.Variant.StarRobe");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipSnare, "Item.Variant.Snare");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipWatch, "Item.Variant.Watch");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipOffering, "Item.Variant.Offering");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipRally, "Item.Variant.Rally");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipMercy, "Item.Variant.Mercy");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipBridge, "Item.Variant.Bridge");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipHearth, "Item.Variant.Hearth");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipChime, "Item.Variant.Chime");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipCenser, "Item.Variant.Censer");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipReed, "Item.Variant.Reed");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipPair, "Item.Variant.Pair");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipQuiverFork, "Item.Variant.QuiverFork");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipRicochet, "Item.Variant.Ricochet");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipShot, "Item.Variant.Shot");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipVolley, "Item.Variant.Volley");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipFork, "Item.Variant.Fork");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipPierce, "Item.Variant.Pierce");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipChain, "Item.Variant.Chain");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipFan, "Item.Variant.Fan");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipBranch, "Item.Variant.Branch");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipBrooch, "Item.Variant.Brooch");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipLens, "Item.Variant.Lens");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipVolleyArc, "Item.Variant.VolleyArc");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipMonsoon, "Item.Variant.Monsoon");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipKite, "Item.Variant.Kite");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipBeacon, "Item.Variant.Beacon");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipFuse, "Item.Variant.Fuse");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipDuet, "Item.Variant.Duet");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipWeld, "Item.Variant.Weld");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipWisdom, "Item.Variant.Wisdom");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipHunter, "Item.Variant.Hunter");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipAcrobat, "Item.Variant.Acrobat");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipHunt, "Item.Variant.Hunt");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipIncense, "Item.Variant.Incense");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipEdge, "Item.Variant.Edge");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipRhythm, "Item.Variant.Rhythm");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(GroundCircle, "Skill.Shape.Area.Circle");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(GroundRectangle, "Skill.Shape.Area.Rectangle");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Returning, "Skill.Shape.Returning");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(SweepWeapon, "Item.Active.Sweep");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(BloodWeapon, "Item.Active.BloodSweep");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(FaultWeapon, "Item.Active.Fault");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(WindEdge, "Item.Slash.WindEdge");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Mill, "Item.Slash.Mill");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Furrow, "Item.Slash.Furrow");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(WideBlade, "Item.Slash.WideBlade");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(LongBlade, "Item.Slash.LongBlade");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Counterweight, "Item.Slash.Counterweight");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(FangSeal, "Item.Slash.FangSeal");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Reach, "Item.Slash.Reach");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Strike, "Skill.Active.Strike");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Sweep, "Skill.Active.Sweep");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(BloodSweep, "Skill.Active.BloodSweep");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(BloodEdge, "Skill.Active.BloodEdge");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Cleave, "Skill.Active.Cleave");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Fan, "Skill.Shape.Slash.Fan");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Circle, "Skill.Shape.Slash.Circle");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Rectangle, "Skill.Shape.Slash.Rectangle");

    void SetOriginalAttack(FCombatRoundSkill& Skill, FGameplayTag Action)
    {
        FCombatSkillVariant& Variant = Skill.Variant;
        Skill.EffectTags.AddTag(Action);
        Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Melee);
        Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Element_Physical);
        Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Damage);
        Skill.bUseEquippedWeaponDamage = true;
        if (Action == Strike) return;
        Skill.MPCost = 0;
        Skill.StatusApplications.Reset();
        if (Action == BloodSweep || Action == BloodEdge)
        {
            FCombatStatusApplication& Bleed = Skill.StatusApplications.AddDefaulted_GetRef();
            Bleed.Status = ProjectACombatTags::Status_Bleeding;
            Bleed.Value = 2;
        }
        if (Action == BloodEdge)
        {
            Skill.Name = FText::FromString(TEXT("선혈 베기"));
            Skill.CooldownSeconds = 3.f;
            Skill.bTargetOnly = true;
            Skill.EffectTags.RemoveTag(ProjectACombatTags::Skill_Shape_Slash);
            Skill.EffectTags.RemoveTag(ProjectACombatTags::Skill_Shape_Area);
            return;
        }
        Variant.MinimumTargets = 2;
        Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Shape_Slash);
        Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Shape_Area);
        if (Action == Cleave)
        {
            Skill.Name = FText::FromString(TEXT("바위 가르기"));
            Skill.CooldownSeconds = 4.f;
            Skill.WindupSeconds = 0.8f;
            Variant.Shape = Rectangle;
            Variant.LengthCm = 500.f;
            Variant.WidthCm = 160.f;
            Variant.PowerScale = 0.9f;
        }
        else
        {
            Skill.Name = FText::FromString(Action == BloodSweep ? TEXT("핏빛 휩쓸기") : TEXT("휩쓸기"));
            Skill.CooldownSeconds = Action == BloodSweep ? 3.6f : 3.5f;
            Variant.Shape = Fan;
            Variant.LengthCm = 250.f;
            Variant.AngleDegrees = 100.f;
            Variant.PowerScale = Action == BloodSweep ? 0.75f : 0.8f;
        }
        Skill.EffectTags.AddTag(Variant.Shape);
    }

    void ConvertToWindEdge(FCombatRoundSkill& Skill)
    {
        FCombatSkillVariant& Variant = Skill.Variant;
        if (Variant.Shape.IsValid()) Skill.EffectTags.RemoveTag(Variant.Shape);
        Skill.EffectTags.RemoveTag(ProjectACombatTags::Skill_Shape_Slash);
        Skill.EffectTags.RemoveTag(ProjectACombatTags::Skill_Shape_Area);
        Skill.EffectTags.RemoveTag(ProjectACombatTags::Skill_Attack_Melee);
        Skill.EffectTags.RemoveTag(FGameplayTag::RequestGameplayTag(TEXT("Attack.Close")));
        Skill.EffectTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Attack.Ranged")));
        Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Shape_Projectile);
        Skill.Kind = ECombatRoundSkillKind::Projectile;
        Skill.bTargetOnly = false;
        Skill.Approach = ECombatRoundApproach::None;
        Skill.ApproachAnimation = nullptr;
        Skill.bUseEffectCollision = false;
        Skill.bHoming = false;
        Skill.ProjectileSpeed = 1500.f;
        Skill.ProjectileRadius = 12.f;
        Skill.HitRange = 500.f;
        Skill.ProjectileLifetime = Skill.HitRange / Skill.ProjectileSpeed;
        Variant.Shape = ProjectACombatTags::Skill_Shape_Projectile;
        Variant.LengthCm = Skill.HitRange;
        Variant.AngleDegrees = 0.f;
        Variant.WidthCm = Skill.ProjectileRadius * 2.f;
        Variant.PierceCount = 1;
        Variant.PowerScale *= 0.8f;
    }

    void ModifyArea(FCombatRoundSkill& Skill, const FGameplayTagContainer& Equipment)
    {
        FCombatSkillVariant& Variant = Skill.Variant;
        const FGameplayTag OriginalShape = Variant.Shape;
        if (Equipment.HasTag(Mill)
            && (OriginalShape == Fan
                || Skill.EffectTags.HasTag(Strike)))
        {
            Variant.Shape = Circle;
            Variant.LengthCm = 200.f;
            Variant.AngleDegrees = 360.f;
            Variant.PowerScale *= 0.75f;
        }
        else if (Equipment.HasTag(Furrow) && OriginalShape == Fan)
        {
            Variant.Shape = Rectangle;
            Variant.LengthCm = 500.f;
            Variant.WidthCm = 160.f;
            Variant.AngleDegrees = 0.f;
            Variant.PowerScale *= 1.1f;
        }
        else if (Equipment.HasTag(WideBlade))
        {
            Variant.LengthCm -= 30.f;
            Variant.PowerScale *= 0.9f;
            if (OriginalShape == Fan) Variant.AngleDegrees += 40.f;
            else Variant.WidthCm += 80.f;
        }
        else if (Equipment.HasTag(LongBlade))
        {
            Variant.LengthCm += 100.f;
            if (OriginalShape == Fan) Variant.AngleDegrees -= 35.f;
            else Variant.WidthCm -= 40.f;
        }
        if (Equipment.HasTag(Counterweight))
        {
            Variant.LengthCm *= 1.2f;
            Variant.PowerScale *= 1.2f;
            Skill.CooldownSeconds += 0.8f;
        }
        if (Equipment.HasTag(Reach) && Variant.Shape != Rectangle)
        {
            if (Variant.Shape == Fan) Variant.AngleDegrees *= 1.25f;
            else Variant.LengthCm *= 1.25f;
            Variant.PowerScale *= 0.88f;
        }
        if (Equipment.HasTag(FangSeal))
        {
            if (Variant.Shape == Fan) Variant.AngleDegrees *= 0.6f;
            else if (Variant.Shape == Rectangle) Variant.WidthCm *= 0.6f;
            else Variant.LengthCm *= 0.75f;
            Variant.PowerScale *= 1.4f;
            Variant.MinimumTargets = 1;
        }
        if (Variant.Shape == Fan) Variant.AngleDegrees = FMath::Min(Variant.AngleDegrees, 180.f);
        if (OriginalShape.IsValid()) Skill.EffectTags.RemoveTag(OriginalShape);
        Skill.EffectTags.AddTag(Variant.Shape);
        Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Shape_Slash);
        Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Shape_Area);
        Skill.bUseEffectCollision = true;
        Skill.bTargetOnly = false;
        Skill.EffectTravel = FVector::ZeroVector;
        Skill.EffectOffset = FVector::ZeroVector;
        Skill.EffectHitDelaySeconds = 0.f;
        Skill.HitRange = Variant.LengthCm;
        Skill.EffectHalfExtent = FVector(Variant.LengthCm, Variant.Shape == Rectangle ? Variant.WidthCm * 0.5f : Variant.LengthCm, 100.f);
    }
}

UCombatSkillVariantSettings::UCombatSkillVariantSettings()
{
    const FString Prefix = TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/DrGame/SlashHitVFX/DA_DrGame_SlashHitVFX_Slash_");
    const auto BindSlash = [this, &Prefix](const FString& Suffix, FGameplayTag Tag)
    {
        ActionTags.Add(FSoftObjectPath(Prefix + Suffix + TEXT(".DA_DrGame_SlashHitVFX_Slash_") + Suffix), Tag);
    };
    BindSlash(TEXT("CurvedSword"), Sweep);
    BindSlash(TEXT("Reaper"), BloodSweep);
    BindSlash(TEXT("Katana"), BloodEdge);
    BindSlash(TEXT("Axe"), Cleave);
    ActionTags.Add(FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/BPDA_Strike.BPDA_Strike")), Strike);
    ActionTags.Add(FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/Weapons/DA_MeleeAttack.DA_MeleeAttack")), Strike);
}

bool CombatSkillVariants::Resolve(FCombatRoundSkill& Skill, const FSoftObjectPath& Asset, const TArray<FRunEquipmentVisual>& Equipment, int32 UnitId)
{
    if (Equipment.IsEmpty() || Skill.Variant.UnitId != INDEX_NONE) return false;
    const FGameplayTag* Action = GetDefault<UCombatSkillVariantSettings>()->ActionTags.Find(Asset);
    if (UnitId == INDEX_NONE) return false;
    if (Skill.Kind == ECombatRoundSkillKind::Projectile && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Projectile))
    {
        ApplyModifiers(Skill, Equipment, UnitId);
        return true;
    }
    if (!Action) return false;
    FGameplayTagContainer Tags;
    for (const FRunEquipmentVisual& Item : Equipment) Tags.AppendTags(Item.ItemTags);
    const bool bSweep = *Action == Sweep && Tags.HasTag(SweepWeapon);
    const bool bBlood = (*Action == BloodSweep
            || *Action == BloodEdge)
        && Tags.HasTag(BloodWeapon);
    const bool bCleave = *Action == Cleave && Tags.HasTag(FaultWeapon);
    const bool bStrike = *Action == Strike
        && (Tags.HasTag(Mill)
            || Tags.HasTag(WindEdge));
    if (!bSweep && !bBlood
        && !bCleave
        && !bStrike) return false;
    SetOriginalAttack(Skill, *Action);
    Skill.Variant.UnitId = UnitId;
    Skill.Variant.OriginalTags = Skill.EffectTags;
    if (*Action == BloodEdge)
    {
        ApplyModifiers(Skill, Equipment, UnitId);
        return true;
    }
    Skill.bUseWeaponTrace = false;
    Skill.bUseMeleeAreaCollision = false;
    Skill.bTargetOnly = false;
    Skill.MeleeArea = ESkillAreaType::Single;
    Skill.Approach = ECombatRoundApproach::Unit;
    Skill.Kind = ECombatRoundSkillKind::Melee;
    ApplyModifiers(Skill, Equipment, UnitId);
    return true;
}

void CombatSkillVariants::ApplyModifiers(FCombatRoundSkill& Skill, const TArray<FRunEquipmentVisual>& Equipment, int32 UnitId)
{
    FCombatSkillVariant& Variant = Skill.Variant;
    if (!Variant.Modifiers.IsEmpty()) return;
    Variant.UnitId = UnitId;
    if (Variant.OriginalTags.IsEmpty()) Variant.OriginalTags = Skill.EffectTags;
    FGameplayTagContainer& Tags = Variant.Modifiers;
    for (const FRunEquipmentVisual& Item : Equipment) Tags.AppendTags(Item.ItemTags);
    if (Variant.Shape == Fan || Variant.Shape == Rectangle
        || Skill.EffectTags.HasTag(Strike))
    {
        const bool bBlade = Skill.EffectTags.HasTag(Strike) || Variant.Shape == Fan;
        if (bBlade && Tags.HasTag(WindEdge)) ConvertToWindEdge(Skill);
        else if (Variant.Shape.IsValid() || Tags.HasTag(Mill)) ModifyArea(Skill, Tags);
    }
    if (Skill.Kind == ECombatRoundSkillKind::Melee && !CombatRoundRules::CanHitMultipleTargets(Skill)
        && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)
        && Tags.HasTag(EquipEdge))
    {
        Skill.HitRange += 60.f;
        Variant.PowerScale *= 0.92f;
    }
    const bool bStraight = Skill.Kind == ECombatRoundSkillKind::Projectile
        && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Projectile)
        && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Damage)
        && !Skill.bHoming;
    if (bStraight && Tags.HasTag(EquipVolleyArc)
        && Variant.ProjectileCount == 1)
    {
        Skill.EffectTags.RemoveTag(ProjectACombatTags::Skill_Shape_Projectile);
        Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Shape_Area);
        Skill.Kind = ECombatRoundSkillKind::GroundAttack;
        Skill.Approach = ECombatRoundApproach::None;
        Skill.ApproachAnimation = nullptr;
        Skill.bUseEffectCollision = true;
        Skill.bTargetOnly = false;
        Skill.EffectHitDelaySeconds = 0.6f;
        Variant.PierceCount = 0;
        Variant.ChainCount = 0;
        Variant.Shape = GroundCircle;
        Variant.LengthCm = 180.f;
        Variant.PowerScale *= 0.75f;
    }
    if ((Skill.Kind == ECombatRoundSkillKind::GroundAttack || Skill.Kind == ECombatRoundSkillKind::Melee)
        && Variant.Shape == GroundCircle
        && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Damage))
    {
        if (Tags.HasTag(Furrow))
        {
            Variant.Shape = GroundRectangle;
            Variant.LengthCm = 600.f;
            Variant.WidthCm = 160.f;
            Variant.AngleDegrees = 0.f;
            Variant.PowerScale *= 1.1f;
            Skill.EffectTags.RemoveTag(GroundCircle);
        }
        else
        {
            Variant.AngleDegrees = 360.f;
            if (Tags.HasTag(EquipStarRobe) && Skill.Kind == ECombatRoundSkillKind::GroundAttack
                && Skill.MPCost > 0
                && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic)) Variant.LengthCm *= 1.2f;
            if (Tags.HasTag(Reach))
            {
                Variant.LengthCm *= 1.25f;
                Variant.PowerScale *= 0.88f;
            }
        }
        if (Tags.HasTag(EquipMonsoon))
        {
            Variant.bPersistentArea = true;
            Variant.PowerScale *= 0.75f;
            Skill.EffectDuration = 3.f;
        }
        Skill.EffectTags.AddTag(Variant.Shape);
        Skill.EffectTravel = FVector::ZeroVector;
        Skill.EffectOffset = FVector::ZeroVector;
        Skill.EffectHalfExtent = FVector(Variant.LengthCm, Variant.LengthCm, 100.f);
        return;
    }
    if (Tags.HasTag(EquipWeld)
        && (Skill.MeleeStrikes.Num() == 2
            || Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Barrage"), false))))
    {
        Skill.MeleeStrikes.Reset();
        Variant.ProjectileCount = 1;
        Variant.PowerScale *= 1.8f;
    }
    if (!bStraight || Variant.bReturnOnly) return;
    if (Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Barrage"), false)) && Variant.ProjectileCount == 2)
    {
        Variant.bRepeatShot = true;
        Variant.ProjectileCount = 1;
    }
    if (Tags.HasTag(EquipKite) && Variant.ProjectileCount == 1
        && !Variant.bRepeatShot)
    {
        Skill.EffectTags.RemoveTag(ProjectACombatTags::Skill_Shape_Projectile);
        Skill.EffectTags.AddTag(Returning);
        Variant.Shape = Returning;
        Variant.LengthCm = 500.f;
        Variant.WidthCm = Skill.ProjectileRadius * 2.f;
        Variant.PierceCount = 0;
        Variant.ChainCount = 0;
        Variant.bFork = false;
        Variant.bReturnOnly = true;
        Variant.PowerScale *= Tags.HasTag(EquipAcrobat) ? 0.765f : 0.85f;
        Skill.bTargetOnly = false;
        return;
    }
    const float FlightDistance = Skill.ProjectileSpeed * Skill.ProjectileLifetime;
    const bool bArrow = Skill.AmmoCost > 0;
    const bool bPair = bArrow && Tags.HasTag(EquipPair);
    const bool bGlove = Tags.HasTag(EquipVolley);
    const bool bFan = Tags.HasTag(EquipFan);
    const int32 Added = FMath::Min(2, static_cast<int32>(bPair) + static_cast<int32>(bGlove) + (bFan ? 2 : 0));
    Variant.ProjectileCount = FMath::Min(5, Variant.ProjectileCount + Added);
    if (bPair) Variant.PowerScale *= 0.85f;
    if (bGlove) Variant.PowerScale *= 0.85f;
    if (bFan) Variant.PowerScale *= 0.75f;
    if (Tags.HasTag(EquipHunter)) Variant.SpreadDegrees *= 0.75f;
    if (Tags.HasTag(EquipLens)) Skill.ProjectileSpeed *= 1.35f;
    if (bArrow && Tags.HasTag(EquipShot)) Skill.ProjectileSpeed *= 1.15f;
    if (bArrow && Tags.HasTag(EquipReed))
    {
        ++Variant.PierceCount;
        Variant.FirstHitScale *= 0.9f;
    }
    if (Tags.HasTag(EquipPierce))
    {
        ++Variant.PierceCount;
        Variant.FirstHitScale *= 0.9f;
        Variant.PiercedHitScale *= 1.15f;
    }
    if (Tags.HasTag(EquipBrooch))
    {
        ++Variant.PierceCount;
        Skill.ProjectileSpeed *= 0.85f;
    }
    if (Tags.HasTag(EquipChain))
    {
        ++Variant.ChainCount;
        Variant.FirstHitScale *= 0.85f;
    }
    if (bArrow && Tags.HasTag(EquipRicochet))
    {
        Variant.ChainCount += 2;
        Variant.FirstHitScale *= 0.8f;
    }
    Skill.ProjectileLifetime = FlightDistance / Skill.ProjectileSpeed;
    Variant.PierceCount = FMath::Min(2, Variant.PierceCount);
    if (Tags.HasTag(EquipBranch))
    {
        Variant.ChainCount += Variant.PierceCount;
        Variant.PierceCount = 0;
    }
    Variant.ChainCount = FMath::Min(2, Variant.ChainCount);
    Variant.bFork |= Tags.HasTag(EquipFork)
        || (bArrow
            && Tags.HasTag(EquipQuiverFork));
    if (Variant.ProjectileCount > 1 || Variant.PierceCount > 0
        || Variant.ChainCount > 0
        || Variant.bFork) Skill.bTargetOnly = false;
}

const FCombatRoundSkill* CombatSkillVariants::Find(const TArray<FCombatRoundSkill>& Skills, FName SkillId, int32 UnitId)
{
    const FCombatRoundSkill* Shared = nullptr;
    for (const FCombatRoundSkill& Skill : Skills)
    {
        if (Skill.SkillId != SkillId) continue;
        if (Skill.Variant.UnitId == UnitId) return &Skill;
        if (Skill.Variant.UnitId == INDEX_NONE) Shared = &Skill;
    }
    return Shared;
}

bool CombatSkillVariants::Intersects(const FCombatSkillVariant& Variant, const FVector& LocalCenter, float Radius, float HalfHeight)
{
    if (!Variant.Shape.IsValid() || LocalCenter.ContainsNaN()) return false;
    // Project the capsule's rounded caps onto the attack's vertical interval before testing its footprint.
    // 타격의 높이 구간에 캡슐의 둥근 끝을 투영한 뒤 수평 교차를 검사합니다.
    const double ZGap = FMath::Max(0.0, FMath::Abs(LocalCenter.Z) - (100.0 + HalfHeight - Radius));
    const double RadiusSq = FMath::Square(static_cast<double>(Radius)) - FMath::Square(ZGap);
    if (RadiusSq < 0.0) return false;
    const double X = LocalCenter.X + (Variant.Shape == GroundRectangle ? Variant.LengthCm * 0.5 : 0.0);
    const double Y = FMath::Abs(LocalCenter.Y);
    const double Length = Variant.LengthCm;
    if (Variant.Shape == Rectangle || Variant.Shape == GroundRectangle
        || Variant.Shape == ProjectACombatTags::Skill_Shape_Projectile
        || Variant.Shape == Returning)
    {
        const double GapX = X - FMath::Clamp(X, 0.0, Length);
        const double GapY = FMath::Max(0.0, Y - Variant.WidthCm * 0.5);
        return GapX * GapX + GapY * GapY <= RadiusSq;
    }
    if (Variant.Shape == Fan)
    {
        double Sin;
        double Cos;
        FMath::SinCos(&Sin, &Cos, FMath::DegreesToRadians(Variant.AngleDegrees * 0.5));
        if (Y * Cos > X * Sin)
        {
            const double Along = FMath::Clamp(X * Cos + Y * Sin, 0.0, Length);
            return FMath::Square(X - Cos * Along) + FMath::Square(Y - Sin * Along) <= RadiusSq;
        }
    }
    else if (Variant.Shape != Circle && Variant.Shape != GroundCircle) return false;
    if (Variant.InnerRadiusCm > 0.f && LocalCenter.SizeSquared2D() < FMath::Square(Variant.InnerRadiusCm)) return false;
    return LocalCenter.SizeSquared2D() <= FMath::Square(Length + FMath::Sqrt(RadiusSq));
}

bool CombatSkillVariants::MeetsTargetRule(const FCombatRoundView& View, int32 SourceIndex, int32 TargetIndex, const FCombatRoundSkill& Skill, int32* OutHitCount)
{
    if (OutHitCount) *OutHitCount = 0;
    if (!View.Units.IsValidIndex(SourceIndex) || !View.Units.IsValidIndex(TargetIndex)) return false;
    if (!IsValid(View.Units[SourceIndex].Unit) || !IsValid(View.Units[TargetIndex].Unit)) return false;
    if (!RunWeaponActives::MeetsTargetRule(View, SourceIndex, TargetIndex, Skill)) return false;
    const AUnitBase* Caster = View.Units[SourceIndex].Unit;
    if (Skill.Variant.Modifiers.HasTag(EquipWisdom)
        && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic)
        && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Damage)
        && 2 * Caster->GetCurrentMP() >= Caster->GetMaxMP()
        && 2 * (Caster->GetCurrentMP() - Skill.MPCost) < Caster->GetMaxMP()) return false;
    const FCombatSkillVariant& Variant = Skill.Variant;
    if (!Variant.Shape.IsValid()) return true;
    if (Variant.Shape == ProjectACombatTags::Skill_Shape_Projectile && Variant.LengthCm <= 0.f) return true;
    AUnitBase* Source = View.Units[SourceIndex].Unit;
    AUnitBase* Target = View.Units[TargetIndex].Unit;
    UWorld* World = Source->GetWorld();
    if (!World) return false;
    const FVector Start = Source->GetActorLocation();
    const FVector Aim = Target->GetActorLocation();
    const FVector Direction = (Aim - Start).GetSafeNormal2D();
    FQuat Facing = Direction.IsNearlyZero() ? Source->GetActorQuat() : Direction.Rotation().Quaternion();
    const double Approach = Skill.Approach == ECombatRoundApproach::Unit ? FMath::Max(0.0, FVector::Dist2D(Start, Aim) - Skill.HitRange * 0.7f) : 0.0;
    FVector Origin = Skill.Kind == ECombatRoundSkillKind::GroundAttack ? Aim : Start + Direction * Approach;
    if (Skill.Kind == ECombatRoundSkillKind::Projectile)
    {
        Origin = LaunchOrigin(Skill, View.Units, Source, Aim);
        const FVector Axis = (Aim - Origin).GetSafeNormal2D();
        if (!Axis.IsNearlyZero()) Facing = Axis.Rotation().Quaternion();
    }
    const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(World, Source);
    const FCollisionResponseParams Responses = CombatCollisionPolicy::WorldResponses();
    const bool bUnbled = Skill.EffectTags.HasTag(BloodSweep);
    if (Variant.Shape == GroundCircle && Skill.Kind == ECombatRoundSkillKind::GroundAttack
        && World->LineTraceTestByChannel(Start, Aim, ECC_WorldDynamic, Params, Responses)) return false;
    const bool bCleave = Skill.EffectTags.HasTag(Cleave);
    bool bMainTargetHit = false;
    bool bShield = false;
    int32 Count = 0;
    for (const FCombatRoundUnitView& Candidate : View.Units)
    {
        if (!CombatSkillExecution::IsValidEffectTarget(Source, Candidate.Unit, Skill)) continue;
        UCapsuleComponent* Capsule = CombatCollisionPolicy::TargetCapsule(World, Source, Source->GetTeam(), Candidate.Unit);
        if (!Capsule) continue;
        const FVector Local = Facing.UnrotateVector(Capsule->GetComponentLocation() - Origin);
        if (!Intersects(Variant, Local, Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight())) continue;
        FVector Contact;
        if (Capsule->GetClosestPointOnCollision(Origin, Contact) < 0.f) continue;
        if (World->LineTraceTestByChannel(Origin, Contact, ECC_WorldDynamic, Params, Responses)) continue;
        if (bUnbled && CombatStatusRules::GetValue(Candidate.Statuses, ProjectACombatTags::Status_Bleeding) > 0) continue;
        if (Candidate.Unit == Target) bMainTargetHit = true;
        if (bCleave && Candidate.Unit->GetAttributeSet()
            && Candidate.Unit->GetAttributeSet()->GetShield() > 0.f) bShield = true;
        ++Count;
    }
    if (OutHitCount) *OutHitCount = Count;
    return bMainTargetHit
        && (bShield
            || Count >= Variant.MinimumTargets);
}

float CombatSkillVariants::DamageScale(const FCombatRoundSkill& Skill, const FCombatRoundUnitView& Target)
{
    float Scale = Skill.Variant.PowerScale;
    if (Skill.EffectTags.HasTag(Cleave) && Target.Unit->GetAttributeSet()
        && Target.Unit->GetAttributeSet()->GetShield() > 0.f) Scale *= 1.4f / 0.9f;
    if (Skill.EffectTags.HasTag(BloodEdge) && CombatStatusRules::GetValue(Target.Statuses, ProjectACombatTags::Status_Bleeding) > 0) Scale *= 1.2f;
    return Scale;
}

FVector CombatSkillVariants::LaunchOrigin(const FCombatRoundSkill& Skill, const TArray<FCombatRoundUnitView>& Units, AUnitBase* Source, FVector Aim)
{
    const FVector Origin = Source->GetActorLocation();
    if (!Skill.Variant.Modifiers.HasTag(EquipBeacon) || Skill.Variant.bReturnOnly) return Origin;
    const double Range = Skill.Variant.LengthCm > 0.f ? Skill.Variant.LengthCm : Skill.ProjectileSpeed * Skill.ProjectileLifetime;
    if (FVector::DistSquared2D(Origin, Aim) > FMath::Square(Range)) return Origin;
    UWorld* World = Source->GetWorld();
    const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(World, Source);
    const FCollisionResponseParams Responses = CombatCollisionPolicy::WorldResponses();
    if (World->LineTraceTestByChannel(Origin, Aim, ECC_WorldDynamic, Params, Responses)) return Origin;
    double Best = FMath::Square(Range);
    FVector Launch = Origin;
    for (const FCombatRoundUnitView& Other : Units)
    {
        if (!IsValid(Other.Unit) || Other.Unit == Source
            || !Other.Unit->IsUnitAlive()
            || Other.Unit->GetTeam() != Source->GetTeam()) continue;
        const FVector Location = Other.Unit->GetActorLocation();
        if (FVector::DistSquared2D(Origin, Location) > FMath::Square(400.0)) continue;
        if (FVector::DistSquared2D(Location, Aim) > Best) continue;
        if (World->LineTraceTestByChannel(Location, Aim, ECC_WorldDynamic, Params, Responses)) continue;
        Best = FVector::DistSquared2D(Location, Aim);
        Launch = Location;
    }
    return Launch;
}

bool CombatSkillVariants::CanOffer(const FCombatRoundSkill& Skill, bool bSelf, float HP, float MaxHP)
{
    return Skill.Variant.Modifiers.HasTag(EquipOffering)
        && !bSelf
        && Skill.MPCost > 0
        && HP - 8.f >= MaxHP * 0.4f
        && (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal)
            || Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Shield));
}

bool CombatSkillVariants::PayOffering(FState& State, const FCombatRoundSkill& Skill, FCombatRoundUnitView& Source)
{
    const UAS_Unit* Stats = Source.Unit->GetAttributeSet();
    if (!Stats || !Source.Unit->GetAbilitySystemComponent()) return false;
    if (!CanOffer(Skill, Source.Command.TargetUnitId == Source.UnitId, Stats->GetHP(), Stats->GetMaxHP())) return false;
    Source.Unit->GetAbilitySystemComponent()->SetNumericAttributeBase(UAS_Unit::GetHPAttribute(), Stats->GetHP() - 8.f);
    Source.HP = Stats->GetHP();
    State.bOffering = true;
    return true;
}

namespace
{
    bool NeedsAid(const AUnitBase* Unit, bool bShield)
    {
        const UAS_Unit* Stats = IsValid(Unit) ? Unit->GetAttributeSet() : nullptr;
        if (!Stats || !Unit->IsUnitAlive()) return false;
        return bShield ? Stats->GetShield() <= 0.f : Stats->GetHP() < Stats->GetMaxHP();
    }

    bool ClearPath(AUnitBase* Unit, const FVector& Origin, const FVector& Target)
    {
        UWorld* World = Unit->GetWorld();
        return World && !World->LineTraceTestByChannel(Origin, Target, ECC_WorldDynamic, CombatCollisionPolicy::WorldQuery(World, Unit), CombatCollisionPolicy::WorldResponses());
    }

    void ConvertToAid(const FCombatRoundUnitView& Source, FCombatRoundSkill& Skill)
    {
        float Power = Skill.Power;
        if (Source.Unit->CharacterEquipment)
        {
            const auto& Gear = Source.Unit->CharacterEquipment->GetEquipment();
            if (Skill.bUseEquippedWeaponDamage) EquipmentCombatRules::ResolveDamage(Gear, Skill.DamageWeaponSlot, Power);
            if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic))
            {
                for (const FRunEquipmentVisual& Item : Gear) Power = FMath::Max(Power, Item.MagicDamage);
            }
        }
        Skill.Power = FMath::Min(24.f, (Power + Source.Unit->GetAttackStatBonus(Skill.Variant.OriginalTags)) * Skill.Variant.PowerScale * 0.6f);
        Skill.Variant.PowerScale = 1.f;
        Skill.Variant.Shape = FGameplayTag();
        Skill.Variant.MinimumTargets = 1;
        Skill.Variant.bPersistentArea = false;
        Skill.Variant.ProjectileCount = 1;
        Skill.Variant.PierceCount = 0;
        Skill.Variant.ChainCount = 0;
        Skill.Variant.bFork = false;
        Skill.Variant.bReturnOnly = false;
        Skill.EffectTags.Reset();
        Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Effect_Heal);
        if (Skill.Variant.OriginalTags.HasTag(ProjectACombatTags::Skill_Attack_Magic)) Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Attack_Magic);
        Skill.EffectClass = UGE_Heal::StaticClass();
        Skill.StatusApplications.Reset();
        Skill.MeleeStrikes.Reset();
        Skill.Chain = FCombatChainSettings();
        Skill.Kind = ECombatRoundSkillKind::GroundAttack;
        Skill.TargetRule = ESkillTargetRule::AllyUnit;
        Skill.TargetLoss = ECombatRoundTargetLoss::Cancel;
        Skill.TargetTagQuery = FGameplayTagQuery();
        Skill.TargetRequiredTags.Reset();
        Skill.TargetBlockedTags.Reset();
        Skill.Approach = ECombatRoundApproach::None;
        Skill.bTargetOnly = true;
        Skill.bUseEquippedWeaponDamage = false;
        Skill.bUseWeaponTrace = false;
        Skill.bUseEffectCollision = true;
        Skill.EffectOffset = FVector::ZeroVector;
        Skill.EffectTravel = FVector::ZeroVector;
        Skill.EffectHalfExtent = FVector(75.f);
        Skill.EffectHitDelaySeconds = 0.f;
    }
}

void CombatSkillVariants::Prepare(FState& State, const FCombatRoundView& View, int32 SourceIndex, FCombatRoundSkill& Skill, int32& TargetId, FVector& Aim, double Now)
{
    const FCombatRoundUnitView& Source = View.Units[SourceIndex];
    const FVector Origin = Source.Unit->GetActorLocation();
    const FGameplayTagContainer& Tags = Skill.Variant.Modifiers;
    State.bFirstHit = true;
    State.WatchAt = -1.0;
    if (Tags.HasTag(EquipMercy) && Now >= State.MercyReady
        && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Damage))
    {
        float Lowest = 1.f;
        for (const FCombatRoundUnitView& Other : View.Units)
        {
            if (Other.bEnemy != Source.bEnemy || !NeedsAid(Other.Unit, false)) continue;
            const UAS_Unit* Stats = Other.Unit->GetAttributeSet();
            const float Fraction = Stats->GetHP() / Stats->GetMaxHP();
            if (Fraction >= Lowest || !ClearPath(Source.Unit, Origin, Other.Unit->GetActorLocation())) continue;
            Lowest = Fraction;
            TargetId = Other.UnitId;
            Aim = Other.Unit->GetActorLocation();
        }
        if (Lowest < 1.f)
        {
            ConvertToAid(Source, Skill);
            State.MercyReady = Now + 6.0;
        }
    }
    const bool bShield = Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Shield);
    if (bShield || Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal))
    {
        if (State.bOffering) Skill.Power *= 1.25f;
        State.bOffering = false;
        if (Tags.HasTag(EquipHearth))
        {
            Skill.Kind = ECombatRoundSkillKind::GroundAttack;
            Skill.Variant.Shape = GroundCircle;
            Skill.Variant.LengthCm = 200.f;
            Skill.Variant.AngleDegrees = 360.f;
            Skill.Variant.bPersistentArea = true;
            Skill.bTargetOnly = false;
            Skill.EffectDuration = 3.f;
            Skill.Power *= 0.55f;
            Skill.Variant.TargetLimit = 3;
        }
        else if (Tags.HasTag(EquipBridge))
        {
            double Best = FMath::Square(300.0);
            for (const FCombatRoundUnitView& Other : View.Units)
            {
                if (Other.bEnemy != Source.bEnemy || Other.UnitId == TargetId
                    || !NeedsAid(Other.Unit, bShield)) continue;
                const FVector Position = Other.Unit->GetActorLocation();
                const double Distance = FVector::DistSquared2D(Aim, Position);
                if (Distance > Best || FVector::DistSquared2D(Origin, Position) > FMath::Square(Skill.HitRange)) continue;
                if (!ClearPath(Source.Unit, Origin, Position)) continue;
                Skill.Variant.ExtraTargetId = Other.UnitId;
                Best = Distance;
            }
            if (Skill.Variant.ExtraTargetId != INDEX_NONE)
            {
                Skill.Kind = ECombatRoundSkillKind::GroundAttack;
                Skill.Variant.Shape = GroundCircle;
                Skill.Variant.LengthCm = 300.f;
                Skill.Variant.AngleDegrees = 360.f;
                Skill.bTargetOnly = false;
                Skill.Power *= 0.65f;
                Skill.Variant.TargetLimit = 2;
            }
        }
        return;
    }
    if (Skill.Kind == ECombatRoundSkillKind::Projectile && !Skill.Variant.bReturnOnly
        && Tags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Passive.Aim"), false))
        && Now - FMath::Max(static_cast<double>(Source.LastMovementSeconds), State.LastAim) >= 3.0)
    {
        if (Tags.HasTag(EquipBranch)) Skill.Variant.ChainCount = FMath::Min(2, Skill.Variant.ChainCount + 1);
        else Skill.Variant.PierceCount = FMath::Min(2, Skill.Variant.PierceCount + 1);
        Skill.bTargetOnly = false;
        State.LastAim = Now;
    }
    if (Tags.HasTag(EquipWisdom) && Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Bolt"), false))
        && Skill.Kind == ECombatRoundSkillKind::Projectile
        && !Skill.Variant.bReturnOnly
        && 2 * Source.Unit->GetCurrentMP() >= Source.Unit->GetMaxMP())
    {
        Skill.Variant.ChainCount = FMath::Min(2, Skill.Variant.ChainCount + 1);
        Skill.bTargetOnly = false;
    }
    if (Tags.HasTag(EquipRally) && Skill.Variant.Shape == GroundCircle)
    {
        double Best = FMath::Square(200.0);
        const FVector Initial = Aim;
        for (const FCombatRoundUnitView& Other : View.Units)
        {
            if (Other.bEnemy != Source.bEnemy || !IsValid(Other.Unit)
                || !Other.Unit->IsUnitAlive()) continue;
            const FVector Position = Other.Unit->GetActorLocation();
            const double Dist = FVector::DistSquared2D(Initial, Position);
            if (Dist > Best || FVector::DistSquared2D(Origin, Position) > FMath::Square(Skill.HitRange)) continue;
            if (!ClearPath(Source.Unit, Origin, Position)) continue;
            Aim = Position;
            Best = Dist;
            Skill.bTargetOnly = false;
        }
        if (!Initial.Equals(Aim))
        {
            Skill.Variant.LengthCm *= 1.2f;
            Skill.Variant.PowerScale *= 0.85f;
        }
    }
    if (FocusArea(Skill))
    {
        Skill.Variant.PowerScale *= 1.45f;
        Skill.Variant.TargetLimit = 1;
    }
    if (Tags.HasTag(EquipDuet)
        && (Skill.MeleeStrikes.Num() == 2
            || Skill.Variant.bRepeatShot))
    {
        double Best = FMath::Square(300.0);
        for (const FCombatRoundUnitView& Other : View.Units)
        {
            if (Other.UnitId == TargetId || !CombatSkillExecution::IsValidEffectTarget(Source.Unit, Other.Unit, Skill)) continue;
            const FVector Position = Other.Unit->GetActorLocation();
            const double Distance = FVector::DistSquared2D(Aim, Position);
            if (Distance > Best || !ClearPath(Source.Unit, Origin, Position)) continue;
            Skill.Variant.ExtraTargetId = Other.UnitId;
            Best = Distance;
        }
        if (Skill.Variant.ExtraTargetId != INDEX_NONE) Skill.Variant.PowerScale *= 1.2f;
    }
    if (Skill.EffectTags.HasTag(Cleave) && Skill.Variant.Shape == Rectangle
        && Now - FMath::Max(static_cast<double>(Source.LastMovementSeconds), State.LastCleave) >= 2.0)
    {
        Skill.Variant.WidthCm *= 1.3f;
        State.LastCleave = Now;
    }
}

bool CombatSkillVariants::WaitForCounter(FState& State, const FCombatRoundView& View, int32 SourceIndex, FCombatRoundSkill& Skill, int32& TargetId, FVector& Aim, double Now)
{
    if (!Skill.Variant.Modifiers.HasTag(EquipWatch) || !Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee)) return false;
    if (State.WatchAt < 0.0)
    {
        if (Now < State.WatchReady) return false;
        State.WatchAt = Now;
        State.WatchReady = Now + 5.0;
    }
    const FCombatRoundUnitView& Source = View.Units[SourceIndex];
    if (Source.LastDirectHitSeconds >= State.WatchAt)
    {
        for (const FCombatRoundUnitView& Candidate : View.Units)
        {
            if (Candidate.UnitId != Source.LastAttackerId || !CombatSkillExecution::IsValidEffectTarget(Source.Unit, Candidate.Unit, Skill)) continue;
            const FVector Origin = Source.Unit->GetActorLocation();
            const FVector Position = Candidate.Unit->GetActorLocation();
            if (FVector::DistSquared2D(Origin, Position) > FMath::Square(Skill.HitRange) || !ClearPath(Source.Unit, Origin, Position)) continue;
            Aim = Position;
            TargetId = Candidate.UnitId;
            Skill.Variant.PowerScale *= 1.3f;
            State.WatchAt = -1.0;
            return false;
        }
    }
    if (Now < State.WatchAt + 1.5) return true;
    Skill.Variant.PowerScale *= 0.7f;
    State.WatchAt = -1.0;
    return false;
}

bool CombatSkillVariants::PlantTrap(FState& State, const FCombatRoundSkill& Skill, FVector Location, double Now)
{
    if (!Skill.Variant.Modifiers.HasTag(EquipSnare)
        || Skill.Kind != ECombatRoundSkillKind::Projectile
        || Skill.Variant.bReturnOnly
        || State.SnareReady > Now) return false;
    State.TrapLocation = Location;
    State.TrapAt = Now + 0.5;
    State.SnareReady = Now + 6.0;
    State.TrapShot = Skill;
    State.TrapShot->Variant.PowerScale *= 1.15f;
    return true;
}

AUnitBase* CombatSkillVariants::Advance(FState& State, FCombatRoundView& View, int32 Index, double Now)
{
    AUnitBase* Source = View.Units[Index].Unit;
    if (!IsValid(Source) || !Source->IsUnitAlive())
    {
        State.TrapShot.Reset();
        State.Delayed.Reset();
        return nullptr;
    }
    for (int32 Pending = State.Delayed.Num() - 1; Pending >= 0; --Pending)
    {
        FDelayedHit& Hit = State.Delayed[Pending];
        FCombatRoundUnitView* Target = View.Units.FindByPredicate([&Hit](const FCombatRoundUnitView& Entry) { return Entry.UnitId == Hit.TargetId; });
        const bool bAlive = Target
            && IsValid(Target->Unit)
            && Target->Unit->IsUnitAlive();
        if (bAlive) Hit.Position = Target->Unit->GetActorLocation();
        if (Now < Hit.At) continue;
        if (Hit.Effect == ProjectACombatTags::Skill_Element_Fire)
        {
            for (FCombatRoundUnitView& Other : View.Units)
            {
                if (!IsValid(Other.Unit) || !Other.Unit->IsUnitAlive()
                    || Other.bEnemy == View.Units[Index].bEnemy) continue;
                const FVector Point = Other.Unit->GetActorLocation();
                if (FVector::DistSquared2D(Hit.Position, Point) > 40000.0 || !ClearPath(Source, Hit.Position, Point)) continue;
                UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Other.Unit, UGE_Damage::StaticClass(), Hit.Power, FGameplayTagContainer(Hit.Effect));
                Other.HP = Other.Unit->GetAttributeSet()->GetHP();
            }
        }
        else if (bAlive)
        {
            const bool bShield = Hit.Effect == ProjectACombatTags::Skill_Effect_Shield;
            const float Value = bShield ? FMath::Max(0.f, Hit.Power - Target->Unit->GetAttributeSet()->GetShield()) : Hit.Power;
            UClass* Effect = bShield ? UGE_Shield::StaticClass() : UGE_Heal::StaticClass();
            if (Value > 0.f) UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target->Unit, Effect, Value, FGameplayTagContainer(Hit.Effect));
            Target->HP = Target->Unit->GetAttributeSet()->GetHP();
        }
        State.Delayed.RemoveAtSwap(Pending);
    }
    if (!State.TrapShot.IsSet() || Now < State.TrapAt) return nullptr;
    if (Now > State.TrapAt + 3.0)
    {
        State.TrapShot.Reset();
        return nullptr;
    }
    AUnitBase* Trigger = nullptr;
    double Nearest = FMath::Square(300.0);
    for (const FCombatRoundUnitView& Other : View.Units)
    {
        if (!CombatSkillExecution::IsValidEffectTarget(Source, Other.Unit, *State.TrapShot)) continue;
        const FVector Point = Other.Unit->GetActorLocation();
        const double Distance = FVector::DistSquared2D(State.TrapLocation, Point);
        if (Distance > Nearest || !ClearPath(Source, State.TrapLocation, Point)) continue;
        Trigger = Other.Unit;
        Nearest = Distance;
    }
    return Trigger;
}

void CombatSkillVariants::BeforeHit(TMap<int32, FState>& States, FCombatRoundView& View, int32 SourceId, int32 TargetIndex, FCombatRoundSkill& Skill, double Now)
{
    if (Skill.Variant.UnitId == INDEX_NONE) return;
    FState& State = States.FindOrAdd(SourceId);
    const FGameplayTagContainer& Tags = Skill.Variant.Modifiers;
    FCombatRoundUnitView& Target = View.Units[TargetIndex];
    const bool bShield = Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Shield);
    if (bShield || Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal))
    {
        if (Tags.HasTag(EquipIncense))
        {
            Skill.Power *= 0.6f;
            const FGameplayTag Type = bShield ? ProjectACombatTags::Skill_Effect_Shield.GetTag() : ProjectACombatTags::Skill_Effect_Heal.GetTag();
            State.Delayed.Add({Target.UnitId, Target.Unit->GetActorLocation(), Now + 2.0, Skill.Power, Type});
        }
        return;
    }
    if (State.bFirstHit && Tags.HasTag(EquipShot)
        && Skill.AmmoCost > 0) Skill.Power += 2.f;
    if (State.bFirstHit && Tags.HasTag(EquipCenser)
        && Now >= State.CenserReady)
    {
        const int32 Burn = Skill.StatusApplications.IndexOfByPredicate([](const FCombatStatusApplication& Status) { return Status.Status == ProjectACombatTags::Status_Burning; });
        if (Burn != INDEX_NONE)
        {
            const float Power = 3.f * Skill.StatusApplications[Burn].Value;
            Skill.StatusApplications.RemoveAt(Burn);
            Skill.Power *= 0.8f;
            State.CenserReady = Now + 4.0;
            State.Delayed.Add({Target.UnitId, Target.Unit->GetActorLocation(), Now + 2.0, Power, ProjectACombatTags::Skill_Element_Fire});
        }
    }
    if (State.bFirstHit && Tags.HasTag(EquipHunt))
    {
        State.MarkPower = Skill.Power * 0.3f;
        State.MarkTarget = Target.UnitId;
        State.MarkUntil = Now + 4.0;
        Skill.Power -= State.MarkPower;
    }
    State.bFirstHit = false;
    for (auto& Pair : States)
    {
        FState& Ally = Pair.Value;
        if (Pair.Key == SourceId || Ally.MarkTarget != Target.UnitId
            || Now > Ally.MarkUntil) continue;
        Skill.Power += Ally.MarkPower * 2.f;
        Ally.MarkTarget = INDEX_NONE;
    }
}

bool CombatSkillVariants::FocusShock(const FCombatRoundSkill& Skill)
{
    return Skill.Variant.Modifiers.HasTag(EquipFuse);
}

bool CombatSkillVariants::FocusArea(const FCombatRoundSkill& Skill)
{
    return Skill.Variant.Modifiers.HasTag(EquipChime) && !Skill.Variant.bPersistentArea
        && Skill.bUseEffectCollision
        && Skill.Variant.Shape.IsValid();
}

bool CombatSkillVariants::LocksDirection(const FCombatRoundSkill& Skill)
{
    return Skill.Variant.Shape == Rectangle
        || (Skill.Kind == ECombatRoundSkillKind::GroundAttack
            && Skill.Variant.Shape.IsValid());
}

void CombatSkillVariants::Present(const FCombatRoundSkill& Skill, const AUnitBase* Unit, bool bImpact)
{
    const FCombatSkillVariant& Variant = Skill.Variant;
    if (!Variant.Shape.IsValid() || !Skill.bUseEffectCollision
        || Skill.Kind == ECombatRoundSkillKind::GroundAttack) return;
    if (!IsValid(Unit) || !Unit->GetWorld()
        || Unit->GetNetMode() == NM_DedicatedServer) return;
    const UWorld::ELineBatcherType Type = bImpact ? UWorld::ELineBatcherType::WorldPersistent : UWorld::ELineBatcherType::World;
    ULineBatchComponent* Batch = Unit->GetWorld()->GetLineBatcher(Type);
    if (!Batch) return;
    const FVector Floor = Unit->GetActorLocation() - FVector::UpVector * (Unit->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 4.f);
    const FTransform Transform(Unit->GetActorQuat(), Floor);
    const FLinearColor Color = Unit->GetTeam() == ETeam::Enemy ? FLinearColor(1.f, 0.16f, 0.06f) : FLinearColor(0.12f, 0.72f, 1.f);
    TArray<FBatchedLine, TInlineAllocator<76>> Lines;
    const auto Edge = [&](const FVector& A, const FVector& B)
    {
        Lines.Emplace(Transform.TransformPosition(A), Transform.TransformPosition(B), Color, bImpact ? 0.12f : 0.f, bImpact ? 3.f : 1.5f, 0);
    };
    if (Variant.Shape == Rectangle)
    {
        const FVector Side(0.f, Variant.WidthCm * 0.5f, 0.f);
        const FVector End(Variant.LengthCm, 0.f, 0.f);
        Edge(-Side, Side);
        Edge(Side, End + Side);
        Edge(End + Side, End - Side);
        Edge(End - Side, -Side);
    }
    else
    {
        const int32 Steps = FMath::CeilToInt(Variant.AngleDegrees / 5.f);
        FVector Previous = FVector::ZeroVector;
        for (int32 Step = 0; Step <= Steps; ++Step)
        {
            const float Angle = Variant.AngleDegrees * (static_cast<float>(Step) / Steps - 0.5f);
            const FVector Next = FVector(Variant.LengthCm, 0.f, 0.f).RotateAngleAxis(Angle, FVector::UpVector);
            if (Step > 0 || Variant.Shape == Fan) Edge(Previous, Next);
            Previous = Next;
        }
        if (Variant.Shape == Fan) Edge(Previous, FVector::ZeroVector);
    }
    Batch->DrawLines(Lines);
}
