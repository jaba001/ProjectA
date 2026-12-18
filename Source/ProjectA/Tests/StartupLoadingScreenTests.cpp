#if WITH_DEV_AUTOMATION_TESTS

#include "AsyncLoadingScreen.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Layout/Children.h"
#include "LoadingScreenSettings.h"
#include "Misc/AutomationTest.h"
#include "UI/Theme/JourneyUIStyle.h"
#include "Widgets/Images/SImage.h"

namespace
{
    bool HasStartupEmblem(SWidget& Widget, const FSlateBrush& Emblem)
    {
        if (Widget.GetType() == TEXT("SImage"))
        {
            const FSlateBrush* Brush = static_cast<SImage&>(Widget).GetImage();
            return Brush && Brush->GetResourceObject() == Emblem.GetResourceObject()
                && static_cast<FBox2f>(Brush->GetUVRegion()) == static_cast<FBox2f>(Emblem.GetUVRegion());
        }
        FChildren* Children = Widget.GetChildren();
        for (int32 Index = 0; Index < Children->Num(); ++Index)
        {
            if (HasStartupEmblem(Children->GetChildAt(Index).Get(), Emblem)) return true;
        }
        return false;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStartupLoadingScreenTest, "ProjectA.Menu.StartupLoadingScreen", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStartupLoadingScreenTest::RunTest(const FString& Parameters)
{
    const ULoadingScreenSettings* Settings = GetDefault<ULoadingScreenSettings>();
    const FALoadingScreenSettings& Screen = Settings->StartupLoadingScreen;
    const FLoadingWidgetSettings& Loading = Screen.LoadingWidget;
    const FCircularThrobberSettings& Ring = Loading.CircularThrobberSettings;
    const UJourneyUIStyle* Style = LoadObject<UJourneyUIStyle>(nullptr, TEXT("/Game/User_JeHoon/UI/Shared/DA_JourneyStyle.DA_JourneyStyle"));
    if (!TestNotNull(TEXT("공통 메뉴 스타일"), Style)) return false;
    TestTrue(TEXT("최초 실행은 배경 일러스트 없이 중앙에 표시"), Screen.Background.Images.IsEmpty() && Screen.Layout == EAsyncLoadingScreenLayout::ALSL_Center);
    TestTrue(TEXT("로딩 완료 시 즉시 닫기"), Screen.bAutoCompleteWhenLoadingCompletes && !Screen.bWaitForManualStop
        && Screen.MinimumLoadingScreenDisplayTime <= 0.f);
    TestTrue(TEXT("제목과 메인 메뉴 글꼴"), !Loading.LoadingText.IsEmpty() && Loading.Appearance.Font.FontObject == Style->HeadingFont.Get());
    TestTrue(TEXT("문장 주위의 회전 표시"), Loading.LoadingIconType == ELoadingIconType::LIT_CircularThrobber && Ring.Period > 0.f
        && Ring.Image.GetResourceObject() == Style->Toggle.CheckedImage.GetResourceObject());
    const UTexture2D* Emblem = LoadObject<UTexture2D>(nullptr, TEXT("/Game/User_JeHoon/UI/MainMenu/T_SwordCompass.T_SwordCompass"));
    if (!TestNotNull(TEXT("검과 나침반 로고"), Emblem)) return false;
    const FBox2f Crest = Ring.CenterImage.GetUVRegion();
    TestTrue(TEXT("중앙 로고는 전체 텍스처 표시"), Ring.CenterImage.GetResourceObject() == Emblem && !Crest.bIsValid);
    TestTrue(TEXT("회전 표시는 선택 표시와 같은 별 영역 사용"), static_cast<FBox2f>(Ring.Image.GetUVRegion()) == static_cast<FBox2f>(Style->Toggle.CheckedImage.GetUVRegion()));
    const TSharedPtr<SWidget> Widget = FAsyncLoadingScreenModule::CreateScreenWidget(Screen);
    TestTrue(TEXT("시작 화면에 문장 표시"), Screen.bShowWidgetOverlay && Widget
        && HasStartupEmblem(*Widget, Ring.CenterImage));
    TestNull(TEXT("일반 이동 화면에 시작 문장 없음"), Settings->DefaultLoadingScreen.LoadingWidget.CircularThrobberSettings.CenterImage.GetResourceObject());
    return true;
}

#endif
