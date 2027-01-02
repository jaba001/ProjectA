#include "Combat/Round/CombatPlanValidator.h"
#include "Combat/Checkpoint/CombatCheckpointLibrary.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunWeaponActives.h"

bool UCombatCheckpointLibrary::IsLegacyMonsterSpell(const FCombatCheckpointData& Checkpoint, const FCombatCheckpointUnit& Unit, const FCombatCheckpointRoundPlan& Plan, int32 MPCost)
{
    // Only old manual PvE plans could save an armed, zero-MP monster's free spell before resolution.
    // 소모 MP 도입 전 수동 PvE의 준비 완료 계획에만 최대 MP 0인 몬스터의 무료 주문이 저장될 수 있습니다.
    if (Checkpoint.SchemaVersion != CurrentSchemaVersion
        || Checkpoint.Report.bAutoBattle
        || Checkpoint.bHasOpponentSnapshot
        || Unit.Team != ETeam::Enemy
        || Unit.bDead
        || Unit.MaxMP != 0
        || Unit.MP != 0
        || Unit.Skills.Num() != 2
        || !Plan.bReady
        || Plan.Command.bHasTargetLocation
        || Plan.Command.TargetUnitId == INDEX_NONE
        || MPCost != 1) return false;
    FString Id = Plan.Command.SkillId.ToString();
    if (!Id.RemoveFromStart(TEXT("SkillDefinitionDataAsset:DA_MonsterMagic_")) || Id.IsEmpty()) return false;
    if (Unit.UnitClass.GetAssetName() != TEXT("BP_Monster_") + Id + TEXT("_C")) return false;
    const auto Equipped = [&Unit, &Id](const TCHAR* Prefix)
    {
        const FString Name = Prefix + Id;
        return Unit.Skills.Contains(FSoftObjectPath(TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Skills/Monsters/") + Name + TEXT(".") + Name));
    };
    return Equipped(TEXT("DA_Monster_")) && Equipped(TEXT("DA_MonsterMagic_"));
}

bool CombatPlanValidation::ValidateCheckpointPlans(const FCombatCheckpointData& Checkpoint, FText& OutError, const FRunWeaponSkillRulesState* WeaponSkillRules,
    const TMap<int32, TArray<FRunEquipmentVisual>>* ActiveEquipment, const TMap<int32, FGameplayTagContainer>* ActiveTownEffects)
{
    OutError = NSLOCTEXT("CombatCheckpoint", "RoundPlans", "저장된 준비 계획·대상·비용이 현재 전투 상태와 일치하지 않습니다.");
    FState State;
    TSet<int32> PlannedUnits;
    for (const FCombatCheckpointRoundPlan& Plan : Checkpoint.RoundPlans)
    {
        const FCombatCheckpointUnit* Saved = Checkpoint.Units.FindByPredicate([&Plan](const FCombatCheckpointUnit& Unit) { return Unit.RoundUnitId == Plan.UnitId; });
        if (!Saved || PlannedUnits.Contains(Plan.UnitId) || Plan.Command.UnitId != Plan.UnitId) return false;
        if (Plan.Command.TargetUnitId != INDEX_NONE && !Checkpoint.Units.ContainsByPredicate([&Plan](const FCombatCheckpointUnit& Unit) { return Unit.RoundUnitId == Plan.Command.TargetUnitId; })) return false;
        PlannedUnits.Add(Plan.UnitId);
        FUnit& Unit = State.Units.AddDefaulted_GetRef();
        Unit.UnitId = Saved->RoundUnitId;
        Unit.bAlive = !Saved->bDead;
        Unit.bEnemy = Saved->Team == ETeam::Enemy;
        Unit.MP = Saved->MP;
        Unit.Ammo = Saved->Ammo;
        Unit.Location = Saved->Transform.GetLocation();
        Unit.Command = Plan.Command;
        Unit.Command.SkillId = UCombatCheckpointLibrary::ResolveSavedSkillId(Unit.Command.SkillId);
        if (!Unit.bAlive && !Unit.Command.SkillId.IsNone()) return false;
        TSet<FSoftObjectPath> Replaced;
        if (const auto* Equipment = ActiveEquipment ? ActiveEquipment->Find(Unit.UnitId) : nullptr)
        {
            FCombatRoundUnitView Entry;
            Entry.UnitId = Unit.UnitId;
            FText SkillError;
            const FGameplayTagContainer Effects = ActiveTownEffects ? ActiveTownEffects->FindRef(Unit.UnitId) : FGameplayTagContainer();
            if (!RunWeaponActives::Append(*Equipment, Entry, State.Skills, Replaced, SkillError, Effects)) return false;
            if (!Entry.SkillIds.Contains(Unit.Command.SkillId)) return false;
            Unit.SkillIds = MoveTemp(Entry.SkillIds);
        }
        for (const FSoftObjectPath& Path : Saved->Skills)
        {
            if (Replaced.Contains(Path)) continue;
            const USkillDefinitionDataAsset* Definition = Cast<USkillDefinitionDataAsset>(Path.TryLoad());
            FCombatRoundSkill Skill;
            // Skill helpers clear their error on success, so keep the plan message unless the skill reports its own reason.
            // 스킬 해석은 성공 시 오류를 비우므로 스킬이 자체 사유를 보고할 때만 계획 메시지를 대체합니다.
            FText SkillError;
            if (!Definition) return false;
            if (!(WeaponSkillRules ? RunWeaponSkillRules::ResolveSkill(Path, *WeaponSkillRules, Skill, SkillError) : Definition->ResolveRoundSkill(Skill, SkillError)))
            {
                if (!SkillError.IsEmpty()) OutError = SkillError;
                return false;
            }
            // Cover only the new cost in this validation copy. The original command must still pass all other checks.
            // 검증용 사본에만 새 비용을 반영하고 원래 명령의 대상과 소유권 등 나머지 조건은 그대로 검사합니다.
            if (Skill.SkillId == Unit.Command.SkillId && UCombatCheckpointLibrary::IsLegacyMonsterSpell(Checkpoint, *Saved, Plan, Skill.MPCost)) Unit.MP = Skill.MPCost;
            Unit.SkillIds.Add(Skill.SkillId);
            if (!FindSkill(State, Skill.SkillId)) State.Skills.Add(MoveTemp(Skill));
        }
        for (const FRunConsumableStack& Stack : Saved->Consumables)
        {
            FCombatRoundSkill Skill;
            FText StackError;
            if (!RunRecoveryRules::ResolveStack(Stack, Skill, StackError))
            {
                if (!StackError.IsEmpty()) OutError = StackError;
                return false;
            }
            if (Unit.SkillIds.Contains(Skill.SkillId)) return false;
            if (Unit.Command.SkillId == Skill.SkillId && (Saved->PartyControlMode != EPartyControlMode::Human || Saved->Team != ETeam::Player || Unit.Command.TargetUnitId != Unit.UnitId || Saved->HP <= 0.f || Saved->HP >= Saved->MaxHP || Stack.Quantity <= 0)) return false;
            Unit.SkillIds.Add(Skill.SkillId);
            if (!FindSkill(State, Skill.SkillId)) State.Skills.Add(MoveTemp(Skill));
        }
    }
    if (PlannedUnits.Num() != Checkpoint.Units.Num()) return false;
    // Checkpoint structure is validated without inventing saved GAS state; live tag conditions are checked on restore and release.
    // 저장되지 않은 GAS 상태를 가정하지 않고 체크포인트 구조를 검사하며 실제 태그 조건은 복원과 발동 시 검사합니다.
    for (const FUnit& Unit : State.Units)
    {
        if (!Unit.bAlive) continue;
        if (!ValidateCommand(State, Unit.Command, OutError)) return false;
    }
    return true;
}
