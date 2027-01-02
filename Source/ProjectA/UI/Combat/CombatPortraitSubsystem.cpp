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

void UCombatPortraitSubsystem::ResetSession(FGuid Id, const TArray<FCombatReportUnit>& Units)
{
    CombatId = Id;
    ++Revision;
    GetGameInstance()->GetTimerManager().ClearTimer(FinishTimer);
    Session.Reset();
    Photos.Reset();
    Photos.SetNum(Units.Num());
    Models.Reset();
    NextPhoto = 0;
    NextDetail = 0;
    PhotoNames.Reset();
    for (const FCombatReportUnit& Unit : Units) PhotoNames.Add(Unit.Name);
}

void UCombatPortraitSubsystem::PrepareResult(const FCombatReport& Report)
{
    if (Report.CombatId.IsValid()
        && Report.CombatId == CombatId
        && Models.IsEmpty()
        && !Report.Portraits.ContainsByPredicate([this](const FCombatReportPortrait& Photo) { return !Photos.IsValidIndex(Photo.UnitIndex) || !Photos[Photo.UnitIndex]; })) return;
    ResetSession(Report.CombatId, Report.Units);
    if (!CombatId.IsValid() || Report.Portraits.IsEmpty()) return;
    Session = FSnapshotPortraitSession::Create(Report.Units.Num());
    if (!Session) return;
    for (const FCombatReportPortrait& Photo : Report.Portraits)
    {
        const int32 Index = Photo.UnitIndex;
        if (!Photos.IsValidIndex(Index)
            || Photos[Index]
            || !Report.Units[Index].MonsterId.IsNone()) continue;
        AUnitBase* Model = Session->Pose(Photo.CombatClass.TryLoadClass<AUnitBase>(), Photo.Appearance, Photo.bHasLoadout, Photo.Equipment, Photo.TownEffects);
        if (Model) Photos[Index] = Session->AddModel(Index, *Model, FIntPoint(PhotoSize, PhotoSize));
        else UE_LOG(LogProjectA, Warning, TEXT("전투 결과 초상화를 복원할 수 없습니다. 유닛 %d"), Index);
    }
    BeginDetails();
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
    ResetSession(View.CombatId, Units);
    Models.Reserve(Units.Num());
    for (int32 Index = 0; Index < Units.Num(); ++Index)
    {
        Models.Add(Units[Index].MonsterId.IsNone() ? View.Units[Index].Unit.Get() : nullptr);
    }
    // Let the renderer consume the spawn commands before touching the shared preview scene.
    // 공유 촬영 무대를 변경하기 전에 렌더러가 유닛 생성 명령을 처리하도록 합니다.
    PhotoFence.BeginFence(FRenderCommandFence::ESyncDepth::RHIThread);
    FinishTimer = GetGameInstance()->GetTimerManager().SetTimerForNextTick(this, &UCombatPortraitSubsystem::CaptureNext);
}

void UCombatPortraitSubsystem::CaptureNext()
{
    // Never block the game thread when the previous portrait is still being rendered.
    // 앞선 초상화가 렌더링 중이면 게임 스레드를 멈추지 않고 다음 틱에 다시 확인합니다.
    if (!PhotoFence.IsFenceComplete())
    {
        FinishTimer = GetGameInstance()->GetTimerManager().SetTimerForNextTick(this, &UCombatPortraitSubsystem::CaptureNext);
        return;
    }
    while (NextPhoto < Models.Num())
    {
        const int32 Index = NextPhoto++;
        const AUnitBase* Unit = Models[Index].Get();
        if (!Unit || !Unit->CharacterAppearance
            || !Unit->CharacterAppearance->AppearanceCatalog || !Unit->CharacterEquipment) continue;
        const double Started = FPlatformTime::Seconds();
        if (!Session) Session = FSnapshotPortraitSession::Create(Models.Num());
        if (!Session) return;
        const UCharacterEquipmentComponent& Gear = *Unit->CharacterEquipment;
        AUnitBase* Model = Session->Pose(Unit->GetClass(), Unit->CharacterAppearance->Selection, Gear.HasEquipmentLoadout(), Gear.GetEquipment(), Unit->GetTownEffects());
        if (Model)
        {
            Photos[Index] = Session->AddModel(Index, *Model, FIntPoint(PhotoSize, PhotoSize));
            PhotoFence.BeginFence(FRenderCommandFence::ESyncDepth::RHIThread);
            ++Revision;
        }
        UE_LOG(LogProjectA, Log, TEXT("[Perf] 전투 초상화 %d 촬영 %.1fms"), Index, (FPlatformTime::Seconds() - Started) * 1000.0);
        FinishTimer = GetGameInstance()->GetTimerManager().SetTimerForNextTick(this, &UCombatPortraitSubsystem::CaptureNext);
        return;
    }
    Models.Reset();
    if (Session) BeginDetails();
}

void UCombatPortraitSubsystem::BeginDetails()
{
    Session->BeginStreaming();
    GetGameInstance()->GetTimerManager().SetTimer(FinishTimer, this, &UCombatPortraitSubsystem::Finish, 0.55f, false);
}

void UCombatPortraitSubsystem::Finish()
{
    if (!Session) return;
    if (!PhotoFence.IsFenceComplete() || Session->IsStreaming())
    {
        GetGameInstance()->GetTimerManager().SetTimer(FinishTimer, this, &UCombatPortraitSubsystem::Finish, 0.12f, false);
        return;
    }
    // Photograph once more with the streamed detail, then release the studio and its models.
    // 불러온 질감으로 한 번 더 촬영한 뒤 촬영 무대와 모델을 해제합니다.
    while (NextDetail < Photos.Num())
    {
        const int32 Index = NextDetail++;
        if (!Photos[Index]) continue;
        Session->Photograph(Index, Photos[Index]);
        PhotoFence.BeginFence(FRenderCommandFence::ESyncDepth::RHIThread);
        FinishTimer = GetGameInstance()->GetTimerManager().SetTimerForNextTick(this, &UCombatPortraitSubsystem::Finish);
        return;
    }
    Session.Reset();
}

void UCombatPortraitSubsystem::Apply(UImage* Image, const FCombatReportUnit& Unit, int32 UnitIndex, float Size) const
{
    if (!Image) return;
    Image->SetColorAndOpacity(FLinearColor::White);
    if (!Unit.MonsterId.IsNone() && UDemonicUITheme::Get().SetMonsterPortrait(Image, Unit.MonsterId, Size)) return;
    // The combat and roster index identify the photo even when two characters have the same name.
    // 동명이인도 전투와 명단 순번으로 각자의 사진을 구분합니다.
    if (Photos.IsValidIndex(UnitIndex) && Photos[UnitIndex] && PhotoNames.IsValidIndex(UnitIndex) && PhotoNames[UnitIndex] == Unit.Name)
    {
        SetPortrait(*Image, Photos[UnitIndex], Size);
        return;
    }
    const TCHAR* Fallback = Unit.bEnemy ? TEXT("/Game/DemonicUI/Story_icons/demon.demon") : TEXT("/Game/DemonicUI/Story_icons/Hero.Hero");
    SetPortrait(*Image, TSoftObjectPtr<UTexture2D>(FSoftObjectPath(Fallback)).LoadSynchronous(), Size);
}
