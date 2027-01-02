#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "NpcReviewGameMode.generated.h"

class ACameraActor;
class ASkeletalMeshActor;
class ULevelStreamingDynamic;
class UTextBlock;

UCLASS()
class PROJECTA_API ANpcReviewGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ANpcReviewGameMode();
};

UCLASS()
class PROJECTA_API UNpcReviewWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void ShowSelection(const FString& Town, const FString& Selection, const FString& Detail);

private:
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> GroupTitle;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ResidentTitle;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ModelDetail;
};

UCLASS()
class PROJECTA_API ANpcReviewController : public APlayerController
{
    GENERATED_BODY()

public:
    virtual void BeginPlay() override;
    virtual void SetupInputComponent() override;
    virtual void PlayerTick(float DeltaTime) override;

    bool IsReviewLoading() const { return PendingLevel != nullptr; }
    int32 GetGroupIndex() const { return GroupIndex; }
    int32 GetGroupCount() const { return Groups.Num(); }
    int32 GetResidentCount() const { return Residents.Num(); }
    int32 GetFocusedIndex() const { return FocusedIndex; }
    ASkeletalMeshActor* GetResident(int32 Index) const;
    const FString& GetReviewError() const { return ReviewError; }

private:
    struct FGroup
    {
        FString Name;
        TSoftObjectPtr<UWorld> Level;
        TArray<FSoftObjectPath> Unplaced;
    };

    struct FResident
    {
        TWeakObjectPtr<ASkeletalMeshActor> Actor;
        FString Role;
        int32 Slot;
        float FrontYaw;
        float Height;
    };

    void CollectGroups();
    void OpenGroup(int32 Index, bool bFocus, bool bLast = false);
    void ReadTown(ULevel* Level);
    void ReadUnplaced();
    void AddResident(ASkeletalMeshActor* Actor, FString RoleName, int32 Slot, float Offset);
    void FinishGroup();
    void ReportIssue(const FString& Message);
    void Step(int32 Direction);
    void Select(int32 Index);
    void ResetView();
    void UpdateCamera();
    void UpdateText();

    UPROPERTY(Transient)
    TObjectPtr<ULevelStreamingDynamic> PendingLevel;

    UPROPERTY(Transient)
    TObjectPtr<ACameraActor> ReviewCamera;

    UPROPERTY(Transient)
    TObjectPtr<UNpcReviewWidget> Panel;

    TArray<FGroup> Groups;
    TArray<FResident> Residents;
    TArray<FTransform> Stands;
    FString ReviewError;
    int32 GroupIndex = INDEX_NONE;
    int32 FocusedIndex = INDEX_NONE;
    int32 PreviousFocus = 0;
    bool bFocusOnLoad = false;
    bool bLastOnLoad = false;
    bool bSpinning = false;
    float Yaw = 0.f;
    float Zoom = 1.f;
    float Pan = 0.f;
};
