#include "Game/Run/RunTownRituals.h"
#include "Game/Run/RunTownFair.h"

#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Combat/Round/CombatReport.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunSkillPriority.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunWeaponActives.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunWorkshop.h"
#include "Types/GameplayTagCandidateSelection.h"

namespace RunTownRituals
{
    static FGameplayTag Tag(const TCHAR* Name)
    {
        return FGameplayTag::RequestGameplayTag(FName(Name));
    }

    static FGameplayTag Cost()
    {
        return Tag(TEXT("Town.Effect.Soul.Owner"));
    }

    static FGameplayTag Stone(FName Action)
    {
        FString Name = Action.ToString();
        if (!Name.RemoveFromStart(TEXT("Skill.Active."))) return {};
        return FGameplayTag::RequestGameplayTag(FName(*(TEXT("Town.Effect.Soul.Skill.") + Name)), false);
    }

    static FName Key(const FString& Verb, FGuid Character, FGuid Source = {})
    {
        return FName(*(Verb + TEXT("_") + Character.ToString() + TEXT("_") + Source.ToString()));
    }

    static bool Gear(const FRunPartyMember& Member, TArray<FRunEquipmentVisual>& Equipment, TArray<FCombatRoundSkill>& Skills)
    {
        FText Error;
        FCombatRoundUnitView Unit;
        Unit.UnitId = 0;
        TSet<FSoftObjectPath> Replaced;
        if (!RunEquipmentRules::BuildVisuals(Member, Equipment, Error, false)) return false;
        return RunWeaponActives::Append(Equipment, Unit, Skills, Replaced, Error, Member.TownGrowth.Effects);
    }

    static void ResetBuild(FRunPartyMember& Member)
    {
        FGameplayTagContainer Keep;
        const FGameplayTag Class = Tag(TEXT("Town.Effect.Class"));
        const FGameplayTag Shadow = Tag(TEXT("Town.Effect.Shadow"));
        for (FGameplayTag Effect : Member.TownGrowth.Effects)
        {
            if (Effect.MatchesTag(Class) || Effect.MatchesTag(RunTownEffects::GetConstraintTag())
                || Effect.MatchesTag(Shadow)) continue;
            Keep.AddTag(Effect);
        }
        Member.TownGrowth.Effects = Keep;
        Member.SkillPriority = {};
    }

    static int32 Total(const FRunTownGrowth& Growth)
    {
        return Growth.Strength + Growth.Agility + Growth.Intelligence + Growth.MaxHP;
    }

    static bool Substitute(FRunPartyMember& Member, const FRunMirrorBuild& Offer)
    {
        if (Member.TownGrowth.Effects.HasTagExact(Cost()) || Member.Equipment.Revision == MAX_int32
            || Offer.Worn.Num() != Member.Equipment.Slots.FilterByPredicate([&](const auto& Slot)
            {
                return Member.Items.IsValidIndex(Slot.ItemIndex) && !RunEquipmentRules::IsStartingOutfit(Member.Items[Slot.ItemIndex]);
            }).Num()
            || Member.Items.ContainsByPredicate([](const auto& Item) { return Item.IsFutureLoan(); })) return false;
        auto& Growth = Member.TownGrowth;
        if (Total(Growth) != Offer.Strength + Offer.Speed + Offer.Magic + Offer.Health) return false;
        for (const auto& Copy : Offer.Worn)
        {
            const int32 Index = RunEquipmentRules::FindItemIndexAtSlot(Member, Copy.Slot);
            if (!Member.Items.IsValidIndex(Index) || Member.Items[Index].ItemInstanceId != Copy.From
                || RunWorkshop::Rank(Member.Items[Index]) != RunWorkshop::Rank(Copy.Item)) return false;
            Member.Items[Index] = Copy.Item;
        }
        ResetBuild(Member);
        ++Member.Equipment.Revision;
        Growth.Strength = Offer.Strength;
        Growth.Agility = Offer.Speed;
        Growth.Intelligence = Offer.Magic;
        Growth.MaxHP = Offer.Health;
        FText Error;
        return RunTownEffects::Validate(Growth) && RunEquipmentRules::Validate(Member, Error)
            && RunEquipmentRules::BuildEquippedSkills(Member, Member.Skills, Error);
    }

    static bool Reflect(const URunSaveGame& Save, const FRunPartyMember& Member, FRunMirrorBuild& Offer, int32 Visit)
    {
        FRandomStream Stream(HashCombine(GetTypeHash(Save.Identity.RunId), HashCombine(GetTypeHash(Member.CharacterId), Visit)));
        FGameplayTagContainer Families;
        const FGameplayTag Weapon = RunItemShopCatalog::GetWeaponTag();
        for (const auto& Slot : Member.Equipment.Slots)
        {
            if (!Member.Items.IsValidIndex(Slot.ItemIndex)) return false;
            for (FGameplayTag Type : Member.Items[Slot.ItemIndex].Tags)
            {
                if (Type != Weapon && Type.MatchesTag(Weapon)) Families.AddTag(Type);
            }
        }
        FRunPartyMember Test = Member;
        ResetBuild(Test);
        Offer.Character = Member.CharacterId;
        Offer.Visit = Visit;
        bool bMagic = false;
        for (const auto& Slot : Member.Equipment.Slots)
        {
            const auto& Old = Member.Items[Slot.ItemIndex];
            if (RunEquipmentRules::IsStartingOutfit(Old)) continue;
            const bool bWeapon = EquipmentCombatRules::IsDamageWeapon(Old.Tags);
            TArray<FGameplayTagWeightedCandidate> Pool;
            TArray<const FRunItemDefinition*> Items;
            for (const auto& Item : Save.ItemShopState.Catalog)
            {
                if (!Item.Tags.HasTag(RunItemCatalog::GetCommonTag()) || Item.Tags.HasTag(RunItemCatalog::GetDrawSuspendedTag())
                    || RunWorkshop::Rank(Item) != RunWorkshop::Rank(Old)
                    || !RunWeaponSkillRules::CanGenerate(Item, Save.WeaponSkillRules)) continue;
                const auto* Profile = URunEquipmentCatalog::Get().ResolveProfile(Item);
                if (!Profile || !Profile->AllowedSlots.HasTagExact(Slot.SlotTag)) continue;
                if (bWeapon && (!EquipmentCombatRules::IsDamageWeapon(Item.Tags) || Item.Tags.HasAnyExact(Families))) continue;
                Test.Items[Slot.ItemIndex] = Item;
                FText Error;
                if (!RunEquipmentRules::Validate(Test, Error)) continue;
                Pool.AddDefaulted_GetRef().Tags = Item.Tags;
                Items.Add(&Item);
            }
            TArray<int32> Picks;
            if (Items.IsEmpty() || !GameplayTagCandidateSelection::Select(Pool, {}, 1, false, Stream, Picks)) return false;
            auto& Copy = Offer.Worn.AddDefaulted_GetRef();
            Copy.From = Old.ItemInstanceId;
            Copy.Slot = Slot.SlotTag;
            FText Error;
            if (!RunWeaponSkillRules::Generate(*Items[Picks[0]], Save.WeaponSkillRules, Stream, Copy.Item, Error)) return false;
            Copy.Item.ItemInstanceId = FGuid::Combine(FGuid::Combine(Save.Identity.RunId, Old.ItemInstanceId), FGuid(0, 0, Visit, Slot.ItemIndex + 1));
            Test.Items[Slot.ItemIndex] = Copy.Item;
            bMagic |= Copy.Item.Tags.HasTag(Tag(TEXT("Item.Weapon.StaffWand")));
        }
        const int32 Sum = Total(Member.TownGrowth);
        Offer.Speed = Sum / 4;
        Offer.Health = Sum / 5;
        if (bMagic) Offer.Magic = Sum - Offer.Speed - Offer.Health;
        else Offer.Strength = Sum - Offer.Speed - Offer.Health;
        return !Offer.Worn.IsEmpty() || Sum != 0;
    }

    void Prepare(URunSaveGame& Save)
    {
        const auto* Event = RunTownEncounters::Find(TEXT("SaltLake_Mirror"));
        if (!Event || !Event->TownTags.HasTagExact(Save.EncounterProgress.TownTag)) return;
        const int32 Visit = RunTownServices::VisitNumber(Save.EncounterProgress.AfterCompletedNodeCount);
        auto& State = Save.TargetRun.TownEncounter;
        for (const auto& Member : Save.Party)
        {
            if (!Member.bCreated || Member.CurrentHP == 0.f
                || State.Mirrors.ContainsByPredicate([&](const auto& Old) { return Old.Character == Member.CharacterId && Old.Visit == Visit; })) continue;
            FRunMirrorBuild Offer;
            if (Reflect(Save, Member, Offer, Visit)) State.Mirrors.Add(MoveTemp(Offer));
        }
    }

    static FText Describe(const FRunPartyMember& Member, const FProfessionDefinition& Stats)
    {
        TArray<FString> Parts;
        Parts.Add(FString::Printf(TEXT("HP %.0f · MP %.0f · 힘 %.0f · 민첩 %.0f · 지능 %.0f"),
            double(Stats.MaxHP), double(Stats.MaxMP), double(Stats.Strength), double(Stats.Speed), double(Stats.Intelligence)));
        for (const auto& Slot : Member.Equipment.Slots)
        {
            if (Member.Items.IsValidIndex(Slot.ItemIndex)) Parts.Add(Member.Items[Slot.ItemIndex].DisplayName.ToString());
        }
        TArray<FRunEquipmentVisual> Equipment;
        TArray<FCombatRoundSkill> Skills;
        if (Gear(Member, Equipment, Skills)) for (const auto& Skill : Skills) Parts.Add(Skill.Name.ToString());
        const FText Traits = RunTownEffects::DescribeTransformations(Member.TownGrowth.Effects);
        if (!Traits.IsEmpty()) Parts.Add(Traits.ToString());
        return FText::FromString(FString::Join(Parts, TEXT(" · ")));
    }

    enum class EOperation : uint8
    {
        Create,
        Wear,
        Remove,
        Break,
        Trade,
        Seal,
        Install
    };

    struct FAction
    {
        FRunRitualOption Choice;
        EOperation Op;
        FGuid Target;
        FGuid Source;
        FGameplayTag Effect;
    };

    static TArray<FAction> Actions(const URunStateSubsystem& Run, const FRunTownEncounterState& State, EMode Mode, const TArray<FRunPartyMember>& Party, const FRunPartyMember& Actor, int32 Visit)
    {
        TArray<FAction> List;
        const auto Add = [&](EOperation Op, FName Id, FGuid Character, FGuid Source, FGameplayTag Effect, FText Title, FText Detail, FText Note)
        {
            FAction& Action = List.AddDefaulted_GetRef();
            Action.Choice.Id = Id;
            Action.Choice.Name = Title;
            Action.Choice.Detail = Detail;
            Action.Choice.Result = Note;
            Action.Op = Op;
            Action.Target = Character;
            Action.Source = Source;
            Action.Effect = Effect;
        };
        FText Error;
        for (const auto& Member : Party)
        {
            const FGuid Id = Member.CharacterId;
            if (!Member.bCreated || Member.CurrentHP == 0.f
                || (State.bPerCharacter && Actor.CharacterId != Id)) continue;
            FProfessionDefinition Before;
            if (!Run.ResolveMemberProfession(Member, Before, Error)) continue;
            const auto& Effects = Member.TownGrowth.Effects;
            if (Mode == EMode::Pearl || Mode == EMode::Engine)
            {
                if (Id != Actor.CharacterId || Member.Equipment.Revision == MAX_int32) continue;
                const bool bSeal = Mode == EMode::Pearl;
                for (const auto& Slot : Member.Equipment.Slots)
                {
                    if (!Member.Items.IsValidIndex(Slot.ItemIndex)) continue;
                    const auto& Item = Member.Items[Slot.ItemIndex];
                    if (RunEquipmentRules::IsStartingOutfit(Item) || Item.IsFutureLoan()
                        || Item.Upgrade.IsValid() || !Item.ItemInstanceId.IsValid()) continue;
                    const auto Effect = Tag(bSeal ? TEXT("Item.Upgrade.Pearl.Sealed") : TEXT("Item.Upgrade.Engine"));
                    const FText Note = FText::FromString(bSeal ? TEXT("장착 해제 · 퀘스트 1회") : TEXT("100% → 130% · 5회째 고장"));
                    const FName ActionId = Key(Effect.ToString(), Id, Item.ItemInstanceId);
                    Add(bSeal ? EOperation::Seal : EOperation::Install, ActionId, Id, Item.ItemInstanceId, Effect, Item.DisplayName, Member.CharacterName, Note);
                }
            }
            else if (Mode == EMode::Mirror)
            {
                const auto* Offer = State.Mirrors.FindByPredicate([&](const auto& Entry) { return Entry.Character == Id && Entry.Visit == Visit; });
                FRunPartyMember Copy = Member;
                FProfessionDefinition After;
                if (!Offer || !Substitute(Copy, *Offer)
                    || !Run.ResolveMemberProfession(Copy, After, Error)) continue;
                Add(EOperation::Trade, Key(TEXT("Mirror"), Id), Id, {}, {}, Member.CharacterName, Describe(Member, Before), Describe(Copy, After));
            }
            else if (Mode == EMode::Extract)
            {
                if (Effects.HasTagExact(Cost()) || (!State.bPerCharacter && !State.Souls.IsEmpty())) continue;
                FRunPartyMember Original = Member;
                for (const auto& Gem : State.Souls) Original.TownGrowth.Effects.RemoveTag(Gem.Effect);
                TArray<FRunEquipmentVisual> Equipment;
                TArray<FCombatRoundSkill> Skills;
                if (!Gear(Original, Equipment, Skills)) continue;
                FRunPartyMember Reduced = Member;
                Reduced.TownGrowth.Effects.AddTag(Cost());
                FProfessionDefinition After;
                if (!Run.ResolveMemberProfession(Reduced, After, Error)) continue;
                const FText Loss = FText::Format(FText::FromString(TEXT("최대 HP {0} → {1}")), Before.MaxHP, After.MaxHP);
                for (const auto& Skill : Skills)
                {
                    const FGameplayTag Effect = Stone(Skill.SkillId);
                    if (!Effect.IsValid() || !RunTownEffects::Find(Effect)) continue;
                    Add(EOperation::Create, Key(Skill.SkillId.ToString(), Id), Id, {}, Effect, Member.CharacterName, Skill.Name, Loss);
                }
            }
            else for (const auto& Gem : State.Souls)
            {
                const auto* Rule = RunTownEffects::Find(Gem.Effect);
                if (!Rule) continue;
                if (Gem.Owner == Id)
                {
                    FRunPartyMember Restored = Member;
                    Restored.TownGrowth.Effects.RemoveTag(Cost());
                    FProfessionDefinition After;
                    if (!Run.ResolveMemberProfession(Restored, After, Error)) continue;
                    const auto Gain = FText::Format(FText::FromString(TEXT("파괴 · 최대 HP {0} → {1}")), Before.MaxHP, After.MaxHP);
                    Add(EOperation::Break, Key(TEXT("Break"), Id, Gem.Request), Id, Gem.Request, Gem.Effect, Member.CharacterName, Rule->Name, Gain);
                    continue;
                }
                if (Gem.Bearer == Id)
                {
                    Add(EOperation::Remove, Key(TEXT("Remove"), Id, Gem.Request), Id, Gem.Request, Gem.Effect, Member.CharacterName, Rule->Name, FText::FromString(TEXT("해제")));
                    continue;
                }
                if (Gem.Bearer.IsValid() || RunTownEffects::Soul(Effects).IsValid()) continue;
                FRunPartyMember Equipped = Member;
                Equipped.TownGrowth.Effects.AddTag(Gem.Effect);
                TArray<FRunEquipmentVisual> Equipment;
                TArray<FCombatRoundSkill> Skills;
                if (!Gear(Equipped, Equipment, Skills)) continue;
                const auto* Skill = Skills.FindByPredicate([&](const auto& Entry) { return Entry.SkillId == Rule->SoulSkill.GetTagName(); });
                if (!Skill) continue;
                const float Stat = Skill->bUseEquippedWeaponDamage ? Before.Strength : Before.Intelligence;
                const float Power = FMath::Max(Skill->Power, EquipmentCombatRules::LessonPower(Equipment));
                const auto Note = FText::Format(FText::FromString(TEXT("장착 · 예상 {0} · MP {1}")), FMath::RoundToInt((Stat + Power) * Skill->Variant.PowerScale), Skill->MPCost);
                Add(EOperation::Wear, Key(TEXT("Wear"), Id, Gem.Request), Id, Gem.Request, Gem.Effect, Member.CharacterName, Rule->Name, Note);
            }
        }
        return List;
    }

    void Fill(const URunStateSubsystem& Run, FRunTownEncounterView& View, const FRunTownEncounterState& State, EMode Mode,
        const TArray<FRunPartyMember>& Party, const FRunPartyMember& Member, int32 Visit)
    {
        if (View.Remaining <= 0) return;
        if (Mode == EMode::Fair)
        {
            RunTownFair::Fill(Run, View, State, Member, Visit);
            return;
        }
        for (const FAction& Entry : Actions(Run, State, Mode, Party, Member, Visit)) View.Rituals.Add(Entry.Choice);
    }

    bool Apply(const URunStateSubsystem& Run, URunSaveGame& Save, const FRunTownEncounterCommand& Order, EMode Mode, FText& Error)
    {
        Error = FText::FromString(TEXT("상태가 바뀌었습니다. 다시 선택해 주세요."));
        if (Order.Wager || Order.WorkshopId.IsValid()
            || !Order.Materials.IsEmpty() || Order.OptionId.IsNone()) return false;
        auto& State = Save.TargetRun.TownEncounter;
        const auto Lookup = [&](FGuid Id) { return Save.Party.FindByPredicate([&](const auto& Member) { return Member.CharacterId == Id; }); };
        const auto* Actor = Lookup(Order.CharacterId);
        if (!Actor) return false;
        const auto List = Actions(Run, State, Mode, Save.Party, *Actor, Order.Visit);
        const auto* Action = List.FindByPredicate([&](const auto& It) { return It.Choice.Id == Order.OptionId; });
        if (!Action) return false;
        auto* Target = Lookup(Action->Target);
        FProfessionDefinition Before;
        if (!Target || !Run.ResolveMemberProfession(*Target, Before, Error)) return false;
        auto& Effects = Target->TownGrowth.Effects;
        if (Action->Op == EOperation::Seal || Action->Op == EOperation::Install)
        {
            const int32 Index = Target->Items.IndexOfByPredicate([&](const auto& Item) { return Item.ItemInstanceId == Action->Source; });
            if (Index == INDEX_NONE) return false;
            if (Action->Op == EOperation::Seal)
            {
                FRunEquipmentCommand Unequip;
                Unequip.CharacterId = Target->CharacterId;
                Unequip.ItemIndex = Index;
                Unequip.ExpectedRevision = Target->Equipment.Revision;
                if (!RunEquipmentRules::Apply(*Target, Unequip, Error)) return false;
            }
            else ++Target->Equipment.Revision;
            Target->Items[Index].Upgrade = Action->Effect;
        }
        else if (Action->Op == EOperation::Trade)
        {
            const auto* Offer = State.Mirrors.FindByPredicate([&](const auto& Entry) { return Entry.Character == Action->Target && Entry.Visit == Order.Visit; });
            if (!Offer || !Substitute(*Target, *Offer)) return false;
        }
        else if (Action->Op == EOperation::Create)
        {
            Effects.AddTag(Cost());
            auto& Gem = State.Souls.AddDefaulted_GetRef();
            Gem.Owner = Action->Target;
            Gem.Effect = Action->Effect;
            Gem.Request = Order.RequestId;
        }
        else
        {
            const int32 Index = State.Souls.IndexOfByPredicate([&](const auto& Gem) { return Gem.Request == Action->Source; });
            if (Index == INDEX_NONE) return false;
            auto& Gem = State.Souls[Index];
            if (auto* Bearer = Lookup(Gem.Bearer); Gem.Bearer.IsValid() && Bearer) Bearer->TownGrowth.Effects.RemoveTag(Gem.Effect);
            Gem.Bearer.Invalidate();
            if (Action->Op == EOperation::Wear)
            {
                Effects.AddTag(Gem.Effect);
                Gem.Bearer = Action->Target;
            }
            else if (Action->Op == EOperation::Break)
            {
                Effects.RemoveTag(Cost());
                State.Souls.RemoveAt(Index);
            }
        }
        FProfessionDefinition After;
        if (!RunTownEffects::Validate(Target->TownGrowth) || !Run.ResolveMemberProfession(*Target, After, Error)) return false;
        if (Target->CurrentHP > 0.f && Before.MaxHP > 0.f)
        {
            const float Limit = RunTownEffects::RecoveryLimit(*Target, After.MaxHP);
            Target->CurrentHP = FMath::Clamp(Target->CurrentHP * After.MaxHP / Before.MaxHP, 1.f, Limit);
        }
        if (Target->CurrentMP >= 0.f) Target->CurrentMP = Before.MaxMP > 0 ? FMath::Clamp(Target->CurrentMP * After.MaxMP / Before.MaxMP, 0.f, float(After.MaxMP)) : 0.f;
        auto& Record = State.Records.AddDefaulted_GetRef();
        Record.Request = Order;
        Record.OptionId = Order.OptionId;
        Record.Item = FText::Join(FText::FromString(TEXT(" · ")), Action->Choice.Name, Action->Choice.Detail, Action->Choice.Result);
        RunChoiceLog::Add(Save, ERunChoiceKind::Service, Order.EncounterId, Action->Target, Order.OptionId);
        Error = FText::GetEmpty();
        return true;
    }

    void OpenPearls(URunSaveGame& Save, const FCombatReport* Report)
    {
        const int32 Index = Save.CompletedNodes.Num();
        if (!Save.TargetRun.IsTownRun() || Index % 2 != 0
            || Save.TargetRun.Gladiators.IsOpen(Index) || RunCompanions::IsTrial(Save.TargetRun, Index)) return;
        for (auto& Member : Save.Party)
        {
            if (!Member.bCreated) continue;
            for (auto& Item : Member.Items)
            {
                if (!Item.IsSealed()) continue;
                const auto* Row = Report ? Report->Units.FindByPredicate([&](const auto& Unit) { return Unit.PartySlot == Member.SlotIndex; }) : nullptr;
                Item.Upgrade = Tag(Row && Row->MagicalLoss > Row->PhysicalLoss ? TEXT("Item.Upgrade.Pearl.Prism") : TEXT("Item.Upgrade.Pearl.Shell"));
                if (Member.Equipment.Revision < MAX_int32) ++Member.Equipment.Revision;
            }
        }
    }

    bool Validate(const URunSaveGame& Save)
    {
        const auto& State = Save.TargetRun.TownEncounter;
        if (!State.bPerCharacter && State.Souls.Num() > 1) return false;
        TSet<FGuid> Owners;
        TMap<FGuid, FGameplayTag> Worn;
        for (const auto& Gem : State.Souls)
        {
            const auto* Rule = RunTownEffects::Find(Gem.Effect);
            if (!Rule || !Rule->SoulSkill.IsValid()
                || !Gem.Owner.IsValid() || Gem.Owner == Gem.Bearer
                || Owners.Contains(Gem.Owner) || Worn.Contains(Gem.Bearer)) return false;
            const auto* Created = State.Records.FindByPredicate([&](const auto& Record) { return Record.Request.RequestId == Gem.Request; });
            if (!Created || Created->Request.EncounterId != TEXT("Crystal_Extract")
                || Created->OptionId != Key(Rule->SoulSkill.ToString(), Gem.Owner)
                || (State.bPerCharacter && Created->Request.CharacterId != Gem.Owner)) return false;
            Owners.Add(Gem.Owner);
            if (Gem.Bearer.IsValid()) Worn.Add(Gem.Bearer, Gem.Effect);
        }
        for (const auto& Member : Save.Party)
        {
            if (!Member.bCreated) continue;
            for (int32 Index = 0; Index < Member.Items.Num(); ++Index)
            {
                const auto& Item = Member.Items[Index];
                if (!Item.Upgrade.IsValid()) continue;
                const bool bEngine = Item.Upgrade == Tag(TEXT("Item.Upgrade.Engine"));
                if (Item.IsSealed() && RunEquipmentRules::IsItemEquipped(Member, Index)) return false;
                if (!bEngine && !Item.IsSealed()
                    && Item.Upgrade != Tag(TEXT("Item.Upgrade.Pearl.Prism")) && Item.Upgrade != Tag(TEXT("Item.Upgrade.Pearl.Shell"))) return false;
                const FString Verb = bEngine ? TEXT("Item.Upgrade.Engine") : TEXT("Item.Upgrade.Pearl.Sealed");
                if (!State.Records.ContainsByPredicate([&](const auto& Record)
                {
                    const auto& Order = Record.Request;
                    return Order.EncounterId == (bEngine ? TEXT("Steam_Engine") : TEXT("Atlantis_Pearl"))
                        && Order.OptionId == Key(Verb, Order.CharacterId, Item.ItemInstanceId);
                })) return false;
            }
            const auto& Effects = Member.TownGrowth.Effects;
            if (Effects.HasTagExact(Cost()) != (Owners.Remove(Member.CharacterId) != 0)) return false;
            const FGameplayTag Expected = Worn.FindRef(Member.CharacterId);
            if (Expected.IsValid() ? !Effects.HasTagExact(Expected) : RunTownEffects::Soul(Effects).IsValid()) return false;
            Worn.Remove(Member.CharacterId);
        }
        TSet<TPair<FGuid, int32>> Seen;
        for (const auto& Offer : State.Mirrors)
        {
            const auto Id = MakeTuple(Offer.Character, Offer.Visit);
            if (Seen.Contains(Id) || !Offer.Character.IsValid()
                || !FMath::IsWithinInclusive(Offer.Visit, 1, 12)
                || Offer.Worn.Num() > URunEquipmentCatalog::GetSlotTags().Num()) return false;
            Seen.Add(Id);
            TSet<FGameplayTag> Slots;
            for (const auto& Entry : Offer.Worn)
            {
                if (!Entry.Item.ItemInstanceId.IsValid() || Slots.Contains(Entry.Slot)
                    || !Save.ItemShopState.Catalog.ContainsByPredicate([&](const auto& Item) { return Item.ItemId == Entry.Item.ItemId; })) return false;
                Slots.Add(Entry.Slot);
            }
        }
        return Owners.IsEmpty() && Worn.IsEmpty();
    }
}
