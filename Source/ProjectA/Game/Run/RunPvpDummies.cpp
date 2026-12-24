#include "Game/Run/RunPvpDummies.h"

#include "DataAsset/OpponentSnapshotCatalogDataAsset.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Game/Rating/PlayerRatingRules.h"
#include "Game/Run/TargetRunTypes.h"
#include "Types/ProjectACsv.h"

namespace
{
    constexpr const TCHAR* DummyFile = TEXT("PVP_DUMMIES.csv");
    constexpr const TCHAR* DummyHeaders[] =
    {
        TEXT("더미 ID"), TEXT("유저 이름"), TEXT("회차"), TEXT("평점 차이"), TEXT("PvE 승리"), TEXT("슬롯"), TEXT("캐릭터 이름"), TEXT("직업 ID"), TEXT("현재 HP(%)"),
        TEXT("장비 ID"), TEXT("체형"), TEXT("얼굴"), TEXT("머리 모양"), TEXT("피부색"), TEXT("머리색"), TEXT("투구"), TEXT("복장")
    };

    FName ToId(const TCHAR* Cell)
    {
        return *Cell ? FName(Cell) : NAME_None;
    }
}

bool RunPvpDummies::BuildCandidates(const FRunTargetState& State, int32 Stage, const UPartyDefinitionDataAsset& PartyCatalog, TArray<FPartySnapshotCandidate>& OutCandidates, FText& OutError)
{
    OutCandidates.Reset();
    OutError = FText::FromString(TEXT("PVP_DUMMIES.csv 또는 상대 카탈로그를 읽을 수 없습니다."));
    const UOpponentSnapshotCatalogDataAsset* Catalog = Cast<UOpponentSnapshotCatalogDataAsset>(State.OpponentCatalog.TryLoad());
    FString Text;
    if (!Catalog || !ProjectACsv::LoadDataCatalog(DummyFile, Text)) return false;
    const FCsvParser Parser(MoveTemp(Text));
    const FCsvParser::FRows& Rows = Parser.GetRows();
    if (!ProjectACsv::HasExactHeader(Rows, DummyHeaders)) return false;

    const int32 InitialRating = GetDefault<UProjectAPlayerRatingSettings>()->Rules.InitialRating;
    TArray<FPartySnapshotCandidate> Candidates;
    for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
    {
        const TArray<const TCHAR*>& Row = Rows[RowIndex];
        OutError = FText::FromString(FString::Printf(TEXT("PVP_DUMMIES.csv의 %d행이 올바르지 않습니다."), RowIndex + 1));
        if (Row.Num() != UE_ARRAY_COUNT(DummyHeaders)) return false;
        int32 RowStage = 0;
        int32 Wins = 0;
        int32 Slot = 0;
        int32 HealthPercent = 0;
        float RatingOffset = 0.f;
        const bool bParsed = ProjectACsv::ParseUnsignedInt(Row[2], RowStage)
            && ProjectACsv::ParseDecimalFloat(Row[3], RatingOffset)
            && ProjectACsv::ParseUnsignedInt(Row[4], Wins)
            && ProjectACsv::ParseUnsignedInt(Row[5], Slot)
            && ProjectACsv::ParseUnsignedInt(Row[8], HealthPercent);
        if (!bParsed
            || RowStage < 1
            || Wins > RowStage
            || !FMath::IsWithinInclusive(Slot, 0, 3)
            || !FMath::IsWithinInclusive(HealthPercent, 1, 100)) return false;
        if (RowStage != Stage) continue;

        // The four rows of one player are consecutive.
        // 한 유저의 네 행은 연속합니다.
        const FName DummyId = ToId(Row[0]);
        if (Candidates.IsEmpty() || Candidates.Last().Snapshot.SnapshotId != DummyId)
        {
            FPartySnapshotCandidate& Added = Candidates.AddDefaulted_GetRef();
            Added.ProgressStage = Stage;
            Added.Rating = FMath::Max(InitialRating, State.PvpMatch.Rating + FMath::RoundToInt(RatingOffset));
            Added.Snapshot.SnapshotId = DummyId;
            Added.Snapshot.ContentVersion = Catalog->ContentVersion;
            Added.Snapshot.OwnerName = Row[1];
        }

        FPartySnapshotMember& Member = Candidates.Last().Snapshot.Members.AddDefaulted_GetRef();
        Member.MemberId = FName(*FString::Printf(TEXT("%s_%d"), Row[0], Slot));
        Member.ClassId = ToId(Row[7]);
        Member.CharacterName = Row[6];
        Member.FormationSlot = Slot;
        // Weapon skills replace the unarmed attack once the equipment is worn.
        // 장비를 착용하면 무기 스킬이 맨손 공격을 대체합니다.
        Member.SkillIds.Add(TEXT("DefaultAttack"));
        TArray<FString> Equipment;
        FString(Row[9]).ParseIntoArray(Equipment, TEXT("|"));
        for (const FString& ItemId : Equipment) Member.EquipmentIds.Add(FName(*ItemId));
        Member.Appearance.BodyId = ToId(Row[10]);
        Member.Appearance.FaceId = ToId(Row[11]);
        Member.Appearance.HairId = ToId(Row[12]);
        Member.Appearance.SkinToneId = ToId(Row[13]);
        Member.Appearance.HairColorId = ToId(Row[14]);
        Member.Appearance.HelmetId = ToId(Row[15]);
        Member.Appearance.ClothesId = ToId(Row[16]);

        // Dummies grow by the same frozen PvE table as the player; the loadout adds equipment bonuses later.
        // 더미도 플레이어와 같은 PvE 성장 표를 따르며 장비 보너스는 이후 장비 해석에서 더합니다.
        FProfessionDefinition Profession;
        if (!PartyCatalog.ResolveProfession(Member.ClassId, Profession, OutError)) return false;
        for (int32 Win = 0; Win < Wins && State.Groups.IsValidIndex(Win); ++Win)
        {
            Profession.MaxHP += State.Groups[Win].MaxHPGrowth;
            Profession.Speed += State.Groups[Win].SpeedGrowth;
        }
        Member.Stats.MaxHP = Profession.MaxHP;
        Member.Stats.CurrentHP = Profession.MaxHP * HealthPercent / 100.f;
        Member.Stats.Speed = Profession.Speed;
        Member.Stats.Strength = Profession.Strength;
        Member.Stats.Intelligence = Profession.Intelligence;
    }
    OutCandidates = MoveTemp(Candidates);
    OutError = FText::GetEmpty();
    return true;
}