#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "CombatStatusSettings.generated.h"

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

    // Durations count status boundaries: auto-battle status pulses (StatusPulseSeconds each) or DebugCombat planning rounds.
    // 지속시간은 상태 경계 수로, 자동 전투 상태 펄스(각 StatusPulseSeconds) 또는 DebugCombat 계획 라운드를 셉니다.
    UPROPERTY(Config, EditAnywhere, Category = "Duration", meta = (ClampMin = "1", ClampMax = "20"))
    int32 ChillRounds = 2;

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

    // Used when a skill has no SKILL_COOLDOWNS row.
    // SKILL_COOLDOWNS에 행이 없는 스킬에 사용합니다.
    UPROPERTY(Config, EditAnywhere, Category = "Auto Battle", meta = (ClampMin = "0.1", ClampMax = "60.0"))
    float DefaultSkillCooldownSeconds = 1.f;

    // Skill haste per point of combat speed (agility minus chill). Charge and cast times multiply by 100 / (100 + haste).
    // 전투 속도(민첩 − 냉각) 1당 스킬 가속이며 충전·시전 시간에 100 / (100 + 가속)을 곱합니다.
    UPROPERTY(Config, EditAnywhere, Category = "Auto Battle", meta = (ClampMin = "0.0", ClampMax = "100.0"))
    float SkillHastePerAgility = 1.f;

    // Burn and poison deal damage and decay on the same combat clock.
    // 화상과 중독은 전투 시작을 기준으로 함께 피해를 주고 감소합니다.
    UPROPERTY(Config, EditAnywhere, Category = "Auto Battle", meta = (ClampMin = "0.5", ClampMax = "60.0"))
    float StatusDamageIntervalSeconds = 1.f;

    // Duration changes and chill speed follow the status pulse.
    // 지속시간 갱신과 냉각 속도 반영은 상태 펄스를 따릅니다.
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
    float GetSkillHastePerAgility() const { return FMath::IsFinite(SkillHastePerAgility) ? FMath::Clamp(SkillHastePerAgility, 0.f, 100.f) : 0.f; }
};
