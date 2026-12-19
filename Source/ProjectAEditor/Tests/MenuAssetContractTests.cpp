#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetTree.h"
#include "WidgetBlueprint.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/Widget.h"
#include "Engine/Texture2D.h"
#include "Layout/ArrangedChildren.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UI/Theme/JourneyUIStyle.h"
#include "Widgets/SWidget.h"

namespace
{
    // Measure the authored backdrop through Slate, including the scale and centering of each parent.
    // 부모마다 적용되는 배율과 중앙 정렬까지 포함해 저장된 배경의 실제 배치를 Slate로 측정합니다.
    bool FindIllustration(const FArrangedWidget& Parent, const TSharedRef<SWidget>& Image, FGeometry& OutGeometry)
    {
        if (Parent.Widget == Image)
        {
            OutGeometry = Parent.Geometry;
            return true;
        }
        FArrangedChildren Children(EVisibility::Visible);
        Parent.Widget->ArrangeChildren(Parent.Geometry, Children);
        for (int32 Index = 0; Index < Children.Num(); ++Index)
        {
            if (FindIllustration(Children[Index], Image, OutGeometry)) return true;
        }
        return false;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMenuAssetContractTest, "ProjectA.Menu.AssetContracts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMenuAssetContractTest::RunTest(const FString& Parameters)
{
    const UJourneyUIStyle* Style = LoadObject<UJourneyUIStyle>(nullptr, TEXT("/Game/User_JeHoon/UI/Shared/DA_JourneyStyle.DA_JourneyStyle"));
    if (!TestNotNull(TEXT("Common UI style is available"), Style)) return false;
    TestNotNull(TEXT("Korean heading font is assigned"), Style->HeadingFont.Get());
    TestNotNull(TEXT("Panel texture is assigned"), Style->Panel.GetResourceObject());
    TestNotNull(TEXT("Menu backdrop is assigned"), Style->Backdrop.GetResourceObject());
    TestNotNull(TEXT("Checked indicator is assigned"), Style->Toggle.CheckedImage.GetResourceObject());
    const TCHAR* Screens[] =
    {
        TEXT("MainMenuRootWidget"), TEXT("MainMenuScreenWidget"), TEXT("CharacterCreationWidget"),
        TEXT("InventoryWidget"), TEXT("EncounterResultWidget"), TEXT("RunEncounterWidget"), TEXT("RunMapWidget")
    };
    for (const TCHAR* Name : Screens)
    {
        FString Text;
        const FString SpecPath = FPaths::ProjectDir() / TEXT("Source/ProjectAEditor/UiScaffoldSpecs") / (FString(Name) + TEXT(".json"));
        TSharedPtr<FJsonObject> Spec;
        if (!TestTrue(TEXT("Spec can be read"), FFileHelper::LoadFileToString(Text, *SpecPath) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Spec)))
        {
            return false;
        }
        const FString AssetPath = Spec->GetStringField(TEXT("assetPath")) / Spec->GetStringField(TEXT("blueprintName"));
        UWidgetBlueprint* Blueprint = LoadObject<UWidgetBlueprint>(nullptr, *AssetPath);
        if (!TestNotNull(*AssetPath, Blueprint))
        {
            return false;
        }
        TestTrue(TEXT("Saved Blueprint has compiled successfully"), Blueprint->Status != BS_Error && Blueprint->GeneratedClass != nullptr);
        const FString Screen(Name);
        if (Screen == TEXT("RunMapWidget") || Screen == TEXT("RunEncounterWidget")
            || Screen == TEXT("EncounterResultWidget"))
        {
            UBorder* Matte = Cast<UBorder>(Blueprint->WidgetTree->FindWidget(Screen == TEXT("RunEncounterWidget") ? TEXT("Backdrop") : TEXT("Background")));
            UImage* Image = Cast<UImage>(Blueprint->WidgetTree->FindWidget(TEXT("BackdropImage")));
            if (!TestNotNull(Screen + TEXT(" 배경 영역"), Matte) || !TestNotNull(Screen + TEXT(" 배경 일러스트"), Image)) return false;
            const TSharedRef<SWidget> Root = Matte->TakeWidget();
            Root->SlatePrepass(1.f);
            for (const FVector2D Size : {FVector2D(1024, 768), FVector2D(1360, 780), FVector2D(1920, 1080), FVector2D(2560, 1080)})
            {
                const FString Context = Screen + TEXT(" ") + Size.ToString();
                const FArrangedWidget Bounds(Root, FGeometry::MakeRoot(Size, FSlateLayoutTransform()));
                FGeometry Art;
                if (!TestTrue(Context + TEXT(" 일러스트 표시"), FindIllustration(Bounds, Image->TakeWidget(), Art))) return false;
                const FVector2D Expected = FVector2D(16, 9) * FMath::Min(Size.X / 16.0, Size.Y / 9.0);
                TestTrue(Context + TEXT(" 그림 전체를 16:9로 맞춤"), FVector2D(Art.GetAbsoluteSize()).Equals(Expected, 0.5));
                TestTrue(Context + TEXT(" 중앙 정렬"), FVector2D(Art.GetAbsolutePosition()).Equals((Size - Expected) * 0.5, 0.5));
            }
        }
        if (FCString::Strcmp(Name, TEXT("MainMenuScreenWidget")) == 0)
        {
            const UImage* Logo = Cast<UImage>(Blueprint->WidgetTree->FindWidget(TEXT("Image_Compass")));
            const UTexture2D* Emblem = LoadObject<UTexture2D>(nullptr, TEXT("/Game/User_JeHoon/UI/MainMenu/T_SwordCompass.T_SwordCompass"));
            if (!TestNotNull(TEXT("타이틀 로고"), Logo) || !TestNotNull(TEXT("검과 나침반 텍스처"), Emblem)) return false;
            const FBox2f Region = Logo->GetBrush().GetUVRegion();
            TestTrue(TEXT("메인 메뉴에서 로고 전체 표시"), Logo->GetBrush().GetResourceObject() == Emblem && !Region.bIsValid);
        }
        for (const TSharedPtr<FJsonValue>& Value : Spec->GetArrayField(TEXT("widgets")))
        {
            const TSharedPtr<FJsonObject> Widget = Value->AsObject();
            bool bBind = false;
            if (!Widget->TryGetBoolField(TEXT("bind"), bBind) || !bBind)
            {
                continue;
            }
            const FString WidgetName = Widget->GetStringField(TEXT("name"));
            UWidget* Actual = Blueprint->WidgetTree->FindWidget(FName(*WidgetName));
            if (TestNotNull(*(AssetPath + TEXT(" binding ") + WidgetName), Actual))
            {
                TestEqual(*(WidgetName + TEXT(" widget type")), Actual->GetClass()->GetName(), Widget->GetStringField(TEXT("type")));
            }
        }
    }
    return true;
}

#endif
