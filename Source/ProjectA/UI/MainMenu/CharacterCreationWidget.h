#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "Game/Run/RunTypes.h"
#include "UI/MainMenu/CharacterPartyDraft.h"
#include "Unit/CharacterAppearanceTypes.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "CharacterCreationWidget.generated.h"

class UPartyDefinitionDataAsset;
class UBorder;
class UEditableTextBox;
class UHorizontalBox;
class UImage;
class UScrollBox;
class USizeBox;
class UTextBlock;
class UTexture2D;
class UVerticalBox;
class UWidget;
class UCharacterAppearanceCatalog;
class AMainMenuPreviewStage;
struct FStreamableHandle;

USTRUCT()
struct FCharacterCreationSlotWidgets
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    TObjectPtr<UButton> CreateButton;

    UPROPERTY(Transient)
    TObjectPtr<UVerticalBox> EditorBox;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> Title;

    UPROPERTY(Transient)
    TObjectPtr<UButton> PreviousClass;

    UPROPERTY(Transient)
    TObjectPtr<UButton> NextClass;

    UPROPERTY(Transient)
    TObjectPtr<UImage> ClassIcon;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> ClassName;

    UPROPERTY(Transient)
    TObjectPtr<UButton> Edit;

    UPROPERTY(Transient)
    TObjectPtr<UButton> Delete;

    UPROPERTY(Transient)
    TObjectPtr<UButton> ClassInfo;

    UPROPERTY(Transient)
    TObjectPtr<UButton> PlayerControl;

    void SetCharacterVisible(bool bCreated) const;
};

// Forward the field and direction through a delegate shared by the selector buttons.
// 각 선택 버튼이 외형 항목과 방향을 공통 델리게이트로 전달합니다.
UCLASS()
class PROJECTA_API UAppearanceCycleButton : public UButton
{
    GENERATED_BODY()

public:
    void BindAction(FSimpleDelegate InAction);

private:
    UFUNCTION()
    void HandleClicked();

    FSimpleDelegate Action;
};

USTRUCT()
struct FAppearanceSelectorWidgets
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    TObjectPtr<UWidget> Controls;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> Name;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> Position;
};

// Character creation screen widget base with temporary selection data.
// 임시 선택 데이터를 관리하는 캐릭터 생성 화면 위젯 기반 클래스입니다.
UCLASS()
class PROJECTA_API UCharacterCreationWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()

public:
    UCharacterCreationWidget();

    // The line under the start button: who the player controls and, for a party short of four, that opponents stay built for four.
    // 시작 버튼 아래 문구이며 직접 조작할 캐릭터와, 네 명 미만 파티에는 상대가 4인 기준임을 알립니다.
    static FText MakeStartStatus(int32 ControlledSlot, int32 PartySize);

    UPROPERTY(EditDefaultsOnly, Category = "CharacterCreation")
    TObjectPtr<UPartyDefinitionDataAsset> PartyDefinition;

    UFUNCTION(BlueprintCallable, Category = "CharacterCreation")
    void ShowSlotDetails(int32 SlotIndex, bool bEditable);
    UFUNCTION()
    void SaveSlotDetails();
    UFUNCTION()
    void CloseSlotDetails();

    // Requests closing the character creation screen.
    // 캐릭터 생성 화면 닫기를 요청합니다.
    UFUNCTION(BlueprintCallable, Category = "CharacterCreation")
    void RequestBack();

    // Requests starting the game with the current character data.
    // 현재 캐릭터 데이터로 게임 시작을 요청합니다.
    UFUNCTION(BlueprintCallable, Category = "CharacterCreation")
    void RequestStartGame();

    UFUNCTION(BlueprintPure, Category = "CharacterCreation|Party Slots")
    TArray<FRunPartyMember> GetPartyMembers() const;

    UFUNCTION(BlueprintCallable, Category = "CharacterCreation|Party Slots")
    void SetSlotCharacterName(int32 SlotIndex, const FText& NewName);

    // Select one created character for direct control in a new standalone run.
    // 새 싱글플레이에서 직접 조작할 생성된 캐릭터 한 명을 선택합니다.
    UFUNCTION(BlueprintCallable, Category = "CharacterCreation|Party Slots")
    bool SelectPlayerControlledSlot(int32 SlotIndex);

protected:
    virtual void InitializeNativeClassData() override;
    virtual void NativeOnInitialized() override;
    virtual void NativeOnDeactivated() override;
    virtual void NativeOnActivated() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;
    virtual bool NativeOnHandleBackAction() override;
    virtual void NativeDestruct() override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
    virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
    virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
    virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
    virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;

    // Rotation sensitivity uses logical UI units so display scaling does not change the drag speed.
    // 화면 배율에 따라 드래그 속도가 달라지지 않도록 논리 UI 단위당 회전 감도를 사용합니다.
    UPROPERTY(EditDefaultsOnly, Category = "CharacterCreation|Preview", meta = (ClampMin = "0.01"))
    float PreviewRotationSensitivity = 0.4f;

    // Top-right close button optionally bound from a designer widget.
    // 디자이너 위젯에서 선택적으로 바인딩되는 우측 상단 닫기 버튼입니다.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Close;

    // Start game button optionally bound from a designer widget.
    // 디자이너 위젯에서 선택적으로 바인딩되는 게임 시작 버튼입니다.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_StartGame;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_StartGameStatus;

    // Fullscreen hit-testable layer and bottom party card container bound from the designer.
    // 디자이너에서 바인딩되는 전체 화면 입력 차단 레이어와 하단 파티 카드 컨테이너입니다.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UBorder> FullscreenInputBlocker;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UBorder> BottomPanel;

    // Size box wrapper that keeps a minimum height for the party slots area.
    // 파티 슬롯 영역의 최소 높이를 유지하는 SizeBox 래퍼입니다.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<USizeBox> PartySlotsFixedHeightBox;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UHorizontalBox> BottomHorizontalBox;

    // Optional designer bindings for party slot zero.
    // 파티 슬롯 0의 선택적 디자이너 바인딩입니다.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot0_Create;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UVerticalBox> SlotEditorBox_0;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Slot0_Title;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot0_Prev;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot0_Next;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> Image_Slot0_ClassIcon;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Slot0_ClassName;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot0_Edit;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot0_Delete;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot0_ClassInfo;

    // Optional designer bindings for party slot one.
    // 파티 슬롯 1의 선택적 디자이너 바인딩입니다.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot1_Create;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UVerticalBox> SlotEditorBox_1;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Slot1_Title;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot1_Prev;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot1_Next;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> Image_Slot1_ClassIcon;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Slot1_ClassName;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot1_Edit;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot1_Delete;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot1_ClassInfo;

    // Optional designer bindings for party slot two.
    // 파티 슬롯 2의 선택적 디자이너 바인딩입니다.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot2_Create;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UVerticalBox> SlotEditorBox_2;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Slot2_Title;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot2_Prev;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot2_Next;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> Image_Slot2_ClassIcon;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Slot2_ClassName;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot2_Edit;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot2_Delete;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot2_ClassInfo;

    // Optional designer bindings for party slot three.
    // 파티 슬롯 3의 선택적 디자이너 바인딩입니다.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot3_Create;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UVerticalBox> SlotEditorBox_3;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Slot3_Title;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot3_Prev;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot3_Next;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> Image_Slot3_ClassIcon;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> Text_Slot3_ClassName;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot3_Edit;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot3_Delete;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> Button_Slot3_ClassInfo;

private:
    // Applies hit-testable settings to the new fullscreen input blocker.
    // 새 전체 화면 입력 차단기에 히트 테스트 가능한 설정을 적용합니다.
    void ConfigureFullscreenInputBlocker();

    // Applies the minimum logical height of the party slot panel.
    // 파티 슬롯 패널의 최소 logical height를 적용합니다.
    void ConfigurePartySlotsFixedHeight();

    // Initializes party slot bindings, state, and displayed class data.
    // 파티 슬롯 바인딩과 상태 및 표시 클래스 데이터를 초기화합니다.
    void InitializeClassSlotWidgetArrays();
    void InitializeClassSlots();
    void SyncDraftProperties();
    void RefreshPlayerControlSelection();
    void RefreshClassSlotWidgets();
    void ChangeSlotClass(int32 SlotIndex, int32 Direction);
    void SetSlotClass(int32 SlotIndex, FName ClassId);
    void CreateCharacterInSlot(int32 SlotIndex);
    void ClearCharacterSlot(int32 SlotIndex);
    void RefreshSlotVisibility(int32 SlotIndex);
    bool IsSlotCreated(int32 SlotIndex) const;
    FText GetDisplayNameForClassId(FName ClassId) const;
    void UpdatePreviewStageSlot(int32 SlotIndex, FName ClassId);
    void ClearPreviewStageSlot(int32 SlotIndex);

    // Returns the main menu preview stage owned by this widget's player controller, or nullptr.
    // 이 위젯의 플레이어 컨트롤러가 가진 메인 메뉴 미리보기 무대를 반환하며 없으면 nullptr를 반환합니다.
    AMainMenuPreviewStage* GetPreviewStage() const;

    UFUNCTION()
    void HandleCloseClicked();

    UFUNCTION()
    void HandleStartGameClicked();

    UFUNCTION()
    void HandleSlot0ControlClicked();
    UFUNCTION()
    void HandleSlot1ControlClicked();
    UFUNCTION()
    void HandleSlot2ControlClicked();
    UFUNCTION()
    void HandleSlot3ControlClicked();

    UFUNCTION()
    void HandleSlot0CreateClicked();

    UFUNCTION()
    void HandleSlot0PrevClicked();

    UFUNCTION()
    void HandleSlot0NextClicked();

    UFUNCTION()
    void HandleSlot0EditClicked();

    UFUNCTION()
    void HandleSlot0DeleteClicked();

    UFUNCTION()
    void HandleSlot0ClassInfoClicked();

    UFUNCTION()
    void HandleSlot1CreateClicked();

    UFUNCTION()
    void HandleSlot1PrevClicked();

    UFUNCTION()
    void HandleSlot1NextClicked();

    UFUNCTION()
    void HandleSlot1EditClicked();

    UFUNCTION()
    void HandleSlot1DeleteClicked();

    UFUNCTION()
    void HandleSlot1ClassInfoClicked();

    UFUNCTION()
    void HandleSlot2CreateClicked();

    UFUNCTION()
    void HandleSlot2PrevClicked();

    UFUNCTION()
    void HandleSlot2NextClicked();

    UFUNCTION()
    void HandleSlot2EditClicked();

    UFUNCTION()
    void HandleSlot2DeleteClicked();

    UFUNCTION()
    void HandleSlot2ClassInfoClicked();

    UFUNCTION()
    void HandleSlot3CreateClicked();

    UFUNCTION()
    void HandleSlot3PrevClicked();

    UFUNCTION()
    void HandleSlot3NextClicked();

    UFUNCTION()
    void HandleSlot3EditClicked();

    UFUNCTION()
    void HandleSlot3DeleteClicked();

    UFUNCTION()
    void HandleSlot3ClassInfoClicked();

    // Current class selection for each of the four party slots.
    // 네 개 파티 슬롯 각각의 현재 클래스 선택입니다.
    UPROPERTY(BlueprintReadOnly, Category = "CharacterCreation|Party Slots", meta = (AllowPrivateAccess = "true"))
    TArray<FName> SlotClassIds;

    UPROPERTY(BlueprintReadOnly, Category = "CharacterCreation|Party Slots", meta = (AllowPrivateAccess = "true"))
    TArray<FText> SlotCharacterNames;

    // Tracks whether each party slot currently has an active character editor.
    // 각 파티 슬롯에 활성 캐릭터 생성 패널이 있는지 추적합니다.
    UPROPERTY(BlueprintReadOnly, Category = "CharacterCreation|Party Slots", meta = (AllowPrivateAccess = "true"))
    TArray<uint8> SlotCreationStates;

    UPROPERTY(Transient)
    TArray<FCharacterCreationSlotWidgets> SlotWidgets;

    FCharacterPartyDraft PartyDraft;

    // Random looks are drawn before the player presses create so their assets can stream in the background.
    // 생성 버튼을 누르기 전에 무작위 외형을 미리 정해 필요한 에셋을 백그라운드에서 읽습니다.
    struct FPreparedAppearance
    {
        FName ClassId;
        FCharacterAppearanceSelection Selection;
        TSharedPtr<FStreamableHandle> Load;
    };
    TStaticArray<FPreparedAppearance, FCharacterPartyDraft::Capacity> PreparedAppearances;
    void PrepareAppearance(int32 SlotIndex);
    bool IsAppearanceReady(int32 SlotIndex, FName ClassId) const;
    void ShowReadyPreviews();
    FTimerHandle PreviewReadyTimer;

    bool InitializeDetailPanel();
    void RefreshStartingItems();
    void RefreshAppearanceSelectors();
    void ChangeAppearanceOption(int32 FieldIndex, int32 Direction);
    void PreviewSelection(FCharacterAppearanceSelection Selection);
    void RefreshDetailPreview(bool bReplaceActor);
    void StopPreviewRotation();
    UCharacterAppearanceCatalog* GetAppearanceCatalog(FName ClassId) const;

    UFUNCTION()
    void HandleDetailClassChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

    UFUNCTION()
    void HandleRandomAppearance();

    UFUNCTION()
    void HandleToggleZoom();

    UPROPERTY(Transient)
    TObjectPtr<UWidget> DetailUnderlyingRoot;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> ProfessionOverlay;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UBorder> ProfessionDetailPanel;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> ProfessionDetailHeading;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UScrollBox> CharacterDetailScroll;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> AppearanceEditor;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UEditableTextBox> ProfessionNameInput;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UComboBoxString> ProfessionClassSelect;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> ProfessionDetailText;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UHorizontalBox> StartingItemRow;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> ProfessionDetailError;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> ProfessionDetailSave;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> ProfessionDetailClose;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> AppearanceReset;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> AppearanceZoom;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> AppearanceZoomLabel;

    UPROPERTY(Transient)
    TArray<FAppearanceSelectorWidgets> AppearanceSelectors;

    bool bDetailReady = false;
    bool bFaceZoom = false;

    UPROPERTY(Transient)
    FCharacterAppearanceSelection PendingAppearance;
    FName PendingClassId;
    int32 DetailSlot = INDEX_NONE;
    int32 PreviewDragUserIndex = INDEX_NONE;
    bool bDetailEditable = false;
    bool bUpdatingDetail = false;
    ESlateVisibility DetailUnderlyingVisibility = ESlateVisibility::Visible;
};
