#include "Game/Run/RunSkillDependencies.h"

#include "Combat/Round/CombatItemPassives.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemHitRules.h"
#include "Game/Run/RunSkillPriority.h"
#include "Game/Run/RunTypes.h"

namespace RunSkillDependencies
{
    using namespace ProjectACombatTags;

    static bool HasTrigger(const FCombatRoundSkill& Skill, const TCHAR* Tag)
    {
        return Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(FName(Tag)));
    }

    // Only positive mandatory conditions need a source. Empty, low-stack and alternative target conditions do not.
    // 반드시 상태가 있어야 하는 조건만 확인합니다. 상태 없음·낮은 중첩·대체 가능한 대상 조건은 제외합니다.
    static FGameplayTag Prerequisite(const FCombatRoundSkill& Skill)
    {
        if (HasTrigger(Skill, TEXT("Skill.Trigger.Burning")) || HasTrigger(Skill, TEXT("Skill.Trigger.BurnCluster"))) return Status_Burning;
        if (HasTrigger(Skill, TEXT("Skill.Trigger.Bleeding")) || HasTrigger(Skill, TEXT("Skill.Trigger.Bleeding2"))) return Status_Bleeding;
        if (HasTrigger(Skill, TEXT("Skill.Trigger.Poisoned2")) || HasTrigger(Skill, TEXT("Skill.Trigger.Poisoned5"))) return Status_Poisoned;
        if (HasTrigger(Skill, TEXT("Skill.Trigger.Chilled")) || HasTrigger(Skill, TEXT("Skill.Trigger.Chilled3"))) return Status_Chilled;
        return {};
    }

    static const TCHAR* StatusLabel(FGameplayTag Status)
    {
        if (Status == Status_Burning) return TEXT("화상");
        if (Status == Status_Bleeding) return TEXT("출혈");
        if (Status == Status_Poisoned) return TEXT("중독");
        if (Status == Status_Chilled) return TEXT("냉각");
        return TEXT("상태");
    }

    struct FSupply
    {
        int32 Ammo = 0;
        TMap<FGameplayTag, TArray<FString>> Sources;

        bool CanStart(const FCombatRoundSkill& Skill, const TArray<FRunEquipmentVisual>& Equipment) const
        {
            const FGameplayTag Required = Prerequisite(Skill);
            return Ammo >= Skill.AmmoCost
                && EquipmentCombatRules::Matches(Equipment, Skill.RequiredEquipment)
                && (!Required.IsValid() || Sources.Contains(Required));
        }

        void Add(FGameplayTag Status, const FString& Source)
        {
            Sources.FindOrAdd(Status).AddUnique(Source);
        }

        void ReadHit(const FCombatRoundSkill& Skill, const TArray<FRunEquipmentVisual>& Equipment, const CombatItemPassives::FState& Gear)
        {
            FCombatRoundSkill Hit = Skill;
            if (!Hit.MeleeStrikes.IsEmpty()) Hit.DamageWeaponSlot = Hit.MeleeStrikes[0].WeaponSlot;
            EquipmentCombatRules::AddStatusPower(Equipment, Hit);
            CombatItemPassives::ConvertBaseStatuses(Gear, Hit);
            const FString Name = Skill.Name.ToString();
            for (const FCombatStatusApplication& Application : Hit.StatusApplications)
            {
                if (Application.Value > 0) Add(Application.Status, Name);
            }
            if (Skill.MeleeStrikes.Num() == 2 && HasTrigger(Skill, TEXT("Skill.Active.Venom"))) Add(Status_Poisoned, Name);
            if (HasTrigger(Skill, TEXT("Skill.Active.Net"))) Add(Status_Chilled, Name);

            // Item hit rules apply after conversion. Both blades can trigger a rule tied to their own slot.
            // 적중 효과는 전환 뒤에 더하며 쌍수는 두 손이 각각 자기 슬롯의 조건을 만족할 수 있습니다.
            const FString OnHit = Name + TEXT(" 적중 효과");
            for (const FRunEquipmentVisual& Item : Equipment)
            {
                for (const FGameplayTag Tag : Item.ItemTags)
                {
                    for (const auto& Rule : RunItemHitRules::Find(Tag))
                    {
                        if (!Rule.Status.IsValid() || Rule.Value <= 0
                            || (Rule.bAmmo && Skill.AmmoCost < 1)
                            || (!Rule.Skills.IsEmpty() && !Skill.EffectTags.HasAny(Rule.Skills))
                            || (Rule.RequiredStatus.IsValid() && !Sources.Contains(Rule.RequiredStatus))) continue;
                        if (Rule.bOwnWeapon && Hit.DamageWeaponSlot != Item.SlotTag
                            && !Hit.MeleeStrikes.ContainsByPredicate([&Item](const auto& Strike) { return Strike.WeaponSlot == Item.SlotTag; })) continue;
                        Add(Rule.Status, OnHit);
                    }
                }
            }
            const bool bNormal = Skill.EffectTags.HasTag(Skill_Element_Physical);
            const bool bMelee = Skill.EffectTags.HasTag(Skill_Attack_Melee);
            if (Gear.Has("FirstBurn")
                || (bNormal && Gear.Has("BurnHit"))
                || (bMelee && Gear.Has("FireWalk"))
                || (Skill.EffectTags.HasTag(Skill_Attack_Magic) && Gear.Has("MagicBurn"))) Add(Status_Burning, OnHit);
            if ((bMelee && Gear.Has("RedBlade")) || (bNormal && Gear.Has("BloodVenom"))) Add(Status_Bleeding, OnHit);
            if (Gear.Has("FirstPoison")
                || (bNormal && Gear.Has("BloodVenom"))
                || (CombatItemPassives::IsShot(Skill) && Gear.Has("PoisonHit"))) Add(Status_Poisoned, OnHit);
            if (Gear.Has("Permafrost") || (Gear.Has("ColdPoison") && Sources.Contains(Status_Poisoned))) Add(Status_Chilled, OnHit);
            if (Gear.Has("Catalyst"))
            {
                if (Sources.Contains(Status_Burning)) Add(Status_Poisoned, TEXT("촉매 효과"));
                if (Sources.Contains(Status_Poisoned)) Add(Status_Burning, TEXT("촉매 효과"));
            }
        }

        FSupply(const TArray<FCombatRoundSkill>& Actions, const TArray<FRunEquipmentVisual>& Equipment, FName Excluded = NAME_None)
        {
            CombatItemPassives::FState Gear;
            for (const FRunEquipmentVisual& Item : Equipment)
            {
                Gear.Equip(Item.ItemTags);
                if (Item.SlotTag == URunEquipmentCatalog::GetWeaponSlot(1)) Ammo = FMath::Max(0, Item.GetRemainingAmmo());
            }
            if (Gear.Has("BurnCounter")) Add(Status_Burning, TEXT("피격 반격"));
            if (Gear.Has("PoisonCounter")) Add(Status_Poisoned, TEXT("피격 반격"));
            if (Gear.Has("ChillCounter") || Gear.Has("FrostCounter")) Add(Status_Chilled, TEXT("피격 반격"));

            // Start from unconditional sources so an action cannot enable itself through its own hit.
            // 조건 없이 시작 가능한 공급원부터 확장해 스킬이 자기 적중으로 첫 시전 조건을 만족하는 오류를 막습니다.
            int32 PreviousCount;
            do
            {
                PreviousCount = Sources.Num();
                for (const FCombatRoundSkill& Action : Actions)
                {
                    if (Action.SkillId == Excluded
                        || !CombatItemPassives::IsAttack(Action) || !CanStart(Action, Equipment)
                        || (Ammo > 0 && HasTrigger(Action, TEXT("Skill.Trigger.Empty")))) continue;
                    ReadHit(Action, Equipment, Gear);
                }
            } while (Sources.Num() > PreviousCount);
        }
    };

    FText DescribeSupply(const FCombatRoundSkill& Skill, const TArray<FCombatRoundSkill>& Actions, const TArray<FRunEquipmentVisual>& Equipment)
    {
        const FGameplayTag Required = Prerequisite(Skill);
        if (!Required.IsValid() && Skill.AmmoCost <= 0) return FText::GetEmpty();
        const FSupply Supply(Actions, Equipment, Skill.SkillId);
        TArray<FString> Lines;
        if (Skill.AmmoCost > Supply.Ammo) Lines.Add(TEXT("탄약 부족"));
        if (Required.IsValid())
        {
            const TArray<FString>* Names = Supply.Sources.Find(Required);
            const FString Description = Names ? FString::Join(*Names, TEXT(", ")) : TEXT("본인 장비로 부여 불가");
            Lines.Add(FString::Printf(TEXT("%s 부여 · %s"), StatusLabel(Required), *Description));
        }
        return FText::FromString(FString::Join(Lines, TEXT("\n")));
    }

    static bool CollectLoadout(const FRunPartyMember& Member, TArray<FRunEquipmentVisual>& Equipment, TArray<FCombatRoundSkill>& Actions)
    {
        TMap<FName, FSoftObjectPath> Assets;
        FText Error;
        return RunEquipmentRules::BuildVisuals(Member, Equipment, Error, false) && RunSkillPriority::Collect(Member, Equipment, Actions, Assets, Error);
    }

    FText DescribeLoss(const FRunPartyMember& Before, const FRunPartyMember& After)
    {
        TArray<FRunEquipmentVisual> OldGear, NewGear;
        TArray<FCombatRoundSkill> OldActions, NewActions;
        if (!CollectLoadout(Before, OldGear, OldActions) || !CollectLoadout(After, NewGear, NewActions)) return FText::FromString(TEXT("장비의 스킬 조건을 확인할 수 없습니다."));
        const FSupply Old(OldActions, OldGear);
        const FSupply New(NewActions, NewGear);
        TArray<FString> Warnings;
        for (const FCombatRoundSkill& Skill : OldActions)
        {
            if (!Old.CanStart(Skill, OldGear)) continue;
            const auto* Updated = NewActions.FindByPredicate([&Skill](const FCombatRoundSkill& Action) { return Action.SkillId == Skill.SkillId; });
            FString Reason;
            if (!Updated || !EquipmentCombatRules::Matches(NewGear, Updated->RequiredEquipment))
            {
                const bool bConfigured = Before.SkillPriority.Mode != ERunSkillMode::Auto && Before.SkillPriority.Order.Contains(Skill.SkillId);
                if (!bConfigured && !Prerequisite(Skill).IsValid()
                    && Skill.AmmoCost == 0
                    && Skill.RequiredEquipment.IsEmpty()
                    && !HasTrigger(Skill, TEXT("Skill.Trigger.SingleHand"))
                    && !HasTrigger(Skill, TEXT("Skill.Trigger.Dual"))
                    && !HasTrigger(Skill, TEXT("Skill.Trigger.ShieldOnly"))) continue;
                Reason = TEXT("필수 무기 변경");
            }
            else if (Updated->AmmoCost > New.Ammo) Reason = TEXT("탄약 부족");
            else if (const FGameplayTag Status = Prerequisite(*Updated); Status.IsValid() && !New.Sources.Contains(Status)) Reason = FString(StatusLabel(Status)) + TEXT(" 부여 수단 상실");
            if (!Reason.IsEmpty()) Warnings.Add(FString::Printf(TEXT("%s (%s)"), *Skill.Name.ToString(), *Reason));
        }
        return Warnings.IsEmpty() ? FText::GetEmpty() : FText::FromString(TEXT("사용 제한 · ") + FString::Join(Warnings, TEXT(", ")));
    }

    FText PreviewChange(const FRunPartyMember& Member, const FRunItemDefinition& Item, FGameplayTag TargetSlot, int32 ItemIndex)
    {
        FRunPartyMember Trial = Member;
        FRunEquipmentCommand Command;
        Command.CharacterId = Member.CharacterId;
        Command.ExpectedRevision = Member.Equipment.Revision;
        Command.ItemIndex = ItemIndex == INDEX_NONE ? Trial.Items.Add(Item) : ItemIndex;
        Command.TargetSlot = TargetSlot;
        FText Error;
        return RunEquipmentRules::Apply(Trial, Command, Error) ? DescribeLoss(Member, Trial) : FText::GetEmpty();
    }
}
