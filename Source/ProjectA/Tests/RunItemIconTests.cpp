#if WITH_DEV_AUTOMATION_TESTS

#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Game/Run/RunItemCatalog.h"
#include "Misc/AutomationTest.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Gameplay/WheatShopArt.h"
#include "UI/Theme/DemonicUITheme.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemIconCatalogTest, "ProjectA.UI.ItemIcons.Catalog", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemIconCatalogTest::RunTest(const FString& Parameters)
{
    TArray<FRunItemDefinition> Items;
    FText Error;
    if (!RunItemCatalog::Load(Items, nullptr, Error))
    {
        AddError(Error.ToString());
        return false;
    }
    if (!TestFalse(TEXT("The item catalog has entries"), Items.IsEmpty())) return false;
    TStrongObjectPtr<UImage> Image(NewObject<UImage>());
    TSet<FName> Textures;
    for (const FRunItemDefinition& Item : Items)
    {
        const FString Id = Item.ItemId.ToString();
        RunItemPresentation::SetItemIcon(Image.Get(), Item);
        const FSlateBrush& Brush = Image->GetBrush();
        const UTexture2D* Texture = Cast<UTexture2D>(Brush.GetResourceObject());
        if (!TestNotNull(*Id, Texture)) continue;
        TestEqual(*Id, Texture->GetPathName(), FString::Printf(TEXT("/Game/User_JeHoon/UI/Shared/ItemIcons/T_Item_%s.T_Item_%s"), *Id, *Id));
        Textures.Add(Texture->GetFName());
        const FVector2f Size = Brush.GetImageSize();
        TestTrue(*Id, Size == FVector2f(44.f, 44.f));
        TestTrue(*Id, Image->GetColorAndOpacity().Equals(FLinearColor::White));
#if WITH_EDITORONLY_DATA
        TestTrue(*Id, Texture->Source.GetSizeX() == Texture->Source.GetSizeY() && Texture->Source.GetSizeX() >= 44);
#endif
    }
    TestEqual(TEXT("Each item has its own texture"), Textures.Num(), Items.Num());
    AddInfo(FString::Printf(TEXT("아이템 %d종에 텍스처 %d개 연결"), Items.Num(), Textures.Num()));

    // A recycled equipment slot must display the whole illustration between two empty atlas tiles.
    // 장비 슬롯을 재사용할 때 빈칸 시트 사이에 표시되는 일러스트는 전체 영역을 사용해야 합니다.
    WheatShopArt::SetEmptyIcon(Image.Get(), TEXT("Weapon"));
    const FBox2f EmptyRegion = Image->GetBrush().GetUVRegion();
    TestTrue(TEXT("The empty slot uses an atlas tile"), EmptyRegion.bIsValid);
    Image->SetColorAndOpacity(FLinearColor::Black);
    WheatShopArt::SetIcon(Image.Get(), Items[0]);
    const FBox2f FilledRegion = Image->GetBrush().GetUVRegion();
    TestFalse(TEXT("An occupied slot resets the atlas region"), FilledRegion.bIsValid);
    TestTrue(TEXT("The equipment illustration retains its original color"), Image->GetColorAndOpacity().Equals(FLinearColor::White));
    WheatShopArt::SetEmptyIcon(Image.Get(), TEXT("Weapon"));
    TestTrue(TEXT("Unequipping restores the empty tile"), Image->GetBrush().GetUVRegion() == EmptyRegion);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunItemIconFallbackTest, "ProjectA.UI.ItemIcons.Missing", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunItemIconFallbackTest::RunTest(const FString& Parameters)
{
    FRunItemDefinition Missing;
    Missing.ItemId = FName(*(TEXT("MissingIcon_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)));
    Missing.Tags.AddTag(RunItemCatalog::GetHeadTag());
    TStrongObjectPtr<UImage> Image(NewObject<UImage>());
    UDemonicUITheme::Get().SetItemIcon(Image.Get(), Missing.Tags);
    const UObject* Expected = Image->GetBrush().GetResourceObject();
    if (!TestNotNull(TEXT("The helmet category has a fallback illustration"), Expected)) return false;
    WheatShopArt::SetEmptyIcon(Image.Get(), TEXT("Weapon"));
    AddExpectedMessagePlain(Missing.ItemId.ToString(), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
    RunItemPresentation::SetItemIcon(Image.Get(), Missing);
    TestTrue(TEXT("A missing illustration restores the matching category"), Image->GetBrush().GetResourceObject() == Expected);
    RunItemPresentation::SetItemIcon(Image.Get(), Missing);
    WheatShopArt::SetIcon(Image.Get(), Missing);
    const FBox2f Region = Image->GetBrush().GetUVRegion();
    TestTrue(TEXT("A missing wheat shop illustration uses the themed atlas"), Region.bIsValid);
    return true;
}

#endif
