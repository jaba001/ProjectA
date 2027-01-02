#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "RenderCommandFence.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "CombatPortraitSubsystem.generated.h"

class ACombatRoundCoordinator;
class AUnitBase;
class UImage;
class UTextureRenderTarget2D;
struct FCombatReportUnit;
struct FCombatReport;
struct FSnapshotPortraitSession;

// Local presentation only: photographs the characters of the current combat once so the live meter and the result analysis show the same faces.
// 로컬 표시 전용이며 현재 전투의 캐릭터를 한 번만 촬영하여 실시간 미터와 결과 분석표가 같은 얼굴을 보여 줍니다.
UCLASS()
class PROJECTA_API UCombatPortraitSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    virtual void Deinitialize() override;

    // Photographs the combat's characters the first time every unit and its report entry are present; later calls for the same combat do nothing.
    // 모든 유닛과 기록 항목이 준비된 첫 호출에서 전투 캐릭터를 촬영하며 같은 전투의 이후 호출은 아무 일도 하지 않습니다.
    void Prepare(const ACombatRoundCoordinator& Coordinator);
    void PrepareResult(const FCombatReport& Report);

    // Shows the unit's face: a baked monster portrait, the combat photo, or a generic icon when neither exists.
    // 유닛의 얼굴을 표시하며 구운 몬스터 초상화, 전투 촬영본, 둘 다 없으면 일반 아이콘 순서로 씁니다.
    void Apply(UImage* Image, const FCombatReportUnit& Unit, int32 UnitIndex, float Size) const;

    // Changes whenever a new set of photos is taken, so widgets know to apply portraits again.
    // 새로 촬영할 때마다 바뀌어 위젯이 초상화를 다시 적용할 시점을 알려 줍니다.
    int32 GetRevision() const { return Revision; }

private:
    void ResetSession(FGuid Id, const TArray<FCombatReportUnit>& Units);
    void CaptureNext();
    void BeginDetails();
    void Finish();

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextureRenderTarget2D>> Photos;

    TArray<FString> PhotoNames;
    TArray<TWeakObjectPtr<AUnitBase>> Models;
    int32 NextPhoto = 0;
    int32 NextDetail = 0;
    TSharedPtr<FSnapshotPortraitSession> Session;
    FRenderCommandFence PhotoFence;
    FTimerHandle FinishTimer;
    FGuid CombatId;
    int32 Revision = 0;
};
