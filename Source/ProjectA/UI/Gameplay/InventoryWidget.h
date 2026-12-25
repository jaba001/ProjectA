#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "Game/Run/RunSkillPriority.h"
#include "Unit/CharacterAppearanceTypes.h"
#include "InventoryWidget.generated.h"

class UBorder;
class UButton;
class UCharacterEquipmentPanel;
class UCharacterInventoryPanel;
class UImage;
class UScrollBox;
class UTextBlock;
class UVerticalBox;
class UTextureRenderTarget2D;
struct FGameplayViewState;
struct FRunPartyMember;
struct FRunEquipmentVisual;
struct FRunPartyPortraitView;
struct FSnapshotPortraitSession;

UCLASS()
class PROJECTA_API UInventoryWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()

public:
    UInventoryWidget();
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
    void RefreshInventory(const FGameplayViewState& View, FGuid CharacterId);
#if WITH_DEV_AUTOMATION_TESTS
    int32 GetRefreshCountForTesting() const { return RefreshCount; }
#endif

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeOnDeactivated() override;
    virtual void NativeDestruct() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;
    virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;

private:
    UFUNCTION()
    void HandleClose();

    enum class ECharacterTab : uint8
    {
        Basic,
        Details,
        Skills
    };

    UFUNCTION()
    void ShowBasic();

    UFUNCTION()
    void ShowDetails();

    UFUNCTION()
    void ShowSkills();

    UFUNCTION()
    void SelectAutomatic();

    UFUNCTION()
    void SelectPriority();

    UFUNCTION()
    void SelectCycle();

    void SetSkillMode(ERunSkillMode Mode);
    FRunSkillCommand SkillCommand;

    void SelectTab(ECharacterTab Tab);
    void DisplayTab(ECharacterTab Tab);
    void RefreshTab(const FGameplayViewState& View, const FRunPartyMember* Member, const FRunPartyPortraitView* Profile);
    void RefreshDetails(const FRunPartyMember& Member, const FRunPartyPortraitView& Profile, const TArray<FRunEquipmentVisual>& Equipment);
    void RefreshSkills(const FGameplayViewState& View, const FRunPartyMember& Member, const TArray<FRunEquipmentVisual>& Equipment);
    void RefreshCharacter(const FGameplayViewState& View, const FRunPartyMember* Member, const FRunPartyPortraitView* Profile);
    void RefreshPortrait(const FRunPartyMember& Member, const FRunPartyPortraitView& Profile);
    void FinishPortrait();
    void ClearPortrait();

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> CharacterPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> CharacterHeader;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CharacterName;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CharacterProfession;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> CharacterPortrait;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> PortraitStatus;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> CharacterStats;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CharacterHP;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CharacterMP;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CharacterStrength;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CharacterAgility;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CharacterIntelligence;

    ECharacterTab SelectedTab = ECharacterTab::Basic;
    TOptional<ECharacterTab> DisplayedTab;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_BasicTab;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_DetailsTab;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_SkillsTab;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UVerticalBox> BasicPage;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UVerticalBox> DetailsPage;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UVerticalBox> SkillsPage;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UVerticalBox> InventorySkills;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UScrollBox> SkillsScroll;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> SkillStatusText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_SkillAuto;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_SkillPriority;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_SkillCycle;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailMainDamage;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailOffDamage;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailMagicDamage;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailMeleeBonus;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailMagicBonus;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailAmmo;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailReduction;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailMoveSpeed;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailHealthBonus;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailManaBonus;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailStrengthBonus;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailAgilityBonus;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailIntelligenceBonus;

    UPROPERTY(Transient)
    TObjectPtr<UTextureRenderTarget2D> PortraitTexture;

    struct FPortraitKey
    {
        FGuid CharacterId;
        TWeakObjectPtr<UClass> ModelClass;
        FCharacterAppearanceSelection Appearance;
        int32 EquipmentRevision = 0;
        FGameplayTagContainer TownEffects;
        bool operator==(const FPortraitKey&) const = default;
    };
    FPortraitKey DisplayedPortrait;
#if WITH_DEV_AUTOMATION_TESTS
    int32 RefreshCount = 0;
#endif
    bool bCharacterPanelReady = false;
    FTimerHandle DetailTimer;
    TSharedPtr<FSnapshotPortraitSession> Session;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UCharacterEquipmentPanel> EquipmentPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UCharacterInventoryPanel> InventoryPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> InventoryFooter;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_CloseInventory;
};
