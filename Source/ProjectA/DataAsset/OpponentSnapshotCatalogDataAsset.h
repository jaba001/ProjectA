#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Game/Snapshot/PartySnapshotTypes.h"
#include "OpponentSnapshotCatalogDataAsset.generated.h"

class AEnemyUnit;
class USkillDefinitionDataAsset;
struct FSnapshotItemCatalog;
struct FSnapshotResolvedBuild;

// Resolve external identifiers through trusted content, never through serialized actor paths.
// 외부 식별자는 직렬화한 액터 경로 대신 신뢰된 콘텐츠 목록에서 해석합니다.
UCLASS(BlueprintType)
class PROJECTA_API UOpponentSnapshotCatalogDataAsset : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Snapshot")
    int32 ContentVersion = 1;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Snapshot")
    TMap<FName, TSubclassOf<AEnemyUnit>> EnemyClasses;

    // Preserve declared older checkpoint actors only when no cosmetic selection was saved; new encounters use EnemyClasses.
    // 저장한 의상 선택이 없을 때만 명시한 이전 체크포인트 액터를 허용하며 새 전투는 EnemyClasses를 사용합니다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Snapshot")
    TMap<FName, TSubclassOf<AEnemyUnit>> LegacyEnemyClasses;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Snapshot")
    TMap<FName, TObjectPtr<USkillDefinitionDataAsset>> Skills;

    // Callers checking several snapshots pass one item catalog; without it each snapshot reads the catalog once.
    // 여러 Snapshot을 검사하는 호출자는 아이템 카탈로그 하나를 넘기며, 넘기지 않으면 Snapshot마다 한 번 읽습니다.
    bool ValidateForEncounter(const FPartySnapshot& Snapshot, int32 FormationSlotCount, FText& OutError, FSnapshotItemCatalog* ItemCatalog = nullptr) const;
    bool ResolveSkills(const FPartySnapshotMember& Member, TArray<TObjectPtr<USkillDefinitionDataAsset>>& OutSkills, FText& OutError) const;
    // Skills, stats and equipment visuals after wearing the member's EquipmentIds.
    // 멤버의 EquipmentIds를 착용한 뒤의 스킬·능력치·장비 외형입니다.
    // Only spawning needs the equipment meshes loaded; validation and preloading pass bLoadMeshes false.
    // 장비 메시 로드는 생성할 때만 필요하며 검증과 사전 로드는 bLoadMeshes를 false로 넘깁니다.
    bool ResolveBuild(const FPartySnapshotMember& Member, FSnapshotResolvedBuild& OutBuild, FText& OutError, FSnapshotItemCatalog* ItemCatalog = nullptr, bool bLoadMeshes = true) const;
    bool MatchesSavedUnitClass(const FPartySnapshotMember& Member, const FSoftObjectPath& SavedClass) const;
};
