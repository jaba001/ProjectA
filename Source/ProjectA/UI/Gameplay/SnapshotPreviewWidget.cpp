#include "UI/Gameplay/SnapshotPreviewWidget.h"
#include "UI/Theme/ProjectUIAudio.h"

#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "DataAsset/OpponentSnapshotCatalogDataAsset.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Misc/App.h"
#include "Profession/ProfessionBase.h"
#include "TimerManager.h"
#include "UI/Gameplay/SnapshotPortraitSession.h"
#include "Unit/EnemyUnit.h"
#include "Unit/PlayerUnit.h"

namespace SnapshotPreview
{
    constexpr int32 Capacity = 4;

    void SetText(UUserWidget& Widget, const FString& Id, const FText& Value)
    {
        if (UTextBlock* Text = Cast<UTextBlock>(Widget.GetWidgetFromName(FName(*Id)))) Text->SetText(Value);
    }

    // A long player name shrinks to the width the designer gave the heading.
    // 긴 유저 이름은 에디터에서 정한 제목 폭에 맞게 글자를 줄입니다.
    void ShowOwner(UUserWidget& Widget, const FString& OwnerName)
    {
        UTextBlock* Heading = Cast<UTextBlock>(Widget.GetWidgetFromName(TEXT("OpponentHeading")));
        if (!Heading) return;
        const FText Name = FText::FromString(OwnerName.IsEmpty() ? TEXT("상대 파티") : OwnerName);
        const UWidgetBlueprintGeneratedClass* Layout = Cast<UWidgetBlueprintGeneratedClass>(Widget.GetClass());
        const UTextBlock* Authored = Layout && Layout->GetWidgetTreeArchetype() ? Cast<UTextBlock>(Layout->GetWidgetTreeArchetype()->FindWidget(TEXT("OpponentHeading"))) : nullptr;
        FSlateFontInfo Font = (Authored ? Authored : Heading)->GetFont();
        const UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(Heading->Slot);
        if (Slot && FSlateApplication::IsInitialized())
        {
            const float Width = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Name, Font).X;
            if (Width > Slot->GetSize().X) Font.Size = FMath::Max(12.f, FMath::FloorToFloat(Font.Size * Slot->GetSize().X / Width));
        }
        Heading->SetFont(Font);
        Heading->SetText(Name);
    }

    FString Element(const TCHAR* Name, int32 Index)
    {
        return FString::Printf(TEXT("%s%s_%d"), Index >= Capacity ? TEXT("Ally") : TEXT(""), Name, Index % Capacity);
    }

    void ShowMember(UUserWidget& Widget, int32 Index, const FText& Name, FName ClassId, const FGameplayTagContainer& TownEffects)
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
        FText ClassText = Profession ? Profession->DisplayName : FText::FromName(ClassId);
        const FText Transformations = RunTownEffects::DescribeTransformations(TownEffects);
        if (!Transformations.IsEmpty()) ClassText = FText::Format(FText::FromString(TEXT("{0}  |  {1}")), ClassText, Transformations);
        SetText(Widget, Key + TEXT("Class"), ClassText);
    }
}

void USnapshotPreviewWidget::FinishPortraits()
{
    // Allow a short, nonblocking streaming window, then capture once more with the available detail and release the studio.
    // 화면을 멈추지 않고 잠시 로드를 기다린 뒤 준비된 질감으로 한 번 더 촬영하고 무대를 해제합니다.
    if (Session)
    {
        if (Session->IsStreaming())
        {
            GetWorld()->GetTimerManager().SetTimer(DetailTimer, this, &USnapshotPreviewWidget::FinishPortraits, 0.12f, false);
            return;
        }
        for (int32 Index = 0; Index < Portraits.Num(); ++Index)
        {
            if (!Session->Photograph(Index, Portraits[Index])) continue;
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
    UProjectUIAudio::BindControls(WidgetTree);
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
            Enemy.TownEffects = Member.TownEffects;
            EnemyName = Member.CharacterName.IsEmpty() ? FText::FromName(Member.MemberId) : FText::FromString(Member.CharacterName);
        }
        ShowMember(*this, SlotIndex, EnemyName, Enemy.ClassId, Enemy.TownEffects);

        FPortraitKey& Ally = Keys[Capacity + SlotIndex];
        FText AllyName;
        if (Allies.IsValidIndex(SlotIndex))
        {
            const FRunPartyMember& Member = *Allies[SlotIndex];
            const FRunPartyPortraitView* Portrait = View.FindPartyPortrait(Member.CharacterId);
            Ally.CharacterId = Member.CharacterId;
            Ally.ModelClass = Portrait ? Portrait->CombatClass.Get() : nullptr;
            Ally.ClassId = Member.ClassId;
            Ally.Appearance = Member.Appearance;
            Ally.EquipmentRevision = Member.Equipment.Revision;
            Ally.TownEffects = Member.TownGrowth.Effects;
            AllyName = Member.CharacterName;
        }
        ShowMember(*this, Capacity + SlotIndex, AllyName, Ally.ClassId, Ally.TownEffects);
    }
    if (PreviousCatalog == View.SnapshotOpponentCatalog && Keys == PreviousMembers) return;
    PreviousMembers = MoveTemp(Keys);
    PreviousCatalog = View.SnapshotOpponentCatalog;
    Portraits.SetNum(Capacity * 2);
    GetWorld()->GetTimerManager().ClearTimer(DetailTimer);
    Session.Reset();
    Session = FSnapshotPortraitSession::Create(Portraits.Num());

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
        if (Session && Index >= Capacity)
        {
            Model = Session->PoseMember(Key.ModelClass.Get(), *Allies[Index - Capacity], Error);
        }
        else if (Session && Catalog)
        {
            FSnapshotResolvedBuild Build;
            const FPartySnapshotMember& Member = View.SnapshotOpponentMembers[Index];
            if (Catalog->ResolveBuild(Member, Build, Error, &Items)) Model = Session->Pose(Catalog->EnemyClasses.FindRef(Member.ClassId), Member.Appearance, Build.bHasLoadout, Build.Visuals, Member.TownEffects);
        }
        if (Model)
        {
            Portraits[Index] = Session->AddModel(Index, *Model, FIntPoint(512, 512));
            Image->SetBrushResourceObject(Portraits[Index]);
        }
        else if (FApp::CanEverRender()) UE_LOG(LogTemp, Warning, TEXT("PvP 초상화 촬영 실패 %s %s"), *Key.ClassId.ToString(), *Error.ToString());
        SetText(*this, Element(TEXT("PortraitStatus"), Index), FText::FromString(Model ? TEXT("초상화 준비 중") : TEXT("초상화 없음")));
    }
    if (Session)
    {
        Session->BeginStreaming();
        GetWorld()->GetTimerManager().SetTimer(DetailTimer, this, &USnapshotPreviewWidget::FinishPortraits, 0.55f, false);
    }
}

void USnapshotPreviewWidget::Refresh(const FGameplayViewState& View, bool bAllowCommands)
{
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    RefreshTeams(View);
    SnapshotPreview::ShowOwner(*this, View.SnapshotOpponentName);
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
