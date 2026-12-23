#include "Game/GameModes/MonsterReviewGameMode.h"

#include "Animation/AnimMontage.h"
#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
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
#include "ProjectA.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "UObject/ConstructorHelpers.h"
#include "Unit/EnemyUnit.h"

namespace
{
    constexpr float RestSeconds = 0.8f;
    constexpr float LabelDistance = 5000.f;
    constexpr int32 PageStep = 10;
    constexpr float PlaybackSpeeds[] = {0.1f, 0.25f, 0.5f, 1.f};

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
        Entry.MonsterId = Definition->MonsterId;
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
    for (FMonsterReviewEntry& Entry : Entries)
    {
        if (!IsValid(Entry.Unit) || Entry.Skills.IsEmpty()) continue;
        if (Entry.bCasting) AdvanceCast(Entry);
        else if (GetWorld()->GetTimeSeconds() >= Entry.NextCastAt) StartCast(Entry);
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
    }
    const bool bFinished = !Entry.Unit->HasRoundCastMontageInstance();
    if (!bFinished && Elapsed < Entry.CastSeconds + 1.f) return;
    Entry.Unit->SetRoundCastMontage(nullptr);
    Entry.bCasting = false;
    Entry.NextCastAt = Now + RestSeconds;
}

void AMonsterReviewGameMode::SetSkillFilter(int32 Slot)
{
    SkillFilter = Slot;
    for (FMonsterReviewEntry& Entry : Entries)
    {
        if (!IsValid(Entry.Unit)) continue;
        Entry.Unit->SetRoundCastMontage(nullptr);
        Entry.bCasting = false;
        Entry.CastCount = 0;
        Entry.NextCastAt = GetWorld()->GetTimeSeconds() + 0.2;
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
    Bind(EKeys::PageDown, [this] { Step(PageStep); });
    Bind(EKeys::PageUp, [this] { Step(-PageStep); });
    Bind(EKeys::LeftMouseButton, [this] { FocusUnderCrosshair(); });
    Bind(EKeys::One, [this] { SetSkillFilter(0); });
    Bind(EKeys::Two, [this] { SetSkillFilter(1); });
    Bind(EKeys::Zero, [this] { SetSkillFilter(INDEX_NONE); });
    Bind(EKeys::Hyphen, [this] { ChangeSpeed(-1); });
    Bind(EKeys::Equals, [this] { ChangeSpeed(1); });
    Bind(EKeys::MouseScrollUp, [this] { ChangeFlySpeed(1.25f); });
    Bind(EKeys::MouseScrollDown, [this] { ChangeFlySpeed(0.8f); });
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

void AMonsterReviewController::FocusEntry(int32 Index)
{
    const AMonsterReviewGameMode* Mode = GetWorld()->GetAuthGameMode<AMonsterReviewGameMode>();
    if (!Mode || !Mode->GetEntries().IsValidIndex(Index) || !GetPawn()) return;
    const FMonsterReviewEntry& Entry = Mode->GetEntries()[Index];
    if (!IsValid(Entry.Unit)) return;
    FocusedIndex = Index;
    // Look from the front quarter, slightly above, with room for the attack to reach out.
    // 공격 동작이 화면을 벗어나지 않도록 여유를 두고 앞쪽 비스듬한 위에서 봅니다.
    const FVector Direction = (Entry.Unit->GetActorRotation() + FRotator(0.f, 30.f, 0.f)).Vector() + FVector(0.f, 0.f, 0.25f);
    const FVector Eye = Entry.Center + Direction.GetSafeNormal() * (Entry.Radius * 2.2f + 110.f);
    GetPawn()->SetActorLocation(Eye, false, nullptr, ETeleportType::TeleportPhysics);
    SetControlRotation((Entry.Center - Eye).Rotation());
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

void AMonsterReviewController::ChangeFlySpeed(float Scale)
{
    UFloatingPawnMovement* Movement = GetPawn() ? Cast<UFloatingPawnMovement>(GetPawn()->GetMovementComponent()) : nullptr;
    if (!Movement) return;
    Movement->MaxSpeed = FMath::Clamp(Movement->MaxSpeed * Scale, 200.f, 8000.f);
    Movement->Acceleration = Movement->MaxSpeed * 4.f;
    Movement->Deceleration = Movement->MaxSpeed * 8.f;
}

void AMonsterReviewController::SetSkillFilter(int32 Slot)
{
    if (AMonsterReviewGameMode* Mode = GetWorld()->GetAuthGameMode<AMonsterReviewGameMode>()) Mode->SetSkillFilter(Slot);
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
        if (!IsValid(Entries[Index].Unit)) continue;
        const FVector Offset = Entries[Index].Center - Eye;
        const bool bNear = Offset.Size() < LabelDistance + Entries[Index].Radius;
        if (bNear && (Offset | View.Vector()) > 0.0) Visible.Emplace(Offset.Size(), Index);
    }
    TArray<FBox2D> Occupied;
    TArray<FLine> Panel;
    if (Entries.IsValidIndex(Controller->GetFocusedIndex()))
    {
        const FMonsterReviewEntry& Entry = Entries[Controller->GetFocusedIndex()];
        Panel.Add({FString::Printf(TEXT("%d / %d  %s  (%s)"), Controller->GetFocusedIndex() + 1, Entries.Num(), *Entry.Name, *Entry.MonsterId.ToString()), FLinearColor::White, 16});
        for (int32 Slot = 0; Slot < Entry.Skills.Num(); ++Slot)
        {
            const FCombatRoundSkill& Skill = Entry.Skills[Slot];
            const UAnimMontage* Montage = IsValid(Entry.Unit) ? Entry.Unit->ResolveRoundCastMontage(Skill.CastMontage) : nullptr;
            const FString Text = FString::Printf(TEXT("%d. %s · %s · 선딜 %.2f초 · 전체 %.2f초"), Slot + 1, *Skill.Name.ToString(), Montage ? *Montage->GetName() : TEXT("몽타주 없음"),
                Skill.WindupSeconds * Entry.TimeScale, Montage ? Montage->GetPlayLength() * Entry.TimeScale / FMath::Max(Montage->RateScale, UE_KINDA_SMALL_NUMBER) : 0.f);
            Panel.Add({Text, Entry.bCasting && Slot == Entry.SkillIndex ? Active : Idle, 13});
        }
        if (!Entry.Issue.IsEmpty()) Panel.Add({Entry.Issue, Error, 13});
    }
    else Panel.Add({FString::Printf(TEXT("몬스터 %d종 · N을 누르면 첫 몬스터부터 봅니다"), Entries.Num()), FLinearColor::White, 16});
    DrawLabel(Panel, FVector2D(24.0, Canvas->ClipY - 32.0 - 26.0 * Panel.Num()), false, Occupied);

    TArray<FLine> Help;
    const FString Filter = Mode->GetSkillFilter() == INDEX_NONE ? TEXT("번갈아") : (Mode->GetSkillFilter() == 0 ? TEXT("기본 공격만") : TEXT("마법만"));
    Help.Add({FString::Printf(TEXT("재생 %.2g배 · 스킬 %s · H 도움말"), Controller->GetPlaybackSpeed(), *Filter), FLinearColor::White, 13});
    if (Controller->IsHelpVisible())
    {
        Help.Add({TEXT("N / B  다음·이전 몬스터    PageDown / PageUp  10마리씩"), Idle, 12});
        Help.Add({TEXT("마우스 왼쪽  화면 가운데 몬스터 선택"), Idle, 12});
        Help.Add({TEXT("WASD·E/Q  이동·상승/하강    휠  이동 속도"), Idle, 12});
        Help.Add({TEXT("1 기본 공격    2 마법    0 번갈아    - / =  느리게·빠르게"), Idle, 12});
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
