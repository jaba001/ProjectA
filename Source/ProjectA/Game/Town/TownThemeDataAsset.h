#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"
#include "TownThemeDataAsset.generated.h"

class USoundBase;
class UTexture2D;
class UWorld;

// Visual and audio identity of one town theme: the authored level shown for its TOWNS.csv tag plus its sounds.
// Shop slots and rules stay in TOWNS.csv; this asset only decides what the town looks and sounds like.
// TOWNS.csv 태그에 대응하는 마을 테마 하나의 시각·청각 구성이며 제작된 레벨과 소리를 지정합니다.
// 상점 슬롯과 규칙은 TOWNS.csv에 두고 이 에셋은 마을의 외형과 소리만 정합니다.
UCLASS(BlueprintType)
class PROJECTA_API UTownThemeDataAsset : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    virtual FPrimaryAssetId GetPrimaryAssetId() const override { return FPrimaryAssetId(TEXT("TownTheme"), GetFName()); }

    // Matches the "마을 태그" column of TOWNS.csv; one asset per tag.
    // TOWNS.csv의 "마을 태그" 열과 일치하며 태그마다 에셋 하나를 둡니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Town", meta = (Categories = "Town.Theme"))
    FGameplayTag TownTag;

    // Authored town level streamed in during the visit; it holds the buildings, cameras, lighting and decoration.
    // 방문 중 스트리밍하는 제작 마을 레벨이며 건물·카메라·조명·장식을 담습니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Town")
    TSoftObjectPtr<UWorld> Level;

    // Resolve only the destination artwork when travelling, even when several themes are already in memory.
    // 여러 테마가 메모리에 있어도 이동할 때는 도착지 그림만 불러옵니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Town")
    TSoftObjectPtr<UTexture2D> LoadingIllustration;

    // Optional portrait for the destination card. An empty slot uses the loading illustration.
    // 목적지 카드용 세로 그림입니다. 비워 두면 로딩 그림을 사용합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Town")
    TSoftObjectPtr<UTexture2D> ChoiceIllustration;

    // Horizontal center of the card crop on the loading illustration, from left (0) to right (1).
    // 로딩 그림을 카드에 표시할 때 중앙에 놓을 가로 위치입니다. 왼쪽 끝은 0, 오른쪽 끝은 1입니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Town", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float ChoiceFocusX = 0.5f;

    // The level brings its own sun, sky and fog, so the persistent world lighting is hidden while it is shown.
    // 레벨이 자체 태양·하늘·안개를 가지므로 표시 중에는 퍼시스턴트 월드 조명을 숨깁니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Town")
    bool bReplacesWorldLighting = true;

    // Baked combat level of the same town, authored around the arena origin and shown during battles after the visit.
    // 같은 마을의 전투 레벨이며 전장 원점 기준으로 구워 방문 뒤 전투 중에 표시합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat")
    TSoftObjectPtr<UWorld> CombatLevel;

    // Looping 2D ambience while the town is shown; empty plays nothing.
    // 마을 표시 중 반복 재생하는 2D 환경음이며 비우면 재생하지 않습니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
    TSoftObjectPtr<USoundBase> AmbientSound;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio", meta = (ClampMin = "0.0", ClampMax = "4.0"))
    float AmbientVolume = 1.f;

    // Looping 2D music while the town is shown; empty plays nothing.
    // 마을 표시 중 반복 재생하는 2D 음악이며 비우면 재생하지 않습니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
    TSoftObjectPtr<USoundBase> Music;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio", meta = (ClampMin = "0.0", ClampMax = "4.0"))
    float MusicVolume = 1.f;

    // Descriptive tags reserved for future specialties, goods weighting and events; no game rule reads them yet.
    // 향후 특산품·상품 가중치·고유 이벤트 연결을 위한 설명 태그이며 아직 어떤 게임 규칙도 읽지 않습니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Future", meta = (Categories = "Town"))
    FGameplayTagContainer ContentTags;
};

// A town's own encounter that a facility runs instead of the plaza table, such as the open-air bath.
// 노천탕처럼 광장 사건 표가 아니라 마을 시설에서 진행하는 고유 사건입니다.
USTRUCT()
struct PROJECTA_API FTownFacilityEncounter
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Towns", meta = (Categories = "Town.Theme"))
    FGameplayTag TownTag;

    UPROPERTY(EditAnywhere, Category = "Towns")
    FName EncounterId;
};

// Registry of town themes; adding a town is a CSV row, a theme asset and its level, never a code branch.
// 마을 테마 목록이며 마을 추가는 CSV 행·테마 에셋·레벨로 하고 코드 분기를 추가하지 않습니다.
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "ProjectA Towns"))
class PROJECTA_API UProjectATownSettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    virtual FName GetCategoryName() const override { return TEXT("Game"); }

    UPROPERTY(Config, EditAnywhere, Category = "Towns", meta = (AllowedClasses = "/Script/ProjectA.TownThemeDataAsset"))
    TArray<TSoftObjectPtr<UTownThemeDataAsset>> Themes;

    // Persistent-level actors carrying this tag (sun, sky, fog for the arena) are hidden while a town level lights the scene.
    // 이 태그를 가진 퍼시스턴트 레벨 액터(전장용 태양·하늘·안개)는 마을 레벨이 장면을 비추는 동안 숨깁니다.
    UPROPERTY(Config, EditAnywhere, Category = "Towns")
    FName WorldLightingTag = TEXT("WorldLighting");

    // Persistent-level actors carrying this tag (the plain combat floor) are hidden while a town combat level is visible.
    // 이 태그를 가진 퍼시스턴트 레벨 액터(기본 전투 바닥)는 마을 전투 레벨이 보이는 동안 숨깁니다.
    UPROPERTY(Config, EditAnywhere, Category = "Towns")
    FName CombatFloorTag = TEXT("CombatFloor");

    // Town levels are authored around their own origin and streamed in at this offset, far from the arena.
    // 마을 레벨은 자체 원점 기준으로 제작하며 전장에서 먼 이 위치로 스트리밍합니다.
    UPROPERTY(Config, EditAnywhere, Category = "Towns")
    FVector TownLevelOffset = FVector(0.0, 40000.0, 0.0);

    // Seconds a party may stay in one town, shared by the visits before and after its quest.
    // 한 마을에 머물 수 있는 시간(초)이며 퀘스트 전후의 체류를 합산합니다.
    UPROPERTY(Config, EditAnywhere, Category = "Towns", meta = (ClampMin = "1.0", Units = "s"))
    float StaySeconds = 300.f;

    // Seconds added to the same stay when the party returns from a won quest.
    // 퀘스트에서 이기고 같은 마을로 돌아올 때 남은 체류 시간에 더하는 시간(초)입니다.
    UPROPERTY(Config, EditAnywhere, Category = "Towns", meta = (ClampMin = "0.0", Units = "s"))
    float QuestVictorySeconds = 15.f;

    // Distinct fixed encounters every active town should offer; the town check warns below this.
    // 활성 마을마다 갖춰야 하는 서로 다른 고정 사건 수이며 마을 검사가 이보다 적으면 경고합니다.
    UPROPERTY(Config, EditAnywhere, Category = "Towns", meta = (ClampMin = "0"))
    int32 MinimumFixedEncounters = 3;

    // Counted together with the fixed rows of TOWN_ENCOUNTERS.csv.
    // TOWN_ENCOUNTERS.csv의 고정 사건과 함께 셉니다.
    UPROPERTY(Config, EditAnywhere, Category = "Towns")
    TArray<FTownFacilityEncounter> FacilityEncounters;
};
