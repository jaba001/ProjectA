#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "UI/MainMenu/EncyclopediaCatalog.h"
#include "EncyclopediaWidget.generated.h"

class UBorder;
class UButton;
class UEditableTextBox;
class UFXSystemComponent;
class UHorizontalBox;
class UImage;
class UListView;
class UPartyDefinitionDataAsset;
class UScrollBox;
class USizeBox;
class UTextBlock;
class UViewport;
class UWrapBox;
struct FStreamableHandle;
struct FEncyclopediaPlayback;

UCLASS()
class PROJECTA_API UEncyclopediaListItem : public UObject
{
    GENERATED_BODY()

public:
    int32 Index = INDEX_NONE;
    FEncyclopediaEntry Entry;
};

UCLASS(Abstract)
class PROJECTA_API UEncyclopediaRow : public UUserWidget, public IUserObjectListEntry
{
    GENERATED_BODY()

protected:
    virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;
    virtual void NativeOnItemSelectionChanged(bool bSelected) override;

private:
    void Highlight(bool bSelected);

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> Surface;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> IconBox;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> Icon;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Label;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Subtitle;
};

UCLASS(Abstract)
class PROJECTA_API UEncyclopediaChoice : public UUserWidget
{
    GENERATED_BODY()

public:
    void Setup(const FText& Title, FSimpleDelegate OnChosen, const FEncyclopediaEntry* Link);
    void Highlight(bool bSelected);
    UButton* GetButton() const { return Button; }

private:
    FSimpleDelegate Selected;

    UFUNCTION()
    void HandleClicked();

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Label;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> IconBox;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> Icon;
};

UCLASS(Abstract)
class PROJECTA_API UEncyclopediaWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()

public:
    UEncyclopediaWidget();
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
    bool IsCatalogReady() const { return !bLoading && !Entries.IsEmpty(); }

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeOnActivated() override;
    virtual void NativeOnDeactivated() override;
    virtual void NativeDestruct() override;
    virtual bool NativeOnHandleBackAction() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;

private:
    void BeginLoad();
    void LoadDefinitions();
    void FinishLoad();
    void StopLoad();
    UEncyclopediaChoice* MakeChoice(const FText& Title, FSimpleDelegate Callback, const FEncyclopediaEntry* Link = nullptr);
    void SelectCategory(int32 Index);
    void RebuildSubcategories();
    void SelectSubcategory(int32 Index);
    void RefreshEntries();
    void SelectEntry(UObject* Item);
    void FollowLink(int32 Index);
    void ShowPage(int32 Index, int32 Filter, const FText& Query);
    void StartPreview();
    void StartPreviewCycle();
    void UpdatePreview();
    void StopPreview();
    void FailPreview();

    UFUNCTION()
    void HandleSearchChanged(const FText& Text);
    UFUNCTION()
    void ClearSearch();
    UFUNCTION()
    void HandleBack();
    UFUNCTION()
    void GoPrevious();
    UFUNCTION()
    void RefreshPreview();

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> Backdrop;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> Frame;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Heading;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UHorizontalBox> TabBar;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWrapBox> SubcategoryBar;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UEditableTextBox> Search;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> ClearQuery;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Count;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UListView> List;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> DetailFrame;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> DetailIconBox;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> DetailIcon;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailTitle;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailSummary;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DetailBody;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UScrollBox> Details;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UHorizontalBox> SkillBar;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWrapBox> SkillLinks;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWrapBox> Links;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> LinkTitle;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Previous;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Back;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Play;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> PlayLabel;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> PreviewBox;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UViewport> Preview;
    UPROPERTY(EditDefaultsOnly, Category = "Preview")
    FVector PreviewCamera = FVector(0.0, 220.0, 183.0);
    UPROPERTY(EditDefaultsOnly, Category = "Preview")
    FVector PreviewAim = FVector(0.0, 0.0, 90.0);
    UPROPERTY(EditDefaultsOnly, Category = "Preview", meta = (ClampMin = "50"))
    float PreviewDistance = 740.f;
    UPROPERTY(Transient)
    TSubclassOf<UEncyclopediaChoice> ChoiceClass;
    UPROPERTY(Transient)
    TObjectPtr<UPartyDefinitionDataAsset> Party;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UEncyclopediaListItem>> Items;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UFXSystemComponent>> ReleaseEffects;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UFXSystemComponent>> ImpactEffects;

    struct FPage
    {
        int32 Index;
        int32 Filter;
        FText Query;
    };

    TArray<FPage> History;
    TArray<FEncyclopediaEntry> Entries;
    TArray<FSoftObjectPath> SkillPaths;
    TArray<FEncyclopediaSubcategory> Subcategories;
    TSharedPtr<FStreamableHandle> LoadHandle;
    TSharedPtr<FEncyclopediaPlayback> Playback;
    FTimerHandle PreviewTimer;
    FDelegateHandle RegistryLoadedHandle;
    EEncyclopediaCategory ActiveCategory = EEncyclopediaCategory::Equipment;
    int32 SelectedIndex = INDEX_NONE;
    int32 ActiveSubcategory = 0;
    bool bLoading = false;
    bool bChangingPage = false;
    bool bLoadedRuleDependencies = false;
};
