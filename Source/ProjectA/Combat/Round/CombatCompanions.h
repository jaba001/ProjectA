#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

class ACombatRoundCoordinator;
class AUnitBase;
class URunStateSubsystem;
struct FRunTargetState;
struct FRunRobotLoadout;
struct FCombatRoundUnitView;
struct FCombatRoundSkill;

// Create battle-only allies after the opening checkpoint. The save holds the contract, never these actor references.
// 시작 체크포인트 이후 전투 전용 동반자를 만듭니다. 저장에는 액터 참조 대신 계약만 남깁니다.
struct FCombatCompanions
{
    bool bHasCompanions = false;
    bool bShadowPending = false;
    int32 Mercenary = INDEX_NONE;
    int32 AvengerSlot = INDEX_NONE;
    FName Nemesis;
    double NextBeat = 0.0;
    double BeatEnds = 0.0;
    bool bDrumming = false;

    struct FRobot
    {
        int32 Owner = INDEX_NONE;
        int32 Body = INDEX_NONE;
        bool bAwake = false;
        bool bEnemy = false;
    };

    TArray<FRobot> Robots;
    TMap<int32, int32> HeartShields;
    bool Protect(ACombatRoundCoordinator& Round, int32 Owner, float& Damage);
    bool Allows(const ACombatRoundCoordinator& Round, int32 Source, int32 Target) const;

    void Start(ACombatRoundCoordinator& Round);
    void Advance(ACombatRoundCoordinator& Round);
    void Finish(ACombatRoundCoordinator& Round) const;
    void Damage(const ACombatRoundCoordinator& Round, int32 Source, int32 Target, bool bPhysical, float& Power) const;
    static void Hammer(ACombatRoundCoordinator& Round, int32 Source, int32 Target);
    static float OpeningDrum(const ACombatRoundCoordinator& Round, int32 Index);
    bool JoinMonster(ACombatRoundCoordinator& Round, URunStateSubsystem* Run, const FRunTargetState& State, FGameplayTag Role, int32 SummonerSlot, FText& Error,
        const FRunRobotLoadout* Binding = nullptr, bool bEnemy = false);
    void UpdateDrum(ACombatRoundCoordinator& Round);
    void Cleanup(ACombatRoundCoordinator& Round);
    int32 Countdown(const FCombatRoundUnitView& Entry, double Time) const;
    static bool Echo(const AUnitBase* Unit, const FCombatRoundSkill& Skill);

private:
    friend struct FCombatMiddleEvents;
    void Recruit(ACombatRoundCoordinator& Round);
    void RecruitRobots(ACombatRoundCoordinator& Round, URunStateSubsystem& Run, const FRunTargetState& State, int32 Combat);
    static AUnitBase* Spawn(ACombatRoundCoordinator& Round, const AUnitBase& Leader, UClass* UnitClass);
    static void Join(ACombatRoundCoordinator& Round, int32 Owner, AUnitBase& Body, FGameplayTag CompanionTag, FCombatRoundUnitView& Member);
    static bool SpawnShadow(ACombatRoundCoordinator& Round, int32 Owner, FGameplayTag Tag);
    static void Turn(ACombatRoundCoordinator& Round, int32 Index);
    static void Swallow(ACombatRoundCoordinator& Round, int32 Index);
};
