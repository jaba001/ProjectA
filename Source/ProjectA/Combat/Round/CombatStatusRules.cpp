#include "Combat/Round/CombatStatusRules.h"
#include "AbilitySystemComponent.h"
#include "GAS/CombatGameplayTags.h"
#include "Unit/UnitBase.h"

namespace
{
    using namespace ProjectACombatTags;
    constexpr int32 ShatterThreshold = 3;

    bool UsesDuration(const FGameplayTag& Status)
    {
        return Status == Status_Bleeding
            || Status == Status_Chilled
            || Status == Status_Shocked;
    }

    FCombatStatusEntry* Find(TArray<FCombatStatusEntry>& Entries, const FGameplayTag& Status)
    {
        return Entries.FindByPredicate([&Status](const FCombatStatusEntry& Entry) { return Entry.Status == Status; });
    }

    const FCombatStatusEntry* Find(const TArray<FCombatStatusEntry>& Entries, const FGameplayTag& Status)
    {
        return Entries.FindByPredicate([&Status](const FCombatStatusEntry& Entry) { return Entry.Status == Status; });
    }

    int32 SaturatingAdd(int32 A, int32 B)
    {
        return static_cast<int32>(FMath::Clamp<int64>(static_cast<int64>(A) + B, 0, MAX_int32));
    }
}

TConstArrayView<FGameplayTag> CombatStatusRules::SupportedStatuses()
{
    static const FGameplayTag Tags[] = {Status_Burning, Status_Poisoned, Status_Bleeding, Status_Chilled, Status_Stunned, Status_Shocked};
    return Tags;
}

TConstArrayView<FGameplayTag> CombatStatusRules::EquipmentStatuses()
{
    static const FGameplayTag Tags[] = {Status_Burning, Status_Poisoned, Status_Bleeding, Status_Shocked};
    return Tags;
}

CombatStatusRules::FTuning CombatStatusRules::FTuning::FromSettings()
{
    FTuning Tuning;
    if (const UProjectAStatusEffectSettings* Settings = GetDefault<UProjectAStatusEffectSettings>())
    {
        Tuning.BurnDecay = Settings->BurnDecay;
        Tuning.BleedingRounds = FMath::Max(1, Settings->BleedingRounds);
        Tuning.ChillRounds = FMath::Max(1, Settings->ChillRounds);
        Tuning.ChillSeconds = FMath::Clamp(Settings->ChillSeconds, 0.1f, 60.f);
        Tuning.ShockRounds = FMath::Max(1, Settings->ShockRounds);
        Tuning.ChillSpeedPerPoint = FMath::Max(0.f, Settings->ChillSpeedPerPoint);
        Tuning.MinimumChilledSpeed = FMath::Max(0.1f, Settings->MinimumChilledSpeed);
    }
    return Tuning;
}

bool CombatStatusRules::IsWithinShockRadius(const FVector& ImpactCenter, const FVector& AllyCenter)
{
    return FVector::DistSquared2D(ImpactCenter, AllyCenter) <= FMath::Square(ShockRadiusCm);
}

bool CombatStatusRules::IsSupportedStatus(const FGameplayTag& Status)
{
    return SupportedStatuses().Contains(Status);
}

bool CombatStatusRules::IsValidEntry(const FCombatStatusEntry& Entry)
{
    if (Entry.bShatterSpent && Entry.Status != Status_Chilled) return false;
    if (Entry.Status == Mark_Shatter) return Entry.Value == 1 && Entry.RemainingRounds == 0;
    // Stun is resolved instantly and never persists; other entries need non-negative bounded values.
    // 스턴은 즉시 처리되어 저장되지 않으며 나머지 항목은 음수가 아닌 제한된 값을 가져야 합니다.
    return IsSupportedStatus(Entry.Status)
        && Entry.Status != Status_Stunned
        && Entry.Value >= 0
        && Entry.RemainingRounds >= 0
        && Entry.RemainingRounds <= 100
        && Entry.ApplierId >= MixedApplier;
}

int32 CombatStatusRules::CountAilments(const TArray<FCombatStatusEntry>& Entries)
{
    return Entries.Num() - (Has(Entries, Mark_Shatter) ? 1 : 0);
}

bool CombatStatusRules::CanShatter(const TArray<FCombatStatusEntry>& Entries)
{
    if (Has(Entries, Mark_Shatter)) return true;
    const FCombatStatusEntry* Chill = Find(Entries, Status_Chilled);
    return Chill
        && !Chill->bShatterSpent
        && Chill->Value >= ShatterThreshold;
}

bool CombatStatusRules::RestoreShatterMark(TArray<FCombatStatusEntry>& Entries)
{
    // Rebuild an earned mark on load, without rearming the remainder of a spent stack.
    // 불러올 때 이미 얻은 표식을 복구하되 소모 후 남은 냉각으로 다시 만들지 않습니다.
    const FCombatStatusEntry* Chill = Find(Entries, Status_Chilled);
    if (Has(Entries, Mark_Shatter)) return !Chill || !Chill->bShatterSpent;
    if (CanShatter(Entries)) Entries.Add({Mark_Shatter, 1, 0});
    return true;
}

bool CombatStatusRules::ConsumeShatter(TArray<FCombatStatusEntry>& Entries)
{
    if (!CanShatter(Entries)) return false;
    Remove(Entries, Mark_Shatter);
    if (FCombatStatusEntry* Chill = Find(Entries, Status_Chilled))
    {
        if (Chill->Value <= ShatterThreshold) Remove(Entries, Status_Chilled);
        else
        {
            Chill->Value -= ShatterThreshold;
            Chill->bShatterSpent = true;
        }
    }
    return true;
}

int32 CombatStatusRules::GetValue(const TArray<FCombatStatusEntry>& Entries, const FGameplayTag& Status)
{
    const FCombatStatusEntry* Entry = Find(Entries, Status);
    return Entry ? Entry->Value : 0;
}

bool CombatStatusRules::Has(const TArray<FCombatStatusEntry>& Entries, const FGameplayTag& Status)
{
    return Find(Entries, Status) != nullptr;
}

void CombatStatusRules::Remove(TArray<FCombatStatusEntry>& Entries, const FGameplayTag& Status)
{
    Entries.RemoveAll([&Status](const FCombatStatusEntry& Entry) { return Entry.Status == Status; });
}

int32 CombatStatusRules::GetApplier(const TArray<FCombatStatusEntry>& Entries, const FGameplayTag& Status)
{
    const FCombatStatusEntry* Entry = Find(Entries, Status);
    return Entry ? Entry->ApplierId : UnknownApplier;
}

void CombatStatusRules::AddValueStatus(TArray<FCombatStatusEntry>& Entries, const FGameplayTag& Status, int32 Value, const FTuning& Tuning, int32 ApplierId)
{
    if (Value <= 0
        || !IsSupportedStatus(Status)
        || Status == Status_Stunned) return;
    FCombatStatusEntry* Entry = Find(Entries, Status);
    const bool bFresh = !Entry || Entry->Value <= 0;
    if (!Entry)
    {
        Entry = &Entries.AddDefaulted_GetRef();
        Entry->Status = Status;
    }
    // A fresh status belongs to whoever applies it; adding to another unit's status leaves no single applier.
    // 새로 걸린 상태는 건 유닛의 것이며 다른 유닛의 상태에 더하면 단일 부여자가 없어집니다.
    if (ApplierId != KeepApplier)
    {
        if (bFresh) Entry->ApplierId = ApplierId;
        else if (Entry->ApplierId != ApplierId) Entry->ApplierId = MixedApplier;
    }
    Entry->Value = SaturatingAdd(Entry->Value, Value);
    // Reapplying a duration status adds its value and refreshes the duration.
    // 지속형 상태를 다시 부여하면 수치를 더하고 지속시간을 갱신합니다.
    if (Status == Status_Bleeding) Entry->RemainingRounds = Tuning.BleedingRounds;
    else if (Status == Status_Chilled)
    {
        Entry->RemainingRounds = Tuning.ChillRounds;
        Entry->bShatterSpent = false;
        if (Entry->Value >= ShatterThreshold && !Has(Entries, Mark_Shatter)) Entries.Add({Mark_Shatter, 1, 0});
    }
    else if (Status == Status_Shocked) Entry->RemainingRounds = Tuning.ShockRounds;
}

int32 CombatStatusRules::NextBurn(int32 Burn, ECombatBurnDecay Decay)
{
    const int32 Half = FMath::Max(0, Burn) / 2;
    return Decay == ECombatBurnDecay::HalfFloor ? Half : FMath::Max(0, Half - 1);
}

CombatStatusRules::FRoundEndDamageList CombatStatusRules::TickRoundEnd(TArray<FCombatStatusEntry>& Entries, const FTuning& Tuning)
{
    FRoundEndDamageList Damage;
    if (FCombatStatusEntry* Burn = Find(Entries, Status_Burning); Burn && Burn->Value > 0)
    {
        Damage.Add({Status_Burning, Burn->Value, Burn->ApplierId});
        Burn->Value = NextBurn(Burn->Value, Tuning.BurnDecay);
    }
    if (FCombatStatusEntry* Poison = Find(Entries, Status_Poisoned); Poison && Poison->Value > 0)
    {
        Damage.Add({Status_Poisoned, Poison->Value, Poison->ApplierId});
        Poison->Value = FMath::Max(0, Poison->Value - 1);
    }
    Entries.RemoveAll([](const FCombatStatusEntry& Entry) { return (Entry.Status == Status_Burning || Entry.Status == Status_Poisoned) && Entry.Value <= 0; });
    return Damage;
}

void CombatStatusRules::AdvancePlanningBoundary(TArray<FCombatStatusEntry>& Entries, bool bTimedChill)
{
    const auto CountsRounds = [bTimedChill](const FCombatStatusEntry& Entry) { return UsesDuration(Entry.Status) && !(bTimedChill && Entry.Status == Status_Chilled); };
    Entries.RemoveAll([&CountsRounds](const FCombatStatusEntry& Entry) { return CountsRounds(Entry) && Entry.RemainingRounds <= 0; });
    for (FCombatStatusEntry& Entry : Entries)
    {
        if (CountsRounds(Entry)) --Entry.RemainingRounds;
    }
}

bool CombatStatusRules::AdvanceChill(TArray<FCombatStatusEntry>& Entries, TArray<FChillStack>& Stacks, double Now, double Seconds)
{
    const int32 Value = GetValue(Entries, Status_Chilled);
    int64 Tracked = 0;
    for (const FChillStack& Stack : Stacks) Tracked += Stack.Value;
    bool bChanged = Value != Tracked;
    if (Value > Tracked) Stacks.Add({Now + Seconds, static_cast<int32>(Value - Tracked)});
    int64 Consumed = FMath::Max<int64>(0, Tracked - Value);
    while (Consumed > 0)
    {
        const int32 Taken = static_cast<int32>(FMath::Min<int64>(Consumed, Stacks[0].Value));
        Stacks[0].Value -= Taken;
        Consumed -= Taken;
        if (Stacks[0].Value <= 0) Stacks.RemoveAt(0);
    }
    int32 Expired = 0;
    while (!Stacks.IsEmpty() && Stacks[0].ExpireTime <= Now + 0.00001)
    {
        Expired += Stacks[0].Value;
        Stacks.RemoveAt(0);
    }
    if (Expired <= 0) return bChanged;
    if (FCombatStatusEntry* Chill = Find(Entries, Status_Chilled))
    {
        Chill->Value -= Expired;
        if (Chill->Value <= 0) Remove(Entries, Status_Chilled);
    }
    return true;
}

float CombatStatusRules::ChilledSpeed(float BaseSpeed, const TArray<FCombatStatusEntry>& Entries, const FTuning& Tuning)
{
    const int32 Chill = GetValue(Entries, Status_Chilled);
    if (Chill <= 0 || !FMath::IsFinite(BaseSpeed)) return BaseSpeed;
    // Never raise an already slower unit to the floor value.
    // 이미 최소값보다 느린 유닛을 최소값까지 올리지 않습니다.
    return FMath::Min(BaseSpeed, FMath::Max(Tuning.MinimumChilledSpeed, BaseSpeed - Chill * Tuning.ChillSpeedPerPoint));
}

void CombatStatusRules::SyncOwnedTags(AUnitBase* Unit, const TArray<FCombatStatusEntry>& Entries)
{
    UAbilitySystemComponent* ASC = IsValid(Unit) && Unit->HasAuthority() ? Unit->GetAbilitySystemComponent() : nullptr;
    if (!ASC) return;
    for (const FGameplayTag& Status : SupportedStatuses()) ASC->SetLooseGameplayTagCount(Status, Has(Entries, Status) ? 1 : 0);
    ASC->SetLooseGameplayTagCount(Mark_Shatter, Has(Entries, Mark_Shatter) ? 1 : 0);
}

FText CombatStatusRules::Summary(const TArray<FCombatStatusEntry>& Entries)
{
    TArray<FText> Parts;
    for (const FCombatStatusEntry& Entry : Entries)
    {
        if (Entry.Status == Mark_Shatter)
        {
            Parts.Add(FText::FromString(TEXT("파쇄 표식")));
            continue;
        }
        FText Name;
        if (Entry.Status == Status_Burning) Name = NSLOCTEXT("CombatStatus", "Burning", "화상");
        else if (Entry.Status == Status_Poisoned) Name = NSLOCTEXT("CombatStatus", "Poisoned", "중독");
        else if (Entry.Status == Status_Bleeding) Name = NSLOCTEXT("CombatStatus", "Bleeding", "출혈");
        else if (Entry.Status == Status_Chilled) Name = NSLOCTEXT("CombatStatus", "Chilled", "냉각");
        else if (Entry.Status == Status_Shocked) Name = NSLOCTEXT("CombatStatus", "Shocked", "감전");
        else continue;
        Parts.Add(FText::Format(NSLOCTEXT("CombatStatus", "ValueFormat", "{0} {1}"), Name, FText::AsNumber(Entry.Value)));
    }
    return FText::Join(NSLOCTEXT("CombatStatus", "Separator", " · "), Parts);
}
