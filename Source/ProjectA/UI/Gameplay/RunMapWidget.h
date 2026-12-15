#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "GameplayTagContainer.h"
#include "RunMapWidget.generated.h"

class UHorizontalBox;
class UTextBlock;
class UVerticalBox;
class UBorder;
class UGameplayActionButton;
class USizeBox;
struct FGameplayViewState;

USTRUCT()
struct FRunCombatPreviewCardWidgets
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    TObjectPtr<USizeBox> Container;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> Info;
};

USTRUCT()
struct FRunPveDifficultyCardWidgets
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    TObjectPtr<UVerticalBox> Content;
    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> Heading;
    // Quest cards show only each monster's portrait and name.
    // 퀘스트 카드는 몬스터 초상화와 이름만 보입니다.
    UPROPERTY(Transient)
    TObjectPtr<UHorizontalBox> Monsters;
    FGameplayTag ConfiguredTag;
    TArray<FName> ConfiguredMonsters;
};

UCLASS()
class PROJECTA_API URunMapWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()

public:
    // Node selection uses menu input and leaves the mouse cursor visible.
    // 노드 선택에는 메뉴 입력을 사용하고 마우스 커서를 표시합니다.
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;

    void RefreshRunMapView(const FGameplayViewState& View, bool bAllowRunCommands, bool bWorldPresentation = false);

protected:
    virtual void NativeOnInitialized() override;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Progress;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Party;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_FlowMessage;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UVerticalBox> NodeList;

private:
    UPROPERTY(Transient)
    TObjectPtr<UBorder> WorldBackdrop;

    UPROPERTY(Transient)
    TObjectPtr<UWidget> MapPanel;

    UPROPERTY(Transient)
    TObjectPtr<USizeBox> PveDifficultyPanel;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> PveDifficultyTitle;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> PveDifficultyMessage;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UGameplayActionButton>> PveDifficultyButtons;

    UPROPERTY(Transient)
    TArray<FRunPveDifficultyCardWidgets> PveDifficultyCards;

    UPROPERTY(Transient)
    TObjectPtr<UGameplayActionButton> ReturnToTownButton;

    UPROPERTY(Transient)
    TObjectPtr<USizeBox> SnapshotPanel;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> SnapshotMessage;

    UPROPERTY(Transient)
    TObjectPtr<UGameplayActionButton> SnapshotStartButton;

    UPROPERTY(Transient)
    TArray<FRunCombatPreviewCardWidgets> SnapshotOpponentCards;

    UPROPERTY(Transient)
    TArray<FRunCombatPreviewCardWidgets> SnapshotPartyCards;

    FName PveNodeId;
    TArray<FGameplayTag> PveDifficultyTags;
    bool bRunCommandsAllowed = true;
    void HandleNodeSelected(FName NodeId);
    void HandlePveDifficultySelected(FName DifficultyName);
    void HandleReturnToTown(FName);
};
