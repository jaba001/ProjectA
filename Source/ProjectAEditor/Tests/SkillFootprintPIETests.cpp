#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Combat/Round/CombatRoundProjectile.h"
#include "Combat/Round/CombatSkillEffectActor.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Components/CapsuleComponent.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/Run/RunEquipmentCatalog.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunWeaponActives.h"
#include "Game/Town/TownLevelSubsystem.h"
#include "Game/Town/TownThemeDataAsset.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "NiagaraComponent.h"
#include "NiagaraSimCache.h"
#include "NiagaraSimCacheFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "PlayInEditorDataTypes.h"
#include "Tests/AutomationEditorCommon.h"
#include "TodoReviewWindowPlacement.h"
#include "Unit/UnitBase.h"
#include "UnrealClient.h"

namespace SkillFootprintPIE
{
    const TCHAR* Map = TEXT("/Game/User_JeHoon/LEVEL/Core/Town");

    struct FCase
    {
        FString Name;
        FCombatRoundSkill Skill;
    };

    class FReview : public IAutomationLatentCommand
    {
    public:
        explicit FReview(FAutomationTestBase* InTest) : Test(InTest) {}

        virtual bool Update() override
        {
            if (bEnding) return !GEditor->IsPlaySessionInProgress();
            if (!Settings.IsValid()) return Start();
            if (FPlatformTime::Seconds() - Started > 300.0) return Stop(TEXT("스킬 범위 PIE 시간 초과"));
            UWorld* World = GEditor->PlayWorld;
            if (!World || !World->HasBegunPlay()) return false;
            if (!Camera.IsValid()) return Setup(World);
            if (World->GetTimeSeconds() < NextCast || FScreenshotRequest::IsScreenshotRequested()) return false;
            if (!Pending.IsEmpty())
            {
                Test->TestTrue(*Pending, IFileManager::Get().FileSize(*Pending) > 0);
                Pending.Reset();
            }
            if (!Cases.IsValidIndex(Index)) return Stop();
            const FCase& Current = Cases[Index];
            if (Frame < 0)
            {
                if (!CastSkill(Current)) return Stop(Current.Name + TEXT(" 시전 실패"));
                CastAt = World->GetTimeSeconds();
                Frame = 0;
                return false;
            }
            float Age = World->GetTimeSeconds() - CastAt;
            if (Projectile.IsValid() && !Projectile->HasResolved())
            {
                Projectile->AdvanceProjectile(Age - PreviousAge);
                PreviousAge = Age;
                if (Projectile.IsValid() && !Projectile->HasResolved()) return false;
                CastAt = World->GetTimeSeconds();
                Age = 0.f;
            }
            if (Effect.IsValid() && !Effect->HasResolved()) Effect->AdvanceEffect(Age - PreviousAge);
            PreviousAge = Age;
            const bool bChain = CombatRoundRules::UsesChain(Current.Skill);
            const auto& Visual = ProjectileCast ? Current.Skill.ImpactVfx : Current.Skill.Vfx;
            const auto* Binding = GetDefault<UCombatSkillVariantSettings>()->FindAreaVfx(Visual.Niagara.ToSoftObjectPath());
            const bool bRain = Binding && Binding->RainHeightCm > 0.f;
            const bool bSlash = Current.Skill.EffectTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Skill.Shape.Slash")));
            const bool bFast = bSlash || bChain || ProjectileCast.IsValid();
            const bool bLine = Binding && !Binding->LengthParameter.IsNone();
            const float Times[] = {0.1f, bFast ? 0.24f : 0.5f, bFast ? 0.4f : 1.1f, 1.85f};
            if (Frame < (bRain || bLine ? 4 : 3))
            {
                if (Age < Times[Frame]) return false;
                if (!Output.IsEmpty())
                {
                    if (!World->GetGameViewport() || !World->GetGameViewport()->Viewport) return Stop(TEXT("PIE 뷰포트가 없습니다"));
                    Pending = Output / FString::Printf(TEXT("%02d_%s_%d.png"), Index, *Current.Name, Frame);
                    FScreenshotRequest::RequestScreenshot(Pending, false, false, false, FIntRect(), true);
                    World->GetGameViewport()->Viewport->Draw(false);
                }
                ++Frame;
                return false;
            }
            if (Age < Current.Skill.EffectHitDelaySeconds + 0.15f) return false;
            if (Current.Skill.Variant.bPersistentArea && Age < Current.Skill.EffectDuration) return false;
            if (bRain) CheckLandings(Current);
            if (bChain) Test->TestTrue(TEXT("4m 연쇄 적중"), Hits.Contains(3));
            else if (ProjectileCast)
            {
                Test->TestTrue(TEXT("불덩이 직격"), ProjectileCast->Hits.Contains(Units[3].Unit.Get()));
                for (int32 Id : {1, 2})
                {
                    if (ProjectileCast->Hits.Contains(Units[Id].Unit.Get())) Hits.Add(Id);
                }
            }
            else Test->TestFalse(*FString::Printf(TEXT("%s 측면 또는 사각지대 미적중"), *Current.Name), Hits.Contains(3));
            Test->TestTrue(*FString::Printf(TEXT("%s 경계 안쪽 적중"), *Current.Name), Hits.Contains(1));
            Test->TestFalse(*FString::Printf(TEXT("%s 경계 바깥 미적중"), *Current.Name), Hits.Contains(2));
            Test->AddInfo(FString::Printf(TEXT("%s 피격 안쪽 %d 바깥 %d"), *Current.Name, Hits.Contains(1), Hits.Contains(2)));
            if (Effect.IsValid()) Effect->Destroy();
            Effect.Reset();
            Projectile.Reset();
            ProjectileCast.Reset();
            Hits.Reset();
            Frame = -1;
            ++Index;
            const float Visible = Binding ? Binding->IndicatorSeconds : 0.f;
            NextCast = FMath::Max(CastAt + Visible, World->GetTimeSeconds()) + 0.1f;
            return false;
        }

    private:
        void CheckLandings(const FCase& Current)
        {
            UNiagaraComponent* Component = Effect.IsValid() ? Effect->FindComponentByClass<UNiagaraComponent>() : nullptr;
            if (!Test->TestNotNull(*Current.Name, Component)) return;
            UNiagaraSimCache* Cache = NewObject<UNiagaraSimCache>();
            if (!Test->TestTrue(*Current.Name, UNiagaraSimCacheFunctionLibrary::CaptureNiagaraSimCacheImmediate(Cache, {}, Component, Cache))) return;
            TArray<FVector> Points;
            const FName Emitter = Cache->GetEmitterNames().Contains(TEXT("Arrow")) ? TEXT("Arrow") : TEXT("Hail");
            Cache->ReadPositionAttribute(Points, TEXT("Position"), Emitter);
            const auto Shape = FCombatSkillFootprint::FromSkill(Current.Skill);
            double Farthest = 0.0;
            for (const FVector& Point : Points)
            {
                const FVector Local = Effect->GetActorTransform().InverseTransformPosition(Point);
                const double Ratio = Shape.AngleDegrees == 360.f ? Local.Size2D() / Shape.HalfExtent.X : FMath::Max(FMath::Abs(Local.X) / Shape.HalfExtent.X, FMath::Abs(Local.Y) / Shape.HalfExtent.Y);
                Farthest = FMath::Max(Farthest, Ratio);
            }
            Test->AddInfo(FString::Printf(TEXT("%s 낙점 %d개, 최대 도달률 %.2f%%"), *Current.Name, Points.Num(), Farthest * 100.0));
            Test->TestTrue(*Current.Name, Farthest > 0.85 && Farthest <= 1.0);
        }

        bool Start()
        {
            if (FParse::Value(FCommandLine::Get(), TEXT("ProjectAReviewOutputRoot="), Output))
            {
                if (!TodoReviewWindowPlacement::OutputRoot(Test, Output)) return true;
                IFileManager::Get().MakeDirectory(*Output, true);
            }
            Settings.Reset(NewObject<ULevelEditorPlaySettings>());
            Settings->SetPlayNetMode(PIE_Standalone);
            Settings->SetPlayNumberOfClients(1);
            Settings->SetRunUnderOneProcess(true);
            Settings->bLaunchSeparateServer = false;
            Settings->NewWindowWidth = 800;
            Settings->NewWindowHeight = 800;
            if (!TodoReviewWindowPlacement::Configure(Test, Settings.Get())) return true;
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.SessionDestination = EPlaySessionDestinationType::InProcess;
            Params.WorldType = EPlaySessionWorldType::PlayInEditor;
            Params.bAllowOnlineSubsystem = false;
            Params.GlobalMapOverride = Map;
            GEditor->RequestPlaySession(Params);
            Started = FPlatformTime::Seconds();
            return false;
        }

        bool Collect()
        {
            for (FString Name : {TEXT("Rain"), TEXT("Rain_Reach"), TEXT("Rain_Furrow"), TEXT("Spore"), TEXT("Echo"), TEXT("Shatter"), TEXT("Meteor"), TEXT("Lava"),
                TEXT("Drain"), TEXT("Sweep"), TEXT("Needle"), TEXT("Cleave"), TEXT("Solar"), TEXT("BloodSweep"), TEXT("Bell"), TEXT("Thorn"), TEXT("Conduit"), TEXT("Fire")})
            {
                FRunEquipmentVisual Weapon;
                Weapon.SlotTag = URunEquipmentCatalog::GetWeaponSlot(0);
                FString Action = Name;
                FString Modifier;
                if (Name.Split(TEXT("_"), &Action, &Modifier)) Weapon.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(FName(TEXT("Item.Slash.") + Modifier)));
                Weapon.ItemTags.AddTag(FGameplayTag::RequestGameplayTag(FName(TEXT("Skill.Active.") + Action)));
                FCombatRoundUnitView Entry;
                Entry.UnitId = 0;
                TSet<FSoftObjectPath> Replaced;
                TArray<FCombatRoundSkill> Skills;
                FText Error;
                if (!RunWeaponActives::Append({Weapon}, Entry, Skills, Replaced, Error) || Skills.Num() != 1) return false;
                Cases.Add({Name, Skills[0]});
            }
            const int32 WeaponCases = Cases.Num();
            TArray<FAssetData> Assets;
            FAssetRegistryModule::GetRegistry().GetAssetsByPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/DrGame"), Assets, true);
            for (const FAssetData& Asset : Assets)
            {
                const auto* Data = Cast<USkillDefinitionDataAsset>(Asset.GetAsset());
                FCombatRoundSkill Skill;
                FText Error;
                if (!Data || !Data->ResolveRoundSkill(Skill, Error)) continue;
                if (FCombatSkillFootprint::FromSkill(Skill).IsValid()) Cases.Add({Asset.AssetName.ToString(), Skill});
            }
            Test->TestTrue(TEXT("원본 범위 스킬 검사 대상이 누락되지 않음"), Cases.Num() >= WeaponCases + 28);
            for (const FCase& Entry : Cases)
            {
                UNiagaraSystem* System = Entry.Skill.Vfx.Niagara.LoadSynchronous();
                if (!System) return false;
                System->WaitForCompilationComplete(true, false);
                Systems.Emplace(System);
                if (UNiagaraSystem* Impact = Entry.Skill.ImpactVfx.Niagara.LoadSynchronous())
                {
                    Impact->WaitForCompilationComplete(true, false);
                    Systems.Emplace(Impact);
                }
            }
            Test->AddInfo(FString::Printf(TEXT("PIE 검사 대상 %d개"), Cases.Num()));
            return true;
        }

        bool Setup(UWorld* World)
        {
            APlayerController* PC = World->GetFirstPlayerController();
            if (!PC) return false;
            const auto* Theme = LoadObject<UTownThemeDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Town/Themes/DA_TownTheme_WheatField.DA_TownTheme_WheatField"));
            auto* Town = World->GetSubsystem<UTownLevelSubsystem>();
            if (!Theme || !Town) return Stop(TEXT("전투 테마 로드 실패"));
            if (!Town->ShowCombatArena(Theme->TownTag)) return false;
            TActorIterator<ACombatArena> Arena(World);
            if (!Arena || !Collect()) return Stop(TEXT("검사 대상 준비 실패"));
            Center = Arena->GetActorLocation() + Arena->PveSpawnCenter + FVector(0, -300, 90);
            Camera = World->SpawnActor<ACameraActor>(Center + FVector(0, 0, 1550), FRotator(-90.f, -90.f, 0.f));
            if (!Camera.IsValid()) return Stop(TEXT("카메라 생성 실패"));
            Camera->GetCameraComponent()->bConstrainAspectRatio = false;
            Camera->GetCameraComponent()->SetFieldOfView(41.f);
            PC->SetViewTarget(Camera.Get());
            for (int32 Id = 0; Id < 4; ++Id)
            {
                FActorSpawnParameters Params;
                Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                AUnitBase* Unit = World->SpawnActor<AUnitBase>(Center, FRotator::ZeroRotator, Params);
                if (!Unit) return Stop(TEXT("피격 대상 생성 실패"));
                Unit->UnitIndex = Id;
                Unit->SetTeam(Id == 0 ? ETeam::Player : ETeam::Enemy);
                Unit->GetCharacterMovement()->DisableMovement();
                Unit->GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Ignore);
                FCombatRoundUnitView& View = Units.AddDefaulted_GetRef();
                View.Unit = Unit;
                View.UnitId = Id;
                View.bEnemy = Id > 0;
            }
            NextCast = World->GetTimeSeconds() + 2.f;
            return false;
        }

        bool CastSkill(const FCase& Current)
        {
            const FCombatRoundSkill& Skill = Current.Skill;
            const FCombatSkillFootprint Shape = FCombatSkillFootprint::FromSkill(Skill);
            const bool bChain = CombatRoundRules::UsesChain(Skill);
            const bool bBlast = Skill.Kind == ECombatRoundSkillKind::Projectile;
            const double Offset = bChain || bBlast ? 400.0 : Shape.ForwardOffset + Skill.EffectOffset.X;
            Camera->SetActorLocation(Center + FVector(0, 0, bChain || Shape.HalfExtent.GetMax() > 320.f ? 2300 : 1550));
            const FVector Origin = Center - FVector(Offset, 0, 0);
            const bool bGround = Skill.Kind == ECombatRoundSkillKind::GroundAttack;
            const FVector Source = bGround ? Origin - FVector(600, 0, 0) : Origin;
            // Test the capsule surface, including the outer edge of an aimed box and the tip of a fan.
            // 조준점 중심 직사각형의 끝과 부채꼴의 정면 끝에서 대상 캡슐 표면 기준으로 검사합니다.
            const double Edge = Shape.HalfExtent.X + Units[1].Unit->GetSimpleCollisionRadius();
            const FVector Inside = bChain ? Source + FVector(800, 0, 0) : Center + FVector(Edge - 2, 0, 0);
            const FVector Outside = bChain ? Inside + FVector(0, 401, 0) : Center + FVector(Edge + 2, 0, 0);
            Units[0].Unit->SetActorLocation(Source);
            // The final blast uses unit centers, while normal areas test the capsule surface.
            // 마지막 폭발은 유닛 중심을 검사하고 일반 범위는 캡슐 표면을 검사합니다.
            Units[1].Unit->SetActorLocation(bBlast ? Center + FVector(0, 148, 0) : Inside);
            Units[2].Unit->SetActorLocation(bBlast ? Center - FVector(0, 152, 0) : Outside);
            FVector Other = Center + FVector(0, Shape.HalfExtent.Y + Units[3].Unit->GetSimpleCollisionRadius() + 2, 0);
            if (bChain) Other = Inside - FVector(0, 400, 0);
            else if (bBlast || Shape.InnerRadiusCm > 0.f) Other = Center;
            else if (Shape.AngleDegrees > 0.f && Shape.AngleDegrees < 360.f) Other = Center - FVector(Shape.HalfExtent.X * 0.5, 0, 0);
            Units[3].Unit->SetActorLocation(Other);
            CombatSkillExecution::FReleaseContext Context;
            Context.Owner = Camera.Get();
            Context.Source = Units[0].Unit;
            Context.Target = bBlast ? Units[3].Unit.Get() : bChain ? Units[1].Unit.Get() : nullptr;
            Context.AimLocation = bBlast ? Center : bGround ? Origin : Inside;
            PreviousAge = 0.f;
            const auto Register = [this](ACombatSkillEffectActor* Actor)
            {
                Effect = Actor;
                Actor->OnImpact.AddLambda([this](AUnitBase*, AUnitBase* Target, float)
                {
                    Hits.Add(Target->UnitIndex);
                });
            };
            const auto RegisterProjectile = [this](ACombatRoundProjectile* Actor)
            {
                Projectile = Actor;
            };
            if (!CombatSkillExecution::Release(Context, Units, Skill, [](AUnitBase*) {}, RegisterProjectile, Register).bSucceeded) return false;
            if (bBlast && Projectile.IsValid()) ProjectileCast = Projectile->SharedCast;
            return !bBlast || ProjectileCast.IsValid();
        }

        bool Stop(FString Error = FString())
        {
            if (!Error.IsEmpty()) Test->AddError(Error);
            if (GEditor->PlayWorld) GEditor->RequestEndPlayMap();
            else if (GEditor->IsPlaySessionRequestQueued()) GEditor->CancelRequestPlaySession();
            bEnding = true;
            return false;
        }

        FAutomationTestBase* Test;
        TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
        TWeakObjectPtr<ACameraActor> Camera;
        TWeakObjectPtr<ACombatSkillEffectActor> Effect;
        TWeakObjectPtr<ACombatRoundProjectile> Projectile;
        TSharedPtr<FCombatProjectileCast> ProjectileCast;
        TArray<TStrongObjectPtr<UNiagaraSystem>> Systems;
        TArray<FCombatRoundUnitView> Units;
        TArray<FCase> Cases;
        TSet<int32> Hits;
        FString Output;
        FString Pending;
        FVector Center = FVector::ZeroVector;
        double Started = 0.0;
        float NextCast = 0.f;
        float CastAt = 0.f;
        float PreviousAge = 0.f;
        int32 Index = 0;
        int32 Frame = -1;
        bool bEnding = false;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillFootprintPIETest, "ProjectA.Review.SkillFootprintsPIE",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FSkillFootprintPIETest::RunTest(const FString& Parameters)
{
    if (!TestTrue(TEXT("독립 PIE 환경 필요"), GEditor && !GEditor->IsPlaySessionInProgress())) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(SkillFootprintPIE::Map));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<SkillFootprintPIE::FReview>(this));
    return true;
}

#endif
