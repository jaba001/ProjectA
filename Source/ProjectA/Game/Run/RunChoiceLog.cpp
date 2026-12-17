#include "Game/Run/RunChoiceLog.h"
#include "ProjectA.h"
#include "Game/Run/RunPveDifficulty.h"
#include "Game/Run/RunSaveGame.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonWriter.h"

namespace
{
    using FChoiceJsonWriter = TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>;

    // Hash file names and contents without carriage returns so checkouts with different line endings agree.
    // 줄바꿈 설정이 다른 체크아웃도 같은 값이 되도록 캐리지 리턴을 뺀 내용과 파일 이름을 해시합니다.
    FString ComputeDataVersion()
    {
        const FString Directory = FPaths::ProjectDir() / TEXT("DataCatalogs");
        TArray<FString> Files;
        IFileManager::Get().FindFiles(Files, *(Directory / TEXT("*.csv")), true, false);
        Files.Sort();
        FMD5 Hash;
        for (const FString& File : Files)
        {
            TArray<uint8> Bytes;
            if (!FFileHelper::LoadFileToArray(Bytes, *(Directory / File), FILEREAD_Silent)) continue;
            Bytes.RemoveAll([](uint8 Byte) { return Byte == '\r'; });
            const FTCHARToUTF8 Name(*File.ToLower());
            Hash.Update(reinterpret_cast<const uint8*>(Name.Get()), Name.Length());
            Hash.Update(Bytes.GetData(), Bytes.Num());
        }
        uint8 Digest[16];
        Hash.Final(Digest);
        return BytesToHex(Digest, 4).ToLower();
    }

    void WriteNames(FChoiceJsonWriter& Writer, const TCHAR* Field, const TArray<FName>& Names)
    {
        Writer.WriteArrayStart(Field);
        for (const FName Name : Names) Writer.WriteValue(Name.ToString());
        Writer.WriteArrayEnd();
    }
}

FName RunChoiceLog::ItemKey(const FRunItemDefinition& Item)
{
    return Item.ItemId.IsNone() ? FName(*Item.Asset.GetAssetName()) : Item.ItemId;
}

FName RunChoiceLog::SkillKey(const FSoftObjectPath& Skill)
{
    return FName(*Skill.GetAssetName());
}

TArray<FName> RunChoiceLog::ItemStock(const TArray<FRunItemShopOffer>& Offers)
{
    TArray<FName> Keys;
    for (const FRunItemShopOffer& Offer : Offers) if (!Offer.bSold) Keys.Add(ItemKey(Offer.Item));
    return Keys;
}

TArray<FName> RunChoiceLog::SkillStock(const TArray<FRunSkillShopOffer>& Offers)
{
    TArray<FName> Keys;
    for (const FRunSkillShopOffer& Offer : Offers) Keys.Add(SkillKey(Offer.Skill));
    return Keys;
}

TArray<FName> RunChoiceLog::RewardChoices(const FRunGoldRewardState& Reward)
{
    TArray<FName> Keys;
    if (Reward.SchemaVersion == 2)
    {
        for (const FRunItemDefinition& Item : Reward.ItemChoices) Keys.Add(ItemKey(Item));
    }
    else
    {
        for (const int32 Gold : Reward.GoldChoices) Keys.Add(FName(*FString::Printf(TEXT("Gold_%d"), Gold)));
    }
    return Keys;
}

TArray<FName> RunChoiceLog::DifficultyChoices(const FRunPveDifficultyState& Difficulty, bool bCanSkip)
{
    TArray<FName> Keys;
    for (const FRunPveDifficultyRule& Rule : Difficulty.Rules) Keys.Add(Rule.DifficultyTag.GetTagName());
    if (bCanSkip) Keys.Add(RunPveDifficulty::GetSkippedTag().GetTagName());
    return Keys;
}

void RunChoiceLog::Begin(URunSaveGame& Save)
{
    FRunChoiceLog& Log = Save.ChoiceLog;
    Log = FRunChoiceLog();
    Log.SchemaVersion = CurrentSchemaVersion;
    GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), Log.GameVersion, GGameIni);
    Log.DataVersion = ComputeDataVersion();
    for (const FRunPartyMember& Member : Save.Party)
    {
        if (!Member.bCreated) continue;
        TArray<FName> Items;
        for (const FRunItemDefinition& Item : Member.Items) Items.Add(ItemKey(Item));
        Add(Save, ERunChoiceKind::Start, NAME_None, Member.CharacterId, Member.ClassId, MoveTemp(Items));
    }
}

void RunChoiceLog::Add(URunSaveGame& Save, ERunChoiceKind Kind, FName Context, const FGuid& CharacterId, FName Picked, TArray<FName> Offered, int32 Gold, FName Outcome)
{
    FRunChoiceLog& Log = Save.ChoiceLog;
    if (Log.SchemaVersion != CurrentSchemaVersion) return;
    if (Log.Records.Num() >= MaxRecords)
    {
        UE_LOG(LogProjectA, Warning, TEXT("[RunChoiceLog] Run %s reached %d records; later choices are not recorded."), *Save.Identity.RunId.ToString(), MaxRecords);
        return;
    }
    FRunChoiceRecord& Record = Log.Records.AddDefaulted_GetRef();
    Record.Kind = Kind;
    Record.Step = Save.CompletedNodes.Num();
    Record.Context = Context;
    Record.CharacterId = CharacterId;
    Record.Offered = MoveTemp(Offered);
    Record.Picked = Picked;
    Record.Gold = Gold;
    Record.Outcome = Outcome;
}

FString RunChoiceLog::ResolveOutcome(const URunSaveGame& Save)
{
    if (Save.Phase == ERunPhase::Defeat) return TEXT("Defeat");
    const bool bLastResult = Save.Phase == ERunPhase::Result && !Save.Nodes.IsEmpty() && Save.CompletedNodes.Num() >= Save.Nodes.Num();
    return Save.Phase == ERunPhase::Complete || bLastResult ? TEXT("Complete") : TEXT("InProgress");
}

FString RunChoiceLog::GetDefaultDirectory()
{
    return FPaths::ProjectSavedDir() / TEXT("RunHistory");
}

bool RunChoiceLog::BuildJson(const URunSaveGame& Save, const FString& Outcome, const FString& Source, FString& OutJson)
{
    OutJson.Reset();
    const FRunChoiceLog& Log = Save.ChoiceLog;
    if (Log.SchemaVersion != CurrentSchemaVersion || !Save.Identity.RunId.IsValid()) return false;
    const bool bTarget = Save.TargetRun.SchemaVersion == 1;
    TMap<FGuid, int32> Slots;
    const TSharedRef<FChoiceJsonWriter> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&OutJson);
    Writer->WriteObjectStart();
    Writer->WriteValue(TEXT("schema"), Log.SchemaVersion);
    Writer->WriteValue(TEXT("runId"), Save.Identity.RunId.ToString(EGuidFormats::DigitsWithHyphensLower));
    Writer->WriteValue(TEXT("gameVersion"), Log.GameVersion);
    Writer->WriteValue(TEXT("dataVersion"), Log.DataVersion);
    Writer->WriteValue(TEXT("updatedAt"), FDateTime::UtcNow().ToIso8601());
    Writer->WriteValue(TEXT("source"), Source);
    Writer->WriteValue(TEXT("mode"), bTarget ? TEXT("Target") : TEXT("Prototype"));
    Writer->WriteValue(TEXT("players"), Save.Identity.OriginalParticipants.Num());
    Writer->WriteValue(TEXT("outcome"), Outcome);
    Writer->WriteValue(TEXT("completedCombats"), Save.CompletedNodes.Num());
    Writer->WriteValue(TEXT("routeCombats"), Save.Nodes.Num());
    Writer->WriteValue(TEXT("pvpWins"), bTarget ? Save.TargetRun.GetPvpWins(Save.CompletedNodes.Num()) : 0);
    Writer->WriteArrayStart(TEXT("lostCombats"));
    for (const int32 CombatIndex : Save.TargetRun.LostCombats) Writer->WriteValue(CombatIndex);
    Writer->WriteArrayEnd();
    Writer->WriteArrayStart(TEXT("party"));
    for (const FRunPartyMember& Member : Save.Party)
    {
        if (!Member.bCreated) continue;
        Slots.Add(Member.CharacterId, Member.SlotIndex);
        TArray<FName> Items;
        TArray<FName> Equipped;
        for (const FRunItemDefinition& Item : Member.Items) Items.Add(ItemKey(Item));
        for (const FRunEquipmentSlot& Slot : Member.Equipment.Slots) if (Member.Items.IsValidIndex(Slot.ItemIndex)) Equipped.Add(ItemKey(Member.Items[Slot.ItemIndex]));
        Writer->WriteObjectStart();
        Writer->WriteValue(TEXT("slot"), Member.SlotIndex);
        Writer->WriteValue(TEXT("class"), Member.ClassId.ToString());
        Writer->WriteValue(TEXT("controlled"), Member.bPlayerControlled);
        Writer->WriteValue(TEXT("gold"), Member.Gold);
        WriteNames(*Writer, TEXT("items"), Items);
        WriteNames(*Writer, TEXT("equipped"), Equipped);
        Writer->WriteObjectEnd();
    }
    Writer->WriteArrayEnd();
    const UEnum* Kinds = StaticEnum<ERunChoiceKind>();
    Writer->WriteArrayStart(TEXT("records"));
    for (const FRunChoiceRecord& Record : Log.Records)
    {
        const int32* Slot = Slots.Find(Record.CharacterId);
        Writer->WriteObjectStart();
        Writer->WriteValue(TEXT("kind"), Kinds->GetNameStringByValue(static_cast<int64>(Record.Kind)));
        Writer->WriteValue(TEXT("step"), Record.Step);
        Writer->WriteValue(TEXT("context"), Record.Context.IsNone() ? FString() : Record.Context.ToString());
        Writer->WriteValue(TEXT("slot"), Slot ? *Slot : INDEX_NONE);
        WriteNames(*Writer, TEXT("offered"), Record.Offered);
        Writer->WriteValue(TEXT("picked"), Record.Picked.IsNone() ? FString() : Record.Picked.ToString());
        Writer->WriteValue(TEXT("gold"), Record.Gold);
        Writer->WriteValue(TEXT("outcome"), Record.Outcome.IsNone() ? FString() : Record.Outcome.ToString());
        Writer->WriteObjectEnd();
    }
    Writer->WriteArrayEnd();
    Writer->WriteObjectEnd();
    return Writer->Close();
}

bool RunChoiceLog::Export(const URunSaveGame& Save, const FString& Outcome, const FString& Source, const FString& Directory)
{
    FString Json;
    if (Directory.IsEmpty() || !BuildJson(Save, Outcome, Source, Json)) return false;
    const FString Path = Directory / (Save.Identity.RunId.ToString(EGuidFormats::DigitsWithHyphensLower) + TEXT(".json"));
    if (!IFileManager::Get().MakeDirectory(*Directory, true) || !FFileHelper::SaveStringToFile(Json, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
        UE_LOG(LogProjectA, Warning, TEXT("[RunChoiceLog] Could not write %s."), *Path);
        return false;
    }
    return true;
}
