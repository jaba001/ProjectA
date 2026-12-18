#include "Combat/Round/CombatReport.h"

void FCombatReport::Record(int32 Source, int32 Target, const FString& Action, ECombatReportKind Kind, FCombatReportEvent Event)
{
    if (!Units.IsValidIndex(Target) || (Source != INDEX_NONE && !Units.IsValidIndex(Source))
        || !FMath::IsFinite(Event.Amount) || !FMath::IsFinite(Event.Absorbed)
        || Event.Amount < 0.f || Event.Absorbed < 0.f
        || (Event.Amount == 0.f && Event.Absorbed == 0.f)) return;
    Event.Line = Lines.IndexOfByPredicate([&](const FCombatReportLine& Line)
    {
        return Line.Source == Source && Line.Target == Target
            && Line.Kind == Kind && Line.Action == Action;
    });
    if (Event.Line == INDEX_NONE)
    {
        Event.Line = Lines.AddDefaulted();
        FCombatReportLine& Added = Lines[Event.Line];
        Added.Source = Source;
        Added.Target = Target;
        Added.Kind = Kind;
        Added.Action = Action;
    }
    FCombatReportLine& Line = Lines[Event.Line];
    ++Line.Count;
    Line.Amount += Event.Amount;
    Line.Absorbed += Event.Absorbed;
    if (Event.bKill) ++Line.Kills;
    ++TotalEvents;
    if (Events.Num() >= MaxEvents) Events.RemoveAt(0, Events.Num() - MaxEvents + 1, EAllowShrinking::No);
    Events.Add(Event);
}

TArray<FCombatReportTotals> FCombatReport::Totals() const
{
    TArray<FCombatReportTotals> Result;
    Result.SetNum(Units.Num());
    for (const FCombatReportLine& Line : Lines)
    {
        if (!Result.IsValidIndex(Line.Target)) continue;
        if (Line.Kind == ECombatReportKind::Damage)
        {
            Result[Line.Target].Taken += Line.Amount;
            Result[Line.Target].Absorbed += Line.Absorbed;
        }
        // Periodic effects may have no unique instigator. Never charge the victim with dealing them.
        // 원인자가 하나로 정해지지 않는 지속 피해를 피해자가 가한 것으로 집계하지 않습니다.
        if (!Result.IsValidIndex(Line.Source)) continue;
        FCombatReportTotals& Source = Result[Line.Source];
        if (Line.Kind == ECombatReportKind::Damage) Source.Dealt += Line.Amount;
        else if (Line.Kind == ECombatReportKind::Heal) Source.Healing += Line.Amount;
        else if (Line.Kind == ECombatReportKind::Shield) Source.Shield += Line.Amount;
        Source.Kills += Line.Kills;
    }
    return Result;
}
