#include "Unit/EnemyUnit.h"

AEnemyUnit::AEnemyUnit()
{
    InitMaxHP = 150.0f;
    // Training enemies use speed 5; snapshot configuration replaces it after spawning.
    // 테스트 적은 기본 속도 5를 사용하며 스냅샷 설정은 생성 후 저장된 값으로 교체합니다.
    AttributeSet->InitSpeed(5.0f);
}
