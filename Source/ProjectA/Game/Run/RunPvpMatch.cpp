#include "Game/Run/RunPvpMatch.h"
#include "Game/Run/RunRobots.h"

#include "DataAsset/OpponentSnapshotCatalogDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Game/Rating/PlayerRatingRules.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "Game/Run/RunProgressRules.h"
#include "Game/Run/TargetRunTypes.h"
#include "Game/Snapshot/PartySnapshotLibrary.h"
#include "Game/Snapshot/PartySnapshotSelectionLibrary.h"
#include "Unit/EnemyUnit.h"

namespace
{
    bool IsEmptyPvpMatch(const FRunPvpMatchState& Policy)
    {
        const FRunPvpMatchState Empty;
        return FRunPvpMatchState::StaticStruct()->CompareScriptStruct(&Policy, &Empty, 0);
    }

    bool CanMatchPvpRounds(const FRunTargetState& State)
    {
        return State.SchemaVersion == 1
            && State.LevelDesign.SchemaVersion == 1
            && (State.LevelDesign.SnapshotMirrorVersion == 1 || State.LevelDesign.SnapshotMirrorVersion == 2);
    }

    bool MirrorParty(const FRunTargetState& State, int32 CombatIndex, TConstArrayView<FRunPartyMember> Party, const UPartyDefinitionDataAsset& PartyCatalog,
        const UOpponentSnapshotCatalogDataAsset& Catalog, FPartySnapshotMatch& Match, FText& OutError)
    {
        Match.ProgressStage = State.GetPvpStage(CombatIndex);
        Match.Rating = State.PvpMatch.Rating;
        FPartySnapshot& Snapshot = Match.Snapshot;
        Snapshot.ContentVersion = Catalog.ContentVersion;
        Snapshot.SnapshotId = FName(*FString::Printf(TEXT("PartyMirror_%02d"), CombatIndex / 2 + 1));
        FSnapshotItemCatalog Items(Party);
        TArray<const FRunPartyMember*> Sources;
        for (const FRunPartyMember& Source : Items.GetMirrorParty())
        {
            if (Source.bCreated && Source.CurrentHP != 0.f) Sources.Add(&Source);
        }
        if (Sources.IsEmpty())
        {
            OutError = FText::FromString(TEXT("상대 편성에 사용할 생존 파티원이 없습니다."));
            return false;
        }
        Sources.Sort([](const FRunPartyMember& Left, const FRunPartyMember& Right) { return Left.SlotIndex < Right.SlotIndex; });
        for (int32 Index = 0; Index < FRunLevelDesignState::FullPartySize; ++Index)
        {
            const FRunPartyMember& Source = *Sources[Index % Sources.Num()];
            FProfessionDefinition Profession;
            if (!URunStateSubsystem::ResolveProfessionAt(PartyCatalog, State, CombatIndex, Source, Profession, OutError)) return false;
            FPartySnapshotMember& Member = Snapshot.Members.AddDefaulted_GetRef();
            Member.bPartyMirror = true;
            Member.FormationSlot = Index;
            Member.MirrorSourceSlot = Source.SlotIndex;
            Member.MemberId = Member.GetMirrorId(Source.CharacterId);
            Member.ClassId = Source.ClassId;
            Member.CharacterName = Source.CharacterName.ToString();
            Member.Appearance = Source.Appearance;
            Member.SkillPriority = Source.SkillPriority;
            Member.TownEffects = Source.TownGrowth.Effects;
            Member.TownZone = Source.TownGrowth.Zone;
            Member.TownBond = Source.TownGrowth.Bond;
            Member.OpeningGold = Source.Gold;
            const auto& Robot = State.TownEncounter.Robot;
            Member.RobotHeart = Robot.Heart(Source.CharacterId);
            if (Robot.Deployed() && !Snapshot.Robot.Role.IsValid()
                && Robot.Owner == Source.CharacterId)
            {
                Snapshot.Robot = Robot.Body;
                Snapshot.Robot.OwnerSlot = Member.FormationSlot;
            }
            FPartySnapshotStats& Stats = Member.Stats;
            Stats.MaxHP = Profession.MaxHP;
            Stats.CurrentHP = Source.CurrentHP < 0.f ? Stats.MaxHP : FMath::Min(Source.CurrentHP, Stats.MaxHP);
            Stats.MaxMP = Profession.MaxMP;
            Stats.CurrentMP = Source.CurrentMP < 0.f ? Stats.MaxMP : FMath::Clamp(FMath::RoundToInt(Source.CurrentMP), 0, Stats.MaxMP);
            Stats.Speed = Profession.Speed;
            Stats.Strength = Profession.Strength;
            Stats.Intelligence = Profession.Intelligence;
            for (const FSoftObjectPath& Skill : Source.Skills) Member.SkillIds.Add(RunChoiceLog::SkillKey(Skill));
            for (const FRunEquipmentSlot& Slot : Source.Equipment.Slots)
            {
                if (!Source.Items.IsValidIndex(Slot.ItemIndex))
                {
                    OutError = FText::FromString(TEXT("출전 파티의 착용 장비를 찾을 수 없습니다."));
                    return false;
                }
                Member.EquipmentSlots.Add(Slot.SlotTag);
                Member.EquipmentIds.Add(RunChoiceLog::ItemKey(Source.Items[Slot.ItemIndex]));
            }
        }
        for (FPartySnapshotMember& Member : Snapshot.Members) Member.TacticAllySlot = Items.ResolveMirrorAllySlot(Snapshot, Member);
        return Catalog.ValidateForEncounter(Snapshot, 4, OutError, &Items);
    }

    // One draw stream per round from the Run's original seed, so repeating a departure draws the same opponent without consuming global RNG.
    // Run의 최초 시드에서 회차마다 추첨 흐름 하나를 만들어 전역 난수를 쓰지 않고 같은 출발을 반복해도 같은 상대를 뽑습니다.
    FRandomStream MakePvpRoundStream(int32 Seed, int32 RoundIndex)
    {
        uint32 Value = static_cast<uint32>(Seed) ^ (0x3c6ef372u * static_cast<uint32>(RoundIndex + 1));
        Value ^= Value >> 15;
        Value *= 0x2c1b3c6du;
        Value ^= Value >> 12;
        return FRandomStream(static_cast<int32>(Value));
    }
}

bool RunPvpMatch::Load(FRunTargetState& State, FText& OutError)
{
    const FPartySnapshotMatchRules& Rules = GetDefault<UProjectASnapshotMatchSettings>()->Rules;
    return LoadFromRules(Rules, GetDefault<UProjectAPlayerRatingSettings>()->Rules.InitialRating, State, OutError);
}

bool RunPvpMatch::LoadFromRules(const FPartySnapshotMatchRules& Rules, int32 Rating, FRunTargetState& State, FText& OutError)
{
    OutError = NSLOCTEXT("RunPvpMatch", "InvalidPolicy", "PvP 매칭 수치가 올바르지 않거나 회차별 상대를 배정할 수 없는 Run입니다. 프로젝트 설정의 ProjectA Snapshot Matching을 확인해 주세요.");
    const bool bNewPolicy = CanMatchPvpRounds(State) && IsEmptyPvpMatch(State.PvpMatch);
    if (!Rules.IsValid() || !bNewPolicy) return false;
    State.PvpMatch.SchemaVersion = 1;
    State.PvpMatch.Rules = Rules;
    State.PvpMatch.Rating = Rating;
    OutError = FText::GetEmpty();
    return true;
}

bool RunPvpMatch::Assign(FRunTargetState& State, int32 CombatIndex, const TArray<FPartySnapshotCandidate>& Candidates, TConstArrayView<FRunPartyMember> Party,
    const UPartyDefinitionDataAsset& PartyCatalog, FText& OutError)
{
    OutError = FText::GetEmpty();
    FRunPvpMatchState& Policy = State.PvpMatch;
    const bool bSnapshotBattle = CombatIndex >= 0 && CombatIndex % 2 != 0;
    if (!bSnapshotBattle || Policy.SchemaVersion == 0) return true;
    const int32 RoundIndex = CombatIndex / 2;
    if (Policy.Rounds.Num() > RoundIndex) return true;

    OutError = NSLOCTEXT("RunPvpMatch", "InvalidRound", "PvP 상대를 배정할 회차가 올바르지 않습니다. 앞선 회차의 상대 기록과 진행 상태를 확인해 주세요.");
    const bool bNextRound = Policy.SchemaVersion == 1 && Policy.Rounds.Num() == RoundIndex;
    if (!bNextRound || !CanMatchPvpRounds(State)) return false;
    const UOpponentSnapshotCatalogDataAsset* Catalog = Cast<UOpponentSnapshotCatalogDataAsset>(State.OpponentCatalog.TryLoad());
    OutError = NSLOCTEXT("RunPvpMatch", "MissingCatalog", "PvP 상대를 정할 Snapshot 카탈로그를 불러올 수 없습니다.");
    if (!Catalog) return false;

    FPartySnapshotMatchRequest Request;
    Request.ProgressStage = State.GetPvpStage(CombatIndex);
    Request.Rating = Policy.Rating;
    for (const FPartySnapshotMatch& Round : Policy.Rounds) if (!Round.IsPartyMirror()) Request.ExcludedSnapshotIds.AddUnique(Round.Snapshot.SnapshotId);
    FRandomStream Random = MakePvpRoundStream(State.EncounterSeed, RoundIndex);
    FPartySnapshotMatch Match;
    const ESnapshotDraw Draw = UPartySnapshotSelectionLibrary::MatchOpponent(Request, Candidates, Catalog, Policy.Rules, Random, Match, OutError);
    if (Draw == ESnapshotDraw::Rejected) return false;
    if (Draw == ESnapshotDraw::NoCandidate && !MirrorParty(State, CombatIndex, Party, PartyCatalog, *Catalog, Match, OutError)) return false;

    // Freeze the content a new opponent brings on first sight; a mapping the Run already froze is never replaced.
    // 새 상대가 가져온 콘텐츠를 처음 만날 때 고정하며 Run이 이미 고정한 연결은 바꾸지 않습니다.
    for (const FPartySnapshotMember& Member : Match.Snapshot.Members)
    {
        if (!State.SnapshotClasses.Contains(Member.ClassId)) State.SnapshotClasses.Add(Member.ClassId, FSoftClassPath(Catalog->EnemyClasses.FindRef(Member.ClassId).Get()));
        if (Member.bPartyMirror) continue;
        for (const FName SkillId : Member.SkillIds)
        {
            if (!State.SnapshotSkills.Contains(SkillId)) State.SnapshotSkills.Add(SkillId, FSoftObjectPath(Catalog->Skills.FindRef(SkillId)));
        }
    }
    Policy.Rounds.Add(MoveTemp(Match));
    OutError = FText::GetEmpty();
    return true;
}

bool RunPvpMatch::UpgradeOpponents(URunSaveGame& Save, FText& OutError)
{
    FRunTargetState& State = Save.TargetRun;
    if (State.LevelDesign.SchemaVersion != 1) return true;
    if (State.LevelDesign.SnapshotMirrorVersion == 2 && State.LevelDesign.bFixedPartyBalance) return true;
    const int32 Completed = Save.CompletedNodes.Num();
    const bool bPreview = Save.Phase == ERunPhase::Map || Save.Phase == ERunPhase::Preparing;
    const bool bPending = Completed % 2 != 0 && bPreview;
    FRunPvpMatchState& Policy = State.PvpMatch;

    // Preserve historical rounds and active combat checkpoints. Only an unplayed generated opponent can change.
    // 지난 회차와 진행 중인 전투 체크포인트는 보존하고 아직 싸우지 않은 자동 생성 상대만 바꿉니다.
    if (Policy.SchemaVersion == 0)
    {
        Policy.SchemaVersion = 1;
        Policy.bUnratedLegacy = true;
        Policy.Rating = GetDefault<UProjectAPlayerRatingSettings>()->Rules.InitialRating;
        Policy.Rules = GetDefault<UProjectASnapshotMatchSettings>()->Rules;
        const int32 Played = (Completed + (Save.Phase == ERunPhase::Combat ? 1 : 0)) / 2;
        for (int32 Index = 0; Index < Played; ++Index)
        {
            FPartySnapshotMatch& Round = Policy.Rounds.AddDefaulted_GetRef();
            Round.Snapshot = State.Groups[State.GetGroupIndex(Index * 2 + 1)].Opponent;
            Round.ProgressStage = State.GetPvpStage(Index * 2 + 1);
            Round.Rating = Policy.Rating;
            Round.bDummy = true;
        }
    }
    else if (bPending
        && !Policy.Rounds.IsEmpty()
        && (Policy.Rounds.Last().bDummy || Policy.Rounds.Last().IsPartyMirror())) Policy.Rounds.Pop();
    State.LevelDesign.SnapshotMirrorVersion = 2;
    for (FTargetRunGroup& Group : State.Groups) Group.Opponent = FPartySnapshot();
    if (Save.Phase != ERunPhase::Combat && !State.LevelDesign.bFixedPartyBalance)
    {
        State.LevelDesign.bFixedPartyBalance = true;
        if (!RunLevelDesign::Build(State, OutError)) return false;
    }
    if (!bPending || Policy.Rounds.Num() > Completed / 2) return true;
    const UPartyDefinitionDataAsset* PartyCatalog = Cast<UPartyDefinitionDataAsset>(Save.Catalog.TryLoad());
    return PartyCatalog && Assign(State, Completed, {}, Save.Party, *PartyCatalog, OutError);
}

bool RunPvpMatch::Validate(const FRunTargetState& State, const FRunProgressView& Progress, TConstArrayView<FRunPartyMember> Party, FText& OutError)
{
    OutError = NSLOCTEXT("RunPvpMatch", "InvalidState", "저장된 PvP 매칭 수치 또는 회차별 상대 기록이 진행 상태와 일치하지 않습니다. 저장 원본을 유지합니다.");
    const FRunPvpMatchState& Policy = State.PvpMatch;
    if (Policy.SchemaVersion == 0)
    {
        if (!IsEmptyPvpMatch(Policy) || State.LevelDesign.SnapshotMirrorVersion == 2) return false;
        OutError = FText::GetEmpty();
        return true;
    }
    const bool bValidPolicy = Policy.SchemaVersion == 1 && Policy.Rules.IsValid();
    if (!bValidPolicy || !CanMatchPvpRounds(State)) return false;

    // Every finished Snapshot battle has its round, and so does the next one once the party has left the town before it.
    // 끝난 Snapshot 전투마다 회차가 있고, 다음 Snapshot 전투는 파티가 그 앞 마을을 떠난 뒤부터 회차가 있습니다.
    const int32 Completed = Progress.CompletedNodes.Num();
    const bool bDeparted = Progress.Phase == ERunPhase::Map
        || Progress.Phase == ERunPhase::Preparing
        || Progress.Phase == ERunPhase::Combat
        || Progress.Phase == ERunPhase::Defeat;
    const int32 NextRound = Completed % 2 != 0 && bDeparted ? 1 : 0;
    if (Policy.Rounds.Num() != Completed / 2 + NextRound) return false;

    const UOpponentSnapshotCatalogDataAsset* Catalog = Cast<UOpponentSnapshotCatalogDataAsset>(State.OpponentCatalog.TryLoad());
    if (!Catalog) return false;
    FSnapshotItemCatalog Items(Party);
    TSet<FName> MetIds;
    for (int32 RoundIndex = 0; RoundIndex < Policy.Rounds.Num(); ++RoundIndex)
    {
        const FPartySnapshotMatch& Round = Policy.Rounds[RoundIndex];
        if (Round.IsPartyMirror()
            && (Round.Rating != Policy.Rating || Round.bDummy)) return false;
        const bool bMetAgain = !Round.bDummy
            && !Round.IsPartyMirror()
            && MetIds.Contains(Round.Snapshot.SnapshotId);
        if (Round.ProgressStage != State.GetPvpStage(RoundIndex * 2 + 1) || bMetAgain) return false;
        if (!Round.IsPartyMirror()) MetIds.Add(Round.Snapshot.SnapshotId);
        // A finished round is never spawned again, so only its shape is checked; this keeps the cost of a save from growing with the Run.
        // The round still to be fought must spawn from the catalog and from the content this Run froze.
        // 끝난 회차는 다시 생성하지 않으므로 형태만 확인하며, 그래서 저장 검증 비용이 Run 길이에 따라 늘지 않습니다.
        // 아직 치를 회차는 카탈로그와 이 Run이 고정한 콘텐츠로 생성할 수 있어야 합니다.
        const bool bToBeFought = RoundIndex >= Completed / 2;
        if (bToBeFought
            && State.LevelDesign.bFixedPartyBalance
            && Round.IsPartyMirror()
            && Round.Snapshot.Members.Num() != FRunLevelDesignState::FullPartySize) return false;
        FText SnapshotError;
        const bool bValidSnapshot = bToBeFought ? Catalog->ValidateForEncounter(Round.Snapshot, 4, SnapshotError, &Items) : UPartySnapshotLibrary::ValidateSnapshot(Round.Snapshot, SnapshotError);
        if (!bValidSnapshot)
        {
            OutError = SnapshotError;
            return false;
        }
        if (bToBeFought && !IsFrozenContent(State, *Catalog, Round.Snapshot)) return false;
        if (bToBeFought && Round.IsPartyMirror()
            && !RunRobots::ValidateMirror(State.TownEncounter.Robot, Round.Snapshot, Party)) return false;
    }
    OutError = FText::GetEmpty();
    return true;
}

bool RunPvpMatch::IsFrozenContent(const FRunTargetState& State, const UOpponentSnapshotCatalogDataAsset& Catalog, const FPartySnapshot& Snapshot)
{
    if (Snapshot.Robot.Role.IsValid() && !State.LevelDesign.Catalog.ContainsByPredicate([&](const auto& Enemy) { return Enemy.MonsterId == Snapshot.Robot.Model; })) return false;
    for (const FPartySnapshotMember& Member : Snapshot.Members)
    {
        if (State.SnapshotClasses.FindRef(Member.ClassId) != FSoftClassPath(Catalog.EnemyClasses.FindRef(Member.ClassId).Get())) return false;
        if (Member.bPartyMirror) continue;
        for (const FName SkillId : Member.SkillIds)
        {
            if (State.SnapshotSkills.FindRef(SkillId) != FSoftObjectPath(Catalog.Skills.FindRef(SkillId))) return false;
        }
    }
    return true;
}
