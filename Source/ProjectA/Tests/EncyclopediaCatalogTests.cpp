#include "Misc/AutomationTest.h"
#include "Combat/Round/CombatAIPlanning.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatStatusSettings.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Game/Run/RunWeaponActives.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "Game/Run/TargetRunTypes.h"
#include "UI/MainMenu/EncyclopediaCatalog.h"
#include "UI/Theme/SkillIconSet.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "Widgets/IToolTip.h"
#include "Widgets/SWidget.h"
#include "Layout/Children.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStatusInlineIconsTest, "ProjectA.UI.Encyclopedia.InlineStatusIcons", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStatusInlineIconsTest::RunTest(const FString& Parameters)
{
    UProjectATextBlock* Text = NewObject<UProjectATextBlock>();
    Text->EnableStatusIcons();
    const FString Original = TEXT("적중 시 화상 5·중독 3, 출혈과 냉각을 부여.\n스턴 & 감전 < 10, 잡화상점");
    Text->SetText(FText::FromString(Original));
    const auto Widget = Text->TakeWidget();
    Widget->SlatePrepass(1.f);
    TestEqual(TEXT("검색용 원문 보존"), Text->GetText().ToString(), Original);
    FChildren* Children = Widget->GetChildren();
    if (!TestEqual(TEXT("문장에 상태이상 아이콘 여섯 개 표시"), Children->Num(), 6)) return false;
    TArray<FBox2D> Regions;
    for (const FString Name : {TEXT("화상"), TEXT("중독"), TEXT("출혈"), TEXT("냉각"), TEXT("스턴"), TEXT("감전")})
    {
        const auto Child = Children->GetChildAt(Regions.Num());
        const auto Tooltip = Child->GetToolTip();
        TestTrue(Name + TEXT(" 아이콘 호버 가능"), Child->GetVisibility().IsHitTestVisible()
            && Tooltip.IsValid()
            && !Tooltip->IsEmpty());
        TestTrue(Name + TEXT(" 백과사전 설명 연결"), EncyclopediaCatalog::StatusDescription(Name).ToString().StartsWith(Name + TEXT("\n")));
        FSlateBrush Brush;
        if (!TestTrue(Name + TEXT(" 텍스처 로드"), UProjectATextBlock::MakeStatusBrush(Name, 24.f, Brush))) return false;
        TestFalse(Name + TEXT(" 고유 아이콘 영역"), Regions.Contains(Brush.GetUVRegion()));
        Regions.Add(Brush.GetUVRegion());
    }
    Text->SetText(FText::FromString(TEXT("일반 공격")));
    Widget->SlatePrepass(1.f);
    TestEqual(TEXT("설명 교체 시 이전 아이콘 제거"), Widget->GetChildren()->Num(), 0);

    UTextBlock* Help = NewObject<UTextBlock>();
    UProjectATextBlock* Item = NewObject<UProjectATextBlock>();
    Item->EnableStatusIcons(Help);
    Item->SetText(FText::FromString(TEXT("피격 시 냉각 2")));
    const auto Panel = Item->TakeWidget();
    Panel->SlatePrepass(1.f);
    if (!TestEqual(TEXT("아이템 설명의 냉각 아이콘"), Panel->GetChildren()->Num(), 1)) return false;
    const auto Icon = Panel->GetChildren()->GetChildAt(0);
    Icon->OnMouseEnter(FGeometry(), FPointerEvent());
    TestTrue(TEXT("아이콘 진입 시 패널에서 냉각 효과 표시"), Help->GetText().ToString().StartsWith(TEXT("냉각\n")));
    Icon->OnMouseLeave(FPointerEvent());
    TestTrue(TEXT("아이콘을 벗어나면 패널 설명 제거"), Help->GetText().IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEncyclopediaRunFlowTest, "ProjectA.UI.Encyclopedia.RunFlowFollowsRunRules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEncyclopediaRunFlowTest::RunTest(const FString& Parameters)
{
    // The Run entry is authored text, so it builds without a party or any skill asset.
    // Run 항목은 작성된 문구이므로 파티나 스킬 에셋 없이도 만들어집니다.
    TArray<FEncyclopediaEntry> Entries;
    EncyclopediaCatalog::Build(nullptr, {}, Entries);
    const FEncyclopediaEntry* RunFlow = Entries.FindByPredicate([](const FEncyclopediaEntry& Entry) { return Entry.Category == EEncyclopediaCategory::Run && Entry.Title.ToString() == TEXT("모험의 진행과 저장"); });
    if (!TestNotNull(TEXT("The Run tab explains how a Run proceeds"), RunFlow)) return false;
    const FString Body = RunFlow->Body.ToString();
    TestTrue(TEXT("여정의 시작 구간 수와 PvP 승리 목표를 표시한다"), Body.Contains(FString::Printf(TEXT("%d개 구간"), FRunTargetState::PvpWinGoal))
        && Body.Contains(FString::Printf(TEXT("%d승"), FRunTargetState::PvpWinGoal)));
    TestTrue(TEXT("The entry states the base life count of the Run rules"), Body.Contains(FString::Printf(TEXT("목숨은 %d개"), FRunTargetState::BaseLives)));
    TestTrue(TEXT("The entry covers the town quest"), Body.Contains(TEXT("퀘스트")));
    TestTrue(TEXT("The entry covers the tier a lost PvP adds"), Body.Contains(TEXT("추가 구간")));
    TestTrue(TEXT("목숨이 없을 때 전멸하면 여정이 종료된다"), Body.Contains(TEXT("목숨이 없을 때 전멸하면 여정이 끝납니다")));
    int32 PartyBudgets = 0;
    for (const FEncyclopediaEntry& Entry : Entries)
    {
        if (Entry.Category != EEncyclopediaCategory::Run) continue;
        const FString Description = Entry.Body.ToString();
        if (Entry.Title.ToString().StartsWith(TEXT("PvE 난이도 ")) && Description.Contains(TEXT("총 HP")))
        {
            ++PartyBudgets;
            TestTrue(TEXT("파티 규모와 무관한 적 체력 기준을 안내한다"), Description.Contains(TEXT("파티 인원에 관계없이")));
        }
        TestFalse(TEXT("제거된 스킬 상점과 과거 회복 소모품 안내가 없다"), Description.Contains(TEXT("스킬 상점")) || Description.Contains(TEXT("회복 소모품")));
    }
    TestEqual(TEXT("하·중 난이도의 총 HP 안내를 확인했다"), PartyBudgets, 2);
    TestFalse(TEXT("No format placeholder is left unfilled"), Body.Contains(TEXT("{")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEncyclopediaAutoBattleTextTest, "ProjectA.UI.Encyclopedia.CombatTextFollowsAutoBattle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEncyclopediaAutoBattleTextTest::RunTest(const FString& Parameters)
{
    // Build with non-default timings so the text must come from the settings combat reads, not from a written number.
    // 기본값이 아닌 시간으로 만들어 문구가 적어 둔 숫자가 아니라 전투가 읽는 설정에서 나오는지 확인합니다.
    UProjectAAutoBattleSettings* AutoBattle = GetMutableDefault<UProjectAAutoBattleSettings>();
    UProjectAStatusEffectSettings* StatusEffects = GetMutableDefault<UProjectAStatusEffectSettings>();
    TGuardValue<float> DamageGuard(AutoBattle->StatusDamageIntervalSeconds, 4.f);
    TGuardValue<float> PulseGuard(AutoBattle->StatusPulseSeconds, 5.f);
    TGuardValue<float> StunGuard(AutoBattle->StunSeconds, 2.f);
    TGuardValue<int32> BleedGuard(StatusEffects->BleedingRounds, 3);
    TGuardValue<int32> ChillGuard(StatusEffects->ChillRounds, 4);
    TGuardValue<int32> ShockGuard(StatusEffects->ShockRounds, 5);
    TArray<FEncyclopediaEntry> Entries;
    EncyclopediaCatalog::Build(nullptr, {}, Entries);
    const auto FindBody = [&Entries](EEncyclopediaCategory Category, const TCHAR* Title)
    {
        const FEncyclopediaEntry* Found = Entries.FindByPredicate([Category, Title](const FEncyclopediaEntry& Entry) { return Entry.Category == Category && Entry.Title.ToString() == Title; });
        return Found ? Found->Body.ToString() : FString();
    };
    const FString Rules = FindBody(EEncyclopediaCategory::Statuses, TEXT("상태이상의 공통 규칙"));
    TestTrue(TEXT("공통 규칙에 상태 펄스 간격을 표시한다"), Rules.Contains(TEXT("5초마다")));
    TestTrue(TEXT("공통 규칙에 화상과 중독 피해 주기를 표시한다"), Rules.Contains(TEXT("4초마다 화상과 중독")));
    TestTrue(TEXT("화상에 별도 피해 주기를 표시한다"), FindBody(EEncyclopediaCategory::Statuses, TEXT("화상")).Contains(TEXT("4초마다")));
    TestTrue(TEXT("중독에 별도 피해 주기를 표시한다"), FindBody(EEncyclopediaCategory::Statuses, TEXT("중독")).Contains(TEXT("4초마다")));
    TestTrue(TEXT("공통 규칙에 스턴 적용 시점을 표시한다"), Rules.Contains(TEXT("스턴은 적중 즉시 적용")));
    const FString Stun = FindBody(EEncyclopediaCategory::Statuses, TEXT("스턴"));
    TestTrue(TEXT("스턴의 행동 제한 시간을 표시한다"), Stun.Contains(TEXT("2초 동안")));
    TestTrue(TEXT("장비 전투의 스턴 보호 시간을 표시한다"), Stun.Contains(TEXT("스턴이 적중한 뒤 5초")));
    TestTrue(TEXT("Chill lasts its pulse count from the next pulse"), FindBody(EEncyclopediaCategory::Statuses, TEXT("냉각")).Contains(TEXT("펄스 4회(20초)")));
    // A duration of N boundaries is removed by the (N + 1)th pulse after the hit.
    // 지속시간 N은 부여 후 (N + 1)번째 펄스에 제거됩니다.
    const FString Bleeding = FindBody(EEncyclopediaCategory::Statuses, TEXT("출혈"));
    TestTrue(TEXT("출혈 피해의 시점과 지속시간을 함께 표시한다"), Bleeding.Contains(TEXT("공격 스킬을 시작")) && Bleeding.Contains(TEXT("4번째 상태 펄스")));
    TestTrue(TEXT("출혈 피해 후 수치가 감소한다"), Bleeding.Contains(TEXT("출혈이 1씩")));
    const FString Timing = FindBody(EEncyclopediaCategory::Formulas, TEXT("행동 시각 공식"));
    const FString Threshold = FText::AsNumber(CombatAIPlanning::AllyDangerRatio * 100.f).ToString() + TEXT("%");
    TestTrue(TEXT("자동 전투에서 지원 스킬을 우선하는 체력 기준을 표시한다"), Timing.Contains(Threshold));
    // The skill charge examples come from the combat rule, and chill is described as lowering the tick charge.
    // 스킬 충전 예시는 전투 규칙에서 계산하며 냉각은 틱 충전을 줄인다고 설명합니다.
    FNumberFormattingOptions ScaleFormat;
    ScaleFormat.MinimumFractionalDigits = 3;
    ScaleFormat.MaximumFractionalDigits = 3;
    const auto ScaleText = [&ScaleFormat](float Speed) { return FText::AsNumber(CombatRoundRules::SkillTimeScale(Speed), &ScaleFormat).ToString(); };
    TestTrue(TEXT("행동 시각 공식에 틱 충전 식과 민첩별 배율을 표시한다"), Timing.Contains(TEXT("스킬 게이지 = 충전(초) × 100")) && Timing.Contains(TEXT("10 ÷ 틱 충전")) && Timing.Contains(ScaleText(5.f)) && Timing.Contains(ScaleText(7.f)) && Timing.Contains(ScaleText(10.f)));
    TestTrue(TEXT("속도 설명이 스킬 충전을 안내한다"), FindBody(EEncyclopediaCategory::Formulas, TEXT("HP · 속도 · MP")).Contains(TEXT("스킬 충전")));
    const FString Chill = FindBody(EEncyclopediaCategory::Statuses, TEXT("냉각"));
    TestTrue(TEXT("냉각이 틱 충전을 줄여 충전과 시전이 길어진다고 표시한다"), Chill.Contains(TEXT("스킬 충전")) && Chill.Contains(ScaleText(10.f)));
    const FString ShockBody = FindBody(EEncyclopediaCategory::Statuses, TEXT("감전"));
    TestTrue(TEXT("Shock can discharge until the pulse after its duration"), ShockBody.Contains(TEXT("6번째 상태 펄스")));
    TestTrue(TEXT("Shock uses the current position at impact"), ShockBody.Contains(TEXT("피격 순간")) && ShockBody.Contains(TEXT("반경 1m")));
    const FString Damage = FindBody(EEncyclopediaCategory::Formulas, TEXT("피해와 보호막 공식"));
    TestTrue(TEXT("Damage covers the Strength and Intelligence bonuses"), Damage.Contains(TEXT("힘")) && Damage.Contains(TEXT("지능")));
    TestTrue(TEXT("Damage covers the physical reduction of equipment"), Damage.Contains(TEXT("물리 피해 감소")));
    TestTrue(TEXT("Shields last until the battle ends"), Damage.Contains(TEXT("전투가 끝날 때까지")));
    TestTrue(TEXT("Max MP follows the Run recovery rule"), FindBody(EEncyclopediaCategory::Formulas, TEXT("HP · 속도 · MP")).Contains(FString::Printf(TEXT("지능 × %d"), FMath::RoundToInt(RunRecoveryRules::MPPerIntelligence))));
    // Both tabs describe the cooldown auto battle, so no entry may keep planning-round wording or an unfilled placeholder.
    // 두 탭은 쿨타임 자동 전투를 설명하므로 계획 라운드 표현이나 채워지지 않은 자리표시자가 남으면 안 됩니다.
    TSet<FString> MissingStatusPages = {TEXT("상태이상의 공통 규칙"), TEXT("화상"), TEXT("중독"), TEXT("출혈"), TEXT("냉각"), TEXT("스턴"), TEXT("감전")};
    for (const FEncyclopediaEntry& Entry : Entries)
    {
        if (Entry.Category != EEncyclopediaCategory::Statuses && Entry.Category != EEncyclopediaCategory::Formulas) continue;
        const FString Title = Entry.Title.ToString();
        const FString Body = Entry.Body.ToString();
        if (Entry.Category == EEncyclopediaCategory::Statuses)
        {
            TestEqual(Title + TEXT(" · 상태이상 탭에 필요한 항목이 한 번만 나온다"), MissingStatusPages.Remove(Title), 1);
            TestTrue(Title + TEXT(" · 상태이상 설명이 있다"), !Body.IsEmpty());
        }
        TestFalse(Title + TEXT(" · 계획 라운드 관련 표현이 없다"), Body.Contains(TEXT("라운드")) || Body.Contains(TEXT("계획 단계")));
        TestFalse(Title + TEXT(" · 채워지지 않은 자리표시자가 없다"), Body.Contains(TEXT("{")) || Body.Contains(TEXT("}")));
    }
    for (const FString& Missing : MissingStatusPages) AddError(Missing + TEXT(" · 상태이상 탭에서 누락된 항목입니다."));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEncyclopediaEquipmentTest, "ProjectA.UI.Encyclopedia.EquipmentDescriptions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEncyclopediaEquipmentTest::RunTest(const FString& Parameters)
{
    TArray<FRunItemDefinition> Items;
    FText Error;
    if (!RunItemCatalog::Load(Items, nullptr, Error))
    {
        AddError(Error.ToString());
        return false;
    }
    TArray<FEncyclopediaEntry> Entries;
    EncyclopediaCatalog::Build(nullptr, {}, Entries);
    TMap<FString, FString> Pages;
    for (const FEncyclopediaEntry& Entry : Entries)
    {
        if (Entry.Category == EEncyclopediaCategory::Equipment) Pages.Add(Entry.Title.ToString(), Entry.Body.ToString());
    }
    if (!TestTrue(TEXT("The encyclopedia includes individual equipment entries"), Pages.Num() >= Items.Num())) return false;
    for (const FRunItemDefinition& Item : Items)
    {
        const FString Name = Item.DisplayName.ToString();
        const FString* Page = Pages.Find(Name);
        if (!TestNotNull(Name, Page)) continue;
        const FString Tooltip = RunItemPresentation::Tooltip(Item, {}).ToString();
        const FString Details = RunItemPresentation::EquipmentDetails(Item).ToString();
        TestTrue(Name, Page->Contains(Details) && Tooltip.Contains(Details));
        TestTrue(Name, Details != RunItemPresentation::EquipmentSlotDescription(Item).ToString() && Tooltip.StartsWith(Name));
        for (const TCHAR* Invalid : {TEXT("기획 스킬"), TEXT("• 없음"), TEXT("무기 피해량: 0"), TEXT("확인할 수 없습니다"), TEXT("{"), TEXT("}")})
        {
            TestFalse(Name + TEXT(" · ") + Invalid, Page->Contains(Invalid) || Tooltip.Contains(Invalid));
        }
        const TArray<RunWeaponActives::FPreview> Actives = RunWeaponActives::Preview(Item.Tags);
        TestEqual(Name, RunItemPresentation::SkillDetails(Item).Num(), Actives.Num());
        for (const RunWeaponActives::FPreview& Active : Actives)
        {
            for (const FText& Text : {Active.Name, Active.Condition, Active.Values})
            {
                TestTrue(Name, !Text.IsEmpty()
                    && Page->Contains(Text.ToString())
                    && Tooltip.Contains(Text.ToString()));
            }
        }
    }

    // The helmets share base stats. Their actual targeting priorities must still be distinguishable.
    // 두 투구는 기본 수치가 같아도 실제 목표 선택 규칙에 따라 구별되어야 합니다.
    const auto Check = [this, &Pages](const TCHAR* Name, const TCHAR* Expected)
    {
        TestTrue(FString(Name) + TEXT(" · ") + Expected, Pages.FindRef(Name).Contains(Expected));
    };
    Check(TEXT("처형인의 가면"), TEXT("현재 HP가 가장 낮은 적"));
    Check(TEXT("거인 사냥꾼의 뿔"), TEXT("현재 HP가 가장 높은 적"));
    Check(TEXT("철테 방패"), TEXT("방패 가격"));
    Check(TEXT("몽유병자의 망토"), TEXT("전투 효과 없음"));
    Check(TEXT("부동의 철가면"), TEXT("첫 스턴 무효화"));
    Check(TEXT("결투장의 대검"), TEXT("일기토"));
    Check(TEXT("벌새의 깍지"), TEXT("투사체 +1"));
    Check(TEXT("벌새의 깍지"), TEXT("-15%"));
    Check(TEXT("넓적날 검갑"), TEXT("40°"));
    Check(TEXT("뒤구르기 장화"), TEXT("이동 속도 +8%"));
    Check(TEXT("뒤구르기 장화"), TEXT("전투당 2회"));
    Check(TEXT("뒤구르기 장화"), TEXT("5초"));
    Check(TEXT("뒤구르기 장화"), TEXT("2.5m"));
    Check(TEXT("뒤구르기 장화"), TEXT("회피 1점"));
    Check(TEXT("불새의 화살통"), TEXT("탄약 30"));
    Check(TEXT("거인의 술통 고리"), TEXT("소수점 버림, 최대 30"));
    Check(TEXT("혜성의 궤적"), TEXT("첫 타 피해 +6, 최대 +30"));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEncyclopediaMonsterSkillsTest, "ProjectA.UI.Encyclopedia.MonsterSkills", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEncyclopediaMonsterSkillsTest::RunTest(const FString& Parameters)
{
    TArray<FRunMonsterDefinition> Monsters;
    if (!TestTrue(TEXT("몬스터 목록 로드"), RunLevelDesign::LoadMonsterCatalog(Monsters))) return false;
    TSet<FSoftObjectPath> Expected;
    for (const FRunMonsterDefinition& Monster : Monsters)
    {
        if (Monster.Weight <= 0.f) continue;
        for (const FSoftObjectPath& Path : Monster.SkillPaths()) Expected.Add(Path);
    }
    TArray<FSoftObjectPath> Paths;
    EncyclopediaCatalog::GetSkillPaths(Paths);
    const TSharedPtr<FStreamableHandle> Definitions = UAssetManager::GetStreamableManager().RequestSyncLoad(Paths);
    if (!TestTrue(TEXT("스킬 정의 로드"), Definitions.IsValid())) return false;
    TArray<FEncyclopediaEntry> Entries;
    EncyclopediaCatalog::Build(nullptr, Paths, Entries);
    TArray<FEncyclopediaSubcategory> Filters;
    EncyclopediaCatalog::GetSubcategories(EEncyclopediaCategory::Skills, Entries, Filters);
    const auto* Filter = Filters.FindByPredicate([](const FEncyclopediaSubcategory& Item) { return Item.Label.ToString() == TEXT("몬스터 스킬"); });
    if (!TestNotNull(TEXT("몬스터 스킬 필터"), Filter)) return false;
    int32 Count = 0;
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        const FEncyclopediaEntry& Page = Entries[Index];
        if (Page.Category != EEncyclopediaCategory::Skills || !Filter->Query.Matches(Page.Tags)) continue;
        ++Count;
        TestEqual(TEXT("출전 몬스터 스킬만 한 번씩 노출"), Expected.Remove(Page.SkillAsset), 1);
        const auto* Skill = Cast<USkillDefinitionDataAsset>(Page.SkillAsset.ResolveObject());
        if (!TestNotNull(TEXT("몬스터 스킬 에셋"), Skill)) continue;
        TestTrue(TEXT("몬스터 스킬 ID 접두어"), Skill->SkillId.ToString().StartsWith(TEXT("Monster_"), ESearchCase::CaseSensitive));
        TestTrue(TEXT("도감에 원래 표시명 유지"), !Skill->SkillName.IsEmpty() && Page.Title.EqualTo(Skill->SkillName));
        TestTrue(TEXT("몬스터와 스킬 간 양방향 링크"), Page.Related.ContainsByPredicate([&](int32 Other)
        {
            return Entries.IsValidIndex(Other)
                && Entries[Other].Category == EEncyclopediaCategory::Monsters
                && Entries[Other].MonsterId == Page.MonsterId
                && Entries[Other].Related.Contains(Index);
        }));
    }
    TestTrue(TEXT("출전 몬스터의 기본 공격과 추가 마법 모두 분류"), Count > 0 && Expected.IsEmpty());
    AddInfo(FString::Printf(TEXT("몬스터 스킬 %d개"), Count));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEncyclopediaLinkTest, "ProjectA.UI.Encyclopedia.ItemSkillLinks", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEncyclopediaLinkTest::RunTest(const FString& Parameters)
{
    TArray<FSoftObjectPath> Paths;
    EncyclopediaCatalog::GetSkillPaths(Paths);
    const TSharedPtr<FStreamableHandle> Definitions = UAssetManager::GetStreamableManager().RequestSyncLoad(Paths);
    if (!TestTrue(TEXT("스킬 정의 로드"), Definitions.IsValid())) return false;
    TArray<FEncyclopediaEntry> Entries;
    EncyclopediaCatalog::Build(nullptr, Paths, Entries);
    TArray<FRunItemDefinition> Equipment;
    TArray<FRunPotionDefinition> Potions;
    FText Error;
    if (!RunItemCatalog::Load(Equipment, nullptr, Error) || !RunRecoveryRules::LoadPotionCatalog(Potions, Error))
    {
        AddError(Error.ToString());
        return false;
    }
    TMap<FGameplayTag, int32> Skills;
    const USkillIconSet* Icons = Cast<USkillIconSet>(USkillIconSet::DefaultPath().TryLoad());
    if (!TestNotNull(TEXT("스킬 아이콘 모음"), Icons)) return false;
    TSet<TPair<UTexture2D*, FVector2D>> UsedTiles;
    int32 Count = 0;
    int32 Visuals = 0;
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        const FEncyclopediaEntry& Page = Entries[Index];
        if (Page.Category == EEncyclopediaCategory::Skills && Page.SkillAsset.IsValid())
        {
            const FString Name = Page.Title.ToString();
            TestTrue(Name + TEXT(" · 장비 아이콘 미사용"), Page.ItemIcon.IsNone());
            const FSkillIconTile* Tile = Icons->Find(Page.ActiveTag, Page.SkillAsset);
            if (!TestTrue(Name + TEXT(" · 스킬 아이콘"), Tile && Tile->Texture)) continue;
            TestTrue(Name + TEXT(" · 아이콘 영역"), Tile->UVMin.GetMin() >= 0.0 && Tile->UVMax.GetMax() <= 1.0
                && (Tile->UVMax - Tile->UVMin).GetMin() > 0.0);
            bool bDuplicate = false;
            UsedTiles.Add({Tile->Texture.Get(), Tile->UVMin}, &bDuplicate);
            TestFalse(Name + TEXT(" · 다른 스킬과 아이콘 중복"), bDuplicate);
            continue;
        }
        if (Page.Category != EEncyclopediaCategory::Equipment) continue;
        ++Count;
        if (Page.ItemIcon.IsNone())
        {
            const FRunPotionDefinition* Potion = Potions.FindByPredicate([&](const FRunPotionDefinition& P) { return P.DisplayName.EqualTo(Page.Title); });
            if (TestNotNull(TEXT("물약 이름"), Potion)) TestTrue(TEXT("물약 회복량"), Page.Body.EqualTo(RunItemPresentation::PotionEffect(*Potion)));
            continue;
        }
        const FRunItemDefinition* Item = Equipment.FindByPredicate([&](const FRunItemDefinition& Value) { return Value.ItemId == Page.ItemIcon; });
        if (!TestNotNull(TEXT("아이콘과 장비 ID 일치"), Item)) continue;
        const TArray<RunWeaponActives::FPreview> Actions = RunWeaponActives::Preview(Item->Tags);
        TestEqual(TEXT("무기별 액티브 수"), Page.Related.Num(), Actions.Num());
        for (const RunWeaponActives::FPreview& Active : Actions)
        {
            const int32* Target = Page.Related.FindByPredicate([&](int32 I) { return Entries.IsValidIndex(I) && Entries[I].Tags.HasTagExact(Active.Tag); });
            if (!TestNotNull(Active.Name.ToString(), Target)) continue;
            const FEncyclopediaEntry& Skill = Entries[*Target];
            TestTrue(TEXT("액티브 태그와 아이콘 일치"), Skill.ActiveTag == Active.Tag);
            TestTrue(TEXT("스킬에서 장비로 복귀"), Skill.Related.Contains(Index));
            TestTrue(TEXT("액티브 분류와 연출"), Skill.Tags.HasAllExact(Active.EffectTags) && Skill.SkillAsset == Active.Asset
                && Skill.SkillAsset.ResolveObject());
            TestTrue(TEXT("액티브 조건과 수치"), Skill.Title.EqualTo(Active.Name) && Skill.Body.ToString().Contains(Active.Condition.ToString())
                && Skill.Body.ToString().Contains(Active.Values.ToString()));
            if (!Skills.Contains(Active.Tag) && Skill.bHasVisual) ++Visuals;
            TestEqual(TEXT("같은 액티브는 같은 페이지"), Skills.FindOrAdd(Active.Tag, *Target), *Target);
        }
    }
    TestEqual(TEXT("아이템 수에 안내문이나 중복 분류를 포함하지 않음"), Count, Equipment.Num() + Potions.Num());
    TestTrue(TEXT("개별로 표시하는 액티브와 이펙트"), Skills.Num() > Visuals && Visuals > 0);
    TestEqual(TEXT("무기 액티브와 스킬 정의별 전용 아이콘"), UsedTiles.Num(), Skills.Num() + Paths.Num());
    AddInfo(FString::Printf(TEXT("서로 다른 스킬 아이콘 %d종"), UsedTiles.Num()));
    AddInfo(FString::Printf(TEXT("아이템 %d종, 무기 액티브 %d종, 연출이 있는 액티브 %d종"), Count, Skills.Num(), Visuals));
    return true;
}

#endif
