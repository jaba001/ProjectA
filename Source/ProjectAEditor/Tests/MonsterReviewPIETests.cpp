#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Game/GameModes/MonsterReviewGameMode.h"
#include "HAL/PlatformTime.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "TodoReviewWindowPlacement.h"
#include "UObject/StrongObjectPtr.h"
#include "Unit/EnemyUnit.h"
#include "UnrealClient.h"

namespace MonsterReviewPIE
{
    constexpr double ShotSeconds = 1.2;
    enum class EReviewPass
    {
        Level,
        Effects,
        ReviewSkills,
        Motions
    };

    // Watch every placed monster play each of its skills once, then exercise the review keys.
    // 배치한 모든 몬스터가 각 스킬을 한 번씩 재생하는지 확인한 뒤 검수 키를 눌러 봅니다.
    // The effect pass instead selects each monster that owns a projectile or effect skill and checks that it reaches the target.
    // 이펙트 검사에서는 투사체나 이펙트 스킬이 있는 몬스터를 하나씩 골라 표적에 닿는지 확인합니다.
    // The review skill pass does the same for skills that only this level shows, once per shared asset.
    // 검수 스킬 검사에서는 이 레벨에서만 보여 주는 스킬을 공유 에셋마다 한 번씩 같은 방식으로 확인합니다.
    class FReview final : public IAutomationLatentCommand
    {
    public:
        FReview(FAutomationTestBase* InTest, EReviewPass InPass) : Test(InTest), Pass(InPass) {}

        virtual bool Update() override
        {
            if (!Settings.IsValid()) return Start();
            const double Elapsed = FPlatformTime::Seconds() - Started;
            if (bEnding) return !GEditor->IsPlaySessionInProgress() || Elapsed > 30.0;
            const bool bEffects = Pass == EReviewPass::Effects || Pass == EReviewPass::ReviewSkills;
            if (Elapsed > (bEffects ? 420.0 : 240.0))
            {
                Test->AddError(TEXT("몬스터 검수 레벨 시간 초과"));
                return End();
            }
            UWorld* World = GEditor->PlayWorld;
            if (!World || !World->HasBegunPlay()) return false;
            AMonsterReviewGameMode* Mode = World->GetAuthGameMode<AMonsterReviewGameMode>();
            AMonsterReviewController* Controller = Cast<AMonsterReviewController>(World->GetFirstPlayerController());
            if (!Test->TestNotNull(TEXT("검수 게임 모드"), Mode) || !Test->TestNotNull(TEXT("검수 컨트롤러"), Controller)) return End();
            const TArray<FMonsterReviewEntry>& Entries = Mode->GetEntries();
            if (Entries.IsEmpty() || Elapsed < NextStepAt) return false;
            if (bEffects) return UpdateEffects(World, Mode, Controller, Elapsed);
            if (Pass == EReviewPass::Motions) return UpdateMotions(Entries, Controller, Elapsed);
            if (Step == 0)
            {
                if (!TodoReviewWindowPlacement::Ensure(Test, World)) return End();
                for (const FString& Notice : Mode->GetNotices()) Test->AddError(Notice);
                for (const FMonsterReviewEntry& Entry : Entries)
                {
                    if (Entry.Issue.IsEmpty() && Entry.CastCount <= Entry.Skills.Num()) return false;
                }
                int32 Played = 0;
                for (const FMonsterReviewEntry& Entry : Entries)
                {
                    if (Entry.Issue.IsEmpty())
                    {
                        ++Played;
                        continue;
                    }
                    // The review label already reports development units that never enter battle.
                    // 전투에 나오지 않는 개발용 유닛의 문제는 화면에만 표시하고 실패로 보지 않습니다.
                    const FString Message = Entry.MonsterId.ToString() + TEXT(" ") + Entry.Issue;
                    if (Entry.bDevelopment) Test->AddInfo(Message);
                    else Test->AddError(Message);
                }
                Test->AddInfo(FString::Printf(TEXT("몬스터 %d종 중 %d종의 모든 공격 재생 확인"), Entries.Num(), Played));
                Shoot(TEXT("Overview"), Elapsed);
                return false;
            }
            if (Step == 1 && !bPlaced)
            {
                Press(Controller, EKeys::N);
                Press(Controller, EKeys::Two);
                Press(Controller, EKeys::Hyphen);
                Test->TestEqual(TEXT("N으로 첫 몬스터 선택"), Controller->GetFocusedIndex(), 0);
                Test->TestEqual(TEXT("2로 마법만 재생"), Mode->GetSkillFilter(), 1);
                CheckNumberKeys(Entries, Mode, Controller);
                Controller->FocusEntry(0);
                Test->TestEqual(TEXT("-로 느리게 재생"), Controller->GetPlaybackSpeed(), 0.5f);
                Press(Controller, EKeys::Zero);
                Press(Controller, EKeys::Equals);
                Press(Controller, EKeys::PageDown);
                Test->TestEqual(TEXT("PageDown으로 10마리 이동"), Controller->GetFocusedIndex(), 10);
                Press(Controller, EKeys::PageUp);
                Press(Controller, EKeys::B);
                Test->TestEqual(TEXT("B로 처음에서 마지막으로 순환"), Controller->GetFocusedIndex(), Entries.Num() - 1);
                Test->TestTrue(TEXT("선택하면 고정 카메라"), Controller->IsCameraFixed() && Controller->IsMoveInputIgnored() && Controller->IsLookInputIgnored());
                Test->TestTrue(TEXT("선택하면 다른 몬스터 숨김"), Entries[0].Unit->IsHidden() && !Entries.Last().Unit->IsHidden());
                const FVector Wide = Controller->GetPawn()->GetActorLocation();
                Press(Controller, EKeys::MouseScrollUp);
                Test->TestTrue(TEXT("고정 카메라에서 휠로 확대"), FVector::Dist(Controller->GetPawn()->GetActorLocation(), Entries.Last().Center) < FVector::Dist(Wide, Entries.Last().Center));
                Press(Controller, EKeys::G);
                Test->TestFalse(TEXT("G로 자유 카메라"), Controller->IsCameraFixed() || Controller->IsMoveInputIgnored() || Controller->IsLookInputIgnored());
                Press(Controller, EKeys::N);
                Test->TestFalse(TEXT("자유 카메라에서 넘겨도 자유 유지"), Controller->IsCameraFixed());
                Controller->GetPawn()->SetActorLocation(FVector::ZeroVector);
                Press(Controller, EKeys::F);
                Test->TestTrue(TEXT("F로 고정 카메라 복귀"), Controller->IsCameraFixed() && !Controller->GetPawn()->GetActorLocation().IsNearlyZero());
                Press(Controller, EKeys::T);
                Test->TestFalse(TEXT("T로 다른 몬스터 표시"), Entries.Last().Unit->IsHidden());
                Press(Controller, EKeys::T);
            }
            constexpr int32 Samples = 12;
            // These skeletons have stray or tightly clustered bones that are easy to measure wrongly.
            // 멀리 떨어지거나 한곳에 몰린 본 때문에 크기를 잘못 재기 쉬운 몬스터도 함께 찍습니다.
            static const FName Tricky[] = {TEXT("ChainWarden"), TEXT("AbyssStalker"), TEXT("Eagle")};
            if (Step > Samples + static_cast<int32>(UE_ARRAY_COUNT(Tricky))) return End();
            const int32 Index = Step <= Samples ? (Step - 1) * (Entries.Num() - 1) / (Samples - 1)
                : Entries.IndexOfByPredicate([this](const FMonsterReviewEntry& Entry) { return Entry.MonsterId == Tricky[Step - Samples - 1]; });
            if (!Test->TestTrue(TEXT("촬영할 몬스터 배치"), Entries.IsValidIndex(Index))) return End();
            if (!bPlaced)
            {
                Controller->FocusEntry(Index);
                bPlaced = true;
                NextStepAt = Elapsed + ShotSeconds;
                return false;
            }
            bPlaced = false;
            Shoot(FString::Printf(TEXT("%03d_%s"), Index + 1, *Entries[Index].MonsterId.ToString()), Elapsed);
            return false;
        }

    private:
        void CheckNumberKeys(const TArray<FMonsterReviewEntry>& Entries, const AMonsterReviewGameMode* Mode, AMonsterReviewController* Controller)
        {
            const FKey Numbers[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
            const int32 Index = Entries.IndexOfByPredicate([](const FMonsterReviewEntry& Entry) { return Entry.Skills.Num() > 2 && !Entry.Motions.IsEmpty(); });
            if (!Test->TestTrue(TEXT("스킬이 3개 이상인 몬스터"), Entries.IsValidIndex(Index))) return;
            Controller->FocusEntry(Index);
            const FMonsterReviewEntry& Entry = Entries[Index];
            for (int32 Slot = 0; Slot < FMath::Min(Entry.Skills.Num(), 9); ++Slot)
            {
                Press(Controller, Numbers[Slot]);
                Test->TestEqual(FString::Printf(TEXT("%d로 해당 스킬 선택"), Slot + 1), Mode->GetSkillFilter(), Slot);
            }
            const int32 Last = Mode->GetSkillFilter();
            if (Entry.Skills.Num() < 9) Press(Controller, Numbers[Entry.Skills.Num()]);
            Test->TestTrue(TEXT("없는 스킬 번호는 무시"), Mode->GetSkillFilter() == Last && !Entry.ActiveMotion());
            Press(Controller, EKeys::M);
            Press(Controller, EKeys::Three);
            Test->TestEqual(TEXT("동작 미리보기 중 3은 첫 동작"), Entry.MotionIndex, 0);
            Press(Controller, EKeys::Two);
            Test->TestTrue(TEXT("2로 전투 스킬 복귀"), !Entry.ActiveMotion() && Mode->GetSkillFilter() == 1);
        }

        bool UpdateMotions(const TArray<FMonsterReviewEntry>& Entries, AMonsterReviewController* Controller, double Elapsed)
        {
            const int32 Index = Entries.IndexOfByPredicate([](const FMonsterReviewEntry& Entry) { return Entry.MonsterId == TEXT("Ashscale"); });
            if (!Test->TestTrue(TEXT("잿불비늘 배치"), Entries.IsValidIndex(Index))) return End();
            USkeletalMeshComponent* Mesh = Entries[Index].Unit->GetMesh();
            static const TCHAR* const Clips[] =
            {
                TEXT("Sweep"), TEXT("ClawL"), TEXT("ClawR"), TEXT("AirFlame")
            };
            if (Step == UE_ARRAY_COUNT(Clips))
            {
                Press(Controller, EKeys::M);
                Test->TestEqual(TEXT("할퀴기와 공중 화염 뒤에 물기 연결"), Entries[Index].MotionIndex, Step);
                Press(Controller, EKeys::J);
                CheckMotion(Mesh, Clips[Step - 1]);
                Press(Controller, EKeys::Zero);
                Test->TestTrue(TEXT("기존 애니메이션 복귀"), Mesh->GetAnimationMode() == EAnimationMode::AnimationBlueprint && Mesh->GetAnimInstance());
                ++Step;
                NextStepAt = Elapsed + 0.6;
                return false;
            }
            if (Step > UE_ARRAY_COUNT(Clips))
            {
                if (!Entries[Index].Unit->HasRoundCastMontageInstance() && Elapsed < NextStepAt + 3.0) return false;
                Test->TestTrue(TEXT("기존 공격 재생 재개"), Entries[Index].Unit->HasRoundCastMontageInstance());
                return End();
            }
            if (!bPlaced)
            {
                if (Step == 0)
                {
                    if (!TodoReviewWindowPlacement::Ensure(Test, Controller->GetWorld())) return End();
                    if (!bLibraryChecked)
                    {
                        if (!CheckLibrary(Entries, Controller)) return End();
                        bLibraryChecked = true;
                        NextStepAt = Elapsed + 0.45;
                        return false;
                    }
                    const FMonsterReviewEntry& Preview = Entries[Controller->GetFocusedIndex()];
                    if (Preview.MotionIndex == ComboIndex)
                    {
                        if (!bCapturedCombo)
                        {
                            Capture(TEXT("Motions/GruxCombo"));
                            bCapturedCombo = true;
                        }
                        if (Elapsed < NextStepAt + 15.0) return false;
                    }
                    Test->TestEqual(TEXT("연속 재생 다음 동작"), Preview.MotionIndex, ComboIndex + 1);
                    Controller->FocusEntry(Index);
                }
                Press(Controller, EKeys::M);
                if (!Test->TestEqual(TEXT("추가 동작이 있는 몬스터 선택"), Controller->GetFocusedIndex(), Index)) return End();
                if (!CheckMotion(Mesh, Clips[Step])) return End();
                bPlaced = true;
                return false;
            }
            if (!CheckMotion(Mesh, Clips[Step])) return End();
            UAnimSingleNodeInstance* Player = Mesh->GetSingleNodeInstance();
            if (Player->GetCurrentTime() < Player->GetLength() * 0.48f) return false;
            bPlaced = false;
            Shoot(FString::Printf(TEXT("Motions/%02d_%s"), Step + 1, Clips[Step]), Elapsed);
            return false;
        }

        bool CheckLibrary(const TArray<FMonsterReviewEntry>& Entries, AMonsterReviewController* Controller)
        {
            int32 Count = 0;
            TSet<FSoftObjectPath> Assets;
            for (const FMonsterReviewEntry& Entry : Entries)
            {
                if (Entry.bDevelopment && Entry.Motions.IsEmpty()) continue;
                if (Entry.MonsterId == TEXT("Doe") || Entry.MonsterId == TEXT("Hare")
                    || Entry.MonsterId == TEXT("Zebra"))
                {
                    Test->TestTrue(Entry.Name + TEXT(" 이동 동작 제외"), Entry.Motions.IsEmpty());
                    continue;
                }
                if (!Test->TestFalse(Entry.Name + TEXT(" 동작 목록"), Entry.Motions.IsEmpty())) return false;
                TSet<FSoftObjectPath> Paths;
                TSet<FString> Labels;
                for (const FMonsterReviewMotion& Motion : Entry.Motions)
                {
                    const FString Name = Motion.Animation.GetAssetName();
                    Test->TestFalse(Entry.Name + TEXT(" 비공격 동작 제외 ") + Name, Name.EndsWith(TEXT("Idle")) || Name.Contains(TEXT("Death"))
                        || Name.Contains(TEXT("GetHit")) || Name.Contains(TEXT("Recovery")) || Name.Contains(TEXT("Targeting")));
                    Paths.Add(Motion.Animation.ToSoftObjectPath());
                    Labels.Add(Motion.Label);
                }
                Test->TestEqual(Entry.Name + TEXT(" 동작 이름 구분"), Labels.Num(), Entry.Motions.Num());
                Test->TestEqual(Entry.Name + TEXT(" 동작 중복 없음"), Paths.Num(), Entry.Motions.Num());
                Assets.Append(Paths);
                ++Count;
            }
            Test->AddInfo(FString::Printf(TEXT("몬스터 %d종, 동작 에셋 %d개"), Count, Assets.Num()));
            const int32 Index = Entries.IndexOfByPredicate([](const FMonsterReviewEntry& Entry) { return Entry.MonsterId == TEXT("Griffon"); });
            if (!Test->TestTrue(TEXT("그리핀 공격만 표시"), Entries.IsValidIndex(Index) && Entries[Index].Motions.Num() == 6)) return false;
            Test->TestTrue(TEXT("공중 할퀴기는 유지"), Entries[Index].Motions.ContainsByPredicate([](const FMonsterReviewMotion& Motion)
            {
                return Motion.Animation.GetAssetName() == TEXT("ANIM_Griffon_FlyStationaryClawsAttack");
            }));
            const FMonsterReviewEntry& Entry = Entries[Index];
            Controller->FocusEntry(Index);
            Press(Controller, EKeys::J);
            Test->TestEqual(TEXT("역순 끝 동작"), Entry.MotionIndex, Entry.Motions.Num() - 1);
            Press(Controller, EKeys::M);
            Test->TestEqual(TEXT("첫 동작 순환"), Entry.MotionIndex, 0);
            const int32 LongList = Entries.IndexOfByPredicate([](const FMonsterReviewEntry& Row) { return Row.Motions.Num() > 7; });
            if (!Test->TestTrue(TEXT("두 페이지 이상의 공격 목록"), Entries.IsValidIndex(LongList))) return false;
            Controller->FocusEntry(LongList);
            Press(Controller, EKeys::RightBracket);
            Press(Controller, EKeys::Three);
            Test->TestEqual(TEXT("둘째 페이지 첫 단축키"), Entries[LongList].MotionIndex, 7);
            Press(Controller, EKeys::LeftBracket);
            Test->TestEqual(TEXT("이전 페이지"), Entries[LongList].MotionIndex, 0);
            AMonsterReviewGameMode* Mode = Controller->GetWorld()->GetAuthGameMode<AMonsterReviewGameMode>();
            Press(Controller, EKeys::K);
            Test->TestTrue(TEXT("동작 연속 재생"), Mode->IsCyclingMotions());
            const int32 Grux = Entries.IndexOfByPredicate([](const FMonsterReviewEntry& Row) { return Row.MonsterId == TEXT("TwinCrusher"); });
            if (!Test->TestTrue(TEXT("그럭스 배치"), Entries.IsValidIndex(Grux))) return false;
            Controller->FocusEntry(Grux);
            Test->TestFalse(TEXT("다른 몬스터 선택 시 반복 해제"), Mode->IsCyclingMotions() || Entries[LongList].ActiveMotion());
            const int32 Combo = Entries[Grux].Motions.IndexOfByPredicate([](const FMonsterReviewMotion& Motion)
            {
                return Motion.Animation.GetAssetName() == TEXT("PrimaryAttack_FourStrikes_Montage");
            });
            if (!Test->TestTrue(TEXT("원본 연속 공격 몽타주"), Combo != INDEX_NONE)) return false;
            ComboIndex = Combo;
            Mode->PreviewMotion(Combo);
            Press(Controller, EKeys::K);
            UAnimSingleNodeInstance* Player = Entries[Grux].Unit->GetMesh()->GetSingleNodeInstance();
            Test->TestTrue(TEXT("원본 몽타주 단독 재생"), Player && Player->GetCurrentAsset() == Entries[Grux].Motions[Combo].Animation.Get());
            Test->TestFalse(TEXT("미리보기 중 전투 발동 없음"), Mode->HasPendingEffects() || Entries[Grux].bCasting);
            return true;
        }

        bool CheckMotion(USkeletalMeshComponent* Mesh, const TCHAR* Clip)
        {
            UAnimSingleNodeInstance* Player = Mesh->GetSingleNodeInstance();
            if (!Player || !Player->GetCurrentAsset()) return Test->TestTrue(TEXT("단독 동작 재생"), false);
            return Test->TestEqual(TEXT("검수 동작"), Player->GetCurrentAsset()->GetName(), FString(TEXT("A_Ashscale_")) + Clip);
        }

        bool UpdateEffects(UWorld* World, AMonsterReviewGameMode* Mode, AMonsterReviewController* Controller, double Elapsed)
        {
            const TArray<FMonsterReviewEntry>& Entries = Mode->GetEntries();
            if (Casts.IsEmpty())
            {
                if (!TodoReviewWindowPlacement::Ensure(Test, World)) return End();
                TSet<FName> Seen;
                FString Only;
                TArray<FString> OnlyIds;
                if (FParse::Value(FCommandLine::Get(), TEXT("-MonsterReviewOnly="), Only, false)) Only.ParseIntoArray(OnlyIds, TEXT(","));
                for (int32 Index = 0; Index < Entries.Num(); ++Index)
                {
                    if (!OnlyIds.IsEmpty() && !OnlyIds.Contains(Entries[Index].MonsterId.ToString())) continue;
                    for (int32 Slot = 0; Slot < Entries[Index].Skills.Num(); ++Slot)
                    {
                        const FCombatRoundSkill& Skill = Entries[Index].Skills[Slot];
                        const bool bReviewOnly = Slot >= Entries[Index].BattleSkillCount;
                        if (bReviewOnly != (Pass == EReviewPass::ReviewSkills)
                            || !FMonsterReviewEntry::UsesEffects(Skill)
                            || (bReviewOnly && Seen.Contains(Skill.SkillId))) continue;
                        Seen.Add(Skill.SkillId);
                        Casts.Emplace(Index, Slot);
                    }
                }
                if (!Test->TestFalse(TEXT("이펙트 스킬 존재"), Casts.IsEmpty())) return End();
                UGameplayStatics::SetGlobalTimeDilation(World, 3.f);
            }
            if (!Casts.IsValidIndex(Step))
            {
                Test->AddInfo(FString::Printf(TEXT("투사체·이펙트 스킬 %d개 발동, %d개 표적 적중"), Casts.Num(), Hits));
                return End();
            }
            const FMonsterReviewEntry& Entry = Entries[Casts[Step].Key];
            const FString Name = Entry.MonsterId.ToString() + TEXT("_") + FString::FromInt(Casts[Step].Value + 1);
            const double Now = World->GetTimeSeconds();
            if (!bPlaced)
            {
                Controller->FocusEntry(Casts[Step].Key);
                Mode->SetSkillFilter(Casts[Step].Value);
                bPlaced = true;
                Shots = 0;
                ReleasedAt = -1.0;
                PlacedAt = Now;
                return false;
            }
            // The first cast can stall on shader loading, so capture its repeat instead.
            // 첫 시전은 셰이더 준비로 늦어질 수 있어 다음 반복을 캡처합니다.
            if (Entry.EffectCasts < (Step == 0 ? 2 : 1))
            {
                if (Now - PlacedAt < 20.0) return false;
                Test->AddError(Name + TEXT(" 이펙트가 발동하지 않음 ") + Entry.Issue);
                bPlaced = false;
                ++Step;
                return false;
            }
            if (ReleasedAt < 0.0) ReleasedAt = Now;
            const double Since = Now - ReleasedAt;
            constexpr double ShotTimes[] = {0.12, 0.4, 1.1};
            constexpr int32 ShotCount = UE_ARRAY_COUNT(ShotTimes);
            if (Shots < ShotCount && Since >= ShotTimes[Shots])
            {
                ++Shots;
                const TCHAR* Folder = Pass == EReviewPass::Effects ? TEXT("Effects") : TEXT("ReviewSkills");
                Capture(FString::Printf(TEXT("%s/%03d_%s_%d"), Folder, Step + 1, *Name, Shots));
                return false;
            }
            if (Shots < ShotCount || (Mode->HasPendingEffects() && Since < 10.0)) return false;
            if (!Entry.Issue.IsEmpty()) Test->AddError(Name + TEXT(" ") + Entry.Issue);
            if (Entry.EffectHits > 0) ++Hits;
            else Test->AddError(Name + TEXT(" 표적에 닿지 않음"));
            bPlaced = false;
            ++Step;
            return false;
        }

        void Press(APlayerController* Controller, const FKey& Key)
        {
            // The key bindings run on the next input tick, so process it here to check the result at once.
            // 키 바인딩은 다음 입력 처리에서 실행되므로 결과를 바로 확인하도록 여기서 처리합니다.
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
            Controller->PlayerTick(0.016f);
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
            Controller->PlayerTick(0.016f);
        }

        // Read the game viewport itself; a screenshot request may be answered by an editor viewport instead.
        // 스크린샷 요청은 에디터 뷰포트가 대신 처리할 수 있어 게임 화면을 직접 읽습니다.
        void Capture(const FString& Name)
        {
            const UGameViewportClient* Client = GEditor->PlayWorld ? GEditor->PlayWorld->GetGameViewport() : nullptr;
            TArray<FColor> Pixels;
            if (!Test->TestTrue(TEXT("게임 화면 캡처"), Client && Client->Viewport && GetViewportScreenShot(Client->Viewport, Pixels))) return;
            for (FColor& Pixel : Pixels) Pixel.A = 255;
            const FIntPoint Size = Client->Viewport->GetSizeXY();
            const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/MonsterReview") / Name + TEXT(".png"));
            Test->TestTrue(TEXT("캡처 저장"), FImageUtils::SaveImageAutoFormat(*Path, FImageView(Pixels.GetData(), Size.X, Size.Y)));
        }

        void Shoot(const FString& Name, double Elapsed)
        {
            Capture(Name);
            ++Step;
            NextStepAt = Elapsed + 0.4;
        }

        bool Start()
        {
            if (!Test->TestTrue(TEXT("진행 중인 PIE가 없다"), GEditor && !GEditor->IsPlaySessionInProgress())) return true;
            Settings.Reset(NewObject<ULevelEditorPlaySettings>());
            Settings->SetPlayNetMode(PIE_Standalone);
            Settings->SetPlayNumberOfClients(1);
            Settings->SetRunUnderOneProcess(true);
            Settings->bLaunchSeparateServer = false;
            Settings->NewWindowWidth = 1600;
            Settings->NewWindowHeight = 900;
            if (!TodoReviewWindowPlacement::Configure(Test, Settings.Get())) return true;
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.SessionDestination = EPlaySessionDestinationType::InProcess;
            Params.WorldType = EPlaySessionWorldType::PlayInEditor;
            Params.bAllowOnlineSubsystem = false;
            Params.GlobalMapOverride = TEXT("/Game/User_JeHoon/LEVEL/Development/MonsterReview");
            GEditor->RequestPlaySession(Params);
            Started = FPlatformTime::Seconds();
            return false;
        }

        bool End()
        {
            if (GEditor->PlayWorld) GEditor->RequestEndPlayMap();
            else if (GEditor->IsPlaySessionRequestQueued()) GEditor->CancelRequestPlaySession();
            bEnding = true;
            Started = FPlatformTime::Seconds();
            return false;
        }

        FAutomationTestBase* Test;
        TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
        int32 Step = 0;
        double Started = 0.0;
        double NextStepAt = 0.0;
        bool bPlaced = false;
        bool bLibraryChecked = false;
        bool bCapturedCombo = false;
        int32 ComboIndex = INDEX_NONE;
        bool bEnding = false;
        EReviewPass Pass;
        int32 Shots = 0;
        TArray<TPair<int32, int32>> Casts;
        int32 Hits = 0;
        double PlacedAt = 0.0;
        double ReleasedAt = -1.0;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterReviewLevelTest, "ProjectA.Content.MonsterReviewLevel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterReviewLevelTest::RunTest(const FString& Parameters)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<MonsterReviewPIE::FReview>(this, MonsterReviewPIE::EReviewPass::Level));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterReviewEffectsTest, "ProjectA.Content.MonsterReviewEffects", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterReviewEffectsTest::RunTest(const FString& Parameters)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<MonsterReviewPIE::FReview>(this, MonsterReviewPIE::EReviewPass::Effects));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterReviewSkillsTest, "ProjectA.Content.MonsterReviewSkills", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterReviewSkillsTest::RunTest(const FString& Parameters)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<MonsterReviewPIE::FReview>(this, MonsterReviewPIE::EReviewPass::ReviewSkills));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterReviewMotionsTest, "ProjectA.Content.MonsterReviewMotions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterReviewMotionsTest::RunTest(const FString& Parameters)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<MonsterReviewPIE::FReview>(this, MonsterReviewPIE::EReviewPass::Motions));
    return true;
}

#endif
