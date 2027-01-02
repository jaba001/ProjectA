#include "UI/Gameplay/RunItemPresentation.h"

#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemAiRules.h"
#include "Game/Run/RunSkillDependencies.h"
#include "Game/Run/RunSkillPriority.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunWeaponActives.h"

namespace RunItemComparison
{
    // Read the resolved collision footprint, including shape conversions from the other equipment slots.
    // 다른 장비 칸에 따른 형태 변환까지 적용한 충돌 범위를 읽습니다.
    static FString Reach(const FCombatRoundSkill& Skill)
    {
        const FCombatSkillFootprint Area = FCombatSkillFootprint::FromSkill(Skill);
        TArray<FString> Parts;
        if (!Area.IsValid() || Skill.Kind != ECombatRoundSkillKind::Melee)
        {
            const float Range = Skill.Variant.bReturnOnly ? Skill.Variant.LengthCm : Skill.HitRange;
            if (Range > 1.f) Parts.Add(FString::Printf(TEXT("사거리 %gm"), Range * 0.01f));
        }
        if (Area.IsValid())
        {
            if (Area.AngleDegrees == 0.f) Parts.Add(FString::Printf(TEXT("길이 %gm 폭 %gm"), Area.HalfExtent.X * 0.02, Area.HalfExtent.Y * 0.02));
            else if (Area.AngleDegrees < 360.f) Parts.Add(FString::Printf(TEXT("전방 %gm %g°"), Area.HalfExtent.X * 0.01, Area.AngleDegrees));
            else if (Area.InnerRadiusCm > 0.f) Parts.Add(FString::Printf(TEXT("고리 %g~%gm"), Area.InnerRadiusCm * 0.01f, Area.HalfExtent.X * 0.01));
            else Parts.Add(FString::Printf(TEXT("반경 %gm"), Area.HalfExtent.X * 0.01));
        }
        if (CombatItemPassives::IsShot(Skill))
        {
            const int32 Shots = Skill.Variant.ProjectileCount + static_cast<int32>(Skill.Variant.bRepeatShot);
            Parts.Add(FString::Printf(TEXT("발사 %d발 · 관통 %d회"), Shots, Skill.Variant.PierceCount));
        }
        if (Skill.Variant.ChainCount > 0) Parts.Add(FString::Printf(TEXT("연쇄 %d회"), Skill.Variant.ChainCount));
        if (Skill.MeleeStrikes.Num() > 1) Parts.Add(FString::Printf(TEXT("%d회 타격"), Skill.MeleeStrikes.Num()));
        return FString::Join(Parts, TEXT(" · "));
    }

    static FString InactiveReason(const FGameplayTagContainer& Tags)
    {
        if (Tags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Trigger.Dual")))) return TEXT("단검 2자루 필요");
        if (Tags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Trigger.SingleHand")))) return TEXT("단검 1자루일 때만 사용");
        if (Tags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Trigger.ShieldOnly")))) return TEXT("공격 무기 해제 필요");
        return TEXT("장비 조건 불충족");
    }

    struct FProfile
    {
        TArray<FRunEquipmentVisual> Equipment;
        TArray<FCombatRoundSkill> Actions;
        TArray<FGameplayTag> Tactics;
        CombatItemPassives::FState Gear;
        TMap<FName, FString> Rows;
        int32 Ammo = 0;

        bool Available(const FCombatRoundSkill& Skill) const
        {
            return Skill.AmmoCost <= Ammo && EquipmentCombatRules::Matches(Equipment, Skill.RequiredEquipment);
        }

        FString Describe(const FCombatRoundSkill& Skill, FGameplayTag FreeWeapon) const
        {
            const bool bFree = FreeWeapon.IsValid() && Equipment.ContainsByPredicate([&](const FRunEquipmentVisual& Item)
            {
                if (!Item.ItemTags.HasTag(FreeWeapon)) return false;
                return (Skill.DamageWeaponSlot.IsValid() && Skill.DamageWeaponSlot == Item.SlotTag) || Item.ItemTags.HasTagExact(FGameplayTag::RequestGameplayTag(Skill.SkillId, false));
            });
            FString Cost = FString::Printf(TEXT("%s · MP %d"), *Skill.Name.ToString(), bFree ? 0 : Skill.MPCost);
            if (Skill.AmmoCost > 0) Cost += FString::Printf(TEXT(" · 탄약 %d발"), Skill.AmmoCost);
            TArray<FString> Lines = {Cost};
            const FString Shape = Reach(Skill);
            if (!Shape.IsEmpty()) Lines.Add(Shape);
            if (!EquipmentCombatRules::Matches(Equipment, Skill.RequiredEquipment)) Lines.Add(TEXT("비활성 · 필수 장비 없음"));
            else if (Skill.AmmoCost > Ammo) Lines.Add(FString::Printf(TEXT("비활성 · 탄약 부족 (남은 %d발)"), Ammo));
            else if (Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Trigger.Empty")))) Lines.Add(TEXT("탄약이 없을 때만 사용"));
            else
            {
                // A missing personal status source can still be supplied by an ally.
                // 본인이 부여할 수 없는 상태도 동료가 부여하면 사용할 수 있습니다.
                const FText Supply = RunSkillDependencies::DescribeSupply(Skill, Actions, Equipment);
                if (!Supply.IsEmpty()) Lines.Add(Supply.ToString());
            }
            return FString::Join(Lines, TEXT("\n"));
        }

        bool Resolve(const FRunPartyMember& Member, TArray<FName>& Order, FText& Error)
        {
            TMap<FName, FSoftObjectPath> Assets;
            if (!RunEquipmentRules::BuildVisuals(Member, Equipment, Error, false) || !RunSkillPriority::Collect(Member, Equipment, Actions, Assets, Error)) return false;
            for (const FRunEquipmentVisual& Item : Equipment)
            {
                Gear.Equip(Item.ItemTags);
                Tactics.Append(Item.AiRules);
                if (Item.SlotTag == URunEquipmentCatalog::GetWeaponSlot(1) && Item.AmmoCapacity > 0) Ammo = FMath::Max(0, Item.GetRemainingAmmo());
            }
            const FGameplayTag FreeWeapon = RunTownEffects::Combine(Member.TownGrowth.Effects).FreeWeapon;
            for (const FCombatRoundSkill& Skill : Actions)
            {
                Order.AddUnique(Skill.SkillId);
                Rows.Add(Skill.SkillId, Describe(Skill, FreeWeapon));
            }
            // A single dagger still advertises the dual strike, which the combat collector correctly omits.
            // 단검 한 자루에 표시된 이중타격처럼 전투 목록에서 제외한 액티브도 이유를 보여 줍니다.
            for (const RunWeaponActives::FPreview& Preview : RunWeaponActives::Preview(Gear.Tags))
            {
                const FName Id = Preview.Tag.GetTagName();
                if (Rows.Contains(Id)) continue;
                Order.AddUnique(Id);
                Rows.Add(Id, Preview.Name.ToString() + TEXT(" · 비활성\n") + InactiveReason(Preview.EffectTags));
            }
            return true;
        }

        FString MotionRestriction(const RunItemPassives::FRule& Rule) const
        {
            if (Tactics.Contains(RunItemAiTags::MoveHoldPosition) && Rule.Cost == 0) return TEXT("투구가 회피 외 이동기 차단");
            const auto Uses = [&](std::initializer_list<FName> Effects)
            {
                for (FName Effect : Effects) if (Rule.Tag == RunItemPassives::Effect(Effect)) return true;
                return false;
            };
            const auto CanUse = [&](auto Matches)
            {
                return Actions.ContainsByPredicate([&](const FCombatRoundSkill& Skill) { return Available(Skill) && Matches(Skill); });
            };
            const auto CanAttackWith = [&](auto Matches)
            {
                return CanUse([&](const FCombatRoundSkill& Skill) { return CombatItemPassives::IsAttack(Skill) && Matches(Skill); });
            };
            const auto Melee = [](const FCombatRoundSkill& Skill) { return Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Attack_Melee); };
            if (Uses({"Library", "Mage", "Kite"}) && !CanAttackWith(CombatItemPassives::IsShot)) return TEXT("사용할 수 있는 투사체 스킬 없음");
            if (Uses({"Return", "ClearLine"}) && !CanUse(CombatItemPassives::IsShot)) return TEXT("사용할 수 있는 투사체 스킬 없음");
            if (Uses({"Assist", "Cover"}) && !CanUse([](const FCombatRoundSkill& Skill) { return !CombatItemPassives::IsAttack(Skill); })) return TEXT("회복·보호막 스킬 없음");
            if (Uses({"Reaim"}) && !CanUse([](const FCombatRoundSkill& Skill) { return Skill.Variant.Shape.IsValid(); })) return TEXT("범위 스킬 없음");
            if (Uses({"Iron", "Carrier", "Orbit"}) && !CanAttackWith(Melee)) return TEXT("근접 스킬 없음");
            if (Uses({"Stride", "Charge", "Pursuit", "Jump", "Flank", "Join", "Backstab", "Roll", "MoonRoll"}) && !CanUse(Melee)) return TEXT("근접 스킬 없음");
            return {};
        }

        FString DescribeTactics() const
        {
            const FGameplayTag Target = FGameplayTag::RequestGameplayTag(TEXT("AI.Target"));
            TArray<FString> Lines;
            if (!Tactics.ContainsByPredicate([Target](FGameplayTag Tag) { return Tag.MatchesTag(Target) || Tag == RunItemAiTags::PartyShareTarget; })) Lines.Add(TEXT("가장 가까운 적 우선"));
            for (const FGameplayTag& Tag : Tactics) Lines.Add(RunItemAiRules::Description({Tag}).ToString());
            if (const RunItemPassives::FRule* Motion = RunItemPassives::Find(Gear.Motion))
            {
                Lines.Add(RunItemPassives::Description(*Motion).ToString());
                const FString Reason = MotionRestriction(*Motion);
                if (!Reason.IsEmpty()) Lines.Add(TEXT("이동기 비활성 · ") + Reason);
            }
            else
            {
                Lines.Add(TEXT("신발 이동기 없음"));
                if (Gear.BaseSpeed > 0.f) Lines.Add(FString::Printf(TEXT("이동 속도 +%g%%"), Gear.BaseSpeed * 100.f));
            }
            return FString::Join(Lines, TEXT("\n"));
        }
    };
}

RunItemPresentation::FEquipmentComparison RunItemPresentation::CompareEquipment(const FRunPartyMember& Member, const FRunItemDefinition& Item, FGameplayTag TargetSlot, int32 ItemIndex)
{
    FEquipmentComparison Result;
    FRunPartyMember Trial = Member;
    FRunEquipmentCommand Command;
    Command.CharacterId = Member.CharacterId;
    Command.ExpectedRevision = Member.Equipment.Revision;
    Command.ItemIndex = ItemIndex == INDEX_NONE ? Trial.Items.Add(Item) : ItemIndex;
    Command.TargetSlot = TargetSlot;
    if (!RunEquipmentRules::Apply(Trial, Command, Result.Warning)) return Result;
    RunItemComparison::FProfile Before, After;
    TArray<FName> Order;
    if (!Before.Resolve(Member, Order, Result.Warning) || !After.Resolve(Trial, Order, Result.Warning))
    {
        if (Result.Warning.IsEmpty()) Result.Warning = FText::FromString(TEXT("장비의 스킬 조건을 확인할 수 없습니다."));
        return Result;
    }
    Result.Warning = RunSkillDependencies::DescribeLoss(Member, Trial);
    TArray<FString> Left, Right;
    const FString OldTactics = Before.DescribeTactics();
    const FString NewTactics = After.DescribeTactics();
    if (OldTactics != NewTactics
        || TargetSlot == FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Head"))
        || TargetSlot == FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Feet")))
    {
        Left.Add(OldTactics);
        Right.Add(NewTactics);
    }
    // Keep a shared skill order when one weapon displaces both hands or an action changes availability.
    // 양손 장비 교체나 액티브 활성 여부 변경에도 양쪽 스킬 순서를 동일하게 유지합니다.
    for (FName Id : Order)
    {
        const FString* Old = Before.Rows.Find(Id);
        const FString* New = After.Rows.Find(Id);
        Left.Add(Old ? *Old : TEXT("미보유"));
        Right.Add(New ? *New : TEXT("장비 교체로 제외"));
    }
    Result.Before = FText::FromString(FString::Join(Left, TEXT("\n\n")));
    Result.After = FText::FromString(FString::Join(Right, TEXT("\n\n")));
    return Result;
}
