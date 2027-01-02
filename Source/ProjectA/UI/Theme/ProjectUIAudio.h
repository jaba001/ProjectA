#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Types/SlateEnums.h"
#include "ProjectUIAudio.generated.h"

class UCommonActivatableWidgetStack;
class USoundBase;
class UWidget;
class UWidgetTree;

UENUM(BlueprintType)
enum class EProjectUISound : uint8
{
    Hover,
    Press,
    Select,
    ToggleOn,
    ToggleOff,
    Open,
    Close,
    Page,
    Confirm,
    Error,
    Drag,
    Drop,
    Equip,
    Buy,
    Sell,
    Refresh,
    Notice,
    Reward,
    Battle,
    Victory,
    Defeat
};

UCLASS(BlueprintType)
class PROJECTA_API UProjectUISoundSet : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category = "UI", meta = (ClampMin = "0", ClampMax = "1"))
    float Volume = 1.f;

    UPROPERTY(EditAnywhere, Category = "UI")
    TMap<EProjectUISound, TObjectPtr<USoundBase>> Sounds;
};

UCLASS()
class PROJECTA_API UProjectUIAudio : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    static void BindControl(UWidget* Control);
    static void BindControls(UWidgetTree* Tree);
    static void BindStack(UCommonActivatableWidgetStack* Stack);
    static void Play(const UObject* Context, EProjectUISound Cue);

private:
    UPROPERTY(Transient)
    TObjectPtr<UProjectUISoundSet> SoundSet;

    TMap<EProjectUISound, double> NextPlayTime;
    void Emit(EProjectUISound Cue);

    UFUNCTION()
    void Hover();

    UFUNCTION()
    void Press();

    UFUNCTION()
    void Toggle(bool bChecked);

    UFUNCTION()
    void Select(FString Item, ESelectInfo::Type SelectionType);
};
