#include "Game/GameModes/MonsterReviewGameMode.h"

#include "Animation/AnimComposite.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "Combat/Round/CombatRoundProjectile.h"
#include "Combat/Round/CombatSkillEffectActor.h"
#include "Combat/Round/CombatSkillExecutor.h"
#include "Combat/Round/CombatSkillPresentation.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunLevelDesignTypes.h"
#include "GameFramework/FloatingPawnMovement.h"
#include "GameFramework/SpectatorPawn.h"
#include "GameFramework/SpectatorPawnMovement.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "ProjectA.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Types/ProjectACsv.h"
#include "UObject/ConstructorHelpers.h"
#include "Unit/EnemyUnit.h"

namespace
{
    constexpr float RestSeconds = 0.8f;
    constexpr float LabelDistance = 5000.f;
    constexpr int32 PageStep = 10;
    constexpr int32 MotionPageSize = 7;
    constexpr float PlaybackSpeeds[] = {0.1f, 0.25f, 0.5f, 1.f};
    const FName TargetTag(TEXT("MonsterReviewTarget"));

    using FMotionCatalog = TMap<FName, TArray<FMonsterReviewMotion>>;
    FMotionCatalog LoadMotionCatalog()
    {
        FMotionCatalog Catalog;
        FString Text;
        constexpr const TCHAR* Headers[] = {TEXT("몬스터 ID"), TEXT("동작"), TEXT("애니메이션"), TEXT("카메라 거리"), TEXT("주시 높이"), TEXT("방위각")};
        if (!ProjectACsv::LoadDataCatalog(TEXT("MONSTER_REVIEW_MOTIONS.csv"), Text)) return Catalog;
        const FCsvParser Parser(MoveTemp(Text));
        const auto& Rows = Parser.GetRows();
        if (!ProjectACsv::HasExactHeader(Rows, Headers)) return Catalog;
        for (int32 Index = 1; Index < Rows.Num(); ++Index)
        {
            const auto& Row = Rows[Index];
            float Distance = 0.f;
            float Height = 0.f;
            float Yaw = 0.f;
            if (Row.Num() != UE_ARRAY_COUNT(Headers) || !ProjectACsv::ParseUnsignedFloat(Row[3], Distance)
                || Distance <= 0.f || !ProjectACsv::ParseUnsignedFloat(Row[4], Height) || !ProjectACsv::ParseDecimalFloat(Row[5], Yaw))
            {
                UE_LOG(LogProjectA, Warning, TEXT("몬스터 동작 검수 표 %d행 오류"), Index + 1);
                continue;
            }
            Catalog.FindOrAdd(FName(Row[0])).Add(FMonsterReviewMotion{Row[1], TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(FString(Row[2]))), Distance, Height, Yaw});
        }
        return Catalog;
    }

    // Index the registry once. Only the selected animation is loaded for preview.
    // 레지스트리를 한 번만 조회하고 미리보기에서 선택한 동작만 불러옵니다.
    void AppendAssetMotions(TArray<FMonsterReviewEntry>& Entries)
    {
        TMap<FName, TArray<FMonsterReviewMotion>> BySkeleton;
        IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
        if (Registry.IsLoadingAssets()) Registry.WaitForCompletion();
        FARFilter Filter;
        Filter.PackagePaths.Add(TEXT("/Game"));
        Filter.bRecursivePaths = true;
        Filter.ClassPaths.Add(UAnimSequence::StaticClass()->GetClassPathName());
        Filter.ClassPaths.Add(UAnimComposite::StaticClass()->GetClassPathName());
        Filter.ClassPaths.Add(UAnimMontage::StaticClass()->GetClassPathName());
        TArray<FAssetData> Assets;
        Registry.GetAssets(Filter, Assets);
        for (const FAssetData& Asset : Assets)
        {
            FString Skeleton;
            if (!Asset.GetTagValue(TEXT("Skeleton"), Skeleton)) continue;
            const FName Key(*FPackageName::ExportTextPathToObjectPath(Skeleton));
            const FSoftObjectPath Path = Asset.GetSoftObjectPath();
            const bool bMontage = Asset.AssetClassPath == UAnimMontage::StaticClass()->GetClassPathName();
            FString Additive;
            const bool bAdditive = Asset.GetTagValue(TEXT("AdditiveAnimType"), Additive) && Additive != TEXT("AAT_None");
            const FString Name = Asset.AssetName.ToString();
            const bool bProject = Asset.PackageName.ToString().StartsWith(TEXT("/Game/User_JeHoon/"));
            FString Label = bProject ? TEXT("[프로젝트] ") : TEXT("");
            if (bMontage) Label += TEXT("[몽타주] ");
            if (bAdditive) Label += TEXT("[가산] ");
            // Sort likely actions first without filtering out any poses, movement or additive clips.
            // 공격·시전 후보를 앞에 배치하되 자세·이동·가산 동작도 모두 표시합니다.
            const bool bAction = Name.Contains(TEXT("Attack")) || Name.Contains(TEXT("Ability")) || Name.Contains(TEXT("Cast"))
                || Name.Contains(TEXT("Skill")) || Name.Contains(TEXT("Spell")) || Name.Contains(TEXT("Breath")) || Name.Contains(TEXT("Ultimate"));
            const int32 Priority = bProject ? 3 : (bAdditive ? 2 : (bMontage || bAction ? 0 : 1));
            BySkeleton.FindOrAdd(Key).Add(FMonsterReviewMotion{Label + Name, TSoftObjectPtr<UAnimSequenceBase>(Path), 0.f, 0.f, 0.f, Priority});
        }
        for (auto& Pair : BySkeleton)
        {
            TMap<FString, int32> LabelCounts;
            for (const FMonsterReviewMotion& Motion : Pair.Value) ++LabelCounts.FindOrAdd(Motion.Label);
            for (FMonsterReviewMotion& Motion : Pair.Value)
            {
                if (LabelCounts.FindChecked(Motion.Label) == 1) continue;
                const FString Folder = FPackageName::GetLongPackagePath(Motion.Animation.GetLongPackageName());
                Motion.Label += TEXT(" · ") + FPackageName::GetShortName(Folder);
            }
            Pair.Value.Sort([](const FMonsterReviewMotion& A, const FMonsterReviewMotion& B)
            {
                if (A.Priority != B.Priority) return A.Priority < B.Priority;
                return A.Animation.ToSoftObjectPath().LexicalLess(B.Animation.ToSoftObjectPath());
            });
        }
        for (FMonsterReviewEntry& Entry : Entries)
        {
            const USkeletalMesh* Mesh = Entry.Unit->GetMesh()->GetSkeletalMeshAsset();
            if (!Mesh || !Mesh->GetSkeleton()) continue;
            const auto* List = BySkeleton.Find(FName(*Mesh->GetSkeleton()->GetPathName()));
            if (!List) continue;
            // Preserve the authored order, labels and framing of catalog clips.
            // 검수 표에 등록된 동작은 기존 순서와 이름, 구도를 유지합니다.
            TSet<FSoftObjectPath> Seen;
            for (const FMonsterReviewMotion& Motion : Entry.Motions) Seen.Add(Motion.Animation.ToSoftObjectPath());
            for (const FMonsterReviewMotion& Motion : *List)
            {
                if (!Seen.Contains(Motion.Animation.ToSoftObjectPath())) Entry.Motions.Add(Motion);
            }
        }
    }

    void RestoreAnimation(FMonsterReviewEntry& Entry)
    {
        if (!Entry.ActiveMotion()) return;
        Entry.MotionIndex = INDEX_NONE;
        Entry.bMotionFailed = false;
        if (IsValid(Entry.Unit)) Entry.Unit->GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
    }

    bool UsesTimedStrikes(const FCombatRoundSkill& Skill)
    {
        return Skill.bUseWeaponTrace || !Skill.MeleeStrikes.IsEmpty();
    }
}

AMonsterReviewGameMode::AMonsterReviewGameMode()
{
    PrimaryActorTick.bCanEverTick = true;
    DefaultPawnClass = ASpectatorPawn::StaticClass();
    PlayerControllerClass = AMonsterReviewController::StaticClass();
    HUDClass = AMonsterReviewHUD::StaticClass();
}

void AMonsterReviewGameMode::StartPlay()
{
    Super::StartPlay();
    CollectEntries();
}

FBox AMonsterReviewGameMode::MeasureUnit(AEnemyUnit* Unit)
{
    USkeletalMeshComponent* Mesh = Unit ? Unit->GetMesh() : nullptr;
    const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
    if (!Asset) return FBox(ForceInit);
    FBox Bones(ForceInit);
    const FSkeletalMeshRenderData* Render = Asset->GetResourceForRendering();
    if (Render && !Render->LODRenderData.IsEmpty())
    {
        // Chains and tails stretch far away in the reference pose, so evaluate the first idle frame.
        // 기준 자세에서는 사슬과 꼬리가 멀리 펼쳐지므로 대기 동작의 첫 프레임을 계산합니다.
        Mesh->TickAnimation(0.f, false);
        Mesh->RefreshBoneTransforms();
        const TArray<FTransform>& Pose = Mesh->GetComponentSpaceTransforms();
        TSet<FBoneIndexType> Skinned;
        for (const FSkelMeshRenderSection& Section : Render->LODRenderData[0].RenderSections) Skinned.Append(Section.BoneMap);
        TArray<FVector> Points;
        TArray<double> Axes[3];
        for (const FBoneIndexType Bone : Skinned)
        {
            if (!Pose.IsValidIndex(Bone)) continue;
            const FVector Point = Mesh->GetComponentTransform().TransformPosition(Pose[Bone].GetLocation());
            Points.Add(Point);
            for (int32 Axis = 0; Axis < 3; ++Axis) Axes[Axis].Add(Point[Axis]);
        }
        if (!Points.IsEmpty())
        {
            const int32 Middle = Points.Num() / 2;
            for (TArray<double>& Axis : Axes) Axis.Sort();
            const FVector Center(Axes[0][Middle], Axes[1][Middle], Axes[2][Middle]);
            TArray<double> Distances;
            for (const FVector& Point : Points) Distances.Add(FVector::Dist(Point, Center));
            Distances.Sort();
            // A chain hidden by its material still has bones many meters away; drop bones only in such extreme cases.
            // 머티리얼로 숨긴 사슬도 본은 수 미터 밖에 있으므로, 이렇게 극단적인 경우에만 먼 본을 제외합니다.
            const double Farthest = Distances.Last();
            const bool bStray = Farthest > Distances[Middle] * 6.0 && Farthest > Unit->GetSimpleCollisionHalfHeight() * 6.0;
            const double Limit = bStray ? Distances[Middle] * 2.5 : Farthest;
            for (const FVector& Point : Points)
            {
                if (FVector::Dist(Point, Center) <= Limit) Bones += Point;
            }
        }
    }
    if (!Bones.IsValid || Bones.GetExtent().GetMax() < 5.0) return Asset->GetBounds().TransformBy(Mesh->GetComponentTransform()).GetBox();
    // Skin extends past the joints, most of all above the head joint.
    // 피부는 관절보다 바깥에 있으며 특히 머리 관절 위로 올라옵니다.
    return Bones.ExpandBy(Bones.GetExtent().GetMax() * 0.12 + 8.0);
}

void AMonsterReviewGameMode::CollectEntries()
{
    const FMotionCatalog Motions = LoadMotionCatalog();
    if (Motions.IsEmpty()) Notices.Add(TEXT("몬스터 검수 동작 표를 읽지 못했습니다."));
    for (TActorIterator<AUnitBase> It(GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(TargetTag)) continue;
        It->SetTeam(ETeam::Player);
        It->SetActorHiddenInGame(true);
        Targets.Add(*It);
    }
    if (Targets.Num() < 2) Notices.Add(TEXT("표적이 2개보다 적습니다. BuildMonsterReview.py -MonsterReviewOverwrite로 다시 배치하세요."));
    TArray<FRunMonsterDefinition> Catalog;
    if (!RunLevelDesign::LoadMonsterCatalog(Catalog))
    {
        Notices.Add(TEXT("MONSTER_STATS.csv를 읽지 못했습니다."));
        return;
    }
    TSet<FName> Placed;
    for (TActorIterator<AEnemyUnit> It(GetWorld()); It; ++It)
    {
        AEnemyUnit* Unit = *It;
        const FSoftClassPath Path(Unit->GetClass());
        const FRunMonsterDefinition* Definition = Catalog.FindByPredicate([&Path](const FRunMonsterDefinition& Row) { return Row.UnitClass == Path; });
        if (!Definition)
        {
            Notices.Add(FString::Printf(TEXT("몬스터 표에 없는 배치: %s"), *Unit->GetClass()->GetName()));
            continue;
        }
        Placed.Add(Definition->MonsterId);
        FMonsterReviewEntry& Entry = Entries.AddDefaulted_GetRef();
        Entry.Unit = Unit;
        Unit->SetTeam(ETeam::Enemy);
        Entry.MonsterId = Definition->MonsterId;
        if (const auto* List = Motions.Find(Entry.MonsterId)) Entry.Motions = *List;
        Entry.bDevelopment = Definition->Tags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Monster.Development"), false));
        Entry.Name = Definition->DisplayName.ToString() + (Definition->Weight <= 0.f ? TEXT(" (출전 제외)") : TEXT(""));
        Entry.TimeScale = CombatRoundRules::SkillTimeScale(Definition->Speed);
        TArray<TObjectPtr<USkillDefinitionDataAsset>> Assets;
        FText Error;
        if (!Definition->ResolveSkills(Assets, Error)) Entry.Issue = Error.ToString();
        for (const USkillDefinitionDataAsset* Asset : Assets)
        {
            FCombatRoundSkill Skill;
            if (Asset->ResolveRoundSkill(Skill, Error)) Entry.Skills.Add(MoveTemp(Skill));
            else Entry.Issue = Error.ToString();
        }
        if (Entry.Skills.IsEmpty() && Entry.Issue.IsEmpty()) Entry.Issue = TEXT("공격 스킬 없음");
        USkeletalMeshComponent* Mesh = Unit->GetMesh();
        // Keep hidden rows cheap while their montage clocks stay in step.
        // 보이지 않는 줄은 자세 계산을 생략하고 몽타주 시각만 진행합니다.
        Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickMontagesWhenNotRendered;
        const FBox Bounds = MeasureUnit(Unit);
        if (!Bounds.IsValid) Entry.Issue = TEXT("스켈레탈 메시 없음");
        Entry.Center = Bounds.IsValid ? Bounds.GetCenter() : Unit->GetActorLocation();
        Entry.Radius = FMath::Max(40.f, static_cast<float>(Bounds.GetExtent().GetMax()));
        Entry.TopZ = Entry.Center.Z + Bounds.GetExtent().Z;
    }
    AppendAssetMotions(Entries);
    // Follow the walking order of the authored layout so designers can rearrange the level freely.
    // 레벨 배치를 자유롭게 바꿀 수 있도록 실제로 놓인 줄 순서를 따릅니다.
    Entries.Sort([](const FMonsterReviewEntry& A, const FMonsterReviewEntry& B)
    {
        const FVector Left = A.Unit->GetActorLocation();
        const FVector Right = B.Unit->GetActorLocation();
        return FMath::IsNearlyEqual(Left.X, Right.X, 10.0) ? Left.Y < Right.Y : Left.X < Right.X;
    });
    for (const FRunMonsterDefinition& Definition : Catalog)
    {
        if (!Placed.Contains(Definition.MonsterId)) Notices.Add(FString::Printf(TEXT("레벨에 없는 몬스터: %s (%s)"), *Definition.DisplayName.ToString(), *Definition.MonsterId.ToString()));
    }
    for (const FString& Notice : Notices) UE_LOG(LogProjectA, Warning, TEXT("[MonsterReview] %s"), *Notice);
    UE_LOG(LogProjectA, Display, TEXT("[MonsterReview] 몬스터 %d종 준비"), Entries.Num());
}

void AMonsterReviewGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    AdvanceEffects(DeltaSeconds);
    for (FMonsterReviewEntry& Entry : Entries)
    {
        if (!IsValid(Entry.Unit)) continue;
        if (Entry.ActiveMotion())
        {
            // Scrub without firing asset pack notifies or launching gameplay effects.
            // 원본 팩의 노티파이나 전투 효과를 발동하지 않고 재생 위치만 갱신합니다.
            const float Elapsed = GetWorld()->GetTimeSeconds() - Entry.StartedAt;
            UAnimSingleNodeInstance* Player = Entry.Unit->GetMesh()->GetSingleNodeInstance();
            const UAnimSequenceBase* Animation = Entry.ActiveMotion()->Animation.Get();
            if (Entry.bMotionFailed || !Player || !Animation)
            {
                if (bCycleMotions && Elapsed >= 0.8f) PreviewMotion((Entry.MotionIndex + 1) % Entry.Motions.Num());
                continue;
            }
            const float Rate = FMath::IsNearlyZero(Animation->RateScale) ? 1.f : Animation->RateScale;
            const float Length = Animation->GetPlayLength();
            const float Position = FMath::Fmod(Elapsed * FMath::Abs(Rate), Length);
            Player->SetPosition(Rate < 0.f ? Length - Position : Position, false);
            if (bCycleMotions && Elapsed >= FMath::Max(Length / FMath::Abs(Rate), 0.8f)) PreviewMotion((Entry.MotionIndex + 1) % Entry.Motions.Num());
            continue;
        }
        if (Entry.Skills.IsEmpty()) continue;
        if (Entry.bCasting) AdvanceCast(Entry);
        // Show one effect at a time so its shape and end stay readable.
        // 이펙트의 모양과 끝을 알아볼 수 있도록 하나가 끝난 뒤 다음 공격을 시작합니다.
        else if (GetWorld()->GetTimeSeconds() >= Entry.NextCastAt && (!IsFocused(Entry) || EffectActors.IsEmpty())) StartCast(Entry);
    }
}

void AMonsterReviewGameMode::StartCast(FMonsterReviewEntry& Entry)
{
    if (SkillFilter == INDEX_NONE) Entry.SkillIndex = Entry.CastCount % Entry.Skills.Num();
    else Entry.SkillIndex = Entry.Skills.IsValidIndex(SkillFilter) ? SkillFilter : 0;
    const FCombatRoundSkill& Skill = Entry.Skills[Entry.SkillIndex];
    const double Now = GetWorld()->GetTimeSeconds();
    UAnimMontage* Montage = Entry.Unit->ResolveRoundCastMontage(Skill.CastMontage);
    ++Entry.CastCount;
    if (IsFocused(Entry)) PlaceTargets(Entry);
    // Match the coordinator's call exactly so the reviewer sees the timing used in battle.
    // 검수 화면의 타이밍이 실제 전투와 같도록 조정자와 같은 인자로 호출합니다.
    Entry.Unit->SetRoundCastMontage(Montage, false, UsesTimedStrikes(Skill) ? -1.f : Skill.WindupSeconds * Entry.TimeScale, Entry.TimeScale);
    if (!Entry.Unit->HasRoundCastMontageInstance())
    {
        Entry.Issue = FString::Printf(TEXT("%s: %s"), *Skill.Name.ToString(), Montage ? TEXT("공격 몽타주 재생 실패") : TEXT("공격 몽타주 없음"));
        UE_LOG(LogProjectA, Warning, TEXT("[MonsterReview] %s %s"), *Entry.MonsterId.ToString(), *Entry.Issue);
        Entry.NextCastAt = Now + 30.0;
        return;
    }
    Entry.StartedAt = Now;
    Entry.CastSeconds = Montage->GetPlayLength() * Entry.TimeScale / Montage->RateScale;
    Entry.bCasting = true;
    Entry.bReleased = UsesTimedStrikes(Skill);
}

void AMonsterReviewGameMode::AdvanceCast(FMonsterReviewEntry& Entry)
{
    const double Now = GetWorld()->GetTimeSeconds();
    const double Elapsed = Now - Entry.StartedAt;
    if (!Entry.bReleased && Elapsed >= Entry.Skills[Entry.SkillIndex].WindupSeconds * Entry.TimeScale)
    {
        Entry.bReleased = true;
        Entry.Unit->BeginRoundSpellRecovery(static_cast<float>(Elapsed));
        if (IsFocused(Entry)) ReleaseEffects(Entry);
    }
    const bool bFinished = !Entry.Unit->HasRoundCastMontageInstance();
    if (!bFinished && Elapsed < Entry.CastSeconds + 1.f) return;
    Entry.Unit->SetRoundCastMontage(nullptr);
    Entry.bCasting = false;
    Entry.NextCastAt = Now + RestSeconds;
}

void AMonsterReviewGameMode::SetSkillFilter(int32 Slot)
{
    bCycleMotions = false;
    if (Entries.IsValidIndex(FocusIndex)) RestoreAnimation(Entries[FocusIndex]);
    SkillFilter = Slot;
    ClearEffects();
    for (FMonsterReviewEntry& Entry : Entries)
    {
        if (!IsValid(Entry.Unit)) continue;
        Entry.Unit->SetRoundCastMontage(nullptr);
        Entry.bCasting = false;
        Entry.CastCount = 0;
        Entry.NextCastAt = GetWorld()->GetTimeSeconds() + 0.2;
    }
}

void AMonsterReviewGameMode::SetFocus(int32 Index)
{
    if (!Entries.IsValidIndex(Index) || !IsValid(Entries[Index].Unit)) return;
    bCycleMotions = false;
    if (Entries.IsValidIndex(FocusIndex)) RestoreAnimation(Entries[FocusIndex]);
    ClearEffects();
    FocusIndex = Index;
    FMonsterReviewEntry& Entry = Entries[Index];
    Entry.Unit->SetRoundCastMontage(nullptr);
    Entry.bCasting = false;
    Entry.CastCount = 0;
    Entry.EffectCasts = 0;
    Entry.EffectHits = 0;
    Entry.NextCastAt = GetWorld()->GetTimeSeconds() + 0.2;
    RefreshVisibility();
    // Load like a battle does so the first cast is not missing its effect.
    // 첫 공격부터 이펙트가 빠지지 않도록 전투와 같은 방식으로 미리 읽습니다.
    FText Error;
    if (!CombatSkillPresentation::Prepare(GetWorld(), Entry.Skills, PreparedAssets, Error)) Entry.Issue = Error.ToString();
}

void AMonsterReviewGameMode::PreviewMotion(int32 Index)
{
    if (!Entries.IsValidIndex(FocusIndex)) return;
    FMonsterReviewEntry& Entry = Entries[FocusIndex];
    if (!IsValid(Entry.Unit) || !Entry.Motions.IsValidIndex(Index)) return;
    USkeletalMeshComponent* Mesh = Entry.Unit->GetMesh();
    const FMonsterReviewMotion& Motion = Entry.Motions[Index];
    UAnimSequenceBase* Animation = Motion.Animation.LoadSynchronous();
    if (!Entry.ActiveMotion())
    {
        ClearEffects();
        Entry.Unit->SetRoundCastMontage(nullptr);
        Entry.bCasting = false;
    }
    Entry.MotionIndex = Index;
    Entry.StartedAt = GetWorld()->GetTimeSeconds();
    Entry.bMotionFailed = !Animation || !Mesh->GetSkeletalMeshAsset()
        || Animation->GetSkeleton() != Mesh->GetSkeletalMeshAsset()->GetSkeleton() || Animation->GetPlayLength() <= 0.f;
    if (!Entry.bMotionFailed)
    {
        Mesh->PlayAnimation(Animation, false);
        UAnimSingleNodeInstance* Player = Mesh->GetSingleNodeInstance();
        Entry.bMotionFailed = !Player || Player->GetCurrentAsset() != Animation;
        if (Player) Player->SetPlaying(false);
    }
    if (Entry.bMotionFailed)
    {
        UE_LOG(LogProjectA, Warning, TEXT("검수 동작 또는 골격 오류 %s"), *Motion.Animation.ToString());
        Mesh->SetAnimationMode(EAnimationMode::AnimationBlueprint);
    }
    if (AMonsterReviewController* Controller = Cast<AMonsterReviewController>(GetWorld()->GetFirstPlayerController()))
    {
        if (Controller->IsCameraFixed()) Controller->PlaceCamera();
    }
}

void AMonsterReviewGameMode::ToggleMotionCycle()
{
    if (!Entries.IsValidIndex(FocusIndex) || Entries[FocusIndex].Motions.IsEmpty()) return;
    bCycleMotions = !bCycleMotions;
    if (bCycleMotions && !Entries[FocusIndex].ActiveMotion()) PreviewMotion(0);
}

void AMonsterReviewGameMode::SetOthersVisible(bool bVisible)
{
    bOthersVisible = bVisible;
    RefreshVisibility();
}

void AMonsterReviewGameMode::RefreshVisibility()
{
    for (const FMonsterReviewEntry& Entry : Entries)
    {
        if (IsValid(Entry.Unit)) Entry.Unit->SetActorHiddenInGame(FocusIndex != INDEX_NONE && !bOthersVisible && !IsFocused(Entry));
    }
}

void AMonsterReviewGameMode::PlaceTargets(const FMonsterReviewEntry& Entry)
{
    const FCombatRoundSkill& Skill = Entry.Skills[Entry.SkillIndex];
    const FVector Forward = Entry.Unit->GetActorForwardVector().GetSafeNormal2D();
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
    const FVector Origin = Entry.Unit->GetActorLocation();
    const double Ground = Origin.Z - Entry.Unit->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    for (int32 Index = 0; Index < Targets.Num(); ++Index)
    {
        AUnitBase* Target = Targets[Index];
        if (!IsValid(Target)) continue;
        FVector Location = Origin + Forward * Entry.TargetDistance();
        if (Index > 0) Location -= Side * FMath::Min(200.f, Skill.Chain.JumpDistance * 0.7f);
        Location.Z = Ground + Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        Target->SetActorLocationAndRotation(Location, (-Forward).Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
        // Plain melee attacks have no effect to aim, and a dummy at arm's length would cover the monster.
        // 이펙트가 없는 근접 공격은 표적이 몬스터를 가리므로 표시하지 않습니다.
        const bool bUsed = FMonsterReviewEntry::UsesEffects(Skill) && (Index == 0 || Skill.Chain.MaxTargets > 1);
        Target->SetActorHiddenInGame(!bUsed);
        Target->SetActorEnableCollision(bUsed);
    }
}

void AMonsterReviewGameMode::ReleaseEffects(FMonsterReviewEntry& Entry)
{
    const FCombatRoundSkill& Skill = Entry.Skills[Entry.SkillIndex];
    if (!FMonsterReviewEntry::UsesEffects(Skill) || Targets.IsEmpty() || !IsValid(Targets[0])) return;
    TArray<FCombatRoundUnitView> Units;
    const auto AddUnit = [&Units](AUnitBase* Unit, bool bEnemy)
    {
        FCombatRoundUnitView& View = Units.AddDefaulted_GetRef();
        View.UnitId = Units.Num();
        View.Unit = Unit;
        View.bEnemy = bEnemy;
    };
    AddUnit(Entry.Unit, true);
    for (AUnitBase* Target : Targets)
    {
        if (IsValid(Target) && !Target->IsHidden()) AddUnit(Target, false);
    }
    CombatSkillExecution::FReleaseContext Context;
    Context.Owner = this;
    Context.Source = Entry.Unit;
    Context.Target = Targets[0];
    Context.AimLocation = Targets[0]->GetActorLocation();
    Context.PresentationTime = GetWorld()->GetTimeSeconds();
    // Reuse the battle's release; hits are only counted, so nobody loses HP.
    // 실제 전투의 발동 함수를 그대로 쓰되 적중은 횟수만 세어 체력이 줄지 않습니다.
    const int32 Index = FocusIndex;
    const CombatSkillExecution::FReleaseResult Result = CombatSkillExecution::Release(Context, Units, Skill, [](AUnitBase*) {}, [this, Index](ACombatRoundProjectile* Projectile)
    {
        RegisterProjectile(Projectile, Index);
    }, [this, Index](ACombatSkillEffectActor* Effect)
    {
        Effects.Add(Effect);
        EffectActors.Add(Effect);
        Effect->OnImpact.AddWeakLambda(this, [this, Index](AUnitBase*, AUnitBase*, float) { ++Entries[Index].EffectHits; });
    });
    ++Entry.EffectCasts;
    if (Result.bSucceeded) return;
    Entry.Issue = FString::Printf(TEXT("%s: %s"), *Skill.Name.ToString(), *Result.Status.ToString());
    UE_LOG(LogProjectA, Warning, TEXT("[MonsterReview] %s %s"), *Entry.MonsterId.ToString(), *Entry.Issue);
}

void AMonsterReviewGameMode::RegisterProjectile(ACombatRoundProjectile* Projectile, int32 Index)
{
    Projectiles.Add(Projectile);
    EffectActors.Add(Projectile);
    Projectile->OnImpact.AddWeakLambda(this, [this, Index](AUnitBase*, AUnitBase*, float) { ++Entries[Index].EffectHits; });
    Projectile->OnBranch.AddWeakLambda(this, [this, Index](ACombatRoundProjectile* Child) { RegisterProjectile(Child, Index); });
}

void AMonsterReviewGameMode::AdvanceEffects(float DeltaSeconds)
{
    const double Now = GetWorld()->GetTimeSeconds();
    const TArray<TObjectPtr<ACombatRoundProjectile>> Flying = Projectiles;
    for (ACombatRoundProjectile* Projectile : Flying)
    {
        if (IsValid(Projectile) && !Projectile->HasResolved()) Projectile->AdvanceProjectile(DeltaSeconds, Now);
    }
    const TArray<TObjectPtr<ACombatSkillEffectActor>> Active = Effects;
    for (ACombatSkillEffectActor* Effect : Active)
    {
        if (IsValid(Effect) && !Effect->HasResolved()) Effect->AdvanceEffect(DeltaSeconds, Now);
    }
    Projectiles.RemoveAll([](const ACombatRoundProjectile* Projectile) { return !IsValid(Projectile) || Projectile->HasResolved(); });
    Effects.RemoveAll([](const ACombatSkillEffectActor* Effect) { return !IsValid(Effect) || Effect->HasResolved(); });
    EffectActors.RemoveAll([](const TWeakObjectPtr<AActor>& Actor) { return !Actor.IsValid(); });
}

void AMonsterReviewGameMode::ClearEffects()
{
    const TArray<TWeakObjectPtr<AActor>> Pending = MoveTemp(EffectActors);
    EffectActors.Reset();
    Projectiles.Reset();
    Effects.Reset();
    for (const TWeakObjectPtr<AActor>& Actor : Pending)
    {
        if (Actor.IsValid()) Actor->Destroy();
    }
    for (AUnitBase* Target : Targets)
    {
        if (IsValid(Target)) Target->SetActorHiddenInGame(true);
    }
}

void AMonsterReviewController::BeginPlay()
{
    Super::BeginPlay();
    SetInputMode(FInputModeGameOnly());
}

void AMonsterReviewController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);
    // Slow playback must not slow the camera.
    // 느리게 재생해도 카메라 이동은 느려지지 않습니다.
    if (USpectatorPawnMovement* Movement = GetPawn() ? Cast<USpectatorPawnMovement>(GetPawn()->GetMovementComponent()) : nullptr) Movement->bIgnoreTimeDilation = true;
    if (GetPawn()) GetPawn()->SetActorEnableCollision(false);
}

void AMonsterReviewController::SetupInputComponent()
{
    Super::SetupInputComponent();
    const auto Bind = [this](const FKey& Key, TFunction<void()> Action)
    {
        FInputKeyBinding Binding(FInputChord(Key), IE_Pressed);
        Binding.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(this, MoveTemp(Action));
        InputComponent->KeyBindings.Add(MoveTemp(Binding));
    };
    Bind(EKeys::N, [this] { Step(1); });
    Bind(EKeys::B, [this] { Step(-1); });
    Bind(EKeys::M, [this] { StepMotion(1); });
    Bind(EKeys::J, [this] { StepMotion(-1); });
    Bind(EKeys::LeftBracket, [this] { StepMotion(-1, true); });
    Bind(EKeys::RightBracket, [this] { StepMotion(1, true); });
    Bind(EKeys::K, [this]
    {
        if (AMonsterReviewGameMode* Mode = GetWorld()->GetAuthGameMode<AMonsterReviewGameMode>()) Mode->ToggleMotionCycle();
    });
    const FKey Rows[] = {EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
    static_assert(UE_ARRAY_COUNT(Rows) == MotionPageSize);
    for (int32 Row = 0; Row < MotionPageSize; ++Row) Bind(Rows[Row], [this, Row] { SelectMotion(Row); });
    Bind(EKeys::PageDown, [this] { Step(PageStep); });
    Bind(EKeys::PageUp, [this] { Step(-PageStep); });
    Bind(EKeys::LeftMouseButton, [this] { FocusUnderCrosshair(); });
    Bind(EKeys::One, [this] { SetSkillFilter(0); });
    Bind(EKeys::Two, [this] { SetSkillFilter(1); });
    Bind(EKeys::Zero, [this] { SetSkillFilter(INDEX_NONE); });
    Bind(EKeys::Hyphen, [this] { ChangeSpeed(-1); });
    Bind(EKeys::Equals, [this] { ChangeSpeed(1); });
    Bind(EKeys::MouseScrollUp, [this] { OnWheel(true); });
    Bind(EKeys::MouseScrollDown, [this] { OnWheel(false); });
    Bind(EKeys::F, [this] { SetCameraFixed(true); });
    Bind(EKeys::G, [this] { SetCameraFixed(false); });
    Bind(EKeys::T, [this] { ToggleOthers(); });
    Bind(EKeys::H, [this] { bHelpVisible = !bHelpVisible; });
}

void AMonsterReviewController::Step(int32 Offset)
{
    const AMonsterReviewGameMode* Mode = GetWorld()->GetAuthGameMode<AMonsterReviewGameMode>();
    const int32 Count = Mode ? Mode->GetEntries().Num() : 0;
    if (Count == 0) return;
    const int32 Next = FocusedIndex == INDEX_NONE ? 0 : FocusedIndex + Offset;
    FocusEntry((Next % Count + Count) % Count);
}

void AMonsterReviewController::StepMotion(int32 Offset, bool bPage)
{
    AMonsterReviewGameMode* Mode = GetWorld()->GetAuthGameMode<AMonsterReviewGameMode>();
    if (!Mode) return;
    const auto& Entries = Mode->GetEntries();
    if (FocusedIndex == INDEX_NONE) FocusEntry(Entries.IndexOfByPredicate([](const FMonsterReviewEntry& Entry) { return !Entry.Motions.IsEmpty(); }));
    if (!Entries.IsValidIndex(FocusedIndex)) return;
    const FMonsterReviewEntry& Entry = Entries[FocusedIndex];
    const int32 Count = Entry.Motions.Num();
    if (Count == 0) return;
    if (bPage)
    {
        const int32 Pages = FMath::DivideAndRoundUp(Count, MotionPageSize);
        const int32 Page = Entry.ActiveMotion() ? Entry.MotionIndex / MotionPageSize : 0;
        Mode->PreviewMotion(((Page + Offset + Pages) % Pages) * MotionPageSize);
        return;
    }
    const int32 Current = Entry.ActiveMotion() ? Entry.MotionIndex : (Offset > 0 ? -1 : 0);
    Mode->PreviewMotion((Current + Offset + Count) % Count);
}

void AMonsterReviewController::SelectMotion(int32 Row)
{
    AMonsterReviewGameMode* Mode = GetWorld()->GetAuthGameMode<AMonsterReviewGameMode>();
    if (!Mode || !Mode->GetEntries().IsValidIndex(FocusedIndex)) return;
    const int32 Current = FMath::Max(Mode->GetEntries()[FocusedIndex].MotionIndex, 0);
    Mode->PreviewMotion(Current / MotionPageSize * MotionPageSize + Row);
}

void AMonsterReviewController::FocusEntry(int32 Index)
{
    AMonsterReviewGameMode* Mode = GetWorld()->GetAuthGameMode<AMonsterReviewGameMode>();
    if (!Mode || !Mode->GetEntries().IsValidIndex(Index) || !IsValid(Mode->GetEntries()[Index].Unit)) return;
    FocusedIndex = Index;
    Zoom = 1.f;
    Mode->SetFocus(Index);
    PlaceCamera();
    SetCameraFixed(bFixedCamera);
}

void AMonsterReviewController::PlaceCamera()
{
    const AMonsterReviewGameMode* Mode = GetWorld()->GetAuthGameMode<AMonsterReviewGameMode>();
    if (!Mode || !Mode->GetEntries().IsValidIndex(FocusedIndex) || !GetPawn()) return;
    const FMonsterReviewEntry& Entry = Mode->GetEntries()[FocusedIndex];
    if (!IsValid(Entry.Unit)) return;
    // Look from the front quarter, slightly above, with room for the attack to reach out.
    // 공격 동작이 화면을 벗어나지 않도록 여유를 두고 앞쪽 비스듬한 위에서 봅니다.
    FVector LookAt = Entry.Center;
    float Distance = Entry.Radius * 2.2f + 110.f;
    float Yaw = 30.f;
    const FMonsterReviewMotion* Motion = Entry.ActiveMotion();
    if (Motion && Motion->CameraDistance > 0.f)
    {
        LookAt = Entry.Unit->GetActorLocation() + FVector::UpVector * (Motion->Height - Entry.Unit->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
        Distance = Motion->CameraDistance;
        Yaw = Motion->Yaw;
    }
    else if (!Motion && Entry.UsesEffects())
    {
        // Stand to the side so the monster, the flight path and the target all fit; zooming in returns to the monster.
        // 몬스터·날아가는 길·표적이 함께 보이도록 옆에서 보며 확대하면 몬스터 쪽으로 다가갑니다.
        const float Half = Entry.TargetDistance() * 0.5f;
        LookAt += Entry.Unit->GetActorForwardVector().GetSafeNormal2D() * Half * FMath::Min(Zoom, 1.f);
        Distance = (Half + FMath::Max(Entry.Radius, 90.f)) + 40.f;
        Yaw = 65.f;
    }
    const FVector Direction = (Entry.Unit->GetActorRotation() + FRotator(0.f, Yaw, 0.f)).Vector() + FVector(0.f, 0.f, 0.25f);
    const FVector Eye = LookAt + Direction.GetSafeNormal() * Distance * Zoom;
    GetPawn()->SetActorLocation(Eye, false, nullptr, ETeleportType::TeleportPhysics);
    SetControlRotation((LookAt - Eye).Rotation());
}

void AMonsterReviewController::SetCameraFixed(bool bFixed)
{
    // Selecting the first monster gives the fixed camera something to hold.
    // 선택한 몬스터가 없으면 첫 몬스터를 골라 고정합니다.
    const bool bWasFixed = bFixedCamera;
    bFixedCamera = bFixed;
    if (bFixed && FocusedIndex == INDEX_NONE)
    {
        Step(1);
        return;
    }
    if (bFixed && !bWasFixed) PlaceCamera();
    ResetIgnoreInputFlags();
    SetIgnoreMoveInput(bFixed);
    SetIgnoreLookInput(bFixed);
    if (bFixed && GetPawn() && GetPawn()->GetMovementComponent()) GetPawn()->GetMovementComponent()->StopMovementImmediately();
}

void AMonsterReviewController::ToggleOthers()
{
    if (AMonsterReviewGameMode* Mode = GetWorld()->GetAuthGameMode<AMonsterReviewGameMode>()) Mode->SetOthersVisible(!Mode->AreOthersVisible());
}

void AMonsterReviewController::FocusUnderCrosshair()
{
    const AMonsterReviewGameMode* Mode = GetWorld()->GetAuthGameMode<AMonsterReviewGameMode>();
    if (!Mode) return;
    FVector Eye;
    FRotator View;
    GetPlayerViewPoint(Eye, View);
    int32 Best = INDEX_NONE;
    double BestDistance = TNumericLimits<double>::Max();
    for (int32 Index = 0; Index < Mode->GetEntries().Num(); ++Index)
    {
        const FMonsterReviewEntry& Entry = Mode->GetEntries()[Index];
        if (!IsValid(Entry.Unit) || Entry.Unit->IsHidden()) continue;
        const double Along = (Entry.Center - Eye) | View.Vector();
        if (Along <= 0.0 || Along >= BestDistance) continue;
        if (FMath::PointDistToLine(Entry.Center, View.Vector(), Eye) > Entry.Radius) continue;
        Best = Index;
        BestDistance = Along;
    }
    if (Best != INDEX_NONE) FocusEntry(Best);
}

void AMonsterReviewController::ChangeSpeed(int32 Direction)
{
    int32 Index = UE_ARRAY_COUNT(PlaybackSpeeds) - 1;
    while (Index > 0 && PlaybackSpeeds[Index] > PlaybackSpeed + UE_KINDA_SMALL_NUMBER) --Index;
    PlaybackSpeed = PlaybackSpeeds[FMath::Clamp(Index + Direction, 0, static_cast<int32>(UE_ARRAY_COUNT(PlaybackSpeeds)) - 1)];
    UGameplayStatics::SetGlobalTimeDilation(this, PlaybackSpeed);
}

void AMonsterReviewController::OnWheel(bool bUp)
{
    if (IsCameraFixed())
    {
        Zoom = FMath::Clamp(Zoom * (bUp ? 0.85f : 1.f / 0.85f), 0.3f, 2.5f);
        PlaceCamera();
        return;
    }
    const float Scale = bUp ? 1.25f : 0.8f;
    UFloatingPawnMovement* Movement = GetPawn() ? Cast<UFloatingPawnMovement>(GetPawn()->GetMovementComponent()) : nullptr;
    if (!Movement) return;
    Movement->MaxSpeed = FMath::Clamp(Movement->MaxSpeed * Scale, 200.f, 8000.f);
    Movement->Acceleration = Movement->MaxSpeed * 4.f;
    Movement->Deceleration = Movement->MaxSpeed * 8.f;
}

void AMonsterReviewController::SetSkillFilter(int32 Slot)
{
    AMonsterReviewGameMode* Mode = GetWorld()->GetAuthGameMode<AMonsterReviewGameMode>();
    if (!Mode) return;
    const bool bPreview = Mode->GetEntries().IsValidIndex(FocusedIndex) && Mode->GetEntries()[FocusedIndex].ActiveMotion();
    Mode->SetSkillFilter(Slot);
    if (bPreview && IsCameraFixed()) PlaceCamera();
}

AMonsterReviewHUD::AMonsterReviewHUD()
{
    static ConstructorHelpers::FObjectFinder<UFont> Font(TEXT("/Game/User_JeHoon/UI/MainMenu/NanumMyeongjoExtraBold_Font.NanumMyeongjoExtraBold_Font"));
    LabelFont = Font.Object;
}

bool AMonsterReviewHUD::DrawLabel(const TArray<FLine>& Lines, FVector2D Anchor, bool bCentered, TArray<FBox2D>& Occupied)
{
    const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
    TArray<FVector2D> Sizes;
    FVector2D Total = FVector2D::ZeroVector;
    for (const FLine& Line : Lines)
    {
        const FVector2D Size(Measure->Measure(Line.Text, FSlateFontInfo(LabelFont, Line.Size)));
        Sizes.Add(Size);
        Total.X = FMath::Max(Total.X, Size.X);
        Total.Y += Size.Y;
    }
    // Overhead labels grow upward from the anchor; panels grow downward.
    // 머리 위 이름표는 기준점에서 위로, 안내 패널은 아래로 펼칩니다.
    FVector2D Position = bCentered ? Anchor - FVector2D(Total.X * 0.5, Total.Y) : Anchor;
    const FBox2D Box(Position - FVector2D(8.0, 4.0), Position + Total + FVector2D(8.0, 4.0));
    if (Occupied.ContainsByPredicate([&Box](const FBox2D& Other) { return Other.Intersect(Box); })) return false;
    Occupied.Add(Box);
    DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), Position.X - 8.f, Position.Y - 4.f, Total.X + 16.f, Total.Y + 8.f);
    for (int32 Index = 0; Index < Lines.Num(); ++Index)
    {
        const double X = bCentered ? Position.X + (Total.X - Sizes[Index].X) * 0.5 : Position.X;
        FCanvasTextItem Item(FVector2D(X, Position.Y), FText::FromString(Lines[Index].Text), FSlateFontInfo(LabelFont, Lines[Index].Size), Lines[Index].Color);
        Item.EnableShadow(FLinearColor::Black);
        Canvas->DrawItem(Item);
        Position.Y += Sizes[Index].Y;
    }
    return true;
}

void AMonsterReviewHUD::DrawHUD()
{
    Super::DrawHUD();
    const AMonsterReviewGameMode* Mode = GetWorld()->GetAuthGameMode<AMonsterReviewGameMode>();
    const AMonsterReviewController* Controller = Cast<AMonsterReviewController>(PlayerOwner);
    if (!Mode || !Controller || !Canvas || !LabelFont) return;
    const FLinearColor Active(1.f, 0.75f, 0.15f);
    const FLinearColor Idle(0.6f, 0.6f, 0.6f);
    const FLinearColor Error(1.f, 0.25f, 0.2f);
    const TArray<FMonsterReviewEntry>& Entries = Mode->GetEntries();
    FVector Eye;
    FRotator View;
    Controller->GetPlayerViewPoint(Eye, View);
    TArray<TPair<double, int32>> Visible;
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        if (!IsValid(Entries[Index].Unit) || Entries[Index].Unit->IsHidden()) continue;
        const FVector Offset = Entries[Index].Center - Eye;
        const bool bNear = Offset.Size() < LabelDistance + Entries[Index].Radius;
        if (bNear && (Offset | View.Vector()) > 0.0) Visible.Emplace(Offset.Size(), Index);
    }
    TArray<FBox2D> Occupied;
    TArray<FLine> Panel;
    const FMonsterReviewMotion* Motion = Entries.IsValidIndex(Controller->GetFocusedIndex()) ? Entries[Controller->GetFocusedIndex()].ActiveMotion() : nullptr;
    if (Entries.IsValidIndex(Controller->GetFocusedIndex()))
    {
        const FMonsterReviewEntry& Entry = Entries[Controller->GetFocusedIndex()];
        Panel.Add({FString::Printf(TEXT("%d / %d  %s  (%s)"), Controller->GetFocusedIndex() + 1, Entries.Num(), *Entry.Name, *Entry.MonsterId.ToString()), FLinearColor::White, 16});
        if (Motion)
        {
            const int32 Page = Entry.MotionIndex / MotionPageSize;
            const int32 Pages = FMath::DivideAndRoundUp(Entry.Motions.Num(), MotionPageSize);
            Panel.Add({FString::Printf(TEXT("동작 %d / %d    [ ] 페이지 %d / %d    0 전투 스킬 복귀"), Entry.MotionIndex + 1, Entry.Motions.Num(), Page + 1, Pages), FLinearColor::White});
            for (int32 Row = 0; Row < MotionPageSize; ++Row)
            {
                const int32 Index = Page * MotionPageSize + Row;
                if (!Entry.Motions.IsValidIndex(Index)) break;
                const bool bSelected = Index == Entry.MotionIndex;
                Panel.Add({FString::Printf(TEXT("%d. %s"), Row + 3, *Entry.Motions[Index].Label), bSelected ? Active : Idle, 13});
            }
        }
        for (int32 Slot = 0; !Motion && Slot < Entry.Skills.Num(); ++Slot)
        {
            const FCombatRoundSkill& Skill = Entry.Skills[Slot];
            const UAnimMontage* Montage = IsValid(Entry.Unit) ? Entry.Unit->ResolveRoundCastMontage(Skill.CastMontage) : nullptr;
            const FString Text = FString::Printf(TEXT("%d. %s · %s · %s · 선딜 %.2f초 · 전체 %.2f초"), Slot + 1, *Skill.Name.ToString(), Montage ? *Montage->GetName() : TEXT("몽타주 없음"),
                Skill.Kind == ECombatRoundSkillKind::Projectile ? TEXT("투사체") : (Skill.bUseEffectCollision ? TEXT("범위 이펙트") : TEXT("근접(이펙트 없음)")),
                Skill.WindupSeconds * Entry.TimeScale, Montage ? Montage->GetPlayLength() * Entry.TimeScale / FMath::Max(Montage->RateScale, UE_KINDA_SMALL_NUMBER) : 0.f);
            Panel.Add({Text, Entry.bCasting && Slot == Entry.SkillIndex ? Active : Idle, 13});
        }
        if (!Entry.Motions.IsEmpty())
        {
            const TCHAR* Cycle = Mode->IsCyclingMotions() ? TEXT("K 한 동작 반복") : TEXT("K 연속 재생");
            Panel.Add({FString::Printf(TEXT("같은 골격의 동작 %d개    J 이전 · M 다음    3~9 선택    %s"), Entry.Motions.Num(), Cycle), FLinearColor::White, 13});
        }
        else Panel.Add({TEXT("추가 동작 없음"), Idle, 13});
        if (Entry.bMotionFailed) Panel.Add({TEXT("동작을 재생할 수 없습니다. J / M으로 다른 동작을 선택하세요."), Error, 13});
        if (!Entry.Issue.IsEmpty()) Panel.Add({Entry.Issue, Error, 13});
    }
    else Panel.Add({FString::Printf(TEXT("몬스터 %d종 · N을 누르면 첫 몬스터부터 봅니다"), Entries.Num()), FLinearColor::White, 16});
    DrawLabel(Panel, FVector2D(24.0, Canvas->ClipY - 32.0 - 26.0 * Panel.Num()), false, Occupied);

    TArray<FLine> Help;
    const FString Filter = Mode->GetSkillFilter() == INDEX_NONE ? TEXT("스킬 번갈아") : (Mode->GetSkillFilter() == 0 ? TEXT("기본 공격만") : TEXT("마법만"));
    const TCHAR* Camera = Controller->IsCameraFixed() ? TEXT("고정 카메라") : TEXT("자유 카메라");
    const TCHAR* Playback = Mode->IsCyclingMotions() ? TEXT("동작 연속 재생") : TEXT("동작 반복");
    Help.Add({FString::Printf(TEXT("%s · 재생 %.2g배 · %s · H 도움말"), Camera, Controller->GetPlaybackSpeed(), Motion ? Playback : *Filter), FLinearColor::White, 13});
    if (Controller->IsHelpVisible())
    {
        Help.Add({TEXT("N / B  다음·이전 몬스터    PageDown / PageUp  10마리씩"), Idle, 12});
        Help.Add({TEXT("F  고정 카메라    G  자유 카메라    T  다른 몬스터 보이기·숨기기"), Idle, 12});
        Help.Add({TEXT("마우스 왼쪽  화면 가운데 몬스터 선택"), Idle, 12});
        Help.Add({TEXT("자유: WASD·E/Q 이동, 휠 이동 속도    고정: 휠 확대·축소"), Idle, 12});
        Help.Add({TEXT("1 기본 공격    2 마법    0 번갈아    - / =  느리게·빠르게"), Idle, 12});
        Help.Add({TEXT("M / J  동작 목록    [ / ]  페이지    3~9  동작 선택    K  연속 재생"), Idle, 12});
    }
    int32 Remaining = 6;
    for (const FString& Notice : Mode->GetNotices())
    {
        if (Remaining-- == 0) break;
        Help.Add({Notice, Error, 12});
    }
    DrawLabel(Help, FVector2D(24.0, 24.0), false, Occupied);

    // The panels and the closest monsters claim their space first; covered labels appear when approached.
    // 안내 패널과 가까운 몬스터가 먼저 자리를 차지하며 가려진 이름표는 다가가면 나타납니다.
    Visible.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
    for (const TPair<double, int32>& Item : Visible)
    {
        if (Motion && Item.Value == Controller->GetFocusedIndex()) continue;
        const FMonsterReviewEntry& Entry = Entries[Item.Value];
        const FVector Screen = Canvas->Project(FVector(Entry.Center.X, Entry.Center.Y, Entry.TopZ + 25.f));
        if (Screen.Z <= 0.f || Screen.X < 0.f || Screen.X > Canvas->ClipX || Screen.Y > Canvas->ClipY) continue;
        const float Near = 1.f - FMath::Clamp(static_cast<float>(Item.Key - Entry.Radius) / LabelDistance, 0.f, 1.f);
        const int32 Size = FMath::RoundToInt32(FMath::Lerp(7.f, 17.f, Near * Near));
        TArray<FLine> Lines;
        Lines.Add({Entry.Name, FLinearColor::White, Size + 2});
        for (int32 Slot = 0; Slot < Entry.Skills.Num(); ++Slot)
        {
            const bool bPlaying = Entry.bCasting && Slot == Entry.SkillIndex;
            Lines.Add({(bPlaying ? TEXT("▶ ") : TEXT("")) + Entry.Skills[Slot].Name.ToString(), bPlaying ? Active : Idle, Size});
        }
        if (!Entry.Issue.IsEmpty()) Lines.Add({Entry.Issue, Error, Size});
        // Keep tall monsters' labels on screen when the camera is close.
        // 가까이서 볼 때 큰 몬스터의 이름표가 화면 위로 벗어나지 않게 합니다.
        const float MinimumY = (Size + 6) * 1.6f * Lines.Num();
        DrawLabel(Lines, FVector2D(Screen.X, FMath::Max(static_cast<float>(Screen.Y), MinimumY)), true, Occupied);
    }
}
