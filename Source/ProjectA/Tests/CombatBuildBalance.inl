#include "DataAsset/CharacterAppearanceCatalog.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Types/ProjectACsv.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "Unit/CharacterEquipmentComponent.h"

#include "Tests/CombatBuildShopping.inl"

namespace CombatBuildBalance
{
    struct FSeries
    {
        TArray<FBuild> Builds;
        FSnapshotItemCatalog Catalog;
        TStrongObjectPtr<UPartyDefinitionDataAsset> Party;
        FPartySnapshotMember Base;
        FRunMonsterDefinition Monster;
        FMarket Market;
        TArray<FPartySnapshotMember> Classes;
        TArray<FRunMonsterDefinition> Enemies;
        TArray<FTrial> Trials;
        FString Output;
        int32 Seed = 31001;
        int32 First = 1;
        int32 Last = 0;

        bool LoadRoutes(FAutomationTestBase& Test, const TMap<FString, const FRunItemDefinition*>& ByName)
        {
            for (int32 Index = First; Index <= Last; ++Index)
            {
                FTrial& Trial = Trials.AddDefaulted_GetRef();
                Trial.Start = Trial.Goal = Index;
            }
            FString Csv;
            const FString Path = FPaths::ProjectDir() / TEXT("Docs/Builds/BUILD_ROUTE_ASSETS.csv");
            if (!Test.TestTrue(Path, FFileHelper::LoadFileToString(Csv, *Path))) return false;
            const FCsvParser Parser(MoveTemp(Csv));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] =
            {
                TEXT("운용 축"), TEXT("시작 장비 1"), TEXT("시작 장비 2"), TEXT("초반 운용"), TEXT("대체 장비"), TEXT("교체 효과"), TEXT("첫 빌드"),
                TEXT("선택 조건"), TEXT("둘째 빌드"), TEXT("전환 조건"), TEXT("두 번째 장비만(%)"), TEXT("대체 허용(%)")
            };
            if (!Test.TestTrue(TEXT("전환 경로와 열 구성"), ProjectACsv::HasExactHeader(Rows, Headers) && Rows.Num() == 21)) return false;
            TSet<FString> Routes;
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                if (!Test.TestEqual(TEXT("전환 경로 열 수"), Row.Num(), static_cast<int32>(UE_ARRAY_COUNT(Headers)))) return false;
                const auto Number = [&](int32 Column) { return 1 + Builds.IndexOfByPredicate([&](const FBuild& Build) { return Build.Name == Row[Column]; }); };
                FTrial Trial;
                Trial.Route = Row[0];
                Trial.Start = Number(6);
                const int32 Goal = Number(8);
                if (!Test.TestTrue(Trial.Route, Trial.Start > 0 && Goal > 0
                    && Trial.Start != Goal && !Routes.Contains(Trial.Route))) return false;
                Routes.Add(Trial.Route);
                for (int32 Column : {1, 2, 4})
                {
                    const auto* Item = ByName.FindRef(FString(Row[Column]));
                    if (!Test.TestNotNull(Trial.Route + TEXT(" / ") + Row[Column], Item)) return false;
                    if (Column == 4) Trial.Substitute = Item->ItemId;
                    else Trial.Opening.Add(Item->ItemId);
                }
                if (Market.Budget == 0 || Trial.Start < First
                    || Trial.Start > Last) continue;
                Trial.Goal = Trial.Start;
                Trials.Add(Trial);
                Trial.Goal = Goal;
                Trials.Add(Trial);
            }
            return true;
        }

        bool Shop(const FTrial& Trial, FPartySnapshotMember& Member, FReceipt& Receipt, FText& Error)
        {
            const FBuild& Goal = Builds[Trial.Goal - 1];
            Member.EquipmentIds = Goal.Items;
            if (!Market.Budget) return true;
            const auto* Items = Catalog.Get(Error);
            if (!Items) return false;
            TArray<FName> Owned = Base.EquipmentIds;
            TArray<FName> Early = Trial.Opening;
            Early.Append(FMarket::Missing(Builds[Trial.Start - 1].Items, Early));
            Market.Buy(0, Early, Trial.Substitute, Trial.Opening.IsEmpty() ? NAME_None : Trial.Opening.Last(), Owned, Receipt);
            Receipt.EarlySpend = Receipt.Purchases + Receipt.Fees;
            if (!Trial.Opening.IsEmpty())
            {
                Receipt.Opening = TEXT("미획득");
                if (FMarket::Missing(Trial.Opening, Owned).IsEmpty()) Receipt.Opening = TEXT("확보");
                else if (Owned.Contains(Trial.Opening[0]) && Owned.Contains(Trial.Substitute)) Receipt.Opening = TEXT("대체");
            }
            Market.Buy(1, Goal.Items, NAME_None, NAME_None, Owned, Receipt);
            if (Receipt.EarlySpend > Market.Budget / 2 || Receipt.Fees + Receipt.Purchases > Market.Budget)
            {
                Error = FText::FromString(TEXT("장비 구매와 리롤 합계가 허용 예산을 초과했습니다."));
                return false;
            }
            // Prefer owned target pieces, then fill compatible slots with prior purchases and starting equipment.
            // 보유한 목표 장비부터 착용하고 남은 슬롯은 이전 구매분과 직업 시작 장비로 채웁니다.
            Market.Equip(Member, *Items, Goal.Items, MoveTemp(Owned));
            Receipt.Worn = Market.Names(Member.EquipmentIds);
            Receipt.Matched = Goal.Items.Num() - FMarket::Missing(Goal.Items, Member.EquipmentIds).Num();
            TArray<FName> Core(Goal.Items.GetData(), Goal.WeaponCount);
            Receipt.Missing = Market.Names(FMarket::Missing(Core, Member.EquipmentIds));
            return true;
        }
        bool Load(FAutomationTestBase& Test)
        {
            FText Error;
            const TArray<FRunItemDefinition>* Items = Catalog.Get(Error);
            if (!Test.TestNotNull(Error.ToString(), Items)) return false;
            TMap<FString, const FRunItemDefinition*> ByName;
            for (const FRunItemDefinition& Item : *Items)
            {
                const FString Name = Item.DisplayName.ToString();
                if (!Test.TestFalse(Name + TEXT(" 장비 이름 중복"), ByName.Contains(Name))) return false;
                ByName.Add(Name, &Item);
                Market.Catalog.Add(Item.ItemId, &Item);
            }
            FPartySnapshotMember Mage;
            Mage.ClassId = TEXT("Mage");
            const TArray<FName> BowGoal = {"Weapon_Bow_White", "Quiver_White"};
            Market.Equip(Mage, *Items, BowGoal, {"Weapon_Staff_White", "Quiver_White"});
            if (!Test.TestTrue(TEXT("화살통만 사면 지팡이를 유지"), Mage.EquipmentIds == TArray<FName>{"Weapon_Staff_White"})) return false;
            Market.Equip(Mage, *Items, BowGoal, {"Weapon_Staff_White", "Quiver_White", "Weapon_Bow_White"});
            if (!Test.TestTrue(TEXT("활을 사면 보관한 화살통을 함께 장착"), Mage.EquipmentIds == BowGoal)) return false;
            FString Csv;
            const FString Path = FPaths::ProjectDir() / TEXT("Docs/Builds/STATUS_BUILD_ASSETS.csv");
            if (!Test.TestTrue(Path, FFileHelper::LoadFileToString(Csv, *Path))) return false;
            const FCsvParser Parser(MoveTemp(Csv));
            const FCsvParser::FRows& Rows = Parser.GetRows();
            const TCHAR* Headers[] =
            {
                TEXT("상태"), TEXT("빌드"), TEXT("무기"), TEXT("보조 장비"), TEXT("투구"), TEXT("갑옷"), TEXT("장갑"), TEXT("신발"), TEXT("액세서리"), TEXT("운용"), TEXT("약점과 대안")
            };
            if (!Test.TestTrue(TEXT("빌드표 열 구성"), ProjectACsv::HasExactHeader(Rows, Headers) && Rows.Num() > 1)) return false;
            TSet<FString> Names;
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                if (!Test.TestEqual(TEXT("빌드표 열 수"), Row.Num(), static_cast<int32>(UE_ARRAY_COUNT(Headers)))) return false;
                FBuild& Build = Builds.AddDefaulted_GetRef();
                Build.Axis = Row[0];
                Build.Name = Row[1];
                if (!Test.TestTrue(Build.Name + TEXT(" 고유한 빌드명"), !Build.Name.IsEmpty() && !Names.Contains(Build.Name))) return false;
                Names.Add(Build.Name);
                for (int32 Column = 2; Column <= 8; ++Column)
                {
                    const FString Name(Row[Column]);
                    if (Column == 3 && Name == TEXT("양손 점유")) continue;
                    const FRunItemDefinition* Item = ByName.FindRef(Name);
                    if (!Test.TestNotNull(Build.Name + TEXT(" / ") + Name, Item)) return false;
                    if (Column == 2 && !Test.TestEqual(Build.Name + TEXT(" 양손 장비"), Item->Tags.HasTagExact(RunItemCatalog::GetTwoHandedTag()), FString(Row[3]) == TEXT("양손 점유"))) return false;
                    if (Column == 3) ++Build.WeaponCount;
                    Build.Items.Add(Item->ItemId);
                    Build.Cost += Item->Price;
                }
            }
            Last = Builds.Num();
            const TCHAR* Args = FCommandLine::Get();
            FString ClassName = TEXT("Archer");
            FString MonsterName = TEXT("Wolf");
            FParse::Value(Args, TEXT("ProjectABuildClass="), ClassName);
            FParse::Value(Args, TEXT("ProjectABuildMonster="), MonsterName);
            FParse::Value(Args, TEXT("ProjectABuildFirst="), First);
            FParse::Value(Args, TEXT("ProjectABuildLast="), Last);
            FParse::Value(Args, TEXT("ProjectABuildSeed="), Seed);
            if (First < 1
                || Last < First
                || Last > Builds.Num()) return Test.TestTrue(TEXT("빌드 범위는 1부터 마지막 빌드 번호까지입니다."), false);
            FParse::Value(Args, TEXT("ProjectABuildBudget="), Market.Budget);
            if (!Test.TestTrue(TEXT("예산은 0~10000G"), FMath::IsWithinInclusive(Market.Budget, 0, 10000)) || !LoadRoutes(Test, ByName)) return false;
            Party.Reset(LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty")));
            if (!Test.TestTrue(TEXT("기본 파티"), Party.IsValid())) return false;
            TArray<FString> NamesToRun;
            ClassName.ParseIntoArray(NamesToRun, TEXT("+"));
            for (const FString& Name : NamesToRun)
            {
                FPartySnapshotMember& Member = Classes.AddDefaulted_GetRef();
                Member.ClassId = FName(*Name);
                FProfessionDefinition Profession;
                TArray<TObjectPtr<USkillDefinitionDataAsset>> Starting;
                if (!Party->ResolveProfession(Member.ClassId, Profession, Error)
                    || !Party->ResolveStartingSkills(Member.ClassId, Starting, Error)) return Test.TestTrue(Name + TEXT(" 직업과 기본기 ") + Error.ToString(), false);
                Member.Stats.CurrentHP = Member.Stats.MaxHP = Profession.MaxHP;
                Member.Stats.Strength = Profession.Strength;
                Member.Stats.Speed = Profession.Speed;
                Member.Stats.Intelligence = Profession.Intelligence;
                if (Profession.AppearanceCatalog) Member.Appearance.BodyId = Profession.AppearanceCatalog->DefaultBodyId;
                TArray<FSoftObjectPath> Innate;
                for (USkillDefinitionDataAsset* Skill : Starting) Innate.Add(FSoftObjectPath(Skill));
                for (const FBuild& Build : Builds)
                {
                    Member.EquipmentIds = Build.Items;
                    FRunPartyMember Wearer;
                    SnapshotLoadout::BuildMember(Member, Innate, *Items, Wearer);
                    if (!Test.TestEqual(Build.Name + TEXT(" 장착 수"), Wearer.Equipment.Slots.Num(), Build.Items.Num())) return false;
                }
                Member.EquipmentIds.Reset();
                if (Market.Budget > 0)
                {
                    FRunPartyMember Starter;
                    SnapshotLoadout::BuildMember(Member, Innate, *Items, Starter);
                    RunEquipmentRules::InitializeStartingEquipment(Starter, *Items);
                    for (const auto& Slot : Starter.Equipment.Slots) Member.EquipmentIds.Add(Starter.Items[Slot.ItemIndex].ItemId);
                    if (!Test.TestFalse(Name + TEXT(" 직업 시작 장비 누락"), Member.EquipmentIds.IsEmpty())) return false;
                }
            }
            if (Classes.IsEmpty()) return false;
            if (!FParse::Param(Args, TEXT("ProjectABuildBalance"))) return true;
            if (Market.Budget > 0 && !Market.Prepare(Seed, *Items, Party.Get(), Error)) return Test.TestTrue(TEXT("상점 진열 ") + Error.ToString(), false);
            TArray<FRunMonsterDefinition> Monsters;
            if (!Test.TestTrue(TEXT("몬스터 목록"), RunLevelDesign::LoadMonsterCatalog(Monsters))) return false;
            MonsterName.ParseIntoArray(NamesToRun, TEXT("+"));
            for (const FString& Name : NamesToRun)
            {
                const FName Id(*Name);
                const auto* Selected = Monsters.FindByPredicate([Id](const FRunMonsterDefinition& Entry) { return Entry.MonsterId == Id && Entry.Weight > 0.f; });
                if (!Test.TestNotNull(Name + TEXT(" 출전 몬스터"), Selected)) return false;
                Enemies.Add(*Selected);
            }
            if (Enemies.IsEmpty()) return false;
            const FString Directory = FPaths::ProjectSavedDir() / TEXT("BalanceProbes");
            if (!Test.TestTrue(Directory, IFileManager::Get().MakeDirectory(*Directory, true))) return false;
            Output = Directory / (TEXT("Builds_") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".csv"));
            const FString Header = TEXT("번호,상태,빌드,기본가격합계,시드,직업,몬스터,편성,적수,결과,첫처치초,전멸초,종료초,남은HP,최대HP,남은적HP,상태피해,탈진피해,")
                TEXT("예산,구매비,리롤수,리롤비,중반지출,경로,전략,시작장비,핵심미획득,목표착용,목표수,착용장비,중반마을,후반마을,화상소모,중독소모,출혈소모,감전소모,냉각소모,파쇄표식소모\n");
            UE_LOG(LogTemp, Display, TEXT("BuildBalance %d-%d %s"), First, Last, *FPaths::ConvertRelativePathToFull(Output));
            return Test.TestTrue(Output, FFileHelper::SaveStringToFile(Header, *Output, FFileHelper::EEncodingOptions::ForceUTF8));
        }
    };

    FString Quote(const FString& Value)
    {
        return TEXT("\"") + Value.Replace(TEXT("\""), TEXT("\"\"")) + TEXT("\"");
    }

    FString Seconds(double Value)
    {
        return Value < 0.0 ? FString() : FString::Printf(TEXT("%.2f"), Value);
    }

    bool Measure(const FSeries& Series, const FTrial& Trial, const FReceipt& Receipt, int32 Formation, const FProfessionDefinition& Profession,
        const FSnapshotResolvedBuild& Build, FString& OutRows, FText& Error)
    {
        const int32 Number = Trial.Goal;
        const FBuild& Definition = Series.Builds[Number - 1];
        const int32 Count = Formation == 0 ? 1 : Formation == 3 ? 3 : 2;
        CombatRoundTests::FFixture Fixture;
        Fixture.UseAutoBattle();
        Fixture.HumanClass = Profession.CombatClass.Get();
        Fixture.EnemyClass = Series.Monster.UnitClass.TryLoadClass<AUnitBase>();
        Fixture.EnemyStats = &Series.Monster;
        Fixture.bStartEnemyWithoutMP = true;
        Fixture.ConfigureFirstHuman = [&](AUnitBase* Unit)
        {
            const FPartySnapshotStats& Stats = Build.Stats;
            return Unit->CharacterAppearance
                && Unit->CharacterAppearance->SetAppearance(Profession.AppearanceCatalog, Series.Base.Appearance)
                && Unit->ConfigureProfession(Stats.MaxHP, Stats.MaxMP, Build.Skills, Stats.Speed, Stats.Strength, Stats.Intelligence)
                && Unit->CharacterEquipment
                && Unit->CharacterEquipment->SetEquipment(Build.bHasLoadout, Build.Visuals)
                && Unit->SetCurrentMP(0);
        };
        if (!Fixture.EnemyClass
            || !Fixture.Initialize(1, Series.Monster.Speed, nullptr, FIntPoint(1, 3), Count, nullptr, Build.Stats.Speed, false, true, nullptr, {FIntPoint(1, 0)})
            || !Fixture.Round->IsAutoBattle())
        {
            Error = FText::FromString(TEXT("전투를 시작하지 못했습니다. ") + Fixture.Error.ToString());
            return false;
        }
        // Draw the same lateral offset for every loadout and compare the same two enemies at two separations.
        // 모든 빌드에 같은 좌우 편차를 적용하고 동일한 적 두 마리의 간격만 바꿔 비교합니다.
        FRandomStream Layout(Series.Seed);
        AUnitBase* Hero = Fixture.Humans[0];
        Hero->SetActorLocation(FVector(300.f + Layout.FRandRange(-50.f, 50.f), 0.f, 100.f));
        const float Offset = Formation == 1 ? 75.f : 275.f;
        for (int32 Index = 0; Index < Count; ++Index)
        {
            if (Count == 3) Fixture.Enemies[Index]->SetActorLocation(FVector(100.f + Index * 200.f, Index == 1 ? 400.f : 600.f, 100.f));
            else
            {
                const float X = Count == 1 ? 300.f : 300.f + (Index ? Offset : -Offset);
                Fixture.Enemies[Index]->SetActorLocation(FVector(X, 600.f, 100.f));
            }
        }
        Fixture.World->InitializeActorsForPlay(FURL(), false);
        const FCombatReport& Report = Fixture.Round->GetCombatReport();
        const auto& Actors = Fixture.Combat->GetRegisteredUnits();
        for (AUnitBase* Unit : Actors)
        {
            if (!Unit->GetMesh()->GetAnimInstance())
            {
                Error = FText::FromString(TEXT("전투 애니메이션이 없습니다."));
                return false;
            }
            Unit->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        }
        double FirstKill = -1.0;
        double LastKill = -1.0;
        // Advance attack poses and the authoritative combat clock together, including when rendering is disabled.
        // 렌더링을 끈 경우에도 공격 자세와 서버 전투 시계를 함께 진행합니다.
        for (int32 Frame = 0; Frame < 9000 && Fixture.Round->IsRoundSessionActive(); ++Frame)
        {
            constexpr float Step = 1.f / 60.f;
            for (AUnitBase* Unit : Actors)
            {
                if (!Unit->IsUnitAlive()) continue;
                Unit->GetMesh()->TickAnimation(Step, false);
                Unit->GetMesh()->RefreshBoneTransforms();
            }
            Fixture.Round->Tick(Step);
            int32 Alive = 0;
            for (const AUnitBase* Enemy : Fixture.Enemies) if (Enemy->IsUnitAlive()) ++Alive;
            if (Alive < Count && FirstKill < 0.0) FirstKill = Report.Duration;
            if (Alive == 0 && LastKill < 0.0) LastKill = Report.Duration;
        }
        const ECombatResult Result = Fixture.Combat->GetCombatResult();
        if (Result == ECombatResult::None || Fixture.Round->GetView().Phase != ECombatRoundPhase::Finished)
        {
            Error = FText::FromString(TEXT("150초 안에 전투 결과가 확정되지 않았습니다. ") + Fixture.Round->GetView().Message.ToString());
            return false;
        }
        float Remaining = 0.f;
        for (AUnitBase* Enemy : Fixture.Enemies) if (Enemy->IsUnitAlive()) Remaining += Enemy->GetAttributeSet()->GetHP();
        float StatusDamage = 0.f;
        float Exhaustion = 0.f;
        for (const FCombatReportLine& Line : Report.Lines)
        {
            if (Line.Kind != ECombatReportKind::Damage) continue;
            if (Line.Source == 0
                && Line.Target != 0
                && Line.Origin == ECombatReportOrigin::Status) StatusDamage += Line.Amount;
            if (Line.Target == 0 && Line.Origin == ECombatReportOrigin::Environment) Exhaustion += Line.Amount;
        }
        const TCHAR* Formations[] = {TEXT("단독"), TEXT("밀집"), TEXT("분산"), TEXT("삼각")};
        const FMarket& Market = Series.Market;
        const bool bShop = Market.Budget > 0;
        const auto Spent = [&](FGameplayTag Status)
        {
            int32 Amount = 0;
            for (const FCombatRoundUnitView& Entry : Fixture.Round->GetView().Units) if (Entry.bEnemy) Amount += Entry.ConsumedStatuses.FindRef(Status);
            return LexToString(Amount);
        };
        const TCHAR* Strategy = bShop ? TEXT("직행") : TEXT("완성");
        if (!Trial.Route.IsEmpty()) Strategy = Trial.Start == Trial.Goal ? TEXT("유지") : TEXT("전환");
        const TArray<FString> Cells =
        {
            LexToString(Number), Quote(Definition.Axis), Quote(Definition.Name), LexToString(Definition.Cost), LexToString(Series.Seed), Series.Base.ClassId.ToString(),
            Series.Monster.MonsterId.ToString(), Formations[Formation], LexToString(Count), Result == ECombatResult::Victory ? TEXT("승리") : TEXT("패배"),
            Seconds(FirstKill), Seconds(LastKill), Seconds(Report.Duration), LexToString(Hero->IsUnitAlive() ? Hero->GetAttributeSet()->GetHP() : 0.f),
            LexToString(Hero->GetAttributeSet()->GetMaxHP()), LexToString(Remaining), LexToString(StatusDamage), LexToString(Exhaustion),
            LexToString(Market.Budget), LexToString(Receipt.Purchases), LexToString(Receipt.Rerolls), LexToString(Receipt.Fees), LexToString(Receipt.EarlySpend),
            Quote(Trial.Route), Strategy, Quote(Receipt.Opening), Quote(Receipt.Missing), LexToString(bShop ? Receipt.Matched : Definition.Items.Num()), LexToString(Definition.Items.Num()),
            Quote(Receipt.Worn), bShop ? Market.Visits[0].Town.ToString() : FString(), bShop ? Market.Visits[1].Town.ToString() : FString(),
            Spent(ProjectACombatTags::Status_Burning), Spent(ProjectACombatTags::Status_Poisoned), Spent(ProjectACombatTags::Status_Bleeding),
            Spent(ProjectACombatTags::Status_Shocked), Spent(ProjectACombatTags::Status_Chilled), Spent(ProjectACombatTags::Mark_Shatter)
        };
        OutRows += FString::Join(Cells, TEXT(",")) + TEXT("\n");
        return true;
    }

    // Run one build per automation update so the editor can process messages between groups.
    // 빌드별 전투 묶음 사이에 에디터가 메시지를 처리하도록 자동화 갱신마다 한 빌드만 실행합니다.
    class FBatch final : public IAutomationLatentCommand
    {
    public:
        FBatch(FAutomationTestBase* InTest, TSharedRef<FSeries> InSeries) : Test(InTest), Series(InSeries)
        {
        }

        virtual bool Update() override
        {
            Series->Base = Series->Classes[ClassIndex];
            Series->Monster = Series->Enemies[EnemyIndex];
            const FTrial& Trial = Series->Trials[TrialIndex];
            const FBuild& Definition = Series->Builds[Trial.Goal - 1];
            const FString Label = FString::Printf(TEXT("BuildBalance %s %s %d/%d %s %s"), *Series->Base.ClassId.ToString(), *Series->Monster.MonsterId.ToString(),
                TrialIndex + 1, Series->Trials.Num(), *Trial.Route, *Definition.Name);
            UE_LOG(LogTemp, Display, TEXT("%s"), *Label);
            FText Error;
            FProfessionDefinition Profession;
            TArray<TObjectPtr<USkillDefinitionDataAsset>> Starting;
            FSnapshotResolvedBuild Build;
            FPartySnapshotMember Member = Series->Base;
            FReceipt Receipt;
            if (!Series->Shop(Trial, Member, Receipt, Error)
                || !Series->Party->ResolveProfession(Member.ClassId, Profession, Error)
                || !Series->Party->ResolveStartingSkills(Member.ClassId, Starting, Error)
                || !SnapshotLoadout::Resolve(Member, Starting, Build, Error, &Series->Catalog))
            {
                Test->AddError(Label + TEXT(" ") + Error.ToString());
                return true;
            }
            TGuardValue<float> Intro(GetMutableDefault<UProjectAAutoBattleSettings>()->IntroSeconds, 0.f);
            FString Rows;
            for (int32 Formation = 0; Formation < 4; ++Formation)
            {
                if (!Measure(*Series, Trial, Receipt, Formation, Profession, Build, Rows, Error))
                {
                    Test->AddError(Label + FString::Printf(TEXT(" 편성 %d "), Formation) + Error.ToString());
                    return true;
                }
            }
            if (!FFileHelper::SaveStringToFile(Rows, *Series->Output, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append))
            {
                Test->AddError(Series->Output + TEXT(" 기록 실패"));
                return true;
            }
            if (++TrialIndex < Series->Trials.Num()) return false;
            TrialIndex = 0;
            if (++EnemyIndex < Series->Enemies.Num()) return false;
            EnemyIndex = 0;
            return ++ClassIndex >= Series->Classes.Num();
        }

    private:
        FAutomationTestBase* Test;
        TSharedRef<FSeries> Series;
        int32 TrialIndex = 0;
        int32 EnemyIndex = 0;
        int32 ClassIndex = 0;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatBuildBalanceTest, "ProjectA.Balance.Builds", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatBuildBalanceTest::RunTest(const FString& Parameters)
{
    TSharedRef<CombatBuildBalance::FSeries> Series = MakeShared<CombatBuildBalance::FSeries>();
    if (!Series->Load(*this)) return false;
    if (!Series->Output.IsEmpty())
    {
        ADD_LATENT_AUTOMATION_COMMAND(CombatBuildBalance::FBatch(this, Series));
    }
    return true;
}
