#include "Combat/Library/CombatCollisionPolicy.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "Unit/UnitBase.h"

namespace
{
    // Every combat world query ignores all pawns. Many queries run per simulation step, so the list is rebuilt only when the frame or the world's actor count changes.
    // 모든 전투 월드 질의는 폰 전체를 무시합니다. 시뮬레이션 스텝마다 질의가 여러 번 실행되므로 프레임이나 월드의 액터 수가 바뀔 때만 목록을 다시 만듭니다.
    struct FIgnoredPawns
    {
        TWeakObjectPtr<const UWorld> World;
        uint64 Frame = 0;
        int32 ActorCount = INDEX_NONE;
        TArray<uint32> ActorIds;
    };

    const TArray<uint32>& IgnoredPawnIds(UWorld* World)
    {
        static TArray<FIgnoredPawns> Caches;
        FIgnoredPawns* Cache = Caches.FindByPredicate([World](const FIgnoredPawns& Entry) { return Entry.World.Get() == World; });
        if (!Cache)
        {
            Caches.RemoveAll([](const FIgnoredPawns& Entry) { return !Entry.World.IsValid(); });
            Cache = &Caches.AddDefaulted_GetRef();
            Cache->World = World;
        }
        // Spawning any actor or streaming a level in changes the count; a destroyed pawn only leaves a harmless stale ID until the next frame.
        // 액터 생성이나 레벨 스트리밍은 액터 수를 바꾸며, 파괴된 폰은 다음 프레임까지 무해한 이전 ID만 남깁니다.
        const int32 ActorCount = World->GetActorCount();
        if (Cache->Frame != GFrameCounter || Cache->ActorCount != ActorCount)
        {
            Cache->Frame = GFrameCounter;
            Cache->ActorCount = ActorCount;
            Cache->ActorIds.Reset();
            for (TActorIterator<APawn> It(World); It; ++It) Cache->ActorIds.Add(It->GetUniqueID());
        }
        return Cache->ActorIds;
    }
}

FCollisionResponseParams CombatCollisionPolicy::WorldResponses()
{
    FCollisionResponseParams Responses(ECR_Ignore);
    Responses.CollisionResponse.SetResponse(ECC_WorldStatic, ECR_Block);
    Responses.CollisionResponse.SetResponse(ECC_WorldDynamic, ECR_Block);
    return Responses;
}

FCollisionQueryParams CombatCollisionPolicy::WorldQuery(UWorld* World, const AActor* IgnoredActor)
{
    FCollisionQueryParams Params(SCENE_QUERY_STAT(CombatAttackWorld), false, IgnoredActor);
    Params.bFindInitialOverlaps = true;
    Params.bIgnoreTouches = true;
    if (World)
    {
        for (const uint32 ActorId : IgnoredPawnIds(World)) Params.AddIgnoredActor(ActorId);
    }
    return Params;
}

bool CombatCollisionPolicy::IsLivingEnemy(const UWorld* World, const AUnitBase* Source, ETeam SourceTeam, const AUnitBase* Target)
{
    // Source survival is deliberately excluded so released projectiles outlive their caster.
    // 이미 발사된 투사체가 시전자 사망 후에도 유지되도록 시전자 생존은 검사하지 않습니다.
    return IsValid(Target) && Target->GetWorld() == World && Target != Source && Target->IsUnitAlive() && Target->GetTeam() != SourceTeam;
}

UCapsuleComponent* CombatCollisionPolicy::TargetCapsule(const UWorld* World, const AUnitBase* Source, ETeam SourceTeam, AUnitBase* Target)
{
    if (!IsLivingEnemy(World, Source, SourceTeam, Target) || !Target->GetActorEnableCollision()) return nullptr;
    UCapsuleComponent* Capsule = Target->GetCapsuleComponent();
    return IsValid(Capsule) && Capsule->IsQueryCollisionEnabled() ? Capsule : nullptr;
}

bool CombatCollisionPolicy::IsEarlierContact(float Time, int32 UnitId, float OtherTime, int32 OtherUnitId)
{
    return Time < OtherTime || (Time == OtherTime && UnitId < OtherUnitId);
}

bool CombatCollisionPolicy::IsBlockedByWorld(bool bHitWorld, float WorldTime, float UnitTime)
{
    return bHitWorld && WorldTime <= UnitTime;
}
