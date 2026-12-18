#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetTree.h"
#include "WidgetBlueprint.h"
#include "Components/Image.h"
#include "Components/Widget.h"
#include "Engine/Texture2D.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UI/Theme/JourneyUIStyle.h"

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
        TEXT("InventoryWidget"), TEXT("EncounterResultWidget"), TEXT("RunEncounterWidget")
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
