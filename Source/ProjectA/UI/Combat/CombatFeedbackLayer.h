#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CombatFeedbackLayer.generated.h"

class UBorder;
class UCanvasPanel;
class UHorizontalBox;
class UImage;
class USizeBox;
class UTextBlock;
class UVerticalBox;
struct FCombatReportTotals;
struct FCombatRoundUnitView;

// One overhead label consumes the same replicated totals as the combat meter.
// 유닛 머리 위 표시는 전투 미터와 같은 서버 복제 합계를 읽습니다.
UCLASS()
class PROJECTA_API UCombatUnitFeedback : public UUserWidget
{
    GENERATED_BODY()

public:
    static TSubclassOf<UCombatUnitFeedback> LoadWidgetClass();
    void Present(const FCombatRoundUnitView& Unit, const FCombatReportTotals* Totals, float MaxHP, float Shield, float DeltaSeconds);
    bool HasImpact() const;
    FVector2D FrameExtent() const;

private:
    void RefreshStatus(const FCombatRoundUnitView& Unit);
    void RefreshImpact(const FCombatReportTotals* Totals, float DeltaSeconds);

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> FrameSize;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UVerticalBox> Plate;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> StatusPanel;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_Health;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_Ward;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> HealthFill;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> HealthTrail;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UBorder> ImpactPulse;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UHorizontalBox> DamageRow;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_Damage;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_Absorb;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> Image_Stun;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_Burn;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_Poison;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_Bleed;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_Chill;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> Text_Shock;

    int32 UnitId = INDEX_NONE;
    float LastHP = -1.f;
    float LastMaxHP = -1.f;
    float LastShield = -1.f;
    int32 LastSeal = INDEX_NONE;
    int32 LastShadow = INDEX_NONE;
    float LastTaken = -1.f;
    float LastAbsorbed = -1.f;
    float Damage = 0.f;
    float Absorbed = 0.f;
    float ImpactAge = MAX_flt;
    float Trail = 0.f;
    int32 LastStacks[5] = {-1, -1, -1, -1, -1};

#if WITH_DEV_AUTOMATION_TESTS
    friend class FCombatUnitFeedbackTest;
#endif
};

UCLASS()
class PROJECTA_API UCombatFeedbackLayer : public UUserWidget
{
    GENERATED_BODY()

public:
    static TSubclassOf<UCombatFeedbackLayer> LoadWidgetClass();

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UCanvasPanel> UnitHost;

    UPROPERTY(Transient)
    TSubclassOf<UCombatUnitFeedback> LabelClass;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UCombatUnitFeedback>> Labels;

    FGuid CombatId;
};
