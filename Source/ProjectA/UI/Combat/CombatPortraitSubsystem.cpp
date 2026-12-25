#include "UI/Combat/CombatPortraitSubsystem.h"

#include "Combat/Round/CombatReport.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Components/Image.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ProjectA.h"
#include "TimerManager.h"
#include "UI/Gameplay/SnapshotPortraitSession.h"
#include "UI/Theme/DemonicUITheme.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/UnitBase.h"

namespace
{
    constexpr int32 PhotoSize = 128;

    void SetPortrait(UImage& Image, UObject* Resource, float Size)
    {
        FSlateBrush Brush;
        Brush.SetResourceObject(Resource);
        Brush.SetImageSize(FVector2D(Size));
        Image.SetBrush(Brush);
        Image.SetVisibility(ESlateVisibility::HitTestInvisible);
    }
}

void UCombatPortraitSubsystem::Deinitialize()
{
    if (UGameInstance* Game = GetGameInstance()) Game->GetTimerManager().ClearTimer(FinishTimer);
    Session.Reset();
    Photos.Reset();
    Super::Deinitialize();
}

void UCombatPortraitSubsystem::Prepare(const ACombatRoundCoordinator& Coordinator)
{
    const FCombatRoundView& View = Coordinator.GetView();
    const TArray<FCombatReportUnit>& Units = Coordinator.GetLiveUnits();
    if (!View.CombatId.IsValid() || View.CombatId == CombatId
        || View.Units.IsEmpty() || Units.Num() != View.Units.Num()) return;
    for (const FCombatRoundUnitView& Unit : View.Units)
    {
        if (!IsValid(Unit.Unit)) return;
    }
    const double Started = FPlatformTime::Seconds();
    CombatId = View.CombatId;
    ++Revision;
    GetGameInstance()->GetTimerManager().ClearTimer(FinishTimer);
    Session.Reset();
    Photos.Reset();
    Photos.SetNum(Units.Num());
    PhotoNames.Reset();
    for (const FCombatReportUnit& Unit : Units) PhotoNames.Add(Unit.Name);
    int32 Taken = 0;
    for (int32 Index = 0; Index < Units.Num(); ++Index)
    {
        // Monsters use their baked portraits; only characters with a customised appearance are photographed.
        // 몬스터는 구운 초상화를 쓰고 외형을 꾸민 캐릭터만 촬영합니다.
        const AUnitBase* Unit = View.Units[Index].Unit;
        if (!Units[Index].MonsterId.IsNone() || !Unit->CharacterAppearance
            || !Unit->CharacterAppearance->AppearanceCatalog || !Unit->CharacterEquipment) continue;
        if (!Session) Session = FSnapshotPortraitSession::Create(Units.Num());
        if (!Session) return;
        AUnitBase* Model = Session->Pose(Unit->GetClass(), Unit->CharacterAppearance->Selection, Unit->CharacterEquipment->HasEquipmentLoadout(), Unit->CharacterEquipment->GetEquipment(), Unit->GetTownEffects());
        if (!Model) continue;
        Photos[Index] = Session->AddModel(Index, *Model, FIntPoint(PhotoSize, PhotoSize));
        ++Taken;
    }
    if (!Session) return;
    Session->BeginStreaming();
    GetGameInstance()->GetTimerManager().SetTimer(FinishTimer, this, &UCombatPortraitSubsystem::Finish, 0.55f, false);
    UE_LOG(LogProjectA, Log, TEXT("전투 초상화 %d장 촬영 %.1fms"), Taken, (FPlatformTime::Seconds() - Started) * 1000.0);
}

void UCombatPortraitSubsystem::Finish()
{
    if (!Session) return;
    if (Session->IsStreaming())
    {
        GetGameInstance()->GetTimerManager().SetTimer(FinishTimer, this, &UCombatPortraitSubsystem::Finish, 0.12f, false);
        return;
    }
    // Photograph once more with the streamed detail, then release the studio and its models.
    // 불러온 질감으로 한 번 더 촬영한 뒤 촬영 무대와 모델을 해제합니다.
    for (int32 Index = 0; Index < Photos.Num(); ++Index)
    {
        if (Photos[Index]) Session->Photograph(Index, Photos[Index]);
    }
    Session.Reset();
}

void UCombatPortraitSubsystem::Apply(UImage* Image, const FCombatReportUnit& Unit, int32 UnitIndex, float Size) const
{
    if (!Image) return;
    Image->SetColorAndOpacity(FLinearColor::White);
    if (!Unit.MonsterId.IsNone() && UDemonicUITheme::Get().SetMonsterPortrait(Image, Unit.MonsterId, Size)) return;
    // A photo is used only for the unit it was taken of, so a result reopened after a restart falls back to the icon.
    // 촬영한 유닛에게만 사진을 쓰므로 재시작 후 다시 연 결과 화면은 아이콘으로 대체합니다.
    if (Photos.IsValidIndex(UnitIndex) && Photos[UnitIndex] && PhotoNames.IsValidIndex(UnitIndex) && PhotoNames[UnitIndex] == Unit.Name)
    {
        SetPortrait(*Image, Photos[UnitIndex], Size);
        return;
    }
    const TCHAR* Fallback = Unit.bEnemy ? TEXT("/Game/DemonicUI/Story_icons/demon.demon") : TEXT("/Game/DemonicUI/Story_icons/Hero.Hero");
    SetPortrait(*Image, TSoftObjectPtr<UTexture2D>(FSoftObjectPath(Fallback)).LoadSynchronous(), Size);
}
