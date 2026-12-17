#include "UI/Gameplay/SnapshotPreviewWidget.h"

#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextBlock.h"
#include "DataAsset/OpponentSnapshotCatalogDataAsset.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Misc/App.h"
#include "PreviewScene.h"
#include "Profession/ProfessionBase.h"
#include "TimerManager.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "Unit/CharacterEquipmentComponent.h"
#include "Unit/EnemyUnit.h"

namespace SnapshotPreview
{
    constexpr int32 Capacity = 4;

    void SetText(UUserWidget& Widget, const FString& Id, const FText& Value)
    {
        if (UTextBlock* Text = Cast<UTextBlock>(Widget.GetWidgetFromName(FName(*Id)))) Text->SetText(Value);
    }

    void ShowDetails(UUserWidget& Widget, const FString& Key, const FText& Name, FName ClassId, float HP, float MaxHP, float Speed)
    {
        const UProfessionBase* Profession = UProfessionBase::FindProfession(ClassId);
        SetText(Widget, Key + TEXT("Name"), Name);
        SetText(Widget, Key + TEXT("Class"), Profession ? Profession->DisplayName : FText::FromName(ClassId));
        FNumberFormattingOptions Format;
        Format.SetMaximumFractionalDigits(2);
        const FText Current = FText::AsNumber(FMath::RoundToInt(HP));
        const FText Max = FText::AsNumber(FMath::RoundToInt(MaxHP));
        const FText Stats = FText::Format(FText::FromString(TEXT("HP {0} / {1}    ·    속도 {2}")), Current, Max, FText::AsNumber(Speed, &Format));
        SetText(Widget, Key + TEXT("Stats"), MaxHP > 0.f ? Stats : FText::GetEmpty());
    }

    bool SameParty(const TArray<FPartySnapshotMember>& Left, const TArray<FPartySnapshotMember>& Right)
    {
        if (Left.Num() != Right.Num()) return false;
        for (int32 Index = 0; Index < Left.Num(); ++Index)
        {
            if (!FPartySnapshotMember::StaticStruct()->CompareScriptStruct(&Left[Index], &Right[Index], 0)) return false;
        }
        return true;
    }

    void Photograph(USceneCaptureComponent2D& Camera, AEnemyUnit* Model, UTextureRenderTarget2D* Target)
    {
        Camera.ShowOnlyActorComponents(Model, true);
        Camera.TextureTarget = Target;
        Camera.CaptureScene();
        Camera.TextureTarget = nullptr;
        Camera.ClearShowOnlyComponents();
    }

    // This preview world never begins play. The combat world receives no actors, lights or abilities.
    // 게임을 시작하지 않는 전용 미리보기 월드에서 촬영해 전투 월드에 액터·조명·능력을 추가하지 않습니다.
    AEnemyUnit* Pose(USceneCaptureComponent2D& Camera, TSubclassOf<AEnemyUnit> Class, const FPartySnapshotMember& Member, const FSnapshotResolvedBuild& Build)
    {
        if (!Class) return nullptr;
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Params.ObjectFlags |= RF_Transient;
        AEnemyUnit* Model = Camera.GetWorld()->SpawnActor<AEnemyUnit>(Class, FTransform::Identity, Params);
        if (!Model) return nullptr;
        if (Model->CharacterAppearance && Model->CharacterEquipment
            && Model->CharacterAppearance->SetAppearance(Model->CharacterAppearance->AppearanceCatalog, Member.Appearance)
            && Model->CharacterEquipment->SetEquipment(Build.bHasLoadout, Build.Visuals))
        {
            USkeletalMeshComponent* Body = Model->GetMesh();
            Body->TickAnimation(0.f, false);
            Body->RefreshBoneTransforms();
            Model->PrestreamTextures(1.f, true);
            return Model;
        }
        Model->Destroy();
        return nullptr;
    }
}

struct FSnapshotPortraitSession
{
    FPreviewScene Studio{FPreviewScene::ConstructionValues().SetEditor(false).SetTransactional(false).SetCreateDefaultLighting(false)};
    TWeakObjectPtr<USceneCaptureComponent2D> Camera;
    TArray<TWeakObjectPtr<AEnemyUnit>> Models;
};

void USnapshotPreviewWidget::FinishPortraits()
{
    // The first pass requests virtual texture pages. Capture the resident details once, then release the studio.
    // 첫 렌더링에서 가상 텍스처 페이지를 요청합니다. 로드된 질감을 한 번 더 촬영한 뒤 무대를 해제합니다.
    if (Session && Session->Camera.IsValid())
    {
        for (int32 Index = 0; Index < Session->Models.Num(); ++Index)
        {
            AEnemyUnit* Model = Session->Models[Index].Get();
            if (!Model || !Portraits[Index]) continue;
            SnapshotPreview::Photograph(*Session->Camera.Get(), Model, Portraits[Index]);
            SnapshotPreview::SetText(*this, FString::Printf(TEXT("PortraitStatus_%d"), Index), FText::GetEmpty());
            UWidget* Image = GetWidgetFromName(FName(*FString::Printf(TEXT("Portrait_%d"), Index)));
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
        UImage* Image = Cast<UImage>(GetWidgetFromName(FName(*FString::Printf(TEXT("Portrait_%d"), Index))));
        if (Image) Image->SetBrushResourceObject(nullptr);
    }
    Portraits.Reset();
    PreviousMembers.Reset();
    PreviousCatalog.Reset();
}

void USnapshotPreviewWidget::RefreshOpponents(const FGameplayViewState& View)
{
    using namespace SnapshotPreview;
    if (!Portraits.IsEmpty() && PreviousCatalog == View.SnapshotOpponentCatalog
        && SameParty(PreviousMembers, View.SnapshotOpponentMembers)) return;
    PreviousMembers = View.SnapshotOpponentMembers;
    PreviousCatalog = View.SnapshotOpponentCatalog;
    Portraits.SetNumZeroed(Capacity);
    const UOpponentSnapshotCatalogDataAsset* Catalog = Cast<UOpponentSnapshotCatalogDataAsset>(PreviousCatalog.TryLoad());
    GetWorld()->GetTimerManager().ClearTimer(DetailTimer);
    Session.Reset();
    USceneCaptureComponent2D* Camera = nullptr;
    if (Catalog && !PreviousMembers.IsEmpty() && FApp::CanEverRender())
    {
        UClass* StageClass = LoadClass<AActor>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/UI/BP_PvpPortraitStage.BP_PvpPortraitStage_C"));
        if (StageClass)
        {
            Session = MakeShared<FSnapshotPortraitSession>();
            Session->Models.SetNum(Capacity);
            AActor* Stage = Session->Studio.GetWorld()->SpawnActor<AActor>(StageClass);
            if (Stage) Camera = Stage->FindComponentByClass<USceneCaptureComponent2D>();
            if (Camera) Camera->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
            Session->Camera = Camera;
            GetWorld()->GetTimerManager().SetTimer(DetailTimer, this, &USnapshotPreviewWidget::FinishPortraits, 0.55f, false);
        }
    }
    FSnapshotItemCatalog Items;
    for (int32 Index = 0; Index < Capacity; ++Index)
    {
        const FString Key = FString::Printf(TEXT("Opponent_%d"), Index);
        UWidget* Tile = GetWidgetFromName(FName(*Key));
        UImage* Image = Cast<UImage>(GetWidgetFromName(FName(*FString::Printf(TEXT("Portrait_%d"), Index))));
        if (!Tile || !Image)
        {
            UE_LOG(LogTemp, Warning, TEXT("PvP 초상화 위젯 누락 %s"), *Key);
            continue;
        }
        Tile->SetVisibility(PreviousMembers.IsValidIndex(Index) ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        Portraits[Index] = nullptr;
        Image->SetBrushResourceObject(nullptr);
        if (!PreviousMembers.IsValidIndex(Index)) continue;
        const FPartySnapshotMember& Member = PreviousMembers[Index];
        FSnapshotResolvedBuild Build;
        FText Error;
        const bool bResolved = Catalog && Catalog->ResolveBuild(Member, Build, Error, &Items, Camera != nullptr);
        if (Camera && bResolved)
        {
            if (AEnemyUnit* Model = Pose(*Camera, Catalog->EnemyClasses.FindRef(Member.ClassId), Member, Build))
            {
                Session->Models[Index] = Model;
                UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient);
                Portraits[Index] = Target;
                Target->RenderTargetFormat = RTF_RGBA8_SRGB;
                Target->ClearColor = FLinearColor::Black;
                Target->InitAutoFormat(384, 384);
                Photograph(*Camera, Model, Target);
            }
        }
        if (!Portraits[Index] && FApp::CanEverRender()) UE_LOG(LogTemp, Warning, TEXT("PvP 초상화 촬영 실패 %s %s"), *Member.ClassId.ToString(), *Error.ToString());
        Image->SetBrushResourceObject(Portraits[Index]);
        Image->SetVisibility(ESlateVisibility::Hidden);
        SetText(*this, FString::Printf(TEXT("PortraitStatus_%d"), Index), FText::FromString(Portraits[Index] ? TEXT("초상화 준비 중") : TEXT("초상화 없음")));
        const FText Name = Member.CharacterName.IsEmpty() ? FText::FromName(Member.MemberId) : FText::FromString(Member.CharacterName);
        const FPartySnapshotStats& Stats = bResolved ? Build.Stats : Member.Stats;
        ShowDetails(*this, Key, Name, Member.ClassId, Stats.CurrentHP, Stats.MaxHP, Stats.Speed);
    }
}

void USnapshotPreviewWidget::Refresh(const FGameplayViewState& View, bool bAllowCommands)
{
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    RefreshOpponents(View);
    TArray<const FRunPartyMember*> Members;
    for (const FRunPartyMember& Member : View.PartyMembers) if (Member.bCreated) Members.Add(&Member);
    Members.Sort([](const FRunPartyMember& Left, const FRunPartyMember& Right) { return Left.SlotIndex < Right.SlotIndex; });
    for (int32 Index = 0; Index < SnapshotPreview::Capacity; ++Index)
    {
        const FString Key = FString::Printf(TEXT("Ally_%d"), Index);
        UWidget* Tile = GetWidgetFromName(FName(*Key));
        if (!Tile) continue;
        Tile->SetVisibility(Members.IsValidIndex(Index) ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (!Members.IsValidIndex(Index)) continue;
        const FRunPartyMember& Member = *Members[Index];
        const FRunPartyCombatStatsView* Stats = View.SnapshotPartyStats.FindByPredicate([&Member](const FRunPartyCombatStatsView& Entry) { return Entry.CharacterId == Member.CharacterId; });
        SnapshotPreview::ShowDetails(*this, Key, Member.CharacterName, Member.ClassId, Member.CurrentHP, Stats ? Stats->MaxHP : 0.f, Stats ? Stats->Speed : 0.f);
    }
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
