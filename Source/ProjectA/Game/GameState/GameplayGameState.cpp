#include "Game/GameState/GameplayGameState.h"
#include "Combat/CombatManager.h"
#include "Controller/GameplayPlayerController.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/Encounter/EncounterManager.h"
#include "Game/Run/RunCombatRewards.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Town/TownLevelSubsystem.h"
#include "Game/Town/TownThemeDataAsset.h"
#include "Net/UnrealNetwork.h"
#include "Game/Development/DevelopmentCoopLobby.h"

namespace
{
    void BuildDestinations(const URunStateSubsystem& Run, FGameplayViewState& View)
    {
        const FRunTargetState& State = Run.GetTargetRunState();
        if (!State.IsChoosingTown()) return;
        for (const FGameplayTag Tag : State.Destinations.Last().Candidates)
        {
            const FRunTownDefinition* Town = State.Towns.FindByPredicate([Tag](const FRunTownDefinition& Entry) { return Entry.TownTag == Tag; });
            if (!Town) continue;
            FRunTownChoiceView& Card = View.TownChoices.AddDefaulted_GetRef();
            Card.TownTag = Tag;
            Card.Name = Town->TownName;
            if (const UTownThemeDataAsset* Theme = UTownLevelSubsystem::FindTheme(Tag)) Card.Preview = Theme->LoadingIllustration;
            TArray<FString> Monsters;
            TArray<FString> Items;
            TArray<FString> Encounters;
            for (const FRunTownSquad& Squad : State.LevelDesign.Squads)
            {
                if (Squad.TownTag != Tag || Squad.Weight <= 0.f) continue;
                for (const FRunSquadMember& Member : Squad.Members)
                {
                    const auto* Monster = State.LevelDesign.Catalog.FindByPredicate([&](const FRunMonsterDefinition& Entry) { return Entry.MonsterId == Member.MonsterId; });
                    if (Monster) Monsters.AddUnique(Monster->DisplayName.ToString());
                }
            }
            for (const FRunItemDefinition& Item : Run.GetItemShopState().Catalog)
            {
                if (Item.Tags.HasTagExact(Tag)
                    && Item.Tags.HasTag(RunItemCatalog::GetTownSpecialtyTag())
                    && !Item.Tags.HasTagExact(RunItemCatalog::GetDrawSuspendedTag())) Items.AddUnique(Item.DisplayName.ToString());
            }
            for (const auto* Event : RunTownEncounters::FindInTown(Tag)) Encounters.AddUnique(Event->Name.ToString());
            const auto Join = [](const TArray<FString>& Names) { return FText::FromString(Names.IsEmpty() ? FString(TEXT("없음")) : FString::Join(Names, TEXT(" · "))); };
            Card.Monsters = Join(Monsters);
            Card.Specialties = Join(Items);
            Card.Encounters = Join(Encounters);
            for (const FRunQuestVote& Vote : State.DestinationVote.Votes)
            {
                if (Vote.Choice != Tag) continue;
                const auto* Member = View.PartyMembers.FindByPredicate([&](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.OwnerAccountId == Vote.AccountId; });
                if (Member) Card.Voters.AddUnique(Member->CharacterId);
            }
            Card.Votes = Card.Voters.Num();
        }
    }

    // Copy the displayed stock directly. Candidate lists stay on the server and allocate no space in the view.
    // 진열 상품을 바로 복사하고 서버의 후보 목록은 표시 데이터에 공간을 할당하지 않습니다.
    FRunSkillShopState BuildShopView(const FRunSkillShopState& Source)
    {
        FRunSkillShopState View;
        View.SchemaVersion = Source.SchemaVersion;
        View.Offers = Source.Offers;
        View.Revision = Source.Revision;
        View.RerollPrice = Source.RerollPrice;
        View.Recovery = Source.Recovery;
        return View;
    }

    FRunItemShopState BuildShopView(const FRunItemShopState& Source)
    {
        FRunItemShopState View;
        View.SchemaVersion = Source.SchemaVersion;
        View.Offers = Source.Offers;
        View.Revision = Source.Revision;
        View.RerollPrice = Source.RerollPrice;
        View.RarityProbabilities = Source.RarityProbabilities;
        View.TownRarities = Source.TownRarities;
        View.ActiveVisitTag = Source.ActiveVisitTag;
        View.SelectionVersion = Source.SelectionVersion;
        View.EquipmentSelectionVersion = Source.EquipmentSelectionVersion;
        View.ActiveEncounterId = Source.ActiveEncounterId;
        View.ActiveTownTag = Source.ActiveTownTag;
        View.ActiveItemQuery = Source.ActiveItemQuery;
        View.ActiveStockPolicyVersion = Source.ActiveStockPolicyVersion;
        return View;
    }

    // Appends an extra line to the flow message unless it is empty or already present.
    // 추가 문구가 비어 있지 않고 아직 포함되지 않았을 때만 흐름 메시지에 덧붙입니다.
    void AppendFlowMessage(FText& Flow, const FText& Extra)
    {
        if (Flow.IsEmpty()) Flow = Extra;
        else if (!Flow.ToString().Contains(Extra.ToString())) Flow = FText::Format(FText::FromString(TEXT("{0}\n{1}")), Flow, Extra);
    }
}

FGameplayPersonalView FGameplayPersonalView::FromRun(URunStateSubsystem* Run, FGuid CharacterId)
{
    FGameplayPersonalView View;
    const FRunPersonalState* State = Run ? Run->FindPersonalState(CharacterId) : nullptr;
    if (!State) return View;
    View.CharacterId = CharacterId;
    View.bQuestBoard = State->bQuestBoard;
    Run->ReadPersonal(CharacterId, [&View, Run]()
    {
        if (Run->GetPhase() == ERunPhase::Shop) View.OpenEncounterId = Run->GetEncounterProgress().SelectedEncounterId;
        View.ItemShopState = BuildShopView(Run->GetItemShopState());
        View.bCanRerollItemShop = Run->CanShowItemShopReroll();
        View.ServiceRevision = Run->GetRecoveryState().Revision;
        View.Reward = Run->GetGoldRewardState();
    });
    return View;
}

void FGameplayPersonalView::ApplyTo(FGameplayViewState& View) const
{
    if (!View.bPersonalTown || !CharacterId.IsValid()) return;
    View.GoldRewardState = Reward;
    View.GoldRewardRecipientIds.RemoveAll([this](const FGuid& Id) { return Id != CharacterId; });
    View.ItemShopState = ItemShopState;
    View.bCanRerollItemShop = bCanRerollItemShop;
    View.RecoveryState.Revision = ServiceRevision;
    // The party may already have left town when an older personal view is still shown.
    // 개인 화면이 갱신되기 전에 파티가 먼저 마을을 떠났을 수 있습니다.
    if (View.Phase != ERunPhase::EncounterChoice) return;
    if (!OpenEncounterId.IsNone())
    {
        View.Phase = ERunPhase::Shop;
        View.EncounterProgress.SelectedEncounterId = OpenEncounterId;
    }
    else if (bQuestBoard && View.bPveQuestAvailable && View.Nodes.IsValidIndex(View.CompletedNodes.Num()))
    {
        View.Phase = ERunPhase::Map;
        View.EncounterProgress.bCompleted = true;
        View.bCanReturnToTown = true;
        View.AvailableNodes = {View.Nodes[View.CompletedNodes.Num()].NodeId};
    }
}

void AGameplayGameState::SetDevelopmentLobby(ADevelopmentCoopLobby* Lobby)
{
    if (!HasAuthority()) return;
    DevelopmentLobby = Lobby;
    ForceNetUpdate();
    OnRep_GameplayView();
}

void AGameplayGameState::SetTownClock(bool bInTown, bool bRunning, float SecondsLeft)
{
    if (!HasAuthority()) return;
    if (TownClock.bInTown == bInTown && TownClock.bRunning == bRunning && FMath::Abs(GetTownSecondsLeft() - SecondsLeft) < 0.5f) return;
    TownClock.bInTown = bInTown;
    TownClock.bRunning = bRunning;
    TownClock.SecondsLeft = SecondsLeft;
    TownClock.EndServerTime = GetServerWorldTimeSeconds() + SecondsLeft;
    ForceNetUpdate();
}

float AGameplayGameState::GetTownSecondsLeft() const
{
    return TownClock.bRunning ? FMath::Max(0.f, static_cast<float>(TownClock.EndServerTime - GetServerWorldTimeSeconds())) : TownClock.SecondsLeft;
}

FGameplayViewState FGameplayViewState::FromRun(const URunStateSubsystem* Run, const FText& Message)
{
    FGameplayViewState View;
    View.FlowMessage = Message;
    if (Run)
    {
        View.Phase = Run->GetPhase();
        View.LastResult = Run->GetLastResult();
        if (View.Phase == ERunPhase::Result || View.Phase == ERunPhase::Defeat) View.CombatReport = Run->GetCombatReport();
        View.PartyMembers = Run->GetPartyMembers();
        View.Nodes = Run->GetNodes();
        View.CompletedNodes = Run->GetCompletedNodes();
        if (View.Phase == ERunPhase::Result) BuildDestinations(*Run, View);
        View.EncounterProgress = Run->GetEncounterProgress();
        View.PresentedTownTag = View.EncounterProgress.TownTag;
        View.PresentedTownName = View.EncounterProgress.TownName;
        View.SkillShopState = BuildShopView(Run->GetSkillShopState());
        View.ItemShopState = BuildShopView(Run->GetItemShopState());
        View.bCanRerollItemShop = Run->CanShowItemShopReroll();
        View.ItemRarities = Run->GetWeaponSkillRules().Rarities;
        View.RecoveryState = Run->GetRecoveryState();
        View.bTargetRun = Run->IsTargetRun();
        View.bPersonalTown = Run->UsesPersonalTown();
        View.TargetCompletedSteps = Run->GetCompletedNodes().Num() + Run->GetTargetRunState().CompletedEncounterChoices.Num();
        View.GoldRewardState = Run->GetGoldRewardState();
        View.bPveQuestAvailable = Run->IsPveQuestAvailable();
        View.bStarterKitClaimed = Run->GetTargetRunState().bStarterKitClaimed;
        View.bCanReturnToTown = Run->CanReturnToTown();
        if (View.bPersonalTown && View.Phase == ERunPhase::Result)
        {
            View.bTownPaused = Run->IsTownPaused();
            if (View.bTownPaused) View.FlowMessage = FText::FromString(TEXT("참가자 재접속을 기다립니다."));
        }
        if (View.bPersonalTown && Run->IsTownStayOpen())
        {
            View.bTownPaused = Run->IsTownPaused();
            for (const FRunParticipantData& Participant : Run->GetRunIdentity().OriginalParticipants)
            {
                if (Run->GetMissingTownAccounts().Contains(Participant.AccountId)) View.MissingTownOrdinals.Add(Participant.JoinOrdinal);
            }
            if (View.bTownPaused)
            {
                View.FlowMessage = FText::FromString(View.MissingTownOrdinals.IsEmpty() ? TEXT("AI 전환 완료 · 방장이 마을을 재개할 수 있습니다.") : TEXT("재접속 대기 중 · 마을 이용과 시계가 멈췄습니다."));
            }
            else if (!View.MissingTownOrdinals.IsEmpty()) AppendFlowMessage(View.FlowMessage, FText::FromString(TEXT("전투 출발 전 재접속 또는 AI 전환이 필요합니다.")));
            if (!View.bPveQuestAvailable)
            {
                for (const FRunPartyMember& Member : View.PartyMembers)
                {
                    const FRunPersonalState* State = Run->FindPersonalState(Member.CharacterId);
                    if (State && State->bPvpReady) View.TownReadyCharacters.Add(Member.CharacterId);
                }
                AppendFlowMessage(View.FlowMessage, FText::FromString(FString::Printf(TEXT("PvP 출발 준비 %d/%d"), View.TownReadyCharacters.Num(), Run->GetHumanAccounts().Num())));
            }
        }
        // The wipe that ends the Run is not recorded as passed, so its life is subtracted here.
        // Run을 끝낸 전멸은 넘긴 전투로 기록하지 않으므로 그 목숨은 여기서 뺍니다.
        View.LivesRemaining = !Run->IsTargetRun() ? -1 : View.Phase == ERunPhase::Defeat ? 0 : Run->GetTargetRunState().GetLivesRemaining();
        View.MaxLives = Run->IsTargetRun() ? Run->GetTargetRunState().GetMaxLives() : -1;
        View.PvpWins = View.bTargetRun ? Run->GetTargetRunState().GetPvpWins(View.CompletedNodes.Num()) : 0;
        View.PvpWinsTarget = View.bTargetRun ? FRunTargetState::PvpWinGoal : 0;
        View.Rating = Run->GetRunRatingView();
        View.bRevived = View.Phase == ERunPhase::Result && View.LastResult == ECombatResult::Victory && !View.CompletedNodes.IsEmpty() && Run->GetTargetRunState().IsLostCombat(View.CompletedNodes.Num() - 1);
        const FRunLevelDesignState& LevelDesign = Run->GetTargetRunState().LevelDesign;
        const int32 CompletedCount = View.CompletedNodes.Num();
        // Tiers added by a lost PvP repeat the last group's rest and monsters.
        // 진 PvP로 늘어난 구간은 마지막 묶음의 휴식·몬스터를 반복합니다.
        const int32 GroupIndex = Run->GetTargetRunState().GetGroupIndex(CompletedCount);
        if (View.Phase == ERunPhase::Result
            && View.LastResult == ECombatResult::Victory
            && CompletedCount % 2 == 1 && !Run->GetTargetRunState().IsLostCombat(CompletedCount - 1)
            && !Run->GetTargetRunState().IsTownRun()
            && LevelDesign.SchemaVersion == 1
            && LevelDesign.Rules.IsValidIndex(GroupIndex))
        {
            View.VictoryRestHP = LevelDesign.Rules[GroupIndex].RestHP;
        }
        View.GoldRewardRecipientIds = Run->GetGoldRewardRecipientIds();
        View.bCanContinueAfterRewards = Run->CanContinueAfterRewards();
        const bool bOrdinarySinglePlayer = !Run->IsManagedRun() && Run->GetRunIdentity().HasSingleLocalParticipant();
        const FRunEncounterOffer* Selected = View.EncounterProgress.FindSelectedOffer();
        const bool bRevival = View.bTargetRun && Selected && Selected->GetResolvedTag().MatchesTag(FRunEncounterOffer::GetRevivalTag());
        const int32 Visit = RunTownServices::VisitNumber(CompletedCount);
        const FRunTownEncounterState& EncounterState = Run->GetTargetRunState().TownEncounter;
        TArray<const RunTownEncounters::FEncounter*> Encounters;
        if (View.EncounterProgress.IsTownVisit()) Encounters = RunTownEncounters::FindPresent(View.EncounterProgress.TownTag, View.PartyMembers, EncounterState, Visit);
        for (const RunTownEncounters::FEncounter* Encounter : Encounters) View.TownEncounters.Add(Encounter->Id);
        for (const FRunPartyMember& Member : View.PartyMembers)
        {
            FText EquipmentError;
            if (Run->CanChangeEquipment(Member.OwnerAccountId, Member.CharacterId, EquipmentError)) View.EquipmentEditableCharacterIds.Add(Member.CharacterId);
            // Resolve each created member's profession once and reuse it for every view list below.
            // 생성된 멤버의 직업은 한 번만 해석하고 아래의 모든 표시 목록에서 재사용합니다.
            FProfessionDefinition Profession;
            FText ProfessionError;
            const bool bResolved = Member.bCreated && Member.CharacterId.IsValid()
                && Run->ResolveMemberProfession(Member, Profession, ProfessionError);
            if (bResolved)
            {
                FRunShopBuyerView& Resource = View.ResourceViews.AddDefaulted_GetRef();
                Resource.CharacterId = Member.CharacterId;
                Resource.MaxHP = Profession.MaxHP;
                Resource.MaxMP = static_cast<float>(Profession.MaxMP);
                Resource.BathCount = Run->GetTargetRunState().BathCount(Member.CharacterId, Visit);
                Resource.HotSpringStacks = Run->GetTargetRunState().HotSpringStacks(Member.CharacterId);
                for (const RunTownEncounters::FEncounter* Encounter : Encounters) Resource.Encounters.Add(RunTownEncounters::MakeView(EncounterState, *Encounter, Member.CharacterId, Visit));
                FRunPartyPortraitView& Portrait = View.SnapshotPartyPortraits.AddDefaulted_GetRef();
                Portrait.CharacterId = Member.CharacterId;
                Portrait.CombatClass = Profession.CombatClass;
                Portrait.Strength = Profession.Strength;
                Portrait.Agility = Profession.Speed;
                Portrait.Intelligence = Profession.Intelligence;
            }
            if (!Member.bCreated || (bRevival ? Member.CurrentHP != 0.f : Member.CurrentHP <= 0.f) || !Member.CharacterId.IsValid() || Member.OwnerAccountId.IsEmpty()) continue;
            const bool bHuman = bOrdinarySinglePlayer ? Member.bPlayerControlled : !Run->HasParticipationRoster() || Run->GetParticipation().HumanParticipants.Contains(Member.OwnerAccountId);
            if (View.bTownPaused || !bHuman) continue;
            View.ShopBuyerCharacterIds.Add(Member.CharacterId);
            // A resolved profession already guarantees a finite positive MaxHP.
            // 해석에 성공한 직업은 이미 유한한 양수 MaxHP를 보장합니다.
            if (bResolved)
            {
                FRunShopBuyerView& BuyerView = View.ShopBuyerViews.AddDefaulted_GetRef();
                BuyerView.CharacterId = Member.CharacterId;
                BuyerView.MaxHP = Profession.MaxHP;
                BuyerView.MaxMP = static_cast<float>(Profession.MaxMP);
            }
        }
        for (const FRunNodeDefinition& Node : View.Nodes)
        {
            if (Run->CanStartNode(Node.NodeId))
            {
                View.AvailableNodes.Add(Node.NodeId);
            }
        }
        const FRunTargetState& Target = Run->GetTargetRunState();
        if (View.Phase == ERunPhase::Map && View.bTargetRun && CompletedCount % 2 != 0 && View.Nodes.IsValidIndex(CompletedCount))
        {
            View.bSnapshotPreview = true;
            // Preview the opponent matched for this battle at departure.
            // 출발할 때 이 전투에 배정한 상대를 미리 보여줍니다.
            if (const FPartySnapshot* Opponent = Target.FindPvpOpponent(CompletedCount))
            {
                View.SnapshotOpponentCatalog = Target.OpponentCatalog;
                View.SnapshotOpponentMembers = Opponent->Members;
                View.SnapshotOpponentName = Opponent->OwnerName;
            }
        }
        const bool bPersonalBoard = View.bPersonalTown && View.Phase == ERunPhase::EncounterChoice && View.bPveQuestAvailable;
        if ((View.Phase == ERunPhase::Map || bPersonalBoard)
            && View.bTargetRun
            && Target.PveDifficulty.SchemaVersion == 1
            && CompletedCount % 2 == 0
            && View.Nodes.IsValidIndex(CompletedCount)
            && (bPersonalBoard || View.AvailableNodes.Contains(View.Nodes[CompletedCount].NodeId)))
        {
            FText DifficultyError;
            if (!RunPveDifficulty::BuildOffers(Target, CompletedCount, View.PveDifficultyOffers, DifficultyError))
            {
                // Invalid previews cannot expose a legacy start button that omits the required choice.
                // 잘못된 미리보기에서는 필수 선택을 누락하는 기존 시작 버튼을 노출하지 않습니다.
                View.AvailableNodes.Reset();
                AppendFlowMessage(View.FlowMessage, DifficultyError);
            }
            else if (Run->UsesWeaponSkills() && Run->UsesPersonalSpoils()) RunCombatRewards::BuildPreviews(Run->GetItemShopState(), View.PveDifficultyOffers);
        }
        if (bPersonalBoard && !Run->GetQuestVote().Votes.IsEmpty())
        {
            FString Tally = FString::Printf(TEXT("퀘스트 투표 %d/%d"), Run->GetQuestVote().Votes.Num(), Run->GetHumanAccounts().Num());
            const auto Count = [Run, &Tally](FGameplayTag Choice, const FString& Name)
            {
                int32 Votes = 0;
                for (const FRunQuestVote& Vote : Run->GetQuestVote().Votes) Votes += Vote.Choice == Choice ? 1 : 0;
                if (Votes > 0) Tally += FString::Printf(TEXT(" · %s %d"), *Name, Votes);
            };
            for (const FRunPveDifficultyOffer& Offer : View.PveDifficultyOffers) Count(Offer.DifficultyTag, Offer.DisplayName.ToString());
            Count(RunPveDifficulty::GetSkippedTag(), TEXT("건너뛰기"));
            AppendFlowMessage(View.FlowMessage, FText::FromString(Tally));
        }
        if (!Run->GetSaveError().IsEmpty())
        {
            // Preserve the preparation reason in both local UI and the replicated presentation.
            // 로컬 UI와 복제된 표시 데이터 모두에서 준비 실패 원인을 보존합니다.
            AppendFlowMessage(View.FlowMessage, Run->GetSaveError());
        }
    }
    return View;
}

void AGameplayGameState::InitializeServerView(AEncounterManager* Encounter, ACombatArena* Arena)
{
    if (!HasAuthority() || !Encounter || !GetGameInstance())
    {
        return;
    }
    if (RunState)
    {
        RunState->OnRunStateChanged.RemoveAll(this);
    }
    if (EncounterManager)
    {
        EncounterManager->OnFlowChanged.RemoveAll(this);
    }
    RunState = GetGameInstance()->GetSubsystem<URunStateSubsystem>();
    EncounterManager = Encounter;
    CombatManager = Encounter->GetCombatManager();
    CombatArena = Arena;
    RunState->OnRunStateChanged.AddUObject(this, &AGameplayGameState::RefreshServerView);
    EncounterManager->OnFlowChanged.AddUObject(this, &AGameplayGameState::RefreshServerView);
    RefreshServerView();
}

void FGameplayViewState::HideInventories()
{
    for (FRunPartyMember& Member : PartyMembers)
    {
        Member.Items.Reset();
        Member.Equipment.Slots.Reset();
        Member.Skills.Reset();
        Member.InnateSkills.Reset();
        Member.SkillPriority = {};
        Member.Consumables.Reset();
    }
    SnapshotPartyPortraits.Reset();
    for (FRunGoldRewardClaim& Claim : GoldRewardState.Claims)
    {
        Claim.TransferredTo.Invalidate();
        Claim.bItemDiscarded = false;
        Claim.bItemSold = false;
    }
}

void AGameplayGameState::RefreshServerView()
{
    if (!HasAuthority())
    {
        return;
    }
    ViewState = FGameplayViewState::FromRun(RunState, EncounterManager ? EncounterManager->GetFlowMessage() : FText::GetEmpty());
    if (RunState && GetNetMode() != NM_Standalone)
    {
        for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        {
            if (AGameplayPlayerController* Controller = Cast<AGameplayPlayerController>(It->Get())) Controller->PublishPrivateInventory(ViewState);
        }
        ViewState.HideInventories();
    }
    ForceNetUpdate();
    OnRep_GameplayView();
}

void AGameplayGameState::OnRep_GameplayView()
{
    OnGameplayViewChanged.Broadcast();
}

void AGameplayGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AGameplayGameState, ViewState);
    DOREPLIFETIME(AGameplayGameState, TownClock);
    DOREPLIFETIME(AGameplayGameState, CombatManager);
    DOREPLIFETIME(AGameplayGameState, CombatArena);
    DOREPLIFETIME(AGameplayGameState, DevelopmentLobby);
}

void AGameplayGameState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (RunState)
    {
        RunState->OnRunStateChanged.RemoveAll(this);
    }
    if (EncounterManager)
    {
        EncounterManager->OnFlowChanged.RemoveAll(this);
    }
    OnGameplayViewChanged.Clear();
    Super::EndPlay(EndPlayReason);
}
