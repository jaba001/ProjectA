#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "Engine/Texture2D.h"
#include "Game/Town/TownLevelSubsystem.h"
#include "Game/Town/TownThemeDataAsset.h"
#include "UI/Gameplay/TownLoadingScreen.h"
#include "Widgets/Images/SImage.h"
#include "Layout/Children.h"
#include "Game/Run/RunEncounterPool.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunTownLayout.h"
#include "Kismet/GameplayStatics.h"
#include "Types/ProjectACsv.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    bool PrepareTownRun(FRunTargetState& State, FText& Error)
    {
        State.SchemaVersion = 1;
        State.EncounterQuery = GetDefault<UTargetRunDefinitionDataAsset>()->EncounterQuery;
        State.Groups = GetDefault<UTargetRunDefinitionDataAsset>()->Groups;
        return RunEncounterPool::Load(State, Error);
    }

    bool HasTownIllustration(SWidget& Widget, const UTexture2D* Texture)
    {
        if (Widget.GetType() == TEXT("SImage"))
        {
            const FSlateBrush* Image = static_cast<SImage&>(Widget).GetImage();
            if (Image && Image->GetResourceObject() == Texture) return true;
        }
        FChildren* Children = Widget.GetChildren();
        for (int32 Index = 0; Index < Children->Num(); ++Index)
        {
            if (HasTownIllustration(Children->GetChildAt(Index).Get(), Texture)) return true;
        }
        return false;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownLoadingTest, "ProjectA.Run.Towns.LoadingIllustrations", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownLoadingTest::RunTest(const FString& Parameters)
{
    FRunTargetState State;
    FText Error;
    if (!TestTrue(TEXT("활성 마을을 읽는다"), PrepareTownRun(State, Error) && RunTownLayout::Load(State, Error))) return false;
    for (const FRunTownDefinition& Town : State.Towns)
    {
        if (!TestNotNull(Town.TownName.ToString() + TEXT(" 테마"), UTownLevelSubsystem::FindTheme(Town.TownTag))) return false;
    }
    TSet<FSoftObjectPath> Images;
    const auto& Themes = GetDefault<UProjectATownSettings>()->Themes;
    for (const auto& Entry : Themes)
    {
        const UTownThemeDataAsset* Theme = Entry.LoadSynchronous();
        const FString Name = Entry.GetAssetName();
        if (!TestNotNull(Name + TEXT(" 테마"), Theme)) return false;
        TestTrue(Name + TEXT(" 선택 카드 중심점"), FMath::IsWithinInclusive(Theme->ChoiceFocusX, 0.f, 1.f));
        FString Key = Theme->Level.GetAssetName();
        if (!TestTrue(Name + TEXT(" 레벨 이름"), Key.RemoveFromStart(TEXT("Town_")))) return false;
        const FSoftObjectPath Path = Theme->LoadingIllustration.ToSoftObjectPath();
        TestEqual(Name + TEXT(" 도착지 레벨에 맞는 그림"), Path.GetLongPackageName(), TEXT("/Game/User_JeHoon/UI/Loading/Towns/T_Loading_") + Key);
        Images.Add(Path);
        const TSharedPtr<SWidget> Widget = FTownLoadingScreen::CreateWidget(Theme->TownTag);
        const UTexture2D* Texture = Theme->LoadingIllustration.Get();
        if (!TestNotNull(Name + TEXT(" 텍스처"), Texture)) return false;
        TestTrue(Name + TEXT(" 로딩 배경"), Widget && HasTownIllustration(*Widget, Texture));
        TestTrue(Name + TEXT(" 원본 색상 및 UI 설정"), Texture->SRGB && Texture->LODGroup == TEXTUREGROUP_UI
            && Texture->NeverStream);
    }
    TestEqual(TEXT("등록한 마을마다 고유한 그림을 표시한다"), Images.Num(), Themes.Num());
    AddInfo(FString::Printf(TEXT("도착지 그림 %d종 확인"), Images.Num()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownPhaseTest, "ProjectA.Run.Towns.PhasesAndWeights", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownPhaseTest::RunTest(const FString& Parameters)
{
    FRunTargetState State;
    FText Error;
    if (!TestTrue(TEXT("새 런에 마을 설정을 적용한다"), PrepareTownRun(State, Error) && RunTownLayout::Load(State, Error))) return false;
    FRunTargetState Choice = State;
    Choice.TownSelectionVersion = 2;
    TArray<FGameplayTag> Offers;
    const FGameplayTag Harbor = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.PirateHarbor"));
    for (int32 Seed = 0; Seed < 100; ++Seed)
    {
        Choice.EncounterSeed = Seed;
        if (!TestTrue(TEXT("첫 선택지는 세 곳"), RunTownLayout::DrawDestinations(Choice, 2, Offers) && Offers.Num() == 3)) return false;
        if (Offers.Contains(Harbor)) break;
    }
    if (!TestTrue(TEXT("피오르 항구가 후보로 등장"), Offers.Contains(Harbor))) return false;
    FRunTownDestination& Route = Choice.Destinations.AddDefaulted_GetRef();
    Route.Candidates = Offers;
    Route.Selected = Harbor;
    if (!TestTrue(TEXT("항구에서만 아홉 곳 제시"), RunTownLayout::DrawDestinations(Choice, 4, Offers) && Offers.Num() == 9)) return false;
    TSet<FGameplayTag> Unique;
    for (const FGameplayTag Tag : Offers) Unique.Add(Tag);
    TestTrue(TEXT("후보 중복 및 방문지 제외"), Unique.Num() == 9 && !Unique.Contains(Harbor));
    Choice.Destinations.AddDefaulted_GetRef().Selected = Offers.Last();
    if (!TestTrue(TEXT("항구를 떠난 다음은 다시 세 곳"), RunTownLayout::DrawDestinations(Choice, 6, Offers) && Offers.Num() == 3)) return false;
    const FGameplayTag Start = FGameplayTag::RequestGameplayTag(TEXT("Town.Visit.Start"));
    const FGameplayTag Early = FGameplayTag::RequestGameplayTag(TEXT("Town.Visit.Early"));
    const FGameplayTag Middle = FGameplayTag::RequestGameplayTag(TEXT("Town.Visit.Middle"));
    const FGameplayTag Late = FGameplayTag::RequestGameplayTag(TEXT("Town.Visit.Late"));
    const FGameplayTag Expected[] = {Start, Early, Early, Early, Middle, Middle, Middle, Middle, Late, Late, Late, Late};
    const TSet<FName> Rare = {TEXT("Town_PopupBook"), TEXT("Town_SkyIsland"), TEXT("Town_TreasureChest")};
    TMap<FName, int32> Hits;
    static_assert(UE_ARRAY_COUNT(Expected) == FRunTargetState::MaxBaseTiers);
    // Losing two PvPs reaches every town a Run without bonus lives can visit.
    // PvP에서 두 번 지면 추가 목숨이 없는 Run이 갈 수 있는 모든 마을을 방문합니다.
    State.LostCombats = {1, 3};
    constexpr int32 SeedCount = 4096;
    int32 RareRuns = 0;
    for (int32 Seed = 0; Seed < SeedCount; ++Seed)
    {
        State.EncounterSeed = Seed;
        TSet<FName> Seen;
        bool bFoundRare = false;
        for (int32 Visit = 0; Visit < UE_ARRAY_COUNT(Expected); ++Visit)
        {
            const FRunTownDefinition* Town = RunTownLayout::SelectTown(State, Visit * 2);
            if (!Town || !Town->VisitTags.HasTagExact(Expected[Visit])) return TestTrue(TEXT("방문 순서와 등장 구간이 일치한다"), false);
            if (Seen.Contains(Town->TownId)) return TestTrue(TEXT("같은 런에서 최대 12곳을 중복 없이 방문한다"), false);
            if (Seed < 16 && RunTownLayout::SelectTown(State, Visit * 2 + 1) != Town) return TestTrue(TEXT("퀘스트 전후에 같은 마을을 방문한다"), false);
            Seen.Add(Town->TownId);
            ++Hits.FindOrAdd(Town->TownId);
            bFoundRare |= Rare.Contains(Town->TownId);
        }
        RareRuns += bFoundRare;
    }
    const FRunTownDefinition* First = RunTownLayout::SelectTown(State, 0);
    TestTrue(TEXT("첫 방문은 황금밀밭으로 고정한다"), First && First->TownTag == RunTownLayout::GetBasicTownTag());
    TestEqual(TEXT("황금밀밭을 매 런 한 번 방문한다"), Hits.FindRef(TEXT("Town_Basic")), SeedCount);
    TestEqual(TEXT("활성 마을은 모두 도달할 수 있다"), Hits.Num(), State.Towns.Num());
    int32 HighestRare = 0;
    int32 LowestRegular = SeedCount;
    for (const FRunTownDefinition& Town : State.Towns)
    {
        const int32 Count = Hits.FindRef(Town.TownId);
        if (Rare.Contains(Town.TownId))
        {
            HighestRare = FMath::Max(HighestRare, Count);
            AddInfo(FString::Printf(TEXT("%s 방문 %d/%d"), *Town.TownName.ToString(), Count, SeedCount));
        }
        else LowestRegular = FMath::Min(LowestRegular, Count);
    }
    AddInfo(FString::Printf(TEXT("희귀 마을을 한 번 이상 방문한 런 %d/%d"), RareRuns, SeedCount));
    TestTrue(TEXT("공유 구간 수를 고려해도 각 희귀 마을을 일반 마을보다 드물게 만난다"), HighestRare < LowestRegular);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownReplayTest, "ProjectA.Run.Towns.SavedAndExtendedRoute", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownReplayTest::RunTest(const FString& Parameters)
{
    TStrongObjectPtr<URunSaveGame> Save(NewObject<URunSaveGame>());
    FRunTargetState& State = Save->TargetRun;
    FText Error;
    if (!TestTrue(TEXT("저장할 마을 설정을 읽는다"), PrepareTownRun(State, Error) && RunTownLayout::Load(State, Error))) return false;
    State.EncounterSeed = 731;
    State.BonusLives = 22;
    for (int32 Loss = 0; Loss < 24; ++Loss) State.LostCombats.Add(2 * Loss + 1);
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("구간 태그와 가중치를 저장한다"), UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes))) return false;
    TStrongObjectPtr<URunSaveGame> Copy(Cast<URunSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (!Copy || !RunTownLayout::Validate(Copy->TargetRun, Error)) return TestTrue(TEXT("저장된 마을 정책을 다시 읽는다"), false);
    TestEqual(TEXT("새 런의 구간 정책을 유지한다"), Copy->TargetRun.TownSelectionVersion, 1);
    const FGameplayTag Late = FGameplayTag::RequestGameplayTag(TEXT("Town.Visit.Late"));
    TSet<FName> UnseenLate;
    for (const FRunTownDefinition& Town : State.Towns) if (Town.VisitTags.HasTagExact(Late)) UnseenLate.Add(Town.TownId);
    for (int32 Index = 0; Index < State.GetRouteNodeCount(); Index += 2)
    {
        const FRunTownDefinition* Town = RunTownLayout::SelectTown(State, Index);
        const FRunTownDefinition* Restored = RunTownLayout::SelectTown(Copy->TargetRun, Index);
        if (!Town || !Restored) return TestTrue(TEXT("추가 구간에도 방문할 마을이 있다"), false);
        TestEqual(TEXT("저장 전후의 방문 순서가 같다"), Restored->TownId, Town->TownId);
        if (Index >= 16)
        {
            TestTrue(TEXT("9구간부터 추가 구간까지 후반 후보만 방문한다"), Town->VisitTags.HasTagExact(Late));
            TestTrue(TEXT("남은 후반 후보를 소진하기 전에 재방문하지 않는다"), UnseenLate.IsEmpty() || UnseenLate.Contains(Town->TownId));
        }
        UnseenLate.Remove(Town->TownId);
    }
    TestTrue(TEXT("후반 후보를 소진한 뒤에도 추첨이 이어진다"), UnseenLate.IsEmpty());

    // Known sequence from three equal weights and the original independent draw.
    // 기존 독립 추첨에서 가중치가 같은 세 마을과 해당 시드로 나오는 순서를 확인합니다.
    State.Towns.SetNum(3);
    State.TownSelectionVersion = 0;
    for (FRunTownDefinition& Town : State.Towns)
    {
        Town.VisitTags.Reset();
        Town.Weight = 1.0f;
    }
    TestTrue(TEXT("구간 태그가 없는 이전 정책도 유효하다"), RunTownLayout::Validate(State, Error));
    const int32 Expected[] = {2, 0, 2, 0, 2, 0, 0, 1, 0, 2};
    for (int32 Visit = 0; Visit < UE_ARRAY_COUNT(Expected); ++Visit)
    {
        TestTrue(TEXT("이전 저장 런의 추첨 순서를 유지한다"), RunTownLayout::SelectTown(State, Visit * 2) == &State.Towns[Expected[Visit]]);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunTownCatalogTest, "ProjectA.Run.Towns.InvalidCatalog", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunTownCatalogTest::RunTest(const FString& Parameters)
{
    FRunTargetState State;
    FText Error;
    FString Csv;
    if (!PrepareTownRun(State, Error) || !ProjectACsv::LoadDataCatalog(TEXT("TOWNS.csv"), Csv)) return TestTrue(TEXT("마을 원본을 읽는다"), false);
    auto Reject = [&](const TCHAR* Description, const TCHAR* Before, const TCHAR* After)
    {
        FString Broken = Csv.Replace(Before, After, ESearchCase::CaseSensitive);
        TestFalse(Description, RunTownLayout::LoadFromString(MoveTemp(Broken), State, Error));
        TestTrue(TEXT("실패한 로드는 런의 마을 정책을 바꾸지 않는다"), State.Towns.IsEmpty() && State.TownSelectionVersion == 0);
    };
    Reject(TEXT("첫 마을 누락"), TEXT("Town.Visit.Start"), TEXT("Town.Visit.Early"));
    Reject(TEXT("첫 마을 중복"), TEXT("\"Town.Visit.Middle\""), TEXT("\"Town.Visit.Start\""));
    Reject(TEXT("첫 마을과 일반 구간 혼합"), TEXT("Town.Visit.Start"), TEXT("Town.Visit.Start|Town.Visit.Late"));
    Reject(TEXT("잘못된 구간 태그 종류"), TEXT("Town.Visit.Start"), TEXT("Town.Theme.Basic"));
    Reject(TEXT("같은 구간을 두 번 등록"), TEXT("Town.Visit.Late"), TEXT("Town.Visit.Late|Town.Visit.Late"));
    if (!TestTrue(TEXT("정상 설정은 로드할 수 있다"), RunTownLayout::LoadFromString(MoveTemp(Csv), State, Error))) return false;
    const FGameplayTag Late = FGameplayTag::RequestGameplayTag(TEXT("Town.Visit.Late"));
    FRunTownDefinition& Last = State.Towns.Last();
    const FGameplayTagContainer OriginalTags = Last.Slots.Last().EncounterTags;
    Last.Slots.Last().EncounterTags = FGameplayTagContainer(Late);
    TestFalse(TEXT("마지막 마을의 마지막 슬롯만 후보가 없어도 거절한다"), RunTownLayout::Validate(State, Error));
    Last.Slots.Last().EncounterTags = OriginalTags;
    const float Weight = Last.Weight;
    Last.Weight = 0.0f;
    TestFalse(TEXT("슬롯이 같아도 각 마을의 가중치를 확인한다"), RunTownLayout::Validate(State, Error));
    Last.Weight = Weight;
    TestTrue(TEXT("슬롯과 가중치를 복구하면 다시 검증한다"), RunTownLayout::Validate(State, Error));
    State.Towns.RemoveAll([Late](const FRunTownDefinition& Town) { return Town.VisitTags.HasTagExact(Late) && Town.VisitTags.Num() == 1; });
    TestTrue(TEXT("후반 전용 마을 없이 공통 후보만으로도 방문 가능하다"), RunTownLayout::Validate(State, Error));
    State.Towns.RemoveAll([Late](const FRunTownDefinition& Town) { return Town.VisitTags.HasTagExact(Late) && Town.VisitTags.Num() == 2; });
    TestFalse(TEXT("이전 구간에서 공통 후보를 소진할 수 있는 설정을 거부한다"), RunTownLayout::Validate(State, Error));
    return true;
}

#endif
