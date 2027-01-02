#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Game/Run/RunTownContractsTypes.h"
#include "Game/Run/RunDragonTrial.h"
#include "Game/Run/RunNoonDuel.h"
#include "Game/Run/RunCompanions.h"
#include "Game/Run/RunRobotTypes.h"
#include "Game/Run/RunTownMiddleTypes.h"
#include "Game/Run/RunRitualTypes.h"
#include "RunTownEncounters.generated.h"

class URunSaveGame;
struct FRunEncounterOffer;
struct FRunPartyMember;
struct FRunTargetState;
struct FRunTownDefinition;

USTRUCT()
struct PROJECTA_API FRunTownEncounterCommand
{
    GENERATED_BODY()

    // Identifies one request; repeating it returns the saved result instead of paying again.
    // 요청 하나를 구분하며 같은 요청을 다시 보내면 비용을 또 내지 않고 저장된 결과를 돌려줍니다.
    UPROPERTY(SaveGame)
    FGuid RequestId;

    UPROPERTY(SaveGame)
    FName EncounterId;

    // The directly controlled character that uses the encounter.
    // 인카운터를 이용하는 직접 조작 캐릭터입니다.
    UPROPERTY(SaveGame)
    FGuid CharacterId;

    // Receives the effect; companions are allowed only when the encounter targets the party.
    // 효과를 받는 캐릭터이며 파티가 대상인 인카운터에서만 동료를 고를 수 있습니다.
    UPROPERTY(SaveGame)
    FGuid TargetId;

    // The second character of an encounter that ties two together.
    // 두 명을 잇는 인카운터의 두 번째 캐릭터입니다.
    UPROPERTY(SaveGame)
    FGuid PartnerId;

    // An answer names the exact proposal that was displayed, even if the same pair has proposed again.
    // 같은 두 사람이 다시 제안해도 화면에 표시됐던 제안에만 응답합니다.
    UPROPERTY(SaveGame)
    FGuid PairOfferId;

    UPROPERTY(SaveGame)
    bool bWithdrawPair = false;

    // The visit number separates a repeat visit from a return after the town's quest.
    // 방문 번호로 같은 마을의 재방문과 퀘스트 후 복귀를 구분합니다.
    UPROPERTY(SaveGame)
    int32 Visit = 0;

    // Chosen option; empty for a draw.
    // 고른 선택지이며 뽑기에서는 비웁니다.
    UPROPERTY(SaveGame)
    FName OptionId;

    UPROPERTY(SaveGame)
    int32 Wager = 0;

    // Uses the client saw this visit, so a second click cannot spend a second use.
    // 요청 시점에 본 이번 방문의 이용 횟수이며 연속 클릭이 한 번 더 쓰지 못하게 합니다.
    UPROPERTY(SaveGame)
    int32 ExpectedUses = 0;

    UPROPERTY(SaveGame)
    TArray<FGuid> Materials;

    UPROPERTY(SaveGame)
    int32 EquipmentRevision = INDEX_NONE;

    UPROPERTY(SaveGame)
    FGuid WorkshopId;

    bool operator==(const FRunTownEncounterCommand& Other) const;
};

USTRUCT()
struct PROJECTA_API FRunTownPairConsent
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FRunTownEncounterCommand Proposal;

    UPROPERTY(SaveGame)
    FGuid ReplyId;

    UPROPERTY(SaveGame)
    bool bWithdrawn = false;
};

USTRUCT()
struct PROJECTA_API FRunTownPairView
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid PartnerId;

    UPROPERTY()
    FGuid OfferId;

    UPROPERTY()
    FName OfferedOption;

    UPROPERTY()
    bool bIncoming = false;

    UPROPERTY()
    int32 Uses = 0;

    UPROPERTY()
    int32 Remaining = 0;
};

// One committed use. Every limit is counted from these records, so no separate counters can disagree.
// 확정된 이용 한 건입니다. 모든 횟수 제한을 이 기록에서 세므로 따로 둔 횟수와 어긋나지 않습니다.
USTRUCT()
struct PROJECTA_API FRunTownEncounterRecord
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FRunTownEncounterCommand Request;

    // Option that took effect, including one that was drawn.
    // 뽑힌 결과를 포함해 실제로 적용된 선택지입니다.
    UPROPERTY(SaveGame)
    FName OptionId;

    // Dice face of a wager.
    // 내기에서 나온 주사위 눈입니다.
    UPROPERTY(SaveGame)
    int32 Roll = 0;

    UPROPERTY(SaveGame)
    FGuid FairItem;

    UPROPERTY(SaveGame)
    FGuid ReturnHelmet;

    UPROPERTY(SaveGame)
    bool bFairContinue = false;

    UPROPERTY(SaveGame)
    int32 RecoveryPercent = 0;

    UPROPERTY(SaveGame)
    int32 Gold = 0;

    UPROPERTY(SaveGame)
    FText Item;

    UPROPERTY(SaveGame)
    TArray<FName> WorkshopInputs;

    UPROPERTY(SaveGame)
    TArray<FName> WorkshopChoices;

    UPROPERTY(SaveGame)
    uint8 WorkshopLockedInputs = 0;

    UPROPERTY(SaveGame)
    bool bWorkshopSaleLocked = false;

    UPROPERTY(SaveGame)
    bool bFailedChoice = false;

    UPROPERTY(SaveGame)
    bool bSavedFood = false;

    UPROPERTY(SaveGame)
    bool bWebBroken = false;

    UPROPERTY(SaveGame)
    TArray<FName> EarlyGoods;

    UPROPERTY(SaveGame)
    bool bEarlySpent = false;

    UPROPERTY(SaveGame)
    FName FixedPrize;

    UPROPERTY(SaveGame)
    int32 RestVisit = 0;

    UPROPERTY(SaveGame)
    FRunTownEncounterCommand WorkshopClaim;
};

USTRUCT()
struct PROJECTA_API FRunTownStoryDraw
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    int32 Visit = 0;

    UPROPERTY(SaveGame)
    FGameplayTag TownTag;

    UPROPERTY(SaveGame)
    TArray<FName> TeachingChoices;

    UPROPERTY(SaveGame)
    FName EncounterId;
};

UENUM()
enum class ERunTownStoryEnd : uint8
{
    Unrecorded,
    None,
    Completed,
    Missed,
    Defeat
};

USTRUCT()
struct PROJECTA_API FRunTownStory
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    FGuid CharacterId;

    UPROPERTY(SaveGame)
    FGuid PartnerId;

    UPROPERTY(SaveGame)
    FName StoryId;

    UPROPERTY(SaveGame)
    int32 Stage = 0;

    UPROPERTY(SaveGame)
    FName LastChoice;

    UPROPERTY(SaveGame)
    FName Identity;

    UPROPERTY(SaveGame)
    FName Companion;

    UPROPERTY(SaveGame)
    ERunTownStoryEnd End = ERunTownStoryEnd::Unrecorded;

    UPROPERTY(SaveGame)
    int32 Visit = 0;
};

USTRUCT()
struct PROJECTA_API FRunTownEncounterState
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    TArray<FRunTownEncounterRecord> Records;

    UPROPERTY(SaveGame)
    TArray<FRunTownStoryDraw> Draws;

    UPROPERTY(SaveGame)
    TArray<FRunTownStory> Stories;

    UPROPERTY(SaveGame)
    TArray<FRunTownPairConsent> PairConsents;

    UPROPERTY(SaveGame)
    TArray<FRunFutureOffer> FutureOffers;

    UPROPERTY(SaveGame)
    FRunCaravanCrate Crate;

    UPROPERTY(SaveGame)
    TArray<FRunDragonTrial> DragonTrials;

    UPROPERTY(SaveGame)
    TArray<FRunNoonDuel> Duels;

    UPROPERTY(SaveGame)
    TArray<FRunSoulstone> Souls;

    UPROPERTY(SaveGame)
    TArray<FRunMirrorBuild> Mirrors;

    UPROPERTY(SaveGame)
    FRunOrcHire Orc;

    UPROPERTY(SaveGame)
    FRunRobotState Robot;

    UPROPERTY(SaveGame)
    TArray<FRunMiddlePlay> Middle;

    UPROPERTY(SaveGame)
    TArray<FRunMiddleStock> PreviousStocks;

    // Co-op gives every character its own uses, even of encounters a single-player party shares.
    // 협동은 싱글플레이 파티가 공유하는 인카운터도 캐릭터마다 횟수를 따로 셉니다.
    UPROPERTY(SaveGame)
    bool bPerCharacter = false;
};

// What one character sees of an encounter in the current town.
// 현재 마을의 인카운터 하나를 캐릭터 한 명이 보는 상태입니다.
USTRUCT()
struct PROJECTA_API FRunTownEncounterView
{
    GENERATED_BODY()

    UPROPERTY()
    FName EncounterId;

    UPROPERTY()
    TArray<FName> VisibleOptions;

    UPROPERTY()
    TArray<int32> RobotCosts;

    UPROPERTY()
    TArray<FText> EarlyOffers;

    UPROPERTY()
    FText FixedPreview;

    UPROPERTY()
    int32 BellTone = 0;

    UPROPERTY()
    bool bReplacingRobot = false;

    UPROPERTY()
    TArray<FRunRitualOption> Rituals;

    UPROPERTY()
    FText MiddleNotice;

    UPROPERTY()
    int32 Uses = 0;

    UPROPERTY()
    int32 Remaining = 0;

    // Another encounter of the same exclusive group was used this visit.
    // 같은 택일 그룹의 다른 인카운터를 이번 방문에 이용했습니다.
    UPROPERTY()
    bool bClosedByGroup = false;

    // The party stands on the other side of this town's quest than the encounter asks for.
    // 인카운터가 요구하는 퀘스트 전후 시점이 지금과 다릅니다.
    UPROPERTY()
    bool bClosedByTiming = false;

    // This character's last result this visit; the option stays empty before the first use.
    // 이번 방문에서 이 캐릭터가 얻은 마지막 결과이며 이용하기 전에는 선택지가 비어 있습니다.
    UPROPERTY()
    FRunTownEncounterRecord Last;

    UPROPERTY()
    TArray<FRunTownPairView> Pairs;

    UPROPERTY()
    TArray<FRunFutureOffer> FutureOffers;

    UPROPERTY()
    int32 CrateAge = INDEX_NONE;
};

namespace RunTownEncounters
{
    enum class EDialogueScene : uint8
    {
        VillageChief,
        EncounterList,
        EncounterDetail
    };

    enum class EMode : uint8
    {
        Choose,
        Draw,
        Wager,
        Mirage,
        Spring,
        Exchange,
        Forge,
        Inscribe,
        Fair,
        Pearl,
        Engine,
        Extract,
        Soul,
        Mirror,
        Borrow,
        Repay,
        Carry,
        OpenCrate,
        DragonTrial,
        NoonDuel,
        LakeWeapon,
        GiantFeast,
        Weave
    };

    struct FOption
    {
        FName Id;
        FText Name;
        FText Description;
        float Weight = 1.f;
        int32 Strength = 0;
        int32 Agility = 0;
        int32 Intelligence = 0;
        int32 MaxHP = 0;
        int32 Poison = 0;
        int32 HealHP = 0;
        bool bRestoreMP = false;
        int32 Gold = 0;
        TArray<FGameplayTag> Rarities;
        FGameplayTag Effect;
        FGameplayTag Companion;
        FGameplayTag Robot;
        FGameplayTag Fixed;
        FGameplayTag Middle;
        FGameplayTag Early;
        TArray<int32> WinningFaces;
    };

    struct FEncounter
    {
        FName Id;
        // Fixed, general, wandering or linked. Only fixed ones count toward a town's own encounters.
        // 고정·일반·유랑·연계 중 하나이며 고정만 마을 고유 사건으로 셉니다.
        FGameplayTag Kind;
        FName StoryId;
        int32 Stage = 0;
        float DrawWeight = 0.f;
        TArray<FName> PreviousChoices;
        TArray<FName> Identities;
        FName RequireIdentity;
        TArray<FName> CompanionChoices;
        FGameplayTagContainer TownTags;
        // Town, visit zone and the difficulty of the quest just fought, matched against MakeSituation.
        // 마을·등장 구간·방금 치른 퀘스트의 난이도를 MakeSituation의 태그와 비교합니다.
        FGameplayTagQuery SituationQuery;
        // When the encounter opens around the town's quest; empty means both before and after.
        // 마을 퀘스트를 기준으로 열리는 시점이며 비어 있으면 전후 모두 열립니다.
        FGameplayTagContainer Timings;
        FText Name;
        EMode Mode = EMode::Choose;
        int32 Uses = 1;
        // Limit for the whole Run, counted for the same person or party; zero means none.
        // Run 전체의 제한이며 방문당 횟수와 같은 단위로 셉니다. 0이면 제한이 없습니다.
        int32 RunUses = 0;
        // Using one encounter of a group closes the others for the visit.
        // 같은 그룹의 인카운터 하나를 이용하면 이번 방문 동안 나머지가 닫힙니다.
        FName Group;
        // Effects and owned items the receiving character must have, all on that one character.
        // 효과를 받을 캐릭터 한 명이 모두 가져야 하는 효과와 보유 아이템입니다.
        FGameplayTagQuery TargetQuery;
        // Effects and owned items the party must have, possibly spread over different members.
        // 파티가 가져야 하는 효과와 보유 아이템이며 서로 다른 파티원이 나누어 가져도 됩니다.
        FGameplayTagQuery PartyQuery;
        // Each entry needs its own member, so one character cannot fill two of them. An empty entry accepts anyone.
        // 항목마다 서로 다른 파티원이 필요하며 한 명이 두 항목을 채울 수 없습니다. 빈 항목은 누구나 채웁니다.
        TArray<FGameplayTagQuery> MemberQueries;
        // The two people of one bond, in either order; no entries means no bond is needed.
        // 한 인연으로 이어진 두 사람의 조건이며 순서는 가리지 않습니다. 항목이 없으면 인연이 필요 없습니다.
        TArray<FGameplayTagQuery> BondQueries;
        bool bPartyTarget = false;
        // Ties two characters; it also counts as a party target.
        // 두 캐릭터를 잇는 인카운터이며 파티 대상으로도 취급합니다.
        bool bPairTarget = false;
        FText ActionLabel;
        FText ConfirmLabel;
        FText Guide;
        TArray<FOption> Options;

        const FOption* FindOption(FName OptionId) const { return Options.FindByPredicate([OptionId](const FOption& Option) { return Option.Id == OptionId; }); }
        float GetChance(const FOption& Option) const;
    };

    struct FStats
    {
        float HP = 0.f;
        float MaxHP = 0.f;
        float MaxMP = 0.f;
        float Strength = 0.f;
        float Agility = 0.f;
        float Intelligence = 0.f;
    };

    // Unneeded fish and other recoveries with nothing to restore turn into this much gold.
    // 회복할 것이 없는 회복 보상은 이 골드로 바꿔 줍니다.
    constexpr int32 UnusedRecoveryGold = 1;

    PROJECTA_API int32 SpringRecoveryPercent(int32 Gold, int32 Interval);
    PROJECTA_API bool CanUseSpring(const FRunPartyMember& Member, float MaxHP, float MaxMP);

    // Only encounter details need an ID because a town can host several encounters.
    // 한 마을에 사건이 여럿일 수 있어 개별 사건 화면에서만 사건 ID를 지정합니다.
    PROJECTA_API FText GetDialogue(FGameplayTag TownTag, EDialogueScene Scene, bool bCompleted, FName EncounterId = NAME_None);
    PROJECTA_API const FEncounter* Find(FName EncounterId);
    PROJECTA_API FGameplayTag GetAfterQuestTag();
    // Tags of the place and time the party stands in: town, visit zone, quest timing and the difficulty just fought.
    // 파티가 있는 곳과 때를 나타내는 태그입니다. 마을·등장 구간·퀘스트 전후·방금 치른 난이도를 담습니다.
    PROJECTA_API FGameplayTagContainer MakeSituation(const FRunTargetState& State, FGameplayTag TownTag, int32 CompletedCombats);
    // Every encounter the table places in a town, before its conditions are checked.
    // 조건을 확인하기 전에 표에서 그 마을에 배치한 모든 인카운터입니다.
    PROJECTA_API TArray<const FEncounter*> FindInTown(FGameplayTag TownTag);
    // Encounters to show now. Conditions are read from the current party, so a change made here can open or close others.
    // 지금 보여 줄 인카운터입니다. 현재 파티로 조건을 확인하므로 방금 받은 변화가 다른 인카운터를 열거나 닫을 수 있습니다.
    // One closed only by its timing stays listed so the screen can tell when it opens.
    // 시점만 맞지 않는 인카운터는 언제 열리는지 알려 줄 수 있도록 목록에 남깁니다.
    PROJECTA_API TArray<const FEncounter*> FindPresent(const FGameplayTagContainer& Situation, const TArray<FRunPartyMember>& Party, const FRunTownEncounterState& State, int32 Visit);
    // The former potion shop slot sells nothing and stays closed. Encounters use the level's own encounter site instead.
    // 옛 물약 상점 슬롯은 아무것도 팔지 않고 닫아 둡니다. 인카운터는 레벨에 따로 둔 인카운터 장소를 씁니다.
    PROJECTA_API bool IsClosedSlot(const FRunEncounterOffer& Offer);
    PROJECTA_API bool CanTarget(const FEncounter& Encounter, const FRunPartyMember& Member);
    PROJECTA_API bool CanPair(const FEncounter& Encounter, const FRunPartyMember& A, const FRunPartyMember& B);
    PROJECTA_API bool MeetsConditions(const FEncounter& Encounter, const TArray<FRunPartyMember>& Party);
    PROJECTA_API bool MeetsTiming(const FEncounter& Encounter, const FGameplayTagContainer& Situation);
    // Everything but the timing: the kind, the situation and the party. The list, the server and companions share it.
    // 시점을 뺀 종류·상황·파티 조건입니다. 목록과 서버 판정, 동료 행동이 함께 씁니다.
    PROJECTA_API void PrepareDraw(URunSaveGame& Save);
    PROJECTA_API void FinalizeStories(URunSaveGame& Save, bool bMissingOnly = false);
    PROJECTA_API bool IsOffered(const FEncounter& Encounter, const FGameplayTagContainer& Situation, const TArray<FRunPartyMember>& Party, const FRunTownEncounterState& State, int32 Visit);
    // Uses already spent, counted for the whole party when the encounter targets the party. Visit zero counts the whole Run.
    // 이미 쓴 횟수이며 파티가 대상이면 파티 전체로 셉니다. 방문 번호가 0이면 Run 전체를 셉니다.
    PROJECTA_API int32 GetUses(const FRunTownEncounterState& State, const FEncounter& Encounter, const FGuid& CharacterId, int32 Visit, FGuid PartnerId = {});
    PROJECTA_API bool IsClosedByGroup(const FRunTownEncounterState& State, const FEncounter& Encounter, const FGuid& CharacterId, int32 Visit);
    PROJECTA_API int32 GetRemaining(const FRunTownEncounterState& State, const FEncounter& Encounter, const FGuid& CharacterId, int32 Visit, FGuid PartnerId = {});
    PROJECTA_API FRunTownEncounterView MakeView(const FRunTownEncounterState& State, const FEncounter& Encounter, const FGuid& CharacterId, int32 Visit, const FGameplayTagContainer& Situation);
    // Display-only estimate of the stats after an option; the server resolves the committed values.
    // 선택지를 고른 뒤의 능력치를 화면에 표시하는 계산이며 실제 값은 서버가 확정합니다.
    PROJECTA_API FStats Preview(const FRunPartyMember& Member, const FOption& Option, const FStats& Current);
    PROJECTA_API bool Validate(const URunSaveGame& Save, FText& OutError);

    struct FFixedShortage
    {
        FGameplayTag TownTag;
        FText TownName;
        int32 Count = 0;
        int32 Missing = 0;
    };

    // Towns with fewer distinct fixed encounters than the town settings ask for. Encounters run by facilities count too.
    // 서로 다른 고정 사건이 마을 설정의 최소 수보다 적은 마을입니다. 시설에서 진행하는 사건도 셉니다.
    PROJECTA_API TArray<FFixedShortage> FindFixedShortages(TConstArrayView<FRunTownDefinition> ActiveTowns);

#if WITH_DEV_AUTOMATION_TESTS
    // Replaces the encounter and option tables while it lives, so rules are tested without adding game content.
    // 살아 있는 동안 인카운터와 선택지 표를 바꿔 게임 콘텐츠를 추가하지 않고 규칙을 시험합니다.
    struct PROJECTA_API FScopedTestTables
    {
        FScopedTestTables(FString EncounterCsv, FString OptionCsv, FString StoryCsv = {});
        ~FScopedTestTables();
        UE_NONCOPYABLE(FScopedTestTables);
    };
#endif
}
