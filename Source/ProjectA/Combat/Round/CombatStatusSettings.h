#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "CombatStatusSettings.generated.h"

class UAnimSequence;
class UNiagaraSystem;

UENUM(BlueprintType)
enum class ECombatBurnDecay : uint8
{
    // NextBurn = floor(B / 2)
    HalfFloor,
    // NextBurn = max(0, floor(B / 2) - 1)
    HalfFloorMinusOne
};

// Tunable status numbers live in project config so balance changes never require code edits.
// 조정 가능한 상태 수치는 프로젝트 설정에 두어 밸런스 변경에 코드 수정이 필요하지 않게 합니다.
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "ProjectA Status Effects"))
class PROJECTA_API UProjectAStatusEffectSettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    virtual FName GetCategoryName() const override { return TEXT("Game"); }

    UPROPERTY(Config, EditAnywhere, Category = "Burn")
    ECombatBurnDecay BurnDecay = ECombatBurnDecay::HalfFloorMinusOne;

    // Durations count status boundaries: auto-battle status pulses (StatusPulseSeconds each) or DebugCombat planning rounds.
    // 지속시간은 상태 경계 수로, 자동 전투 상태 펄스(각 StatusPulseSeconds) 또는 DebugCombat 계획 라운드를 셉니다.
    UPROPERTY(Config, EditAnywhere, Category = "Duration", meta = (ClampMin = "1", ClampMax = "20"))
    int32 BleedingRounds = 2;

    // DebugCombat planning has no running clock, so chill counts planning rounds there; auto battle uses ChillSeconds.
    // DebugCombat 계획에는 흐르는 시간이 없어 냉각을 계획 라운드로 세며 자동 전투는 ChillSeconds를 씁니다.
    UPROPERTY(Config, EditAnywhere, Category = "Duration", meta = (ClampMin = "1", ClampMax = "20"))
    int32 ChillRounds = 2;

    // In auto battle each chill application slows at once and expires on its own after this many seconds.
    // 자동 전투의 냉각은 걸리는 즉시 속도를 낮추고 건 냉각마다 이 시간이 지나면 따로 풀립니다.
    UPROPERTY(Config, EditAnywhere, Category = "Duration", meta = (ClampMin = "0.1", ClampMax = "60.0"))
    float ChillSeconds = 1.f;

    // Durations count status boundaries: auto-battle status pulses (StatusPulseSeconds each) or DebugCombat planning rounds.
    // 지속시간은 상태 경계 수로, 자동 전투 상태 펄스(각 StatusPulseSeconds) 또는 DebugCombat 계획 라운드를 셉니다.
    UPROPERTY(Config, EditAnywhere, Category = "Duration", meta = (ClampMin = "1", ClampMax = "20"))
    int32 ShockRounds = 2;

    // Combat speed removed per chill point; lower speed slows melee movement and, in DebugCombat planning, delays the action start.
    // 냉각 1당 감소하는 전투 속도이며 낮아진 속도는 근접 이동을 늦추고 DebugCombat 계획에서는 행동 시작을 늦춥니다.
    UPROPERTY(Config, EditAnywhere, Category = "Chill", meta = (ClampMin = "0.0", ClampMax = "100.0"))
    float ChillSpeedPerPoint = 1.f;

    UPROPERTY(Config, EditAnywhere, Category = "Chill", meta = (ClampMin = "0.1", ClampMax = "100.0"))
    float MinimumChilledSpeed = 1.f;
};

// Cooldown auto battle tuning; per-skill cooldowns live in DataCatalogs/SKILL_COOLDOWNS.csv.
// 쿨타임 자동 전투 조정값이며 스킬별 쿨타임은 DataCatalogs/SKILL_COOLDOWNS.csv에 둡니다.
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "ProjectA Auto Battle"))
class PROJECTA_API UProjectAAutoBattleSettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    virtual FName GetCategoryName() const override { return TEXT("Game"); }

    // Off restores human round planning; DebugCombat always keeps round planning for its editing tools.
    // 끄면 인간 라운드 계획으로 돌아가며 DebugCombat은 편집 도구를 위해 항상 라운드 계획을 유지합니다.
    UPROPERTY(Config, EditAnywhere, Category = "Auto Battle")
    bool bEnableAutoBattle = true;

    // Play both roll variants over their passive's movement time without modifying the sequence.
    // 두 구르기 모두 원본 애니메이션을 바꾸지 않고 패시브 이동 시간에 맞춰 재생합니다.
    UPROPERTY(Config, EditAnywhere, Category = "Equipment Movement")
    TSoftObjectPtr<UAnimSequence> RollAnimation;

    UPROPERTY(Config, EditAnywhere, Category = "Equipment Movement", meta = (ClampMin = "0.0", Units = "s"))
    float RollBlendSeconds = 0.04f;

    UPROPERTY(Config, EditAnywhere, Category = "Equipment Movement")
    TSoftObjectPtr<UNiagaraSystem> BlinkEffect;

    // Apply the same transform at ground level at both ends of a blink.
    // 점멸 출발점과 도착점의 발밑에 같은 상대 변환을 적용합니다.
    UPROPERTY(Config, EditAnywhere, Category = "Equipment Movement")
    FTransform BlinkTransform = FTransform::Identity;

    // Used when a skill has no SKILL_COOLDOWNS row.
    // SKILL_COOLDOWNS에 행이 없는 스킬에 사용합니다.
    UPROPERTY(Config, EditAnywhere, Category = "Auto Battle", meta = (ClampMin = "0.1", ClampMax = "60.0"))
    float DefaultSkillCooldownSeconds = 1.f;

    // Skill charge gained every charge tick per point of combat speed (agility minus chill).
    // 전투 속도(민첩 − 냉각) 1당 충전 틱마다 얻는 스킬 충전량입니다.
    UPROPERTY(Config, EditAnywhere, Category = "Auto Battle", meta = (ClampMin = "0.0", ClampMax = "100.0"))
    float ChargePerAgility = 1.f;

    // MP starts at zero and every unit with an MP pool regains this much plus a share of its maximum MP each second.
    // MP는 0에서 시작하며 최대 MP가 있는 유닛은 매초 이 값과 최대 MP의 일정 비율을 더해 회복합니다.
    UPROPERTY(Config, EditAnywhere, Category = "Mana", meta = (ClampMin = "0.0", ClampMax = "100.0"))
    float ManaPerSecond = 0.6f;

    UPROPERTY(Config, EditAnywhere, Category = "Mana", meta = (ClampMin = "0.0", ClampMax = "100.0"))
    float ManaMaxPercentPerSecond = 1.f;

    // Burn and poison deal damage and decay on the same combat clock.
    // 화상과 중독은 전투 시작을 기준으로 함께 피해를 주고 감소합니다.
    UPROPERTY(Config, EditAnywhere, Category = "Auto Battle", meta = (ClampMin = "0.5", ClampMax = "60.0"))
    float StatusDamageIntervalSeconds = 1.f;

    // Bleeding and shock durations follow the status pulse; chill keeps its own seconds.
    // 출혈과 감전의 지속시간은 상태 펄스를 따르며 냉각은 별도의 초를 씁니다.
    UPROPERTY(Config, EditAnywhere, Category = "Auto Battle", meta = (ClampMin = "0.5", ClampMax = "60.0"))
    float StatusPulseSeconds = 3.f;

    // The first exhaustion hit and its first increase use whole seconds of active combat.
    // 탈진 첫 피해와 첫 증가 시점은 실제 전투 시작부터 초 단위로 셉니다.
    UPROPERTY(Config, EditAnywhere, Category = "Sudden Death", meta = (ClampMin = "1"))
    int32 ExhaustionStartSecond = 15;

    UPROPERTY(Config, EditAnywhere, Category = "Sudden Death", meta = (ClampMin = "1"))
    int32 ExhaustionRampSecond = 30;

    // Stun stops new actions for this long after the hit.
    // 스턴은 피격 후 이 시간 동안 새 행동을 막습니다.
    UPROPERTY(Config, EditAnywhere, Category = "Auto Battle", meta = (ClampMin = "0.0", ClampMax = "10.0"))
    float StunSeconds = 1.f;

    // Top-view battlefield overview held before the first action; the third-person view blends in at its end.
    // 첫 행동 전에 유지하는 탑뷰 전장 소개 시간이며 끝날 때 3인칭 시점으로 블렌드합니다.
    UPROPERTY(Config, EditAnywhere, Category = "Auto Battle", meta = (ClampMin = "0.0", ClampMax = "10.0"))
    float IntroSeconds = 2.5f;

    // Clamped seconds that combat and the encyclopedia both read, so the shown values match the battle.
    // 전투와 사전이 함께 읽는 보정된 초 값이므로 표시되는 수치가 실제 전투와 같습니다.
    float GetStatusDamageIntervalSeconds() const { return FMath::Clamp(StatusDamageIntervalSeconds, 0.5f, 60.f); }
    float GetStatusPulseSeconds() const { return FMath::Clamp(StatusPulseSeconds, 0.5f, 60.f); }
    float GetStunSeconds() const { return FMath::Clamp(StunSeconds, 0.f, 10.f); }
    float GetChargePerAgility() const { return FMath::IsFinite(ChargePerAgility) ? FMath::Clamp(ChargePerAgility, 0.f, 100.f) : 0.f; }
    float GetBaseManaPerSecond() const { return FMath::IsFinite(ManaPerSecond) ? FMath::Clamp(ManaPerSecond, 0.f, 100.f) : 0.f; }
    float GetManaMaxPercentPerSecond() const { return FMath::IsFinite(ManaMaxPercentPerSecond) ? FMath::Clamp(ManaMaxPercentPerSecond, 0.f, 100.f) : 0.f; }
    float GetManaPerSecond(int32 MaxMP) const { return MaxMP > 0 ? GetBaseManaPerSecond() + MaxMP * GetManaMaxPercentPerSecond() / 100.f : 0.f; }
};
