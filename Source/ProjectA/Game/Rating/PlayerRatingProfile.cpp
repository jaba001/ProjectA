#include "Game/Rating/PlayerRatingProfile.h"

#include "Game/Run/RunCheckpointStorage.h"
#include "Kismet/GameplayStatics.h"

const TCHAR* const PlayerRatingProfile::DefaultSlot = TEXT("ProjectA_PlayerRating");

namespace
{
    bool IsValidRatingProfile(const FPlayerRatingProfile& Profile)
    {
        // A rating saved under other rank ranges may sit below today's floor; it is raised on load instead of rejecting the file.
        // 다른 계급 구간에서 저장한 평점은 지금 하한보다 낮을 수 있으며 파일을 거절하지 않고 불러올 때 끌어올립니다.
        const bool bValidRating = Profile.Rating >= 0 && Profile.Rating <= FPlayerRatingRules::MaxRating;
        if (Profile.SchemaVersion != 1 || !bValidRating || Profile.SettledRuns.Num() > FPlayerRatingProfile::MaxSettledRuns) return false;
        TSet<FGuid> Seen;
        for (const FGuid& RunId : Profile.SettledRuns)
        {
            if (!RunId.IsValid() || Seen.Contains(RunId)) return false;
            Seen.Add(RunId);
        }
        if (Profile.SettledRuns.IsEmpty())
        {
            return !Profile.LastRunId.IsValid()
                && Profile.LastBefore == 0
                && Profile.LastAfter == 0;
        }
        return Profile.LastRunId == Profile.SettledRuns.Last()
            && Profile.LastBefore >= 0
            && Profile.LastBefore <= FPlayerRatingRules::MaxRating
            && Profile.LastAfter == Profile.Rating;
    }
}

bool PlayerRatingProfile::Load(const FString& Slot, const FPlayerRatingRules& Rules, FPlayerRatingProfile& OutProfile, FText& OutError)
{
    OutError = NSLOCTEXT("PlayerRating", "InvalidRules", "평점 규칙이 올바르지 않습니다. 프로젝트 설정의 ProjectA Player Rating을 확인해 주세요.");
    if (Slot.IsEmpty() || !Rules.IsValid()) return false;
    if (!UGameplayStatics::DoesSaveGameExist(Slot, 0))
    {
        OutProfile = FPlayerRatingProfile();
        OutProfile.SchemaVersion = 1;
        OutProfile.Rating = Rules.InitialRating;
        OutError = FText::GetEmpty();
        return true;
    }
    const UPlayerRatingSaveGame* Save = Cast<UPlayerRatingSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
    OutError = FText::Format(NSLOCTEXT("PlayerRating", "InvalidProfile", "평점 프로필({0})을 읽을 수 없습니다. 기존 파일은 그대로 둡니다."), FText::FromString(Slot));
    if (!Save || !IsValidRatingProfile(Save->Profile)) return false;
    OutProfile = Save->Profile;
    OutProfile.Rating = Rules.ClampRating(OutProfile.Rating);
    OutError = FText::GetEmpty();
    return true;
}

bool PlayerRatingProfile::Settle(const FString& Slot, const FPlayerRatingRules& Rules, const FGuid& RunId, int32 Delta, FPlayerRatingProfile& OutProfile, FText& OutError)
{
    FPlayerRatingProfile Profile;
    if (!Load(Slot, Rules, Profile, OutError)) return false;
    OutError = NSLOCTEXT("PlayerRating", "InvalidRun", "평점을 정산할 Run 식별자가 올바르지 않습니다.");
    if (!RunId.IsValid()) return false;
    if (Profile.SettledRuns.Contains(RunId))
    {
        OutProfile = MoveTemp(Profile);
        OutError = FText::GetEmpty();
        return true;
    }
    Profile.LastRunId = RunId;
    Profile.LastBefore = Profile.Rating;
    Profile.Rating = Rules.ClampRating(static_cast<int64>(Profile.Rating) + Delta);
    Profile.LastAfter = Profile.Rating;
    Profile.SettledRuns.Add(RunId);
    while (Profile.SettledRuns.Num() > FPlayerRatingProfile::MaxSettledRuns) Profile.SettledRuns.RemoveAt(0);
    UPlayerRatingSaveGame* Save = NewObject<UPlayerRatingSaveGame>();
    Save->Profile = Profile;
    OutError = FText::Format(NSLOCTEXT("PlayerRating", "SaveFailed", "평점 프로필({0})을 저장하지 못했습니다. 이 Run의 평점 변동은 반영되지 않았습니다."), FText::FromString(Slot));
#if PLATFORM_WINDOWS
    FText WriteError;
    if (!FRunCheckpointStorage::Save(Save, Slot, WriteError)) return false;
#else
    if (!UGameplayStatics::SaveGameToSlot(Save, Slot, 0)) return false;
#endif
    OutProfile = MoveTemp(Profile);
    OutError = FText::GetEmpty();
    return true;
}
