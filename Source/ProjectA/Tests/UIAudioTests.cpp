#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ActiveSound.h"
#include "AudioDevice.h"
#include "AudioThread.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Sound/SoundWave.h"
#include "UI/MainMenu/MainMenuScreenWidget.h"
#include "UI/MainMenu/OptionsWidget.h"
#include "UI/Theme/ProjectUIAudio.h"

namespace
{
const UProjectUISoundSet* LoadUISoundSet()
{
    return LoadObject<UProjectUISoundSet>(nullptr, TEXT("/Game/User_JeHoon/UI/Shared/DA_UISounds.DA_UISounds"));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectUIAudioAssetsTest, "ProjectA.UI.Audio.Assets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FProjectUIAudioAssetsTest::RunTest(const FString& Parameters)
{
    const UProjectUISoundSet* Set = LoadUISoundSet();
    if (!TestNotNull(TEXT("UI 효과음 설정"), Set)) return false;
    const UEnum* Cues = StaticEnum<EProjectUISound>();
    TestEqual(TEXT("효과음 개수"), Set->Sounds.Num(), Cues->NumEnums() - 1);
    for (int32 Index = 0; Index < Cues->NumEnums() - 1; ++Index)
    {
        const auto Cue = static_cast<EProjectUISound>(Cues->GetValueByIndex(Index));
        const FString Name = Cues->GetNameStringByIndex(Index);
        const USoundBase* Sound = Set->Sounds.FindRef(Cue);
        if (!TestNotNull(Name, Sound)) continue;
        TestTrue(Name + TEXT(" 재생 길이"), Sound->GetDuration() > 0.f && Sound->GetDuration() < INDEFINITELY_LOOPING_DURATION);
        if (const USoundWave* Wave = Cast<USoundWave>(Sound)) TestFalse(Name + TEXT(" 반복 재생"), Wave->IsLooping());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectUIAudioMenuTest, "ProjectA.UI.Audio.Menu", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FProjectUIAudioMenuTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.WorldType == EWorldType::Game) World = Context.World();
    }
    const UProjectUISoundSet* Set = LoadUISoundSet();
    if (!World || !Set) return false;
    FAudioDeviceHandle Device = World->GetAudioDevice();
    if (!Device || !GEngine->UseSound())
    {
        AddWarning(TEXT("사운드를 켜고 메인 메뉴에서 실행해야 오디오 재생을 검증할 수 있습니다."));
        return true;
    }

    // Inspect the actual audio thread before a short click has time to decay.
    // 짧은 클릭음이 끝나기 전에 실제 오디오 스레드의 재생 상태를 확인합니다.
    const auto Count = [&](EProjectUISound Cue)
    {
        int32 Matches = 0;
        USoundBase* Expected = Set->Sounds.FindRef(Cue);
        FAudioThread::RunCommandOnAudioThread([&Device, &Matches, Expected]()
        {
            for (const FActiveSound* Sound : Device->GetActiveSounds())
            {
                if (Sound->GetSound() == Expected && Sound->bIsUISound
                    && !Sound->bAllowSpatialization) ++Matches;
            }
        });
        FAudioCommandFence Fence;
        Fence.BeginFence();
        Fence.Wait();
        return Matches;
    };

    TArray<UUserWidget*> Menus;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Menus, UMainMenuScreenWidget::StaticClass(), false);
    if (!TestEqual(TEXT("메인 메뉴"), Menus.Num(), 1)) return false;
    UButton* Options = Cast<UButton>(Menus[0]->GetWidgetFromName(TEXT("Button_Options")));
    if (!TestNotNull(TEXT("설정 버튼"), Options)) return false;
    Options->OnHovered.Broadcast();
    Options->OnHovered.Broadcast();
    TestEqual(TEXT("호버 연속 재생 방지"), Count(EProjectUISound::Hover), 1);
    Options->OnPressed.Broadcast();
    TestEqual(TEXT("버튼 누름"), Count(EProjectUISound::Press), 1);
    Options->OnClicked.Broadcast();
    TestEqual(TEXT("설정 열기"), Count(EProjectUISound::Open), 1);
    TArray<UUserWidget*> Screens;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Screens, UOptionsWidget::StaticClass(), false);
    if (!TestEqual(TEXT("설정 화면"), Screens.Num(), 1)) return false;
    UComboBoxString* Combo = Cast<UComboBoxString>(Screens[0]->GetWidgetFromName(TEXT("QualitySelect")));
    UCheckBox* Toggle = Cast<UCheckBox>(Screens[0]->GetWidgetFromName(TEXT("VSyncCheck")));
    UButton* Close = Cast<UButton>(Screens[0]->GetWidgetFromName(TEXT("CloseOptionsButton")));
    if (!Combo || !Toggle || !Close) return false;
    Combo->OnSelectionChanged.Broadcast(Combo->GetSelectedOption(), ESelectInfo::Direct);
    TestEqual(TEXT("설정 갱신은 무음"), Count(EProjectUISound::Select), 0);
    Combo->OnSelectionChanged.Broadcast(Combo->GetSelectedOption(), ESelectInfo::OnKeyPress);
    TestEqual(TEXT("키보드 선택"), Count(EProjectUISound::Select), 1);
    Toggle->OnCheckStateChanged.Broadcast(true);
    TestEqual(TEXT("체크 켜기"), Count(EProjectUISound::ToggleOn), 1);
    Toggle->OnCheckStateChanged.Broadcast(false);
    TestEqual(TEXT("체크 끄기"), Count(EProjectUISound::ToggleOff), 1);
    Close->OnClicked.Broadcast();
    TestEqual(TEXT("설정 닫기"), Count(EProjectUISound::Close), 1);
    return true;
}

#endif
