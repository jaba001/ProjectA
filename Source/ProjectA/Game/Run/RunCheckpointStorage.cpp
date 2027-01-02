#include "Game/Run/RunCheckpointStorage.h"
#include "Types/ProjectARandom.h"
#include "Game/Run/RunContentMigration.h"
#include "Game/Run/RunTownEncounters.h"
#include "Game/Run/RunSaveGame.h"
#include "GameFramework/SaveGame.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformFileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

// Diagnostics for checkpoint IO failures; user-facing text stays generic.
// 체크포인트 IO 실패 진단용이며 사용자 표시 문구는 일반 문구를 유지합니다.
DEFINE_LOG_CATEGORY_STATIC(LogRunCheckpoint, Log, All);

namespace
{
    constexpr int64 MaximumSaveBytes = 4 * 1024 * 1024;

#if WITH_DEV_AUTOMATION_TESTS
    bool bFailNextWrite = false;
    bool bFailNextDelete = false;
#endif

#if PLATFORM_WINDOWS
    bool ReadSlotHandle(HANDLE Handle, TArray<uint8>& Bytes, int32 ExpectedSize = INDEX_NONE)
    {
        BY_HANDLE_FILE_INFORMATION Info;
        LARGE_INTEGER Size;
        if (!::GetFileInformationByHandle(Handle, &Info) || (Info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) return false;
        if (!::GetFileSizeEx(Handle, &Size) || Size.QuadPart <= 0
            || Size.QuadPart > MaximumSaveBytes) return false;
        if (ExpectedSize != INDEX_NONE && Size.QuadPart != ExpectedSize) return false;
        Bytes.SetNumUninitialized(static_cast<int32>(Size.QuadPart));
        DWORD ReadBytes = 0;
        return ::ReadFile(Handle, Bytes.GetData(), static_cast<DWORD>(Bytes.Num()), &ReadBytes, nullptr) && ReadBytes == static_cast<DWORD>(Bytes.Num());
    }
#endif

    FString MakeConfirmationToken(const FString& Slot, const TArray<uint8>& Bytes)
    {
        return Slot + TEXT(":") + FSHA1::HashBuffer(Bytes.GetData(), Bytes.Num()).ToString();
    }
}

FString FRunCheckpointStorage::GetSlotPath(const FString& Slot)
{
    return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SaveGames") / (Slot + TEXT(".sav")));
}

#if PLATFORM_WINDOWS
FString FRunCheckpointStorage::ToWindowsApiPath(const FString& Path)
{
    FString Normalized = FPaths::ConvertRelativePathToFull(Path);
    const bool bUNC = Normalized.StartsWith(TEXT("//"));
    FPaths::RemoveDuplicateSlashes(Normalized);
    if (bUNC) Normalized.InsertAt(0, TEXT('/'));
    Normalized.ReplaceInline(TEXT("/"), TEXT("\\"));
    if (Normalized.Len() >= MAX_PATH)
    {
        Normalized = bUNC ? TEXT("\\\\?\\UNC\\") + Normalized.Mid(2) : TEXT("\\\\?\\") + Normalized;
    }
    return Normalized;
}
#endif

bool FRunCheckpointStorage::IsSafeSlotName(const FString& Slot)
{
    if (Slot.IsEmpty() || Slot.Len() > 128)
    {
        return false;
    }
    for (const TCHAR Character : Slot)
    {
        const bool bLetterOrDigit = (Character >= TEXT('A') && Character <= TEXT('Z')) || (Character >= TEXT('a') && Character <= TEXT('z')) || (Character >= TEXT('0') && Character <= TEXT('9'));
        if (!bLetterOrDigit && Character != TEXT('_') && Character != TEXT('-'))
        {
            return false;
        }
    }
    // Windows device names remain reserved even with a .sav or temporary-file extension.
    // Windows 장치 이름은 .sav 또는 임시 파일 확장자를 붙여도 예약된 이름입니다.
    const FString Upper = Slot.ToUpper();
    const bool bReservedPort = Upper.Len() == 4 && (Upper.StartsWith(TEXT("COM")) || Upper.StartsWith(TEXT("LPT"))) && Upper[3] >= TEXT('1') && Upper[3] <= TEXT('9');
    if (Upper == TEXT("CON") || Upper == TEXT("PRN") || Upper == TEXT("AUX") || Upper == TEXT("NUL") || bReservedPort)
    {
        return false;
    }
    return true;
}

bool FRunCheckpointStorage::Save(USaveGame* SaveGame, const FString& Slot, FText& OutError)
{
    if (ProjectARandom::IsBalanceSimulation()) return false;
    OutError = NSLOCTEXT("RunCheckpoint", "Write", "진행을 저장하지 못했습니다. 이전 확정 저장을 유지합니다.");
    if (!IsSafeSlotName(Slot) || !IsValid(SaveGame))
    {
        UE_LOG(LogRunCheckpoint, Warning, TEXT("Checkpoint save rejected: unsafe slot or invalid save object (slot '%s')."), *Slot);
        return false;
    }
#if !PLATFORM_WINDOWS
    OutError = NSLOCTEXT("RunCheckpoint", "Platform", "현재 체크포인트 파일 교체는 Win64에서만 지원합니다.");
    UE_LOG(LogRunCheckpoint, Warning, TEXT("Checkpoint save unsupported on this platform (slot '%s')."), *Slot);
    return false;
#else
    TArray<uint8> Bytes;
    if (!UGameplayStatics::SaveGameToMemory(SaveGame, Bytes) || Bytes.IsEmpty() || Bytes.Num() > MaximumSaveBytes)
    {
        UE_LOG(LogRunCheckpoint, Warning, TEXT("Checkpoint save failed to serialize slot '%s' (%d bytes, limit %lld)."), *Slot, Bytes.Num(), MaximumSaveBytes);
        return false;
    }
    IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
    const FString Destination = GetSlotPath(Slot);
    if (!PlatformFile.CreateDirectoryTree(*FPaths::GetPath(Destination)))
    {
        UE_LOG(LogRunCheckpoint, Warning, TEXT("Checkpoint save failed to create directory '%s'."), *FPaths::GetPath(Destination));
        return false;
    }
    const FString Temporary = Destination + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp");
    bool bWritten = false;
    {
        TUniquePtr<IFileHandle> Handle(PlatformFile.OpenWrite(*Temporary));
        bWritten = Handle && Handle->Write(Bytes.GetData(), Bytes.Num()) && Handle->Flush(true);
    }
    TArray<uint8> ReadBack;
    if (!bWritten || !FFileHelper::LoadFileToArray(ReadBack, *Temporary) || ReadBack != Bytes)
    {
        UE_LOG(LogRunCheckpoint, Warning, TEXT("Checkpoint save failed to write or verify temporary file '%s' (written=%d)."), *Temporary, bWritten ? 1 : 0);
        PlatformFile.DeleteFile(*Temporary);
        return false;
    }
#if WITH_DEV_AUTOMATION_TESTS
    if (bFailNextWrite)
    {
        bFailNextWrite = false;
        UE_LOG(LogRunCheckpoint, Warning, TEXT("Checkpoint save failed by test injection (slot '%s')."), *Slot);
        PlatformFile.DeleteFile(*Temporary);
        return false;
    }
#endif
    // A short-lived Windows file lock can block replacement. Retry the same verified bytes without deleting the last checkpoint.
    // 일시적 파일 잠금에는 마지막 저장을 삭제하지 않고 검증된 같은 임시 파일로 교체를 재시도합니다.
    const FString SourcePath = ToWindowsApiPath(Temporary);
    const FString TargetPath = ToWindowsApiPath(Destination);
    for (int32 Attempt = 0; ; ++Attempt)
    {
        if (::MoveFileExW(*SourcePath, *TargetPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            OutError = FText::GetEmpty();
            return true;
        }
        const uint32 MoveError = ::GetLastError();
        const bool bPossibleLock = MoveError == ERROR_ACCESS_DENIED
            || MoveError == ERROR_SHARING_VIOLATION
            || MoveError == ERROR_LOCK_VIOLATION;
        if (bPossibleLock && Attempt < 3)
        {
            FPlatformProcess::SleepNoStats(0.005f * (1 << Attempt));
            continue;
        }
        UE_LOG(LogRunCheckpoint, Warning, TEXT("Checkpoint save failed to replace '%s' (Win32 error %u)."), *Destination, MoveError);
        PlatformFile.DeleteFile(*Temporary);
        return false;
    }
#endif
}

USaveGame* FRunCheckpointStorage::Load(const FString& Slot, FText& OutError, FString* OutToken)
{
    if (OutToken) OutToken->Reset();
    OutError = FText::FromString(TEXT("이어할 저장이 없거나 파일이 손상되었습니다."));
    if (ProjectARandom::IsBalanceSimulation()) return nullptr;
    if (!IsSafeSlotName(Slot))
    {
        return nullptr;
    }
    const FString Path = GetSlotPath(Slot);
    const int64 Size = FPlatformFileManager::Get().GetPlatformFile().FileSize(*Path);
    if (Size <= 0 || Size > MaximumSaveBytes)
    {
        return nullptr;
    }
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *Path) || Bytes.Num() != Size)
    {
        return nullptr;
    }
    USaveGame* Save = UGameplayStatics::LoadGameFromMemory(Bytes);
    if (URunSaveGame* RunSave = Cast<URunSaveGame>(Save))
    {
        if (!RunContentMigration::RemoveDeletedSkills(*RunSave, OutError)) return nullptr;
        if (!RunContentMigration::RestoreBowLoadouts(*RunSave, OutError)) return nullptr;
        RunContentMigration::RemoveTownSpecialtyOffers(*RunSave);
        RunContentMigration::DropUnarmedBesideWeapons(*RunSave);
        RunTownEncounters::FinalizeStories(*RunSave, true);
    }
    if (Save)
    {
        if (OutToken) *OutToken = MakeConfirmationToken(Slot, Bytes);
        OutError = FText::GetEmpty();
    }
    return Save;
}

bool FRunCheckpointStorage::MatchesSavedBytes(USaveGame* SaveGame, const FString& Slot)
{
#if PLATFORM_WINDOWS
    if (!IsSafeSlotName(Slot) || !IsValid(SaveGame)) return false;
    TArray<uint8> Candidate;
    if (!UGameplayStatics::SaveGameToMemory(SaveGame, Candidate) || Candidate.IsEmpty()
        || Candidate.Num() > MaximumSaveBytes) return false;
    // Check the real slot without loading or migrating it, excluding concurrent writes and replacement.
    // 로드나 변환을 거치지 않고 동시 쓰기와 교체를 차단한 상태에서 실제 슬롯과 대조합니다.
    HANDLE Handle = ::CreateFileW(*ToWindowsApiPath(GetSlotPath(Slot)), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (Handle == INVALID_HANDLE_VALUE) return false;
    TArray<uint8> Existing;
    const bool bMatches = ReadSlotHandle(Handle, Existing, Candidate.Num()) && Existing == Candidate;
    ::CloseHandle(Handle);
    return bMatches;
#else
    return false;
#endif
}

bool FRunCheckpointStorage::DeleteIfUnchanged(const FString& Slot, const FString& ExpectedToken, FText& OutError)
{
    if (ProjectARandom::IsBalanceSimulation()) return false;
    OutError = NSLOCTEXT("RunCheckpoint", "Delete", "진행을 포기하지 못했습니다. 기존 저장을 유지하며 다시 시도할 수 있습니다.");
    if (!IsSafeSlotName(Slot) || ExpectedToken.IsEmpty()) return false;
#if !PLATFORM_WINDOWS
    OutError = NSLOCTEXT("RunCheckpoint", "DeletePlatform", "현재 진행 포기는 Win64에서만 지원합니다.");
    return false;
#else
    const FString Path = GetSlotPath(Slot);
    // Use exclusive access so closing this handle completes deletion before the next save.
    // 이 핸들을 닫으면 다음 저장 전에 삭제가 완료되도록 독점 접근을 사용합니다.
    HANDLE Handle = ::CreateFileW(*ToWindowsApiPath(Path), GENERIC_READ | DELETE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (Handle == INVALID_HANDLE_VALUE) return false;
    bool bDeleted = false;
    TArray<uint8> Bytes;
    if (ReadSlotHandle(Handle, Bytes))
    {
        if (MakeConfirmationToken(Slot, Bytes) != ExpectedToken)
        {
            OutError = FText::FromString(TEXT("확인 후 저장이 변경되었습니다. 최신 진행을 확인한 뒤 다시 포기해 주세요."));
        }
#if WITH_DEV_AUTOMATION_TESTS
        else if (bFailNextDelete) bFailNextDelete = false;
#endif
        else
        {
            FILE_DISPOSITION_INFO Disposition = { 1 };
            bDeleted = ::SetFileInformationByHandle(Handle, FileDispositionInfo, &Disposition, sizeof(Disposition)) != 0;
        }
    }
    ::CloseHandle(Handle);
    if (bDeleted) OutError = FText::GetEmpty();
    return bDeleted;
#endif
}

#if WITH_DEV_AUTOMATION_TESTS
void FRunCheckpointStorage::ClearFailuresForTesting()
{
    bFailNextWrite = false;
    bFailNextDelete = false;
}

void FRunCheckpointStorage::FailNextWriteForTesting()
{
    bFailNextWrite = true;
}

void FRunCheckpointStorage::FailNextDeleteForTesting()
{
    bFailNextDelete = true;
}
#endif
