#include "Game/GameState/GameplayGameState.h"
#include "Combat/CombatManager.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/Encounter/EncounterManager.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunTownLayout.h"
#include "Net/UnrealNetwork.h"
#include "Game/Development/DevelopmentCoopLobby.h"

namespace
{
    // Appends an extra line to the flow message unless it is empty or already present.
    // 추가 문구가 비어 있지 않고 아직 포함되지 않았을 때만 흐름 메시지에 덧붙입니다.
    void AppendFlowMessage(FText& Flow, const FText& Extra)
    {
        if (Flow.IsEmpty()) Flow = Extra;
        else if (!Flow.ToString().Contains(Extra.ToString())) Flow = FText::Format(FText::FromString(TEXT("{0}\n{1}")), Flow, Extra);
    }
}

void AGameplayGameState::SetDevelopmentLobby(ADevelopmentCoopLobby* Lobby)
{
    if (!HasAuthority()) return;
    DevelopmentLobby = Lobby;
    ForceNetUpdate();
    OnRep_GameplayView();
}

FGameplayViewState FGameplayViewState::FromRun(const URunStateSubsystem* Run, const FText& Message)
{
    FGameplayViewState View;
    View.FlowMessage = Message;
    if (Run)
    {
        View.Phase = Run->GetPhase();
        View.LastResult = Run->GetLastResult();
        View.PartyMembers = Run->GetPartyMembers();
        View.Nodes = Run->GetNodes();
        View.CompletedNodes = Run->GetCompletedNodes();
        View.EncounterProgress = Run->GetEncounterProgress();
        View.PresentedTownTag = View.EncounterProgress.TownTag;
        View.PresentedTownName = View.EncounterProgress.TownName;
        // A skipped PvE quest records the PvP town as visited without showing it, so the scenery stays in the skipped quest's town.
        // 건너뛴 PvE 퀘스트는 PvP 마을을 보여 주지 않고 방문 처리하므로 풍경은 퀘스트를 건너뛴 마을에 머뭅니다.
        const int32 Boundary = View.EncounterProgress.AfterCompletedNodeCount;
        const TArray<FGameplayTag>& PveTags = Run->GetTargetRunState().PveDifficulty.SelectedTags;
        // A lost PvP returns to its own town, so from then on that town is the one presented.
        // 진 PvP는 자기 마을로 돌아가므로 그 뒤로는 그 마을을 보여 줍니다.
        const bool bSkippedPve = View.EncounterProgress.IsTownVisit() && Boundary % 2 != 0 && PveTags.IsValidIndex(Boundary / 2) && PveTags[Boundary / 2] == RunPveDifficulty::GetSkippedTag() && !Run->GetTargetRunState().IsLostCombat(Boundary);
        if (const FRunTownDefinition* SkippedTown = bSkippedPve ? RunTownLayout::SelectTown(Run->GetTargetRunState(), Boundary - 1) : nullptr)
        {
            View.PresentedTownTag = SkippedTown->TownTag;
            View.PresentedTownName = SkippedTown->TownName;
        }
        View.SkillShopState = Run->GetSkillShopState();
        View.ItemShopState = Run->GetItemShopState();
        // Replicate only displayed stock; candidate catalogs and selection queries stay on the authority.
        // 진열 상품만 복제하고 후보 카탈로그와 선택 조건은 권위 측에 유지합니다.
        View.SkillShopState.Catalog.Reset();
        View.SkillShopState.Query = FGameplayTagQuery();
        View.ItemShopState.Catalog.Reset();
        const FRunWeaponSkillRulesState* FrozenWeaponRules = Run->GetWeaponSkillRules().SchemaVersion == 1 ? &Run->GetWeaponSkillRules() : nullptr;
        View.bCanRerollItemShop = View.Phase == ERunPhase::Shop && View.EncounterProgress.IsItemShop() && RunItemShopCatalog::CanReroll(Run->GetItemShopState(), FrozenWeaponRules);
        View.ItemRarities = Run->GetWeaponSkillRules().Rarities;
        View.RecoveryState = Run->GetRecoveryState();
        View.bTargetRun = Run->IsTargetRun();
        View.TargetCompletedSteps = Run->GetCompletedNodes().Num() + Run->GetTargetRunState().CompletedEncounterChoices.Num();
        View.GoldRewardState = Run->GetGoldRewardState();
        View.bPveQuestAvailable = Run->IsPveQuestAvailable();
        View.bCanReturnToTown = Run->CanReturnToTown();
        View.LivesRemaining = Run->IsTargetRun() ? Run->GetTargetRunState().GetLivesRemaining() : -1;
        View.PvpWins = View.bTargetRun ? View.CompletedNodes.Num() / 2 : 0;
        View.PvpWinsTarget = View.bTargetRun ? View.Nodes.Num() / 2 : 0;
        View.bRevived = View.Phase == ERunPhase::Result && View.LastResult == ECombatResult::Victory && !View.CompletedNodes.IsEmpty() && Run->GetTargetRunState().IsLostCombat(View.CompletedNodes.Num() - 1);
        const FRunLevelDesignState& LevelDesign = Run->GetTargetRunState().LevelDesign;
        const int32 CompletedCount = View.CompletedNodes.Num();
        if (View.Phase == ERunPhase::Result
            && View.LastResult == ECombatResult::Victory
            && CompletedCount % 2 == 1 && !Run->GetTargetRunState().IsLostCombat(CompletedCount - 1)
            && LevelDesign.SchemaVersion == 1
            && LevelDesign.Rules.IsValidIndex(CompletedCount / 2))
        {
            View.VictoryRestHP = LevelDesign.Rules[CompletedCount / 2].RestHP;
        }
        View.GoldRewardRecipientIds = Run->GetGoldRewardRecipientIds();
        View.bCanContinueAfterRewards = Run->CanContinueAfterRewards();
        const bool bOrdinarySinglePlayer = !Run->IsManagedRun()
            && Run->GetRunIdentity().Origin == ERunIdentityOrigin::LocalDevelopment
            && Run->GetRunIdentity().OriginalParticipants.Num() == 1;
        const FRunEncounterOffer* Selected = View.EncounterProgress.FindSelectedOffer();
        const bool bRevival = View.bTargetRun && Selected && Selected->GetResolvedTag().MatchesTag(FRunEncounterOffer::GetRevivalTag());
        TArray<TOptional<FProfessionDefinition>> MemberProfessions;
        MemberProfessions.Reserve(View.PartyMembers.Num());
        for (int32 MemberIndex = 0; MemberIndex < View.PartyMembers.Num(); ++MemberIndex)
        {
            const FRunPartyMember& Member = View.PartyMembers[MemberIndex];
            FText EquipmentError;
            if (Run->CanChangeEquipment(Member.OwnerAccountId, Member.CharacterId, EquipmentError)) View.EquipmentEditableCharacterIds.Add(Member.CharacterId);
            // Resolve each created member's profession once and reuse it for every view list below.
            // 생성된 멤버의 직업은 한 번만 해석하고 아래의 모든 표시 목록에서 재사용합니다.
            TOptional<FProfessionDefinition>& Profession = MemberProfessions.AddDefaulted_GetRef();
            FProfessionDefinition Resolved;
            FText ProfessionError;
            if (Member.bCreated && Run->ResolveMemberProfession(Member, Resolved, ProfessionError)) Profession = Resolved;
            if (Profession.IsSet() && Member.CharacterId.IsValid())
            {
                FRunShopBuyerView& Resource = View.ResourceViews.AddDefaulted_GetRef();
                Resource.CharacterId = Member.CharacterId;
                Resource.MaxHP = Profession->MaxHP;
                Resource.MaxMP = static_cast<float>(Profession->MaxMP);
            }
            if (!Member.bCreated || (bRevival ? Member.CurrentHP != 0.f : Member.CurrentHP <= 0.f) || !Member.CharacterId.IsValid() || Member.OwnerAccountId.IsEmpty()) continue;
            if (!(bOrdinarySinglePlayer ? Member.bPlayerControlled : !Run->IsManagedRun() || Run->GetParticipation().HumanParticipants.Contains(Member.OwnerAccountId))) continue;
            View.ShopBuyerCharacterIds.Add(Member.CharacterId);
            // A resolved profession already guarantees a finite positive MaxHP.
            // 해석에 성공한 직업은 이미 유한한 양수 MaxHP를 보장합니다.
            if (Profession.IsSet())
            {
                FRunShopBuyerView& BuyerView = View.ShopBuyerViews.AddDefaulted_GetRef();
                BuyerView.CharacterId = Member.CharacterId;
                BuyerView.MaxHP = Profession->MaxHP;
                BuyerView.MaxMP = static_cast<float>(Profession->MaxMP);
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
            if (Target.Groups.IsValidIndex(CompletedCount / 2)) View.SnapshotOpponentMembers = Target.Groups[CompletedCount / 2].Opponent.Members;
            for (int32 MemberIndex = 0; MemberIndex < View.PartyMembers.Num(); ++MemberIndex)
            {
                const TOptional<FProfessionDefinition>& Profession = MemberProfessions[MemberIndex];
                if (!Profession.IsSet()) continue;
                FRunPartyCombatStatsView& Stats = View.SnapshotPartyStats.AddDefaulted_GetRef();
                Stats.CharacterId = View.PartyMembers[MemberIndex].CharacterId;
                Stats.MaxHP = Profession->MaxHP;
                Stats.Speed = Profession->Speed;
            }
        }
        if (View.Phase == ERunPhase::Map
            && View.bTargetRun
            && Target.PveDifficulty.SchemaVersion == 1
            && CompletedCount % 2 == 0
            && View.Nodes.IsValidIndex(CompletedCount)
            && View.AvailableNodes.Contains(View.Nodes[CompletedCount].NodeId))
        {
            FText DifficultyError;
            if (!RunPveDifficulty::BuildOffers(Target, CompletedCount, View.PveDifficultyOffers, DifficultyError))
            {
                // Invalid previews cannot expose a legacy start button that omits the required choice.
                // 잘못된 미리보기에서는 필수 선택을 누락하는 기존 시작 버튼을 노출하지 않습니다.
                View.AvailableNodes.Reset();
                AppendFlowMessage(View.FlowMessage, DifficultyError);
            }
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

void AGameplayGameState::RefreshServerView()
{
    if (!HasAuthority())
    {
        return;
    }
    ViewState = FGameplayViewState::FromRun(RunState, EncounterManager ? EncounterManager->GetFlowMessage() : FText::GetEmpty());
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
