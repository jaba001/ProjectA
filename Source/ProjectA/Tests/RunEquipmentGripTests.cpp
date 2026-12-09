#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Game/Run/RunEquipmentCatalog.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunEquipmentAssetGripTest, "ProjectA.Run.Equipment.AssetGrips", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunEquipmentAssetGripTest::RunTest(const FString& Parameters)
{
    const URunEquipmentCatalog& Catalog = URunEquipmentCatalog::Get();
    const FRunEquipmentProfile* Dagger = Catalog.Profiles.FindByPredicate([](const FRunEquipmentProfile& Profile) { return Profile.ProfileId == TEXT("Dagger"); });
    if (!TestNotNull(TEXT("The dagger profile exists"), Dagger)) return false;
    const FGameplayTag Main = URunEquipmentCatalog::GetWeaponSlot(0);
    const FGameplayTag Off = URunEquipmentCatalog::GetWeaponSlot(1);
    const FSoftObjectPath Knife(TEXT("/Game/Adventures_Pack/Mesh/Adventure_01/Mesh_UE4/Separate/SM_Adventure_01_Knife.SM_Adventure_01_Knife"));
    FName MainSocket, OffSocket, GeneralSocket;
    FTransform MainGrip, OffGrip, GeneralGrip;
    bool bFollow = false;
    TestTrue(TEXT("An asset grip resolves for the main hand"), URunEquipmentCatalog::GetAttachment(*Dagger, Knife, Main, MainSocket, MainGrip, bFollow) && MainSocket == TEXT("hand_r"));
    TestTrue(TEXT("An asset grip resolves for the off hand"), URunEquipmentCatalog::GetAttachment(*Dagger, Knife, Off, OffSocket, OffGrip, bFollow) && OffSocket == TEXT("hand_l"));
    TestTrue(TEXT("The asset grip moves the weapon away from the wrist"), MainGrip.GetTranslation().Size() > 1.0);
    TestTrue(TEXT("The off-hand grip mirrors the main-hand offset because hand_l negates every hand_r axis"), MainGrip.GetTranslation().Equals(-OffGrip.GetTranslation(), 0.01));
    TestTrue(TEXT("Items without an asset grip keep the general socket grip"), URunEquipmentCatalog::GetAttachment(*Dagger, FSoftObjectPath(TEXT("/Game/Other/SM_Other.SM_Other")), Main, GeneralSocket, GeneralGrip, bFollow) && GeneralSocket == TEXT("hand_r") && GeneralGrip.Equals(FTransform::Identity));
    TestTrue(TEXT("The asset-free lookup ignores asset grips"), URunEquipmentCatalog::GetAttachment(*Dagger, Main, GeneralSocket, GeneralGrip) && GeneralGrip.Equals(FTransform::Identity));
    return true;
}

#endif
