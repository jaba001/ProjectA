#include "UI/Debug/CombatUnitHealthDebugWidget.h"

#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Combat/Round/CombatRoundCoordinator.h"
#include "Components/CapsuleComponent.h"
#include "Controller/CombatRoundPlayerController.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif
#include "Rendering/DrawElementTypes.h"
#include "Rendering/SlateRenderer.h"
#include "Slate/SGameLayerManager.h"
#include "Styling/CoreStyle.h"
#include "Unit/UnitBase.h"

namespace
{
    TAutoConsoleVariable<int32> CVarDebugUnitHP(TEXT("projecta.Debug.UnitHP"), 0, TEXT("유닛 위 전투 표시를 개발용 체력 표시로 교체합니다. 0은 기본 표시, 1은 개발용 표시입니다."), ECVF_Cheat);
}

bool UCombatUnitHealthDebugWidget::FHealthLabel::Update(float HP, float MaxHP, float Shield, int32 Seal)
{
    if (LastHP == HP && LastMaxHP == MaxHP
        && LastShield == Shield && LastSeal == Seal) return false;
    LastHP = HP;
    LastMaxHP = MaxHP;
    LastShield = Shield;
    LastSeal = Seal;
    FNumberFormattingOptions Numbers;
    Numbers.SetUseGrouping(false).SetMinimumFractionalDigits(0).SetMaximumFractionalDigits(1);
    Text = FString::Printf(TEXT("HP %s / %s"), *FText::AsNumber(HP, &Numbers).ToString(), *FText::AsNumber(MaxHP, &Numbers).ToString());
    if (Shield > 0.f) Text += FString::Printf(TEXT("  보호막 %s"), *FText::AsNumber(Shield, &Numbers).ToString());
    if (Seal > 0) Text += FString::Printf(TEXT("  고치 %d초"), Seal);
    return true;
}
#endif

bool UCombatUnitHealthDebugWidget::IsDisplayEnabled()
{
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
    return CVarDebugUnitHP.GetValueOnGameThread() != 0;
#else
    return false;
#endif
}

void UCombatUnitHealthDebugWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetVisibility(ESlateVisibility::HitTestInvisible);
    SetClipping(EWidgetClipping::ClipToBounds);
    ForceVolatile(true);
}

int32 UCombatUnitHealthDebugWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    const int32 BaseLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
    if (!IsDisplayEnabled() || !FSlateApplication::IsInitialized()) return BaseLayer;
    const ACombatRoundPlayerController* Controller = Cast<ACombatRoundPlayerController>(GetOwningPlayer());
    const ACombatRoundCoordinator* Coordinator = Controller ? Controller->GetRoundCoordinator() : nullptr;
    if (!IsValid(Coordinator) || !Controller->IsLocalController()) return BaseLayer;
    const UGameViewportClient* Viewport = Controller->GetWorld()->GetGameViewport();
    const TSharedPtr<IGameLayerManager> LayerManager = Viewport ? Viewport->GetGameLayerManager() : nullptr;
    if (!LayerManager.IsValid()) return BaseLayer;
    FVector2D ViewportSize;
    Viewport->GetViewportSize(ViewportSize);
    const FGeometry ViewportPaintGeometry = LayerManager->GetViewportWidgetHostPaintGeometry();
    if (ViewportSize.X <= 0.0 || ViewportSize.Y <= 0.0 || ViewportPaintGeometry.GetLocalSize().X <= 0.0 || ViewportPaintGeometry.GetLocalSize().Y <= 0.0) return BaseLayer;
    const FVector2D Bounds = AllottedGeometry.GetLocalSize();
    if (Bounds.X <= 0.0 || Bounds.Y <= 0.0) return BaseLayer;
    const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 13);
    const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
    static const FSlateRoundedBoxBrush Background(FLinearColor::White, 5.f);
    const FSlateBrush* BarBrush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
    // Cache only numeric content by roster position. Reproject and resolve overlap for every frame.
    // 명단 순서별로 수치 표시만 보관하고 화면 위치와 겹침은 매 프레임 다시 계산합니다.
    const TArray<FCombatRoundUnitView>& Units = Coordinator->GetView().Units;
    if (!(LabelFont == Font))
    {
        Labels.Reset();
        LabelFont = Font;
    }
    Labels.SetNum(Units.Num(), EAllowShrinking::No);
    TArray<FBox2D, TInlineAllocator<16>> Occupied;
    for (int32 Index = 0; Index < Units.Num(); ++Index)
    {
        const FCombatRoundUnitView& Entry = Units[Index];
        const AUnitBase* Unit = Entry.Unit;
        if (!IsValid(Unit) || !Unit->IsUnitAlive() || Unit->IsActorBeingDestroyed() || Unit->IsHidden()) continue;
        const UAS_Unit* Attributes = Unit->GetAttributeSet();
        const UCapsuleComponent* Capsule = Unit->GetCapsuleComponent();
        if (!IsValid(Attributes) || !IsValid(Capsule) || !FMath::IsFinite(Attributes->GetHP()) || !FMath::IsFinite(Attributes->GetMaxHP()) || Attributes->GetMaxHP() <= 0.f) continue;
        const float HP = FMath::Max(0.f, Attributes->GetHP());
        const float MaxHP = Attributes->GetMaxHP();
        const FVector Anchor = Capsule->GetComponentLocation() + FVector(0.f, 0.f, Capsule->GetScaledCapsuleHalfHeight() + 24.f);
        FVector2D ScreenPosition;
        if (Anchor.ContainsNaN() || !Controller->ProjectWorldLocationToScreen(Anchor, ScreenPosition, false)) continue;
        // Keep both geometries in paint space so desktop window offsets are not added to the draw position.
        // 두 지오메트리를 그리기 좌표 공간으로 유지하여 데스크톱 창 위치가 그리기 위치에 더해지지 않게 합니다.
        const FVector2D ViewportPosition = ViewportPaintGeometry.GetLocalSize() * (ScreenPosition / ViewportSize);
        const FVector2D Position = AllottedGeometry.AbsoluteToLocal(ViewportPaintGeometry.LocalToAbsolute(ViewportPosition));
        if (Position.ContainsNaN() || Position.X < 0.0 || Position.Y < 0.0 || Position.X > Bounds.X || Position.Y > Bounds.Y) continue;
        FHealthLabel& Label = Labels[Index];
        if (Label.Update(HP, MaxHP, Attributes->GetShield(), Entry.SealSeconds)) Label.TextSize = FontMeasure->Measure(Label.Text, Font);
        const FVector2D TextSize = Label.TextSize;
        const FVector2D PanelSize(FMath::Max(116.0, TextSize.X + 16.0), TextSize.Y + 19.0);
        const double Left = FMath::Clamp(Position.X - PanelSize.X * 0.5, 0.0, FMath::Max(0.0, Bounds.X - PanelSize.X));
        const double LastTop = FMath::Max(0.0, Bounds.Y - PanelSize.Y);
        const double Top = FMath::Clamp(Position.Y - PanelSize.Y, 0.0, LastTop);
        FVector2D PanelPosition(Left, Top);
        // Find the nearest free row when the camera projects units onto each other.
        // 카메라 시점에서 유닛이 겹치면 가장 가까운 빈 줄에 체력을 표시합니다.
        const double Step = PanelSize.Y + 4.0;
        for (int32 Try = 0; Try <= Occupied.Num() * 2; ++Try)
        {
            const double Y = Top + (Try % 2 == 0 ? 1 : -1) * ((Try + 1) / 2) * Step;
            if (Y < 0.0 || Y > LastTop) continue;
            const FVector2D Candidate(Left, Y);
            const FBox2D Area(Candidate, Candidate + PanelSize);
            if (Occupied.ContainsByPredicate([&Area](const FBox2D& Other) { return Area.Intersect(Other); })) continue;
            PanelPosition = Candidate;
            break;
        }
        Occupied.Emplace(PanelPosition, PanelPosition + PanelSize);
        const FLinearColor TeamColor = Entry.bEnemy ? FLinearColor(1.f, 0.36f, 0.16f) : FLinearColor(0.18f, 0.85f, 0.64f);
        const FVector2D BarPosition = PanelPosition + FVector2D(8.0, PanelSize.Y - 10.0);
        const FVector2D BarSize(PanelSize.X - 16.0, 4.0);
        FSlateDrawElement::MakeBox(OutDrawElements, BaseLayer + 1, AllottedGeometry.ToPaintGeometry(PanelSize, FSlateLayoutTransform(PanelPosition)), &Background, ESlateDrawEffect::None, FLinearColor(0.008f, 0.012f, 0.02f, 0.92f));
        FSlateDrawElement::MakeBox(OutDrawElements, BaseLayer + 2, AllottedGeometry.ToPaintGeometry(BarSize, FSlateLayoutTransform(BarPosition)), BarBrush, ESlateDrawEffect::None, FLinearColor(0.12f, 0.14f, 0.17f));
        const float Fraction = FMath::Clamp(HP / MaxHP, 0.f, 1.f);
        if (Fraction > 0.f) FSlateDrawElement::MakeBox(OutDrawElements, BaseLayer + 3, AllottedGeometry.ToPaintGeometry(FVector2D(BarSize.X * Fraction, BarSize.Y), FSlateLayoutTransform(BarPosition)), BarBrush, ESlateDrawEffect::None, TeamColor);
        const FVector2D TextPosition = PanelPosition + FVector2D((PanelSize.X - TextSize.X) * 0.5, 4.0);
        FSlateDrawElement::MakeText(OutDrawElements, BaseLayer + 3, AllottedGeometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(TextPosition)), Label.Text, Font,
            ESlateDrawEffect::None, HP > 0.f ? FLinearColor::White : FLinearColor(1.f, 0.45f, 0.4f));
    }
    return BaseLayer + 3;
#else
    return BaseLayer;
#endif
}

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING && !UE_BUILD_TEST
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatHealthLabelTest, "ProjectA.UI.Combat.HealthLabel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatHealthLabelTest::RunTest(const FString& Parameters)
{
    UCombatUnitHealthDebugWidget::FHealthLabel Label;
    TestTrue(TEXT("첫 표시"), Label.Update(100.f, 100.f, 0.f));
    TestFalse(TEXT("수치가 그대로면 문자열과 크기를 재사용"), Label.Update(100.f, 100.f, 0.f));
    TestTrue(TEXT("피격 후 체력 갱신"), Label.Update(80.f, 100.f, 0.f));
    TestTrue(TEXT("최대 체력만 바뀌어도 갱신"), Label.Update(80.f, 120.f, 0.f));
    TestTrue(TEXT("보호막만 바뀌어도 갱신"), Label.Update(80.f, 120.f, 12.f));
    TestEqual(TEXT("현재 체력과 최대 체력 및 보호막 표시"), Label.Text, FString(TEXT("HP 80 / 120  보호막 12")));
    TestTrue(TEXT("보호막 소진"), Label.Update(80.f, 120.f, 0.f));
    TestEqual(TEXT("소진된 보호막 문구 제거"), Label.Text, FString(TEXT("HP 80 / 120")));
    return true;
}
#endif
