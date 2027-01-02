#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/Crc.h"
#include "HAL/FileManager.h"
#include "Combat/Round/CombatRoundTypes.h"
#include "Combat/Round/CombatItemPassives.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Engine/GameInstance.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunCheckpointStorage.h"
#include "Game/Run/RunBagItemRules.h"
#include "Game/Run/RunInscription.h"
#include "Game/Run/RunGeneralEvents.h"
#include "Game/Run/RunFixedEvents.h"
#include "Game/Run/RunInnTable.h"
#include "Game/Run/RunTownEarlyEvents.h"
#include "Game/Run/RunTownMiddleEvents.h"
#include "Game/Run/RunTownContracts.h"
#include "Game/Run/RunCombatRewards.h"
#include "Game/Run/RunRobots.h"
#include "Combat/Round/CombatReport.h"
#include "Game/Run/RunItemSaleTypes.h"
#include "Game/Run/RunItemSaleRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunMirageShop.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunSkillPriority.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownAi.h"
#include "Game/Run/RunTownEffects.h"
#include "Types/ProjectACsv.h"
#include "Game/Run/RunTownEncounters.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunTownRituals.h"
#include "Game/Run/RunTownFair.h"
#include "Combat/Round/CombatReport.h"
#include "Game/Run/RunTownShops.h"
#include "Game/Run/RunWeaponActives.h"
#include "Game/Run/RunWeaponOrders.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunWorkshop.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Kismet/GameplayStatics.h"
#include "Tests/RunRewardTestHelpers.h"
#include "Tests/ProjectATestWorld.h"
#include "Unit/UnitBase.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    struct FTownEncounterFixture
    {
        TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>()};
        TStrongObjectPtr<URunStateSubsystem> Run{NewObject<URunStateSubsystem>(Instance.Get())};
        FString Slot = TEXT("TownEncounter_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        FText Error;

        ~FTownEncounterFixture()
        {
            UGameplayStatics::DeleteGameInSlot(Slot, 0);
        }

        bool Edit(TFunctionRef<bool(URunSaveGame&)> Change)
        {
            TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Slot, Error)));
            return Save && Change(*Save) && FRunCheckpointStorage::Save(Save.Get(), Slot, Error) && Run->LoadStandaloneCheckpoint(Error);
        }

        bool WinNextCombat()
        {
            const int32 Index = Run->GetCompletedNodes().Num();
            if (Run->GetTargetRunState().Gladiators.IsOpen(Index)) return Run->SkipPveQuest();
            const FGameplayTag Difficulty = Index % 2 == 0 ? RunPveDifficulty::GetMediumTag() : FGameplayTag();
            if ((Run->GetPhase() != ERunPhase::Map && !Run->LeaveRunEncounter()) || !Run->GetNodes().IsValidIndex(Index)) return false;
            if (!Run->BeginEncounter(Run->GetNodes()[Index].NodeId, Difficulty) || !Run->MarkCombatStarted()) return false;
            if (!Run->CompleteEncounter(ECombatResult::Victory) || !RunRewardTests::CollectPendingGoldRewards(Run.Get())) return false;
            return RunRewardTests::ContinueWithFirstTown(*Run);
        }

        // Play a real Run up to the visit whose seed leads to the requested town.
        // 요청한 마을로 이어지는 시드를 찾아 그 방문까지 실제 Run을 진행합니다.
        bool Visit(const TCHAR* Theme, int32 VisitNumber, TFunction<bool(const URunSaveGame&)> AcceptSeed = {})
        {
            Run->PartyDefinition = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
            if (!Run->PartyDefinition) return false;
            Run->EnableCheckpointSaving(Slot);
            TArray<FRunPartyMember> Party;
            const FName Classes[] = {TEXT("Mage"), TEXT("Archer"), TEXT("Warrior"), TEXT("Rogue")};
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(Classes); ++Index)
            {
                FRunPartyMember& Member = Party.AddDefaulted_GetRef();
                Member.SlotIndex = Index;
                Member.ClassId = Classes[Index];
                Member.CharacterName = FText::FromString(FString::Printf(TEXT("방문자 %d"), Index));
                Member.bCreated = true;
                Member.bPlayerControlled = Index == 0;
            }
            const FGameplayTag Town = FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("Town.Theme.")) + Theme)));
            const int32 Combats = (VisitNumber - 1) * 2;
            if (!Run->InitializeTargetRun(Party, Error)) return false;
            const bool bSeeded = Edit([&](URunSaveGame& Save)
            {
                const int32 Attempts = AcceptSeed ? 5000000 : 20000;
                for (int32 Seed = 1; Seed <= Attempts; ++Seed)
                {
                    Save.TargetRun.EncounterSeed = Seed;
                    if (AcceptSeed && !AcceptSeed(Save)) continue;
                    const FRunTownDefinition* Selected = RunTownLayout::SelectTown(Save.TargetRun, Combats);
                    if (!Selected || Selected->TownTag != Town) continue;
                    return UTargetRunDefinitionDataAsset::BuildOffers(Save.TargetRun, 0, 0, Save.EncounterProgress.Offers) && RunTownLayout::ApplyVisit(Save.TargetRun, 0, Save.EncounterProgress);
                }
                return false;
            });
            if (!bSeeded) return false;
            while (Run->GetCompletedNodes().Num() < Combats) if (!WinNextCombat()) return false;
            return Run->GetEncounterProgress().TownTag == Town;
        }

        const FRunPartyMember& Member(int32 Index = 0) const { return Run->GetPartyMembers()[Index]; }

        FProfessionDefinition Stats(int32 Index = 0)
        {
            FProfessionDefinition Result;
            Run->ResolveMemberProfession(Member(Index), Result, Error);
            return Result;
        }

        FGameplayTagContainer Situation() const { return RunTownEncounters::MakeSituation(Run->GetTargetRunState(), Run->GetEncounterProgress().TownTag, Run->GetCompletedNodes().Num()); }
        int32 VisitNumber() const { return RunTownServices::VisitNumber(Run->GetCompletedNodes().Num()); }

        // The town encounter that offers the option, or the first one for a draw.
        // 선택지를 제시하는 마을 인카운터이며 뽑기에서는 첫 번째 인카운터입니다.
        const RunTownEncounters::FEncounter* Encounter(FName Option = NAME_None) const
        {
            const TArray<const RunTownEncounters::FEncounter*> Found = RunTownEncounters::FindInTown(Run->GetEncounterProgress().TownTag);
            for (const RunTownEncounters::FEncounter* Entry : Found) if (Entry->FindOption(Option)) return Entry;
            return Found.IsEmpty() ? nullptr : Found[0];
        }

        FRunTownEncounterView View(FName Option = NAME_None) const { return RunTownEncounters::MakeView(Run->GetTargetRunState().TownEncounter, *Encounter(Option), Member().CharacterId, VisitNumber(), Situation()); }
        FRunTownEncounterRecord Guest() const { return View().Last; }
        int32 Uses() const { return View().Uses; }

        FRunTownEncounterCommand Command(FName Option = NAME_None, int32 Wager = 0, int32 Target = 0) const
        {
            FRunTownEncounterCommand Result;
            Result.CharacterId = Member().CharacterId;
            Result.TargetId = Member(Target).CharacterId;
            Result.RequestId = FGuid::NewGuid();
            Result.EncounterId = Encounter(Option)->Id;
            Result.Visit = VisitNumber();
            Result.OptionId = Option;
            Result.Wager = Wager;
            Result.ExpectedUses = View(Option).Uses;
            return Result;
        }

        bool Use(FName Option = NAME_None, int32 Wager = 0, int32 Target = 0)
        {
            return Run->UseTownEncounter(Member().OwnerAccountId, Command(Option, Wager, Target), Error);
        }

        // Spend the visit's free reroll at a different shop so the first paid weapon reroll keeps its base price.
        // 다른 상점에서 방문 무료권을 써서 무기 상점의 첫 유료 리롤은 기본 가격으로 검증합니다.
        bool UseFreeArmorReroll()
        {
            const FRunEncounterOffer* Armor = Run->GetEncounterProgress().Offers.FindByPredicate([](const FRunEncounterOffer& Offer)
            {
                return FRunEncounterOffer::IsArmorSlotItemShopTag(Offer.GetResolvedTag());
            });
            if (!Armor
                || !Member().bFreeTownReroll
                || !Run->SelectRunEncounter(Armor->EncounterId)) return false;
            const int32 Gold = Member().Gold;
            const float HP = Member().CurrentHP;
            const int32 PaidHP = Member().PaidHP;
            const int32 BasePrice = Run->GetItemShopState().RerollPrice;
            if (!Run->PurchaseShopOffer(Member().OwnerAccountId, Member().CharacterId, FRunItemShopState::GetRerollOfferId(), Error, Run->GetItemShopState().Revision)) return false;
            return !Member().bFreeTownReroll
                && Member().Gold == Gold
                && Member().CurrentHP == HP
                && Member().PaidHP == PaidHP
                && Run->GetItemShopState().RerollPrice == BasePrice + 1
                && Run->LeaveRunEncounter();
        }

        const FRunEncounterOffer* WeaponShop() const
        {
            return Run->GetEncounterProgress().Offers.FindByPredicate([](const FRunEncounterOffer& Offer)
            {
                return Offer.GetResolvedTag() == FRunEncounterOffer::GetBasicItemShopTag();
            });
        }

        bool SetGuest(float HP, float MP, int32 Gold)
        {
            return Edit([=](URunSaveGame& Save)
            {
                Save.Party[0].CurrentHP = HP;
                Save.Party[0].CurrentMP = MP;
                Save.Party[0].Gold = Gold;
                return true;
            });
        }
    };

    FGameplayTag Effect(const TCHAR* Leaf)
    {
        return FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("Town.Effect.")) + Leaf)));
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownMiddleEventsTest, "ProjectA.Run.TownEncounters.MiddleEvents", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownMiddleEventsTest::RunTest(const FString& Parameters)
{
    const auto Actions = [](const FTownEncounterFixture& Town, FName Option)
    {
        auto View = Town.View(Option);
        RunTownMiddleEvents::Fill(*Town.Run, View, *Town.Encounter(Option), Town.Member(), Town.VisitNumber());
        return View.Rituals;
    };
    const auto Execute = [](FTownEncounterFixture& Town, const FRunTownEncounterCommand& Command)
    {
        return Town.Run->UseTownEncounter(Town.Member().OwnerAccountId, Command, Town.Error);
    };
    const auto Reload = [](FTownEncounterFixture& Town) { return Town.Run->LoadStandaloneCheckpoint(Town.Error); };
    FTownEncounterFixture Lake;
    FGuid Instance;
    if (!TestTrue(TEXT("소금호수 마을 입장"), Lake.Visit(TEXT("SaltLake"), 6))) return false;
    if (!Lake.Edit([&](URunSaveGame& Save)
    {
        const auto* Base = Save.ItemShopState.Catalog.FindByPredicate([](const auto& Item) { return Item.ItemId == TEXT("Weapon_Sword_White"); });
        FRandomStream Random(81);
        FRunItemDefinition Spare;
        if (!Base || !RunWeaponSkillRules::Generate(*Base, Save.WeaponSkillRules, Random, Spare, Lake.Error)) return false;
        Instance = Spare.ItemInstanceId;
        Save.Party[0].Items.Add(MoveTemp(Spare));
        ++Save.Party[0].Equipment.Revision;
        return true;
    })) return false;
    const auto OwnsSpare = [&]()
    {
        return Lake.Member().Items.ContainsByPredicate([&](const auto& Item) { return Item.ItemInstanceId == Instance; });
    };
    const FName Credit = TEXT("Middle_Credit_Pledge");
    auto Order = Lake.Command(Credit);
    Order.OptionId = FName(*(Credit.ToString() + TEXT("_") + Instance.ToString()));
    const auto Offered = Actions(Lake, Credit);
    if (!TestTrue(TEXT("가방 장비 개체를 담보로 제시"), Offered.ContainsByPredicate([&](const auto& Row) { return Row.Id == Order.OptionId; }))) return false;
    auto Invalid = Order;
    Invalid.OptionId = TEXT("Middle_Credit_Pledge_Fake");
    TestFalse(TEXT("없는 장비 거절"), Execute(Lake, Invalid));
    if (!TestTrue(TEXT("담보 보관·저장·중복 요청"), Execute(Lake, Order) && Reload(Lake) && Execute(Lake, Order))) return false;
    TestFalse(TEXT("담보는 사용 불가"), OwnsSpare());
    TestEqual(TEXT("담보는 한 번만 차감"), Lake.View(Credit).Uses, 1);
    if (!TestTrue(TEXT("흰 경계선 선택"), Lake.Use(TEXT("Middle_Circle_Out")))) return false;
    if (!TestTrue(TEXT("퀘스트 승리와 장비 회수"), Lake.WinNextCombat() && Reload(Lake) && OwnsSpare())) return false;
    TestFalse(TEXT("정산 후 재선택 거절"), Lake.Use(TEXT("Middle_Circle_In")));
    for (const auto& Play : Lake.Run->GetTargetRunState().TownEncounter.Middle)
    {
        TestTrue(TEXT("정산 완료 후 보관 개체 삭제"), Play.bSettled && !Play.Held.ItemInstanceId.IsValid());
    }

    FTownEncounterFixture Spider;
    if (!TestTrue(TEXT("거미 마을 입장"), Spider.Visit(TEXT("Spider"), 2))) return false;
    const int32 Gold = Spider.Member().Gold;
    if (!TestTrue(TEXT("첫 매듭과 저장 복원"), Spider.Use(TEXT("Middle_Thread_Left")) && Reload(Spider))) return false;
    TestFalse(TEXT("이미 떨어진 중앙 꾸러미 거절"), Spider.Use(TEXT("Middle_Thread_Center")));
    TestFalse(TEXT("똑같은 꾸러미 거절"), Spider.Use(TEXT("Middle_Thread_Left")));
    if (!TestTrue(TEXT("오른쪽 매듭 선택"), Spider.Use(TEXT("Middle_Thread_Right")) && Reload(Spider))) return false;
    TestEqual(TEXT("양쪽 보상"), Spider.Member().Gold, Gold + 3);
    TestEqual(TEXT("선택지 소진"), Spider.View(TEXT("Middle_Thread_Right")).Remaining, 0);

    FTownEncounterFixture School;
    if (!TestTrue(TEXT("마법학교 입장"), School.Visit(TEXT("MagicSchool"), 5))) return false;
    const int32 Tuition = School.Member().Gold;
    for (int32 Step = 0; Step < 4; ++Step)
    {
        const auto Rows = Actions(School, TEXT("Middle_Exam_Yes"));
        if (!TestTrue(TEXT("시험 문제 제시"), Rows.Num() >= 2)) return false;
        const FString Prompt = Rows[0].Detail.ToString();
        const bool bMatches = Prompt.Contains(TEXT("불덩이 · 답안 화염")) || Prompt.Contains(TEXT("고드름 탄환 · 답안 냉기"))
            || Prompt.Contains(TEXT("번개탄 · 답안 번개"));
        if (!TestTrue(TEXT("문제별 정답 저장"), School.Use(bMatches ? TEXT("Middle_Exam_Yes") : TEXT("Middle_Exam_No")) && Reload(School))) return false;
        TestEqual(TEXT("마지막에만 장학금 수령"), School.Member().Gold, Tuition + (Step == 3 ? 8 : 0));
    }
    TestFalse(TEXT("장학금 중복 수령 금지"), School.Use(TEXT("Middle_Exam_Cash")));

    FTownEncounterFixture Clock;
    if (!TestTrue(TEXT("시간의 마을 이전 진열 생성"), Clock.Visit(TEXT("Clockwork"), 5) && Clock.UseFreeArmorReroll() && Reload(Clock))) return false;
    const auto Rows = Actions(Clock, TEXT("Middle_Case_Preview"));
    const auto* Preview = Rows.FindByPredicate([](const auto& Row) { return Row.Id.ToString().StartsWith(TEXT("Middle_Case_Preview_")); });
    if (!TestNotNull(TEXT("진열 미리 보기"), Preview)) return false;
    auto Forward = Clock.Command(TEXT("Middle_Case_Preview"));
    Forward.OptionId = Preview->Id;
    if (!TestTrue(TEXT("진열 보류 저장"), Execute(Clock, Forward) && Reload(Clock))) return false;
    const auto& State = Clock.Run->GetTargetRunState().TownEncounter.Middle;
    if (!TestTrue(TEXT("보류 진열 존재"), !State.IsEmpty() && !State.Last().Preview.IsEmpty())) return false;
    const FGuid First = State.Last().Preview[0].Item.ItemInstanceId;
    const FName Shop = State.Last().Subject;
    if (!TestTrue(TEXT("앞당긴 진열 선택"), Clock.Use(TEXT("Middle_Case_Replace")) && Reload(Clock))) return false;
    const auto* Replaced = Clock.Run->GetEncounterProgress().FindTownStock(Shop);
    TestTrue(TEXT("미리 본 장비 그대로 교체"), Replaced && !Replaced->Offers.IsEmpty()
        && Replaced->Offers[0].Item.ItemInstanceId == First);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownFixedEventsTest, "ProjectA.Run.TownEncounters.FixedChoices", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownFixedEventsTest::RunTest(const FString& Parameters)
{
    using namespace RunTownEncounters;
    FTownEncounterFixture Town;
    const auto Events = [&]() -> const FRunTownEncounterState& { return Town.Run->GetTargetRunState().TownEncounter; };
    const auto Tag = [](const TCHAR* Name) { return FGameplayTag::RequestGameplayTag(FName(Name)); };
    const auto Visit = [&](const TCHAR* Theme, int32 Number)
    {
        if (Town.Visit(Theme, Number)) return true;
        AddError(FString(Theme) + TEXT(" 방문 실패 · ") + Town.Error.ToString());
        return false;
    };
    const auto Take = [&](FName Option)
    {
        if (Town.Use(Option)) return true;
        AddError(Option.ToString() + TEXT(" 선택 실패 · ") + Town.Error.ToString());
        return false;
    };
    const auto Preview = [&](FName Option)
    {
        auto View = Town.View(Option);
        RunFixedEvents::Preview(*Town.Run, View, *Town.Encounter(Option), Town.Member(), Town.VisitNumber());
        return View;
    };

    if (!Visit(TEXT("Basic"), 1)) return false;
    const auto Present = FindPresent(Town.Situation(), Town.Run->GetPartyMembers(), Events(), 1);
    if (!TestTrue(TEXT("황금밀밭의 고정 두 사건과 유랑 한 사건 동시 개방"), Present.Contains(Find(TEXT("Wheat_Mill"))) && Present.Contains(Find(TEXT("Wheat_Straw")))
        && Events().Draws.Num() == 1 && Present.Contains(Find(Events().Draws[0].EncounterId)))) return false;
    const auto Mill = Town.Command(TEXT("Fixed_Mill_Gold"));
    const int32 Wage = Town.Member().Gold;
    const auto Account = Town.Member().OwnerAccountId;
    if (!TestTrue(TEXT("풍차 품삯 선택과 같은 요청 재전송"), Town.Run->UseTownEncounter(Account, Mill, Town.Error) && Town.Run->UseTownEncounter(Account, Mill, Town.Error))) return false;
    TestEqual(TEXT("품삯 한 번만 지급"), Town.Member().Gold, Wage + 2);
    TestFalse(TEXT("골드와 장비 택일"), Town.Use(TEXT("Fixed_Mill_Sword")));
    TestFalse(TEXT("다른 캐릭터를 대상으로 요청 거절"), Town.Use(TEXT("Fixed_Straw_Front"), 0, 1));
    if (!Take(TEXT("Fixed_Straw_Back"))) return false;
    TestTrue(TEXT("방문과 캐릭터별 전투 효과"), RunFixedEvents::CombatEffects(Events(), 1, Town.Member().CharacterId).HasTagExact(Tag(TEXT("Town.Fixed.Straw.Back")))
        && RunFixedEvents::CombatEffects(Events(), 2, Town.Member().CharacterId).IsEmpty()
        && RunFixedEvents::CombatEffects(Events(), 1, Town.Member(1).CharacterId).IsEmpty());

    if (!Visit(TEXT("Basic"), 1) || !Take(TEXT("Fixed_Mill_Staff"))) return false;
    TestTrue(TEXT("원하는 계열의 흰색 스태프"), Town.Member().Items.Last().Tags.HasTag(Tag(TEXT("Item.Weapon.StaffWand")))
        && Town.Member().Items.Last().CatalogRarityTag == RunItemShopCatalog::ResolveRarityTag(TEXT("흰색")));
    if (!Visit(TEXT("Witch"), 5)) return false;
    const auto Cat = Preview(TEXT("Fixed_Cat_Name"));
    TestTrue(TEXT("동료가 있으면 이름만 표시"), Cat.VisibleOptions == TArray<FName>{FName(TEXT("Fixed_Cat_Name"))});
    TestFalse(TEXT("동료가 있으면 울음소리 선택 불가"), Town.Use(TEXT("Fixed_Cat_Cry")));
    if (!Take(TEXT("Potion_Sage")) || !Take(TEXT("Fixed_Doll_Thorn"))
        || !Take(TEXT("Fixed_Cat_Name"))) return false;
    TestFalse(TEXT("인형과 이름은 기존 비약·선물의 택일에 영향 없음"), Town.Use(TEXT("Gift_Glass")));

    if (!Visit(TEXT("CherryBlossom"), 2)) return false;
    const auto Letter = Preview(TEXT("Fixed_Letter_Open"));
    const int32 BeforeLetter = Town.Member().Gold;
    if (!Take(TEXT("Fixed_Letter_Open"))) return false;
    TestEqual(TEXT("전시 장신구 가격"), Town.Member().Gold, BeforeLetter - 1);
    TestTrue(TEXT("전시된 장신구 지급"), Letter.FixedPreview.ToString().Contains(Town.Member().Items.Last().DisplayName.ToString())
        && Town.Member().Items.Last().Tags.HasTag(Tag(TEXT("Item.Accessory"))));
    if (!Take(TEXT("Fixed_Petal_Late")) || !Take(TEXT("Fixed_Seat_Tea"))) return false;
    if (!TestTrue(TEXT("휴식권 식사 및 재저장"), Town.Edit([&](URunSaveGame& Save)
    {
        const auto& Guest = Save.Party[0];
        const int32 Before = Guest.Gold;
        const auto Menu = RunInnTable::Menu(Save.TargetRun, Save.EncounterProgress, Guest);
        FRunInnSelection Meal;
        Meal.Option = Menu.Meal;
        return Menu.bPrepaid && RunInnTable::Apply(Save, 0, Meal, Town.Error)
            && Before == Guest.Gold && !RunFixedEvents::Ticket(Save.TargetRun.TownEncounter, Guest.CharacterId);
    }))) return false;
    TestNull(TEXT("재접속해도 사용한 휴식권 소진"), RunFixedEvents::Ticket(Events(), Town.Member().CharacterId));
    if (!Visit(TEXT("CherryBlossom"), 2) || !Take(TEXT("Fixed_Seat_Sword"))) return false;
    TestTrue(TEXT("물려받은 검은 판매 불가"), Town.Member().Items.Last().bSaleLocked && !RunItemSaleRules::GetLockReason(Town.Member().Items.Last()).IsEmpty());

    if (!Visit(TEXT("Crystal"), 5)) return false;
    const auto Original = Preview(TEXT("Fixed_Bell_Replay"));
    if (!TestTrue(TEXT("수정 종의 음과 전시품"), Original.BellTone >= 1 && Original.BellTone <= 3
        && !Original.FixedPreview.IsEmpty())) return false;
    const int32 BeforeBell = Town.Member().Gold;
    if (!Take(TEXT("Fixed_Bell_Replay")) || !Town.Run->LoadStandaloneCheckpoint(Town.Error)) return false;
    TestEqual(TEXT("재감정 1G"), Town.Member().Gold, BeforeBell - 1);
    const auto Replay = Preview(TEXT("Fixed_Bell_Replay"));
    TestTrue(TEXT("재감정과 이어하기에도 답과 장신구 유지"), Replay.BellTone == Original.BellTone && Replay.FixedPreview.EqualTo(Original.FixedPreview)
        && Replay.Remaining == 1);
    const FName Answers[] = {TEXT("Fixed_Bell_Low"), TEXT("Fixed_Bell_Mid"), TEXT("Fixed_Bell_High")};
    if (!Take(Answers[Original.BellTone - 1])) return false;
    TestTrue(TEXT("정답이면 전시품 수령"), Original.FixedPreview.ToString().Contains(Town.Member().Items.Last().DisplayName.ToString()));
    TestFalse(TEXT("선택 후 재감정 불가"), Town.Use(TEXT("Fixed_Bell_Replay")));
    if (!Take(TEXT("Fixed_Prism_Split")) || !Take(TEXT("Fixed_Crack_Shield"))) return false;
    const auto Effects = RunFixedEvents::CombatEffects(Events(), 5, Town.Member().CharacterId);
    TestTrue(TEXT("프리즘과 결정 동시 이용"), Effects.HasTagExact(Tag(TEXT("Town.Fixed.Prism.Split"))) && Effects.HasTagExact(Tag(TEXT("Town.Fixed.Crack.Shield"))));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownEquipmentUpgradeTest, "ProjectA.Run.TownEncounters.EquipmentUpgrade", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownEquipmentUpgradeTest::RunTest(const FString& Parameters)
{
    using namespace RunTownEncounters;
    for (const bool bPearl : {true, false})
    {
        FTownEncounterFixture Town;
        const int32 Visit = bPearl ? 9 : 5;
        if (!TestTrue(TEXT("개조 장소에 도착"), Town.Visit(bPearl ? TEXT("Atlantis") : TEXT("Steam"), Visit))) return false;
        const auto* Event = Find(bPearl ? TEXT("Atlantis_Pearl") : TEXT("Steam_Engine"));
        if (!TestNotNull(TEXT("사건 등록"), Event)) return false;
        FGuid ItemId;
        const bool bReady = Town.Edit([&](URunSaveGame& Save)
        {
            auto& Member = Save.Party[0];
            const auto* Base = Save.ItemShopState.Catalog.FindByPredicate([](const auto& Item) { return Item.ItemId == TEXT("Weapon_Sword_White"); });
            FRandomStream Stream(83);
            FRunItemDefinition Item;
            if (!Base || !RunWeaponSkillRules::Generate(*Base, Save.WeaponSkillRules, Stream, Item, Town.Error)) return false;
            ItemId = Item.ItemInstanceId;
            FRunEquipmentCommand Equip;
            Equip.CharacterId = Member.CharacterId;
            Equip.ItemIndex = Member.Items.Add(Item);
            Equip.ExpectedRevision = Member.Equipment.Revision;
            Equip.TargetSlot = URunEquipmentCatalog::GetWeaponSlot(0);
            return RunEquipmentRules::Apply(Member, Equip, Town.Error);
        });
        if (!TestTrue(TEXT("장착한 표준 검 저장"), bReady)) return false;
        const auto& State = Town.Run->GetTargetRunState().TownEncounter;
        auto View = MakeView(State, *Event, Town.Member().CharacterId, Visit, Town.Situation());
        RunTownRituals::Fill(*Town.Run, View, State, Event->Mode, Town.Run->GetPartyMembers(), Town.Member(), Visit);
        const auto* Pick = View.Rituals.FindByPredicate([&](const auto& Row) { return Row.Id.ToString().EndsWith(ItemId.ToString()); });
        if (!TestNotNull(TEXT("인스턴스별 개조 미리보기"), Pick)) return false;
        auto Order = Town.Command();
        Order.EncounterId = Event->Id;
        Order.OptionId = Pick->Id;
        Order.ExpectedUses = 0;
        const auto Use = [&]() { return Town.Run->UseTownEncounter(Town.Member().OwnerAccountId, Order, Town.Error); };
        if (!TestTrue(TEXT("확정과 재개"), Use() && Town.Run->LoadStandaloneCheckpoint(Town.Error) && Use())) return false;
        const auto& Member = Town.Member();
        const int32 Index = Member.Items.IndexOfByPredicate([&](const auto& Item) { return Item.ItemInstanceId == ItemId; });
        if (!TestTrue(TEXT("개조 장비 유지"), Member.Items.IsValidIndex(Index))) return false;
        TestEqual(TEXT("봉인 시에만 장착 해제"), RunEquipmentRules::IsItemEquipped(Member, Index), !bPearl);
        if (bPearl)
        {
            TestTrue(TEXT("봉인 중 재장착 불가"), !RunEquipmentRules::CanDrop(Member, Index, URunEquipmentCatalog::GetWeaponSlot(0), Town.Error));
            const bool bOpened = Town.Edit([&](URunSaveGame& Save)
            {
                FCombatReport Report;
                auto& Row = Report.Units.AddDefaulted_GetRef();
                Row.PartySlot = Save.Party[0].SlotIndex;
                Row.MagicalLoss = 23.f;
                Row.PhysicalLoss = 12.f;
                RunTownRituals::OpenPearls(Save, &Report);
                return Save.Party[0].Items[Index].Upgrade == FGameplayTag::RequestGameplayTag(TEXT("Item.Upgrade.Pearl.Prism"));
            });
            TestTrue(TEXT("마법 우세 진주 개방과 저장"), bOpened);
        }
        else
        {
            FCombatReportUnit Unit;
            for (int32 Cast = 1; Cast <= 7; ++Cast) TestEqual(TEXT("과열 경계"), Unit.AdvanceEngine(), Cast <= 4);
            TestEqual(TEXT("고장 상태 보존"), Unit.EngineHeat, 5);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownFairChoicesTest, "ProjectA.Run.TownEncounters.FairChoices", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownFairChoicesTest::RunTest(const FString& Parameters)
{
    using namespace RunTownEncounters;
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("축제 마을 도착"), Town.Visit(TEXT("Festival"), 2) && Town.SetGuest(50.f, 0.f, 12))) return false;
    const auto* Event = Find(TEXT("Festival_Maypole"));
    if (!TestNotNull(TEXT("리본 등록"), Event)) return false;
    const auto List = [&]()
    {
        const auto& State = Town.Run->GetTargetRunState().TownEncounter;
        auto View = MakeView(State, *Event, Town.Member().CharacterId, 2, Town.Situation());
        RunTownFair::Fill(*Town.Run, View, State, Town.Member(), 2);
        return View;
    };
    const auto Order = [&](FName Id)
    {
        auto Pick = Town.Command();
        Pick.EncounterId = Event->Id;
        Pick.ExpectedUses = List().Uses;
        Pick.OptionId = Id;
        const auto Account = Town.Member().OwnerAccountId;
        if (!Town.Run->UseTownEncounter(Account, Pick, Town.Error)) return false;
        return Town.Run->LoadStandaloneCheckpoint(Town.Error) && Town.Run->UseTownEncounter(Account, Pick, Town.Error);
    };
    TestEqual(TEXT("첫 단계만 표시"), List().Rituals.Num(), 1);
    TestFalse(TEXT("참가비 없이 상품 수령 차단"), Order(TEXT("Festival_Maypole_Stop")));
    if (!TestTrue(TEXT("첫 매듭 확정"), Order(TEXT("Festival_Maypole_Start")))) return false;
    TestEqual(TEXT("입장료 한 번 차감"), Town.Member().Gold, 11);
    TestEqual(TEXT("수령과 두 가지 도전"), List().Rituals.Num(), 3);
    if (!TestTrue(TEXT("도전 종료"), Order(TEXT("Festival_Maypole_Stop")))) return false;
    TestEqual(TEXT("중복 수령 없음"), Town.Member().Gold, 13);
    FRunPartyMember Supported = Town.Member();
    Supported.TownGrowth.Effects.AddTag(RunTownFair::Tag(TEXT("Guild.Weapon")));
    const auto Weapon = FRunEncounterOffer::GetBasicItemShopTag();
    const auto Armor = FRunEncounterOffer::GetArmorItemShopTag();
    int32 Price = 5;
    TestTrue(TEXT("다른 사람이 먼저 가격을 올려도 길드 지원"), RunTownFair::Shop(Supported, Weapon, true, Price) && Price == 0);
    TestTrue(TEXT("한 번만 지급"), RunTownFair::SpendGuildReroll(Supported, Weapon) && !RunTownFair::SpendGuildReroll(Supported, Weapon));
    Price = 1;
    TestTrue(TEXT("사용 후 정상 가격"), RunTownFair::Shop(Supported, Weapon, true, Price) && Price == 1);
    TestFalse(TEXT("사용 뒤에도 맞은편 리롤 불가"), RunTownFair::Shop(Supported, Armor, true, Price));
    TestTrue(TEXT("끝난 사건 닫기"), List().Rituals.IsEmpty());
    TestFalse(TEXT("다시 도전 금지"), Order(TEXT("Festival_Maypole_Start")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownRitualTest, "ProjectA.Run.TownEncounters.Rituals", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownRitualTest::RunTest(const FString& Parameters)
{
    using namespace RunTownEncounters;
    for (const bool bMirror : {false, true})
    {
        FTownEncounterFixture Town;
        if (!TestTrue(TEXT("의식이 열리는 마을"), Town.Visit(bMirror ? TEXT("SaltLake") : TEXT("Crystal"), 6))) return false;
        const bool bReady = Town.Edit([&](URunSaveGame& Save)
        {
            auto& Member = Save.Party[0];
            const auto* Base = Save.ItemShopState.Catalog.FindByPredicate([](const FRunItemDefinition& Item) { return Item.ItemId == TEXT("Weapon_Sword_White"); });
            FRandomStream Random(27);
            FRunItemDefinition Copy;
            if (!Base || !RunWeaponSkillRules::Generate(*Base, Save.WeaponSkillRules, Random, Copy, Town.Error)) return false;
            FRunEquipmentCommand Equip;
            Equip.CharacterId = Member.CharacterId;
            Equip.ItemIndex = Member.Items.Add(Copy);
            Equip.TargetSlot = URunEquipmentCatalog::GetWeaponSlot(0);
            Equip.ExpectedRevision = Member.Equipment.Revision;
            if (!RunEquipmentRules::Apply(Member, Equip, Town.Error)) return false;
            Member.TownGrowth.Strength = 10;
            Save.TargetRun.TownEncounter.Mirrors.Reset();
            RunTownRituals::Prepare(Save);
            return true;
        });
        if (!TestTrue(TEXT("착용 무기와 성장 기록 저장"), bReady)) return false;
        const auto Choices = [&](FName Id)
        {
            const auto* Event = Find(Id);
            const auto& State = Town.Run->GetTargetRunState().TownEncounter;
            auto View = MakeView(State, *Event, Town.Member().CharacterId, 6, Town.Situation());
            RunTownRituals::Fill(*Town.Run, View, State, Event->Mode, Town.Run->GetPartyMembers(), Town.Member(), 6);
            return View;
        };
        const auto Commit = [&](const FRunTownEncounterView& View, const FRunRitualOption& Pick)
        {
            auto Order = Town.Command();
            Order.EncounterId = View.EncounterId;
            Order.ExpectedUses = View.Uses;
            Order.OptionId = Pick.Id;
            auto Bad = Order;
            Bad.OptionId = TEXT("NotAnOption");
            const auto Account = Town.Member().OwnerAccountId;
            TestFalse(TEXT("위조한 선택 거절"), Town.Run->UseTownEncounter(Account, Bad, Town.Error));
            if (!Town.Run->UseTownEncounter(Account, Order, Town.Error)) return false;
            return Town.Run->LoadStandaloneCheckpoint(Town.Error) && Town.Run->UseTownEncounter(Account, Order, Town.Error);
        };
        const auto View = Choices(bMirror ? TEXT("SaltLake_Mirror") : TEXT("Crystal_Extract"));
        if (!TestTrue(TEXT("의식 선택지"), !View.Rituals.IsEmpty())) return false;
        const auto Old = Town.Member();
        const auto Stats = Town.Stats();
        if (!TestTrue(TEXT("의식 확정·저장·중복 요청"), Commit(View, View.Rituals[0]))) return false;
        if (bMirror)
        {
            const auto& Now = Town.Member();
            const auto& Growth = Now.TownGrowth;
            TestEqual(TEXT("교환해도 골드 유지"), Now.Gold, Old.Gold);
            TestEqual(TEXT("가방 개수 유지"), Now.Items.Num(), Old.Items.Num());
            TestEqual(TEXT("성장 합 보존"), Growth.Strength + Growth.Agility + Growth.Intelligence + Growth.MaxHP, 10);
            TestNotEqual(TEXT("다른 무기 계열"), Now.Items.Last().ItemId, Old.Items.Last().ItemId);
            TestEqual(TEXT("같은 장비 등급"), RunWorkshop::Rank(Now.Items.Last()), RunWorkshop::Rank(Old.Items.Last()));
            continue;
        }
        TestEqual(TEXT("결정화 비용"), Town.Stats().MaxHP, FMath::RoundToFloat(Stats.MaxHP * 0.8f));
        const auto Manage = Choices(TEXT("Crystal_Soul"));
        if (!TestTrue(TEXT("장착과 파괴"), Manage.Rituals.Num() >= 2)) return false;
        if (!TestTrue(TEXT("다른 동료가 장착"), Commit(Manage, Manage.Rituals[1]))) return false;
        TestTrue(TEXT("장착자 전투 스킬"), RunTownEffects::Soul(Town.Member(1).TownGrowth.Effects).IsValid());
        const auto Destroy = Choices(TEXT("Crystal_Soul"));
        if (!TestTrue(TEXT("주인이 파괴"), !Destroy.Rituals.IsEmpty() && Commit(Destroy, Destroy.Rituals[0]))) return false;
        TestEqual(TEXT("최대 HP 복원"), Town.Stats().MaxHP, Stats.MaxHP);
        TestFalse(TEXT("공유 종료"), RunTownEffects::Soul(Town.Member(1).TownGrowth.Effects).IsValid());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownEarlyChoicesTest, "ProjectA.Run.TownEncounters.EarlyChoices", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownEarlyChoicesTest::RunTest(const FString& Parameters)
{
    using namespace RunTownEncounters;
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("초반 고정 사건을 위한 마을 도착"), Town.Visit(TEXT("Snow"), 2))) return false;
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
    if (!Save) return false;
    const auto* Sword = Save->ItemShopState.Catalog.FindByPredicate([](const auto& Item) { return Item.ItemId == TEXT("Weapon_Sword_White"); });
    FRunItemDefinition Gift;
    FRandomStream Random(72);
    if (!Sword || !RunWeaponSkillRules::Generate(*Sword, Save->WeaponSkillRules, Random, Gift, Town.Error)) return false;
    FRunPartyMember Initial = Save->Party[0];
    Initial.Items.Add(Gift);
    ++Initial.Equipment.Revision;
    Initial.Gold = 20;
    Initial.CurrentHP = 40.f;
    auto& Member = Save->Party[0];
    auto& Records = Save->TargetRun.TownEncounter.Records;
    const int32 BaseCount = Records.Num();
    TArray<FRunTownDefinition> Towns;
    if (!RunTownLayout::LoadDefinitions(Towns, Town.Error)) return false;
    int32 Events = 0;
    int32 Choices = 0;
    FName Bid;
    for (const auto& Definition : Towns)
    {
        for (const auto* Event : FindInTown(Definition.TownTag))
        {
            if (!RunTownEarlyEvents::Handles(*Event)) continue;
            ++Events;
            for (const auto& Option : Event->Options)
            {
                Member = Initial;
                Records.SetNum(BaseCount);
                auto Order = Town.Command();
                Order.EncounterId = Event->Id;
                Order.OptionId = Option.Id;
                while (Order.ExpectedUses < Event->Uses && !RunTownEarlyEvents::Visible(Option, Order.ExpectedUses)) ++Order.ExpectedUses;
                if (RunTownEarlyEvents::NeedsItem(&Option))
                {
                    Order.Materials = {Gift.ItemInstanceId};
                    Order.EquipmentRevision = Member.Equipment.Revision;
                }
                if (!TestTrue(Option.Id.ToString(), RunTownEarlyEvents::Apply(*Save, Member, *Event, Order, Town.Error))) return false;
                ++Choices;
                auto& Record = Records.Last();
                if (!TestTrue(TEXT("비용과 장비 기록 검증"), RunTownEarlyEvents::Validate(*Save, *Event, Record))) return false;
                ++Record.Gold;
                TestFalse(TEXT("금액 위변조 거부"), RunTownEarlyEvents::Validate(*Save, *Event, Record));
                --Record.Gold;
                if (Event->Id == TEXT("DesertOasis_Auction") && !Record.EarlyGoods.IsEmpty())
                {
                    if (Bid.IsNone()) Bid = Record.EarlyGoods[0];
                    TestEqual(TEXT("모래가 빠져도 같은 경매 물품"), Record.EarlyGoods[0], Bid);
                }
                int32 Shield = 0;
                TestTrue(TEXT("해당 퀘스트에만 적용"), RunTownEarlyEvents::CombatEffects(Save->TargetRun, 2, Member.CharacterId, Shield).HasTagExact(Option.Early));
                TestTrue(TEXT("다음 전투에서 소멸"), RunTownEarlyEvents::CombatEffects(Save->TargetRun, 3, Member.CharacterId, Shield).IsEmpty());
                if (Option.Id == TEXT("WorldTree_Roots_Old")) TestEqual(TEXT("흰색 장비 뿌리 보호막"), Shield, 8);
                if (Option.Id == TEXT("Glacier_Torch_Crack"))
                {
                    TArray<FRunMonsterDefinition> Roster = {Save->TargetRun.LevelDesign.Catalog[0]};
                    RunTownEarlyEvents::AddMonster(Save->TargetRun, 2, Roster);
                    TestTrue(TEXT("얼음을 깨면 적 한 마리 추가"), Roster.Num() == 2 && Roster.Last().MonsterId == TEXT("SnowBear"));
                }
                if (Option.Id == TEXT("Snow_Egg_Keep"))
                {
                    FCombatReport Report;
                    Report.Units.AddDefaulted_GetRef().PartySlot = Member.SlotIndex;
                    Report.UnitTotals.AddDefaulted();
                    if (!RunTownEarlyEvents::Settle(*Save, &Report, true, Town.Error) || !RunTownEarlyEvents::Settle(*Save, &Report, true, Town.Error)) return false;
                    TestEqual(TEXT("손상 없는 달걀 한 번만 정산"), Member.Gold, Initial.Gold + 4);
                }
            }
        }
    }
    TestEqual(TEXT("11개 마을의 추가 고정 사건"), Events, 22);
    TestEqual(TEXT("실행한 선택지 수"), Choices, 62);
    auto Hold = Town.Command(TEXT("Snow_Egg_Keep"));
    if (!TestTrue(TEXT("실제 온천 마을에서 달걀 지키기 수락"), Town.Run->UseTownEncounter(Town.Member().OwnerAccountId, Hold, Town.Error))) return false;
    if (!TestTrue(TEXT("저장 후 복구"), Town.Run->LoadStandaloneCheckpoint(Town.Error))) return false;
    Hold.RequestId = FGuid::NewGuid();
    TestFalse(TEXT("다른 요청으로 같은 방문 보상 중복 불가"), Town.Run->UseTownEncounter(Town.Member().OwnerAccountId, Hold, Town.Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownFinalCheckpointTest, "ProjectA.Run.TownEncounters.FinalCheckpoint", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownFinalCheckpointTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("9구간까지 카탈로그·장비·상점 이력 저장"), Town.Visit(TEXT("Giant"), 9))) return false;
    auto& Run = *Town.Run;
    for (int32 Loss = 0; Loss < 2; ++Loss)
    {
        if (!Town.WinNextCombat()) return false;
        const int32 Index = Run.GetCompletedNodes().Num();
        if ((Run.GetPhase() != ERunPhase::Map && !Run.LeaveRunEncounter()) || !Run.GetNodes().IsValidIndex(Index)
            || !Run.BeginEncounter(Run.GetNodes()[Index].NodeId) || !Run.MarkCombatStarted()
            || !Run.CompleteEncounter(ECombatResult::Defeat, {{0, 0.f}, {1, 0.f}, {2, 0.f}, {3, 0.f}}) || !RunRewardTests::ContinueWithFirstTown(Run)) return false;
    }
    while (Run.GetCompletedNodes().Num() < 23) if (!Town.WinNextCombat()) return false;
    if (!TestTrue(TEXT("마지막 퀘스트 복귀 후 재접속"), Run.LoadStandaloneCheckpoint(Town.Error))) return false;
    const int64 Bytes = IFileManager::Get().FileSize(*FRunCheckpointStorage::GetSlotPath(Town.Slot));
    AddInfo(FString::Printf(TEXT("12구간 체크포인트 %lld바이트"), Bytes));
    TestTrue(TEXT("마지막 마을 체크포인트가 저장됨"), Bytes > 0);
    TestEqual(TEXT("마지막 PvP 직전 복구"), Town.Run->GetCompletedNodes().Num(), 23);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownGeneralEventTest, "ProjectA.Run.TownEncounters.GeneralEvents", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownGeneralEventTest::RunTest(const FString& Parameters)
{
    const auto Add = [](FTownEncounterFixture& Town, FName Id, FGuid& Instance)
    {
        return Town.Edit([&](URunSaveGame& Save)
        {
            const auto* Base = Save.ItemShopState.Catalog.FindByPredicate([&](const auto& Item) { return Item.ItemId == Id; });
            FRandomStream Random(71);
            FRunItemDefinition Copy;
            if (!Base || !RunWeaponSkillRules::Generate(*Base, Save.WeaponSkillRules, Random, Copy, Town.Error)) return false;
            Instance = Copy.ItemInstanceId;
            Save.Party[0].Items.Add(MoveTemp(Copy));
            ++Save.Party[0].Equipment.Revision;
            return true;
        });
    };
    const auto Use = [](FTownEncounterFixture& Town, const FRunTownEncounterCommand& Order)
    {
        return Town.Run->UseTownEncounter(Town.Member().OwnerAccountId, Order, Town.Error);
    };
    FTownEncounterFixture Lake;
    FGuid Weapon;
    if (!TestTrue(TEXT("소금호수 정령과 여분 검"), Lake.Visit(TEXT("SaltLake"), 6) && Add(Lake, TEXT("Weapon_Sword_White"), Weapon))) return false;
    auto Answer = Lake.Command(TEXT("Original"));
    Answer.EncounterId = TEXT("SaltLake_Weapon");
    Answer.Materials.Add(Weapon);
    Answer.EquipmentRevision = Lake.Member().Equipment.Revision - 1;
    TestFalse(TEXT("오래된 무기 목록 거부"), Use(Lake, Answer));
    ++Answer.EquipmentRevision;
    const int32 Before = Lake.Member().Gold;
    const int32 Items = Lake.Member().Items.Num();
    for (const FName Option : {FName(TEXT("Gold")), FName(TEXT("Silver"))})
    {
        auto Risk = Answer;
        Risk.OptionId = Option;
        bool bSuccess = false;
        bool bLost = false;
        for (int32 Seed = 1; Seed < 100 && !(bSuccess && bLost); ++Seed)
        {
            TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Lake.Slot, Lake.Error)));
            if (!Save) return false;
            auto& Member = Save->Party[0];
            const int32 Sale = RunItemSaleRules::GetPrice(Member.Items.Last());
            if (!RunGeneralEvents::Apply(*Save, Member, Risk, RunTownEncounters::EMode::LakeWeapon, FRandomStream(Seed), Lake.Error)) return false;
            if (Save->TargetRun.TownEncounter.Records.Last().bFailedChoice)
            {
                bLost = Member.Items.Num() == Items - 1;
                continue;
            }
            const auto& Reward = Member.Items.Last();
            bSuccess = Reward.ItemInstanceId == Weapon && Reward.LakeMetal.IsValid();
            TestEqual(TEXT("황금만 판매 보너스"), RunItemSaleRules::GetPrice(Reward), Sale + (Option == TEXT("Gold") ? 3 : 0));
            TestTrue(TEXT("특수 무기 이름"), RunItemPresentation::BaseName(Reward).ToString().Contains(Option == TEXT("Gold") ? TEXT("황금") : TEXT("은빛")));
        }
        TestTrue(TEXT("원래 무기 유지와 적발 소실"), bSuccess && bLost);
    }
    if (!TestTrue(TEXT("정직 보상 수령과 중복 방지"), Use(Lake, Answer) && Use(Lake, Answer))) return false;
    TestEqual(TEXT("정직 보상 1G"), Lake.Member().Gold, Before + 1);
    TestEqual(TEXT("원품 유지"), Lake.Member().Items.Num(), Items);
    FTownEncounterFixture Giant;
    if (!TestTrue(TEXT("거인 식탁 방문"), Giant.Visit(TEXT("Giant"), 5))) return false;
    auto Meal = Giant.Command(TEXT("Eat"));
    Meal.EncounterId = TEXT("Giant_Table");
    if (!TestTrue(TEXT("첫 접시와 재전송"), Use(Giant, Meal) && Use(Giant, Meal))) return false;
    const auto Food = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Feast.Food"));
    TestTrue(TEXT("만피이면 음식 보관"), Giant.Member().TownGrowth.Effects.HasTagExact(Food));
    Meal.RequestId = FGuid::NewGuid();
    TestFalse(TEXT("이전 접시 재주문 거부"), Use(Giant, Meal));
    ++Meal.ExpectedUses;
    Meal.OptionId = TEXT("Stop");
    if (!TestTrue(TEXT("식사 중단"), Use(Giant, Meal) && Giant.Run->LoadStandaloneCheckpoint(Giant.Error))) return false;
    Meal.RequestId = FGuid::NewGuid();
    ++Meal.ExpectedUses;
    Meal.OptionId = TEXT("Eat");
    TestFalse(TEXT("이어하기 뒤 식사 재개 금지"), Use(Giant, Meal));
    if (!TestTrue(TEXT("다음 PvE 종료"), Giant.WinNextCombat())) return false;
    TestFalse(TEXT("PvP에는 음식 없음"), Giant.Member().TownGrowth.Effects.HasTagExact(Food));
    FTownEncounterFixture Spider;
    FGuid Sword;
    FGuid Hands;
    if (!TestTrue(TEXT("거미 마을 방문"), Spider.Visit(TEXT("Spider"), 2))) return false;
    if (!TestTrue(TEXT("검과 장갑 준비"), Add(Spider, TEXT("Weapon_Sword_White"), Sword) && Add(Spider, TEXT("Armor_Hands_White_Str"), Hands))) return false;
    if (!Spider.SetGuest(Spider.Member().CurrentHP, Spider.Member().CurrentMP, 3)) return false;
    const auto Damage = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Web.Damage"));
    auto Link = Spider.Command(Damage.GetTagName());
    Link.EncounterId = TEXT("Spider_Weave");
    Link.EquipmentRevision = Spider.Member().Equipment.Revision;
    Link.Materials = {Sword, Sword};
    TestFalse(TEXT("같은 장비 두 번 거부"), Use(Spider, Link));
    Link.Materials[1] = Hands;
    if (!TestTrue(TEXT("두 장비 연결"), Use(Spider, Link) && Use(Spider, Link))) return false;
    TestEqual(TEXT("직조 비용 한 번만"), Spider.Member().Gold, 1);
    const auto Change = [&](FGuid Id, FGameplayTag Slot)
    {
        FRunEquipmentCommand Command;
        Command.CharacterId = Spider.Member().CharacterId;
        Command.ExpectedRevision = Spider.Member().Equipment.Revision;
        Command.ItemIndex = Spider.Member().Items.IndexOfByPredicate([Id](const auto& Item) { return Item.ItemInstanceId == Id; });
        Command.TargetSlot = Slot;
        return Spider.Run->ChangeEquipment(Spider.Member().OwnerAccountId, Command, Spider.Error);
    };
    const auto GloveSlot = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Hands"));
    if (!TestTrue(TEXT("검만 착용"), Change(Sword, URunEquipmentCatalog::GetWeaponSlot(0)))) return false;
    TestFalse(TEXT("한쪽만 착용하면 미발동"), Spider.Member().TownGrowth.Effects.HasTagExact(Damage));
    if (!TestTrue(TEXT("두 장비 착용"), Change(Hands, GloveSlot))) return false;
    TestTrue(TEXT("두 장비 직격 보너스"), Spider.Member().TownGrowth.Effects.HasTagExact(Damage));
    if (!TestTrue(TEXT("장갑 벗기"), Change(Hands, {}))) return false;
    TestFalse(TEXT("벗으면 정지"), Spider.Member().TownGrowth.Effects.HasTagExact(Damage));
    if (!TestTrue(TEXT("다시 장착 후 저장 복구"), Change(Hands, GloveSlot) && Spider.Run->LoadStandaloneCheckpoint(Spider.Error))) return false;
    TestTrue(TEXT("재착용으로 보너스 복원"), Spider.Member().TownGrowth.Effects.HasTagExact(Damage));
    if (!Change(Hands, {})) return false;
    TStrongObjectPtr<URunSaveGame> Final(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Spider.Slot, Spider.Error)));
    if (!Final) return false;
    auto& Owner = Final->Party[0];
    const int32 Index = Owner.Items.IndexOfByPredicate([Hands](const auto& Item) { return Item.ItemInstanceId == Hands; });
    if (!RunEquipmentRules::RemoveBagItem(Owner, Index, Spider.Error)) return false;
    RunGeneralEvents::Prepare(*Final);
    TestTrue(TEXT("한쪽 처분으로 연결 종료"), Final->TargetRun.TownEncounter.Records.Last().bWebBroken && RunGeneralEvents::Validate(*Final));
    Owner.TownGrowth.Effects.AddTag(Damage);
    TestFalse(TEXT("연결 해제 후 보너스 위조 거부"), RunGeneralEvents::Validate(*Final));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownNoonDuelTest, "ProjectA.Run.TownEncounters.NoonDuel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownNoonDuelTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("무법자 마을 도착"), Town.Visit(TEXT("Outlaw"), 5))) return false;
    auto& Run = *Town.Run;
    const int32 Index = Run.GetCompletedNodes().Num();
    const auto Posters = RunNoonDuel::Posters();
    const auto Moves = RunNoonDuel::Moves();
    if (!TestEqual(TEXT("수배서 세 장"), Posters.Num(), 3) || !TestEqual(TEXT("첫 수 세 가지"), Moves.Num(), 3)) return false;
    TStrongObjectPtr<URunSaveGame> Ready(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
    if (!Ready) return false;
    TestTrue(TEXT("확정 전 상대 첫 수 비공개"), RunNoonDuel::Reveal(Ready->TargetRun, Index).IsEmpty());
    const auto Submit = [&](const auto& Request) { return Run.UseTownEncounter(Town.Member().OwnerAccountId, Request, Town.Error); };
    FGameplayTag FirstReply;
    for (int32 Attempt = 0; Attempt < 4; ++Attempt)
    {
        if (!FRunCheckpointStorage::Save(Ready.Get(), Town.Slot, Town.Error) || !Run.LoadStandaloneCheckpoint(Town.Error)) return false;
        const auto& Poster = Posters[Attempt % 3];
        const auto& Move = Moves[(Attempt / 3 + Attempt) % 3];
        const bool bWin = Attempt < 3;
        auto Request = Town.Command();
        Request.EncounterId = TEXT("Outlaw_Duel");
        Request.OptionId = Poster.Choice(Move.Tag);
        if (!TestTrue(TEXT("수배서와 첫 수 동시 저장"), Submit(Request) && Run.LoadStandaloneCheckpoint(Town.Error))) return false;
        const auto& State = Run.GetTargetRunState();
        if (!TestEqual(TEXT("결투 당사자만 출전"), Run.GetNoonDuelParticipant(), Town.Member().CharacterId)) return false;
        const auto& Duel = State.TownEncounter.Duels.Last();
        TestTrue(TEXT("선택 저장 후 양쪽 행동 공개"), Duel.Opening == Move.Tag && Duel.Reply.IsValid() && !RunNoonDuel::Reveal(State, Index).IsEmpty());
        if (Attempt == 0) FirstReply = Duel.Reply;
        if (Attempt == 3) TestTrue(TEXT("내 행동에 따라 상대가 수를 바꾸지 않음"), FirstReply == Duel.Reply);
        const auto Timing = RunPveDifficulty::GetAttackTuning(State, Index, 1);
        if (Move.Tag == Duel.Reply) TestTrue(TEXT("같은 수는 동시 시작"), Timing.EnemyDelay == 0.f && Timing.PlayerDelay == 0.f);
        else if (Move.Beats == Duel.Reply) TestTrue(TEXT("이긴 수는 상대 충전만 늦춤"), Timing.EnemyDelay == 1.f && Timing.PlayerDelay == 0.f);
        else TestTrue(TEXT("진 수는 내 충전만 늦춤"), Timing.EnemyDelay == 0.f && Timing.PlayerDelay == 1.f);
        TStrongObjectPtr<URunSaveGame> Forged(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
        if (!Forged) return false;
        Forged->TargetRun.TownEncounter.Duels.Last().Reply = {};
        TestFalse(TEXT("상대 첫 수를 지운 저장 거부"), RunNoonDuel::Validate(*Forged));
        Request.OptionId = Poster.Choice(Move.Beats);
        TestFalse(TEXT("공개한 뒤 요청 바꿔치기 차단"), Submit(Request));
        Request.RequestId = FGuid::NewGuid();
        TestFalse(TEXT("재접속 후 다시 선택 불가"), Submit(Request));
        TestFalse(TEXT("결투를 건너뛸 수 없음"), Run.SkipPveQuest());
        if (!Run.LeaveRunEncounter()) return false;
        TArray<FRunPveDifficultyOffer> Offers;
        if (!RunPveDifficulty::BuildOffers(Run.GetTargetRunState(), Index, Offers, Town.Error) || Offers.Num() != 1
            || Offers[0].EnemyRoster.Num() != 1 || Offers[0].EnemyRoster[0].MonsterId != Poster.Monster) return false;
        const int32 Lives = Run.GetTargetRunState().GetLivesRemaining();
        const int32 Gold = Town.Member().Gold;
        const int32 AllyGold = Town.Member(1).Gold;
        if (!Run.BeginEncounter(Run.GetNodes()[Index].NodeId, Offers[0].DifficultyTag) || !Run.MarkCombatStarted()
            || !Run.CompleteEncounter(bWin ? ECombatResult::Victory : ECombatResult::Defeat) || !Run.LoadStandaloneCheckpoint(Town.Error)) return false;
        TestEqual(TEXT("승리한 당사자에게만 현상금 지급"), Town.Member().Gold, Gold + (bWin ? Poster.Gold : 0));
        TestEqual(TEXT("동료에게는 미지급"), Town.Member(1).Gold, AllyGold);
        TestEqual(TEXT("결투에서 목숨은 유지"), Run.GetTargetRunState().GetLivesRemaining(), Lives);
        TestEqual(TEXT("결투는 일반 퀘스트를 소모하지 않음"), Run.GetCompletedNodes().Num(), Index);
        TestFalse(TEXT("결투 후 파티 출전 복구"), Run.GetNoonDuelParticipant().IsValid());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownDragonTrialTest, "ProjectA.Run.TownEncounters.DragonTrial", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownDragonTrialTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("9구간 용 사원 도착"), Town.Visit(TEXT("DragonBones"), 9))) return false;
    auto& Run = *Town.Run;
    const int32 Index = Run.GetCompletedNodes().Num();
    const FName Node = Run.GetNodes()[Index].NodeId;
    const int32 Lives = Run.GetTargetRunState().GetLivesRemaining();
    const auto Rules = RunDragonTrial::Choices();
    if (!TestEqual(TEXT("세 용 제공"), Rules.Num(), 3)) return false;
    TStrongObjectPtr<URunSaveGame> Ready(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
    if (!Ready) return false;
    const auto Submit = [&](const auto& Request) { return Run.UseTownEncounter(Town.Member().OwnerAccountId, Request, Town.Error); };
    for (int32 Attempt = 0; Attempt < 4; ++Attempt)
    {
        const auto& Rule = Rules[Attempt % Rules.Num()];
        const bool bOath = Attempt % 2 == 1;
        const bool bWin = Attempt < 3;
        if (!FRunCheckpointStorage::Save(Ready.Get(), Town.Slot, Town.Error) || !Run.LoadStandaloneCheckpoint(Town.Error)) return false;
        const auto* Prize = RunDragonTrial::Reward(Ready->ItemShopState.Catalog, Rule.Trophy);
        if (!TestTrue(TEXT("별도 전용 장비 연결"), Prize && RunWorkshop::Rank(*Prize) == 4)) return false;
        auto Request = Town.Command();
        Request.EncounterId = TEXT("Dragon_Trial");
        Request.OptionId = Rule.Option(bOath);
        if (!TestTrue(TEXT("용의 시련 선택 후 재개"), Submit(Request) && Run.LoadStandaloneCheckpoint(Town.Error))) return false;
        TestTrue(TEXT("이미 처리된 요청 재전송"), Submit(Request));
        Request.RequestId = FGuid::NewGuid();
        Request.OptionId = Rules[(Attempt + 1) % Rules.Num()].Option(!bOath);
        TestFalse(TEXT("상대와 서약 변경 금지"), Submit(Request));
        TestFalse(TEXT("결정 후 건너뛰기 금지"), Run.SkipPveQuest());
        if (!TestTrue(TEXT("게시판 열기"), Run.LeaveRunEncounter())) return false;
        TArray<FRunPveDifficultyOffer> Offers;
        if (!TestTrue(TEXT("특별전 하나만 먼저 표시"), RunPveDifficulty::BuildOffers(Run.GetTargetRunState(), Index, Offers, Town.Error)
            && Offers.Num() == 1 && Offers[0].EnemyRoster.Num() == 1)) return false;
        const auto& Opponent = Offers[0].EnemyRoster[0];
        TestEqual(TEXT("선택한 용만 출전"), Opponent.MonsterId, Rule.Monster);
        TestEqual(TEXT("9구간 상 총 HP의 1.5배"), Opponent.MaxHP, 1005.f);
        TArray<FRunTownEnemyStatus> Effects;
        RunDragonTrial::AddStatuses(Run.GetTargetRunState(), Index, Effects);
        if (Rule.Status.IsValid()) TestTrue(TEXT("용에 맞는 적중 상태와 양"), Effects.Num() == 1 && Effects[0].StatusTag == Rule.Status && Effects[0].Value == Rule.Amount);
        else TestTrue(TEXT("흑요석 용의 추가 방어도와 힘"), Opponent.Armor > 18.f && Opponent.Strength > 8.f);
        if (!TestTrue(TEXT("시련 전투 진입"), Run.BeginEncounter(Node, Offers[0].DifficultyTag) && Run.MarkCombatStarted())) return false;
        const float Damage = RunPveDifficulty::GetAttackTuning(Run.GetTargetRunState(), Index, 1).DamageScale;
        TestEqual(TEXT("서약에서만 적 피해 +25%"), Damage, bOath ? 1.25f : 1.f);
        const int32 Gold = Town.Member().Gold;
        const int32 Items = Town.Member().Items.Num();
        const int32 CompanionItems = Town.Member(1).Items.Num();
        if (!TestTrue(TEXT("승패 정산 및 재개"), Run.CompleteEncounter(bWin ? ECombatResult::Victory : ECombatResult::Defeat) && Run.LoadStandaloneCheckpoint(Town.Error))) return false;
        TestEqual(TEXT("시련은 퀘스트를 소모하지 않음"), Run.GetCompletedNodes().Num(), Index);
        TestEqual(TEXT("시련에서 패배해도 목숨 유지"), Run.GetTargetRunState().GetLivesRemaining(), Lives);
        TestEqual(TEXT("서약 승리만 추가 3G"), Town.Member().Gold, Gold + (bWin && bOath ? 3 : 0));
        TestEqual(TEXT("승리 시 직접 조작 캐릭터에게만 장비 한 개"), Town.Member().Items.Num(), Items + int32(bWin));
        TestEqual(TEXT("동료에게는 미지급"), Town.Member(1).Items.Num(), CompanionItems);
        if (bWin) TestEqual(TEXT("선택한 용의 보상"), Town.Member().Items.Last().ItemId, Prize->ItemId);
        TestFalse(TEXT("정산된 시련 재진입 금지"), RunDragonTrial::IsTrial(Run.GetTargetRunState(), Index));
        TestTrue(TEXT("일반 퀘스트 세 난이도 복구"), RunPveDifficulty::BuildOffers(Run.GetTargetRunState(), Index, Offers, Town.Error) && Offers.Num() == 3);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownFutureContractTest, "ProjectA.Run.TownEncounters.Future", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownFutureContractTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("시간의 마을 방문"), Town.Visit(TEXT("Clockwork"), 5))) return false;
    const auto& State = Town.Run->GetTargetRunState().TownEncounter;
    const auto* Offer = State.FutureOffers.FindByPredicate([&](const auto& Entry) { return Entry.TargetId == Town.Member().CharacterId; });
    if (!TestTrue(TEXT("도착 시 본인 장비 확정"), Offer && !Offer->Item.IsNone())) return false;
    const FName ItemId = Offer->Item;
    if (!Town.Run->LoadStandaloneCheckpoint(Town.Error)) return false;
    const auto Submit = [&](const auto& Order) { return Town.Run->UseTownEncounter(Town.Member().OwnerAccountId, Order, Town.Error); };
    auto Request = Town.Command();
    Request.EncounterId = TEXT("Time_Borrow");
    Request.OptionId = TEXT("Forged_Item");
    TestFalse(TEXT("미리 정한 장비 외에는 대여 금지"), Submit(Request));
    Request.OptionId = ItemId;
    const int32 Gold = Town.Member().Gold;
    if (!TestTrue(TEXT("재개 후 같은 물건 대여"), Submit(Request))) return false;
    TestTrue(TEXT("재전송은 추가 지급 없음"), Submit(Request));
    TestEqual(TEXT("무료 대여"), Town.Member().Gold, Gold);
    const auto& Loan = Town.Member().Items.Last();
    const FGuid LoanId = Loan.ItemInstanceId;
    const auto ById = [LoanId](const auto& Item) { return Item.ItemInstanceId == LoanId; };
    TestEqual(TEXT("주황색 1개"), RunWorkshop::Rank(Loan), 4);
    TestEqual(TEXT("첫 승리 전까지 남은 3승"), Loan.FutureWinsNeeded, 3);
    TestFalse(TEXT("판매 잠금"), RunItemSaleRules::GetLockReason(Loan).IsEmpty());
    TestFalse(TEXT("맞교환 불가"), RunWorkshop::CanOffer(Town.Member(), Town.Member().Items.Num() - 1, false));
    Request.RequestId = FGuid::NewGuid();
    TestFalse(TEXT("두 번째 대여 차단"), Submit(Request));
    FRunBagItemCommand Gift;
    Gift.CharacterId = Town.Member().CharacterId;
    Gift.RecipientId = Town.Member(1).CharacterId;
    Gift.ItemInstanceId = LoanId;
    Gift.ExpectedRevision = Town.Member().Equipment.Revision;
    TArray<FRunBagItemNotice> Notices;
    TestFalse(TEXT("대여품 전달 차단"), Town.Run->ChangeBagItem(Town.Member().OwnerAccountId, Gift, Notices, Town.Error));
    for (int32 Won = 1; Won <= 3; ++Won)
    {
        if (!TestTrue(TEXT("퀘스트 및 PvP 승리"), Town.WinNextCombat() && Town.WinNextCombat())) return false;
        const auto* Current = Town.Member().Items.FindByPredicate(ById);
        if (!TestTrue(TEXT("PvP 승리만 한 번 차감"), Current && Current->FutureWinsNeeded == 3 - Won)) return false;
    }
    TStrongObjectPtr<URunSaveGame> Due(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
    if (!Due) return false;
    const auto Restore = [&]() { return FRunCheckpointStorage::Save(Due.Get(), Town.Slot, Town.Error) && Town.Run->LoadStandaloneCheckpoint(Town.Error); };
    FRunTownEncounterCommand Repay;
    Repay.CharacterId = Repay.TargetId = Town.Member().CharacterId;
    Repay.Visit = Town.VisitNumber();
    Repay.RequestId = FGuid::NewGuid();
    Repay.EncounterId = TEXT("Time_Return");
    Repay.OptionId = TEXT("Return");
    Repay.Materials = {LoanId};
    Repay.EquipmentRevision = Town.Member().Equipment.Revision;
    if (!TestTrue(TEXT("빌린 장비를 그대로 상환"), Submit(Repay))) return false;
    TestFalse(TEXT("상환 후 가방에서 제거"), Town.Member().Items.ContainsByPredicate(ById));
    if (!Restore()) return false;
    if (!TestTrue(TEXT("상환 없이 퀘스트 건너뛰기"), Town.Run->SkipPveQuest())) return false;
    TestFalse(TEXT("역설 시 빌린 장비 소멸"), Town.Member().Items.ContainsByPredicate(ById));
    TestTrue(TEXT("역설은 최대 체력 30% 감소"), FMath::IsNearlyEqual(RunTownEffects::Combine(Town.Member().TownGrowth.Effects).MaxHPScale, 0.7f));
    const auto* Base = Due->ItemShopState.Catalog.FindByPredicate([ItemId](const auto& Item) { return Item.ItemId == ItemId; });
    FRandomStream Random(41);
    FRunItemDefinition Other;
    if (!Base || !RunWeaponSkillRules::Generate(*Base, Due->WeaponSkillRules, Random, Other, Town.Error)) return false;
    Repay.Materials = {Other.ItemInstanceId};
    Due->Party[0].Items.Add(MoveTemp(Other));
    Repay.EquipmentRevision = ++Due->Party[0].Equipment.Revision;
    if (!Restore() || !TestTrue(TEXT("다른 주황색을 대신 전송"), Submit(Repay))) return false;
    const auto* Owned = Town.Member().Items.FindByPredicate(ById);
    return TestTrue(TEXT("대신 갚은 뒤 소유권과 판매 허용"), Owned && !Owned->IsFutureLoan() && RunItemSaleRules::GetLockReason(*Owned).IsEmpty());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownCaravanContractTest, "ProjectA.Run.TownEncounters.Caravan", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownCaravanContractTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("유랑 상단 방문"), Town.Visit(TEXT("Caravan"), 2))) return false;
    const auto Submit = [&](const auto& Order) { return Town.Run->UseTownEncounter(Town.Member().OwnerAccountId, Order, Town.Error); };
    auto Request = Town.Command();
    Request.EncounterId = TEXT("Caravan_Crate");
    Request.OptionId = TEXT("Carry");
    if (!TestTrue(TEXT("봉인된 상자 수락"), Submit(Request))) return false;
    const auto Contents = Town.Run->GetTargetRunState().TownEncounter.Crate.Contents;
    TestTrue(TEXT("수락과 동시에 내용물 고정"), Contents.IsValid());
    TestTrue(TEXT("가방에 보관"), Town.Member().TownGrowth.Effects.HasTagExact(RunTownContracts::CrateTag()));
    Request.RequestId = FGuid::NewGuid();
    TestFalse(TEXT("중복 수락 차단"), Submit(Request));
    Request.EncounterId = TEXT("Caravan_Open");
    Request.OptionId = TEXT("Deliver");
    TestFalse(TEXT("도착 전 배달 금지"), Submit(Request));
    for (int32 Step = 1; Step <= 3; ++Step)
    {
        if (!TestTrue(TEXT("다음 마을 진행"), Town.WinNextCombat() && Town.WinNextCombat())) return false;
        if (!Town.Run->LoadStandaloneCheckpoint(Town.Error)) return false;
        const auto& Box = Town.Run->GetTargetRunState().TownEncounter.Crate;
        TestTrue(TEXT("재개 후 동일한 상자"), Box.Carrying() && Box.Contents == Contents);
    }
    TStrongObjectPtr<URunSaveGame> Due(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
    if (!Due) return false;
    const auto Restore = [&]() { return FRunCheckpointStorage::Save(Due.Get(), Town.Slot, Town.Error) && Town.Run->LoadStandaloneCheckpoint(Town.Error); };
    const int32 Gold = Town.Member().Gold;
    Request.Visit = Town.VisitNumber();
    if (!TestTrue(TEXT("세 번째 마을에서 수동 배달"), Submit(Request))) return false;
    TestEqual(TEXT("운반료 14G"), Town.Member().Gold, Gold + 14);
    TestFalse(TEXT("배달 후 소지칸 해제"), Town.Member().TownGrowth.Effects.HasTagExact(RunTownContracts::CrateTag()));
    if (!Restore() || !TestTrue(TEXT("건너뛰면 떠나기 전에 자동 배달"), Town.Run->SkipPveQuest())) return false;
    TestTrue(TEXT("자동 배달 완료"), Town.Run->GetTargetRunState().TownEncounter.Crate.bDelivered);
    TestEqual(TEXT("자동 배달 운반료"), Town.Member().Gold, Gold + 14);
    Request.OptionId = TEXT("Open");
    if (!Restore() || !TestTrue(TEXT("마지막에도 열 수 있음"), Submit(Request))) return false;
    TestTrue(TEXT("개봉 후 내용물 그대로"), Town.Run->GetTargetRunState().TownEncounter.Crate.Contents == Contents);
    const int32 Coins = Contents == FGameplayTag::RequestGameplayTag(TEXT("Town.Crate.Gold")) ? 10 : 0;
    TestEqual(TEXT("개봉 보수에서 배달비 제외"), Town.Member().Gold, Gold + Coins);
    TestFalse(TEXT("개봉 후 상자 제거"), Town.Member().TownGrowth.Effects.HasTagExact(RunTownContracts::CrateTag()));
    Request.RequestId = FGuid::NewGuid();
    TestFalse(TEXT("중복 개봉 차단"), Submit(Request));
    Due->TargetRun.TownEncounter.Crate.Contents = {};
    return TestFalse(TEXT("미확정 상자 저장 거부"), RunTownContracts::Validate(*Due));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownInscriptionTest, "ProjectA.Run.TownEncounters.Inscription", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownInscriptionTest::RunTest(const FString& Parameters)
{
    using namespace ProjectACombatTags;
    FTownEncounterFixture Town;
    const auto Glacier = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Glacier"));
    const bool bFound = Town.Visit(TEXT("Volcano"), 5, [&](const URunSaveGame& Save)
    {
        const auto* Next = RunTownLayout::SelectTown(Save.TargetRun, 10);
        return Next && Next->TownTag == Glacier;
    });
    if (!TestTrue(TEXT("용암 마을 직후 빙하 마을을 방문하는 경로"), bFound)) return false;
    FGuid Id;
    const bool bAdded = Town.Edit([&](URunSaveGame& Save)
    {
        const auto* Base = Save.ItemShopState.Catalog.FindByPredicate([](const FRunItemDefinition& Item) { return Item.ItemId == TEXT("Weapon_Sword_White"); });
        FRandomStream Random(27);
        FRunItemDefinition Copy;
        if (!Base || !RunWeaponSkillRules::Generate(*Base, Save.WeaponSkillRules, Random, Copy, Town.Error)) return false;
        Id = Copy.ItemInstanceId;
        Save.Party[0].Items.Add(MoveTemp(Copy));
        ++Save.Party[0].Equipment.Revision;
        return true;
    });
    if (!TestTrue(TEXT("가방에 새 검 추가"), bAdded)) return false;
    const auto Uses = [&](const FRunTownEncounterCommand& Request) { return Town.Run->UseTownEncounter(Town.Member().OwnerAccountId, Request, Town.Error); };
    const auto ById = [Id](const FRunItemDefinition& Item) { return Item.ItemInstanceId == Id; };
    auto Order = Town.Command();
    Order.EncounterId = TEXT("Volcano_Inscribe");
    Order.Materials.Add(Id);
    Order.EquipmentRevision = Town.Member().Equipment.Revision - 1;
    TestFalse(TEXT("오래된 목록으로 적용 금지"), Uses(Order));
    ++Order.EquipmentRevision;
    const int32 Gold = Town.Member().Gold;
    if (!TestTrue(TEXT("가방의 검에 화염 각인"), Uses(Order))) return false;
    TestTrue(TEXT("같은 요청 재전송 허용"), Uses(Order));
    TestEqual(TEXT("무료 각인"), Town.Member().Gold, Gold);
    TestEqual(TEXT("재전송으로 추가 변경 없음"), Town.Member().Equipment.Revision, Order.EquipmentRevision + 1);
    Order.RequestId = FGuid::NewGuid();
    Order.EquipmentRevision = Town.Member().Equipment.Revision;
    TestFalse(TEXT("방문당 한 번"), Uses(Order));
    FRunEquipmentCommand Equip;
    Equip.CharacterId = Town.Member().CharacterId;
    Equip.ItemIndex = Town.Member().Items.IndexOfByPredicate(ById);
    Equip.TargetSlot = URunEquipmentCatalog::GetWeaponSlot(0);
    Equip.ExpectedRevision = Town.Member().Equipment.Revision;
    if (!TestTrue(TEXT("각인 무기 장착"), Town.Run->ChangeEquipment(Town.Member().OwnerAccountId, Equip, Town.Error))) return false;
    TArray<FRunEquipmentVisual> Equipment;
    if (!RunEquipmentRules::BuildVisuals(Town.Member(), Equipment, Town.Error, false)) return false;
    FCombatRoundSkill Attack;
    Attack.DamageWeaponSlot = Equip.TargetSlot;
    Attack.EffectTags.AddTag(Skill_Element_Physical);
    FCombatRoundSkill Other = Attack;
    Other.DamageWeaponSlot = URunEquipmentCatalog::GetWeaponSlot(1);
    RunInscription::PrepareHit(Equipment, Other);
    TestTrue(TEXT("반대손 일반 피해 유지"), CombatSkillExecution::IsPhysical(Other.EffectTags));
    RunInscription::PrepareHit(Equipment, Attack);
    TestFalse(TEXT("일반 피해 조건 해제"), CombatSkillExecution::IsPhysical(Attack.EffectTags));
    TestTrue(TEXT("화염 피해로 전환"), Attack.EffectTags.HasTagExact(Skill_Element_Fire));

    if (!TestTrue(TEXT("빙하 마을 방문"), Town.WinNextCombat() && Town.WinNextCombat() && Town.Run->GetEncounterProgress().TownTag == Glacier)) return false;
    Order = Town.Command();
    Order.EncounterId = TEXT("Glacier_Inscribe");
    Order.Materials.Add(Id);
    Order.EquipmentRevision = Town.Member().Equipment.Revision;
    TestFalse(TEXT("기존 각인을 확인하지 않고 덮어쓰기 금지"), Uses(Order));
    Order.OptionId = RunInscription::Fire().GetTagName();
    if (!TestTrue(TEXT("착용한 검의 각인 교체 및 재개"), Uses(Order) && Town.Run->LoadStandaloneCheckpoint(Town.Error))) return false;
    if (!RunEquipmentRules::BuildVisuals(Town.Member(), Equipment, Town.Error, false)) return false;
    Attack.EffectTags.Reset();
    Attack.EffectTags.AddTag(Skill_Element_Physical);
    const bool bCold = RunInscription::PrepareHit(Equipment, Attack) == Status_Chilled;
    TestTrue(TEXT("냉기 각인은 일반 피해 유지"), bCold && CombatSkillExecution::IsPhysical(Attack.EffectTags));
    CombatItemPassives::FState Offense, Defense;
    FCombatRoundUnitView Attacker, Defender;
    auto World = ProjectATests::CreateWorld();
    if (!World) return false;
    Attacker.Unit = World->SpawnActor<AUnitBase>();
    Defender.Unit = World->SpawnActor<AUnitBase>(FVector(300.f, 0.f, 0.f), FRotator::ZeroRotator);
    if (!Attacker.Unit || !Defender.Unit) return false;
    Attacker.UnitId = 1;
    Defender.UnitId = 2;
    CombatItemPassives::Add(Attack, Status_Chilled, 3);
    CombatItemPassives::AdjustHit(Offense, Defense, Attacker, Defender, Attack, 1.0, true, bCold);
    TestTrue(TEXT("기존 냉각 3에 2 추가"), Attack.StatusApplications.ContainsByPredicate([](const auto& Entry) { return Entry.Status == Status_Chilled && Entry.Value == 5; }));

    // Use the human-to-human transfer path so AI upgrade preferences cannot send the sword back.
    // AI의 장비 교체 판단으로 검이 반송되지 않도록 인간 사이의 전달 경로를 검사합니다.
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
    if (!Save) return false;
    auto& Sender = Save->Party[0];
    auto& Recipient = Save->Party[1];
    FRunEquipmentCommand Remove;
    Remove.CharacterId = Sender.CharacterId;
    Remove.ItemIndex = Sender.Items.IndexOfByPredicate(ById);
    Remove.ExpectedRevision = Sender.Equipment.Revision;
    if (!TestTrue(TEXT("전달 전 장착 해제"), RunEquipmentRules::Apply(Sender, Remove, Town.Error))) return false;
    FRunBagItemCommand Gift;
    Gift.CharacterId = Sender.CharacterId;
    Gift.ItemInstanceId = Id;
    Gift.RecipientId = Recipient.CharacterId;
    Gift.ExpectedRevision = Sender.Equipment.Revision;
    TArray<FRunBagItemNotice> Notices;
    const TArray<FGuid> Humans = {Sender.CharacterId, Recipient.CharacterId};
    if (!TestTrue(TEXT("다른 인간에게 전달"), RunBagItemRules::Apply(*Save, Gift, Humans, Notices, Town.Error))) return false;
    auto* Given = Recipient.Items.FindByPredicate(ById);
    if (!TestTrue(TEXT("사본과 각인을 함께 전달"), Given && Given->Inscription == RunInscription::Cold() && RunInscription::Validate(*Save))) return false;
    TestTrue(TEXT("표시 이름에 냉기 각인"), RunItemPresentation::BaseName(*Given).ToString().Contains(TEXT("(냉기 각인)")));
    Given->Inscription = RunInscription::Fire();
    TestFalse(TEXT("기록과 다른 각인 차단"), RunInscription::Validate(*Save));

    FRunEquipmentVisual Staff;
    Staff.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.StaffWand")));
    Staff.ItemTags.AddTag(RunInscription::Fire());
    Staff.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Active.Bolt")));
    FCombatRoundSkill Spell;
    Spell.SkillId = TEXT("Skill.Active.Bolt");
    Spell.EffectTags.AddTag(Skill_Attack_Magic);
    TestTrue(TEXT("스태프 무속성 주문은 화상으로 전환"), RunInscription::PrepareHit({Staff}, Spell) == Status_Burning);
    float Power = 17.f;
    TestEqual(TEXT("화상 부여량"), RunInscription::ConvertPower(Power), 17);
    TestEqual(TEXT("즉시 피해 제거"), Power, 0.f);
    Spell.EffectTags.AddTag(Skill_Element_Fire);
    TestFalse(TEXT("속성 주문은 변환 제외"), RunInscription::PrepareHit({Staff}, Spell).IsValid());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGladiatorSeriesTest, "ProjectA.Run.TownEncounters.Gladiators", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGladiatorSeriesTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("5구간 투기장 도착"), Town.Visit(TEXT("Colosseum"), 5))) return false;
    URunStateSubsystem& Run = *Town.Run;
    const auto Series = [&]() -> const FRunGladiatorSeries& { return Run.GetTargetRunState().Gladiators; };
    const int32 Index = Run.GetCompletedNodes().Num();
    const FName Node = Run.GetNodes()[Index].NodeId;
    if (!TestTrue(TEXT("자동 배정된 첫 상대"), Series().IsOpen(Index))) return false;
    TArray<FName> Cycle;
    TArray<FName> Second;
    if (!TestTrue(TEXT("같은 종의 변형을 묶은 두 순환"), RunGladiators::DrawCycle(Run.GetTargetRunState(), 0, Cycle) && RunGladiators::DrawCycle(Run.GetTargetRunState(), 1, Second))) return false;
    TestEqual(TEXT("88종 한 바퀴"), Cycle.Num(), 88);
    TestEqual(TEXT("다음 순환도 88종"), Second.Num(), 88);
    TestFalse(TEXT("순환마다 다시 추첨한다"), Cycle == Second);
    const FGameplayTag Root = FGameplayTag::RequestGameplayTag(TEXT("Monster.Gladiator"));
    FGameplayTagContainer Families;
    for (const FName Id : Cycle)
    {
        const auto* Opponent = Run.GetTargetRunState().LevelDesign.Catalog.FindByPredicate([Id](const FRunMonsterDefinition& Entry) { return Entry.MonsterId == Id; });
        if (!Opponent) return false;
        Families.AppendTags(Opponent->Tags.Filter(FGameplayTagContainer(Root)));
    }
    TestEqual(TEXT("다른 외형으로도 종 중복 없음"), Families.Num(), 88);
    if (!TestTrue(TEXT("게시판 열기"), Run.LeaveRunEncounter())) return false;
    int32 Gold = Town.Member().Gold;
    const float MaxHP = Town.Member().CurrentHP;
    const int32 Lives = Run.GetTargetRunState().GetLivesRemaining();
    const int32 Items = Town.Member().Items.Num();
    float ThirdDamage = 0.f;
    const auto Start = [&](int32 Number)
    {
        TArray<FRunPveDifficultyOffer> Offers;
        if (!RunPveDifficulty::BuildOffers(Run.GetTargetRunState(), Index, Offers, Town.Error) || Offers.Num() != 1) return false;
        const FRunPveDifficultyOffer& Offer = Offers[0];
        if (!TestEqual(TEXT("연전 번호"), Offer.GladiatorRound, Number + 1)
            || !TestEqual(TEXT("한 명과 대결"), Offer.EnemyRoster.Num(), 1)
            || !TestEqual(TEXT("예고한 상대"), Offer.EnemyRoster[0].MonsterId, Cycle[Number])) return false;
        const FGameplayTag Invalid = Number == 0 ? RunPveDifficulty::GetHighTag() : RunPveDifficulty::GetLowTag();
        TestFalse(TEXT("다른 난이도 직접 요청 거절"), Run.BeginEncounter(Node, Invalid));
        if (!Run.BeginEncounter(Node, Offer.DifficultyTag) || !Run.MarkCombatStarted()) return false;
        TArray<FRunMonsterDefinition> Roster;
        TArray<int32> GoldOptions;
        if (!RunPveDifficulty::Resolve(Run.GetTargetRunState(), Index, Roster, GoldOptions, Town.Error) || Roster.Num() != 1) return false;
        TestEqual(TEXT("시합의 상대 일치"), Roster[0].MonsterId, Offer.EnemyRoster[0].MonsterId);
        TestEqual(TEXT("시합의 HP 일치"), Roster[0].MaxHP, Offer.TotalEnemyHP);
        const float Damage = RunPveDifficulty::GetAttackTuning(Run.GetTargetRunState(), Index, 1).DamageScale;
        if (Number == 2) ThirdDamage = Damage;
        if (Number >= 3) TestTrue(TEXT("상 난이도 이후 매 경기 공격력 10% 가산"), FMath::IsNearlyEqual(Damage, ThirdDamage * (1.f + (Number - 2) * 0.1f)));
        return true;
    };
    for (int32 Number = 0; Number < 4; ++Number)
    {
        if (!TestTrue(TEXT("다음 경기 시작"), Start(Number))) return false;
        const TMap<int32, float> HP{{0, 7.f}, {1, 0.f}};
        if (Number == 0)
        {
            FRunCheckpointStorage::FailNextWriteForTesting();
            TestFalse(TEXT("정산 저장 실패"), Run.CompleteEncounter(ECombatResult::Victory, HP));
            FRunCheckpointStorage::ClearFailuresForTesting();
            TestTrue(TEXT("저장 실패 시 상금과 승수 그대로"), Town.Member().Gold == Gold && Series().Results.IsEmpty());
        }
        if (!Run.CompleteEncounter(ECombatResult::Victory, HP))
        {
            AddError(Run.GetSaveError().ToString());
            return false;
        }
        if (!TestTrue(TEXT("저장 후 연전 재개"), Run.LoadStandaloneCheckpoint(Town.Error))) return false;
        if (!TestEqual(TEXT("한 승만 기록"), Series().Wins(), Number + 1)) return false;
        Gold += Series().Results.Last().Gold;
        TestEqual(TEXT("상금 외 이자 없음"), Town.Member().Gold, Gold);
        TestEqual(TEXT("장비 보상 없음"), Town.Member().Items.Num(), Items);
        TestEqual(TEXT("퀘스트 미소진"), Run.GetCompletedNodes().Num(), Index);
        TestEqual(TEXT("승리 회복 없음"), Town.Member().CurrentHP, 7.f);
        TestEqual(TEXT("사망 유지"), Town.Member(1).CurrentHP, 0.f);
        TestEqual(TEXT("다음 상대 유지"), Series().NextOpponent, Cycle[Number + 1]);
        if (Number == 1)
        {
            if (!TestTrue(TEXT("상점 이용 가능한 마을로 복귀"), Run.ReturnToTown())) return false;
            TestEqual(TEXT("성장 없이 완전 회복"), Town.Member().CurrentHP, MaxHP);
            TestTrue(TEXT("사망한 동료도 회복"), Town.Member(1).CurrentHP > 0.f);
            if (!TestTrue(TEXT("다시 입장"), Run.LeaveRunEncounter())) return false;
            TestEqual(TEXT("재입장해도 다시 뽑지 않는다"), Series().NextOpponent, Cycle[2]);
        }
    }
    TStrongObjectPtr<URunSaveGame> Before(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
    if (!Before) return false;
    ++Before->TargetRun.Gladiators.Results[0].Gold;
    TestFalse(TEXT("상금 위조 거절"), RunGladiators::Validate(*Before, Town.Error));
    --Before->TargetRun.Gladiators.Results[0].Gold;
    if (!TestTrue(TEXT("성문을 지나면 연전 종료"), Run.SkipPveQuest())) return false;
    TestTrue(TEXT("연전 종료와 PvP 진입은 한 번"), Run.GetCompletedNodes().Num() == Index + 1 && !Run.SkipPveQuest());
    TestEqual(TEXT("성문에서 상금 보존"), Town.Member().Gold, Gold);
    if (!TestTrue(TEXT("같은 저장에서 패배 경로 재개"), FRunCheckpointStorage::Save(Before.Get(), Town.Slot, Town.Error) && Run.LoadStandaloneCheckpoint(Town.Error))) return false;
    if (!TestTrue(TEXT("연전 패배"), Start(4) && Run.CompleteEncounter(ECombatResult::Defeat, {{0, 0.f}, {1, 0.f}, {2, 0.f}, {3, 0.f}}))) return false;
    if (!TestTrue(TEXT("패배 저장 복구"), Run.LoadStandaloneCheckpoint(Town.Error))) return false;
    TestEqual(TEXT("패배한 한 경기만 목숨 소모"), Run.GetTargetRunState().GetLivesRemaining(), Lives - 1);
    TestEqual(TEXT("패배는 승수에 넣지 않음"), Series().Wins(), 4);
    TestEqual(TEXT("이전 상금 보존"), Town.Member().Gold, Gold);
    TestTrue(TEXT("같은 전멸을 다시 청구할 수 없음"), Series().Results.Last().bDefeat && !Run.CompleteEncounter(ECombatResult::Defeat));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownEffectRulesTest, "ProjectA.Run.TownEncounters.Rules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownEffectRulesTest::RunTest(const FString& Parameters)
{
    FRunPartyMember Member;
    Member.Gold = 60;
    TestEqual(TEXT("효과가 없으면 이자는 최대 5G"), RunTownEffects::GoldInterest(Member), 5);
    Member.TownGrowth.Effects.AddTag(Effect(TEXT("Blessing.Golden")));
    TestEqual(TEXT("황금의 축복은 60G에 12G"), RunTownEffects::GoldInterest(Member), 12);
    Member.Gold = 305;
    TestEqual(TEXT("황금의 축복은 한도가 없다"), RunTownEffects::GoldInterest(Member), 60);
    Member.Gold = MAX_int32;
    TestEqual(TEXT("최대 골드를 넘지 않는다"), RunTownEffects::GoldInterest(Member), 0);

    TestEqual(TEXT("효과가 없으면 전투 골드 유지"), RunTownEffects::RewardGold(&Member, 7), 7);
    Member.TownGrowth.Effects.AddTag(Effect(TEXT("Constraint.Greed")));
    TestEqual(TEXT("탐욕의 손은 전투 골드 2배"), RunTownEffects::RewardGold(&Member, 7), 14);
    TestEqual(TEXT("탐욕의 손은 리롤 비용 3배"), RunTownEffects::RerollPrice(&Member, 2), 6);

    float HP = 101.f;
    float Strength = 5.f;
    float Agility = 12.f;
    float Intelligence = 0.f;
    RunTownEffects::ApplyFinalStats(FGameplayTagContainer(Effect(TEXT("Constraint.Giant"))), HP, Strength, Agility, Intelligence);
    TestEqual(TEXT("거인화 최대 HP 1.5배"), HP, 152.f);
    TestEqual(TEXT("거인화 민첩 -3"), Agility, 9.f);
    TestEqual(TEXT("원래 0인 지능은 오르지 않는다"), Intelligence, 0.f);
    Agility = 3.f;
    Intelligence = 3.f;
    RunTownEffects::ApplyFinalStats(FGameplayTagContainer(Effect(TEXT("Constraint.Giant"))), HP, Strength, Agility, Intelligence);
    TestTrue(TEXT("민첩과 지능은 1에서 멈춘다"), Agility == 1.f && Intelligence == 1.f);

    const RunTownEffects::FRule Dive = RunTownEffects::Combine(FGameplayTagContainer(Effect(TEXT("Blessing.Dive"))));
    TestTrue(TEXT("급강하는 시작 5초만 이동 속도 +50%"), Dive.SpeedScale(4.99) == 1.5f && Dive.SpeedScale(5.0) == 1.f);
    const RunTownEffects::FRule HighSky = RunTownEffects::Combine(FGameplayTagContainer(Effect(TEXT("Blessing.HighSky"))));
    TestTrue(TEXT("높은 하늘은 4m부터 직접 피해 +8%"), HighSky.DamageScale(399.f) == 1.f && FMath::IsNearlyEqual(HighSky.DamageScale(400.f), 1.08f));
    TestEqual(TEXT("제약만 이름표에 표시"), RunTownEffects::DescribeTransformations(Member.TownGrowth.Effects).ToString(), FString(TEXT("탐욕의 손")));

    HP = 100.f;
    Strength = 5.f;
    Agility = 6.f;
    Intelligence = 8.f;
    FGameplayTagContainer Knight(Effect(TEXT("Class.Knight")));
    RunTownEffects::ApplyFinalStats(Knight, HP, Strength, Agility, Intelligence);
    TestTrue(TEXT("기사는 지능을 모두 힘으로 바꾼다"), Strength == 13.f && Intelligence == 0.f && Agility == 6.f);
    Strength = 5.f;
    Intelligence = 8.f;
    Knight.AddTag(Effect(TEXT("Class.Cocoon")));
    RunTownEffects::ApplyFinalStats(Knight, HP, Strength, Agility, Intelligence);
    TestTrue(TEXT("고치는 전환한 능력치까지 2배"), HP == 200.f && Strength == 26.f && Agility == 12.f && Intelligence == 0.f);
    TestFalse(TEXT("기사와 암살자는 함께 가질 수 없다"), RunTownEffects::CanReceive(Knight, Effect(TEXT("Class.Assassin"))));
    TestTrue(TEXT("기사는 언데드가 될 수 있다"), RunTownEffects::CanReceive(Knight, Effect(TEXT("Class.Undead"))));
    TestFalse(TEXT("같은 전직은 다시 받을 수 없다"), RunTownEffects::CanReceive(Knight, Effect(TEXT("Class.Knight"))));
    const RunTownEffects::FRule KnightRule = RunTownEffects::Combine(Knight);
    const auto Item = [](const TCHAR* Tag) { return FGameplayTagContainer(FGameplayTag::RequestGameplayTag(Tag)); };
    TestTrue(TEXT("기사는 검·방패와 방어구를 쓴다"), KnightRule.AllowsItem(Item(TEXT("Item.Weapon.Sword"))) && KnightRule.AllowsItem(Item(TEXT("Item.Weapon.Shield"))) && KnightRule.AllowsItem(Item(TEXT("Item.Armor.Hands"))));
    TestFalse(TEXT("기사는 단검을 쓸 수 없다"), KnightRule.AllowsItem(Item(TEXT("Item.Weapon.Dagger"))));
    const RunTownEffects::FRule Cyborg = RunTownEffects::Combine(FGameplayTagContainer(Effect(TEXT("Class.Cyborg"))));
    TestTrue(TEXT("사이보그는 장갑만 막고 무기는 쓴다"), !Cyborg.AllowsItem(Item(TEXT("Item.Armor.Hands"))) && Cyborg.AllowsItem(Item(TEXT("Item.Weapon.Sword"))));

    FText OutError;
    TArray<FRunTownDefinition> Towns;
    if (!TestTrue(TEXT("마을 목록"), RunTownLayout::LoadDefinitions(Towns, OutError))) return false;
    int32 Count = 0;
    for (const FRunTownDefinition& Town : Towns)
    {
        for (const RunTownEncounters::FEncounter* Encounter : RunTownEncounters::FindInTown(Town.TownTag))
        {
            ++Count;
            if (Encounter->Mode == RunTownEncounters::EMode::Mirage
                || RunTownRituals::IsRitual(Encounter->Mode) || RunTownContracts::IsContract(Encounter->Mode)
                || Encounter->Mode == RunTownEncounters::EMode::Inscribe
                || Encounter->Mode == RunTownEncounters::EMode::Exchange
                || Encounter->Mode == RunTownEncounters::EMode::Forge) continue;
            float Chance = 0.f;
            for (const RunTownEncounters::FOption& Option : Encounter->Options) Chance += Encounter->GetChance(Option);
            TestEqual(Encounter->Name.ToString() + TEXT(" 확률 합계"), Chance, 1.f, 0.0001f);
        }
    }
    FString Catalog;
    if (!ProjectACsv::LoadDataCatalog(TEXT("TOWN_ENCOUNTERS.csv"), Catalog)) return false;
    const FCsvParser Parser(MoveTemp(Catalog));
    int32 Expected = 0;
    for (int32 Row = 1; Row < Parser.GetRows().Num(); ++Row)
    {
        if (Parser.GetRows()[Row].Num() < 3) return false;
        TArray<FString> TownTags;
        FString(Parser.GetRows()[Row][2]).ParseIntoArray(TownTags, TEXT("|"), true);
        for (const auto& Key : TownTags)
        {
            const auto Theme = FGameplayTag::RequestGameplayTag(FName(*Key), false);
            const auto* Listed = RunTownEncounters::Find(FName(Parser.GetRows()[Row][0]));
            if (!TestTrue(TEXT("비활성 마을의 사건도 등록된 태그에 연결"), Listed && Listed->TownTags.HasTagExact(Theme))) return false;
            if (Towns.ContainsByPredicate([&](const auto& Town) { return Town.TownTag == Theme; })) ++Expected;
        }
    }
    TestEqual(TEXT("활성 마을의 사건 연결 수"), Count, Expected);
    const RunTownEncounters::FEncounter* Mushroom = RunTownEncounters::Find(TEXT("Mushroom_Tasting"));
    const RunTownEncounters::FOption* Extreme = Mushroom ? Mushroom->FindOption(TEXT("Mushroom_Extreme")) : nullptr;
    TestTrue(TEXT("극한 5%와 중독 10"), Extreme && FMath::IsNearlyEqual(Mushroom->GetChance(*Extreme), 0.05f) && Extreme->Poison == 10);

    FPartySnapshotMember Wolf;
    Wolf.Stats.MaxHP = 100.f;
    Wolf.Stats.CurrentHP = 100.f;
    Wolf.Stats.Speed = 20.f;
    Wolf.TownEffects.AddTag(Effect(TEXT("Class.Werewolf")));
    Wolf.TownEffects.AddTag(Effect(TEXT("Class.Undead")));
    FSnapshotResolvedBuild Cursed;
    if (!TestTrue(TEXT("전직한 상대 구성"), SnapshotLoadout::Resolve(Wolf, {}, Cursed, OutError))) return false;
    TestTrue(TEXT("상대의 발톱 스킬"), Cursed.Skills.ContainsByPredicate([](const USkillDefinitionDataAsset* Skill) { return Skill->GetFName() == TEXT("DA_TownClaw"); }));
    TestTrue(TEXT("상대의 해골 몸과 늑대 모습"), Cursed.bHasLoadout && Cursed.Visuals.ContainsByPredicate([](const FRunEquipmentVisual& Visual) { return Visual.Role == ERunVisualRole::KeepGear; }) && Cursed.Visuals.ContainsByPredicate([](const FRunEquipmentVisual& Visual) { return Visual.Role == ERunVisualRole::Beast; }));
    TestEqual(TEXT("언데드 상대도 최대 HP 75%"), Cursed.Stats.MaxHP, 75.f);

    FPartySnapshotMember Opponent;
    Opponent.Stats.MaxHP = 200.f;
    Opponent.Stats.CurrentHP = 100.f;
    Opponent.Stats.Speed = 20.f;
    Opponent.Stats.Intelligence = 15.f;
    Opponent.Stats.MaxMP = RunRecoveryRules::GetMaxMPValue(15.f);
    Opponent.Stats.CurrentMP = Opponent.Stats.MaxMP;
    Opponent.TownEffects.AddTag(Effect(TEXT("Constraint.Giant")));
    FSnapshotResolvedBuild Build;
    if (!TestTrue(TEXT("거인 상대 능력치 계산"), SnapshotLoadout::Resolve(Opponent, {}, Build, OutError))) return false;
    TestTrue(TEXT("PvP 상대도 거인화의 능력과 대가를 적용"), Build.Stats.MaxHP == 300.f && Build.Stats.CurrentHP == 150.f
        && Build.Stats.Speed == 17.f && Build.Stats.Intelligence == 12.f);
    TestTrue(TEXT("줄어든 지능만큼 MP도 감소"), Build.Stats.MaxMP == RunRecoveryRules::GetMaxMPValue(12.f) && Build.Stats.CurrentMP == Build.Stats.MaxMP);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownEncounterConditionTest, "ProjectA.Run.TownEncounters.Conditions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownEncounterConditionTest::RunTest(const FString& Parameters)
{
    TArray<FRunPartyMember> Party;
    Party.SetNum(2);
    for (FRunPartyMember& Member : Party)
    {
        Member.bCreated = true;
        Member.CharacterId = FGuid::NewGuid();
    }
    FGameplayTagContainer Both;
    Both.AddTag(Effect(TEXT("Class.Treant")));
    Both.AddTag(Effect(TEXT("Class.Undead")));
    RunTownEncounters::FEncounter One;
    One.Id = TEXT("Test_One");
    One.TargetQuery = FGameplayTagQuery::MakeQuery_MatchAllTags(Both);
    RunTownEncounters::FEncounter Shared;
    Shared.Id = TEXT("Test_Shared");
    Shared.PartyQuery = FGameplayTagQuery::MakeQuery_MatchAllTags(Both);
    TestTrue(TEXT("조건이 없으면 열린다"), RunTownEncounters::MeetsConditions(RunTownEncounters::FEncounter(), Party));
    TestFalse(TEXT("아무 효과가 없으면 닫힌다"), RunTownEncounters::MeetsConditions(One, Party) || RunTownEncounters::MeetsConditions(Shared, Party));
    Party[0].TownGrowth.Effects.AddTag(Effect(TEXT("Class.Treant")));
    Party[1].TownGrowth.Effects.AddTag(Effect(TEXT("Class.Undead")));
    TestTrue(TEXT("파티 조건은 나누어 가져도 된다"), RunTownEncounters::MeetsConditions(Shared, Party));
    TestFalse(TEXT("대상 조건은 한 명이 모두 가져야 한다"), RunTownEncounters::MeetsConditions(One, Party));
    Party[1].TownGrowth.Effects.AddTag(Effect(TEXT("Class.Treant")));
    TestTrue(TEXT("새로 받은 효과로 바로 열린다"), RunTownEncounters::MeetsConditions(One, Party));
    TestTrue(TEXT("조건을 갖춘 캐릭터만 대상이다"), RunTownEncounters::CanTarget(One, Party[1]) && !RunTownEncounters::CanTarget(One, Party[0]));

    const auto Needs = [](const TCHAR* Leaf) { return FGameplayTagQuery::MakeQuery_MatchTag(Effect(Leaf)); };
    Party[0].TownGrowth = FRunTownGrowth();
    Party[1].TownGrowth = FRunTownGrowth();
    RunTownEncounters::FEncounter Two;
    Two.MemberQueries = {Needs(TEXT("Class.Treant")), Needs(TEXT("Class.Undead"))};
    Party[0].TownGrowth.Effects = Both;
    TestFalse(TEXT("한 명이 두 사람의 몫을 채울 수 없다"), RunTownEncounters::MeetsConditions(Two, Party));
    Party[1].TownGrowth.Effects.AddTag(Effect(TEXT("Class.Treant")));
    TestTrue(TEXT("둘 다 가능한 사람은 남은 조건을 맡는다"), RunTownEncounters::MeetsConditions(Two, Party));
    Two.MemberQueries = {Needs(TEXT("Class.Undead")), Needs(TEXT("Class.Undead"))};
    TestFalse(TEXT("같은 조건 두 개도 두 명이 필요하다"), RunTownEncounters::MeetsConditions(Two, Party));
    Party[1].bCreated = false;
    Two.MemberQueries = {Needs(TEXT("Class.Undead")), FGameplayTagQuery()};
    TestFalse(TEXT("빈 자리는 사람으로 세지 않는다"), RunTownEncounters::MeetsConditions(Two, Party));
    Party[1].bCreated = true;
    TestTrue(TEXT("빈 조건은 다른 누구나 채운다"), RunTownEncounters::MeetsConditions(Two, Party));

    RunTownEncounters::FEncounter Tied;
    Tied.BondQueries = {Needs(TEXT("Class.Undead")), Needs(TEXT("Class.Treant"))};
    TestFalse(TEXT("전직만 맞고 인연이 없으면 닫힌다"), RunTownEncounters::MeetsConditions(Tied, Party));
    FRunPartyMember& Third = Party.AddDefaulted_GetRef();
    Third.bCreated = true;
    Third.CharacterId = FGuid::NewGuid();
    Party[0].TownGrowth.Bond = Third.TownGrowth.Bond = 2;
    TestFalse(TEXT("이어지지 않은 사람의 전직은 세지 않는다"), RunTownEncounters::MeetsConditions(Tied, Party));
    Third.TownGrowth.Bond = 0;
    Party[1].TownGrowth.Bond = 2;
    TestTrue(TEXT("이어진 두 사람이 나누어 갖추면 열린다"), RunTownEncounters::MeetsConditions(Tied, Party));
    Swap(Tied.BondQueries[0], Tied.BondQueries[1]);
    TestTrue(TEXT("두 사람의 순서는 가리지 않는다"), RunTownEncounters::MeetsConditions(Tied, Party));
    Party[1].TownGrowth.Bond = 3;
    TestFalse(TEXT("서로 다른 인연은 짝이 아니다"), RunTownEncounters::MeetsConditions(Tied, Party));

    const FGameplayTag Sword = FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Sword"));
    RunTownEncounters::FEncounter Owner;
    Owner.TargetQuery = FGameplayTagQuery::MakeQuery_MatchTag(Sword);
    TestFalse(TEXT("아이템이 없으면 닫힌다"), RunTownEncounters::MeetsConditions(Owner, Party));
    Party[1].Items.AddDefaulted_GetRef().Tags.AddTag(Sword);
    TestTrue(TEXT("아이템을 가진 사람만 대상이다"), RunTownEncounters::MeetsConditions(Owner, Party) && RunTownEncounters::CanTarget(Owner, Party[1]) && !RunTownEncounters::CanTarget(Owner, Party[0]));
    FRunTownEncounterState State;
    FRunTownEncounterRecord& Record = State.Records.AddDefaulted_GetRef();
    Record.Request.EncounterId = One.Id;
    Record.Request.CharacterId = Party[0].CharacterId;
    Record.Request.Visit = 2;
    One.Uses = 2;
    TestEqual(TEXT("방문당 횟수"), RunTownEncounters::GetRemaining(State, One, Party[0].CharacterId, 2), 1);
    TestEqual(TEXT("다음 방문에는 다시 열린다"), RunTownEncounters::GetRemaining(State, One, Party[0].CharacterId, 3), 2);
    TestEqual(TEXT("개인 횟수는 따로 센다"), RunTownEncounters::GetRemaining(State, One, Party[1].CharacterId, 2), 2);
    One.RunUses = 1;
    TestEqual(TEXT("Run당 횟수는 다음 방문에도 남는다"), RunTownEncounters::GetRemaining(State, One, Party[0].CharacterId, 3), 0);
    One.bPartyTarget = true;
    TestEqual(TEXT("파티 횟수는 함께 센다"), RunTownEncounters::GetRemaining(State, One, Party[1].CharacterId, 2), 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownMushroomTest, "ProjectA.Run.TownEncounters.Mushroom", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownMushroomTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Fixture;
    if (!TestTrue(TEXT("버섯 마을 방문"), Fixture.Visit(TEXT("Mushroom"), 2))) return false;
    URunStateSubsystem& Run = *Fixture.Run;
    const FRunEncounterOffer* Site = Run.GetEncounterProgress().Offers.FindByPredicate([](const FRunEncounterOffer& Offer) { return Offer.IsService(); });
    TestTrue(TEXT("특수 인카운터 부지는 상점으로 열리지 않는다"), Site && !Run.SelectRunEncounter(Site->EncounterId));

    const FProfessionDefinition Before = Fixture.Stats();
    const FRunPartyMember Original = Fixture.Member();
    FRunAccountId Stranger = Original.OwnerAccountId;
    Stranger.Subject += TEXT("-other");
    TestFalse(TEXT("타인의 요청 거절"), Run.UseTownEncounter(Stranger, Fixture.Command(), Fixture.Error));
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("저장 실패"), Fixture.Use());
    TestTrue(TEXT("저장 실패 시 그대로"), Fixture.Uses() == 0 && !Fixture.Member().TownGrowth.HasStats());
    const FRunTownEncounterCommand Command = Fixture.Command();
    if (!TestTrue(TEXT("버섯 시식"), Run.UseTownEncounter(Original.OwnerAccountId, Command, Fixture.Error))) return false;
    const FName First = Fixture.Guest().OptionId;
    TestTrue(TEXT("이어하기 뒤 같은 요청은 저장된 결과를 돌려준다"), Run.LoadStandaloneCheckpoint(Fixture.Error) && Run.UseTownEncounter(Original.OwnerAccountId, Command, Fixture.Error));
    TestTrue(TEXT("같은 요청은 다시 적용하지 않는다"), Fixture.Uses() == 1 && Fixture.Guest().OptionId == First);
    TestFalse(TEXT("타인은 저장된 요청도 다시 보낼 수 없다"), Run.UseTownEncounter(Stranger, Command, Fixture.Error));
    FRunTownEncounterCommand Changed = Command;
    Changed.Wager = 1;
    TestFalse(TEXT("요청 ID가 같아도 내용이 다르면 거절"), Run.UseTownEncounter(Original.OwnerAccountId, Changed, Fixture.Error));
    const FRunTownGrowth Growth = Fixture.Member().TownGrowth;
    const FName Drawn = Fixture.Guest().OptionId;
    const RunTownEncounters::FOption* Option = Fixture.Encounter()->FindOption(Drawn);
    if (!TestNotNull(TEXT("뽑힌 강도 기록"), Option)) return false;
    TestTrue(TEXT("표의 수치대로 성장"), Growth.Strength == Option->Strength && Growth.MaxHP == Option->MaxHP && Growth.Intelligence == Option->Intelligence && Growth.OpeningPoison == Option->Poison);
    const FProfessionDefinition After = Fixture.Stats();
    TestEqual(TEXT("힘 증가"), After.Strength, Before.Strength + Option->Strength);
    TestTrue(TEXT("최대 HP와 현재 HP가 함께 증가"), After.MaxHP > Before.MaxHP && FMath::IsNearlyEqual(Fixture.Member().CurrentHP - Original.CurrentHP, After.MaxHP - Before.MaxHP, 0.01f));
    TestTrue(TEXT("지능은 1 아래로 내려가지 않는다"), After.Intelligence >= FMath::Min(1.f, Before.Intelligence));
    TestFalse(TEXT("한 방문에 한 번"), Fixture.Use());
    if (!TestTrue(TEXT("이어하기"), Run.LoadStandaloneCheckpoint(Fixture.Error))) return false;
    TestTrue(TEXT("결과와 중독 저장"), Fixture.Guest().OptionId == Drawn && Fixture.Member().TownGrowth.OpeningPoison == Option->Poison);
    if (!TestTrue(TEXT("퀘스트 완료 후 같은 마을 복귀"), Fixture.WinNextCombat())) return false;
    TestEqual(TEXT("중독은 전투 한 번에 소모"), Fixture.Member().TownGrowth.OpeningPoison, 0);
    TestFalse(TEXT("퀘스트 후에도 같은 방문"), Fixture.Use());
    if (!TestTrue(TEXT("능력치를 가진 채 PvP와 다음 마을로 진행"), Fixture.WinNextCombat())) return false;
    TestEqual(TEXT("영구 힘 유지"), Fixture.Member().TownGrowth.Strength, Option->Strength);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownClassChangeTest, "ProjectA.Run.TownEncounters.ClassChange", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownClassChangeTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Fixture;
    if (!TestTrue(TEXT("대나무 마을 방문"), Fixture.Visit(TEXT("Bamboo"), 3))) return false;
    const auto HasWeapon = [&](int32 Index)
    {
        const FRunPartyMember& Member = Fixture.Member(Index);
        return Member.Equipment.Slots.ContainsByPredicate([&Member](const FRunEquipmentSlot& Slot) { return Member.Items[Slot.ItemIndex].Tags.HasTag(RunItemShopCatalog::GetWeaponTag()); });
    };
    const int32 Warrior = 2;
    if (!TestTrue(TEXT("무기를 든 전사"), HasWeapon(Warrior))) return false;
    const RunTownEncounters::FEncounter* Dojo = Fixture.Encounter();
    if (!TestTrue(TEXT("권법가 인카운터"), Dojo && Dojo->Options.Num() == 1 && Dojo->bPartyTarget)) return false;
    const FProfessionDefinition Before = Fixture.Stats(Warrior);
    const int32 Items = Fixture.Member(Warrior).Items.Num();
    if (!TestTrue(TEXT("전사가 권법가가 된다"), Fixture.Use(Dojo->Options[0].Id, 0, Warrior))) return false;
    const FRunPartyMember& Monk = Fixture.Member(Warrior);
    TestTrue(TEXT("무기는 가방으로 옮겨 보관"), !HasWeapon(Warrior) && Monk.Items.Num() == Items);
    TestTrue(TEXT("기본 공격 대신 주먹 연타를 쓴다"), Monk.Skills.ContainsByPredicate([](const FSoftObjectPath& Path) { return Path.GetAssetName() == TEXT("DA_TownFist"); }));
    TestEqual(TEXT("도착한 구간 저장"), Monk.TownGrowth.Zone, 3);
    TArray<FRunEquipmentVisual> Visuals;
    if (!TestTrue(TEXT("붕대 모습"), RunEquipmentRules::BuildVisuals(Monk, Visuals, Fixture.Error))) return false;
    const FRunEquipmentVisual* Fist = Visuals.FindByPredicate([](const FRunEquipmentVisual& Visual) { return Visual.ItemTags.HasTagExact(ProjectACombatTags::Skill_Town_Fist); });
    TestTrue(TEXT("3구간의 맨손 피해는 14"), Fist && Fist->WeaponDamage == 14.f);
    TestTrue(TEXT("힘과 민첩 증가"), Fixture.Stats(Warrior).Strength > Before.Strength && Fixture.Stats(Warrior).Speed > Before.Speed);
    TestFalse(TEXT("방문당 파티에서 한 명"), Fixture.Use(Dojo->Options[0].Id, 0, 3));
    if (!TestTrue(TEXT("다음 전투 승리"), Fixture.WinNextCombat() && Fixture.WinNextCombat())) return false;
    TestEqual(TEXT("다음 마을에서 구간 갱신"), Fixture.Member(Warrior).TownGrowth.Zone, 4);
    return TestTrue(TEXT("이어하기 후 전직 유지"), Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error) && Fixture.Member(Warrior).TownGrowth.Effects.HasTagExact(Effect(TEXT("Class.Monk"))));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownWitchTest, "ProjectA.Run.TownEncounters.Witch", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownWitchTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Fixture;
    if (!TestTrue(TEXT("마녀 마을 방문"), Fixture.Visit(TEXT("Witch"), 5))) return false;
    TestFalse(TEXT("다른 마을의 선택지 거절"), Fixture.Use(TEXT("Giant_Barrel")));
    FRunTownEncounterCommand Foreign = Fixture.Command(TEXT("Giant_Barrel"));
    Foreign.EncounterId = TEXT("Giant_Form");
    TestFalse(TEXT("다른 마을의 인카운터 거절"), Fixture.Run->UseTownEncounter(Fixture.Member().OwnerAccountId, Foreign, Fixture.Error));
    const auto Offered = FGameplayViewState::FromRun(Fixture.Run.Get(), FText()).TownEncounters;
    for (FName Id : {FName(TEXT("Witch_Potion")), FName(TEXT("Witch_Gift")), FName(TEXT("Witch_Doll")), FName(TEXT("Witch_Name"))})
    {
        TestTrue(TEXT("마녀 고정 사건 함께 표시 · ") + Id.ToString(), Offered.Contains(Id));
    }
    TestFalse(TEXT("고르지 않은 요청 거절"), Fixture.Use());
    const FProfessionDefinition Before = Fixture.Stats();
    if (!TestTrue(TEXT("현자의 비약"), Fixture.Use(TEXT("Potion_Sage")))) return false;
    TestTrue(TEXT("지능과 최대 MP 증가"), Fixture.Stats().Intelligence == Before.Intelligence + 3.f && Fixture.Stats().MaxMP > Before.MaxMP);
    TestFalse(TEXT("비약과 선물을 통틀어 하나"), Fixture.Use(TEXT("Gift_Glass")));
    TestTrue(TEXT("선물은 택일 그룹으로 닫힌다"), Fixture.View(TEXT("Gift_Glass")).bClosedByGroup && !Fixture.View(TEXT("Potion_Sage")).bClosedByGroup);
    const RunTownEncounters::FEncounter* Gift = RunTownEncounters::Find(TEXT("Witch_Gift"));
    TestEqual(TEXT("개인 택일은 다른 캐릭터를 막지 않는다"), RunTownEncounters::GetRemaining(Fixture.Run->GetTargetRunState().TownEncounter, *Gift, Fixture.Member(1).CharacterId, 5), 1);

    const auto Reset = [&Fixture](FGameplayTag Owned)
    {
        return Fixture.Edit([Owned](URunSaveGame& Save)
        {
            Save.TargetRun.TownEncounter = FRunTownEncounterState();
            if (Owned.IsValid()) Save.Party[0].TownGrowth.Effects.AddTag(Owned);
            return true;
        });
    };
    if (!Reset(Effect(TEXT("Constraint.Glass")))) return false;
    TestFalse(TEXT("같은 선물 재획득 거절"), Fixture.Use(TEXT("Gift_Glass")));
    if (!TestTrue(TEXT("탐욕의 손"), Fixture.Use(TEXT("Gift_Greed")))) return false;
    TestTrue(TEXT("선물은 함께 유지"), Fixture.Member().TownGrowth.Effects.HasTagExact(Effect(TEXT("Constraint.Glass"))) && Fixture.Member().TownGrowth.Effects.HasTagExact(Effect(TEXT("Constraint.Greed"))));

    if (!Fixture.SetGuest(Fixture.Member().CurrentHP, Fixture.Member().CurrentMP, 3)) return false;
    if (!TestTrue(TEXT("탐욕의 손이 있어도 방어구 상점 무료권은 골드를 쓰지 않는다"), Fixture.UseFreeArmorReroll())) return false;
    URunStateSubsystem& Run = *Fixture.Run;
    const FRunEncounterOffer* Shop = Fixture.WeaponShop();
    if (!Shop || !TestTrue(TEXT("장비 상점 입장"), Run.SelectRunEncounter(Shop->EncounterId))) return false;
    const auto Reroll = [&]() { return Run.PurchaseShopOffer(Fixture.Member().OwnerAccountId, Fixture.Member().CharacterId, FRunItemShopState::GetRerollOfferId(), Fixture.Error, Run.GetItemShopState().Revision); };
    TestTrue(TEXT("1G 리롤에 3G 지불"), Reroll() && Fixture.Member().Gold == 0);
    TestFalse(TEXT("골드가 없으면 리롤 불가"), Reroll());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownFeatherTest, "ProjectA.Run.TownEncounters.SkyIsland", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownFeatherTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Fixture;
    if (!TestTrue(TEXT("공중섬 방문"), Fixture.Visit(TEXT("SkyIsland"), 5))) return false;
    if (!TestTrue(TEXT("순풍의 깃털"), Fixture.Use(TEXT("Feather_Tailwind")))) return false;
    TestTrue(TEXT("효과 태그 저장"), Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error) && Fixture.Member().TownGrowth.Effects.HasTagExact(Effect(TEXT("Blessing.Tailwind"))));
    TestFalse(TEXT("방문당 하나"), Fixture.Use(TEXT("Feather_Dive")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownGiantTest, "ProjectA.Run.TownEncounters.Giant", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownGiantTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Fixture;
    if (!TestTrue(TEXT("거인 마을 방문"), Fixture.Visit(TEXT("Giant"), 5))) return false;
    constexpr int32 Companion = 2;
    const FProfessionDefinition Before = Fixture.Stats(Companion);
    if (!Fixture.Edit([&Before](URunSaveGame& Save)
    {
        Save.Party[Companion].CurrentHP = Before.MaxHP * 0.5f;
        Save.Party[3].CurrentHP = 0.f;
        return true;
    })) return false;
    TestFalse(TEXT("쓰러진 캐릭터 거절"), Fixture.Use(TEXT("Giant_Barrel"), 0, 3));
    if (!TestTrue(TEXT("동료를 거인으로"), Fixture.Use(TEXT("Giant_Barrel"), 0, Companion))) return false;
    const FProfessionDefinition After = Fixture.Stats(Companion);
    TestEqual(TEXT("최대 HP 1.5배"), After.MaxHP, FMath::RoundToFloat(Before.MaxHP * 1.5f));
    TestEqual(TEXT("현재 HP 비율 유지"), Fixture.Member(Companion).CurrentHP / After.MaxHP, 0.5f, 0.001f);
    TestEqual(TEXT("민첩 -3"), After.Speed, FMath::Max(1.f, Before.Speed - 3.f));
    TestEqual(TEXT("지능 -3"), After.Intelligence, FMath::Max(FMath::Min(1.f, Before.Intelligence), Before.Intelligence - 3.f));
    TestTrue(TEXT("넘치는 MP 소멸"), Fixture.Member(Companion).CurrentMP <= After.MaxMP);
    TestFalse(TEXT("방문당 파티 한 명"), Fixture.Use(TEXT("Giant_Barrel"), 0, 0));
    // The next PvP mirrors this party, so its validation covers the giant's stats and tags.
    // 다음 PvP는 이 파티를 복제하므로 거인의 능력치와 태그 검증도 함께 통과해야 합니다.
    TestTrue(TEXT("거인이 있는 파티로 퀘스트와 PvP 진행"), Fixture.WinNextCombat() && Fixture.WinNextCombat());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownFishingTest, "ProjectA.Run.TownEncounters.Lagoon", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownFishingTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Fixture;
    if (!TestTrue(TEXT("석호 방문"), Fixture.Visit(TEXT("WaterCity"), 2))) return false;
    const FGameplayTag Town = Fixture.Run->GetEncounterProgress().TownTag;
    const int32 Combats = Fixture.Run->GetCompletedNodes().Num();
    TSet<FName> Caught;
    TSet<FName> Unneeded;
    // Try other seeds that lead to the same towns until every catch was drawn, both hurt and at full health.
    // 같은 마을로 이어지는 다른 시드로 다친 상태와 멀쩡한 상태에서 모든 결과가 나올 때까지 낚시합니다.
    for (int32 Attempt = 0; Attempt < 400 && (Caught.Num() < 7 || Unneeded.Num() < 2); ++Attempt)
    {
        const bool bHurt = Attempt % 2 == 0;
        const FProfessionDefinition Stats = Fixture.Stats();
        const bool bReady = Fixture.Edit([&](URunSaveGame& Save)
        {
            const FGameplayTag First = RunTownLayout::SelectTown(Save.TargetRun, 0)->TownTag;
            FRunTownDestination& Offer = Save.TargetRun.Destinations.Last();
            bool bFound = false;
            for (int32 SeedAttempt = 0; SeedAttempt < 20000; ++SeedAttempt)
            {
                ++Save.TargetRun.EncounterSeed;
                const FRunTownDefinition* Start = RunTownLayout::SelectTown(Save.TargetRun, 0);
                if (!Start || Start->TownTag != First) continue;
                if (!RunTownLayout::DrawDestinations(Save.TargetRun, Combats, Offer.Candidates) || !Offer.Candidates.Contains(Town)) continue;
                bFound = true;
                break;
            }
            if (!bFound) return false;
            Save.TargetRun.TownEncounter = FRunTownEncounterState();
            Save.Party[0].CurrentHP = bHurt ? 1.f : Stats.MaxHP;
            Save.Party[0].CurrentMP = bHurt ? 0.f : Stats.MaxMP;
            Save.Party[0].Gold = 0;
            return RunTownLayout::ApplyVisit(Save.TargetRun, Combats, Save.EncounterProgress);
        });
        if (!TestTrue(TEXT("다른 시드의 같은 마을 ") + Fixture.Error.ToString(), bReady)) return false;
        const FRunPartyMember Before = Fixture.Member();
        if (!TestTrue(TEXT("낚시"), Fixture.Use())) return false;
        const FRunPartyMember& After = Fixture.Member();
        const FRunTownEncounterRecord Guest = Fixture.Guest();
        const RunTownEncounters::FOption* Option = Fixture.Encounter()->FindOption(Guest.OptionId);
        if (!TestNotNull(TEXT("잡은 것 기록"), Option)) return false;
        Caught.Add(Option->Id);
        const bool bRecovery = Option->HealHP > 0 || Option->bRestoreMP;
        if (bRecovery && !bHurt) Unneeded.Add(Option->Id);
        TestEqual(TEXT("골드"), After.Gold, Option->Gold + (bRecovery && !bHurt ? RunTownEncounters::UnusedRecoveryGold : 0));
        TestEqual(TEXT("장비"), After.Items.Num() - Before.Items.Num(), Option->Rarities.IsEmpty() ? 0 : 1);
        if (!Option->Rarities.IsEmpty()) TestTrue(TEXT("정해진 등급의 장비"), Option->Rarities.Contains(After.Items.Last().CatalogRarityTag) && !Guest.Item.IsEmpty());
        if (bHurt) TestEqual(TEXT("HP 회복"), After.CurrentHP, 1.f + Option->HealHP);
        if (bHurt) TestEqual(TEXT("MP 회복"), After.CurrentMP, Option->bRestoreMP ? static_cast<float>(Stats.MaxMP) : 0.f);
    }
    TestEqual(TEXT("일곱 결과를 모두 확인"), Caught.Num(), 7);
    TestEqual(TEXT("회복이 필요 없을 때의 대체 골드 확인"), Unneeded.Num(), 2);
    if (!Fixture.Edit([](URunSaveGame& Save) { Save.TargetRun.TownEncounter = FRunTownEncounterState(); return true; })) return false;
    for (int32 Cast = 0; Cast < 3; ++Cast) if (!TestTrue(TEXT("방문당 세 번"), Fixture.Use())) return false;
    TestFalse(TEXT("네 번째는 거절"), Fixture.Use());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownTreasureTest, "ProjectA.Run.TownEncounters.TreasureChest", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownTreasureTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Fixture;
    if (!TestTrue(TEXT("보물상자 마을 방문"), Fixture.Visit(TEXT("TreasureChest"), 2))) return false;
    if (!TestTrue(TEXT("황금의 축복"), Fixture.Use(TEXT("Golden_Blessing")))) return false;
    if (!TestTrue(TEXT("퀘스트 완료"), Fixture.WinNextCombat())) return false;
    if (!Fixture.SetGuest(Fixture.Member().CurrentHP, Fixture.Member().CurrentMP, 200)) return false;
    const int32 Companion = Fixture.Member(1).Gold;
    if (!TestTrue(TEXT("다음 마을 도착"), Fixture.WinNextCombat())) return false;
    // The PvP reward joins the balance before the interest is paid.
    // PvP 보상을 더한 잔액을 기준으로 이자를 지급합니다.
    const int32 Gold = Fixture.Member().Gold;
    TestTrue(TEXT("한도 없는 두 배 이자"), Gold >= 240 && Gold > 200 + Fixture.Member(1).Gold - Companion);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownDiceTest, "ProjectA.Run.TownEncounters.Circus", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownDiceTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Fixture;
    if (!TestTrue(TEXT("서커스 방문"), Fixture.Visit(TEXT("Circus"), 5))) return false;
    if (!Fixture.SetGuest(Fixture.Member().CurrentHP, Fixture.Member().CurrentMP, 100)) return false;
    TestFalse(TEXT("0G는 걸 수 없다"), Fixture.Use(TEXT("Dice_Odd"), 0));
    TestFalse(TEXT("가진 골드보다 많이 걸 수 없다"), Fixture.Use(TEXT("Dice_Odd"), 101));
    TestTrue(TEXT("거절된 내기는 횟수를 쓰지 않는다"), Fixture.Uses() == 0 && Fixture.Member().Gold == 100);
    for (int32 Throw = 0; Throw < 5; ++Throw)
    {
        const int32 Before = Fixture.Member().Gold;
        const bool bOdd = Throw % 2 == 0;
        if (!TestTrue(TEXT("주사위 던지기"), Fixture.Use(bOdd ? TEXT("Dice_Odd") : TEXT("Dice_Even"), 7))) return false;
        const FRunTownEncounterRecord Guest = Fixture.Guest();
        const bool bWon = (Guest.Roll % 2 == 1) == bOdd;
        TestTrue(TEXT("눈은 1부터 6"), FMath::IsWithinInclusive(Guest.Roll, 1, 6));
        TestEqual(TEXT("맞히면 두 배, 틀리면 잃는다"), Fixture.Member().Gold - Before, bWon ? 7 : -7);
        TestEqual(TEXT("변화량 기록"), Guest.Gold, bWon ? 7 : -7);
    }
    TestFalse(TEXT("방문당 다섯 번"), Fixture.Use(TEXT("Dice_Odd"), 1));
    FRunTownEncounterCommand Stale = Fixture.Command(TEXT("Dice_Odd"), 1);
    Stale.ExpectedUses = 0;
    TestFalse(TEXT("지난 요청 거절"), Fixture.Run->UseTownEncounter(Fixture.Member().OwnerAccountId, Stale, Fixture.Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownEncounterBondTest, "ProjectA.Run.TownEncounters.Bond", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownEncounterBondTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Fixture;
    if (!TestTrue(TEXT("벚꽃 마을 방문"), Fixture.Visit(TEXT("CherryBlossom"), 2))) return false;
    const FRunAccountId Account = Fixture.Member().OwnerAccountId;
    FRunTownEncounterCommand Command = Fixture.Command(TEXT("Constraint_Love"));
    TestFalse(TEXT("상대 없이는 이을 수 없다"), Fixture.Run->UseTownEncounter(Account, Command, Fixture.Error));
    Command.PartnerId = Command.TargetId;
    TestFalse(TEXT("자기 자신과는 이을 수 없다"), Fixture.Run->UseTownEncounter(Account, Command, Fixture.Error));
    Command.PartnerId = Fixture.Member(2).CharacterId;
    if (!TestTrue(TEXT("두 명을 잇는다"), Fixture.Run->UseTownEncounter(Account, Command, Fixture.Error))) return false;
    if (!TestTrue(TEXT("저장 후 이어하기"), Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error))) return false;
    TestTrue(TEXT("두 명만 같은 인연과 효과를 가진다"), Fixture.Member(0).TownGrowth.Bond == 2 && Fixture.Member(2).TownGrowth.Bond == 2 && Fixture.Member(1).TownGrowth.Bond == 0
        && Fixture.Member(0).TownGrowth.Effects.HasTagExact(Effect(TEXT("Constraint.Love"))) && Fixture.Member(2).TownGrowth.Effects.HasTagExact(Effect(TEXT("Constraint.Love"))));
    Command = Fixture.Command(TEXT("Constraint_Love"), 0, 1);
    Command.PartnerId = Fixture.Member(3).CharacterId;
    TestFalse(TEXT("방문당 한 쌍"), Fixture.Run->UseTownEncounter(Account, Command, Fixture.Error));
    TestFalse(TEXT("한쪽만 남은 인연은 저장할 수 없다"), Fixture.Edit([](URunSaveGame& Save) { Save.Party[2].TownGrowth.Bond = 0; return true; }));

    FTownEncounterFixture Festival;
    if (!TestTrue(TEXT("축제 마을 방문"), Festival.Visit(TEXT("Festival"), 2))) return false;
    if (!TestTrue(TEXT("동료를 주인공으로 뽑는다"), Festival.Use(TEXT("Constraint_Star"), 0, 1))) return false;
    TestTrue(TEXT("주인공 한 명"), Festival.Member(1).TownGrowth.Effects.HasTagExact(Effect(TEXT("Constraint.Star"))) && !Festival.Member(0).TownGrowth.Effects.HasTagExact(Effect(TEXT("Constraint.Star"))));
    if (!TestTrue(TEXT("이용 횟수만 초기화"), Festival.Edit([](URunSaveGame& Save) { Save.TargetRun.TownEncounter = FRunTownEncounterState(); return true; }))) return false;
    TestFalse(TEXT("파티에 주인공은 한 명"), Festival.Use(TEXT("Constraint_Star"), 0, 0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownWanderingTest, "ProjectA.Run.TownEncounters.Wandering", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownWanderingTest::RunTest(const FString& Parameters)
{
    using namespace RunTownEncounters;
    FTownEncounterFixture Fixture;
    if (!TestTrue(TEXT("황금밀밭 도착"), Fixture.Visit(TEXT("Basic"), 1))) return false;
    const auto Current = [&]() -> const FRunTownEncounterState& { return Fixture.Run->GetTargetRunState().TownEncounter; };
    if (!TestEqual(TEXT("도착 시 한 번 추첨"), Current().Draws.Num(), 1)) return false;
    const FName Offered = Current().Draws[0].EncounterId;
    const bool bAlms = Offered == TEXT("Wheat_Alms");
    const bool bEgg = Offered == TEXT("Wheat_Egg");
    if (!TestTrue(TEXT("유랑 사건 한 건만 노출"), bAlms || bEgg
        || Offered == TEXT("Wheat_Escape"))) return false;
    if (!TestTrue(TEXT("재접속 전과 같은 진열"), Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error) && Current().Draws[0].EncounterId == Offered)) return false;
    TestFalse(TEXT("추첨되지 않은 사건 거절"), Fixture.Use(bAlms ? TEXT("Escape_Protect") : TEXT("Alms_One")));
    const FName Choice = bAlms ? TEXT("Alms_One") : bEgg ? TEXT("Egg_Buy") : TEXT("Escape_Protect");
    const FRunTownEncounterCommand Command = Fixture.Command(Choice);
    const FRunAccountId Account = Fixture.Member().OwnerAccountId;
    const int32 Gold = Fixture.Member().Gold;
    if (!TestTrue(TEXT("사건 선택과 결과 저장"), Fixture.Run->UseTownEncounter(Account, Command, Fixture.Error))) return false;
    TestTrue(TEXT("요청 재전송"), Fixture.Run->UseTownEncounter(Account, Command, Fixture.Error));
    TestEqual(TEXT("대금은 한 번만 차감"), Fixture.Member().Gold, Gold - (bAlms ? 1 : bEgg ? 2 : 0));
    if (!TestEqual(TEXT("이야기 한 건"), Current().Stories.Num(), 1)) return false;
    const FRunTownStory Story = Current().Stories[0];
    TestFalse(TEXT("정체가 결정된다"), Story.Identity.IsNone());
    TestEqual(TEXT("동행 여부"), Story.Companion.IsNone(), bAlms);
    if (!TestTrue(TEXT("퀘스트 후 복귀와 이어하기"), Fixture.WinNextCombat() && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error))) return false;
    if (!TestEqual(TEXT("추첨 중복 없음"), Current().Draws.Num(), 1) || !TestEqual(TEXT("선택 기록 유지"), Current().Stories.Num(), 1)) return false;
    TestEqual(TEXT("정체 유지"), Current().Stories[0].Identity, Story.Identity);
    TestFalse(TEXT("다른 요청으로 같은 선택 불가"), Fixture.Use(Choice));
    if (bEgg) return TestEqual(TEXT("알 발견과 구매가 같은 이야기 사용"), Story.StoryId, FName(TEXT("MysteryEgg")));
    int32 Next = 0;
    const FGameplayTag Towns[] = {FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Capital")), FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.OrcTribe")),
        FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.MagicSchool"))};
    for (const FGameplayTag Town : Towns)
    {
        const auto Tags = MakeSituation(Fixture.Run->GetTargetRunState(), Town, 2);
        for (const FEncounter* FollowUp : FindPresent(Tags, Fixture.Run->GetPartyMembers(), Current(), 2))
        {
            if (FollowUp->StoryId.IsNone()) continue;
            TestEqual(TEXT("정체에 따른 재회"), FollowUp->RequireIdentity, Story.Identity);
            TestEqual(TEXT("당사자만 이어갈 수 있음"), GetRemaining(Current(), *FollowUp, Fixture.Member(1).CharacterId, 2), 0);
            ++Next;
        }
    }
    TestEqual(TEXT("재회 장소는 한 곳"), Next, 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownShadowContractTest, "ProjectA.Run.TownEncounters.ShadowContract", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownShadowContractTest::RunTest(const FString& Parameters)
{
    using namespace RunTownEncounters;
    const FEncounter* Contract = Find(TEXT("Abyss_Contract"));
    if (!TestTrue(TEXT("심연에서 계약 두 개 비교"), Contract && Contract->bPartyTarget
        && Contract->Options.Num() == 2)) return false;
    const FGameplayTag Cocoon = Effect(TEXT("Class.Cocoon"));
    const FGameplayTag Obey = Effect(TEXT("Shadow.Obey"));
    const FGameplayTag Rebel = Effect(TEXT("Shadow.Rebel"));
    TestFalse(TEXT("고치와 복종 공존 금지"), RunTownEffects::CanReceive(FGameplayTagContainer(Cocoon), Obey));
    TestFalse(TEXT("반역 뒤 고치 금지"), RunTownEffects::CanReceive(FGameplayTagContainer(Rebel), Cocoon));
    TestFalse(TEXT("두 계약 동시 체결 금지"), RunTownEffects::CanReceive(FGameplayTagContainer(Obey), Rebel));
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("심연 도착"), Town.Visit(TEXT("Abyss"), 9))) return false;
    const int32 Before = Town.Member(1).Gold;
    if (!TestTrue(TEXT("동료를 대상으로 반역 계약"), Town.Use(TEXT("Shadow_Rebel"), 0, 1))) return false;
    if (!Town.Run->LoadStandaloneCheckpoint(Town.Error)) return false;
    TestTrue(TEXT("계약 보존"), Town.Member(1).TownGrowth.Effects.HasTagExact(Rebel));
    TestEqual(TEXT("계약은 무료"), Town.Member(1).Gold, Before);
    TestFalse(TEXT("같은 방문에서 두 번째 계약 금지"), Town.Use(TEXT("Shadow_Obey")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownEggTest, "ProjectA.Run.TownEncounters.Egg", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownEggTest::RunTest(const FString& Parameters)
{
    using namespace RunTownEncounters;
    const FGameplayTag Egg = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Cargo.Egg"));
    const FGameplayTag Root = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Hatchling"));
    const FName Starts[] = {TEXT("Wheat_Egg"), TEXT("Mushroom_Egg"), TEXT("Harbor_Egg"), TEXT("Caravan_Egg")};
    const FName Habitats[] = {TEXT("Volcano_Hatch"), TEXT("Glacier_Hatch"), TEXT("Skeleton_Hatch"), TEXT("Moonlight_Hatch"), TEXT("Abyss_Hatch"), TEXT("WorldTree_Hatch")};
    for (FName Origin : Starts)
    {
        const FEncounter* Start = Find(Origin);
        if (!TestTrue(TEXT("같은 알 이야기로 시작"), Start && Start->StoryId == TEXT("MysteryEgg")
            && Start->Options[0].Effect == Egg)) return false;
        FRunTownEncounterState State;
        FRunTownStory& Story = State.Stories.AddDefaulted_GetRef();
        Story.CharacterId = FGuid::NewGuid();
        Story.Stage = Story.Visit = 1;
        Story.End = ERunTownStoryEnd::None;
        Story.StoryId = Start->StoryId;
        Story.Identity = Start->Identities[0];
        Story.LastChoice = Start->Options[0].Id;
        for (FName Other : Starts) TestEqual(TEXT("다른 출발지에서 두 번째 알을 얻지 못함"), GetRemaining(State, *Find(Other), Story.CharacterId, 2), 0);
        for (FName Destination : Habitats)
        {
            const FEncounter* Habitat = Find(Destination);
            if (!TestTrue(TEXT("서식지별 부화 효과"), Habitat && Habitat->Options[0].Effect.MatchesTag(Root))) return false;
            TestEqual(TEXT("발견 장소와 무관하게 부화 가능"), GetRemaining(State, *Habitat, Story.CharacterId, 2), 1);
            TestEqual(TEXT("다른 사람의 알을 쓸 수 없음"), GetRemaining(State, *Habitat, FGuid::NewGuid(), 2), 0);
        }
    }
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("버섯 마을 발견"), Town.Visit(TEXT("Mushroom"), 2))) return false;
    const int32 Gold = Town.Member().Gold;
    if (!TestTrue(TEXT("발견한 알을 가방에 넣기"), Town.Use(TEXT("Egg_Mushroom")))) return false;
    if (!TestTrue(TEXT("알을 지닌 채 재개"), Town.Run->LoadStandaloneCheckpoint(Town.Error))) return false;
    TestTrue(TEXT("가방 한 칸 보존"), Town.Member().TownGrowth.Effects.HasTagExact(Egg));
    TestEqual(TEXT("발견은 무료"), Town.Member().Gold, Gold);
    TestFalse(TEXT("같은 알 재판매 금지"), Town.Use(TEXT("Egg_Mushroom_Sell")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownTeachingTest, "ProjectA.Run.TownEncounters.Teaching", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownTeachingTest::RunTest(const FString& Parameters)
{
    using namespace RunTownEncounters;
    const FEncounter* Cathedral = Find(TEXT("Sanctuary_Teaching"));
    if (!TestTrue(TEXT("성직자의 가르침 여덟 후보"), Cathedral && Cathedral->Options.Num() == 8)) return false;
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("신성 마을 방문"), Town.Visit(TEXT("Sanctuary"), 5))) return false;
    const TArray<FName> Choices = Town.View(Cathedral->Options[0].Id).VisibleOptions;
    if (!TestEqual(TEXT("서로 다른 세 가지 기도"), Choices.Num(), 3)) return false;
    TestTrue(TEXT("방문 추첨 중복 없음"), Choices[0] != Choices[1] && Choices[1] != Choices[2]
        && Choices[0] != Choices[2]);
    if (!Town.Run->LoadStandaloneCheckpoint(Town.Error)) return false;
    TestTrue(TEXT("재개 시 추첨 순서 유지"), Choices == Town.View(Choices[0]).VisibleOptions);
    const int32 Power[] = {18, 16, 28, 28, 34, 34, 42, 50};
    const int32 Weight[] = {16, 16, 16, 16, 12, 12, 8, 4};
    for (int32 Index = 0; Index < Cathedral->Options.Num(); ++Index)
    {
        const FOption& Option = Cathedral->Options[Index];
        if (!Choices.Contains(Option.Id)) TestFalse(TEXT("제시되지 않은 기도 거부"), Town.Use(Option.Id));
        TestTrue(TEXT("첫 칸 가중치"), FMath::IsNearlyEqual(Cathedral->GetChance(Option), Weight[Index] * 0.01f));
        FGameplayTagContainer Effects(Option.Effect);
        Effects.AddTag(Effect(TEXT("Lesson.Fire")));
        TestTrue(TEXT("수업과 가르침 공존"), RunTownEffects::ValidateTags(Effects));
        FCombatRoundUnitView Entry;
        Entry.UnitId = 3;
        TArray<FCombatRoundSkill> Skills;
        TSet<FSoftObjectPath> Replaced;
        if (!TestTrue(*Option.Id.ToString(), RunWeaponActives::Append({}, Entry, Skills, Replaced, Town.Error, Effects))) return false;
        if (!TestEqual(TEXT("수업과 가르침 두 행동"), Skills.Num(), 2)) return false;
        const FCombatRoundSkill& Prayer = Skills.Last();
        TestEqual(TEXT("가르침 회복량"), Prayer.Power, static_cast<float>(Power[Index]));
        TestTrue(TEXT("회복 전용 행동"), Prayer.MPCost == 0 && Prayer.EffectTags.HasTagExact(ProjectACombatTags::Skill_Town_TeachingOnly)
            && Prayer.Variant.UnitId == Entry.UnitId && Prayer.CooldownSeconds > 0.f);
        if (Index > 1) continue;
        FRunEquipmentVisual Staff;
        Staff.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(Prayer.SkillId));
        Staff.SlotTag = URunEquipmentCatalog::GetWeaponSlot(0);
        Skills.Reset();
        Entry.SkillIds.Reset();
        if (!RunWeaponActives::Append({Staff}, Entry, Skills, Replaced, Town.Error, Effects)) return false;
        TestEqual(TEXT("동일 무기 스킬과 통합"), Skills.Num(), 2);
        TestTrue(TEXT("무료 횟수 뒤 일반 MP 비용 보존"), Skills[0].MPCost > 0 && Skills[0].EffectTags.HasTagExact(ProjectACombatTags::Skill_Town_Teaching)
            && !Skills[0].EffectTags.HasTagExact(ProjectACombatTags::Skill_Town_TeachingOnly));
    }
    if (!Town.SetGuest(0.f, 0.f, 0)) return false;
    TestFalse(TEXT("사망자가 배우지 못한다"), Town.Use(Choices[0]));
    if (!Town.SetGuest(1.f, 0.f, 0)) return false;
    if (!TestTrue(TEXT("골드 없이 학습"), Town.Use(Choices[0]))) return false;
    TestFalse(TEXT("같은 방문 두 번째 학습 불가"), Town.Use(Choices[1]));
    if (!Town.Run->LoadStandaloneCheckpoint(Town.Error)) return false;
    const FGameplayTagContainer& Learned = Town.Member().TownGrowth.Effects;
    TestTrue(TEXT("학습 결과 보존"), Learned.HasTagExact(Cathedral->FindOption(Choices[0])->Effect));
    FGameplayTagContainer Invalid = Learned;
    Invalid.AddTag(Cathedral->FindOption(Choices[1])->Effect);
    TestFalse(TEXT("중복 가르침 저장 거부"), RunTownEffects::ValidateTags(Invalid));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownLessonTest, "ProjectA.Run.TownEncounters.MagicSchool", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownLessonTest::RunTest(const FString& Parameters)
{
    using namespace RunTownEncounters;
    const FEncounter* School = Find(TEXT("School_Lesson"));
    if (!TestNotNull(TEXT("마법학교 특별 수업"), School)) return false;
    TestTrue(TEXT("마법학교 고정 사건"), School->Kind == FGameplayTag::RequestGameplayTag(TEXT("Town.Encounter.Kind.Fixed"))
        && School->TownTags.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.MagicSchool"))));
    TestTrue(TEXT("본인만 방문당 한 번 세 수업 중 선택"), School->Mode == EMode::Choose && !School->bPartyTarget
        && School->Uses == 1 && School->Options.Num() == 3);
    struct FLesson
    {
        FName Option;
        FGameplayTag Learned;
        FName Action;
        FName Staff;
        float Magic;
    };
    const FLesson Lessons[] =
    {
        {TEXT("Lesson_Fire"), Effect(TEXT("Lesson.Fire")), TEXT("Skill.Active.Fire"), TEXT("Weapon_Staff_Blue_Fire"), 22.f},
        {TEXT("Lesson_Icicle"), Effect(TEXT("Lesson.Icicle")), TEXT("Skill.Active.Icicle"), TEXT("Weapon_Staff_Blue_Cold"), 20.f},
        {TEXT("Lesson_Spark"), Effect(TEXT("Lesson.Spark")), TEXT("Skill.Active.Spark"), TEXT("Weapon_Staff_Blue_Lightning"), 20.f}
    };
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("5구간 마법학교 방문"), Town.Visit(TEXT("MagicSchool"), 5))) return false;
    if (!TestTrue(TEXT("특별 수업이 현재 사건 목록에 있다"), FindPresent(Town.Situation(), Town.Run->GetPartyMembers(), Town.Run->GetTargetRunState().TownEncounter, 5).Contains(School))) return false;
    if (!Town.SetGuest(0.f, 0.f, 0)) return false;
    TestFalse(TEXT("사망자는 수업을 들을 수 없다"), Town.Use(Lessons[0].Option));
    TestEqual(TEXT("사망자 거절 시 기회 보존"), Town.View(Lessons[0].Option).Remaining, 1);

    // Use the same visit for all three branches, with a matching staff and a sword that grants no lesson spells.
    // 같은 방문에서 세 선택을 각각 시험하도록 같은 주문을 주는 지팡이와 수업 주문이 없는 검을 준비합니다.
    TStrongObjectPtr<URunSaveGame> Ready(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
    if (!Ready) return false;
    FRunPartyMember& Guest = Ready->Party[0];
    Guest.CurrentHP = 1.f;
    FRandomStream Random(42);
    const auto AddWeapon = [&](FName Id) -> int32
    {
        const FRunItemDefinition* Base = Ready->ItemShopState.Catalog.FindByPredicate([Id](const FRunItemDefinition& Item) { return Item.ItemId == Id; });
        FRunItemDefinition Copy;
        if (!Base || !RunWeaponSkillRules::Generate(*Base, Ready->WeaponSkillRules, Random, Copy, Town.Error)) return INDEX_NONE;
        return Guest.Items.Add(MoveTemp(Copy));
    };
    const FName SwordId(TEXT("Weapon_Sword_White"));
    const int32 Sword = AddWeapon(SwordId);
    if (Sword == INDEX_NONE) return false;
    const auto Equip = [&](int32 Index)
    {
        FRunEquipmentCommand Command;
        Command.CharacterId = Town.Member().CharacterId;
        Command.ItemIndex = Index;
        Command.TargetSlot = URunEquipmentCatalog::GetWeaponSlot(0);
        Command.ExpectedRevision = Town.Member().Equipment.Revision;
        return Town.Run->ChangeEquipment(Town.Member().OwnerAccountId, Command, Town.Error);
    };
    for (const FLesson& Lesson : Lessons)
    {
        const FOption* Option = School->FindOption(Lesson.Option);
        if (!TestTrue(TEXT("무료 수업과 습득 효과 연결"), Option && Option->Gold == 0
            && Option->Effect == Lesson.Learned)) return false;
        const int32 Staff = AddWeapon(Lesson.Staff);
        if (Staff == INDEX_NONE
            || !FRunCheckpointStorage::Save(Ready.Get(), Town.Slot, Town.Error)
            || !Town.Run->LoadStandaloneCheckpoint(Town.Error)
            || !Equip(Staff)) return false;
        const auto CheckAction = [&](const TArray<FCombatRoundSkill>& Actions, bool bLearned)
        {
            int32 Count = 0;
            for (const FCombatRoundSkill& Action : Actions)
            {
                if (Action.SkillId != Lesson.Action) continue;
                ++Count;
                TestEqual(TEXT("수업으로 배운 주문만 MP 무료"), Action.MPCost, bLearned ? 0 : 2);
                TestEqual(TEXT("수업 효과 구별"), Action.EffectTags.HasTagExact(ProjectACombatTags::Skill_Town_Lesson), bLearned);
            }
            return TestEqual(*FString::Printf(TEXT("%s 주문은 한 줄"), *Lesson.Action.ToString()), Count, 1);
        };
        const auto CheckSkillWindow = [&](bool bLearned)
        {
            TArray<FRunEquipmentVisual> Equipment;
            TArray<FCombatRoundSkill> Actions;
            TMap<FName, FSoftObjectPath> Assets;
            return RunEquipmentRules::BuildVisuals(Town.Member(), Equipment, Town.Error, false)
                && RunSkillPriority::Collect(Town.Member(), Equipment, Actions, Assets, Town.Error)
                && CheckAction(Actions, bLearned);
        };
        if (!TestTrue(TEXT("수업 전 지팡이 주문"), CheckSkillWindow(false))) return false;
        const FRunTownEncounterCommand Request = Town.Command(Lesson.Option);
        const auto Learn = [&]() { return Town.Run->UseTownEncounter(Guest.OwnerAccountId, Request, Town.Error); };
        if (Lesson.Option == Lessons[0].Option)
        {
            FRunCheckpointStorage::FailNextWriteForTesting();
            TestFalse(TEXT("수업 저장 실패 시 확정 거절"), Learn());
            FRunCheckpointStorage::ClearFailuresForTesting();
            if (!TestTrue(TEXT("수업 기회와 지팡이 MP 비용 유지"), Town.View(Lesson.Option).Remaining == 1 && CheckSkillWindow(false))) return false;
        }
        if (!TestTrue(TEXT("골드와 마나 없이 배운 뒤 같은 요청 재전송"), Learn() && Learn()
            && CheckSkillWindow(true))) return false;
        TestEqual(TEXT("무료 수업 잔액"), Town.Member().Gold, 0);
        TestEqual(TEXT("개인 수업을 한 번 사용"), Town.View(Lesson.Option).Uses, 1);
        TestEqual(TEXT("다른 방문자의 수업 기회 보존"), GetRemaining(Town.Run->GetTargetRunState().TownEncounter, *School, Town.Member(1).CharacterId, 5), 1);
        if (!TestTrue(TEXT("검으로 교체하고 이어해도 배운 주문 유지"), Equip(Sword) && Town.Run->LoadStandaloneCheckpoint(Town.Error)
            && CheckSkillWindow(true))) return false;
        TestEqual(TEXT("저장된 수업으로 액티브 복원"), RunTownEffects::Lesson(Town.Member().TownGrowth.Effects).GetTagName(), Lesson.Action);
        for (const FLesson& Other : Lessons)
        {
            TestFalse(TEXT("이어한 뒤에도 같은 수업과 다른 수업 모두 거절"), Town.Use(Other.Option));
            TestEqual(TEXT("선택한 수업 하나만 유지"), Town.Member().TownGrowth.Effects.HasTagExact(Other.Learned), Other.Option == Lesson.Option);
            if (Other.Option == Lesson.Option) continue;
            FGameplayTagContainer Effects = Town.Member().TownGrowth.Effects;
            TestFalse(TEXT("횟수와 무관하게 두 번째 수업 거절"), RunTownEffects::CanReceive(Effects, Other.Learned));
            Effects.AddTag(Other.Learned);
            TestFalse(TEXT("서로 다른 두 수업이 든 효과 목록 거절"), RunTownEffects::ValidateTags(Effects));
        }

        FPartySnapshotMember Opponent;
        Opponent.ClassId = Guest.ClassId;
        Opponent.Appearance = Guest.Appearance;
        Opponent.Stats.MaxHP = Opponent.Stats.CurrentHP = 100.f;
        Opponent.Stats.Speed = 10.f;
        Opponent.TownEffects = Town.Member().TownGrowth.Effects;
        Opponent.TownZone = Town.Member().TownGrowth.Zone;
        FSnapshotResolvedBuild Unarmed;
        if (!SnapshotLoadout::Resolve(Opponent, {}, Unarmed, Town.Error, nullptr, false)) return false;
        TestTrue(TEXT("무장하지 않은 수강자도 장비 위력을 계산한다"), Unarmed.bHasLoadout);
        TestEqual(TEXT("무장하지 않은 수업은 장비 피해가 없다"), EquipmentCombatRules::LessonPower(Unarmed.Visuals), 0.f);
        for (const FName Weapon : {Lesson.Staff, SwordId})
        {
            Opponent.EquipmentIds = {Weapon};
            FSnapshotResolvedBuild Build;
            if (!SnapshotLoadout::Resolve(Opponent, {}, Build, Town.Error, nullptr, false)) return false;
            FCombatRoundUnitView Entry;
            Entry.UnitId = 1;
            TArray<FCombatRoundSkill> Actions;
            TSet<FSoftObjectPath> Replaced;
            if (!RunWeaponActives::Append(Build.Visuals, Entry, Actions, Replaced, Town.Error, Opponent.TownEffects) || !CheckAction(Actions, true)) return false;
            TestEqual(TEXT("상대의 수업은 일반·마법 피해 중 큰 값을 사용"), EquipmentCombatRules::LessonPower(Build.Visuals), Weapon == SwordId ? 10.f : Lesson.Magic);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownHealingSpringTest, "ProjectA.Run.TownEncounters.HealingSpring", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownHealingSpringTest::RunTest(const FString& Parameters)
{
    using namespace RunTownEncounters;
    const FEncounter* Event = Find(TEXT("Snow_Spring"));
    if (!TestNotNull(TEXT("온천 마을의 회복의 샘물"), Event) || !TestEqual(TEXT("0G부터 9G까지"), Event->Options.Num(), 10)) return false;
    for (int32 Cost = 0; Cost <= 9; ++Cost)
    {
        TestEqual(TEXT("선택지 비용"), Event->Options[Cost].Gold, -Cost);
        TMap<int32, int32> Outcomes;
        for (int32 Interval = 0; Interval < 10; ++Interval) ++Outcomes.FindOrAdd(SpringRecoveryPercent(Cost, Interval));
        TestEqual(TEXT("미회복 확률"), Outcomes.FindRef(0), FMath::Max(0, 4 - Cost));
        TestEqual(TEXT("25% 회복 확률"), Outcomes.FindRef(25), FMath::Clamp(7 - Cost, 0, 3));
        TestEqual(TEXT("50% 회복 확률"), Outcomes.FindRef(50), FMath::Clamp(9 - Cost, 0, 2));
        TestEqual(TEXT("1G당 완전 회복 10%p"), Outcomes.FindRef(100), Cost + 1);
    }
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("온천 마을 진입"), Town.Visit(TEXT("Snow"), 2))) return false;
    const auto Max = Town.Stats();
    if (!Town.SetGuest(Max.MaxHP, Max.MaxMP, 10)) return false;
    TestFalse(TEXT("회복할 곳이 없으면 무료 회차도 보존"), Town.Use("Spring_0"));
    if (!Town.SetGuest(1.f, 0.f, 8)) return false;
    TestFalse(TEXT("돈이 부족하면 거절"), Town.Use("Spring_9"));
    if (!Town.SetGuest(1.f, 0.f, 10)) return false;
    TStrongObjectPtr<URunSaveGame> Before(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
    if (!Before) return false;
    const auto Paid = Town.Command("Spring_9");
    const auto Buy = [&]() { return Town.Run->UseTownEncounter(Town.Member().OwnerAccountId, Paid, Town.Error); };
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("저장 실패 시 사용 취소"), Buy());
    FRunCheckpointStorage::ClearFailuresForTesting();
    TestTrue(TEXT("비용과 회복 모두 취소"), Town.Member().Gold == 10 && Town.Member().CurrentHP == 1.f);
    if (!TestTrue(TEXT("저장 재시도 후 같은 요청은 한 번만 결제"), Buy() && Buy())) return false;
    TestTrue(TEXT("9G 전액 회복"), Town.Member().CurrentHP == Max.MaxHP && Town.Member().CurrentMP == Max.MaxMP
        && Town.Member().Gold == 1);
    int32 Initial = -1;
    for (int32 Attempt = 0; Attempt < 2; ++Attempt)
    {
        if (!FRunCheckpointStorage::Save(Before.Get(), Town.Slot, Town.Error) || !Town.Run->LoadStandaloneCheckpoint(Town.Error)) return false;
        if (!TestTrue(TEXT("무료 샘물 사용"), Town.Use("Spring_0"))) return false;
        const int32 Percent = Town.View("Spring_0").Last.RecoveryPercent;
        if (Attempt == 0) Initial = Percent;
        TestEqual(TEXT("요청 번호가 바뀌어도 결과 고정"), Percent, Initial);
        TestEqual(TEXT("무료 회차 잔액 유지"), Town.Member().Gold, 10);
        TestEqual(TEXT("실제 HP 회복량"), Town.Member().CurrentHP, FMath::Min<float>(Max.MaxHP, 1.f + Max.MaxHP * Percent / 100.f), 0.001f);
        TestEqual(TEXT("실제 MP 회복량"), Town.Member().CurrentMP, Max.MaxMP * Percent / 100.f, 0.001f);
        if (!Town.Run->LoadStandaloneCheckpoint(Town.Error)) return false;
        TestFalse(TEXT("이어하기 후 같은 방문 재이용 거절"), Town.Use("Spring_9"));
    }
    if (!FRunCheckpointStorage::Save(Before.Get(), Town.Slot, Town.Error) || !Town.Run->LoadStandaloneCheckpoint(Town.Error)) return false;
    FRunTownServiceCommand Bath;
    Bath.Service = ETownService::HotSpring;
    Bath.CharacterId = Town.Member().CharacterId;
    Bath.TownTag = Town.Run->GetEncounterProgress().TownTag;
    Bath.Visit = Town.VisitNumber();
    for (int32 Index = 0; Index < 2; ++Index)
    {
        Bath.ExpectedBathCount = Index;
        if (!TestTrue(TEXT("노천탕 첫 입욕과 재입욕"), Town.Run->UseTownService(Town.Member().OwnerAccountId, Bath, Town.Error))) return false;
    }
    if (!TestTrue(TEXT("재입욕으로 쓴 HP 회복"), Town.Member().CurrentHP < Max.MaxHP && Town.Use("Spring_9"))) return false;
    TestEqual(TEXT("상한까지 회복"), Town.Member().CurrentHP, static_cast<float>(Max.MaxHP));
    TestEqual(TEXT("입욕 화염 중첩 유지"), Town.Run->GetTargetRunState().HotSpringStacks(Bath.CharacterId), 1);
    TestEqual(TEXT("입욕 횟수 유지"), Town.Run->GetTargetRunState().BathCount(Bath.CharacterId, Bath.Visit), 2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownMirageShopTest, "ProjectA.Run.TownEncounters.MirageShop", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownMirageShopTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("2구간 사막 오아시스 도착"), Town.Visit(TEXT("DesertOasis"), 2)) || !Town.SetGuest(50.f, 0.f, 20)) return false;
    const FName EncounterId(TEXT("Oasis_Mirage"));
    const FGuid Customer = Town.Member().CharacterId;
    const FRunItemShopState& Shop = Town.Run->GetItemShopState();
    const auto Stock = [&]() { return RunMirageShop::FindStock(Shop, Customer, EncounterId, 2); };
    const auto Command = [&](FName Option)
    {
        FRunTownEncounterCommand Result;
        Result.CharacterId = Customer;
        Result.TargetId = Customer;
        Result.RequestId = FGuid::NewGuid();
        Result.EncounterId = EncounterId;
        Result.Visit = 2;
        Result.OptionId = Option;
        return Result;
    };
    const auto Submit = [&](const FRunTownEncounterCommand& Request)
    {
        return Town.Run->UseTownEncounter(Town.Member().OwnerAccountId, Request, Town.Error);
    };
    TestTrue(TEXT("인카운터 장소에 상인이 있다"), FGameplayViewState::FromRun(Town.Run.Get(), FText()).TownEncounters.Contains(EncounterId));
    FRunTownEncounterCommand Invalid = Command(NAME_None);
    Invalid.TargetId = Town.Member(1).CharacterId;
    TestFalse(TEXT("다른 사람에게 진열을 열 수 없다"), Submit(Invalid));
    if (!TestTrue(TEXT("무료로 첫 상품 세 개를 연다"), Submit(Command(NAME_None))
        && Stock() && Stock()->Offers.Num() == 3 && Town.Member().Gold == 20)) return false;
    const auto First = *Stock();
    const auto Visible = FGameplayViewState::FromRun(Town.Run.Get(), FText()).ItemShopState.MirageStocks;
    TestTrue(TEXT("구매자 화면도 같은 세 상품을 표시한다"), Visible.Num() == 1 && Visible[0].RerollId() == First.RerollId());
    TSet<FName> Ids;
    const auto* Grades = RunItemRarityProbabilities::FindStockProbabilities(Shop, RunTownLayout::GetVisitTag(2), Town.Run->GetEncounterProgress().TownTag);
    for (const FRunItemShopOffer& Product : First.Offers)
    {
        Ids.Add(Product.Item.ItemId);
        TestFalse(TEXT("오아시스에서 원래 파는 공통·현지 특산품 제외"), RunItemShopCatalog::MatchesStockSource(Product.Item, Town.Run->GetEncounterProgress().TownTag));
        TestTrue(TEXT("초반 등급과 생성 조건 준수"), Grades && RunItemRarityProbabilities::AllowsRarity(*Grades, Product.Item.CatalogRarityTag)
            && Product.Item.ItemInstanceId.IsValid());
    }
    TestEqual(TEXT("등급별 후보가 소진되어도 세 종류가 서로 다르다"), Ids.Num(), 3);
    TestFalse(TEXT("진열을 무료로 다시 뽑을 수 없다"), Submit(Command(NAME_None)));
    if (!TestTrue(TEXT("새로고침 두 번도 회당 1G"), Submit(Command(First.RerollId()))
        && Submit(Command(Stock()->RerollId()))
        && Stock()->Rerolls == 2 && Town.Member().Gold == 18)) return false;
    TestFalse(TEXT("예전 진열로 재구매 불가"), Submit(Command(First.Offers[0].OfferId)));
    TestFalse(TEXT("지연된 리롤 요청 거절"), Submit(Command(First.RerollId())));
    const auto Current = *Stock();
    if (!TestTrue(TEXT("이어하기 후 리롤 수와 상품을 유지한다"), Town.Run->LoadStandaloneCheckpoint(Town.Error)
        && Stock() && Stock()->Rerolls == 2 && Stock()->RerollId() == Current.RerollId())) return false;
    const auto& Product = Current.Offers[0];
    const auto Purchase = Command(Product.OfferId);
    const int32 Price = FMath::CeilToInt32(Product.Item.Price * 1.5f);
    const int32 BagSize = Town.Member().Items.Num();
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("저장 실패 시 결제 취소"), Submit(Purchase));
    FRunCheckpointStorage::ClearFailuresForTesting();
    TestTrue(TEXT("구매 기회와 가방·잔액 유지"), !Stock()->Offers[0].bSold
        && Town.Member().Gold == 18 && Town.Member().Items.Num() == BagSize);
    if (!TestTrue(TEXT("주문 재시도와 중복 요청 처리"), Submit(Purchase) && Submit(Purchase))) return false;
    TestTrue(TEXT("정가 1.5배 올림을 한 번 지급하고 같은 사본을 받는다"), Town.Member().Gold == 18 - Price
        && Town.Member().Items.Num() == BagSize + 1
        && Town.Member().Items.Last().ItemInstanceId == Product.Item.ItemInstanceId);
    TestFalse(TEXT("구매한 뒤 리롤할 수 없다"), Submit(Command(Current.RerollId())));
    if (!TestTrue(TEXT("퀘스트 뒤 같은 마을로 복귀"), Town.WinNextCombat() && Town.Run->LoadStandaloneCheckpoint(Town.Error))) return false;
    TestFalse(TEXT("퀘스트 뒤나 재접속 후에도 방문당 한 점"), Submit(Command(Current.Offers[1].OfferId)));
    TStrongObjectPtr<URunSaveGame> Corrupt(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
    if (!Corrupt || Corrupt->TargetRun.TownEncounter.Records.IsEmpty()) return false;
    auto& Records = Corrupt->TargetRun.TownEncounter.Records;
    const auto* Receipt = Records.FindByPredicate([&](const FRunTownEncounterRecord& Entry) { return Entry.Request.RequestId == Purchase.RequestId; });
    if (!TestNotNull(TEXT("신기루 상인 구매 기록"), Receipt)) return false;
    FRunTownEncounterRecord Duplicate = *Receipt;
    Duplicate.Request.RequestId = FGuid::NewGuid();
    Records.Add(Duplicate);
    if (!FRunCheckpointStorage::Save(Corrupt.Get(), Town.Slot, Town.Error)) return false;
    TestFalse(TEXT("한 상품에 구매 기록 두 건 거부"), Town.Run->LoadStandaloneCheckpoint(Town.Error));
    Records.Pop();
    Corrupt->ItemShopState.MirageStocks.Reset();
    if (!FRunCheckpointStorage::Save(Corrupt.Get(), Town.Slot, Town.Error)) return false;
    TestFalse(TEXT("진열이 누락된 구매 기록 거부"), Town.Run->LoadStandaloneCheckpoint(Town.Error));
    return true;
}

namespace
{
    // Pick a real visit that draws a choice, a masterpiece, a normal result and a second choice in order.
    // 대성공, 걸작, 일반 성공, 대성공 순서로 추첨되는 실제 방문을 고릅니다.
    bool MatchesForgeDraws(const URunSaveGame& Save)
    {
        const uint32 Owner = HashCombine(GetTypeHash(Save.Identity.RunId), GetTypeHash(Save.Party[0].CharacterId));
        const auto Roll = [&](int32 Uses)
        {
            uint32 Seed = HashCombine(Owner, HashCombine(GetTypeHash(2), GetTypeHash(Uses)));
            Seed = HashCombine(Seed, FCrc::StrCrc32(TEXT("dwarf_forge")));
            FRandomStream Random(static_cast<int32>(HashCombine(Seed, GetTypeHash(Save.TargetRun.EncounterSeed))));
            return Random.RandRange(0, 99);
        };
        return Roll(1) >= 95
            && Roll(0) >= 95
            && Roll(2) < 75
            && FMath::IsWithinInclusive(Roll(3), 75, 94);
    }

    struct FWorkshopFixture : FTownEncounterFixture
    {
        TArray<FGuid> Copies[5];
        FGuid OtherCopy;

        // Use the frozen catalog and issue distinct copies of the same design, including a companion's copy.
        // 고정 카탈로그에서 같은 기획의 서로 다른 사본을 만들고 동료에게도 한 개를 줍니다.
        bool StockBag(bool bForge)
        {
            return Edit([&](URunSaveGame& Save)
            {
                FRandomStream Random(27);
                const TCHAR* Grades[] = {TEXT("흰색"), TEXT("초록색"), TEXT("파란색"), TEXT("보라색"), TEXT("주황색")};
                for (int32 Grade = 0; Grade < UE_ARRAY_COUNT(Grades); ++Grade)
                {
                    const FGameplayTag Rarity = RunItemShopCatalog::ResolveRarityTag(Grades[Grade]);
                    const auto* Base = Save.ItemShopState.Catalog.FindByPredicate([Rarity](const FRunItemDefinition& Item)
                    {
                        return Item.CatalogRarityTag == Rarity && Item.Tags.HasTag(RunItemCatalog::GetCommonTag());
                    });
                    if (!Base) return false;
                    const int32 Count = bForge ? (Grade == 1 ? 5 : 3) : 1;
                    for (int32 Index = 0; Index < Count; ++Index)
                    {
                        FRunItemDefinition Copy;
                        if (!RunWeaponSkillRules::Generate(*Base, Save.WeaponSkillRules, Random, Copy, Error)) return false;
                        const bool bPaidWithHP = (Grade == 2 && Index == (bForge ? 1 : 0))
                            || (Grade == 1 && Index == 4);
                        if (bPaidWithHP) Copy = RunTownShops::MakePurchase(Copy, {0, 1});
                        Copies[Grade].Add(Copy.ItemInstanceId);
                        Save.Party[0].Items.Add(MoveTemp(Copy));
                    }
                    if (Grade == 2)
                    {
                        FRunItemDefinition& Other = Save.Party[1].Items.AddDefaulted_GetRef();
                        if (!RunWeaponSkillRules::Generate(*Base, Save.WeaponSkillRules, Random, Other, Error)) return false;
                        OtherCopy = Other.ItemInstanceId;
                    }
                }
                return true;
            });
        }

        int32 IndexOf(const FGuid& Id) const
        {
            return Member().Items.IndexOfByPredicate([Id](const FRunItemDefinition& Item) { return Item.ItemInstanceId == Id; });
        }

        FRunTownEncounterCommand Offer(const TArray<FGuid>& Ids) const
        {
            FRunTownEncounterCommand Request = Command();
            Request.Materials = Ids;
            Request.EquipmentRevision = Member().Equipment.Revision;
            return Request;
        }

        bool Submit(const FRunTownEncounterCommand& Request)
        {
            return Run->UseTownEncounter(Member().OwnerAccountId, Request, Error);
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownExchangeTest, "ProjectA.Run.TownEncounters.Workshop.Exchange", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownExchangeTest::RunTest(const FString& Parameters)
{
    FWorkshopFixture Town;
    if (!TestTrue(TEXT("2구간 고블린 고물상 도착"), Town.Visit(TEXT("GoblinJunk"), 2) && Town.StockBag(false))) return false;
    if (!TestTrue(TEXT("맞교환 사건이 열렸다"), Town.Encounter() && Town.Encounter()->Id == TEXT("Goblin_Exchange")
        && Town.Encounter()->Mode == RunTownEncounters::EMode::Exchange)) return false;
    const FRunPartyMember Before = Town.Member();
    TestEqual(TEXT("등급 없는 장비"), RunWorkshop::Rank(FRunItemDefinition()), INDEX_NONE);
    for (int32 Rank = 0; Rank < UE_ARRAY_COUNT(Town.Copies); ++Rank)
    {
        const int32 Index = Town.IndexOf(Town.Copies[Rank][0]);
        if (!TestTrue(TEXT("생성한 장비를 가방에서 찾는다"), Before.Items.IsValidIndex(Index))) return false;
        TestEqual(TEXT("흰색부터 주황색까지 등급 순서"), RunWorkshop::Rank(Before.Items[Index]), Rank);
        TestEqual(TEXT("맞교환은 보라색까지"), RunWorkshop::CanOffer(Before, Index, false), Rank <= 3);
        TestEqual(TEXT("합성은 파란색까지"), RunWorkshop::CanOffer(Before, Index, true), Rank <= 2);
    }
    const auto* Worn = Before.Items.FindByPredicate([&](const FRunItemDefinition& Item)
    {
        return !RunEquipmentRules::IsStartingOutfit(Item) && RunEquipmentRules::IsItemEquipped(Before, Town.IndexOf(Item.ItemInstanceId));
    });
    if (!TestNotNull(TEXT("착용 중인 시작 무기"), Worn)) return false;
    TestFalse(TEXT("장착한 장비는 맞교환 목록에서 제외"), RunWorkshop::CanOffer(Before, Town.IndexOf(Worn->ItemInstanceId), false));
    TestFalse(TEXT("착용 장비 거절"), Town.Submit(Town.Offer({Worn->ItemInstanceId})));
    TestFalse(TEXT("동료 가방의 장비 거절"), Town.Submit(Town.Offer({Town.OtherCopy})));
    TestFalse(TEXT("없는 장비 거절"), Town.Submit(Town.Offer({FGuid::NewGuid()})));
    TestFalse(TEXT("주황색 장비 거절"), Town.Submit(Town.Offer(Town.Copies[4])));
    TestFalse(TEXT("두 개를 동시에 맡길 수 없다"), Town.Submit(Town.Offer({Town.Copies[2][0], Town.Copies[1][0]})));
    const FRunTownEncounterCommand First = Town.Offer(Town.Copies[2]);
    FRunTownEncounterCommand Invalid = First;
    ++Invalid.EquipmentRevision;
    TestFalse(TEXT("다른 가방 버전 거절"), Town.Submit(Invalid));
    FRunAccountId Stranger = Before.OwnerAccountId;
    Stranger.Subject += TEXT("-other");
    TestFalse(TEXT("본인만 맞교환할 수 있다"), Town.Run->UseTownEncounter(Stranger, First, Town.Error));
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("저장 실패 시 맞교환 취소"), Town.Submit(First));
    FRunCheckpointStorage::ClearFailuresForTesting();
    if (!TestTrue(TEXT("원본과 교환 기회 유지"), Town.Uses() == 0 && Town.Member().Equipment.Revision == Before.Equipment.Revision
        && Town.IndexOf(First.Materials[0]) != INDEX_NONE)) return false;
    FRunItemDefinition Material = Before.Items[Town.IndexOf(First.Materials[0])];
    for (int32 Use = 1; Use <= 3; ++Use)
    {
        const auto Request = Use == 1 ? First : Town.Offer({Material.ItemInstanceId});
        if (!TestTrue(TEXT("받은 장비를 다시 맡길 수 있다"), Town.Submit(Request))) return false;
        const FRunItemDefinition Product = Town.Member().Items.Last();
        TestTrue(TEXT("같은 등급의 다른 장비로 바꾸고 판매 제한 유지"), !RunItemShopCatalog::IsSameCatalogItem(Material, Product)
            && RunWorkshop::Rank(Product) == 2 && Product.bSaleLocked
            && Product.ItemInstanceId.IsValid() && Town.IndexOf(Material.ItemInstanceId) == INDEX_NONE);
        TestTrue(TEXT("공통 또는 고물상 특산품"), RunItemShopCatalog::MatchesStockSource(Product, Town.Run->GetEncounterProgress().TownTag));
        TestTrue(TEXT("가방 수량과 골드 유지"), Town.Member().Items.Num() == Before.Items.Num() && Town.Member().Gold == Before.Gold);
        if (!TestTrue(TEXT("이어하기 후 같은 요청 재전송"), Town.Run->LoadStandaloneCheckpoint(Town.Error) && Town.Submit(Request))) return false;
        TestTrue(TEXT("저장한 사본 한 개만 지급"), Town.Member().Items.Last().ItemInstanceId == Product.ItemInstanceId
            && Town.Uses() == Use && Town.Guest().Item.ToString() == Product.DisplayName.ToString());
        Invalid = Request;
        Invalid.Materials = Town.Copies[1];
        TestFalse(TEXT("같은 요청 ID로 재료 변경 거절"), Town.Submit(Invalid));
        Material = Product;
    }
    TestFalse(TEXT("한 방문 네 번째 교환 거절"), Town.Submit(Town.Offer({Material.ItemInstanceId})));
    TestEqual(TEXT("세 번으로 소진"), Town.View().Remaining, 0);
    TStrongObjectPtr<URunSaveGame> Corrupt(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
    if (!TestTrue(TEXT("정상 교환 기록 검증"), Corrupt && RunTownEncounters::Validate(*Corrupt, Town.Error))) return false;
    auto& Records = Corrupt->TargetRun.TownEncounter.Records;
    const int32 Initial = Records.IndexOfByPredicate([&](const FRunTownEncounterRecord& Record) { return Record.Request.RequestId == First.RequestId; });
    const FGuid FinalId = Town.Guest().Request.RequestId;
    const int32 Final = Records.IndexOfByPredicate([&](const FRunTownEncounterRecord& Record) { return Record.Request.RequestId == FinalId; });
    if (Initial == INDEX_NONE || Final == INDEX_NONE) return false;
    Records.Swap(Initial, Final);
    TestFalse(TEXT("교환 회차 순서가 뒤집힌 저장 거절"), RunTownEncounters::Validate(*Corrupt, Town.Error));
    Records.Swap(Initial, Final);
    Records[Final].Request.Materials = First.Materials;
    TestFalse(TEXT("서로 다른 교환에 같은 사본을 쓴 저장 거절"), RunTownEncounters::Validate(*Corrupt, Town.Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownForgeTest, "ProjectA.Run.TownEncounters.Workshop.Forge", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownForgeTest::RunTest(const FString& Parameters)
{
    FWorkshopFixture Town;
    if (!TestTrue(TEXT("2구간 드워프 광산 도착"), Town.Visit(TEXT("DwarfMine"), 2, MatchesForgeDraws) && Town.StockBag(true))) return false;
    if (!TestTrue(TEXT("장비 합성 사건이 열렸다"), Town.Encounter() && Town.Encounter()->Id == TEXT("Dwarf_Forge")
        && Town.Encounter()->Mode == RunTownEncounters::EMode::Forge)) return false;
    const int32 BagSize = Town.Member().Items.Num();
    const int32 Gold = Town.Member().Gold;
    const TArray<FGuid>& Blue = Town.Copies[2];
    const TArray<FGuid>& Green = Town.Copies[1];
    TestFalse(TEXT("합성 재료 두 개 거절"), Town.Submit(Town.Offer({Blue[0], Blue[1]})));
    TestFalse(TEXT("같은 사본 중복 투입 거절"), Town.Submit(Town.Offer({Blue[0], Blue[1], Blue[0]})));
    TestFalse(TEXT("다른 등급을 섞으면 거절"), Town.Submit(Town.Offer({Blue[0], Blue[1], Town.Copies[1][0]})));
    TestFalse(TEXT("동료의 같은 장비를 넣으면 거절"), Town.Submit(Town.Offer({Blue[0], Blue[1], Town.OtherCopy})));
    TestFalse(TEXT("보라색 합성 거절"), Town.Submit(Town.Offer(Town.Copies[3])));
    TestFalse(TEXT("주황색 합성 거절"), Town.Submit(Town.Offer(Town.Copies[4])));
    const auto First = Town.Offer({Blue[2], Blue[0], Blue[1]});
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("저장 실패 시 합성 취소"), Town.Submit(First));
    FRunCheckpointStorage::ClearFailuresForTesting();
    TestTrue(TEXT("재료 세 개와 합성 횟수 복원"), Town.Member().Items.Num() == BagSize && Town.Uses() == 0
        && Town.Member().Equipment.Revision == First.EquipmentRevision);
    if (!TestTrue(TEXT("같은 기획의 개별 사본 세 개로 대성공"), Town.Submit(First))) return false;
    const FRunTownEncounterRecord Pending = Town.Guest();
    if (!TestTrue(TEXT("대성공 후보 세 개를 저장하고 지급은 보류"), RunWorkshop::IsPending(Pending)
        && Pending.WorkshopChoices.Num() == 3 && Town.Member().Items.Num() == BagSize - 3)) return false;
    for (const FGuid& Id : First.Materials) TestEqual(TEXT("재료 사본 단위로 소모"), Town.IndexOf(Id), INDEX_NONE);
    for (FName Id : Pending.WorkshopChoices)
    {
        const auto* Base = Town.Run->GetItemShopState().Catalog.FindByPredicate([Id](const FRunItemDefinition& Item) { return Item.ItemId == Id; });
        TestTrue(TEXT("세 후보 모두 보라색의 공통 장비 또는 광산 특산품"), Base
            && Base->CatalogRarityTag == RunItemShopCatalog::ResolveRarityTag(TEXT("보라색"))
            && RunItemShopCatalog::MatchesStockSource(*Base, Town.Run->GetEncounterProgress().TownTag));
    }
    if (!TestTrue(TEXT("이어하기와 재전송 후에도 뽑은 순서 보존"), Town.Run->LoadStandaloneCheckpoint(Town.Error)
        && Town.Submit(First) && Town.Guest().WorkshopChoices == Pending.WorkshopChoices
        && Town.Uses() == 1 && RunWorkshop::IsPending(Town.Guest()))) return false;
    TStrongObjectPtr<URunSaveGame> Corrupt(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
    if (!TestTrue(TEXT("정상 대성공 기록 검증"), Corrupt && RunTownEncounters::Validate(*Corrupt, Town.Error))) return false;
    auto* Receipt = Corrupt->TargetRun.TownEncounter.Records.FindByPredicate([&](const FRunTownEncounterRecord& Record) { return Record.Request.RequestId == First.RequestId; });
    if (!Receipt || Receipt->WorkshopChoices.Num() != 3
        || Receipt->Request.Materials.Num() != 3) return false;
    Receipt->Request.Materials[1].Invalidate();
    TestFalse(TEXT("재료 사본 ID가 비어 있는 저장 거절"), RunTownEncounters::Validate(*Corrupt, Town.Error));
    Receipt->Request.Materials[1] = Receipt->Request.Materials[0];
    TestFalse(TEXT("한 사본을 두 번 소모한 저장 거절"), RunTownEncounters::Validate(*Corrupt, Town.Error));
    Receipt->Request.Materials[1] = Town.OtherCopy;
    TestFalse(TEXT("소모 처리한 재료가 동료에게 남아 있는 저장 거절"), RunTownEncounters::Validate(*Corrupt, Town.Error));
    Receipt->Request.Materials = First.Materials;
    Receipt->WorkshopChoices.Pop();
    TestFalse(TEXT("후보가 누락된 저장 거절"), RunTownEncounters::Validate(*Corrupt, Town.Error));
    const auto Masterpiece = Town.Offer({Green[0], Green[1], Green[2]});
    TestFalse(TEXT("미수령 결과를 새 합성으로 덮어쓸 수 없다"), Town.Submit(Masterpiece));
    FRunTownEncounterCommand Claim = Town.Command();
    Claim.WorkshopId = Pending.Request.RequestId;
    Claim.OptionId = Pending.WorkshopChoices[2];
    FRunTownEncounterCommand Invalid = Claim;
    Invalid.WorkshopId = FGuid::NewGuid();
    TestFalse(TEXT("다른 합성의 지급 요청 거절"), Town.Submit(Invalid));
    Invalid = Claim;
    Invalid.OptionId = TEXT("InvalidChoice");
    TestFalse(TEXT("세 후보 밖의 장비 거절"), Town.Submit(Invalid));
    Invalid = Claim;
    Invalid.TargetId = Town.Member(1).CharacterId;
    TestFalse(TEXT("수령인 바꿔치기 거절"), Town.Submit(Invalid));
    FRunAccountId Stranger = Town.Member().OwnerAccountId;
    Stranger.Subject += TEXT("-other");
    TestFalse(TEXT("다른 사용자 수령 거절"), Town.Run->UseTownEncounter(Stranger, Claim, Town.Error));
    FRunCheckpointStorage::FailNextWriteForTesting();
    TestFalse(TEXT("선택 결과 저장 실패 시 지급 취소"), Town.Submit(Claim));
    FRunCheckpointStorage::ClearFailuresForTesting();
    TestTrue(TEXT("후보와 가방 상태 유지"), RunWorkshop::IsPending(Town.Guest()) && Town.Guest().WorkshopChoices == Pending.WorkshopChoices
        && Town.Member().Items.Num() == BagSize - 3);
    if (!TestTrue(TEXT("세 번째 후보 수령 후 재시작·재전송"), Town.Submit(Claim) && Town.Run->LoadStandaloneCheckpoint(Town.Error)
        && Town.Submit(Claim))) return false;
    const FRunItemDefinition Result = Town.Member().Items.Last();
    TestTrue(TEXT("판매 제한 재료가 하나라도 있으면 선택한 결과에 승계"), Result.ItemId == Claim.OptionId
        && Result.bSaleLocked && RunWorkshop::Rank(Result) == 3 && Town.Guest().Item.ToString() == Result.DisplayName.ToString());
    TestTrue(TEXT("합성 한 번에 보상 한 번"), Town.Member().Items.Num() == BagSize - 2
        && Town.Uses() == 1 && !RunWorkshop::IsPending(Town.Guest()));
    TStrongObjectPtr<URunSaveGame> Claimed(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
    if (!Claimed || Claimed->TargetRun.TownEncounter.Records.IsEmpty()) return false;
    auto& Granted = Claimed->TargetRun.TownEncounter.Records.Last();
    Granted.bWorkshopSaleLocked = false;
    TestFalse(TEXT("재료와 다른 판매 제한 거절"), RunTownEncounters::Validate(*Claimed, Town.Error));
    Granted = Pending;
    TestFalse(TEXT("이미 지급한 후보를 미수령으로 바꾼 저장 거절"), RunTownEncounters::Validate(*Claimed, Town.Error));
    Invalid = Claim;
    Invalid.RequestId = FGuid::NewGuid();
    TestFalse(TEXT("이미 받은 결과를 다른 요청으로 다시 받을 수 없다"), Town.Submit(Invalid));
    TestFalse(TEXT("선택 전에 준비한 합성 요청은 가방이 달라져 거절"), Town.Submit(Masterpiece));
    if (!TestTrue(TEXT("초록색 세 개로 걸작 합성"), Town.Submit(Town.Offer(Masterpiece.Materials)))) return false;
    TestTrue(TEXT("걸작은 두 등급 높은 한 개를 바로 받고 판매 가능"), RunWorkshop::Rank(Town.Member().Items.Last()) == 3
        && !Town.Member().Items.Last().bSaleLocked && !RunWorkshop::IsPending(Town.Guest()));
    if (!TestTrue(TEXT("흰색 세 개로 일반 성공"), Town.Submit(Town.Offer(Town.Copies[0])))) return false;
    TestTrue(TEXT("일반 성공은 한 등급 높은 한 개를 바로 받는다"), RunWorkshop::Rank(Town.Member().Items.Last()) == 1
        && Town.Member().Items.Num() == BagSize - 6 && Town.Member().Gold == Gold);
    const FGuid Crafted = Town.Member().Items.Last().ItemInstanceId;
    if (!TestTrue(TEXT("합성 결과를 재료로 네 번째 무료 합성"), Town.Submit(Town.Offer({Green[3], Crafted, Green[4]}))
        && Town.Uses() == 4 && Town.Member().Gold == Gold && Town.IndexOf(Crafted) == INDEX_NONE)) return false;
    if (!TestTrue(TEXT("합성 결과를 재사용한 뒤 이어하기"), Town.Run->LoadStandaloneCheckpoint(Town.Error))) return false;
    const FRunTownEncounterRecord Last = Town.Guest();
    if (!TestTrue(TEXT("두 번째 대성공 선택 대기"), RunWorkshop::IsPending(Last) && Last.WorkshopChoices.Num() == 3)) return false;
    TStrongObjectPtr<URunSaveGame> Duplicate(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Town.Slot, Town.Error)));
    if (!TestTrue(TEXT("제작한 장비를 재료로 쓴 기록 검증"), Duplicate && RunTownEncounters::Validate(*Duplicate, Town.Error))) return false;
    auto* Paid = Duplicate->TargetRun.TownEncounter.Records.FindByPredicate([&](const FRunTownEncounterRecord& Record) { return Record.Request.RequestId == First.RequestId; });
    if (!Paid) return false;
    Paid->WorkshopClaim = FRunTownEncounterCommand();
    Paid->OptionId = Last.OptionId;
    Paid->Item = FText::GetEmpty();
    TestFalse(TEXT("한 사람이 두 대성공을 동시에 미수령한 저장 거절"), RunTownEncounters::Validate(*Duplicate, Town.Error));
    if (!TestTrue(TEXT("선택 없이 출발한 뒤 이어하기"), Town.Run->LeaveRunEncounter() && Town.Run->LoadStandaloneCheckpoint(Town.Error))) return false;
    TestTrue(TEXT("출발할 때 판매 제한이 있는 첫 후보를 한 번만 받는다"), Town.Member().Items.Last().ItemId == Last.WorkshopChoices[0]
        && Town.Member().Items.Last().bSaleLocked && Town.Member().Items.Num() == BagSize - 8 && !RunWorkshop::IsPending(Town.Guest()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownWeaponOrderTest, "ProjectA.Run.TownEncounters.WeaponOrder", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownWeaponOrderTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Town;
    if (!TestTrue(TEXT("9구간 왕도 입장"), Town.Visit(TEXT("Capital"), 9)) || !Town.SetGuest(50.f, 0.f, 22)) return false;
    if (!TestTrue(TEXT("주문 상점에 들어가기 전에 방어구 상점에서 무료권 사용"), Town.UseFreeArmorReroll())) return false;
    const FRunEncounterOffer* Weapon = Town.WeaponShop();
    if (!TestNotNull(TEXT("무기 상점"), Weapon)) return false;
    const FName ShopId = Weapon->EncounterId;
    if (!TestTrue(TEXT("왕도 무기 상점 입장"), Town.Run->SelectRunEncounter(ShopId))) return false;
    const FRunItemShopState& Shop = Town.Run->GetItemShopState();
    const auto Orders = Shop.PartyOrders;
    if (!TestTrue(TEXT("일반 5칸과 별도 주문 3칸"), Shop.Offers.Num() == 5 && Orders.Num() == 3)) return false;
    const FGameplayTag Orange = RunItemShopCatalog::ResolveRarityTag(TEXT("주황색"));
    const auto& Rarities = RunTownShops::Find(Shop.ActiveTownTag).Rarities;
    const auto* Grade = Rarities.Entries.FindByPredicate([Orange](const FRunItemRarityProbability& Entry) { return Entry.RarityTag == Orange; });
    TestTrue(TEXT("왕도 일반 진열의 주황 확률은 그대로 2%"), Grade && Grade->ProbabilityBasisPoints == 200);
    FGameplayTagContainer Required;
    Required.AddTag(RunItemCatalog::GetCommonTag());
    Required.AddTag(RunItemShopCatalog::GetWeaponTag());
    Required.AddTag(Orange);
    const FGameplayTagQuery Query = FGameplayTagQuery::MakeQuery_MatchAllTags(Required);
    TArray<int32> Candidates;
    if (!RunItemRarityProbabilities::GetEligibleIndices(Shop.Catalog, Rarities, Query, Candidates, Town.Error, &Town.Run->GetWeaponSkillRules(), true)) return false;
    TestEqual(TEXT("왕도에서도 파는 공통 주황 무기·보조 후보"), Candidates.Num(), 19);
    TSet<FName> Names;
    for (const FRunItemShopOffer& Order : Orders)
    {
        TestTrue(TEXT("주문은 위 후보에 속한다"), Candidates.ContainsByPredicate([&](int32 Index) { return Shop.Catalog[Index].ItemId == Order.Item.ItemId; }));
        Names.Add(Order.Item.ItemId);
    }
    TestEqual(TEXT("진열 내 중복 없음"), Names.Num(), 3);
    const auto Buy = [&](FName OfferId)
    {
        return Town.Run->PurchaseShopOffer(Town.Member().OwnerAccountId, Town.Member().CharacterId, OfferId, Town.Error, Shop.Revision);
    };
    TestFalse(TEXT("22G로 주문 불가"), Buy(Orders[0].OfferId));
    if (!TestTrue(TEXT("일반 진열을 리롤한다"), Town.SetGuest(50.f, 0.f, 100) && Buy(FRunItemShopState::GetRerollOfferId()))) return false;
    if (!TestTrue(TEXT("퇴장하고 저장에서 복귀해 다시 연다"), Town.Run->LeaveRunEncounter()
        && Town.Run->LoadStandaloneCheckpoint(Town.Error)
        && Town.Run->SelectRunEncounter(ShopId))) return false;
    const auto Cards = FGameplayViewState::FromRun(Town.Run.Get(), FText::GetEmpty()).ItemShopState.Offers;
    if (!TestEqual(TEXT("기존 상품 카드에 주문도 함께 보인다"), Cards.Num(), 8)) return false;
    for (int32 Index = 0; Index < Orders.Num(); ++Index)
    {
        TestTrue(TEXT("리롤과 재접속 시에도 주문 사본 유지"), Cards[5 + Index].bPartyOrder && Cards[5 + Index].OfferId == Orders[Index].OfferId);
    }
    if (!TestTrue(TEXT("23G를 내고 첫 번째를 주문한다"), Buy(Orders[0].OfferId))) return false;
    TestEqual(TEXT("리롤 2G와 주문 23G 차감"), Town.Member().Gold, 75);
    TestTrue(TEXT("주문 마감 유지"), Town.Run->LoadStandaloneCheckpoint(Town.Error) && !Buy(Orders[1].OfferId));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownShopRulesTest, "ProjectA.Run.TownEncounters.ShopRules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownShopRulesTest::RunTest(const FString& Parameters)
{
    const FGameplayTag Capital = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Capital"));
    const FGameplayTag Vampire = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Vampire"));
    FRunItemDefinition Item;
    const int32 Prices[] = {2, 3, 6, 15};
    const int32 Royal[] = {3, 5, 9, 23};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Prices); ++Index)
    {
        Item.Price = Prices[Index];
        TestEqual(TEXT("왕도 가격은 1.5배 올림"), RunTownShops::Price(Item, Capital), Royal[Index]);
        TestEqual(TEXT("영지는 1G당 HP 5"), RunTownShops::GetCost(Vampire, RunTownShops::Price(Item, Vampire)).HP, Prices[Index] * 5);
        TestEqual(TEXT("다른 마을은 그대로"), RunTownShops::Price(Item, FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Snow"))), Prices[Index]);
    }

    const auto OpenShop = [this](FTownEncounterFixture& Fixture) -> const FRunItemShopState*
    {
        if (!TestTrue(TEXT("방어구 상점 무료 리롤은 골드와 HP를 내지 않고 회복 상한도 유지한다"), Fixture.UseFreeArmorReroll())) return nullptr;
        const FRunEncounterOffer* Shop = Fixture.WeaponShop();
        const bool bOpened = Shop && Fixture.Run->SelectRunEncounter(Shop->EncounterId);
        return TestTrue(TEXT("장비 상점 입장"), bOpened) ? &Fixture.Run->GetItemShopState() : nullptr;
    };
    const auto Buy = [](FTownEncounterFixture& Fixture, FName OfferId)
    {
        return Fixture.Run->PurchaseShopOffer(Fixture.Member().OwnerAccountId, Fixture.Member().CharacterId, OfferId, Fixture.Error, Fixture.Run->GetItemShopState().Revision);
    };

    FTownEncounterFixture Palace;
    if (!TestTrue(TEXT("왕도 방문"), Palace.Visit(TEXT("Capital"), 9)) || !TestTrue(TEXT("골드 준비"), Palace.SetGuest(50.f, 0.f, 100))) return false;
    const FRunItemShopState* Shop = OpenShop(Palace);
    if (!Shop) return false;
    TestEqual(TEXT("첫 리롤 2G"), Shop->RerollPrice, 2);
    const FGameplayTag White = RunItemShopCatalog::ResolveRarityTag(TEXT("흰색"));
    for (const FRunItemShopOffer& Offer : Shop->Offers) TestTrue(TEXT("왕도는 흰색을 팔지 않는다"), Offer.Item.CatalogRarityTag != White);
    const int32 Cost = RunTownShops::Price(Shop->Offers[0].Item, Capital);
    TestTrue(TEXT("왕도에서 구매"), Buy(Palace, Shop->Offers[0].OfferId));
    TestEqual(TEXT("왕도 가격만큼 지불"), Palace.Member().Gold, 100 - Cost);
    TestTrue(TEXT("왕도에서 리롤"), Buy(Palace, FRunItemShopState::GetRerollOfferId()));
    TestTrue(TEXT("리롤은 2G를 내고 3G로 오른다"), Palace.Member().Gold == 98 - Cost && Palace.Run->GetItemShopState().RerollPrice == 3);
    TestTrue(TEXT("왕도 진열 저장 후 이어하기"), Palace.Run->LoadStandaloneCheckpoint(Palace.Error));

    FTownEncounterFixture Manor;
    if (!TestTrue(TEXT("영지 방문"), Manor.Visit(TEXT("Vampire"), 6)) || !TestTrue(TEXT("골드 없이 체력만 준비"), Manor.SetGuest(50.f, 0.f, 0))) return false;
    Shop = OpenShop(Manor);
    if (!Shop) return false;
    const FName First = Shop->Offers[0].OfferId;
    const float HP = Shop->Offers[0].Item.Price * 5.f;
    TestTrue(TEXT("체력으로 구매"), Buy(Manor, First));
    TestTrue(TEXT("골드는 그대로이고 HP만 줄어든다"), Manor.Member().Gold == 0 && Manor.Member().CurrentHP == 50.f - HP);
    TestTrue(TEXT("체력으로 리롤"), Buy(Manor, FRunItemShopState::GetRerollOfferId()));
    TestEqual(TEXT("리롤은 HP 5"), Manor.Member().CurrentHP, 45.f - HP);
    TestTrue(TEXT("산 사본에만 판매 제한이 남는다"), Manor.Member().Items.Last().bSaleLocked && !Manor.Run->GetItemShopState().Offers.ContainsByPredicate([](const FRunItemShopOffer& Offer) { return Offer.Item.bSaleLocked; }));
    FRunItemSaleCommand Sale;
    Sale.CharacterId = Manor.Member().CharacterId;
    Sale.ItemIndex = Manor.Member().Items.Num() - 1;
    Sale.Asset = Manor.Member().Items.Last().Asset;
    Sale.ItemInstanceId = Manor.Member().Items.Last().ItemInstanceId;
    Sale.ExpectedEquipmentRevision = Manor.Member().Equipment.Revision;
    Sale.ExpectedShopRevision = Manor.Run->GetItemShopState().Revision;
    Sale.EncounterId = Manor.Run->GetEncounterProgress().SelectedEncounterId;
    TestFalse(TEXT("체력으로 산 장비는 판매할 수 없다"), Manor.Run->SellItem(Manor.Member().OwnerAccountId, Sale, Manor.Error));
    TestEqual(TEXT("판매 불가 이유를 알린다"), Manor.Error.ToString(), FString(TEXT("체력으로 산 장비와 물려받은 검은 판매할 수 없습니다.")));
    if (!TestTrue(TEXT("HP를 5만 남긴다"), Manor.Edit([](URunSaveGame& Save) { Save.Party[0].CurrentHP = 5.f; return true; }))) return false;
    TestFalse(TEXT("HP가 1 이상 남지 않으면 살 수 없다"), Buy(Manor, Manor.Run->GetItemShopState().Offers[0].OfferId));
    TestEqual(TEXT("거절되면 HP도 그대로"), Manor.Member().CurrentHP, 5.f);

    const int32 Paid = FMath::RoundToInt32(HP) + 5;
    TestEqual(TEXT("구매와 리롤로 낸 HP가 불러온 뒤에도 남는다"), Manor.Member().PaidHP, Paid);
    if (!TestTrue(TEXT("상점에서 나와 여관비 준비"), Manor.Run->LeaveRunEncounter() && Manor.SetGuest(5.f, 0.f, 100))) return false;
    FRunTownServiceCommand Treatment;
    Treatment.CharacterId = Manor.Member().CharacterId;
    Treatment.TownTag = Vampire;
    Treatment.Visit = Manor.VisitNumber();
    Treatment.Service = ETownService::Treatment;
    const auto Heal = [&]() { return Manor.Run->UseTownService(Manor.Member().OwnerAccountId, Treatment, Manor.Error); };
    TestFalse(TEXT("이전 여관 치료는 요청해도 실행되지 않는다"), Heal());
    TestEqual(TEXT("낸 HP만큼 낮은 상한까지만 회복 가능"), RunTownEffects::RecoveryLimit(Manor.Member(), Manor.Stats().MaxHP), Manor.Stats().MaxHP - Paid);
    const int32 Gold = Manor.Member().Gold;
    TestFalse(TEXT("치료 재요청 거절"), Heal());
    TestEqual(TEXT("거절된 치료는 골드를 받지 않는다"), Manor.Member().Gold, Gold);
    FRunPartyMember Full = Manor.Member();
    Full.CurrentHP = Manor.Stats().MaxHP;
    TestEqual(TEXT("상한보다 높은 HP는 낮추지 않는다"), RunTownServices::Recovery(ETownService::Treatment, Full, Full.CurrentHP, 0.f).HP, 0.f);
    Full.PaidHP = FMath::CeilToInt32(Full.CurrentHP) + 1;
    TestEqual(TEXT("회복 상한은 1보다 낮아지지 않는다"), RunTownEffects::RecoveryLimit(Full, Full.CurrentHP), 1.f);
    // A start that fails after the phase change, but before the first checkpoint, is not a combat.
    // 단계 전환 뒤 첫 저장 전에 실패한 시작은 전투로 세지 않습니다.
    const int32 NextCombat = Manor.Run->GetCompletedNodes().Num();
    const FGameplayTag Quest = NextCombat % 2 == 0 ? RunPveDifficulty::GetMediumTag() : FGameplayTag();
    if (!TestTrue(TEXT("마을을 떠난다"), Manor.Run->LeaveRunEncounter())) return false;
    if (!TestTrue(TEXT("전투 단계로 바뀐 뒤 시작을 취소한다"), Manor.Run->BeginEncounter(Manor.Run->GetNodes()[NextCombat].NodeId, Quest) && Manor.Run->MarkCombatStarted() && Manor.Run->AbortEncounter())) return false;
    TestEqual(TEXT("취소된 시작은 낸 HP를 지우지 않는다"), Manor.Member().PaidHP, Paid);
    TestTrue(TEXT("취소 뒤 불러와도 상한이 남는다"), Manor.Run->LoadStandaloneCheckpoint(Manor.Error) && Manor.Member().PaidHP == Paid);
    if (!TestTrue(TEXT("같은 마을로 돌아간다"), Manor.Run->ReturnToTown())) return false;
    if (!TestTrue(TEXT("돌아온 마을에서도 치료 요청을 거절한다"), Manor.SetGuest(5.f, 0.f, 100) && !Heal())) return false;
    TestEqual(TEXT("돌아온 마을에서도 낮아진 상한 유지"), RunTownEffects::RecoveryLimit(Manor.Member(), Manor.Stats().MaxHP), Manor.Stats().MaxHP - Paid);
    if (!TestTrue(TEXT("다음 전투를 시작하고 이긴다"), Manor.WinNextCombat())) return false;
    TestTrue(TEXT("전투가 시작되면 상한이 풀려 다음 도착에서 모두 회복한다"), Manor.Member().PaidHP == 0 && Manor.Member().CurrentHP == Manor.Stats().MaxHP);
    TestTrue(TEXT("판매 제한은 전투 뒤에도 남는다"), Manor.Member().Items.ContainsByPredicate([&Sale](const FRunItemDefinition& Owned) { return Owned.ItemInstanceId == Sale.ItemInstanceId && Owned.bSaleLocked; }));
    TestFalse(TEXT("음수로 바뀐 지불 기록은 불러오지 않는다"), Manor.Edit([](URunSaveGame& Save) { Save.Party[0].PaidHP = -1; return true; }));
    return true;
}

namespace
{
    // Personal uses this character spent on one encounter.
    // 이 캐릭터가 인카운터 하나를 이용한 횟수입니다.
    int32 CountUses(const FTownEncounterFixture& Fixture, FName EncounterId, int32 Index)
    {
        return RunTownEncounters::GetUses(Fixture.Run->GetTargetRunState().TownEncounter, *RunTownEncounters::Find(EncounterId), Fixture.Member(Index).CharacterId, 0);
    }

    const FRunPersonalState* Companion(const FTownEncounterFixture& Fixture, int32 Index)
    {
        return Fixture.Run->FindPersonalState(Fixture.Member(Index).CharacterId);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownAiErrandsTest, "ProjectA.Run.TownAi.Errands", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownAiErrandsTest::RunTest(const FString& Parameters)
{
    const RunTownAi::FRules* Rules = RunTownAi::GetRules();
    if (!TestNotNull(TEXT("판단 기준 표를 읽는다"), Rules)) return false;
    FTownEncounterFixture Fixture;
    if (!TestTrue(TEXT("첫 마을 방문"), Fixture.Visit(TEXT("Basic"), 1)))
    {
        AddError(Fixture.Error.ToString());
        return false;
    }
    URunStateSubsystem* Run = Fixture.Run.Get();
    for (int32 Index = 1; Index < 4; ++Index) TestTrue(TEXT("동료도 같은 골드로 시작한다"), Fixture.Member(Index).Gold == Fixture.Member().Gold && Fixture.Member().Gold > 0);
    TestFalse(TEXT("판단 전에는 동료의 진열이 없다"), Companion(Fixture, 1) != nullptr);

    // 1 is nearly dead with little gold, 2 is rich and healthy, 3 is nearly dead without gold.
    // 1번은 적은 골드로 빈사, 2번은 부유하고 건강, 3번은 골드 없이 빈사 상태입니다.
    const bool bPrepared = Fixture.Edit([](URunSaveGame& Save)
    {
        Save.Party[1].CurrentHP = Save.Party[3].CurrentHP = 1.f;
        Save.Party[1].CurrentMP = 0.f;
        Save.Party[1].Gold = 10;
        Save.Party[2].Gold = 500;
        Save.Party[3].Gold = 0;
        return true;
    });
    if (!TestTrue(TEXT("동료 상태 준비"), bPrepared)) return false;
    const FRunEncounterOffer* Offer = Run->GetEncounterProgress().Offers.FindByPredicate([](const FRunEncounterOffer& Entry) { return Entry.IsItemShop(); });
    if (!TestTrue(TEXT("인간이 상점을 열었다 나온다"), Offer && Run->SelectRunEncounter(Offer->EncounterId) && Run->LeaveRunEncounter())) return false;
    const FRunPartyMember Human = Fixture.Member();
    const TArray<FRunTownShopStock> HumanStock = Run->GetEncounterProgress().TownStocks;
    TArray<FRunCompanionReport> Reports;
    Run->OnCompanionsActed.AddLambda([&Reports](const TArray<FRunCompanionReport>& New) { Reports = New; });
    if (!TestTrue(TEXT("퀘스트로 출발"), Run->LeaveRunEncounter()))
    {
        AddError(Run->GetSaveError().ToString());
        return false;
    }

    TestTrue(TEXT("인간의 골드·장비·상태는 그대로다"), Fixture.Member().Gold == Human.Gold && Fixture.Member().Items.Num() == Human.Items.Num() && Fixture.Member().CurrentHP == Human.CurrentHP && Fixture.Member().Equipment.Revision == Human.Equipment.Revision);
    const TArray<FRunTownShopStock>& KeptStock = Run->GetEncounterProgress().TownStocks;
    if (TestEqual(TEXT("인간의 진열 수는 그대로다"), KeptStock.Num(), HumanStock.Num()))
    {
        for (int32 Index = 0; Index < HumanStock[0].Offers.Num(); ++Index) TestTrue(TEXT("인간의 상품은 그대로다"), KeptStock[0].Offers[Index].Item.ItemInstanceId == HumanStock[0].Offers[Index].Item.ItemInstanceId && !KeptStock[0].Offers[Index].bSold);
    }
    TestNull(TEXT("인간에게는 개인 진열을 만들지 않는다"), Run->FindPersonalState(Human.CharacterId));
    TestEqual(TEXT("일반 여관은 빈사 동료의 회복을 자동 결제하지 않는다"), Fixture.Member(1).CurrentHP, 1.f);
    TestTrue(TEXT("부유한 동료는 자기 진열에서 산다"), Fixture.Member(2).Gold < 500 && Companion(Fixture, 2) && Companion(Fixture, 2)->Stocks.ContainsByPredicate([](const FRunTownShopStock& Stock) { return Stock.Offers.ContainsByPredicate([](const FRunItemShopOffer& Entry) { return Entry.bSold; }); }));
    if (Companion(Fixture, 1) && Companion(Fixture, 2)) TestTrue(TEXT("동료마다 진열 사본이 다르다"), Companion(Fixture, 1)->Stocks[0].Offers[0].Item.ItemInstanceId != Companion(Fixture, 2)->Stocks[0].Offers[0].Item.ItemInstanceId);
    for (int32 Index = 1; Index < 4; ++Index)
    {
        TestTrue(TEXT("동료의 골드는 음수가 되지 않는다"), Fixture.Member(Index).Gold >= 0);
        for (const FRunTownShopStock& Stock : Companion(Fixture, Index)->Stocks) TestEqual(TEXT("동료는 리롤하지 않는다"), Stock.RerollPrice, 1);
    }
    TestTrue(TEXT("행동과 이유를 한 줄로 알린다"), Reports.Num() >= 2 && Reports.ContainsByPredicate([&](const FRunCompanionReport& Report) { return Report.CharacterId == Fixture.Member(2).CharacterId && Report.Text.ToString().Contains(TEXT("구매")) && !Report.Text.ToString().Contains(TEXT("\n")); }));
    for (const FRunCompanionReport& Report : Reports) AddInfo(Report.Text.ToString());
    if (!TestTrue(TEXT("저장 후 이어하기"), Run->LoadStandaloneCheckpoint(Fixture.Error))) AddError(Fixture.Error.ToString());

    // Going back and leaving again must reuse the same stock and find nothing new to do.
    // 돌아왔다가 다시 떠나도 같은 진열을 쓰며 새로 할 일이 없어야 합니다.
    const TArray<FRunPartyMember> Settled = Run->GetPartyMembers();
    const FGuid FirstCopy = Companion(Fixture, 2)->Stocks[0].Offers[0].Item.ItemInstanceId;
    if (!TestTrue(TEXT("마을로 돌아왔다 다시 출발"), Run->ReturnToTown() && Run->LeaveRunEncounter())) return false;
    TestTrue(TEXT("진열을 다시 뽑지 않는다"), Companion(Fixture, 2)->Stocks[0].Offers[0].Item.ItemInstanceId == FirstCopy);
    for (int32 Index = 1; Index < 4; ++Index) TestTrue(TEXT("반복 출발로 다시 사거나 회복하지 않는다"), Fixture.Member(Index).Gold == Settled[Index].Gold && Fixture.Member(Index).CurrentHP == Settled[Index].CurrentHP && Fixture.Member(Index).Items.Num() == Settled[Index].Items.Num());

    if (!TestTrue(TEXT("퀘스트 승리"), Run->BeginEncounter(Run->GetNodes()[0].NodeId, RunPveDifficulty::GetMediumTag()) && Run->MarkCombatStarted() && Run->CompleteEncounter(ECombatResult::Victory) && RunRewardTests::CollectPendingGoldRewards(Run))) return false;
    TArray<int32> Before;
    TArray<int32> Bags;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        Before.Add(Fixture.Member(Index).Gold);
        Bags.Add(Fixture.Member(Index).Items.Num());
    }
    TArray<FRunMonsterDefinition> Roster;
    TArray<int32> Range;
    if (!TestTrue(TEXT("골드 범위"), RunPveDifficulty::Resolve(Run->GetTargetRunState(), 0, Roster, Range, Fixture.Error)) || !TestTrue(TEXT("마을로 복귀"), Run->ContinueRun())) return false;
    TestTrue(TEXT("인간의 보상은 더 늘지 않는다"), Fixture.Member().Gold == Before[0] && Fixture.Member().Items.Num() == Bags[0]);
    TSet<FName> Commons;
    TSet<FName> Uniques;
    for (const FRunMonsterDefinition& Monster : Roster)
    {
        for (const int32 Drop : RunCombatRewards::FindMonsterDrops(Run->GetItemShopState(), Monster.MonsterId, false)) Commons.Add(Run->GetItemShopState().Catalog[Drop].ItemId);
        for (const int32 Drop : RunCombatRewards::FindMonsterDrops(Run->GetItemShopState(), Monster.MonsterId, true)) Uniques.Add(Run->GetItemShopState().Catalog[Drop].ItemId);
    }
    for (int32 Index = 1; Index < 4; ++Index)
    {
        const int32 Paid = Fixture.Member(Index).Gold - Before[Index];
        TestTrue(TEXT("동료는 같은 범위의 퀘스트 골드를 받는다"), Paid >= FMath::Min(Range) && Paid <= FMath::Max(Range));
        int32 Records = 0;
        for (const FRunChoiceRecord& Record : Run->GetChoiceLog().Records) Records += Record.Kind == ERunChoiceKind::Reward && Record.CharacterId == Fixture.Member(Index).CharacterId ? 1 : 0;
        const int32 Loot = Fixture.Member(Index).Items.Num() - Bags[Index];
        TestTrue(TEXT("동료도 일반 장비 하나를 보장받고 고유 장비는 최대 하나 더 받는다"), Loot >= 1 && Loot <= 2 && Commons.Contains(Fixture.Member(Index).Items[Bags[Index]].ItemId) && (Loot == 1 || Uniques.Contains(Fixture.Member(Index).Items.Last().ItemId)));
        TestEqual(TEXT("정산은 장비마다 한 번만 기록한다"), Records, Loot);
    }
    TestFalse(TEXT("다시 정산할 수 없다"), Run->ContinueRun());
    TestTrue(TEXT("정산 후 이어하기"), Run->LoadStandaloneCheckpoint(Fixture.Error));

    // Skipping from the quest board also departs, so companions act there too.
    // 게시판에서 건너뛰어도 마을을 떠나므로 동료가 행동합니다.
    FTownEncounterFixture Skipped;
    if (!TestTrue(TEXT("건너뛰기용 첫 마을"), Skipped.Visit(TEXT("Basic"), 1) && Skipped.Edit([](URunSaveGame& Save) { Save.Party[1].CurrentHP = 1.f; return true; }))) return false;
    const int32 Purse = Skipped.Member(3).Gold;
    if (!TestTrue(TEXT("퀘스트 건너뛰기"), Skipped.Run->SkipPveQuest())) AddError(Skipped.Run->GetSaveError().ToString());
    TestEqual(TEXT("건너뛰어도 여관 회복이 추가되지 않는다"), Skipped.Member(1).CurrentHP, 1.f);
    TestTrue(TEXT("건너뛴 퀘스트는 골드를 주지 않는다"), Skipped.Member(3).Gold <= Purse);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownAiEncountersTest, "ProjectA.Run.TownAi.Encounters", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownAiEncountersTest::RunTest(const FString& Parameters)
{
    const RunTownAi::FRules* Rules = RunTownAi::GetRules();
    if (!TestNotNull(TEXT("판단 기준 표를 읽는다"), Rules)) return false;
    const auto Leave = [this](FTownEncounterFixture& Fixture)
    {
        const bool bLeft = Fixture.Run->LeaveRunEncounter() && Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error);
        if (!bLeft) AddError(Fixture.Run->GetSaveError().ToString() + Fixture.Error.ToString());
        return bLeft;
    };

    FTownEncounterFixture Lagoon;
    if (!TestTrue(TEXT("석호 방문"), Lagoon.Visit(TEXT("WaterCity"), 2)) || !Leave(Lagoon)) return false;
    TestEqual(TEXT("인간 대신 낚시하지 않는다"), CountUses(Lagoon, TEXT("Lagoon_Fishing"), 0), 0);
    for (int32 Index = 1; Index < 4; ++Index) TestEqual(TEXT("동료는 무료 낚시를 모두 쓴다"), CountUses(Lagoon, TEXT("Lagoon_Fishing"), Index), 3);

    FTownEncounterFixture Witch;
    if (!TestTrue(TEXT("마녀 마을 방문"), Witch.Visit(TEXT("Witch"), 5))) return false;
    const FRunPartyMember& Warrior = Witch.Member(2);
    const auto Score = [&](FName EncounterId, FName OptionId, bool bCoop = false, int32 Skills = 3) { return RunTownAi::ScoreOption(*Rules, Warrior, *RunTownEncounters::Find(EncounterId)->FindOption(OptionId), Skills, bCoop); };
    TestTrue(TEXT("물리 빌드는 힘을 원하고 지능은 원하지 않는다"), Score(TEXT("Witch_Potion"), TEXT("Potion_Giant")) > 0.f && Score(TEXT("Witch_Potion"), TEXT("Potion_Sage")) <= 0.f);
    for (const TCHAR* Danger : {TEXT("Gift_Hunger"), TEXT("Gift_Madness"), TEXT("Gift_Glass")}) TestEqual(TEXT("생존을 위협하는 선물은 받지 않는다"), Score(TEXT("Witch_Gift"), Danger), 0.f);
    TestTrue(TEXT("스킬이 하나뿐이면 연속 금지를 피한다"), Score(TEXT("Witch_Gift"), TEXT("Gift_Oblivion")) > 0.f && Score(TEXT("Witch_Gift"), TEXT("Gift_Oblivion"), false, 1) == 0.f);
    TestEqual(TEXT("협동 AI는 새 제약을 맺지 않는다"), Score(TEXT("Witch_Gift"), TEXT("Gift_Greed"), true), 0.f);
    TestTrue(TEXT("협동 AI도 축복은 받는다"), Score(TEXT("Treasure_Blessing"), TEXT("Golden_Blessing"), true) > 0.f);
    TestEqual(TEXT("전직은 스스로 고르지 않는다"), Score(TEXT("Bamboo_Monk"), TEXT("Class_Monk")), 0.f);
    if (!Leave(Witch)) return false;
    for (int32 Index = 1; Index < 4; ++Index) TestEqual(TEXT("비약과 선물 중 하나만 받는다"), CountUses(Witch, TEXT("Witch_Potion"), Index) + CountUses(Witch, TEXT("Witch_Gift"), Index), 1);

    FTownEncounterFixture Mushroom;
    if (!TestTrue(TEXT("버섯 마을 방문"), Mushroom.Visit(TEXT("Mushroom"), 2))) return false;
    // Vampires cannot be healed at the inn, so this health stays too low for the worst poison.
    // 뱀파이어는 여관에서 회복할 수 없으므로 가장 심한 중독을 견딜 HP가 끝까지 없습니다.
    const bool bWeak = Mushroom.Edit([](URunSaveGame& Save)
    {
        Save.Party[3].TownGrowth.Effects.AddTag(Effect(TEXT("Class.Vampire")));
        Save.Party[3].TownGrowth.Zone = 2;
        Save.Party[3].CurrentHP = 20.f;
        return true;
    });
    if (!TestTrue(TEXT("약한 동료 준비"), bWeak) || !Leave(Mushroom)) return false;
    TestEqual(TEXT("중독을 견딜 수 없으면 버섯을 먹지 않는다"), CountUses(Mushroom, TEXT("Mushroom_Tasting"), 3), 0);

    FTownEncounterFixture Giant;
    if (!TestTrue(TEXT("거인 마을 방문"), Giant.Visit(TEXT("Giant"), 5)) || !Leave(Giant)) return false;
    TestTrue(TEXT("파티 사건은 인간에게 남긴다"), !Giant.Run->GetTargetRunState().TownEncounter.Records.ContainsByPredicate([](const FRunTownEncounterRecord& Record) { return Record.Request.EncounterId == TEXT("Giant_Form"); }));

    FTownEncounterFixture Spring;
    if (!TestTrue(TEXT("온천 방문"), Spring.Visit(TEXT("Snow"), 2)) || !TestTrue(TEXT("골드 없는 빈사 동료"), Spring.Edit([](URunSaveGame& Save) { Save.Party[1].CurrentHP = 1.f; Save.Party[1].Gold = 0; return true; })) || !Leave(Spring)) return false;
    TestTrue(TEXT("온천에서는 무료 첫 입욕으로 회복한다"), Spring.Member(1).CurrentHP >= Spring.Stats(1).MaxHP * Rules->HPGoal && Spring.Run->GetTargetRunState().BathCount(Spring.Member(1).CharacterId, 2) == 1);
    TestEqual(TEXT("인간의 입욕은 쓰지 않는다"), Spring.Run->GetTargetRunState().BathCount(Spring.Member().CharacterId, 2), 0);

    FTownEncounterFixture Manor;
    if (!TestTrue(TEXT("뱀파이어 영지 방문"), Manor.Visit(TEXT("Vampire"), 6)) || !TestTrue(TEXT("체력 준비"), Manor.Edit([](URunSaveGame& Save) { Save.Party[2].Gold = 50; return true; })) || !Leave(Manor)) return false;
    TestTrue(TEXT("체력으로 사도 목표 HP를 남긴다"), Manor.Member(2).CurrentHP >= Manor.Stats(2).MaxHP * Rules->HPGoal - 1.f);
    for (int32 Index = 1; Index < 4; ++Index)
    {
        int32 LockedHP = 0;
        for (const FRunItemDefinition& Item : Manor.Member(Index).Items) if (Item.bSaleLocked) LockedHP += RunTownShops::GetCost(FGameplayTag::RequestGameplayTag(TEXT("Town.Theme.Vampire")), Item.Price).HP;
        TestEqual(TEXT("동료가 낸 HP만큼 판매할 수 없는 장비가 남는다"), LockedHP, Manor.Member(Index).PaidHP);
    }
    return true;
}

namespace
{
    constexpr const TCHAR* TestFixedKind = TEXT("Town.Encounter.Kind.Fixed");
    constexpr const TCHAR* TestMushroomTown = TEXT("Town.Theme.Mushroom");
    constexpr const TCHAR* TestBeforeQuest = TEXT("Town.Encounter.Timing.BeforeQuest");
    constexpr const TCHAR* TestAfterQuest = TEXT("Town.Encounter.Timing.AfterQuest");

    struct FTestEncounterRow
    {
        const TCHAR* Id = TEXT("");
        const TCHAR* Kind = TestFixedKind;
        const TCHAR* Towns = TestMushroomTown;
        const TCHAR* Zones = TEXT("");
        const TCHAR* Timing = TEXT("");
        const TCHAR* Difficulty = TEXT("");
        const TCHAR* Target = TEXT("");
        const TCHAR* Party = TEXT("");
        const TCHAR* Members = TEXT("");
        const TCHAR* Bond = TEXT("");
    };

    FString MakeTestEncounters(TConstArrayView<FTestEncounterRow> Rows)
    {
        FString Text = TEXT("사건 ID,종류,마을 태그,등장 구간,이용 시점,전투 조건,이름,방식,방문당 횟수,Run당 횟수,대상,택일 그룹,대상 조건,파티 조건,서로 다른 파티원 조건,인연 조건,실행 문구,확인 문구,안내\n");
        for (const FTestEncounterRow& Row : Rows)
        {
            const TCHAR* Cells[] =
            {
                Row.Id, Row.Kind, Row.Towns, Row.Zones, Row.Timing, Row.Difficulty, TEXT("시험"), TEXT("선택"), TEXT("1"), TEXT("0"), TEXT("본인"), TEXT(""),
                Row.Target, Row.Party, Row.Members, Row.Bond, TEXT("실행"), TEXT(""), TEXT("안내")
            };
            Text += FString::Join(Cells, TEXT(",")) + TEXT("\n");
        }
        return Text;
    }

    // One option per encounter that gives a single point of strength.
    // 사건마다 힘 1을 주는 선택지를 하나씩 둡니다.
    FString MakeTestOptions(TConstArrayView<FTestEncounterRow> Rows)
    {
        FString Text = TEXT("선택지 ID,사건 ID,이름,설명,가중치,힘,민첩,지능,최대 HP,중독,HP 회복,MP 전부 회복,골드,장비 등급,효과 태그,당첨 눈\n");
        for (const FTestEncounterRow& Row : Rows) Text += FString(Row.Id) + TEXT("_Option,") + Row.Id + TEXT(",시험,시험,1,1,0,0,0,0,0,0,0,,,\n");
        return Text;
    }

    TSet<FName> GetEncounterIds(TConstArrayView<const RunTownEncounters::FEncounter*> Encounters)
    {
        TSet<FName> Ids;
        for (const RunTownEncounters::FEncounter* Encounter : Encounters) Ids.Add(Encounter->Id);
        return Ids;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownEncounterFilterTest, "ProjectA.Run.TownEncounters.Filter", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownEncounterFilterTest::RunTest(const FString& Parameters)
{
    TArray<FTestEncounterRow> Rows;
    const auto Add = [&Rows](const TCHAR* Id) -> FTestEncounterRow&
    {
        FTestEncounterRow& Row = Rows.AddDefaulted_GetRef();
        Row.Id = Id;
        return Row;
    };
    Add(TEXT("Test_Fixed"));
    Add(TEXT("Test_General")).Kind = TEXT("Town.Encounter.Kind.General");
    Add(TEXT("Test_Linked")).Kind = TEXT("Town.Encounter.Kind.Linked");
    Add(TEXT("Test_Wandering")).Kind = TEXT("Town.Encounter.Kind.Wandering");
    Add(TEXT("Test_Witch")).Towns = TEXT("Town.Theme.Witch");
    Add(TEXT("Test_TwoTowns")).Towns = TEXT("Town.Theme.Witch|Town.Theme.Mushroom");
    Add(TEXT("Test_Late")).Zones = TEXT("Town.Visit.Late");
    Add(TEXT("Test_EarlyMiddle")).Zones = TEXT("Town.Visit.Early|Town.Visit.Middle");
    Add(TEXT("Test_Medium")).Difficulty = TEXT("Encounter.Combat.PvE.Difficulty.Medium");
    Add(TEXT("Test_High")).Difficulty = TEXT("Encounter.Combat.PvE.Difficulty.High");
    Add(TEXT("Test_Before")).Timing = TestBeforeQuest;
    Add(TEXT("Test_After")).Timing = TestAfterQuest;
    Add(TEXT("Test_Owner")).Target = TEXT("Item.Weapon.Sword");
    Add(TEXT("Test_Party")).Party = TEXT("Town.Effect.Class.Knight|Town.Effect.Class.Undead");
    Add(TEXT("Test_Members")).Members = TEXT("Town.Effect.Class.Knight;Town.Effect.Class.Undead");
    Add(TEXT("Test_Bond")).Bond = TEXT("Town.Effect.Constraint.Love|Town.Effect.Class.Knight;Town.Effect.Constraint.Love");
    const RunTownEncounters::FScopedTestTables Tables(MakeTestEncounters(Rows), MakeTestOptions(Rows));

    TArray<FRunPartyMember> Party;
    Party.SetNum(2);
    for (FRunPartyMember& Member : Party) Member.bCreated = true;
    FRunTargetState State;
    const FGameplayTag Mushroom = FGameplayTag::RequestGameplayTag(FName(TestMushroomTown));
    const FRunTownEncounterState Unused;
    const auto Present = [&](int32 Completed) { return GetEncounterIds(RunTownEncounters::FindPresent(RunTownEncounters::MakeSituation(State, Mushroom, Completed), Party, Unused, RunTownServices::VisitNumber(Completed))); };
    TestEqual(TEXT("마을에 배치한 사건은 유랑을 포함해 모두 읽는다"), RunTownEncounters::FindInTown(Mushroom).Num(), Rows.Num() - 1);

    TSet<FName> Shown = Present(2);
    TestTrue(TEXT("고정·일반·연계는 함께 표시한다"), Shown.Contains(TEXT("Test_Fixed")) && Shown.Contains(TEXT("Test_General")) && Shown.Contains(TEXT("Test_Linked")));
    TestFalse(TEXT("유랑은 추첨 없이 표시하지 않는다"), Shown.Contains(TEXT("Test_Wandering")));
    TestTrue(TEXT("적은 마을 중 하나에서 열린다"), Shown.Contains(TEXT("Test_TwoTowns")) && !Shown.Contains(TEXT("Test_Witch")));
    TestTrue(TEXT("적은 등장 구간 중 하나에서 열린다"), Shown.Contains(TEXT("Test_EarlyMiddle")) && !Shown.Contains(TEXT("Test_Late")));
    TestTrue(TEXT("시점만 다른 사건은 목록에 남긴다"), Shown.Contains(TEXT("Test_Before")) && Shown.Contains(TEXT("Test_After")));
    TestFalse(TEXT("퀘스트 전에는 전투 조건을 갖출 수 없다"), Shown.Contains(TEXT("Test_Medium")));
    for (const TCHAR* Id : {TEXT("Test_Owner"), TEXT("Test_Party"), TEXT("Test_Members"), TEXT("Test_Bond")}) TestFalse(FString(TEXT("조건이 없으면 닫힌다 ")) + Id, Shown.Contains(Id));

    State.PveDifficulty.SelectedTags = {RunPveDifficulty::GetMediumTag(), RunPveDifficulty::GetMediumTag()};
    Shown = Present(3);
    TestTrue(TEXT("방금 치른 퀘스트의 난이도로 연다"), Shown.Contains(TEXT("Test_Medium")) && !Shown.Contains(TEXT("Test_High")));
    Shown = Present(16);
    TestTrue(TEXT("후반 구간"), Shown.Contains(TEXT("Test_Late")) && !Shown.Contains(TEXT("Test_EarlyMiddle")));

    Party[0].TownGrowth.Effects.AddTag(Effect(TEXT("Class.Knight")));
    Party[0].TownGrowth.Effects.AddTag(Effect(TEXT("Class.Undead")));
    Party[0].Items.AddDefaulted_GetRef().Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Sword")));
    Shown = Present(2);
    TestTrue(TEXT("아이템 소유자와 파티 조건"), Shown.Contains(TEXT("Test_Owner")) && Shown.Contains(TEXT("Test_Party")));
    TestFalse(TEXT("한 명뿐이면 서로 다른 파티원 조건은 닫힌다"), Shown.Contains(TEXT("Test_Members")));
    Party[1].TownGrowth.Effects.AddTag(Effect(TEXT("Class.Undead")));
    for (FRunPartyMember& Member : Party)
    {
        Member.TownGrowth.Effects.AddTag(Effect(TEXT("Constraint.Love")));
        Member.TownGrowth.Bond = 1;
    }
    Shown = Present(2);
    TestTrue(TEXT("서로 다른 두 명과 이어진 두 명"), Shown.Contains(TEXT("Test_Members")) && Shown.Contains(TEXT("Test_Bond")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownEncounterRejectTest, "ProjectA.Run.TownEncounters.RejectRows", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownEncounterRejectTest::RunTest(const FString& Parameters)
{
    TArray<FTestEncounterRow> Rows;
    Rows.SetNum(11);
    Rows[0].Id = TEXT("Bad_NoKind");
    Rows[0].Kind = TEXT("");
    Rows[1].Id = TEXT("Bad_ParentKind");
    Rows[1].Kind = TEXT("Town.Encounter.Kind");
    Rows[2].Id = TEXT("Bad_TwoKinds");
    Rows[2].Kind = TEXT("Town.Encounter.Kind.Fixed|Town.Encounter.Kind.General");
    Rows[3].Id = TEXT("Bad_NoTown");
    Rows[3].Towns = TEXT("");
    Rows[4].Id = TEXT("Bad_Zone");
    Rows[4].Zones = TestMushroomTown;
    Rows[5].Id = TEXT("Bad_Timing");
    Rows[5].Timing = TEXT("Town.Visit.Early");
    Rows[6].Id = TEXT("Bad_Difficulty");
    Rows[6].Difficulty = TEXT("Encounter.Combat.PvE.Skipped");
    Rows[7].Id = TEXT("Bad_Owner");
    Rows[7].Target = TestMushroomTown;
    Rows[8].Id = TEXT("Bad_OneMember");
    Rows[8].Members = TEXT("Town.Effect.Class.Knight");
    Rows[9].Id = TEXT("Bad_ThreeTied");
    Rows[9].Bond = TEXT("Town.Effect.Constraint.Love;Town.Effect.Constraint.Love;Town.Effect.Constraint.Love");
    Rows[10].Id = TEXT("Good");
    // Every rejected encounter also leaves its option without an owner.
    // 거절한 사건마다 선택지도 속할 사건을 잃어 함께 거절됩니다.
    AddExpectedErrorPlain(TEXT("행을 확인하세요."), EAutomationExpectedErrorFlags::Contains, (Rows.Num() - 1) * 2);
    const RunTownEncounters::FScopedTestTables Tables(MakeTestEncounters(Rows), MakeTestOptions(Rows));
    for (int32 Index = 0; Index < Rows.Num() - 1; ++Index) TestNull(*(FString(TEXT("잘못된 행 거절 ")) + Rows[Index].Id), RunTownEncounters::Find(Rows[Index].Id));
    TestNotNull(TEXT("올바른 행은 그대로 읽는다"), RunTownEncounters::Find(TEXT("Good")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownEncounterTimingTest, "ProjectA.Run.TownEncounters.QuestTiming", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownEncounterTimingTest::RunTest(const FString& Parameters)
{
    TArray<FTestEncounterRow> Rows;
    Rows.SetNum(4);
    Rows[0].Id = TEXT("Test_Before");
    Rows[0].Timing = TestBeforeQuest;
    Rows[1].Id = TEXT("Test_After");
    Rows[1].Timing = TestAfterQuest;
    Rows[2].Id = TEXT("Test_Any");
    Rows[3].Id = TEXT("Test_Medium");
    Rows[3].Difficulty = TEXT("Encounter.Combat.PvE.Difficulty.Medium");
    const RunTownEncounters::FScopedTestTables Tables(MakeTestEncounters(Rows), MakeTestOptions(Rows));
    FTownEncounterFixture Fixture;
    if (!TestTrue(TEXT("버섯 마을 방문"), Fixture.Visit(TEXT("Mushroom"), 2))) return false;
    const auto Listed = [&Fixture]() { return TSet<FName>(FGameplayViewState::FromRun(Fixture.Run.Get(), FText()).TownEncounters); };
    const auto Closed = [&Fixture](FName Id)
    {
        const FGameplayViewState View = FGameplayViewState::FromRun(Fixture.Run.Get(), FText());
        const FRunShopBuyerView* Guest = View.ResourceViews.FindByPredicate([&Fixture](const FRunShopBuyerView& Entry) { return Entry.CharacterId == Fixture.Member().CharacterId; });
        const FRunTownEncounterView* Entry = Guest ? Guest->Encounters.FindByPredicate([Id](const FRunTownEncounterView& Found) { return Found.EncounterId == Id; }) : nullptr;
        return Entry && Entry->bClosedByTiming;
    };
    const auto Uses = [&Fixture](FName Id, int32 Index) { return RunTownEncounters::GetUses(Fixture.Run->GetTargetRunState().TownEncounter, *RunTownEncounters::Find(Id), Fixture.Member(Index).CharacterId, 0); };
    constexpr int32 Warrior = 2;

    TestTrue(TEXT("퀘스트 전 목록"), Listed().Contains(TEXT("Test_Before")) && Listed().Contains(TEXT("Test_After")) && Listed().Contains(TEXT("Test_Any")) && !Listed().Contains(TEXT("Test_Medium")));
    TestTrue(TEXT("복귀 후 사건만 시점으로 닫힌다"), !Closed(TEXT("Test_Before")) && Closed(TEXT("Test_After")) && !Closed(TEXT("Test_Any")));
    TestFalse(TEXT("서버는 이른 요청을 거절한다"), Fixture.Use(TEXT("Test_After_Option")));
    TestTrue(TEXT("전후 모두 열린 사건 이용"), Fixture.Use(TEXT("Test_Any_Option")));
    if (!TestTrue(TEXT("퀘스트 완료 후 복귀"), Fixture.WinNextCombat())) return false;
    TestTrue(TEXT("동료도 출발 전에 열린 사건만 이용한다"), Uses(TEXT("Test_Before"), Warrior) == 1 && Uses(TEXT("Test_After"), Warrior) == 0);

    TestTrue(TEXT("지나간 사건만 시점으로 닫힌다"), Closed(TEXT("Test_Before")) && !Closed(TEXT("Test_After")));
    TestTrue(TEXT("치른 난이도의 사건이 열린다"), Listed().Contains(TEXT("Test_Medium")));
    TestFalse(TEXT("서버는 늦은 요청을 거절한다"), Fixture.Use(TEXT("Test_Before_Option")));
    TestFalse(TEXT("복귀는 새 방문으로 세지 않는다"), Fixture.Use(TEXT("Test_Any_Option")));
    TestTrue(TEXT("복귀 후 사건 이용"), Fixture.Use(TEXT("Test_After_Option")));
    TestTrue(TEXT("난이도 조건 사건 이용"), Fixture.Use(TEXT("Test_Medium_Option")));
    if (!TestTrue(TEXT("저장 후 이어하기"), Fixture.Run->LoadStandaloneCheckpoint(Fixture.Error))) return false;
    TestTrue(TEXT("이어한 뒤에도 이용 기록과 시점이 같다"), Uses(TEXT("Test_After"), 0) == 1 && Closed(TEXT("Test_Before")) && !Closed(TEXT("Test_After")));
    if (!TestTrue(TEXT("PvP로 출발"), Fixture.Run->LeaveRunEncounter())) return false;
    TestEqual(TEXT("동료도 복귀 후 사건을 이용한다"), Uses(TEXT("Test_After"), Warrior), 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownCompanionContractsTest, "ProjectA.Run.TownEncounters.Companions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownCompanionContractsTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Fixture;
    if (!TestTrue(TEXT("오크 부족 방문"), Fixture.Visit(TEXT("OrcTribe"), 5))) return false;
    if (!TestTrue(TEXT("용병 고용비 준비"), Fixture.Edit([](URunSaveGame& Save) { Save.Party[0].Gold = 30; return true; }))) return false;
    const auto Command = Fixture.Command(TEXT("Hire_Drum"));
    const FRunAccountId Account = Fixture.Member().OwnerAccountId;
    FText Error;
    if (!TestTrue(TEXT("용병 고용"), Fixture.Run->UseTownEncounter(Account, Command, Error))) return false;
    TestTrue(TEXT("중복 요청은 다시 청구하지 않음"), Fixture.Run->UseTownEncounter(Account, Command, Error) && Fixture.Member().Gold == 22);
    TestFalse(TEXT("다른 용병으로 교체 불가"), Fixture.Use(TEXT("Hire_Hammer")));
    if (!TestTrue(TEXT("고용 후 재개"), Fixture.Run->LoadStandaloneCheckpoint(Error))) return false;
    auto Read = [&]() { return TStrongObjectPtr<URunSaveGame>(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Error))); };
    auto Save = Read();
    if (!Save || !TestTrue(TEXT("복원한 고용 계약"), RunCompanions::Validate(*Save))) return false;
    auto& Hire = Save->TargetRun.TownEncounter.Orc;
    const int32 Count = Save->Party[0].Items.Num();
    FCombatReport Report;
    TestFalse(TEXT("참가 기록 없이 소모하지 않음"), RunCompanions::Settle(*Save, &Report, Error));
    Report.Mercenary = Hire.Role;
    for (int32 Battle = 1; Battle <= 3; ++Battle)
    {
        if (!TestTrue(TEXT("용병 출전 정산"), RunCompanions::Settle(*Save, &Report, Error))) return false;
        TestTrue(TEXT("같은 전투를 다시 정산해도 한 번만 기록"), RunCompanions::Settle(*Save, &Report, Error) && Hire.Fights.Num() == Battle);
        Save->CompletedNodes.Add(TEXT("PvE"));
        TestTrue(TEXT("PvP에서는 용병 불참"), RunCompanions::Settle(*Save, nullptr, Error) && Hire.Fights.Num() == Battle);
        Save->CompletedNodes.Add(TEXT("PvP"));
        TestTrue(TEXT("출전 기록 검증"), RunCompanions::Validate(*Save));
    }
    TestTrue(TEXT("세 번 생존 후 전쟁 북 한 점"), Hire.Trophy.IsValid() && !Hire.Active()
        && Save->Party[0].Items.Num() == Count + 1 && Save->Party[0].Items.Last().ItemId == TEXT("Trophy_Orc_Drum")
        && Save->Party[0].Items.Last().ItemInstanceId == Hire.Trophy);
    Hire.Fights[0] += 1;
    TestFalse(TEXT("PvP 출전으로 바꾼 계약 거절"), RunCompanions::Validate(*Save));
    auto Fallen = Read();
    if (!Fallen) return false;
    Report.bMercenaryFell = true;
    Report.MercenaryKiller = TEXT("Wolf");
    const auto& Casualty = Fallen->TargetRun.TownEncounter.Orc;
    TestTrue(TEXT("전사 시 유품 대신 원수만 기록"), RunCompanions::Settle(*Fallen, &Report, Error)
        && Casualty.bFallen && Casualty.Nemesis == TEXT("Wolf") && !Casualty.Active() && !Casualty.Trophy.IsValid());

    auto CrateSave = Read();
    if (!CrateSave) return false;
    auto& Target = CrateSave->TargetRun;
    auto& Box = Target.TownEncounter.Crate;
    Box.OwnerId = CrateSave->Party[0].CharacterId;
    Box.Visit = Fixture.VisitNumber();
    Box.Contents = FGameplayTag::RequestGameplayTag(TEXT("Town.Crate.Mimic"));
    const int32 Index = CrateSave->CompletedNodes.Num();
    TestTrue(TEXT("상자 미개봉 상태에서는 시련 없음"), !RunCompanions::IsTrial(Target, Index) && RunCompanions::Validate(*CrateSave));
    Box.OpenedVisit = Box.Visit;
    Box.MimicIndex = Index;
    Box.bMimicPending = true;
    auto& Receipt = Target.TownEncounter.Records.AddDefaulted_GetRef();
    Receipt.Request.CharacterId = Box.OwnerId;
    Receipt.Request.RequestId = FGuid::NewGuid();
    Receipt.Request.EncounterId = TEXT("Caravan_Open");
    TArray<FRunMonsterDefinition> Roster;
    TestTrue(TEXT("해당 PvE에 미믹 단독 출현"), RunCompanions::BuildTrial(Target, Index, Roster)
        && Roster.Num() == 1 && Roster[0].MonsterId == TEXT("VaultBeast") && !RunCompanions::IsTrial(Target, Index + 2));
    TestTrue(TEXT("시련은 용병의 전투 횟수를 소모하지 않음"), RunCompanions::Settle(*CrateSave, nullptr, Error) && Target.TownEncounter.Orc.Fights.IsEmpty());
    if (!TestTrue(TEXT("미믹 승리 후 복귀"), RunCompanions::ResolveTrial(*CrateSave, true, Error))) return false;
    TestFalse(TEXT("복귀 재시도 시 보상 중복 없음"), RunCompanions::ResolveTrial(*CrateSave, true, Error));
    TestTrue(TEXT("미믹 승리 장비 한 점만 획득"), !RunCompanions::IsTrial(Target, Index) && Box.bMimicDefeated
        && CrateSave->Party[0].Items.Num() == Count + 1 && RunWorkshop::Rank(CrateSave->Party[0].Items.Last()) == 3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownRobotContractsTest, "ProjectA.Run.TownEncounters.Robots", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownRobotContractsTest::RunTest(const FString& Parameters)
{
    FTownEncounterFixture Fixture;
    if (!TestTrue(TEXT("네온 시티 방문"), Fixture.Visit(TEXT("Cyberpunk"), 5))) return false;
    if (!TestTrue(TEXT("구매 자금 준비"), Fixture.Edit([](URunSaveGame& Save) { Save.Party[0].Gold = 40; return true; }))) return false;
    const FName Look = Fixture.Run->GetTargetRunState().TownEncounter.Robot.ShopModel;
    TestTrue(TEXT("외형과 세 기종의 가격 저장"), !Look.IsNone() && Fixture.View(TEXT("Buy_Crunch")).RobotCosts == TArray<int32>({5, 8, 12}));
    FText Error;
    if (!TestTrue(TEXT("크런치 구매"), Fixture.Use(TEXT("Buy_Crunch")))) return false;
    TestTrue(TEXT("구매 가격과 재개한 기체 외형"), Fixture.Run->LoadStandaloneCheckpoint(Error)
        && Fixture.Member().Gold == 28 && Fixture.Run->GetTargetRunState().TownEncounter.Robot.Body.Model == Look);
    TStrongObjectPtr<URunSaveGame> Save(Cast<URunSaveGame>(FRunCheckpointStorage::Load(Fixture.Slot, Error)));
    if (!Save || !TestTrue(TEXT("기체 저장 검증"), RunRobots::Validate(*Save))) return false;
    auto& Robot = Save->TargetRun.TownEncounter.Robot;
    auto& Member = Save->Party[0];
    FPartySnapshot Mirror;
    Mirror.Robot = Robot.Body;
    auto& Copy = Mirror.Members.AddDefaulted_GetRef();
    Copy.FormationSlot = Member.SlotIndex;
    Copy.MirrorSourceSlot = Member.SlotIndex;
    TestTrue(TEXT("원본 기체와 복제 일치"), RunRobots::ValidateSnapshot(Mirror) && RunRobots::ValidateMirror(Robot, Mirror, Save->Party));
    ++Mirror.Robot.BonusHP;
    TestFalse(TEXT("성장 수치 변조 거부"), RunRobots::ValidateSnapshot(Mirror));
    Mirror.Robot = Robot.Body;
    Mirror.Robot.Model = TEXT("AlloyHunter");
    TestFalse(TEXT("다른 기종 외형 변조 거부"), RunRobots::ValidateMirror(Robot, Mirror, Save->Party));
    FCombatReport Report;
    Report.Robot = Robot.Body.Role;
    Report.bRobotBroken = true;
    TestTrue(TEXT("파손하면 다음 전투 불참"), RunRobots::Settle(*Save, &Report, false, Error) && Robot.bBroken && !Robot.Deployed());
    const auto Repair = FGameplayTag::RequestGameplayTag(TEXT("Town.Robot.Repair"));
    TestFalse(TEXT("다른 캐릭터의 수리 거부"), RunRobots::Allowed(Robot, Save->Party[1].CharacterId, Repair));
    FRunTownEncounterRecord Record;
    int32 Cost = 0;
    TestTrue(TEXT("절반 가격에 수리"), RunRobots::Apply(*Save, Member, Repair, Record, Cost, Error) && Cost == -6 && Robot.Deployed());
    Report.bRobotBroken = false;
    for (int32 Win = 0; Win < 5; ++Win)
    {
        if (!TestTrue(TEXT("파손 없이 승리"), RunRobots::Settle(*Save, &Report, true, Error))) return false;
        Save->CompletedNodes.Add(TEXT("승리"));
    }
    const int32 Next = RunTownServices::VisitNumber(Save->CompletedNodes.Num()) + 1;
    TestTrue(TEXT("PvE 3승 성장에 다음 방문까지 각성 보류"), Robot.Body.BonusHP == 15 && !Robot.Body.bAwake && Robot.Awakening == Next);
    RunRobots::Prepare(*Save, FGameplayTag(), Next);
    TestTrue(TEXT("다음 마을에서 각성"), Robot.Body.bAwake);
    Report.bRobotBroken = true;
    Report.bRobotSacrificed = true;
    const int32 Original = Member.Items.Num();
    if (!TestTrue(TEXT("희생 후 동력핵 정산"), RunRobots::Settle(*Save, &Report, true, Error))) return false;
    TestTrue(TEXT("다시 정산해도 핵은 1개이고 수리할 수 없음"), RunRobots::Settle(*Save, &Report, true, Error)
        && Robot.Cores.Num() == 1 && Member.Items.Num() == Original + 1 && !RunRobots::Allowed(Robot, Member.CharacterId, Repair));
    if (Robot.Cores.IsEmpty()) return false;
    auto BodyState = Robot;
    auto WithCore = Member;
    const auto Rebuild = FGameplayTag::RequestGameplayTag(TEXT("Town.Robot.Rebuild"));
    const auto Implant = FGameplayTag::RequestGameplayTag(TEXT("Town.Robot.Implant"));
    TestFalse(TEXT("다른 주인의 핵 이식 불가"), RunRobots::Allowed(Robot, Save->Party[1].CharacterId, Implant));
    TestTrue(TEXT("기체 재생 시 핵 소모 후 기억과 성장 초기화"), RunRobots::Apply(*Save, Member, Rebuild, Record, Cost, Error)
        && Cost == -12 && Robot.Cores.IsEmpty() && Member.Items.Num() == Original
        && Robot.Body.Model == Look && !Robot.Body.bAwake && Robot.Body.BonusHP == 0);
    Robot = MoveTemp(BodyState);
    Member = MoveTemp(WithCore);
    TestTrue(TEXT("심장 이식 후 핵 재사용 불가"), RunRobots::Apply(*Save, Member, Implant, Record, Cost, Error)
        && Cost == 0 && Robot.Heart(Member.CharacterId).IsValid() && Member.Items.Num() == Original
        && !RunRobots::Allowed(Robot, Member.CharacterId, Implant) && !RunRobots::Allowed(Robot, Member.CharacterId, Rebuild));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownEncounterFixedCountTest, "ProjectA.Run.TownEncounters.FixedCount", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownEncounterFixedCountTest::RunTest(const FString& Parameters)
{
    {
        TArray<FTestEncounterRow> Rows;
        Rows.SetNum(6);
        const TCHAR* Ids[] = {TEXT("Test_A"), TEXT("Test_B"), TEXT("Test_C"), TEXT("Test_D"), TEXT("Test_E"), TEXT("Test_F")};
        for (int32 Index = 0; Index < Rows.Num(); ++Index) Rows[Index].Id = Ids[Index];
        Rows[2].Towns = TEXT("Town.Theme.Mushroom|Town.Theme.Witch");
        for (int32 Index = 3; Index < Rows.Num(); ++Index) Rows[Index].Towns = TEXT("Town.Theme.Witch|Town.Theme.Snow");
        Rows[3].Kind = TEXT("Town.Encounter.Kind.General");
        Rows[4].Kind = TEXT("Town.Encounter.Kind.Linked");
        Rows[5].Kind = TEXT("Town.Encounter.Kind.Linked");
        const RunTownEncounters::FScopedTestTables Tables(MakeTestEncounters(Rows), MakeTestOptions(Rows));
        TArray<FRunTownDefinition> Towns;
        for (const TCHAR* Theme : {TEXT("Mushroom"), TEXT("Witch"), TEXT("Witch"), TEXT("Snow"), TEXT("Giant")}) Towns.AddDefaulted_GetRef().TownTag = FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("Town.Theme.")) + Theme)));
        const TArray<RunTownEncounters::FFixedShortage> Short = RunTownEncounters::FindFixedShortages(Towns);
        if (!TestEqual(TEXT("고정 3개인 마을은 빼고 같은 마을은 한 번만 센다"), Short.Num(), 3)) return false;
        TestTrue(TEXT("일반과 연계는 세지 않는다"), Short[0].TownTag == Towns[1].TownTag && Short[0].Count == 1 && Short[0].Missing == 2);
        TestTrue(TEXT("시설에서 진행하는 사건도 센다"), Short[1].TownTag == Towns[3].TownTag && Short[1].Count == 1 && Short[1].Missing == 2);
        TestTrue(TEXT("사건이 없는 마을"), Short[2].TownTag == Towns[4].TownTag && Short[2].Count == 0 && Short[2].Missing == 3);
    }

    FText Error;
    TArray<FRunTownDefinition> Active;
    if (!TestTrue(TEXT("활성 마을 목록"), RunTownLayout::LoadDefinitions(Active, Error))) return false;
    TArray<FString> Lines;
    for (const RunTownEncounters::FFixedShortage& Town : RunTownEncounters::FindFixedShortages(Active)) Lines.Add(FString::Printf(TEXT("%s %d개(%d개 부족)"), *Town.TownName.ToString(), Town.Count, Town.Missing));
    // Towns are still being filled, so a shortage is reported without failing the run.
    // 아직 사건을 채우는 중이므로 부족한 마을은 실패가 아닌 경고로 알립니다.
    if (!Lines.IsEmpty()) AddWarning(FString::Printf(TEXT("고정 사건이 부족한 활성 마을 %d곳: %s"), Lines.Num(), *FString::Join(Lines, TEXT(", "))));
    return true;
}

#endif
