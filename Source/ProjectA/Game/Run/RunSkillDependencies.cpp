#include "Game/Run/RunSkillDependencies.h"

#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemHitRules.h"
#include "Game/Run/RunSkillPriority.h"
#include "Game/Run/RunTypes.h"
#include "Game/Run/RunWeaponActives.h"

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
                        if (Rule.Event != RunItemHitRules::EEvent::Strike) continue;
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

    FItemUse EvaluateEquipped(const FRunPartyMember& Member, int32 ItemIndex)
    {
        const FRunEquipmentSlot* Slot = Member.Equipment.Slots.FindByPredicate([ItemIndex](const FRunEquipmentSlot& Entry) { return Entry.ItemIndex == ItemIndex; });
        if (!Slot || !Member.Items.IsValidIndex(ItemIndex)) return {false, FText::FromString(TEXT("장착 불가"))};
        const FRunItemDefinition& Item = Member.Items[ItemIndex];
        TArray<FRunEquipmentVisual> Gear;
        TArray<FCombatRoundSkill> Actions;
        if (!CollectLoadout(Member, Gear, Actions)) return {false, FText::FromString(TEXT("스킬 확인 불가"))};
        const FSupply Supply(Actions, Gear);
        TArray<FString> Applicable;
        TArray<FString> Requirements;
        TArray<FString> Blocked;
        const auto Check = [&](const FCombatRoundSkill& Skill)
        {
            if (Supply.CanStart(Skill, Gear)) Applicable.AddUnique(Skill.Name.ToString());
            else if (Skill.AmmoCost > Supply.Ammo) Blocked.AddUnique(TEXT("탄약 부족"));
            else if (!EquipmentCombatRules::Matches(Gear, Skill.RequiredEquipment)) Blocked.AddUnique(TEXT("필수 장비 부족"));
            else Blocked.AddUnique(FString(StatusLabel(Prerequisite(Skill))) + TEXT(" 부여 수단 없음"));
        };
        static const FGameplayTag Variant = FGameplayTag::RequestGameplayTag(TEXT("Item.Variant"));
        static const FGameplayTag Slash = FGameplayTag::RequestGameplayTag(TEXT("Item.Slash"));
        static const FGameplayTag Guardian = FGameplayTag::RequestGameplayTag(TEXT("Item.Passive.GuardianGloves"));
        static const FGameplayTag Blessed = FGameplayTag::RequestGameplayTag(TEXT("Item.Passive.BlessedTwin"));
        static const FGameplayTag Twin = FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Twin"));
        if (Item.Tags.HasTagExact(Guardian))
        {
            Requirements.AddUnique(TEXT("아군 보호막 스킬 또는 장비 필요"));
            CombatItemPassives::FState Passives;
            for (const FRunEquipmentVisual& Equipment : Gear) Passives.Equip(Equipment.ItemTags);
            if (Passives.Has("StartAid") || Passives.Has("AllyShield")) Applicable.AddUnique(TEXT("전투 시작 시 아군 보호막"));
            for (const FCombatRoundSkill& Skill : Actions)
            {
                if (Skill.EffectTags.HasTag(Skill_Effect_Shield) && Skill.TargetRule == ESkillTargetRule::AllyUnit) Check(Skill);
            }
        }
        for (const FGameplayTag Tag : Item.Tags)
        {
            if (Tag.MatchesTag(Variant) || Tag.MatchesTag(Slash))
            {
                FString Requirement;
                for (const FCombatRoundSkill& Skill : Actions) if (CombatSkillVariants::CanModify(Tag, Skill, Requirement)) Check(Skill);
                if (!Requirement.IsEmpty()) Requirements.AddUnique(Requirement);
            }
            for (const RunItemHitRules::FRule& Rule : RunItemHitRules::Find(Tag))
            {
                if (Rule.Event != RunItemHitRules::EEvent::Strike) continue;
                Requirements.AddUnique(Rule.bAmmo ? TEXT("화살을 쓰는 스킬 필요") : TEXT("조건에 맞는 공격 필요"));
                for (const FCombatRoundSkill& Skill : Actions)
                {
                    if (!CombatItemPassives::IsAttack(Skill)
                        || (Rule.bAmmo && Skill.AmmoCost < 1)
                        || (!Rule.Skills.IsEmpty() && !Skill.EffectTags.HasAny(Rule.Skills))) continue;
                    if (Rule.bOwnWeapon && Skill.DamageWeaponSlot != Slot->SlotTag
                        && !Skill.MeleeStrikes.ContainsByPredicate([Slot](const auto& Strike) { return Strike.WeaponSlot == Slot->SlotTag; })) continue;
                    Check(Skill);
                }
            }
        }
        for (const RunWeaponActives::FPreview& Active : RunWeaponActives::Preview(Item.Tags))
        {
            Requirements.AddUnique(TEXT("무기 조합 필요"));
            for (const FCombatRoundSkill& Skill : Actions) if (Skill.EffectTags.HasTagExact(Active.Tag)) Check(Skill);
        }
        const bool bIndependent = !Item.Stats.IsZero() || Item.Armor != 0.f
            || !Item.AiRules.IsEmpty() || EquipmentCombatRules::IsDamageWeapon(Item.Tags);
        TArray<FString> Notes;
        if (!Applicable.IsEmpty()) Notes.Add(FString::Join(Applicable, TEXT(", ")));
        else if (!Requirements.IsEmpty()) Notes.Add(TEXT("미발동 · ") + FString::Join(Blocked.IsEmpty() ? Requirements : Blocked, TEXT(", ")));
        if (Item.Tags.HasTagExact(Blessed))
        {
            const bool bTwin = Actions.ContainsByPredicate([&](const FCombatRoundSkill& Skill) { return Skill.EffectTags.HasTagExact(Twin) && Supply.CanStart(Skill, Gear); });
            Notes.Add(bTwin ? TEXT("동료 보호막을 받은 뒤 강화") : TEXT("강화 미발동 · 이중타격에 단검 두 자루 필요"));
        }
        if (Item.Stats.MaxHP != 0.f) Notes.Add(FString::Printf(TEXT("최대 HP %+.0f"), Item.Stats.MaxHP));
        if (Notes.IsEmpty()) Notes.Add(bIndependent ? TEXT("장착 시 적용") : TEXT("전투 중 조건에 따라 적용"));
        return {bIndependent || Requirements.IsEmpty() || !Applicable.IsEmpty(), FText::FromString(FString::Join(Notes, TEXT(" · ")))};
    }

    // Preview the same hand and displaced items as quick equip, without changing the recipient or consuming a copy.
    // 받는 쪽의 장비와 사본을 바꾸지 않고 빠른 장착과 같은 손과 교체 대상을 확인합니다.
    FText PreviewGift(const FRunPartyMember& Member, const FRunItemDefinition& Item)
    {
        FRunPartyMember Trial = Member;
        FRunEquipmentCommand Command;
        Command.CharacterId = Member.CharacterId;
        Command.ExpectedRevision = Member.Equipment.Revision;
        Command.ItemIndex = Trial.Items.Add(Item);
        FText Error;
        Command.TargetSlot = RunEquipmentRules::FindQuickEquipSlot(Trial, Command.ItemIndex, Error);
        if (!Command.TargetSlot.IsValid() || !RunEquipmentRules::Apply(Trial, Command, Error)) return Error.IsEmpty() ? FText::FromString(TEXT("장착 불가")) : Error;
        return EvaluateEquipped(Trial, Command.ItemIndex).Summary;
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
