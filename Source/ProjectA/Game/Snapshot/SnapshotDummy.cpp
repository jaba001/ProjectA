#include "Game/Snapshot/SnapshotDummy.h"

#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunLevelDesignTypes.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Game/Snapshot/PartySnapshotTypes.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Math/RandomStream.h"
#include "Profession/ArcherProfession.h"
#include "Profession/MageProfession.h"
#include "Profession/RogueProfession.h"
#include "Profession/WarriorProfession.h"

namespace
{
    struct FSnapshotDummyProfession
    {
        const TCHAR* ClassId;
        const TCHAR* DisplayName;
    };

    // Party slots fill in this order so a full opponent party covers every profession.
    // 상대 파티가 가득 차면 모든 직업이 나오도록 이 순서로 채웁니다.
    const FSnapshotDummyProfession DummyProfessions[] = {{TEXT("Warrior"), TEXT("상대 전사")}, {TEXT("Archer"), TEXT("상대 궁수")}, {TEXT("Mage"), TEXT("상대 마법사")}, {TEXT("Rogue"), TEXT("상대 도적")}};
    constexpr int32 DummyProfessionCount = UE_ARRAY_COUNT(DummyProfessions);

    const UProfessionBase* GetDummyProfessionStats(int32 Index)
    {
        switch (Index)
        {
        case 0: return GetDefault<UWarriorProfession>();
        case 1: return GetDefault<UArcherProfession>();
        case 2: return GetDefault<UMageProfession>();
        default: return GetDefault<URogueProfession>();
        }
    }

    // Levels past the table repeat its last authored step; a falling last step never makes them weaker than the final row.
    // 표를 넘는 레벨은 마지막 제작 증가폭을 반복하며, 마지막 증가폭이 음수여도 마지막 행보다 약해지지 않습니다.
    float GetLevelValue(TConstArrayView<FRunLevelRule> LevelRules, int32 Level, float FRunLevelRule::* Field)
    {
        const int32 Last = LevelRules.Num() - 1;
        if (Level - 1 <= Last) return LevelRules[Level - 1].*Field;
        const float Step = Last > 0 ? FMath::Max(0.0f, LevelRules[Last].*Field - LevelRules[Last - 1].*Field) : 0.0f;
        return LevelRules[Last].*Field + Step * static_cast<float>(Level - 1 - Last);
    }
}

const TArray<FRunItemDefinition>& FSnapshotDummyItems::Get()
{
    // A failed read is retried on the next use and meanwhile yields an opponent without equipment.
    // 읽기에 실패하면 다음 사용 때 다시 시도하며 그동안은 장비 없는 상대가 됩니다.
    if (!bLoaded)
    {
        FText Error;
        bLoaded = RunItemShopCatalog::Load(Catalog, Error);
    }
    return Catalog;
}

bool SnapshotDummy::Build(const FSnapshotDummyRequest& Request, TConstArrayView<FRunLevelRule> LevelRules, FSnapshotDummyItems& Items, FPartySnapshot& InOutSnapshot)
{
    const bool bValidStage = Request.ProgressStage >= 1 && Request.ProgressStage <= MaxProgressStage;
    const bool bValidParty = Request.PartySize >= 1 && Request.PartySize <= DummyProfessionCount;
    if (!(bValidStage && bValidParty) || LevelRules.IsEmpty()) return false;

    // The shift is bounded like the stage so the level cannot overflow.
    // 레벨이 넘치지 않도록 보정도 회차와 같은 범위로 제한합니다.
    const int32 Level = FMath::Max(1, Request.ProgressStage + FMath::Clamp(Request.LevelShift, -MaxProgressStage, MaxProgressStage));
    const float HP = GetLevelValue(LevelRules, Level, &FRunLevelRule::SnapshotHP);
    const float BonusSpeed = GetLevelValue(LevelRules, Level, &FRunLevelRule::SnapshotSpeed);
    const float Growth = static_cast<float>(Level);
    // Item grades spread over the authored table and stay at the top grade past it.
    // 아이템 등급은 제작한 표 전체에 나눠 배정하며 표를 넘으면 최고 등급을 유지합니다.
    const int32 ItemTier = FMath::Clamp((Level - 1) * 4 / LevelRules.Num(), 0, 3);

    FPartySnapshot Snapshot = InOutSnapshot;
    if (Snapshot.SnapshotId.IsNone()) Snapshot.SnapshotId = FName(*FString::Printf(TEXT("LocalDummy_Stage%02d_Level%02d"), Request.ProgressStage, Level));
    // One opponent per party member: profession stats plus one point per level, as the party grows by winning.
    // 파티원마다 상대 하나를 두며 파티가 승리로 성장하듯 직업 능력치에 레벨마다 1점을 더합니다.
    Snapshot.Members.SetNum(Request.PartySize);
    for (int32 Slot = 0; Slot < Snapshot.Members.Num(); ++Slot)
    {
        FPartySnapshotMember& Member = Snapshot.Members[Slot];
        const FSnapshotDummyProfession& Profession = DummyProfessions[Slot];
        const UProfessionBase* Stats = GetDummyProfessionStats(Slot);
        Member.MemberId = FName(*FString::Printf(TEXT("Opponent_%02d"), Slot + 1));
        Member.ClassId = Profession.ClassId;
        Member.CharacterName = FString::Printf(TEXT("%s %d"), Profession.DisplayName, Request.ProgressStage);
        Member.FormationSlot = Slot;
        if (Member.SkillIds.IsEmpty()) Member.SkillIds.Add(TEXT("DefaultAttack"));
        // Equipment is picked once and kept, so later item CSV edits cannot change a frozen opponent's IDs.
        // 장비는 한 번 고른 뒤 유지하므로 이후 아이템 CSV를 고쳐도 고정된 상대의 ID는 바뀌지 않습니다.
        if (Member.EquipmentIds.IsEmpty())
        {
            FRandomStream ItemRandom(Request.Seed ^ ((Request.ProgressStage - 1) * 7919 + Slot * 104729 + 1));
            SnapshotLoadout::PickItems(Member.ClassId, ItemTier, ItemRandom, Items.Get(), Member.EquipmentIds);
        }
        Member.Stats.MaxHP = Member.Stats.CurrentHP = HP;
        Member.Stats.Speed = Stats->Speed + BonusSpeed;
        Member.Stats.Strength = Stats->Strength + Growth;
        Member.Stats.Intelligence = Stats->Intelligence + Growth;
        Member.Stats.MaxMP = Member.Stats.CurrentMP = RunRecoveryRules::GetMaxMPValue(Member.Stats.Intelligence);
    }
    InOutSnapshot = MoveTemp(Snapshot);
    return true;
}
