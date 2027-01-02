#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Game/Run/RunSkillBalanceTypes.h"
#include "RunItemShopTypes.generated.h"

// Flat character bonuses granted while an item is equipped; zero keeps legacy items unchanged.
// 장착 중에 주는 고정 캐릭터 보너스이며 0이면 기존 아이템을 그대로 유지합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunItemStatBonus
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Stats")
    float MaxHP = 0.f;

    // Percent of the final maximum HP, applied after every flat bonus (-20 means -20%).
    // 모든 고정 보너스 뒤의 최대 HP에 적용하는 백분율입니다(-20은 -20%).
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Stats")
    float MaxHPPercent = 0.f;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Stats")
    float Strength = 0.f;

    // Agility is the combat Speed stat.
    // 민첩은 전투의 속도 능력치입니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Stats")
    float Agility = 0.f;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Stats")
    float Intelligence = 0.f;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Stats")
    int32 MaxMP = 0;

    bool IsZero() const { return MaxHP == 0.f && MaxHPPercent == 0.f && Strength == 0.f && Agility == 0.f && Intelligence == 0.f && MaxMP == 0; }
};

// Status amount an equipped item adds to its wearer's direct hits before the skill's multiplier.
// 장착 아이템이 착용자의 직접 적중에 더하는 상태 수치이며 스킬 배율을 곱하기 전 값입니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunItemStatusPower
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Combat")
    FGameplayTag Status;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Combat")
    float Value = 0.f;
};

// Keep catalog entries and purchases serializable without loading their source assets.
// 원본 에셋을 로드하지 않고 카탈로그와 구매 내역을 직렬화 가능한 값으로 보관합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunItemDefinition
{
    GENERATED_BODY()

    // Design catalog identifier; empty for items from the retired weapon and armor CSVs.
    // 기획 카탈로그 식별자이며 퇴역한 무기·방어구 CSV 아이템은 비어 있습니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item")
    FName ItemId;

    // Only monster uniques carry the target's frozen roster ID.
    // 몬스터 유니크에만 고정 편성의 사냥 목표 ID를 저장합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item")
    FName DropMonsterId;

    // Extra worn meshes for the same slot, such as a right bracer or shoulder pads.
    // 오른쪽 팔목 보호대나 어깨 보호대처럼 같은 슬롯에 함께 입는 추가 메시입니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item")
    TArray<FSoftObjectPath> ExtraVisualAssets;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Combat")
    float MagicDamage = 0.f;

    // Burn, poison, bleeding and shock amounts; every equipped item's amounts are summed before a skill scales them.
    // 화상·중독·출혈·감전 수치이며 장착한 모든 아이템의 수치를 합산한 뒤 스킬이 배율을 곱합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Combat")
    TArray<FRunItemStatusPower> StatusPower;

    // Armor against normal damage while equipped; negative values add damage.
    // 장착 중 일반 피해를 줄이는 방어도이며 음수면 피해가 늘어납니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Combat")
    float Armor = 0.f;

    // Zero uses the equipment profile's ammo capacity.
    // 0이면 장비 프로필의 탄약 수를 사용합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Combat")
    int32 AmmoCapacity = 0;

    // A fresh or refilled copy has no missing arrows, including copies from older saves.
    // 새로 얻거나 보충한 화살통과 이전 저장의 화살통은 소모량이 0입니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Combat")
    int32 AmmoSpent = 0;

    // A copy bought with HP can never be sold, whoever holds it later.
    // HP로 산 사본은 나중에 누가 가지고 있어도 판매할 수 없습니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Trade")
    bool bSaleLocked = false;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Stats")
    FRunItemStatBonus Stats;

    // Fixed helmet AI lines in authored order; an earlier target filter takes priority.
    // 작성 순서대로 보관하는 고정 투구 AI 줄이며 앞선 대상 조건이 우선합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Combat")
    TArray<FGameplayTag> AiRules;

    // Design items grant exactly these skills instead of drawing from the weapon skill pool.
    // 기획 아이템은 무기 스킬 풀에서 추첨하지 않고 이 스킬을 그대로 부여합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Generation")
    TArray<FSoftObjectPath> FixedSkills;

    UPROPERTY(BlueprintReadOnly, Category = "Shop")
    FSoftObjectPath Asset;

    UPROPERTY(BlueprintReadOnly, Category = "Shop")
    FText DisplayName;

    UPROPERTY(BlueprintReadOnly, Category = "Shop")
    FGameplayTagContainer Tags;

    UPROPERTY(BlueprintReadOnly, Category = "Shop")
    int32 Price = 1;

    // Items without an authored damage value, such as legacy saves and older weapon CSVs, use ten damage.
    // 피해량이 작성되지 않은 아이템(기존 저장, 이전 무기 CSV 등)은 피해량 10을 사용합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Combat")
    float WeaponDamage = 10.f;

    // Freeze authored rarity in the Run catalog; an absent tag preserves legacy random rarity selection.
    // 작성된 등급을 Run 카탈로그에 고정하며 태그가 없으면 기존 무작위 등급 선정을 유지합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Generation")
    FGameplayTag CatalogRarityTag;

    // Generated copies keep their original result; version zero preserves legacy catalog items.
    // 생성 사본은 최초 결과를 유지하며 버전 0은 기존 카탈로그 아이템을 보존합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Generation")
    int32 GenerationVersion = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Generation")
    FGuid ItemInstanceId;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item", meta = (Categories = "Item.Inscription"))
    FGameplayTag Inscription;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item", meta = (Categories = "Item.Upgrade"))
    FGameplayTag Upgrade;

    bool IsSealed() const { return Upgrade.IsValid() && Upgrade == FGameplayTag::RequestGameplayTag(TEXT("Item.Upgrade.Pearl.Sealed")); }

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item", meta = (Categories = "Item.Lake"))
    FGameplayTag LakeMetal;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item", meta = (Categories = "Town.Effect.Web"))
    FGameplayTag Woven;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item")
    int32 FutureWinsNeeded = INDEX_NONE;

    bool IsFutureLoan() const { return FutureWinsNeeded >= 0; }

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Generation")
    FGameplayTag RarityTag;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Generation")
    TArray<FSoftObjectPath> GrantedSkills;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Generation")
    int32 SkillBalanceVersion = 0;

    // Parallel to GrantedSkills for compact authoritative shop and inventory presentation.
    // 상점·인벤토리의 간결한 권위 표시를 위해 GrantedSkills와 같은 순서로 보관합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Item|Generation")
    TArray<FRunSkillBalance> GrantedSkillBalances;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunItemShopOffer
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Shop")
    FName OfferId;

    UPROPERTY(BlueprintReadOnly, Category = "Shop")
    FRunItemDefinition Item;

    UPROPERTY(BlueprintReadOnly, Category = "Shop")
    bool bSold = false;

    // Set only on the extra cards in a player's shop view, never on saved personal stock.
    // 개인 상점 화면에 덧붙인 주문 카드에만 표시하며 개인 진열에는 저장하지 않습니다.
    UPROPERTY(BlueprintReadOnly, Transient, Category = "Shop")
    bool bPartyOrder = false;

    UPROPERTY(Transient)
    int32 InnDiscount = 0;
};

USTRUCT()
struct PROJECTA_API FRunMirageStock
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGuid CharacterId;

    UPROPERTY(SaveGame)
    FName EncounterId;

    UPROPERTY(SaveGame)
    int32 Visit = 0;

    UPROPERTY(SaveGame)
    int32 Rerolls = 0;

    UPROPERTY(SaveGame)
    TArray<FRunItemShopOffer> Offers;

    // The reroll action expires with its stock, just like the three purchase actions.
    // 세 구매 요청처럼 리롤 요청도 해당 진열이 교체되는 즉시 만료됩니다.
    FName RerollId() const { return Offers.IsEmpty() ? NAME_None : FName(*(TEXT("Reroll_") + Offers[0].OfferId.ToString())); }
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunItemRarityProbability
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Rarity")
    FGameplayTag RarityTag;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Rarity")
    int32 ProbabilityBasisPoints = 0;
};

// Freeze shop selection independently of fixed item grades and generated weapon skill rules.
// 고정 아이템 등급·부여 스킬 규칙과 별개로 상점 추첨 정책을 저장합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunItemRarityProbabilityState
{
    GENERATED_BODY()

    // Missing policy metadata preserves the original uniform item selection in older Runs.
    // 정책 메타데이터가 없으면 기존 Run의 아이템 균등 추첨을 유지합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Rarity")
    int32 SchemaVersion = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Rarity")
    TArray<FRunItemRarityProbability> Entries;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunTownShopRarity
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Rarity")
    FGameplayTag VisitTag;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Rarity")
    FRunItemRarityProbabilityState Probabilities;
};

// Equipment a defeated monster species can leave behind; uniques stay empty until they exist in the catalog.
// 처치한 몬스터 종이 남길 수 있는 장비이며, 카탈로그에 없는 고유 장비는 비워 둡니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunMonsterDropRule
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Reward|Loot")
    FName MonsterId;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Reward|Loot")
    TArray<FName> CommonItemIds;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Reward|Loot")
    TArray<FName> UniqueItemIds;
};

// Chance of one extra unique per victory at a difficulty.
// 난이도별로 승리 한 번에 고유 장비 하나를 더 얻을 확률입니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunMonsterDropRate
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Reward|Loot")
    FGameplayTag DifficultyTag;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Reward|Loot")
    int32 UniqueBasisPoints = 0;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunItemShopState
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    bool bBreaksInnPromise = false;

    UPROPERTY()
    int32 SchemaVersion = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Shop")
    TArray<FRunItemDefinition> Catalog;

    // Frozen when the Run starts so later table edits never change a pending reward.
    // Run 시작 때 고정하므로 이후 표를 고쳐도 받을 보상이 바뀌지 않습니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Reward|Loot")
    TArray<FRunMonsterDropRule> DropRules;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Reward|Loot")
    TArray<FRunMonsterDropRate> DropRates;

    UPROPERTY(BlueprintReadOnly, Category = "Shop")
    TArray<FRunItemShopOffer> Offers;

    // A single party list survives personal stock changes. Selling any one entry closes the whole list.
    // 개인 진열이 바뀌어도 유지되는 파티 공통 목록이며 한 상품이 팔리면 주문을 마감합니다.
    UPROPERTY(SaveGame)
    TArray<FRunItemShopOffer> PartyOrders;

    UPROPERTY(SaveGame)
    TArray<FRunMirageStock> MirageStocks;

    UPROPERTY(BlueprintReadOnly, Category = "Shop")
    int32 Revision = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Shop")
    int32 RerollPrice = 1;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Rarity")
    FRunItemRarityProbabilityState RarityProbabilities;

    // Town shops freeze their own weights. Rewards and earlier runs keep the base table.
    // 마을 상점은 구간별 확률을 따로 고정하고 전투 보상과 이전 여정은 기본 표를 사용합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Rarity")
    TArray<FRunTownShopRarity> TownRarities;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Rarity")
    FGameplayTag ActiveVisitTag;

    // Version zero preserves the original five-slot shop; new Runs freeze the visited shop profile.
    // 버전 0은 기존 5칸 상점을 보존하며 새 Run은 방문한 상점의 상품 조건을 고정합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Selection")
    int32 SelectionVersion = 0;

    // Version zero preserves saved stock; newly generated stock requires an equipment profile.
    // 버전 0은 저장된 진열을 보존하며 새로 생성한 진열은 장착 프로필을 요구합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Selection")
    int32 EquipmentSelectionVersion = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Selection")
    FName ActiveEncounterId;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Selection")
    FGameplayTag ActiveTownTag;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Selection")
    FGameplayTagQuery ActiveItemQuery;

    // Basic shops require five products; specialized shops use up to five eligible products.
    // 기본 상점은 상품 5개를 요구하며 전문 상점은 적격 상품을 최대 5개 사용합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Shop|Selection")
    int32 ActiveStockPolicyVersion = 0;

    FGameplayTag GetSpecialtyTown() const { return ActiveVisitTag.IsValid() ? ActiveTownTag : FGameplayTag(); }
    static FName GetEncounterId() { return TEXT("Shop_02"); }
    static FName GetRerollOfferId() { return TEXT("ItemShopReroll"); }
};
