#include "Game/Run/RunItemHitRules.h"
#include "Combat/Round/CombatStatusRules.h"
#include "ProjectA.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"

namespace
{
    using namespace RunItemHitRules;

    bool ParseTiming(const FString& Text, ETiming& Timing)
    {
        if (Text == TEXT("대상별")) Timing = ETiming::EachTarget;
        else if (Text == TEXT("첫 적중")) Timing = ETiming::FirstHit;
        else if (Text == TEXT("적마다 한 번")) Timing = ETiming::OncePerEnemy;
        else if (Text == TEXT("두 번째부터")) Timing = ETiming::Repeat;
        else if (Text == TEXT("모든 적중")) Timing = ETiming::EveryHit;
        else if (Text == TEXT("시전당 한 번")) Timing = ETiming::OncePerCast;
        else if (Text == TEXT("이미 맞힌 적")) Timing = ETiming::Known;
        else return false;
        return true;
    }

    bool ParseCondition(const FString& Text, ECondition& Condition)
    {
        if (Text.IsEmpty()) Condition = ECondition::None;
        else if (Text == TEXT("단독 적")) Condition = ECondition::LoneEnemy;
        else if (Text == TEXT("다중 적중")) Condition = ECondition::MultiHit;
        else if (Text == TEXT("단일 적중")) Condition = ECondition::SingleHit;
        else if (Text == TEXT("첫 시전")) Condition = ECondition::FirstCast;
        else if (Text == TEXT("마지막 공격자")) Condition = ECondition::LastAttacker;
        else if (Text == TEXT("착용자 보호막")) Condition = ECondition::OwnerShield;
        else if (Text == TEXT("대상 HP 이하")) Condition = ECondition::TargetLife;
        else if (Text == TEXT("거리 이상")) Condition = ECondition::Far;
        else if (Text == TEXT("거리 미만")) Condition = ECondition::Near;
        else if (Text == TEXT("정지")) Condition = ECondition::Still;
        else if (Text == TEXT("연속 시전")) Condition = ECondition::CastStreak;
        else if (Text == TEXT("연속 적중")) Condition = ECondition::HitStreak;
        else return false;
        return true;
    }

    bool ParseFlag(const TCHAR* Text, bool& bValue)
    {
        int32 Value = 0;
        if (!ProjectACsv::ParseUnsignedInt(Text, Value) || Value > 1) return false;
        bValue = Value == 1;
        return true;
    }

    // An empty cell means no status. A filled cell must name a status the combat rules support.
    // 빈 칸은 상태 없음이며, 값이 있으면 전투 규칙이 지원하는 상태여야 합니다.
    bool ParseStatus(const TCHAR* Text, FGameplayTag& Status)
    {
        if (!*Text) return true;
        Status = FGameplayTag::RequestGameplayTag(FName(Text), false);
        return CombatStatusRules::IsSupportedStatus(Status);
    }

    struct FHitRuleTable
    {
        TMap<FName, FGameplayTag> Items;
        TMap<FGameplayTag, TArray<FRule>> Rules;
        bool bLoaded = false;

        FHitRuleTable()
        {
            bLoaded = Load();
            if (!bLoaded) UE_LOG(LogProjectA, Error, TEXT("장비 적중 효과 표가 잘못되었습니다."));
        }

        bool Load()
        {
            FString Text;
            if (!ProjectACsv::LoadDataCatalog(TEXT("ITEM_HIT_RULES.csv"), Text)) return false;
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] =
            {
                TEXT("아이템 ID"), TEXT("효과 태그"), TEXT("스킬 태그"), TEXT("탄약 스킬"), TEXT("이 무기"), TEXT("발동"), TEXT("시전 주기"), TEXT("시전 순번"), TEXT("조건"),
                TEXT("조건 상태"), TEXT("조건 수치"), TEXT("소모"), TEXT("부여 상태"), TEXT("수치"), TEXT("추가 피해"), TEXT("피해 배율(%)"), TEXT("방어 무시(%)"), TEXT("설명")
            };
            if (Rows.Num() < 2 || !ProjectACsv::HasExactHeader(Rows, Headers)) return false;
            const FGameplayTag Root = FGameplayTag::RequestGameplayTag(TEXT("Item.Hit"), false);
            TMap<FGameplayTag, FName> Owners;
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                if (Row.Num() != static_cast<int32>(UE_ARRAY_COUNT(Headers))) return Fail(Index);
                const FName Item(Row[0]);
                FRule Rule;
                Rule.Tag = FGameplayTag::RequestGameplayTag(FName(Row[1]), false);
                // One tag links one item to all of its rows. Sharing a tag between items would merge their effects.
                // 태그 하나가 아이템 하나의 모든 행을 묶습니다. 아이템끼리 태그를 공유하면 효과가 합쳐지므로 막습니다.
                if (Item.IsNone()
                    || !Root.IsValid()
                    || !Rule.Tag.MatchesTag(Root)
                    || Rule.Tag == Root
                    || Owners.FindOrAdd(Rule.Tag, Item) != Item
                    || Items.FindOrAdd(Item, Rule.Tag) != Rule.Tag) return Fail(Index);
                TArray<FString> Skills;
                FString(Row[2]).ParseIntoArray(Skills, TEXT(";"));
                for (const FString& Skill : Skills)
                {
                    const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Skill.TrimStartAndEnd()), false);
                    if (!Tag.IsValid()) return Fail(Index);
                    Rule.Skills.AddTag(Tag);
                }
                float Percent = 0.f;
                float Ignored = 0.f;
                if (!ParseFlag(Row[3], Rule.bAmmo)
                    || !ParseFlag(Row[4], Rule.bOwnWeapon)
                    || !ParseTiming(Row[5], Rule.Timing)
                    || !ProjectACsv::ParseUnsignedInt(Row[6], Rule.Period)
                    || !ProjectACsv::ParseUnsignedInt(Row[7], Rule.Phase)
                    || !ParseCondition(Row[8], Rule.Condition)
                    || !ParseStatus(Row[9], Rule.RequiredStatus)
                    || !ProjectACsv::ParseUnsignedInt(Row[10], Rule.RequiredValue)
                    || !ProjectACsv::ParseUnsignedInt(Row[11], Rule.Consume)
                    || !ParseStatus(Row[12], Rule.Status)
                    || !ProjectACsv::ParseUnsignedInt(Row[13], Rule.Value)
                    || !ProjectACsv::ParseDecimalFloat(Row[14], Rule.Damage)
                    || !ProjectACsv::ParseDecimalFloat(Row[15], Percent)
                    || !ProjectACsv::ParseDecimalFloat(Row[16], Ignored)) return Fail(Index);
                Rule.Scale = Percent / 100.f;
                Rule.ArmorIgnore = Ignored / 100.f;
                const bool bRequires = Rule.RequiredStatus.IsValid();
                const bool bNumber = UsesNumber(Rule.Condition);
                const bool bGrants = Rule.Status.IsValid();
                // The condition number belongs either to a required status or to a numeric condition, never to both.
                // 조건 수치는 조건 상태나 수치 조건 중 하나에만 쓰며 둘을 함께 쓰지 않습니다.
                if (Rule.Period < 1
                    || Rule.Phase >= Rule.Period
                    || (bRequires && bNumber)
                    || (bRequires || bNumber) != (Rule.RequiredValue > 0)
                    || Rule.Consume > (bRequires ? Rule.RequiredValue : 0)
                    || bGrants != (Rule.Value > 0)
                    || Rule.Damage < 0.f
                    || Rule.Scale <= 0.f
                    || Rule.ArmorIgnore < 0.f
                    || Rule.ArmorIgnore > 1.f
                    || (!bGrants
                        && Rule.Damage <= 0.f
                        && Rule.Scale == 1.f
                        && Rule.ArmorIgnore <= 0.f)) return Fail(Index);
                Rule.DescriptionTemplate = Row[17];
                Rules.FindOrAdd(Rule.Tag).Add(MoveTemp(Rule));
            }
            return true;
        }

        bool Fail(int32 Index)
        {
            UE_LOG(LogProjectA, Error, TEXT("ITEM_HIT_RULES.csv %d행 오류"), Index + 1);
            return false;
        }
    };

    const FHitRuleTable& HitRuleTable()
    {
        static const FHitRuleTable Table;
        return Table;
    }
}

bool RunItemHitRules::UsesNumber(ECondition Condition)
{
    return Condition == ECondition::TargetLife
        || Condition == ECondition::Far
        || Condition == ECondition::Near
        || Condition == ECondition::Still
        || Condition == ECondition::CastStreak
        || Condition == ECondition::HitStreak;
}

bool RunItemHitRules::IsLoaded()
{
    return HitRuleTable().bLoaded;
}

void RunItemHitRules::AppendTags(FName ItemId, FGameplayTagContainer& Tags)
{
    const FHitRuleTable& Table = HitRuleTable();
    if (!Table.bLoaded) return;
    if (const FGameplayTag* Tag = Table.Items.Find(ItemId)) Tags.AddTag(*Tag);
}

TConstArrayView<RunItemHitRules::FRule> RunItemHitRules::Find(FGameplayTag Tag)
{
    const FHitRuleTable& Table = HitRuleTable();
    const TArray<FRule>* Found = Table.bLoaded ? Table.Rules.Find(Tag) : nullptr;
    return Found ? TConstArrayView<FRule>(*Found) : TConstArrayView<FRule>();
}

const TMap<FName, FGameplayTag>& RunItemHitRules::Items()
{
    return HitRuleTable().Items;
}

FText RunItemHitRules::Description(const FRule& Rule)
{
    FString Text = Rule.DescriptionTemplate;
    Text.ReplaceInline(TEXT("{수치}"), *FString::FromInt(Rule.Value));
    Text.ReplaceInline(TEXT("{피해}"), *FString::Printf(TEXT("%g"), Rule.Damage));
    Text.ReplaceInline(TEXT("{배율}"), *FString::Printf(TEXT("%g%%"), FMath::Abs(Rule.Scale - 1.f) * 100.f));
    Text.ReplaceInline(TEXT("{조건 수치}"), *FString::FromInt(Rule.RequiredValue));
    Text.ReplaceInline(TEXT("{소모}"), *FString::FromInt(Rule.Consume));
    Text.ReplaceInline(TEXT("{방어 무시}"), *FString::Printf(TEXT("%g%%"), Rule.ArmorIgnore * 100.f));
    return FText::FromString(MoveTemp(Text));
}
