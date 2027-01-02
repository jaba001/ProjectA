#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UI/Gameplay/TownServiceWidget.h"
#include "TownEncounterWidget.generated.h"

class UBorder;
class UButton;
class UTextBlock;
class UTownEncounterOption;
class UVerticalBox;
class UWidget;
struct FRunPartyMember;
struct FRunShopBuyerView;
struct FRunTownEncounterRecord;
struct FRunTownEncounterView;

namespace RunTownEncounters
{
    struct FEncounter;
    struct FOption;
}

UCLASS()
class PROJECTA_API UTownEncounterWidget : public UTownServiceWidget
{
    GENERATED_BODY()

public:
    static constexpr const TCHAR* UnwrittenSpeech = TEXT("추후에 개발예정");

    UTownEncounterWidget();
    virtual void RefreshService(const FGameplayViewState& View) override;

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeOnActivated() override;
    virtual void NativeOnDeactivated() override;
    virtual void NativeDestruct() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;

    // Row widget created for each option and party member.
    // 선택지와 파티원마다 만드는 항목 위젯입니다.
    UPROPERTY(EditDefaultsOnly, Category = "Encounter")
    TSoftClassPtr<UTownEncounterOption> OptionClass;

private:
    void Refresh();
    UTownEncounterOption* GetRow(int32 Index);
    // Rows for choosing one of several encounters held in the same place.
    // 한 장소에 있는 여러 인카운터 중 하나를 고르는 목록입니다.
    void ShowEncounterList(const FGameplayViewState& View, const FRunShopBuyerView& Resources, const FRunPartyMember& Guest);
    void ShowMirage(const FGameplayViewState& View, const FRunPartyMember& Guest, const FRunTownEncounterView& State, bool bCanUse, bool bWaiting);
    void ShowWorkshop(const FGameplayViewState& View, const FRunPartyMember& Guest, const FRunTownEncounterView& State, const RunTownEncounters::FEncounter& Encounter, bool bCanUse, bool bWaiting);
    void PickMaterial(FGuid ItemId, bool bForge);
    void ShowContract(const FGameplayViewState& View, const FRunPartyMember& Guest, const FRunTownEncounterView& State, const RunTownEncounters::FEncounter& Encounter, bool bCanUse);
    void PickContract(FGuid TargetId, FName OptionId, FGuid ItemId, int32 Revision);
    void PickPoster(FName Id);
    FName SelectedPoster;
    // The chief's one-time starter kit, talked about and received in the same screen.
    // 촌장과 대화하며 한 번만 받는 초보자 지원 세트를 같은 화면에 표시합니다.
    void ShowVillageChief(const FGameplayViewState& View, const FRunPartyMember& Guest, bool bCanUse);
    // Mark missing dialogue during playtesting.
    // 플레이 중 미작성 대사를 알아볼 수 있게 표시합니다.
    void ShowSpeech(const FText& Speech);
    void SelectEncounter(FName Id);
    void PickEncounter(FName Id);
    void PickOption(FName Id);
    void PickTarget(FGuid Id);
    void SetWager(int32 Amount);
    void RefreshStats(const FGameplayViewState& View, const FRunPartyMember& Target, const RunTownEncounters::FOption* Option, const FText& Detail);
    FText DescribeResult(const RunTownEncounters::FEncounter& Encounter, const FRunTownEncounterRecord& Record) const;

    void StartReveal(const FRunTownEncounterRecord& Result);
    void AdvanceReveal();
    void StopReveal();
    USceneComponent* RevealPart(FName Key) const;
    FGuid AwaitedResult;
    FTimerHandle RevealTimer;
    TWeakObjectPtr<AActor> RevealStage;
    TWeakObjectPtr<AActor> PreviousView;
    TMap<FName, TWeakObjectPtr<USceneComponent>> RevealParts;
    double RevealStarted = 0.0;
    int32 DiceResult = 0;
    bool bRevealing = false;
    FName SelectedEncounter;
    bool bHasList = false;
    FName SelectedOption;
    FGuid SelectedTarget;
    FGuid SelectedPartner;
    FGuid PairOfferId;
    bool bWithdrawPair = false;
    int32 Wager = 1;
    int32 Balanced = 0;
    int32 DisplayedUses = 0;
    TMap<FGuid, TPair<int32, int32>> HeardBells;
    bool bConfirming = false;
    TArray<FGuid> SelectedMaterials;
    FGuid WorkshopOwner;
    FGuid PendingWorkshop;
    int32 WorkshopRevision = INDEX_NONE;
    int32 WorkshopVisit = INDEX_NONE;

    UFUNCTION()
    void Use();

    UFUNCTION()
    void Leave();

    UFUNCTION()
    void WagerLess();

    UFUNCTION()
    void WagerMore();

    UFUNCTION()
    void WagerMinimum();

    UFUNCTION()
    void WagerHalf();

    UFUNCTION()
    void WagerAll();

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> EncounterPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> GuestPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> EncounterTitle;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> EncounterGuide;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> EncounterSpeech;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Balance;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> UsesText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> GuestName;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> StatHealth;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> StatMana;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> StatStrength;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> StatAgility;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> StatIntelligence;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> StatEffects;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UVerticalBox> OptionList;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWidget> WagerPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> WagerAmount;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_WagerLess;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_WagerMore;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_WagerMinimum;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_WagerHalf;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_WagerAll;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> DicePanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> DiceFace;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> EncounterResult;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> EncounterStatus;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_Use;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> UseLabel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button_Leave;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> LeaveLabel;
};
