#include "UI/Gameplay/SnapshotPreviewWidget.h"

#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/MeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextBlock.h"
#include "DataAsset/OpponentSnapshotCatalogDataAsset.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "PreviewScene.h"
#include "Profession/ProfessionBase.h"
#include "TimerManager.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/EnemyUnit.h"
#include "Unit/PlayerUnit.h"

namespace SnapshotPreview
{
    constexpr int32 Capacity = 4;

    void SetText(UUserWidget& Widget, const FString& Id, const FText& Value)
    {
        if (UTextBlock* Text = Cast<UTextBlock>(Widget.GetWidgetFromName(FName(*Id)))) Text->SetText(Value);
    }

    FString Element(const TCHAR* Name, int32 Index)
    {
        return FString::Printf(TEXT("%s%s_%d"), Index >= Capacity ? TEXT("Ally") : TEXT(""), Name, Index % Capacity);
    }

    void ShowMember(UUserWidget& Widget, int32 Index, const FText& Name, FName ClassId)
    {
        const FString Key = FString::Printf(TEXT("%s_%d"), Index >= Capacity ? TEXT("Ally") : TEXT("Opponent"), Index % Capacity);
        UWidget* Tile = Widget.GetWidgetFromName(FName(*Key));
        if (!Tile)
        {
            UE_LOG(LogTemp, Warning, TEXT("PvP 카드 누락 %s"), *Key);
            return;
        }
        Tile->SetVisibility(ClassId.IsNone() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
        if (ClassId.IsNone()) return;
        const UProfessionBase* Profession = UProfessionBase::FindProfession(ClassId);
        SetText(Widget, Key + TEXT("Name"), Name);
        SetText(Widget, Key + TEXT("Class"), Profession ? Profession->DisplayName : FText::FromName(ClassId));
    }

    void Photograph(USceneCaptureComponent2D& Camera, AUnitBase* Model, UTextureRenderTarget2D* Target)
    {
        Camera.ShowOnlyActorComponents(Model, true);
        Camera.TextureTarget = Target;
        Camera.CaptureScene();
        Camera.TextureTarget = nullptr;
        Camera.ClearShowOnlyComponents();
    }

    // This preview world never begins play. The combat world receives no actors, lights or abilities.
    // 게임을 시작하지 않는 전용 미리보기 월드에서 촬영해 전투 월드에 액터·조명·능력을 추가하지 않습니다.
    AUnitBase* Pose(USceneCaptureComponent2D& Camera, TSubclassOf<AUnitBase> Class, const FCharacterAppearanceSelection& Appearance, bool bHasLoadout, const TArray<FRunEquipmentVisual>& Visuals)
    {
        if (!Class) return nullptr;
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Params.ObjectFlags |= RF_Transient;
        AUnitBase* Model = Camera.GetWorld()->SpawnActor<AUnitBase>(Class, FTransform::Identity, Params);
        if (!Model) return nullptr;
        if (Model->CharacterAppearance && Model->CharacterEquipment
            && Model->CharacterAppearance->SetAppearance(Model->CharacterAppearance->AppearanceCatalog, Appearance)
            && Model->CharacterEquipment->SetEquipment(bHasLoadout, Visuals))
        {
            USkeletalMeshComponent* Body = Model->GetMesh();
            Body->TickAnimation(0.f, false);
            Body->RefreshBoneTransforms();
            // Align different body heights to the stage without changing the camera or scaling the character.
            // 카메라나 캐릭터 크기를 바꾸지 않고 체형마다 다른 머리 높이를 무대 원점에 맞춥니다.
            const double HeadZ = Body->DoesSocketExist(TEXT("head")) ? Body->GetSocketLocation(TEXT("head")).Z : Model->GetPawnViewLocation().Z;
            Model->AddActorWorldOffset(FVector(0.0, 0.0, -HeadZ));
            return Model;
        }
        Model->Destroy();
        return nullptr;
    }
}

struct FSnapshotPortraitSession
{
    FPreviewScene Studio{FPreviewScene::ConstructionValues().SetEditor(false).SetTransactional(false).SetCreateDefaultLighting(false)};
    TSet<TWeakObjectPtr<UTexture2D>> Textures;
    double Started = 0.0;
    TWeakObjectPtr<USceneCaptureComponent2D> Camera;
    TArray<TWeakObjectPtr<AUnitBase>> Models;

    void AddModel(int32 Index, AUnitBase* Model)
    {
        Models[Index] = Model;
        TInlineComponentArray<UMeshComponent*> Meshes(Model);
        for (UMeshComponent* Mesh : Meshes)
        {
            TArray<UTexture*> Assets;
            Mesh->GetUsedTextures(Assets, GetCurrentMaterialQualityLevelChecked());
            for (UTexture* Asset : Assets)
            {
                UTexture2D* Texture = Cast<UTexture2D>(Asset);
                if (Texture && !Texture->IsCurrentlyVirtualTextured()) Textures.Add(Texture);
            }
        }
    }

    // Only request enough texture detail for a cropped portrait. Loading every full-size atlas can exhaust the streaming pool.
    // 초상화에 필요한 만큼만 요청해 원본 아틀라스 전체가 스트리밍 메모리를 채우지 않도록 합니다.
    bool RequestDetails()
    {
        constexpr int32 PortraitMips = 12;
        bool bReady = true;
        for (const TWeakObjectPtr<UTexture2D>& Asset : Textures)
        {
            UTexture2D* Texture = Asset.Get();
            if (!Texture || !Texture->IsStreamable()) continue;
            const FStreamableRenderResourceState& State = Texture->GetStreamableResourceState();
            const int32 Wanted = FMath::Min<int32>(PortraitMips, State.MaxNumLODs);
            if (State.NumResidentLODs >= Wanted) continue;
            if (State.NumRequestedLODs < Wanted) Texture->StreamIn(Wanted, true);
            bReady = false;
        }
        return bReady;
    }
};

void USnapshotPreviewWidget::FinishPortraits()
{
    // Allow a short, nonblocking streaming window, then capture once more with the available detail and release the studio.
    // 화면을 멈추지 않고 잠시 로드를 기다린 뒤 준비된 질감으로 한 번 더 촬영하고 무대를 해제합니다.
    if (Session && Session->Camera.IsValid())
    {
        if (!Session->RequestDetails() && FPlatformTime::Seconds() - Session->Started < 1.1)
        {
            GetWorld()->GetTimerManager().SetTimer(DetailTimer, this, &USnapshotPreviewWidget::FinishPortraits, 0.12f, false);
            return;
        }
        for (int32 Index = 0; Index < Session->Models.Num(); ++Index)
        {
            AUnitBase* Model = Session->Models[Index].Get();
            if (!Model || !Portraits[Index]) continue;
            SnapshotPreview::Photograph(*Session->Camera.Get(), Model, Portraits[Index]);
            SnapshotPreview::SetText(*this, SnapshotPreview::Element(TEXT("PortraitStatus"), Index), FText::GetEmpty());
            UWidget* Image = GetWidgetFromName(FName(*SnapshotPreview::Element(TEXT("Portrait"), Index)));
            if (Image) Image->SetVisibility(ESlateVisibility::HitTestInvisible);
        }
    }
    Session.Reset();
}

void USnapshotPreviewWidget::NativeDestruct()
{
    ClearPreview();
    Super::NativeDestruct();
}

void USnapshotPreviewWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    Button_StartSnapshotCombat->OnClicked.AddUniqueDynamic(this, &USnapshotPreviewWidget::StartCombat);
}

void USnapshotPreviewWidget::StartCombat()
{
    if (!PendingNode.IsNone() && Button_StartSnapshotCombat->GetIsEnabled()) OnStartRequested.ExecuteIfBound(PendingNode);
}

void USnapshotPreviewWidget::ClearPreview()
{
    SetVisibility(ESlateVisibility::Collapsed);
    PendingNode = NAME_None;
    Button_StartSnapshotCombat->SetIsEnabled(false);
    if (Portraits.IsEmpty()) return;
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(DetailTimer);
    Session.Reset();
    for (int32 Index = 0; Index < Portraits.Num(); ++Index)
    {
        UImage* Image = Cast<UImage>(GetWidgetFromName(FName(*SnapshotPreview::Element(TEXT("Portrait"), Index))));
        if (Image) Image->SetBrushResourceObject(nullptr);
    }
    Portraits.Reset();
    PreviousMembers.Reset();
    PreviousCatalog.Reset();
}

void USnapshotPreviewWidget::RefreshTeams(const FGameplayViewState& View)
{
    using namespace SnapshotPreview;
    TArray<const FRunPartyMember*> Allies;
    for (const FRunPartyMember& Member : View.PartyMembers) if (Member.bCreated && Member.CurrentHP != 0.f) Allies.Add(&Member);
    Allies.Sort([](const FRunPartyMember& Left, const FRunPartyMember& Right) { return Left.SlotIndex < Right.SlotIndex; });

    // The first four slots belong to the opponent. Sort allies by party slot and match their combat classes by stable character ID.
    // 앞 네 칸은 상대입니다. 아군은 파티 순번으로 정렬하고 캐릭터 식별자로 전투 클래스를 찾습니다.
    TArray<FPortraitKey> Keys;
    Keys.SetNum(Capacity * 2);
    for (int32 SlotIndex = 0; SlotIndex < Capacity; ++SlotIndex)
    {
        FPortraitKey& Enemy = Keys[SlotIndex];
        FText EnemyName;
        if (View.SnapshotOpponentMembers.IsValidIndex(SlotIndex))
        {
            const FPartySnapshotMember& Member = View.SnapshotOpponentMembers[SlotIndex];
            Enemy.ClassId = Member.ClassId;
            Enemy.Appearance = Member.Appearance;
            Enemy.EquipmentIds = Member.EquipmentIds;
            Enemy.EquipmentSlots = Member.EquipmentSlots;
            EnemyName = Member.CharacterName.IsEmpty() ? FText::FromName(Member.MemberId) : FText::FromString(Member.CharacterName);
        }
        ShowMember(*this, SlotIndex, EnemyName, Enemy.ClassId);

        FPortraitKey& Ally = Keys[Capacity + SlotIndex];
        FText AllyName;
        if (Allies.IsValidIndex(SlotIndex))
        {
            const FRunPartyMember& Member = *Allies[SlotIndex];
            const FRunPartyPortraitView* Portrait = View.SnapshotPartyPortraits.FindByPredicate([&Member](const FRunPartyPortraitView& Entry) { return Entry.CharacterId == Member.CharacterId; });
            Ally.CharacterId = Member.CharacterId;
            Ally.ModelClass = Portrait ? Portrait->CombatClass.Get() : nullptr;
            Ally.ClassId = Member.ClassId;
            Ally.Appearance = Member.Appearance;
            Ally.EquipmentRevision = Member.Equipment.Revision;
            AllyName = Member.CharacterName;
        }
        ShowMember(*this, Capacity + SlotIndex, AllyName, Ally.ClassId);
    }
    if (PreviousCatalog == View.SnapshotOpponentCatalog && Keys == PreviousMembers) return;
    PreviousMembers = MoveTemp(Keys);
    PreviousCatalog = View.SnapshotOpponentCatalog;
    Portraits.SetNum(Capacity * 2);
    GetWorld()->GetTimerManager().ClearTimer(DetailTimer);
    Session.Reset();
    USceneCaptureComponent2D* Camera = nullptr;
    if (FApp::CanEverRender())
    {
        UClass* StageClass = LoadClass<AActor>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/UI/BP_PvpPortraitStage.BP_PvpPortraitStage_C"));
        if (StageClass)
        {
            Session = MakeShared<FSnapshotPortraitSession>();
            Session->Models.SetNum(Portraits.Num());
            AActor* Stage = Session->Studio.GetWorld()->SpawnActor<AActor>(StageClass);
            if (Stage) Camera = Stage->FindComponentByClass<USceneCaptureComponent2D>();
            if (Camera) Camera->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
            Session->Camera = Camera;
        }
    }

    const UOpponentSnapshotCatalogDataAsset* Catalog = PreviousCatalog.IsNull() ? nullptr : Cast<UOpponentSnapshotCatalogDataAsset>(PreviousCatalog.TryLoad());
    FSnapshotItemCatalog Items(View.PartyMembers);
    for (int32 Index = 0; Index < Portraits.Num(); ++Index)
    {
        const FPortraitKey& Key = PreviousMembers[Index];
        const FString ImageId = Element(TEXT("Portrait"), Index);
        UImage* Image = Cast<UImage>(GetWidgetFromName(FName(*ImageId)));
        Portraits[Index] = nullptr;
        if (!Image)
        {
            UE_LOG(LogTemp, Warning, TEXT("PvP 초상화 위젯 누락 %s"), *ImageId);
            continue;
        }
        Image->SetBrushResourceObject(nullptr);
        Image->SetVisibility(ESlateVisibility::Hidden);
        if (Key.ClassId.IsNone()) continue;
        FText Error;
        AUnitBase* Model = nullptr;
        if (Camera && Index >= Capacity)
        {
            const FRunPartyMember& Member = *Allies[Index - Capacity];
            TArray<FRunEquipmentVisual> Visuals;
            if (RunEquipmentRules::BuildVisuals(Member, Visuals, Error)) Model = Pose(*Camera, Key.ModelClass.Get(), Member.Appearance, Member.Equipment.bHasLoadout, Visuals);
        }
        else if (Camera && Catalog)
        {
            FSnapshotResolvedBuild Build;
            const FPartySnapshotMember& Member = View.SnapshotOpponentMembers[Index];
            if (Catalog->ResolveBuild(Member, Build, Error, &Items)) Model = Pose(*Camera, Catalog->EnemyClasses.FindRef(Member.ClassId), Member.Appearance, Build.bHasLoadout, Build.Visuals);
        }
        if (Model)
        {
            Session->AddModel(Index, Model);
            UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient);
            Portraits[Index] = Target;
            Target->RenderTargetFormat = RTF_RGBA8_SRGB;
            Target->ClearColor = FLinearColor::Black;
            Target->InitAutoFormat(512, 512);
            Photograph(*Camera, Model, Target);
            Image->SetBrushResourceObject(Target);
        }
        else if (FApp::CanEverRender()) UE_LOG(LogTemp, Warning, TEXT("PvP 초상화 촬영 실패 %s %s"), *Key.ClassId.ToString(), *Error.ToString());
        SetText(*this, Element(TEXT("PortraitStatus"), Index), FText::FromString(Model ? TEXT("초상화 준비 중") : TEXT("초상화 없음")));
    }
    if (Session)
    {
        Session->RequestDetails();
        Session->Started = FPlatformTime::Seconds();
        GetWorld()->GetTimerManager().SetTimer(DetailTimer, this, &USnapshotPreviewWidget::FinishPortraits, 0.55f, false);
    }
}

void USnapshotPreviewWidget::Refresh(const FGameplayViewState& View, bool bAllowCommands)
{
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    RefreshTeams(View);
    const int32 Next = View.CompletedNodes.Num();
    PendingNode = View.Nodes.IsValidIndex(Next) ? View.Nodes[Next].NodeId : NAME_None;
    Button_StartSnapshotCombat->SetIsEnabled(bAllowCommands && View.AvailableNodes.Contains(PendingNode)
        && !View.SnapshotOpponentMembers.IsEmpty());
    FText Notice;
    if (View.SnapshotOpponentMembers.IsEmpty()) Notice = FText::FromString(TEXT("상대 정보를 불러올 수 없습니다."));
    else if (!bAllowCommands) Notice = FText::FromString(TEXT("호스트의 전투 시작을 기다립니다."));
    if (Notice.IsEmpty()) Notice = View.FlowMessage;
    else if (!View.FlowMessage.IsEmpty()) Notice = FText::Format(FText::FromString(TEXT("{0}   {1}")), Notice, View.FlowMessage);
    SnapshotMessage->SetText(Notice);
}
