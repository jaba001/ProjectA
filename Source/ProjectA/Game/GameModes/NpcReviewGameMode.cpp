#include "Game/GameModes/NpcReviewGameMode.h"

#include "Animation/AnimSequence.h"
#include "Animation/SkeletalMeshActor.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextBlock.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Town/TownBuilding.h"
#include "Game/Town/TownThemeDataAsset.h"
#include "ProjectA.h"
#include "Types/ProjectACsv.h"

namespace NpcReview
{
    const TCHAR* Roles[] = {TEXT("퀘스트 담당자"), TEXT("무기 상인"), TEXT("투구 상인"), TEXT("장신구 상인"), TEXT("갑옷 상인"), TEXT("특수 사건 담당자"), TEXT("장갑 상인"), TEXT("신발 상인"), TEXT("여관 주인"), TEXT("촌장")};

    FString IdlePath(const FSoftObjectPath& Mesh)
    {
        const FString Name = TEXT("AS_") + Mesh.GetAssetName().RightChop(3) + TEXT("_Idle");
        return FPackageName::GetLongPackagePath(Mesh.GetLongPackageName()) / Name + TEXT(".") + Name;
    }

    void ShowFigure(ASkeletalMeshActor* Actor, bool bVisible)
    {
        Actor->SetActorHiddenInGame(!bVisible);
        TArray<AActor*> Parts;
        Actor->GetAttachedActors(Parts);
        for (AActor* Part : Parts) Part->SetActorHiddenInGame(!bVisible);
    }
}

ANpcReviewGameMode::ANpcReviewGameMode()
{
    DefaultPawnClass = nullptr;
    PlayerControllerClass = ANpcReviewController::StaticClass();
}

void UNpcReviewWidget::ShowSelection(const FString& Town, const FString& Selection, const FString& Detail)
{
    GroupTitle->SetText(FText::FromString(Town));
    ResidentTitle->SetText(FText::FromString(Selection));
    ModelDetail->SetText(FText::FromString(Detail));
}

void ANpcReviewController::BeginPlay()
{
    Super::BeginPlay();
    SetInputMode(FInputModeGameOnly());
    bAutoManageActiveCameraTarget = false;
    for (TActorIterator<ATargetPoint> It(GetWorld()); It; ++It)
    {
        if (It->ActorHasTag(TEXT("NpcStand"))) Stands.Add(It->GetActorTransform());
    }
    Stands.Sort([](const FTransform& A, const FTransform& B) { return A.GetLocation().Y < B.GetLocation().Y; });
    for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
    {
        if (It->ActorHasTag(TEXT("NpcCamera"))) ReviewCamera = *It;
    }
    const TCHAR* Path = TEXT("/Game/User_JeHoon/LEVEL/Development/WBP_NpcReviewWidget.WBP_NpcReviewWidget_C");
    if (UClass* WidgetClass = LoadClass<UNpcReviewWidget>(nullptr, Path)) Panel = CreateWidget<UNpcReviewWidget>(this, WidgetClass);
    if (Panel)
    {
        Panel->SetVisibility(ESlateVisibility::HitTestInvisible);
        Panel->AddToViewport();
    }
    else ReportIssue(TEXT("주민 검수 위젯을 찾을 수 없습니다."));
    if (!ReviewCamera || Stands.IsEmpty())
    {
        ReportIssue(TEXT("검수 카메라 또는 전시 위치가 없습니다."));
        return;
    }
    SetViewTarget(ReviewCamera);
    CollectGroups();
    if (Groups.IsEmpty()) ReportIssue(TEXT("검수할 마을이나 모델이 없습니다."));
    else OpenGroup(0, false);
}

void ANpcReviewController::CollectGroups()
{
    // Include retired towns with a saved level. Do not apply the Run's active-town filter.
    // 저장한 레벨이 있는 등장 중지 마을도 포함하므로 런의 활성 마을 필터를 적용하지 않는다.
    FString Csv;
    TMap<FName, FString> Names;
    if (ProjectACsv::LoadDataCatalog(TEXT("TOWNS.csv"), Csv))
    {
        const FCsvParser Parser(MoveTemp(Csv));
        for (const auto& Row : Parser.GetRows())
        {
            if (Row.Num() >= 3) Names.Add(FName(Row[2]), Row[1]);
        }
    }
    IAssetRegistry& Registry = FAssetRegistryModule::GetRegistry();
    TSet<FName> Placed;
    for (const auto& Reference : GetDefault<UProjectATownSettings>()->Themes)
    {
        const UTownThemeDataAsset* Theme = Reference.LoadSynchronous();
        if (!Theme || Theme->Level.IsNull())
        {
            ReportIssue(FString::Printf(TEXT("마을 레벨 누락  %s"), *Reference.GetAssetName()));
            continue;
        }
        const FString* Name = Names.Find(Theme->TownTag.GetTagName());
        Groups.Add({Name ? *Name : Theme->GetName(), Theme->Level, {}});
        TArray<FName> Dependencies;
        Registry.GetDependencies(Theme->Level.ToSoftObjectPath().GetLongPackageFName(), Dependencies);
        Placed.Append(Dependencies);
    }

    // A finished mesh and idle can be reviewed before assignment. A saved town takes precedence automatically.
    // 완성한 메시와 대기 동작은 배치 전에도 볼 수 있고, 마을에 저장하면 그 마을에서만 보여 준다.
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPath(TEXT("/Game/User_JeHoon/Town/Residents"), Assets, true);
    TArray<FSoftObjectPath> Models;
    for (const FAssetData& Asset : Assets)
    {
        if (Asset.AssetClassPath != USkeletalMesh::StaticClass()->GetClassPathName() || Placed.Contains(Asset.PackageName)) continue;
        const FSoftObjectPath Path = Asset.GetSoftObjectPath();
        if (Path.GetAssetName().StartsWith(TEXT("SK_")) && Registry.GetAssetByObjectPath(FSoftObjectPath(NpcReview::IdlePath(Path))).IsValid()) Models.Add(Path);
    }
    Models.Sort([](const FSoftObjectPath& A, const FSoftObjectPath& B) { return A.LexicalLess(B); });
    for (int32 Start = 0; Start < Models.Num(); Start += Stands.Num())
    {
        FGroup& Group = Groups.AddDefaulted_GetRef();
        Group.Name = FString::Printf(TEXT("미배치 모델  %02d"), Start / Stands.Num() + 1);
        Group.Unplaced.Append(Models.GetData() + Start, FMath::Min(Models.Num() - Start, Stands.Num()));
    }
}

void ANpcReviewController::OpenGroup(int32 Index, bool bFocus, bool bLast)
{
    if (Groups.IsEmpty()) return;
    // Page keys can skip a town while its level is still streaming.
    // 레벨을 읽는 동안에도 마을 이동 키로 건너뛸 수 있다.
    if (PendingLevel)
    {
        PendingLevel->SetIsRequestingUnloadAndRemoval(true);
        PendingLevel = nullptr;
        bFocus = bFocusOnLoad;
    }
    for (const FResident& Resident : Residents)
    {
        if (!Resident.Actor.IsValid()) continue;
        TArray<AActor*> Parts;
        Resident.Actor->GetAttachedActors(Parts);
        for (AActor* Part : Parts) Part->Destroy();
        Resident.Actor->Destroy();
    }
    Residents.Reset();
    ReviewError.Reset();
    FocusedIndex = INDEX_NONE;
    PreviousFocus = 0;
    bFocusOnLoad = bFocus;
    bLastOnLoad = bLast;
    GroupIndex = (Index + Groups.Num()) % Groups.Num();
    const FGroup& Group = Groups[GroupIndex];
    if (!Group.Unplaced.IsEmpty())
    {
        ReadUnplaced();
        FinishGroup();
        return;
    }

    // Keep the source level invisible. Only the resident templates enter the review world.
    // 원본 레벨은 표시하지 않으며 주민 액터만 원형 그대로 검수 월드에 배치한다.
    ULevelStreamingDynamic::FLoadLevelInstanceParams Params(GetWorld(), Group.Level.ToSoftObjectPath().GetLongPackageName(), FTransform::Identity);
    Params.bInitiallyVisible = false;
    bool bLoaded = false;
    PendingLevel = ULevelStreamingDynamic::LoadLevelInstance(Params, bLoaded);
    if (!bLoaded || !PendingLevel) ReportIssue(Group.Name + TEXT(" 레벨을 열 수 없습니다."));
    UpdateText();
}

void ANpcReviewController::ReadUnplaced()
{
    const auto& Paths = Groups[GroupIndex].Unplaced;
    for (int32 Index = 0; Index < Paths.Num(); ++Index)
    {
        const FSoftObjectPath& Path = Paths[Index];
        USkeletalMesh* Mesh = Cast<USkeletalMesh>(Path.TryLoad());
        UAnimSequence* Idle = LoadObject<UAnimSequence>(nullptr, *NpcReview::IdlePath(Path));
        if (!Mesh || !Idle
            || Mesh->GetSkeleton() != Idle->GetSkeleton())
        {
            ReportIssue(Path.GetAssetName() + TEXT(" 메시와 대기 동작을 확인하세요."));
            continue;
        }
        ASkeletalMeshActor* Person = GetWorld()->SpawnActor<ASkeletalMeshActor>();
        USkeletalMeshComponent* Body = Person->GetSkeletalMeshComponent();
        Body->SetSkeletalMeshAsset(Mesh);
        Body->PlayAnimation(Idle, true);
        AddResident(Person, TEXT("미배치"), Index, 0.f);
    }
}

void ANpcReviewController::ReadTown(ULevel* Level)
{
    for (AActor* Actor : Level->Actors)
    {
        const ATownBuilding* Building = Cast<ATownBuilding>(Actor);
        if (!Building || Building->IsDeparture()) continue;
        const int32 Slot = Building->IsQuestGiver() ? 0 : Building->IsInn() ? 8 : Building->IsVillageChief() ? 9 : Building->GetSlotIndex() + 1;
        ASkeletalMeshActor* Source = nullptr;
        for (AActor* Highlight : Building->GetHighlightActors())
        {
            ASkeletalMeshActor* Candidate = Cast<ASkeletalMeshActor>(Highlight);
            // Displayed goods can also be skeletal meshes. Only the unattached resident owns an idle animation.
            // 진열 상품도 스켈레탈 메시일 수 있으므로 대기 동작을 가진 독립된 주민을 찾는다.
            if (Candidate && !Candidate->GetAttachParentActor()
                && Candidate->GetSkeletalMeshComponent()->AnimationData.AnimToPlay)
            {
                Source = Candidate;
                break;
            }
        }
        if (!Source || !Source->GetSkeletalMeshComponent()->GetSkeletalMeshAsset()
            || Slot < 0 || Slot >= UE_ARRAY_COUNT(NpcReview::Roles))
        {
            ReportIssue(FString::Printf(TEXT("%s  %d번 주민 또는 동작 누락"), *Groups[GroupIndex].Name, Slot));
            continue;
        }
        FActorSpawnParameters Spawn;
        Spawn.Template = Source;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        ASkeletalMeshActor* Person = GetWorld()->SpawnActor<ASkeletalMeshActor>(Spawn);
        if (!Person)
        {
            ReportIssue(TEXT("주민을 배치할 수 없습니다."));
            continue;
        }
        // Preserve separately attached parts, such as a turtle's shell.
        // 거북이 등껍질처럼 별도 액터로 부착한 부위도 유지한다.
        for (AActor* Part : Building->GetHighlightActors())
        {
            if (!Part || Part->GetAttachParentActor() != Source) continue;
            Spawn.Template = Part;
            if (AActor* Copy = GetWorld()->SpawnActor(Part->GetClass(), nullptr, nullptr, Spawn))
            {
                Copy->AttachToActor(Person, FAttachmentTransformRules::KeepRelativeTransform, Part->GetAttachParentSocketName());
                Copy->SetActorRelativeTransform(Part->GetRootComponent()->GetRelativeTransform());
            }
        }
        const float Offset = Source->GetRootComponent()->GetRelativeRotation().Yaw - Building->GetRootComponent()->GetRelativeRotation().Yaw + 90.f;
        const bool bBath = Building->IsInn() && Building->BelongsToTown(RunTownLayout::GetHotSpringTownTag());
        AddResident(Person, bBath ? TEXT("온천 안내인") : NpcReview::Roles[Slot], Slot, Offset);
    }
    Residents.Sort([](const FResident& A, const FResident& B) { return A.Slot < B.Slot; });
}

void ANpcReviewController::AddResident(ASkeletalMeshActor* Actor, FString RoleName, int32 Slot, float Offset)
{
    if (Residents.Num() >= Stands.Num())
    {
        Actor->Destroy();
        ReportIssue(TEXT("주민 수보다 전시 위치가 적습니다."));
        return;
    }
    Actor->SetActorEnableCollision(false);
    USkeletalMeshComponent* Body = Actor->GetSkeletalMeshComponent();
    // Keep the idle pose current even before the first render or when the leader is hidden beneath clothing.
    // 첫 화면이 그려지기 전이나 의상 아래 몸체를 숨긴 경우에도 대기 자세를 갱신한다.
    Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Body->TickAnimation(0.f, false);
    Body->RefreshBoneTransforms();
    const float Scale = Actor->GetActorScale3D().Z;
    float Height = Body->GetSkeletalMeshAsset()->GetBounds().GetBox().Max.Z * Scale;
    if (Body->DoesSocketExist(TEXT("head")))
    {
        const float Head = Body->GetSocketTransform(TEXT("head"), RTS_Component).GetLocation().Z * Scale;
        if (Head > 60.f) Height = Head * 1.15f;
    }
    Residents.Add({Actor, MoveTemp(RoleName), Slot, Offset, FMath::Max(Height, 60.f)});
}

void ANpcReviewController::FinishGroup()
{
    if (Residents.IsEmpty())
    {
        ReportIssue(Groups[GroupIndex].Name + TEXT(" 주민이 없습니다."));
        return;
    }
    for (int32 Index = 0; Index < Residents.Num(); ++Index)
    {
        FResident& Entry = Residents[Index];
        const FTransform& Stand = Stands[Index];
        Entry.FrontYaw = FRotator::NormalizeAxis(Entry.FrontYaw + Stand.Rotator().Yaw);
        Entry.Actor->SetActorLocationAndRotation(Stand.GetLocation(), FRotator(0.f, Entry.FrontYaw, 0.f));
    }
    Select(bFocusOnLoad ? (bLastOnLoad ? Residents.Num() - 1 : 0) : INDEX_NONE);
}

ASkeletalMeshActor* ANpcReviewController::GetResident(int32 Index) const
{
    return Residents.IsValidIndex(Index) ? Residents[Index].Actor.Get() : nullptr;
}

void ANpcReviewController::ReportIssue(const FString& Message)
{
    UE_LOG(LogProjectA, Warning, TEXT("주민 검수  %s"), *Message);
    ReviewError = Message;
    UpdateText();
}

void ANpcReviewController::Step(int32 Direction)
{
    if (PendingLevel) return;
    if (FocusedIndex == INDEX_NONE && Direction > 0
        && !Residents.IsEmpty())
    {
        Select(0);
        return;
    }
    const int32 Next = FocusedIndex + Direction;
    if (Residents.IsValidIndex(Next)) Select(Next);
    else OpenGroup(GroupIndex + Direction, true, Direction < 0);
}

void ANpcReviewController::Select(int32 Index)
{
    if (Residents.IsEmpty()) return;
    if (Index != INDEX_NONE && !Residents.IsValidIndex(Index)) return;
    FocusedIndex = Index;
    if (Index != INDEX_NONE) PreviousFocus = Index;
    for (int32 Row = 0; Row < Residents.Num(); ++Row) NpcReview::ShowFigure(Residents[Row].Actor.Get(), Index == INDEX_NONE || Row == Index);
    ResetView();
    UpdateText();
}

void ANpcReviewController::ResetView()
{
    Yaw = 0.f;
    Pan = 0.f;
    Zoom = 1.f;
    bSpinning = false;
    for (const FResident& Resident : Residents) Resident.Actor->SetActorRotation(FRotator(0.f, Resident.FrontYaw, 0.f));
    UpdateCamera();
}

void ANpcReviewController::UpdateCamera()
{
    if (Residents.IsEmpty() || !ReviewCamera) return;
    int32 Width = 0, Height = 0;
    GetViewportSize(Width, Height);
    const float Aspect = Width && Height ? float(Width) / Height : 16.f / 9.f;
    const float HalfFov = FMath::DegreesToRadians(ReviewCamera->GetCameraComponent()->FieldOfView * 0.5f);
    FVector Target;
    float HalfWidth;
    if (FocusedIndex == INDEX_NONE)
    {
        const FVector First = Stands[0].GetLocation();
        const FVector Last = Stands[Residents.Num() - 1].GetLocation();
        Target = (First + Last) * 0.5 + FVector(0, 0, 110);
        HalfWidth = FMath::Max(float(Last.Y - First.Y) * 0.5f + 135.f, 190.f * Aspect);
    }
    else
    {
        const float Size = Residents[FocusedIndex].Height;
        // Move the focus up toward the face while zooming. W and S can still inspect the boots and hands.
        // 확대하면 얼굴 쪽으로 초점을 올리고, 신발과 손은 W와 S로 살펴볼 수 있다.
        const float Center = 0.5f + (1.f - 1.f / Zoom) * 0.46f + Pan;
        Target = Stands[FocusedIndex].GetLocation() + FVector(0, 0, Size * Center);
        HalfWidth = Size * FMath::Max(0.48f, Aspect * 0.64f) / Zoom;
    }
    const FRotator Angle(-5.f, 0.f, 0.f);
    ReviewCamera->SetActorLocationAndRotation(Target - Angle.Vector() * (HalfWidth / FMath::Tan(HalfFov)), Angle);
}

void ANpcReviewController::PlayerTick(float DeltaTime)
{
    Super::PlayerTick(DeltaTime);
    if (PendingLevel)
    {
        ULevel* Level = PendingLevel->GetLoadedLevel();
        if (!Level && PendingLevel->GetLevelStreamingState() != ELevelStreamingState::FailedToLoad) return;
        if (Level) ReadTown(Level);
        PendingLevel->SetIsRequestingUnloadAndRemoval(true);
        PendingLevel = nullptr;
        FinishGroup();
    }
    if (Residents.IsEmpty()) return;
    const int32 Turn = int32(IsInputKeyDown(EKeys::D)) - int32(IsInputKeyDown(EKeys::A));
    if (Turn || bSpinning)
    {
        Yaw = FRotator::NormalizeAxis(Yaw + (Turn ? Turn * 115.f : 40.f) * DeltaTime);
        for (const FResident& Entry : Residents) Entry.Actor->SetActorRotation(FRotator(0.f, Entry.FrontYaw + Yaw, 0.f));
    }
    const int32 Lift = int32(IsInputKeyDown(EKeys::W)) - int32(IsInputKeyDown(EKeys::S));
    Pan = FMath::Clamp(Pan + Lift * DeltaTime * 0.65f, -0.85f, 0.5f);
    UpdateCamera();
}

void ANpcReviewController::UpdateText()
{
    if (!Panel) return;
    FString Title;
    if (Groups.IsValidIndex(GroupIndex)) Title = FString::Printf(TEXT("%02d / %02d     %s"), GroupIndex + 1, Groups.Num(), *Groups[GroupIndex].Name);
    if (!ReviewError.IsEmpty()) Panel->ShowSelection(Title, ReviewError, TEXT("Page Up / Down으로 마을 이동"));
    else if (PendingLevel) Panel->ShowSelection(Title, TEXT("주민 불러오는 중"), TEXT(""));
    else if (Residents.IsValidIndex(FocusedIndex))
    {
        const FResident& Entry = Residents[FocusedIndex];
        const FString Who = FString::Printf(TEXT("%s     %02d / %02d"), *Entry.Role, FocusedIndex + 1, Residents.Num());
        const FString Model = GetNameSafe(Entry.Actor->GetSkeletalMeshComponent()->GetSkeletalMeshAsset());
        Panel->ShowSelection(Title, Who, FString::Printf(TEXT("주민 %d번    ·    %s"), Entry.Slot, *Model));
    }
    else Panel->ShowSelection(Title, FString::Printf(TEXT("주민 %d명"), Residents.Num()), TEXT("왼쪽부터 숫자 1~9, 0으로 선택"));
}

void ANpcReviewController::SetupInputComponent()
{
    Super::SetupInputComponent();
    const auto Bind = [this](const FKey& Key, TFunction<void()> Action)
    {
        FInputKeyBinding Binding(FInputChord(Key), IE_Pressed);
        Binding.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(this, MoveTemp(Action));
        InputComponent->KeyBindings.Add(MoveTemp(Binding));
    };
    for (const FKey& Key : {EKeys::Right, EKeys::N}) Bind(Key, [this] { Step(1); });
    for (const FKey& Key : {EKeys::Left, EKeys::B}) Bind(Key, [this] { Step(-1); });
    Bind(EKeys::PageDown, [this] { OpenGroup(GroupIndex + 1, FocusedIndex != INDEX_NONE); });
    Bind(EKeys::PageUp, [this] { OpenGroup(GroupIndex - 1, FocusedIndex != INDEX_NONE); });
    Bind(EKeys::Tab, [this] { Select(FocusedIndex == INDEX_NONE ? PreviousFocus : INDEX_NONE); });
    Bind(EKeys::SpaceBar, [this] { bSpinning = !bSpinning; });
    Bind(EKeys::R, [this] { ResetView(); });
    Bind(EKeys::H, [this]
    {
        if (Panel) Panel->SetVisibility(Panel->IsVisible() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    });
    Bind(EKeys::MouseScrollUp, [this]
    {
        if (FocusedIndex == INDEX_NONE) Select(PreviousFocus);
        Zoom = FMath::Min(Zoom * 1.2f, 5.f);
    });
    Bind(EKeys::MouseScrollDown, [this] { Zoom = FMath::Max(Zoom / 1.2f, 0.75f); });
    const FKey Numbers[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine, EKeys::Zero};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Numbers); ++Index) Bind(Numbers[Index], [this, Index] { Select(Index); });
}
