#include "Game/Run/RunEquipmentRules.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "DataAsset/CharacterAppearanceCatalog.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemPassives.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "NativeGameplayTags.h"
#include "Profession/ProfessionBase.h"
#include "Types/ProjectACsv.h"
#include "Unit/UnitDataRules.h"

DEFINE_LOG_CATEGORY_STATIC(LogRunEquipment, Log, All);
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemStarterSource, "Item.Source.Starter");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemRarityGray, "Item.Rarity.Gray");

namespace
{
    struct FStartingOutfitPiece
    {
        FName ClassId;
        FName OutfitId;
        FName IconId;
        FRunItemDefinition Item;
        TArray<FSoftObjectPath> PreviousVisuals;
    };

    bool ParseOutfitMeshes(const TCHAR* Cell, TArray<FSoftObjectPath>& OutMeshes)
    {
        TArray<FString> Paths;
        FString(Cell).ParseIntoArray(Paths, TEXT(";"));
        for (const FString& Path : Paths)
        {
            if (!RunItemShopCatalog::IsTopLevelGameObjectPath(OutMeshes.Emplace_GetRef(Path))) return false;
        }
        return true;
    }

    // Starter clothing has its own source and grade, outside every shop, reward and skill draw.
    // 시작 의상은 상점·보상·스킬 추첨에 포함되지 않는 별도 출처와 등급을 사용합니다.
    TArray<FStartingOutfitPiece> LoadStartingOutfits()
    {
        FString CsvText;
        if (!ProjectACsv::LoadDataCatalog(TEXT("STARTING_OUTFITS.csv"), CsvText)) return {};
        const FCsvParser Parser(MoveTemp(CsvText));
        const FCsvParser::FRows& Rows = Parser.GetRows();
        const TCHAR* Headers[] = {TEXT("직업 ID"), TEXT("아이템 ID"), TEXT("이름"), TEXT("장비 태그"), TEXT("외형 에셋"), TEXT("추가 에셋"), TEXT("아이콘 ID"), TEXT("의상 ID"), TEXT("이전 외형 에셋")};
        if (!ProjectACsv::HasExactHeader(Rows, Headers)) return {};
        FGameplayTagContainer Categories;
        Categories.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Body")));
        Categories.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Hands")));
        Categories.AddTag(RunItemCatalog::GetFeetTag());
        TArray<FStartingOutfitPiece> Pieces;
        TSet<FName> ItemIds;
        TMap<FName, FGameplayTagContainer> OutfitSlots;
        TMap<FName, FName> OutfitClasses;
        for (int32 Index = 1; Index < Rows.Num(); ++Index)
        {
            const TArray<const TCHAR*>& Row = Rows[Index];
            if (Row.Num() != UE_ARRAY_COUNT(Headers)) return {};
            FStartingOutfitPiece& Piece = Pieces.AddDefaulted_GetRef();
            Piece.ClassId = FName(Row[0]);
            Piece.IconId = FName(Row[6]);
            Piece.OutfitId = FName(Row[7]);
            FRunItemDefinition& Item = Piece.Item;
            Item.ItemId = FName(Row[1]);
            Item.DisplayName = FText::FromString(Row[2]);
            const FGameplayTag Category = FGameplayTag::RequestGameplayTag(FName(Row[3]), false);
            Item.Asset = FSoftObjectPath(Row[4]);
            FGameplayTagContainer& Slots = OutfitSlots.FindOrAdd(Piece.OutfitId);
            if (Piece.ClassId.IsNone()
                || Piece.OutfitId.IsNone()
                || OutfitClasses.FindOrAdd(Piece.OutfitId, Piece.ClassId) != Piece.ClassId
                || Slots.HasTagExact(Category)
                || Piece.IconId.IsNone()
                || Item.ItemId.IsNone()
                || ItemIds.Contains(Item.ItemId)
                || Item.DisplayName.IsEmpty()
                || !Categories.HasTagExact(Category)
                || !RunItemShopCatalog::IsTopLevelGameObjectPath(Item.Asset)) return {};
            Slots.AddTag(Category);
            ItemIds.Add(Item.ItemId);
            if (!ParseOutfitMeshes(Row[5], Item.ExtraVisualAssets) || !ParseOutfitMeshes(Row[8], Piece.PreviousVisuals)) return {};
            Item.Tags.AddTag(RunItemCatalog::GetEquipmentTag());
            Item.Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Armor")));
            Item.Tags.AddTag(Category);
            Item.Tags.AddTag(TAG_ItemStarterSource);
            Item.Price = 0;
            Item.WeaponDamage = 0.f;
            Item.CatalogRarityTag = TAG_ItemRarityGray;
            Item.RarityTag = TAG_ItemRarityGray;
            Item.GenerationVersion = 1;
        }
        for (const auto& Entry : OutfitSlots)
        {
            if (!Entry.Value.HasAllExact(Categories)) return {};
        }
        return Pieces;
    }

    const TArray<FStartingOutfitPiece>& GetStartingOutfits()
    {
        static const TArray<FStartingOutfitPiece> Pieces = LoadStartingOutfits();
        return Pieces;
    }

    const FStartingOutfitPiece* FindStartingPiece(FName ItemId)
    {
        return GetStartingOutfits().FindByPredicate([ItemId](const FStartingOutfitPiece& Entry) { return Entry.Item.ItemId == ItemId; });
    }

    // Saved items retain their catalog identity and stats. Only their weapon mesh and its grip follow the current design.
    // 저장 아이템의 카탈로그 식별자와 능력치는 유지하고 무기 메시와 그립만 현재 기획을 따릅니다.
    FSoftObjectPath ResolveVisualSource(const FRunItemDefinition& Item)
    {
        if (Item.ItemId.IsNone() || !Item.Tags.HasTag(RunItemShopCatalog::GetWeaponTag())) return Item.Asset;
        const FRunItemDesignEntry* Entry = RunItemCatalog::FindEntry(Item.ItemId);
        return Entry ? Entry->VisualAsset : Item.Asset;
    }

    bool IsMeshClass(const UClass* Class)
    {
        return Class && (Class->IsChildOf<UStaticMesh>() || Class->IsChildOf<USkeletalMesh>());
    }

    // A check that does not need the mesh itself takes its class from memory or the asset registry.
    // Anything the registry cannot confirm as a mesh (unscanned, redirected, missing) falls back to loading, so a mesh is rejected only when it cannot load.
    // 메시 자체가 필요 없는 확인은 메모리나 에셋 레지스트리에서 클래스를 얻습니다.
    // 레지스트리가 메시로 확인하지 못하면(미스캔·리디렉터·누락) 로드로 넘어가므로, 로드할 수 없을 때만 메시를 거부합니다.
    const UClass* ResolveMeshClass(const FSoftObjectPath& Path, bool bLoadMeshes)
    {
        if (const UObject* Loaded = Path.ResolveObject()) return Loaded->GetClass();
        if (!bLoadMeshes)
        {
            const IAssetRegistry* Registry = IAssetRegistry::Get();
            const UClass* Known = Registry ? Registry->GetAssetByObjectPath(Path).GetClass() : nullptr;
            if (IsMeshClass(Known)) return Known;
        }
        const UObject* Mesh = Path.TryLoad();
        return Mesh ? Mesh->GetClass() : nullptr;
    }

    // Keeps ConditionalSkillVersion 1 saves loading with the retired equipment-combination skills; new loadouts use version 2 intrinsic skills.
    // ConditionalSkillVersion 1 저장의 이전 장비 조합 스킬을 유지하기 위한 경로이며 새 장비 구성은 버전 2 기본 스킬을 사용합니다.
    bool AppendConditionalSkills(const FRunPartyMember& Member, TArray<FSoftObjectPath>& Skills, FText& OutError)
    {
        TArray<FRunEquipmentVisual> Equipment;
        for (const FRunEquipmentSlot& Slot : Member.Equipment.Slots)
        {
            if (!Member.Items.IsValidIndex(Slot.ItemIndex)) return false;
            const FRunItemDefinition& Item = Member.Items[Slot.ItemIndex];
            FRunEquipmentVisual& Entry = Equipment.AddDefaulted_GetRef();
            Entry.SlotTag = Slot.SlotTag;
            Entry.ItemTags = Item.Tags;
        }
        for (const FSoftObjectPath& Path : GetDefault<UEquipmentCombatRules>()->ConditionalSkills)
        {
            const USkillDefinitionDataAsset* Asset = Cast<USkillDefinitionDataAsset>(Path.TryLoad());
            FCombatRoundSkill Definition;
            if (!Asset
                || !Asset->ResolveRoundSkill(Definition, OutError)
                || Definition.RequiredEquipment.IsEmpty())
            {
                OutError = NSLOCTEXT("RunEquipment", "MissingConditionalSkill", "장비 조합 스킬의 작성된 에셋 또는 조건이 없습니다.");
                return false;
            }
            if (EquipmentCombatRules::Matches(Equipment, Definition.RequiredEquipment)) Skills.AddUnique(Path);
            else Skills.Remove(Path);
        }
        OutError = FText::GetEmpty();
        return true;
    }
}

// Inspect actual anchors so a single two-handed item never conflicts with itself.
// 양손 장비 한 개를 두 아이템으로 보지 않도록 실제 장착 기준 슬롯만 확인합니다.
static int32 FindBowConflict(const FRunPartyMember& Member)
{
    const FGameplayTag Main = URunEquipmentCatalog::GetWeaponSlot(0);
    const FGameplayTag Off = URunEquipmentCatalog::GetWeaponSlot(1);
    bool bBow = false;
    int32 Incompatible = INDEX_NONE;
    for (const FRunEquipmentSlot& Slot : Member.Equipment.Slots)
    {
        if (!Member.Items.IsValidIndex(Slot.ItemIndex)) continue;
        const FGameplayTagContainer& Tags = Member.Items[Slot.ItemIndex].Tags;
        if (Slot.SlotTag == Main) bBow = Tags.HasTag(EquipmentCombatRules::CommonBowTag);
        if (Slot.SlotTag == Off && !Tags.HasTag(EquipmentCombatRules::QuiverTag)) Incompatible = Slot.ItemIndex;
    }
    return bBow ? Incompatible : INDEX_NONE;
}

static void StowOffHand(FRunPartyMember& Member, int32 ItemIndex)
{
    Member.Equipment.Slots.RemoveAll([ItemIndex](const FRunEquipmentSlot& Slot) { return Slot.ItemIndex == ItemIndex; });
}

static bool ValidateEquipmentSlots(const FRunPartyMember& Member, FText& OutError)
{
    OutError = NSLOCTEXT("RunEquipment", "InvalidState", "저장된 장비 슬롯 또는 보유 아이템 연결이 올바르지 않습니다.");
    const FRunEquipmentState& State = Member.Equipment;
    if (State.Revision < 0
        || State.Slots.Num() > URunEquipmentCatalog::GetSlotTags().Num()
        || State.ConditionalSkillVersion < 0
        || State.ConditionalSkillVersion > 2)
    {
        return false;
    }
    if (!State.bHasLoadout)
    {
        // Legacy inventory sales advance the revision without enabling equipment-driven visuals or skills.
        // 이전 인벤토리의 판매는 장비 기반 외형이나 스킬을 활성화하지 않고 버전만 증가시킵니다.
        if (!State.Slots.IsEmpty()
            || State.ConditionalSkillVersion != 0
            || (State.Revision > 0 && (!Member.bCreated || !Member.bHasSkillLoadout)))
        {
            return false;
        }
        OutError = FText::GetEmpty();
        return true;
    }
    if (!Member.bCreated || !Member.bHasSkillLoadout) return false;
    const URunEquipmentCatalog& Catalog = URunEquipmentCatalog::Get();
    FGameplayTagContainer Occupied;
    TSet<int32> Copies;
    const RunTownEffects::FRule Town = Member.TownGrowth.Effects.IsEmpty() ? RunTownEffects::FRule() : RunTownEffects::Combine(Member.TownGrowth.Effects);
    for (const FRunEquipmentSlot& Slot : State.Slots)
    {
        if (!Member.Items.IsValidIndex(Slot.ItemIndex) || Copies.Contains(Slot.ItemIndex)) return false;
        if (Member.Items[Slot.ItemIndex].Tags.HasTagExact(RunItemCatalog::GetCoreTag())) return false;
        if (!Town.AllowsItem(Member.Items[Slot.ItemIndex].Tags))
        {
            OutError = FText::Format(FText::FromString(TEXT("{0}은(는) 이 장비를 착용할 수 없습니다.")), RunTownEffects::DescribeTransformations(Member.TownGrowth.Effects));
            return false;
        }
        const FRunEquipmentProfile* Profile = Catalog.ResolveProfile(Member.Items[Slot.ItemIndex]);
        if (!Profile || !Profile->AllowedSlots.HasTagExact(Slot.SlotTag) || Catalog.ResolveSlot(*Profile, Slot.SlotTag) != Slot.SlotTag) return false;
        const FGameplayTagContainer Required = Catalog.GetOccupiedSlots(*Profile, Slot.SlotTag);
        if (Required.IsEmpty() || Occupied.HasAny(Required)) return false;
        FName Socket;
        FTransform Offset;
        if (!Catalog.GetAttachment(*Profile, Slot.SlotTag, Socket, Offset)) return false;
        Occupied.AppendTags(Required);
        Copies.Add(Slot.ItemIndex);
    }
    OutError = FText::GetEmpty();
    return true;
}

bool RunEquipmentRules::Validate(const FRunPartyMember& Member, FText& OutError)
{
    if (!ValidateEquipmentSlots(Member, OutError)) return false;
    if (FindBowConflict(Member) == INDEX_NONE) return true;
    OutError = FText::FromString(TEXT("활을 장착한 동안 보조 무기 칸에는 화살통만 장착할 수 있습니다."));
    return false;
}

int32 RunEquipmentRules::FindItemIndexAtSlot(const FRunPartyMember& Member, FGameplayTag Slot)
{
    const URunEquipmentCatalog& Catalog = URunEquipmentCatalog::Get();
    for (const FRunEquipmentSlot& Entry : Member.Equipment.Slots)
    {
        if (!Member.Items.IsValidIndex(Entry.ItemIndex)) continue;
        const FRunEquipmentProfile* Profile = Catalog.ResolveProfile(Member.Items[Entry.ItemIndex]);
        if (Profile && Catalog.GetOccupiedSlots(*Profile, Entry.SlotTag).HasTagExact(Slot)) return Entry.ItemIndex;
    }
    return INDEX_NONE;
}

int32 RunEquipmentRules::GetQuiverCapacity(const FRunItemDefinition& Item)
{
    if (!Item.Tags.HasTag(EquipmentCombatRules::QuiverTag)) return 0;
    if (Item.AmmoCapacity > 0) return Item.AmmoCapacity;
    const FRunEquipmentProfile* Profile = URunEquipmentCatalog::Get().ResolveProfile(Item);
    return Profile ? Profile->AmmoCapacity : 0;
}

bool RunEquipmentRules::SetEquippedAmmo(FRunPartyMember& Member, int32 Remaining)
{
    const int32 Index = FindItemIndexAtSlot(Member, URunEquipmentCatalog::GetWeaponSlot(1));
    if (!Member.Items.IsValidIndex(Index)) return Remaining == 0;
    FRunItemDefinition& Item = Member.Items[Index];
    const int32 Capacity = GetQuiverCapacity(Item);
    if (!FMath::IsWithinInclusive(Remaining, 0, Capacity)) return false;
    if (Capacity > 0 && Capacity < CombatRoundRules::MaximumAmmo) Item.AmmoSpent = Capacity - Remaining;
    return true;
}

void RunEquipmentRules::RefillQuivers(FRunPartyMember& Member)
{
    for (FRunItemDefinition& Item : Member.Items)
    {
        if (Item.Tags.HasTag(EquipmentCombatRules::QuiverTag)) Item.AmmoSpent = 0;
    }
}

bool RunEquipmentRules::IsItemEquipped(const FRunPartyMember& Member, int32 ItemIndex)
{
    return Member.Equipment.Slots.ContainsByPredicate([ItemIndex](const FRunEquipmentSlot& Slot) { return Slot.ItemIndex == ItemIndex; });
}

FRunItemStatBonus RunEquipmentRules::StatBonuses(const FRunPartyMember& Member)
{
    FRunItemStatBonus Total;
    if (!Member.Equipment.bHasLoadout) return Total;
    for (const FRunEquipmentSlot& Slot : Member.Equipment.Slots)
    {
        if (!Member.Items.IsValidIndex(Slot.ItemIndex)) continue;
        const auto Upgrade = Member.Items[Slot.ItemIndex].Upgrade;
        if (Upgrade.IsValid())
        {
            if (Upgrade == FGameplayTag::RequestGameplayTag(TEXT("Item.Upgrade.Pearl.Shell"))) Total.Strength += 4;
            if (Upgrade == FGameplayTag::RequestGameplayTag(TEXT("Item.Upgrade.Pearl.Prism"))) Total.Intelligence += 4;
        }
        const FRunItemStatBonus& Bonus = Member.Items[Slot.ItemIndex].Stats;
        Total.MaxHP += Bonus.MaxHP;
        Total.MaxHPPercent += Bonus.MaxHPPercent;
        Total.Strength += Bonus.Strength;
        Total.Agility += Bonus.Agility;
        Total.Intelligence += Bonus.Intelligence;
        Total.MaxMP += Bonus.MaxMP;
    }
    return Total;
}

bool RunEquipmentRules::ApplyStatBonuses(const FRunPartyMember& Member, FProfessionDefinition& Profession)
{
    // Apply flat and percentage bonuses after growth, then derive MP from final intelligence.
    // 성장 후 고정 수치와 백분율 보너스를 순서대로 적용하고 최종 지능으로 MP를 계산합니다.
    const FRunItemStatBonus Total = StatBonuses(Member);
    const FRunTownGrowth& Growth = Member.TownGrowth;
    if (!Total.IsZero() || Growth.HasStats())
    {
        Profession.MaxHP = FMath::Max(1.f, FMath::RoundToFloat((Profession.MaxHP + Total.MaxHP + Growth.MaxHP) * FMath::Max(0.1f, 1.f + Total.MaxHPPercent / 100.f)));
        Profession.Strength = FMath::Max(0.f, Profession.Strength + Total.Strength + Growth.Strength);
        Profession.Speed = FMath::Max(1.f, Profession.Speed + Total.Agility + Growth.Agility);
        // A town penalty stops at one but never raises intelligence that was already lower.
        // 마을에서 줄어든 지능은 1에서 멈추며 원래 더 낮았던 지능을 올리지는 않습니다.
        const float Intelligence = FMath::Max(0.f, Profession.Intelligence + Total.Intelligence);
        Profession.Intelligence = FMath::Max(Growth.Intelligence < 0 ? FMath::Min(1.f, Intelligence) : 0.f, Intelligence + Growth.Intelligence);
    }
    RunTownEffects::ApplyFinalStats(Growth.Effects, Profession.MaxHP, Profession.Strength, Profession.Speed, Profession.Intelligence);
    Profession.MaxMP = FMath::Clamp(RunRecoveryRules::GetMaxMPValue(Profession.Intelligence) + Total.MaxMP, 0, UnitDataRules::MaxMPValue);
    return UnitDataRules::IsValidMaxHP(Profession.MaxHP) && UnitDataRules::IsValidSpeed(Profession.Speed);
}

bool RunEquipmentRules::RemoveBagItem(FRunPartyMember& Member, int32 ItemIndex, FText& OutError)
{
    OutError = FText::FromString(TEXT("장착하지 않은 가방 속 아이템만 옮길 수 있습니다."));
    if (!Member.Items.IsValidIndex(ItemIndex)
        || IsItemEquipped(Member, ItemIndex)
        || IsStartingOutfit(Member.Items[ItemIndex])
        || Member.Equipment.Revision == MAX_int32) return false;
    Member.Items.RemoveAt(ItemIndex);
    // Keep equipped copies and their skill sources attached to the same items after removing a bag entry.
    // 가방 항목을 제거해도 장착 사본과 스킬 출처가 같은 아이템에 연결되도록 인덱스를 조정합니다.
    for (FRunEquipmentSlot& Slot : Member.Equipment.Slots)
    {
        if (Slot.ItemIndex > ItemIndex) --Slot.ItemIndex;
    }
    ++Member.Equipment.Revision;
    return Validate(Member, OutError);
}

static bool CollectEquipmentSkills(const FRunPartyMember& Member, TArray<FSoftObjectPath>& OutSkills, FText& OutError)
{
    TArray<FSoftObjectPath> Candidate;
    TSet<FName> SkillIds;
    const auto AppendSource = [&Candidate, &SkillIds, &OutError](const TArray<FSoftObjectPath>& Paths)
    {
        TArray<TObjectPtr<USkillDefinitionDataAsset>> Definitions;
        for (const FSoftObjectPath& Path : Paths) Definitions.Add(Cast<USkillDefinitionDataAsset>(Path.TryLoad()));
        if (!UnitDataRules::ValidateSkills(Definitions, false, OutError)) return false;
        for (int32 Index = 0; Index < Definitions.Num(); ++Index)
        {
            FCombatRoundSkill Skill;
            if (!Definitions[Index]->ResolveRoundSkill(Skill, OutError)) return false;
            if (SkillIds.Contains(Skill.SkillId)) continue;
            SkillIds.Add(Skill.SkillId);
            Candidate.Add(Paths[Index]);
        }
        return true;
    };
    if (!AppendSource(Member.InnateSkills)) return false;
    const int32 InnateCount = Candidate.Num();
    for (const FRunEquipmentSlot& Slot : Member.Equipment.Slots)
    {
        // Validate guarantees one slot entry per owned copy, including two-handed profiles that occupy both weapon slots.
        // Validate가 양손 프로필을 포함해 보유 사본마다 슬롯 항목이 하나뿐임을 보장합니다.
        const FRunItemDefinition& Item = Member.Items[Slot.ItemIndex];
        if (!Item.Tags.HasTag(RunItemShopCatalog::GetWeaponTag()))
        {
            if (!Item.GrantedSkills.IsEmpty())
            {
                OutError = FText::FromString(TEXT("무기 태그가 있는 아이템만 장착 스킬을 부여할 수 있습니다."));
                return false;
            }
            continue;
        }
        if (!AppendSource(Item.GrantedSkills)) return false;
    }
    // The fists of a martial artist count as an equipped weapon and replace the innate unarmed attack.
    // 권법가의 주먹은 장착한 무기처럼 다뤄 기본 비무장 공격을 대신합니다.
    const RunTownEffects::FRule Town = Member.TownGrowth.Effects.IsEmpty() ? RunTownEffects::FRule() : RunTownEffects::Combine(Member.TownGrowth.Effects);
    if (!Town.Skill.IsNull() && !AppendSource({Town.Skill})) return false;
    if (Member.Equipment.ConditionalSkillVersion == 1 && !AppendConditionalSkills(Member, Candidate, OutError)) return false;
    if (Member.Equipment.ConditionalSkillVersion == 2 && !RunEquipmentRules::AppendIntrinsicSkills(Member, Candidate, OutError)) return false;
    // Any equipment skill replaces the innate unarmed attack, which returns once no equipment skill remains.
    // 장비 스킬이 하나라도 있으면 기본 비무장 공격을 빼고, 장비 스킬이 모두 사라지면 다시 돌려줍니다.
    if (Candidate.Num() > InnateCount) Candidate.RemoveAt(0, InnateCount);
    // A transformed attack is unusable until the transformation, so it never displaces the innate attack.
    // 변신 공격은 변신하기 전에는 쓸 수 없으므로 기본 공격을 대신하지 않습니다.
    if (!Town.FormSkill.IsNull() && !AppendSource({Town.FormSkill})) return false;
    OutSkills = MoveTemp(Candidate);
    OutError = FText::GetEmpty();
    return true;
}

bool RunEquipmentRules::BuildEquippedSkills(const FRunPartyMember& Member, TArray<FSoftObjectPath>& OutSkills, FText& OutError)
{
    return Validate(Member, OutError) && CollectEquipmentSkills(Member, OutSkills, OutError);
}

bool RunEquipmentRules::StowDisallowed(FRunPartyMember& Member, FText& OutError)
{
    OutError = FText::GetEmpty();
    if (!Member.Equipment.bHasLoadout) return true;
    const RunTownEffects::FRule Town = RunTownEffects::Combine(Member.TownGrowth.Effects);
    const int32 Removed = Member.Equipment.Slots.RemoveAll([&](const FRunEquipmentSlot& Slot) { return Member.Items.IsValidIndex(Slot.ItemIndex) && !Town.AllowsItem(Member.Items[Slot.ItemIndex].Tags); });
    TArray<FSoftObjectPath> Skills = Member.Skills;
    if (!Member.InnateSkills.IsEmpty() && !BuildEquippedSkills(Member, Skills, OutError)) return false;
    if (Removed == 0 && Skills == Member.Skills) return true;
    if (Member.Equipment.Revision == MAX_int32)
    {
        OutError = FText::FromString(TEXT("저장된 장비 변경 횟수가 한도에 도달했습니다."));
        return false;
    }
    Member.Skills = MoveTemp(Skills);
    ++Member.Equipment.Revision;
    return true;
}

bool RunEquipmentRules::RestoreBowLoadout(const FRunPartyMember& Member, TOptional<FRunPartyMember>& OutRestored, FText& OutError)
{
    OutRestored.Reset();
    const int32 Conflict = FindBowConflict(Member);
    if (Conflict == INDEX_NONE) return true;
    if (!ValidateEquipmentSlots(Member, OutError)) return false;
    // Only migrate a previously valid pair. Do not repair unrelated corrupt skills or duplicate slots.
    // 이전에 유효했던 조합만 변환하고 별개의 스킬 오류나 중복 슬롯은 복구하지 않습니다.
    if (!Member.InnateSkills.IsEmpty())
    {
        TArray<FSoftObjectPath> Expected;
        if (!CollectEquipmentSkills(Member, Expected, OutError)) return false;
        if (Member.Skills != Expected)
        {
            TArray<FSoftObjectPath> WithoutInnate = Member.Skills;
            WithoutInnate.RemoveAll([&Member](const FSoftObjectPath& Path) { return Member.InnateSkills.Contains(Path); });
            if (WithoutInnate != Expected)
            {
                OutError = FText::FromString(TEXT("저장된 활과 보조 무기의 스킬 구성이 올바르지 않습니다."));
                return false;
            }
        }
    }
    if (Member.Equipment.Revision == MAX_int32)
    {
        OutError = FText::FromString(TEXT("저장된 장비 변경 횟수가 한도에 도달했습니다."));
        return false;
    }
    FRunPartyMember Candidate = Member;
    StowOffHand(Candidate, Conflict);
    ++Candidate.Equipment.Revision;
    if (!Candidate.InnateSkills.IsEmpty() && !BuildEquippedSkills(Candidate, Candidate.Skills, OutError)) return false;
    OutRestored = MoveTemp(Candidate);
    return true;
}

bool RunEquipmentRules::AppendIntrinsicSkills(const FRunPartyMember& Member, TArray<FSoftObjectPath>& Skills, FText& OutError)
{
    // Replace only managed intrinsic entries so the final dagger removal cannot leave a stale skill.
    // 마지막 단검을 해제한 뒤 스킬이 남지 않도록 관리 대상 기본 스킬만 다시 구성합니다.
    for (const FEquipmentIntrinsicSkill& Rule : GetDefault<UEquipmentCombatRules>()->IntrinsicSkills) Skills.Remove(Rule.Skill);
    TArray<FSoftObjectPath> Added;
    if (Member.Equipment.bHasLoadout)
    {
        for (const FRunEquipmentSlot& Slot : Member.Equipment.Slots)
        {
            if (!Member.Items.IsValidIndex(Slot.ItemIndex)) return false;
            for (const FSoftObjectPath& Path : EquipmentCombatRules::GetIntrinsicSkills(Member.Items[Slot.ItemIndex].Tags)) Added.AddUnique(Path);
        }
    }
    TArray<TObjectPtr<USkillDefinitionDataAsset>> Definitions;
    for (const FSoftObjectPath& Path : Added) Definitions.Add(Cast<USkillDefinitionDataAsset>(Path.TryLoad()));
    if (!UnitDataRules::ValidateSkills(Definitions, false, OutError)) return false;
    for (const FSoftObjectPath& Path : Added) Skills.AddUnique(Path);
    OutError = FText::GetEmpty();
    return true;
}

bool RunEquipmentRules::Apply(FRunPartyMember& Member, const FRunEquipmentCommand& Command, FText& OutError)
{
    if (!Validate(Member, OutError)) return false;
    OutError = NSLOCTEXT("RunEquipment", "Stale", "장비 상태가 변경되었습니다. 현재 목록에서 다시 드래그하세요.");
    if (Command.CharacterId != Member.CharacterId || Command.ExpectedRevision != Member.Equipment.Revision || Member.Equipment.Revision == MAX_int32) return false;
    OutError = NSLOCTEXT("RunEquipment", "InvalidItem", "보유한 아이템만 장착하거나 해제할 수 있습니다.");
    if (!Member.Items.IsValidIndex(Command.ItemIndex)) return false;
    const URunEquipmentCatalog& Catalog = URunEquipmentCatalog::Get();
    const FRunEquipmentSlot* Previous = Member.Equipment.Slots.FindByPredicate([&Command](const FRunEquipmentSlot& Slot) { return Slot.ItemIndex == Command.ItemIndex; });
    const FGameplayTag PreviousSlot = Previous ? Previous->SlotTag : FGameplayTag();
    FRunEquipmentState Candidate = Member.Equipment;
    Candidate.Slots.RemoveAll([&Command](const FRunEquipmentSlot& Slot) { return Slot.ItemIndex == Command.ItemIndex; });
    if (!Command.TargetSlot.IsValid())
    {
        if (!Previous) return false;
    }
    else
    {
        OutError = NSLOCTEXT("RunEquipment", "UnsupportedSlot", "이 아이템은 해당 슬롯에 장착할 수 없습니다. 장착 분류가 없는 아이템은 보관만 가능합니다.");
        if (Member.Items[Command.ItemIndex].IsSealed())
        {
            OutError = FText::FromString(TEXT("진주가 자랄 때까지 봉인 중입니다."));
            return false;
        }
        const FRunEquipmentProfile* Profile = Catalog.ResolveProfile(Member.Items[Command.ItemIndex]);
        if (Member.Items[Command.ItemIndex].Tags.HasTagExact(RunItemCatalog::GetCoreTag())) return false;
        if (!Profile || !Profile->AllowedSlots.HasTagExact(Command.TargetSlot)) return false;
        const FGameplayTag Target = Catalog.ResolveSlot(*Profile, Command.TargetSlot);
        if (PreviousSlot == Target) return false;
        const FGameplayTagContainer Required = Catalog.GetOccupiedSlots(*Profile, Target);
        const auto& Effects = Member.TownGrowth.Effects;
        const bool bHeadReserved = Effects.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Fair.Crown")))
            || Effects.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Fair.Ad.Wear")));
        if (bHeadReserved && Required.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Head"))))
        {
            OutError = FText::FromString(TEXT("이번 전투의 지정 투구를 벗을 수 없습니다."));
            return false;
        }
        TArray<FRunEquipmentSlot> Displaced;
        for (const FRunEquipmentSlot& Slot : Candidate.Slots)
        {
            const FRunEquipmentProfile* Existing = Catalog.ResolveProfile(Member.Items[Slot.ItemIndex]);
            if (Catalog.GetOccupiedSlots(*Existing, Slot.SlotTag).HasAny(Required)) Displaced.Add(Slot);
        }
        Candidate.Slots.RemoveAll([&Displaced](const FRunEquipmentSlot& Slot) { return Displaced.ContainsByPredicate([&Slot](const FRunEquipmentSlot& Other) { return Other.ItemIndex == Slot.ItemIndex; }); });
        FRunEquipmentSlot& Equipped = Candidate.Slots.AddDefaulted_GetRef();
        Equipped.ItemIndex = Command.ItemIndex;
        Equipped.SlotTag = Target;
        // Swap compatible single-slot equipment; all other displaced copies return to the bag.
        // 호환되는 단일 슬롯 장비끼리는 교환하고 나머지 밀려난 사본은 가방으로 돌려놓습니다.
        if (PreviousSlot.IsValid() && Required.Num() == 1 && Displaced.Num() == 1 && Catalog.GetOccupiedSlots(*Profile, PreviousSlot).Num() == 1)
        {
            FRunEquipmentSlot Replacement = Displaced[0];
            const FRunEquipmentProfile* Other = Catalog.ResolveProfile(Member.Items[Replacement.ItemIndex]);
            if (Other->AllowedSlots.HasTagExact(PreviousSlot) && Catalog.GetOccupiedSlots(*Other, PreviousSlot).Num() == 1)
            {
                Replacement.SlotTag = Catalog.ResolveSlot(*Other, PreviousSlot);
                Candidate.Slots.Add(Replacement);
            }
        }
    }
    Candidate.bHasLoadout = true;
    Candidate.ConditionalSkillVersion = 2;
    ++Candidate.Revision;
    FRunPartyMember Validated = Member;
    Validated.Equipment = MoveTemp(Candidate);
    // Equipping a bow stows the previous off-hand. An incompatible off-hand drop must leave the bow in place.
    // 활을 장착할 때만 기존 보조 장비를 가방에 넣고, 호환되지 않는 보조 장비를 끌어 놓으면 활을 유지합니다.
    if (Command.TargetSlot == URunEquipmentCatalog::GetWeaponSlot(0))
    {
        const int32 Conflict = FindBowConflict(Validated);
        if (Conflict != INDEX_NONE) StowOffHand(Validated, Conflict);
    }
    if (!Validate(Validated, OutError)) return false;
    if (!Member.InnateSkills.IsEmpty() && !CollectEquipmentSkills(Validated, Validated.Skills, OutError)) return false;
    Member = MoveTemp(Validated);
    OutError = FText::GetEmpty();
    return true;
}

FGameplayTag RunEquipmentRules::FindQuickEquipSlot(const FRunPartyMember& Member, int32 ItemIndex, FText& OutError)
{
    OutError = FText::FromString(TEXT("가방에 있는 장비만 장착할 수 있습니다."));
    if (!Member.Items.IsValidIndex(ItemIndex) || IsItemEquipped(Member, ItemIndex)) return {};
    if (Member.Items[ItemIndex].Tags.HasTagExact(RunItemCatalog::GetCoreTag())) return {};
    const FRunEquipmentProfile* Profile = URunEquipmentCatalog::Get().ResolveProfile(Member.Items[ItemIndex]);
    OutError = FText::FromString(TEXT("장착할 수 있는 슬롯이 없습니다."));
    if (!Profile) return {};

    // Keep the most equipped copies, breaking ties in catalog order. A two-handed item counts only once.
    // 기존 장비를 가장 많이 유지하고 동률은 카탈로그 순서를 따릅니다. 양손 장비는 한 개로 셉니다.
    FRunEquipmentCommand Command;
    Command.CharacterId = Member.CharacterId;
    Command.ExpectedRevision = Member.Equipment.Revision;
    Command.ItemIndex = ItemIndex;
    FGameplayTag BestSlot;
    int32 BestCount = 0;
    for (const FGameplayTag Slot : URunEquipmentCatalog::GetSlotTags())
    {
        if (URunEquipmentCatalog::ResolveSlot(*Profile, Slot) != Slot) continue;
        FRunPartyMember Trial = Member;
        Command.TargetSlot = Slot;
        if (!Apply(Trial, Command, OutError) || Trial.Equipment.Slots.Num() <= BestCount) continue;
        BestCount = Trial.Equipment.Slots.Num();
        BestSlot = Slot;
        if (BestCount > Member.Equipment.Slots.Num()) break;
    }
    if (BestSlot.IsValid()) OutError = FText::GetEmpty();
    return BestSlot;
}

bool RunEquipmentRules::CanDrop(const FRunPartyMember& Member, int32 ItemIndex, FGameplayTag TargetSlot, FText& OutError)
{
    FRunPartyMember Candidate = Member;
    FRunEquipmentCommand Command;
    Command.CharacterId = Member.CharacterId;
    Command.ItemIndex = ItemIndex;
    Command.TargetSlot = TargetSlot;
    Command.ExpectedRevision = Member.Equipment.Revision;
    return Apply(Candidate, Command, OutError);
}

// Append the bodies, wraps and combat forms that the member's town classes bring along.
// 마을 전직에 따라 바뀌는 몸과 붕대, 전투 중 형태를 뒤에 덧붙입니다.
static bool AppendTownVisuals(const FRunPartyMember& Member, const URunEquipmentCatalog& Catalog, TArray<FRunEquipmentVisual>& Visuals, bool bLoadMeshes)
{
    if (Member.TownGrowth.Effects.IsEmpty()) return true;
    const auto Add = [&](const FSoftObjectPath& Path, ERunVisualRole Role) -> FRunEquipmentVisual*
    {
        const FSoftObjectPath Asset = Catalog.ResolveBodyMesh(Path, Member.Appearance.BodyId);
        if (!IsMeshClass(ResolveMeshClass(Asset, bLoadMeshes))) return nullptr;
        FRunEquipmentVisual& Visual = Visuals.AddDefaulted_GetRef();
        Visual.Asset = Asset;
        Visual.Role = Role;
        Visual.WeaponDamage = 0.f;
        Visual.bFollowBodyPose = true;
        return &Visual;
    };
    const RunTownEffects::FRule Town = RunTownEffects::Combine(Member.TownGrowth.Effects);
    if (Town.Look != RunTownEffects::ELook::None)
    {
        const bool bKeepFace = Town.Look == RunTownEffects::ELook::KeepFace;
        const ERunVisualRole Role = bKeepFace ? ERunVisualRole::KeepFace : Town.Look == RunTownEffects::ELook::KeepGear ? ERunVisualRole::KeepGear : ERunVisualRole::FullBody;
        // Skin masks belong to garments that the new body hides.
        // 신체 가림 재질은 새 몸이 숨기는 의상에 속하므로 적용하지 않습니다.
        for (FRunEquipmentVisual& Visual : Visuals) Visual.BodyMaterials.Reset();
        for (const FSoftObjectPath& Path : Town.LookMeshes)
        {
            FRunEquipmentVisual* Visual = Add(Path, Role);
            if (!Visual) return false;
            Visual->BodyScale = Town.LookScale;
            Visual->HiddenMaterials = Town.HiddenMaterials;
            if (bKeepFace) Visual->SlotTag = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Body"));
        }
    }
    for (const FGameplayTag& Effect : Member.TownGrowth.Effects)
    {
        const RunTownEffects::FRule* Rule = RunTownEffects::Find(Effect);
        if (!Rule) return false;
        for (int32 Index = 0; Rule->Look == RunTownEffects::ELook::Attached && Index < Rule->LookMeshes.Num(); ++Index)
        {
            // The pack models one hand only, so the other hand wears the mirrored mesh.
            // 팩에 한쪽 손 메시만 있어 다른 손에는 좌우를 뒤집어 붙입니다.
            for (const bool bMirrored : {false, true})
            {
                FRunEquipmentVisual* Visual = Add(Rule->LookMeshes[Index], ERunVisualRole::Gear);
                if (!Visual) return false;
                Visual->SlotTag = URunEquipmentCatalog::GetWeaponSlot(bMirrored ? 1 : 0);
                if (bMirrored)
                {
                    Visual->bFollowBodyPose = false;
                    Visual->SocketName = TEXT("hand_l");
                    Visual->MirroredBone = TEXT("hand_r");
                }
                else if (Index == 0 && Rule->FistDamage > 0.f)
                {
                    Visual->ItemTags.AddTag(ProjectACombatTags::Skill_Town_Fist);
                    Visual->WeaponDamage = Rule->FistDamage + Rule->FistGrowth * FMath::Max(0, Member.TownGrowth.Zone - 1);
                }
            }
        }
        if (Rule->FormMesh.IsNull()) continue;
        FRunEquipmentVisual* Form = Add(Rule->FormMesh, Rule->SealSeconds > 0.f ? ERunVisualRole::Cocoon : ERunVisualRole::Beast);
        if (!Form) return false;
        if (Form->Role != ERunVisualRole::Cocoon) continue;
        // Stretch the ball from the feet to above the head and cover it with silk.
        // 둥근 메시를 발밑부터 머리 위까지 늘리고 거미줄 재질을 입혀 몸을 감쌉니다.
        Form->bFollowBodyPose = false;
        Form->SocketName = TEXT("root");
        Form->RelativeTransform = FTransform(FRotator::ZeroRotator, FVector(0.0, 0.0, 98.0), FVector(0.95, 0.95, 2.05));
        Form->MeshMaterial = Catalog.CocoonMaterial;
    }
    return true;
}

bool RunEquipmentRules::BuildVisuals(const FRunPartyMember& Member, TArray<FRunEquipmentVisual>& OutVisuals, FText& OutError, bool bLoadMeshes)
{
    OutVisuals.Reset();
    if (!Validate(Member, OutError)) return false;
    const URunEquipmentCatalog& Catalog = URunEquipmentCatalog::Get();
    for (const FRunEquipmentSlot& Slot : Member.Equipment.Slots)
    {
        const FRunItemDefinition& Item = Member.Items[Slot.ItemIndex];
        const FRunEquipmentProfile* Profile = Catalog.ResolveProfile(Item);
        // Use the current garment and all its layers together, including for saved outfits.
        // 저장된 시작 의상도 대표 메시와 추가 파츠를 함께 현재 구성으로 표시합니다.
        const FStartingOutfitPiece* Piece = IsStartingOutfit(Item) ? FindStartingPiece(Item.ItemId) : nullptr;
        const FRunItemDefinition& Appearance = Piece ? Piece->Item : Item;
        const FSoftObjectPath Source = ResolveVisualSource(Appearance);
        const FSoftObjectPath VisualAsset = Catalog.ResolveBodyMesh(Source, Member.Appearance.BodyId);
        const UClass* MeshClass = ResolveMeshClass(VisualAsset, bLoadMeshes);
        OutError = NSLOCTEXT("RunEquipment", "MissingMesh", "장비의 원본 메시를 불러올 수 없습니다. 기존 장비를 유지합니다.");
        if (!IsMeshClass(MeshClass)) return false;
        FRunEquipmentVisual Visual;
        Visual.SlotTag = Slot.SlotTag;
        Visual.ItemTags = Item.Tags;
        if (Item.Upgrade.IsValid()) Visual.ItemTags.AddTag(Item.Upgrade);
        if (Item.Inscription.IsValid()) Visual.ItemTags.AddTag(Item.Inscription);
        if (Item.LakeMetal.IsValid()) Visual.ItemTags.AddTag(Item.LakeMetal);
        Visual.WeaponSkillAssets = Item.GrantedSkills;
        Visual.WeaponDamage = Item.WeaponDamage;
        if (Item.Tags.HasTagExact(RunItemPassives::Effect("TreasureBlade"))) Visual.OpeningGold = Member.Gold;
        Visual.AmmoCapacity = GetQuiverCapacity(Item);
        Visual.AmmoSpent = Item.AmmoSpent;
        Visual.MagicDamage = Item.MagicDamage;
        Visual.StatusPower = Item.StatusPower;
        Visual.Armor = Item.Armor;
        Visual.AiRules = Item.AiRules;
        Visual.Asset = VisualAsset;
        Visual.BodyMaterials = Catalog.ResolveBodyMaterials(Source, Member.Appearance.BodyId);
        // Attachment failures are authoring mismatches, not missing assets.
        // 부착 실패는 에셋 누락이 아니라 슬롯·부착 규칙 불일치입니다.
        OutError = NSLOCTEXT("RunEquipment", "InvalidAttachment", "장비 부착 위치 또는 메시 형식이 슬롯과 맞지 않습니다. 기존 장비를 유지합니다.");
        if (!Catalog.GetAttachment(*Profile, Source, Slot.SlotTag, Visual.SocketName, Visual.RelativeTransform, Visual.bFollowBodyPose)
            || (Visual.bFollowBodyPose && !MeshClass->IsChildOf<USkeletalMesh>())) return false;
        OutVisuals.Add(Visual);
        OutError = NSLOCTEXT("RunEquipment", "MissingMesh", "장비의 원본 메시를 불러올 수 없습니다. 기존 장비를 유지합니다.");
        // Extra worn meshes share the primary attachment but carry no tags or combat values.
        // 추가 착용 메시는 대표 메시의 부착 방식을 공유하지만 태그와 전투 수치는 갖지 않습니다.
        const auto AddLayer = [&](const FSoftObjectPath& Extra, const FRunEquipmentUnderlayer* Underlayer)
        {
            const FSoftObjectPath ExtraAsset = Catalog.ResolveBodyMesh(Extra, Member.Appearance.BodyId);
            const UClass* ExtraClass = ResolveMeshClass(ExtraAsset, bLoadMeshes);
            if (!IsMeshClass(ExtraClass) || (Visual.bFollowBodyPose && !ExtraClass->IsChildOf<USkeletalMesh>())) return false;
            FRunEquipmentVisual& Layer = OutVisuals.AddDefaulted_GetRef();
            Layer.SlotTag = Visual.SlotTag;
            Layer.SocketName = Visual.SocketName;
            Layer.RelativeTransform = Visual.RelativeTransform;
            Layer.bFollowBodyPose = Visual.bFollowBodyPose;
            Layer.WeaponDamage = 0.f;
            Layer.Asset = ExtraAsset;
            if (Underlayer)
            {
                const FSoftObjectPath* BodyMaterial = Underlayer->MaterialByBody.Find(Member.Appearance.BodyId);
                Layer.MeshMaterial = BodyMaterial ? *BodyMaterial : Underlayer->Material;
                Layer.bUseSkinTone = Underlayer->bUseSkinTone;
            }
            Layer.BodyMaterials = Catalog.ResolveBodyMaterials(Extra, Member.Appearance.BodyId);
            return true;
        };
        for (const FSoftObjectPath& Extra : Appearance.ExtraVisualAssets)
        {
            if (!AddLayer(Extra, nullptr)) return false;
        }
        if (!Visual.bFollowBodyPose) continue;
        for (const FRunEquipmentUnderlayer& Layer : Catalog.Underlayers)
        {
            if (Layer.ItemAssets.Contains(Source) && !AddLayer(Layer.MeshAsset, &Layer)) return false;
        }
    }
    OutError = FText::FromString(TEXT("전직 모습의 메시를 불러올 수 없습니다."));
    if (!AppendTownVisuals(Member, Catalog, OutVisuals, bLoadMeshes)) return false;
    OutError = FText::GetEmpty();
    return true;
}

bool RunEquipmentRules::IsStartingOutfit(const FRunItemDefinition& Item)
{
    return Item.Tags.HasTagExact(TAG_ItemStarterSource);
}

FName RunEquipmentRules::GetStartingOutfitIcon(FName ItemId)
{
    const FStartingOutfitPiece* Piece = FindStartingPiece(ItemId);
    return Piece ? Piece->IconId : NAME_None;
}

bool RunEquipmentRules::GetStartingOutfitAssets(TArray<FSoftObjectPath>& OutAssets)
{
    OutAssets.Reset();
    for (const FStartingOutfitPiece& Piece : GetStartingOutfits())
    {
        OutAssets.AddUnique(Piece.Item.Asset);
        for (const FSoftObjectPath& Extra : Piece.Item.ExtraVisualAssets) OutAssets.AddUnique(Extra);
    }
    CollectBodyVariants(OutAssets);
    return !OutAssets.IsEmpty();
}

void RunEquipmentRules::CollectBodyVariants(TArray<FSoftObjectPath>& OutAssets)
{
    for (const FRunEquipmentBodyMesh& Variant : URunEquipmentCatalog::Get().BodyMeshes)
    {
        if (!OutAssets.Contains(Variant.ItemAsset)) continue;
        OutAssets.AddUnique(Variant.MeshAsset);
        for (const FSoftObjectPath& Material : Variant.BodyMaterials)
        {
            if (!Material.IsNull()) OutAssets.AddUnique(Material);
        }
    }
}

#if WITH_DEV_AUTOMATION_TESTS
void RunEquipmentRules::GetStartingOutfitOptions(TArray<FCharacterStyleOption>& OutOptions)
{
    OutOptions.Reset();
    const FGameplayTag Body = FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Body"));
    for (const FStartingOutfitPiece& Piece : GetStartingOutfits())
    {
        if (!Piece.Item.Tags.HasTagExact(Body)) continue;
        FCharacterStyleOption& Option = OutOptions.AddDefaulted_GetRef();
        Option.Id = Piece.OutfitId;
        Option.DisplayName = Piece.Item.DisplayName;
    }
}
#endif

TArray<FRunItemDefinition> RunEquipmentRules::GetStartingItemPreviews(FName ClassId)
{
    const UProfessionBase* Profession = UProfessionBase::FindProfession(ClassId);
    if (!Profession) return {};
    TArray<FRunItemDefinition> Items;
    const TConstArrayView<FRunItemDefinition> Catalog = RunItemCatalog::GetPresentationItems();
    for (const FRunStartingEquipment& Starting : Profession->StartingEquipment)
    {
        const FRunItemDefinition* Item = Catalog.FindByPredicate([&Starting](const FRunItemDefinition& Candidate) { return Starting.Matches(Candidate.ItemId, Candidate.Asset); });
        if (!Item)
        {
            UE_LOG(LogRunEquipment, Warning, TEXT("시작 장비 표시 정보를 찾을 수 없습니다. 직업 %s, 아이템 %s"), *ClassId.ToString(), *Starting.ItemId.ToString());
            return {};
        }
        Items.Add(*Item);
    }
    return Items;
}

bool RunEquipmentRules::IsStartingOutfitId(FName OutfitId)
{
    return GetStartingOutfits().ContainsByPredicate([OutfitId](const FStartingOutfitPiece& Piece) { return Piece.OutfitId == OutfitId; });
}

bool RunEquipmentRules::ValidateStartingOutfit(const FRunPartyMember& Member, FText& OutError)
{
    OutError = FText::FromString(TEXT("저장된 시작 의상이 선택한 의상 세트와 맞지 않습니다."));
    FName OutfitId = Member.Appearance.OutfitId;
    if (!OutfitId.IsNone() && !IsStartingOutfitId(OutfitId)) return false;
    TSet<FName> Seen;
    for (const FRunItemDefinition& Item : Member.Items)
    {
        if (!IsStartingOutfit(Item)) continue;
        if (!Item.ItemInstanceId.IsValid() || Seen.Contains(Item.ItemId)) return false;
        const FStartingOutfitPiece* Piece = FindStartingPiece(Item.ItemId);
        if (!Piece) return false;
        // A save without an explicit choice may contain the original apprentice set of this profession.
        // 의상을 직접 고르지 않은 저장에는 해당 직업의 기존 수습 의상이 남아 있을 수 있습니다.
        if (OutfitId.IsNone() && Piece->ClassId == Member.ClassId) OutfitId = Piece->OutfitId;
        if (Piece->OutfitId != OutfitId) return false;
        FRunItemDefinition Expected = Piece->Item;
        Expected.ItemInstanceId = Item.ItemInstanceId;
        // Accept only the complete previous mesh list. All other saved fields still have to match.
        // 이전 메시 목록이 전부 일치할 때만 허용하며 나머지 저장 필드 검증은 유지합니다.
        if (Expected.Asset != Item.Asset || Expected.ExtraVisualAssets != Item.ExtraVisualAssets)
        {
            if (Piece->PreviousVisuals.IsEmpty()) return false;
            Expected.Asset = Piece->PreviousVisuals[0];
            Expected.ExtraVisualAssets = MakeArrayView(Piece->PreviousVisuals).RightChop(1);
        }
        // CSV text built by FromString is culture invariant only outside the editor. Compare the exact plain name across processes.
        // CSV 원문은 에디터 밖에서만 문화권 불변으로 생성되므로 프로세스가 달라도 같은 원문인지 확인합니다.
        if (Expected.DisplayName.IsCultureInvariant() != Item.DisplayName.IsCultureInvariant())
        {
            if (Item.DisplayName.IsFromStringTable()
                || Item.DisplayName.IsTransient()
                || !Expected.DisplayName.ToString().Equals(Item.DisplayName.ToString(), ESearchCase::CaseSensitive)) return false;
            Expected.DisplayName = Item.DisplayName;
        }
        if (!RunItemShopCatalog::IsSameDefinition(Expected, Item)) return false;
        Seen.Add(Item.ItemId);
    }
    // Only saves containing a complete outfit may carry its selection ID.
    // 의상 세트를 모두 보유한 저장만 해당 의상 식별자를 가질 수 있습니다.
    if (Seen.IsEmpty() && !Member.Appearance.OutfitId.IsNone()) return false;
    if (!Seen.IsEmpty() && (!Member.Equipment.bHasLoadout || Seen.Num() != 3)) return false;
    OutError = FText::GetEmpty();
    return true;
}

#if WITH_DEV_AUTOMATION_TESTS
bool RunEquipmentRules::EquipStartingOutfit(FRunPartyMember& Member, FText& OutError)
{
    OutError = FText::FromString(TEXT("시작 의상을 장착할 수 없습니다. STARTING_OUTFITS.csv의 직업과 장비 태그를 확인하세요."));
    if (!Member.Equipment.bHasLoadout || Member.Items.ContainsByPredicate(IsStartingOutfit)) return false;
    FRunPartyMember Candidate = Member;
    const FName OutfitId = Member.Appearance.OutfitId.IsNone() ? Member.ClassId : Member.Appearance.OutfitId;
    for (const FStartingOutfitPiece& Piece : GetStartingOutfits())
    {
        if (Piece.OutfitId != OutfitId) continue;
        const FRunEquipmentProfile* Profile = URunEquipmentCatalog::Get().ResolveProfile(Piece.Item);
        if (!Profile || Profile->AllowedSlots.Num() != 1) return false;
        FRunEquipmentSlot& Slot = Candidate.Equipment.Slots.AddDefaulted_GetRef();
        Slot.SlotTag = Profile->AllowedSlots.First();
        Slot.ItemIndex = Candidate.Items.Add(Piece.Item);
        Candidate.Items[Slot.ItemIndex].ItemInstanceId = FGuid::NewGuid();
    }
    if (Candidate.Items.Num() != Member.Items.Num() + 3 || !Validate(Candidate, OutError)) return false;
    Member = MoveTemp(Candidate);
    return true;
}

bool RunEquipmentRules::BuildStartingOutfitVisuals(FName OutfitId, FName BodyId, TArray<FRunEquipmentVisual>& OutVisuals, FText& OutError)
{
    OutVisuals.Reset();
    FRunPartyMember Preview;
    Preview.Appearance.OutfitId = OutfitId;
    Preview.Appearance.BodyId = BodyId;
    Preview.bCreated = true;
    Preview.bHasSkillLoadout = true;
    Preview.Equipment.bHasLoadout = true;
    return EquipStartingOutfit(Preview, OutError) && BuildVisuals(Preview, OutVisuals, OutError);
}
#endif

void RunEquipmentRules::InitializeStartingEquipment(FRunPartyMember& Member, const TArray<FRunItemDefinition>& Items)
{
    Member.Equipment = FRunEquipmentState();
    Member.Equipment.bHasLoadout = Member.bCreated;
    const UProfessionBase* Profession = Member.bCreated ? UProfessionBase::FindProfession(Member.ClassId) : nullptr;
    if (!Profession) return;
    for (const FRunStartingEquipment& Starting : Profession->StartingEquipment)
    {
        const FRunItemDefinition* Item = Items.FindByPredicate([&Starting](const FRunItemDefinition& Candidate) { return Starting.Matches(Candidate.ItemId, Candidate.Asset); });
        UObject* Mesh = Item ? ResolveVisualSource(*Item).TryLoad() : nullptr;
        if (!Mesh || (!Mesh->IsA<UStaticMesh>() && !Mesh->IsA<USkeletalMesh>()))
        {
            UE_LOG(LogRunEquipment, Warning, TEXT("시작 장비를 찾을 수 없어 슬롯을 비웁니다. 직업 %s, 아이템 %s"), *Member.ClassId.ToString(), *Starting.ItemId.ToString());
            continue;
        }
        FRunPartyMember Candidate = Member;
        FRunEquipmentCommand Command;
        Command.CharacterId = Member.CharacterId;
        Command.ItemIndex = Candidate.Items.Add(*Item);
        Command.TargetSlot = Starting.SlotTag;
        Command.ExpectedRevision = Candidate.Equipment.Revision;
        FText Error;
        if (!Apply(Candidate, Command, Error))
        {
            UE_LOG(LogRunEquipment, Warning, TEXT("시작 장비를 장착할 수 없어 슬롯을 비웁니다. 아이템 %s, 사유 %s"), *Starting.ItemId.ToString(), *Error.ToString());
            continue;
        }
        Member = MoveTemp(Candidate);
    }
}
