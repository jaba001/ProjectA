#include "Combat/Round/CombatReport.h"

void FCombatReport::RecordLink(int32 Source, int32 Target, ECombatLinkKind Kind, float Amount)
{
    if (Source == Target || !Units.IsValidIndex(Source)
        || !Units.IsValidIndex(Target) || Units[Source].bEnemy != Units[Target].bEnemy
        || !FMath::IsFinite(Amount) || Amount <= 0.f) return;
    FCombatPartyLink* Link = PartyLinks.FindByPredicate([=](const FCombatPartyLink& Entry)
    {
        return Entry.Source == Source && Entry.Target == Target
            && Entry.Kind == Kind;
    });
    if (!Link)
    {
        Link = &PartyLinks.AddDefaulted_GetRef();
        Link->Source = Source;
        Link->Target = Target;
        Link->Kind = Kind;
    }
    Link->Amount += Amount;
}

void FCombatReport::Record(int32 Source, int32 Target, const FString& Action, ECombatReportKind Kind, FCombatReportEvent Event, ECombatReportOrigin Origin, FName OriginId)
{
    if (!Units.IsValidIndex(Target) || (Source != INDEX_NONE && !Units.IsValidIndex(Source))
        || !FMath::IsFinite(Event.Amount) || !FMath::IsFinite(Event.Absorbed)
        || Event.Amount < 0.f || Event.Absorbed < 0.f
        || (Event.Amount == 0.f && Event.Absorbed == 0.f)) return;
    Event.Line = Lines.IndexOfByPredicate([&](const FCombatReportLine& Line)
    {
        return Line.Source == Source && Line.Target == Target
            && Line.Kind == Kind && Line.Origin == Origin
            && Line.OriginId == OriginId && Line.Action == Action;
    });
    if (Event.Line == INDEX_NONE)
    {
        Event.Line = Lines.AddDefaulted();
        FCombatReportLine& Added = Lines[Event.Line];
        Added.Source = Source;
        Added.Target = Target;
        Added.Kind = Kind;
        Added.Origin = Origin;
        Added.OriginId = OriginId;
        Added.Action = Action;
    }
    FCombatReportLine& Line = Lines[Event.Line];
    ++Line.Count;
    Line.Amount += Event.Amount;
    Line.Absorbed += Event.Absorbed;
    Line.MaxHit = FMath::Max(Line.MaxHit, Event.Amount);
    if (Event.bKill) ++Line.Kills;
    // A unit added mid-combat or totals missing from an older save are rebuilt once; the line above already holds this effect.
    // 전투 중 추가된 유닛이나 이전 저장에 없던 합계는 한 번 다시 만들며 위 집계 행에 이번 효과가 이미 들어 있습니다.
    if (UnitTotals.Num() != Units.Num()) UnitTotals = RebuildTotals();
    else AddToTotals(UnitTotals, Source, Target, Kind, Event.Amount, Event.Absorbed, Event.bKill ? 1 : 0);
    ++TotalEvents;
    if (Events.Num() >= MaxEvents) Events.RemoveAt(0, Events.Num() - MaxEvents + 1, EAllowShrinking::No);
    Events.Add(Event);
}

int32 FCombatReportCredit::LargestIndex(TConstArrayView<FCombatReportCredit> Credits)
{
    int32 Largest = INDEX_NONE;
    for (int32 Index = 0; Index < Credits.Num(); ++Index)
    {
        if (!Credits[Index].Counts()) continue;
        // The earliest of equal parts stays the largest.
        // 몫이 같으면 먼저 건 쪽을 가장 큰 몫으로 둡니다.
        if (Largest == INDEX_NONE || Credits[Index].Weight > Credits[Largest].Weight) Largest = Index;
    }
    return Largest;
}

void FCombatReport::RecordShared(TConstArrayView<FCombatReportCredit> Credits, int32 Target, const FString& Action, ECombatReportKind Kind,
    const FCombatReportEvent& Event, ECombatReportOrigin Origin, FName OriginId)
{
    const int32 Largest = Event.bKill ? FCombatReportCredit::LargestIndex(Credits) : INDEX_NONE;
    float Total = 0.f;
    int32 Last = INDEX_NONE;
    for (int32 Index = 0; Index < Credits.Num(); ++Index)
    {
        if (!Credits[Index].Counts()) continue;
        Total += Credits[Index].Weight;
        Last = Index;
    }
    if (Last == INDEX_NONE)
    {
        Record(INDEX_NONE, Target, Action, Kind, Event, Origin, OriginId);
        return;
    }
    float Amount = Event.Amount;
    float Absorbed = Event.Absorbed;
    for (int32 Index = 0; Index <= Last; ++Index)
    {
        if (!Credits[Index].Counts()) continue;
        FCombatReportEvent Part = Event;
        // The last part takes what is left, so rounding never loses or adds damage.
        // 마지막 몫이 남은 양을 가져가므로 반올림으로 피해가 사라지거나 늘지 않습니다.
        Part.Amount = Index == Last ? Amount : FMath::Min(Amount, Event.Amount * Credits[Index].Weight / Total);
        Part.Absorbed = Index == Last ? Absorbed : FMath::Min(Absorbed, Event.Absorbed * Credits[Index].Weight / Total);
        Part.bKill = Event.bKill && Index == Largest;
        Amount -= Part.Amount;
        Absorbed -= Part.Absorbed;
        Record(Credits[Index].Unit, Target, Action, Kind, Part, Origin, OriginId);
    }
}

void FCombatReport::RecordUse(int32 Unit, FName SkillId, const FString& Action)
{
    if (!Units.IsValidIndex(Unit) || SkillId.IsNone()) return;
    FCombatReportUse* Use = Uses.FindByPredicate([&](const FCombatReportUse& Entry) { return Entry.Unit == Unit && Entry.SkillId == SkillId; });
    if (!Use)
    {
        Use = &Uses.AddDefaulted_GetRef();
        Use->Unit = Unit;
        Use->SkillId = SkillId;
        Use->Action = Action;
    }
    ++Use->Count;
}

void FCombatReport::AddToTotals(TArray<FCombatReportTotals>& Totals, int32 Source, int32 Target, ECombatReportKind Kind, float Amount, float Absorbed, int32 Kills)
{
    if (!Totals.IsValidIndex(Target)) return;
    if (Kind == ECombatReportKind::Damage)
    {
        Totals[Target].Taken += Amount;
        Totals[Target].Absorbed += Absorbed;
    }
    // Periodic effects may have no unique instigator. Never charge the victim with dealing them.
    // 원인자가 하나로 정해지지 않는 지속 피해를 피해자가 가한 것으로 집계하지 않습니다.
    if (!Totals.IsValidIndex(Source)) return;
    FCombatReportTotals& Dealer = Totals[Source];
    if (Kind == ECombatReportKind::Damage) Dealer.Dealt += Amount;
    else if (Kind == ECombatReportKind::Heal) Dealer.Healing += Amount;
    else if (Kind == ECombatReportKind::Shield) Dealer.Shield += Amount;
    Dealer.Kills += Kills;
}

TArray<FCombatReportTotals> FCombatReport::Totals() const
{
    return UnitTotals.Num() == Units.Num() ? UnitTotals : RebuildTotals();
}

TArray<FCombatReportTotals> FCombatReport::RebuildTotals() const
{
    TArray<FCombatReportTotals> Result;
    Result.SetNum(Units.Num());
    for (const FCombatReportLine& Line : Lines) AddToTotals(Result, Line.Source, Line.Target, Line.Kind, Line.Amount, Line.Absorbed, Line.Kills);
    return Result;
}
