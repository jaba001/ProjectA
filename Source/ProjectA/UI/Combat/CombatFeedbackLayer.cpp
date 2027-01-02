#include "UI/Combat/CombatFeedbackLayer.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Controller/CombatRoundPlayerController.h"
#include "GAS/CombatGameplayTags.h"
#include "ProjectA.h"
#include "UI/Debug/CombatUnitHealthDebugWidget.h"
#include "Unit/UnitBase.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/ProjectATestWorld.h"
#endif

namespace
{
    constexpr float ImpactLifetime = 0.82f;
    constexpr float MergeSeconds = 0.14f;

    FString FeedbackNumber(float Amount)
    {
        if (Amount > 0.f && Amount < 0.1f) return TEXT("<0.1");
        FNumberFormattingOptions Format;
        Format.SetUseGrouping(false).SetMaximumFractionalDigits(1);
        return FText::AsNumber(Amount, &Format).ToString();
    }

    void SetFeedbackVisibility(UWidget* Widget, bool bVisible)
    {
        const ESlateVisibility Visibility = bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
        if (Widget->GetVisibility() != Visibility) Widget->SetVisibility(Visibility);
    }

    // Search the nearest free row above and below the projected head, without moving the combatant.
    // 유닛 위치는 그대로 두고 머리가 투영된 지점의 위아래에서 가장 가까운 빈 줄을 찾습니다.
    FVector2D FeedbackPosition(FVector2D Anchor, FVector2D Size, FVector2D Bounds, TConstArrayView<FBox2D> Occupied)
    {
        const double Left = FMath::Clamp(Anchor.X - Size.X * 0.5, 0.0, FMath::Max(0.0, Bounds.X - Size.X));
        const double LastTop = FMath::Max(0.0, Bounds.Y - Size.Y);
        const double Top = FMath::Clamp(Anchor.Y - Size.Y, 0.0, LastTop);
        for (int32 Attempt = 0; Attempt <= Occupied.Num() * 2; ++Attempt)
        {
            const int32 Row = (Attempt % 2 == 0 ? 1 : -1) * ((Attempt + 1) / 2);
            const FVector2D Spot(Left, Top + Row * (Size.Y + 4.0));
            if (Spot.Y < 0.0 || Spot.Y > LastTop) continue;
            const FBox2D Area(Spot, Spot + Size);
            if (!Occupied.ContainsByPredicate([&Area](const FBox2D& Other) { return Area.Intersect(Other); })) return Spot;
        }
        return FVector2D(Left, Top);
    }
}

TSubclassOf<UCombatUnitFeedback> UCombatUnitFeedback::LoadWidgetClass()
{
    return LoadClass<UCombatUnitFeedback>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CombatUnitFeedback.WBP_CombatUnitFeedback_C"));
}

FVector2D UCombatUnitFeedback::FrameExtent() const
{
    return FVector2D(FrameSize->GetWidthOverride(), FrameSize->GetHeightOverride());
}

bool UCombatUnitFeedback::HasImpact() const
{
    return ImpactAge < ImpactLifetime;
}

void UCombatUnitFeedback::RefreshStatus(const FCombatRoundUnitView& Unit)
{
    using namespace ProjectACombatTags;
    const FGameplayTag Tags[] = {Status_Burning, Status_Poisoned, Status_Bleeding, Status_Chilled, Status_Shocked};
    UTextBlock* Labels[] = {Text_Burn, Text_Poison, Text_Bleed, Text_Chill, Text_Shock};
    static_assert(UE_ARRAY_COUNT(Tags) == UE_ARRAY_COUNT(Labels) && sizeof(LastStacks) == sizeof(int32) * UE_ARRAY_COUNT(Tags));
    bool bAny = Unit.bStunned;
    SetFeedbackVisibility(Image_Stun, Unit.bStunned);
    for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(Tags)); ++Index)
    {
        const int32 Value = CombatStatusRules::GetValue(Unit.Statuses, Tags[Index]);
        bAny |= Value > 0;
        if (LastStacks[Index] == Value) continue;
        LastStacks[Index] = Value;
        SetFeedbackVisibility(Labels[Index]->GetParent(), Value > 0);
        if (Value > 0) Labels[Index]->SetText(FText::AsNumber(Value));
    }
    SetFeedbackVisibility(StatusPanel, bAny);
}

void UCombatUnitFeedback::RefreshImpact(const FCombatReportTotals* Totals, float DeltaSeconds)
{
    const bool bWasActive = HasImpact();
    if (bWasActive) ImpactAge += DeltaSeconds;
    if (Totals)
    {
        // A newly joined player starts at the current totals. Heals and newly granted shields never cancel or create hits.
        // 중도 참가자는 현재 누계부터 표시합니다. 회복과 보호막 획득은 피해를 상쇄하거나 만들지 않습니다.
        if (LastTaken >= 0.f
            && Totals->Taken >= LastTaken
            && Totals->Absorbed >= LastAbsorbed)
        {
            const float Hit = Totals->Taken - LastTaken;
            const float Blocked = Totals->Absorbed - LastAbsorbed;
            if (Hit > 0.f || Blocked > 0.f)
            {
                Damage = Hit + (ImpactAge < MergeSeconds ? Damage : 0.f);
                Absorbed = Blocked + (ImpactAge < MergeSeconds ? Absorbed : 0.f);
                ImpactAge = 0.f;
                SetFeedbackVisibility(Text_Damage->GetParent(), Damage > 0.f);
                SetFeedbackVisibility(Text_Absorb->GetParent(), Absorbed > 0.f);
                if (Damage > 0.f) Text_Damage->SetText(FText::FromString(TEXT("−") + FeedbackNumber(Damage)));
                if (Absorbed > 0.f) Text_Absorb->SetText(FText::FromString(TEXT("흡수 ") + FeedbackNumber(Absorbed)));
                SetFeedbackVisibility(DamageRow, true);
                SetFeedbackVisibility(ImpactPulse, true);
            }
        }
        else ImpactAge = MAX_flt;
        LastTaken = Totals->Taken;
        LastAbsorbed = Totals->Absorbed;
    }
    if (!HasImpact())
    {
        SetFeedbackVisibility(DamageRow, false);
        SetFeedbackVisibility(ImpactPulse, false);
        return;
    }
    const float Life = ImpactAge / ImpactLifetime;
    const float Flash = FMath::Max(0.f, 1.f - ImpactAge / 0.17f);
    ImpactPulse->SetRenderOpacity(Flash);
    DamageRow->SetRenderOpacity(FMath::Clamp((1.f - Life) * 3.f, 0.f, 1.f));
    DamageRow->SetRenderScale(FVector2D(1.f + Flash * 0.18f));
    DamageRow->SetRenderTranslation(FVector2D(0.f, -FrameExtent().Y * (0.48f + Life * 0.66f)));
}

void UCombatUnitFeedback::Present(const FCombatRoundUnitView& Unit, const FCombatReportTotals* Totals, float MaxHP, float Shield, float DeltaSeconds)
{
    const bool bFirst = UnitId != Unit.UnitId;
    const float Ratio = FMath::Clamp(Unit.HP / MaxHP, 0.f, 1.f);
    if (bFirst)
    {
        UnitId = Unit.UnitId;
        LastTaken = LastAbsorbed = -1.f;
        ImpactAge = MAX_flt;
        Trail = Ratio;
        HealthFill->SetRenderTransformPivot(FVector2D(0.f, 0.5f));
        HealthTrail->SetRenderTransformPivot(FVector2D(0.f, 0.5f));
        HealthFill->SetBrushColor(Unit.bEnemy ? FLinearColor(0.94f, 0.18f, 0.08f) : FLinearColor(0.08f, 0.78f, 0.49f));
    }
    RefreshImpact(Totals, DeltaSeconds);
    SetFeedbackVisibility(Plate, Unit.HP > 0.f);
    if (Unit.HP <= 0.f) return;
    RefreshStatus(Unit);
    if (bFirst
        || Unit.HP != LastHP
        || MaxHP != LastMaxHP
        || Unit.SealSeconds != LastSeal || Unit.ShadowSeconds != LastShadow)
    {
        FString Health = FeedbackNumber(Unit.HP) + TEXT(" / ") + FeedbackNumber(MaxHP);
        if (Unit.SealSeconds > 0) Health += FString::Printf(TEXT("  고치 %d초"), Unit.SealSeconds);
        if (Unit.ShadowSeconds > 0) Health += FString::Printf(TEXT("  그림자 %d초"), Unit.ShadowSeconds);
        Text_Health->SetText(FText::FromString(Health));
        HealthFill->SetRenderScale(FVector2D(Ratio, 1.f));
        LastHP = Unit.HP;
        LastMaxHP = MaxHP;
        LastSeal = Unit.SealSeconds;
        LastShadow = Unit.ShadowSeconds;
    }
    if (Shield != LastShield)
    {
        SetFeedbackVisibility(Text_Ward, Shield > 0.f);
        if (Shield > 0.f) Text_Ward->SetText(FText::FromString(TEXT("보호막 ") + FeedbackNumber(Shield)));
        LastShield = Shield;
    }
    // The pale trail briefly holds the previous HP level, then catches the current bar. Healing fills both immediately.
    // 옅은 잔상은 피격 직전 체력을 잠시 유지한 뒤 현재 막대까지 줄어듭니다. 회복은 두 막대에 즉시 반영합니다.
    if (Trail < Ratio) Trail = Ratio;
    else if (ImpactAge >= 0.12f) Trail = FMath::FInterpConstantTo(Trail, Ratio, DeltaSeconds, 1.6f);
    HealthTrail->SetRenderScale(FVector2D(Trail, 1.f));
}

TSubclassOf<UCombatFeedbackLayer> UCombatFeedbackLayer::LoadWidgetClass()
{
    return LoadClass<UCombatFeedbackLayer>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_CombatFeedbackLayer.WBP_CombatFeedbackLayer_C"));
}

void UCombatFeedbackLayer::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetVisibility(ESlateVisibility::HitTestInvisible);
    SetClipping(EWidgetClipping::ClipToBounds);
    LabelClass = UCombatUnitFeedback::LoadWidgetClass();
    if (!LabelClass || !UnitHost) UE_LOG(LogProjectA, Warning, TEXT("전투 유닛 표시 WBP_CombatUnitFeedback 또는 UnitHost가 없습니다. GenerateUiScaffold로 구워 주세요."));
}

void UCombatFeedbackLayer::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (!UnitHost || !LabelClass) return;
    ACombatRoundPlayerController* Controller = GetOwningPlayer<ACombatRoundPlayerController>();
    const ACombatRoundCoordinator* Round = Controller ? Controller->GetRoundCoordinator() : nullptr;
    const bool bShow = IsValid(Round) && !UCombatUnitHealthDebugWidget::IsDisplayEnabled();
    SetFeedbackVisibility(UnitHost, bShow);
    if (!bShow)
    {
        if (!Labels.IsEmpty())
        {
            UnitHost->ClearChildren();
            Labels.Reset();
        }
        return;
    }
    const FCombatRoundView& View = Round->GetView();
    if (CombatId != View.CombatId)
    {
        UnitHost->ClearChildren();
        Labels.Reset();
        CombatId = View.CombatId;
    }
    while (Labels.Num() > View.Units.Num()) Labels.Pop()->RemoveFromParent();
    const FVector2D Bounds = MyGeometry.GetLocalSize();
    TArray<FBox2D, TInlineAllocator<16>> Occupied;
    const TArray<FCombatReportTotals>& Totals = Round->GetLiveTotals();
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        if (!Labels.IsValidIndex(Index))
        {
            UCombatUnitFeedback* NewLabel = CreateWidget<UCombatUnitFeedback>(this, LabelClass);
            if (!NewLabel) return;
            // Canvas children added during Tick have no desired size until the next layout pass.
            // 틱에서 추가한 위젯은 다음 배치 갱신 전까지 희망 크기가 없으므로 에셋에 지정한 크기를 바로 씁니다.
            UnitHost->AddChildToCanvas(NewLabel)->SetSize(NewLabel->FrameExtent());
            Labels.Add(NewLabel);
        }
        UCombatUnitFeedback* Label = Labels[Index];
        const FCombatRoundUnitView& Entry = View.Units[Index];
        const AUnitBase* Unit = Entry.Unit;
        const UAS_Unit* Attributes = IsValid(Unit) ? Unit->GetAttributeSet() : nullptr;
        if (!IsValid(Attributes)
            || !IsValid(Unit->GetCapsuleComponent())
            || Attributes->GetMaxHP() <= 0.f)
        {
            SetFeedbackVisibility(Label, false);
            continue;
        }
        Label->Present(Entry, Totals.IsValidIndex(Index) ? &Totals[Index] : nullptr, Attributes->GetMaxHP(), Attributes->GetShield(), InDeltaTime);
        const UCapsuleComponent* Capsule = Unit->GetCapsuleComponent();
        const FVector Head = Capsule->GetComponentLocation() + FVector(0.f, 0.f, Capsule->GetScaledCapsuleHalfHeight() + 24.f);
        FVector2D Anchor = FVector2D::ZeroVector;
        const bool bVisible = !Unit->IsHidden()
            && (Entry.HP > 0.f || Label->HasImpact())
            && !Head.ContainsNaN()
            && UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Controller, Head, Anchor, false)
            && Anchor.X >= 0.0 && Anchor.Y >= 0.0
            && Anchor.X <= Bounds.X && Anchor.Y <= Bounds.Y;
        SetFeedbackVisibility(Label, bVisible);
        if (!bVisible) continue;
        const FVector2D Size = Label->FrameExtent();
        const FVector2D Position = FeedbackPosition(Anchor, Size, Bounds, Occupied);
        CastChecked<UCanvasPanelSlot>(Label->Slot)->SetPosition(Position);
        Occupied.Emplace(Position, Position + Size);
    }
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatUnitFeedbackTest, "ProjectA.UI.Combat.UnitFeedback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatUnitFeedbackTest::RunTest(const FString& Parameters)
{
    ProjectATests::FTestWorld World = ProjectATests::CreateWorld();
    if (!TestNotNull(TEXT("전투 표시 테스트 월드"), World.Get())) return false;
    UClass* LayerClass = UCombatFeedbackLayer::LoadWidgetClass();
    UClass* LabelClass = UCombatUnitFeedback::LoadWidgetClass();
    if (!TestNotNull(TEXT("전투 표시 레이어 에셋"), LayerClass) || !TestNotNull(TEXT("유닛 표시 에셋"), LabelClass)) return false;
    UCombatFeedbackLayer* Layer = CreateWidget<UCombatFeedbackLayer>(World.Get(), LayerClass);
    UCombatUnitFeedback* Label = CreateWidget<UCombatUnitFeedback>(World.Get(), LabelClass);
    if (!TestNotNull(TEXT("전투 표시 레이어"), Layer) || !TestNotNull(TEXT("유닛 표시"), Label)) return false;
    TestNotNull(TEXT("유닛 표시 배치용 캔버스"), Cast<UCanvasPanel>(Layer->GetWidgetFromName(TEXT("UnitHost"))));
    if (!TestNotNull(TEXT("기절 아이콘 바인딩"), Label->Image_Stun.Get()) || !TestNotNull(TEXT("배치 영역 바인딩"), Label->FrameSize.Get())) return false;
    TestNotNull(TEXT("상태 아이콘 텍스처"), Label->Image_Stun->GetBrush().GetResourceObject());

    const FVector2D Size = Label->FrameExtent();
    const FVector2D Head(500.0, 320.0);
    const FVector2D Bounds(1280.0, 720.0);
    TArray<FBox2D> Occupied;
    const FVector2D First = FeedbackPosition(Head, Size, Bounds, Occupied);
    Occupied.Emplace(First, First + Size);
    const FVector2D Second = FeedbackPosition(Head, Size, Bounds, Occupied);
    TestFalse(TEXT("같은 지점에 투영된 두 유닛의 체력 표시 분리"), Occupied[0].Intersect(FBox2D(Second, Second + Size)));
    TestTrue(TEXT("화면 왼쪽 위 체력 표시 영역 유지"), FeedbackPosition(FVector2D::ZeroVector, Size, Bounds, Occupied).IsNearlyZero());

    FCombatRoundUnitView Entry;
    Entry.UnitId = 7;
    Entry.HP = 100.f;
    FCombatReport Report;
    Report.Units.SetNum(2);
    auto Hit = [&Report](float Amount, float Absorbed)
    {
        FCombatReportEvent Event;
        Event.Amount = Amount;
        Event.Absorbed = Absorbed;
        Report.Record(0, 1, TEXT("타격"), ECombatReportKind::Damage, Event);
    };
    Hit(20.f, 5.f);
    Label->Present(Entry, &Report.UnitTotals[1], 100.f, 0.f, 0.f);
    TestFalse(TEXT("합류 이전 피해는 다시 띄우지 않음"), Label->HasImpact());
    Hit(12.f, 4.f);
    Entry.HP = 88.f;
    Entry.bStunned = true;
    CombatStatusRules::AddValueStatus(Entry.Statuses, ProjectACombatTags::Status_Burning, 7, CombatStatusRules::FTuning{});
    Label->Present(Entry, &Report.UnitTotals[1], 100.f, 0.f, 0.05f);
    TestTrue(TEXT("피격 직후 강조와 체력 잔상"), Label->ImpactPulse->GetRenderOpacity() > 0.f && Label->Trail == 1.f);
    TestEqual(TEXT("실제 피해"), Label->Text_Damage->GetText().ToString(), FString(TEXT("−12")));
    TestEqual(TEXT("보호막 흡수량"), Label->Text_Absorb->GetText().ToString(), FString(TEXT("흡수 4")));
    TestTrue(TEXT("기절 표시"), Label->Image_Stun->GetVisibility() == ESlateVisibility::HitTestInvisible);
    TestEqual(TEXT("화상 수치"), Label->Text_Burn->GetText().ToString(), FString(TEXT("7")));
    TestTrue(TEXT("없는 상태 숨김"), Label->Text_Poison->GetParent()->GetVisibility() == ESlateVisibility::Collapsed);
    Hit(3.f, 0.f);
    Entry.HP = 85.f;
    Label->Present(Entry, &Report.UnitTotals[1], 100.f, 0.f, 0.05f);
    TestEqual(TEXT("근접한 타격 합산"), Label->Text_Damage->GetText().ToString(), FString(TEXT("−15")));
    Entry.HP = 100.f;
    Entry.Statuses.Reset();
    Entry.bStunned = false;
    Label->Present(Entry, &Report.UnitTotals[1], 100.f, 15.f, 1.f);
    TestFalse(TEXT("회복이나 보호막 획득으로 피해가 다시 뜨지 않음"), Label->HasImpact());
    TestTrue(TEXT("상태 해제 시 아이콘 숨김"), Label->StatusPanel->GetVisibility() == ESlateVisibility::Collapsed);
    TestEqual(TEXT("보호막 표시"), Label->Text_Ward->GetText().ToString(), FString(TEXT("보호막 15")));
    Hit(0.f, 8.f);
    Label->Present(Entry, &Report.UnitTotals[1], 100.f, 7.f, 0.05f);
    TestEqual(TEXT("완전 흡수"), Label->Text_Absorb->GetText().ToString(), FString(TEXT("흡수 8")));
    TestTrue(TEXT("완전 흡수 시 피해 숫자 숨김"), Label->Text_Damage->GetParent()->GetVisibility() == ESlateVisibility::Collapsed);
    Hit(100.f, 7.f);
    Entry.HP = 0.f;
    Label->Present(Entry, &Report.UnitTotals[1], 100.f, 0.f, 0.3f);
    TestTrue(TEXT("사망 시 마지막 타격만 유지"), Label->HasImpact() && Label->Plate->GetVisibility() == ESlateVisibility::Collapsed);
    ++Entry.UnitId;
    Entry.HP = 100.f;
    Label->Present(Entry, &Report.UnitTotals[1], 100.f, 0.f, 0.f);
    TestFalse(TEXT("같은 슬롯의 다른 유닛에 타격 이월 방지"), Label->HasImpact());
    return true;
}
#endif
