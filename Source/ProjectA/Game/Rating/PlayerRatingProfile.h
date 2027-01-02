#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Game/Rating/PlayerRatingRules.h"
#include "PlayerRatingProfile.generated.h"

// The rating this PC keeps between Runs. Local data, not competitive authority: no server verifies it.
// 이 PC가 Run 사이에 유지하는 평점입니다. 로컬 데이터이며 서버가 검증하지 않으므로 경쟁 권위가 아닙니다.
USTRUCT()
struct PROJECTA_API FPlayerRatingProfile
{
    GENERATED_BODY()

    // Recent settled Runs kept so one Run is applied once; older ones than this drop off.
    // Run 하나를 한 번만 반영하도록 남겨 두는 최근 정산 Run 수이며 이보다 오래된 것은 지웁니다.
    static constexpr int32 MaxSettledRuns = 32;

    UPROPERTY(SaveGame)
    int32 SchemaVersion = 0;

    UPROPERTY(SaveGame)
    int32 Rating = 0;

    UPROPERTY(SaveGame)
    TArray<FGuid> SettledRuns;

    // The latest settlement, shown on that Run's result screen.
    // 가장 최근 정산이며 그 Run의 결과창에 표시합니다.
    UPROPERTY(SaveGame)
    FGuid LastRunId;

    UPROPERTY(SaveGame)
    int32 LastBefore = 0;

    UPROPERTY(SaveGame)
    int32 LastAfter = 0;
};

// A decided Run's change that the profile has not taken yet. The Run's own save carries it, so ending the Run and owing the change are one write.
// 프로필이 아직 반영하지 않은, 결과가 정해진 Run의 변동입니다. Run 저장에 함께 담아 Run 종료와 정산 대기를 한 번에 기록합니다.
USTRUCT()
struct PROJECTA_API FRunRatingSettlement
{
    GENERATED_BODY()

    static constexpr int32 CurrentSchemaVersion = 1;

    // Zero means nothing is waiting.
    // 0이면 기다리는 정산이 없습니다.
    UPROPERTY(SaveGame)
    int32 SchemaVersion = 0;

    UPROPERTY(SaveGame)
    FGuid RunId;

    UPROPERTY(SaveGame)
    int32 Delta = 0;

    bool IsPending() const { return SchemaVersion != 0; }
};

UCLASS()
class PROJECTA_API UPlayerRatingSaveGame : public USaveGame
{
    GENERATED_BODY()

public:
    UPROPERTY(SaveGame)
    FPlayerRatingProfile Profile;
};

namespace PlayerRatingProfile
{
    // Slot of the real single-player profile.
    // 실제 싱글플레이 프로필의 슬롯입니다.
    PROJECTA_API extern const TCHAR* const DefaultSlot;

    // A missing file is a new profile at the initial rating; an unreadable or invalid file fails and is left untouched.
    // 파일이 없으면 시작 평점의 새 프로필이며 읽을 수 없거나 잘못된 파일은 실패하고 그대로 둡니다.
    PROJECTA_API bool Load(const FString& Slot, const FPlayerRatingRules& Rules, FPlayerRatingProfile& OutProfile, FText& OutError);

    // Apply a Run's change once and save; a Run already settled changes nothing and still succeeds.
    // Run의 변동을 한 번 반영해 저장하며 이미 정산한 Run은 아무것도 바꾸지 않고 성공합니다.
    PROJECTA_API bool Settle(const FString& Slot, const FPlayerRatingRules& Rules, const FGuid& RunId, int32 Delta, FPlayerRatingProfile& OutProfile, FText& OutError);
}
