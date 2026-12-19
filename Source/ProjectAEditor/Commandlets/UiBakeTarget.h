#pragma once

#include "CoreMinimal.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "UObject/Package.h"

namespace UiBake
{
    struct FOptions
    {
        bool bReplace;
        bool bCheckOnly;
    };

    // Check the complete dependency chain before writing the first asset. Dry runs stop after this pass.
    // 첫 에셋을 쓰기 전에 전체 의존 대상을 검사하며 미리보기는 검사 단계에서 마칩니다.
    inline int32 Run(const FString& Params, TFunctionRef<bool(bool)> Bake)
    {
        if (!Bake(true)) return 1;
        if (FParse::Param(*Params, TEXT("DryRun"))) return 0;
        return Bake(false) ? 0 : 1;
    }

    inline bool IsExpectedAsset(const UObject* Asset, const FString& ObjectPath, bool bReplace)
    {
        if (!IsValid(Asset) || !Asset->GetPathName().Equals(ObjectPath, ESearchCase::CaseSensitive))
        {
            UE_LOG(LogTemp, Error, TEXT("다른 에셋 또는 리다이렉터가 있어 작업을 중단합니다. %s"), *ObjectPath);
            return false;
        }
        if (bReplace && Asset->GetOutermost()->IsDirty())
        {
            UE_LOG(LogTemp, Error, TEXT("저장되지 않은 변경을 보존합니다. %s"), *ObjectPath);
            return false;
        }
        return true;
    }

    template<typename T>
    bool Inspect(const FString& Path, FOptions Options, T*& Existing)
    {
        Existing = nullptr;
        if (FindPackage(nullptr, *Path) || FPackageName::DoesPackageExist(Path))
        {
            const FString ObjectPath = Path + TEXT(".") + FPackageName::GetShortName(Path);
            Existing = LoadObject<T>(nullptr, *ObjectPath);
            if (!IsExpectedAsset(Existing, ObjectPath, Options.bReplace)) return false;
        }
        if (Options.bCheckOnly)
        {
            const TCHAR* Action = !Existing ? TEXT("생성") : Options.bReplace ? TEXT("교체") : TEXT("유지");
            UE_LOG(LogTemp, Display, TEXT("[UiBake] %s 예정 %s"), Action, *Path);
        }
        return true;
    }
}
