#include "Game/Snapshot/SnapshotLoadout.h"

#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Math/RandomStream.h"
#include "Profession/ProfessionBase.h"
#include "Unit/UnitDataRules.h"

namespace
{
    // Restrict fresh draws only. Saved IDs and catalogs predating source tags still resolve as before.
    // 신규 추첨만 제한하고 저장된 ID와 획득 태그가 없는 기존 카탈로그는 그대로 해석합니다.
    bool IsDummyCandidate(const FRunItemDefinition& Item)
    {
        return !Item.ItemId.IsNone()
            && !Item.Tags.HasTag(RunItemCatalog::GetTownSpecialtyTag())
            && !Item.Tags.HasTag(RunItemCatalog::GetMonsterUniqueTag());
    }

    FGameplayTag GetTierRarity(int32 Tier)
    {
        static const TCHAR* Names[] = {TEXT("흰색"), TEXT("파란색"), TEXT("보라색"), TEXT("주황색")};
        return RunItemShopCatalog::ResolveRarityTag(Names[FMath::Clamp(Tier, 0, 3)]);
    }

    FRunPartyMember MakeWearer(FName ClassId, const FCharacterAppearanceSelection& Appearance, const TArray<FSoftObjectPath>& InnateSkills)
    {
        FRunPartyMember Wearer;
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

    bool TryPick(FRunPartyMember& Wearer, TArray<const FRunItemDefinition*> Candidates, FRandomStream& Random, TArray<FName>& OutItemIds)
    {
        while (!Candidates.IsEmpty())
        {
            const int32 Index = Random.RandRange(0, Candidates.Num() - 1);
            const FRunItemDefinition* Item = Candidates[Index];
            Candidates.RemoveAtSwap(Index);
            if (OutItemIds.Contains(Item->ItemId) || !Equip(Wearer, *Item)) continue;
            OutItemIds.Add(Item->ItemId);
            return true;
        }
        return false;
    }
}

void SnapshotLoadout::PickItems(FName ClassId, int32 Tier, FRandomStream& Random, const TArray<FRunItemDefinition>& Catalog, TArray<FName>& OutItemIds)
{
    OutItemIds.Reset();
    const UProfessionBase* Profession = UProfessionBase::FindProfession(ClassId);
    if (!Profession) return;
    const URunEquipmentCatalog& EquipmentCatalog = URunEquipmentCatalog::Get();
    const FGameplayTag Rarity = GetTierRarity(Tier);
    FRunPartyMember Wearer = MakeWearer(ClassId, FCharacterAppearanceSelection(), {});
    // Keep exact-profile draws stable and check equivalent grips before falling back to other grades.
    // 동일 프로필 추첨은 유지하고 다른 등급으로 넘어가기 전에 같은 장착 형태의 후보를 확인합니다.
    for (const FRunStartingEquipment& Starting : Profession->StartingEquipment)
    {
        const FRunItemDefinition* Base = Catalog.FindByPredicate([&Starting](const FRunItemDefinition& Item) { return !Item.ItemId.IsNone() && Starting.Matches(Item.ItemId, Item.Asset); });
        const FRunEquipmentProfile* BaseProfile = Base ? EquipmentCatalog.ResolveProfile(*Base) : nullptr;
        if (!BaseProfile) continue;
        TArray<const FRunItemDefinition*> Graded;
        TArray<const FRunItemDefinition*> Compatible;
        TArray<const FRunItemDefinition*> Any;
        const FGameplayTagContainer Occupied = URunEquipmentCatalog::GetOccupiedSlots(*BaseProfile, Starting.SlotTag);
        for (const FRunItemDefinition& Item : Catalog)
        {
            if (!IsDummyCandidate(Item) || OutItemIds.Contains(Item.ItemId)) continue;
            const FRunEquipmentProfile* Profile = EquipmentCatalog.ResolveProfile(Item);
            if (!Profile) continue;
            if (Profile == BaseProfile)
            {
                Any.Add(&Item);
                if (Item.CatalogRarityTag == Rarity) Graded.Add(&Item);
            }
            else if (Item.CatalogRarityTag == Rarity
                && !Occupied.IsEmpty()
                && BaseProfile->RequiredTags.Matches(Item.Tags)
                && Profile->RequiredTags.Matches(Base->Tags)
                && URunEquipmentCatalog::GetOccupiedSlots(*Profile, Starting.SlotTag) == Occupied)
            {
                Compatible.Add(&Item);
            }
        }
        // Prefer the actual starter at tier zero. A second dagger must still use a distinct ID.
        // 첫 등급에는 실제 시작 장비를 우선하고 두 번째 단검은 별개 ID로 고릅니다.
        if (Tier == 0 && Graded.Contains(Base)) Graded = {Base};
        if (TryPick(Wearer, Graded, Random, OutItemIds)) continue;
        if (!TryPick(Wearer, Compatible, Random, OutItemIds)) TryPick(Wearer, Any, Random, OutItemIds);
    }
    // One armor piece per body slot; the first tier also allows green helmets so AI lines appear early.
    // 부위마다 방어구 하나를 두며 첫 단계는 AI 줄이 일찍 보이도록 초록 투구도 허용합니다.
    const FGameplayTag Green = RunItemShopCatalog::ResolveRarityTag(TEXT("초록색"));
    for (const TCHAR* SlotName : {TEXT("Item.Armor.Head"), TEXT("Item.Armor.Body"), TEXT("Item.Armor.Hands"), TEXT("Item.Armor.Feet")})
    {
        const FGameplayTag SlotTag = FGameplayTag::RequestGameplayTag(SlotName, false);
        if (!SlotTag.IsValid()) continue;
        const bool bHead = FCString::Strcmp(SlotName, TEXT("Item.Armor.Head")) == 0;
        TArray<const FRunItemDefinition*> Graded;
        TArray<const FRunItemDefinition*> Any;
        for (const FRunItemDefinition& Item : Catalog)
        {
            if (!IsDummyCandidate(Item) || !Item.Tags.HasTag(SlotTag)) continue;
            Any.Add(&Item);
            if (Item.CatalogRarityTag == Rarity || (bHead && Tier == 0 && Item.CatalogRarityTag == Green)) Graded.Add(&Item);
        }
        if (!TryPick(Wearer, Graded, Random, OutItemIds)) TryPick(Wearer, Any, Random, OutItemIds);
    }
}

void SnapshotLoadout::BuildMember(const FPartySnapshotMember& Member, const TArray<FSoftObjectPath>& InnateSkills, const TArray<FRunItemDefinition>& Catalog, FRunPartyMember& OutMember)
{
    OutMember = MakeWearer(Member.ClassId, Member.Appearance, InnateSkills);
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

bool SnapshotLoadout::Resolve(const FPartySnapshotMember& Member, const TArray<TObjectPtr<USkillDefinitionDataAsset>>& InnateSkills, FSnapshotResolvedBuild& OutBuild, FText& OutError, FSnapshotItemCatalog* SharedCatalog, bool bLoadMeshes)
{
    OutBuild = FSnapshotResolvedBuild();
    OutBuild.Stats = Member.Stats;
    OutBuild.Skills = InnateSkills;
    if (Member.EquipmentIds.IsEmpty())
    {
        OutError = FText::GetEmpty();
        return true;
    }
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
    const bool bFullHP = Member.Stats.CurrentHP >= Member.Stats.MaxHP;
    Stats.MaxHP = FMath::Max(1.f, FMath::RoundToFloat((Member.Stats.MaxHP + Total.MaxHP) * FMath::Max(0.1f, 1.f + Total.MaxHPPercent / 100.f)));
    Stats.CurrentHP = bFullHP ? Stats.MaxHP : FMath::Min(Member.Stats.CurrentHP, Stats.MaxHP);
    Stats.Strength = FMath::Max(0.f, Member.Stats.Strength + Total.Strength);
    Stats.Speed = FMath::Max(1.f, Member.Stats.Speed + Total.Agility);
    Stats.Intelligence = FMath::Max(0.f, Member.Stats.Intelligence + Total.Intelligence);
    Stats.MaxMP = FMath::Clamp(RunRecoveryRules::GetMaxMPValue(Stats.Intelligence) + Total.MaxMP, 0, UnitDataRules::MaxMPValue);
    Stats.CurrentMP = Stats.MaxMP;
    if (!UnitDataRules::IsValidMaxHP(Stats.MaxHP) || !UnitDataRules::IsValidSpeed(Stats.Speed))
    {
        OutError = NSLOCTEXT("SnapshotLoadout", "StatLimits", "상대 장비 적용 후 능력치가 허용 범위를 벗어났습니다.");
        return false;
    }
    OutError = FText::GetEmpty();
    return true;
}
