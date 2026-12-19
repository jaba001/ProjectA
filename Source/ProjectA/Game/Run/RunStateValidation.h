#pragma once

class URunSaveGame;
struct FRunPartyMember;
struct FProfessionDefinition;

namespace RunStateValidation
{
    // A checkpoint accepts both the grown base HP and the equipped cap. Trying on a penalty must not cost permanent health.
    // 저장은 성장 후 기본 체력과 장착 상한을 모두 허용합니다. 체력 감소 장비를 입어 보는 것만으로 체력을 잃지 않습니다.
    float GetCheckpointHealthLimit(const URunSaveGame& Save, const FRunPartyMember& Member, FProfessionDefinition Base);
}
