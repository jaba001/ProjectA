#include "Game/Run/RunPveDifficulty.h"

#include "Combat/Round/CombatRoundTypes.h"
#include "Game/Encounter/CombatArenaEnvironment.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunCompanions.h"
#include "Game/Run/RunDragonTrial.h"
#include "Game/Run/RunNoonDuel.h"
#include "Game/Run/RunTownEarlyEvents.h"
#include "Game/Run/RunProgressRules.h"
#include "Game/Run/TargetRunTypes.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NativeGameplayTags.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"
#include "Types/ProjectATextValidation.h"
#include "Unit/UnitDataRules.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PveDifficultyLow, "Encounter.Combat.PvE.Difficulty.Low");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PveDifficultyMedium, "Encounter.Combat.PvE.Difficulty.Medium");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PveDifficultyHigh, "Encounter.Combat.PvE.Difficulty.High");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PveSkipped, "Encounter.Combat.PvE.Skipped");

bool FRunPveDifficultyRule::UsesPartyBudget() const
{
    return !DamageScaleByGroup.IsEmpty()
        && (DifficultyTag == TAG_PveDifficultyLow || DifficultyTag == TAG_PveDifficultyMedium);
}

namespace RunPveDifficultyInternal
{
    constexpr int32 GroupCount = 10;
    constexpr int32 DifficultyCount = 3;

    TArray<FGameplayTag> Tags()
    {
        return {TAG_PveDifficultyLow, TAG_PveDifficultyMedium, TAG_PveDifficultyHigh};
    }

    // Pve notes and names must also have no surrounding whitespace.
    // PvE 이름·비고는 앞뒤 공백도 허용하지 않습니다.
    bool ValidText(const FString& Value, int32 MaximumLength)
    {
        return !Value.IsEmpty() && Value.TrimStartAndEnd() == Value && ProjectATextValidation::IsPrintableText(Value, MaximumLength);
    }

    bool ParseScale(const TCHAR* Text, float& OutValue)
    {
        const FString Value(Text);
        if (Value.IsEmpty() || Value.Len() > 32) return false;
        bool bDecimal = false;
        for (int32 Index = 0; Index < Value.Len(); ++Index)
        {
            if (Value[Index] == TEXT('.'))
            {
                if (bDecimal || Index == 0 || Index == Value.Len() - 1) return false;
                bDecimal = true;
            }
            else if (Value[Index] < TEXT('0') || Value[Index] > TEXT('9')) return false;
        }
        return LexTryParseString(OutValue, Text) && FMath::IsFinite(OutValue) && OutValue > 0.f;
    }

    bool Empty(const FRunPveDifficultyState& State)
    {
        return State.SchemaVersion == 0 && State.PresentationVersion == 0 && State.HealthCurveVersion == 0 && State.Rules.IsEmpty() && State.SelectedTags.IsEmpty();
    }

    bool ValidReferenceHP(float HP)
    {
        return UnitDataRules::IsValidMaxHP(HP) && FMath::TruncToFloat(HP) == HP;
    }

    bool ValidRules(const FRunPveDifficultyState& State)
    {
        if (State.SchemaVersion != 1
            || !FMath::IsWithinInclusive(State.PresentationVersion, 0, 1)
            || !FMath::IsWithinInclusive(State.HealthCurveVersion, 0, 2)
            || State.Rules.Num() != DifficultyCount) return false;
        const TArray<FGameplayTag> ExpectedTags = Tags();
        TSet<FName> ArenaIds;
        for (int32 Index = 0; Index < DifficultyCount; ++Index)
        {
            const FRunPveDifficultyRule& Rule = State.Rules[Index];
            if (Rule.DifficultyTag != ExpectedTags[Index] || !ValidText(Rule.DisplayName.ToString(), 64) || !FMath::IsFinite(Rule.HPScale) || Rule.HPScale <= 0.f || !FMath::IsFinite(Rule.SpeedScale) || Rule.SpeedScale <= 0.f || !FMath::IsFinite(Rule.GoldScale) || Rule.GoldScale <= 0.f) return false;
            if (Rule.DamageScaleByGroup.Num() != (State.HealthCurveVersion == 2 ? GroupCount : 0)) return false;
            for (float Scale : Rule.DamageScaleByGroup)
            {
                if (!FMath::IsFinite(Scale)
                    || Scale <= 0.f
                    || Scale > 1.f) return false;
            }
            if (State.HealthCurveVersion == 0)
            {
                if (!Rule.ReferenceHPByGroup.IsEmpty()) return false;
            }
            else
            {
                if (Rule.ReferenceHPByGroup.Num() != GroupCount) return false;
                for (int32 GroupIndex = 0; GroupIndex < GroupCount; ++GroupIndex)
                {
                    const float HP = Rule.ReferenceHPByGroup[GroupIndex];
                    if (!ValidReferenceHP(HP) || (GroupIndex > 0 && HP <= Rule.ReferenceHPByGroup[GroupIndex - 1]) || (Index > 0 && HP <= State.Rules[Index - 1].ReferenceHPByGroup[GroupIndex])) return false;
                }
            }
            if (State.PresentationVersion == 0)
            {
                if (!Rule.ArenaId.IsNone()) return false;
            }
            else
            {
                if (!CombatArenaEnvironment::Find(Rule.ArenaId) || ArenaIds.Contains(Rule.ArenaId)) return false;
                ArenaIds.Add(Rule.ArenaId);
            }
        }
        for (FGameplayTag Tag : State.SelectedTags) if (!ExpectedTags.Contains(Tag) && Tag != TAG_PveSkipped) return false;
        return true;
    }

    bool ScaleGold(const TArray<int32>& Choices, float Scale, TArray<int32>& OutGold)
    {
        TArray<int32> Gold;
        for (int32 Original : Choices)
        {
            if (Original < 1 || Original > 1000) return false;
            const double Scaled = static_cast<double>(Original) * Scale;
            if (!FMath::IsFinite(Scaled) || Scaled <= 0.0 || Scaled >= 1000.5) return false;
            const int32 Value = FMath::Max(1, FMath::RoundToInt(Scaled));
            if (Value > 1000) return false;
            Gold.Add(Value);
        }
        OutGold = MoveTemp(Gold);
        return true;
    }

    // Name the headcount bands that also select the attack corrections.
    // 공격 보정과 같은 마릿수 구간으로 편성 이름을 정합니다.
    ERunPveFormation FormationForCount(int32 Count)
    {
        if (Count == 1) return ERunPveFormation::Elite;
        return Count >= 5 ? ERunPveFormation::Swarm : ERunPveFormation::Standard;
    }

    bool ResolveSquad(const FRunTargetState& State, int32 CombatIndex, int32 Card, FRunPveDifficultyOffer& Offer, TArray<int32>& OutGold)
    {
        const FRunPveDifficultyRule& Rule = State.PveDifficulty.Rules[Card];
        const TArray<int32>& Gold = State.Groups[State.GetGroupIndex(CombatIndex)].GoldChoices;
        if (Gold.Num() != 3
            || !ScaleGold(Gold, Rule.GoldScale, OutGold)
            || !RunLevelDesign::BuildSquadRoster(State, CombatIndex, Card, Offer.EnemyRoster)) return false;
        RunTownEarlyEvents::AddMonster(State, CombatIndex, Offer.EnemyRoster);
        for (FRunMonsterDefinition& Monster : Offer.EnemyRoster)
        {
            Monster.Speed *= Rule.SpeedScale;
            if (!UnitDataRules::IsValidSpeed(Monster.Speed)) return false;
            Offer.TotalEnemyHP += Monster.MaxHP;
        }
        Offer.Formation = FormationForCount(Offer.EnemyRoster.Num());
        return true;
    }

    bool ScaleGroup(const FTargetRunGroup& Group, const FRunPveDifficultyRule& Rule, int32 GroupIndex, int32 BalanceSize,
        TArray<FRunMonsterDefinition>& OutRoster, TArray<int32>& OutGold, float* OutHPScale = nullptr)
    {
        if (Group.EnemyRoster.IsEmpty() || Group.EnemyRoster.Num() > 4 || Group.EnemyClasses.Num() != Group.EnemyRoster.Num() || Group.GoldChoices.Num() != 3) return false;
        const bool bBudget = Rule.UsesPartyBudget();
        const bool bCurve = Rule.ReferenceHPByGroup.IsValidIndex(GroupIndex);
        if (bBudget
            && (!bCurve || !FMath::IsWithinInclusive(BalanceSize, 1, 4))) return false;
        float BaseReferenceHP = 0.f;
        for (const FRunMonsterDefinition& Monster : Group.EnemyRoster)
        {
            if (!UnitDataRules::IsValidMaxHP(Monster.MaxHP)) return false;
            BaseReferenceHP = bBudget ? BaseReferenceHP + Monster.MaxHP : FMath::Max(BaseReferenceHP, Monster.MaxHP);
        }
        // Two reference monsters per full party. Split their combined health before expanding the formation.
        // 4인은 기준 몬스터 두 마리분의 체력을 사용하며 편성을 변환하기 전에 종별로 나눕니다.
        const float ReferenceHP = bCurve ? Rule.ReferenceHPByGroup[GroupIndex] : 0.f;
        const float TargetHP = bBudget ? FMath::RoundToFloat(ReferenceHP * BalanceSize / 2.f) : ReferenceHP;
        const double HPScale = bCurve ? static_cast<double>(TargetHP) / BaseReferenceHP : Rule.HPScale;
        if (!FMath::IsFinite(HPScale) || HPScale <= 0.0 || HPScale > MAX_flt) return false;
        if (bBudget
            && (TargetHP < Group.EnemyRoster.Num() || !UnitDataRules::IsValidMaxHP(TargetHP))) return false;
        float RemainingHP = TargetHP;
        double RemainingWeight = BaseReferenceHP;
        TArray<FRunMonsterDefinition> Roster = Group.EnemyRoster;
        TArray<int32> Gold;
        TSet<FName> MonsterIds;
        for (int32 Index = 0; Index < Roster.Num(); ++Index)
        {
            FRunMonsterDefinition& Monster = Roster[Index];
            if (Monster.MonsterId.IsNone()
                || MonsterIds.Contains(Monster.MonsterId)
                || !Monster.UnitClass.IsValid()
                || Monster.UnitClass != Group.EnemyClasses[Index]
                || !Monster.Skill.IsValid()
                || (!Monster.ExtraSkill.IsNull() && !Monster.ExtraSkill.IsValid())
                || Monster.Skill == Monster.ExtraSkill
                || !UnitDataRules::IsValidMaxHP(Monster.MaxHP)
                || !UnitDataRules::IsValidSpeed(Monster.Speed)
                || !UnitDataRules::IsValidAttribute(Monster.Strength)
                || !UnitDataRules::IsValidAttribute(Monster.Intelligence)
                || !UnitDataRules::IsValidAttribute(Monster.Armor)
                || !UnitDataRules::IsValidMP(Monster.MaxMP, 0)) return false;
            MonsterIds.Add(Monster.MonsterId);
            const double Speed = static_cast<double>(Monster.Speed) * Rule.SpeedScale;
            if (!FMath::IsFinite(Speed)
                || Speed < 0.0
                || Speed > UnitDataRules::MaxStatValue) return false;
            if (bBudget)
            {
                const int32 Others = Roster.Num() - Index - 1;
                const float Share = Others == 0 ? RemainingHP : FMath::RoundToFloat(static_cast<double>(RemainingHP) * Monster.MaxHP / RemainingWeight);
                RemainingWeight -= Monster.MaxHP;
                Monster.MaxHP = FMath::Clamp(Share, 1.f, RemainingHP - Others);
                RemainingHP -= Monster.MaxHP;
            }
            else
            {
                const double HP = bCurve ? static_cast<double>(ReferenceHP) * Monster.MaxHP / BaseReferenceHP : static_cast<double>(Monster.MaxHP) * HPScale;
                if (!FMath::IsFinite(HP)
                    || HP <= 0.0
                    || HP > UnitDataRules::MaxStatValue) return false;
                Monster.MaxHP = bCurve ? (Monster.MaxHP == BaseReferenceHP ? ReferenceHP : static_cast<float>(FMath::CeilToFloat(HP))) : FMath::CeilToFloat(static_cast<float>(HP));
            }
            Monster.Speed = static_cast<float>(Speed);
            if (!UnitDataRules::IsValidMaxHP(Monster.MaxHP) || !UnitDataRules::IsValidSpeed(Monster.Speed)) return false;
        }
        if (!ScaleGold(Group.GoldChoices, Rule.GoldScale, Gold)) return false;
        OutRoster = MoveTemp(Roster);
        OutGold = MoveTemp(Gold);
        if (OutHPScale) *OutHPScale = static_cast<float>(HPScale);
        return true;
    }

    bool ResolveCard(const FRunTargetState& State, int32 CombatIndex, int32 Card, const FTargetRunGroup& Group, bool bLeader, FRunPveDifficultyOffer& Offer, TArray<int32>& Gold)
    {
        const int32 Stage = State.GetGroupIndex(CombatIndex);
        const FRunPveDifficultyRule& Rule = State.PveDifficulty.Rules[Card];
        TArray<FRunMonsterDefinition>& Roster = Offer.EnemyRoster;
        if (!ScaleGroup(Group, Rule, Stage, State.LevelDesign.GetBalanceSize(), Roster, Gold, &Offer.HPScale)) return false;
        Offer.Formation = RunLevelDesign::FormationForCard(State.LevelDesign, CombatIndex, Card);
        for (const FRunMonsterDefinition& Monster : Roster) Offer.TotalEnemyHP += Monster.MaxHP;
        if (Offer.Formation == ERunPveFormation::Standard) return true;
        if (!State.LevelDesign.Rules.IsValidIndex(Stage)) return false;
        if (Offer.Formation == ERunPveFormation::Elite)
        {
            // Prioritize required leaders and reserved town champions before comparing health.
            // 필수 선봉과 마을 전용 강적을 우선하고 나머지는 최대 체력으로 선발합니다.
            int32 Champion = 0;
            if (!bLeader && !RunLevelDesign::IsTownExclusive(Roster[0]))
            {
                for (int32 Index = 1; Index < Roster.Num(); ++Index)
                {
                    if (Roster[Index].MaxHP > Roster[Champion].MaxHP) Champion = Index;
                }
            }
            if (!UnitDataRules::IsValidMaxHP(Offer.TotalEnemyHP)) return false;
            Roster.Swap(0, Champion);
            Roster.SetNum(1);
            Roster[0].MaxHP = Offer.TotalEnemyHP;
            return true;
        }

        // Keep one mandatory leader and divide each species' health among its copies.
        // 필수 선봉은 한 마리만 유지하고 나머지 종의 체력을 각 종의 개체 수에 맞춰 나눕니다.
        const int32 First = bLeader ? 1 : 0;
        const int32 Kinds = Roster.Num() - First;
        if (Kinds <= 0) return false;
        const int32 FixedCount = RunLevelDesign::OpeningCount(State.LevelDesign, CombatIndex, Card);
        // A smaller town pool limits species diversity without reducing the stage's swarm size.
        // 마을 후보 수가 적어도 구간의 무리 마릿수는 유지하고 종류만 줄입니다.
        const int32 BaseCount = State.Groups[Stage].EnemyRoster.Num();
        const int32 Count = FixedCount > 0 ? FixedCount : FMath::Clamp(2 + State.LevelDesign.GetBalanceSize() + BaseCount, 5, CombatRoundRules::MaxPveEnemies);
        TArray<FRunMonsterDefinition> Swarm;
        Swarm.Reserve(Count);
        if (bLeader) Swarm.Add(Roster[0]);
        for (int32 Index = First; Index < Roster.Num(); ++Index)
        {
            const int32 Copies = 1 + (Count - Index - 1) / Kinds;
            const float HP = Roster[Index].MaxHP;
            const float Share = HP < Copies ? HP / Copies : FMath::FloorToFloat(HP / Copies);
            float Remainder = HP - Share * Copies;
            for (int32 Copy = 0; Copy < Copies; ++Copy)
            {
                FRunMonsterDefinition& Monster = Swarm.Add_GetRef(Roster[Index]);
                const float Extra = FMath::Clamp(Remainder, 0.f, 1.f);
                Monster.MaxHP = Share + Extra;
                Remainder -= Extra;
                if (!UnitDataRules::IsValidMaxHP(Monster.MaxHP)) return false;
            }
        }
        Roster = MoveTemp(Swarm);
        return true;
    }

    bool ValidPolicy(const FRunTargetState& State)
    {
        if (State.SchemaVersion != 1 || State.LevelDesign.SchemaVersion != 1 || State.Groups.Num() != GroupCount || !ValidRules(State.PveDifficulty)) return false;
        // One selection per tier, including the tiers added by passed PvP losses.
        // 선택은 구간마다 하나이며 넘긴 PvP 패배로 늘어난 구간도 포함합니다.
        if (State.PveDifficulty.SelectedTags.Num() > State.GetRouteNodeCount() / 2) return false;
        for (int32 GroupIndex = 0; GroupIndex < State.Groups.Num(); ++GroupIndex)
        {
            for (const FRunPveDifficultyRule& Rule : State.PveDifficulty.Rules)
            {
                TArray<FRunMonsterDefinition> Roster;
                TArray<int32> Gold;
                if (!ScaleGroup(State.Groups[GroupIndex], Rule, GroupIndex, State.LevelDesign.GetBalanceSize(), Roster, Gold)) return false;
            }
        }
        return true;
    }

    bool ValidCombatIndex(const FRunTargetState& State, int32 CombatIndex)
    {
        return State.SchemaVersion == 1 && State.Groups.Num() == GroupCount && CombatIndex >= 0 && CombatIndex < State.GetRouteNodeCount() && CombatIndex % 2 == 0;
    }
}

bool RunPveDifficulty::ScaleGold(const TArray<int32>& Choices, float Scale, TArray<int32>& OutGold)
{
    return RunPveDifficultyInternal::ScaleGold(Choices, Scale, OutGold);
}

FGameplayTag RunPveDifficulty::GetLowTag()
{
    return TAG_PveDifficultyLow;
}

FGameplayTag RunPveDifficulty::GetMediumTag()
{
    return TAG_PveDifficultyMedium;
}

FGameplayTag RunPveDifficulty::GetHighTag()
{
    return TAG_PveDifficultyHigh;
}

FGameplayTag RunPveDifficulty::GetSkippedTag()
{
    return TAG_PveSkipped;
}

FGameplayTag RunPveDifficulty::GetSelectedTag(const FRunTargetState& State, int32 CombatIndex)
{
    const TArray<FGameplayTag>& Tags = State.PveDifficulty.SelectedTags;
    return CombatIndex >= 0 && CombatIndex % 2 == 0 && Tags.IsValidIndex(CombatIndex / 2) ? Tags[CombatIndex / 2] : FGameplayTag();
}

bool RunPveDifficulty::IsSkipped(const FRunTargetState& State, int32 GroupIndex)
{
    return State.PveDifficulty.SchemaVersion == 1 && State.PveDifficulty.SelectedTags.IsValidIndex(GroupIndex) && State.PveDifficulty.SelectedTags[GroupIndex] == TAG_PveSkipped;
}

bool RunPveDifficulty::Load(FRunPveDifficultyState& State, FText& OutError)
{
    FString RulesCsv;
    FString HealthCsv;
    OutError = NSLOCTEXT("RunPveDifficulty", "MissingCsv", "PvE 난이도 CSV를 읽을 수 없습니다.");
    if (!ProjectACsv::LoadDataCatalog(TEXT("PVE_DIFFICULTIES.csv"), RulesCsv)) return false;
    OutError = NSLOCTEXT("RunPveDifficulty", "MissingHealthCsv", "PvE 체력 곡선 CSV를 읽을 수 없습니다.");
    if (!ProjectACsv::LoadDataCatalog(TEXT("PVE_HEALTH_CURVE.csv"), HealthCsv)) return false;
    return LoadFromStrings(MoveTemp(RulesCsv), MoveTemp(HealthCsv), State, OutError);
}

bool RunPveDifficulty::LoadFromString(FString Csv, FRunPveDifficultyState& State, FText& OutError)
{
    OutError = NSLOCTEXT("RunPveDifficulty", "InvalidCsv", "PvE 난이도 CSV의 열·순서·등록 태그·배율 또는 초기 저장 상태가 올바르지 않습니다.");
    if (!RunPveDifficultyInternal::Empty(State)) return false;
    const FCsvParser Parser(MoveTemp(Csv));
    const FCsvParser::FRows& Rows = Parser.GetRows();
    const TCHAR* Headers[] = {TEXT("난이도"), TEXT("난이도 태그"), TEXT("HP 배율"), TEXT("속도 배율"), TEXT("골드 배율"), TEXT("비고")};
    const TCHAR* Names[] = {TEXT("하"), TEXT("중"), TEXT("상")};
    if (Rows.Num() != 4 || !ProjectACsv::HasExactHeader(Rows, Headers)) return false;
    FRunPveDifficultyState Candidate;
    Candidate.SchemaVersion = 1;
    Candidate.PresentationVersion = 1;
    const TArray<FGameplayTag> Tags = RunPveDifficultyInternal::Tags();
    for (int32 Index = 0; Index < RunPveDifficultyInternal::DifficultyCount; ++Index)
    {
        const TArray<const TCHAR*>& Row = Rows[Index + 1];
        if (Row.Num() != UE_ARRAY_COUNT(Headers) || FCString::Strcmp(Row[0], Names[Index]) != 0 || Tags[Index].ToString() != Row[1] || !RunPveDifficultyInternal::ValidText(Row[5], 256)) return false;
        FRunPveDifficultyRule Rule;
        Rule.DifficultyTag = Tags[Index];
        Rule.DisplayName = FText::FromString(Row[0]);
        if (!RunPveDifficultyInternal::ParseScale(Row[2], Rule.HPScale) || !RunPveDifficultyInternal::ParseScale(Row[3], Rule.SpeedScale) || !RunPveDifficultyInternal::ParseScale(Row[4], Rule.GoldScale)) return false;
        // Resolve tag queries only when creating a Run; saved mappings never follow later catalog reordering.
        // 태그 쿼리는 Run 생성 시에만 해석하며 저장된 연결은 이후 카탈로그 순서 변경을 따르지 않습니다.
        FGameplayTagContainer DifficultyTags;
        DifficultyTags.AddTag(Rule.DifficultyTag);
        for (const FCombatArenaEnvironmentProfile& Profile : CombatArenaEnvironment::GetProfiles())
        {
            if (Profile.DifficultyQuery.IsEmpty() || !Profile.DifficultyQuery.Matches(DifficultyTags)) continue;
            if (!Rule.ArenaId.IsNone()) return false;
            Rule.ArenaId = Profile.ArenaId;
        }
        Candidate.Rules.Add(MoveTemp(Rule));
    }
    if (!RunPveDifficultyInternal::ValidRules(Candidate)) return false;
    State = MoveTemp(Candidate);
    OutError = FText::GetEmpty();
    return true;
}

bool RunPveDifficulty::LoadFromStrings(FString RulesCsv, FString HealthCsv, FRunPveDifficultyState& State, FText& OutError)
{
    OutError = NSLOCTEXT("RunPveDifficulty", "InvalidInitialState", "PvE 난이도 규칙을 읽기 위한 초기 저장 상태가 올바르지 않습니다.");
    if (!RunPveDifficultyInternal::Empty(State)) return false;
    FRunPveDifficultyState Candidate;
    if (!LoadFromString(MoveTemp(RulesCsv), Candidate, OutError)) return false;
    OutError = FText::FromString(TEXT("PvE 곡선 CSV의 열·구간·난이도 태그·정수 HP·증가 순서 또는 피해 배율이 올바르지 않습니다."));
    const FCsvParser Parser(MoveTemp(HealthCsv));
    const FCsvParser::FRows& Rows = Parser.GetRows();
    const TCHAR* Headers[] = {TEXT("묶음"), TEXT("난이도 태그"), TEXT("기준 몬스터 HP"), TEXT("설계 의도")};
    const TCHAR* PartyHeaders[] = {TEXT("묶음"), TEXT("난이도 태그"), TEXT("기준 몬스터 HP"), TEXT("4인 피해 배율"), TEXT("설계 의도")};
    const bool bPartyCurve = ProjectACsv::HasExactHeader(Rows, PartyHeaders);
    if (Rows.Num() != 1 + RunPveDifficultyInternal::GroupCount * RunPveDifficultyInternal::DifficultyCount
        || (!bPartyCurve && !ProjectACsv::HasExactHeader(Rows, Headers))) return false;
    for (int32 GroupIndex = 0; GroupIndex < RunPveDifficultyInternal::GroupCount; ++GroupIndex)
    {
        for (int32 DifficultyIndex = 0; DifficultyIndex < RunPveDifficultyInternal::DifficultyCount; ++DifficultyIndex)
        {
            const TArray<const TCHAR*>& Row = Rows[1 + GroupIndex * RunPveDifficultyInternal::DifficultyCount + DifficultyIndex];
            FRunPveDifficultyRule& Rule = Candidate.Rules[DifficultyIndex];
            if (Row.Num() != Rows[0].Num()
                || FString::FromInt(GroupIndex + 1) != Row[0]
                || Rule.DifficultyTag.ToString() != Row[1]
                || !RunPveDifficultyInternal::ValidText(Row.Last(), 256)) return false;
            if (bPartyCurve)
            {
                float Scale = 0.f;
                if (!RunPveDifficultyInternal::ParseScale(Row[3], Scale)) return false;
                Rule.DamageScaleByGroup.Add(Scale);
            }
            const FString HPText(Row[2]);
            if (HPText.IsEmpty() || HPText.Len() > 7) return false;
            for (TCHAR Character : HPText) if (Character < TEXT('0') || Character > TEXT('9')) return false;
            float HP = 0.f;
            if (!LexTryParseString(HP, Row[2]) || !RunPveDifficultyInternal::ValidReferenceHP(HP)) return false;
            Rule.ReferenceHPByGroup.Add(HP);
        }
    }
    Candidate.HealthCurveVersion = bPartyCurve ? 2 : 1;
    if (!RunPveDifficultyInternal::ValidRules(Candidate)) return false;
    State = MoveTemp(Candidate);
    OutError = FText::GetEmpty();
    return true;
}

bool RunPveDifficulty::Validate(const FRunTargetState& State, const FRunProgressView& Progress, FText& OutError)
{
    OutError = NSLOCTEXT("RunPveDifficulty", "InvalidState", "저장된 PvE 난이도 규칙·선택 기록·전투 배율이 진행 상태와 일치하지 않습니다.");
    if (State.PveDifficulty.SchemaVersion == 0)
    {
        if (!RunPveDifficultyInternal::Empty(State.PveDifficulty)) return false;
        OutError = FText::GetEmpty();
        return true;
    }
    if (!RunPveDifficultyInternal::ValidPolicy(State) || Progress.Nodes.Num() != State.GetRouteNodeCount() || Progress.CompletedNodes.Num() > Progress.Nodes.Num()) return false;
    int32 ExpectedSelections = (Progress.CompletedNodes.Num() + 1) / 2;
    if (Progress.Phase == ERunPhase::Preparing || Progress.Phase == ERunPhase::Combat || Progress.Phase == ERunPhase::Defeat)
    {
        const int32 CurrentIndex = Progress.Nodes.IndexOfByPredicate([&Progress](const FRunNodeDefinition& Node) { return Node.NodeId == Progress.CurrentNode; });
        if (CurrentIndex == INDEX_NONE || CurrentIndex != Progress.CompletedNodes.Num()) return false;
        if (CurrentIndex % 2 == 0) ++ExpectedSelections;
    }
    if (State.PveDifficulty.SelectedTags.Num() != ExpectedSelections) return false;
    OutError = FText::GetEmpty();
    return true;
}

RunPveDifficulty::FAttackTuning RunPveDifficulty::GetAttackTuning(const FRunTargetState& State, int32 CombatIndex, int32 EnemyCount)
{
    if (RunNoonDuel::Participant(State, CombatIndex).IsValid()) return {1.f, 1.f, 0.f, RunNoonDuel::Delay(State, CombatIndex, false), RunNoonDuel::Delay(State, CombatIndex, true)};
    if (RunCompanions::IsTrial(State, CombatIndex)) return {RunDragonTrial::DamageScale(State, CombatIndex), 1.f, 0.f};
    if (State.LevelDesign.QuestVersion < 2
        || !RunPveDifficultyInternal::ValidCombatIndex(State, CombatIndex)
        || !State.PveDifficulty.SelectedTags.IsValidIndex(CombatIndex / 2)) return {};
    const FGameplayTag Selected = State.PveDifficulty.SelectedTags[CombatIndex / 2];
    const int32 Card = State.PveDifficulty.Rules.IndexOfByPredicate([Selected](const FRunPveDifficultyRule& Rule) { return Rule.DifficultyTag == Selected; });
    if (Card == INDEX_NONE) return {};
    const int32 Stage = State.GetGroupIndex(CombatIndex);
    if (State.LevelDesign.UsesSquads())
    {
        const FRunSquadScale* Scale = RunLevelDesign::FindSquadScale(State.LevelDesign, Stage, Card);
        if (!Scale || !FMath::IsWithinInclusive(EnemyCount, 1, CombatRoundRules::MaxPveEnemies)) return {};
        const float Extra = Scale->BaseCount - 2.f;
        if (State.Gladiators.IsOpen(CombatIndex)) return {Scale->DamageScale * (1.2f + 0.15f * Extra) * (1.f + 0.1f * State.Gladiators.ExtraWins()), 0.75f - 0.1f * Extra, 0.f};
        const bool bHigh = Selected == TAG_PveDifficultyHigh;
        switch (RunPveDifficultyInternal::FormationForCount(EnemyCount))
        {
        case ERunPveFormation::Elite: return {Scale->DamageScale * (1.2f + 0.15f * Extra), 0.75f - 0.1f * Extra, 0.f};
        case ERunPveFormation::Swarm: return {Scale->DamageScale * 1.25f * Scale->BaseCount * (bHigh ? 1.f : FMath::Min(1.f, 8.f / EnemyCount)) / EnemyCount, 1.1f, 0.14f};
        default: return {Scale->DamageScale * (bHigh ? 1.f : 2.f / EnemyCount), 1.f, 0.f};
        }
    }
    const ERunPveFormation Formation = RunLevelDesign::FormationForCard(State.LevelDesign, CombatIndex, Card);
    const int32 BaseCount = State.Groups[Stage].EnemyRoster.Num();
    if (!FMath::IsWithinInclusive(BaseCount, 2, 4)) return {};
    const FRunPveDifficultyRule& Rule = State.PveDifficulty.Rules[Card];
    const bool bBudget = Rule.UsesPartyBudget();
    const float Damage = Rule.DamageScaleByGroup.IsValidIndex(Stage) ? Rule.DamageScaleByGroup[Stage] : 1.f;
    const float PerMonster = Damage * (bBudget ? 2.f / BaseCount : 1.f);

    // Use the starting roster throughout the fight. Losses reduce swarm pressure without buffing survivors.
    // 전투 내내 최초 편성을 기준으로 삼아 무리가 줄어도 남은 개체의 공격력은 오르지 않습니다.
    if (Formation == ERunPveFormation::Swarm && FMath::IsWithinInclusive(EnemyCount, 5, CombatRoundRules::MaxPveEnemies))
    {
        const float Coverage = bBudget ? FMath::Min(1.f, 8.f / EnemyCount) : 1.f;
        return {PerMonster * 1.25f * BaseCount * Coverage / EnemyCount, 1.1f, 0.14f};
    }
    if (Formation == ERunPveFormation::Elite && EnemyCount == 1)
    {
        const int32 Extra = BaseCount - 2;
        const float Charge = 0.75f - 0.1f * Extra;
        const float Power = bBudget ? 1.2f : 1.2f + 0.15f * Extra;
        return {Damage * Power, Charge, 0.f};
    }
    return {PerMonster, 1.f, 0.f};
}

bool RunPveDifficulty::Resolve(const FRunTargetState& State, int32 CombatIndex, TArray<FRunMonsterDefinition>& OutRoster, TArray<int32>& OutGoldChoices, FText& OutError)
{
    OutError = NSLOCTEXT("RunPveDifficulty", "InvalidSelection", "해당 PvE에 확정된 난이도 또는 저장된 편성·보상 배율이 올바르지 않습니다.");
    if (!RunPveDifficultyInternal::ValidCombatIndex(State, CombatIndex)) return false;
    if (RunCompanions::IsTrial(State, CombatIndex))
    {
        if (GetSelectedTag(State, CombatIndex) != GetLowTag() || !RunCompanions::BuildTrial(State, CombatIndex, OutRoster)) return false;
        OutGoldChoices = {0, 0, 0};
        OutError = FText::GetEmpty();
        return true;
    }
    // The selection is recorded per tier, while a tier past the frozen groups takes the last group's content.
    // 선택은 구간마다 기록하고 고정한 묶음을 넘는 구간은 마지막 묶음의 내용을 씁니다.
    const int32 GroupIndex = State.GetGroupIndex(CombatIndex);
    const FTargetRunGroup& Group = State.Groups[GroupIndex];
    if (State.PveDifficulty.SchemaVersion == 0)
    {
        if (!RunPveDifficultyInternal::Empty(State.PveDifficulty)) return false;
        OutRoster = Group.EnemyRoster;
        OutGoldChoices = Group.GoldChoices;
    }
    else
    {
        if (!RunPveDifficultyInternal::ValidPolicy(State) || !State.PveDifficulty.SelectedTags.IsValidIndex(CombatIndex / 2)) return false;
        const FGameplayTag Selected = State.PveDifficulty.SelectedTags[CombatIndex / 2];
        const int32 Card = State.PveDifficulty.Rules.IndexOfByPredicate([Selected](const FRunPveDifficultyRule& Entry) { return Entry.DifficultyTag == Selected; });
        TArray<FTargetRunGroup> Quests;
        if (Card == INDEX_NONE) return false;
        bool bLeader = false;
        FRunPveDifficultyOffer Offer;
        if (State.LevelDesign.UsesSquads())
        {
            if (!RunPveDifficultyInternal::ResolveSquad(State, CombatIndex, Card, Offer, OutGoldChoices)) return false;
        }
        else
        {
            if (State.LevelDesign.QuestVersion != 0 && !RunLevelDesign::BuildQuestGroups(State, CombatIndex, Quests, &bLeader)) return false;
            const FTargetRunGroup& SelectedGroup = Quests.IsEmpty() ? Group : Quests[Card];
            if (!RunPveDifficultyInternal::ResolveCard(State, CombatIndex, Card, SelectedGroup, bLeader, Offer, OutGoldChoices)) return false;
        }
        OutRoster = MoveTemp(Offer.EnemyRoster);
    }
    OutError = FText::GetEmpty();
    return true;
}

bool RunPveDifficulty::ResolveArena(const FRunTargetState& State, int32 CombatIndex, FName& OutArenaId, FText& OutError)
{
    OutError = NSLOCTEXT("RunPveDifficulty", "InvalidArena", "저장된 PvE 전투 무대 또는 확정된 난이도를 해석할 수 없습니다.");
    if (State.SchemaVersion != 1 || State.Groups.Num() != RunPveDifficultyInternal::GroupCount || CombatIndex < 0 || CombatIndex >= State.GetRouteNodeCount()) return false;
    if (State.PveDifficulty.SchemaVersion == 0)
    {
        if (!RunPveDifficultyInternal::Empty(State.PveDifficulty)) return false;
    }
    else
    {
        if (!RunPveDifficultyInternal::ValidPolicy(State)) return false;
        if (CombatIndex % 2 == 0)
        {
            if (!State.PveDifficulty.SelectedTags.IsValidIndex(CombatIndex / 2)) return false;
            const FGameplayTag Selected = State.PveDifficulty.SelectedTags[CombatIndex / 2];
            const FRunPveDifficultyRule* Rule = State.PveDifficulty.Rules.FindByPredicate([Selected](const FRunPveDifficultyRule& Entry) { return Entry.DifficultyTag == Selected; });
            if (!Rule) return false;
            OutArenaId = Rule->ArenaId;
            OutError = FText::GetEmpty();
            return true;
        }
    }
    OutArenaId = NAME_None;
    OutError = FText::GetEmpty();
    return true;
}

bool RunPveDifficulty::BuildOffers(const FRunTargetState& State, int32 CombatIndex, TArray<FRunPveDifficultyOffer>& OutOffers, FText& OutError)
{
    OutError = NSLOCTEXT("RunPveDifficulty", "InvalidOffers", "PvE 난이도 선택지를 구성할 수 없습니다.");
    if (!RunPveDifficultyInternal::ValidCombatIndex(State, CombatIndex) || !RunPveDifficultyInternal::ValidPolicy(State)) return false;
    TArray<FRunPveDifficultyOffer> Offers;
    if (RunCompanions::IsTrial(State, CombatIndex))
    {
        FRunPveDifficultyOffer& Trial = Offers.AddDefaulted_GetRef();
        if (!RunCompanions::BuildTrial(State, CombatIndex, Trial.EnemyRoster)) return false;
        Trial.EnemyCount = Trial.EnemyRoster.Num();
        for (const auto& Enemy : Trial.EnemyRoster) Trial.TotalEnemyHP += Enemy.MaxHP;
        Trial.DifficultyTag = GetLowTag();
        Trial.ArenaId = State.PveDifficulty.Rules[0].ArenaId;
        Trial.DisplayName = FText::FromString(RunCompanions::IsMimic(State, CombatIndex) ? TEXT("미믹") : TEXT("용의 시련"));
        Trial.TrialHeading = FText::FromString(RunCompanions::IsMimic(State, CombatIndex) ? TEXT("미믹 · 승리 시 보라색 장비 1점") : TEXT("용의 시련"));
        if (RunNoonDuel::Participant(State, CombatIndex).IsValid())
        {
            Trial.DisplayName = FText::FromString(TEXT("정오의 결투"));
            Trial.TrialHeading = RunNoonDuel::Reveal(State, CombatIndex);
        }
        OutOffers = MoveTemp(Offers);
        OutError = FText::GetEmpty();
        return true;
    }
    const int32 GroupIndex = State.GetGroupIndex(CombatIndex);
    TArray<FTargetRunGroup> Quests;
    bool bLeader = false;
    const bool bSquads = State.LevelDesign.UsesSquads();
    if (State.LevelDesign.UsesSpeciesDraw() && !RunLevelDesign::BuildQuestGroups(State, CombatIndex, Quests, &bLeader)) return false;
    for (const FRunPveDifficultyRule& Rule : State.PveDifficulty.Rules)
    {
        if (!RunGladiators::Allows(State, CombatIndex, Rule.DifficultyTag)) continue;
        const FTargetRunGroup& Group = Quests.IsEmpty() ? State.Groups[GroupIndex] : Quests[Offers.Num()];
        TArray<int32> Gold;
        FRunPveDifficultyOffer Offer;
        if (bSquads)
        {
            int32 Card = Offers.Num();
            if (State.Gladiators.IsOpen(CombatIndex))
            {
                Card = State.Gladiators.Card();
                Offer.GladiatorRound = State.Gladiators.Wins() + 1;
                if (!State.Gladiators.Results.IsEmpty()) Offer.LastGladiatorGold = State.Gladiators.Results.Last().Gold;
            }
            if (!RunPveDifficultyInternal::ResolveSquad(State, CombatIndex, Card, Offer, Gold)) return false;
        }
        else if (!RunPveDifficultyInternal::ResolveCard(State, CombatIndex, Offers.Num(), Group, bLeader, Offer, Gold)) return false;
        Offer.DifficultyTag = Rule.DifficultyTag;
        Offer.DisplayName = Rule.DisplayName;
        Offer.ArenaId = Rule.ArenaId;
        Offer.SpeedScale = Rule.SpeedScale;
        Offer.GoldScale = Rule.GoldScale;
        Offer.EnemyCount = Offer.EnemyRoster.Num();
        Offer.EnemyStatuses = RunLevelDesign::GetTownEnemyStatuses(State, CombatIndex, Rule.DifficultyTag);
        Offer.GoldMin = Gold[0];
        Offer.GoldMax = Gold[0];
        for (int32 Value : Gold)
        {
            Offer.GoldMin = FMath::Min(Offer.GoldMin, Value);
            Offer.GoldMax = FMath::Max(Offer.GoldMax, Value);
        }
        Offers.Add(MoveTemp(Offer));
    }
    OutOffers = MoveTemp(Offers);
    OutError = FText::GetEmpty();
    return true;
}
