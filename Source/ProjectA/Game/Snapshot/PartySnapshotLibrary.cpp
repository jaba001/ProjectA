#include "Game/Snapshot/PartySnapshotLibrary.h"
#include "Game/Snapshot/PartySnapshotSaveGame.h"
#include "Game/Run/RunContentMigration.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunRobots.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Parse.h"
#include "Unit/UnitDataRules.h"

namespace
{
    bool IsAsciiLetterOrDigit(TCHAR Character)
    {
        return (Character >= TEXT('A') && Character <= TEXT('Z')) || (Character >= TEXT('a') && Character <= TEXT('z')) || (Character >= TEXT('0') && Character <= TEXT('9'));
    }

    bool IsStableIdentifier(FName Identifier)
    {
        if (Identifier.IsNone())
        {
            return false;
        }

        const FString Value = Identifier.ToString();
        if (Value.Len() > 128)
        {
            return false;
        }

        for (const TCHAR Character : Value)
        {
            if (!IsAsciiLetterOrDigit(Character) && Character != TEXT('_') && Character != TEXT('-') && Character != TEXT('.'))
            {
                return false;
            }
        }
        return true;
    }

    bool IsReadableName(const FString& Name)
    {
        if (Name.Len() > 64 || Name.TrimStartAndEnd().IsEmpty())
        {
            return false;
        }

        for (const TCHAR Character : Name)
        {
            if (Character < 32 || Character == 127)
            {
                return false;
            }
        }
        return true;
    }

    bool HasUniqueIdentifiers(const TArray<FName>& Identifiers)
    {
        TSet<FName> Seen;
        for (const FName Identifier : Identifiers)
        {
            if (!IsStableIdentifier(Identifier) || Seen.Contains(Identifier))
            {
                return false;
            }
            Seen.Add(Identifier);
        }
        return true;
    }
}

bool UPartySnapshotLibrary::ValidateSnapshot(const FPartySnapshot& Snapshot, FText& OutError)
{
    OutError = FText::GetEmpty();
    if (Snapshot.SchemaVersion != 1)
    {
        OutError = FText::FromString(TEXT("지원하지 않는 상대 파티 저장 버전입니다. 버전 1이 필요합니다."));
        return false;
    }
    if (Snapshot.ContentVersion < 1 || !IsStableIdentifier(Snapshot.SnapshotId) || Snapshot.Members.Num() < 1 || Snapshot.Members.Num() > 4)
    {
        OutError = FText::FromString(TEXT("상대 파티의 식별자, 콘텐츠 버전 또는 인원수가 올바르지 않습니다."));
        return false;
    }

    if (!RunRobots::ValidateSnapshot(Snapshot))
    {
        OutError = FText::FromString(TEXT("상대 파티의 전투 로봇과 동력핵 정보가 올바르지 않습니다."));
        return false;
    }
    if (!Snapshot.OwnerName.IsEmpty() && !IsReadableName(Snapshot.OwnerName))
    {
        OutError = FText::FromString(TEXT("상대 유저 이름이 올바르지 않습니다."));
        return false;
    }

    TSet<FName> MemberIds;
    TSet<int32> FormationSlots;
    for (const FPartySnapshotMember& Member : Snapshot.Members)
    {
        if (!IsStableIdentifier(Member.MemberId) || !IsStableIdentifier(Member.ClassId) || !IsReadableName(Member.CharacterName) || MemberIds.Contains(Member.MemberId))
        {
            OutError = NSLOCTEXT("PartySnapshot", "Identity", "파티원의 식별자, 직업 또는 이름이 올바르지 않거나 중복됩니다.");
            return false;
        }
        if (Member.FormationSlot < 0 || Member.FormationSlot > 3 || FormationSlots.Contains(Member.FormationSlot))
        {
            OutError = NSLOCTEXT("PartySnapshot", "Formation", "파티 배치는 중복 없이 0~3번 슬롯을 사용해야 합니다.");
            return false;
        }

        if (Member.TacticAllySlot != INDEX_NONE
            && (Member.TacticAllySlot == Member.FormationSlot
                || !Snapshot.Members.ContainsByPredicate([&Member](const FPartySnapshotMember& Other) { return Other.FormationSlot == Member.TacticAllySlot; })))
        {
            OutError = FText::FromString(TEXT("상대 파티의 전술 대상이 다른 파티원을 가리키지 않습니다."));
            return false;
        }
        if (Member.TownZone < 0 || Member.TownBond < 0
            || Member.OpeningGold < 0 || !RunTownEffects::ValidateTags(Member.TownEffects))
        {
            OutError = FText::FromString(TEXT("파티원의 마을 효과 또는 전투 시작 골드가 올바르지 않습니다."));
            return false;
        }

        const FPartySnapshotStats& Stats = Member.Stats;
        if (!UnitDataRules::IsValidHealth(Stats.MaxHP, Stats.CurrentHP))
        {
            OutError = NSLOCTEXT("PartySnapshot", "Health", "파티원의 최대 HP 또는 현재 HP가 허용 범위를 벗어났습니다.");
            return false;
        }
        if (!UnitDataRules::IsValidSpeed(Stats.Speed))
        {
            OutError = NSLOCTEXT("PartySnapshot", "Speed", "파티원의 속도가 허용 범위를 벗어났습니다.");
            return false;
        }
        // Primary stats must satisfy the same range ConfigureProfession enforces so a bad snapshot is rejected before any unit spawns.
        // 유닛 생성 전에 잘못된 Snapshot을 거부하도록 주 능력치도 ConfigureProfession과 같은 범위를 만족해야 합니다.
        if (!UnitDataRules::IsValidAttribute(Stats.Strength) || !UnitDataRules::IsValidAttribute(Stats.Intelligence))
        {
            OutError = NSLOCTEXT("PartySnapshot", "PrimaryStats", "파티원의 힘 또는 지능이 허용 범위를 벗어났습니다.");
            return false;
        }
        if (!UnitDataRules::IsValidMP(Stats.MaxMP, 0) || !UnitDataRules::IsValidMP(Stats.MaxMP, Stats.CurrentMP))
        {
            OutError = NSLOCTEXT("PartySnapshot", "ActionStatsMP", "파티원의 MP가 허용 범위를 벗어났습니다.");
            return false;
        }
        if (!Member.SkillPriority.IsValid())
        {
            OutError = FText::FromString(TEXT("파티원의 스킬 우선순위가 올바르지 않습니다."));
            return false;
        }
        if (!UnitDataRules::IsValidSkillCount(Member.SkillIds.Num(), true) || !HasUniqueIdentifiers(Member.SkillIds))
        {
            OutError = NSLOCTEXT("PartySnapshot", "Skills", "파티원은 중복 없는 스킬 식별자를 한 개 이상 가져야 합니다.");
            return false;
        }
        if (Member.SkillIds.ContainsByPredicate([](FName SkillId) { return RunContentMigration::IsRemovedSkillId(SkillId); }))
        {
            OutError = FText::FromString(TEXT("삭제된 스킬은 상대 파티에 저장할 수 없습니다."));
            return false;
        }
        // A mirror can wear two copies of one dagger. Their slot tags must still be distinct.
        // 복제 상대는 같은 단검 두 자루를 들 수 있지만 착용 슬롯은 서로 달라야 합니다.
        const bool bMirror = Snapshot.Members[0].bPartyMirror;
        if (Member.bPartyMirror != bMirror
            || (Member.MirrorSourceSlot != INDEX_NONE && !bMirror)
            || !FMath::IsWithinInclusive(Member.GetMirrorSourceSlot(), 0, 3)
            || Member.EquipmentIds.Num() > 16
            || Member.EquipmentSlots.Num() != (bMirror ? Member.EquipmentIds.Num() : 0)
            || (!bMirror && !HasUniqueIdentifiers(Member.EquipmentIds))
            || (!Member.TacticsId.IsNone() && !IsStableIdentifier(Member.TacticsId)))
        {
            OutError = NSLOCTEXT("PartySnapshot", "EquipmentTactics", "파티원의 장비 또는 전술 식별자가 올바르지 않습니다.");
            return false;
        }
        TSet<FGameplayTag> Slots;
        for (int32 Index = 0; Index < Member.EquipmentSlots.Num(); ++Index)
        {
            const FGameplayTag Slot = Member.EquipmentSlots[Index];
            if (!Slot.IsValid()
                || Slots.Contains(Slot)
                || !IsStableIdentifier(Member.EquipmentIds[Index]))
            {
                OutError = FText::FromString(TEXT("복제 상대의 장비나 착용 슬롯이 올바르지 않습니다."));
                return false;
            }
            Slots.Add(Slot);
        }
        const auto InvalidId = [](FName Id) { return !Id.IsNone() && !IsStableIdentifier(Id); };
        const FCharacterAppearanceSelection& Style = Member.Appearance;
        if (Style.ItemIds.Num() > 16 || !HasUniqueIdentifiers(Style.ItemIds) || InvalidId(Style.BodyId)
            || InvalidId(Style.FaceId) || InvalidId(Style.HairId) || InvalidId(Style.SkinToneId) || InvalidId(Style.HairColorId)
            || InvalidId(Style.OutfitId) || InvalidId(Style.HelmetId) || InvalidId(Style.ClothesId))
        {
            OutError = NSLOCTEXT("PartySnapshot", "Appearance", "파티원의 몸체·의상 식별자가 올바르지 않거나 중복됩니다.");
            return false;
        }

        MemberIds.Add(Member.MemberId);
        FormationSlots.Add(Member.FormationSlot);
    }
    return true;
}

int32 UPartySnapshotLibrary::ResolveMaxMP(const FPartySnapshotStats& Stats)
{
    return Stats.MaxMP > 0 ? Stats.MaxMP : RunRecoveryRules::GetMaxMPValue(Stats.Intelligence);
}

int32 UPartySnapshotLibrary::ResolveCurrentMP(const FPartySnapshotStats& Stats)
{
    return Stats.MaxMP > 0 ? FMath::Clamp(Stats.CurrentMP, 0, Stats.MaxMP) : ResolveMaxMP(Stats);
}

FString UPartySnapshotLibrary::GetSaveSlotName(FName SlotId)
{
    if (SlotId.IsNone())
    {
        return FString();
    }

    const FString Value = SlotId.ToString();
    if (Value.Len() < 1 || Value.Len() > 64)
    {
        return FString();
    }
    for (const TCHAR Character : Value)
    {
        if (!IsAsciiLetterOrDigit(Character) && Character != TEXT('_'))
        {
            return FString();
        }
    }
    return TEXT("ProjectA_Opponent_") + Value;
}

bool UPartySnapshotLibrary::ParseOpponentSnapshotOverride(const TCHAR* CommandLine, FName& OutSlot)
{
    OutSlot = NAME_None;
    FString Value;
    if (!FParse::Value(CommandLine, TEXT("ProjectAOpponentSnapshot="), Value) && !FParse::Param(CommandLine, TEXT("ProjectAOpponentSnapshot")))
    {
        return false;
    }
    // Reject oversized values before creating an FName.
    // 너무 긴 값은 FName을 만들기 전에 거절합니다.
    OutSlot = Value.Len() <= 64 ? FName(*Value) : NAME_None;
    return true;
}

bool UPartySnapshotLibrary::SaveSnapshot(FName SlotId, const FPartySnapshot& Snapshot, FText& OutError)
{
    OutError = FText::GetEmpty();
    const FString SlotName = GetSaveSlotName(SlotId);
    if (SlotName.IsEmpty())
    {
        OutError = FText::FromString(TEXT("상대 파티 저장 슬롯 이름은 영문, 숫자, 밑줄로 1~64자까지 지정할 수 있습니다."));
        return false;
    }
    if (!ValidateSnapshot(Snapshot, OutError))
    {
        return false;
    }

    UPartySnapshotSaveGame* Save = Cast<UPartySnapshotSaveGame>(UGameplayStatics::CreateSaveGameObject(UPartySnapshotSaveGame::StaticClass()));
    if (Save)
    {
        Save->Snapshot = Snapshot;
        if (UGameplayStatics::SaveGameToSlot(Save, SlotName, 0))
        {
            return true;
        }
    }
    OutError = FText::FromString(TEXT("상대 파티를 저장하지 못했습니다."));
    return false;
}

bool UPartySnapshotLibrary::LoadSnapshot(FName SlotId, FPartySnapshot& OutSnapshot, FText& OutError)
{
    OutError = FText::GetEmpty();
    const FString SlotName = GetSaveSlotName(SlotId);
    if (SlotName.IsEmpty())
    {
        OutError = FText::FromString(TEXT("상대 파티 저장 슬롯 이름은 영문, 숫자, 밑줄로 1~64자까지 지정할 수 있습니다."));
        return false;
    }
    if (!UGameplayStatics::DoesSaveGameExist(SlotName, 0))
    {
        OutError = FText::FromString(TEXT("저장된 상대 파티가 없습니다."));
        return false;
    }

    const UPartySnapshotSaveGame* Save = Cast<UPartySnapshotSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, 0));
    if (!Save)
    {
        OutError = FText::FromString(TEXT("상대 파티를 불러오지 못했거나 저장 형식이 올바르지 않습니다."));
        return false;
    }
    // Remove retired identifiers from a candidate without rewriting the original opponent save.
    // 원본 상대 저장을 다시 쓰지 않고 후보 데이터에서 삭제된 식별자를 제거합니다.
    FPartySnapshot Candidate = Save->Snapshot;
    for (FPartySnapshotMember& Member : Candidate.Members)
    {
        RunContentMigration::RemoveDeletedSkillIds(Member.SkillIds);
    }
    if (!ValidateSnapshot(Candidate, OutError))
    {
        return false;
    }

    // Rejected data must not partially replace the currently selected opponent.
    // 거절된 데이터가 현재 선택한 상대 정보를 부분적으로 덮어쓰지 않도록 합니다.
    OutSnapshot = MoveTemp(Candidate);
    return true;
}
