#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "CombatStatusTypes.generated.h"

// A skill applies harmful statuses through authored tags; the tag selects the rule, the value its strength.
// 스킬은 제작된 태그로 해로운 상태를 부여하며 태그가 규칙을, 수치가 세기를 결정합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatStatusApplication
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Status", meta = (Categories = "Status"))
    FGameplayTag Status;

    // Burn, poison, bleeding, chill and shock use the value; stun ignores it.
    // 화상·중독·출혈·냉각·감전은 수치를 사용하며 스턴은 무시합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Status", meta = (ClampMin = "1", ClampMax = "9999"))
    int32 Value = 1;
};

// A skill scales the status amount its wearer's equipment supplies; the scale is relative to the skill's own power scale.
// 스킬은 착용 장비가 주는 상태 수치에 배율을 곱하며, 이 배율은 스킬 위력 배율에 대한 비율입니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatStatusScale
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Status", meta = (Categories = "Status"))
    FGameplayTag Status;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Status", meta = (ClampMin = "0.0", ClampMax = "100.0"))
    float Scale = 1.f;
};

// One unit's part of a status that one or more units applied. Only the combat report reads it.
// 하나 이상의 유닛이 건 상태에서 한 유닛의 몫이며 전투 기록만 읽습니다.
USTRUCT()
struct PROJECTA_API FCombatStatusShare
{
    GENERATED_BODY()

    // Round unit id of the applier; INDEX_NONE is a part nobody is credited with.
    // 상태를 건 유닛의 라운드 유닛 ID이며 INDEX_NONE은 누구에게도 귀속하지 않는 몫입니다.
    UPROPERTY(SaveGame)
    int32 UnitId = INDEX_NONE;

    // Relative size of this part; only the ratio between the parts of one status matters.
    // 이 몫의 상대 크기이며 한 상태의 몫 사이 비율만 의미가 있습니다.
    UPROPERTY(SaveGame)
    float Weight = 0.f;
};

// Serializable per-unit status state shared by replication and the ready-boundary checkpoint.
// 복제와 준비 경계 체크포인트가 함께 사용하는 직렬화 가능한 유닛별 상태입니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FCombatStatusEntry
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame, Category = "Status")
    FGameplayTag Status;

    // Strength of burn, poison, bleeding, chill and shock.
    // 화상·중독·출혈·냉각·감전의 세기입니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame, Category = "Status")
    int32 Value = 0;

    // Duration statuses count upcoming status boundaries (auto-battle status pulses, or planning rounds in DebugCombat); zero means active until the next boundary only. Auto-battle chill ignores this and expires by time.
    // 지속형 상태는 남은 상태 경계(자동 전투 상태 펄스, DebugCombat에서는 계획 라운드) 수를 세며 0은 다음 경계까지만 유효함을 뜻합니다. 자동 전투의 냉각은 이 값 대신 시간으로 풀립니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame, Category = "Status")
    int32 RemainingRounds = 0;

    // Leftover chill cannot grant another mark until fresh chill is applied.
    // 파쇄 후 남은 냉각은 새 냉각이 걸리기 전까지 표식을 다시 만들지 않습니다.
    UPROPERTY(SaveGame)
    bool bShatterSpent = false;

    // The units that applied this status and their ratio; empty credits nobody. The server's combat report alone reads it, so a resumed combat saves it and clients never receive it.
    // 이 상태를 건 유닛들과 그 비율이며 비어 있으면 누구에게도 귀속하지 않습니다. 서버의 전투 기록만 읽으므로 이어하기용으로 저장하고 클라이언트에는 보내지 않습니다.
    UPROPERTY(SaveGame, NotReplicated)
    TArray<FCombatStatusShare> Shares;
};
