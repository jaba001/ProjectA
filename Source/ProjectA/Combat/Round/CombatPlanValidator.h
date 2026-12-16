#pragma once

#include "CoreMinimal.h"
#include "Combat/Round/CombatRoundTypes.h"

struct FCombatCheckpointData;
struct FRunWeaponSkillRulesState;

// Actor-free planning inputs are shared by live commands and serialized checkpoints.
// 액터 없는 계획 입력을 실시간 명령과 직렬화된 체크포인트에서 공유합니다.
namespace CombatPlanValidation
{
    struct PROJECTA_API FUnit
    {
        int32 UnitId = INDEX_NONE;
        bool bAlive = false;
        bool bEnemy = false;
        int32 MP = 0;
        int32 Ammo = 0;
        FIntPoint HomeCoord = FIntPoint::ZeroValue;
        TArray<FName> SkillIds;
        FCombatRoundCommand Command;
    };

    struct PROJECTA_API FState
    {
        TArray<FUnit> Units;
        TArray<FCombatRoundSkill> Skills;
        // INDEX_NONE denotes an empty tile; unknown external occupants use a distinct blocked value.
        // INDEX_NONE은 빈칸이며 전투 외부 점유자는 별도 차단 값으로 표시합니다.
        TMap<FIntPoint, int32> Tiles;
    };

    PROJECTA_API const FCombatRoundSkill* FindSkill(const FState& State, FName SkillId);
    // Formation protection uses committed home tiles, wherever the units currently stand.
    // 유닛이 실제로 서 있는 위치와 관계없이 확정된 자기 칸을 기준으로 진형 보호를 판정합니다.
    PROJECTA_API bool IsProtectedByFront(const FState& State, bool bEnemy, FIntPoint Coord);
    PROJECTA_API bool IsTargetProtectedByFront(const FState& State, bool bSourceEnemy, const FCombatRoundSkill& Skill, int32 TargetUnitId);
    PROJECTA_API bool IsReservedByOther(const FState& State, int32 UnitId, FIntPoint Coord);
    PROJECTA_API bool ValidateCommand(const FState& State, const FCombatRoundCommand& Command, FText& OutError);
    PROJECTA_API bool ValidateDestinations(const FState& State, FText& OutError);
    PROJECTA_API bool ValidateCheckpointPlans(const FCombatCheckpointData& Checkpoint, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules = nullptr);
}
