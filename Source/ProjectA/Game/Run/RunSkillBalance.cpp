#include "Game/Run/RunSkillBalance.h"

#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatStatusRules.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "DataAsset/RunWeaponSkillRulesDataAsset.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunWeaponSkillTypes.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NativeGameplayTags.h"
#include "ProjectA.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"
#include "Types/ProjectATextValidation.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_SkillRarityWhite, "Selection.WeaponSkill.Rarity.White");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_SkillRarityGreen, "Selection.WeaponSkill.Rarity.Green");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_SkillRarityBlue, "Selection.WeaponSkill.Rarity.Blue");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_SkillRarityPurple, "Selection.WeaponSkill.Rarity.Purple");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_SkillRarityOrange, "Selection.WeaponSkill.Rarity.Orange");

namespace RunSkillBalanceInternal
{
    const TArray<FGameplayTag>& Rarities()
    {
        static const TArray<FGameplayTag> Tags = {TAG_SkillRarityWhite, TAG_SkillRarityGreen, TAG_SkillRarityBlue, TAG_SkillRarityPurple, TAG_SkillRarityOrange};
        return Tags;
    }

    bool Number(const TCHAR* Text, float& OutValue)
    {
        return ProjectACsv::ParseDecimalFloat(Text, OutValue) && FMath::IsWithinInclusive(OutValue, 0.f, 10000.f);
    }

    bool Integer(const TCHAR* Text, int32& OutValue)
    {
        float Value = 0.f;
        if (!Number(Text, Value) || Value != FMath::FloorToFloat(Value)) return false;
        OutValue = static_cast<int32>(Value);
        return true;
    }

    // SKILL_COOLDOWNS is parsed once per file version, so a battle that resolves many skills reads it once and an edited file still applies to the next battle.
    // SKILL_COOLDOWNS는 파일 버전마다 한 번만 해석해 스킬이 많은 전투도 한 번만 읽고, 수정한 파일은 다음 전투에 그대로 반영합니다.
    struct FCooldownTable
    {
        FDateTime TimeStamp;
        bool bLoaded = false;
        bool bMissing = false;
        bool bValidHeader = false;
        // An unset value marks a row whose seconds are out of range, reported only when that skill is resolved.
        // 값이 비어 있으면 초가 범위를 벗어난 행이며 해당 스킬을 해석할 때만 오류로 보고합니다.
        TMap<FString, TOptional<float>> Seconds;
    };

    const FCooldownTable& CurrentCooldowns()
    {
        static FCooldownTable Table;
        const FDateTime TimeStamp = ProjectACsv::GetDataCatalogTimeStamp(TEXT("SKILL_COOLDOWNS.csv"));
        if (Table.bLoaded && Table.TimeStamp == TimeStamp) return Table;
        Table = FCooldownTable();
        Table.bLoaded = true;
        Table.TimeStamp = TimeStamp;
        FString CooldownCsv;
        if (!ProjectACsv::LoadDataCatalog(TEXT("SKILL_COOLDOWNS.csv"), CooldownCsv))
        {
            Table.bMissing = true;
            return Table;
        }
        const FCsvParser Parser(MoveTemp(CooldownCsv));
        const FCsvParser::FRows& Rows = Parser.GetRows();
        Table.bValidHeader = !Rows.IsEmpty() && Rows[0].Num() >= 3 && FCString::Strcmp(Rows[0][0], TEXT("스킬 ID")) == 0 && FCString::Strcmp(Rows[0][2], TEXT("쿨타임(초)")) == 0;
        if (!Table.bValidHeader) return Table;
        for (int32 Index = 1; Index < Rows.Num(); ++Index)
        {
            // The first row of a skill ID wins.
            // 같은 스킬 ID는 첫 행을 사용합니다.
            if (Rows[Index].Num() < 3 || Table.Seconds.Contains(Rows[Index][0])) continue;
            float Seconds = 0.f;
            const bool bValid = Number(Rows[Index][2], Seconds) && Seconds >= 0.1f && Seconds <= 60.f;
            Table.Seconds.Add(Rows[Index][0], bValid ? TOptional<float>(Seconds) : TOptional<float>());
        }
        return Table;
    }
}

FGameplayTag RunSkillBalance::ResolveRarityTag(const FString& Name)
{
    const TCHAR* Names[] = {TEXT("흰색"), TEXT("초록색"), TEXT("파란색"), TEXT("보라색"), TEXT("주황색")};
    const TArray<FGameplayTag>& Tags = RunSkillBalanceInternal::Rarities();
    for (int32 Index = 0; Index < Tags.Num(); ++Index) if (Name == Names[Index]) return Tags[Index];
    return FGameplayTag();
}

FText RunSkillBalance::RarityName(FGameplayTag Tag)
{
    const FText Names[] = {NSLOCTEXT("SkillRarity", "White", "흰색"), NSLOCTEXT("SkillRarity", "Green", "초록색"), NSLOCTEXT("SkillRarity", "Blue", "파란색"), NSLOCTEXT("SkillRarity", "Purple", "보라색"), NSLOCTEXT("SkillRarity", "Orange", "주황색")};
    const int32 Index = RunSkillBalanceInternal::Rarities().IndexOfByKey(Tag);
    return Index == INDEX_NONE ? FText::GetEmpty() : Names[Index];
}

int32 RunSkillBalance::GetRarityIndex(FGameplayTag Tag)
{
    return RunSkillBalanceInternal::Rarities().IndexOfByKey(Tag);
}

bool RunSkillBalance::IsEmpty(const FRunSkillBalance& Balance)
{
    return !Balance.RarityTag.IsValid() && Balance.Power == 0.f && Balance.MPCost == 0 && Balance.WindupSeconds == 0.f;
}

bool RunSkillBalance::IsValid(const FRunSkillBalance& Balance)
{
    return RunSkillBalanceInternal::Rarities().Contains(Balance.RarityTag) && FMath::IsFinite(Balance.Power) && Balance.Power > 0.f && Balance.Power <= 10000.f && Balance.MPCost >= 0 && Balance.MPCost <= 100 && FMath::IsFinite(Balance.WindupSeconds) && Balance.WindupSeconds >= 0.f && Balance.WindupSeconds <= 10.f;
}

bool RunSkillBalance::Apply(const FRunSkillBalance& Balance, FCombatRoundSkill& Skill, FText& OutError)
{
    OutError = NSLOCTEXT("RunSkillBalance", "InvalidTuning", "저장된 스킬 등급·위력·비용·선딜이 올바르지 않습니다.");
    if (!IsValid(Balance)) return false;
    FCombatRoundSkill Tuned = Skill;
    if (!Balance.StatusApplications.IsEmpty()) Tuned.StatusApplications = Balance.StatusApplications;
    Tuned.Power = Balance.Power;
    Tuned.MPCost = Balance.MPCost;
    Tuned.WindupSeconds = Balance.WindupSeconds;
    if (!CombatRoundRules::IsValidSkill(Tuned)) return false;
    Skill = MoveTemp(Tuned);
    OutError = FText::GetEmpty();
    return true;
}

bool RunSkillBalance::Validate(const FRunWeaponSkillRulesState& State, FText& OutError)
{
    OutError = NSLOCTEXT("RunSkillBalance", "InvalidState", "스킬 밸런스의 버전·등급·수치 또는 장비별 5등급 가중치가 올바르지 않습니다.");
    if (State.BalanceVersion == 0)
    {
        if (!State.SkillRarityWeights.IsEmpty()) return false;
        for (const FRunWeaponSkillCandidate& Candidate : State.Candidates) if (!IsEmpty(Candidate.Balance)) return false;
        OutError = FText::GetEmpty();
        return true;
    }
    if (State.BalanceVersion != 1 || State.SchemaVersion != 1 || State.Candidates.IsEmpty() || State.Rarities.Num() != 5 || State.SkillRarityWeights.Num() != 25) return false;
    for (const FRunWeaponSkillCandidate& Candidate : State.Candidates)
    {
        if (!IsValid(Candidate.Balance) || !Candidate.SelectionTags.HasTagExact(Candidate.Balance.RarityTag)) return false;
        for (FGameplayTag Tag : RunSkillBalanceInternal::Rarities()) if (Tag != Candidate.Balance.RarityTag && Candidate.SelectionTags.HasTagExact(Tag)) return false;
    }
    TSet<FString> Keys;
    for (const FRunSkillRarityWeight& Entry : State.SkillRarityWeights)
    {
        const FString Key = Entry.EquipmentRarityTag.ToString() + TEXT("|") + Entry.SkillRarityTag.ToString();
        if (!RunItemShopCatalog::IsSupportedRarityTag(Entry.EquipmentRarityTag) || !RunSkillBalanceInternal::Rarities().Contains(Entry.SkillRarityTag) || !FMath::IsFinite(Entry.Weight) || Entry.Weight < 0.f || Entry.Weight > 100.f || Keys.Contains(Key)) return false;
        Keys.Add(Key);
    }
    for (const FRunWeaponRarityRule& Rarity : State.Rarities)
    {
        if (!RunItemShopCatalog::IsSupportedRarityTag(Rarity.RarityTag)) return false;
        float Total = 0.f;
        for (const FRunSkillRarityWeight& Entry : State.SkillRarityWeights) if (Entry.EquipmentRarityTag == Rarity.RarityTag) Total += Entry.Weight;
        if (!FMath::IsNearlyEqual(Total, 100.f, 0.001f)) return false;
    }
    OutError = FText::GetEmpty();
    return true;
}

bool RunSkillBalance::Load(FRunWeaponSkillRulesState& State, FText& OutError)
{
    FString BalanceCsv;
    FString ProbabilityCsv;
    if (!ProjectACsv::LoadDataCatalog(TEXT("SKILL_BALANCE.csv"), BalanceCsv) || !ProjectACsv::LoadDataCatalog(TEXT("SKILL_RARITY_PROBABILITIES.csv"), ProbabilityCsv))
    {
        OutError = NSLOCTEXT("RunSkillBalance", "MissingCsv", "스킬 수치 또는 장비별 스킬 등급 확률 CSV를 읽을 수 없습니다.");
        return false;
    }
    FString StatusCsv;
    // A missing status table freezes a Run without statuses, so report it.
    // 상태이상 표가 없으면 상태이상 없이 Run이 고정되므로 경고합니다.
    if (!ProjectACsv::LoadDataCatalog(TEXT("SKILL_STATUS_EFFECTS.csv"), StatusCsv))
    {
        UE_LOG(LogProjectA, Warning, TEXT("[RunSkillBalance] DataCatalogs/SKILL_STATUS_EFFECTS.csv could not be read; the new Run has no skill statuses."));
    }
    return LoadFromStrings(MoveTemp(BalanceCsv), MoveTemp(ProbabilityCsv), State, OutError, MoveTemp(StatusCsv));
}

bool RunSkillBalance::LoadStatusEffects(TMap<FString, TArray<FCombatStatusApplication>>& OutStatuses, FText& OutError)
{
    FString StatusCsv;
    OutStatuses.Reset();
    // A missing optional table means no statuses, never a failed combat.
    // 선택 표가 없으면 상태이상이 없는 것이며 전투 실패로 처리하지 않습니다.
    if (!ProjectACsv::LoadDataCatalog(TEXT("SKILL_STATUS_EFFECTS.csv"), StatusCsv))
    {
        UE_LOG(LogProjectA, Warning, TEXT("[RunSkillBalance] DataCatalogs/SKILL_STATUS_EFFECTS.csv could not be read; skills keep no CSV statuses."));
        return true;
    }
    return ParseStatusEffects(MoveTemp(StatusCsv), OutStatuses, OutError);
}

bool RunSkillBalance::ApplyCurrentStatusEffects(const FPrimaryAssetId& SkillAssetId, FCombatRoundSkill& Skill, FText& OutError)
{
    TMap<FString, TArray<FCombatStatusApplication>> Statuses;
    if (!LoadStatusEffects(Statuses, OutError)) return false;
    if (const TArray<FCombatStatusApplication>* Applications = Statuses.Find(SkillAssetId.ToString())) Skill.StatusApplications = *Applications;
    return true;
}

bool RunSkillBalance::ApplyCatalogSkill(const FPrimaryAssetId& SkillAssetId, FCombatRoundSkill& Skill, FText& OutError)
{
    static const TMap<FString, FRunSkillBalance> Catalog = []()
    {
        TMap<FString, FRunSkillBalance> Entries;
        FString Text;
        if (!ProjectACsv::LoadDataCatalog(TEXT("SKILL_BALANCE.csv"), Text)) return Entries;
        const FCsvParser Parser(MoveTemp(Text));
        const auto& Rows = Parser.GetRows();
        if (Rows.IsEmpty() || Rows[0].Num() != 10
            || FCString::Strcmp(Rows[0][6], TEXT("위력")) != 0 || FCString::Strcmp(Rows[0][8], TEXT("선딜(초)")) != 0) return Entries;
        for (int32 Index = 1; Index < Rows.Num(); ++Index)
        {
            const auto& Row = Rows[Index];
            if (Row.Num() != 10) continue;
            FRunSkillBalance Balance;
            Balance.RarityTag = FGameplayTag::RequestGameplayTag(FName(Row[4]), false);
            if (!RunSkillBalanceInternal::Number(Row[6], Balance.Power) || !RunSkillBalanceInternal::Integer(Row[7], Balance.MPCost)
                || !RunSkillBalanceInternal::Number(Row[8], Balance.WindupSeconds) || !IsValid(Balance)) continue;
            Entries.Add(FString(Row[0]), Balance);
        }
        return Entries;
    }();
    const FRunSkillBalance* Tuning = Catalog.Find(SkillAssetId.ToString());
    OutError = FText::FromString(TEXT("스킬 표의 등급과 전투 수치를 확인하세요."));
    return Tuning && Apply(*Tuning, Skill, OutError);
}

bool RunSkillBalance::ApplyCurrentMPCost(const FPrimaryAssetId& SkillAssetId, FCombatRoundSkill& Skill, FText& OutError)
{
    FString BalanceCsv;
    // A missing table or row keeps the asset cost, as in battles without a Run.
    // 표나 행이 없으면 Run 없는 전투처럼 에셋 비용을 유지합니다.
    if (!ProjectACsv::LoadDataCatalog(TEXT("SKILL_BALANCE.csv"), BalanceCsv))
    {
        UE_LOG(LogProjectA, Warning, TEXT("[RunSkillBalance] DataCatalogs/SKILL_BALANCE.csv could not be read; %s keeps its asset MP cost."), *SkillAssetId.ToString());
        return true;
    }
    const FCsvParser Parser(MoveTemp(BalanceCsv));
    const FCsvParser::FRows& Rows = Parser.GetRows();
    // A moved or renamed MP column keeps the asset cost, so report it.
    // MP 열이 옮겨지거나 이름이 바뀌면 에셋 비용을 유지하므로 경고합니다.
    if (Rows.IsEmpty() || Rows[0].Num() < 8 || FCString::Strcmp(Rows[0][7], TEXT("MP")) != 0)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[RunSkillBalance] DataCatalogs/SKILL_BALANCE.csv has no MP header in column 8; %s keeps its asset MP cost."), *SkillAssetId.ToString());
        return true;
    }
    const FString Id = SkillAssetId.ToString();
    for (int32 Index = 1; Index < Rows.Num(); ++Index)
    {
        if (Rows[Index].Num() < 8 || Id != Rows[Index][0]) continue;
        int32 Cost = 0;
        if (!RunSkillBalanceInternal::Integer(Rows[Index][7], Cost) || Cost > 100)
        {
            OutError = NSLOCTEXT("RunSkillBalance", "InvalidMPCost", "스킬 CSV의 MP 비용이 올바르지 않습니다.");
            return false;
        }
        Skill.MPCost = Cost;
        return true;
    }
    return true;
}

bool RunSkillBalance::ApplyCurrentCooldown(const FPrimaryAssetId& SkillAssetId, float DefaultSeconds, FCombatRoundSkill& Skill, FText& OutError)
{
    Skill.CooldownSeconds = DefaultSeconds;
    const RunSkillBalanceInternal::FCooldownTable& Table = RunSkillBalanceInternal::CurrentCooldowns();
    // A missing table warns once per session and keeps the default cooldown; a missing row keeps it silently.
    // 표가 없으면 세션당 한 번 경고하고 기본 쿨타임을 유지하며, 행이 없으면 조용히 유지합니다.
    if (Table.bMissing)
    {
        static bool bWarnedMissingCooldownCsv = false;
        if (!bWarnedMissingCooldownCsv) UE_LOG(LogProjectA, Warning, TEXT("[RunSkillBalance] DataCatalogs/SKILL_COOLDOWNS.csv could not be read; skills use the default cooldown %.2fs."), DefaultSeconds);
        bWarnedMissingCooldownCsv = true;
        return true;
    }
    if (!Table.bValidHeader)
    {
        OutError = NSLOCTEXT("RunSkillBalance", "InvalidCooldownHeader", "스킬 쿨타임 CSV의 열이 올바르지 않습니다.");
        return false;
    }
    const TOptional<float>* Seconds = Table.Seconds.Find(SkillAssetId.ToString());
    if (!Seconds) return true;
    if (!Seconds->IsSet())
    {
        OutError = NSLOCTEXT("RunSkillBalance", "InvalidCooldown", "스킬 쿨타임 CSV의 쿨타임은 0.1~60초여야 합니다.");
        return false;
    }
    Skill.CooldownSeconds = Seconds->GetValue();
    return true;
}

bool RunSkillBalance::ParseStatusEffects(FString StatusCsv, TMap<FString, TArray<FCombatStatusApplication>>& OutStatuses, FText& OutError)
{
    OutStatuses.Reset();
    if (StatusCsv.IsEmpty()) return true;
    OutError = NSLOCTEXT("RunSkillBalance", "InvalidStatusCsv", "스킬 상태이상 CSV의 열·스킬 ID·상태 태그 또는 수치가 올바르지 않습니다.");
    const FCsvParser Parser(MoveTemp(StatusCsv));
    const FCsvParser::FRows& Rows = Parser.GetRows();
    const TCHAR* Headers[] = {TEXT("스킬 ID"), TEXT("스킬 이름"), TEXT("상태 태그"), TEXT("수치"), TEXT("비고")};
    if (!ProjectACsv::HasExactHeader(Rows, Headers)) return false;
    for (int32 Index = 1; Index < Rows.Num(); ++Index)
    {
        const TArray<const TCHAR*>& Row = Rows[Index];
        if (Row.Num() != UE_ARRAY_COUNT(Headers) || FCString::Strlen(Row[0]) == 0 || !ProjectATextValidation::IsPrintableText(Row[1], 256) || !ProjectATextValidation::IsPrintableText(Row[4], 256)) return false;
        FCombatStatusApplication Application;
        Application.Status = FGameplayTag::RequestGameplayTag(FName(Row[2]), false);
        if (!RunSkillBalanceInternal::Integer(Row[3], Application.Value) || Application.Value < 1 || Application.Value > 9999 || !CombatStatusRules::IsSupportedStatus(Application.Status)) return false;
        TArray<FCombatStatusApplication>& Applications = OutStatuses.FindOrAdd(Row[0]);
        if (Applications.ContainsByPredicate([&Application](const FCombatStatusApplication& Entry) { return Entry.Status == Application.Status; })) return false;
        Applications.Add(Application);
    }
    OutError = FText::GetEmpty();
    return true;
}

bool RunSkillBalance::LoadFromStrings(FString BalanceCsv, FString ProbabilityCsv, FRunWeaponSkillRulesState& State, FText& OutError, FString StatusCsv)
{
    TMap<FString, TArray<FCombatStatusApplication>> Statuses;
    if (!ParseStatusEffects(MoveTemp(StatusCsv), Statuses, OutError)) return false;
    const FText InvalidCsv = NSLOCTEXT("RunSkillBalance", "InvalidCsv", "스킬 CSV의 열·경로·등급·수치 또는 가중치 행이 올바르지 않습니다.");
    OutError = InvalidCsv;
    const FCsvParser BalanceParser(MoveTemp(BalanceCsv));
    const FCsvParser ProbabilityParser(MoveTemp(ProbabilityCsv));
    const FCsvParser::FRows& Rows = BalanceParser.GetRows();
    const FCsvParser::FRows& WeightRows = ProbabilityParser.GetRows();
    const TCHAR* Headers[] = {TEXT("스킬 ID"), TEXT("스킬 이름"), TEXT("스킬 경로"), TEXT("등급"), TEXT("등급 태그"), TEXT("기본 가중치"), TEXT("위력"), TEXT("MP"), TEXT("선딜(초)"), TEXT("비고")};
    const TCHAR* WeightHeaders[] = {TEXT("장비 등급"), TEXT("장비 등급 태그"), TEXT("스킬 등급"), TEXT("스킬 등급 태그"), TEXT("가중치"), TEXT("비고")};
    // One weight row per equipment and skill rarity pair, derived from the rarity tags instead of a fixed count.
    // 장비·스킬 등급 조합마다 한 행이며 고정 개수 대신 등급 태그 수로 계산합니다.
    const int32 RarityCount = RunSkillBalanceInternal::Rarities().Num();
    if (State.SchemaVersion != 1 || State.Candidates.IsEmpty() || Rows.Num() != State.Candidates.Num() + 1 || !ProjectACsv::HasExactHeader(Rows, Headers) || WeightRows.Num() != RarityCount * RarityCount + 1 || !ProjectACsv::HasExactHeader(WeightRows, WeightHeaders)) return false;
    FRunWeaponSkillRulesState CandidateState = State;
    CandidateState.BalanceVersion = 1;
    CandidateState.SkillRarityWeights.Reset();
    TSet<FSoftObjectPath> Seen;
    for (int32 Index = 1; Index < Rows.Num(); ++Index)
    {
        const TArray<const TCHAR*>& Row = Rows[Index];
        if (Row.Num() != UE_ARRAY_COUNT(Headers)) return false;
        const FSoftObjectPath Path(Row[2]);
        FRunWeaponSkillCandidate* Candidate = CandidateState.Candidates.FindByPredicate([&Path](const FRunWeaponSkillCandidate& Entry) { return Entry.Skill == Path; });
        const USkillDefinitionDataAsset* Asset = Candidate ? Cast<USkillDefinitionDataAsset>(Path.TryLoad()) : nullptr;
        if (!Asset || Asset->GetPrimaryAssetId().ToString() != Row[0] || Seen.Contains(Path) || !ProjectATextValidation::IsPrintableText(Row[1], 256) || !ProjectATextValidation::IsPrintableText(Row[9], 256)) return false;
        Seen.Add(Path);
        FRunSkillBalance Balance;
        if (const TArray<FCombatStatusApplication>* Applications = Statuses.Find(Row[0])) Balance.StatusApplications = *Applications;
        Statuses.Remove(Row[0]);
        Balance.RarityTag = ResolveRarityTag(Row[3]);
        if (!Balance.RarityTag.IsValid() || Balance.RarityTag.ToString() != Row[4] || !RunSkillBalanceInternal::Number(Row[5], Candidate->BaseWeight) || !RunSkillBalanceInternal::Number(Row[6], Balance.Power) || !RunSkillBalanceInternal::Integer(Row[7], Balance.MPCost) || !RunSkillBalanceInternal::Number(Row[8], Balance.WindupSeconds) || !IsValid(Balance)) return false;
        FCombatRoundSkill Definition;
        if (!Asset->ResolveRoundSkill(Definition, OutError) || !Apply(Balance, Definition, OutError)) return false;
        Candidate->Balance = Balance;
        for (FGameplayTag Tag : RunSkillBalanceInternal::Rarities()) Candidate->SelectionTags.RemoveTag(Tag);
        Candidate->SelectionTags.AddTag(Balance.RarityTag);
        OutError = InvalidCsv;
    }
    // Every status row must name a balanced candidate so a typo never silently drops a status.
    // 오타로 상태가 조용히 빠지지 않도록 모든 상태 행은 수치가 있는 후보를 가리켜야 합니다.
    if (!Statuses.IsEmpty()) return false;
    for (int32 Index = 1; Index < WeightRows.Num(); ++Index)
    {
        const TArray<const TCHAR*>& Row = WeightRows[Index];
        if (Row.Num() != UE_ARRAY_COUNT(WeightHeaders)) return false;
        FRunSkillRarityWeight Entry;
        Entry.EquipmentRarityTag = RunItemShopCatalog::ResolveRarityTag(Row[0]);
        Entry.SkillRarityTag = ResolveRarityTag(Row[2]);
        if (!Entry.EquipmentRarityTag.IsValid() || Entry.EquipmentRarityTag.ToString() != Row[1] || !Entry.SkillRarityTag.IsValid() || Entry.SkillRarityTag.ToString() != Row[3] || !RunSkillBalanceInternal::Number(Row[4], Entry.Weight) || !ProjectATextValidation::IsPrintableText(Row[5], 256)) return false;
        CandidateState.SkillRarityWeights.Add(Entry);
    }
    // Keep legacy selection metadata while new Runs query explicit skill rarity tags.
    // 기존 선택 메타데이터는 보존하고 새 Run은 명시적인 스킬 등급 태그를 쿼리합니다.
    FGameplayTagContainer RarityTags;
    for (FGameplayTag Tag : RunSkillBalanceInternal::Rarities()) RarityTags.AddTag(Tag);
    for (FRunWeaponRarityRule& Rarity : CandidateState.Rarities)
    {
        const FRunWeaponRarityRule* Default = GetDefault<URunWeaponSkillRulesDataAsset>()->Rules.Rarities.FindByPredicate([&Rarity](const FRunWeaponRarityRule& Entry) { return Entry.RarityTag == Rarity.RarityTag; });
        // Replace only the known prototype pool gates; preserve separately authored GAS conditions.
        // 알려진 프로토타입 풀 조건만 전환하고 별도로 작성된 GAS 조건은 유지합니다.
        if (Rarity.SkillQuery.IsEmpty() || (Default && Rarity.SkillQuery == Default->SkillQuery)) Rarity.SkillQuery = FGameplayTagQuery::MakeQuery_MatchAnyTags(RarityTags);
    }
    if (!Validate(CandidateState, OutError)) return false;
    State = MoveTemp(CandidateState);
    OutError = FText::GetEmpty();
    return true;
}
