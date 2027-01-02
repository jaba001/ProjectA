#include "Combat/Checkpoint/CombatCheckpointLibrary.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunTownEffects.h"
#include "Combat/Round/CombatPlanValidator.h"
#include "Unit/UnitDataRules.h"
#include "Combat/Library/CombatTargetingLibrary.h"
#include "DataAsset/OpponentSnapshotCatalogDataAsset.h"
#include "Game/Run/RunContentMigration.h"
#include "Game/Snapshot/PartySnapshotLibrary.h"
#include "Game/Snapshot/SnapshotLoadout.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/AssetManager.h"
#include "Game/Run/RunIdentityLibrary.h"
#include "Unit/EnemyUnit.h"
#include "Unit/PlayerUnit.h"
#include "Unit/CharacterAppearanceComponent.h"
#include "DataAsset/CharacterAppearanceCatalog.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayEffect.h"

namespace
{
    bool IsAssetPath(const FSoftObjectPath& Path)
    {
        const FString Value = Path.ToString();
        return Path.IsValid() && Path.GetSubPathUtf8String().IsEmpty() && Value.Len() <= 512 && (Value.StartsWith(TEXT("/Game/")) || Value.StartsWith(TEXT("/Script/ProjectA.")));
    }

    bool IsReadableName(const FText& Text)
    {
        const FString Name = Text.ToString();
        if (Name.Len() > 128 || Name.TrimStartAndEnd().IsEmpty())
        {
            return false;
        }
        for (TCHAR Character : Name)
        {
            if (Character < 32 || Character == 127)
            {
                return false;
            }
        }
        return true;
    }
}

FName UCombatCheckpointLibrary::ResolveSavedSkillId(FName SkillId)
{
    if (SkillId.IsNone() || !UAssetManager::IsInitialized()) return SkillId;
    const FPrimaryAssetId Redirected = UAssetManager::Get().GetRedirectedPrimaryAssetId(FPrimaryAssetId(SkillId.ToString()));
    return Redirected.IsValid() ? FName(*Redirected.ToString()) : SkillId;
}

bool UCombatCheckpointLibrary::Validate(const FCombatCheckpointData& Checkpoint, const TArray<FRunPartyMember>& Party, FText& OutError,
    const FRunWeaponSkillRulesState* WeaponSkillRules, TMap<int32, TArray<FRunEquipmentVisual>>* OutOpponentEquipment, FGuid Duelist)
{
    if (OutOpponentEquipment) OutOpponentEquipment->Reset();
    OutError = NSLOCTEXT("CombatCheckpoint", "Invalid", "전투 체크포인트가 손상되었거나 현재 콘텐츠와 호환되지 않습니다.");
    const bool bRound = Checkpoint.SchemaVersion == CurrentSchemaVersion;
    if (Checkpoint.bWorldPveEnemies
        && (!bRound || Checkpoint.bHasOpponentSnapshot)) return false;
    const int32 UnitLimit = Checkpoint.bWorldPveEnemies ? CombatRoundRules::MaxPveUnits : CombatRoundRules::MaxCombatUnits;
    const int32 EnemyLimit = Checkpoint.bWorldPveEnemies ? CombatRoundRules::MaxPveEnemies : 4;
    const bool bLegacyOffline = Checkpoint.Identity.Origin == ERunIdentityOrigin::LegacyOffline;
    TMap<int32, TArray<FRunEquipmentVisual>> ActiveEquipment;
    TMap<int32, FGameplayTagContainer> ActiveTownEffects;
    TMap<int32, TArray<FRunEquipmentVisual>> OpponentEquipment;
    if (Checkpoint.SchemaVersion < 1
        || Checkpoint.SchemaVersion > CurrentSchemaVersion
        || Checkpoint.ContentVersion != CurrentContentVersion
        || !Checkpoint.AttemptId.IsValid()
        || Checkpoint.Revision < 1
        || Checkpoint.Revision == MAX_int64
        || (bLegacyOffline && !bRound)
        || Checkpoint.NodeId.IsNone()
        || Checkpoint.EncounterId.IsNone()
        || Checkpoint.CompletedTurnSerial < 0
        || Checkpoint.CompletedTurnSerial == MAX_int32
        || Checkpoint.Units.Num() < 2
        || Checkpoint.Units.Num() > UnitLimit
        || (!bRound && !Checkpoint.Units.IsValidIndex(Checkpoint.NextTurnIndex)))
    {
        return false;
    }
    if (bRound
        ? (Checkpoint.RoundNumber < 1
            || Checkpoint.RoundNumber == MAX_int32
            || Checkpoint.PlanRevision < 1
            || Checkpoint.PlanRevision == MAX_int32
            || Checkpoint.RoundPlans.Num() != Checkpoint.Units.Num())
        : (Checkpoint.RoundNumber != 0 || Checkpoint.PlanRevision != 0 || !Checkpoint.RoundPlans.IsEmpty())) return false;
    if (!URunIdentityLibrary::ValidateIdentity(Checkpoint.Identity, Party, OutError))
    {
        return false;
    }
    // Rebuild only saved weapon actions from the owner's loadout, never from an untrusted action ID alone.
    // 저장된 무기 액티브는 식별자만 믿지 않고 소유자의 장착 정보로 다시 구성합니다.
    const FGameplayTag Active = FGameplayTag::RequestGameplayTag(TEXT("Skill.Active"));
    for (const FCombatCheckpointRoundPlan& Plan : Checkpoint.RoundPlans)
    {
        if (FGameplayTag::RequestGameplayTag(Plan.Command.SkillId, false).MatchesTag(Active)) ActiveEquipment.Add(Plan.UnitId);
    }
    OutError = NSLOCTEXT("CombatCheckpoint", "Units", "전투 체크포인트의 유닛·소유권·스탯·장착·점유 정보가 올바르지 않습니다.");
    TSet<FGuid> UnitIds;
    TSet<int32> RoundUnitIds;
    TSet<int32> PartySlots;
    TSet<FIntPoint> OccupiedCoords;
    int32 LivingPlayers = 0;
    int32 LivingEnemies = 0;
    int32 EnemyCount = 0;
    for (const FCombatCheckpointUnit& Unit : Checkpoint.Units)
    {
        if (!Unit.UnitId.IsValid() || UnitIds.Contains(Unit.UnitId) || (Unit.Team != ETeam::Player && Unit.Team != ETeam::Enemy) || !IsAssetPath(Unit.UnitClass) || !IsReadableName(Unit.CharacterName))
        {
            return false;
        }
        if ((Unit.PartyControlMode != EPartyControlMode::Human && Unit.PartyControlMode != EPartyControlMode::ServerAI)
            || ((Checkpoint.SchemaVersion == 1 || Unit.Team == ETeam::Enemy) && Unit.PartyControlMode != EPartyControlMode::Human))
        {
            return false;
        }
        UnitIds.Add(Unit.UnitId);
        if (bRound && (Unit.RoundUnitId < 1
            || Unit.RoundUnitId > UnitLimit
            || RoundUnitIds.Contains(Unit.RoundUnitId))) return false;
        RoundUnitIds.Add(Unit.RoundUnitId);
        UClass* UnitClass = Cast<UClass>(Unit.UnitClass.TryLoad());
        UClass* ExpectedBase = Unit.Team == ETeam::Player ? APlayerUnit::StaticClass() : AEnemyUnit::StaticClass();
        if (!UnitClass || !UnitClass->IsChildOf(ExpectedBase) || UnitClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
        {
            return false;
        }
        const AUnitBase* Defaults = UnitClass->GetDefaultObject<AUnitBase>();
        const UCharacterAppearanceCatalog* AppearanceCatalog = Defaults->CharacterAppearance ? Defaults->CharacterAppearance->AppearanceCatalog.Get() : nullptr;
        if (AppearanceCatalog)
        {
            FText AppearanceError;
            if (!AppearanceCatalog->ValidateSelection(Unit.Appearance, AppearanceError))
            {
                OutError = AppearanceError;
                return false;
            }
        }
        else if (!Unit.Appearance.IsEmpty()) return false;
        if (!UnitDataRules::IsValidHealth(Unit.MaxHP, Unit.HP) || Unit.bDead != (Unit.HP == 0.0f))
        {
            return false;
        }
        if (!UnitDataRules::IsValidSpeed(Unit.Speed)
            || !UnitDataRules::IsValidAttribute(Unit.Strength)
            || !UnitDataRules::IsValidAttribute(Unit.Intelligence)
            || !UnitDataRules::IsValidAttribute(Unit.NaturalArmor)
            || (Unit.Team == ETeam::Player && Unit.NaturalArmor != 0.f))
        {
            return false;
        }
        if (!UnitDataRules::IsValidMP(Unit.MaxMP, Unit.MP)
            || Unit.HealingItemCount < 0
            || Unit.HealingItemCount > 1000
            || !UnitDataRules::IsValidAttribute(Unit.HealingItemAmount))
        {
            return false;
        }
        if (!Unit.SkillPriority.IsValid()) return false;
        if (Unit.Ammo < 0 || Unit.Ammo > (bRound ? CombatRoundRules::MaximumAmmo : 0)) return false;
        const bool bWorldEnemy = Checkpoint.bWorldPveEnemies && Unit.Team == ETeam::Enemy;
        const bool bNeedsTile = !Unit.bDead && !bWorldEnemy;
        if (Unit.Transform.ContainsNaN()
            || !Unit.Transform.GetRotation().IsNormalized()
            || Unit.Transform.GetLocation().GetAbsMax() > 10000000.0
            || Unit.Transform.GetScale3D().GetMin() <= 0.0
            || Unit.Transform.GetScale3D().GetAbsMax() > 100.0
            || Unit.bHasTile != bNeedsTile
            || (bWorldEnemy && Unit.GridCoord != FIntPoint::ZeroValue))
        {
            return false;
        }
        if (Unit.bHasTile)
        {
            if (!CombatRoundRules::IsOwnTerritory(Unit.Team == ETeam::Enemy, Unit.GridCoord) || OccupiedCoords.Contains(Unit.GridCoord))
            {
                return false;
            }
            OccupiedCoords.Add(Unit.GridCoord);
        }
        if (Unit.Team == ETeam::Player)
        {
            const FRunPartyMember* Member = Party.FindByPredicate([&Unit](const FRunPartyMember& Candidate) { return Candidate.SlotIndex == Unit.PartySlot && Candidate.bCreated; });
            if (!Member
                || (Duelist.IsValid() && Unit.CharacterId != Duelist)
                || PartySlots.Contains(Unit.PartySlot)
                || Member->CharacterId != Unit.CharacterId
                || !RunTownEffects::ValidateTags(Unit.TownEffects)
                || RunTownEffects::Teaching(Member->TownGrowth.Effects) != RunTownEffects::Teaching(Unit.TownEffects)
                || RunTownEffects::Soul(Member->TownGrowth.Effects) != RunTownEffects::Soul(Unit.TownEffects)
                || RunTownEffects::Lesson(Member->TownGrowth.Effects) != RunTownEffects::Lesson(Unit.TownEffects)
                || Member->SkillPriority != Unit.SkillPriority
                || Member->OwnerAccountId != Unit.OwnerAccountId
                || (!bLegacyOffline && !Unit.CharacterId.IsValid())
                || (bLegacyOffline && Unit.PartyControlMode != EPartyControlMode::Human))
            {
                return false;
            }
            PartySlots.Add(Unit.PartySlot);
            const RunTownEffects::FRule* Teaching = RunTownEffects::Teaching(Member->TownGrowth.Effects);
            if (Teaching && !Teaching->TeachingAsset.IsNull())
            {
                const USkillDefinitionDataAsset* Asset = Cast<USkillDefinitionDataAsset>(Teaching->TeachingAsset.TryLoad());
                if (!Asset) return false;
                const FName Id(*Asset->GetPrimaryAssetId().ToString());
                for (const FCombatCheckpointRoundPlan& Plan : Checkpoint.RoundPlans)
                {
                    if (Plan.UnitId == Unit.RoundUnitId && Plan.Command.SkillId == Id) ActiveEquipment.FindOrAdd(Unit.RoundUnitId);
                }
            }
            if (TArray<FRunEquipmentVisual>* Equipment = ActiveEquipment.Find(Unit.RoundUnitId))
            {
                FText EquipmentError;
                if (!RunEquipmentRules::BuildVisuals(*Member, *Equipment, EquipmentError, false)) return false;
                ActiveTownEffects.Add(Unit.RoundUnitId, Member->TownGrowth.Effects);
            }
            if (!FCharacterAppearanceSelection::StaticStruct()->CompareScriptStruct(&Member->Appearance, &Unit.Appearance, 0)) return false;
            LivingPlayers += !Unit.bDead ? 1 : 0;
        }
        else
        {
            if (Unit.PartySlot != INDEX_NONE
                || Unit.CharacterId.IsValid()
                || !Unit.OwnerAccountId.IsEmpty()
                || ++EnemyCount > EnemyLimit)
            {
                return false;
            }
            LivingEnemies += !Unit.bDead ? 1 : 0;
        }
        if (!UnitDataRules::IsValidSkillCount(Unit.Skills.Num(), !bRound) || (!bRound && !IsAssetPath(Unit.DefaultAttackAbility)))
        {
            return false;
        }
        UClass* DefaultAbility = bRound ? nullptr : Cast<UClass>(Unit.DefaultAttackAbility.TryLoad());
        TSet<FSoftObjectPath> SkillPaths;
        TSet<FPrimaryAssetId> SkillIds;
        TSet<UClass*> AbilityClasses;
        // Stack helpers clear their error on success, so keep the unit message unless a stack reports its own reason.
        // 스택 검사는 성공 시 오류를 비우므로 스택이 자체 사유를 보고할 때만 유닛 메시지를 대체합니다.
        FText StackError;
        if (!RunRecoveryRules::ValidateStacks(Unit.Consumables, StackError))
        {
            if (!StackError.IsEmpty()) OutError = StackError;
            return false;
        }
        if ((!bRound || Unit.Team == ETeam::Enemy) && !Unit.Consumables.IsEmpty()) return false;
        for (const FSoftObjectPath& Path : Unit.Skills)
        {
            if (!IsAssetPath(Path) || RunContentMigration::IsRemovedSkill(Path) || SkillPaths.Contains(Path))
            {
                return false;
            }
            USkillDefinitionDataAsset* Skill = Cast<USkillDefinitionDataAsset>(Path.TryLoad());
            if (bRound)
            {
                FCombatRoundSkill RoundSkill;
                FText SkillError;
                if (!Skill
                    || !(WeaponSkillRules ? RunWeaponSkillRules::ResolveSkill(Path, *WeaponSkillRules, RoundSkill, SkillError) : Skill->ResolveRoundSkill(RoundSkill, SkillError))
                    || SkillIds.Contains(Skill->GetPrimaryAssetId())) return false;
                if (RunRecoveryRules::IsConsumable(RoundSkill)) return false;
                SkillPaths.Add(Path);
                SkillIds.Add(Skill->GetPrimaryAssetId());
                continue;
            }
            if (!UCombatTargetingLibrary::IsSupportedSkillArea(Skill)
                || !Skill->GetPrimaryAssetId().IsValid()
                || !Skill->AbilityClass
                || Skill->AbilityClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists)
                || !UnitDataRules::IsValidMPCost(Skill->MPCost)
                || SkillIds.Contains(Skill->GetPrimaryAssetId())
                || AbilityClasses.Contains(Skill->AbilityClass))
            {
                return false;
            }
            const UGameplayAbility* Ability = Skill->AbilityClass->GetDefaultObject<UGameplayAbility>();
            const UGameplayEffect* Cost = Ability->GetCostGameplayEffect();
            if (Ability->GetCooldownGameplayEffect() || (Cost && Cost->DurationPolicy != EGameplayEffectDurationType::Instant))
            {
                return false;
            }
            SkillPaths.Add(Path);
            SkillIds.Add(Skill->GetPrimaryAssetId());
            AbilityClasses.Add(Skill->AbilityClass);
        }
        for (const FRunConsumableStack& Stack : Unit.Consumables)
        {
            const USkillDefinitionDataAsset* Definition = Cast<USkillDefinitionDataAsset>(Stack.Skill.TryLoad());
            if (!Definition || SkillIds.Contains(Definition->GetPrimaryAssetId())) return false;
        }
        if (!bRound && (!DefaultAbility || !DefaultAbility->IsChildOf(UGameplayAbility::StaticClass()) || !AbilityClasses.Contains(DefaultAbility)))
        {
            return false;
        }
    }
    for (const FRunPartyMember& Member : Party)
    {
        if (Member.bCreated && Member.CurrentHP != 0.0f
            && (!Duelist.IsValid() || Member.CharacterId == Duelist) && !PartySlots.Contains(Member.SlotIndex))
        {
            return false;
        }
    }
    if (LivingPlayers == 0 || LivingEnemies == 0 || (!bRound && Checkpoint.Units[Checkpoint.NextTurnIndex].bDead))
    {
        return false;
    }
    if (Checkpoint.bHasOpponentSnapshot)
    {
        if (!IsAssetPath(Checkpoint.OpponentCatalog))
        {
            return false;
        }
        const UOpponentSnapshotCatalogDataAsset* Catalog = Cast<UOpponentSnapshotCatalogDataAsset>(Checkpoint.OpponentCatalog.TryLoad());
        // Validation and the per-unit build comparison below read the item catalog once between them.
        // 검증과 아래 유닛별 빌드 비교가 아이템 카탈로그를 합쳐서 한 번만 읽습니다.
        FSnapshotItemCatalog ItemCatalog(Party);
        if (!Catalog || Checkpoint.OpponentSnapshot.Members.Num() != EnemyCount || !Catalog->ValidateForEncounter(Checkpoint.OpponentSnapshot, 4, OutError, &ItemCatalog))
        {
            return false;
        }
        OutError = NSLOCTEXT("CombatCheckpoint", "OpponentBuild", "저장된 상대 유닛의 빌드가 고정된 Snapshot과 일치하지 않습니다.");
        int32 MemberIndex = 0;
        for (const FCombatCheckpointUnit& Unit : Checkpoint.Units)
        {
            if (Unit.Team != ETeam::Enemy)
            {
                continue;
            }
            // Current HP, MP and formation can change in combat; the original build stays fixed.
            // 현재 HP, MP와 위치는 전투 중 바뀔 수 있지만 원래 빌드는 고정됩니다.
            const FPartySnapshotMember& Member = Checkpoint.OpponentSnapshot.Members[MemberIndex++];
            if (Member.SkillPriority != Unit.SkillPriority) return false;
            if (!RunTownEffects::ValidateTags(Unit.TownEffects)
                || RunTownEffects::Teaching(Member.TownEffects) != RunTownEffects::Teaching(Unit.TownEffects)
                || RunTownEffects::Soul(Member.TownEffects) != RunTownEffects::Soul(Unit.TownEffects)
                || RunTownEffects::Lesson(Member.TownEffects) != RunTownEffects::Lesson(Unit.TownEffects)) return false;
            if (!FCharacterAppearanceSelection::StaticStruct()->CompareScriptStruct(&Member.Appearance, &Unit.Appearance, 0)) return false;
            // Compare against the build after equipment, exactly as the encounter spawned it.
            // 전투 생성과 똑같이 장비를 적용한 뒤의 빌드와 비교합니다.
            FSnapshotResolvedBuild Build;
            FText BuildError;
            if (!Catalog->ResolveBuild(Member, Build, BuildError, &ItemCatalog, false)
                || !Catalog->MatchesSavedUnitClass(Member, Unit.UnitClass)
                || Unit.MaxHP != Build.Stats.MaxHP
                || Unit.Speed != Build.Stats.Speed
                || Unit.MaxMP != (Member.bPartyMirror ? Build.Stats.MaxMP : UPartySnapshotLibrary::ResolveMaxMP(Build.Stats))
                || Unit.Skills.Num() != Build.Skills.Num())
            {
                return false;
            }
            // The action validator expects only planned weapon skills. Restore every equipped opponent separately.
            // 행동 검증에는 무기 스킬을 예약한 유닛만 전달하고 복구용 장비는 장착한 상대 전원에 대해 보관합니다.
            if (OutOpponentEquipment && bRound
                && Build.bHasLoadout) OpponentEquipment.Add(Unit.RoundUnitId, Build.Visuals);
            if (TArray<FRunEquipmentVisual>* Equipment = ActiveEquipment.Find(Unit.RoundUnitId))
            {
                *Equipment = MoveTemp(Build.Visuals);
                ActiveTownEffects.Add(Unit.RoundUnitId, Member.TownEffects);
            }
            for (int32 SkillIndex = 0; SkillIndex < Build.Skills.Num(); ++SkillIndex)
            {
                const USkillDefinitionDataAsset* Skill = Build.Skills[SkillIndex];
                if (Unit.Skills[SkillIndex].TryLoad() != Skill || (SkillIndex == 0 && Unit.DefaultAttackAbility != FSoftObjectPath(Skill->AbilityClass.Get())))
                {
                    return false;
                }
            }
        }
    }
    else
    {
        const FPartySnapshot EmptySnapshot;
        if (!Checkpoint.OpponentCatalog.IsNull() || !FPartySnapshot::StaticStruct()->CompareScriptStruct(&Checkpoint.OpponentSnapshot, &EmptySnapshot, 0))
        {
            return false;
        }
    }
    if (bRound && !CombatPlanValidation::ValidateCheckpointPlans(Checkpoint, OutError, WeaponSkillRules, &ActiveEquipment, &ActiveTownEffects)) return false;
    if (OutOpponentEquipment) *OutOpponentEquipment = MoveTemp(OpponentEquipment);
    OutError = FText::GetEmpty();
    return true;
}
