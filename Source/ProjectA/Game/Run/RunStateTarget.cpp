#include "Game/Run/RunStateSubsystem.h"
#include "Types/ProjectARandom.h"
#include "Game/Run/RunProgressRules.h"
#include "Game/Run/RunSaveGame.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/TargetRunDefinitionDataAsset.h"
#include "DataAsset/RunWeaponSkillRulesDataAsset.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunEncounterPool.h"
#include "Game/Run/RunLevelDesign.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunPvpMatch.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Game/Run/RunTownLayout.h"
#include "Unit/UnitDataRules.h"

bool URunStateSubsystem::GetCurrentCombatArenaId(FName& OutArenaId, FText& OutError) const
{
    OutError = NSLOCTEXT("RunPveDifficulty", "InactiveArena", "전투 준비 또는 진행 중에만 현재 전투 무대를 해석할 수 있습니다.");
    if (Phase != ERunPhase::Preparing && Phase != ERunPhase::Combat) return false;
    // Town Runs use no arena environment; the visited town's combat level is local presentation (UTownLevelSubsystem).
    // 마을 Run은 전투장 환경을 쓰지 않으며 방문 마을의 전투 레벨은 로컬 연출(UTownLevelSubsystem)입니다.
    if (IsTargetRun() && !TargetRun.IsTownRun()) return RunPveDifficulty::ResolveArena(TargetRun, CompletedNodes.Num(), OutArenaId, OutError);
    OutArenaId = NAME_None;
    OutError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::ConfigureTargetRun(URunSaveGame* Save, FText& OutError) const
{
    const UTargetRunDefinitionDataAsset* Definition = PartyDefinition && PartyDefinition->TargetRunDefinition ? PartyDefinition->TargetRunDefinition.Get() : GetDefault<UTargetRunDefinitionDataAsset>();
    if (!Save || !Definition->BuildState(Save->TargetRun, OutError)) return false;
    // Freeze CSV difficulty only for the native route; explicit designer assets retain their own groups.
    // 명시적인 제작자 에셋의 편성을 유지하며 기본 경로에만 CSV 난이도를 고정합니다.
    if (!PartyDefinition || !PartyDefinition->TargetRunDefinition)
    {
        int32 PartySize = 0;
        for (const FRunPartyMember& Member : Save->Party) PartySize += Member.bCreated ? 1 : 0;
        if (!RunLevelDesign::Load(Save->TargetRun, PartySize, OutError)) return false;
        if (!RunPveDifficulty::Load(Save->TargetRun.PveDifficulty, OutError)) return false;
        // New native Runs match an opponent right before each Snapshot battle instead of fighting the group's frozen one.
        // 새 기본 Run은 묶음에 고정한 상대와 싸우는 대신 Snapshot 전투 직전에 상대를 배정합니다.
        // A rated single-player Run is matched with the local profile's rating; any other Run keeps the initial rating.
        // 평점을 매기는 싱글플레이 Run은 로컬 프로필의 평점으로 매칭하며 그 밖의 Run은 시작 평점을 유지합니다.
        const FPartySnapshotMatchRules& MatchRules = GetDefault<UProjectASnapshotMatchSettings>()->Rules;
        int32 Rating = GetDefault<UProjectAPlayerRatingSettings>()->Rules.InitialRating;
        if (!RatingSlot.IsEmpty() && Save->Identity.OriginalParticipants.Num() == 1)
        {
            FPlayerRatingProfile Profile;
            if (!PlayerRatingProfile::Load(RatingSlot, GetDefault<UProjectAPlayerRatingSettings>()->Rules, Profile, OutError)) return false;
            Rating = Profile.Rating;
        }
        if (!RunPvpMatch::LoadFromRules(MatchRules, Rating, Save->TargetRun, OutError)) return false;
    }
    // Freeze the new acquisition policy only for new ordinary Runs, preserving existing saved routes.
    // 기존 저장 경로를 보존하며 새 일반 Run에만 새 획득 정책을 고정합니다.
    Save->WeaponSkillAcquisitionVersion = 1;
    const URunWeaponSkillRulesDataAsset* WeaponRules = URunWeaponSkillRulesDataAsset::ResolveForParty(PartyDefinition);
    if (!WeaponRules->BuildState(Save->WeaponSkillRules, OutError)) return false;
    if (!RunItemRarityProbabilities::Load(Save->ItemShopState.RarityProbabilities, OutError)) return false;
    if (!RunEncounterPool::Load(Save->TargetRun, OutError)) return false;
    // New native Runs visit one town per combat boundary.
    // 새 기본 Run은 전투 경계마다 마을 한 곳을 방문합니다.
    if (!RunTownLayout::Load(Save->TargetRun, OutError)) return false;
    if (Save->TargetRun.LevelDesign.SchemaVersion == 1 && !RunLevelDesign::LoadQuestWeights(Save->TargetRun, OutError)) return false;
    Save->ItemShopState.SelectionVersion = 1;
    Save->SkillShopState = FRunSkillShopState();
    Save->TargetRun.EncounterPool.RemoveAll([](const FRunEncounterOffer& Offer) { return Offer.GetResolvedTag().MatchesTag(FRunEncounterOffer::GetSkillShopTag()); });
    Save->Nodes.Reset();
    ExtendTargetRoute(*Save);
    Save->EncounterProgress = FRunEncounterProgress();
    Save->EncounterProgress.SchemaVersion = Save->TargetRun.IsTownRun() ? FRunEncounterProgress::TownSchemaVersion : 2;
    Save->EncounterProgress.AfterCompletedNodeCount = 0;
    if (!UTargetRunDefinitionDataAsset::BuildOffers(Save->TargetRun, 0, 0, Save->EncounterProgress.Offers)) return false;
    if (Save->TargetRun.IsTownRun() && !RunTownLayout::ApplyVisit(Save->TargetRun, 0, Save->EncounterProgress)) return false;
    Save->GoldRewardState = FRunGoldRewardState();
    Save->Phase = ERunPhase::EncounterChoice;
    const UPartyDefinitionDataAsset* Catalog = GetPartyCatalog();
    FRandomStream ItemRandom(ProjectARandom::NewSeed());
    for (FRunPartyMember& Member : Save->Party)
    {
        if (!Member.bCreated) continue;
        FProfessionDefinition Profession;
        if (!Catalog->ResolveProfession(Member.ClassId, Profession, OutError)) return false;
        Member.CurrentHP = Profession.MaxHP;
        Member.InnateSkills = Member.Skills;
        for (FRunItemDefinition& Item : Member.Items)
        {
            if (RunEquipmentRules::IsStartingOutfit(Item)) continue;
            FRunItemDefinition Generated;
            if (!RunWeaponSkillRules::Generate(Item, Save->WeaponSkillRules, ItemRandom, Generated, OutError)) return false;
            Item = MoveTemp(Generated);
        }
        if (!RunEquipmentRules::BuildEquippedSkills(Member, Member.Skills, OutError)) return false;
    }
    return ConfigureRecoveryRun(Save, OutError);
}

void URunStateSubsystem::ExtendTargetRoute(URunSaveGame& Save)
{
    const FRunTargetState& Target = Save.TargetRun;
    const TArray<FRunNodeDefinition>& Route = RunProgressRules::GetTargetRoute(Target.GetExtraTiers()).Nodes;
    for (int32 Index = Save.Nodes.Num(); Index < Route.Num(); ++Index)
    {
        FRunNodeDefinition& Node = Save.Nodes.Add_GetRef(Route[Index]);
        const int32 GroupIndex = Target.GetGroupIndex(Index);
        if (Target.LevelDesign.SchemaVersion != 1 || !Target.LevelDesign.Rules.IsValidIndex(GroupIndex)) continue;
        // An extra tier repeats the last tier, so it carries that tier's name with its own extra number.
        // 추가 구간은 마지막 구간을 반복하므로 그 구간의 이름에 추가 구간 번호를 붙입니다.
        const FText& TierName = Target.LevelDesign.Rules[GroupIndex].Name;
        const FText Kind = Index % 2 == 0 ? NSLOCTEXT("RunStateTargetText", "M_EC2E9CCD", "PvE") : NSLOCTEXT("RunStateTargetText", "M_E8E82B63", "로컬 Snapshot");
        const int32 ExtraTier = Index / 2 + 1 - FRunTargetState::PvpWinGoal;
        if (ExtraTier > 0) Node.DisplayName = FText::Format(NSLOCTEXT("RunLevelDesign", "ExtraNodeName", "{0} · 추가 {1} · {2}"), TierName, FText::AsNumber(ExtraTier), Kind);
        else Node.DisplayName = FText::Format(NSLOCTEXT("RunLevelDesign", "NodeName", "{0} · {1}/10 · {2}"), TierName, FText::AsNumber(Index / 2 + 1), Kind);
    }
}

bool URunStateSubsystem::ResolveProfessionAt(const UPartyDefinitionDataAsset& Catalog, const FRunTargetState& Target, int32 CompletedCombats, const FRunPartyMember& Member, FProfessionDefinition& OutProfession, FText& OutError)
{
    if (!Catalog.ResolveProfession(Member.ClassId, OutProfession, OutError)) return false;
    if (Target.SchemaVersion == 1) UTargetRunDefinitionDataAsset::ApplyGrowth(Target, CompletedCombats, OutProfession);
    // Growth may raise Intelligence, so the MP pool always follows the final value.
    // 성장으로 지능이 오를 수 있으므로 MP 최대치는 항상 최종 지능을 따릅니다.
    OutProfession.MaxMP = RunRecoveryRules::GetMaxMPValue(OutProfession.Intelligence);
    // Equipped item bonuses apply after growth; percent HP scales the flat total and stats never drop below zero.
    // 장착 아이템 보너스는 성장 뒤에 적용하며 HP 백분율은 고정 합계에 곱하고 능력치는 0 아래로 내려가지 않습니다.
    if (Member.Equipment.bHasLoadout)
    {
        FRunItemStatBonus Total;
        for (const FRunEquipmentSlot& Slot : Member.Equipment.Slots)
        {
            if (!Member.Items.IsValidIndex(Slot.ItemIndex)) continue;
            const FRunItemStatBonus& Bonus = Member.Items[Slot.ItemIndex].Stats;
            Total.MaxHP += Bonus.MaxHP;
            Total.MaxHPPercent += Bonus.MaxHPPercent;
            Total.Strength += Bonus.Strength;
            Total.Agility += Bonus.Agility;
            Total.Intelligence += Bonus.Intelligence;
            Total.MaxMP += Bonus.MaxMP;
        }
        if (!Total.IsZero())
        {
            OutProfession.MaxHP = FMath::Max(1.f, FMath::RoundToFloat((OutProfession.MaxHP + Total.MaxHP) * FMath::Max(0.1f, 1.f + Total.MaxHPPercent / 100.f)));
            OutProfession.Strength = FMath::Max(0.f, OutProfession.Strength + Total.Strength);
            OutProfession.Speed = FMath::Max(1.f, OutProfession.Speed + Total.Agility);
            OutProfession.Intelligence = FMath::Max(0.f, OutProfession.Intelligence + Total.Intelligence);
            OutProfession.MaxMP = FMath::Clamp(RunRecoveryRules::GetMaxMPValue(OutProfession.Intelligence) + Total.MaxMP, 0, UnitDataRules::MaxMPValue);
        }
    }
    if (!UnitDataRules::IsValidMaxHP(OutProfession.MaxHP) || !UnitDataRules::IsValidSpeed(OutProfession.Speed))
    {
        OutError = NSLOCTEXT("TargetRun", "GrowthLimits", "성장 적용 후 캐릭터 능력치가 허용 범위를 벗어났습니다.");
        return false;
    }
    OutError = FText::GetEmpty();
    return true;
}

bool URunStateSubsystem::ResolveMemberProfession(const FRunPartyMember& Member, FProfessionDefinition& OutProfession, FText& OutError) const
{
    return ResolveProfessionAt(*GetPartyCatalog(), TargetRun, CompletedNodes.Num(), Member, OutProfession, OutError);
}
