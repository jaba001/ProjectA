#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunInnTable.h"

#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunPersonalScope.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "ProjectA.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"

namespace
{
    struct FInnTable
    {
        TMap<ETownService, RunTownServices::FInnService> Services;

        FInnTable()
        {
            FString Text;
            if (!ProjectACsv::LoadDataCatalog(TEXT("INN_SERVICES.csv"), Text))
            {
                UE_LOG(LogProjectA, Error, TEXT("여관 서비스 표를 읽을 수 없습니다."));
                return;
            }
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] = {TEXT("서비스 ID"), TEXT("이름"), TEXT("요금"), TEXT("HP 회복 비율"), TEXT("MP 회복 비율")};
            if (Rows.Num() < 2 || !ProjectACsv::HasExactHeader(Rows, Headers))
            {
                UE_LOG(LogProjectA, Error, TEXT("INN_SERVICES.csv의 열 이름과 순서 또는 데이터 행을 확인하세요."));
                return;
            }
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                RunTownServices::FInnService Inn;
                const int64 Id = Row.Num() == static_cast<int32>(UE_ARRAY_COUNT(Headers)) ? StaticEnum<ETownService>()->GetValueByNameString(Row[0]) : INDEX_NONE;
                const ETownService Service = static_cast<ETownService>(Id);
                const bool bPaid = Service == ETownService::Rest || Service == ETownService::Meditation || Service == ETownService::Treatment;
                if (Id == INDEX_NONE
                    || !bPaid
                    || Services.Contains(Service)
                    || !ProjectACsv::ParseUnsignedInt(Row[2], Inn.Price)
                    || !ProjectACsv::ParseUnsignedFloat(Row[3], Inn.HP)
                    || !ProjectACsv::ParseUnsignedFloat(Row[4], Inn.MP)
                    || Inn.Price < 1
                    || Inn.HP > 1.f
                    || Inn.MP > 1.f
                    || Inn.HP + Inn.MP <= 0.f)
                {
                    UE_LOG(LogProjectA, Error, TEXT("여관 서비스 %d행을 확인하세요."), Index + 1);
                    continue;
                }
                Inn.Name = Row[1];
                Services.Add(Service, MoveTemp(Inn));
            }
        }
    };

    bool GrantStarterKits(URunSaveGame& Save, FText& OutError)
    {
        FGameplayTagContainer Required;
        Required.AddTag(RunItemCatalog::GetCommonTag());
        Required.AddTag(RunItemCatalog::GetEquipmentTag());
        Required.AddTag(RunItemShopCatalog::ResolveRarityTag(TEXT("흰색")));
        const FGameplayTagQuery Query = FGameplayTagQuery::MakeQuery_MatchAllTags(Required);
        const FRunItemShopState& Shop = Save.ItemShopState;
        for (FRunPartyMember& Member : Save.Party)
        {
            if (!Member.bCreated) continue;
            OutError = FText::FromString(TEXT("파티원의 장비 정보를 확인할 수 없습니다."));
            if (Member.Equipment.Revision == MAX_int32 || !RunEquipmentRules::Validate(Member, OutError)) return false;

            // Independent streams preserve the same picks after a failed checkpoint write.
            // 저장 실패 후에도 같은 장비를 받도록 캐릭터마다 독립적인 난수열을 사용합니다.
            const uint32 Seed = HashCombine(GetTypeHash(Save.Identity.RunId), GetTypeHash(Member.CharacterId));
            FRandomStream Random(static_cast<int32>(Seed));
            TArray<int32> Picks;
            if (!RunItemRarityProbabilities::Select(Shop.Catalog, Shop.RarityProbabilities, Query, RunTownServices::StarterItemCount, true,
                Random, Picks, OutError, &Save.WeaponSkillRules, true)) return false;
            for (const int32 Pick : Picks)
            {
                FRunItemDefinition Reward;
                if (!RunWeaponSkillRules::Generate(Shop.Catalog[Pick], Save.WeaponSkillRules, Random, Reward, OutError)) return false;
                Member.Items.Add(MoveTemp(Reward));
            }
            ++Member.Equipment.Revision;
        }
        Save.TargetRun.bStarterKitClaimed = true;
        return true;
    }
}

bool RunTownServices::IsHotSpring(FGameplayTag TownTag)
{
    return TownTag == RunTownLayout::GetHotSpringTownTag();
}

bool RunTownServices::CanBathe(float CurrentHP, float MaxHP)
{
    // Do not allow a tenth bath on a rounding residue left by repeated fractional HP costs.
    // 소수점 체력 차감 오차로 체력이 미세하게 남아 재입욕을 한 번 더 하지 못하게 합니다.
    return MaxHP > 0.f
        && FMath::IsFinite(CurrentHP)
        && CurrentHP - BathDamage(MaxHP) > MaxHP * UE_SMALL_NUMBER * 32.f;
}

const RunTownServices::FInnService* RunTownServices::FindInn(ETownService Service)
{
    static const FInnTable Table;
    return Table.Services.Find(Service);
}

int32 RunTownServices::Price(ETownService Service)
{
    const FInnService* Inn = FindInn(Service);
    return Inn ? Inn->Price : 0;
}

RunTownServices::FRecovery RunTownServices::Recovery(ETownService Service, const FRunPartyMember& Member, float MaxHP, float MaxMP)
{
    const FInnService* Inn = FindInn(Service);
    if (!Inn) return {};
    const float MissingHP = RunTownEffects::CanRestoreHP(Member) ? FMath::Max(0.f, RunTownEffects::RecoveryLimit(Member, MaxHP) - Member.CurrentHP) : 0.f;
    const float MissingMP = FMath::Max(0.f, MaxMP - Member.CurrentMP);
    return {FMath::Min(MissingHP, MaxHP * Inn->HP), FMath::Min(MissingMP, MaxMP * Inn->MP)};
}

bool RunTownServices::TakeBath(URunSaveGame& Save, int32 Index, const FProfessionDefinition& Profession, const FRunTownServiceCommand& Command, FText& OutError)
{
    FRunTargetState& State = Save.TargetRun;
    FRunPartyMember& Member = Save.Party[Index];
    const int32 Count = State.BathCount(Member.CharacterId, Command.Visit);
    OutError = FText::FromString(TEXT("입욕 기록이 바뀌었습니다. 다시 확인해 주세요."));
    if (Count != Command.ExpectedBathCount || Count == MAX_int32) return false;
    if (Count == 0)
    {
        // A full guest still needs the first bath to unlock paid-in-health repeats.
        // 이미 회복된 손님도 첫 입욕을 거쳐야 체력을 쓰는 재입욕을 할 수 있습니다.
        if (RunTownEffects::CanRestoreHP(Member)) Member.CurrentHP = FMath::Max(Member.CurrentHP, RunTownEffects::RecoveryLimit(Member, Profession.MaxHP));
        Member.CurrentMP = Profession.MaxMP;
    }
    else
    {
        OutError = FText::FromString(TEXT("입욕 후 생존할 수 있는 HP가 필요합니다."));
        if (!CanBathe(Member.CurrentHP, Profession.MaxHP)) return false;
        Member.CurrentHP -= BathDamage(Profession.MaxHP);
    }
    State.InnVisit = Command.Visit;
    FRunHotSpringGuest& Guest = State.HotSpringGuests.FindOrAdd(Member.CharacterId);
    ++Guest.Count;
    if (Count > 0) ++Guest.FireStacks;
    RunChoiceLog::Add(Save, ERunChoiceKind::Service, Command.TownTag.GetTagName(), Member.CharacterId, Count == 0 ? TEXT("HotSpring.Restore") : TEXT("HotSpring.Fire"));
    OutError = FText::GetEmpty();
    return true;
}

bool RunTownServices::UseInn(FRunPartyMember& Guest, ETownService Service, const FProfessionDefinition& Profession, FText& OutError)
{
    OutError = FText::FromString(TEXT("여관을 이용할 수 없습니다."));
    const int32 Cost = Price(Service);
    if (Cost <= 0 || !FMath::IsFinite(Guest.CurrentMP) || Guest.CurrentMP < 0.f) return false;
    const FRecovery Amount = Recovery(Service, Guest, Profession.MaxHP, Profession.MaxMP);
    OutError = FText::FromString(TEXT("회복할 수 있는 생명력이나 마나가 없습니다."));
    if (!Amount.HasEffect()) return false;
    OutError = FText::FromString(TEXT("골드가 부족합니다."));
    if (Guest.Gold < Cost) return false;
    Guest.Gold -= Cost;
    if (Amount.HP > 0.f) Guest.CurrentHP = FMath::Min(Guest.CurrentHP + Amount.HP, Profession.MaxHP);
    if (Amount.MP > 0.f) Guest.CurrentMP = FMath::Min(Guest.CurrentMP + Amount.MP, static_cast<float>(Profession.MaxMP));
    OutError = FText::GetEmpty();
    return true;
}

bool RunTownServices::Validate(const URunSaveGame& Save, FText& OutError)
{
    if (!RunInnTable::Validate(Save, OutError)) return false;
    const FRunTargetState& State = Save.TargetRun;
    if (!State.bStarterKitClaimed
        && State.InnVisit == 0
        && State.HotSpringGuests.IsEmpty()) return true;
    OutError = FText::FromString(TEXT("저장한 마을 시설 이용 기록이 올바르지 않습니다."));
    if (!State.IsTownRun() || State.InnVisit < 0
        || State.InnVisit > VisitNumber(Save.CompletedNodes.Num())
        || (State.InnVisit == 0 && !State.HotSpringGuests.IsEmpty())
        || State.HotSpringGuests.Num() > Save.Party.Num()) return false;
    if (!State.HotSpringGuests.IsEmpty())
    {
        const int32 Completed = Save.CompletedNodes.Num();
        const FRunTownDefinition* Town = RunTownLayout::SelectTown(State, Completed);
        if (!Town || !IsHotSpring(Town->TownTag)
            || State.InnVisit != VisitNumber(Completed)) return false;
        for (const auto& [Id, Guest] : State.HotSpringGuests)
        {
            if (!Id.IsValid() || Guest.Count < 1
                || Guest.FireStacks < 0
                || Guest.FireStacks >= Guest.Count
                || !Save.Party.ContainsByPredicate([Id](const FRunPartyMember& Member) { return Member.bCreated && Member.CharacterId == Id; })) return false;
        }
    }
    OutError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::UseTownService(const FRunAccountId& AccountId, const FRunTownServiceCommand& Command, FText& OutError)
{
    const FPersonalScope Personal(*this, Command.CharacterId);
    const int32 Visit = RunTownServices::VisitNumber(CompletedNodes.Num());
    OutError = FText::FromString(TEXT("현재 마을에서만 이용할 수 있습니다."));
    if (!IsTargetRun() || Phase != ERunPhase::EncounterChoice
        || !EncounterProgress.IsTownVisit() || Command.Visit != Visit
        || Command.TownTag != EncounterProgress.TownTag
        || !RunTownLayout::MatchesVisit(TargetRun, CompletedNodes.Num(), EncounterProgress)) return false;
    if (!CanChangeEquipment(AccountId, Command.CharacterId, OutError)) return false;
    if (Command.Service == ETownService::StarterKit)
    {
        OutError = FText::FromString(TEXT("첫 마을의 촌장에게만 받을 수 있습니다."));
        if (Visit != 1 || Command.TownTag != RunTownLayout::GetBasicTownTag()) return false;
        OutError = FText::FromString(TEXT("초보자 지원 세트를 이미 받았습니다."));
        if (TargetRun.bStarterKitClaimed) return false;
        TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
        if (!GrantStarterKits(*Save, OutError)) return false;
        return CommitSaveCandidate(Save.Get(), OutError);
    }

    const bool bHotSpring = RunTownServices::IsHotSpring(Command.TownTag);
    OutError = FText::FromString(TEXT("이 마을에서 이용할 수 없는 서비스입니다."));
    if (Command.Service != ETownService::InnTable && (!bHotSpring || Command.Service != ETownService::HotSpring)) return false;
    const int32 Index = PartyMembers.IndexOfByPredicate([&Command](const FRunPartyMember& Member) { return Member.CharacterId == Command.CharacterId; });
    OutError = FText::FromString(TEXT("여관을 이용할 수 없습니다."));
    if (Index == INDEX_NONE) return false;
    if (Command.Service == ETownService::InnTable)
    {
        TStrongObjectPtr<URunSaveGame> Candidate(CreateSaveData());
        if (!RunInnTable::Apply(*Candidate, Index, Command.Selection, OutError)) return false;
        return CommitSaveCandidate(Candidate.Get(), OutError);
    }
    const FRunPartyMember& Guest = PartyMembers[Index];
    if (!FMath::IsFinite(Guest.CurrentMP) || Guest.CurrentMP < 0.f) return false;
    FProfessionDefinition Profession;
    if (!ResolveMemberProfession(Guest, Profession, OutError)) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    return RunTownServices::TakeBath(*Save, Index, Profession, Command, OutError) && CommitSaveCandidate(Save.Get(), OutError);
}
