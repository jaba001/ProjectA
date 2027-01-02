#pragma once

class URunSaveGame;
struct FRunPartyMember;
struct FProfessionDefinition;

namespace RunStateValidation
{
    // A checkpoint accepts both the grown base HP and the equipped cap. Trying on a penalty must not cost permanent health.
    // 저장은 성장 후 기본 체력과 장착 상한을 모두 허용합니다. 체력 감소 장비를 입어 보는 것만으로 체력을 잃지 않습니다.
    float GetCheckpointHealthLimit(const URunSaveGame& Save, const FRunPartyMember& Member, FProfessionDefinition Base);

    // The Run is decided at the wipe that ends it or at the result of its last battle, so that result screen already shows the applied rating.
    // Run은 끝내는 전멸이나 마지막 전투 결과에서 결정되므로 그 결과창이 이미 반영한 평점을 보여 줍니다.
    bool IsRunDecided(const URunSaveGame& Save);

    // An empty settlement is valid; a pending one must belong to this decided single-player Run.
    // 빈 정산은 유효하며, 대기 중인 정산은 결과가 정해진 이 싱글플레이 Run의 것이어야 합니다.
    bool IsPendingRatingValid(const URunSaveGame& Save);
}
