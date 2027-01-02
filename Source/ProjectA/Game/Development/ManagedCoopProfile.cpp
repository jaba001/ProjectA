#include "Game/Development/ManagedCoopProfile.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace ManagedCoopProfile
{
    static FString Path(FGuid Id, const TCHAR* Suffix)
    {
        return FPaths::ProjectSavedDir() / TEXT("ManagedCoop") / (Id.ToString(EGuidFormats::Digits) + Suffix);
    }

    static bool Resolve(FGuid Profile, FRunAccountId& OutAccount)
    {
        FString Value;
        FGuid Id;
        if (!Profile.IsValid() || !FFileHelper::LoadFileToString(Value, *Path(Profile, TEXT(".profile")))
            || !FGuid::ParseExact(Value, EGuidFormats::Digits, Id) || !Id.IsValid()) return false;
        OutAccount.Provider = TEXT("Development");
        OutAccount.Subject = Id.ToString(EGuidFormats::Digits);
        return true;
    }

    bool LoadOrCreate(const FString& Settings, FGuid& OutProfile, FRunAccountId& OutAccount)
    {
        if (Settings.IsEmpty()) return false;
        // Keep the client binding alongside its settings. Neither the file path nor a name typed in a menu is an account.
        // 개발 창별 설정 옆에 프로필 연결만 저장합니다. 파일 경로나 메뉴에 입력한 이름을 계정으로 사용하지 않습니다.
        const FString Binding = Settings + TEXT(".party");
        IFileManager& Files = IFileManager::Get();
        FString Handle;
        if (!Files.FileExists(*Binding))
        {
            const FGuid Profile = FGuid::NewGuid();
            const FString File = Path(Profile, TEXT(".profile"));
            if (!Files.MakeDirectory(*FPaths::GetPath(File), true) || !Files.MakeDirectory(*FPaths::GetPath(Binding), true)) return false;
            constexpr auto Encoding = FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM;
            if (!FFileHelper::SaveStringToFile(FGuid::NewGuid().ToString(EGuidFormats::Digits), *File, Encoding, &Files, FILEWRITE_NoReplaceExisting)) return false;
            if (!FFileHelper::SaveStringToFile(Profile.ToString(EGuidFormats::Digits), *Binding, Encoding, &Files, FILEWRITE_NoReplaceExisting)) Files.Delete(*File);
        }
        if (!FFileHelper::LoadFileToString(Handle, *Binding)) return false;
        return FGuid::ParseExact(Handle, EGuidFormats::Digits, OutProfile) && Resolve(OutProfile, OutAccount);
    }

    FGuid Issue(FGuid Profile, FGuid RunId)
    {
        if (!Profile.IsValid()) return {};
        const FGuid Ticket = FGuid::NewGuid();
        const FString Grant = Profile.ToString(EGuidFormats::Digits) + RunId.ToString(EGuidFormats::Digits);
        return FFileHelper::SaveStringToFile(Grant, *Path(Ticket, TEXT(".join")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ? Ticket : FGuid();
    }

    bool Consume(FGuid Ticket, FGuid RunId, FRunAccountId& OutAccount)
    {
        if (!Ticket.IsValid()) return false;
        const FString File = Path(Ticket, TEXT(".join"));
        FString Grant;
        FGuid Profile;
        IFileManager& Files = IFileManager::Get();
        const FTimespan Age = FDateTime::UtcNow() - Files.GetTimeStamp(*File);
        if (!FFileHelper::LoadFileToString(Grant, *File) || !Files.Delete(*File, true)
            || FMath::Abs(Age.GetTotalSeconds()) > 30
            || Grant.Len() != 64 || Grant.Right(32) != RunId.ToString(EGuidFormats::Digits)
            || !FGuid::ParseExact(Grant.Left(32), EGuidFormats::Digits, Profile)) return false;
        return Resolve(Profile, OutAccount);
    }

    void Discard(FGuid Ticket)
    {
        if (Ticket.IsValid()) IFileManager::Get().Delete(*Path(Ticket, TEXT(".join")));
    }
}
