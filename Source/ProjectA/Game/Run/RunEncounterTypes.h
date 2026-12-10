#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Game/Run/RunItemShopTypes.h"
#include "RunEncounterTypes.generated.h"

UENUM(BlueprintType)
enum class ERunEncounterType : uint8
{
    Shop
};

// Freeze presentation and identity as values instead of retaining an encounter actor or widget.
// 인카운터 액터나 위젯 대신 표시 정보와 식별자를 값으로 보관합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunEncounterOffer
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encounter")
    FName EncounterId;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encounter")
    FText DisplayName;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encounter")
    ERunEncounterType Type = ERunEncounterType::Shop;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encounter", meta = (Categories = "Encounter"))
    FGameplayTag EncounterTag;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame, Category = "Encounter|Items")
    FGameplayTagQuery ItemQuery;

    // Zero retains five-item stock; specialized new shops may show fewer available distinct assets.
    // 0은 기존 5개 진열을 유지하며 새 전문 상점은 가용한 서로 다른 에셋만 진열합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame, Category = "Encounter|Items")
    int32 ItemStockPolicyVersion = 0;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame, Category = "Encounter|Selection")
    FGameplayTag SelectionGroupTag;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame, Category = "Encounter|Selection")
    float GroupWeight = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame, Category = "Encounter|Selection")
    float VariantWeight = 0.0f;

    static FGameplayTag GetSkillShopTag();
    static FGameplayTag GetItemShopTag();
    static FGameplayTag GetBasicItemShopTag();
    static FGameplayTag GetRarityItemShopTag();
    static FGameplayTag GetTagItemShopTag();
    static FGameplayTag GetRecoveryTag();
    static FGameplayTag GetRevivalTag();
    static FGameplayTag GetConsumableShopTag();
    FGameplayTag GetResolvedTag() const;
    FText GetDisplayName() const;
    bool IsItemShop() const;
    bool IsSupportedShop() const;
    bool IsService() const;
    bool IsSupportedEncounter() const;
};

// Keep each town shop's stock while the party walks between buildings of one visit.
// 한 번의 마을 방문에서 건물 사이를 오가는 동안 상점별 진열을 보관합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunTownShopStock
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    FName EncounterId;

    // Each basic-shop category keeps its own stock and reroll.
    // 기본 상점의 분류마다 진열과 리롤을 따로 유지합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    FGameplayTag CategoryTag;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    TArray<FRunItemShopOffer> Offers;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    int32 RerollPrice = 1;
};

USTRUCT(BlueprintType)
struct PROJECTA_API FRunEncounterProgress
{
    GENERATED_BODY()

    // Schema three is one town visit per combat boundary; buildings may be entered repeatedly before departure.
    // 스키마 3은 전투 경계마다 마을 한 곳을 방문하며 출발 전까지 건물을 반복해서 이용할 수 있습니다.
    static constexpr int32 TownSchemaVersion = 3;

    // Zero preserves the two-combat route of saves created before encounter choices existed.
    // 0은 인카운터 선택 도입 전에 생성한 저장의 두 전투 경로를 유지합니다.
    UPROPERTY()
    int32 SchemaVersion = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Encounter")
    TArray<FRunEncounterOffer> Offers;

    UPROPERTY(BlueprintReadOnly, Category = "Encounter")
    FName SelectedEncounterId;

    UPROPERTY(BlueprintReadOnly, Category = "Encounter")
    bool bCompleted = false;

    // Bind the current shop visit to its completed combat boundary without changing older saves.
    // 이전 저장을 변경하지 않고 현재 상점 방문을 완료 전투 경계에 연결합니다.
    UPROPERTY(BlueprintReadOnly, Category = "Encounter")
    int32 AfterCompletedNodeCount = 1;

    UPROPERTY(BlueprintReadOnly, Category = "Encounter")
    int32 VisitIndex = 0;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    TArray<FRunTownShopStock> TownStocks;

    // The visited town, copied from the frozen definition so clients can present it without the Run table.
    // 방문 중인 마을이며 클라이언트가 Run 표 없이 표시하도록 고정 정의에서 복사합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    FName TownId;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    FText TownName;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    FGameplayTag TownTag;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    TArray<FGameplayTag> TownShopCategories;

    // The category tab open in the basic shop; none outside it.
    // 기본 상점에서 열린 분류 탭이며 그 밖에서는 비어 있습니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Town")
    FGameplayTag ActiveShopCategory;

    const FRunEncounterOffer* FindSelectedOffer() const;
    // Basic item shops in a town browse categories; other shops keep their encounter query.
    // 마을의 기본 아이템 상점은 분류를 둘러보며 다른 상점은 인카운터 조건을 유지합니다.
    bool UsesTownShopCategories(const FRunEncounterOffer& Offer) const;
    const FRunTownShopStock* FindTownStock(FName EncounterId, FGameplayTag CategoryTag) const;
    bool IsItemShop() const;
    bool IsTownVisit() const { return SchemaVersion == TownSchemaVersion; }
};
