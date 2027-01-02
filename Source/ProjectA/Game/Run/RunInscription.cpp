#include "Game/Run/RunInscription.h"

#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunInnTable.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"

namespace RunInscription
{
    FGameplayTag Fire()
    {
        static const auto Tag = FGameplayTag::RequestGameplayTag(TEXT("Item.Inscription.Fire"));
        return Tag;
    }

    FGameplayTag Cold()
    {
        static const auto Tag = FGameplayTag::RequestGameplayTag(TEXT("Item.Inscription.Cold"));
        return Tag;
    }

    static FGameplayTag Staff()
    {
        static const auto Tag = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.StaffWand"));
        return Tag;
    }

    FGameplayTag ForTown(FGameplayTag Town)
    {
        if (Town == FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Volcano"))) return Fire();
        if (Town == FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Glacier"))) return Cold();
        return {};
    }

    bool Eligible(const FRunItemDefinition& Item)
    {
        static const auto Query = []()
        {
            FGameplayTagContainer Weapons;
            Weapons.AddTag(Staff());
            Weapons.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Sword")));
            Weapons.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Dagger")));
            Weapons.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Bow")));
            return FGameplayTagQuery::MakeQuery_MatchAnyTags(Weapons);
        }();
        return Item.ItemInstanceId.IsValid() && Query.Matches(Item.Tags);
    }

    FText Label(FGameplayTag Tag)
    {
        if (Tag == Fire()) return FText::FromString(TEXT("화염 각인"));
        if (Tag == Cold()) return FText::FromString(TEXT("냉기 각인"));
        return {};
    }

    FText Effect(const FRunItemDefinition& Item, FGameplayTag Tag)
    {
        if (Tag == Cold()) return FText::FromString(TEXT("이 무기로 직접 적중할 때마다 냉각 +2 · 1초 후 해제"));
        if (Tag != Fire()) return {};
        if (Item.Tags.HasTag(Staff())) return FText::FromString(TEXT("무속성 마법 피해를 즉시 주지 않고 100%를 화상으로 부여"));
        return FText::FromString(TEXT("일반 피해를 같은 위력의 화염 마법 피해로 전환 · 일반 피해 조건 미적용"));
    }

    bool Apply(URunSaveGame& Save, FRunPartyMember& Owner, const FRunTownEncounterCommand& Command, FText& Error)
    {
        const FGameplayTag Tag = ForTown(Save.EncounterProgress.TownTag);
        Error = FText::FromString(TEXT("각인할 본인 무기 한 개를 다시 선택하세요."));
        if (!Tag.IsValid() || Command.Materials.Num() != 1 || Command.TargetId != Owner.CharacterId
            || Command.CharacterId != Owner.CharacterId || Command.EquipmentRevision != Owner.Equipment.Revision
            || Owner.Equipment.Revision == MAX_int32 || Command.WorkshopId.IsValid() || Command.Wager != 0) return false;
        const FGuid Id = Command.Materials[0];
        FRunItemDefinition* Item = Owner.Items.FindByPredicate([&](const auto& Candidate) { return Candidate.ItemInstanceId == Id; });
        if (!Item || !Eligible(*Item) || Item->Inscription == Tag
            || Command.OptionId != Item->Inscription.GetTagName() || RunInnTable::Locked(Save.TargetRun.InnTable, Owner.CharacterId, Id)) return false;
        Item->Inscription = Tag;
        ++Owner.Equipment.Revision;
        auto& Record = Save.TargetRun.TownEncounter.Records.AddDefaulted_GetRef();
        Record.Request = Command;
        Record.OptionId = Tag.GetTagName();
        Record.Item = Item->DisplayName;
        Record.WorkshopInputs.Add(Item->ItemId);
        RunChoiceLog::Add(Save, ERunChoiceKind::Service, Command.EncounterId, Owner.CharacterId, Record.OptionId);
        Error = FText::GetEmpty();
        return true;
    }

    bool Validate(const URunSaveGame& Save)
    {
        using namespace RunTownEncounters;
        const auto& State = Save.TargetRun.TownEncounter;
        TMap<FGuid, FGameplayTag> Expected;
        TMap<FGuid, FName> Bases;
        for (const auto& Record : State.Records)
        {
            const auto& Order = Record.Request;
            const auto* Event = Find(Order.EncounterId);
            if (!Event || Event->Mode != EMode::Inscribe) continue;
            const auto* Place = RunTownLayout::SelectTown(Save.TargetRun, (Order.Visit - 1) * 2);
            if (!Place || !Event->TownTags.HasTagExact(Place->TownTag) || Order.Materials.Num() != 1
                || !Order.Materials[0].IsValid() || Order.CharacterId != Order.TargetId || Order.ExpectedUses != 0
                || Order.Wager != 0 || Order.WorkshopId.IsValid() || Order.EquipmentRevision < 0
                || Order.EquipmentRevision == MAX_int32 || Record.Gold != 0 || Record.WorkshopInputs.Num() != 1
                || !Record.WorkshopChoices.IsEmpty() || Record.WorkshopClaim.RequestId.IsValid()
                || GetUses(State, *Event, Order.CharacterId, Order.Visit) != 1) return false;
            const FGuid Id = Order.Materials[0];
            const FGameplayTag Previous = Expected.FindRef(Id);
            const FGameplayTag Tag = ForTown(Place->TownTag);
            if (!Tag.IsValid() || Tag == Previous || Order.OptionId != Previous.GetTagName()
                || Record.OptionId != Tag.GetTagName() || (Previous.IsValid() && Bases.FindRef(Id) != Record.WorkshopInputs[0])) return false;
            Expected.Add(Id, Tag);
            Bases.Add(Id, Record.WorkshopInputs[0]);
        }
        for (const auto& Member : Save.Party)
        {
            for (const auto& Item : Member.Items)
            {
                if (Item.Inscription != Expected.FindRef(Item.ItemInstanceId)) return false;
                if (Item.Inscription.IsValid() && (!Eligible(Item) || Item.ItemId != Bases.FindRef(Item.ItemInstanceId))) return false;
            }
        }
        return true;
    }

    FGameplayTag PrepareHit(const TArray<FRunEquipmentVisual>& Equipment, FCombatRoundSkill& Hit)
    {
        using namespace ProjectACombatTags;
        const auto Action = Hit.SkillId.IsNone() ? FGameplayTag() : FGameplayTag::RequestGameplayTag(Hit.SkillId, false);
        for (const auto& Weapon : Equipment)
        {
            const bool bFromWeapon = Hit.DamageWeaponSlot.IsValid() ? Hit.DamageWeaponSlot == Weapon.SlotTag : Weapon.ItemTags.HasTagExact(Action);
            if (!bFromWeapon) continue;
            if (Weapon.ItemTags.HasTagExact(Cold())) return Status_Chilled;
            if (!Weapon.ItemTags.HasTagExact(Fire())) return {};
            if (Weapon.ItemTags.HasTag(Staff()))
            {
                static const auto Element = FGameplayTag::RequestGameplayTag(TEXT("Skill.Element"));
                return Hit.EffectTags.HasTag(Skill_Attack_Magic) && !Hit.EffectTags.HasTag(Element) ? FGameplayTag(Status_Burning) : FGameplayTag();
            }
            // Keep attack scaling and only switch the damage channel, after resolving the weapon's normal power.
            // 무기의 일반 위력을 구한 뒤 공격 능력치 보너스는 유지하고 피해 속성만 바꿉니다.
            if (CombatSkillExecution::IsPhysical(Hit.EffectTags))
            {
                Hit.EffectTags.RemoveTag(Skill_Element_Physical);
                Hit.EffectTags.AddTag(Skill_Element_Fire);
            }
            return {};
        }
        return {};
    }

    int32 ConvertPower(float& Power)
    {
        const int32 Burn = FMath::RoundToInt(FMath::Clamp(Power, 0.f, 9999.f));
        Power = 0.f;
        return Burn;
    }
}
