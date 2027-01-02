#include "UI/Gameplay/TownEncounterWidget.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Game/Run/RunTownEncounters.h"
#include "GameFramework/PlayerController.h"
#include "ProjectA.h"
#include "TimerManager.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace
{
    constexpr auto DiceStage = TEXT("/Game/User_JeHoon/Blueprint/Environment/TownReveals/BP_CircusDice.BP_CircusDice_C");
    constexpr auto FishingStage = TEXT("/Game/User_JeHoon/Blueprint/Environment/TownReveals/BP_LagoonFishing.BP_LagoonFishing_C");
    constexpr double RollEnd = 1.05;
    constexpr double Bite = 0.60;
    constexpr double Splash = 0.88;
    constexpr double Land = 1.42;
    constexpr double DiceDuration = 1.85;
    constexpr double FishingDuration = 2.10;

    double Phase(double Time, double Begin, double End)
    {
        return FMath::Clamp((Time - Begin) / (End - Begin), 0., 1.);
    }

    FTransform Toss(int32 Face, double Time)
    {
        const FRotator Faces[] = {{0, 0, 0}, {90, 0, 0}, {0, 0, -90}, {0, 0, 90}, {-90, 0, 0}, {180, 0, 0}};
        const double Left = 1. - Phase(Time, 0., RollEnd);
        const double Spin = Left * Left;
        const FQuat Motion = FRotator(520. * Spin, 28. + 450. * Spin, -590. * Spin).Quaternion();
        const FQuat Attitude = Motion * Faces[Face - 1].Quaternion();
        // The support height of a rotating cube keeps its lowest vertex on or above the felt.
        // 회전하는 입방체의 가장 낮은 꼭짓점이 받침을 뚫지 않도록 중심 높이를 계산합니다.
        const FVector Axis = Attitude.UnrotateVector(FVector::UpVector).GetAbs();
        const double Floor = 0.6 + 18.6 * (Axis.X + Axis.Y + Axis.Z);
        const double Flight = Time < 0.52 ? Phase(Time, 0., 0.52) : Time < 0.84 ? Phase(Time, 0.52, 0.84) : Phase(Time, 0.84, RollEnd);
        const double Apex = Time < 0.52 ? 31. : Time < 0.84 ? 10. : 3.;
        return FTransform(Attitude, FVector(-14. * Spin, -44. * Spin, Floor + 4. * Apex * Flight * (1. - Flight)));
    }

    FVector Bob(double Time)
    {
        const double Dip = Phase(Time, Bite, Splash);
        const double Cast = Phase(Time, 0., 0.3);
        const double Wave = 1.9 * FMath::Sin(21. * Time);
        return FVector(0., -27. * (1. - Cast), Wave + 42. * (1. - Cast * Cast) - 32. * Dip * Dip);
    }

    FVector Lift(double Time)
    {
        const double Rise = Phase(Time, Splash, Land);
        return FVector(0., 8. * FMath::Sin(UE_DOUBLE_PI * Rise), -24. + 68. * (2. - Rise) * Rise + 18. * FMath::Sin(UE_DOUBLE_PI * Rise));
    }

    FName DropName(int32 Index)
    {
        return FName(*FString::Printf(TEXT("Drop%02d"), Index));
    }
}

USceneComponent* UTownEncounterWidget::RevealPart(FName Key) const
{
    const auto* Item = RevealParts.Find(Key);
    return Item ? Item->Get() : nullptr;
}

void UTownEncounterWidget::StartReveal(const FRunTownEncounterRecord& Result)
{
    APlayerController* Player = GetOwningPlayer();
    UWorld* World = GetWorld();
    if (!World || !Player
        || !Player->IsLocalController()
        || !IsActivated() || bRevealing) return;
    const bool bDie = Result.Request.EncounterId == TEXT("Circus_Dice");
    if (bDie && !FMath::IsWithinInclusive(Result.Roll, 1, 6)) return;
    if (!bDie && Result.Request.EncounterId != TEXT("Lagoon_Fishing")) return;
    const TCHAR* Path = bDie ? DiceStage : FishingStage;
    UClass* Class = FSoftClassPath(Path).TryLoadClass<AActor>();
    FActorSpawnParameters Args;
    Args.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Args.ObjectFlags |= RF_Transient;
    Args.Owner = Player;
    AActor* Stage = Class ? World->SpawnActor<AActor>(Class, FVector::ZeroVector, FRotator::ZeroRotator, Args) : nullptr;
    if (!Stage)
    {
        UE_LOG(LogProjectA, Warning, TEXT("마을 결과 연출을 불러오지 못했습니다. %s"), Path);
        return;
    }
    RevealStage = Stage;
    TInlineComponentArray<USceneComponent*> Pieces(Stage);
    for (USceneComponent* Piece : Pieces)
    {
        for (const FName Key : Piece->ComponentTags) RevealParts.Add(Key, Piece);
    }
    const bool bValid = bDie ? RevealPart(TEXT("Die")) != nullptr
        : RevealPart(TEXT("Bobber")) && RevealPart(TEXT("Catch")) && RevealPart(TEXT("LineTip"))
        && RevealPart(TEXT("Line")) && RevealPart(Result.OptionId);
    if (!bValid || !Cast<UCameraComponent>(RevealPart(TEXT("Shot"))))
    {
        UE_LOG(LogProjectA, Warning, TEXT("마을 연출의 결과 부품 또는 카메라가 없습니다. %s / %s"), Path, *Result.OptionId.ToString());
        StopReveal();
        return;
    }
    // Only the local player's matching committed request arrives here. It never draws a second outcome.
    // 본인이 요청하여 서버가 저장한 결과만 보여 주며 결과를 다시 추첨하지 않습니다.
    if (!bDie) RevealPart(Result.OptionId)->SetHiddenInGame(false);
    DiceResult = bDie ? Result.Roll : 0;
    PreviousView = Player->GetViewTarget();
    RevealStarted = World->GetTimeSeconds();
    bRevealing = true;
    AdvanceReveal();
    SetIsEnabled(false);
    SetRenderOpacity(0.f);
    Player->SetViewTarget(Stage);
    World->GetTimerManager().SetTimer(RevealTimer, this, &UTownEncounterWidget::AdvanceReveal, 1.f / 60.f, true);
}

void UTownEncounterWidget::AdvanceReveal()
{
    UWorld* World = GetWorld();
    if (!World || !RevealStage.IsValid())
    {
        StopReveal();
        return;
    }
    const double Time = World->GetTimeSeconds() - RevealStarted;
    if (Time >= (DiceResult ? DiceDuration : FishingDuration))
    {
        StopReveal();
        return;
    }
    if (DiceResult)
    {
        if (auto* Die = RevealPart(TEXT("Die"))) Die->SetRelativeTransform(Toss(DiceResult, Time));
        return;
    }
    auto* Float = RevealPart(TEXT("Bobber"));
    auto* Prize = RevealPart(TEXT("Catch"));
    auto* Line = RevealPart(TEXT("Line"));
    auto* Tip = RevealPart(TEXT("LineTip"));
    if (!Float || !Prize
        || !Line || !Tip)
    {
        StopReveal();
        return;
    }
    Float->SetRelativeLocationAndRotation(Bob(Time), FRotator(0., 0., 12. * FMath::Sin(16. * Time)));
    Float->SetVisibility(Time < Splash, true);
    Prize->SetVisibility(Time >= Splash, true);
    Prize->SetRelativeLocationAndRotation(Lift(Time), FRotator(7., 8. * FMath::Sin(13. * Time), 8. + 15. * FMath::Sin(17. * Time)));
    const FVector End = Time < Splash ? Float->GetComponentLocation() + Float->GetUpVector() * 21. : Prize->GetComponentLocation();
    const FVector Start = Tip->GetComponentLocation();
    Line->SetWorldLocationAndRotation((Start + End) * 0.5, FRotationMatrix::MakeFromZ(End - Start).Rotator());
    Line->SetWorldScale3D(FVector(0.004, 0.004, FVector::Distance(Start, End) / 100.));
    for (int32 Index = 0; Index < 12; ++Index)
    {
        auto* Drop = RevealPart(DropName(Index));
        if (!Drop) continue;
        const double Progress = Phase(Time, Splash, Splash + 0.32 + (Index % 4) * 0.072);
        const double Angle = UE_DOUBLE_PI * Index / 6.;
        const double Radius = 6. + 29. * Progress;
        const double Height = (70. + Index % 5 * 16.) * Progress * (1. - Progress);
        Drop->SetVisibility(Progress > 0. && Progress < 1.);
        Drop->SetRelativeLocation(FVector(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), Height));
    }
    for (int32 Index = 0; Index < 2; ++Index)
    {
        auto* Ring = RevealPart(Index ? TEXT("Ring1") : TEXT("Ring0"));
        if (!Ring) continue;
        const double Begin = Index ? Splash : 0.29;
        const double Progress = Phase(Time, Begin, Begin + 0.68);
        Ring->SetVisibility(Progress > 0. && Progress < 1.);
        Ring->SetRelativeLocation(FVector(0., 0., 1.2 - 3. * Progress));
        const auto* Template = Cast<USceneComponent>(Ring->GetArchetype());
        if (Template) Ring->SetRelativeScale3D(Template->GetRelativeScale3D() * (0.8 + 3.8 * Progress));
    }
}

void UTownEncounterWidget::StopReveal()
{
    if (auto* World = GetWorld()) World->GetTimerManager().ClearTimer(RevealTimer);
    if (bRevealing)
    {
        auto* Player = GetOwningPlayer();
        if (Player && PreviousView.IsValid()
            && Player->GetViewTarget() == RevealStage.Get()) Player->SetViewTarget(PreviousView.Get());
        SetRenderOpacity(1.f);
        SetIsEnabled(true);
    }
    bRevealing = false;
    if (RevealStage.IsValid()) RevealStage->Destroy();
    PreviousView.Reset();
    RevealStage.Reset();
    RevealParts.Reset();
}

void UTownEncounterWidget::NativeOnDeactivated()
{
    AwaitedResult.Invalidate();
    StopReveal();
    Super::NativeOnDeactivated();
}

void UTownEncounterWidget::NativeDestruct()
{
    AwaitedResult.Invalidate();
    StopReveal();
    Super::NativeDestruct();
}

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownRevealTest, "ProjectA.Run.TownEncounters.Reveal", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownRevealTest::RunTest(const FString& Parameters)
{
    if (!TestNotNull(TEXT("광장 주사위 연출"), FSoftClassPath(DiceStage).TryLoadClass<AActor>())
        || !TestNotNull(TEXT("석호 낚시 연출"), FSoftClassPath(FishingStage).TryLoadClass<AActor>())) return false;
    const FVector Normals[] = {FVector::UpVector, FVector::ForwardVector, FVector::RightVector, -FVector::RightVector, -FVector::ForwardVector, -FVector::UpVector};
    for (int32 Face = 1; Face <= 6; ++Face)
    {
        const auto Pose = Toss(Face, RollEnd);
        TestTrue(TEXT("서버가 정한 주사위 윗면"), Pose.TransformVectorNoScale(Normals[Face - 1]).Equals(FVector::UpVector, 0.0001));
        TestTrue(TEXT("주사위 정지 후 결과가 유지됨"), Pose.Equals(Toss(Face, DiceDuration)));
        for (int32 Frame = 0; Frame <= 65; ++Frame)
        {
            const auto Flight = Toss(Face, Frame / 60.);
            for (int32 Corner = 0; Corner < 8; ++Corner)
            {
                const FVector Vertex(Corner & 1 ? 18. : -18., Corner & 2 ? 18. : -18., Corner & 4 ? 18. : -18.);
                if (Flight.TransformPosition(Vertex).Z < 0.59) return TestTrue(TEXT("받침을 뚫지 않는 굴림"), false);
            }
        }
    }
    TestTrue(TEXT("캐스팅 후 찌가 잠기고 수확물이 떠오름"), Bob(0.).Z > Bob(Bite).Z && Bob(Splash).Z < -25.
        && Lift(Splash).Z < 0. && Lift(Land).Z > 40.);
    TestTrue(TEXT("수확물 표시와 윗면 확인 시간 확보"), FishingDuration - Land >= 0.65 && DiceDuration - RollEnd >= 0.75);
    return true;
}

#endif
