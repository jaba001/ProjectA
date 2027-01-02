#include "UI/Gameplay/InventorySkillRow.h"
#include "UI/Theme/ProjectUIAudio.h"

#include "Blueprint/DragDropOperation.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Controller/GameplayPlayerController.h"
#include "Game/Run/RunSkillDependencies.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "Components/VerticalBox.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunWeaponActives.h"
#include "GameFramework/PlayerController.h"
#include "ProjectA.h"
#include "UI/Gameplay/InventoryWidget.h"
#include "UI/Theme/DemonicUITheme.h"
#include "UI/Theme/SkillIconSet.h"

namespace
{
    using FDetail = RunItemPresentation::FItemSkillDetails;

    FDetail DescribeSkill(const USkillDefinitionDataAsset* Skill, const TArray<FRunEquipmentVisual>& Equipment)
    {
        FDetail Detail;
        if (!Skill)
        {
            Detail.Name = FText::FromString(TEXT("스킬 정보를 불러올 수 없습니다."));
            return Detail;
        }
        Detail.SkillAsset = FSoftObjectPath(Skill);
        Detail.Name = RunItemPresentation::SkillName(Skill);
        Detail.Description = RunItemPresentation::SkillDescription(Skill);
        FCombatRoundSkill Action;
        FText Error;
        if (!Skill->ResolveRoundSkill(Action, Error))
        {
            Detail.Stats = Error;
            return Detail;
        }
        float Damage = 0.f;
        if (Action.bUseEquippedWeaponDamage && EquipmentCombatRules::ResolveDamage(Equipment, Action.DamageWeaponSlot, Damage)) Action.Power = Damage;
        const FText Format = FText::FromString(TEXT("위력 {0} · MP {1} · 선딜 {2}초"));
        Detail.Stats = FText::Format(Format, FText::AsNumber(Action.Power), FText::AsNumber(Action.MPCost), FText::AsNumber(Action.WindupSeconds));
        return Detail;
    }
}

void UInventorySkillRow::ShowSkill(const FDetail& Detail, FGameplayTag ActiveTag, const FText& Source, const USkillIconSet* Icons)
{
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.StyleInset(SkillCard);
    Theme.StyleText(SkillName, true);
    SkillName->SetText(Detail.Name);
    if (Detail.Color != FLinearColor::White) SkillName->SetColorAndOpacity(Detail.Color);
    SkillSource->SetText(Source);
    SkillSource->SetVisibility(Source.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    CastChecked<UProjectATextBlock>(SkillValues)->EnableStatusIcons();
    CastChecked<UProjectATextBlock>(SkillCondition)->EnableStatusIcons();
    SkillValues->SetText(Detail.Stats);
    SkillCondition->SetText(Detail.Description);
    SkillCondition->SetVisibility(Detail.Description.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
    for (UTextBlock* Text : {SkillName.Get(), SkillSource.Get(), SkillValues.Get(), SkillCondition.Get()}) Text->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
    const FSkillIconTile* Tile = Icons ? Icons->Find(ActiveTag, Detail.SkillAsset) : nullptr;
    if (Tile && Tile->Texture)
    {
        FSlateBrush Brush;
        Brush.SetResourceObject(Tile->Texture);
        Brush.SetUVRegion(FBox2D(Tile->UVMin, Tile->UVMax));
        Brush.SetImageSize(FVector2D(RunItemPresentation::IconSize));
        SkillIcon->SetBrush(Brush);
        return;
    }
    const auto* Skill = Cast<USkillDefinitionDataAsset>(Detail.SkillAsset.TryLoad());
    if (Skill && Skill->SkillIcon) SkillIcon->SetBrushFromTexture(Skill->SkillIcon);
    else Theme.SetItemIcon(SkillIcon, FGameplayTagContainer(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Spellbook"))));
}

void UInventorySkillRow::SetPriority(const FRunSkillCommand& Command, const TArray<FName>& Order, int32 Index, bool bEditable)
{
    Request = Command;
    Request.Source = Order[Index];
    if (Request.Mode == ERunSkillMode::Auto) Request.Mode = ERunSkillMode::Priority;
    Previous = Index > 0 ? Order[Index - 1] : NAME_None;
    Next = Order.IsValidIndex(Index + 1) ? Order[Index + 1] : NAME_None;
    bMovable = bEditable && Order.Num() > 1;
    SetVisibility(ESlateVisibility::Visible);
    if (Command.Mode != ERunSkillMode::Auto) SkillName->SetText(FText::Format(FText::FromString(TEXT("{0}. {1}")), FText::AsNumber(Index + 1), SkillName->GetText()));
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.StyleButton(Button_SkillUp);
    Theme.StyleButton(Button_SkillDown);
    Button_SkillUp->SetIsEnabled(bMovable && !Previous.IsNone());
    Button_SkillDown->SetIsEnabled(bMovable && !Next.IsNone());
    Button_SkillUp->OnClicked.AddUniqueDynamic(this, &UInventorySkillRow::MoveUp);
    Button_SkillDown->OnClicked.AddUniqueDynamic(this, &UInventorySkillRow::MoveDown);
}

void UInventorySkillRow::MoveUp()
{
    MoveTo(Previous);
}

void UInventorySkillRow::MoveDown()
{
    MoveTo(Next);
}

void UInventorySkillRow::MoveTo(FName Destination)
{
    AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (!Controller || !bMovable
        || Destination.IsNone()
        || Destination == Request.Source) return;
    FRunSkillCommand Change = Request;
    Change.Destination = Destination;
    Controller->RequestSkillPriority(Change);
}

FReply UInventorySkillRow::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
    if (bMovable && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton) return UWidgetBlueprintLibrary::DetectDragIfPressed(MouseEvent, this, EKeys::LeftMouseButton).NativeReply;
    return Super::NativeOnMouseButtonDown(Geometry, MouseEvent);
}

void UInventorySkillRow::NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& MouseEvent, UDragDropOperation*& OutOperation)
{
    if (!bMovable) return;
    UInventorySkillRow* Preview = CreateWidget<UInventorySkillRow>(GetOwningPlayer(), GetClass());
    if (!Preview) return;
    Preview->SkillName->SetText(SkillName->GetText());
    Preview->SkillIcon->SetBrush(SkillIcon->GetBrush());
    Preview->SkillSource->SetText(FText::FromString(TEXT("원하는 순서로 이동")));
    Preview->Button_SkillUp->SetVisibility(ESlateVisibility::Collapsed);
    Preview->Button_SkillDown->SetVisibility(ESlateVisibility::Collapsed);
    Preview->SetVisibility(ESlateVisibility::HitTestInvisible);
    UDemonicUITheme::Get().StyleInset(Preview->SkillCard);
    UDragDropOperation* Drag = NewObject<UDragDropOperation>(this);
    Drag->Payload = this;
    Drag->DefaultDragVisual = Preview;
    Drag->Pivot = EDragPivot::CenterCenter;
    OutOperation = Drag;
    UProjectUIAudio::Play(this, EProjectUISound::Drag);
}

bool UInventorySkillRow::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation)
{
    UInventorySkillRow* From = Operation ? Cast<UInventorySkillRow>(Operation->Payload) : nullptr;
    if (!From || !bMovable
        || From->Request.CharacterId != Request.CharacterId
        || From->Request.ExpectedRevision != Request.ExpectedRevision) return false;
    From->MoveTo(Request.Source);
    return true;
}

void UInventoryWidget::RefreshSkills(const FGameplayViewState& View, const FRunPartyMember& Member, const TArray<FRunEquipmentVisual>& Equipment)
{
    UClass* RowClass = LoadClass<UInventorySkillRow>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_InventorySkillRow.WBP_InventorySkillRow_C"));
    if (!RowClass)
    {
        UE_LOG(LogProjectA, Warning, TEXT("WBP_InventorySkillRow를 찾을 수 없습니다."));
        SkillStatusText->SetText(FText::FromString(TEXT("스킬 목록을 불러올 수 없습니다.")));
        return;
    }
    const USkillIconSet* Icons = Cast<USkillIconSet>(USkillIconSet::DefaultPath().TryLoad());
    const auto AddSkill = [&](FDetail Detail, FGameplayTag ActiveTag, const FCombatRoundSkill* Timed, bool bLesson = false, const FCombatRoundSkill* Teaching = nullptr)
    {
        TArray<FText> Sources;
        if (Teaching)
        {
            const FString After = Teaching->EffectTags.HasTagExact(ProjectACombatTags::Skill_Town_TeachingOnly) ? TEXT("이후 사용 종료") : FString::Printf(TEXT("이후 MP %d"), Teaching->MPCost);
            Sources.Add(FText::FromString(TEXT("성직자의 가르침 · 전투당 3회 무료 · ") + After));
        }
        if (bLesson) Sources.Add(FText::FromString(TEXT("마법학교 특별 수업 · 전투 내내 무료")));
        if (ActiveTag.IsValid() && ActiveTag == RunTownEffects::Soul(Member.TownGrowth.Effects))
        {
            Sources.Add(FText::FromString(TEXT("영혼석 · 장착자 MP 사용")));
        }
        for (const FRunEquipmentSlot& Equipped : Member.Equipment.Slots)
        {
            if (!Member.Items.IsValidIndex(Equipped.ItemIndex)) continue;
            const FRunItemDefinition& Item = Member.Items[Equipped.ItemIndex];
            if (ActiveTag.IsValid())
            {
                if (!Item.Tags.HasTagExact(ActiveTag)) continue;
            }
            else
            {
                // Saved copies carry the same skill tuning as combat, including any granted skill variations.
                // 부여 스킬의 변형과 수치는 전투에 쓰는 저장 사본에서 가져옵니다.
                const auto Details = RunItemPresentation::SkillDetails(Item);
                const auto* Source = Details.FindByPredicate([&Detail](const FDetail& Entry) { return Entry.SkillAsset == Detail.SkillAsset; });
                if (!Source) continue;
                if (Sources.IsEmpty()) Detail = *Source;
            }
            Sources.Add(RunItemPresentation::Name(Item, View.ItemRarities));
        }
        if (Timed)
        {
            Detail.Stats = FText::Format(FText::FromString(TEXT("기본 · {0}")), Detail.Stats);
            const FString Timing = FString::Printf(TEXT("민첩 반영 · 충전 %g초 · 선딜 %.2f초"), Timed->CooldownSeconds, Timed->WindupSeconds);
            Detail.Stats = FText::Join(FText::FromString(TEXT("\n")), Detail.Stats, FText::FromString(Timing));
        }
        UInventorySkillRow* Row = CreateWidget<UInventorySkillRow>(GetOwningPlayer(), RowClass);
        if (!Row) return;
        Row->ShowSkill(Detail, ActiveTag, FText::Join(FText::FromString(TEXT(" · ")), Sources), Icons);
        InventorySkills->AddChildToVerticalBox(Row);
    };

    FText Error;
    const AGameplayPlayerController* Owner = GetOwningPlayer<AGameplayPlayerController>();
    const bool bEditable = Member.bHasSkillLoadout
        && Member.Equipment.bHasLoadout
        && Owner && Owner->CanChangeEquipment(View, Member.CharacterId);
    SkillCommand = {};
    SkillCommand.CharacterId = Member.CharacterId;
    SkillCommand.ExpectedRevision = Member.Equipment.Revision;
    SkillCommand.Mode = Member.SkillPriority.Mode;
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.StyleButton(Button_SkillAuto, SkillCommand.Mode == ERunSkillMode::Auto);
    Theme.StyleButton(Button_SkillPriority, SkillCommand.Mode == ERunSkillMode::Priority);
    Theme.StyleButton(Button_SkillCycle, SkillCommand.Mode == ERunSkillMode::Cycle);
    for (UButton* Button : {Button_SkillAuto.Get(), Button_SkillPriority.Get(), Button_SkillCycle.Get()}) Button->SetIsEnabled(bEditable);
    TArray<FName> Order;
    if (Member.bHasSkillLoadout)
    {
        TArray<FCombatRoundSkill> Actions;
        TMap<FName, FSoftObjectPath> Assets;
        if (!RunSkillPriority::Collect(Member, Equipment, Actions, Assets, Error))
        {
            SkillStatusText->SetText(Error);
            return;
        }
        TArray<FName> Active;
        for (const FCombatRoundSkill& Action : Actions) Active.Add(Action.SkillId);
        Order = Member.SkillPriority.Arrange(Active);
        const FRunPartyPortraitView* Profile = View.FindPartyPortrait(Member.CharacterId);
        const float Speed = Profile ? Profile->Agility : 10.f;
        const RunTownEffects::FRule Town = RunTownEffects::Combine(Member.TownGrowth.Effects);
        const float ActionSpeed = FMath::Max(0.01f, Town.ActionSpeed);
        for (FName Id : Order)
        {
            FCombatRoundSkill Action = *Actions.FindByPredicate([Id](const FCombatRoundSkill& Entry) { return Entry.SkillId == Id; });
            const float Gauge = FMath::Max(0.1f, Action.CooldownSeconds * Town.ChargeScale / ActionSpeed) * CombatRoundRules::ChargeGaugePerSecond;
            Action.CooldownSeconds = FMath::CeilToInt32((Gauge - 0.001f) / CombatRoundRules::ChargePerTick(Speed)) * CombatRoundRules::ChargeTickSeconds;
            Action.WindupSeconds *= CombatRoundRules::SkillTimeScale(Speed) / ActionSpeed;
            const FCombatRoundSkill* Teaching = Action.EffectTags.HasTagExact(ProjectACombatTags::Skill_Town_Teaching) ? &Action : nullptr;
            const bool bLesson = Action.EffectTags.HasTagExact(ProjectACombatTags::Skill_Town_Lesson);
            if (const FSoftObjectPath* Path = Assets.Find(Id); Path && !bLesson)
            {
                FDetail Detail = DescribeSkill(Cast<USkillDefinitionDataAsset>(Path->TryLoad()), Equipment);
                AddSkill(Detail, FGameplayTag(), &Action, false, Teaching);
                continue;
            }
            const bool bFree = Town.FreeWeapon.IsValid() && Equipment.ContainsByPredicate([&](const FRunEquipmentVisual& Item)
            {
                return Item.ItemTags.HasTag(Town.FreeWeapon)
                    && ((Action.DamageWeaponSlot.IsValid() && Action.DamageWeaponSlot == Item.SlotTag) || Item.ItemTags.HasTagExact(FGameplayTag::RequestGameplayTag(Id, false)));
            });
            if (bFree || bLesson) Action.MPCost = 0;
            const RunWeaponActives::FPreview Preview = RunWeaponActives::PreviewEquipped(Action, &Equipment);
            FDetail Detail;
            Detail.SkillAsset = Preview.Asset;
            Detail.Name = Preview.Name;
            Detail.Stats = Preview.Values;
            Detail.Description = Preview.Condition;
            const FText Supply = RunSkillDependencies::DescribeSupply(Action, Actions, Equipment);
            if (!Supply.IsEmpty()) Detail.Description = FText::Join(FText::FromString(TEXT("\n")), Detail.Description, Supply);
            if (bLesson && Profile)
            {
                const float Damage = (EquipmentCombatRules::LessonPower(Equipment) + FMath::Max(Profile->Strength, Profile->Intelligence)) * Action.Variant.PowerScale;
                Detail.Stats = FText::Format(FText::FromString(TEXT("마법 피해 {0} · MP 무료\n{1}")), FText::AsNumber(Damage), Detail.Stats);
            }
            else if (bFree || bLesson) Detail.Stats = FText::Join(FText::FromString(TEXT(" · ")), Detail.Stats, FText::FromString(TEXT("MP 무료")));
            AddSkill(Detail, Preview.Tag, nullptr, bLesson, Teaching);
        }
    }
    else
    {
        const APlayerController* Controller = GetOwningPlayer();
        const UGameInstance* Instance = GetGameInstance();
        const URunStateSubsystem* Run = Controller && Controller->HasAuthority()
            && Instance ? Instance->GetSubsystem<URunStateSubsystem>() : nullptr;
        TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
        if (!Run
            || !Run->PartyDefinition
            || !Run->PartyDefinition->ResolveMemberSkills(Member, Skills, Error))
        {
            SkillStatusText->SetText(FText::FromString(TEXT("이전 저장의 장착 스킬 정보를 불러올 수 없습니다.")));
            return;
        }
        for (const auto& Skill : Skills) AddSkill(DescribeSkill(Skill, Equipment), FGameplayTag(), nullptr);
    }
    const int32 Count = InventorySkills->GetChildrenCount();
    if (Count == 0)
    {
        SkillStatusText->SetText(FText::FromString(TEXT("보유한 스킬이 없습니다.")));
        return;
    }
    if (Count != Order.Num())
    {
        SkillStatusText->SetText(FText::FromString(TEXT("스킬 순서를 변경할 수 없습니다.")));
        return;
    }
    for (int32 Index = 0; Index < Count; ++Index)
    {
        CastChecked<UInventorySkillRow>(InventorySkills->GetChildAt(Index))->SetPriority(SkillCommand, Order, Index, bEditable);
    }
    const TCHAR* Hint = TEXT("자동 · 드래그나 위·아래로 순서 지정");
    if (SkillCommand.Mode == ERunSkillMode::Priority) Hint = TEXT("지정 · 매번 첫 순서부터 선택");
    if (SkillCommand.Mode == ERunSkillMode::Cycle) Hint = TEXT("순환 · 직전 공격 다음부터 선택");
    SkillStatusText->SetText(FText::FromString(FString::Printf(TEXT("%s\n위기 지원·차단 우선  /  민첩 반영"), Hint)));
}
