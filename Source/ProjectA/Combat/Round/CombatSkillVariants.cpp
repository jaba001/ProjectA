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
#include "Combat/Round/CombatSkillPresentation.h"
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
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipSilk, "Item.Variant.Silk");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipSleeve, "Item.Variant.Sleeve");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipKestrel, "Item.Variant.Kestrel");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(EquipWheel, "Item.Variant.Wheel");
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
        Skill.CooldownSeconds = RunWeaponActives::GetChargeSeconds(Action, Skill.CooldownSeconds);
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
            Skill.WindupSeconds = 0.8f;
            Variant.Shape = Rectangle;
            Variant.LengthCm = 500.f;
            Variant.WidthCm = 160.f;
            Variant.PowerScale = 0.9f;
        }
        else
        {
            Skill.Name = FText::FromString(Action == BloodSweep ? TEXT("핏빛 휩쓸기") : TEXT("휩쓸기"));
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

FText CombatSkillVariants::ModifierDescription(FGameplayTag Tag)
{
    // Describe the equipped modifier independently of the base action and the other gear.
    // 기본 액티브와 다른 부위의 장비에 관계없이 이 옵션 자체가 바꾸는 효과를 표시합니다.
    static const TMap<FGameplayTag, const TCHAR*> Descriptions =
    {
        {EquipStarRobe, TEXT("MP를 쓰는 지점 공격 주문의 원형 반경 +20%.")},
        {EquipSnare, TEXT("투사체 대신 발밑에 덫을 놓습니다. 0.5초 뒤부터 3초 안에 3m 이내에 보이는 가장 가까운 적에게 위력 115%로 한 번 발사합니다. 내부 쿨타임 6초.")},
        {EquipWatch, TEXT("근접 공격을 최대 1.5초 기다립니다. 그동안 직접 공격한 적이 사거리와 시야 안에 있으면 위력 130%로 반격하고, 기회가 없으면 원래 공격을 위력 70%로 사용합니다. 내부 쿨타임 5초.")},
        {EquipOffering, TEXT("다른 아군을 회복하거나 보호할 때 MP 대신 HP 8을 쓰고 위력 +25%. 지불 후 HP가 40% 미만이면 원래 MP를 사용합니다.")},
        {EquipRally, TEXT("원형 공격의 중심을 조준점에서 2m 안의 가장 가까운 아군에게 옮기면 반경 +20%, 위력 -15%. 사거리와 시야 안에 있는 아군만 선택합니다.")},
        {EquipMercy, TEXT("부상자가 있으면 공격을 회복으로 바꿔 시야 안에서 HP 비율이 가장 낮은 아군의 HP를 공격 위력의 60%만큼 회복합니다. 최대 24, 내부 쿨타임 6초.")},
        {EquipBridge, TEXT("지원 대상 3m 이내에 회복이나 보호막이 필요한 다른 아군이 있으면 둘에게 각각 위력 65%로 적용합니다. 사거리와 시야가 닿아야 합니다.")},
        {EquipHearth, TEXT("지원 대상의 위치에 3초간 반경 2m의 구호소를 만듭니다. 최대 3명에게 원래 회복량 또는 보호막의 55%씩 부여합니다.")},
        {EquipChime, TEXT("지속되지 않는 범위 공격을 적 하나에게 집중합니다. 위력 +45%.")},
        {EquipCenser, TEXT("첫 적중의 화상 부여를 2초 뒤 반경 2m의 폭발로 바꿉니다. 화염 피해는 화상 수치의 3배, 첫 타 위력 -20%. 내부 쿨타임 4초.")},
        {EquipReed, TEXT("직사 화살 관통 +1회. 첫 적중 피해 -10%.")},
        {EquipPair, TEXT("직사 화살 +1발. 화살 위력 -15%. 추가 탄약은 소모하지 않습니다.")},
        {EquipQuiverFork, TEXT("직사 화살이 관통을 마치면 시전당 한 번 두 갈래로 분열합니다. 갈라진 화살의 위력은 각각 55%입니다.")},
        {EquipRicochet, TEXT("직사 화살 연쇄 +2회. 첫 적중 피해 -20%.")},
        {EquipShot, TEXT("직사 화살 속도 +15%.")},
        {EquipVolley, TEXT("직사 투사체 +1개. 투사체 위력 -15%.")},
        {EquipFork, TEXT("직사 투사체가 관통을 마치면 시전당 한 번 두 갈래로 분열합니다. 갈라진 투사체의 위력은 각각 55%입니다.")},
        {EquipPierce, TEXT("직사 투사체 관통 +1회. 첫 적중 피해 -10%, 관통 후 피해 +15%.")},
        {EquipChain, TEXT("직사 투사체 연쇄 +1회. 적중한 지점에서 4m 안의 다른 적을 노립니다. 첫 적중 피해 -15%.")},
        {EquipFan, TEXT("직사 투사체 +2개. 투사체 위력 -25%.")},
        {EquipBranch, TEXT("직사 투사체의 관통을 같은 횟수의 연쇄로 바꿉니다. 총 연쇄는 최대 2회입니다.")},
        {EquipBrooch, TEXT("직사 투사체 관통 +1회. 투사체 속도 -15%.")},
        {EquipSilk, TEXT("탄약을 쓰지 않는 일반 직사 투사체 관통 +1회.")},
        {EquipSleeve, TEXT("탄약을 쓰지 않는 일반 직사 투사체 속도 +25%.")},
        {EquipKestrel, TEXT("산개 사격의 펼침각 +15도.")},
        {EquipWheel, TEXT("방패 투사체 연쇄 +1회.")},
        {EquipLens, TEXT("직사 투사체 속도 +35%. 4m 이상 떨어진 적에게 주는 직사 피해 +12%.")},
        {EquipVolleyArc, TEXT("단발 직사 공격을 0.6초 뒤 조준점을 때리는 반경 1.8m의 원형 공격으로 바꿉니다. 위력 75%, 관통과 연쇄는 사라집니다.")},
        {EquipMonsoon, TEXT("원형 지점 공격의 범위가 3초간 남습니다. 위력은 75%이며 같은 적은 한 번만 맞습니다.")},
        {EquipKite, TEXT("단발 직사 투사체가 5m를 날아간 뒤 돌아오며 피해를 줍니다. 위력 85%. 관통·연쇄·분열은 사라집니다.")},
        {EquipBeacon, TEXT("자신과 4m 이내인 아군 중 목표에 가장 가까운 아군의 위치에서 투사체를 발사합니다. 위력 -10%. 사거리나 시야가 닿지 않으면 원래대로 발사합니다.")},
        {EquipDuet, TEXT("쌍타나 연사의 두 번째 타격을 첫 표적 3m 안의 다른 적에게 돌릴 수 있으면 두 타격 모두 위력 +20%.")},
        {EquipWeld, TEXT("두 번 때리는 근접 공격이나 연사를 한 번으로 합쳐 한 타의 180% 위력으로 공격합니다.")},
        {EquipWisdom, TEXT("MP가 절반 이상이면 마력탄 연쇄 +1회. 이때 MP를 절반 미만으로 낮추는 공격 주문은 사용하지 않습니다.")},
        {EquipHunter, TEXT("직사 투사체의 펼침각 -25%. 발사 지점에서 첫 표적까지 거리가 2m 이하면 피해 +30%, 4m를 넘으면 피해 -20%.")},
        {EquipAcrobat, TEXT("돌아오는 투사체의 충돌 반경 +0.35m, 피해 -10%.")},
        {EquipHunt, TEXT("첫 적중 위력의 30%를 보류합니다. 4초 안에 다른 아군이 같은 적을 맞히면 보류량의 두 배를 그 공격에 더합니다.")},
        {EquipIncense, TEXT("회복과 보호막을 위력 60%로 적용하고 2초 뒤 다시 적용합니다. 보호막은 부족한 양만 보충합니다.")},
        {EquipEdge, TEXT("근접 단일 공격의 사거리 +0.6m, 위력 -8%.")},
        {WindEdge, TEXT("타격과 부채꼴 참격을 사거리 5m의 직사 투사체로 바꿉니다. 위력 80%, 관통 1회.")},
        {Mill, TEXT("타격과 부채꼴 참격을 자신 중심 반경 2m의 원형 근접 공격으로 바꿉니다. 위력 75%.")},
        {Furrow, TEXT("부채꼴 참격과 원형 지점 공격을 폭 1.6m의 직선 공격으로 바꿉니다. 길이는 각각 5m와 6m, 위력 +10%.")},
        {WideBlade, TEXT("부채꼴 참격의 전체각 +40° 또는 직선 참격의 폭 +0.8m. 반경 또는 길이 -0.3m, 위력 -10%.")},
        {LongBlade, TEXT("참격의 반경 또는 길이 +1m. 부채꼴 전체각 -35° 또는 직선 폭 -0.4m.")},
        {Counterweight, TEXT("참격의 반경 또는 길이 +20%, 위력 +20%. 해당 액티브 충전 시간 +0.8초.")},
        {FangSeal, TEXT("참격이 적 한 명부터 발동하고 위력 +40%. 부채꼴 전체각 또는 직선 폭 -40%, 원형 참격 반경 -25%.")},
        {Reach, TEXT("부채꼴 참격의 전체각과 원형 공격의 반경 +25%. 해당 공격 위력 -12%.")}
    };
    const TCHAR* const* Text = Descriptions.Find(Tag);
    return Text ? FText::FromString(*Text) : FText::GetEmpty();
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
    if (Skill.bUseEffectCollision) Skill.Vfx.RelativeTransform.AddToTranslation(Skill.EffectOffset);
    Skill.bUseWeaponTrace = false;
    Skill.bUseMeleeAreaCollision = false;
    Skill.bTargetOnly = false;
    Skill.MeleeArea = ESkillAreaType::Single;
    Skill.Approach = ECombatRoundApproach::Unit;
    Skill.Kind = ECombatRoundSkillKind::Melee;
    ApplyModifiers(Skill, Equipment, UnitId);
    return true;
}

// Evaluate the resolved action, including transformations that replace the projectile or support target.
// 투사체나 지원 대상을 바꾼 효과까지 적용된 최종 스킬을 평가합니다.
bool CombatSkillVariants::CanModify(FGameplayTag Modifier, const FCombatRoundSkill& Skill, FString& Requirement)
{
    using namespace ProjectACombatTags;
    const FCombatSkillVariant& Variant = Skill.Variant;
    const FGameplayTagContainer& Effects = Skill.EffectTags;
    const bool bAid = Effects.HasTag(Skill_Effect_Heal) || Effects.HasTag(Skill_Effect_Shield);
    const bool bArrow = Skill.AmmoCost > 0;
    const bool bStraight = Skill.Kind == ECombatRoundSkillKind::Projectile
        && Effects.HasTag(Skill_Shape_Projectile)
        && Effects.HasTag(Skill_Effect_Damage)
        && !Skill.bHoming && !Variant.bReturnOnly;
    const auto Needs = [&Requirement](bool bMatch, const TCHAR* Text)
    {
        Requirement = Text;
        return bMatch;
    };
    const bool bBlade = Variant.OriginalTags.HasTag(Strike) || Variant.OriginalTags.HasTag(Fan);
    const bool bSlash = Variant.Shape == Fan || Variant.Shape == Rectangle;
    if (Modifier == WindEdge || Modifier == Mill) return Needs(bBlade, TEXT("타격·부채꼴 참격 필요"));
    if (Modifier == Furrow) return Needs(Variant.OriginalTags.HasTag(Fan) || Variant.Shape == GroundRectangle, TEXT("부채꼴 참격·원형 지점 공격 필요"));
    if (Modifier == WideBlade || Modifier == LongBlade) return Needs(bSlash, TEXT("부채꼴·직선 참격 필요"));
    if (Modifier == Counterweight || Modifier == FangSeal) return Needs(bSlash || Variant.Shape == Circle, TEXT("범위 참격 필요"));
    if (Modifier == Reach)
    {
        const bool bArea = Variant.Shape == Fan || Variant.Shape == Circle
            || Variant.Shape == GroundCircle;
        return Needs(bArea, TEXT("부채꼴·원형 공격 필요"));
    }
    if (Modifier == EquipBridge && Variant.Modifiers.HasTag(EquipHearth)) return Needs(false, TEXT("구호소 효과가 먼저 적용됨"));
    if (Modifier == EquipBridge || Modifier == EquipIncense
        || Modifier == EquipHearth) return Needs(bAid, TEXT("회복·보호막 스킬 필요"));
    if (Modifier == EquipOffering) return Needs(bAid && Skill.MPCost > 0, TEXT("MP를 쓰는 지원 스킬 필요"));
    if (Modifier == EquipShot) return Needs(bArrow, TEXT("화살을 쓰는 스킬 필요"));
    if (Modifier == EquipPair || Modifier == EquipReed
        || Modifier == EquipQuiverFork || Modifier == EquipRicochet) return Needs(bStraight && bArrow, TEXT("직사 화살 필요"));
    if (Modifier == EquipSleeve || Modifier == EquipSilk)
    {
        const bool bThrown = bStraight && !bArrow
            && Effects.HasTag(Skill_Element_Physical);
        return Needs(bThrown, TEXT("일반 피해 투척 스킬 필요"));
    }
    if (Modifier == EquipWheel) return Needs(bStraight && Effects.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Power.Shield"), false)), TEXT("방패 투척 필요"));
    if (Modifier == EquipKestrel) return Needs(bStraight && Effects.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Scatter"), false)), TEXT("산개 사격 필요"));
    if (Modifier == EquipWatch) return Needs(Effects.HasTag(Skill_Attack_Melee), TEXT("근접 공격 필요"));
    if (Modifier == EquipEdge) return Needs(Skill.Kind == ECombatRoundSkillKind::Melee && !CombatRoundRules::CanHitMultipleTargets(Skill), TEXT("근접 단일 공격 필요"));
    if (Modifier == EquipAcrobat || Modifier == EquipKite) return Needs(Variant.bReturnOnly, TEXT("왕복 투사체 필요"));
    if (Modifier == EquipVolleyArc) return Needs(Variant.OriginalTags.HasTag(Skill_Shape_Projectile) && Variant.Shape == GroundCircle, TEXT("단발 직사 필요"));
    if (Modifier == EquipMonsoon || Modifier == EquipRally) return Needs(Variant.Shape == GroundCircle, TEXT("원형 범위 공격 필요"));
    if (Modifier == EquipStarRobe)
    {
        const bool bSpell = Variant.Shape == GroundCircle && Skill.Kind == ECombatRoundSkillKind::GroundAttack
            && Skill.MPCost > 0 && Effects.HasTag(Skill_Attack_Magic);
        return Needs(bSpell, TEXT("MP를 쓰는 원형 지점 주문 필요"));
    }
    if (Modifier == EquipChime) return Needs(FocusArea(Skill), TEXT("지속형이 아닌 범위 공격 필요"));
    if (Modifier == EquipDuet) return Needs(Skill.MeleeStrikes.Num() == 2 || Variant.bRepeatShot, TEXT("분리된 두 타격 필요"));
    if (Modifier == EquipWeld)
    {
        // The two hit entries are merged before this preview. The dual strike tag remains on both dagger skills.
        // 미리보기 전 두 타격이 합쳐져도 쌍수 단검 스킬 두 종류 모두 쌍수 태그가 남습니다.
        const bool bPair = Effects.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Attack.DualStrike")))
            || Effects.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Barrage")));
        return Needs(bPair, TEXT("쌍수 타격·연사 필요"));
    }
    if (Modifier == EquipWisdom) return Needs(Effects.HasTag(Skill_Attack_Magic), TEXT("공격 주문 필요"));
    if (Modifier == EquipCenser)
    {
        return Needs(Skill.StatusApplications.ContainsByPredicate([](const FCombatStatusApplication& Status) { return Status.Status == Status_Burning; }), TEXT("기본 화상 부여 필요"));
    }
    if (Modifier == EquipMercy || Modifier == EquipHunt
        || Modifier == EquipFuse) return Needs(Effects.HasTag(Skill_Effect_Damage), TEXT("직접 피해 스킬 필요"));
    if (Modifier == EquipRhythm)
    {
        const bool bMultiple = Skill.MeleeStrikes.Num() > 1 || Variant.bRepeatShot
            || Variant.ProjectileCount > 1;
        return Needs(bMultiple, TEXT("같은 적에게 여러 번 적중하는 스킬 필요"));
    }
    if (Modifier == EquipSnare || Modifier == EquipBeacon) return Needs(Skill.Kind == ECombatRoundSkillKind::Projectile && !Variant.bReturnOnly, TEXT("편도 투사체 필요"));
    if (Modifier == EquipVolley || Modifier == EquipFork
        || Modifier == EquipPierce || Modifier == EquipChain
        || Modifier == EquipFan || Modifier == EquipBranch
        || Modifier == EquipBrooch || Modifier == EquipLens
        || Modifier == EquipHunter) return Needs(bStraight, TEXT("직사 투사체 필요"));
    return false;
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
    if (Tags.HasTag(EquipKestrel) && Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Scatter"), false))) Variant.SpreadDegrees += 15.f;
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
    // A thrown blade is a physical straight projectile that spends no ammunition.
    // 던지는 칼날은 탄약을 쓰지 않는 물리 직사 투사체입니다.
    const bool bThrown = !bArrow && Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Element_Physical);
    if (bThrown && Tags.HasTag(EquipSilk)) ++Variant.PierceCount;
    if (bThrown && Tags.HasTag(EquipSleeve)) Skill.ProjectileSpeed *= 1.25f;
    // A shield projectile is the thrown skill that takes its power from the shield.
    // 방패 투사체는 방패에서 위력을 얻는 투척 스킬입니다.
    if (Tags.HasTag(EquipWheel) && Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Power.Shield"), false))) ++Variant.ChainCount;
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
    // The HP price is a cost, not a hit: write the attribute directly so no damage effect, hit reaction or shield runs. CanOffer keeps it non-lethal.
    // HP 지불은 피격이 아닌 비용이므로 피해 효과·피격 반응·보호막이 개입하지 않게 능력치를 직접 씁니다. CanOffer가 치사를 막습니다.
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
            if (Skill.EffectTags.HasTagExact(ProjectACombatTags::Skill_Town_Lesson)) Power = EquipmentCombatRules::LessonPower(Gear);
            else if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Magic))
            {
                Power = FMath::Max(Power, EquipmentCombatRules::ChannelPower(Gear, Skill.DamageWeaponSlot, ProjectACombatTags::Skill_Attack_Magic));
            }
        }
        Skill.Power = FMath::Min(24.f, (Power + Source.Unit->GetAttackStatBonus(Skill.Variant.OriginalTags)) * Skill.Variant.PowerScale * 0.6f);
        Skill.Variant.PowerScale = 1.f;
        Skill.Variant.Shape = FGameplayTag();
        Skill.Variant.InnerRadiusCm = 0.f;
        Skill.Variant.MinimumTargets = 1;
        Skill.Variant.bPersistentArea = false;
        Skill.Variant.ProjectileCount = 1;
        Skill.Variant.PierceCount = 0;
        Skill.Variant.ChainCount = 0;
        Skill.Variant.bFork = false;
        Skill.Variant.bReturnOnly = false;
        // A converted chain has no beam segment. Only its impact plays on each ally receiving aid.
        // 회복으로 전환한 연쇄에는 연결 구간이 없으므로 각 회복 대상에 적중 효과만 재생합니다.
        if (CombatRoundRules::UsesChain(Skill) && CombatSkillPresentation::HasAny(Skill.ImpactVfx)) Skill.Vfx = FCombatSkillVfx();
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
            constexpr float Radius = 200.f;
            Source->MulticastSkillFootprint(FCombatSkillFootprint::MakeCircle(Radius), Hit.Position);
            for (FCombatRoundUnitView& Other : View.Units)
            {
                if (!IsValid(Other.Unit) || !Other.Unit->IsUnitAlive()
                    || Other.bEnemy == View.Units[Index].bEnemy) continue;
                const FVector Point = Other.Unit->GetActorLocation();
                if (FVector::DistSquared2D(Hit.Position, Point) > FMath::Square(Radius) || !ClearPath(Source, Hit.Position, Point)) continue;
                UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Other.Unit, UGE_Damage::StaticClass(), Hit.Power, FGameplayTagContainer(Hit.Effect), Hit.Action, false, {ECombatReportOrigin::Skill, Hit.SkillId});
                Other.HP = Other.Unit->GetAttributeSet()->GetHP();
            }
        }
        else if (bAlive)
        {
            const bool bShield = Hit.Effect == ProjectACombatTags::Skill_Effect_Shield;
            const float Value = bShield ? FMath::Max(0.f, Hit.Power - Target->Unit->GetAttributeSet()->GetShield()) : Hit.Power;
            UClass* Effect = bShield ? UGE_Shield::StaticClass() : UGE_Heal::StaticClass();
            if (Value > 0.f) UCombatEffectLibrary::ApplyTaggedEffectToUnit(Source, Target->Unit, Effect, Value, FGameplayTagContainer(Hit.Effect), Hit.Action, false, {ECombatReportOrigin::Skill, Hit.SkillId});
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
            State.Delayed.Add({Target.UnitId, Target.Unit->GetActorLocation(), Now + 2.0, Skill.Power, Type, Skill.Name, Skill.SkillId});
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
            State.Delayed.Add({Target.UnitId, Target.Unit->GetActorLocation(), Now + 2.0, Power, ProjectACombatTags::Skill_Element_Fire, Skill.Name, Skill.SkillId});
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

FCombatSkillFootprint FCombatSkillFootprint::MakeCircle(float Radius)
{
    FCombatSkillFootprint Result;
    Result.HalfExtent = FVector2D(Radius, Radius);
    Result.AngleDegrees = 360.f;
    return Result;
}

FCombatSkillFootprint FCombatSkillFootprint::FromSkill(const FCombatRoundSkill& Skill)
{
    FCombatSkillFootprint Result;
    if (!Skill.bUseEffectCollision || !Skill.EffectTravel.IsZero()) return Result;
    const FCombatSkillVariant& Variant = Skill.Variant;
    if (!Variant.Shape.IsValid())
    {
        if (!CombatRoundRules::CanHitMultipleTargets(Skill) || CombatRoundRules::UsesChain(Skill)) return Result;
        if (Skill.bEffectSphere) return MakeCircle(Skill.EffectHalfExtent.X);
        Result.HalfExtent = FVector2D(Skill.EffectHalfExtent);
        return Result;
    }
    // Use the prepared variant even when a late equipment modifier left the original collision bounds unchanged.
    // 시전 직전 장비 보정이 최초 충돌 크기를 바꾸지 않아도 최종 변형을 사용합니다.
    if (Variant.Shape == Rectangle || Variant.Shape == GroundRectangle)
    {
        Result.HalfExtent = FVector2D(Variant.LengthCm, Variant.WidthCm) * 0.5;
        if (Variant.Shape == Rectangle) Result.ForwardOffset = Result.HalfExtent.X;
    }
    else if (Variant.Shape == GroundCircle || Variant.Shape == Circle
        || Variant.Shape == Fan)
    {
        Result = MakeCircle(Variant.LengthCm);
        if (Variant.Shape == Fan) Result.AngleDegrees = Variant.AngleDegrees;
        Result.InnerRadiusCm = Variant.InnerRadiusCm;
    }
    return Result;
}

bool FCombatSkillFootprint::IsValid() const
{
    return !HalfExtent.ContainsNaN() && HalfExtent.GetMin() > 0.0
        && FMath::IsFinite(ForwardOffset)
        && AngleDegrees >= 0.f && AngleDegrees <= 360.f
        && InnerRadiusCm >= 0.f && InnerRadiusCm < HalfExtent.X;
}

const FCombatAreaVfxBinding* UCombatSkillVariantSettings::FindAreaVfx(const FSoftObjectPath& Path) const
{
    return AreaVfx.FindByPredicate([&Path](const FCombatAreaVfxBinding& Rule)
    {
        return Rule.System == Path;
    });
}

float CombatSkillVariants::FitVisual(const FCombatSkillFootprint& Footprint, FCombatSkillVfx& Visual, FVector& LaunchPosition, const FVector& Origin)
{
    if (!Footprint.IsValid() || Visual.Niagara.IsNull()) return 0.f;
    const auto* Binding = GetDefault<UCombatSkillVariantSettings>()->FindAreaVfx(Visual.Niagara.ToSoftObjectPath());
    if (!Binding) return 0.f;
    const bool bLine = !Binding->LengthParameter.IsNone() && Binding->LengthAtOneCm > 0.f;
    const bool bFan = Footprint.AngleDegrees > 0.f && Footprint.AngleDegrees < 360.f;
    const bool bArc = bFan && Binding->ForwardTurns >= 0.f;
    int32 Overrides = 1 + static_cast<int32>(bLine ? Binding->HalfWidthAtOneCm > 0.f : Binding->RainHeightCm > 0.f);
    if (bArc) Overrides += Binding->ExtraRotationParameter.IsNone() ? 3 : 4;
    if (Visual.FloatParameters.Num() + Overrides > 64) return 0.f;
    if (bLine)
    {
        if (Footprint.AngleDegrees != 0.f) return 0.f;
        Visual.FloatParameters.Add(Binding->LengthParameter, 2.0 * Footprint.HalfExtent.X / Binding->LengthAtOneCm);
        if (Binding->HalfWidthAtOneCm > 0.f) Visual.FloatParameters.Add(TEXT("User._SpreadWide"), Footprint.HalfExtent.Y / Binding->HalfWidthAtOneCm);
        return Binding->IndicatorSeconds;
    }
    if (Binding->SizeParameter.IsNone() || Binding->RadiusCm <= 0.f) return 0.f;
    // Scale the emitter first so world-space particles and local meshes share the same radius.
    // 월드 공간 입자와 로컬 메시의 반경을 맞추기 위해 먼저 방출부의 크기를 조절합니다.
    const double Radius = Footprint.HalfExtent.GetMin();
    const bool bBox = Footprint.AngleDegrees == 0.f;
    Visual.FloatParameters.Add(Binding->SizeParameter, Radius / Binding->ReferenceRadius(Footprint.HalfExtent));
    FVector Scale(Footprint.HalfExtent.X / Radius, Footprint.HalfExtent.Y / Radius, 1.0);
    if (Footprint.AngleDegrees > 0.f && Footprint.AngleDegrees < 180.f) Scale.Y *= FMath::Sin(FMath::DegreesToRadians(Footprint.AngleDegrees * 0.5f));
    Visual.RelativeTransform.MultiplyScale3D(Scale);
    if (bArc)
    {
        // Center the animated blade on the fan at peak opacity, preserving the montage's swing direction.
        // 몽타주의 회전 방향을 유지하고 참격이 가장 선명한 시점에 칼날을 부채꼴 정면에 맞춥니다.
        const float Turns = Footprint.AngleDegrees / 360.f;
        const float Speed = FMath::CopySign(Turns, Visual.FloatParameters.FindRef(TEXT("User.RotateSpeed"), 1.f));
        const float Offset = Binding->ForwardTurns - 0.2f * Speed;
        Visual.FloatParameters.Add(TEXT("User.Length"), Turns * 0.8f);
        Visual.FloatParameters.Add(TEXT("User.RotateSpeed"), Speed);
        Visual.FloatParameters.Add(TEXT("User.RotateOffset(0-1)"), Offset);
        if (!Binding->ExtraRotationParameter.IsNone()) Visual.FloatParameters.Add(Binding->ExtraRotationParameter, Offset);
    }
    if (bBox)
    {
        // A radial emitter fills the box from its center. Directional line emitters above keep their authored starting edge.
        // 방사형 이펙트는 직사각형 중심에 배치합니다. 앞에서 처리한 직선 이펙트는 원래 시작 변을 유지합니다.
        FVector Translation = Visual.RelativeTransform.GetTranslation();
        Translation.X = Footprint.ForwardOffset;
        Visual.RelativeTransform.SetTranslation(Translation);
    }
    if (Binding->RainHeightCm > 0.f)
    {
        // The cylinder already randomizes spawn positions. Lateral velocity would scatter landings beyond its edge.
        // 원통이 생성 위치를 이미 무작위로 분산하므로 경계 밖에 착탄시키는 횡방향 속도만 제거합니다.
        LaunchPosition = Origin;
        Visual.FloatParameters.Add(TEXT("User.DisOrder"), 0.f);
        // Launch height affects horizontal dispersion. The narrow box keeps its authored height and separate calibration.
        // 낙하 높이가 수평 분산에도 영향을 주므로 폭이 좁은 직선형은 원본 높이와 별도 보정값을 사용합니다.
        if (!bBox) Visual.StartPositionOffset.Z = Binding->RainHeightCm + Visual.RelativeTransform.GetTranslation().Z;
    }
    return Binding->IndicatorSeconds;
}

void CombatSkillVariants::PresentCast(const FCombatRoundSkill& Skill, const AUnitBase* Unit, const FVector* Aim)
{
    if (!IsValid(Unit) || !Skill.bUseEffectCollision) return;
    const bool bGround = Skill.Kind == ECombatRoundSkillKind::GroundAttack;
    if (bGround && !Aim) return;
    const FCombatSkillFootprint Footprint = FCombatSkillFootprint::FromSkill(Skill);
    if (!Footprint.IsValid()) return;
    const FVector Source = Unit->GetActorLocation();
    const FVector Direction = Aim ? (*Aim - Source).GetSafeNormal2D() : FVector::ZeroVector;
    const FRotator Rotation = Direction.IsNearlyZero() ? Unit->GetActorRotation() : Direction.Rotation();
    const FVector Origin = bGround ? *Aim : Source;
    Footprint.Draw(Unit, Origin + Rotation.RotateVector(Skill.EffectOffset), Rotation.Yaw, 0.f);
}

void FCombatSkillFootprint::Draw(const AUnitBase* Source, FVector Origin, float Yaw, float Lifetime) const
{
    // The line batcher also renders in packaged builds, so limit the hit outline to development builds here.
    // 라인 배처는 패키지 빌드에서도 그려지므로 판정선은 여기서 개발 빌드로 제한합니다.
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
    if (!IsValid() || !::IsValid(Source)
        || Origin.ContainsNaN() || !FMath::IsFinite(Yaw)) return;
    UWorld* World = Source->GetWorld();
    if (!World || World->GetNetMode() == NM_DedicatedServer) return;
    const bool bImpact = Lifetime > 0.f;
    ULineBatchComponent* Batch = World->GetLineBatcher(bImpact ? UWorld::ELineBatcherType::WorldPersistent : UWorld::ELineBatcherType::World);
    if (!Batch) return;
    FHitResult Ground;
    const FCollisionQueryParams Params = CombatCollisionPolicy::WorldQuery(World, Source);
    if (World->LineTraceSingleByChannel(Ground, Origin, Origin - FVector::UpVector * 500.f, ECC_WorldDynamic, Params, CombatCollisionPolicy::WorldResponses()))
    {
        Origin.Z = Ground.ImpactPoint.Z;
    }
    else Origin.Z -= Source->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const FTransform Transform(FRotator(0.f, Yaw, 0.f), Origin + FVector::UpVector * 4.f);
    const FLinearColor Color = Source->GetTeam() == ETeam::Enemy ? FLinearColor(1.f, 0.16f, 0.06f) : FLinearColor(0.12f, 0.72f, 1.f);
    TArray<FBatchedLine, TInlineAllocator<144>> Lines;
    const auto Edge = [&](const FVector& A, const FVector& B)
    {
        Lines.Emplace(Transform.TransformPosition(A), Transform.TransformPosition(B), Color, Lifetime, bImpact ? 3.f : 1.5f, 0);
    };
    if (AngleDegrees == 0.f)
    {
        const FVector Side(0.f, HalfExtent.Y, 0.f);
        const FVector Start(ForwardOffset - HalfExtent.X, 0.f, 0.f);
        const FVector End(ForwardOffset + HalfExtent.X, 0.f, 0.f);
        Edge(Start - Side, Start + Side);
        Edge(Start + Side, End + Side);
        Edge(End + Side, End - Side);
        Edge(End - Side, Start - Side);
    }
    else
    {
        const int32 Steps = FMath::Max(1, FMath::CeilToInt(AngleDegrees / 5.f));
        FVector Previous = FVector::ZeroVector;
        for (int32 Step = 0; Step <= Steps; ++Step)
        {
            const float Angle = AngleDegrees * (static_cast<float>(Step) / Steps - 0.5f);
            const FVector Next = FVector::ForwardVector.RotateAngleAxis(Angle, FVector::UpVector);
            if (Step > 0)
            {
                Edge(Previous * HalfExtent.X, Next * HalfExtent.X);
                if (InnerRadiusCm > 0.f) Edge(Previous * InnerRadiusCm, Next * InnerRadiusCm);
            }
            if (AngleDegrees < 360.f
                && (Step == 0 || Step == Steps)) Edge(Next * InnerRadiusCm, Next * HalfExtent.X);
            Previous = Next;
        }
    }
    Batch->DrawLines(Lines);
#endif
}
