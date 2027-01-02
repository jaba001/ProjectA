#include "UI/Gameplay/RunItemPresentation.h"
#include "Game/Run/RunFirearms.h"

#include "Components/Image.h"
#include "Rendering/DrawElements.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/Texture2D.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunInscription.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunTownContracts.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Game/Run/RunItemAiRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemHitRules.h"
#include "Game/Run/RunItemPassives.h"
#include "Game/Run/RunWeaponActives.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Game/Run/RunSkillBalance.h"
#include "GAS/CombatGameplayTags.h"
#include "Misc/PackageName.h"
#include "ProjectA.h"
#include "UI/ProjectALocalization.h"
#include "UI/Theme/DemonicUITheme.h"

namespace RunItemPresentationInternal
{
    void WarnMissingIllustration(FName ItemId, const FString& Path)
    {
        static TSet<FName> Warned;
        bool bAlreadyWarned = false;
        Warned.Add(ItemId, &bAlreadyWarned);
        if (!bAlreadyWarned) UE_LOG(LogProjectA, Warning, TEXT("아이템 아이콘이 없어 분류 아이콘을 표시합니다. %s"), *Path);
    }

    FSoftObjectPath IllustrationPath(FName ItemId)
    {
        if (const auto* Rule = RunFirearms::ByItem(ItemId)) return Rule->Icon;
        const FRunItemDesignEntry* Design = RunItemCatalog::FindEntry(ItemId);
        const FString Id = Design && !Design->IconSource.IsNone() ? Design->IconSource.ToString() : RunItemHitRules::IconSource(ItemId).ToString();
        const FString Package = TEXT("/Game/User_JeHoon/UI/Shared/ItemIcons/T_Item_") + Id;
        const FString Path = Package + TEXT(".T_Item_") + Id;
        if (!ItemId.IsNone()
            && FPackageName::IsValidObjectPath(Path)
            && FPackageName::DoesPackageExist(Package)) return FSoftObjectPath(Path);
        WarnMissingIllustration(ItemId, Path);
        return FSoftObjectPath();
    }

    FLinearColor SkillColor(FGameplayTag Rarity)
    {
        const FLinearColor Colors[] = {FLinearColor::White, FLinearColor(0.15f, 0.85f, 0.25f), FLinearColor(0.15f, 0.45f, 1.0f), FLinearColor(0.7f, 0.25f, 1.0f), FLinearColor(1.0f, 0.5f, 0.1f)};
        const int32 Index = RunSkillBalance::GetRarityIndex(Rarity);
        return Index == INDEX_NONE ? FLinearColor::White : Colors[Index];
    }

    FText TargetDescription(ESkillTargetRule Target)
    {
        switch (Target)
        {
        case ESkillTargetRule::EnemyUnit: return NSLOCTEXT("RunItem", "EnemyUnitTarget", "대상: 적 유닛");
        case ESkillTargetRule::AllyUnit: return NSLOCTEXT("RunItem", "AllyUnitTarget", "대상: 아군 유닛");
        case ESkillTargetRule::AnyUnit: return NSLOCTEXT("RunItem", "AnyUnitTarget", "대상: 아군 또는 적 유닛");
        case ESkillTargetRule::EnemyLocation: return FText::FromString(TEXT("대상: 적 위치"));
        case ESkillTargetRule::AllyLocation: return FText::FromString(TEXT("대상: 아군 위치"));
        case ESkillTargetRule::AnyLocation: return FText::FromString(TEXT("대상: 지면"));
        default: return NSLOCTEXT("RunItem", "UnknownTarget", "대상 정보를 확인할 수 없습니다.");
        }
    }

    FText EffectDescription(const FCombatRoundSkill& Skill)
    {
        TArray<FText> Parts;
        Parts.Add(CombatRoundRules::TargetCoverageText(Skill));
        Parts.Add(TargetDescription(Skill.TargetRule));
        if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal)) Parts.Add(NSLOCTEXT("RunItem", "HealEffect", "살아 있는 대상의 HP를 회복합니다."));
        else if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Shield)) Parts.Add(NSLOCTEXT("RunItem", "ShieldEffect", "살아 있는 대상에게 피해를 흡수하는 보호막을 부여합니다. 남은 보호막은 라운드 종료 시 사라집니다."));
        else if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Damage)) Parts.Add(NSLOCTEXT("RunItem", "DamageEffect", "적중한 대상에게 피해를 줍니다."));
        else Parts.Add(NSLOCTEXT("RunItem", "OtherEffect", "대상에게 스킬 효과를 적용합니다."));
        if (CombatRoundRules::UsesChain(Skill) && Skill.Chain.MaxTargets > 1) Parts.Add(NSLOCTEXT("RunItem", "ChainEffect", "적중 후 주변 적에게 연쇄됩니다."));
        else if (Skill.bUseEffectCollision && Skill.bTargetOnly) Parts.Add(NSLOCTEXT("RunItem", "TargetOnlyEffect", "선택한 대상에게만 효과를 적용합니다."));
        else if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Projectile)) Parts.Add(NSLOCTEXT("RunItem", "ProjectileEffect", "투사체를 발사합니다."));
        else if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Beam)) Parts.Add(NSLOCTEXT("RunItem", "BeamEffect", "전방 직선 범위에 적용합니다."));
        else if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Slash)) Parts.Add(NSLOCTEXT("RunItem", "SlashEffect", "전방 참격 범위에 적용합니다."));
        else if (Skill.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Area)) Parts.Add(NSLOCTEXT("RunItem", "AreaEffect", "지정 범위 안의 대상에게 적용합니다."));
        if (Skill.Approach != ECombatRoundApproach::None) Parts.Add(NSLOCTEXT("RunItem", "ApproachEffect", "대상에 접근한 뒤 사용합니다."));
        return FText::Join(FText::FromString(TEXT("\n")), Parts);
    }

    FText Stats(float Power, int32 MP, float Windup)
    {
        return FText::Format(NSLOCTEXT("RunItem", "DetailedSkillStatsMP", "위력 {0} · MP {1} · 선딜 {2}초"), FText::AsNumber(Power), FText::AsNumber(MP), FText::AsNumber(Windup));
    }
}

void RunItemPresentation::StreamCatalogIcon(UImage* Image, FName ItemId, const FGameplayTagContainer& Tags)
{
    if (!Image) return;
    UDemonicUITheme::Get().SetItemIcon(Image, Tags);
    const FSoftObjectPath Path = RunItemPresentationInternal::IllustrationPath(ItemId);
    if (!Path.IsValid()) return;
    FSlateBrush Placeholder = Image->GetBrush();
    Placeholder.SetImageSize(FVector2D(IconSize));
    Image->SetBrush(Placeholder);
    Image->SetBrushFromSoftTexture(TSoftObjectPtr<UTexture2D>(Path));
}

bool RunItemPresentation::TrySetIllustration(UImage* Image, FName ItemId, const FRunWeaponRarityRule* Rarity)
{
    if (!Image) return false;
    // Reuse a visible texture across slots and tooltips without pinning the entire catalog.
    // 슬롯과 툴팁이 표시 중인 텍스처를 재사용하되 전체 카탈로그를 메모리에 고정하지 않습니다.
    static TMap<FName, TWeakObjectPtr<UTexture2D>> Icons;
    TWeakObjectPtr<UTexture2D>& Icon = Icons.FindOrAdd(ItemId);
    if (!Icon.IsValid())
    {
        const FSoftObjectPath Path = RunItemPresentationInternal::IllustrationPath(ItemId);
        if (!Path.IsValid()) return false;
        Icon = LoadObject<UTexture2D>(nullptr, *Path.ToString());
        if (!Icon.IsValid())
        {
            RunItemPresentationInternal::WarnMissingIllustration(ItemId, Path.ToString());
            return false;
        }
    }
    // Replace the entire brush so a recycled wheat shop cell cannot keep the old atlas UVs.
    // 황금밀밭 상점 칸을 재사용할 때 기존 시트의 UV가 남지 않도록 브러시 전체를 교체합니다.
    FSlateBrush Brush;
    Brush.SetResourceObject(Icon.Get());
    Brush.SetImageSize(FVector2D(IconSize, IconSize));
    Brush.DrawAs = Rarity ? ESlateBrushDrawType::RoundedBox : ESlateBrushDrawType::Image;
    if (Rarity) Brush.OutlineSettings = FSlateBrushOutlineSettings(3.f, FSlateColor(Rarity->Color), 1.5f);
    Image->SetBrush(Brush);
    Image->SetColorAndOpacity(FLinearColor::White);
    Image->SetVisibility(ESlateVisibility::HitTestInvisible);
    return true;
}

TArray<FText> RunItemPresentation::Cargo(const FGameplayViewState& View, const FRunPartyMember& Member)
{
    TArray<FText> Result;
    const auto& Effects = Member.TownGrowth.Effects;
    if (Effects.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Cargo.Egg")))) Result.Add(FText::FromString(TEXT("정체불명의 알 · 부화 대기")));
    if (Effects.HasTagExact(RunTownContracts::CrateTag()))
    {
        FText Title = FText::FromString(TEXT("봉인된 상자"));
        const auto* Resources = View.ResourceViews.FindByPredicate([&](const auto& Entry) { return Entry.CharacterId == Member.CharacterId; });
        if (Resources)
        {
            const auto* Crate = Resources->Encounters.FindByPredicate([](const auto& Entry) { return Entry.EncounterId == TEXT("Caravan_Open"); });
            if (Crate) Title = FText::Format(FText::FromString(TEXT("{0} · {1}")), Title, RunTownContracts::CrateLabel(Crate->CrateAge));
        }
        Result.Add(Title);
    }
    return Result;
}

void RunItemPresentation::SetInscriptionBrush(FSlateBrush& Brush, const FRunItemDefinition& Item)
{
    Brush = FSlateBrush();
    if (!Item.Inscription.IsValid()) return;
    const bool bFire = Item.Inscription == RunInscription::Fire();
    if (UProjectATextBlock::MakeStatusBrush(bFire ? TEXT("화상") : TEXT("냉각"), 18.f, Brush)) Brush.DrawAs = ESlateBrushDrawType::Image;
}

int32 RunItemPresentation::PaintInscription(const UImage* Icon, const FSlateBrush& Brush, FSlateWindowElementList& Elements, int32 Layer)
{
    if (!Icon || !Brush.GetResourceObject() || !Icon->IsVisible()) return Layer;
    const FGeometry& Bounds = Icon->GetCachedGeometry();
    const FVector2D Size = Bounds.GetLocalSize();
    const double Side = FMath::Min(22.0, FMath::Min(Size.X, Size.Y) * 0.48);
    if (Side <= 0.) return Layer;
    const auto Mark = Bounds.ToPaintGeometry(FVector2D(Side), FSlateLayoutTransform(FVector2D(Size.X - Side, 0)));
    FSlateDrawElement::MakeBox(Elements, Layer + 1, Mark, &Brush, ESlateDrawEffect::None, FLinearColor::White);
    return Layer + 1;
}

void RunItemPresentation::SetItemIcon(UImage* Image, const FRunItemDefinition& Item, const FRunWeaponRarityRule* Rarity)
{
    const FName IconId = RunEquipmentRules::IsStartingOutfit(Item) ? RunEquipmentRules::GetStartingOutfitIcon(Item.ItemId) : Item.ItemId;
    if (!TrySetIllustration(Image, IconId, Rarity)) UDemonicUITheme::Get().SetItemIcon(Image, Item.Tags);
}

// Labels follow the catalog slot order so every panel names a slot the same way.
// 라벨은 카탈로그 슬롯 순서를 따르며 모든 화면이 같은 슬롯 이름을 사용합니다.
FText RunItemPresentation::SlotName(FGameplayTag Slot)
{
    const TArray<FGameplayTag> Slots = URunEquipmentCatalog::GetSlotTags();
    const TArray<FText> Labels = {NSLOCTEXT("Equipment", "MainHand", "주 무기"), NSLOCTEXT("Equipment", "OffHand", "보조 무기"), NSLOCTEXT("Equipment", "Head", "투구"), NSLOCTEXT("Equipment", "Hands", "장갑"), NSLOCTEXT("Equipment", "Feet", "신발"), NSLOCTEXT("Equipment", "Body", "갑옷"), NSLOCTEXT("Equipment", "Accessory", "액세서리")};
    const int32 Index = Slots.IndexOfByKey(Slot);
    return Labels.IsValidIndex(Index) ? Labels[Index] : NSLOCTEXT("RunItem", "UnknownSlot", "기타 장비 슬롯");
}

const FRunWeaponRarityRule* RunItemPresentation::FindRarity(const FRunItemDefinition& Item, const TArray<FRunWeaponRarityRule>& Rarities)
{
    if (Item.GenerationVersion == 0) return nullptr;
    if (RunEquipmentRules::IsStartingOutfit(Item))
    {
        static const FRunWeaponRarityRule Gray = []
        {
            FRunWeaponRarityRule Rule;
            Rule.RarityTag = FGameplayTag::RequestGameplayTag(TEXT("Item.Rarity.Gray"));
            Rule.DisplayName = FText::FromString(TEXT("회색"));
            Rule.Color = FLinearColor(0.51f, 0.51f, 0.51f);
            return Rule;
        }();
        return &Gray;
    }
    return Rarities.FindByPredicate([&Item](const FRunWeaponRarityRule& Rule) { return Rule.RarityTag == Item.RarityTag; });
}

FText RunItemPresentation::RarityName(const FRunWeaponRarityRule& Rule)
{
    return ProjectALocalization::Content(TEXT("ItemRarity.") + Rule.RarityTag.ToString() + TEXT(".Name"), Rule.DisplayName);
}

FText RunItemPresentation::BaseName(const FRunItemDefinition& Item)
{
    // Different items can share a mesh while keeping distinct names in the run.
    // 외형이 같은 장비도 여정에 저장된 개별 아이템 이름을 유지합니다.
    FText Title = Item.DisplayName;
    if (Item.ItemId.IsNone() || Title.IsEmpty()) Title = ProjectALocalization::AssetName(Item.Asset, Title.IsEmpty() ? FText::FromString(Item.Asset.GetAssetName()) : Title);
    if (Item.IsFutureLoan())
    {
        const FText When = Item.FutureWinsNeeded ? FText::Format(FText::FromString(TEXT("남은 PvP {0}승")), FText::AsNumber(Item.FutureWinsNeeded)) : FText::FromString(TEXT("상환 기한"));
        Title = FText::Format(FText::FromString(TEXT("{0} [{1}]")), Title, When);
    }
    if (Item.LakeMetal.IsValid())
    {
        const bool bGold = Item.LakeMetal == FGameplayTag::RequestGameplayTag(TEXT("Item.Lake.Gold"));
        Title = FText::Format(FText::FromString(bGold ? TEXT("황금 {0}") : TEXT("은빛 {0}")), Title);
    }
    if (Item.Woven.IsValid()) Title = FText::Format(FText::FromString(TEXT("{0} [직조]")), Title);
    if (Item.Inscription.IsValid()) return FText::Format(FText::FromString(TEXT("{0} ({1})")), Title, RunInscription::Label(Item.Inscription));
    return Title;
}

FText RunItemPresentation::Name(const FRunItemDefinition& Item, const TArray<FRunWeaponRarityRule>& Rarities)
{
    const FText Name = BaseName(Item);
    const FRunWeaponRarityRule* Rarity = FindRarity(Item, Rarities);
    return Rarity ? FText::Format(NSLOCTEXT("RunItem", "RarityName", "[{0}] {1}"), RunItemPresentation::RarityName(*Rarity), Name) : Name;
}

FText RunItemPresentation::SkillName(const USkillDefinitionDataAsset* Skill)
{
    if (!Skill) return NSLOCTEXT("RunItem", "MissingSkill", "스킬 정보를 불러올 수 없습니다.");
    const FText Source = Skill->SkillName.IsEmpty() ? FText::FromName(Skill->SkillId) : Skill->SkillName;
    return ProjectALocalization::SkillName(FName(*Skill->GetPrimaryAssetId().ToString()), Source);
}

FText RunItemPresentation::SkillDescription(const USkillDefinitionDataAsset* Skill)
{
    if (!Skill) return FText::GetEmpty();
    const FText Description = ProjectALocalization::SkillDescription(FName(*Skill->GetPrimaryAssetId().ToString()), Skill->SkillDescription);
    const FText Coverage = Skill->GetTargetCoverageText();
    return Coverage.IsEmpty() ? Description : FText::Join(FText::AsCultureInvariant(TEXT("\n")), TArray<FText>{Coverage, Description});
}

FText RunItemPresentation::GrantedSkills(const FRunItemDefinition& Item, bool bIncludeStats)
{
    TArray<FText> Names;
    for (const RunWeaponActives::FPreview& Skill : RunWeaponActives::Preview(Item.Tags))
    {
        Names.Add(bIncludeStats ? FText::Format(FText::FromString(TEXT("{0} · {1}")), Skill.Name, Skill.Values) : Skill.Name);
    }
    if (!Names.IsEmpty()) return FText::Format(FText::FromString(TEXT("액티브 · {0}")), FText::Join(FText::FromString(TEXT(" / ")), Names));
    for (const FSoftObjectPath& Path : EquipmentCombatRules::GetIntrinsicSkills(Item.Tags))
    {
        if (Item.GrantedSkills.Contains(Path)) continue;
        const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Path.TryLoad());
        Names.Add(FText::Format(NSLOCTEXT("RunItem", "IntrinsicSkillName", "[기본] {0}"), SkillName(Skill)));
    }
    for (int32 Index = 0; Index < Item.GrantedSkills.Num(); ++Index)
    {
        const FSoftObjectPath& Path = Item.GrantedSkills[Index];
        const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Path.TryLoad());
        FText Name = SkillName(Skill);
        FCombatRoundSkill Profile;
        FText Error;
        const bool bWeaponDamage = Skill && Skill->ResolveRoundSkill(Profile, Error) && Profile.bUseEquippedWeaponDamage;
        if (Item.SkillBalanceVersion == 1 && Item.GrantedSkillBalances.IsValidIndex(Index))
        {
            const FRunSkillBalance& Balance = Item.GrantedSkillBalances[Index];
            const FText Grade = RunSkillBalance::RarityName(Balance.RarityTag);
            const FText Power = FText::AsNumber(bWeaponDamage ? Item.WeaponDamage : Balance.Power);
            Name = bIncludeStats ? FText::Format(NSLOCTEXT("RunItem", "BalancedSkillMP", "[{0}] {1} · 위력 {2} · MP {3}"),
                Grade, Name, Power, FText::AsNumber(Balance.MPCost))
                : FText::Format(NSLOCTEXT("RunItem", "DetailedSkillName", "[{0}] {1}"), Grade, Name);
        }
        Names.Add(Name);
    }
    return Names.IsEmpty() ? FText::GetEmpty() : FText::Format(NSLOCTEXT("RunItem", "GrantedSkills", "장착 스킬: {0}"), FText::Join(FText::FromString(TEXT(" · ")), Names));
}

FText RunItemPresentation::DesignStats(const FRunItemDefinition& Item)
{
    const auto Signed = [](float Value) { return FText::FromString(FString::Printf(TEXT("%+g"), Value)); };
    TArray<FText> Combat;
    // Design armor and accessories add their physical value to the wearer's hits; older entries only carry an unused default.
    // 기획 방어구·액세서리의 물리 수치는 착용자의 적중에 더해지며, 이전 항목은 쓰지 않는 기본값만 가집니다.
    const bool bPhysical = EquipmentCombatRules::IsDamageWeapon(Item.Tags) || Item.Tags.HasTag(RunItemCatalog::GetEquipmentTag());
    if (bPhysical && Item.WeaponDamage > 0.f) Combat.Add(FText::Format(NSLOCTEXT("RunItem", "PhysicalDamage", "일반 피해 {0}"), FText::AsNumber(Item.WeaponDamage)));
    if (Item.MagicDamage > 0.f) Combat.Add(FText::Format(NSLOCTEXT("RunItem", "MagicDamage", "마법 피해 {0}"), FText::AsNumber(Item.MagicDamage)));
    TArray<FCombatStatusEntry> Statuses;
    for (const FRunItemStatusPower& Power : Item.StatusPower)
    {
        FCombatStatusEntry& Entry = Statuses.AddDefaulted_GetRef();
        Entry.Status = Power.Status;
        Entry.Value = FMath::RoundToInt32(Power.Value);
    }
    if (!Statuses.IsEmpty()) Combat.Add(CombatStatusRules::Summary(Statuses));
    if (Item.Armor != 0.f) Combat.Add(FText::Format(NSLOCTEXT("RunItem", "Armor", "방어도 {0}"), FText::AsNumber(FMath::RoundToInt(Item.Armor))));
    if (Item.AmmoCapacity >= CombatRoundRules::MaximumAmmo) Combat.Add(FText::FromString(TEXT("탄약 제한 없음")));
    else if (Item.AmmoCapacity > 0) Combat.Add(FText::FromString(FString::Printf(TEXT("탄약 %d/%d발"), Item.AmmoCapacity - Item.AmmoSpent, Item.AmmoCapacity)));
    TArray<FText> Stats;
    const FRunItemStatBonus& Bonus = Item.Stats;
    if (Bonus.MaxHP != 0.f) Stats.Add(FText::Format(NSLOCTEXT("RunItem", "StatHP", "최대 HP {0}"), Signed(Bonus.MaxHP)));
    if (Bonus.MaxHPPercent != 0.f) Stats.Add(FText::Format(NSLOCTEXT("RunItem", "StatHPPercent", "최대 HP {0}%"), Signed(Bonus.MaxHPPercent)));
    if (Bonus.Strength != 0.f) Stats.Add(FText::Format(NSLOCTEXT("RunItem", "StatStrength", "힘 {0}"), Signed(Bonus.Strength)));
    if (Bonus.Agility != 0.f) Stats.Add(FText::Format(NSLOCTEXT("RunItem", "StatAgility", "민첩 {0}"), Signed(Bonus.Agility)));
    if (Bonus.Intelligence != 0.f) Stats.Add(FText::Format(NSLOCTEXT("RunItem", "StatIntelligence", "지능 {0}"), Signed(Bonus.Intelligence)));
    if (Bonus.MaxMP != 0) Stats.Add(FText::Format(NSLOCTEXT("RunItem", "StatMP", "최대 MP {0}"), Signed(static_cast<float>(Bonus.MaxMP))));
    TArray<FText> Lines;
    const FText Separator = FText::AsCultureInvariant(TEXT(" · "));
    if (!Combat.IsEmpty()) Lines.Add(FText::Join(Separator, Combat));
    if (!Stats.IsEmpty()) Lines.Add(FText::Join(Separator, Stats));
    return FText::Join(FText::AsCultureInvariant(TEXT("\n")), Lines);
}

FText RunItemPresentation::Description(const FRunItemDefinition& Item)
{
    TArray<FText> Lines = {EquipmentDetails(Item)};
    for (const FItemSkillDetails& Skill : SkillDetails(Item))
    {
        Lines.Add(FText::Format(FText::FromString(TEXT("\n액티브 · {0}")), Skill.Name));
        if (!Skill.Description.IsEmpty()) Lines.Add(Skill.Description);
        if (!Skill.Stats.IsEmpty()) Lines.Add(Skill.Stats);
    }
    return FText::Join(FText::FromString(TEXT("\n")), Lines);
}

FText RunItemPresentation::Tooltip(const FRunItemDefinition& Item, const TArray<FRunWeaponRarityRule>& Rarities)
{
    return FText::Join(FText::FromString(TEXT("\n")), TArray<FText>{Name(Item, Rarities), Description(Item)});
}

namespace
{
    // Build the profile-wide slot and ammo text; returns false with the error text when the profile or its slots cannot be resolved.
    // 프로필 공통 장착 위치·탄약 문구를 만들며 프로필이나 슬롯을 확인할 수 없으면 오류 문구와 함께 false를 반환합니다.
    bool BuildSlotText(const FRunItemDefinition& Item, const FRunEquipmentProfile*& OutProfile, FText& OutText)
    {
        OutProfile = URunEquipmentCatalog::Get().ResolveProfile(Item);
        if (!OutProfile)
        {
            OutText = NSLOCTEXT("RunItem", "UnsupportedEquipment", "현재 장착을 지원하지 않는 아이템입니다.");
            return false;
        }
        TArray<FGameplayTag> ResolvedSlots;
        for (FGameplayTag RequestedSlot : URunEquipmentCatalog::GetSlotTags())
        {
            const FGameplayTag Slot = URunEquipmentCatalog::ResolveSlot(*OutProfile, RequestedSlot);
            if (Slot.IsValid()) ResolvedSlots.AddUnique(Slot);
        }
        if (ResolvedSlots.IsEmpty())
        {
            OutText = NSLOCTEXT("RunItem", "MissingEquipmentSlot", "장착 위치를 확인할 수 없습니다.");
            return false;
        }
        TArray<FText> Labels;
        bool bTwoHanded = false;
        for (FGameplayTag Slot : ResolvedSlots)
        {
            Labels.Add(RunItemPresentation::SlotName(Slot));
            const FGameplayTagContainer Occupied = URunEquipmentCatalog::GetOccupiedSlots(*OutProfile, Slot);
            bTwoHanded |= Occupied.HasTagExact(URunEquipmentCatalog::GetWeaponSlot(0)) && Occupied.HasTagExact(URunEquipmentCatalog::GetWeaponSlot(1));
        }
        const FText Attachment = FText::Format(NSLOCTEXT("RunItem", "EquipmentDescription", "장착 위치: {0}{1}"), FText::Join(FText::FromString(TEXT(" · ")), Labels),
            bTwoHanded ? NSLOCTEXT("RunItem", "OccupiesBothHands", " · 양손 슬롯 사용") : FText::GetEmpty());
        OutText = Attachment;
        if (!bTwoHanded && Item.Tags.HasTag(EquipmentCombatRules::CommonBowTag))
        {
            OutText = FText::Format(FText::FromString(TEXT("{0}\n보조 무기는 화살통만 가능합니다.\n다른 보조 무기는 가방으로 옮깁니다.")), Attachment);
        }
        else if (OutProfile->AmmoCapacity > 0 && Item.AmmoCapacity == 0)
        {
            OutText = FText::Format(FText::FromString(TEXT("{0}\n탄약 {1}/{2}발 · 마을 도착 시 모두 보충")), Attachment, OutProfile->AmmoCapacity - Item.AmmoSpent, OutProfile->AmmoCapacity);
        }
        return true;
    }
}

FText RunItemPresentation::EquipmentSlotDescription(const FRunItemDefinition& Item)
{
    const FRunEquipmentProfile* Profile = nullptr;
    FText SlotText;
    BuildSlotText(Item, Profile, SlotText);
    return SlotText;
}

FText RunItemPresentation::EquipmentDescription(const FRunItemDefinition& Item)
{
    const FRunEquipmentProfile* Profile = nullptr;
    FText SlotText;
    if (!BuildSlotText(Item, Profile, SlotText) || Profile->AmmoCapacity > 0 || !Item.Tags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon")))) return SlotText;
    return FText::Format(NSLOCTEXT("RunItem", "WeaponDamageDescription", "{0}\n무기 피해량: {1}"), SlotText, FText::AsNumber(Item.WeaponDamage));
}

FText RunItemPresentation::EquipmentDetails(const FRunItemDefinition& Item)
{
    TArray<FText> Lines = {Item.ItemId.IsNone() ? EquipmentDescription(Item) : EquipmentSlotDescription(Item)};
    if (Item.Upgrade.IsValid())
    {
        if (Item.IsSealed()) Lines.Add(FText::FromString(TEXT("조개에 봉인 중 · 다음 일반 퀘스트 후 개방")));
        else if (Item.Upgrade == FGameplayTag::RequestGameplayTag(TEXT("Item.Upgrade.Engine"))) Lines.Add(FText::FromString(TEXT("과부하 · 첫 4회 행동 직접 피해 +30%, 5회째 고장")));
        else if (Item.Upgrade == FGameplayTag::RequestGameplayTag(TEXT("Item.Upgrade.Pearl.Shell"))) Lines.Add(FText::FromString(TEXT("조개 진주 · 힘 +4")));
        else Lines.Add(FText::FromString(TEXT("빛의 진주 · 지능 +4")));
    }
    if (Item.Inscription.IsValid()) Lines.Add(RunInscription::Effect(Item, Item.Inscription));
    if (Item.LakeMetal.IsValid())
    {
        const bool bGold = Item.LakeMetal == FGameplayTag::RequestGameplayTag(TEXT("Item.Lake.Gold"));
        Lines.Add(FText::FromString(bGold ? TEXT("황금 무기 · 판매가 +3G") : TEXT("은빛 무기 · 전투마다 이 무기로 가한 첫 직격 +10%")));
    }
    if (Item.Woven.IsValid())
    {
        if (const auto* Rule = RunTownEffects::Find(Item.Woven)) Lines.Add(FText::Format(FText::FromString(TEXT("{0} · {1}\n처분·양도 시 연결 해제")), Rule->Name, Rule->Blessing));
    }
    if (Item.IsFutureLoan()) Lines.Add(FText::FromString(TEXT("미래의 나 · 판매·양도·합성·교환 불가. 미상환 시 장비 소멸 및 최대 HP -30%")));
    if (Item.ItemId.IsNone()) return FText::Join(FText::FromString(TEXT("\n")), Lines);
    if (RunEquipmentRules::IsStartingOutfit(Item)) Lines.Add(FText::FromString(TEXT("시작 의상 · 능력치와 효과 없음 · 판매 불가")));
    if (Item.bSaleLocked) Lines.Add(FText::FromString(TEXT("체력으로 산 장비 · 판매 불가")));
    const FText Stats = DesignStats(Item);
    if (!Stats.IsEmpty()) Lines.Add(Stats);
    if (Item.AmmoCapacity > 0 && Item.AmmoCapacity < CombatRoundRules::MaximumAmmo) Lines.Add(FText::FromString(TEXT("활 스킬에 사용하며 마을에 도착하면 최대치까지 보충됩니다.")));

    // Use the actual saved rules and tags for effects. The catalog also contains unimplemented design notes.
    // 효과는 저장된 규칙과 태그를 따릅니다. 카탈로그 원문에는 아직 적용되지 않은 기획 내용도 있습니다.
    const FText AI = RunItemAiRules::Description(Item.AiRules);
    if (!AI.IsEmpty()) Lines.Add(FText::Format(FText::FromString(TEXT("전투 AI · {0}")), AI));
    for (const FGameplayTag& Tag : Item.Tags)
    {
        if (const RunItemPassives::FRule* Passive = RunItemPassives::Find(Tag))
        {
            const FText Effect = RunItemPassives::Description(*Passive);
            if (!Effect.IsEmpty()) Lines.Add(FText::Format(FText::FromString(TEXT("패시브 · {0}")), Effect));
        }
        for (const RunItemHitRules::FRule& Rule : RunItemHitRules::Find(Tag))
        {
            const FText Effect = RunItemHitRules::Description(Rule);
            if (!Effect.IsEmpty()) Lines.Add(FText::Format(FText::FromString(TEXT("적중 효과 · {0}")), Effect));
        }
        const FText Modifier = CombatSkillVariants::ModifierDescription(Tag);
        if (!Modifier.IsEmpty()) Lines.Add(FText::Format(FText::FromString(TEXT("스킬 변형 · {0}")), Modifier));
    }
    if (Lines.Num() == 1 && Item.Tags.HasTagExact(RunItemCatalog::GetDrawSuspendedTag())) Lines.Add(FText::FromString(TEXT("전투 효과 없음")));
    const bool bTown = Item.Tags.HasTag(RunItemCatalog::GetTownSpecialtyTag());
    const bool bMonster = Item.Tags.HasTag(RunItemCatalog::GetMonsterUniqueTag());
    if (bTown || bMonster)
    {
        const FRunItemDesignEntry* Design = RunItemCatalog::FindEntry(Item.ItemId);
        if (Design) Lines.Add(FText::FromString((bTown ? TEXT("특산품 원산지 · ") : TEXT("몬스터 유니크 · ")) + Design->Acquisition));
        if (bTown) Lines.Add(FText::FromString(TEXT("해당 등급이 열리면 원산지의 장비 상점에 등장합니다.")));
    }
    return FText::Join(FText::FromString(TEXT("\n")), Lines);
}

TArray<RunItemPresentation::FItemSkillDetails> RunItemPresentation::SkillDetails(const FRunItemDefinition& Item)
{
    TArray<FItemSkillDetails> Details;
    for (const RunWeaponActives::FPreview& Skill : RunWeaponActives::Preview(Item.Tags))
    {
        FItemSkillDetails& Detail = Details.AddDefaulted_GetRef();
        Detail.Name = Skill.Name;
        Detail.SkillAsset = Skill.Asset;
        Detail.Description = Skill.Condition;
        Detail.Stats = Skill.Values;
    }
    if (!Details.IsEmpty()) return Details;
    TArray<FItemSkillDetails> IntrinsicDetails;
    for (const FSoftObjectPath& Path : EquipmentCombatRules::GetIntrinsicSkills(Item.Tags))
    {
        if (Item.GrantedSkills.Contains(Path)) continue;
        const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Path.TryLoad());
        FItemSkillDetails& Detail = IntrinsicDetails.AddDefaulted_GetRef();
        Detail.SkillAsset = Path;
        Detail.Name = FText::Format(NSLOCTEXT("RunItem", "IntrinsicSkillName", "[기본] {0}"), SkillName(Skill));
        Detail.Description = SkillDescription(Skill);
        FCombatRoundSkill Profile;
        FText Error;
        if (Skill && Skill->ResolveRoundSkill(Profile, Error))
        {
            const float Power = Profile.bUseEquippedWeaponDamage ? Item.WeaponDamage : Profile.Power;
            Detail.Stats = RunItemPresentationInternal::Stats(Power, Profile.MPCost, Profile.WindupSeconds);
        }
    }
    if (Item.GenerationVersion == 0) return IntrinsicDetails;
    // Preserve every saved skill rather than assuming the current single-skill generation policy.
    // 현재의 스킬 한 개 생성 정책을 가정하지 않고 저장된 모든 스킬을 표시합니다.
    Details.Reserve(IntrinsicDetails.Num() + Item.GrantedSkills.Num());
    for (int32 Index = 0; Index < Item.GrantedSkills.Num(); ++Index)
    {
        FItemSkillDetails& Detail = Details.AddDefaulted_GetRef();
        Detail.SkillAsset = Item.GrantedSkills[Index];
        const USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Item.GrantedSkills[Index].TryLoad());
        Detail.Name = SkillName(Skill);
        FCombatRoundSkill Resolved;
        FText Error;
        const bool bResolved = Skill && Skill->ResolveRoundSkill(Resolved, Error);
        Detail.Description = bResolved ? RunItemPresentationInternal::EffectDescription(Resolved) : NSLOCTEXT("RunItem", "MissingSkillEffect", "스킬의 효과 정보를 확인할 수 없습니다.");
        if (Item.SkillBalanceVersion == 1)
        {
            // Frozen values remain authoritative even when an asset cannot be loaded; never substitute current asset tuning.
            // 에셋을 불러오지 못해도 저장된 수치가 기준이며 현재 에셋 수치로 대체하지 않습니다.
            const FRunSkillBalance* Balance = Item.GrantedSkillBalances.Num() == Item.GrantedSkills.Num() ? &Item.GrantedSkillBalances[Index] : nullptr;
            if (!Balance || !RunSkillBalance::IsValid(*Balance) || (bResolved && !RunSkillBalance::Apply(*Balance, Resolved, Error)))
            {
                Detail.Stats = NSLOCTEXT("RunItem", "MissingFrozenSkillStats", "저장된 스킬 등급·수치 정보를 확인할 수 없습니다.");
                continue;
            }
            Detail.Name = FText::Format(NSLOCTEXT("RunItem", "DetailedSkillName", "[{0}] {1}"), RunSkillBalance::RarityName(Balance->RarityTag), Detail.Name);
            Detail.Color = RunItemPresentationInternal::SkillColor(Balance->RarityTag);
            const float Power = bResolved && Resolved.bUseEquippedWeaponDamage ? Item.WeaponDamage : Balance->Power;
            Detail.Stats = RunItemPresentationInternal::Stats(Power, Balance->MPCost, Balance->WindupSeconds);
        }
        else if (Item.SkillBalanceVersion == 0 && Item.GrantedSkillBalances.IsEmpty() && bResolved)
        {
            const float Power = Resolved.bUseEquippedWeaponDamage ? Item.WeaponDamage : Resolved.Power;
            Detail.Stats = RunItemPresentationInternal::Stats(Power, Resolved.MPCost, Resolved.WindupSeconds);
        }
        else Detail.Stats = NSLOCTEXT("RunItem", "MissingSkillStats", "스킬 수치 정보를 확인할 수 없습니다.");
    }
    Details.Append(MoveTemp(IntrinsicDetails));
    return Details;
}
