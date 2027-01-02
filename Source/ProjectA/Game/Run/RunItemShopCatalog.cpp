#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunTownShops.h"
#include "Types/ProjectARandom.h"
#include "Types/ProjectACsv.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunSkillBalance.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NativeGameplayTags.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectATextValidation.h"
#include "UObject/TextProperty.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeapon, "Item.Weapon");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponSword, "Item.Weapon.Sword");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponDagger, "Item.Weapon.Dagger");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponAxe, "Item.Weapon.Axe");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponHammer, "Item.Weapon.Hammer");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponMaceClub, "Item.Weapon.MaceClub");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponSpear, "Item.Weapon.Spear");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponScythe, "Item.Weapon.Scythe");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponBow, "Item.Weapon.Bow");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponCrossbow, "Item.Weapon.Crossbow");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponStaffWand, "Item.Weapon.StaffWand");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponSpellbook, "Item.Weapon.Spellbook");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponShield, "Item.Weapon.Shield");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponGauntlet, "Item.Weapon.Gauntlet");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponFirearm, "Item.Weapon.Firearm");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponThrown, "Item.Weapon.Thrown");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponExplosive, "Item.Weapon.Explosive");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponArrowBolt, "Item.Weapon.ArrowBolt");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponBullet, "Item.Weapon.Bullet");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemWeaponOther, "Item.Weapon.Other");

namespace
{
    using RunItemShopCatalog::OfferCount;
    constexpr int32 MaximumCatalogSize = 4096;
    constexpr int32 MaximumDisplayNameLength = 256;

    // Translate the authored CSV categories once; runtime selection uses GameplayTagQuery.
    // 작성된 CSV 분류를 변환하고 런타임 선택은 GameplayTagQuery로 판정합니다.
    FGameplayTag FindCategoryTag(const FString& Category)
    {
        static const TMap<FString, FGameplayTag> CategoryTags =
        {
            { TEXT("검"), TAG_ItemWeaponSword },
            { TEXT("단검"), TAG_ItemWeaponDagger },
            { TEXT("도끼"), TAG_ItemWeaponAxe },
            { TEXT("망치"), TAG_ItemWeaponHammer },
            { TEXT("철퇴·곤봉"), TAG_ItemWeaponMaceClub },
            { TEXT("창"), TAG_ItemWeaponSpear },
            { TEXT("낫"), TAG_ItemWeaponScythe },
            { TEXT("활"), TAG_ItemWeaponBow },
            { TEXT("일반 활"), EquipmentCombatRules::CommonBowTag },
            { TEXT("석궁"), TAG_ItemWeaponCrossbow },
            { TEXT("지팡이·완드"), TAG_ItemWeaponStaffWand },
            { TEXT("마법서"), TAG_ItemWeaponSpellbook },
            { TEXT("방패"), TAG_ItemWeaponShield },
            { TEXT("건틀릿"), TAG_ItemWeaponGauntlet },
            { TEXT("총기"), TAG_ItemWeaponFirearm },
            { TEXT("투척 무기"), TAG_ItemWeaponThrown },
            { TEXT("폭발물"), TAG_ItemWeaponExplosive },
            { TEXT("화살·볼트"), TAG_ItemWeaponArrowBolt },
            { TEXT("화살통"), EquipmentCombatRules::QuiverTag },
            { TEXT("탄환"), TAG_ItemWeaponBullet },
            { TEXT("기타"), TAG_ItemWeaponOther }
        };
        const FGameplayTag* Tag = CategoryTags.Find(Category);
        return Tag ? *Tag : FGameplayTag();
    }

    const TMap<FString, FName>& GetRarityTagNames()
    {
        static const TMap<FString, FName> RarityTags =
        {
            {TEXT("흰색"), TEXT("Item.Rarity.White")},
            {TEXT("초록색"), TEXT("Item.Rarity.Green")},
            {TEXT("파란색"), TEXT("Item.Rarity.Blue")},
            {TEXT("보라색"), TEXT("Item.Rarity.Purple")},
            {TEXT("주황색"), TEXT("Item.Rarity.Orange")}
        };
        return RarityTags;
    }

    bool ValidateCatalog(const TArray<FRunItemDefinition>& Catalog, RunItemShopCatalog::FCatalogIndex* OutIndex = nullptr)
    {
        if (Catalog.Num() < OfferCount || Catalog.Num() > MaximumCatalogSize) return false;
        RunItemShopCatalog::FCatalogIndex ItemIndex(Catalog.Num());
        for (int32 Index = 0; Index < Catalog.Num(); ++Index)
        {
            const FRunItemDefinition& Item = Catalog[Index];
            if (!RunItemShopCatalog::ValidateItem(Item) || Item.GenerationVersion != 0) return false;
            if (!ItemIndex.Add(Item, Index)) return false;
        }
        if (OutIndex) *OutIndex = MoveTemp(ItemIndex);
        return true;
    }

    bool CanAdvanceStock(const FRunItemShopState& State, FText& OutError)
    {
        if (State.SchemaVersion == 1 && State.Revision != MAX_int32) return true;
        OutError = FText::FromString(TEXT("아이템 상점의 상품을 갱신할 수 없습니다."));
        return false;
    }

    int32 MinimumRerollCount(const FRunItemShopState& State)
    {
        return State.SelectionVersion == 1 && State.ActiveStockPolicyVersion == 1 ? 1 : OfferCount;
    }

    bool PublishStock(FRunItemShopState& State, TConstArrayView<int32> SelectedIndices, FRandomStream& Random, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules)
    {
        TArray<FRunItemShopOffer> Offers;
        Offers.Reserve(SelectedIndices.Num());
        for (const int32 Index : SelectedIndices)
        {
            const FRunItemDefinition& BaseItem = State.Catalog[Index];
            FRunItemShopOffer& Offer = Offers.AddDefaulted_GetRef();
            Offer.OfferId = FName(*FString::Printf(TEXT("Weapon_%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits)));
            Offer.Item = BaseItem;
            if (WeaponSkillRules
                && WeaponSkillRules->SchemaVersion == 1
                && !RunWeaponSkillRules::Generate(BaseItem, *WeaponSkillRules, Random, Offer.Item, OutError)) return false;
        }
        State.Offers = MoveTemp(Offers);
        State.EquipmentSelectionVersion = 1;
        ++State.Revision;
        return true;
    }

    bool GenerateProfileStock(FRunItemShopState& State, bool bReroll, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules, FRandomStream* Seeds)
    {
        if (!CanAdvanceStock(State, OutError)) return false;
        RunItemRarityProbabilities::FSelectionPool Pool;
        const FRunItemRarityProbabilityState* Probabilities = RunItemRarityProbabilities::FindStockProbabilities(State, State.ActiveVisitTag, State.ActiveTownTag);
        if (!Probabilities || !Pool.Prepare(State.Catalog, *Probabilities, State.ActiveItemQuery, OutError, WeaponSkillRules, true, State.GetSpecialtyTown())) return false;
        if (bReroll && Pool.Num() < MinimumRerollCount(State))
        {
            OutError = FText::FromString(TEXT("이 상점에 다시 진열할 수 있는 장착 가능한 상품이 없습니다."));
            return false;
        }
        const int32 Count = State.ActiveStockPolicyVersion == 1 ? FMath::Min(OfferCount, Pool.Num()) : OfferCount;
        FRandomStream Random(Seeds ? static_cast<int32>(Seeds->GetUnsignedInt()) : ProjectARandom::NewSeed());
        TArray<int32> SelectedIndices;
        if (Count > 0 && !MoveTemp(Pool).Draw(Count, false, Random, SelectedIndices, OutError)) return false;
        if (!PublishStock(State, SelectedIndices, Random, OutError, WeaponSkillRules)) return false;
        return RunItemShopCatalog::Validate(State, OutError, WeaponSkillRules);
    }
}

// Consume the full price field and reject overflow before arithmetic can wrap a positive cost.
// 가격 필드 전체를 해석하고 양수 비용이 뒤집히기 전에 정수 범위 초과를 거절합니다.
bool RunItemShopCatalog::ParsePrice(const TCHAR* Text, int32& OutPrice)
{
    const FString Value = FString(Text).TrimStartAndEnd();
    int32 Index = Value.StartsWith(TEXT("+")) ? 1 : 0;
    if (Index >= Value.Len()) return false;
    int32 Price = 0;
    for (; Index < Value.Len(); ++Index)
    {
        const TCHAR Character = Value[Index];
        if (Character < TEXT('0') || Character > TEXT('9')) return false;
        const int32 Digit = Character - TEXT('0');
        if (Price > (MAX_int32 - Digit) / 10) return false;
        Price = Price * 10 + Digit;
    }
    if (Price <= 0) return false;
    OutPrice = Price;
    return true;
}

FGameplayTag RunItemShopCatalog::GetWeaponTag()
{
    return TAG_ItemWeapon;
}

FGameplayTag RunItemShopCatalog::ResolveRarityTag(const FString& Name)
{
    const FName* Tag = GetRarityTagNames().Find(Name);
    return Tag ? FGameplayTag::RequestGameplayTag(*Tag, false) : FGameplayTag();
}

bool RunItemShopCatalog::IsSupportedRarityTag(FGameplayTag Tag)
{
    if (!Tag.IsValid()) return false;
    for (const TPair<FString, FName>& Entry : GetRarityTagNames())
    {
        if (Tag == FGameplayTag::RequestGameplayTag(Entry.Value, false)) return true;
    }
    return false;
}

bool RunItemShopCatalog::IsUngeneratedBase(const FRunItemDefinition& Item)
{
    return Item.GenerationVersion == 0
        && Item.AmmoSpent == 0
        && !Item.bSaleLocked
        && !Item.Inscription.IsValid() && !Item.Upgrade.IsValid()
        && !Item.LakeMetal.IsValid() && !Item.Woven.IsValid()
        && Item.FutureWinsNeeded == INDEX_NONE
        && !Item.ItemInstanceId.IsValid()
        && !Item.RarityTag.IsValid()
        && Item.GrantedSkills.IsEmpty()
        && Item.SkillBalanceVersion == 0
        && Item.GrantedSkillBalances.IsEmpty();
}

bool RunItemShopCatalog::IsTopLevelGameObjectPath(const FSoftObjectPath& Path)
{
    const FString Text = Path.ToString();
    return Path.IsValid() && Path.GetSubPathUtf8String().IsEmpty() && Text.StartsWith(TEXT("/Game/")) && FPackageName::IsValidObjectPath(Text);
}

// An empty town keeps common rewards and older catalogs free of specialties.
// 마을이 지정되지 않은 공통 보상과 이전 카탈로그의 진열에서는 특산품을 제외합니다.
bool RunItemShopCatalog::MatchesStockSource(const FRunItemDefinition& Item, FGameplayTag TownTag)
{
    if (Item.Tags.HasTag(RunItemCatalog::GetMonsterUniqueTag()) || Item.Tags.HasTag(RunItemCatalog::GetTrophyTag())) return false;
    return !Item.Tags.HasTag(RunItemCatalog::GetTownSpecialtyTag()) || Item.Tags.HasTagExact(TownTag);
}

bool RunItemShopCatalog::ValidateItem(const FRunItemDefinition& Item)
{
    const bool bUnique = Item.Tags.HasTag(RunItemCatalog::GetMonsterUniqueTag());
    const bool bSpecialty = Item.Tags.HasTag(RunItemCatalog::GetTownSpecialtyTag());
    if (Item.Tags.HasTag(RunItemCatalog::GetTrophyTag())
        && (bSpecialty || bUnique || Item.Tags.HasTag(RunItemCatalog::GetCommonTag())
            || !Item.Tags.HasTagExact(RunItemCatalog::GetDrawSuspendedTag()))) return false;
    if (bUnique == Item.DropMonsterId.IsNone()
        || (bUnique
            && bSpecialty)) return false;
    if (Item.Tags.HasTag(RunItemCatalog::GetCommonTag())
        && (bUnique
            || bSpecialty)) return false;
    if (!FMath::IsFinite(Item.WeaponDamage)
        || Item.WeaponDamage < 0.f
        || Item.WeaponDamage > 1000000.f)
    {
        return false;
    }
    // Design armor and accessories are sold beside weapons; retired catalogs only held weapons.
    // 기획 방어구·액세서리도 무기와 함께 판매하며 퇴역한 카탈로그는 무기만 담았습니다.
    const bool bSellable = Item.Tags.HasTag(TAG_ItemWeapon) || Item.Tags.HasTag(RunItemCatalog::GetEquipmentTag());
    // Validate saved display text independently of the current CSV so frozen runs keep their original names.
    // 저장된 표시 문구는 현재 CSV와 독립적으로 검증하여 기존 Run의 확정된 이름을 보존합니다.
    if (!IsTopLevelGameObjectPath(Item.Asset) || !ProjectATextValidation::IsPrintableText(Item.DisplayName.ToString(), MaximumDisplayNameLength) || !bSellable || Item.Price <= 0) return false;
    if (!FMath::IsFinite(Item.MagicDamage) || Item.MagicDamage < 0.f || !FMath::IsFinite(Item.Armor) || Item.Armor < RunArmorRules::Lowest || Item.Armor > RunArmorRules::Highest || Item.AmmoCapacity < 0 || Item.AmmoCapacity > 100) return false;
    for (const FRunItemStatusPower& Status : Item.StatusPower)
    {
        if (!CombatStatusRules::EquipmentStatuses().Contains(Status.Status)
            || !FMath::IsFinite(Status.Value)
            || Status.Value <= 0.f
            || Status.Value > 9999.f) return false;
    }
    if (Item.GenerationVersion == 0) return IsUngeneratedBase(Item);
    if (Item.GenerationVersion != 1 || !Item.ItemInstanceId.IsValid() || !Item.RarityTag.IsValid()) return false;
    if (Item.CatalogRarityTag.IsValid() && Item.CatalogRarityTag != Item.RarityTag) return false;
    if (Item.SkillBalanceVersion == 0 ? !Item.GrantedSkillBalances.IsEmpty() : Item.SkillBalanceVersion != 1 || Item.GrantedSkillBalances.Num() != Item.GrantedSkills.Num()) return false;
    for (const FRunSkillBalance& Balance : Item.GrantedSkillBalances) if (!RunSkillBalance::IsValid(Balance)) return false;
    TSet<FSoftObjectPath> Skills;
    for (const FSoftObjectPath& Skill : Item.GrantedSkills)
    {
        if (!IsTopLevelGameObjectPath(Skill) || Skills.Contains(Skill)) return false;
        Skills.Add(Skill);
    }
    return true;
}

bool RunItemShopCatalog::IsSameDefinition(const FRunItemDefinition& Left, const FRunItemDefinition& Right)
{
    // Editor SaveGame serialization assigns different keys to copied CSV text; compare its value and retain every other reflected field.
    // 에디터 SaveGame 직렬화는 복사한 CSV 문구에 서로 다른 키를 부여하므로 문구 값과 나머지 모든 리플렉션 필드를 비교합니다.
    if (!FTextProperty::Identical_Implementation(Left.DisplayName, Right.DisplayName, 0, FTextProperty::EIdenticalLexicalCompareMethod::DisplayString)) return false;
    FRunItemDefinition Comparable = Right;
    Comparable.DisplayName = Left.DisplayName;
    return FRunItemDefinition::StaticStruct()->CompareScriptStruct(&Left, &Comparable, 0);
}

bool RunItemShopCatalog::IsSameBaseDefinition(const FRunItemDefinition& Left, const FRunItemDefinition& Right)
{
    // Catalog identity retains authored grade metadata and excludes only per-copy results.
    // 카탈로그 동일성은 작성 등급 메타데이터를 보존하며 사본별 생성 결과만 제외합니다.
    FRunItemDefinition LeftBase = Left;
    FRunItemDefinition RightBase = Right;
    for (FRunItemDefinition* Item : { &LeftBase, &RightBase })
    {
        Item->GenerationVersion = 0;
        Item->ItemInstanceId.Invalidate();
        Item->RarityTag = FGameplayTag();
        Item->GrantedSkills.Reset();
        Item->SkillBalanceVersion = 0;
        Item->GrantedSkillBalances.Reset();
    }
    return IsSameDefinition(LeftBase, RightBase);
}

bool RunItemShopCatalog::Load(TArray<FRunItemDefinition>& OutCatalog, FText& OutError)
{
    OutError = FText::GetEmpty();
    // New Runs freeze the item design catalog; saved Runs keep their own frozen catalog.
    // 새 Run은 아이템 기획 카탈로그를 고정하며 저장된 Run은 기존에 고정한 카탈로그를 유지합니다.
    TArray<FRunItemDefinition> Catalog;
    if (!RunItemCatalog::Load(Catalog, nullptr, OutError)) return false;
    if (!ValidateCatalog(Catalog))
    {
        OutError = NSLOCTEXT("RunItemShop", "InvalidDesignCatalog", "아이템 기획 CSV에 판매할 수 없는 아이템이 있습니다.");
        return false;
    }
    for (const FRunItemDefinition& Item : Catalog)
    {
        if (URunEquipmentCatalog::Get().ResolveProfile(Item)) continue;
        OutError = FText::Format(NSLOCTEXT("RunItemShop", "UnsupportedCatalogItem", "판매 카탈로그에 장착할 수 없는 아이템이 있습니다: {0}"), Item.DisplayName);
        return false;
    }
    OutCatalog = MoveTemp(Catalog);
    return true;
}

bool RunItemShopCatalog::LoadFromString(FString CsvText, TArray<FRunItemDefinition>& OutCatalog, FText& OutError)
{
    OutError = FText::GetEmpty();
    const FCsvParser Parser(MoveTemp(CsvText));
    const FCsvParser::FRows& Rows = Parser.GetRows();
    const int32 ColumnCount = Rows.IsEmpty() ? 0 : Rows[0].Num();
    const bool bHasGameName = ColumnCount >= 5;
    const bool bHasRarity = ColumnCount >= 6;
    const bool bHasRationale = ColumnCount >= 7;
    const bool bHasWeaponDamage = ColumnCount == 8;
    if (Rows.Num() < OfferCount + 1
        || Rows.Num() > MaximumCatalogSize + 1
        || ColumnCount < 4
        || ColumnCount > 8
        || FCString::Strcmp(Rows[0][0], TEXT("무기 종류")) != 0
        || FCString::Strcmp(Rows[0][1], TEXT("위치")) != 0
        || FCString::Strcmp(Rows[0][2], TEXT("에셋 이름")) != 0
        || FCString::Strcmp(Rows[0][3], TEXT("가격(G)")) != 0
        || (bHasGameName && FCString::Strcmp(Rows[0][4], TEXT("게임 내 이름")) != 0)
        || (bHasRarity && FCString::Strcmp(Rows[0][5], TEXT("등급")) != 0)
        || (bHasRationale && FCString::Strcmp(Rows[0][6], TEXT("분류 근거")) != 0)
        || (bHasWeaponDamage && FCString::Strcmp(Rows[0][7], TEXT("무기 피해량")) != 0))
    {
        OutError = NSLOCTEXT("RunItemShop", "InvalidCatalogHeader", "무기 에셋 CSV의 열 또는 상품 개수가 올바르지 않습니다.");
        return false;
    }

    TArray<FRunItemDefinition> Catalog;
    Catalog.Reserve(Rows.Num() - 1);
    for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
    {
        const TArray<const TCHAR*>& Row = Rows[RowIndex];
        if (Row.Num() != ColumnCount)
        {
            OutError = FText::Format(NSLOCTEXT("RunItemShop", "InvalidCatalogRow", "무기 에셋 CSV의 {0}행이 올바르지 않습니다."), FText::AsNumber(RowIndex + 1));
            return false;
        }
        FRunItemDefinition Item;
        const FGameplayTag CategoryTag = FindCategoryTag(Row[0]);
        Item.Asset = FSoftObjectPath(FString::Printf(TEXT("%s/%s.%s"), Row[1], Row[2], Row[2]));
        Item.DisplayName = FText::FromString(Row[bHasGameName ? 4 : 2]);
        if (bHasRarity) Item.CatalogRarityTag = ResolveRarityTag(Row[5]);
        Item.Tags.AddTag(TAG_ItemWeapon);
        if (CategoryTag.IsValid()) Item.Tags.AddTag(CategoryTag);
        if (bHasWeaponDamage
            && (!ProjectACsv::ParseDecimalFloat(Row[7], Item.WeaponDamage)
                || Item.WeaponDamage < 0.f
                || Item.WeaponDamage > 1000000.f))
        {
            OutError = FText::Format(FText::FromString(TEXT("무기 에셋 CSV의 {0}행 피해량이 올바르지 않습니다.")), FText::AsNumber(RowIndex + 1));
            return false;
        }
        if ((bHasRarity && !Item.CatalogRarityTag.IsValid()) || (bHasRationale && !ProjectATextValidation::IsPrintableText(Row[6], MaximumDisplayNameLength)))
        {
            OutError = FText::Format(NSLOCTEXT("RunItemShop", "InvalidCatalogRarity", "무기 에셋 CSV의 {0}행 등급 또는 분류 근거가 올바르지 않습니다. 등급은 흰색·초록색·파란색·보라색·주황색을 사용합니다."), FText::AsNumber(RowIndex + 1));
            return false;
        }
        if (!CategoryTag.IsValid() || !RunItemShopCatalog::ParsePrice(Row[3], Item.Price) || !ValidateItem(Item))
        {
            OutError = FText::Format(NSLOCTEXT("RunItemShop", "InvalidCatalogItem", "무기 에셋 CSV의 {0}행 분류·경로·이름·가격이 올바르지 않습니다."), FText::AsNumber(RowIndex + 1));
            return false;
        }
        Catalog.Add(MoveTemp(Item));
    }
    if (!ValidateCatalog(Catalog))
    {
        OutError = NSLOCTEXT("RunItemShop", "DuplicateCatalogItem", "무기 에셋 CSV에 중복되거나 잘못된 상품이 있습니다.");
        return false;
    }
    OutCatalog = MoveTemp(Catalog);
    return true;
}

bool RunItemShopCatalog::Validate(const FRunItemShopState& State, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules,
    TArray<FGameplayTagContainer>* OutEligibleTags, FCatalogIndex* OutIndex)
{
    OutError = FText::GetEmpty();
    const auto Fail = [&OutError]()
    {
        OutError = NSLOCTEXT("RunItemShop", "InvalidShopState", "아이템 상점의 저장된 상품·가격·갱신 상태가 올바르지 않습니다.");
        return false;
    };
    const bool bEmptyProfile = State.ActiveEncounterId.IsNone()
        && State.ActiveItemQuery.IsEmpty()
        && State.ActiveStockPolicyVersion == 0
        && !State.ActiveTownTag.IsValid();
    if (State.ActiveTownTag.IsValid() && !State.ActiveTownTag.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Town.Theme")))) return Fail();
    if (!State.TownRarities.IsEmpty())
    {
        if (State.SelectionVersion != 1 || State.RarityProbabilities.SchemaVersion != 1
            || State.ActiveTownTag.IsValid() != (State.Revision > 0)
            || State.ActiveVisitTag.IsValid() != State.ActiveTownTag.IsValid()) return Fail();
        if (!RunItemRarityProbabilities::ValidateTownRarities(State.TownRarities, OutError)) return false;
        if (!RunItemRarityProbabilities::Validate(State.RarityProbabilities, OutError)) return false;
    }
    const FRunItemRarityProbabilityState* Probabilities = RunItemRarityProbabilities::FindStockProbabilities(State, State.ActiveVisitTag, State.ActiveTownTag);
    if (!Probabilities) return Fail();
    if (State.EquipmentSelectionVersion < 0 || State.EquipmentSelectionVersion > 1 || (State.Revision == 0 && State.EquipmentSelectionVersion != 0)) return Fail();
    if (State.SelectionVersion < 0 || State.SelectionVersion > 1 || (State.SelectionVersion == 0 && !bEmptyProfile)) return Fail();
    if (State.Revision == 0 && (!State.Offers.IsEmpty() || !bEmptyProfile)) return Fail();
    TArray<int32> EligibleIndices;
    TArray<FGameplayTagContainer> EligibleTags;
    FCatalogIndex ItemIndex;
    if (State.SelectionVersion == 1)
    {
        if (State.SchemaVersion != 1 || State.Catalog.Num() < OfferCount
            || State.Catalog.Num() > MaximumCatalogSize || State.Revision < 0 || State.RerollPrice <= 0) return Fail();
        // The eligibility pass validates every base item, rarity and weapon rule before publishing either result.
        // 후보를 모을 때 모든 원본 상품·등급·무기 규칙을 검사하고 성공한 결과만 반환합니다.
        if (OutEligibleTags)
        {
            if (!RunItemRarityProbabilities::GetEligibleShopTags(State, EligibleTags, OutError, WeaponSkillRules, State.Revision > 0 ? &EligibleIndices : nullptr, &ItemIndex)) return false;
        }
        else if (!RunItemRarityProbabilities::GetEligibleIndices(State.Catalog, *Probabilities, State.ActiveItemQuery, EligibleIndices, OutError,
            WeaponSkillRules, State.EquipmentSelectionVersion == 1, &ItemIndex, State.Offers, State.GetSpecialtyTown())) return false;
    }
    else
    {
        if (WeaponSkillRules && !RunWeaponSkillRules::Validate(*WeaponSkillRules, OutError)) return false;
        if (!RunItemRarityProbabilities::Validate(State.RarityProbabilities, OutError)) return false;
        const bool bEmptyShop = State.SchemaVersion == 0 && State.Catalog.IsEmpty()
            && State.Offers.IsEmpty() && State.Revision == 0
            && State.RerollPrice == 1 && State.RarityProbabilities.SchemaVersion == 0;
        if (!bEmptyShop
            && (State.SchemaVersion != 1
                || !ValidateCatalog(State.Catalog, &ItemIndex)
                || State.Revision < 0
                || State.RerollPrice <= 0)) return Fail();
        if (State.RarityProbabilities.SchemaVersion == 1)
        {
            for (const FRunItemDefinition& Item : State.Catalog)
            {
                if (!State.RarityProbabilities.Entries.ContainsByPredicate([&Item](const FRunItemRarityProbability& Entry) { return Entry.RarityTag == Item.CatalogRarityTag; })) return Fail();
            }
        }
    }
    if (State.Revision == 0)
    {
        if (OutEligibleTags) *OutEligibleTags = MoveTemp(EligibleTags);
        if (OutIndex) *OutIndex = MoveTemp(ItemIndex);
        return true;
    }
    int32 ExpectedCount = OfferCount;
    if (State.SelectionVersion == 1)
    {
        if (State.ActiveEncounterId.IsNone() || State.ActiveStockPolicyVersion < 0 || State.ActiveStockPolicyVersion > 1) return Fail();
        if (State.ActiveStockPolicyVersion == 1) ExpectedCount = FMath::Min(OfferCount, EligibleIndices.Num());
        if ((ExpectedCount == 0 && State.EquipmentSelectionVersion == 0) || EligibleIndices.Num() < ExpectedCount) return Fail();
    }
    if (State.Offers.Num() != ExpectedCount) return Fail();

    const bool bGenerated = WeaponSkillRules && WeaponSkillRules->SchemaVersion == 1;
    TSet<FName> OfferIds;
    TSet<FGuid> ItemInstanceIds;
    TSet<FCatalogItemKey> OfferedItems;
    for (const FRunItemShopOffer& Offer : State.Offers)
    {
        if (Offer.OfferId.IsNone()
            || Offer.OfferId == FRunItemShopState::GetRerollOfferId()
            || OfferIds.Contains(Offer.OfferId)
            || !MatchesStockSource(Offer.Item, State.GetSpecialtyTown())
            || !ValidateItem(Offer.Item)) return Fail();
        if (State.EquipmentSelectionVersion == 1 && !URunEquipmentCatalog::Get().ResolveProfile(Offer.Item)) return Fail();
        const int32 CatalogIndex = ItemIndex.Find(Offer.Item);
        if (CatalogIndex == INDEX_NONE || !IsSameBaseDefinition(State.Catalog[CatalogIndex], Offer.Item)) return Fail();
        if (State.SelectionVersion == 1)
        {
            bool bDuplicate = false;
            OfferedItems.Add(GetCatalogItemKey(Offer.Item), &bDuplicate);
            if (bDuplicate || !EligibleIndices.Contains(CatalogIndex)) return Fail();
        }
        if (!RunItemRarityProbabilities::AllowsRarity(*Probabilities, Offer.Item.CatalogRarityTag)) return Fail();
        if (bGenerated)
        {
            if (!RunWeaponSkillRules::ValidateGeneratedCopy(Offer.Item, *WeaponSkillRules, OutError) || ItemInstanceIds.Contains(Offer.Item.ItemInstanceId)) return Fail();
            ItemInstanceIds.Add(Offer.Item.ItemInstanceId);
        }
        else if (Offer.Item.GenerationVersion != 0) return Fail();
        OfferIds.Add(Offer.OfferId);
    }
    if (OutEligibleTags) *OutEligibleTags = MoveTemp(EligibleTags);
    if (OutIndex) *OutIndex = MoveTemp(ItemIndex);
    return true;
}

bool RunItemShopCatalog::Roll(FRunItemShopState& State, bool bAllowDuplicates, const FGameplayTagQuery& Query, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules)
{
    if (!Validate(State, OutError, WeaponSkillRules)) return false;
    if (State.SelectionVersion != 0)
    {
        OutError = NSLOCTEXT("RunItemShop", "RequiresSavedProfile", "새 상점은 저장된 상품 조건으로 갱신해야 합니다.");
        return false;
    }
    if (!CanAdvanceStock(State, OutError)) return false;
    FRandomStream Random(ProjectARandom::NewSeed());
    TArray<int32> SelectedIndices;
    if (!RunItemRarityProbabilities::Select(State.Catalog, State.RarityProbabilities, Query, OfferCount, bAllowDuplicates, Random, SelectedIndices, OutError, WeaponSkillRules, true)) return false;
    if (!PublishStock(State, SelectedIndices, Random, OutError, WeaponSkillRules)) return false;
    State.RerollPrice = 1;
    return true;
}

bool RunItemShopCatalog::BeginVisit(FRunItemShopState& State, FName EncounterId, const FGameplayTagQuery& Query, int32 StockPolicyVersion, FText& OutError,
    const FRunWeaponSkillRulesState* WeaponSkillRules, FGameplayTag TownTag, FGameplayTag VisitTag, FRandomStream* Seeds)
{
    if (!Validate(State, OutError, WeaponSkillRules)) return false;
    if (State.SchemaVersion != 1 || State.SelectionVersion != 1 || EncounterId.IsNone() || StockPolicyVersion < 0 || StockPolicyVersion > 1)
    {
        OutError = NSLOCTEXT("RunItemShop", "InvalidProfile", "아이템 상점의 방문 대상·상품 조건 버전이 올바르지 않습니다.");
        return false;
    }
    // Validate old stock before switching profiles, then publish the new profile and stock together.
    // 조건 전환 전에 기존 진열을 검증하고 새 조건과 상품을 함께 확정합니다.
    FRunItemShopState Candidate = State;
    Candidate.Offers.Reset();
    Candidate.RerollPrice = RunTownShops::Find(TownTag).FirstReroll;
    Candidate.ActiveTownTag = TownTag;
    Candidate.ActiveVisitTag = VisitTag;
    Candidate.ActiveEncounterId = EncounterId;
    Candidate.ActiveItemQuery = Query;
    Candidate.ActiveStockPolicyVersion = StockPolicyVersion;
    if (!GenerateProfileStock(Candidate, false, OutError, WeaponSkillRules, Seeds)) return false;
    State = MoveTemp(Candidate);
    return true;
}

bool RunItemShopCatalog::Reroll(FRunItemShopState& State, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules, FRandomStream* Seeds)
{
    if (State.RerollPrice == MAX_int32)
    {
        OutError = FText::FromString(TEXT("리롤 비용이 한도에 도달했습니다."));
        return false;
    }
    FRunItemShopState Candidate = State;
    if (State.SelectionVersion == 0)
    {
        if (!Roll(Candidate, false, FGameplayTagQuery::MakeQuery_MatchTag(GetWeaponTag()), OutError, WeaponSkillRules)) return false;
    }
    else
    {
        if (!Validate(State, OutError, WeaponSkillRules)) return false;
        if (State.Revision <= 0)
        {
            OutError = NSLOCTEXT("RunItemShop", "UnvisitedProfile", "아직 방문하지 않은 아이템 상점은 갱신할 수 없습니다.");
            return false;
        }
        if (!GenerateProfileStock(Candidate, true, OutError, WeaponSkillRules, Seeds)) return false;
    }
    Candidate.RerollPrice = State.RerollPrice + 1;
    State = MoveTemp(Candidate);
    return true;
}

bool RunItemShopCatalog::CanReroll(const FRunItemShopState& State, const FRunWeaponSkillRulesState* WeaponSkillRules)
{
    FText Error;
    if (State.Revision <= 0 || State.RerollPrice == MAX_int32
        || !CanAdvanceStock(State, Error)) return false;
    TArray<int32> EligibleIndices;
    const FGameplayTagQuery Query = State.SelectionVersion == 1 ? State.ActiveItemQuery : FGameplayTagQuery::MakeQuery_MatchTag(GetWeaponTag());
    const FRunItemRarityProbabilityState* Probabilities = RunItemRarityProbabilities::FindStockProbabilities(State, State.ActiveVisitTag, State.ActiveTownTag);
    if (!Probabilities) return false;
    if (!RunItemRarityProbabilities::GetEligibleIndices(State.Catalog, *Probabilities, Query, EligibleIndices, Error, WeaponSkillRules, true, nullptr, {}, State.GetSpecialtyTown())) return false;
    return EligibleIndices.Num() >= MinimumRerollCount(State);
}
