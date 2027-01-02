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
            const TCHAR* Headers[] =
            {
                TEXT("아이템 ID"), TEXT("효과 태그"), TEXT("내부 쿨타임(초)"), TEXT("전투당 횟수"), TEXT("이동 속도 증가"), TEXT("조건 충족 시 속도 증가"),
                TEXT("동작 거리(m)"), TEXT("동작 시간(초)"), TEXT("회피 비용"), TEXT("효과량"), TEXT("보조 효과량"), TEXT("설명")
            };
            if (Rows.Num() < 2 || !ProjectACsv::HasExactHeader(Rows, Headers))
            {
                UE_LOG(LogProjectA, Error, TEXT("ITEM_PASSIVES.csv의 열 이름과 순서 또는 데이터 행을 확인하세요."));
                return;
            }
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                if (Row.Num() != static_cast<int32>(UE_ARRAY_COUNT(Headers)))
                {
                    UE_LOG(LogProjectA, Error, TEXT("장비 패시브 %d행의 열 수 오류"), Index + 1);
                    continue;
                }
                const FName Item(Row[0]);
                RunItemPassives::FRule Rule;
                Rule.Tag = FGameplayTag::RequestGameplayTag(FName(Row[1]), false);
                const bool bTiming = ProjectACsv::ParseDecimalFloat(Row[2], Rule.Interval) && ProjectACsv::ParseUnsignedInt(Row[3], Rule.Limit);
                const bool bSpeed = ProjectACsv::ParseDecimalFloat(Row[4], Rule.Speed) && ProjectACsv::ParseDecimalFloat(Row[5], Rule.Boost);
                const bool bMotion = ProjectACsv::ParseDecimalFloat(Row[6], Rule.RangeCm) && ProjectACsv::ParseDecimalFloat(Row[7], Rule.Seconds);
                const bool bEffect = ProjectACsv::ParseUnsignedInt(Row[8], Rule.Cost) && ProjectACsv::ParseDecimalFloat(Row[9], Rule.Amount) && ProjectACsv::ParseDecimalFloat(Row[10], Rule.Extra);
                if (!Rule.Tag.IsValid()
                    || Item.IsNone()
                    || Items.Contains(Item)
                    || Rules.Contains(Rule.Tag)
                    || !bTiming
                    || !bSpeed
                    || !bMotion
                    || !bEffect
                    || Rule.Cost > 2
                    || Rule.Interval < 0
                    || Rule.Seconds < 0
                    || Rule.RangeCm < 0
                    || Rule.RangeCm > MAX_flt / 100.f)
                {
                    UE_LOG(LogProjectA, Error, TEXT("장비 패시브 %d행을 확인하세요. %s"), Index + 1, Row[1]);
                    continue;
                }
                Rule.RangeCm *= 100.f;
                Rule.DescriptionTemplate = Row[11];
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

FText RunItemPassives::Description(const FRule& Rule)
{
    // Stat-only items and helmet AI already have their own lines.
    // 능력치만 있는 장비와 투구 AI는 각 항목에서 따로 표시합니다.
    if (Rule.DescriptionTemplate.IsEmpty() && Rule.Speed <= 0.f) return FText::GetEmpty();
    FString EffectText = Rule.DescriptionTemplate;
    EffectText.ReplaceInline(TEXT("{효과량}"), *FString::Printf(TEXT("%g"), Rule.Amount));
    EffectText.ReplaceInline(TEXT("{보조 효과량}"), *FString::Printf(TEXT("%g"), Rule.Extra));
    EffectText.ReplaceInline(TEXT("{비율}"), *FString::Printf(TEXT("%g%%"), Rule.Amount * 100.f));
    EffectText.ReplaceInline(TEXT("{보조 비율}"), *FString::Printf(TEXT("%g%%"), Rule.Extra * 100.f));
    EffectText.ReplaceInline(TEXT("{가속}"), *FString::Printf(TEXT("+%g%%"), Rule.Boost * 100.f));
    // Per-target and shared limits belong in the sentence, separate from the wearer's own cooldown.
    // 대상별 제한과 파티 공용 횟수는 착용자 개인의 재사용 시간과 구분해 본문에 표시합니다.
    const bool bInlineInterval = EffectText.ReplaceInline(TEXT("{간격}"), *FString::Printf(TEXT("%g초"), Rule.Interval)) > 0;
    const bool bInlineLimit = EffectText.ReplaceInline(TEXT("{횟수}"), *FString::Printf(TEXT("%d회"), Rule.Limit)) > 0;
    TArray<FString> Details;
    if (Rule.Speed > 0.f) Details.Add(FString::Printf(TEXT("%s이동 속도 +%g%%"), Rule.Boost > 0.f ? TEXT("기본 ") : TEXT(""), Rule.Speed * 100.f));
    if (Rule.RangeCm > 0.f) Details.Add(FString::Printf(TEXT("최대 %gm"), Rule.RangeCm / 100.f));
    if (Rule.Seconds > 0.f) Details.Add(FString::Printf(TEXT("이동 %g초"), Rule.Seconds));
    if (Rule.Cost > 0) Details.Add(FString::Printf(TEXT("회피 %d점 소모"), Rule.Cost));
    if (!bInlineInterval && Rule.Interval > 0.f
        && Rule.Limit != 1) Details.Add(FString::Printf(TEXT("재사용 %g초"), Rule.Interval));
    if (!bInlineLimit && Rule.Limit > 0) Details.Add(FString::Printf(TEXT("전투당 %d회"), Rule.Limit));
    if (!Details.IsEmpty())
    {
        if (!EffectText.IsEmpty()) EffectText.AppendChar(TEXT('\n'));
        EffectText += FString::Join(Details, TEXT(" · "));
    }
    return FText::FromString(MoveTemp(EffectText));
}
