#include "Game/Snapshot/SnapshotLoadout.h"
#include "Game/Run/RunItemAiRules.h"
#include "Game/Run/RunItemPassives.h"

#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Types/ProjectARandom.h"
#include "Unit/UnitDataRules.h"

namespace
{
    FRunPartyMember MakeWearer(FName ClassId, const FCharacterAppearanceSelection& Appearance, const TArray<FSoftObjectPath>& InnateSkills, const FGameplayTagContainer& TownEffects, int32 TownZone)
    {
        FRunPartyMember Wearer;
        Wearer.TownGrowth.Effects = TownEffects;
        Wearer.TownGrowth.Zone = TownZone;
        Wearer.CharacterId = FGuid(0x5A, 0x4E, 0x41, 0x50);
        Wearer.bCreated = true;
        Wearer.bHasSkillLoadout = true;
        Wearer.ClassId = ClassId;
        Wearer.Appearance = Appearance;
        Wearer.InnateSkills = InnateSkills;
        Wearer.Equipment.bHasLoadout = true;
        Wearer.Equipment.ConditionalSkillVersion = 2;
        return Wearer;
    }

    // Equip into the first slot that accepts the item without displacing anything already worn.
    // 이미 착용한 장비를 밀어내지 않고 받아 주는 첫 슬롯에 장착합니다.
    bool Equip(FRunPartyMember& Wearer, const FRunItemDefinition& Source)
    {
        const URunEquipmentCatalog& EquipmentCatalog = URunEquipmentCatalog::Get();
        const FRunEquipmentProfile* Profile = EquipmentCatalog.ResolveProfile(Source);
        if (!Profile) return false;
        FRunItemDefinition Item = Source;
        // Designed weapons carry their fixed skills exactly as a starting or purchased copy does.
        // 설계 무기는 시작·구매 사본과 똑같이 고정 스킬을 그대로 가집니다.
        if (Item.Tags.HasTag(RunItemShopCatalog::GetWeaponTag())) Item.GrantedSkills = Item.FixedSkills;
        for (const FGameplayTag Slot : URunEquipmentCatalog::GetSlotTags())
        {
            if (!Profile->AllowedSlots.HasTagExact(Slot)) continue;
            FRunPartyMember Candidate = Wearer;
            FRunEquipmentCommand Command;
            Command.CharacterId = Candidate.CharacterId;
            Command.ItemIndex = Candidate.Items.Add(Item);
            Command.TargetSlot = Slot;
            Command.ExpectedRevision = Candidate.Equipment.Revision;
            FText Error;
            if (!RunEquipmentRules::Apply(Candidate, Command, Error) || Candidate.Equipment.Slots.Num() != Wearer.Equipment.Slots.Num() + 1) continue;
            Wearer = MoveTemp(Candidate);
            return true;
        }
        return false;
    }
}

void SnapshotLoadout::BuildMember(const FPartySnapshotMember& Member, const TArray<FSoftObjectPath>& InnateSkills, const TArray<FRunItemDefinition>& Catalog, FRunPartyMember& OutMember)
{
    OutMember = MakeWearer(Member.ClassId, Member.Appearance, InnateSkills, Member.TownEffects, Member.TownZone);
    OutMember.Gold = Member.OpeningGold;
    OutMember.SkillPriority = Member.SkillPriority;
    for (const FName ItemId : Member.EquipmentIds)
    {
        const FRunItemDefinition* Item = Catalog.FindByPredicate([ItemId](const FRunItemDefinition& Candidate) { return Candidate.ItemId == ItemId; });
        if (Item) Equip(OutMember, *Item);
    }
}

const TArray<FRunItemDefinition>* FSnapshotItemCatalog::Get(FText& OutError)
{
    if (!bLoaded)
    {
        bLoaded = true;
        bValid = RunItemShopCatalog::Load(Items, Error);
    }
    OutError = Error;
    return bValid ? &Items : nullptr;
}

#if WITH_EDITOR
TConstArrayView<FRunPartyMember> FSnapshotItemCatalog::SimulationParty;
#endif

TConstArrayView<FRunPartyMember> FSnapshotItemCatalog::GetMirrorParty() const
{
#if WITH_EDITOR
    if (!MirrorParty.IsEmpty()
        && ProjectARandom::IsBalanceSimulation()
        && !SimulationParty.IsEmpty()) return SimulationParty;
#endif
    return MirrorParty;
}

int32 FSnapshotItemCatalog::ResolveMirrorAllySlot(const FPartySnapshot& Snapshot, const FPartySnapshotMember& Member) const
{
    const TConstArrayView<FRunPartyMember> Party = GetMirrorParty();
    const FRunPartyMember* Source = Party.FindByPredicate([&Member](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.SlotIndex == Member.GetMirrorSourceSlot(); });
    if (!Source) return INDEX_NONE;
    // Snapshot membership records who deployed, even when a later save already contains the defeat.
    // 패배가 저장된 뒤에도 출전 당시 생존자는 복제 편성으로 판정합니다.
    const int32 AllySlot = RunItemAiRules::ResolveAllySlot(*Source, Party, false);
    if (AllySlot == INDEX_NONE) return INDEX_NONE;
    // The nth copy of a source may only use the nth copy of its ally. An incomplete last group falls back to normal tactics.
    // 원본의 n번째 사본은 동료의 n번째 사본만 지정하며 마지막 조에 짝이 없으면 기본 전술로 돌아갑니다.
    const auto CopyIndex = [&Snapshot](const FPartySnapshotMember& Copy)
    {
        int32 Index = 0;
        for (const FPartySnapshotMember& Other : Snapshot.Members)
        {
            if (Other.GetMirrorSourceSlot() == Copy.GetMirrorSourceSlot() && Other.FormationSlot < Copy.FormationSlot) ++Index;
        }
        return Index;
    };
    const int32 Group = CopyIndex(Member);
    for (const FPartySnapshotMember& Other : Snapshot.Members)
    {
        if (Other.GetMirrorSourceSlot() == AllySlot && CopyIndex(Other) == Group) return Other.FormationSlot;
    }
    return INDEX_NONE;
}

bool FSnapshotItemCatalog::ResolveMirror(const FPartySnapshotMember& Member, FSnapshotResolvedBuild& OutBuild, FText& OutError, bool bLoadMeshes) const
{
    OutError = FText::FromString(TEXT("상대 편성이 출전 파티의 직업·의상·착용 장비 또는 스킬과 다릅니다."));
    const FRunPartyMember* Source = GetMirrorParty().FindByPredicate([&Member](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.SlotIndex == Member.GetMirrorSourceSlot(); });
    if (!Source
        || Member.MemberId != Member.GetMirrorId(Source->CharacterId)
        || Member.ClassId != Source->ClassId
        || !FCharacterAppearanceSelection::StaticStruct()->CompareScriptStruct(&Member.Appearance, &Source->Appearance, 0)
        || Member.TownEffects != Source->TownGrowth.Effects
        || Member.TownZone != Source->TownGrowth.Zone
        || Member.TownBond != Source->TownGrowth.Bond
        || Member.OpeningGold < 0 || (Member.OpeningGold != 0 && Member.OpeningGold != Source->Gold)
        || Member.SkillPriority != Source->SkillPriority
        || Member.EquipmentIds.Num() != Source->Equipment.Slots.Num()
        || Member.EquipmentSlots.Num() != Member.EquipmentIds.Num()
        || Member.SkillIds.Num() != Source->Skills.Num()) return false;
    for (int32 Index = 0; Index < Member.EquipmentIds.Num(); ++Index)
    {
        const FRunEquipmentSlot& Slot = Source->Equipment.Slots[Index];
        if (!Source->Items.IsValidIndex(Slot.ItemIndex)
            || Member.EquipmentSlots[Index] != Slot.SlotTag
            || Member.EquipmentIds[Index] != RunChoiceLog::ItemKey(Source->Items[Slot.ItemIndex])) return false;
        // Older mirrors omitted the balance. A weapon that spends no gold but scales with it always needs the exact balance.
        // 잔액이 없던 복제 기록을 허용하되 보유 골드에 비례하는 무기는 원본과 잔액이 꼭 맞아야 합니다.
        if (Member.OpeningGold != Source->Gold && Source->Items[Slot.ItemIndex].Tags.HasTagExact(RunItemPassives::Effect("TreasureBlade"))) return false;
    }

    // Read only the equipped copies, including their rolled skills and body layers. The frozen stats already include every bonus.
    // 확정 스킬과 체형별 의상 레이어를 포함해 실제 착용한 사본만 읽습니다. 고정 능력치에는 이미 모든 보너스가 들어 있습니다.
    FSnapshotResolvedBuild Build;
    Build.Stats = Member.Stats;
    Build.bHasLoadout = Source->Equipment.bHasLoadout;
    for (int32 Index = 0; Index < Source->Skills.Num(); ++Index)
    {
        const FSoftObjectPath& Path = Source->Skills[Index];
        if (Member.SkillIds[Index] != RunChoiceLog::SkillKey(Path)) return false;
        Build.Skills.Add(Cast<USkillDefinitionDataAsset>(Path.TryLoad()));
    }
    if (!UnitDataRules::ValidateSkills(Build.Skills, true, OutError) || !RunEquipmentRules::BuildVisuals(*Source, Build.Visuals, OutError, bLoadMeshes)) return false;
    OutBuild = MoveTemp(Build);
    OutError = FText::GetEmpty();
    return true;
}

static bool ApplyTownEffects(const FGameplayTagContainer& Effects, FPartySnapshotStats& Stats, FText& OutError)
{
    // Keep the health ratio and only take away the MP lost with intelligence.
    // 체력 비율을 유지하고 지능과 함께 줄어든 MP만 뺍니다.
    const float MaxHP = Stats.MaxHP;
    const float Intelligence = Stats.Intelligence;
    RunTownEffects::ApplyFinalStats(Effects, Stats.MaxHP, Stats.Strength, Stats.Speed, Stats.Intelligence);
    if (Stats.MaxHP != MaxHP) Stats.CurrentHP = FMath::Clamp(FMath::RoundToFloat(Stats.CurrentHP * Stats.MaxHP / MaxHP), 1.f, Stats.MaxHP);
    if (Stats.Intelligence != Intelligence) Stats.MaxMP = FMath::Clamp(Stats.MaxMP + RunRecoveryRules::GetMaxMPValue(Stats.Intelligence) - RunRecoveryRules::GetMaxMPValue(Intelligence), 0, UnitDataRules::MaxMPValue);
    Stats.CurrentMP = FMath::Min(Stats.CurrentMP, Stats.MaxMP);
    if (!UnitDataRules::IsValidMaxHP(Stats.MaxHP) || !UnitDataRules::IsValidSpeed(Stats.Speed))
    {
        OutError = NSLOCTEXT("SnapshotLoadout", "StatLimits", "상대 장비 적용 후 능력치가 허용 범위를 벗어났습니다.");
        return false;
    }
    OutError = FText::GetEmpty();
    return true;
}

bool SnapshotLoadout::Resolve(const FPartySnapshotMember& Member, const TArray<TObjectPtr<USkillDefinitionDataAsset>>& InnateSkills, FSnapshotResolvedBuild& OutBuild, FText& OutError, FSnapshotItemCatalog* SharedCatalog, bool bLoadMeshes)
{
    OutBuild = FSnapshotResolvedBuild();
    if (Member.OpeningGold < 0)
    {
        OutError = FText::FromString(TEXT("전투 시작 골드는 음수일 수 없습니다."));
        return false;
    }
    OutBuild.Stats = Member.Stats;
    OutBuild.Skills = InnateSkills;
    const RunTownEffects::FRule Town = RunTownEffects::Combine(Member.TownEffects);
    const bool bTownLoadout = Town.Look != RunTownEffects::ELook::None || !Town.Skill.IsNull()
        || !Town.FormSkill.IsNull() || RunTownEffects::Soul(Member.TownEffects).IsValid()
        || RunTownEffects::Lesson(Member.TownEffects).IsValid() || Town.IsTeaching();
    if (Member.EquipmentIds.IsEmpty() && !bTownLoadout) return ApplyTownEffects(Member.TownEffects, OutBuild.Stats, OutError);
    FSnapshotItemCatalog OwnCatalog;
    const TArray<FRunItemDefinition>* Catalog = (SharedCatalog ? SharedCatalog : &OwnCatalog)->Get(OutError);
    if (!Catalog) return false;
    TArray<FSoftObjectPath> InnatePaths;
    for (const USkillDefinitionDataAsset* Skill : InnateSkills) InnatePaths.Add(FSoftObjectPath(Skill));
    FRunPartyMember Wearer;
    BuildMember(Member, InnatePaths, *Catalog, Wearer);
    TArray<FSoftObjectPath> SkillPaths;
    if (!RunEquipmentRules::BuildEquippedSkills(Wearer, SkillPaths, OutError) || !RunEquipmentRules::BuildVisuals(Wearer, OutBuild.Visuals, OutError, bLoadMeshes)) return false;
    OutBuild.Skills.Reset();
    for (const FSoftObjectPath& Path : SkillPaths)
    {
        USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Path.TryLoad());
        if (!Skill)
        {
            OutError = NSLOCTEXT("SnapshotLoadout", "MissingSkill", "상대 장비의 스킬 에셋을 불러오지 못했습니다.");
            return false;
        }
        OutBuild.Skills.Add(Skill);
    }
    OutBuild.bHasLoadout = true;
    // Same bonus rule as a party member: flat HP, then percent HP, stats never below zero.
    // 파티원과 같은 보너스 규칙: 고정 HP 뒤 백분율 HP를 곱하고 능력치는 0 아래로 내려가지 않습니다.
    FRunItemStatBonus Total;
    for (const FRunEquipmentSlot& Slot : Wearer.Equipment.Slots)
    {
        const FRunItemStatBonus& Bonus = Wearer.Items[Slot.ItemIndex].Stats;
        Total.MaxHP += Bonus.MaxHP;
        Total.MaxHPPercent += Bonus.MaxHPPercent;
        Total.Strength += Bonus.Strength;
        Total.Agility += Bonus.Agility;
        Total.Intelligence += Bonus.Intelligence;
        Total.MaxMP += Bonus.MaxMP;
    }
    FPartySnapshotStats& Stats = OutBuild.Stats;
    Stats.MaxHP = FMath::Max(1.f, FMath::RoundToFloat((Member.Stats.MaxHP + Total.MaxHP) * FMath::Max(0.1f, 1.f + Total.MaxHPPercent / 100.f)));
    // Keep the health ratio, or a barely wounded member would drop far below full once equipment raises the maximum.
    // 체력 비율을 유지합니다. 그러지 않으면 조금 다친 파티원도 장비로 최대 HP가 늘 때 체력이 크게 부족해집니다.
    Stats.CurrentHP = FMath::Clamp(FMath::RoundToFloat(Stats.MaxHP * Member.Stats.CurrentHP / Member.Stats.MaxHP), 1.f, Stats.MaxHP);
    Stats.Strength = FMath::Max(0.f, Member.Stats.Strength + Total.Strength);
    Stats.Speed = FMath::Max(1.f, Member.Stats.Speed + Total.Agility);
    Stats.Intelligence = FMath::Max(0.f, Member.Stats.Intelligence + Total.Intelligence);
    Stats.MaxMP = FMath::Clamp(RunRecoveryRules::GetMaxMPValue(Stats.Intelligence) + Total.MaxMP, 0, UnitDataRules::MaxMPValue);
    Stats.CurrentMP = Stats.MaxMP;
    return ApplyTownEffects(Member.TownEffects, Stats, OutError);
}
