#pragma once

#include "CoreMinimal.h"
#include "Combat/Round/CombatRoundTypes.h"

struct FCombatCheckpointData;
struct FRunEquipmentVisual;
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
        float CurrentHP = 0.f;
        float MaximumHP = 0.f;
        FIntPoint HomeCoord = FIntPoint::ZeroValue;
        FVector Location = FVector::ZeroVector;
        TArray<FName> SkillIds;
        FCombatRoundCommand Command;
    };

    struct PROJECTA_API FState
    {
        TArray<FUnit> Units;
        TArray<FCombatRoundSkill> Skills;
        // A single synchronous AI choice can borrow the coordinator's unchanged skill catalog.
        // 한 번의 동기 AI 판단에서는 조정자의 변경 없는 스킬 목록을 직접 참조합니다.
        const TArray<FCombatRoundSkill>* LiveSkills = nullptr;
        // INDEX_NONE denotes an empty tile; unknown external occupants use a distinct blocked value.
        // INDEX_NONE은 빈칸이며 전투 외부 점유자는 별도 차단 값으로 표시합니다.
        TMap<FIntPoint, int32> Tiles;
        TMap<FIntPoint, FVector> TileCenters;
        // Auto battle uses world positions. Manual plans and saved formations retain their tile checks.
        // 자동 전투는 월드 위치를 쓰고 수동 계획과 저장된 배치는 칸 검증을 유지합니다.
        bool bFreeMovement = false;
    };

    PROJECTA_API const FCombatRoundSkill* FindSkill(const FState& State, FName SkillId, int32 UnitId = INDEX_NONE);
    // A guard must stand between the attacker and the target in the current horizontal plane.
    // 보호자는 현재 수평 위치 기준으로 공격자와 대상 사이에 있어야 합니다.
    PROJECTA_API bool IsProtectedByFront(const FState& State, const FUnit& Source, const FUnit& Target);
    PROJECTA_API bool IsTargetProtectedByFront(const FState& State, int32 SourceUnitId, const FCombatRoundSkill& Skill, int32 TargetUnitId);
    PROJECTA_API bool IsReservedByOther(const FState& State, int32 UnitId, FIntPoint Coord);
    PROJECTA_API bool ValidateCommand(const FState& State, const FCombatRoundCommand& Command, FText& OutError);
    PROJECTA_API bool ValidateDestinations(const FState& State, FText& OutError);
    PROJECTA_API bool ValidateCheckpointPlans(const FCombatCheckpointData& Checkpoint, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules = nullptr,
        const TMap<int32, TArray<FRunEquipmentVisual>>* ActiveEquipment = nullptr);
}
