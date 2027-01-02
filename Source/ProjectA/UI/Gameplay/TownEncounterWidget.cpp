#include "UI/Gameplay/TownEncounterWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Controller/GameplayPlayerController.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunMirageShop.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunTownEncounters.h"
#include "Game/Run/RunRobots.h"
#include "Game/Run/RunTownMiddleEvents.h"
#include "Game/Run/RunTownRituals.h"
#include "Game/Run/RunFixedEvents.h"
#include "Game/Run/RunTownEarlyEvents.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UI/Theme/ProjectUIAudio.h"
#include "Game/Run/RunWeaponActives.h"
#include "Game/Run/RunWorkshop.h"
#include "Game/Run/RunInscription.h"
#include "Game/Run/RunTownContracts.h"
#include "ProjectA.h"
#include "UI/Gameplay/GoldInterestTooltipWidget.h"
#include "UI/Gameplay/RunItemPresentation.h"
#include "UI/Gameplay/TownEncounterOption.h"
#include "UI/Theme/DemonicUITheme.h"

using namespace RunTownEncounters;

namespace
{
    FText Compare(const TCHAR* Name, float Before, float After)
    {
        const FNumberFormattingOptions Format = FNumberFormattingOptions().SetMaximumFractionalDigits(0);
        const FText Old = FText::AsNumber(Before, &Format);
        const FText New = FText::AsNumber(After, &Format);
        if (Old.EqualTo(New)) return FText::Format(FText::FromString(TEXT("{0}  {1}")), FText::FromString(Name), Old);
        return FText::Format(FText::FromString(TEXT("{0}  {1}  →  {2}")), FText::FromString(Name), Old, New);
    }

    // A closed encounter that also lists the time after the quest is still ahead; otherwise its time has passed.
    // 닫힌 인카운터의 이용 시점에 퀘스트 이후가 있으면 아직 오지 않은 것이고 없으면 지나간 것입니다.
    bool OpensAfterQuest(const FRunTownEncounterView& State, const FEncounter& Encounter)
    {
        return State.bClosedByTiming && Encounter.Timings.HasTagExact(GetAfterQuestTag());
    }

    const FRunShopBuyerView* FindResources(const FGameplayViewState& View, FGuid Id)
    {
        return View.ResourceViews.FindByPredicate([Id](const FRunShopBuyerView& Entry) { return Entry.CharacterId == Id; });
    }

    struct FLessonPreview
    {
        FText Description;
        FText Detail;
        FText Tooltip;
        bool bFromWeapon = false;
    };

    bool PreviewLesson(const TArray<FRunEquipmentVisual>& Equipment, const FRunPartyPortraitView& Profile, const FGameplayTagContainer& Effects,
        const FOption& Option, FLessonPreview& Out, FText& Error)
    {
        // Resolve one hypothetical lesson at a time without changing the learner or rolling a new weapon.
        // 수강자의 상태나 무기를 바꾸지 않고 각 수업만 적용한 상태로 미리 봅니다.
        FGameplayTagContainer Proposed = Effects;
        Proposed.AddTag(Option.Effect);
        FCombatRoundUnitView Unit;
        Unit.UnitId = 0;
        TArray<FCombatRoundSkill> Actions;
        TSet<FSoftObjectPath> Replaced;
        if (!RunWeaponActives::Append(Equipment, Unit, Actions, Replaced, Error, Proposed)) return false;
        const FCombatRoundSkill* Lesson = Actions.FindByPredicate([](const FCombatRoundSkill& Skill) { return Skill.EffectTags.HasTagExact(ProjectACombatTags::Skill_Town_Lesson); });
        if (!Lesson) return false;
        const RunWeaponActives::FPreview Preview = RunWeaponActives::PreviewEquipped(*Lesson, &Equipment);
        if (!Preview.Tag.IsValid()) return false;
        const float Damage = (EquipmentCombatRules::LessonPower(Equipment) + FMath::Max(Profile.Strength, Profile.Intelligence)) * Lesson->Variant.PowerScale;
        Out.Description = FText::Format(FText::FromString(TEXT("마법 피해 {0} · 기본 효과 {1}")), FText::AsNumber(Damage), Option.Description);
        Out.Detail = Preview.Values;
        Out.bFromWeapon = Equipment.ContainsByPredicate([&Preview](const FRunEquipmentVisual& Item) { return Item.ItemTags.HasTagExact(Preview.Tag); });
        const FText Source = FText::FromString(Out.bFromWeapon ? TEXT("무기와 같은 스킬입니다. 배우면 하나로 합쳐지고 MP를 쓰지 않습니다.") : TEXT("MP 무료 · 무기를 바꿔도 계속 사용합니다."));
        Out.Tooltip = FText::Join(FText::FromString(TEXT("\n")), TArray<FText>{Preview.Name, Out.Description, Preview.Values, Preview.Condition, Source});
        return true;
    }

    bool IsWorkshop(EMode Mode)
    {
        return Mode == EMode::Exchange || Mode == EMode::Forge
            || Mode == EMode::Inscribe;
    }

    const TCHAR* WorkshopGrade(int32 Rank)
    {
        static const TCHAR* const Grades[] = {TEXT("흰색"), TEXT("초록색"), TEXT("파란색"), TEXT("보라색"), TEXT("주황색")};
        return Rank >= 0 && Rank < static_cast<int32>(UE_ARRAY_COUNT(Grades)) ? Grades[Rank] : TEXT("등급 없음");
    }

    FText WorkshopName(const FRunItemDefinition& Item)
    {
        return FText::FromString(FString::Printf(TEXT("[%s] %s"), WorkshopGrade(RunWorkshop::Rank(Item)), *RunItemPresentation::BaseName(Item).ToString()));
    }

    const TCHAR* MaterialSource(const FRunItemDefinition& Item)
    {
        if (Item.Tags.HasTag(RunItemCatalog::GetMonsterUniqueTag())) return TEXT("몬스터 유니크");
        if (Item.Tags.HasTag(RunItemCatalog::GetTownSpecialtyTag())) return TEXT("특산품");
        return nullptr;
    }

    const TCHAR* MaterialExclusion(const FRunPartyMember& Guest, int32 Index, bool bForge)
    {
        if (RunEquipmentRules::IsItemEquipped(Guest, Index)) return TEXT("착용 중 · 장착을 해제하세요.");
        const FRunItemDefinition& Item = Guest.Items[Index];
        if (RunEquipmentRules::IsStartingOutfit(Item)) return TEXT("시작 복장은 맡길 수 없습니다.");
        if (!Item.Tags.HasTag(RunItemCatalog::GetEquipmentTag())) return TEXT("장비만 맡길 수 있습니다.");
        const int32 Rank = RunWorkshop::Rank(Item);
        if (Rank == INDEX_NONE) return TEXT("등급을 확인할 수 없는 장비입니다.");
        if (Rank == 4) return TEXT("주황색 장비는 맡길 수 없습니다.");
        if (bForge && Rank == 3) return TEXT("보라색 장비는 합성할 수 없습니다.");
        if (!Item.ItemInstanceId.IsValid() || Item.ItemId.IsNone()) return TEXT("개별 장비를 구분할 수 없습니다.");
        return TEXT("재료로 사용할 수 없는 장비입니다.");
    }

    FText WorkshopChances(bool bForge, int32 Rank)
    {
        if (!bForge) return FText::FromString(TEXT("같은 등급의 다른 장비 100%\n무기·보조, 투구, 갑옷, 장갑,\n신발, 액세서리 각 1/6"));
        if (Rank == INDEX_NONE) return FText::FromString(TEXT("성공 75% · 한 등급 상승\n대성공 20% · 셋 중 하나\n걸작 5% · 두 등급 상승\n파란색은 75% / 25% / 0%"));
        const TCHAR* Next = WorkshopGrade(Rank + 1);
        if (Rank == 2) return FText::FromString(TEXT("성공 75% · 보라색 1개\n대성공 25% · 보라색 3개 중 1개\n걸작 없음"));
        return FText::FromString(FString::Printf(TEXT("성공 75%% · %s 1개\n대성공 20%% · %s 3개 중 1개\n걸작 5%% · %s 1개"), Next, Next, WorkshopGrade(Rank + 2)));
    }
}

UTownEncounterWidget::UTownEncounterWidget()
{
    OptionClass = TSoftClassPtr<UTownEncounterOption>(FSoftObjectPath(TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_TownEncounterOption.WBP_TownEncounterOption_C")));
}

void UTownEncounterWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.ApplyControls(WidgetTree);
    Theme.StylePanel(EncounterPanel);
    Theme.StyleInset(GuestPanel);
    Theme.StyleSlot(DicePanel, true);
    Theme.StyleButton(Button_Use, true);
    Button_Use->OnClicked.AddUniqueDynamic(this, &UTownEncounterWidget::Use);
    Button_Leave->OnClicked.AddUniqueDynamic(this, &UTownEncounterWidget::Leave);
    Button_WagerLess->OnClicked.AddUniqueDynamic(this, &UTownEncounterWidget::WagerLess);
    Button_WagerMore->OnClicked.AddUniqueDynamic(this, &UTownEncounterWidget::WagerMore);
    Button_WagerMinimum->OnClicked.AddUniqueDynamic(this, &UTownEncounterWidget::WagerMinimum);
    Button_WagerHalf->OnClicked.AddUniqueDynamic(this, &UTownEncounterWidget::WagerHalf);
    Button_WagerAll->OnClicked.AddUniqueDynamic(this, &UTownEncounterWidget::WagerAll);
}

void UTownEncounterWidget::NativeOnActivated()
{
    // CommonUI can reuse this widget for the next town, so every visit starts without a selection.
    // 다음 마을에서 같은 위젯을 재사용할 수 있어 방문할 때마다 선택을 비우고 시작합니다.
    SelectEncounter(NAME_None);
    Super::NativeOnActivated();
}

UWidget* UTownEncounterWidget::NativeGetDesiredFocusTarget() const
{
    return Button_Leave;
}

void UTownEncounterWidget::Refresh()
{
    if (const auto* Controller = GetOwningPlayer<AGameplayPlayerController>()) RefreshService(Controller->GetCurrentViewState());
}

void UTownEncounterWidget::RefreshService(const FGameplayViewState& View)
{
    const AGameplayPlayerController* Controller = GetOwningPlayer<AGameplayPlayerController>();
    const FGuid Id = Controller ? Controller->GetInventoryCharacterId(View) : FGuid();
    const FRunPartyMember* Guest = View.FindCreatedMember(Id);
    const FRunShopBuyerView* Resources = FindResources(View, Id);
    if (Guest && Resources && Controller->IsVisitingVillageChief())
    {
        ShowVillageChief(View, *Guest, Controller->CanChangeEquipment(View, Id));
        return;
    }
    if (!Guest || !Resources
        || Resources->Encounters.IsEmpty())
    {
        DeactivateWidget();
        return;
    }
    if (!Resources->Encounters.ContainsByPredicate([this](const FRunTownEncounterView& Entry) { return Entry.EncounterId == SelectedEncounter; })) SelectEncounter(NAME_None);
    bHasList = Resources->Encounters.Num() > 1;
    if (!bHasList && SelectedEncounter.IsNone()) SelectEncounter(Resources->Encounters[0].EncounterId);
    if (LeaveLabel) LeaveLabel->SetText(FText::FromString(bHasList && !SelectedEncounter.IsNone() ? TEXT("목록으로") : TEXT("나가기")));
    const FRunTownEncounterView* State = Resources->Encounters.FindByPredicate([this](const FRunTownEncounterView& Entry) { return Entry.EncounterId == SelectedEncounter; });
    const FEncounter* Encounter = Find(SelectedEncounter);
    if (!State || !Encounter)
    {
        ShowEncounterList(View, *Resources, *Guest);
        return;
    }
    const bool bWaiting = Controller->IsTownServicePending();
    const bool bShared = Encounter->bPairTarget && View.bPersonalTown;
    const FRunTownPairView* Pair = bShared ? State->Pairs.FindByPredicate([this](const auto& Entry) { return Entry.PartnerId == SelectedPartner; }) : nullptr;
    const auto* Sent = State->Pairs.FindByPredicate([](const auto& Entry) { return Entry.OfferId.IsValid() && !Entry.bIncoming; });
    const FGuid Offer = Pair ? Pair->OfferId : FGuid();
    if (Offer != PairOfferId) bConfirming = false;
    PairOfferId = Offer;
    bWithdrawPair = Offer.IsValid() && !Pair->bIncoming;
    const bool bUsesLeft = State->Remaining > 0;
    const bool bCanUse = Controller->CanChangeEquipment(View, Id) && bUsesLeft && !State->bClosedByTiming;
    const int32 Uses = Pair ? Pair->Uses : State->Uses;
    if (!State->VisibleOptions.IsEmpty() && !State->VisibleOptions.Contains(SelectedOption)) SelectedOption = NAME_None;
    if (DisplayedUses != Uses) bConfirming = false;
    if (DisplayedUses != Uses && Encounter->Mode == EMode::GiantFeast) SelectedOption = NAME_None;
    DisplayedUses = Uses;
    Balanced = Guest->Gold;
    Wager = FMath::Clamp(Wager, 1, FMath::Max(1, Balanced));

    EncounterTitle->SetText(Encounter->Name);
    EncounterGuide->SetText(Encounter->Guide);
    ShowSpeech(GetDialogue(View.EncounterProgress.TownTag, EDialogueScene::EncounterDetail, !bUsesLeft && State->Uses > 0, Encounter->Id));
    Balance->SetText(FText::Format(FText::FromString(TEXT("보유 골드  {0}G")), FText::AsNumber(Guest->Gold)));
    UGoldInterestTooltipWidget::Refresh(Balance, View, Guest);
    if (State->BellTone > 0)
    {
        UsesText->SetText(FText::FromString(bUsesLeft ? TEXT("원석 선택 1회") : TEXT("선택 완료")));
        const TPair<int32, int32> Signature(RunTownServices::VisitNumber(View.EncounterProgress.AfterCompletedNodeCount), Uses);
        const auto* Heard = HeardBells.Find(Id);
        if (bCanUse && (!Heard || *Heard != Signature))
        {
            HeardBells.Add(Id, Signature);
            const auto* Set = LoadObject<UProjectUISoundSet>(nullptr, TEXT("/Game/User_JeHoon/UI/Shared/DA_UISounds.DA_UISounds"));
            if (Set)
            {
                USoundBase* Sound = Set->Sounds.FindRef(EProjectUISound::Notice);
                if (Sound) UGameplayStatics::PlaySound2D(this, Sound, Set->Volume, 0.55f + State->BellTone * 0.25f);
            }
            SelectedOption = NAME_None;
        }
    }
    else if (Encounter->Uses == 0) UsesText->SetText(FText::FromString(TEXT("이용 횟수  제한 없음")));
    else UsesText->SetText(FText::Format(FText::FromString(TEXT("남은 횟수  {0} / {1}")), State->Remaining, Encounter->Uses));

    if (!Encounter->bPartyTarget || bShared || (Encounter->bPairTarget && !Encounter->StoryId.IsNone())) SelectedTarget = Id;
    if (RunTownRituals::IsRitual(Encounter->Mode) || RunTownMiddleEvents::Handles(*Encounter))
    {
        WagerPanel->SetVisibility(ESlateVisibility::Collapsed);
        DicePanel->SetVisibility(ESlateVisibility::Collapsed);
        GuestName->SetText(Guest->CharacterName);
        StatMana->SetText(FText::GetEmpty());
        StatStrength->SetText(FText::GetEmpty());
        StatAgility->SetText(FText::GetEmpty());
        StatIntelligence->SetText(FText::GetEmpty());
        StatEffects->SetText(FText::GetEmpty());
        EncounterResult->SetText(State->Last.Item);
        int32 Rows = 0;
        bool bPicked = false;
        for (const FRunRitualOption& Choice : State->Rituals)
        {
            auto* Row = GetRow(Rows++);
            if (!Row) continue;
            const bool bChosen = Choice.Id == SelectedOption;
            Row->Show(Choice.Name, Choice.Detail, Choice.Result, bChosen, bCanUse && !bWaiting);
            Row->SetToolTipText(FText::Join(FText::FromString(TEXT("\n")), Choice.Detail, Choice.Result));
            Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickOption, Choice.Id);
            if (bChosen)
            {
                StatEffects->SetText(Choice.Result);
                bPicked = true;
            }
        }
        for (int32 Index = Rows; Index < OptionList->GetChildrenCount(); ++Index) OptionList->GetChildAt(Index)->SetVisibility(ESlateVisibility::Collapsed);
        if (!bPicked) bConfirming = false;
        FText Notice = FText::FromString(TEXT("원하는 항목을 고르세요."));
        if (!bUsesLeft) Notice = FText::FromString(TEXT("이번 방문에는 더 이용할 수 없습니다."));
        else if (!State->MiddleNotice.IsEmpty() && !bPicked) Notice = State->MiddleNotice;
        else if (!Rows) Notice = FText::FromString(TEXT("조건에 맞는 캐릭터가 없습니다."));
        else if (bConfirming) Notice = Encounter->ConfirmLabel;
        else if (bPicked) Notice = FText::GetEmpty();
        EncounterStatus->SetText(Notice);
        UseLabel->SetText(bConfirming ? FText::FromString(TEXT("확정")) : Encounter->ActionLabel);
        if (bConfirming && LeaveLabel) LeaveLabel->SetText(FText::FromString(TEXT("취소")));
        Button_Use->SetIsEnabled(bCanUse && !bWaiting && bPicked);
        return;
    }
    if (RunTownContracts::IsContract(Encounter->Mode))
    {
        ShowContract(View, *Guest, *State, *Encounter, bCanUse && !bWaiting);
        return;
    }
    if (IsWorkshop(Encounter->Mode))
    {
        ShowWorkshop(View, *Guest, *State, *Encounter, bCanUse && !State->bClosedByGroup, bWaiting);
        return;
    }
    if (Encounter->Mode == EMode::Mirage)
    {
        ShowMirage(View, *Guest, *State, bCanUse, bWaiting);
        return;
    }
    const FRunPartyMember* Target = View.FindCreatedMember(SelectedTarget);
    const FOption* Option = Encounter->FindOption(SelectedOption);
    if (Option && !RunTownEarlyEvents::Visible(*Option, State->Uses))
    {
        SelectedOption = NAME_None;
        Option = nullptr;
        bConfirming = false;
    }
    const int32 RobotChoice = Encounter->Options.IndexOfByPredicate([&](const FOption& Entry) { return Entry.Id == SelectedOption; });
    const int32 RobotPrice = State->RobotCosts.IsValidIndex(RobotChoice) ? State->RobotCosts[RobotChoice] : INDEX_NONE;
    const auto Owns = [](const FRunPartyMember& Member, const FOption& Entry) { return Entry.Effect.IsValid() && Member.TownGrowth.Effects.HasTagExact(Entry.Effect); };
    static const FGameplayTag LessonTag = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Lesson"));
    const bool bLessons = Encounter->Options.ContainsByPredicate([](const FOption& Entry) { return Entry.Effect.MatchesTag(LessonTag); });
    const FRunPartyPortraitView* Learner = bLessons ? View.FindPartyPortrait(Id) : nullptr;
    TArray<FRunEquipmentVisual> LessonEquipment;
    FGameplayTagContainer OtherEffects;
    FText LessonStatus;
    FText LessonDetail;
    if (bLessons)
    {
        for (const FGameplayTag& Effect : Guest->TownGrowth.Effects) if (!Effect.MatchesTag(LessonTag)) OtherEffects.AddTag(Effect);
        FText Error;
        if (!Learner || !RunEquipmentRules::BuildVisuals(*Guest, LessonEquipment, Error, false))
        {
            Learner = nullptr;
            LessonStatus = Error.IsEmpty() ? FText::FromString(TEXT("현재 장비와 능력치를 확인할 수 없습니다.")) : Error;
        }
        else if (Guest->CurrentHP <= 0.f) LessonStatus = FText::FromString(TEXT("쓰러진 캐릭터는 수업을 들을 수 없습니다."));
        else if (!Guest->bPlayerControlled && !View.bPersonalTown) LessonStatus = FText::FromString(TEXT("직접 조작하는 캐릭터만 수업을 들을 수 있습니다."));
        else if (Guest->TownGrowth.Effects.HasTag(LessonTag)) LessonStatus = FText::FromString(TEXT("이미 특별 수업을 들었습니다."));
    }
    int32 Rows = 0;
    const bool bSingle = Encounter->Mode == EMode::Choose && Encounter->Options.Num() == 1;
    const int32 Count = State->VisibleOptions.IsEmpty() ? Encounter->Options.Num() : State->VisibleOptions.Num();
    for (int32 Choice = 0; Choice < Count; ++Choice)
    {
        const FOption* Visible = State->VisibleOptions.IsEmpty() ? &Encounter->Options[Choice] : Encounter->FindOption(State->VisibleOptions[Choice]);
        if (!Visible) continue;
        const FOption& Entry = *Visible;
        if (!RunTownEarlyEvents::Visible(Entry, State->Uses)) continue;
        UTownEncounterOption* Row = GetRow(Rows++);
        if (!Row) return;
        const bool bDraw = Encounter->Mode == EMode::Draw;
        const bool bOwned = !Encounter->bPartyTarget && Owns(*Guest, Entry);
        const FNumberFormattingOptions Percent = FNumberFormattingOptions().SetMaximumFractionalDigits(1);
        FText Note;
        if (bOwned) Note = FText::FromString(TEXT("보유 중"));
        else if (bDraw) Note = FText::AsPercent(Encounter->GetChance(Entry), &Percent);
        const bool bSelected = bDraw ? State->Last.OptionId == Entry.Id : SelectedOption == Entry.Id;
        // A single choice shows its long text wrapped beside the stats instead of shrinking into the row.
        // 선택지가 하나면 긴 설명을 줄에 욱여넣지 않고 능력치 옆에 여러 줄로 보여 줍니다.
        FText Description = bSingle ? FText::GetEmpty() : Entry.Description;
        if (const auto* Hire = RunCompanions::Find(Entry.Companion))
        {
            float Total = 0.f;
            int32 Alive = 0;
            for (const auto& Person : View.PartyMembers)
            {
                if (!Person.bCreated || Person.CurrentHP <= 0.f) continue;
                const auto* Health = FindResources(View, Person.CharacterId);
                if (!Health) continue;
                Total += Health->MaxHP;
                ++Alive;
            }
            const int32 HP = FMath::RoundToInt(Total * Hire->HealthScale / FMath::Max(Alive, 1));
            Note = FText::FromString(FString::Printf(TEXT("%dG · HP %d"), -Entry.Gold, HP));
        }
        bool bSelectable = !bDraw && !bOwned
            && bCanUse;
        if (Entry.Early.IsValid())
        {
            if (State->EarlyOffers.IsValidIndex(Choice) && !State->EarlyOffers[Choice].IsEmpty())
            {
                Description = FText::Format(FText::FromString(TEXT("{0} · {1}")), State->EarlyOffers[Choice], Entry.Description);
            }
            if (Entry.Early == FGameplayTag::RequestGameplayTag(TEXT("Town.Early.Cart.Lift")) && Guest->CurrentHP < 11.f)
            {
                bSelectable = false;
                Note = FText::FromString(TEXT("HP 부족"));
            }
        }
        if ((Entry.Fixed.IsValid() || Entry.Early.IsValid()) && Entry.Gold < 0)
        {
            bSelectable &= Guest->Gold >= -Entry.Gold;
            Note = FText::FromString(Guest->Gold < -Entry.Gold ? TEXT("골드 부족") : FString::Printf(TEXT("%dG"), -Entry.Gold));
        }
        if (Entry.Robot.IsValid() && State->RobotCosts.IsValidIndex(Choice))
        {
            const int32 Price = State->RobotCosts[Choice];
            const auto* Model = RunRobots::Find(Entry.Robot);
            if (Price < 0) Note = FText::FromString(TEXT("이용 불가"));
            else if (Model) Note = FText::FromString(FString::Printf(TEXT("%dG · HP %d"), Price, Model->MaxHP));
            else Note = FText::FromString(Price > 0 ? FString::Printf(TEXT("%dG"), Price) : FString(TEXT("동력핵 1개")));
            bSelectable &= Price >= 0;
        }
        if (Entry.Effect.MatchesTag(LessonTag))
        {
            FLessonPreview Preview;
            FText Error;
            if (Learner && PreviewLesson(LessonEquipment, *Learner, OtherEffects, Entry, Preview, Error))
            {
                Description = Preview.Description;
                if (!bOwned) Note = FText::FromString(Preview.bFromWeapon ? TEXT("무기 보유") : TEXT("MP 무료"));
                if (bSelected) LessonDetail = Preview.Detail;
                Row->SetToolTipText(Preview.Tooltip);
                bSelectable &= LessonStatus.IsEmpty() && !bWaiting;
            }
            else
            {
                Description = Error.IsEmpty() ? FText::FromString(TEXT("수업 정보를 불러올 수 없습니다.")) : Error;
                if (bSelected && LessonStatus.IsEmpty()) LessonStatus = Description;
                bSelectable = false;
            }
        }
        Row->Show(Entry.Name, Description, Note, bSelected, bSelectable);
        Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickOption, Entry.Id);
    }
    const bool bMaterial = RunTownEarlyEvents::NeedsItem(Option);
    if (bMaterial)
    {
        if (WorkshopOwner != Guest->CharacterId || WorkshopRevision != Guest->Equipment.Revision)
        {
            bConfirming = false;
            SelectedMaterials.Reset();
        }
        WorkshopOwner = Guest->CharacterId;
        WorkshopRevision = Guest->Equipment.Revision;
        for (int32 Index = 0; Index < Guest->Items.Num(); ++Index)
        {
            if (!RunTownEarlyEvents::Eligible(*Guest, Index)) continue;
            const auto& Item = Guest->Items[Index];
            auto* Row = GetRow(Rows++);
            if (!Row) return;
            const bool bPicked = SelectedMaterials.Contains(Item.ItemInstanceId);
            const FText Note = FText::FromString(bPicked ? TEXT("소실 예정") : TEXT("바친다"));
            Row->Show(WorkshopName(Item), RunItemPresentation::EquipmentSlotDescription(Item), Note, bPicked, bCanUse && !bWaiting);
            Row->SetToolTipText(RunItemPresentation::Tooltip(Item, View.ItemRarities));
            Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickMaterial, Item.ItemInstanceId, false);
        }
    }
    if (Encounter->bPartyTarget)
    {
        for (const FRunPartyMember& Member : View.PartyMembers)
        {
            const FRunShopBuyerView* Stats = Member.bCreated ? FindResources(View, Member.CharacterId) : nullptr;
            const auto* Candidate = State->Pairs.FindByPredicate([&](const auto& Entry) { return Entry.PartnerId == Member.CharacterId; });
            if (!Stats || (bShared ? !Candidate : Member.OwnerAccountId != Guest->OwnerAccountId)) continue;
            UTownEncounterOption* Row = GetRow(Rows++);
            if (!Row) return;
            const bool bOwned = Option && Owns(Member, *Option);
            const bool bAlive = Member.CurrentHP > 0.f;
            const bool bEligible = CanTarget(*Encounter, Member);
            FText Note = FText::FromString(bOwned ? TEXT("보유 중") : !bAlive ? TEXT("쓰러짐") : bEligible ? TEXT("") : TEXT("조건 부족"));
            if (Candidate && Candidate->OfferId.IsValid()) Note = FText::FromString(Candidate->bIncoming ? TEXT("동의 요청") : TEXT("응답 대기"));
            else if (Candidate && Candidate->Remaining <= 0) Note = FText::FromString(TEXT("이용 불가"));
            const FText Health = FText::Format(FText::FromString(TEXT("HP {0} / {1}")), FText::AsNumber(FMath::RoundToInt32(Member.CurrentHP)), FText::AsNumber(FMath::RoundToInt32(Stats->MaxHP)));
            const bool bSelectable = bAlive && bEligible && !bOwned && bCanUse
                && (!Candidate || Candidate->Remaining > 0);
            Row->Show(Member.CharacterName, Health, Note, SelectedTarget == Member.CharacterId || SelectedPartner == Member.CharacterId, bSelectable);
            Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickTarget, Member.CharacterId);
        }
    }
    for (int32 Index = Rows; Index < OptionList->GetChildrenCount(); ++Index) OptionList->GetChildAt(Index)->SetVisibility(ESlateVisibility::Collapsed);

    RefreshStats(View, Target ? *Target : *Guest, bUsesLeft && Target ? Option : nullptr, bSingle ? Encounter->Options[0].Description : FText::GetEmpty());
    if (!LessonDetail.IsEmpty()) StatEffects->SetText(LessonDetail);
    if (!State->FixedPreview.IsEmpty()) StatEffects->SetText(State->FixedPreview);
    if (Encounter->Mode == EMode::Spring)
    {
        StatHealth->SetText(FText::Format(FText::FromString(TEXT("HP {0} / {1}")), Guest->CurrentHP, Resources->MaxHP));
        StatMana->SetText(FText::Format(FText::FromString(TEXT("MP {0} / {1}")), Guest->CurrentMP, Resources->MaxMP));
    }
    const bool bWager = Encounter->Mode == EMode::Wager;
    WagerPanel->SetVisibility(bWager ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    WagerAmount->SetText(FText::Format(FText::FromString(TEXT("{0}G")), FText::AsNumber(Wager)));
    const bool bCanWager = bCanUse && !bWaiting && Balanced > 0;
    for (UButton* Button : {Button_WagerLess.Get(), Button_WagerMinimum.Get()}) Button->SetIsEnabled(bCanWager && Wager > 1);
    for (UButton* Button : {Button_WagerMore.Get(), Button_WagerAll.Get()}) Button->SetIsEnabled(bCanWager && Wager < Balanced);
    Button_WagerHalf->SetIsEnabled(bCanWager);

    const FRunTownEncounterRecord& Last = State->Last;
    if (AwaitedResult.IsValid() && AwaitedResult == Last.Request.RequestId)
    {
        AwaitedResult.Invalidate();
        StartReveal(Last);
    }
    DicePanel->SetVisibility(bWager && Last.Roll > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    DiceFace->SetText(FText::AsNumber(Last.Roll));
    EncounterResult->SetText(!Last.OptionId.IsNone() ? DescribeResult(*Encounter, Last) : FText::GetEmpty());

    FText Status;
    if (bWaiting) Status = FText::FromString(TEXT("진행 중입니다."));
    else if (State->bClosedByGroup) Status = FText::FromString(TEXT("이번 방문에는 다른 쪽을 골랐습니다."));
    else if (!bUsesLeft) Status = FText::FromString(TEXT("이 마을에서는 모두 이용했습니다."));
    else if (State->bClosedByTiming) Status = FText::FromString(OpensAfterQuest(*State, *Encounter) ? TEXT("퀘스트를 마치고 돌아오면 열립니다.") : TEXT("퀘스트를 떠나기 전에만 이용할 수 있습니다."));
    else if (!bCanUse) Status = FText::FromString(TEXT("지금은 이용할 수 없습니다."));
    else if (!LessonStatus.IsEmpty()) Status = LessonStatus;
    else if (bMaterial && SelectedMaterials.Num() != 1) Status = FText::FromString(TEXT("사라질 가방 장비 한 개를 고르세요."));
    else if (Option && Option->Fixed.IsValid()
        && Guest->Gold < -Option->Gold) Status = FText::FromString(TEXT("골드가 부족합니다."));
    else if (bWager && Balanced < 1) Status = FText::FromString(TEXT("걸 골드가 없습니다."));
    else if (Encounter->Mode != EMode::Draw && !Option) Status = FText::FromString(bWager ? TEXT("홀이나 짝을 고르세요.") : TEXT("하나를 고르세요."));
    else if (bShared && (!Pair || Pair->Remaining <= 0)) Status = FText::FromString(TEXT("본인과 함께할 상대를 고르세요."));
    else if (bShared && Sent && !Offer.IsValid()) Status = FText::FromString(TEXT("보낸 제안을 먼저 철회하세요."));
    else if (Offer.IsValid() && Pair->OfferedOption != SelectedOption) Status = FText::FromString(TEXT("상대와 같은 선택을 골라야 합니다."));
    else if (Encounter->bPairTarget && !SelectedPartner.IsValid()) Status = FText::FromString(TEXT("이을 두 명을 고르세요."));
    else if (!Target) Status = FText::FromString(TEXT("효과를 받을 캐릭터를 고르세요."));
    else if (Option && Option->Robot.IsValid() && RobotPrice < 0) Status = FText::FromString(TEXT("본인의 로봇이나 동력핵이 필요합니다."));
    else if (Option && (Option->Gold < -Balanced || RobotPrice > Balanced)) Status = FText::FromString(TEXT("골드가 부족합니다."));
    else if (Encounter->Mode == EMode::Spring)
    {
        if (!Resources || !CanUseSpring(*Target, Resources->MaxHP, Resources->MaxMP)) Status = FText::FromString(TEXT("회복할 수 있는 HP나 MP가 없습니다."));
    }
    else if (Option && Option->Effect.IsValid() && !View.bPersonalTown
        && RunTownEffects::Find(Option->Effect)->bOnePerParty
        && View.PartyMembers.ContainsByPredicate([&](const FRunPartyMember& Member) { return Owns(Member, *Option); })) Status = FText::FromString(TEXT("파티에 이미 이 효과를 가진 캐릭터가 있습니다."));
    else if (Option && Owns(*Target, *Option)) Status = FText::FromString(TEXT("이미 가진 효과입니다."));
    else if (Option && Option->Effect.IsValid()
        && !RunTownEffects::CanReceive(Target->TownGrowth.Effects, Option->Effect)) Status = FText::FromString(TEXT("현재 전직이나 계약과 함께 가질 수 없습니다."));
    const bool bReady = Status.IsEmpty();
    bConfirming &= bReady;
    if (bConfirming) Status = Encounter->ConfirmLabel;
    if (bConfirming && State->bReplacingRobot && Option
        && (RunRobots::Find(Option->Robot) || RunRobots::Rebuild(Option->Robot))) Status = FText::FromString(TEXT("기존 로봇은 사라집니다. 새 기체로 교체할까요?"));
    if (bShared && Pair && bReady)
    {
        const auto* Other = View.FindCreatedMember(Pair->PartnerId);
        const FString Name = Other ? Other->CharacterName.ToString() : TEXT("상대");
        if (bWithdrawPair) Status = FText::FromString(bConfirming ? TEXT("보낸 제안을 철회할까요?") : Name + TEXT(" 님의 동의를 기다립니다."));
        else if (Pair->bIncoming) Status = FText::FromString(Name + (bConfirming ? TEXT(" 님과 확정할까요? 되돌릴 수 없습니다.") : TEXT(" 님이 동의를 요청했습니다.")));
        else Status = FText::FromString(Name + (bConfirming ? TEXT(" 님에게 동의를 요청할까요?") : TEXT(" 님과 모두 동의하면 확정됩니다.")));
    }
    EncounterStatus->SetText(Status);
    const FText Action = bShared ? FText::FromString(bWithdrawPair ? TEXT("제안 철회") : Offer.IsValid() ? TEXT("동의하기") : TEXT("동의 요청")) : Encounter->ActionLabel;
    UseLabel->SetText(bConfirming ? FText::FromString(TEXT("확인")) : Action);
    Button_Use->SetIsEnabled(bReady);
}

void UTownEncounterWidget::PickMaterial(FGuid ItemId, bool bForge)
{
    if (!ItemId.IsValid() || PendingWorkshop.IsValid()) return;
    if (const auto* Event = Find(SelectedEncounter); Event && Event->Mode == EMode::LakeWeapon) SelectedOption = NAME_None;
    if (!SelectedMaterials.RemoveSingle(ItemId))
    {
        if (!bForge) SelectedMaterials.Reset();
        if (SelectedMaterials.Num() < (bForge ? 3 : 1)) SelectedMaterials.Add(ItemId);
    }
    bConfirming = false;
    Refresh();
}

void UTownEncounterWidget::ShowWorkshop(const FGameplayViewState& View, const FRunPartyMember& Guest, const FRunTownEncounterView& State, const FEncounter& Encounter, bool bCanUse, bool bWaiting)
{
    WagerPanel->SetVisibility(ESlateVisibility::Collapsed);
    DicePanel->SetVisibility(ESlateVisibility::Collapsed);
    GuestName->SetText(Guest.CharacterName);
    Button_Use->SetIsEnabled(false);
    const bool bForge = Encounter.Mode == EMode::Forge;
    const bool bInscribe = Encounter.Mode == EMode::Inscribe;
    const bool bReward = bForge && RunWorkshop::IsPending(State.Last);
    const FGuid Order = bReward ? State.Last.Request.RequestId : FGuid();
    const int32 Visit = RunTownServices::VisitNumber(View.CompletedNodes.Num());
    // A confirmation belongs to one inventory revision or one saved set of choices.
    // 확인은 당시의 가방 상태나 저장된 대성공 후보 한 묶음에만 유효합니다.
    if (WorkshopOwner != Guest.CharacterId || WorkshopRevision != Guest.Equipment.Revision
        || WorkshopVisit != Visit || PendingWorkshop != Order)
    {
        SelectedMaterials.Reset();
        SelectedOption = NAME_None;
        bConfirming = false;
    }
    WorkshopOwner = Guest.CharacterId;
    WorkshopRevision = Guest.Equipment.Revision;
    WorkshopVisit = Visit;
    PendingWorkshop = Order;
    const bool bEnabled = bCanUse && !bWaiting
        && Guest.CurrentHP > 0.f && CanTarget(Encounter, Guest);
    int32 Rows = 0;
    bool bReady = false;
    bool bRare = false;
    FText Status;
    if (bInscribe)
    {
        const FGameplayTag Mark = RunInscription::ForTown(View.EncounterProgress.TownTag);
        const FRunItemDefinition* Picked = nullptr;
        SelectedOption = NAME_None;
        for (int32 Index = 0; Index < Guest.Items.Num(); ++Index)
        {
            const auto& Weapon = Guest.Items[Index];
            if (!RunInscription::Eligible(Weapon)) continue;
            auto* Row = GetRow(Rows++);
            if (!Row) return;
            const bool bSame = Weapon.Inscription == Mark;
            const bool bSelected = !bSame && SelectedMaterials.Contains(Weapon.ItemInstanceId);
            const bool bWorn = RunEquipmentRules::IsItemEquipped(Guest, Index);
            const FText Detail = FText::Format(FText::FromString(bWorn ? TEXT("착용 중 · {0}") : TEXT("가방 · {0}")), RunInscription::Effect(Weapon, Mark));
            const FText Note = FText::FromString(bSame ? TEXT("새겨짐") : bSelected ? TEXT("선택됨") : TEXT("선택"));
            Row->Show(WorkshopName(Weapon), Detail, Note, bSelected, bEnabled && !bSame && State.Remaining > 0);
            Row->SetToolTipText(RunItemPresentation::Tooltip(Weapon, View.ItemRarities));
            Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickMaterial, Weapon.ItemInstanceId, false);
            if (bSelected) Picked = &Weapon;
        }
        bReady = Picked && State.Remaining > 0;
        if (Picked) SelectedOption = Picked->Inscription.GetTagName();
        StatHealth->SetText(FText::FromString(TEXT("무기 한 점 · 무료")));
        StatMana->SetText(Picked ? WorkshopName(*Picked) : FText::FromString(TEXT("무기를 고르세요.")));
        StatStrength->SetText(Picked && Picked->Inscription.IsValid() ? FText::Format(FText::FromString(TEXT("교체 전 · {0}")), RunInscription::Label(Picked->Inscription)) : FText::GetEmpty());
        StatAgility->SetText(FText::Format(FText::FromString(TEXT("새 각인 · {0}")), RunInscription::Label(Mark)));
        StatIntelligence->SetText(FText::FromString(TEXT("전달해도 유지")));
        StatEffects->SetText(Picked ? RunInscription::Effect(*Picked, Mark) : FText::GetEmpty());
        EncounterResult->SetText(State.Last.Item.IsEmpty() ? FText::GetEmpty() : FText::Format(FText::FromString(TEXT("{0} · {1} 완료")), State.Last.Item, Encounter.Name));
        Status = FText::FromString(Rows == 0 ? TEXT("새길 수 있는 검·단검·활·스태프가 없습니다.") : TEXT("장착 중인 무기와 가방의 무기 중 하나를 선택하세요."));
    }
    else if (bReward)
    {
        const auto Items = RunItemCatalog::GetPresentationItems();
        const FRunItemDefinition* Selected = nullptr;
        for (FName Id : State.Last.WorkshopChoices)
        {
            UTownEncounterOption* Row = GetRow(Rows++);
            if (!Row) return;
            const FRunItemDefinition* Item = Items.FindByPredicate([Id](const FRunItemDefinition& Candidate) { return Candidate.ItemId == Id; });
            if (!Item)
            {
                Row->Show(FText::FromString(TEXT("장비 정보를 읽을 수 없습니다.")), FText::GetEmpty(), FText::GetEmpty(), false, false);
                Row->OnPicked.Unbind();
                continue;
            }
            const bool bSelected = Id == SelectedOption;
            if (bSelected) Selected = Item;
            const FText Note = FText::FromString(bSelected ? TEXT("선택됨") : TEXT("선택"));
            Row->Show(WorkshopName(*Item), RunItemPresentation::EquipmentSlotDescription(*Item), Note, bSelected, bEnabled);
            Row->SetToolTipText(RunItemPresentation::Tooltip(*Item, View.ItemRarities));
            Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickOption, Id);
        }
        if (!Selected) SelectedOption = NAME_None;
        bReady = Selected && Order.IsValid();
        StatHealth->SetText(FText::FromString(TEXT("대성공 · 1개 선택")));
        StatMana->SetText(Selected ? WorkshopName(*Selected) : FText::FromString(TEXT("받을 장비를 고르세요.")));
        StatStrength->SetText(FText::GetEmpty());
        StatAgility->SetText(FText::GetEmpty());
        StatIntelligence->SetText(State.Last.bWorkshopSaleLocked ? FText::FromString(TEXT("판매 불가")) : FText::GetEmpty());
        StatEffects->SetText(FText::FromString(TEXT("장비에 마우스를 올리면 효과를 볼 수 있습니다.")));
        EncounterResult->SetText(FText::FromString(TEXT("대성공! 후보가 저장되었습니다. 이대로 마을을 떠나면 첫 번째 장비를 받습니다.")));
        Status = FText::FromString(bReady ? TEXT("받을 장비를 확인하세요.") : TEXT("후보 세 개 중 하나를 고르세요."));
    }
    else
    {
        const int32 Required = bForge ? 3 : 1;
        TArray<int32, TInlineAllocator<3>> Chosen;
        int32 Rank = INDEX_NONE;
        bool bSaleLocked = false;
        for (const FGuid& Id : SelectedMaterials)
        {
            const int32 Index = Guest.Items.IndexOfByPredicate([Id](const FRunItemDefinition& Item) { return Item.ItemInstanceId == Id; });
            if (!RunWorkshop::CanOffer(Guest, Index, bForge)) break;
            const int32 Grade = RunWorkshop::Rank(Guest.Items[Index]);
            if (Rank != INDEX_NONE && Rank != Grade) break;
            Rank = Grade;
            Chosen.Add(Index);
        }
        if (Chosen.Num() != SelectedMaterials.Num())
        {
            SelectedMaterials.Reset();
            Chosen.Reset();
            Rank = INDEX_NONE;
            bConfirming = false;
        }
        UTextBlock* Names[] = {StatMana.Get(), StatStrength.Get(), StatAgility.Get()};
        for (int32 Line = 0; Line < static_cast<int32>(UE_ARRAY_COUNT(Names)); ++Line)
        {
            if (!Chosen.IsValidIndex(Line))
            {
                Names[Line]->SetText(FText::GetEmpty());
                continue;
            }
            const FRunItemDefinition& Item = Guest.Items[Chosen[Line]];
            Names[Line]->SetText(WorkshopName(Item));
            bRare |= MaterialSource(Item) != nullptr;
            bSaleLocked |= Item.bSaleLocked;
        }
        bReady = Chosen.Num() == Required;
        TArray<int32> Available;
        TArray<int32> Excluded;
        for (int32 Index = 0; Index < Guest.Items.Num(); ++Index) (RunWorkshop::CanOffer(Guest, Index, bForge) ? Available : Excluded).Add(Index);
        const int32 Eligible = Available.Num();
        Available.Append(Excluded);
        for (int32 Index : Available)
        {
            const bool bAllowed = Rows < Eligible;
            UTownEncounterOption* Row = GetRow(Rows++);
            if (!Row) return;
            const FRunItemDefinition& Item = Guest.Items[Index];
            const bool bSelected = Chosen.Contains(Index);
            const TCHAR* Reason = nullptr;
            if (!bAllowed) Reason = MaterialExclusion(Guest, Index, bForge);
            else if (bForge && Rank != INDEX_NONE
                && Rank != RunWorkshop::Rank(Item)) Reason = TEXT("먼저 고른 장비와 등급이 다릅니다.");
            else if (bForge && bReady
                && !bSelected) Reason = TEXT("선택한 장비를 하나 해제하면 바꿀 수 있습니다.");
            const TCHAR* Source = MaterialSource(Item);
            FString Detail = FString::Printf(TEXT("가방 %d"), Index + 1);
            if (Source) Detail += FString(TEXT(" · ")) + Source;
            if (Item.bSaleLocked) Detail += TEXT(" · 판매 불가");
            if (Reason) Detail += FString(TEXT(" · ")) + Reason;
            const FText Note = FText::FromString(bSelected ? TEXT("선택됨") : Reason ? TEXT("제외") : TEXT("선택"));
            Row->Show(WorkshopName(Item), FText::FromString(Detail), Note, bSelected, bEnabled && !Reason);
            Row->SetToolTipText(RunItemPresentation::Tooltip(Item, View.ItemRarities));
            if (Reason) Row->OnPicked.Unbind();
            else Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickMaterial, Item.ItemInstanceId, bForge);
        }
        StatHealth->SetText(FText::Format(FText::FromString(TEXT("사라질 장비  {0} / {1}")), Chosen.Num(), Required));
        if (!bForge && Rank != INDEX_NONE) StatStrength->SetText(FText::FromString(FString::Printf(TEXT("받을 등급  %s"), WorkshopGrade(Rank))));
        StatIntelligence->SetText(FText::FromString(bSaleLocked ? TEXT("받을 장비도 판매 불가") : bForge ? TEXT("부위별 확률  1/6") : TEXT("")));
        StatEffects->SetText(WorkshopChances(bForge, Rank));
        EncounterResult->SetText(State.Last.Item.IsEmpty() ? FText::GetEmpty() : FText::Format(FText::FromString(TEXT("획득 · {0}")), State.Last.Item));
        if (!Eligible) Status = FText::FromString(TEXT("가방에 맡길 수 있는 장비가 없습니다."));
        else if (!bReady) Status = FText::FromString(bForge ? TEXT("같은 등급의 장비 세 개를 고르세요.") : TEXT("맞교환할 장비 한 개를 고르세요."));
        else Status = FText::FromString(TEXT("사라질 장비를 확인하세요."));
    }
    for (int32 Index = Rows; Index < OptionList->GetChildrenCount(); ++Index) OptionList->GetChildAt(Index)->SetVisibility(ESlateVisibility::Collapsed);
    bReady &= bEnabled;
    bConfirming &= bReady;
    if (bWaiting) Status = FText::FromString(TEXT("진행 중입니다."));
    else if (State.Remaining < 1) Status = FText::FromString(bInscribe ? TEXT("이번 방문의 각인을 마쳤습니다.") : TEXT("이번 방문의 맞교환 횟수를 모두 사용했습니다."));
    else if (!bEnabled) Status = FText::FromString(TEXT("지금은 이용할 수 없습니다."));
    else if (bConfirming)
    {
        if (LeaveLabel) LeaveLabel->SetText(FText::FromString(TEXT("취소")));
        if (bReward) Status = FText::FromString(TEXT("나머지 두 개는 사라집니다. 받을까요?"));
        else if (bRare) Status = FText::FromString(TEXT("주의! 특산품·몬스터 유니크도 사라집니다. 계속할까요?"));
        else Status = Encounter.ConfirmLabel;
    }
    EncounterStatus->SetText(Status);
    const FText Action = bReward ? FText::FromString(TEXT("수령")) : Encounter.ActionLabel;
    UseLabel->SetText(FText::Format(FText::FromString(bConfirming ? TEXT("{0} 확정") : TEXT("{0} 확인")), Action));
    Button_Use->SetIsEnabled(bReady);
}

void UTownEncounterWidget::ShowMirage(const FGameplayViewState& View, const FRunPartyMember& Guest, const FRunTownEncounterView& State, bool bCanUse, bool bWaiting)
{
    WagerPanel->SetVisibility(ESlateVisibility::Collapsed);
    DicePanel->SetVisibility(ESlateVisibility::Collapsed);
    const int32 Visit = RunTownServices::VisitNumber(View.CompletedNodes.Num());
    const FRunMirageStock* Stock = RunMirageShop::FindStock(View.ItemShopState, Guest.CharacterId, State.EncounterId, Visit);
    const bool bReroll = Stock && Stock->RerollId() == SelectedOption;
    const bool bReady = bCanUse && !bWaiting;
    const bool bBought = State.Uses > 0;
    int32 Rows = 0;
    int32 Price = bReroll ? RunMirageShop::RerollPrice : 0;
    FText Detail;
    if (Stock)
    {
        for (const FRunItemShopOffer& Product : Stock->Offers)
        {
            UTownEncounterOption* Row = GetRow(Rows++);
            if (!Row) return;
            const auto* Entry = RunItemCatalog::FindEntry(Product.Item.ItemId);
            const bool bUnique = Product.Item.Tags.HasTag(RunItemCatalog::GetMonsterUniqueTag());
            const FText Source = FText::FromString(FString(bUnique ? TEXT("몬스터 유니크 · ") : TEXT("특산품 · ")) + (Entry ? Entry->Acquisition : TEXT("출처 미상")));
            const int32 Gold = RunMirageShop::Price(Product.Item);
            const FText Note = Product.bSold ? FText::FromString(TEXT("구매 완료")) : FText::Format(FText::FromString(TEXT("{0}G")), Gold);
            const bool bSelected = Product.OfferId == SelectedOption;
            Row->Show(RunItemPresentation::Name(Product.Item, View.ItemRarities), Source, Note, bSelected, bReady);
            Row->SetToolTipText(RunItemPresentation::Tooltip(Product.Item, View.ItemRarities));
            Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickOption, Product.OfferId);
            if (bSelected)
            {
                Price = Gold;
                Detail = RunItemPresentation::EquipmentDescription(Product.Item);
            }
        }
        if (!bBought)
        {
            UTownEncounterOption* Row = GetRow(Rows++);
            if (!Row) return;
            const FText Draws = FText::Format(FText::FromString(TEXT("전체 상품 교체 · 지금까지 {0}회")), Stock->Rerolls);
            Row->Show(FText::FromString(TEXT("리롤")), Draws, FText::Format(FText::FromString(TEXT("{0}G")), RunMirageShop::RerollPrice), bReroll, bReady);
            Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickOption, Stock->RerollId());
        }
    }
    if (Price == 0) SelectedOption = NAME_None;
    for (int32 Index = Rows; Index < OptionList->GetChildrenCount(); ++Index) OptionList->GetChildAt(Index)->SetVisibility(ESlateVisibility::Collapsed);
    RefreshStats(View, Guest, nullptr, Detail);
    const auto& Last = State.Last;
    EncounterResult->SetText(bBought ? FText::Format(FText::FromString(TEXT("{0} 구매 · {1}G 지불")), Last.Item, -Last.Gold) : FText::GetEmpty());
    FText Status;
    if (bWaiting) Status = FText::FromString(TEXT("진행 중입니다."));
    else if (bBought) Status = FText::FromString(TEXT("이번 방문에는 이미 한 점을 구매했습니다."));
    else if (!bCanUse) Status = FText::FromString(TEXT("지금은 이용할 수 없습니다."));
    else if (!Stock) Status = FText::FromString(TEXT("첫 진열은 무료입니다."));
    else if (Price == 0) Status = FText::FromString(TEXT("상품이나 리롤을 선택하세요."));
    else if (Guest.Gold < Price) Status = FText::FromString(TEXT("골드가 부족합니다."));
    else if (!bReroll) Status = FText::FromString(TEXT("상품에 마우스를 올리면 장비 효과와 스킬을 볼 수 있습니다."));
    EncounterStatus->SetText(Status);
    UseLabel->SetText(FText::FromString(!Stock ? TEXT("진열 보기") : bReroll ? TEXT("리롤") : TEXT("구매")));
    Button_Use->SetIsEnabled(bReady && (!Stock || (Price > 0 && Guest.Gold >= Price)));
}

void UTownEncounterWidget::ShowEncounterList(const FGameplayViewState& View, const FRunShopBuyerView& Resources, const FRunPartyMember& Guest)
{
    EncounterTitle->SetText(FText::FromString(TEXT("특수 인카운터")));
    EncounterGuide->SetText(FText::FromString(TEXT("이곳에서 만날 수 있는 인카운터입니다.")));
    const bool bOpen = Resources.Encounters.ContainsByPredicate([](const FRunTownEncounterView& Entry) { return Entry.Remaining > 0 && !Entry.bClosedByTiming; });
    const bool bLater = Resources.Encounters.ContainsByPredicate([](const FRunTownEncounterView& Entry)
    {
        const FEncounter* Encounter = Find(Entry.EncounterId);
        return Encounter && Entry.Remaining > 0 && OpensAfterQuest(Entry, *Encounter);
    });
    const bool bCompleted = !bOpen && !bLater;
    ShowSpeech(GetDialogue(View.EncounterProgress.TownTag, EDialogueScene::EncounterList, bCompleted));
    Balance->SetText(FText::Format(FText::FromString(TEXT("보유 골드  {0}G")), FText::AsNumber(Guest.Gold)));
    UGoldInterestTooltipWidget::Refresh(Balance, View, &Guest);
    int32 Rows = 0;
    for (const FRunTownEncounterView& Entry : Resources.Encounters)
    {
        const FEncounter* Encounter = Find(Entry.EncounterId);
        UTownEncounterOption* Row = Encounter ? GetRow(Rows++) : nullptr;
        if (!Row) return;
        FText Note;
        if (Encounter->Mode == EMode::Forge && RunWorkshop::IsPending(Entry.Last)) Note = FText::FromString(TEXT("수령 대기"));
        else if (Entry.bClosedByGroup) Note = FText::FromString(TEXT("선택 불가"));
        else if (Entry.Remaining < 1) Note = FText::FromString(TEXT("이용 완료"));
        else if (Entry.bClosedByTiming) Note = FText::FromString(OpensAfterQuest(Entry, *Encounter) ? TEXT("퀘스트 후") : TEXT("퀘스트 전만"));
        else if (Encounter->Mode == EMode::Forge) Note = FText::FromString(TEXT("무제한"));
        Row->Show(Encounter->Name, Encounter->Guide, Note, false, true);
        Row->OnPicked.BindUObject(this, &UTownEncounterWidget::PickEncounter, Entry.EncounterId);
    }
    for (int32 Index = Rows; Index < OptionList->GetChildrenCount(); ++Index) OptionList->GetChildAt(Index)->SetVisibility(ESlateVisibility::Collapsed);
    RefreshStats(View, Guest, nullptr, FText::GetEmpty());
    for (UWidget* Hidden : {WagerPanel.Get(), static_cast<UWidget*>(DicePanel.Get())}) Hidden->SetVisibility(ESlateVisibility::Collapsed);
    for (UTextBlock* Empty : {UsesText.Get(), EncounterResult.Get()}) Empty->SetText(FText::GetEmpty());
    FText Status = FText::FromString(TEXT("하나를 고르세요."));
    if (bCompleted) Status = FText::FromString(TEXT("이번 방문에 이용할 수 있는 사건을 모두 마쳤습니다."));
    else if (!bOpen) Status = FText::FromString(TEXT("퀘스트를 마치고 돌아오면 열리는 사건이 있습니다."));
    EncounterStatus->SetText(Status);
    UseLabel->SetText(FText::FromString(TEXT("실행")));
    Button_Use->SetIsEnabled(false);
}

void UTownEncounterWidget::ShowVillageChief(const FGameplayViewState& View, const FRunPartyMember& Guest, bool bCanUse)
{
    const bool bWaiting = GetOwningPlayer<AGameplayPlayerController>()->IsTownServicePending();
    const bool bClaimed = View.bStarterKitClaimed;
    bHasList = false;
    if (LeaveLabel) LeaveLabel->SetText(FText::FromString(TEXT("나가기")));
    EncounterTitle->SetText(FText::FromString(TEXT("촌장의 선물")));
    EncounterGuide->SetText(FText::GetEmpty());
    ShowSpeech(GetDialogue(View.EncounterProgress.TownTag, EDialogueScene::VillageChief, bClaimed));
    Balance->SetText(FText::Format(FText::FromString(TEXT("보유 골드  {0}G")), FText::AsNumber(Guest.Gold)));
    UGoldInterestTooltipWidget::Refresh(Balance, View, &Guest);
    UTownEncounterOption* Row = GetRow(0);
    if (!Row) return;
    Row->Show(FText::FromString(TEXT("초보자 지원 세트")), FText::FromString(TEXT("파티원 모두가 흰색 공통 장비를 3개씩 받습니다.")), FText::FromString(bClaimed ? TEXT("수령 완료") : TEXT("무료")), !bClaimed, false);
    Row->OnPicked.Unbind();
    for (int32 Index = 1; Index < OptionList->GetChildrenCount(); ++Index) OptionList->GetChildAt(Index)->SetVisibility(ESlateVisibility::Collapsed);
    RefreshStats(View, Guest, nullptr, FText::GetEmpty());
    for (UWidget* Hidden : {WagerPanel.Get(), static_cast<UWidget*>(DicePanel.Get())}) Hidden->SetVisibility(ESlateVisibility::Collapsed);
    for (UTextBlock* Empty : {UsesText.Get(), EncounterResult.Get()}) Empty->SetText(FText::GetEmpty());
    FText Status;
    if (bWaiting) Status = FText::FromString(TEXT("진행 중입니다."));
    else if (bClaimed) Status = FText::FromString(TEXT("초보자 지원 세트를 이미 받았습니다."));
    else if (!bCanUse) Status = FText::FromString(TEXT("지금은 이용할 수 없습니다."));
    EncounterStatus->SetText(Status);
    UseLabel->SetText(FText::FromString(TEXT("선물을 받는다")));
    Button_Use->SetIsEnabled(Status.IsEmpty());
}

void UTownEncounterWidget::ShowSpeech(const FText& Speech)
{
    EncounterSpeech->SetText(Speech.IsEmpty() ? FText::FromString(UnwrittenSpeech) : Speech);
}

UTownEncounterOption* UTownEncounterWidget::GetRow(int32 Index)
{
    if (Index < OptionList->GetChildrenCount())
    {
        OptionList->GetChildAt(Index)->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        OptionList->GetChildAt(Index)->SetToolTipText(FText::GetEmpty());
        return CastChecked<UTownEncounterOption>(OptionList->GetChildAt(Index));
    }
    UClass* Class = OptionClass.LoadSynchronous();
    UTownEncounterOption* Row = Class ? CreateWidget<UTownEncounterOption>(this, Class) : nullptr;
    if (!Row)
    {
        UE_LOG(LogProjectA, Warning, TEXT("마을 인카운터의 항목 위젯을 불러오지 못했습니다."));
        return nullptr;
    }
    OptionList->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
    return Row;
}

void UTownEncounterWidget::RefreshStats(const FGameplayViewState& View, const FRunPartyMember& Target, const FOption* Option, const FText& Detail)
{
    GuestName->SetText(Target.CharacterName);
    const FText Effects = RunTownEffects::DescribeTransformations(Target.TownGrowth.Effects);
    TArray<FText> Lines;
    if (!Detail.IsEmpty()) Lines.Add(FText::FromString(Detail.ToString().Replace(TEXT(" / 대가: "), TEXT("\n대가: "))));
    if (!Effects.IsEmpty()) Lines.Add(FText::Format(FText::FromString(TEXT("현재 변화  {0}")), Effects));
    StatEffects->SetText(FText::Join(FText::FromString(TEXT("\n")), Lines));
    const FRunShopBuyerView* Resources = FindResources(View, Target.CharacterId);
    const FRunPartyPortraitView* Profile = View.FindPartyPortrait(Target.CharacterId);
    if (!Resources || !Profile) return;
    const FStats Before{Target.CurrentHP, Resources->MaxHP, Resources->MaxMP, Profile->Strength, Profile->Agility, Profile->Intelligence};
    const FStats After = Option ? Preview(Target, *Option, Before) : Before;
    StatHealth->SetText(Compare(TEXT("최대 HP"), Before.MaxHP, After.MaxHP));
    StatMana->SetText(Compare(TEXT("최대 MP"), Before.MaxMP, After.MaxMP));
    StatStrength->SetText(Compare(TEXT("힘"), Before.Strength, After.Strength));
    StatAgility->SetText(Compare(TEXT("민첩"), Before.Agility, After.Agility));
    StatIntelligence->SetText(Compare(TEXT("지능"), Before.Intelligence, After.Intelligence));
}

FText UTownEncounterWidget::DescribeResult(const FEncounter& Encounter, const FRunTownEncounterRecord& Record) const
{
    const FOption* Option = Encounter.FindOption(Record.OptionId);
    if (!Option) return FText::GetEmpty();
    if (Option->Fixed.IsValid() && Record.bFailedChoice) return FText::FromString(TEXT("아쉽게도 맞히지 못했습니다. 받을 장비가 없습니다."));
    if (RunFixedEvents::IsReplay(Encounter, Record.OptionId)) return FText::FromString(TEXT("다시 들었습니다. 감정료 1G를 냈습니다."));
    if (Encounter.Mode == EMode::Spring)
    {
        const FText Result = Record.RecoveryPercent ? FText::Format(FText::FromString(TEXT("최대치의 {0}% 회복")), Record.RecoveryPercent) : FText::FromString(TEXT("물이 말랐습니다. 회복량 0"));
        return FText::Format(FText::FromString(TEXT("{0}  ·  {1}")), Option->Name, Result);
    }
    if (Encounter.Mode == EMode::Wager)
    {
        const FText Format = FText::FromString(Record.Gold > 0 ? TEXT("{0}이(가) 맞았습니다  ·  +{1}G") : TEXT("{0}이(가) 틀렸습니다  ·  -{1}G"));
        return FText::Format(Format, Option->Name, FMath::Abs(Record.Gold));
    }
    if (!Record.Item.IsEmpty()) return FText::Format(FText::FromString(TEXT("{0}  ·  {1} 획득")), Option->Name, Record.Item);
    if (Record.Gold > 0) return FText::Format(FText::FromString(TEXT("{0}  ·  +{1}G")), Option->Name, Record.Gold);
    return FText::Format(FText::FromString(TEXT("{0}  ·  {1}")), Option->Name, Option->Description);
}

void UTownEncounterWidget::SelectEncounter(FName Id)
{
    AwaitedResult.Invalidate();
    StopReveal();
    SelectedPoster = NAME_None;
    const FEncounter* Encounter = Find(Id);
    SelectedEncounter = Id;
    SelectedOption = Encounter && Encounter->Mode == EMode::Choose && Encounter->Options.Num() == 1 ? Encounter->Options[0].Id : NAME_None;
    SelectedTarget.Invalidate();
    SelectedPartner.Invalidate();
    PairOfferId.Invalidate();
    bWithdrawPair = false;
    SelectedMaterials.Reset();
    WorkshopOwner.Invalidate();
    PendingWorkshop.Invalidate();
    WorkshopRevision = INDEX_NONE;
    WorkshopVisit = INDEX_NONE;
    Wager = 1;
    bConfirming = false;
}

void UTownEncounterWidget::PickEncounter(FName Id)
{
    SelectEncounter(Id);
    Refresh();
}

void UTownEncounterWidget::PickOption(FName Id)
{
    SelectedOption = Id;
    bConfirming = false;
    Refresh();
}

void UTownEncounterWidget::PickTarget(FGuid Id)
{
    const FEncounter* Encounter = Find(SelectedEncounter);
    if (Encounter && Encounter->bPairTarget && SelectedTarget.IsValid())
    {
        // Picking a chosen character again drops it; the first pick stays when a third is chosen.
        // 고른 캐릭터를 다시 누르면 빼고, 셋째를 누르면 첫 번째는 두고 두 번째만 바꿉니다.
        if (Id == SelectedTarget) SelectedTarget = SelectedPartner;
        SelectedPartner = Id == SelectedTarget || Id == SelectedPartner ? FGuid() : Id;
    }
    else SelectedTarget = Id;
    bConfirming = false;
    Refresh();
}

void UTownEncounterWidget::SetWager(int32 Amount)
{
    Wager = FMath::Clamp(Amount, 1, FMath::Max(1, Balanced));
    bConfirming = false;
    Refresh();
}

void UTownEncounterWidget::WagerLess()
{
    SetWager(Wager - 1);
}

void UTownEncounterWidget::WagerMore()
{
    if (Wager < Balanced) SetWager(Wager + 1);
}

void UTownEncounterWidget::WagerMinimum()
{
    SetWager(1);
}

void UTownEncounterWidget::WagerHalf()
{
    SetWager(Balanced / 2);
}

void UTownEncounterWidget::WagerAll()
{
    SetWager(Balanced);
}

void UTownEncounterWidget::Use()
{
    if (bRevealing) return;
    auto* Controller = GetOwningPlayer<AGameplayPlayerController>();
    if (Controller && Controller->IsVisitingVillageChief())
    {
        if (Button_Use->GetIsEnabled()) Controller->RequestTownService(ETownService::StarterKit);
        return;
    }
    const FEncounter* Encounter = Find(SelectedEncounter);
    if (!Controller || !Encounter
        || !Button_Use->GetIsEnabled()) return;
    const bool bWorkshop = IsWorkshop(Encounter->Mode);
    if (bWorkshop || RunTownContracts::IsContract(Encounter->Mode) || RunTownEarlyEvents::Handles(*Encounter))
    {
        Button_Use->SetIsEnabled(false);
        Refresh();
        if (SelectedEncounter != Encounter->Id || !Button_Use->GetIsEnabled()) return;
    }
    // A wager asks again only when it risks every coin.
    // 내기는 가진 골드를 전부 걸 때만 다시 확인합니다.
    const bool bWager = Encounter->Mode == EMode::Wager;
    const bool bNeedsConfirm = bWorkshop || Encounter->bPairTarget
        || (!Encounter->ConfirmLabel.IsEmpty()
            && (!bWager || Wager == Balanced));
    if (bNeedsConfirm && !bConfirming)
    {
        bConfirming = true;
        Refresh();
        return;
    }
    bConfirming = false;
    FRunTownEncounterCommand Command;
    Command.EncounterId = Encounter->Id;
    Command.TargetId = SelectedTarget;
    Command.PartnerId = SelectedPartner;
    Command.PairOfferId = PairOfferId;
    Command.bWithdrawPair = bWithdrawPair;
    Command.OptionId = Encounter->Mode == EMode::Draw ? NAME_None : SelectedOption;
    Command.Wager = bWager ? Wager : 0;
    Command.ExpectedUses = DisplayedUses;
    if (Encounter->Mode == EMode::Repay || Encounter->Mode == EMode::LakeWeapon
        || Encounter->Mode == EMode::Weave || RunTownEarlyEvents::NeedsItem(Encounter->FindOption(SelectedOption)))
    {
        Command.Materials = SelectedMaterials;
        Command.EquipmentRevision = WorkshopRevision;
    }
    if (bWorkshop)
    {
        Command.TargetId = WorkshopOwner;
        if (PendingWorkshop.IsValid()) Command.WorkshopId = PendingWorkshop;
        else
        {
            if (Encounter->Mode != EMode::Inscribe) Command.OptionId = NAME_None;
            Command.Materials = SelectedMaterials;
            Command.EquipmentRevision = WorkshopRevision;
        }
    }
    if (Encounter->Id == TEXT("Circus_Dice") || Encounter->Id == TEXT("Lagoon_Fishing"))
    {
        AwaitedResult = FGuid::NewGuid();
        Command.RequestId = AwaitedResult;
    }
    Controller->RequestTownEncounter(Command);
}

void UTownEncounterWidget::Leave()
{
    if (bRevealing)
    {
        StopReveal();
        return;
    }
    const FEncounter* Encounter = Find(SelectedEncounter);
    if (bConfirming && (WorkshopOwner.IsValid()
        || (Encounter && (RunTownContracts::IsContract(Encounter->Mode) || RunTownRituals::IsRitual(Encounter->Mode)
            || RunTownMiddleEvents::Handles(*Encounter)))))
    {
        bConfirming = false;
        Refresh();
        return;
    }
    if (bHasList && !SelectedEncounter.IsNone())
    {
        PickEncounter(NAME_None);
        return;
    }
    DeactivateWidget();
}
