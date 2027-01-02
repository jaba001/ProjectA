#pragma once

#include "CoreMinimal.h"

class USaveGame;

// Win64 storage keeps the previous file until a fully verified replacement can be published.
// Win64 저장은 검증된 교체 파일을 게시할 때까지 이전 파일을 유지합니다.
class PROJECTA_API FRunCheckpointStorage
{
public:
    // A full twelve-town Run stores its frozen catalogs, equipment instances and individual shop histories together.
    // 12구간 여정은 고정된 카탈로그와 장비 사본 및 개인별 상점 이력을 한 파일에 저장합니다.
    static constexpr int64 MaximumSaveBytes = 16 * 1024 * 1024;

    static bool IsSafeSlotName(const FString& Slot);
    static bool Save(USaveGame* SaveGame, const FString& Slot, FText& OutError);
    static bool MatchesSavedBytes(USaveGame* SaveGame, const FString& Slot);
    static USaveGame* Load(const FString& Slot, FText& OutError, FString* OutToken = nullptr);
    // Delete only the exact file shown for confirmation while denying concurrent replacement or writes.
    // 동시 교체 및 쓰기를 차단한 상태에서 확인 대상으로 표시한 동일 파일만 삭제합니다.
    static bool DeleteIfUnchanged(const FString& Slot, const FString& ExpectedToken, FText& OutError);
    // Absolute .sav path of a slot under Saved/SaveGames.
    // Saved/SaveGames 아래 슬롯 .sav 파일의 절대 경로입니다.
    static FString GetSlotPath(const FString& Slot);
#if PLATFORM_WINDOWS
    // Match Unreal's Windows platform-file normalization before bypassing it for raw Win32 calls.
    // Win32 직접 호출로 플랫폼 파일 계층을 우회하기 전에 Unreal의 Windows 경로 정규화를 적용합니다.
    static FString ToWindowsApiPath(const FString& Path);
#endif

#if WITH_DEV_AUTOMATION_TESTS
    static void ClearFailuresForTesting();
    static void FailNextWriteForTesting();
    static void FailNextDeleteForTesting();
#endif
};
