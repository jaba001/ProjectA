#include "Game/Run/RunItemPassives.h"
#include "ProjectA.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"

namespace
{
    struct FPassiveTable
    {
        TMap<FName, FGameplayTag> Items;
        TMap<FGameplayTag, RunItemPassives::FRule> Rules;
        TMap<FName, FGameplayTag> Effects;

        FPassiveTable()
        {
            FString Text;
            if (!ProjectACsv::LoadDataCatalog(TEXT("ITEM_PASSIVES.csv"), Text))
            {
                UE_LOG(LogProjectA, Error, TEXT("장비 패시브 표를 읽을 수 없습니다."));
                return;
            }
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                if (Row.Num() != 10)
                {
                    UE_LOG(LogProjectA, Error, TEXT("장비 패시브 %d행의 열 수 오류"), Index + 1);
                    continue;
                }
                const FName Item(Row[0]);
                RunItemPassives::FRule Rule;
                Rule.Tag = FGameplayTag::RequestGameplayTag(FName(Row[1]), false);
                const bool bTiming = LexTryParseString(Rule.Interval, Row[2]) && LexTryParseString(Rule.Limit, Row[3]);
                const bool bSpeed = LexTryParseString(Rule.Speed, Row[4]) && LexTryParseString(Rule.Boost, Row[5]);
                const bool bMotion = LexTryParseString(Rule.RangeCm, Row[6]) && LexTryParseString(Rule.Seconds, Row[7]);
                const bool bEffect = LexTryParseString(Rule.Cost, Row[8]) && LexTryParseString(Rule.Amount, Row[9]);
                if (!Rule.Tag.IsValid()
                    || Item.IsNone()
                    || Items.Contains(Item)
                    || Rules.Contains(Rule.Tag)
                    || !bTiming
                    || !bSpeed
                    || !bMotion
                    || !bEffect
                    || Rule.Cost < 0
                    || Rule.Cost > 2
                    || Rule.Interval < 0
                    || Rule.Limit < 0
                    || Rule.Seconds < 0
                    || Rule.RangeCm < 0)
                {
                    UE_LOG(LogProjectA, Error, TEXT("장비 패시브 %d행을 확인하세요. %s"), Index + 1, Row[1]);
                    continue;
                }
                Rule.RangeCm *= 100.f;
                Items.Add(Item, Rule.Tag);
                Effects.Add(Rule.Tag.GetTagLeafName(), Rule.Tag);
                Rules.Add(Rule.Tag, Rule);
            }
        }
    };

    const FPassiveTable& PassiveTable()
    {
        static const FPassiveTable Table;
        return Table;
    }
}

void RunItemPassives::AppendTags(FName ItemId, FGameplayTagContainer& Tags)
{
    if (const FGameplayTag* Tag = PassiveTable().Items.Find(ItemId)) Tags.AddTag(*Tag);
}

const RunItemPassives::FRule* RunItemPassives::Find(FGameplayTag Tag)
{
    return PassiveTable().Rules.Find(Tag);
}

FGameplayTag RunItemPassives::Effect(FName Name)
{
    return PassiveTable().Effects.FindRef(Name);
}
