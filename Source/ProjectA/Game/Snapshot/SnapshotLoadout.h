#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunTypes.h"
#include "Game/Snapshot/PartySnapshotTypes.h"

class USkillDefinitionDataAsset;

// A snapshot opponent wears catalog items by ID the same way a party member does.
// 스냅샷 상대는 파티원과 같은 방식으로 아이템 ID에 해당하는 카탈로그 아이템을 착용합니다.
struct PROJECTA_API FSnapshotResolvedBuild
{
    FPartySnapshotStats Stats;
    TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
    TArray<FRunEquipmentVisual> Visuals;
    bool bHasLoadout = false;
};

// Reads the item design catalog at most once for a batch of opponent builds, and only when a member wears equipment.
// 여러 상대 빌드를 해석하는 동안 아이템 기획 카탈로그를 한 번만 읽으며, 장비를 착용한 멤버가 있을 때만 읽습니다.
struct PROJECTA_API FSnapshotItemCatalog
{
    explicit FSnapshotItemCatalog(TConstArrayView<FRunPartyMember> InParty = {}) : MirrorParty(InParty) {}

#if WITH_EDITOR
    static TConstArrayView<FRunPartyMember> SimulationParty;
#endif
    TConstArrayView<FRunPartyMember> GetMirrorParty() const;
    int32 ResolveMirrorAllySlot(const FPartySnapshot& Snapshot, const FPartySnapshotMember& Member) const;
    const TArray<FRunItemDefinition>* Get(FText& OutError);
    bool ResolveMirror(const FPartySnapshotMember& Member, FSnapshotResolvedBuild& OutBuild, FText& OutError, bool bLoadMeshes) const;

private:
    TConstArrayView<FRunPartyMember> MirrorParty;
    TArray<FRunItemDefinition> Items;
    FText Error;
    bool bLoaded = false;
    bool bValid = false;
};

namespace SnapshotLoadout
{
    // Builds a temporary party member wearing the IDs that still exist; removed items are skipped.
    // 남아 있는 ID만 착용한 임시 파티원을 만들며 삭제된 아이템은 건너뜁니다.
    PROJECTA_API void BuildMember(const FPartySnapshotMember& Member, const TArray<FSoftObjectPath>& InnateSkills, const TArray<FRunItemDefinition>& Catalog, FRunPartyMember& OutMember);
    // Resolves stats, skills and visuals; innate skills are the catalog-resolved SkillIds.
    // Callers resolving several members pass one shared catalog so the CSV is not read and parsed per member.
    // 능력치·스킬·외형을 해석하며 기본 스킬은 카탈로그에서 해석한 SkillIds입니다.
    // 여러 멤버를 해석하는 호출자는 공유 카탈로그 하나를 넘겨 멤버마다 CSV를 읽고 파싱하지 않게 합니다.
    // bLoadMeshes false resolves the same build without loading equipment meshes; validation and preloading use it.
    // bLoadMeshes가 false이면 장비 메시를 로드하지 않고 같은 빌드를 해석하며 검증과 사전 로드가 사용합니다.
    PROJECTA_API bool Resolve(const FPartySnapshotMember& Member, const TArray<TObjectPtr<USkillDefinitionDataAsset>>& InnateSkills, FSnapshotResolvedBuild& OutBuild, FText& OutError, FSnapshotItemCatalog* SharedCatalog = nullptr, bool bLoadMeshes = true);
}
