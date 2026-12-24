#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Blueprint/UserWidget.h"
#include "Unit/CharacterAppearanceTypes.h"
#include "SnapshotPreviewWidget.generated.h"

class UButton;
class UTextBlock;
class UTextureRenderTarget2D;
struct FGameplayViewState;
struct FSnapshotPortraitSession;

DECLARE_DELEGATE_OneParam(FOnSnapshotStartRequested, FName)

UCLASS()
class PROJECTA_API USnapshotPreviewWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    FOnSnapshotStartRequested OnStartRequested;
    void Refresh(const FGameplayViewState& View, bool bAllowCommands);
    void ClearPreview();

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeDestruct() override;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_StartSnapshotCombat;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> SnapshotMessage;

private:
    UFUNCTION()
    void StartCombat();

    void FinishPortraits();
    void RefreshTeams(const FGameplayViewState& View);

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextureRenderTarget2D>> Portraits;

    struct FPortraitKey
    {
        FGuid CharacterId;
        TWeakObjectPtr<UClass> ModelClass;
        FName ClassId;
        FCharacterAppearanceSelection Appearance;
        TArray<FName> EquipmentIds;
        TArray<FGameplayTag> EquipmentSlots;
        int32 EquipmentRevision = 0;
        FGameplayTagContainer TownEffects;
        bool operator==(const FPortraitKey&) const = default;
    };
    TArray<FPortraitKey> PreviousMembers;
    FSoftObjectPath PreviousCatalog;
    FName PendingNode;
    TSharedPtr<FSnapshotPortraitSession> Session;
    FTimerHandle DetailTimer;
};
