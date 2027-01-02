#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunFirearms.h"

#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunItemAiRules.h"
#include "Game/Run/RunItemHitRules.h"
#include "Game/Run/RunItemPassives.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunWeaponActives.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NativeGameplayTags.h"
#include "ProjectA.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemEquipment, "Item.Equipment");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemCommonSource, "Item.Source.Common");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemDrawSuspended, "Item.Generation.Suspended");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemTownSpecialty, "Item.Source.Town");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemMonsterUnique, "Item.Source.Monster");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemTrophySource, "Item.Source.Trophy");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemTrophy, "Item.Trophy");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_OrcHammer, "Item.Trophy.Orc.Hammer");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_OrcShoulder, "Item.Trophy.Orc.Shoulder");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_OrcDrum, "Item.Trophy.Orc.Drum");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_RobotCore, "Item.Trophy.Robot.Core");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TrialCinder, "Item.Trophy.Trial.CinderDragon");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TrialOnyx, "Item.Trophy.Trial.OnyxDragon");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TrialSoul, "Item.Trophy.Trial.SoulEaterDragon");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemTwoHanded, "Item.Equip.TwoHanded");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemArmor, "Item.Armor");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemArmorHead, "Item.Armor.Head");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemArmorFeet, "Item.Armor.Feet");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemAccessoryRing, "Item.Accessory.Ring");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemAccessoryNecklace, "Item.Accessory.Necklace");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemAccessoryCloakDesign, "Item.Accessory.Cloak");

namespace
{
    const TCHAR* ItemDesignHeaders[] =
    {
        TEXT("아이템 ID"), TEXT("게임 내 이름"), TEXT("분류"), TEXT("장비 종류"), TEXT("슬롯"), TEXT("손"), TEXT("등급"), TEXT("속성"), TEXT("상태이상"), TEXT("스킬 단계"), TEXT("스킬"),
        TEXT("일반 피해"), TEXT("마법 피해"), TEXT("화상"), TEXT("중독"), TEXT("출혈"), TEXT("감전"), TEXT("방어도"), TEXT("효과"), TEXT("단점"), TEXT("빌드 축"), TEXT("가격(G)"), TEXT("획득 경로"), TEXT("외형 에셋"), TEXT("연동 에셋"), TEXT("상태"), TEXT("비고"),
        TEXT("최대 HP"), TEXT("최대 HP(%)"), TEXT("힘"), TEXT("민첩"), TEXT("지능"), TEXT("최대 MP"), TEXT("AI 줄"), TEXT("획득 구분"), TEXT("획득 조건"), TEXT("옵션 태그")
    };
    namespace ItemDesignColumn
    {
        enum Type
        {
            Id, Name, Category, EquipmentType, Slot, Hands, Rarity, Element, Status, SkillStage, Skills, Physical, Magic, Burn, Poison, Bleed, Shock, Reduction,
            Effect, Drawback, BuildAxis, Price, Acquisition, Visual, Linked, State,
            Note, StatHP, StatHPPercent, StatStrength, StatAgility, StatIntelligence, StatMP, AiRules, Source, SourceCondition, OptionTags
        };
    }

    // Freeze origin and optional skill tags together with each catalog entry.
    // 획득 조건과 스킬 옵션 태그를 각 카탈로그 항목에 함께 고정합니다.
    bool ParseItemTags(const TArray<const TCHAR*>& Row, FRunItemDefinition& Item)
    {
        const FString Source(Row[ItemDesignColumn::Source]);
        const FString Condition(Row[ItemDesignColumn::SourceCondition]);
        if (Source == TEXT("공통") && Condition.IsEmpty()) Item.Tags.AddTag(TAG_ItemCommonSource);
        else if (Source == TEXT("마을 특산") && !Condition.IsEmpty())
        {
            Item.Tags.AddTag(TAG_ItemTownSpecialty);
            const FGameplayTag Theme = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme"));
            TArray<FString> Towns;
            Condition.ParseIntoArray(Towns, TEXT(";"), false);
            for (const FString& Town : Towns)
            {
                const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Town.TrimStartAndEnd()), false);
                if (!Tag.MatchesTag(Theme)
                    || Tag == Theme
                    || Item.Tags.HasTagExact(Tag)) return false;
                Item.Tags.AddTag(Tag);
            }
        }
        else if (Source == TEXT("몬스터 유니크") && !Condition.IsEmpty())
        {
            Item.Tags.AddTag(TAG_ItemMonsterUnique);
            Item.DropMonsterId = FName(*Condition);
            if (Item.DropMonsterId.IsNone() || Condition.Contains(TEXT(";"))) return false;
        }
        else if ((Source == TEXT("전우의 증표") || Source == TEXT("용의 시련")) && !Condition.IsEmpty())
        {
            const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Condition), false);
            if (!Tag.MatchesTag(TAG_ItemTrophy) || Tag == TAG_ItemTrophy) return false;
            if ((Source == TEXT("용의 시련")) != Tag.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Trophy.Trial")))) return false;
            Item.Tags.AddTag(TAG_ItemTrophySource);
            Item.Tags.AddTag(TAG_ItemDrawSuspended);
            Item.Tags.AddTag(Tag);
        }
        else return false;
        TArray<FString> Options;
        FString(Row[ItemDesignColumn::OptionTags]).ParseIntoArray(Options, TEXT(";"));
        for (const FString& Option : Options)
        {
            const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Option.TrimStartAndEnd()), false);
            if (!Tag.IsValid() || Item.Tags.HasTagExact(Tag)) return false;
            Item.Tags.AddTag(Tag);
        }
        RunItemPassives::AppendTags(Item.ItemId, Item.Tags);
        RunItemHitRules::AppendTags(Item.ItemId, Item.Tags);
        if (Item.Tags.HasTag(RunItemShopCatalog::GetWeaponTag()) && !RunWeaponActives::AppendTags(Item.ItemId, Item.Tags)) return false;
        return true;
    }

    // Translate the design equipment type into the tags the equipment profiles and shops query.
    // 기획 장비 종류를 장비 프로필과 상점이 조회하는 태그로 변환합니다.
    FGameplayTag FindTypeTag(const FString& Type)
    {
        if (Type == TEXT("검")) return FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Sword"));
        if (Type == TEXT("단검")) return FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Dagger"));
        if (Type == TEXT("스태프")) return FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.StaffWand"));
        if (Type == TEXT("방패")) return FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Shield"));
        // Every design bow uses the ammo-based common bow rules and its intrinsic shot.
        // 모든 기획 활은 탄약 기반 일반 활 규칙과 기본 사격을 사용합니다.
        if (Type == TEXT("활")) return EquipmentCombatRules::CommonBowTag;
        if (Type == TEXT("총")) return RunFirearms::WeaponTag();
        if (Type == TEXT("화살통")) return EquipmentCombatRules::QuiverTag;
        if (Type == TEXT("갑옷")) return FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Body"));
        if (Type == TEXT("장갑")) return FGameplayTag::RequestGameplayTag(TEXT("Item.Armor.Hands"));
        if (Type == TEXT("투구")) return TAG_ItemArmorHead;
        if (Type == TEXT("신발")) return TAG_ItemArmorFeet;
        if (Type == TEXT("반지")) return TAG_ItemAccessoryRing;
        if (Type == TEXT("목걸이")) return TAG_ItemAccessoryNecklace;
        if (Type == TEXT("망토")) return TAG_ItemAccessoryCloakDesign;
        return FGameplayTag();
    }

    bool ParseNumber(const FString& Text, float& OutValue)
    {
        FString Value = Text.TrimStartAndEnd().Replace(TEXT("−"), TEXT("-"));
        if (Value.IsEmpty())
        {
            OutValue = 0.f;
            return true;
        }
        Value.RemoveFromEnd(TEXT("%"));
        return ProjectACsv::ParseDecimalFloat(Value, OutValue) && FMath::Abs(OutValue) <= 100000.f;
    }

    FSoftObjectPath ToObjectPath(const FString& PackagePath)
    {
        const FString Package = PackagePath.TrimStartAndEnd();
        const FString AssetName = FPackageName::GetShortName(Package);
        return FSoftObjectPath(FString::Printf(TEXT("%s.%s"), *Package, *AssetName));
    }

    bool IsValidPath(const FSoftObjectPath& Path)
    {
        const FString Text = Path.ToString();
        return Path.IsValid() && Text.StartsWith(TEXT("/Game/")) && FPackageName::IsValidObjectPath(Text);
    }

    // Quiver ammo comes from the effect text, so a row without a readable amount is rejected instead of defaulting.
    // 화살통 탄약은 효과 문구에서 읽으므로 수량을 읽을 수 없는 행은 기본값 대신 거절합니다.
    bool ParseAmmo(const FString& Effect, int32& OutAmmo)
    {
        if (Effect.Contains(TEXT("탄약 제한 없음")) || Effect.Contains(TEXT("탄약 무제한")))
        {
            OutAmmo = CombatRoundRules::MaximumAmmo;
            return true;
        }
        const int32 Start = Effect.Find(TEXT("탄약 "));
        if (Start == INDEX_NONE || Start + 3 >= Effect.Len() || !FChar::IsDigit(Effect[Start + 3])) return false;
        int32 Value = 0;
        for (int32 Index = Start + 3; Index < Effect.Len() && FChar::IsDigit(Effect[Index]) && Value <= CombatRoundRules::MaximumAmmo; ++Index) Value = Value * 10 + (Effect[Index] - TEXT('0'));
        OutAmmo = FMath::Clamp(Value, 0, CombatRoundRules::MaximumAmmo);
        return true;
    }
}

FGameplayTag RunItemCatalog::GetEquipmentTag() { return TAG_ItemEquipment; }
FGameplayTag RunItemCatalog::GetTwoHandedTag() { return TAG_ItemTwoHanded; }
FGameplayTag RunItemCatalog::GetHeadTag() { return TAG_ItemArmorHead; }
FGameplayTag RunItemCatalog::GetFeetTag() { return TAG_ItemArmorFeet; }
FGameplayTag RunItemCatalog::GetCommonTag() { return TAG_ItemCommonSource; }
FGameplayTag RunItemCatalog::GetDrawSuspendedTag() { return TAG_ItemDrawSuspended; }
FGameplayTag RunItemCatalog::GetTownSpecialtyTag() { return TAG_ItemTownSpecialty; }
FGameplayTag RunItemCatalog::GetMonsterUniqueTag() { return TAG_ItemMonsterUnique; }
FGameplayTag RunItemCatalog::GetTrophyTag() { return TAG_ItemTrophySource; }
FGameplayTag RunItemCatalog::GetCoreTag() { return TAG_RobotCore; }

bool RunItemCatalog::Load(TArray<FRunItemDefinition>& OutItems, TArray<FRunItemDesignEntry>* OutEntries, FText& OutError)
{
    FString CsvText;
    if (!ProjectACsv::LoadDataCatalog(TEXT("ITEM_DESIGN_DRAFT.csv"), CsvText))
    {
        OutError = NSLOCTEXT("RunItemCatalog", "Missing", "아이템 기획 CSV(ITEM_DESIGN_DRAFT)를 읽을 수 없습니다.");
        return false;
    }
    if (!RunItemHitRules::IsLoaded())
    {
        OutError = FText::FromString(TEXT("장비 적중 효과 표를 읽지 못했습니다."));
        return false;
    }
    TArray<FRunItemDefinition> Loaded;
    TArray<FRunItemDesignEntry> Entries;
    if (!LoadFromString(MoveTemp(CsvText), Loaded, OutEntries ? &Entries : nullptr, OutError)) return false;
    TMap<FName, const FRunItemDefinition*> ItemsById;
    for (const FRunItemDefinition& Item : Loaded) ItemsById.Add(Item.ItemId, &Item);
    for (const auto& Pair : RunItemHitRules::Items())
    {
        const FRunItemDefinition* Item = ItemsById.FindRef(Pair.Key);
        const FName IconId = RunItemHitRules::IconSource(Pair.Key);
        const FRunItemDefinition* Source = ItemsById.FindRef(IconId);
        if (!Item || !Item->Tags.HasTagExact(Pair.Value)
            || !Source
            || (Item != Source && (!Item->Tags.HasTag(GetMonsterUniqueTag()) || Item->Asset != Source->Asset))
            || RunItemHitRules::IconSource(IconId) != IconId)
        {
            OutError = FText::Format(FText::FromString(TEXT("{0}의 적중 효과 또는 아이콘 원본이 장비 목록과 일치하지 않습니다.")), FText::FromName(Pair.Key));
            return false;
        }
    }
    OutItems = MoveTemp(Loaded);
    if (OutEntries) *OutEntries = MoveTemp(Entries);
    return true;
}

bool RunItemCatalog::LoadFromString(FString CsvText, TArray<FRunItemDefinition>& OutItems, TArray<FRunItemDesignEntry>* OutEntries, FText& OutError)
{
    const FCsvParser Parser(MoveTemp(CsvText));
    const FCsvParser::FRows& Rows = Parser.GetRows();
    bool bValidHeader = Rows.Num() > 1 && ProjectACsv::HasExactHeader(Rows, ItemDesignHeaders);
    if (!bValidHeader)
    {
        OutError = NSLOCTEXT("RunItemCatalog", "Header", "아이템 기획 CSV의 열 구성이 올바르지 않습니다.");
        return false;
    }
    TArray<FRunItemDefinition> Items;
    TArray<FRunItemDesignEntry> Entries;
    TSet<FName> Ids;
    for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
    {
        const TArray<const TCHAR*>& Row = Rows[RowIndex];
        const auto Fail = [&OutError, RowIndex](const TCHAR* Reason)
        {
            OutError = FText::Format(NSLOCTEXT("RunItemCatalog", "Row", "아이템 기획 CSV {0}행: {1}"), FText::AsNumber(RowIndex + 1), FText::FromString(Reason));
            return false;
        };
        if (Row.Num() != UE_ARRAY_COUNT(ItemDesignHeaders)) return Fail(TEXT("열 개수가 다릅니다."));
        FRunItemDesignEntry Entry;
        Entry.ItemId = FName(Row[ItemDesignColumn::Id]);
        Entry.DisplayName = FText::FromString(FString(Row[ItemDesignColumn::Name]).Replace(TEXT("_"), TEXT(" ")).TrimStartAndEnd());
        Entry.Category = Row[ItemDesignColumn::Category];
        Entry.EquipmentType = Row[ItemDesignColumn::EquipmentType];
        Entry.Slot = Row[ItemDesignColumn::Slot];
        Entry.Hands = Row[ItemDesignColumn::Hands];
        Entry.Rarity = Row[ItemDesignColumn::Rarity];
        Entry.Element = Row[ItemDesignColumn::Element];
        Entry.Status = Row[ItemDesignColumn::Status];
        Entry.Skills = Row[ItemDesignColumn::Skills];
        Entry.Effect = Row[ItemDesignColumn::Effect];
        Entry.Drawback = Row[ItemDesignColumn::Drawback];
        Entry.BuildAxis = Row[ItemDesignColumn::BuildAxis];
        Entry.Acquisition = Row[ItemDesignColumn::Acquisition];
        Entry.Note = Row[ItemDesignColumn::Note];
        if (Entry.ItemId.IsNone() || Ids.Contains(Entry.ItemId) || Entry.DisplayName.IsEmpty()) return Fail(TEXT("아이템 ID 또는 이름이 비었거나 중복됩니다."));
        float HP = 0.f, HPPercent = 0.f, Strength = 0.f, Agility = 0.f, Intelligence = 0.f, MP = 0.f, ArmorValue = 0.f;
        if (!ParseNumber(Row[ItemDesignColumn::Physical], Entry.PhysicalDamage)
            || !ParseNumber(Row[ItemDesignColumn::Magic], Entry.MagicDamage)
            || !ParseNumber(Row[ItemDesignColumn::Reduction], ArmorValue)
            || !ParseNumber(Row[ItemDesignColumn::StatHP], HP)
            || !ParseNumber(Row[ItemDesignColumn::StatHPPercent], HPPercent)
            || !ParseNumber(Row[ItemDesignColumn::StatStrength], Strength)
            || !ParseNumber(Row[ItemDesignColumn::StatAgility], Agility)
            || !ParseNumber(Row[ItemDesignColumn::StatIntelligence], Intelligence)
            || !ParseNumber(Row[ItemDesignColumn::StatMP], MP))
        {
            return Fail(TEXT("수치 열을 해석할 수 없습니다."));
        }
        Entry.Armor = FMath::Clamp(ArmorValue, RunArmorRules::Lowest, RunArmorRules::Highest);
        Entry.Stats.MaxHP = HP;
        Entry.Stats.MaxHPPercent = HPPercent;
        Entry.Stats.Strength = Strength;
        Entry.Stats.Agility = Agility;
        Entry.Stats.Intelligence = Intelligence;
        Entry.Stats.MaxMP = FMath::RoundToInt(MP);
        if (!RunItemShopCatalog::ParsePrice(Row[ItemDesignColumn::Price], Entry.Price)) return Fail(TEXT("가격이 올바르지 않습니다."));

        FRunItemDefinition Item;
        Item.ItemId = Entry.ItemId;
        Item.DisplayName = Entry.DisplayName;
        Item.Price = Entry.Price;
        Item.CatalogRarityTag = RunItemShopCatalog::ResolveRarityTag(Entry.Rarity);
        if (!Item.CatalogRarityTag.IsValid()) return Fail(TEXT("등급은 흰색·초록색·파란색·보라색·주황색 중 하나여야 합니다."));
        const FGameplayTag TypeTag = FindTypeTag(Entry.EquipmentType);
        if (!TypeTag.IsValid()) return Fail(TEXT("지원하지 않는 장비 종류입니다."));
        Item.Tags.AddTag(TAG_ItemEquipment);
        Item.Tags.AddTag(TypeTag);
        const FString CategoryText = Entry.Category;
        if (CategoryText == TEXT("무기")) Item.Tags.AddTag(RunItemShopCatalog::GetWeaponTag());
        else if (CategoryText == TEXT("방어구")) Item.Tags.AddTag(TAG_ItemArmor);
        else if (CategoryText == TEXT("액세서리")) Item.Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Accessory")));
        else return Fail(TEXT("분류는 무기·방어구·액세서리 중 하나여야 합니다."));
        if (Entry.Hands == TEXT("두손")) Item.Tags.AddTag(TAG_ItemTwoHanded);
        if (!ParseItemTags(Row, Item)) return Fail(TEXT("획득 구분·획득 조건 또는 옵션 태그가 올바르지 않습니다."));
        if (TypeTag == RunFirearms::WeaponTag())
        {
            const auto* Rule = RunFirearms::ByItem(Item.ItemId);
            if (!Rule || !Item.Tags.HasTagExact(Rule->Action)) return Fail(TEXT("총기 설정과 장비 스킬이 일치하지 않습니다."));
        }
        Item.WeaponDamage = Entry.PhysicalDamage;
        Item.MagicDamage = Entry.MagicDamage;
        // The four status columns follow the order of CombatStatusRules::EquipmentStatuses.
        // 상태 수치 네 열은 CombatStatusRules::EquipmentStatuses의 순서를 따릅니다.
        const TConstArrayView<FGameplayTag> Statuses = CombatStatusRules::EquipmentStatuses();
        for (int32 Index = 0; Index < Statuses.Num(); ++Index)
        {
            float Value = 0.f;
            if (!ParseNumber(Row[ItemDesignColumn::Burn + Index], Value)
                || Value < 0.f
                || Value > 9999.f
                || Value != FMath::RoundToFloat(Value)) return Fail(TEXT("화상·중독·출혈·감전 수치는 0 이상의 정수여야 합니다."));
            if (Value > 0.f) Item.StatusPower.Add({Statuses[Index], Value});
        }
        Item.Armor = Entry.Armor;
        Item.Stats = Entry.Stats;
        if (TypeTag == EquipmentCombatRules::QuiverTag && !ParseAmmo(Entry.Effect, Item.AmmoCapacity)) return Fail(TEXT("화살통 효과에 `탄약 N` 또는 `탄약 제한 없음`이 없습니다."));
        FString AiError;
        if (!RunItemAiRules::Parse(Row[ItemDesignColumn::AiRules], Item.AiRules, AiError)) return Fail(*AiError);
        if (!Item.AiRules.IsEmpty() && TypeTag != TAG_ItemArmorHead) return Fail(TEXT("AI 줄은 투구에만 붙습니다."));

        TArray<FString> VisualParts;
        FString(Row[ItemDesignColumn::Visual]).ParseIntoArray(VisualParts, TEXT("+"));
        if (VisualParts.IsEmpty()) return Fail(TEXT("외형 에셋이 없습니다."));
        for (int32 Part = 0; Part < VisualParts.Num(); ++Part)
        {
            const FSoftObjectPath Path = ToObjectPath(VisualParts[Part]);
            if (!IsValidPath(Path)) return Fail(TEXT("외형 에셋 경로가 올바르지 않습니다."));
            if (Part == 0) Item.Asset = Path;
            else Item.ExtraVisualAssets.Add(Path);
        }
        Entry.VisualAsset = Item.Asset;
        FString Icon(Row[ItemDesignColumn::Note]);
        if (Icon.RemoveFromStart(TEXT("아이콘 ")))
        {
            Entry.IconSource = FName(*Icon);
            if (Entry.IconSource.IsNone() || Entry.IconSource == Entry.ItemId) return Fail(TEXT("아이콘 원본 ID가 잘못되었습니다."));
        }
        else if (Item.Tags.HasTagExact(GetTrophyTag())) return Fail(TEXT("유품의 아이콘 원본 ID가 필요합니다."));
        TArray<FString> SkillParts;
        FString(Row[ItemDesignColumn::Linked]).ParseIntoArray(SkillParts, TEXT(";"));
        for (const FString& Part : SkillParts)
        {
            if (Part.TrimStartAndEnd().IsEmpty()) continue;
            const FSoftObjectPath Path = ToObjectPath(Part);
            if (!IsValidPath(Path) || Item.FixedSkills.Contains(Path)) return Fail(TEXT("연동 스킬 에셋 경로가 올바르지 않거나 중복됩니다."));
            Item.FixedSkills.Add(Path);
        }
        Ids.Add(Entry.ItemId);
        Items.Add(MoveTemp(Item));
        Entries.Add(MoveTemp(Entry));
    }
    for (const auto& Entry : Entries)
    {
        if (Entry.IconSource.IsNone()) continue;
        const auto* Donor = Entries.FindByPredicate([&Entry](const auto& Other) { return Other.ItemId == Entry.IconSource; });
        if (Donor && Donor->VisualAsset == Entry.VisualAsset && Donor->IconSource.IsNone()) continue;
        OutError = FText::FromString(FString::Printf(TEXT("%s 장비의 아이콘 원본과 외형을 확인하세요."), *Entry.ItemId.ToString()));
        return false;
    }
    OutItems = MoveTemp(Items);
    if (OutEntries) *OutEntries = MoveTemp(Entries);
    OutError = FText::GetEmpty();
    return true;
}

namespace
{
    struct FItemPresentationCatalog
    {
        TArray<FRunItemDefinition> Items;
        TArray<FRunItemDesignEntry> Entries;

        FItemPresentationCatalog()
        {
            FText Error;
            if (!RunItemCatalog::Load(Items, &Entries, Error)) UE_LOG(LogProjectA, Warning, TEXT("아이템 표시 정보를 읽을 수 없습니다. %s"), *Error.ToString());
        }
    };

    const FItemPresentationCatalog& GetItemPresentationCatalog()
    {
        static const FItemPresentationCatalog Catalog;
        return Catalog;
    }
}

const FRunItemDesignEntry* RunItemCatalog::FindEntry(FName ItemId)
{
    return ItemId.IsNone() ? nullptr : GetItemPresentationCatalog().Entries.FindByPredicate([ItemId](const FRunItemDesignEntry& Entry) { return Entry.ItemId == ItemId; });
}

TConstArrayView<FRunItemDefinition> RunItemCatalog::GetPresentationItems()
{
    return GetItemPresentationCatalog().Items;
}
