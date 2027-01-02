#include "Game/Run/RunInnTable.h"
#include "ProjectA.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"

namespace RunInnTable
{
    const TMap<FGameplayTag, FOffer>& Meals()
    {
        static const auto Entries = []()
        {
            TMap<FGameplayTag, FOffer> Result;
            FString Text;
            if (!ProjectACsv::LoadDataCatalog(TEXT("INN_MEALS.csv"), Text)) return Result;
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Header[] = {TEXT("마을 태그"), TEXT("요리 태그"), TEXT("요리"), TEXT("효과")};
            if (!ProjectACsv::HasExactHeader(Rows, Header)) return Result;
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                if (Row.Num() != UE_ARRAY_COUNT(Header)) continue;
                const FGameplayTag Town = FGameplayTag::RequestGameplayTag(FName(Row[0]), false);
                const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(Row[1]), false);
                if (!Town.IsValid() || !Tag.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Town.Meal")))
                    || Result.Contains(Town) || !Row[2][0] || !Row[3][0])
                {
                    UE_LOG(LogProjectA, Error, TEXT("여관 요리 표 %d행의 마을·요리·효과를 확인하세요."), Index + 1);
                    continue;
                }
                Result.Add(Town, FOffer{Tag, Row[2], Row[3]});
            }
            return Result;
        }();
        return Entries;
    }

    const TArray<FGuest>& Guests()
    {
        static const auto Entries = []()
        {
            TArray<FGuest> Result;
            FString Text;
            if (!ProjectACsv::LoadDataCatalog(TEXT("INN_GUESTS.csv"), Text)) return Result;
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Header[] = {TEXT("투숙객"), TEXT("유형"), TEXT("가중치"), TEXT("제안 태그"), TEXT("제안"), TEXT("내용"), TEXT("조건")};
            if (!ProjectACsv::HasExactHeader(Rows, Header)) return Result;
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                if (Row.Num() != UE_ARRAY_COUNT(Header)) continue;
                const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(Row[3]), false);
                float Weight = 0;
                const bool bTrade = FStringView(Row[1]) == TEXT("거래");
                if (!Tag.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Town.Guest")))
                    || (!bTrade && FStringView(Row[1]) != TEXT("사연"))
                    || !ProjectACsv::ParseUnsignedFloat(Row[2], Weight) || Weight <= 0.f) continue;
                const FGameplayTag Group = Tag.RequestDirectParent();
                FGuest* Guest = Result.FindByPredicate([&](const FGuest& Entry) { return Entry.Tag == Group; });
                if (!Guest) Guest = &Result.Add_GetRef(FGuest{Group, Row[0], bTrade, Weight, {}});
                if (Guest->Name != Row[0] || Guest->Weight != Weight || Guest->bTrade != bTrade
                    || Guest->Options.ContainsByPredicate([&](const FOffer& Option) { return Option.Tag == Tag; })) continue;
                Guest->Options.Add(FOffer{Tag, Row[4], FString(Row[5]) + TEXT(" ") + Row[6]});
            }
            Result.RemoveAll([](const FGuest& Guest) { return Guest.Options.Num() != 2; });
            return Result;
        }();
        return Entries;
    }

    FString Name(FGameplayTag Tag)
    {
        if (!Tag.IsValid()) return {};
        for (const auto& Entry : Meals()) if (Entry.Value.Tag == Tag) return Entry.Value.Name;
        for (const auto& Guest : Guests())
        {
            if (Tag == Guest.Tag) return Guest.Name;
            for (const auto& Option : Guest.Options) if (Tag == Option.Tag) return Option.Name;
        }
        return {};
    }

    FString Summary(const FRunInnView& View)
    {
        if (!View.Meal.IsValid()) return {};
        return FString::Printf(TEXT("%s · %s · %s  (%s)"), *Name(View.Meal), *Name(View.Trade), *Name(View.Story), View.bUsed ? TEXT("이용함") : View.bPrepaid ? TEXT("선결제") : TEXT("1G"));
    }
}
