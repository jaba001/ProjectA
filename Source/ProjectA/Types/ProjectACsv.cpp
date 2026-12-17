#include "Types/ProjectACsv.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

bool ProjectACsv::LoadDataCatalog(const TCHAR* FileName, FString& OutText)
{
    return FFileHelper::LoadFileToString(OutText, *FPaths::Combine(FPaths::ProjectDir(), TEXT("DataCatalogs"), FileName));
}

FDateTime ProjectACsv::GetDataCatalogTimeStamp(const TCHAR* FileName)
{
    return IFileManager::Get().GetTimeStamp(*FPaths::Combine(FPaths::ProjectDir(), TEXT("DataCatalogs"), FileName));
}

bool ProjectACsv::HasExactHeader(const FCsvParser::FRows& Rows, TConstArrayView<const TCHAR*> Headers)
{
    if (Rows.IsEmpty() || Rows[0].Num() != Headers.Num())
    {
        return false;
    }
    for (int32 Index = 0; Index < Headers.Num(); ++Index)
    {
        if (FCString::Strcmp(Rows[0][Index], Headers[Index]) != 0)
        {
            return false;
        }
    }
    return true;
}
