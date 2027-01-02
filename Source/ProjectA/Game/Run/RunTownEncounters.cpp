#include "Game/Run/RunTownEncounters.h"
#include "Game/Run/RunTownRituals.h"
#include "Game/Run/RunTownFair.h"
#include "Game/Run/RunRobots.h"
#include "Game/Run/RunTownMiddleEvents.h"
#include "Game/Run/RunFixedEvents.h"
#include "Game/Run/RunTownPairs.h"

#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Game/Run/RunChoiceLog.h"
#include "Game/Run/RunEncounterTypes.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunItemCatalog.h"
#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunMirageShop.h"
#include "Game/Run/RunWorkshop.h"
#include "Game/Run/RunInscription.h"
#include "Game/Run/RunTownContracts.h"
#include "Game/Run/RunGeneralEvents.h"
#include "Game/Run/RunTownEarlyEvents.h"
#include "Game/Run/RunRecoveryTypes.h"
#include "Game/Run/RunSaveGame.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunPersonalScope.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunTownLayout.h"
#include "Game/Run/RunTownServices.h"
#include "Game/Run/RunWeaponSkillRules.h"
#include "Game/Town/TownThemeDataAsset.h"
#include "NativeGameplayTags.h"
#include "ProjectA.h"
#include "Types/GameplayTagCandidateSelection.h"
#include "Types/ProjectACsv.h"
#include "Types/ProjectARandom.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEncounterKind, "Town.Encounter.Kind");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEncounterFixed, "Town.Encounter.Kind.Fixed");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEncounterGeneral, "Town.Encounter.Kind.General");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEncounterWandering, "Town.Encounter.Kind.Wandering");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEncounterLinked, "Town.Encounter.Kind.Linked");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEncounterTiming, "Town.Encounter.Timing");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEncounterBeforeQuest, "Town.Encounter.Timing.BeforeQuest");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TownEncounterAfterQuest, "Town.Encounter.Timing.AfterQuest");

namespace
{
    using namespace RunTownEncounters;

    constexpr const TCHAR* EncountersFile = TEXT("TOWN_ENCOUNTERS.csv");
    constexpr const TCHAR* OptionsFile = TEXT("TOWN_ENCOUNTER_OPTIONS.csv");
    constexpr const TCHAR* DialoguesFile = TEXT("TOWN_DIALOGUES.csv");
    constexpr int32 DiceFaces = 6;

    using FDialogueKey = TTuple<FGameplayTag, EDialogueScene, FName>;

    struct FDialogue
    {
        FText Greeting;
        FText Completed;
    };

    struct FEncounterTable
    {
        TMap<FDialogueKey, FDialogue> Dialogues;

        // Table order is the display order.
        // 표에 적은 순서대로 화면에 표시합니다.
        TArray<FEncounter> Encounters;

        FEncounter* Find(FName Id) { return Encounters.FindByPredicate([Id](const FEncounter& Entry) { return Entry.Id == Id; }); }
        const FEncounter* Find(FName Id) const { return Encounters.FindByPredicate([Id](const FEncounter& Entry) { return Entry.Id == Id; }); }

        FEncounterTable() : FEncounterTable(ReadCatalog(EncountersFile), ReadCatalog(OptionsFile))
        {
            LoadStories(ReadCatalog(TEXT("TOWN_STORIES.csv")));
            LoadDialogues();
        }

        FEncounterTable(FString EncounterText, FString OptionText)
        {
            LoadEncounters(MoveTemp(EncounterText));
            LoadOptions(MoveTemp(OptionText));
            Encounters.RemoveAll([](const FEncounter& Entry)
            {
                if (!Entry.Options.IsEmpty() || Entry.Mode == EMode::Mirage || RunTownContracts::IsContract(Entry.Mode)
                    || RunTownRituals::IsRitual(Entry.Mode)
                    || Entry.Mode == EMode::Exchange || Entry.Mode == EMode::Forge || Entry.Mode == EMode::Inscribe) return false;
                UE_LOG(LogProjectA, Error, TEXT("마을 인카운터의 선택지가 없습니다. %s"), *Entry.Id.ToString());
                return true;
            });
        }

        static FString ReadCatalog(const TCHAR* File)
        {
            FString Text;
            if (!ProjectACsv::LoadDataCatalog(File, Text)) UE_LOG(LogProjectA, Error, TEXT("마을 인카운터 표를 읽을 수 없습니다. %s"), File);
            return Text;
        }

        // Tags are joined by a vertical bar and all of them are required: town effects, or tags of an item in the bag.
        // 태그는 세로줄로 구분하며 모두 갖춰야 합니다. 마을 효과나 가방에 있는 아이템의 태그를 적습니다.
        static bool ParseCondition(const FString& Text, FGameplayTagQuery& OutQuery)
        {
            static const FGameplayTag Item = FGameplayTag::RequestGameplayTag(TEXT("Item"));
            FGameplayTagContainer Tags;
            if (!GameplayTagCandidateSelection::ParseTagList(Text, Tags)) return false;
            for (const FGameplayTag Tag : Tags) if (!RunTownEffects::Find(Tag) && (!Tag.MatchesTag(Item) || Tag == Item)) return false;
            if (!Tags.IsEmpty()) OutQuery = FGameplayTagQuery::MakeQuery_MatchAllTags(Tags);
            return true;
        }

        // People are separated by a semicolon and each part is a condition of its own.
        // 사람은 쌍반점으로 구분하며 나눈 부분마다 별도의 조건입니다.
        static bool ParsePeople(const TCHAR* Text, TArray<FGameplayTagQuery>& OutQueries)
        {
            if (!*Text) return true;
            TArray<FString> Parts;
            FString(Text).ParseIntoArray(Parts, TEXT(";"), false);
            for (const FString& Part : Parts) if (!ParseCondition(Part, OutQueries.AddDefaulted_GetRef())) return false;
            return Parts.Num() > 1;
        }

        static bool ParseChildren(const TCHAR* Text, FGameplayTag Parent, FGameplayTagContainer& OutTags)
        {
            if (!GameplayTagCandidateSelection::ParseTagList(Text, OutTags)) return false;
            for (const FGameplayTag Tag : OutTags) if (!Tag.MatchesTag(Parent) || Tag == Parent) return false;
            return true;
        }

        void LoadStories(FString Text)
        {
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] = {TEXT("사건 ID"), TEXT("이야기 ID"), TEXT("단계"), TEXT("추첨 가중치"), TEXT("이전 선택"), TEXT("정체 후보"), TEXT("요구 정체"), TEXT("동행 선택")};
            if (!ProjectACsv::HasExactHeader(Rows, Headers))
            {
                UE_LOG(LogProjectA, Error, TEXT("마을 이야기 표 머리글을 확인하세요."));
                return;
            }
            const auto Names = [](const TCHAR* Raw, TArray<FName>& Result)
            {
                TArray<FString> Parts;
                FString(Raw).ParseIntoArray(Parts, TEXT("|"));
                for (const FString& Part : Parts) Result.AddUnique(FName(*Part));
            };
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                FEncounter* Encounter = Row.Num() == UE_ARRAY_COUNT(Headers) ? Find(FName(Row[0])) : nullptr;
                if (!Encounter || !Encounter->StoryId.IsNone()
                    || FName(Row[1]).IsNone() || !ProjectACsv::ParseUnsignedInt(Row[2], Encounter->Stage)
                    || !ProjectACsv::ParseUnsignedFloat(Row[3], Encounter->DrawWeight)
                    || (Encounter->Kind == TAG_TownEncounterWandering && (Encounter->Stage != 1 || Encounter->DrawWeight <= 0.f))
                    || (Encounter->Kind == TAG_TownEncounterLinked && (Encounter->Stage <= 1 || !*Row[4])))
                {
                    UE_LOG(LogProjectA, Error, TEXT("마을 이야기 표 %d행을 확인하세요."), Index + 1);
                    continue;
                }
                Encounter->StoryId = FName(Row[1]);
                Names(Row[4], Encounter->PreviousChoices);
                Names(Row[5], Encounter->Identities);
                Encounter->RequireIdentity = FName(Row[6]);
                Names(Row[7], Encounter->CompanionChoices);
            }
        }

        void LoadDialogues()
        {
            FString Text;
            if (!ProjectACsv::LoadDataCatalog(DialoguesFile, Text))
            {
                UE_LOG(LogProjectA, Error, TEXT("마을 대사 표를 읽을 수 없습니다. %s"), DialoguesFile);
                return;
            }
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] = {TEXT("마을 태그"), TEXT("화면"), TEXT("사건 ID"), TEXT("기본 대사"), TEXT("완료 대사")};
            if (!ProjectACsv::HasExactHeader(Rows, Headers))
            {
                UE_LOG(LogProjectA, Error, TEXT("%s의 열 이름과 순서를 확인하세요."), DialoguesFile);
                return;
            }
            const TMap<FString, EDialogueScene> Scenes =
            {
                {TEXT("촌장의 선물"), EDialogueScene::VillageChief},
                {TEXT("사건 목록"), EDialogueScene::EncounterList},
                {TEXT("개별 사건"), EDialogueScene::EncounterDetail}
            };
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                const EDialogueScene* Scene = Row.Num() == static_cast<int32>(UE_ARRAY_COUNT(Headers)) ? Scenes.Find(Row[1]) : nullptr;
                const FGameplayTag TownTag = Scene ? FGameplayTag::RequestGameplayTag(FName(Row[0]), false) : FGameplayTag();
                if (!Scene || !TownTag.IsValid())
                {
                    UE_LOG(LogProjectA, Error, TEXT("%s %d행의 마을 태그와 화면을 확인하세요."), DialoguesFile, Index + 1);
                    continue;
                }
                const FName EncounterId(Row[2]);
                const FEncounter* Encounter = EncounterId.IsNone() ? nullptr : Find(EncounterId);
                const bool bMatchesScene = *Scene == EDialogueScene::EncounterDetail ? Encounter && Encounter->TownTags.HasTagExact(TownTag) : EncounterId.IsNone();
                const FDialogueKey Key(TownTag, *Scene, EncounterId);
                if (!bMatchesScene || Dialogues.Contains(Key))
                {
                    UE_LOG(LogProjectA, Error, TEXT("%s %d행의 사건 ID와 대사 중복 여부를 확인하세요."), DialoguesFile, Index + 1);
                    continue;
                }
                Dialogues.Add(Key, FDialogue{FText::FromString(Row[3]), FText::FromString(Row[4])});
            }
        }

        void LoadEncounters(FString Text)
        {
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] =
            {
                TEXT("사건 ID"), TEXT("종류"), TEXT("마을 태그"), TEXT("등장 구간"), TEXT("이용 시점"), TEXT("전투 조건"),
                TEXT("이름"), TEXT("방식"), TEXT("방문당 횟수"), TEXT("Run당 횟수"), TEXT("대상"), TEXT("택일 그룹"),
                TEXT("대상 조건"), TEXT("파티 조건"), TEXT("서로 다른 파티원 조건"), TEXT("인연 조건"),
                TEXT("실행 문구"), TEXT("확인 문구"), TEXT("안내")
            };
            if (!ProjectACsv::HasExactHeader(Rows, Headers))
            {
                UE_LOG(LogProjectA, Error, TEXT("%s의 열 이름과 순서를 확인하세요."), EncountersFile);
                return;
            }
            const TMap<FString, EMode> Modes =
            {
                {TEXT("선택"), EMode::Choose}, {TEXT("뽑기"), EMode::Draw}, {TEXT("내기"), EMode::Wager}, {TEXT("신기루 상점"), EMode::Mirage},
                {TEXT("장터"), EMode::Fair}, {TEXT("진주"), EMode::Pearl}, {TEXT("과부하"), EMode::Engine},
                {TEXT("결정화"), EMode::Extract}, {TEXT("영혼석"), EMode::Soul}, {TEXT("평행세계"), EMode::Mirror},
                {TEXT("샘물"), EMode::Spring}, {TEXT("맞교환"), EMode::Exchange}, {TEXT("합성"), EMode::Forge}, {TEXT("각인"), EMode::Inscribe},
                {TEXT("대여"), EMode::Borrow}, {TEXT("상환"), EMode::Repay}, {TEXT("운반"), EMode::Carry}, {TEXT("개봉"), EMode::OpenCrate},
                {TEXT("용의 시련"), EMode::DragonTrial}, {TEXT("결투"), EMode::NoonDuel},
                {TEXT("정령"), EMode::LakeWeapon}, {TEXT("식사"), EMode::GiantFeast}, {TEXT("직조"), EMode::Weave}
            };
            const FGameplayTag Theme = FGameplayTag::RequestGameplayTag(TEXT("Town.Theme"));
            const FGameplayTag Zone = FGameplayTag::RequestGameplayTag(TEXT("Town.Visit"));
            const FGameplayTag Difficulty = FGameplayTag::RequestGameplayTag(TEXT("Encounter.Combat.PvE.Difficulty"));
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                const bool bColumns = Row.Num() == static_cast<int32>(UE_ARRAY_COUNT(Headers));
                const EMode* Mode = bColumns ? Modes.Find(Row[7]) : nullptr;
                FEncounter Encounter;
                FGameplayTagContainer Kinds;
                FGameplayTagContainer Zones;
                FGameplayTagContainer Difficulties;
                if (bColumns) Encounter.Id = FName(Row[0]);
                if (!Mode || Encounter.Id.IsNone()
                    || Find(Encounter.Id)
                    || !ParseChildren(Row[1], TAG_TownEncounterKind, Kinds) || Kinds.Num() != 1
                    || !ParseChildren(Row[2], Theme, Encounter.TownTags) || Encounter.TownTags.IsEmpty()
                    || !ParseChildren(Row[3], Zone, Zones)
                    || !ParseChildren(Row[4], TAG_TownEncounterTiming, Encounter.Timings)
                    || !ParseChildren(Row[5], Difficulty, Difficulties)
                    || !ProjectACsv::ParseUnsignedInt(Row[8], Encounter.Uses)
                    || (Encounter.Uses < 1 && *Mode != EMode::Forge && *Mode != EMode::Soul)
                    || !ProjectACsv::ParseUnsignedInt(Row[9], Encounter.RunUses)
                    || (FCString::Strcmp(Row[10], TEXT("본인")) != 0 && FCString::Strcmp(Row[10], TEXT("파티")) != 0 && FCString::Strcmp(Row[10], TEXT("두 명")) != 0)
                    || !ParseCondition(Row[12], Encounter.TargetQuery)
                    || !ParseCondition(Row[13], Encounter.PartyQuery)
                    || !ParsePeople(Row[14], Encounter.MemberQueries)
                    || !ParsePeople(Row[15], Encounter.BondQueries) || Encounter.BondQueries.Num() > 2)
                {
                    UE_LOG(LogProjectA, Error, TEXT("%s %d행을 확인하세요."), EncountersFile, Index + 1);
                    continue;
                }
                Encounter.Kind = Kinds.First();
                Encounter.SituationQuery = GameplayTagCandidateSelection::MakeAnyOfEachQuery({Encounter.TownTags, Zones, Difficulties});
                Encounter.Name = FText::FromString(Row[6]);
                Encounter.Mode = *Mode;
                Encounter.bPairTarget = FCString::Strcmp(Row[10], TEXT("두 명")) == 0;
                Encounter.bPartyTarget = Encounter.bPairTarget || FCString::Strcmp(Row[10], TEXT("파티")) == 0;
                if (*Row[11]) Encounter.Group = FName(Row[11]);
                Encounter.ActionLabel = FText::FromString(Row[16]);
                Encounter.ConfirmLabel = FText::FromString(Row[17]);
                Encounter.Guide = FText::FromString(Row[18]);
                Encounters.Add(MoveTemp(Encounter));
            }
        }

        static bool ParseInteger(const TCHAR* Text, int32& OutValue)
        {
            float Value = 0.f;
            if (!ProjectACsv::ParseDecimalFloat(Text, Value) || Value != FMath::RoundToFloat(Value) || FMath::Abs(Value) > 1000000.f) return false;
            OutValue = FMath::RoundToInt32(Value);
            return true;
        }

        void LoadOptions(FString Text)
        {
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] =
            {
                TEXT("선택지 ID"), TEXT("사건 ID"), TEXT("이름"), TEXT("설명"), TEXT("가중치"), TEXT("힘"), TEXT("민첩"), TEXT("지능"),
                TEXT("최대 HP"), TEXT("중독"), TEXT("HP 회복"), TEXT("MP 전부 회복"), TEXT("골드"), TEXT("장비 등급"), TEXT("효과 태그"), TEXT("당첨 눈")
            };
            if (!ProjectACsv::HasExactHeader(Rows, Headers))
            {
                UE_LOG(LogProjectA, Error, TEXT("%s의 열 이름과 순서를 확인하세요."), OptionsFile);
                return;
            }
            TSet<FName> Seen;
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                FOption Option;
                int32 RestoreMP = 0;
                FEncounter* Encounter = Row.Num() == static_cast<int32>(UE_ARRAY_COUNT(Headers)) ? Find(FName(Row[1])) : nullptr;
                bool bValid = Encounter != nullptr;
                if (bValid)
                {
                    Option.Id = FName(Row[0]);
                    int32* Values[] = {&Option.Strength, &Option.Agility, &Option.Intelligence, &Option.MaxHP, &Option.Poison, &Option.HealHP, &RestoreMP, &Option.Gold};
                    bValid = !Option.Id.IsNone() && !Seen.Contains(Option.Id) && ProjectACsv::ParseUnsignedFloat(Row[4], Option.Weight) && Option.Weight > 0.f;
                    for (int32 Column = 0; bValid && Column < static_cast<int32>(UE_ARRAY_COUNT(Values)); ++Column) bValid = ParseInteger(Row[Column + 5], *Values[Column]);
                    bValid = bValid && Option.Poison >= 0 && Option.HealHP >= 0;
                    if (*Row[14])
                    {
                        const FGameplayTag Key = FGameplayTag::RequestGameplayTag(FName(Row[14]), false);
                        const auto* Contract = RunCompanions::Find(Key);
                        if (Contract && Contract->IsHire()) Option.Companion = Key;
                        else if (Key.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Town.Early")))) Option.Early = Key;
                        else if (Key.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Town.Fixed")))) Option.Fixed = Key;
                        else if (Key.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Town.Middle")))) Option.Middle = Key;
                        else if (Key.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Town.Robot")))) Option.Robot = Key;
                    }
                    if (Option.Companion.IsValid()) bValid &= Encounter->Mode == EMode::Choose && Option.Gold < 0;
                    else if (Option.Early.IsValid()) bValid &= Encounter->Mode == EMode::Choose && Encounter->Kind == TAG_TownEncounterFixed;
                    else if (Option.Fixed.IsValid()) bValid &= Encounter->Mode == EMode::Choose && Encounter->Kind == TAG_TownEncounterFixed;
                    else if (Option.Middle.IsValid()) bValid &= Encounter->Mode == EMode::Choose && Encounter->Kind == TAG_TownEncounterFixed;
                    else if (Option.Robot.IsValid())
                    {
                        bValid &= Encounter->Mode == EMode::Choose && Option.Gold == 0;
                        bValid &= RunRobots::Find(Option.Robot) || RunRobots::Implant(Option.Robot)
                            || RunRobots::Repair(Option.Robot) || RunRobots::Rebuild(Option.Robot);
                        if (RunRobots::Implant(Option.Robot)) Option.Effect = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Class.Cyborg"));
                    }
                    else if (Encounter->Mode == EMode::Spring) bValid &= FMath::IsWithinInclusive(Option.Gold, -9, 0);
                    else if (Encounter->Mode == EMode::Fair) bValid &= Encounter->Kind == TAG_TownEncounterFixed;
                    else bValid &= Option.Gold >= 0 || Encounter->Kind == TAG_TownEncounterWandering;
                }
                if (bValid)
                {
                    TArray<FString> Parts;
                    FString(Row[13]).ParseIntoArray(Parts, TEXT("|"));
                    for (const FString& Part : Parts)
                    {
                        const FGameplayTag Rarity = RunItemShopCatalog::ResolveRarityTag(*Part);
                        bValid &= Rarity.IsValid();
                        Option.Rarities.Add(Rarity);
                    }
                    if (*Row[14] && !Option.Companion.IsValid() && !Option.Early.IsValid()
                        && !Option.Fixed.IsValid() && !Option.Robot.IsValid()
                        && !Option.Middle.IsValid())
                    {
                        Option.Effect = FGameplayTag::RequestGameplayTag(FName(Row[14]), false);
                        bValid &= RunTownEffects::Find(Option.Effect) != nullptr;
                    }
                    FString(Row[15]).ParseIntoArray(Parts, TEXT("|"));
                    for (const FString& Part : Parts)
                    {
                        int32 Face = 0;
                        bValid &= ProjectACsv::ParseUnsignedInt(Part, Face) && FMath::IsWithinInclusive(Face, 1, DiceFaces) && !Option.WinningFaces.Contains(Face);
                        Option.WinningFaces.Add(Face);
                    }
                    bValid &= (Encounter->Mode == EMode::Wager) != Option.WinningFaces.IsEmpty();
                    // A joint story choice can advance the pair without creating a new combat bond or paying one side.
                    // 공동 이야기 선택은 새 전투 인연을 맺거나 한쪽에 보상을 주지 않고 두 사람의 단계를 진행할 수 있습니다.
                    const bool bStoryPair = Encounter->bPairTarget && (Encounter->Kind == TAG_TownEncounterWandering || Encounter->Kind == TAG_TownEncounterLinked);
                    if (bStoryPair)
                    {
                        bValid &= Encounter->Mode == EMode::Choose && !Option.Effect.IsValid()
                            && !Option.Strength && !Option.Agility && !Option.Intelligence && !Option.MaxHP
                            && !Option.Poison && !Option.HealHP && !RestoreMP && !Option.Gold && Option.Rarities.IsEmpty();
                    }
                    else if (bValid) bValid = Encounter->bPairTarget == (Option.Effect.IsValid() && RunTownEffects::Find(Option.Effect)->BondSpeed > 0.f);
                }
                if (!bValid)
                {
                    UE_LOG(LogProjectA, Error, TEXT("%s %d행을 확인하세요."), OptionsFile, Index + 1);
                    continue;
                }
                Option.Name = FText::FromString(Row[2]);
                Option.Description = FText::FromString(Row[3]);
                Option.bRestoreMP = RestoreMP != 0;
                Seen.Add(Option.Id);
                Encounter->Options.Add(MoveTemp(Option));
            }
        }
    };

#if WITH_DEV_AUTOMATION_TESTS
    TUniquePtr<FEncounterTable> TestEncounterTable;
#endif

    const FEncounterTable& GetEncounterTable()
    {
#if WITH_DEV_AUTOMATION_TESTS
        if (TestEncounterTable) return *TestEncounterTable;
#endif
        static const FEncounterTable Table;
        return Table;
    }

    // Effects and the tags of every item in the bag, which is how conditions find an item's owner.
    // 효과와 가방에 있는 모든 아이템의 태그이며 조건은 이것으로 아이템 소유자를 찾습니다.
    FGameplayTagContainer GetEncounterTags(const FRunPartyMember& Member)
    {
        FGameplayTagContainer Tags = Member.TownGrowth.Effects;
        for (const FRunItemDefinition& Item : Member.Items) Tags.AppendTags(Item.Tags);
        return Tags;
    }

    bool MatchesEncounterQuery(const FGameplayTagQuery& Query, const FGameplayTagContainer& Tags)
    {
        return Query.IsEmpty() || Query.Matches(Tags);
    }

    // True when every query finds a person of its own. Trying each free person keeps an early pick from blocking a later query.
    // 조건마다 서로 다른 사람을 찾으면 참입니다. 남은 사람을 모두 시도해 앞선 선택이 뒤의 조건을 막지 않게 합니다.
    bool AssignEncounterPeople(TConstArrayView<FGameplayTagQuery> Queries, TConstArrayView<FGameplayTagContainer> People, uint32 Taken = 0)
    {
        if (Queries.IsEmpty()) return true;
        for (int32 Index = 0; Index < People.Num(); ++Index)
        {
            if ((Taken & (1u << Index)) != 0 || !MatchesEncounterQuery(Queries[0], People[Index])) continue;
            if (AssignEncounterPeople(Queries.RightChop(1), People, Taken | (1u << Index))) return true;
        }
        return false;
    }

    FRandomStream MakeUseStream(const URunSaveGame& Save, const FRunTownEncounterCommand& Command)
    {
        // The same use of the same Run always draws the same result, even after a failed write or a reload.
        // 같은 Run의 같은 회차는 저장 실패나 이어하기 뒤에도 항상 같은 결과를 뽑습니다.
        uint32 Seed = HashCombine(GetTypeHash(Save.Identity.RunId), GetTypeHash(Command.CharacterId));
        Seed = HashCombine(Seed, HashCombine(GetTypeHash(Command.Visit), GetTypeHash(Command.ExpectedUses)));
        // Hash the text because an FName's own hash changes between launches.
        // FName 자체의 해시는 실행할 때마다 달라지므로 문자열을 해시합니다.
        Seed = HashCombine(Seed, FCrc::StrCrc32(*Command.EncounterId.ToString().ToLower()));
        return FRandomStream(static_cast<int32>(HashCombine(Seed, GetTypeHash(Save.TargetRun.EncounterSeed))));
    }

    const FOption* DrawOption(const FEncounter& Encounter, FRandomStream& Random)
    {
        TArray<FGameplayTagWeightedCandidate> Candidates;
        for (const FOption& Option : Encounter.Options) Candidates.AddDefaulted_GetRef().BaseWeight = Option.Weight;
        TArray<int32> Picks;
        return GameplayTagCandidateSelection::Select(Candidates, FGameplayTagQuery(), 1, false, Random, Picks) && Picks.Num() == 1 ? &Encounter.Options[Picks[0]] : nullptr;
    }

    bool GrantEquipment(URunSaveGame& Save, FRunPartyMember& Member, const TArray<FGameplayTag>& Rarities, FRandomStream& Random, FText& OutName, FText& OutError)
    {
        OutError = FText::FromString(TEXT("장비를 넣을 가방 정보를 확인할 수 없습니다."));
        if (Member.Equipment.Revision == MAX_int32) return false;
        FGameplayTagContainer Required;
        Required.AddTag(RunItemCatalog::GetCommonTag());
        Required.AddTag(RunItemCatalog::GetEquipmentTag());
        Required.AddTag(Rarities[Random.RandRange(0, Rarities.Num() - 1)]);
        const FRunItemShopState& Shop = Save.ItemShopState;
        // Pick inside the drawn rarity, so the shop's rarity odds never reweight this reward.
        // 이미 정한 등급 안에서만 골라 상점의 등급 확률이 이 보상을 다시 바꾸지 않게 합니다.
        TArray<FGameplayTagWeightedCandidate> Candidates;
        for (const FRunItemDefinition& Item : Shop.Catalog)
        {
            FGameplayTagWeightedCandidate& Candidate = Candidates.AddDefaulted_GetRef();
            Candidate.Tags = Item.Tags;
            Candidate.Tags.AddTag(Item.CatalogRarityTag);
            if (!RunWeaponSkillRules::CanGenerate(Item, Save.WeaponSkillRules)) Candidate.BaseWeight = 0.f;
        }
        TArray<int32> Picks;
        FRunItemDefinition Reward;
        OutError = FText::FromString(TEXT("지급할 장비를 찾을 수 없습니다."));
        if (!GameplayTagCandidateSelection::Select(Candidates, FGameplayTagQuery::MakeQuery_MatchAllTags(Required), 1, false, Random, Picks) || Picks.Num() != 1) return false;
        if (!RunWeaponSkillRules::Generate(Shop.Catalog[Picks[0]], Save.WeaponSkillRules, Random, Reward, OutError)) return false;
        OutName = Reward.DisplayName;
        Member.Items.Add(MoveTemp(Reward));
        ++Member.Equipment.Revision;
        return true;
    }

    bool AddGold(FRunPartyMember& Member, int32 Amount, FRunTownEncounterRecord& Record, FText& OutError)
    {
        OutError = FText::FromString(TEXT("보유 골드가 최대값을 넘어 이용할 수 없습니다."));
        if (Amount > 0 && Member.Gold > MAX_int32 - Amount) return false;
        Member.Gold += Amount;
        Record.Gold += Amount;
        return true;
    }
}

bool FRunTownEncounterCommand::operator==(const FRunTownEncounterCommand& Other) const
{
    return RequestId == Other.RequestId && EncounterId == Other.EncounterId && CharacterId == Other.CharacterId
        && TargetId == Other.TargetId && PartnerId == Other.PartnerId && Visit == Other.Visit
        && PairOfferId == Other.PairOfferId && bWithdrawPair == Other.bWithdrawPair
        && OptionId == Other.OptionId && Wager == Other.Wager && ExpectedUses == Other.ExpectedUses
        && EquipmentRevision == Other.EquipmentRevision && WorkshopId == Other.WorkshopId && Materials == Other.Materials;
}

float RunTownEncounters::FEncounter::GetChance(const FOption& Option) const
{
    float Total = 0.f;
    for (const FOption& Entry : Options) Total += Entry.Weight;
    return Total > 0.f ? Option.Weight / Total : 0.f;
}

FText RunTownEncounters::GetDialogue(FGameplayTag TownTag, EDialogueScene Scene, bool bCompleted, FName EncounterId)
{
    const FDialogue* Dialogue = GetEncounterTable().Dialogues.Find(FDialogueKey(TownTag, Scene, EncounterId));
    if (!Dialogue) return FText::GetEmpty();
    return bCompleted && !Dialogue->Completed.IsEmpty() ? Dialogue->Completed : Dialogue->Greeting;
}

const RunTownEncounters::FEncounter* RunTownEncounters::Find(FName EncounterId)
{
    return GetEncounterTable().Find(EncounterId);
}

FGameplayTag RunTownEncounters::GetAfterQuestTag()
{
    return TAG_TownEncounterAfterQuest;
}

FGameplayTagContainer RunTownEncounters::MakeSituation(const FRunTargetState& State, FGameplayTag TownTag, int32 CompletedCombats)
{
    // Each town holds a quest and then a PvP, so an odd count means the party is back from the quest.
    // 마을마다 퀘스트 다음에 PvP가 있으므로 완료 수가 홀수면 퀘스트에서 돌아온 상태입니다.
    const bool bAfterQuest = CompletedCombats % 2 != 0;
    FGameplayTagContainer Tags;
    Tags.AddTag(TownTag);
    Tags.AddTag(RunTownLayout::GetVisitTag(RunTownServices::VisitNumber(CompletedCombats)));
    Tags.AddTag(bAfterQuest ? TAG_TownEncounterAfterQuest : TAG_TownEncounterBeforeQuest);
    if (bAfterQuest) Tags.AddTag(RunPveDifficulty::GetSelectedTag(State, CompletedCombats - 1));
    return Tags;
}

TArray<const RunTownEncounters::FEncounter*> RunTownEncounters::FindInTown(FGameplayTag TownTag)
{
    TArray<const FEncounter*> Result;
    for (const FEncounter& Encounter : GetEncounterTable().Encounters) if (Encounter.TownTags.HasTagExact(TownTag)) Result.Add(&Encounter);
    return Result;
}

namespace RunTownEncounters
{
    static const FRunTownStory* StoryFor(const FRunTownEncounterState& State, FName Id, FGuid CharacterId, FGuid PartnerId)
    {
        return State.Stories.FindByPredicate([&](const FRunTownStory& Story)
        {
            return Story.StoryId == Id && RunTownPairs::Same(Story.CharacterId, Story.PartnerId, CharacterId, PartnerId);
        });
    }

    static bool IsEggStory(const FRunTownStory& Story);

    static bool CanAdvance(const FRunTownEncounterState& State, const FEncounter& Encounter, FGuid CharacterId, int32 Visit, FGuid PartnerId)
    {
        if (Encounter.StoryId.IsNone()) return true;
        const FRunTownStory* Story = StoryFor(State, Encounter.StoryId, CharacterId, PartnerId);
        if (!Story) return Encounter.Stage == 1;
        if (IsEggStory(*Story) && Visit > Story->Visit + 4) return false;
        return Story->End == ERunTownStoryEnd::None && Story->Visit < Visit
            && Story->Stage + 1 == Encounter.Stage
            && (Encounter.RequireIdentity.IsNone() || Story->Identity == Encounter.RequireIdentity)
            && Encounter.PreviousChoices.Contains(Story->LastChoice);
    }

    static bool CanAdvanceInParty(const FRunTownEncounterState& State, const FEncounter& Event, const FRunPartyMember& Member, const TArray<FRunPartyMember>& Party, int32 Visit)
    {
        if (!Event.bPairTarget) return CanAdvance(State, Event, Member.CharacterId, Visit, {});
        return Party.ContainsByPredicate([&](const FRunPartyMember& Other)
        {
            return CanPair(Event, Member, Other) && CanAdvance(State, Event, Member.CharacterId, Visit, Other.CharacterId);
        });
    }

    static void AdvanceStory(FRunTownEncounterState& State, const FEncounter& Encounter, const FRunTownEncounterRecord& Record, FRandomStream& Random)
    {
        if (Encounter.StoryId.IsNone()) return;
        FRunTownStory* Story = State.Stories.FindByPredicate([&](const FRunTownStory& Entry)
        {
            return Entry.StoryId == Encounter.StoryId && RunTownPairs::Same(Entry.CharacterId, Entry.PartnerId, Record.Request.CharacterId, Record.Request.PartnerId);
        });
        if (!Story)
        {
            Story = &State.Stories.AddDefaulted_GetRef();
            Story->StoryId = Encounter.StoryId;
            Story->CharacterId = Record.Request.CharacterId;
            Story->PartnerId = Record.Request.PartnerId;
            if (!Encounter.Identities.IsEmpty()) Story->Identity = Encounter.Identities[Random.RandRange(0, Encounter.Identities.Num() - 1)];
        }
        Story->Stage = Encounter.Stage;
        Story->End = ERunTownStoryEnd::None;
        Story->Visit = Record.Request.Visit;
        Story->LastChoice = Record.OptionId;
        Story->Companion = Encounter.CompanionChoices.Contains(Record.OptionId) ? Encounter.StoryId : NAME_None;
    }

    static bool HasFutureTown(const FRunTargetState& Run, const FEncounter& Event, int32 AfterVisit)
    {
        const int32 LastVisit = FMath::Min(FRunTargetState::MaxRouteNodeCount, Run.GetRouteNodeCount()) / 2;
        if (AfterVisit < 1 || AfterVisit >= LastVisit) return false;
        for (const FRunTownDefinition& Town : Run.Towns)
        {
            if (Town.Weight <= 0.f || !Event.TownTags.HasTagExact(Town.TownTag)) continue;
            if (Run.TownSelectionVersion == 0) return true;
            const bool bVisited = Run.Destinations.ContainsByPredicate([&](const FRunTownDestination& Choice) { return Choice.Selected == Town.TownTag; });
            for (int32 Visit = AfterVisit + 1; Visit <= LastVisit; ++Visit)
            {
                if (bVisited && Visit <= FRunTargetState::MaxBaseTiers) continue;
                if (Town.VisitTags.HasTagExact(RunTownLayout::GetVisitTag(Visit))) return true;
            }
        }
        return false;
    }

    static bool CanBegin(const FRunTargetState& Run, const FEncounter& Start, int32 Visit)
    {
        if (Start.StoryId.IsNone()) return true;
        bool bLinked = false;
        for (const FEncounter& Next : GetEncounterTable().Encounters)
        {
            if (Next.StoryId != Start.StoryId || Next.Stage != Start.Stage + 1) continue;
            bLinked = true;
            if (HasFutureTown(Run, Next, Visit)) return true;
        }
        return !bLinked;
    }

    static FGameplayTag EggTag()
    {
        static const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Cargo.Egg"));
        return Tag;
    }

    static bool IsEggStory(const FRunTownStory& Story)
    {
        for (const FEncounter& Start : GetEncounterTable().Encounters)
        {
            if (Start.StoryId != Story.StoryId || Start.Stage != 1) continue;
            for (const FOption& Choice : Start.Options) if (Choice.Effect == EggTag()) return true;
        }
        return false;
    }

    static ERunTownStoryEnd ResolveEnd(const URunSaveGame& Save, const FRunTownStory& Story)
    {
        const int32 Visit = RunTownServices::VisitNumber(Save.EncounterProgress.AfterCompletedNodeCount);
        if (Story.Stage < 1 || Story.Stage > GetEncounterTable().Encounters.Num()) return ERunTownStoryEnd::Unrecorded;
        bool bLinked = false;
        bool bReachable = false;
        for (const FEncounter& Event : GetEncounterTable().Encounters)
        {
            if (Event.StoryId != Story.StoryId || Event.Stage != Story.Stage + 1
                || (!Event.RequireIdentity.IsNone() && Event.RequireIdentity != Story.Identity)
                || !Event.PreviousChoices.Contains(Story.LastChoice)) continue;
            bLinked = true;
            const bool bHere = Visit > Story.Visit && Event.TownTags.HasTagExact(Save.EncounterProgress.TownTag)
                && !Save.TargetRun.IsChoosingTown();
            if (bHere || HasFutureTown(Save.TargetRun, Event, Visit))
            {
                bReachable = true;
                break;
            }
        }
        if (!bLinked) return ERunTownStoryEnd::Completed;
        if (IsEggStory(Story) && Story.Stage == 1
            && Visit > Story.Visit + 4) return ERunTownStoryEnd::Missed;
        if (!bReachable || Save.Phase == ERunPhase::Complete) return ERunTownStoryEnd::Missed;
        if (Save.Phase == ERunPhase::Defeat) return ERunTownStoryEnd::Defeat;
        return ERunTownStoryEnd::None;
    }

    void FinalizeStories(URunSaveGame& Save, bool bMissingOnly)
    {
        if (!bMissingOnly) RunTownPairs::Expire(Save);
        for (FRunTownStory& Story : Save.TargetRun.TownEncounter.Stories)
        {
            if (bMissingOnly && Story.End != ERunTownStoryEnd::Unrecorded) continue;
            Story.End = ResolveEnd(Save, Story);
            if (Story.End != ERunTownStoryEnd::None) Story.Companion = NAME_None;
            if (Story.End != ERunTownStoryEnd::None && IsEggStory(Story))
            {
                for (FRunPartyMember& Member : Save.Party)
                {
                    if (Member.CharacterId == Story.CharacterId) Member.TownGrowth.Effects.RemoveTag(EggTag());
                }
            }
        }
    }

    // Commit one draw with the arrival, before inventory changes or a quest return can alter the eligible pool.
    // 가방 변경이나 퀘스트 복귀로 후보가 달라지기 전에 마을 도착과 함께 추첨 한 건을 확정합니다.
    bool OffersTeaching(const FEncounter& Event)
    {
        if (Event.Options.IsEmpty()) return false;
        const RunTownEffects::FRule* Rule = RunTownEffects::Find(Event.Options[0].Effect);
        return Rule && Rule->IsTeaching();
    }

    TArray<FName> DrawTeachings(const URunSaveGame& Save, FGameplayTag Town, int32 Visit)
    {
        for (const FEncounter* Event : FindInTown(Town))
        {
            if (!OffersTeaching(*Event)) continue;
            TArray<FGameplayTagWeightedCandidate> Candidates;
            for (const FOption& Option : Event->Options)
            {
                FGameplayTagWeightedCandidate& Candidate = Candidates.AddDefaulted_GetRef();
                Candidate.Tags.AddTag(Option.Effect);
                Candidate.BaseWeight = Option.Weight;
            }
            FRunTownEncounterCommand Seed;
            Seed.Visit = Visit;
            Seed.EncounterId = Event->Id;
            FRandomStream Random = MakeUseStream(Save, Seed);
            const FGameplayTag Root = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Teaching"));
            TArray<int32> Picks;
            if (!GameplayTagCandidateSelection::Select(Candidates, FGameplayTagQuery::MakeQuery_MatchTag(Root), 3, false, Random, Picks)) return {};
            TArray<FName> Names;
            for (int32 Pick : Picks) Names.Add(Event->Options[Pick].Id);
            return Names;
        }
        return {};
    }

    const TArray<FName>* TeachingChoices(const FRunTownEncounterState& State, int32 Visit)
    {
        const FRunTownStoryDraw* Draw = State.Draws.FindByPredicate([Visit](const FRunTownStoryDraw& Entry) { return Entry.Visit == Visit; });
        return Draw ? &Draw->TeachingChoices : nullptr;
    }

    void PrepareDraw(URunSaveGame& Save)
    {
        if (!Save.TargetRun.IsTownRun() || !Save.EncounterProgress.IsTownVisit()
            || Save.Phase != ERunPhase::EncounterChoice) return;
        RunTownRituals::Prepare(Save);
        RunRobots::Prepare(Save, Save.EncounterProgress.TownTag, RunTownServices::VisitNumber(Save.EncounterProgress.AfterCompletedNodeCount));
        const FGameplayTag Town = Save.EncounterProgress.TownTag;
        const int32 Visit = RunTownServices::VisitNumber(Save.EncounterProgress.AfterCompletedNodeCount);
        FRunTownEncounterState& State = Save.TargetRun.TownEncounter;
        if (State.Draws.ContainsByPredicate([Visit](const FRunTownStoryDraw& Entry) { return Entry.Visit == Visit; })) return;
        const FGameplayTagContainer Situation = MakeSituation(Save.TargetRun, Town, Save.EncounterProgress.AfterCompletedNodeCount);
        TArray<FGameplayTagWeightedCandidate> Pool;
        TArray<FName> Ids;
        bool bHasWandering = false;
        for (const FEncounter* Encounter : FindInTown(Town))
        {
            if (Encounter->Kind != TAG_TownEncounterWandering || Encounter->DrawWeight <= 0.f) continue;
            bHasWandering = true;
            if (!CanBegin(Save.TargetRun, *Encounter, Visit)) continue;
            if (!MatchesEncounterQuery(Encounter->SituationQuery, Situation) || !MeetsConditions(*Encounter, Save.Party)) continue;
            const bool bEligible = Save.Party.ContainsByPredicate([&](const FRunPartyMember& Member)
            {
                return Member.bCreated && (State.bPerCharacter || Member.bPlayerControlled)
                    && Member.CurrentHP != 0.f && CanTarget(*Encounter, Member)
                    && CanAdvanceInParty(State, *Encounter, Member, Save.Party, Visit);
            });
            if (!bEligible) continue;
            Ids.Add(Encounter->Id);
            FGameplayTagWeightedCandidate& Candidate = Pool.AddDefaulted_GetRef();
            Candidate.Tags = Encounter->TownTags;
            Candidate.BaseWeight = Encounter->DrawWeight;
        }
        TArray<FName> Choices = DrawTeachings(Save, Town, Visit);
        if (!bHasWandering && Choices.IsEmpty()) return;
        FRunTownStoryDraw& Entry = State.Draws.AddDefaulted_GetRef();
        Entry.Visit = Visit;
        Entry.TownTag = Town;
        Entry.TeachingChoices = MoveTemp(Choices);
        if (Ids.IsEmpty()) return;
        FRunTownEncounterCommand Seed;
        Seed.Visit = Visit;
        Seed.EncounterId = Town.GetTagName();
        FRandomStream Random = MakeUseStream(Save, Seed);
        TArray<int32> Picks;
        if (GameplayTagCandidateSelection::Select(Pool, FGameplayTagQuery::MakeQuery_MatchTag(Town), 1, false, Random, Picks) && Picks.Num() == 1) Entry.EncounterId = Ids[Picks[0]];
    }
}

TArray<const RunTownEncounters::FEncounter*> RunTownEncounters::FindPresent(const FGameplayTagContainer& Situation, const TArray<FRunPartyMember>& Party, const FRunTownEncounterState& State, int32 Visit)
{
    TArray<const FEncounter*> Result;
    for (const FEncounter& Encounter : GetEncounterTable().Encounters)
    {
        // A used encounter stays listed so its result can still be read after the conditions change.
        // 이용한 인카운터는 조건이 바뀐 뒤에도 결과를 볼 수 있도록 목록에 남깁니다.
        const bool bUsed = State.Records.ContainsByPredicate([&](const FRunTownEncounterRecord& Record) { return Record.Request.Visit == Visit && Record.Request.EncounterId == Encounter.Id; });
        if (bUsed || IsOffered(Encounter, Situation, Party, State, Visit)) Result.Add(&Encounter);
    }
    return Result;
}

bool RunTownEncounters::IsClosedSlot(const FRunEncounterOffer& Offer)
{
    return Offer.GetResolvedTag().MatchesTag(FRunEncounterOffer::GetConsumableShopTag());
}

bool RunTownEncounters::CanTarget(const FEncounter& Encounter, const FRunPartyMember& Member)
{
    return Encounter.TargetQuery.IsEmpty() || Encounter.TargetQuery.Matches(GetEncounterTags(Member));
}

bool RunTownEncounters::CanPair(const FEncounter& Encounter, const FRunPartyMember& A, const FRunPartyMember& B)
{
    if (!A.bCreated || !B.bCreated || A.CharacterId == B.CharacterId
        || A.CurrentHP <= 0.f || B.CurrentHP <= 0.f
        || !CanTarget(Encounter, A) || !CanTarget(Encounter, B)) return false;
    return Encounter.BondQueries.IsEmpty() || (A.TownGrowth.Bond > 0 && A.TownGrowth.Bond == B.TownGrowth.Bond
        && AssignEncounterPeople(Encounter.BondQueries, {GetEncounterTags(A), GetEncounterTags(B)}));
}

bool RunTownEncounters::MeetsConditions(const FEncounter& Encounter, const TArray<FRunPartyMember>& Party)
{
    FGameplayTagContainer Owned;
    TArray<FGameplayTagContainer> People;
    TArray<int32> Bonds;
    bool bTarget = false;
    for (const FRunPartyMember& Member : Party)
    {
        if (!Member.bCreated) continue;
        const FGameplayTagContainer& Tags = People.Add_GetRef(GetEncounterTags(Member));
        Bonds.Add(Member.TownGrowth.Bond);
        Owned.AppendTags(Tags);
        bTarget |= MatchesEncounterQuery(Encounter.TargetQuery, Tags);
    }
    if (!bTarget || !MatchesEncounterQuery(Encounter.PartyQuery, Owned)
        || !AssignEncounterPeople(Encounter.MemberQueries, People)) return false;
    if (Encounter.BondQueries.IsEmpty()) return true;
    for (int32 First = 0; First < People.Num(); ++First)
    {
        for (int32 Second = First + 1; Second < People.Num(); ++Second)
        {
            if (Bonds[First] != 0 && Bonds[First] == Bonds[Second] && AssignEncounterPeople(Encounter.BondQueries, {People[First], People[Second]})) return true;
        }
    }
    return false;
}

bool RunTownEncounters::MeetsTiming(const FEncounter& Encounter, const FGameplayTagContainer& Situation)
{
    return Encounter.Timings.IsEmpty() || Encounter.Timings.HasAnyExact(Situation);
}

bool RunTownEncounters::IsOffered(const FEncounter& Encounter, const FGameplayTagContainer& Situation, const TArray<FRunPartyMember>& Party, const FRunTownEncounterState& State, int32 Visit)
{
    if (Encounter.Mode == EMode::Soul && State.Souls.IsEmpty()) return false;
    const FGameplayTag Robot = Encounter.Options.IsEmpty() ? FGameplayTag() : Encounter.Options[0].Robot;
    if (Robot.IsValid() && !RunRobots::Offered(State.Robot, Robot)) return false;
    if (Encounter.Mode != EMode::Soul && !RunTownContracts::FollowsParty(Encounter.Mode)
        && !RunRobots::Repair(Robot)
        && !MatchesEncounterQuery(Encounter.SituationQuery, Situation)) return false;
    if (!MeetsConditions(Encounter, Party) || !RunTownContracts::Offered(Encounter.Mode, State, Visit)) return false;
    if (Encounter.Kind == TAG_TownEncounterWandering)
    {
        const FRunTownStoryDraw* Draw = State.Draws.FindByPredicate([Visit](const FRunTownStoryDraw& Entry) { return Entry.Visit == Visit; });
        if (!Draw || Draw->EncounterId != Encounter.Id
            || !Situation.HasTagExact(Draw->TownTag)) return false;
    }
    if (Encounter.StoryId.IsNone()) return true;
    return Party.ContainsByPredicate([&](const FRunPartyMember& Member)
    {
        return Member.bCreated && (State.bPerCharacter || Member.bPlayerControlled)
            && CanTarget(Encounter, Member) && CanAdvanceInParty(State, Encounter, Member, Party, Visit);
    });
}

int32 RunTownEncounters::GetUses(const FRunTownEncounterState& State, const FEncounter& Encounter, const FGuid& CharacterId, int32 Visit, FGuid PartnerId)
{
    int32 Total = 0;
    for (const FRunTownEncounterRecord& Record : State.Records)
    {
        if (Record.Request.EncounterId != Encounter.Id || (Visit != 0 && Record.Request.Visit != Visit)) continue;
        if (Encounter.Options.ContainsByPredicate([](const FOption& Option) { return Option.Companion.IsValid(); })) ++Total;
        else if (Encounter.bPairTarget)
        {
            if (Encounter.StoryId.IsNone() || RunTownPairs::Same(Record.Request.CharacterId, Record.Request.PartnerId, CharacterId, PartnerId)) ++Total;
        }
        else if ((!State.bPerCharacter && (Encounter.bPartyTarget || (Encounter.Mode != EMode::Fair && RunTownRituals::IsRitual(Encounter.Mode))))
            || Encounter.Mode == EMode::DragonTrial || Encounter.Mode == EMode::NoonDuel
            || Record.Request.CharacterId == CharacterId) ++Total;
    }
    return Total;
}

bool RunTownEncounters::IsClosedByGroup(const FRunTownEncounterState& State, const FEncounter& Encounter, const FGuid& CharacterId, int32 Visit)
{
    if (Encounter.Group.IsNone()) return false;
    return State.Records.ContainsByPredicate([&](const FRunTownEncounterRecord& Record)
    {
        if (Record.Request.Visit != Visit || Record.Request.EncounterId == Encounter.Id) return false;
        const FEncounter* Other = Find(Record.Request.EncounterId);
        return Other && Other->Group == Encounter.Group && ((!State.bPerCharacter && (Encounter.bPartyTarget || Other->bPartyTarget)) || Record.Request.CharacterId == CharacterId);
    });
}

int32 RunTownEncounters::GetRemaining(const FRunTownEncounterState& State, const FEncounter& Encounter, const FGuid& CharacterId, int32 Visit, FGuid PartnerId)
{
    if (!CanAdvance(State, Encounter, CharacterId, Visit, PartnerId) || IsClosedByGroup(State, Encounter, CharacterId, Visit)) return 0;
    if (Encounter.Mode == EMode::GiantFeast && RunGeneralEvents::Finished(State, Encounter.Id, CharacterId, Visit)) return 0;
    if (Encounter.Mode == EMode::Fair && RunTownFair::Finished(State, Encounter.Id, CharacterId, Visit)) return 0;
    if (RunTownEarlyEvents::Finished(State, Encounter, CharacterId, Visit)) return 0;
    if (RunFixedEvents::IsBell(Encounter)) return RunFixedEvents::Finished(State, Encounter, CharacterId, Visit) ? 0 : 1;
    if (RunTownMiddleEvents::Finished(State, Encounter, CharacterId, Visit)) return 0;
    int32 Remaining = (Encounter.Uses == 0 ? MAX_int32 : Encounter.Uses) - GetUses(State, Encounter, CharacterId, Visit, PartnerId);
    if (Encounter.RunUses > 0) Remaining = FMath::Min(Remaining, Encounter.RunUses - GetUses(State, Encounter, CharacterId, 0, PartnerId));
    return FMath::Max(0, Remaining);
}

FRunTownEncounterView RunTownEncounters::MakeView(const FRunTownEncounterState& State, const FEncounter& Encounter, const FGuid& CharacterId, int32 Visit, const FGameplayTagContainer& Situation)
{
    FRunTownEncounterView View;
    View.bClosedByTiming = !MeetsTiming(Encounter, Situation);
    View.EncounterId = Encounter.Id;
    if (OffersTeaching(Encounter))
    {
        if (const TArray<FName>* Choices = TeachingChoices(State, Visit)) View.VisibleOptions = *Choices;
    }
    if (!Encounter.Options.IsEmpty() && Encounter.Options[0].Robot.IsValid())
    {
        View.bReplacingRobot = State.Robot.Body.Role.IsValid();
        for (const auto& Option : Encounter.Options)
        {
            View.RobotCosts.Add(RunRobots::Allowed(State.Robot, CharacterId, Option.Robot) ? RunRobots::Cost(State.Robot, CharacterId, Option.Robot) : INDEX_NONE);
        }
    }
    View.Uses = GetUses(State, Encounter, CharacterId, Visit);
    View.Remaining = GetRemaining(State, Encounter, CharacterId, Visit);
    View.bClosedByGroup = IsClosedByGroup(State, Encounter, CharacterId, Visit);
    const int32 Last = State.Records.FindLastByPredicate([&](const FRunTownEncounterRecord& Record)
    {
        return Record.Request.EncounterId == Encounter.Id && Record.Request.Visit == Visit
            && (Record.Request.CharacterId == CharacterId || (Encounter.bPairTarget && Record.Request.PartnerId == CharacterId));
    });
    if (Last != INDEX_NONE) View.Last = State.Records[Last];
    RunTownContracts::FillView(View, State, CharacterId, Encounter.Mode, Visit);
    return View;
}

RunTownEncounters::FStats RunTownEncounters::Preview(const FRunPartyMember& Member, const FOption& Option, const FStats& Current)
{
    FStats Result = Current;
    const FRunItemStatBonus Worn = RunEquipmentRules::StatBonuses(Member);
    const float Percent = FMath::Max(0.1f, 1.f + Worn.MaxHPPercent / 100.f);
    float LostMP = 0.f;
    if (Option.Effect.IsValid())
    {
        // Equipment the new class cannot wear takes its bonuses along to the bag.
        // 새 전직이 착용할 수 없는 장비는 능력치 보너스와 함께 가방으로 옮겨집니다.
        FRunPartyMember After = Member;
        After.TownGrowth.Effects.AddTag(Option.Effect);
        FText Error;
        if (RunEquipmentRules::StowDisallowed(After, Error))
        {
            const FRunItemStatBonus Kept = RunEquipmentRules::StatBonuses(After);
            const RunTownEffects::FRule Town = RunTownEffects::Combine(Member.TownGrowth.Effects);
            const float KeptPercent = FMath::Max(0.1f, 1.f + Kept.MaxHPPercent / 100.f);
            Result.MaxHP = (Current.MaxHP / Town.MaxHPScale / Percent - Worn.MaxHP + Kept.MaxHP) * KeptPercent * Town.MaxHPScale;
            Result.Strength += (Kept.Strength - Worn.Strength) * Town.StatScale;
            Result.Agility += (Kept.Agility - Worn.Agility) * Town.StatScale;
            Result.Intelligence += (Kept.Intelligence - Worn.Intelligence) * Town.StatScale;
            LostMP = Worn.MaxMP - Kept.MaxMP;
        }
    }
    Result.MaxHP = FMath::RoundToFloat(Result.MaxHP + Option.MaxHP * Percent * RunTownEffects::Combine(Member.TownGrowth.Effects).MaxHPScale);
    Result.Strength = FMath::Max(0.f, Result.Strength + Option.Strength);
    Result.Agility = FMath::Max(1.f, Result.Agility + Option.Agility);
    if (Option.Intelligence != 0) Result.Intelligence = FMath::Max(FMath::Min(1.f, Current.Intelligence), Current.Intelligence + Option.Intelligence);
    if (Option.Effect.IsValid() && !Member.TownGrowth.Effects.HasTagExact(Option.Effect)) RunTownEffects::ApplyFinalStats(FGameplayTagContainer(Option.Effect), Result.MaxHP, Result.Strength, Result.Agility, Result.Intelligence);
    Result.HP = Current.MaxHP > 0.f && Option.MaxHP == 0 ? Current.HP * Result.MaxHP / Current.MaxHP : Current.HP + Result.MaxHP - Current.MaxHP;
    Result.MaxMP = FMath::Max(0.f, Current.MaxMP - LostMP + RunRecoveryRules::GetMaxMPValue(Result.Intelligence) - RunRecoveryRules::GetMaxMPValue(Current.Intelligence));
    return Result;
}

int32 RunTownEncounters::SpringRecoveryPercent(int32 Gold, int32 Interval)
{
    // Upgrade the lowest remaining outcome first. A given roll never gets worse with a higher payment.
    // 낮은 회복량부터 완전 회복으로 옮겨 같은 추첨에서 지불액이 늘어도 결과가 나빠지지 않습니다.
    if (Interval < Gold || Interval == 9) return 100;
    if (Interval < 4) return 0;
    return Interval < 7 ? 25 : 50;
}

bool RunTownEncounters::CanUseSpring(const FRunPartyMember& Member, float MaxHP, float MaxMP)
{
    if (Member.CurrentHP <= 0.f) return false;
    if (Member.CurrentMP < MaxMP) return true;
    return RunTownEffects::CanRestoreHP(Member) && Member.CurrentHP < RunTownEffects::RecoveryLimit(Member, MaxHP);
}

bool RunTownEncounters::Validate(const URunSaveGame& Save, FText& OutError)
{
    OutError = FText::FromString(TEXT("저장한 마을 인카운터 기록이 올바르지 않습니다."));
    const FRunTownEncounterState& State = Save.TargetRun.TownEncounter;
    for (const FRunPartyMember& Member : Save.Party)
    {
        if (!RunTownEffects::Validate(Member.TownGrowth)) return false;
        const FRunTownGrowth Empty;
        const bool bEmpty = !Member.TownGrowth.HasStats() && Member.TownGrowth.OpeningPoison == 0 && Member.TownGrowth.Effects.IsEmpty() && Member.TownGrowth.Bond == 0;
        if (!bEmpty && (!Member.bCreated || !Save.TargetRun.IsTownRun())) return false;
        int32 Tied = 0;
        for (const FRunPartyMember& Other : Save.Party) Tied += Other.TownGrowth.Bond == Member.TownGrowth.Bond ? 1 : 0;
        if (Member.TownGrowth.Bond != 0 && Tied != 2) return false;
    }
    if (!Save.TargetRun.IsTownRun() && (!State.Records.IsEmpty()
        || !State.Draws.IsEmpty() || !State.Stories.IsEmpty())) return false;
    const int32 CurrentVisit = RunTownServices::VisitNumber(Save.CompletedNodes.Num());
    const auto VisitedTown = [&Save, CurrentVisit](int32 Visit)
    {
        const int32 Arrived = RunTownServices::VisitNumber(Save.EncounterProgress.AfterCompletedNodeCount);
        if (!FMath::IsWithinInclusive(Visit, 1, FMath::Min(Arrived, CurrentVisit)) || Visit > FRunTargetState::MaxRouteNodeCount / 2) return FGameplayTag();
        const FRunTownDefinition* Town = RunTownLayout::SelectTown(Save.TargetRun, (Visit - 1) * 2);
        return Town ? Town->TownTag : FGameplayTag();
    };
    const auto Exists = [&Save](const FGuid& Id) { return Id.IsValid() && Save.Party.ContainsByPredicate([&Id](const FRunPartyMember& Member) { return Member.bCreated && Member.CharacterId == Id; }); };
    TSet<FGuid> Requests;
    TSet<int32> DrawnVisits;
    for (const FRunTownStoryDraw& Draw : State.Draws)
    {
        if (!Draw.TownTag.IsValid() || !FMath::IsWithinInclusive(Draw.Visit, 1, CurrentVisit)
            || DrawnVisits.Contains(Draw.Visit) || VisitedTown(Draw.Visit) != Draw.TownTag) return false;
        if (Draw.TeachingChoices != DrawTeachings(Save, Draw.TownTag, Draw.Visit)) return false;
        DrawnVisits.Add(Draw.Visit);
        if (Draw.EncounterId.IsNone()) continue;
        const FEncounter* Event = Find(Draw.EncounterId);
        if (!Event || Event->Kind != TAG_TownEncounterWandering
            || !Event->TownTags.HasTagExact(Draw.TownTag)) return false;
    }
    TSet<FGuid> CarryingEgg;
    TMap<FGuid, FGameplayTag> Hatched;
    const FGameplayTag HatchlingRoot = FGameplayTag::RequestGameplayTag(TEXT("Town.Effect.Hatchling"));
    TSet<TTuple<FGuid, FGuid, FName>> Seen;
    for (const FRunTownStory& Story : State.Stories)
    {
        const auto Key = MakeTuple(FMath::Min(Story.CharacterId, Story.PartnerId), FMath::Max(Story.CharacterId, Story.PartnerId), Story.StoryId);
        if (!Exists(Story.CharacterId) || Seen.Contains(Key)
            || (Story.PartnerId.IsValid() && (!Exists(Story.PartnerId) || Story.PartnerId == Story.CharacterId))
            || Story.StoryId.IsNone() || Story.Stage < 1) return false;
        Seen.Add(Key);
        FRunTownStory Replayed;
        Replayed.StoryId = Story.StoryId;
        Replayed.Identity = Story.Identity;
        for (const FRunTownEncounterRecord& History : State.Records)
        {
            if (!RunTownPairs::Same(History.Request.CharacterId, History.Request.PartnerId, Story.CharacterId, Story.PartnerId)) continue;
            const FEncounter* Event = Find(History.Request.EncounterId);
            if (!Event || Event->StoryId != Story.StoryId) continue;
            if (Event->Stage != Replayed.Stage + 1 || History.Request.Visit <= Replayed.Visit
                || !Event->FindOption(History.OptionId) || History.Request.OptionId != History.OptionId
                || !Event->TownTags.HasTagExact(VisitedTown(History.Request.Visit))) return false;
            if (Event->Stage == 1)
            {
                const FName Identity = Event->Identities.IsEmpty() ? NAME_None : Event->Identities[MakeUseStream(Save, History.Request).RandRange(0, Event->Identities.Num() - 1)];
                if (Identity != Story.Identity) return false;
                if (!State.Draws.ContainsByPredicate([&](const FRunTownStoryDraw& Draw) { return Draw.Visit == History.Request.Visit && Draw.EncounterId == Event->Id; })) return false;
            }
            else if (!Event->PreviousChoices.Contains(Replayed.LastChoice) || (!Event->RequireIdentity.IsNone() && Event->RequireIdentity != Story.Identity)) return false;
            if (IsEggStory(Story) && Event->Stage == 2)
            {
                if (History.Request.Visit > Replayed.Visit + 4) return false;
                const FGameplayTag Reward = Event->FindOption(History.OptionId)->Effect;
                if (Reward.MatchesTag(HatchlingRoot)) Hatched.Add(Story.CharacterId, Reward);
            }
            Replayed.Stage = Event->Stage;
            Replayed.Visit = History.Request.Visit;
            Replayed.LastChoice = History.OptionId;
            Replayed.Companion = Event->CompanionChoices.Contains(History.OptionId) ? Event->StoryId : NAME_None;
        }
        Replayed.End = ResolveEnd(Save, Replayed);
        if (IsEggStory(Story) && Replayed.End == ERunTownStoryEnd::None) CarryingEgg.Add(Story.CharacterId);
        if (Replayed.End != ERunTownStoryEnd::None) Replayed.Companion = NAME_None;
        if (Story.Stage != Replayed.Stage || Story.Visit != Replayed.Visit
            || Story.End != Replayed.End
            || Story.LastChoice != Replayed.LastChoice || Story.Companion != Replayed.Companion) return false;
    }
    for (const FRunPartyMember& Member : Save.Party)
    {
        const auto& Effects = Member.TownGrowth.Effects;
        if (Effects.HasTagExact(EggTag()) != CarryingEgg.Contains(Member.CharacterId)) return false;
        const FGameplayTagContainer Pets = Effects.Filter(FGameplayTagContainer(HatchlingRoot));
        if (Pets.Num() > 1 || Pets.First() != Hatched.FindRef(Member.CharacterId)) return false;
    }
    TSet<FGuid> Consumed;
    TSet<FGuid> Pending;
    TMap<TTuple<FGuid, FName, int32>, int32> Orders;
    for (const FRunTownEncounterRecord& Record : State.Records)
    {
        const auto& Order = Record.Request;
        const FEncounter* Event = Find(Order.EncounterId);
        if (Event)
        {
            if (OffersTeaching(*Event))
            {
                const TArray<FName>* Choices = TeachingChoices(State, Order.Visit);
                if (!Choices || !Choices->Contains(Record.OptionId)
                    || Record.OptionId != Order.OptionId) return false;
            }
            if (!Event->StoryId.IsNone() && (Event->bPairTarget != Order.PartnerId.IsValid()
                || !StoryFor(State, Event->StoryId, Order.CharacterId, Order.PartnerId))) return false;
            if (Event->Mode == EMode::Fair)
            {
                int32& Count = Orders.FindOrAdd(MakeTuple(Order.CharacterId, Order.EncounterId, Order.Visit));
                const auto* Pick = Event->FindOption(Record.OptionId);
                if (Count != Order.ExpectedUses || Count >= Event->Uses
                    || !Event->TownTags.HasTagExact(VisitedTown(Order.Visit))
                    || !Pick || !RunTownFair::Valid(*Pick, Record)) return false;
                Count = Record.bFairContinue ? Count + 1 : Event->Uses;
            }
            if (RunTownEarlyEvents::Handles(*Event))
            {
                int32& Count = Orders.FindOrAdd(MakeTuple(Order.CharacterId, Order.EncounterId, Order.Visit));
                if (Count >= Event->Uses || Count != Order.ExpectedUses
                    || !Event->TownTags.HasTagExact(VisitedTown(Order.Visit))
                    || !RunTownEarlyEvents::Validate(Save, *Event, Record)) return false;
                Count = RunTownEarlyEvents::Waiting(*Event->FindOption(Record.OptionId)) ? Count + 1 : Event->Uses;
                for (const FGuid& Material : Order.Materials)
                {
                    if (Consumed.Contains(Material)) return false;
                    Consumed.Add(Material);
                }
            }
            else if (!Record.EarlyGoods.IsEmpty() || Record.bEarlySpent) return false;
            if (RunGeneralEvents::Handles(Event->Mode))
            {
                int32& Count = Orders.FindOrAdd(MakeTuple(Order.CharacterId, Order.EncounterId, Order.Visit));
                if (Count >= Event->Uses || Order.ExpectedUses != Count
                    || !Event->TownTags.HasTagExact(VisitedTown(Order.Visit))
                    || !RunGeneralEvents::ValidReceipt(Record, Event->Mode, MakeUseStream(Save, Order))) return false;
                Count = Record.bFailedChoice || Order.OptionId == TEXT("Stop") ? Event->Uses : Count + 1;
            }
            if (RunTownMiddleEvents::Handles(*Event))
            {
                int32& Count = Orders.FindOrAdd(MakeTuple(Order.CharacterId, Order.EncounterId, Order.Visit));
                if (Count >= Event->Uses || Order.ExpectedUses != Count++
                    || !Event->TownTags.HasTagExact(VisitedTown(Order.Visit))
                    || !Event->FindOption(Record.OptionId)) return false;
            }
            if (RunFixedEvents::Handles(*Event))
            {
                int32& Count = Orders.FindOrAdd(MakeTuple(Order.CharacterId, Order.EncounterId, Order.Visit));
                if (Count == INDEX_NONE || Order.ExpectedUses != Count
                    || !Event->TownTags.HasTagExact(VisitedTown(Order.Visit))
                    || !RunFixedEvents::ValidReceipt(Save, *Event, Record)) return false;
                Count = RunFixedEvents::IsReplay(*Event, Record.OptionId) ? Count + 1 : INDEX_NONE;
            }
            else if (!Record.FixedPrize.IsNone() || Record.RestVisit != 0) return false;
            if (Event->Mode == EMode::Forge || Event->Mode == EMode::Exchange)
            {
                int32& Count = Orders.FindOrAdd(MakeTuple(Order.CharacterId, Order.EncounterId, Order.Visit));
                if (Order.ExpectedUses != Count || (Event->Uses > 0 && Count >= Event->Uses)
                    || Pending.Contains(Order.CharacterId)
                    || !RunWorkshop::Validate(Save, Record, *Event, MakeUseStream(Save, Order))) return false;
                ++Count;
                if (RunWorkshop::IsPending(Record)) Pending.Add(Order.CharacterId);
                for (const FGuid& Material : Order.Materials)
                {
                    if (!Material.IsValid() || Consumed.Contains(Material)) return false;
                    Consumed.Add(Material);
                }
                if (Record.WorkshopClaim.RequestId.IsValid())
                {
                    if (Requests.Contains(Record.WorkshopClaim.RequestId)) return false;
                    Requests.Add(Record.WorkshopClaim.RequestId);
                }
            }
            if (Event->Mode == EMode::Spring)
            {
                const FOption* Choice = Event->FindOption(Record.OptionId);
                if (!Choice || Record.Request.OptionId != Record.OptionId
                    || Record.Gold != Choice->Gold || Record.Request.ExpectedUses != 0
                    || GetUses(State, *Event, Record.Request.CharacterId, Record.Request.Visit) != 1) return false;
                const int32 Interval = MakeUseStream(Save, Record.Request).RandRange(0, 9);
                if (Record.RecoveryPercent != SpringRecoveryPercent(-Choice->Gold, Interval)) return false;
            }
        }
        const bool bWorkshop = Event && (Event->Mode == EMode::Forge || Event->Mode == EMode::Exchange
            || Event->Mode == EMode::Inscribe || Event->Mode == EMode::Repay
            || Event->Mode == EMode::LakeWeapon || Event->Mode == EMode::Weave);
        if (!bWorkshop && !(Event && RunTownEarlyEvents::Handles(*Event)) && (!Order.Materials.IsEmpty() || !Record.WorkshopChoices.IsEmpty()
            || Record.WorkshopClaim.RequestId.IsValid())) return false;
        bool bRepeated = false;
        Requests.Add(Record.Request.RequestId, &bRepeated);
        if (bRepeated || !Record.Request.RequestId.IsValid()
            || Record.Request.EncounterId.IsNone() || Record.OptionId.IsNone()
            || !FMath::IsWithinInclusive(Record.Request.Visit, 1, CurrentVisit)
            || !FMath::IsWithinInclusive(Record.Roll, 0, DiceFaces)
            || !Exists(Record.Request.CharacterId)) return false;
    }
    if (!RunTownMiddleEvents::Validate(Save)) return false;
    if (!RunTownPairs::Validate(Save, Requests) || !RunInscription::Validate(Save)
        || !RunTownRituals::Validate(Save) || !RunTownContracts::Validate(Save)
        || !RunCompanions::Validate(Save) || !RunDragonTrial::Validate(Save)
        || !RunNoonDuel::Validate(Save) || !RunRobots::Validate(Save) || !RunGeneralEvents::Validate(Save)) return false;
    if (!Consumed.IsEmpty())
    {
        for (const FRunPartyMember& Member : Save.Party)
        {
            for (const FRunItemDefinition& Item : Member.Items) if (Consumed.Contains(Item.ItemInstanceId)) return false;
        }
    }
    OutError = FText::GetEmpty();
    return true;
}

TArray<RunTownEncounters::FFixedShortage> RunTownEncounters::FindFixedShortages(TConstArrayView<FRunTownDefinition> ActiveTowns)
{
    const UProjectATownSettings* Settings = GetDefault<UProjectATownSettings>();
    TArray<FFixedShortage> Result;
    TSet<FGameplayTag> Checked;
    for (const FRunTownDefinition& Town : ActiveTowns)
    {
        bool bRepeated = false;
        Checked.Add(Town.TownTag, &bRepeated);
        if (bRepeated) continue;
        TSet<FName> Ids;
        for (const FEncounter* Encounter : FindInTown(Town.TownTag)) if (Encounter->Kind == TAG_TownEncounterFixed) Ids.Add(Encounter->Id);
        for (const FTownFacilityEncounter& Facility : Settings->FacilityEncounters) if (Facility.TownTag == Town.TownTag) Ids.Add(Facility.EncounterId);
        if (Ids.Num() < Settings->MinimumFixedEncounters) Result.Add({Town.TownTag, Town.TownName, Ids.Num(), Settings->MinimumFixedEncounters - Ids.Num()});
    }
    return Result;
}

#if WITH_DEV_AUTOMATION_TESTS
RunTownEncounters::FScopedTestTables::FScopedTestTables(FString EncounterCsv, FString OptionCsv, FString StoryCsv)
{
    check(!TestEncounterTable);
    TestEncounterTable = MakeUnique<FEncounterTable>(MoveTemp(EncounterCsv), MoveTemp(OptionCsv));
    if (!StoryCsv.IsEmpty()) TestEncounterTable->LoadStories(MoveTemp(StoryCsv));
}

RunTownEncounters::FScopedTestTables::~FScopedTestTables()
{
    TestEncounterTable.Reset();
}
#endif

bool URunStateSubsystem::UseTownEncounter(const FRunAccountId& AccountId, const FRunTownEncounterCommand& Command, FText& OutError)
{
    using namespace RunTownEncounters;
    const FPersonalScope Personal(*this, Command.CharacterId);
    OutError = FText::FromString(TEXT("요청 정보를 확인할 수 없습니다."));
    if (!Command.RequestId.IsValid()) return false;
    if (!TargetRun.TownEncounter.PairConsents.IsEmpty())
    {
        const bool bOwns = PartyMembers.ContainsByPredicate([&](const FRunPartyMember& Member) { return Member.CharacterId == Command.CharacterId && Member.OwnerAccountId == AccountId; });
        const auto Previous = RunTownPairs::Replay(TargetRun.TownEncounter, Command, bOwns ? Command.CharacterId : FGuid());
        if (Previous.IsSet())
        {
            if (Previous.GetValue()) OutError = FText::GetEmpty();
            return Previous.GetValue();
        }
    }
    if (const FRunTownEncounterRecord* Done = TargetRun.TownEncounter.Records.FindByPredicate([&Command](const FRunTownEncounterRecord& Record)
    {
        return Record.Request.RequestId == Command.RequestId || Record.WorkshopClaim.RequestId == Command.RequestId;
    }))
    {
        // The result is already saved, so the same request succeeds again without changing anything.
        // 결과를 이미 저장했으므로 같은 요청은 아무것도 바꾸지 않고 다시 성공합니다.
        const bool bOwned = PartyMembers.ContainsByPredicate([&](const FRunPartyMember& Member) { return Member.CharacterId == Command.CharacterId && Member.OwnerAccountId == AccountId; });
        if (!bOwned || (!(Done->Request == Command) && !(Done->WorkshopClaim == Command))) return false;
        OutError = FText::GetEmpty();
        return true;
    }
    OutError = FText::FromString(TEXT("현재 마을에서만 이용할 수 있습니다."));
    if (!IsTargetRun() || Phase != ERunPhase::EncounterChoice
        || !EncounterProgress.IsTownVisit()
        || !RunTownLayout::MatchesVisit(TargetRun, CompletedNodes.Num(), EncounterProgress)) return false;
    if (!CanChangeEquipment(AccountId, Command.CharacterId, OutError)) return false;
    TStrongObjectPtr<URunSaveGame> Save(CreateSaveData());
    return ApplyTownEncounter(*Save, AccountId, Command, OutError) && CommitSaveCandidate(Save.Get(), OutError);
}

bool URunStateSubsystem::ApplyTownEncounter(URunSaveGame& Save, const FRunAccountId& AccountId, const FRunTownEncounterCommand& Command, FText& OutError) const
{
    using namespace RunTownEncounters;
    const int32 Visit = RunTownServices::VisitNumber(Save.CompletedNodes.Num());
    OutError = FText::FromString(TEXT("현재 마을에서만 이용할 수 있습니다."));
    const FEncounter* Encounter = Find(Command.EncounterId);
    if (!Encounter || Command.Visit != Visit
        || (Encounter->Mode != EMode::Soul && !RunTownContracts::FollowsParty(Encounter->Mode)
            && (Encounter->Options.IsEmpty() || !RunRobots::Repair(Encounter->Options[0].Robot))
            && !Encounter->TownTags.HasTagExact(Save.EncounterProgress.TownTag))) return false;

    const TArray<FRunPartyMember>& Party = Save.Party;
    const FRunTownEncounterState& State = Save.TargetRun.TownEncounter;
    if (!Encounter->bPairTarget && Command.PartnerId.IsValid()) return false;
    if ((!Encounter->bPairTarget || !State.bPerCharacter) && (Command.PairOfferId.IsValid() || Command.bWithdrawPair)) return false;
    const int32 Used = GetUses(State, *Encounter, Command.CharacterId, Visit, Command.PartnerId);
    OutError = FText::FromString(TEXT("이 마을에서는 더 이용할 수 없습니다."));
    if (GetRemaining(State, *Encounter, Command.CharacterId, Visit, Command.PartnerId) < 1) return false;
    const FGameplayTagContainer Situation = MakeSituation(Save.TargetRun, Save.EncounterProgress.TownTag, Save.CompletedNodes.Num());
    OutError = FText::FromString(TEXT("필요한 조건을 갖추지 못했습니다."));
    if (!IsOffered(*Encounter, Situation, Party, State, Visit)) return false;
    OutError = FText::FromString(TEXT("지금은 이용할 수 있는 시점이 아닙니다."));
    if (!MeetsTiming(*Encounter, Situation)) return false;
    OutError = FText::FromString(TEXT("이용 기록이 바뀌었습니다. 다시 확인해 주세요."));
    if (Used != Command.ExpectedUses) return false;

    const FGuid TargetId = Encounter->bPartyTarget ? Command.TargetId : Command.CharacterId;
    const int32 Index = Party.IndexOfByPredicate([&TargetId](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.CharacterId == TargetId; });
    OutError = FText::FromString(TEXT("본인의 생존 캐릭터만 고를 수 있습니다."));
    if (Index == INDEX_NONE || Party[Index].OwnerAccountId != AccountId || Party[Index].CurrentHP == 0.f) return false;
    OutError = FText::FromString(TEXT("이 캐릭터는 필요한 조건을 갖추지 못했습니다."));
    if (!CanTarget(*Encounter, Party[Index])) return false;
    if (Encounter->Mode == EMode::Fair) return RunTownFair::Apply(*this, Save, Save.Party[Index], *Encounter, Command, OutError);
    if (RunTownRituals::IsRitual(Encounter->Mode)) return RunTownRituals::Apply(*this, Save, Command, Encounter->Mode, OutError);
    if (RunTownMiddleEvents::Handles(*Encounter)) return RunTownMiddleEvents::Apply(Save, Save.Party[Index], *Encounter, Command, MakeUseStream(Save, Command), OutError);
    if (RunTownEarlyEvents::Handles(*Encounter)) return RunTownEarlyEvents::Apply(Save, Save.Party[Index], *Encounter, Command, OutError);
    if (RunGeneralEvents::Handles(Encounter->Mode)) return RunGeneralEvents::Apply(Save, Save.Party[Index], Command, Encounter->Mode, MakeUseStream(Save, Command), OutError);
    if (RunTownContracts::IsContract(Encounter->Mode)) return RunTownContracts::Apply(Save, Save.Party[Index], Command, Encounter->Mode, OutError);
    if (Encounter->Mode == EMode::Inscribe) return RunInscription::Apply(Save, Save.Party[Index], Command, OutError);
    if (Encounter->Mode == EMode::Forge || Encounter->Mode == EMode::Exchange)
    {
        return RunWorkshop::Apply(Save, Save.Party[Index], Command, Encounter->Mode == EMode::Forge, MakeUseStream(Save, Command), OutError);
    }
    if (!Command.Materials.IsEmpty() || Command.WorkshopId.IsValid()
        || Command.EquipmentRevision != INDEX_NONE) return false;
    if (Encounter->Mode == EMode::Mirage) return RunMirageShop::Apply(Save, Save.Party[Index], Command, OutError);

    int32 PartnerIndex = INDEX_NONE;
    if (Encounter->bPairTarget)
    {
        PartnerIndex = Party.IndexOfByPredicate([&Command](const FRunPartyMember& Entry) { return Entry.bCreated && Entry.CharacterId == Command.PartnerId; });
        OutError = FText::FromString(TEXT("조건에 맞는 서로 다른 두 사람을 골라야 합니다."));
        if (PartnerIndex == INDEX_NONE || PartnerIndex == Index
            || (!State.bPerCharacter && Party[PartnerIndex].OwnerAccountId != AccountId)
            || (!Encounter->StoryId.IsNone() && Command.CharacterId != TargetId)
            || !CanPair(*Encounter, Party[Index], Party[PartnerIndex])) return false;
    }

    FRunPartyMember& Member = Save.Party[Index];
    if (!Encounter->StoryId.IsNone() && !State.bPerCharacter
        && !Member.bPlayerControlled) return false;
    FRandomStream Random = MakeUseStream(Save, Command);
    const FOption* Option = Encounter->Mode == EMode::Draw ? DrawOption(*Encounter, Random) : Encounter->FindOption(Command.OptionId);
    OutError = FText::FromString(TEXT("고를 수 없는 선택지입니다."));
    if (!Option) return false;
    const TArray<FName>* OfferedTeachings = OffersTeaching(*Encounter) ? TeachingChoices(State, Visit) : nullptr;
    if (OffersTeaching(*Encounter) && (!OfferedTeachings || !OfferedTeachings->Contains(Option->Id))) return false;
    if (!State.bPerCharacter && !Member.bPlayerControlled)
    {
        const RunTownEffects::FRule* Rule = RunTownEffects::Find(Option->Effect);
        if (Rule && (Rule->LessonSkill.IsValid() || Rule->IsTeaching())) return false;
    }
    OutError = FText::FromString(TEXT("이미 가진 효과는 다시 받을 수 없습니다."));
    if (Option->Effect.IsValid() && Member.TownGrowth.Effects.HasTagExact(Option->Effect)) return false;
    OutError = FText::FromString(TEXT("이미 가진 전직과 함께 가질 수 없습니다."));
    if (Option->Effect.IsValid() && !RunTownEffects::CanReceive(Member.TownGrowth.Effects, Option->Effect)) return false;
    // Each co-op participant chooses for their own character, so the limit applies to a single-player party only.
    // 협동 참가자는 각자 자기 캐릭터로 선택하므로 파티당 제한은 싱글에만 적용합니다.
    if (Option->Effect.IsValid() && !State.bPerCharacter && RunTownEffects::Find(Option->Effect)->bOnePerParty)
    {
        OutError = FText::FromString(TEXT("파티에 이미 이 효과를 가진 캐릭터가 있습니다."));
        if (Party.ContainsByPredicate([Option](const FRunPartyMember& Other) { return Other.TownGrowth.Effects.HasTagExact(Option->Effect); })) return false;
    }

    if (PartnerIndex != INDEX_NONE)
    {
        FRunPartyMember& Partner = Save.Party[PartnerIndex];
        OutError = FText::FromString(TEXT("이미 다른 사람과 이어져 있습니다."));
        if (Option->Effect.IsValid() && !RunTownEffects::CanReceive(Partner.TownGrowth.Effects, Option->Effect)) return false;
        if (State.bPerCharacter)
        {
            bool bApply = false;
            if (!RunTownPairs::Respond(Save, Command, bApply, OutError)) return false;
            if (!bApply) return true;
        }
        if (Option->Effect.IsValid())
        {
            Partner.TownGrowth.Effects.AddTag(Option->Effect);
            Partner.TownGrowth.Zone = Visit;
            Partner.TownGrowth.Bond = Member.TownGrowth.Bond = Visit;
        }
    }
    FRunTownEncounterRecord Record;
    Record.Request = Command;
    Record.OptionId = Option->Id;
    if (Option->Companion.IsValid())
    {
        const auto* Rule = RunCompanions::Find(Option->Companion);
        auto& Hire = Save.TargetRun.TownEncounter.Orc;
        OutError = FText::FromString(TEXT("현재 고용할 수 없는 용병입니다."));
        if (Hire.Role.IsValid() || !Rule || !RunCompanions::Resolve(Save.TargetRun, *Rule)) return false;
        Hire.Role = Option->Companion;
        Hire.Employer = Member.CharacterId;
        Hire.FirstCombat = Save.CompletedNodes.Num();
    }

    if (Encounter->Mode == EMode::Wager)
    {
        OutError = FText::FromString(TEXT("1G부터 보유 골드까지만 걸 수 있습니다."));
        if (Command.Wager < 1 || Command.Wager > Member.Gold) return false;
        // Every throw uses fresh entropy. Neither the wager nor earlier results change the odds.
        // 던질 때마다 새 난수를 쓰며 거는 금액이나 이전 결과는 확률에 영향을 주지 않습니다.
        Record.Roll = FRandomStream(ProjectARandom::NewSeed()).RandRange(1, DiceFaces);
        if (!AddGold(Member, Option->WinningFaces.Contains(Record.Roll) ? Command.Wager : -Command.Wager, Record, OutError)) return false;
    }

    FProfessionDefinition Before;
    if (!ResolveMemberProfession(Member, Before, OutError)) return false;
    FRunTownGrowth& Growth = Member.TownGrowth;
    Growth.Strength += Option->Strength;
    Growth.Agility += Option->Agility;
    Growth.Intelligence += Option->Intelligence;
    Growth.MaxHP += Option->MaxHP;
    Growth.OpeningPoison += Option->Poison;
    if (Option->Effect.IsValid())
    {
        if (OfferedTeachings)
        {
            if (const RunTownEffects::FRule* Previous = RunTownEffects::Teaching(Growth.Effects)) Growth.Effects.RemoveTag(Previous->Tag);
        }
        Growth.Effects.AddTag(Option->Effect);
        Growth.Zone = Visit;
        if (!RunEquipmentRules::StowDisallowed(Member, OutError)) return false;
    }
    FProfessionDefinition After;
    if (!RunTownEffects::Validate(Growth) || !ResolveMemberProfession(Member, After, OutError))
    {
        OutError = FText::FromString(TEXT("능력치가 한도를 벗어나 이용할 수 없습니다."));
        return false;
    }
    if (Member.CurrentHP > 0.f)
    {
        // Flat growth fills the added health; a multiplier keeps the current health ratio.
        // 고정 증가는 늘어난 만큼 현재 HP도 채우고 배율 효과는 현재 HP 비율을 유지합니다.
        const float HP = Option->MaxHP != 0 ? Member.CurrentHP + After.MaxHP - Before.MaxHP : Member.CurrentHP * After.MaxHP / Before.MaxHP;
        Member.CurrentHP = FMath::Clamp(HP, 1.f, After.MaxHP);
    }
    if (Member.CurrentMP > After.MaxMP) Member.CurrentMP = static_cast<float>(After.MaxMP);

    int32 Gold = Option->Gold;
    if (Option->Fixed.IsValid() && !RunFixedEvents::Apply(Save, Member, *Option, Record, OutError)) return false;
    if (Option->Robot.IsValid() && !RunRobots::Apply(Save, Member, Option->Robot, Record, Gold, OutError)) return false;
    if (Gold < 0 && Member.Gold < -Gold)
    {
        OutError = FText::FromString(TEXT("보유 골드가 부족합니다."));
        return false;
    }
    if (Encounter->Mode == EMode::Spring)
    {
        OutError = FText::FromString(TEXT("회복할 수 있는 HP나 MP가 없습니다."));
        if (!CanUseSpring(Member, After.MaxHP, After.MaxMP)) return false;
        Record.RecoveryPercent = SpringRecoveryPercent(-Gold, Random.RandRange(0, 9));
        const float Rate = Record.RecoveryPercent * 0.01f;
        const float Missing = FMath::Max(0.f, RunTownEffects::RecoveryLimit(Member, After.MaxHP) - Member.CurrentHP);
        if (RunTownEffects::CanRestoreHP(Member)) Member.CurrentHP += FMath::Min(Missing, After.MaxHP * Rate);
        Member.CurrentMP = FMath::Min<float>(After.MaxMP, Member.CurrentMP + After.MaxMP * Rate);
    }
    else if (Option->HealHP > 0 || Option->bRestoreMP)
    {
        const float HP = Option->HealHP > 0 && RunTownEffects::CanRestoreHP(Member) ? FMath::Min<float>(Option->HealHP, RunTownEffects::RecoveryLimit(Member, After.MaxHP) - Member.CurrentHP) : 0.f;
        const float MP = Option->bRestoreMP ? After.MaxMP - Member.CurrentMP : 0.f;
        if (HP <= 0.f && MP <= 0.f) Gold += UnusedRecoveryGold;
        if (HP > 0.f) Member.CurrentHP += HP;
        if (MP > 0.f) Member.CurrentMP += MP;
    }
    if (Gold != 0 && !AddGold(Member, Gold, Record, OutError)) return false;
    if (!Option->Rarities.IsEmpty() && !GrantEquipment(Save, Member, Option->Rarities, Random, Record.Item, OutError)) return false;

    TArray<FName> Offered;
    if (OfferedTeachings) Offered = *OfferedTeachings;
    else for (const FOption& Entry : Encounter->Options) Offered.Add(Entry.Id);
    RunChoiceLog::Add(Save, ERunChoiceKind::Service, Encounter->Id, TargetId, Option->Id, MoveTemp(Offered), Record.Gold);
    AdvanceStory(Save.TargetRun.TownEncounter, *Encounter, Record, Random);
    Save.TargetRun.TownEncounter.Records.Add(MoveTemp(Record));
    OutError = FText::GetEmpty();
    return true;
}
