#include "Game/Run/RunSkillPriority.h"

#include "Combat/Round/CombatSkillVariants.h"
#include "Combat/Round/CombatStatusSettings.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunSkillBalance.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunTypes.h"
#include "Game/Run/RunWeaponActives.h"

bool FRunSkillPriority::IsValid() const
{
    if (Mode > ERunSkillMode::Cycle || Order.Contains(NAME_None)) return false;
    TSet<FName> Unique;
    Unique.Append(Order);
    return Unique.Num() == Order.Num();
}

TArray<FName> FRunSkillPriority::Arrange(const TArray<FName>& Active) const
{
    TArray<FName> Result;
    Result.Reserve(Active.Num());
    for (FName Id : Order) if (Active.Contains(Id)) Result.Add(Id);
    for (FName Id : Active) Result.AddUnique(Id);
    return Result;
}

bool FRunSkillPriority::Apply(const FRunSkillCommand& Command, const TArray<FName>& Active)
{
    if (Command.Mode > ERunSkillMode::Cycle
        || Active.IsEmpty()
        || Active.Contains(NAME_None)) return false;
    TArray<FName> Visible = Arrange(Active);
    if (Visible.Num() != Active.Num()) return false;
    if (!Command.Source.IsNone() || !Command.Destination.IsNone())
    {
        const int32 From = Visible.IndexOfByKey(Command.Source);
        const int32 To = Visible.IndexOfByKey(Command.Destination);
        if (Command.Mode == ERunSkillMode::Auto
            || From == INDEX_NONE
            || To == INDEX_NONE
            || From == To) return false;
        Visible.RemoveAt(From);
        Visible.Insert(Command.Source, To);
    }
    else if (Mode == Command.Mode) return false;

    // Fill only the slots that are visible in this loadout.
    // 현재 장비로 보이는 순위만 교체하고 숨은 순위는 그대로 둡니다.
    for (FName Id : Active) Order.AddUnique(Id);
    int32 Index = 0;
    for (FName& Id : Order) if (Active.Contains(Id)) Id = Visible[Index++];
    Mode = Command.Mode;
    return true;
}

bool RunSkillPriority::Collect(const FRunPartyMember& Member, const TArray<FRunEquipmentVisual>& Equipment, TArray<FCombatRoundSkill>& Actions, TMap<FName, FSoftObjectPath>& Assets, FText& Error)
{
    Actions.Reset();
    Assets.Reset();
    FCombatRoundUnitView Entry;
    Entry.UnitId = 0;
    TSet<FSoftObjectPath> Replaced;
    if (!RunWeaponActives::Append(Equipment, Entry, Actions, Replaced, Error, Member.TownGrowth.Effects)) return false;
    const RunTownEffects::FRule* Teaching = RunTownEffects::Teaching(Member.TownGrowth.Effects);
    if (Teaching && !Teaching->TeachingAsset.IsNull())
    {
        const USkillDefinitionDataAsset* Asset = Cast<USkillDefinitionDataAsset>(Teaching->TeachingAsset.TryLoad());
        if (!Asset) return false;
        Assets.Add(FName(*Asset->GetPrimaryAssetId().ToString()), Teaching->TeachingAsset);
    }
    if (!Replaced.IsEmpty()) Replaced.Add(GetDefault<UPartyDefinitionDataAsset>()->UnarmedStartingSkill.ToSoftObjectPath());
    const float DefaultCooldown = FMath::Clamp(GetDefault<UProjectAAutoBattleSettings>()->DefaultSkillCooldownSeconds, 0.1f, 60.f);
    for (const FSoftObjectPath& Path : Member.Skills)
    {
        if (Replaced.Contains(Path)) continue;
        const USkillDefinitionDataAsset* Asset = Cast<USkillDefinitionDataAsset>(Path.TryLoad());
        FCombatRoundSkill Action;
        if (!Asset || !Asset->ResolveRoundSkill(Action, Error)) return false;
        if (Entry.SkillIds.Contains(Action.SkillId)) continue;
        if (!RunSkillBalance::ApplyCurrentCooldown(Asset->GetPrimaryAssetId(), DefaultCooldown, Action, Error)) return false;
        CombatSkillVariants::Resolve(Action, Path, Equipment, Entry.UnitId);
        Assets.Add(Action.SkillId, Path);
        Entry.SkillIds.Add(Action.SkillId);
        Actions.Add(MoveTemp(Action));
    }
    return true;
}

bool RunSkillPriority::Apply(FRunPartyMember& Member, const FRunSkillCommand& Command, FText& Error)
{
    Error = FText::FromString(TEXT("장비 또는 스킬 목록이 변경되었습니다. 다시 확인해 주세요."));
    if (Command.CharacterId != Member.CharacterId
        || Command.ExpectedRevision != Member.Equipment.Revision
        || Member.Equipment.Revision == MAX_int32
        || !Member.bHasSkillLoadout
        || !Member.Equipment.bHasLoadout) return false;
    TArray<FRunEquipmentVisual> Equipment;
    TArray<FCombatRoundSkill> Actions;
    TMap<FName, FSoftObjectPath> Assets;
    if (!RunEquipmentRules::BuildVisuals(Member, Equipment, Error, false) || !Collect(Member, Equipment, Actions, Assets, Error)) return false;
    TArray<FName> Active;
    for (const FCombatRoundSkill& Action : Actions) Active.Add(Action.SkillId);
    Error = FText::FromString(TEXT("현재 스킬만 순서를 변경할 수 있습니다."));
    if (!Member.SkillPriority.Apply(Command, Active)) return false;
    ++Member.Equipment.Revision;
    Error = FText::GetEmpty();
    return true;
}
