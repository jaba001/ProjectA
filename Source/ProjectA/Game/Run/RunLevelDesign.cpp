#include "Game/Run/RunLevelDesign.h"
#include "Types/ProjectARandom.h"

#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/TargetRunTypes.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunPveDifficultyTypes.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NativeGameplayTags.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/GameplayTagCandidateSelection.h"
#include "Types/ProjectACsv.h"
#include "Types/ProjectATextValidation.h"
#include "Unit/EnemyUnit.h"
#include "Unit/UnitDataRules.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_LevelMonster, "Monster");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownMonster, "Monster.Origin.Town");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_LevelForest, "Monster.Region.Forest");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_LevelSwamp, "Monster.Region.Swamp");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_LevelCave, "Monster.Region.Cave");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_LevelSnow, "Monster.Region.Snow");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_LevelCommon, "Monster.Role.Common");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_LevelSkirmisher, "Monster.Role.Skirmisher");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_LevelBrute, "Monster.Role.Brute");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_LevelBoss, "Monster.Role.Boss");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_LevelDevelopment, "Monster.Development");

namespace
{
    constexpr int32 GroupCount = 10;
    constexpr int32 MaximumLevelDesignCatalogSize = 1024;

    constexpr const TCHAR* MonsterStatsFile = TEXT("MONSTER_STATS.csv");
    constexpr const TCHAR* MonsterWeightsFile = TEXT("MONSTER_SPAWN_PROBABILITIES.csv");
    constexpr const TCHAR* MonsterEncountersFile = TEXT("MONSTER_ENCOUNTERS.csv");
    constexpr const TCHAR* MonsterQuestWeightsFile = TEXT("MONSTER_QUEST_WEIGHTS.csv");
    constexpr const TCHAR* TownSquadsFile = TEXT("TOWN_SQUADS.csv");
    constexpr const TCHAR* TownSquadScalingFile = TEXT("TOWN_SQUAD_SCALING.csv");
    constexpr const TCHAR* TownEnemyStatusesFile = TEXT("TOWN_ENEMY_STATUSES.csv");

    // Number columns here take no surrounding spaces; the shared parser holds the grammar and range.
    // 이 표의 숫자 열은 앞뒤 공백을 허용하지 않으며 문법과 범위는 공통 파서가 맡습니다.
    bool ParseFloat(const TCHAR* Text, float& OutValue)
    {
        return ProjectACsv::ParseUnsignedFloat(Text, OutValue);
    }

    bool ParseInt(const TCHAR* Text, int32& OutValue)
    {
        return ProjectACsv::ParseUnsignedInt(Text, OutValue);
    }

    bool ValidPath(const FSoftObjectPath& Path, bool bClass)
    {
        const FString Value = Path.ToString();
        if (!Path.IsValid() || !Path.GetSubPathUtf8String().IsEmpty() || !ProjectATextValidation::IsPrintableText(Value, 512) || !FPackageName::IsValidObjectPath(Value)) return false;
        if (bClass && Value.StartsWith(TEXT("/Script/ProjectA."))) return true;
        return Value.StartsWith(TEXT("/Game/")) && (!bClass || Value.EndsWith(TEXT("_C")));
    }

    bool ParseTags(const TCHAR* Text, FGameplayTagContainer& OutTags)
    {
        const FString Value(Text);
        return ProjectATextValidation::IsPrintableText(Value, 1024, true) && GameplayTagCandidateSelection::ParseTagList(Value, OutTags);
    }

    bool ParseMonsterSkills(const FString& Value, FRunMonsterDefinition& Monster)
    {
        TArray<FString> Paths;
        Value.ParseIntoArray(Paths, TEXT("|"), false);
        if (Paths.IsEmpty() || Paths.Num() > 2) return false;
        for (const FString& Path : Paths)
        {
            if (!Path.StartsWith(TEXT("/Game/")) || !FPackageName::IsValidObjectPath(Path)) return false;
            const FSoftObjectPath SkillPath(Path);
            if (!ValidPath(SkillPath, false)) return false;
            if (Monster.Skill.IsNull()) Monster.Skill = SkillPath;
            else Monster.ExtraSkill = SkillPath;
        }
        return Monster.Skill != Monster.ExtraSkill;
    }

    bool ValidQuery(const FGameplayTagQuery& Query)
    {
        for (const FGameplayTag Tag : Query.GetGameplayTagArray()) if (!Tag.IsValid()) return false;
        return true;
    }

    int32 EncounterCount(int32 Count, const FRunLevelDesignState& Policy)
    {
        if (Policy.bFixedPartyBalance) return Count;
        return (Count * Policy.PartySize + 3) / 4;
    }

    bool ScaleMonster(const FRunMonsterDefinition& Original, const FRunLevelRule& Rule, const FRunLevelDesignState& Policy, FRunMonsterDefinition& OutMonster)
    {
        double HP = static_cast<double>(Original.MaxHP) * Rule.HPScale;
        if (!Policy.bFixedPartyBalance) HP *= 0.4 + 0.15 * Policy.PartySize;
        const double Speed = static_cast<double>(Original.Speed) * Rule.SpeedScale;
        if (!FMath::IsFinite(HP) || HP <= 0.0 || HP > UnitDataRules::MaxStatValue || !FMath::IsFinite(Speed) || Speed < 0.0 || Speed > UnitDataRules::MaxStatValue) return false;
        OutMonster = Original;
        OutMonster.MaxHP = FMath::CeilToFloat(static_cast<float>(HP));
        OutMonster.Speed = static_cast<float>(Speed);
        return UnitDataRules::IsValidMaxHP(OutMonster.MaxHP) && UnitDataRules::IsValidSpeed(OutMonster.Speed);
    }

    constexpr int32 QuestCardCount = 3;
    constexpr int32 FixedOpeningVersion = 4;
    constexpr int32 HotSpringPoolVersion = 5;
    constexpr int32 HotSpringMaxKinds = 3;
    constexpr int32 HotSpringEliteKinds = 2;
    constexpr int32 HotSpringPoolSize = (QuestCardCount - 1) * HotSpringMaxKinds + HotSpringEliteKinds;

    bool UsesFixedOpening(const FRunLevelDesignState& Policy, int32 CombatIndex)
    {
        return Policy.UsesSpeciesDraw() && Policy.QuestVersion >= FixedOpeningVersion && CombatIndex == 0;
    }

    TArray<FGameplayTag> DifficultyTags()
    {
        return {RunPveDifficulty::GetLowTag(), RunPveDifficulty::GetMediumTag(), RunPveDifficulty::GetHighTag()};
    }

    bool ValidEnemyStatus(const FRunTownEnemyStatus& Entry)
    {
        return Entry.TownTag.IsValid()
            && DifficultyTags().Contains(Entry.DifficultyTag)
            && CombatStatusRules::IsSupportedStatus(Entry.StatusTag)
            && FMath::IsWithinInclusive(Entry.Value, 1, 9999)
            && FMath::IsFinite(Entry.IntervalSeconds)
            && Entry.IntervalSeconds > 0.f;
    }

    bool ValidSquads(const FRunTargetState& State, FText* OutError = nullptr)
    {
        const FRunLevelDesignState& Policy = State.LevelDesign;
        const auto Reject = [OutError](const FString& Reason)
        {
            if (OutError) *OutError = FText::FromString(Reason);
            return false;
        };
        if (!Policy.QuestWeights.IsEmpty()
            || !State.IsTownRun()
            || Policy.Rules.Num() != GroupCount
            || State.PveDifficulty.Rules.Num() != QuestCardCount
            || Policy.SquadScales.Num() != GroupCount * QuestCardCount) return Reject(TEXT("마을 스쿼드의 구간 배율 또는 마을 정보가 올바르지 않습니다."));
        for (const FRunSquadScale& Scale : Policy.SquadScales)
        {
            if (!UnitDataRules::IsValidMaxHP(Scale.TotalHP)
                || FMath::TruncToFloat(Scale.TotalHP) != Scale.TotalHP
                || Scale.TotalHP < CombatRoundRules::MaxPveEnemies
                || !FMath::IsFinite(Scale.DamageScale)
                || Scale.DamageScale <= 0.f
                || Scale.DamageScale > 1.f
                || !FMath::IsFinite(Scale.BaseCount)
                || Scale.BaseCount < 2.f
                || Scale.BaseCount > 4.f) return Reject(TEXT("마을 스쿼드의 구간 배율이 허용 범위를 벗어났습니다."));
        }
        const TArray<FGameplayTag> Difficulties = DifficultyTags();
        TSet<TPair<FGameplayTag, int32>> Numbers;
        TMap<TPair<FGameplayTag, FGameplayTag>, uint32> Covered;
        TMap<FGameplayTag, uint32> TownStages;
        TSet<FName> Active;
        for (const FRunTownDefinition& Town : State.Towns)
        {
            uint32 Mask = 0;
            for (int32 Group = 0; Group < GroupCount; ++Group)
            {
                if (Town.VisitTags.IsEmpty() || Town.VisitTags.HasTagExact(RunTownLayout::GetVisitTag(Group + 1))) Mask |= 1u << Group;
            }
            TownStages.Add(Town.TownTag, Mask);
        }
        for (const FRunMonsterDefinition& Monster : Policy.Catalog) if (Monster.Weight > 0.f) Active.Add(Monster.MonsterId);
        for (const FRunTownSquad& Squad : Policy.Squads)
        {
            const FString Label = FString::Printf(TEXT("%s %d번 스쿼드"), *Squad.TownTag.ToString(), Squad.Number);
            if (!TownStages.Contains(Squad.TownTag)
                || !Difficulties.Contains(Squad.DifficultyTag)
                || Squad.Number < 1
                || !FMath::IsFinite(Squad.Weight)
                || Squad.Weight <= 0.f
                || Squad.Members.IsEmpty()) return Reject(Label + TEXT("의 마을·난이도·번호·가중치가 올바르지 않습니다."));
            const TPair<FGameplayTag, int32> Number(Squad.TownTag, Squad.Number);
            if (Numbers.Contains(Number)) return Reject(Label + TEXT("의 번호가 중복됩니다."));
            Numbers.Add(Number);
            int32 Total = 0;
            TSet<FName> Kinds;
            for (const FRunSquadMember& Member : Squad.Members)
            {
                if (!Active.Contains(Member.MonsterId) || Kinds.Contains(Member.MonsterId)) return Reject(Label + TEXT("에 출전할 수 없거나 중복된 몬스터가 있습니다: ") + Member.MonsterId.ToString());
                if (!FMath::IsWithinInclusive(Member.Count, 1, CombatRoundRules::MaxPveEnemies)) return Reject(Label + TEXT("의 마릿수가 올바르지 않습니다."));
                Kinds.Add(Member.MonsterId);
                Total += Member.Count;
            }
            if (Total > CombatRoundRules::MaxPveEnemies) return Reject(Label + TEXT("의 총 마릿수가 최대치를 넘습니다."));
            const uint32 Allowed = TownStages.FindChecked(Squad.TownTag);
            if ((Squad.StageMask & ~Allowed) != 0) return Reject(Label + TEXT("의 출전 구간이 마을 방문 범위를 벗어났습니다."));
            Covered.FindOrAdd({Squad.TownTag, Squad.DifficultyTag}) |= Squad.StageMask == 0 ? Allowed : Squad.StageMask;
        }
        for (const auto& Entry : TownStages)
        {
            for (const FGameplayTag Difficulty : Difficulties)
            {
                if (Covered.FindRef({Entry.Key, Difficulty}) != Entry.Value) return Reject(TEXT("방문 가능한 모든 구간에 하·중·상 편성이 필요합니다."));
            }
        }
        for (int32 Index = 0; Index < Policy.EnemyStatuses.Num(); ++Index)
        {
            const FRunTownEnemyStatus& Entry = Policy.EnemyStatuses[Index];
            if (!TownStages.Contains(Entry.TownTag) || !ValidEnemyStatus(Entry)) return Reject(TEXT("마을 적 상태이상의 마을·난이도·상태·수치가 올바르지 않습니다."));
            for (int32 Other = 0; Other < Index; ++Other)
            {
                const FRunTownEnemyStatus& Previous = Policy.EnemyStatuses[Other];
                if (Previous.TownTag == Entry.TownTag
                    && Previous.DifficultyTag == Entry.DifficultyTag
                    && Previous.StatusTag == Entry.StatusTag) return Reject(TEXT("마을 적 상태이상의 같은 난이도에 같은 상태가 중복됩니다."));
            }
        }
        return true;
    }

    bool ParseSquadMembers(const FString& Value, TArray<FRunSquadMember>& OutMembers)
    {
        TArray<FString> Entries;
        Value.ParseIntoArray(Entries, TEXT("|"), false);
        for (const FString& Entry : Entries)
        {
            FString Id;
            FString Count;
            if (!Entry.Split(TEXT(":"), &Id, &Count) || !ProjectATextValidation::IsAsciiIdentifier(Id)) return false;
            FRunSquadMember& Member = OutMembers.AddDefaulted_GetRef();
            Member.MonsterId = FName(Id);
            if (!ParseInt(*Count, Member.Count)) return false;
        }
        return !OutMembers.IsEmpty();
    }

    bool ParseSquads(FString Text, const TArray<FRunTownDefinition>& Towns, TArray<FRunTownSquad>& OutSquads, FText& OutError)
    {
        const FCsvParser Parser(MoveTemp(Text));
        const FCsvParser::FRows& Rows = Parser.GetRows();
        const TCHAR* Headers[] = {TEXT("마을 태그"), TEXT("번호"), TEXT("난이도 태그"), TEXT("몬스터 편성"), TEXT("가중치"), TEXT("출전 구간")};
        if (Rows.Num() < 2 || Rows.Num() > MaximumLevelDesignCatalogSize || !ProjectACsv::HasExactHeader(Rows, Headers)) return false;
        for (int32 Index = 1; Index < Rows.Num(); ++Index)
        {
            const TArray<const TCHAR*>& Row = Rows[Index];
            OutError = FText::FromString(FString::Printf(TEXT("%s %d행의 스쿼드를 확인하세요."), TownSquadsFile, Index + 1));
            FRunTownSquad Squad;
            if (Row.Num() != UE_ARRAY_COUNT(Headers)
                || !ParseInt(Row[1], Squad.Number)
                || !ParseSquadMembers(Row[3], Squad.Members)
                || !ParseFloat(Row[4], Squad.Weight)) return false;
            if (*Row[5])
            {
                TArray<FString> Stages;
                FString(Row[5]).ParseIntoArray(Stages, TEXT("|"), false);
                for (const FString& Stage : Stages)
                {
                    int32 Visit = 0;
                    if (!ParseInt(*Stage, Visit) || !FMath::IsWithinInclusive(Visit, 1, GroupCount)) return false;
                    const uint32 Bit = 1u << (Visit - 1);
                    if ((Squad.StageMask & Bit) != 0) return false;
                    Squad.StageMask |= Bit;
                }
            }
            Squad.TownTag = FGameplayTag::RequestGameplayTag(FName(Row[0]), false);
            Squad.DifficultyTag = FGameplayTag::RequestGameplayTag(FName(Row[2]), false);
            if (!Squad.TownTag.IsValid() || !Squad.DifficultyTag.IsValid()) return false;
            // A zero weight keeps the row on file but out of play, as do rows of inactive towns.
            // 가중치 0과 비활성 마을의 행은 표에만 남기고 게임에는 쓰지 않습니다.
            if (Squad.Weight > 0.f && Towns.ContainsByPredicate([&Squad](const FRunTownDefinition& Town) { return Town.TownTag == Squad.TownTag; })) OutSquads.Add(MoveTemp(Squad));
        }
        return true;
    }

    bool ParseEnemyStatuses(FString Text, const TArray<FRunTownDefinition>& Towns, TArray<FRunTownEnemyStatus>& OutStatuses, FText& OutError)
    {
        const FCsvParser Parser(MoveTemp(Text));
        const FCsvParser::FRows& Rows = Parser.GetRows();
        const TCHAR* Headers[] = {TEXT("마을 태그"), TEXT("난이도 태그"), TEXT("상태 태그"), TEXT("수치"), TEXT("간격(초)"), TEXT("비고")};
        if (Rows.IsEmpty() || Rows.Num() > MaximumLevelDesignCatalogSize || !ProjectACsv::HasExactHeader(Rows, Headers)) return false;
        const FGameplayTag Theme = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme"));
        for (int32 Index = 1; Index < Rows.Num(); ++Index)
        {
            const TArray<const TCHAR*>& Row = Rows[Index];
            OutError = FText::FromString(FString::Printf(TEXT("%s %d행의 상태이상을 확인하세요."), TownEnemyStatusesFile, Index + 1));
            FRunTownEnemyStatus Entry;
            if (Row.Num() != UE_ARRAY_COUNT(Headers)
                || !ParseInt(Row[3], Entry.Value)
                || !ParseFloat(Row[4], Entry.IntervalSeconds)
                || !ProjectATextValidation::IsPrintableText(Row[5], 2048, true)) return false;
            Entry.TownTag = FGameplayTag::RequestGameplayTag(FName(Row[0]), false);
            Entry.DifficultyTag = FGameplayTag::RequestGameplayTag(FName(Row[1]), false);
            Entry.StatusTag = FGameplayTag::RequestGameplayTag(FName(Row[2]), false);
            if (!ValidEnemyStatus(Entry)
                || !Entry.TownTag.MatchesTag(Theme)
                || Entry.TownTag == Theme) return false;
            // Rows of inactive towns stay on file but out of play, like their squads.
            // 비활성 마을의 행은 스쿼드처럼 표에만 남기고 게임에는 쓰지 않습니다.
            if (Towns.ContainsByPredicate([&Entry](const FRunTownDefinition& Town) { return Town.TownTag == Entry.TownTag; })) OutStatuses.Add(MoveTemp(Entry));
        }
        return true;
    }

    bool ParseSquadScales(FString Text, TArray<FRunSquadScale>& OutScales, FText& OutError)
    {
        const FCsvParser Parser(MoveTemp(Text));
        const FCsvParser::FRows& Rows = Parser.GetRows();
        const TCHAR* Headers[] = {TEXT("묶음"), TEXT("난이도 태그"), TEXT("HP 합"), TEXT("피해 배율"), TEXT("편성 기준")};
        const TArray<FGameplayTag> Difficulties = DifficultyTags();
        if (Rows.Num() != GroupCount * QuestCardCount + 1 || !ProjectACsv::HasExactHeader(Rows, Headers)) return false;
        for (int32 Index = 1; Index < Rows.Num(); ++Index)
        {
            const TArray<const TCHAR*>& Row = Rows[Index];
            OutError = FText::FromString(FString::Printf(TEXT("%s %d행의 배율을 확인하세요."), TownSquadScalingFile, Index + 1));
            FRunSquadScale& Scale = OutScales.AddDefaulted_GetRef();
            int32 Stage = 0;
            if (Row.Num() != UE_ARRAY_COUNT(Headers)
                || !ParseInt(Row[0], Stage)
                || Stage != (Index - 1) / QuestCardCount + 1
                || Difficulties[(Index - 1) % QuestCardCount].ToString() != Row[1]
                || !ParseFloat(Row[2], Scale.TotalHP)
                || !ParseFloat(Row[3], Scale.DamageScale)
                || !ParseFloat(Row[4], Scale.BaseCount)) return false;
        }
        return true;
    }

    bool ValidQuestWeights(const FRunTargetState& State)
    {
        const FRunLevelDesignState& Policy = State.LevelDesign;
        if (Policy.UsesSquads()) return ValidSquads(State);
        if (!Policy.Squads.IsEmpty()
            || !Policy.SquadScales.IsEmpty()
            || !Policy.EnemyStatuses.IsEmpty()) return false;
        if (Policy.QuestVersion == 0) return Policy.QuestWeights.IsEmpty();
        if (!FMath::IsWithinInclusive(Policy.QuestVersion, 1, HotSpringPoolVersion)
            || Policy.QuestWeights.Num() != Policy.Catalog.Num()
            || Policy.Rules.Num() != GroupCount
            || !State.IsTownRun()
            || State.PveDifficulty.Rules.Num() != QuestCardCount) return false;
        const FGameplayTag Theme = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme"));
        const FGameplayTag HotSpring = RunTownLayout::GetHotSpringTownTag();
        int32 HotSpringCandidates = 0;
        FGameplayTagContainer OpeningCards;
        for (int32 Index = 0; Index < Policy.Catalog.Num(); ++Index)
        {
            const FRunQuestMonsterWeight& Entry = Policy.QuestWeights[Index];
            if (Entry.MonsterId != Policy.Catalog[Index].MonsterId
                || Entry.StageWeights.Num() != GroupCount
                || !FMath::IsFinite(Entry.TownScale)
                || Entry.TownScale < 1.f) return false;
            if (RunLevelDesign::IsTownExclusive(Policy.Catalog[Index]) && Entry.PreferredTowns.Num() != 1) return false;
            for (FGameplayTag Town : Entry.PreferredTowns)
            {
                if (!Town.MatchesTag(Theme) || Town == Theme) return false;
            }
            for (float Weight : Entry.StageWeights)
            {
                const float Maximum = Weight * Entry.TownScale * Policy.Catalog[Index].Weight;
                if (!FMath::IsFinite(Maximum) || Weight < 0.f) return false;
            }
            if (Policy.QuestVersion >= HotSpringPoolVersion && Entry.PreferredTowns.HasTagExact(HotSpring))
            {
                const float Weight = Entry.TownScale * Policy.Catalog[Index].Weight;
                if (!FMath::IsFinite(Weight) || Weight <= 0.f) return false;
                ++HotSpringCandidates;
            }
            if (Policy.QuestVersion < FixedOpeningVersion) continue;
            if (Entry.StageWeights[0] == 0.f)
            {
                if (Entry.OpeningDifficulty.IsValid() || Entry.OpeningCount != 0) return false;
                continue;
            }
            const FRunMonsterDefinition& Monster = Policy.Catalog[Index];
            if (!Entry.OpeningDifficulty.IsValid()
                || OpeningCards.HasTagExact(Entry.OpeningDifficulty)
                || !Entry.PreferredTowns.HasTagExact(RunTownLayout::GetBasicTownTag())
                || Monster.Weight <= 0.f
                || !Policy.Rules[0].EnemyQuery.Matches(Monster.Tags)
                || (Entry.OpeningCount != 1 && !FMath::IsWithinInclusive(Entry.OpeningCount, 5, CombatRoundRules::MaxPveEnemies))) return false;
            OpeningCards.AddTag(Entry.OpeningDifficulty);
        }
        if (Policy.QuestVersion >= HotSpringPoolVersion && HotSpringCandidates != HotSpringPoolSize) return false;
        if (Policy.QuestVersion >= FixedOpeningVersion)
        {
            if (OpeningCards.Num() != QuestCardCount || !Policy.Rules[0].LeaderQuery.IsEmpty()) return false;
            for (const FRunPveDifficultyRule& Rule : State.PveDifficulty.Rules)
            {
                if (!OpeningCards.HasTagExact(Rule.DifficultyTag)) return false;
            }
        }
        return true;
    }

    bool ParseQuestWeights(FString Text, FRunLevelDesignState& Policy, FText& OutError)
    {
        const FCsvParser Parser(MoveTemp(Text));
        const FCsvParser::FRows& Rows = Parser.GetRows();
        const TCHAR* Headers[] =
        {
            TEXT("몬스터 ID"), TEXT("1구간"), TEXT("2구간"), TEXT("3구간"), TEXT("4구간"), TEXT("5구간"), TEXT("6구간"), TEXT("7구간"),
            TEXT("8구간"), TEXT("9구간"), TEXT("10구간"), TEXT("선호 마을 태그"), TEXT("마을 배율"), TEXT("첫 마을 난이도 태그"), TEXT("첫 마을 마릿수")
        };
        if (Rows.Num() != Policy.Catalog.Num() + 1 || !ProjectACsv::HasExactHeader(Rows, Headers)) return false;
        Policy.QuestWeights.SetNum(Policy.Catalog.Num());
        for (int32 Index = 1; Index < Rows.Num(); ++Index)
        {
            const TArray<const TCHAR*>& Row = Rows[Index];
            if (Row.Num() != UE_ARRAY_COUNT(Headers) || !ProjectATextValidation::IsAsciiIdentifier(Row[0])) return false;
            const FName Id(Row[0]);
            const int32 Slot = Policy.Catalog.IndexOfByPredicate([Id](const FRunMonsterDefinition& Monster) { return Monster.MonsterId == Id; });
            if (Slot == INDEX_NONE || !Policy.QuestWeights[Slot].MonsterId.IsNone()) return false;
            FRunQuestMonsterWeight& Entry = Policy.QuestWeights[Slot];
            Entry.MonsterId = Id;
            for (int32 Group = 0; Group < GroupCount; ++Group)
            {
                if (!ParseFloat(Row[Group + 1], Entry.StageWeights.AddDefaulted_GetRef()))
                {
                    OutError = ProjectACsv::MakeNumberError(MonsterQuestWeightsFile, Rows, Index, Group + 1);
                    return false;
                }
            }
            if (!ParseTags(Row[GroupCount + 1], Entry.PreferredTowns)) return false;
            if (!ParseFloat(Row[GroupCount + 2], Entry.TownScale))
            {
                OutError = ProjectACsv::MakeNumberError(MonsterQuestWeightsFile, Rows, Index, GroupCount + 2);
                return false;
            }
            if (*Row[GroupCount + 3])
            {
                Entry.OpeningDifficulty = FGameplayTag::RequestGameplayTag(FName(Row[GroupCount + 3]), false);
                if (!Entry.OpeningDifficulty.IsValid()) return false;
            }
            if (!ParseInt(Row[GroupCount + 4], Entry.OpeningCount))
            {
                OutError = ProjectACsv::MakeNumberError(MonsterQuestWeightsFile, Rows, Index, GroupCount + 4);
                return false;
            }
        }
        Policy.QuestVersion = HotSpringPoolVersion;
        return true;
    }

    bool ValidPolicy(const FRunTargetState& State)
    {
        const FRunLevelDesignState& Policy = State.LevelDesign;
        if (Policy.SnapshotMirrorVersion < 0 || Policy.SnapshotMirrorVersion > 2) return false;
        if (Policy.MinimumEnemyCount < 1 || Policy.MinimumEnemyCount > 2) return false;
        if (Policy.QuestVersion >= 2 && Policy.MinimumEnemyCount != 2) return false;
        if (State.SchemaVersion != 1 || Policy.SchemaVersion != 1 || Policy.PartySize < 1 || Policy.PartySize > 4 || Policy.Catalog.IsEmpty() || Policy.Catalog.Num() > MaximumLevelDesignCatalogSize || Policy.Rules.Num() != GroupCount || State.Groups.Num() != GroupCount) return false;
        if (!ValidQuestWeights(State)) return false;
        TSet<FName> Ids;
        TSet<FSoftClassPath> Classes;
        for (const FRunMonsterDefinition& Monster : Policy.Catalog)
        {
            if (!ProjectATextValidation::IsAsciiIdentifier(Monster.MonsterId.ToString())
                || Ids.Contains(Monster.MonsterId)
                || Classes.Contains(Monster.UnitClass)
                || !ProjectATextValidation::IsPrintableText(Monster.DisplayName.ToString(), 128)
                || !ValidPath(Monster.UnitClass, true)
                || !ValidPath(Monster.Skill, false)
                || (!Monster.ExtraSkill.IsNull() && !ValidPath(Monster.ExtraSkill, false))
                || Monster.Skill == Monster.ExtraSkill
                || !Monster.Tags.HasTag(TAG_LevelMonster)
                || !UnitDataRules::IsValidMaxHP(Monster.MaxHP)
                || !UnitDataRules::IsValidMP(Monster.MaxMP, 0)
                || !UnitDataRules::IsValidSpeed(Monster.Speed)
                || !UnitDataRules::IsValidAttribute(Monster.Strength)
                || !UnitDataRules::IsValidAttribute(Monster.Intelligence)
                || !UnitDataRules::IsValidAttribute(Monster.Armor)
                || !FMath::IsFinite(Monster.HPScale)
                || Monster.HPScale <= 0.f
                || !FMath::IsFinite(Monster.Weight)
                || Monster.Weight < 0.0f) return false;
            if (Policy.bUsesMonsterIntelligenceMP)
            {
                if (Monster.MaxMP != RunRecoveryRules::GetMaxMPValue(Monster.Intelligence)) return false;
            }
            else if (Monster.Strength != 0.f || Monster.Intelligence != 0.f) return false;
            for (const FGameplayTag Tag : Monster.Tags) if (!Tag.IsValid()) return false;
            Ids.Add(Monster.MonsterId);
            Classes.Add(Monster.UnitClass);
        }
        for (int32 Index = 0; Index < Policy.Rules.Num(); ++Index)
        {
            const FRunLevelRule& Rule = Policy.Rules[Index];
            if (!ProjectATextValidation::IsPrintableText(Rule.Name.ToString(), 128) || !ValidQuery(Rule.EnemyQuery) || !ValidQuery(Rule.LeaderQuery) || Rule.EnemyCount < 1 || Rule.EnemyCount > 4 || Rule.SnapshotCount < 1 || Rule.SnapshotCount > 4 || !FMath::IsFinite(Rule.HPScale) || Rule.HPScale <= 0.0f || !FMath::IsFinite(Rule.SpeedScale) || Rule.SpeedScale <= 0.0f || Rule.GoldMin < 1 || Rule.GoldMax > 1000 || Rule.GoldMin > Rule.GoldMax || !FMath::IsFinite(Rule.MaxHPGrowth) || Rule.MaxHPGrowth < 0.0f || Rule.MaxHPGrowth > 100.0f || !FMath::IsFinite(Rule.SpeedGrowth) || Rule.SpeedGrowth < 0.0f || Rule.SpeedGrowth > 100.0f || !UnitDataRules::IsValidAttribute(Rule.RestHP) || !UnitDataRules::IsValidMaxHP(Rule.SnapshotHP) || !UnitDataRules::IsValidSpeed(Rule.SnapshotSpeed)) return false;
            if (Policy.SnapshotMirrorVersion == 0 && State.Groups[Index].Opponent.Members.Num() < EncounterCount(Rule.SnapshotCount, Policy)) return false;
            int32 Eligible = 0;
            int32 Leaders = 0;
            int32 QuestCandidates = 0;
            int32 QuestLeaders = 0;
            for (int32 Slot = 0; Slot < Policy.Catalog.Num(); ++Slot)
            {
                const FRunMonsterDefinition& Monster = Policy.Catalog[Slot];
                if (Monster.Weight == 0.0f) continue;
                const bool bRegion = Rule.EnemyQuery.IsEmpty() || Rule.EnemyQuery.Matches(Monster.Tags);
                const bool bHotSpring = Policy.UsesSpeciesDraw()
                    && Policy.QuestVersion >= HotSpringPoolVersion
                    && Index > 0
                    && Policy.QuestWeights[Slot].PreferredTowns.HasTagExact(RunTownLayout::GetHotSpringTownTag());
                if (!bRegion && !bHotSpring) continue;
                FRunMonsterDefinition Scaled;
                if (!ScaleMonster(Monster, Rule, Policy, Scaled)) return false;
                // Shared stage rosters must still fit when no town-exclusive species is available.
                // 마을 전용종을 빼도 공통 구간 편성과 세 퀘스트를 채울 수 있어야 합니다.
                if (!bRegion || RunLevelDesign::IsTownExclusive(Monster)) continue;
                ++Eligible;
                const bool bLeader = Rule.LeaderQuery.IsEmpty() || Rule.LeaderQuery.Matches(Monster.Tags);
                if (bLeader) ++Leaders;
                if (Policy.UsesSpeciesDraw() && Policy.QuestWeights[Slot].StageWeights[Index] > 0.f)
                {
                    ++QuestCandidates;
                    if (bLeader) ++QuestLeaders;
                }
            }
            const int32 Count = FMath::Max(Policy.MinimumEnemyCount, EncounterCount(Rule.EnemyCount, Policy));
            if (Eligible < Count || Leaders == 0) return false;
            if (UsesFixedOpening(Policy, Index * 2)) continue;
            if (Policy.UsesSpeciesDraw()
                && (QuestCandidates < Count * QuestCardCount || QuestLeaders < QuestCardCount)) return false;
        }
        return true;
    }

    bool BuildGroups(const FRunTargetState& State, TArray<FTargetRunGroup>& OutGroups)
    {
        if (!ValidPolicy(State)) return false;
        TArray<FTargetRunGroup> Groups = State.Groups;
        FRandomStream Random(State.LevelDesign.Seed);
        for (int32 GroupIndex = 0; GroupIndex < GroupCount; ++GroupIndex)
        {
            const FRunLevelRule& Rule = State.LevelDesign.Rules[GroupIndex];
            TArray<FGameplayTagWeightedCandidate> Candidates;
            for (const FRunMonsterDefinition& Monster : State.LevelDesign.Catalog)
            {
                FGameplayTagWeightedCandidate& Candidate = Candidates.AddDefaulted_GetRef();
                Candidate.Tags = Monster.Tags;
                const bool bRegion = Rule.EnemyQuery.IsEmpty() || Rule.EnemyQuery.Matches(Monster.Tags);
                Candidate.BaseWeight = bRegion && !RunLevelDesign::IsTownExclusive(Monster) ? Monster.Weight : 0.f;
            }
            const int32 Count = FMath::Max(State.LevelDesign.MinimumEnemyCount, EncounterCount(Rule.EnemyCount, State.LevelDesign));
            TArray<int32> Selected;
            if (Rule.LeaderQuery.IsEmpty())
            {
                if (!GameplayTagCandidateSelection::Select(Candidates, Rule.EnemyQuery, Count, false, Random, Selected)) return false;
            }
            else
            {
                if (!GameplayTagCandidateSelection::Select(Candidates, Rule.LeaderQuery, 1, false, Random, Selected)) return false;
                Candidates[Selected[0]].BaseWeight = 0.0f;
                TArray<int32> Others;
                if (Count > 1 && !GameplayTagCandidateSelection::Select(Candidates, Rule.EnemyQuery, Count - 1, false, Random, Others)) return false;
                Selected.Append(Others);
            }
            FTargetRunGroup& Group = Groups[GroupIndex];
            Group.EnemyClasses.Reset();
            Group.EnemyRoster.Reset();
            for (const int32 Index : Selected)
            {
                FRunMonsterDefinition Monster;
                if (!ScaleMonster(State.LevelDesign.Catalog[Index], Rule, State.LevelDesign, Monster)) return false;
                Group.EnemyClasses.Add(Monster.UnitClass);
                Group.EnemyRoster.Add(MoveTemp(Monster));
            }
            Group.GoldChoices = {Rule.GoldMin, (Rule.GoldMin + Rule.GoldMax) / 2, Rule.GoldMax};
            Group.MaxHPGrowth = Rule.MaxHPGrowth;
            Group.SpeedGrowth = Rule.SpeedGrowth;
            if (State.LevelDesign.SnapshotMirrorVersion == 2) Group.Opponent = FPartySnapshot();
            if (State.LevelDesign.SnapshotMirrorVersion != 0) continue;
            Group.Opponent.Members.SetNum(EncounterCount(Rule.SnapshotCount, State.LevelDesign));
            for (FPartySnapshotMember& Member : Group.Opponent.Members)
            {
                Member.Stats.MaxHP = Member.Stats.CurrentHP = Rule.SnapshotHP;
                Member.Stats.Speed = Rule.SnapshotSpeed;
                Member.Stats.MaxMP = Member.Stats.CurrentMP = RunRecoveryRules::GetMaxMPValue(Member.Stats.Intelligence);
            }
        }
        OutGroups = MoveTemp(Groups);
        return true;
    }

    bool ParseStats(FString Text, TArray<FRunMonsterDefinition>& OutCatalog, FText& OutError, bool* bOutUsesIntelligenceMP = nullptr)
    {
        const FCsvParser Parser(MoveTemp(Text));
        const FCsvParser::FRows& Rows = Parser.GetRows();
        if (Rows.Num() < 2 || Rows.Num() > MaximumLevelDesignCatalogSize + 1) return false;
        // Accept only the complete extended header or the original table ending at the note column.
        // 확장된 전체 헤더와 비고 열로 끝나는 기존 표만 허용합니다.
        const TConstArrayView<const TCHAR*> CurrentHeaders = RunLevelDesign::GetMonsterStatsHeaders();
        const bool bHasAttributes = Rows[0].Num() == CurrentHeaders.Num();
        const auto Headers = bHasAttributes ? CurrentHeaders : CurrentHeaders.Left(RunLevelDesign::MonsterStatsColumn::Note + 1);
        if (!ProjectACsv::HasExactHeader(Rows, Headers)) return false;
        for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
        {
            const TArray<const TCHAR*>& Row = Rows[RowIndex];
            if (Row.Num() != Headers.Num() || !ProjectATextValidation::IsAsciiIdentifier(Row[RunLevelDesign::MonsterStatsColumn::Id]) || !ProjectATextValidation::IsPrintableText(Row[RunLevelDesign::MonsterStatsColumn::Name], 128) || !ProjectATextValidation::IsPrintableText(Row[RunLevelDesign::MonsterStatsColumn::Note], 2048)) return false;
            FRunMonsterDefinition Monster;
            Monster.MonsterId = FName(Row[RunLevelDesign::MonsterStatsColumn::Id]);
            Monster.DisplayName = FText::FromString(Row[RunLevelDesign::MonsterStatsColumn::Name]);
            Monster.UnitClass = FSoftClassPath(Row[RunLevelDesign::MonsterStatsColumn::UnitClass]);
            if (!ParseMonsterSkills(Row[RunLevelDesign::MonsterStatsColumn::Skill], Monster))
            {
                OutError = FText::Format(NSLOCTEXT("RunLevelDesign", "InvalidSkillPaths", "몬스터 {0}의 기본 공격과 선택 스킬 경로를 확인하세요."), Monster.DisplayName);
                return false;
            }
            if (!ParseTags(Row[RunLevelDesign::MonsterStatsColumn::Tags], Monster.Tags)) return false;
            const auto RejectNumber = [&](int32 Column)
            {
                OutError = ProjectACsv::MakeNumberError(MonsterStatsFile, Rows, RowIndex, Column);
                return false;
            };
            float ReferenceDamage = 0.0f;
            float ReferenceWindup = 0.0f;
            if (!ParseFloat(Row[RunLevelDesign::MonsterStatsColumn::MaxHP], Monster.MaxHP)) return RejectNumber(RunLevelDesign::MonsterStatsColumn::MaxHP);
            if (!ParseInt(Row[RunLevelDesign::MonsterStatsColumn::MaxMP], Monster.MaxMP)) return RejectNumber(RunLevelDesign::MonsterStatsColumn::MaxMP);
            if (!ParseFloat(Row[RunLevelDesign::MonsterStatsColumn::Speed], Monster.Speed)) return RejectNumber(RunLevelDesign::MonsterStatsColumn::Speed);
            if (bHasAttributes)
            {
                const auto ParseAttribute = [&Row](int32 Column, float& Value)
                {
                    return ParseFloat(Row[Column], Value) && UnitDataRules::IsValidAttribute(Value);
                };
                if (!ParseAttribute(RunLevelDesign::MonsterStatsColumn::Strength, Monster.Strength)) return RejectNumber(RunLevelDesign::MonsterStatsColumn::Strength);
                if (!ParseAttribute(RunLevelDesign::MonsterStatsColumn::Intelligence, Monster.Intelligence)) return RejectNumber(RunLevelDesign::MonsterStatsColumn::Intelligence);
                if (!ParseAttribute(RunLevelDesign::MonsterStatsColumn::Armor, Monster.Armor)) return RejectNumber(RunLevelDesign::MonsterStatsColumn::Armor);
                if (!ParseAttribute(RunLevelDesign::MonsterStatsColumn::HPScale, Monster.HPScale) || Monster.HPScale <= 0.f) return RejectNumber(RunLevelDesign::MonsterStatsColumn::HPScale);
                const int32 ExpectedMP = RunRecoveryRules::GetMaxMPValue(Monster.Intelligence);
                if (Monster.MaxMP != ExpectedMP)
                {
                    OutError = FText::Format(NSLOCTEXT("RunLevelDesign", "MonsterManaMismatch", "MONSTER_STATS.csv {0}행 '최대 MP'는 지능에 따라 {1}이어야 합니다."),
                        FText::AsNumber(RowIndex + 1), FText::AsNumber(ExpectedMP));
                    return false;
                }
            }
            if (!ParseFloat(Row[RunLevelDesign::MonsterStatsColumn::ReferenceDamage], ReferenceDamage)
                || !UnitDataRules::IsValidAttribute(ReferenceDamage)) return RejectNumber(RunLevelDesign::MonsterStatsColumn::ReferenceDamage);
            if (!ParseFloat(Row[RunLevelDesign::MonsterStatsColumn::ReferenceWindup], ReferenceWindup)
                || !UnitDataRules::IsValidAttribute(ReferenceWindup)) return RejectNumber(RunLevelDesign::MonsterStatsColumn::ReferenceWindup);
            OutCatalog.Add(MoveTemp(Monster));
        }
        if (bOutUsesIntelligenceMP) *bOutUsesIntelligenceMP = bHasAttributes;
        return true;
    }

    bool ParseWeights(FString Text, TArray<FRunMonsterDefinition>& Catalog, FText& OutError)
    {
        const FCsvParser Parser(MoveTemp(Text));
        const FCsvParser::FRows& Rows = Parser.GetRows();
        const TCHAR* Headers[] = {TEXT("몬스터 ID"), TEXT("출현 가중치"), TEXT("전체 후보 기준 확률(%)"), TEXT("활성 여부"), TEXT("비고")};
        if (Rows.Num() != Catalog.Num() + 1 || !ProjectACsv::HasExactHeader(Rows, Headers)) return false;
        TSet<FName> Ids;
        TMap<FName, double> Percentages;
        double TotalWeight = 0.0;
        for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
        {
            const TArray<const TCHAR*>& Row = Rows[RowIndex];
            if (Row.Num() != UE_ARRAY_COUNT(Headers) || !ProjectATextValidation::IsAsciiIdentifier(Row[0]) || !ProjectATextValidation::IsPrintableText(Row[4], 2048)) return false;
            const FName Id(Row[0]);
            FRunMonsterDefinition* Monster = Catalog.FindByPredicate([Id](const FRunMonsterDefinition& Entry) { return Entry.MonsterId == Id; });
            const FString Enabled(Row[3]);
            double Percentage = 0.0;
            if (!Monster
                || Ids.Contains(Id)
                || (Enabled != TEXT("0") && Enabled != TEXT("1"))) return false;
            if (!ParseFloat(Row[1], Monster->Weight))
            {
                OutError = ProjectACsv::MakeNumberError(MonsterWeightsFile, Rows, RowIndex, 1);
                return false;
            }
            if (!ProjectACsv::ParseUnsignedNumber(Row[2], Percentage) || Percentage > 100.0)
            {
                OutError = ProjectACsv::MakeNumberError(MonsterWeightsFile, Rows, RowIndex, 2);
                return false;
            }
            if (Enabled == TEXT("0")) Monster->Weight = 0.0f;
            Ids.Add(Id);
            Percentages.Add(Id, Percentage);
            TotalWeight += Monster->Weight;
        }
        if (TotalWeight <= 0.0 || !FMath::IsFinite(TotalWeight)) return false;
        // Display percentages may be rounded to two decimals; selection always uses authored weights.
        // 표시 확률의 소수 둘째 자리 반올림을 허용하며 추첨에는 항상 작성된 가중치를 사용합니다.
        for (const FRunMonsterDefinition& Monster : Catalog) if (FMath::Abs(Percentages.FindRef(Monster.MonsterId) - 100.0 * Monster.Weight / TotalWeight) > 0.011) return false;
        return true;
    }

    bool ParseLevels(FString Text, TArray<FRunLevelRule>& OutRules, FText& OutError)
    {
        const FCsvParser Parser(MoveTemp(Text));
        const FCsvParser::FRows& Rows = Parser.GetRows();
        const TCHAR* Headers[] = {TEXT("묶음"), TEXT("구간 이름"), TEXT("필수 태그"), TEXT("제외 태그"), TEXT("필수 선봉 태그"), TEXT("기준 몬스터 수"), TEXT("HP 배율"), TEXT("속도 배율"), TEXT("골드 최소"), TEXT("골드 최대"), TEXT("아군 HP 성장"), TEXT("아군 속도 성장"), TEXT("승리 휴식 회복량"), TEXT("Snapshot 기준 인원"), TEXT("Snapshot HP"), TEXT("Snapshot 속도"), TEXT("설계 의도")};
        if (Rows.Num() != GroupCount + 1 || !ProjectACsv::HasExactHeader(Rows, Headers)) return false;
        for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
        {
            const TArray<const TCHAR*>& Row = Rows[RowIndex];
            const auto RejectNumber = [&](int32 Column)
            {
                OutError = ProjectACsv::MakeNumberError(MonsterEncountersFile, Rows, RowIndex, Column);
                return false;
            };
            if (Row.Num() != UE_ARRAY_COUNT(Headers)) return false;
            int32 Group = 0;
            if (!ParseInt(Row[0], Group)) return RejectNumber(0);
            if (Group != RowIndex
                || !ProjectATextValidation::IsPrintableText(Row[1], 128)
                || !ProjectATextValidation::IsPrintableText(Row[16], 2048)) return false;
            FRunLevelRule Rule;
            Rule.Name = FText::FromString(Row[1]);
            FGameplayTagContainer Required;
            FGameplayTagContainer Excluded;
            FGameplayTagContainer Leaders;
            if (!ParseTags(Row[2], Required) || !ParseTags(Row[3], Excluded) || !ParseTags(Row[4], Leaders) || Required.HasAnyExact(Excluded) || Leaders.HasAnyExact(Excluded)) return false;
            Rule.EnemyQuery = GameplayTagCandidateSelection::MakeRequiredExcludedQuery(Required, Excluded);
            Rule.LeaderQuery = GameplayTagCandidateSelection::MakeRequiredExcludedQuery(Leaders, FGameplayTagContainer());
            // Integer columns keep their integer-only grammar; the rest accept one decimal point.
            // 정수 열은 정수 문법을 유지하고 나머지는 소수점 하나를 허용합니다.
            const TPair<int32, int32*> Integers[] = {{5, &Rule.EnemyCount}, {8, &Rule.GoldMin}, {9, &Rule.GoldMax}, {13, &Rule.SnapshotCount}};
            const TPair<int32, float*> Floats[] =
            {
                {6, &Rule.HPScale}, {7, &Rule.SpeedScale}, {10, &Rule.MaxHPGrowth}, {11, &Rule.SpeedGrowth},
                {12, &Rule.RestHP}, {14, &Rule.SnapshotHP}, {15, &Rule.SnapshotSpeed}
            };
            for (const TPair<int32, int32*>& Field : Integers)
            {
                if (!ParseInt(Row[Field.Key], *Field.Value)) return RejectNumber(Field.Key);
            }
            for (const TPair<int32, float*>& Field : Floats)
            {
                if (!ParseFloat(Row[Field.Key], *Field.Value)) return RejectNumber(Field.Key);
            }
            OutRules.Add(MoveTemp(Rule));
        }
        return true;
    }
}

TArray<FSoftObjectPath> FRunMonsterDefinition::SkillPaths() const
{
    TArray<FSoftObjectPath> Paths{Skill};
    if (!ExtraSkill.IsNull()) Paths.Add(ExtraSkill);
    return Paths;
}

bool FRunMonsterDefinition::ResolveSkills(TArray<TObjectPtr<USkillDefinitionDataAsset>>& OutSkills, FText& OutError) const
{
    TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
    for (const FSoftObjectPath& Path : SkillPaths()) Skills.Add(Cast<USkillDefinitionDataAsset>(Path.TryLoad()));
    if (!UnitDataRules::ValidateSkills(Skills, true, OutError)) return false;
    OutSkills = MoveTemp(Skills);
    return true;
}

bool FRunMonsterDefinition::CheckContent(FText& OutError) const
{
    OutError = NSLOCTEXT("RunLevelDesign", "MissingContent", "몬스터 클래스 또는 원본 공격 스킬을 불러올 수 없습니다.");
    if (!RunLevelDesign::IsMonsterClassAvailable(UnitClass)) return false;
    // Judge skills by their data only when they are already in memory. A missing skill falls through to the full check for its message.
    // 이미 메모리에 있는 스킬만 데이터로 판정하며, 누락된 스킬은 전체 검사로 넘겨 해당 오류 문구를 사용합니다.
    bool bAllExist = true;
    bool bAllLoaded = true;
    for (const FSoftObjectPath& Path : SkillPaths())
    {
        const bool bLoaded = Path.ResolveObject() != nullptr;
        bAllLoaded &= bLoaded;
        bAllExist &= bLoaded || FPackageName::DoesPackageExist(Path.GetLongPackageName());
    }
    if (bAllLoaded || !bAllExist)
    {
        TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
        if (!ResolveSkills(Skills, OutError)) return false;
    }
    OutError = FText::GetEmpty();
    return true;
}

bool RunLevelDesign::IsMonsterClassAvailable(const FSoftClassPath& Path)
{
    if (const UClass* Class = Path.ResolveClass()) return Class->IsChildOf<AEnemyUnit>() && UnitDataRules::IsUsableClass(Class);
    return FPackageName::DoesPackageExist(Path.GetLongPackageName());
}

bool RunLevelDesign::LoadContent(TConstArrayView<FRunMonsterDefinition> Catalog, FText& OutError)
{
    for (const FRunMonsterDefinition& Monster : Catalog)
    {
        if (Monster.Weight <= 0.f) continue;
        TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
        OutError = NSLOCTEXT("RunLevelDesign", "MissingContent", "몬스터 클래스 또는 원본 공격 스킬을 불러올 수 없습니다.");
        if (!UnitDataRules::IsUsableClass(Monster.UnitClass.TryLoadClass<AEnemyUnit>()) || !Monster.ResolveSkills(Skills, OutError)) return false;
    }
    OutError = FText::GetEmpty();
    return true;
}

TConstArrayView<const TCHAR*> RunLevelDesign::GetMonsterStatsHeaders()
{
    static const TCHAR* const Headers[] =
    {
        TEXT("몬스터 ID"), TEXT("몬스터 이름"), TEXT("Blueprint 클래스 경로"), TEXT("분류 태그"), TEXT("최대 HP"), TEXT("최대 MP"), TEXT("속도"),
        TEXT("스킬 경로"), TEXT("공격 피해(참고)"), TEXT("공격 선딜(초·참고)"), TEXT("비고"), TEXT("힘"), TEXT("지능"),
        TEXT("방어도"), TEXT("HP 배율")
    };
    static_assert(UE_ARRAY_COUNT(Headers) == static_cast<SIZE_T>(RunLevelDesign::MonsterStatsColumn::Count), "MONSTER_STATS header count must match MonsterStatsColumn");
    return Headers;
}

bool RunLevelDesign::LoadMonsterCatalog(TArray<FRunMonsterDefinition>& OutCatalog)
{
    FString Stats;
    FString Weights;
    FText Error;
    OutCatalog.Reset();
    return ProjectACsv::LoadDataCatalog(MonsterStatsFile, Stats)
        && ProjectACsv::LoadDataCatalog(MonsterWeightsFile, Weights)
        && ParseStats(MoveTemp(Stats), OutCatalog, Error)
        && ParseWeights(MoveTemp(Weights), OutCatalog, Error);
}

FName RunLevelDesign::FindMonsterId(const UClass* UnitClass)
{
    static TMap<FString, FName> Ids;
    static bool bLoaded = false;
    if (!bLoaded)
    {
        bLoaded = true;
        TArray<FRunMonsterDefinition> Catalog;
        if (LoadMonsterCatalog(Catalog))
        {
            for (const FRunMonsterDefinition& Monster : Catalog) Ids.Add(Monster.UnitClass.ToString(), Monster.MonsterId);
        }
    }
    return UnitClass ? Ids.FindRef(FSoftClassPath(UnitClass).ToString()) : FName();
}

bool RunLevelDesign::Load(FRunTargetState& State, int32 PartySize, FText& OutError)
{
    FString Stats;
    FString Weights;
    FString Levels;
    OutError = NSLOCTEXT("RunLevelDesign", "MissingCsv", "몬스터 스탯·출현 가중치·레벨 디자인 CSV를 읽을 수 없습니다.");
    if (!ProjectACsv::LoadDataCatalog(TEXT("MONSTER_STATS.csv"), Stats) || !ProjectACsv::LoadDataCatalog(TEXT("MONSTER_SPAWN_PROBABILITIES.csv"), Weights) || !ProjectACsv::LoadDataCatalog(TEXT("MONSTER_ENCOUNTERS.csv"), Levels)) return false;
    FRunTargetState Candidate = State;
    if (!LoadFromStrings(MoveTemp(Stats), MoveTemp(Weights), MoveTemp(Levels), 0, PartySize, Candidate, OutError)) return false;
    // Starting a Run must not load every monster's meshes. Combat preparation streams and validates only the chosen roster.
    // Run 시작에서 모든 몬스터 메시를 로드하지 않으며, 전투 준비가 선택된 편성만 스트리밍하고 검증합니다.
    for (const FRunMonsterDefinition& Monster : Candidate.LevelDesign.Catalog)
    {
        if (Monster.Weight > 0.f && !Monster.CheckContent(OutError)) return false;
    }
    // Draw the seed only after every input and possible scaled candidate has passed validation.
    // 모든 입력과 선택 가능한 배율 적용 후보를 검증한 뒤에만 최초 시드를 추첨합니다.
    Candidate.LevelDesign.Seed = ProjectARandom::NewSeed();
    if (!Build(Candidate, OutError)) return false;
    State = MoveTemp(Candidate);
    OutError = FText::GetEmpty();
    return true;
}

bool RunLevelDesign::LoadFromStrings(FString Stats, FString Weights, FString Levels, int32 Seed, int32 PartySize, FRunTargetState& State, FText& OutError)
{
    OutError = NSLOCTEXT("RunLevelDesign", "InvalidCsv", "몬스터·가중치·레벨 CSV의 열·식별자·등록 태그·수치·후보 수 또는 새 Run 상태가 올바르지 않습니다.");
    const FRunLevelDesignState Empty;
    if (State.SchemaVersion != 1 || !State.CompletedEncounterChoices.IsEmpty() || !FRunLevelDesignState::StaticStruct()->CompareScriptStruct(&State.LevelDesign, &Empty, 0) || State.Groups.ContainsByPredicate([](const FTargetRunGroup& Group) { return !Group.EnemyRoster.IsEmpty(); })) return false;
    FRunTargetState Candidate = State;
    Candidate.LevelDesign.SchemaVersion = 1;
    Candidate.LevelDesign.Seed = Seed;
    Candidate.LevelDesign.PartySize = PartySize;
    Candidate.LevelDesign.bFixedPartyBalance = true;
    Candidate.LevelDesign.MinimumEnemyCount = 2;
    Candidate.LevelDesign.SnapshotMirrorVersion = 2;
    if (!ParseStats(MoveTemp(Stats), Candidate.LevelDesign.Catalog, OutError, &Candidate.LevelDesign.bUsesMonsterIntelligenceMP)
        || !ParseWeights(MoveTemp(Weights), Candidate.LevelDesign.Catalog, OutError)
        || !ParseLevels(MoveTemp(Levels), Candidate.LevelDesign.Rules, OutError)
        || !Build(Candidate, OutError)) return false;
    State = MoveTemp(Candidate);
    OutError = FText::GetEmpty();
    return true;
}

bool RunLevelDesign::LoadQuestWeights(FRunTargetState& State, FText& OutError)
{
    OutError = FText::FromString(TEXT("마을 퀘스트의 몬스터 가중치, 마을 태그 또는 난이도별 후보 수를 확인하세요."));
    FString Csv;
    if (State.LevelDesign.QuestVersion != 0
        || !State.LevelDesign.QuestWeights.IsEmpty()
        || !State.PveDifficulty.SelectedTags.IsEmpty()
        || !ProjectACsv::LoadDataCatalog(TEXT("MONSTER_QUEST_WEIGHTS.csv"), Csv)) return false;
    FRunTargetState Candidate = State;
    if (!ParseQuestWeights(MoveTemp(Csv), Candidate.LevelDesign, OutError) || !ValidPolicy(Candidate)) return false;
    State.LevelDesign.QuestVersion = Candidate.LevelDesign.QuestVersion;
    State.LevelDesign.QuestWeights = MoveTemp(Candidate.LevelDesign.QuestWeights);
    OutError = FText::GetEmpty();
    return true;
}

bool RunLevelDesign::LoadTownSquads(FRunTargetState& State, FText& OutError)
{
    FString SquadCsv;
    FString ScaleCsv;
    FString StatusCsv;
    OutError = FText::FromString(TEXT("마을 스쿼드, 구간 배율 또는 적 상태이상 CSV를 읽을 수 없습니다."));
    FRunTargetState Candidate = State;
    if (!ProjectACsv::LoadDataCatalog(TownSquadsFile, SquadCsv)
        || !ProjectACsv::LoadDataCatalog(TownSquadScalingFile, ScaleCsv)
        || !ProjectACsv::LoadDataCatalog(TownEnemyStatusesFile, StatusCsv)
        || !LoadTownSquadsFromStrings(MoveTemp(SquadCsv), MoveTemp(ScaleCsv), Candidate, OutError)
        || !LoadTownEnemyStatusesFromString(MoveTemp(StatusCsv), Candidate, OutError)) return false;
    State.LevelDesign = MoveTemp(Candidate.LevelDesign);
    return true;
}

bool RunLevelDesign::LoadTownEnemyStatusesFromString(FString Csv, FRunTargetState& State, FText& OutError)
{
    OutError = FText::FromString(TEXT("마을 적 상태이상 CSV의 열 또는 새 Run 상태가 올바르지 않습니다."));
    if (!State.LevelDesign.UsesSquads()
        || !State.LevelDesign.EnemyStatuses.IsEmpty()
        || !State.PveDifficulty.SelectedTags.IsEmpty()) return false;
    FRunTargetState Candidate = State;
    if (!ParseEnemyStatuses(MoveTemp(Csv), State.Towns, Candidate.LevelDesign.EnemyStatuses, OutError) || !ValidSquads(Candidate, &OutError)) return false;
    State.LevelDesign = MoveTemp(Candidate.LevelDesign);
    OutError = FText::GetEmpty();
    return true;
}

TArray<FRunTownEnemyStatus> RunLevelDesign::GetTownEnemyStatuses(const FRunTargetState& State, int32 CombatIndex, const FGameplayTag& Difficulty)
{
    const FRunLevelDesignState& Policy = State.LevelDesign;
    if (!Policy.UsesSquads()
        || Policy.EnemyStatuses.IsEmpty()
        || CombatIndex < 0
        || CombatIndex % 2 != 0) return {};
    const FRunTownDefinition* Town = RunTownLayout::SelectTown(State, CombatIndex);
    if (!Town) return {};
    return Policy.EnemyStatuses.FilterByPredicate([Town, &Difficulty](const FRunTownEnemyStatus& Entry) { return Entry.TownTag == Town->TownTag && Entry.DifficultyTag == Difficulty; });
}

bool RunLevelDesign::LoadTownSquadsFromStrings(FString SquadCsv, FString ScaleCsv, FRunTargetState& State, FText& OutError)
{
    OutError = FText::FromString(TEXT("마을 스쿼드 CSV의 열 또는 새 Run 상태가 올바르지 않습니다."));
    if (State.LevelDesign.QuestVersion != 0
        || !State.LevelDesign.QuestWeights.IsEmpty()
        || !State.PveDifficulty.SelectedTags.IsEmpty()) return false;
    FRunTargetState Candidate = State;
    FRunLevelDesignState& Policy = Candidate.LevelDesign;
    if (!ParseSquads(MoveTemp(SquadCsv), State.Towns, Policy.Squads, OutError)
        || !ParseSquadScales(MoveTemp(ScaleCsv), Policy.SquadScales, OutError)) return false;
    Policy.QuestVersion = FRunLevelDesignState::SquadVersion;
    if (!ValidSquads(Candidate, &OutError)) return false;
    OutError = FText::FromString(TEXT("마을 스쿼드를 적용할 구간 규칙이 올바르지 않습니다."));
    if (!ValidPolicy(Candidate)) return false;
    State.LevelDesign = MoveTemp(Policy);
    OutError = FText::GetEmpty();
    return true;
}

const FRunSquadScale* RunLevelDesign::FindSquadScale(const FRunLevelDesignState& Policy, int32 Stage, int32 Card)
{
    const int32 Index = Stage * QuestCardCount + Card;
    return Policy.UsesSquads() && FMath::IsWithinInclusive(Card, 0, QuestCardCount - 1) && Policy.SquadScales.IsValidIndex(Index) ? &Policy.SquadScales[Index] : nullptr;
}

const FRunTownSquad* RunLevelDesign::SelectSquad(const FRunTargetState& State, int32 CombatIndex, int32 Card)
{
    const FRunLevelDesignState& Policy = State.LevelDesign;
    if (!Policy.UsesSquads() || CombatIndex < 0 || CombatIndex % 2 != 0 || !FMath::IsWithinInclusive(Card, 0, QuestCardCount - 1)) return nullptr;
    const FRunTownDefinition* Town = RunTownLayout::SelectTown(State, CombatIndex);
    if (!Town) return nullptr;
    TArray<FGameplayTagWeightedCandidate> Candidates;
    Candidates.Reserve(Policy.Squads.Num());
    const int32 GroupIndex = State.GetGroupIndex(CombatIndex);
    for (const FRunTownSquad& Squad : Policy.Squads)
    {
        FGameplayTagWeightedCandidate& Candidate = Candidates.AddDefaulted_GetRef();
        Candidate.Tags.AddTag(Squad.TownTag);
        Candidate.Tags.AddTag(Squad.DifficultyTag);
        Candidate.BaseWeight = Squad.AllowsStage(GroupIndex) ? Squad.Weight : 0.f;
    }
    FGameplayTagContainer Required(Town->TownTag);
    Required.AddTag(DifficultyTags()[Card]);

    // Give each card its own stream so one difficulty's pool cannot shift another card.
    // 카드마다 난수열을 나눠 한 난이도의 후보 수가 다른 카드에 영향을 주지 않게 합니다.
    uint32 Hash = static_cast<uint32>(Policy.Seed) ^ (0x9e3779b9u * static_cast<uint32>(1 + CombatIndex / 2 * QuestCardCount + Card));
    Hash = (Hash ^ (Hash >> 15)) * 0x2c1b3c6du;
    FRandomStream Random(static_cast<int32>(Hash ^ (Hash >> 12)));
    TArray<int32> Picks;
    if (!GameplayTagCandidateSelection::Select(Candidates, FGameplayTagQuery::MakeQuery_MatchAllTags(Required), 1, false, Random, Picks)) return nullptr;
    return &Policy.Squads[Picks[0]];
}

bool RunLevelDesign::BuildSquadRoster(const FRunTargetState& State, int32 CombatIndex, int32 Card, TArray<FRunMonsterDefinition>& OutRoster)
{
    const FRunLevelDesignState& Policy = State.LevelDesign;
    const int32 Stage = State.GetGroupIndex(CombatIndex);
    const FRunSquadScale* Scale = FindSquadScale(Policy, Stage, Card);
    if (!Scale || !Policy.Rules.IsValidIndex(Stage)) return false;
    if (State.Gladiators.IsOpen(CombatIndex))
    {
        if (Card != State.Gladiators.Card()) return false;
        const FRunMonsterDefinition* Source = Policy.Catalog.FindByPredicate([&State](const FRunMonsterDefinition& Monster) { return Monster.MonsterId == State.Gladiators.NextOpponent; });
        FRunMonsterDefinition Duelist;
        if (!Source || !ScaleMonster(*Source, Policy.Rules[Stage], Policy, Duelist)) return false;
        const float HP = Scale->TotalHP * Source->HPScale * (1.f + 0.25f * State.Gladiators.ExtraWins());
        Duelist.MaxHP = FMath::Clamp(FMath::RoundToFloat(HP), 1.f, UnitDataRules::MaxStatValue);
        OutRoster.Reset(1);
        OutRoster.Add(MoveTemp(Duelist));
        return true;
    }
    const FRunTownSquad* Squad = SelectSquad(State, CombatIndex, Card);
    if (!Squad) return false;
    TArray<FRunMonsterDefinition> Roster;
    double RemainingWeight = 0.0;
    for (const FRunSquadMember& Member : Squad->Members)
    {
        const FRunMonsterDefinition* Source = Policy.Catalog.FindByPredicate([&Member](const FRunMonsterDefinition& Monster) { return Monster.MonsterId == Member.MonsterId; });
        FRunMonsterDefinition Monster;
        if (!Source || !ScaleMonster(*Source, Policy.Rules[Stage], Policy, Monster)) return false;
        Monster.MaxHP = Source->MaxHP;
        for (int32 Copy = 0; Copy < Member.Count; ++Copy) Roster.Add(Monster);
        RemainingWeight += static_cast<double>(Source->MaxHP) * Member.Count;
    }
    if (Roster.IsEmpty() || Roster.Num() > CombatRoundRules::MaxPveEnemies || Scale->TotalHP < Roster.Num()) return false;

    // Split the stage's total health by base health, passing rounding on to the next monster.
    // 구간의 총 체력을 기본 체력 비율로 나누고 반올림 차이는 다음 몬스터로 넘깁니다.
    float RemainingHP = Scale->TotalHP;
    for (int32 Index = 0; Index < Roster.Num(); ++Index)
    {
        const int32 Others = Roster.Num() - Index - 1;
        const float BaseHP = Roster[Index].MaxHP;
        const float Share = Others == 0 ? RemainingHP : FMath::RoundToFloat(static_cast<float>(RemainingHP * BaseHP / RemainingWeight));
        const float Taken = FMath::Clamp(Share, 1.f, RemainingHP - Others);
        RemainingWeight -= BaseHP;
        RemainingHP -= Taken;
        // A monster's own scale changes only its HP and never hands the difference to its squadmates.
        // 몬스터의 고유 배율은 자기 HP만 바꾸고 차이를 같은 스쿼드에 나눠 주지 않습니다.
        Roster[Index].MaxHP = FMath::Max(1.f, FMath::RoundToFloat(Taken * Roster[Index].HPScale));
        if (!UnitDataRules::IsValidMaxHP(Roster[Index].MaxHP)) return false;
    }
    OutRoster = MoveTemp(Roster);
    return true;
}

int32 RunLevelDesign::OpeningCount(const FRunLevelDesignState& Policy, int32 CombatIndex, int32 Card)
{
    if (!UsesFixedOpening(Policy, CombatIndex) || !FMath::IsWithinInclusive(Card, 0, QuestCardCount - 1)) return 0;
    const FGameplayTag Tags[] = {RunPveDifficulty::GetLowTag(), RunPveDifficulty::GetMediumTag(), RunPveDifficulty::GetHighTag()};
    for (const FRunQuestMonsterWeight& Entry : Policy.QuestWeights)
    {
        if (Entry.OpeningDifficulty == Tags[Card]) return Entry.OpeningCount;
    }
    return 0;
}

ERunPveFormation RunLevelDesign::FormationForCard(const FRunLevelDesignState& Policy, int32 CombatIndex, int32 Card)
{
    if (Policy.QuestVersion < 2 || !FMath::IsWithinInclusive(Card, 0, QuestCardCount - 1)) return ERunPveFormation::Standard;
    const int32 FixedCount = OpeningCount(Policy, CombatIndex, Card);
    if (FixedCount > 0) return FixedCount == 1 ? ERunPveFormation::Elite : ERunPveFormation::Swarm;
    // Shuffle only the three layouts. Leave the weighted species draw and other Run streams untouched.
    // 세 편성의 순서만 섞어 종별 가중치 추첨과 다른 Run 난수 흐름을 보존합니다.
    ERunPveFormation Forms[] = {ERunPveFormation::Standard, ERunPveFormation::Swarm, ERunPveFormation::Elite};
    FRandomStream Random(static_cast<int32>(static_cast<uint32>(Policy.Seed) ^ (0x85ebca6bu * (1u + static_cast<uint32>(CombatIndex / 2)))));
    for (int32 End = QuestCardCount - 1; End > 0; --End) Swap(Forms[End], Forms[Random.RandRange(0, End)]);
    return Forms[Card];
}

bool RunLevelDesign::IsTownExclusive(const FRunMonsterDefinition& Monster)
{
    return Monster.Tags.HasTag(TAG_TownMonster);
}

bool RunLevelDesign::BuildQuestGroups(const FRunTargetState& State, int32 CombatIndex, TArray<FTargetRunGroup>& OutGroups, bool* bOutHasLeader)
{
    const FRunLevelDesignState& Policy = State.LevelDesign;
    const int32 Index = State.GetGroupIndex(CombatIndex);
    if (!FMath::IsWithinInclusive(Policy.QuestVersion, 1, HotSpringPoolVersion)
        || CombatIndex % 2 != 0
        || !State.Groups.IsValidIndex(Index)
        || !Policy.Rules.IsValidIndex(Index)
        || Index >= GroupCount
        || !ValidQuestWeights(State)) return false;
    const FRunTownDefinition* Town = RunTownLayout::SelectTown(State, CombatIndex);
    if (!Town) return false;
    const FRunLevelRule& Rule = Policy.Rules[Index];
    // Scale one species per card before distributing its health across the authored swarm.
    // 카드마다 한 종의 능력치를 먼저 보정하고 지정한 무리에 총 체력을 나눕니다.
    if (UsesFixedOpening(Policy, CombatIndex))
    {
        if (Town->TownTag != RunTownLayout::GetBasicTownTag()) return false;
        TArray<FTargetRunGroup> Opening;
        for (const FRunPveDifficultyRule& Difficulty : State.PveDifficulty.Rules)
        {
            const int32 Slot = Policy.QuestWeights.IndexOfByPredicate([&Difficulty](const FRunQuestMonsterWeight& Entry)
            {
                return Entry.OpeningDifficulty == Difficulty.DifficultyTag;
            });
            FTargetRunGroup& Group = Opening.AddDefaulted_GetRef();
            if (Slot == INDEX_NONE || !ScaleMonster(Policy.Catalog[Slot], Rule, Policy, Group.EnemyRoster.AddDefaulted_GetRef())) return false;
            Group.EnemyClasses.Add(Group.EnemyRoster[0].UnitClass);
            Group.GoldChoices = State.Groups[Index].GoldChoices;
        }
        OutGroups = MoveTemp(Opening);
        if (bOutHasLeader) *bOutHasLeader = false;
        return true;
    }
    // Hot springs draw only from the town's preferred tags, even on stages with regional leaders.
    // 온천은 지역 선봉이 있는 구간에서도 마을 선호 태그에 해당하는 종만 뽑습니다.
    const bool bHotSpring = Policy.QuestVersion >= HotSpringPoolVersion && Town->TownTag == RunTownLayout::GetHotSpringTownTag();
    const bool bHasLeader = !bHotSpring && !Rule.LeaderQuery.IsEmpty();
    const int32 BaseCount = State.Groups[Index].EnemyRoster.Num();
    if (!FMath::IsWithinInclusive(BaseCount, bHotSpring ? HotSpringEliteKinds : 1, 4)) return false;
    const int32 Count = bHotSpring ? FMath::Min(BaseCount, HotSpringMaxKinds) : BaseCount;
    TArray<FGameplayTagWeightedCandidate> Candidates;
    Candidates.Reserve(Policy.Catalog.Num());
    for (int32 Slot = 0; Slot < Policy.Catalog.Num(); ++Slot)
    {
        const FRunMonsterDefinition& Monster = Policy.Catalog[Slot];
        const FRunQuestMonsterWeight& Entry = Policy.QuestWeights[Slot];
        FGameplayTagWeightedCandidate& Candidate = Candidates.AddDefaulted_GetRef();
        Candidate.Tags = Monster.Tags;
        const bool bPreferred = Entry.PreferredTowns.HasTagExact(Town->TownTag);
        if (bPreferred) Candidate.Tags.AddTag(Town->TownTag);
        if (bHotSpring)
        {
            Candidate.BaseWeight = bPreferred ? Entry.TownScale * Monster.Weight : 0.f;
            continue;
        }
        const bool bRegion = Rule.EnemyQuery.IsEmpty() || Rule.EnemyQuery.Matches(Monster.Tags);
        const bool bAllowedInTown = bPreferred || !IsTownExclusive(Monster);
        Candidate.BaseWeight = bRegion && bAllowedInTown ? Entry.StageWeights[Index] * (bPreferred ? Entry.TownScale : 1.f) * Monster.Weight : 0.f;
    }

    // Reserve every mandatory leader first. One draw without replacement keeps all cards disjoint.
    // 필수 선봉을 세 장 모두 먼저 확보합니다. 전체를 비복원 추첨해 카드 사이에도 중복을 막습니다.
    FRandomStream Random(static_cast<int32>(static_cast<uint32>(Policy.Seed) ^ (0x9e3779b9u * (1u + static_cast<uint32>(CombatIndex / 2)))));
    TArray<int32> Picks;
    if (bHasLeader)
    {
        if (!GameplayTagCandidateSelection::Select(Candidates, Rule.LeaderQuery, QuestCardCount, false, Random, Picks)) return false;
        for (int32 Leader : Picks) Candidates[Leader].BaseWeight = 0.f;
    }
    // Reserve a visible representative after leaders. Exclusive species take precedence over shared favourites.
    // 선봉을 먼저 뽑고 마을 대표종의 출전 자리를 확보합니다. 전용종을 공통 선호종보다 우선합니다.
    int32 TownSlot = INDEX_NONE;
    int32 TownCard = INDEX_NONE;
    if (!bHotSpring && Policy.QuestVersion >= 3)
    {
        const bool bExclusive = Candidates.ContainsByPredicate([](const FGameplayTagWeightedCandidate& Candidate)
        {
            return Candidate.BaseWeight > 0.f && Candidate.Tags.HasTag(TAG_TownMonster);
        });
        const FGameplayTag Focus = bExclusive ? TAG_TownMonster.GetTag() : Town->TownTag;
        const FGameplayTagQuery Query = GameplayTagCandidateSelection::MakeRequiredExcludedQuery(FGameplayTagContainer(Focus), {});
        TArray<int32> Special;
        if (!GameplayTagCandidateSelection::Select(Candidates, Query, 1, false, Random, Special)) return false;
        TownSlot = Picks.Num() / QuestCardCount;
        Picks.Add(Special[0]);
        Candidates[Special[0]].BaseWeight = 0.f;
        const ERunPveFormation Target = bExclusive && Rule.LeaderQuery.IsEmpty() ? ERunPveFormation::Elite : ERunPveFormation::Standard;
        for (int32 Card = 0; Card < QuestCardCount; ++Card)
        {
            if (FormationForCard(Policy, CombatIndex, Card) == Target) TownCard = Card;
        }
    }
    const int32 Remaining = bHotSpring ? (QuestCardCount - 1) * Count + HotSpringEliteKinds : Count * QuestCardCount - Picks.Num();
    const FGameplayTagQuery& DrawQuery = bHotSpring ? FGameplayTagQuery::MakeQuery_MatchTag(Town->TownTag) : Rule.EnemyQuery;
    TArray<int32> Others;
    if (Remaining > 0 && !GameplayTagCandidateSelection::Select(Candidates, DrawQuery, Remaining, false, Random, Others)) return false;
    Picks.Append(Others);

    // Shuffle which difficulty receives the first weighted pick, then deal one slot per card.
    // 높은 가중치가 특정 난이도에 몰리지 않도록 카드를 섞은 뒤 각 카드에 한 자리씩 나눕니다.
    TArray<FTargetRunGroup> Groups;
    Groups.SetNum(QuestCardCount);
    for (FTargetRunGroup& Group : Groups) Group.GoldChoices = State.Groups[Index].GoldChoices;
    int32 Order[QuestCardCount] = {0, 1, 2};
    int32 Pick = 0;
    for (int32 Slot = 0; Slot < Count; ++Slot)
    {
        for (int32 End = QuestCardCount - 1; End > 0; --End) Swap(Order[End], Order[Random.RandRange(0, End)]);
        if (Slot == TownSlot)
        {
            for (int32 Card = 1; Card < QuestCardCount; ++Card)
            {
                if (Order[Card] == TownCard) Swap(Order[0], Order[Card]);
            }
        }
        for (int32 Card = 0; Card < QuestCardCount; ++Card)
        {
            if (bHotSpring
                && Slot >= HotSpringEliteKinds
                && FormationForCard(Policy, CombatIndex, Order[Card]) == ERunPveFormation::Elite) continue;
            FTargetRunGroup& Group = Groups[Order[Card]];
            FRunMonsterDefinition& Monster = Group.EnemyRoster.AddDefaulted_GetRef();
            if (!ScaleMonster(Policy.Catalog[Picks[Pick++]], Rule, Policy, Monster)) return false;
            Group.EnemyClasses.Add(Monster.UnitClass);
        }
    }
    OutGroups = MoveTemp(Groups);
    if (bOutHasLeader) *bOutHasLeader = bHasLeader;
    return true;
}

bool RunLevelDesign::Build(FRunTargetState& State, FText& OutError)
{
    OutError = NSLOCTEXT("RunLevelDesign", "InvalidBuild", "레벨 디자인의 저장 조건 또는 후보 수가 유효하지 않습니다.");
    TArray<FTargetRunGroup> Groups;
    if (!BuildGroups(State, Groups)) return false;
    State.Groups = MoveTemp(Groups);
    OutError = FText::GetEmpty();
    return true;
}

bool RunLevelDesign::Validate(const FRunTargetState& State, FText& OutError)
{
    OutError = NSLOCTEXT("RunLevelDesign", "InvalidState", "저장된 몬스터 카탈로그·레벨 규칙·시드 또는 확정 편성이 일치하지 않습니다. 저장 원본을 유지합니다.");
    if (State.LevelDesign.SchemaVersion == 0)
    {
        const FRunLevelDesignState Empty;
        if (!FRunLevelDesignState::StaticStruct()->CompareScriptStruct(&State.LevelDesign, &Empty, 0) || State.Groups.ContainsByPredicate([](const FTargetRunGroup& Group) { return !Group.EnemyRoster.IsEmpty(); })) return false;
        OutError = FText::GetEmpty();
        return true;
    }
    TArray<FTargetRunGroup> Expected;
    if (!BuildGroups(State, Expected)) return false;
    for (int32 Index = 0; Index < Expected.Num(); ++Index)
    {
        const FTargetRunGroup& Actual = State.Groups[Index];
        const FTargetRunGroup& Group = Expected[Index];
        if (Actual.EnemyClasses != Group.EnemyClasses || Actual.EnemyRoster.Num() != Group.EnemyRoster.Num() || Actual.GoldChoices != Group.GoldChoices || Actual.MaxHPGrowth != Group.MaxHPGrowth || Actual.SpeedGrowth != Group.SpeedGrowth || Actual.Opponent.Members.Num() != Group.Opponent.Members.Num()) return false;
        for (int32 Slot = 0; Slot < Group.EnemyRoster.Num(); ++Slot) if (!FRunMonsterDefinition::StaticStruct()->CompareScriptStruct(&Actual.EnemyRoster[Slot], &Group.EnemyRoster[Slot], 0)) return false;
        for (int32 Slot = 0; Slot < Group.Opponent.Members.Num(); ++Slot)
        {
            const FPartySnapshotStats& Stats = Actual.Opponent.Members[Slot].Stats;
            const FPartySnapshotStats& ExpectedStats = Group.Opponent.Members[Slot].Stats;
            if (Stats.MaxHP != ExpectedStats.MaxHP || Stats.CurrentHP != ExpectedStats.CurrentHP || Stats.Speed != ExpectedStats.Speed) return false;
        }
    }
    OutError = FText::GetEmpty();
    return true;
}
