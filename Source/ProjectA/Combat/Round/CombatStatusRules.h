#pragma once

#include "CoreMinimal.h"
#include "Combat/Round/CombatStatusTypes.h"
#include "Combat/Round/CombatStatusSettings.h"

class AUnitBase;

// Pure status bookkeeping shared by the round coordinator, checkpoints and tests.
// 라운드 조정자·체크포인트·테스트가 함께 쓰는 순수 상태 계산입니다.
namespace CombatStatusRules
{
    inline constexpr double ShockRadiusCm = 100.0;
    PROJECTA_API bool IsWithinShockRadius(const FVector& ImpactCenter, const FVector& AllyCenter);

    // Tunable values copied from project settings so tests can supply their own.
    // 테스트가 직접 지정할 수 있도록 프로젝트 설정에서 복사한 조정값입니다.
    struct PROJECTA_API FTuning
    {
        ECombatBurnDecay BurnDecay = ECombatBurnDecay::HalfFloorMinusOne;
        int32 BleedingRounds = 2;
        int32 ChillRounds = 2;
        float ChillSeconds = 1.f;
        int32 ShockRounds = 2;
        float ChillSpeedPerPoint = 1.f;
        float MinimumChilledSpeed = 1.f;

        static FTuning FromSettings();
    };

    // Who applied a status, kept for the combat report only. A status stacked by several units keeps each unit's part and its damage is credited in that ratio.
    // 상태를 건 유닛이며 전투 기록에만 씁니다. 여러 유닛이 중첩한 상태는 유닛별 몫을 유지하고 그 피해를 몫의 비율로 귀속합니다.
    inline constexpr int32 UnknownApplier = INDEX_NONE;
    // Argument only: add to the status without changing the ratio between its appliers.
    // 인자 전용: 건 유닛 사이의 비율을 바꾸지 않고 상태 수치만 더합니다.
    inline constexpr int32 KeepApplier = -3;
    using FShares = TArray<FCombatStatusShare, TInlineAllocator<4>>;

    // Damage produced by one round-end tick for a single unit, in application order.
    // 한 유닛의 라운드 종료 처리에서 적용 순서대로 발생한 피해입니다.
    struct PROJECTA_API FRoundEndDamage
    {
        FGameplayTag Status;
        int32 Amount = 0;

        // The appliers' parts as they were when this damage was dealt, before the status decayed or ended.
        // 이 피해를 줄 때의 유닛별 몫이며 상태가 줄거나 끝나기 전의 값입니다.
        FShares Shares;
    };

    // Preserve small bleeds and taper the excess once a stack reaches double digits.
    // 작은 출혈은 유지하고 두 자릿수 중첩부터 초과분의 피해를 완화합니다.
    inline int32 BleedDamage(int32 Value) { return Value <= 10 ? Value : 10 + (Value - 9) / 2; }
    inline int32 BleedSpent(int32 Value) { return Value >= 10 ? 2 : 1; }

    PROJECTA_API TConstArrayView<FGameplayTag> SupportedStatuses();
    PROJECTA_API bool IsSupportedStatus(const FGameplayTag& Status);

    // Statuses whose amount equipment can supply and a skill can scale. Chill is tied to Agility and stun has no amount, so both stay fixed skill effects.
    // 장비가 수치를 주고 스킬이 배율을 곱할 수 있는 상태입니다. 냉각은 민첩에 묶이고 스턴은 수치가 없어 스킬 고정 효과로 둡니다.
    PROJECTA_API TConstArrayView<FGameplayTag> EquipmentStatuses();
    PROJECTA_API bool IsValidEntry(const FCombatStatusEntry& Entry);
    PROJECTA_API int32 CountAilments(const TArray<FCombatStatusEntry>& Entries);
    PROJECTA_API bool CanShatter(const TArray<FCombatStatusEntry>& Entries);
    PROJECTA_API bool ConsumeShatter(TArray<FCombatStatusEntry>& Entries);
    PROJECTA_API bool RestoreShatterMark(TArray<FCombatStatusEntry>& Entries);
    PROJECTA_API int32 GetValue(const TArray<FCombatStatusEntry>& Entries, const FGameplayTag& Status);
    PROJECTA_API bool Has(const TArray<FCombatStatusEntry>& Entries, const FGameplayTag& Status);
    PROJECTA_API void Remove(TArray<FCombatStatusEntry>& Entries, const FGameplayTag& Status);

    PROJECTA_API FShares GetShares(const TArray<FCombatStatusEntry>& Entries, const FGameplayTag& Status);

    // ApplierId is the round unit id adding the status. What is left of the status keeps the ratio between its earlier appliers, and the added value joins the new applier's part.
    // ApplierId는 상태를 더하는 유닛의 라운드 유닛 ID입니다. 남아 있던 수치는 앞서 건 유닛 사이의 비율을 유지하고 더한 수치는 새로 건 유닛의 몫이 됩니다.
    PROJECTA_API void AddValueStatus(TArray<FCombatStatusEntry>& Entries, const FGameplayTag& Status, int32 Value, const FTuning& Tuning, int32 ApplierId = KeepApplier);

    // Add a value back to a status for the appliers it had; a status that has just ended gets those appliers again.
    // 상태에 수치를 되돌려 더하며 건 유닛은 그대로 둡니다. 방금 끝난 상태라면 그때의 건 유닛들을 되살립니다.
    PROJECTA_API void KeepValueStatus(TArray<FCombatStatusEntry>& Entries, const FGameplayTag& Status, int32 Value, const FTuning& Tuning, TConstArrayView<FCombatStatusShare> Shares);

    PROJECTA_API int32 NextBurn(int32 Burn, ECombatBurnDecay Decay);

    // Burn then poison: damage the current value first, then decay; zero values never damage.
    // 화상 다음 중독 순서로 현재 수치만큼 먼저 피해를 주고 감소시키며 0은 피해가 없습니다.
    using FRoundEndDamageList = TArray<FRoundEndDamage, TInlineAllocator<2>>;
    PROJECTA_API FRoundEndDamageList TickRoundEnd(TArray<FCombatStatusEntry>& Entries, const FTuning& Tuning);

    // Expire finished durations and activate next-round reservations at a status boundary (auto-battle status pulse or DebugCombat planning boundary).
    // 상태 경계(자동 전투 상태 펄스 또는 DebugCombat 계획 경계)에서 끝난 지속시간을 만료하고 다음 라운드 예약을 활성화합니다.
    // Chill timed in seconds is skipped here because AdvanceChill expires it.
    // 초 단위로 재는 냉각은 AdvanceChill이 만료하므로 여기서 건너뜁니다.
    PROJECTA_API void AdvancePlanningBoundary(TArray<FCombatStatusEntry>& Entries, bool bTimedChill = false);

    // One chill application waiting to expire, kept in application order.
    // 만료를 기다리는 냉각 한 번분이며 건 순서대로 보관합니다.
    struct PROJECTA_API FChillStack
    {
        double ExpireTime = 0.0;
        int32 Value = 0;
        int32 DessertSource = INDEX_NONE;
    };

    // Record chill added since the last call, drop the oldest stacks for chill consumed elsewhere, then expire finished stacks. Returns true if chill changed.
    // 지난 호출 이후 더해진 냉각을 기록하고 다른 곳에서 소모한 만큼 오래된 것부터 뺀 뒤 시간이 지난 냉각을 풉니다. 냉각이 바뀌면 true를 돌려줍니다.
    PROJECTA_API bool AdvanceChill(TArray<FCombatStatusEntry>& Entries, TArray<FChillStack>& Stacks, double Now, double Seconds);

    PROJECTA_API float ChilledSpeed(float BaseSpeed, const TArray<FCombatStatusEntry>& Entries, const FTuning& Tuning);

    // Mirror statuses as loose tags so existing GameplayTagQuery conditions can read them.
    // 기존 GameplayTagQuery 조건이 읽을 수 있도록 상태를 Loose 태그로 반영합니다.
    PROJECTA_API void SyncOwnedTags(AUnitBase* Unit, const TArray<FCombatStatusEntry>& Entries);

    PROJECTA_API FText Summary(const TArray<FCombatStatusEntry>& Entries);
}
