#include "UI/Theme/ProjectUIAudio.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "ProjectA.h"
#include "Sound/SoundBase.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

namespace
{
UProjectUIAudio* FindUIAudio(const UObject* Context)
{
    UWorld* World = Context ? Context->GetWorld() : nullptr;
    UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
    return Instance ? Instance->GetSubsystem<UProjectUIAudio>() : nullptr;
}
}

void UProjectUIAudio::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (GetGameInstance()->IsDedicatedServerInstance()) return;
    SoundSet = LoadObject<UProjectUISoundSet>(nullptr, TEXT("/Game/User_JeHoon/UI/Shared/DA_UISounds.DA_UISounds"));
    if (!SoundSet)
    {
        UE_LOG(LogProjectA, Warning, TEXT("UI 효과음 설정 DA_UISounds를 불러오지 못했습니다."));
        return;
    }
    const UEnum* Cues = StaticEnum<EProjectUISound>();
    for (int32 Index = 0; Index < Cues->NumEnums() - 1; ++Index)
    {
        const auto Cue = static_cast<EProjectUISound>(Cues->GetValueByIndex(Index));
        if (!SoundSet->Sounds.FindRef(Cue)) UE_LOG(LogProjectA, Warning, TEXT("UI 효과음이 비어 있습니다. %s"), *Cues->GetNameStringByIndex(Index));
    }
}

void UProjectUIAudio::BindControls(UWidgetTree* Tree)
{
    if (Tree) Tree->ForEachWidget(&UProjectUIAudio::BindControl);
}

void UProjectUIAudio::BindStack(UCommonActivatableWidgetStack* Stack)
{
    if (!Stack) return;
    Stack->OnDisplayedWidgetChanged().AddWeakLambda(Stack, [Stack, Depth = Stack->GetNumWidgets()](UCommonActivatableWidget*) mutable
    {
        const int32 Current = Stack->GetNumWidgets();
        if (Current != Depth) Play(Stack, Current > Depth ? EProjectUISound::Open : EProjectUISound::Close);
        Depth = Current;
    });
}

void UProjectUIAudio::BindControl(UWidget* Control)
{
    UProjectUIAudio* Audio = FindUIAudio(Control);
    if (!Audio) return;
    if (UButton* Button = Cast<UButton>(Control))
    {
        Button->OnHovered.AddUniqueDynamic(Audio, &UProjectUIAudio::Hover);
        Button->OnPressed.AddUniqueDynamic(Audio, &UProjectUIAudio::Press);
    }
    else if (UCheckBox* Check = Cast<UCheckBox>(Control))
    {
        Check->OnCheckStateChanged.AddUniqueDynamic(Audio, &UProjectUIAudio::Toggle);
    }
    else if (UComboBoxString* Combo = Cast<UComboBoxString>(Control))
    {
        Combo->OnOpening.AddUniqueDynamic(Audio, &UProjectUIAudio::Press);
        Combo->OnSelectionChanged.AddUniqueDynamic(Audio, &UProjectUIAudio::Select);
    }
}

void UProjectUIAudio::Play(const UObject* Context, EProjectUISound Cue)
{
    if (UProjectUIAudio* Audio = FindUIAudio(Context)) Audio->Emit(Cue);
}

void UProjectUIAudio::Emit(EProjectUISound Cue)
{
    USoundBase* Sound = SoundSet ? SoundSet->Sounds.FindRef(Cue).Get() : nullptr;
    UWorld* World = GetGameInstance()->GetWorld();
    if (!Sound || !World || SoundSet->Volume <= 0.f) return;

    // Limit repeated feedback per game instance, independently of pause and combat speed.
    // 일시 정지와 전투 배속의 영향을 받지 않도록 게임 인스턴스별로 같은 소리의 연속 재생을 제한합니다.
    const double Now = FPlatformTime::Seconds();
    double& Next = NextPlayTime.FindOrAdd(Cue);
    if (Now < Next) return;
    Next = Now + (Cue == EProjectUISound::Hover ? 0.085 : 0.035);
    UGameplayStatics::PlaySound2D(World, Sound, SoundSet->Volume);
}

void UProjectUIAudio::Hover()
{
    Emit(EProjectUISound::Hover);
}

void UProjectUIAudio::Press()
{
    Emit(EProjectUISound::Press);
}

void UProjectUIAudio::Toggle(bool bChecked)
{
    Emit(bChecked ? EProjectUISound::ToggleOn : EProjectUISound::ToggleOff);
}

void UProjectUIAudio::Select(FString Item, ESelectInfo::Type SelectionType)
{
    if (SelectionType != ESelectInfo::Direct) Emit(EProjectUISound::Select);
}
