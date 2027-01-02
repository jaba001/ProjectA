#include "Combat/Round/CombatRoundCoordinator.h"
#include "Abilities/GameplayAbility.h"
#include "Combat/Checkpoint/CombatCheckpointLibrary.h"
#include "Combat/CombatManager.h"
#include "Combat/Commands/CombatActionAuthority.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Game/Encounter/CombatArena.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Grid/Combat/CombatGridManager.h"
#include "Grid/Combat/CombatGridTile.h"
#include "Unit/PlayerUnit.h"
#include "Unit/CharacterAppearanceComponent.h"

bool ACombatRoundCoordinator::CapturePlanningCheckpoint(FCombatCheckpointData& OutCheckpoint, FText& OutError) const
{
    OutError = NSLOCTEXT("CombatRoundCheckpointText", "M_66809E02", "계획 단계의 전투 상태와 Run 소유권을 저장할 수 없습니다.");
    const URunStateSubsystem* Run = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    const UCombatActionAuthority* Authority = IsValid(CombatManager) ? CombatManager->GetActionAuthority() : nullptr;
    if (!HasAuthority() || View.Phase != ECombatRoundPhase::Planning || !Projectiles.IsEmpty() || !Run || Run->GetPhase() != ERunPhase::Combat || !Authority || !View.CombatId.IsValid() || !FRunIdentityData::StaticStruct()->CompareScriptStruct(&Run->GetRunIdentity(), &Authority->GetRunIdentity(), 0)) return false;
    if (!ActiveEffects.IsEmpty()) return false;
    if (Run->GetRunIdentity().Origin == ERunIdentityOrigin::LegacyOffline && GetNetMode() != NM_Standalone) return false;
    const FCombatCheckpointData& Previous = Run->GetCombatCheckpoint();
    if (Previous.Revision >= MAX_int64 - 1) return false;
    FCombatCheckpointData Candidate;
    Candidate.SchemaVersion = UCombatCheckpointLibrary::CurrentSchemaVersion;
    Candidate.ContentVersion = UCombatCheckpointLibrary::CurrentContentVersion;
    Candidate.AttemptId = Run->HasCombatCheckpoint() ? Previous.AttemptId : View.CombatId;
    Candidate.Revision = Previous.Revision + 1;
    Candidate.Identity = Run->GetRunIdentity();
    Candidate.NodeId = Run->GetCurrentNodeId();
    Candidate.EncounterId = Run->GetCurrentEncounterId();
    Candidate.RoundNumber = View.RoundNumber;
    Candidate.bWorldPveEnemies = IsValid(Arena) && Arena->UsesWorldPveEnemies();
    Candidate.Report = CombatReport;
    Candidate.PlanRevision = View.PlanRevision;
    if (Run->HasCombatCheckpoint())
    {
        Candidate.bHasOpponentSnapshot = Previous.bHasOpponentSnapshot;
        Candidate.OpponentSnapshot = Previous.OpponentSnapshot;
        Candidate.OpponentCatalog = Previous.OpponentCatalog;
    }
    else if (Run->IsTargetRun() && Run->GetCompletedNodes().Num() % 2 != 0)
    {
        // Validate the first combat plan against the opponent's equipped weapon skills as well.
        // 첫 전투 계획부터 상대의 장착 무기 스킬을 포함해 검증합니다.
        const FRunTargetState& Target = Run->GetTargetRunState();
        const FPartySnapshot* Opponent = Target.FindPvpOpponent(Run->GetCompletedNodes().Num());
        if (!Opponent) return false;
        Candidate.bHasOpponentSnapshot = true;
        Candidate.OpponentCatalog = Target.OpponentCatalog;
        Candidate.OpponentSnapshot = *Opponent;
    }
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        AUnitBase* Unit = Entry.Unit;
        if (!IsValid(Unit) || !Unit->GetAttributeSet()) return false;
        const UAS_Unit* Attributes = Unit->GetAttributeSet();
        if (Attributes->GetShield() != 0.f)
        {
            OutError = NSLOCTEXT("CombatRoundCheckpointText", "M_AE610326", "라운드 보호막은 준비 상태 저장 전에 제거되어야 합니다.");
            return false;
        }
        FCombatCheckpointUnit& Saved = Candidate.Units.AddDefaulted_GetRef();
        Saved.UnitId = Authority->GetUnitId(Unit);
        Saved.RoundUnitId = Entry.UnitId;
        Saved.Team = Unit->GetTeam();
        Saved.UnitClass = FSoftObjectPath(Unit->GetClass());
        Saved.CharacterName = Unit->RuntimeCharacterName;
        if (Unit->CharacterAppearance) Saved.Appearance = Unit->CharacterAppearance->Selection;
        Saved.bDead = !Unit->IsUnitAlive();
        Saved.HP = Saved.bDead ? 0.0f : Attributes->GetHP();
        Saved.MaxHP = Attributes->GetMaxHP();
        Saved.Speed = Attributes->GetSpeed();
        Saved.Strength = Attributes->GetStrength();
        Saved.Intelligence = Attributes->GetIntelligence();
        Saved.MP = Unit->GetCurrentMP();
        Saved.MaxMP = Unit->GetMaxMP();
        Saved.HealingItemCount = Unit->HealingItemCount;
        Saved.TownEffects = Unit->GetTownEffects();
        Saved.TownBond = Unit->GetTownBond();
        Saved.NaturalArmor = Unit->NaturalArmor;
        Saved.SkillPriority = Unit->GetSkillPriority();
        Saved.HealingItemAmount = Unit->HealingItemAmount;
        Saved.Consumables = Unit->Consumables;
        Saved.Ammo = Entry.Ammo;
        Saved.bHasTile = Unit->GetCurrentTile() != nullptr;
        Saved.GridCoord = Entry.HomeCoord;
        Saved.Transform = Unit->GetActorTransform();
        Saved.DefaultAttackAbility = FSoftObjectPath(Unit->GetDefaultAttackAbilityClass().Get());
        if (!Saved.bDead) Saved.Statuses = Entry.Statuses;
        if (Saved.bHasTile && (!IsValid(Arena) || !IsValid(Arena->Grid) || Unit->GetCurrentTile()->GridCoord != Entry.HomeCoord || Arena->Grid->GetTileAtCoord(Entry.HomeCoord) != Unit->GetCurrentTile() || Unit->GetCurrentTile()->GetOccupyingUnit() != Unit)) return false;
        for (USkillDefinitionDataAsset* Skill : Unit->GetEquippedSkillDataAssets())
        {
            if (!IsValid(Skill)) return false;
            Saved.Skills.Add(FSoftObjectPath(Skill));
        }
        if (Saved.Team == ETeam::Player)
        {
            Saved.CharacterId = Authority->GetCharacterId(Unit);
            Saved.OwnerAccountId = Authority->GetOwnerAccountId(Unit);
            Saved.PartySlot = Authority->GetPartySlot(Unit);
            const FRunPartyMember* Member = Run->GetPartyMembers().FindByPredicate([&Saved](const FRunPartyMember& PartyMember) { return PartyMember.bCreated && PartyMember.SlotIndex == Saved.PartySlot && PartyMember.CharacterId == Saved.CharacterId && PartyMember.OwnerAccountId == Saved.OwnerAccountId; });
            const APlayerUnit* Player = Cast<APlayerUnit>(Unit);
            if (!Member || !Player) return false;
            Saved.PartyControlMode = Player->GetPartyControlMode();
            if (Saved.CharacterName.IsEmpty()) Saved.CharacterName = Member->CharacterName;
        }
        if (Saved.CharacterName.IsEmpty()) Saved.CharacterName = FText::FromString(Unit->GetClass()->GetName());
        FCombatCheckpointRoundPlan& Plan = Candidate.RoundPlans.AddDefaulted_GetRef();
        Plan.UnitId = Entry.UnitId;
        Plan.Command = Saved.bDead ? FCombatRoundCommand() : Entry.Command;
        Plan.Command.UnitId = Entry.UnitId;
        Plan.bReady = Saved.bDead || Entry.bReady;
    }
    if (!UCombatCheckpointLibrary::Validate(Candidate, Run->GetPartyMembers(), OutError, &Run->GetWeaponSkillRules(), nullptr, Run->GetNoonDuelParticipant())) return false;
    OutCheckpoint = MoveTemp(Candidate);
    OutError = FText::GetEmpty();
    return true;
}

bool ACombatRoundCoordinator::RestorePlanningCheckpoint(const FCombatCheckpointData& Checkpoint, FText& OutError)
{
    OutError = NSLOCTEXT("CombatRoundCheckpointText", "M_6CEC8EAA", "저장된 준비 계획과 복원된 전투 유닛이 일치하지 않습니다.");
    const URunStateSubsystem* Run = GetGameInstance() ? GetGameInstance()->GetSubsystem<URunStateSubsystem>() : nullptr;
    const UCombatActionAuthority* Authority = IsValid(CombatManager) ? CombatManager->GetActionAuthority() : nullptr;
    if (!HasAuthority() || !Run || Run->GetPhase() != ERunPhase::Combat || !Authority || Checkpoint.SchemaVersion != UCombatCheckpointLibrary::CurrentSchemaVersion || View.Units.Num() != Checkpoint.Units.Num() || !IsValid(Arena) || !IsValid(Arena->Grid) || !Projectiles.IsEmpty() || !FRunIdentityData::StaticStruct()->CompareScriptStruct(&Run->GetRunIdentity(), &Checkpoint.Identity, 0)) return false;
    if (Checkpoint.Identity.Origin == ERunIdentityOrigin::LegacyOffline && GetNetMode() != NM_Standalone) return false;
    if (!ActiveEffects.IsEmpty()) return false;
    if (!UCombatCheckpointLibrary::Validate(Checkpoint, Run->GetPartyMembers(), OutError, &Run->GetWeaponSkillRules(), nullptr, Run->GetNoonDuelParticipant())) return false;
    OutError = NSLOCTEXT("CombatRoundCheckpointText", "M_E6980444", "저장된 유닛의 소유권·체력·MP·배치를 복원하지 못했습니다.");
    FCombatRoundView Restored = View;
    Restored.RoundNumber = Checkpoint.RoundNumber;
    Restored.PlanRevision = Checkpoint.PlanRevision;
    Restored.Phase = ECombatRoundPhase::Planning;
    Restored.ElapsedSeconds = 0.0f;
    Restored.PendingProjectiles = 0;
    Restored.PendingEffects = 0;
    float HighestSpeed = 0.0f;
    for (int32 Index = 0; Index < Restored.Units.Num(); ++Index)
    {
        FCombatRoundUnitView& Entry = Restored.Units[Index];
        const FCombatCheckpointUnit& Saved = Checkpoint.Units[Index];
        AUnitBase* Unit = Entry.Unit;
        if (IsValid(Unit) && Unit->GetAttributeSet() && Unit->GetAttributeSet()->GetShield() != 0.f) return false;
        const FCombatCheckpointRoundPlan* Plan = Checkpoint.RoundPlans.FindByPredicate([&Saved](const FCombatCheckpointRoundPlan& Candidate) { return Candidate.UnitId == Saved.RoundUnitId; });
        if (!IsValid(Unit) || !Unit->GetAttributeSet() || !Plan || FSoftObjectPath(Unit->GetClass()) != Saved.UnitClass || Unit->GetTeam() != Saved.Team || Unit->IsUnitAlive() == Saved.bDead || !FMath::IsNearlyEqual(Unit->GetAttributeSet()->GetHP(), Saved.HP) || Unit->GetCurrentMP() != Saved.MP) return false;
        if (Saved.Team == ETeam::Player && (Authority->GetPartySlot(Unit) != Saved.PartySlot || Authority->GetCharacterId(Unit) != Saved.CharacterId || Authority->GetOwnerAccountId(Unit) != Saved.OwnerAccountId)) return false;
        if (!Unit->CharacterAppearance || !FCharacterAppearanceSelection::StaticStruct()->CompareScriptStruct(&Unit->CharacterAppearance->Selection, &Saved.Appearance, 0)) return false;
        if (Unit->GetSkillPriority() != Saved.SkillPriority || Unit->Consumables.Num() != Saved.Consumables.Num()) return false;
        for (int32 StackIndex = 0; StackIndex < Saved.Consumables.Num(); ++StackIndex)
        {
            if (!FRunConsumableStack::StaticStruct()->CompareScriptStruct(&Unit->Consumables[StackIndex], &Saved.Consumables[StackIndex], 0)) return false;
        }
        if (Saved.bHasTile && (Unit->GetCurrentTile() != Arena->Grid->GetTileAtCoord(Saved.GridCoord) || !Unit->GetCurrentTile() || Unit->GetCurrentTile()->GetOccupyingUnit() != Unit)) return false;
        if (!Saved.bHasTile && Unit->GetCurrentTile()) return false;
        // Statuses already passed this planning boundary when saved, so restore them without advancing again.
        // 저장 시점에 이미 이번 계획 경계를 지났으므로 상태를 다시 진행하지 않고 복원합니다.
        TSet<FGameplayTag> SeenStatuses;
        for (const FCombatStatusEntry& Status : Saved.Statuses)
        {
            bool bDuplicate = false;
            SeenStatuses.Add(Status.Status, &bDuplicate);
            if (Saved.bDead || bDuplicate || !CombatStatusRules::IsValidEntry(Status)) return false;
        }
        Entry.Statuses = Saved.Statuses;
        if (!CombatStatusRules::RestoreShatterMark(Entry.Statuses)) return false;
        Entry.UnitId = Saved.RoundUnitId;
        Entry.HomeCoord = Saved.GridCoord;
        Entry.HP = Saved.HP;
        if (Saved.Ammo > Entry.Ammo) return false;
        Entry.Ammo = Saved.Ammo;
        Entry.Speed = CombatStatusRules::ChilledSpeed(Unit->GetCombatSpeed(), Entry.Statuses, StatusTuning);
        Entry.Command = Plan->Command;
        Entry.Command.SkillId = UCombatCheckpointLibrary::ResolveSavedSkillId(Entry.Command.SkillId);
        // After validation, skip an obsolete free spell or an AI owner's consumable without granting MP or spending stock.
        // 검증 후 과거의 무료 주문이나 AI 전환 시의 소모품 요청은 MP 지급이나 재고 차감 없이 대기로 복원합니다.
        const FCombatRoundSkill* SavedSkill = FindCommandSkill(Entry.Command);
        if (SavedSkill
            && Entry.OwnerSlot == 0
            && (RunRecoveryRules::IsConsumable(*SavedSkill) || UCombatCheckpointLibrary::IsLegacyMonsterSpell(Checkpoint, Saved, *Plan, SavedSkill->MPCost)))
        {
            Entry.Command = FCombatRoundCommand();
            Entry.Command.UnitId = Entry.UnitId;
        }
        // Explicit resume control changes retain saved commands and allow current AI owners to execute them.
        // 명시적 재개의 조작 모드 변경은 저장 명령을 유지하고 현재 AI 조작 유닛이 실행하게 합니다.
        Entry.bReady = Saved.bDead || Entry.OwnerSlot == 0 || Plan->bReady;
        Entry.ActionPhase = Saved.bDead ? ECombatRoundActionPhase::Cancelled : ECombatRoundActionPhase::Planned;
        Entry.Status = FText::FromString(Saved.bDead ? TEXT("사망") : Entry.bReady ? TEXT("저장된 준비 완료 복구") : TEXT("저장된 계획 복구"));
        if (!Saved.bDead) HighestSpeed = FMath::Max(HighestSpeed, Entry.Speed);
    }
    for (FCombatRoundUnitView& Entry : Restored.Units) Entry.StartDelay = CombatRoundRules::StartDelay(HighestSpeed, Entry.Speed);
    const FCombatRoundView PreviousView = View;
    View = MoveTemp(Restored);
    // Auto battle resumes from the opening boundary; saved human drafts from round planning are discarded.
    // 자동 전투는 시작 경계에서 재개하며 라운드 계획 시절의 인간 초안은 버립니다.
    if (bAutoBattle)
    {
        ApplyAutoPlanningBoundary();
        ScheduleAutoBattleIntro();
    }
    for (const FCombatRoundUnitView& Entry : View.Units)
    {
        if (!Entry.Unit->IsUnitAlive()) continue;
        if (Entry.bReady && !ValidateCommand(Entry.Command, OutError))
        {
            View = PreviousView;
            return false;
        }
    }
    Actions.Reset();
    Actions.SetNum(View.Units.Num());
    for (int32 Index = 0; Index < View.Units.Num(); ++Index)
    {
        AUnitBase* Unit = View.Units[Index].Unit;
        Unit->UnitIndex = View.Units[Index].UnitId;
        CombatStatusRules::SyncOwnedTags(Unit, View.Units[Index].Statuses);
        Actions[Index].OriginalLocation = Unit->GetActorLocation();
        Unit->ForceNetUpdate();
    }
    if (Checkpoint.Report.Units.Num() == View.Units.Num())
    {
        // Keep the identities registered from the live units, which a checkpoint saved before they existed does not hold.
        // 현재 유닛으로 등록한 식별 정보를 유지하며 그 정보가 생기기 전에 저장한 체크포인트에는 없습니다.
        const TArray<FCombatReportUnit> Registered = MoveTemp(CombatReport.Units);
        TArray<FCombatReportPortrait> Portraits = MoveTemp(CombatReport.Portraits);
        CombatReport = Checkpoint.Report;
        CombatReport.CombatId = View.CombatId;
        CombatReport.Portraits = MoveTemp(Portraits);
        for (int32 Index = 0; Index < Registered.Num(); ++Index) CombatReport.Units[Index].MonsterId = Registered[Index].MonsterId;
        PublishedReportEvents = INDEX_NONE;
    }
    Accumulator = SimulationTime = MontageClock = 0.0;
    bLockRetryBlocked = false;
    bHumanReadyPersisted = View.Units.ContainsByPredicate([](const FCombatRoundUnitView& Entry) { return Entry.OwnerSlot > 0 && Entry.bReady; });
    ResetSlotRevisions();
    View.Message = NSLOCTEXT("CombatRoundCheckpointText", "M_651148AA", "마지막으로 저장한 준비 상태를 복구했습니다.");
    OutError = FText::GetEmpty();
    PublishState();
    return true;
}
