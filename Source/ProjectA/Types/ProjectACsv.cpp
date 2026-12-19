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

bool ProjectACsv::ParseUnsignedNumber(FStringView Text, double& OutValue, bool bInteger)
{
    if (Text.IsEmpty() || Text.Len() > 64) return false;
    bool bDecimal = false;
    for (int32 Index = 0; Index < Text.Len(); ++Index)
    {
        const TCHAR Character = Text[Index];
        if (Character == TEXT('.'))
        {
            if (bInteger
                || bDecimal
                || Index == 0
                || Index == Text.Len() - 1) return false;
            bDecimal = true;
        }
        else if (Character < TEXT('0') || Character > TEXT('9')) return false;
    }
    const double Value = FCString::Atod(*FString(Text));
    if (!FMath::IsFinite(Value) || Value > MAX_flt) return false;
    OutValue = Value;
    return true;
}

bool ProjectACsv::ParseUnsignedFloat(FStringView Text, float& OutValue)
{
    double Value = 0.0;
    if (!ParseUnsignedNumber(Text, Value)) return false;
    const float Narrowed = static_cast<float>(Value);
    if (!FMath::IsFinite(Narrowed)) return false;
    OutValue = Narrowed;
    return true;
}

bool ProjectACsv::ParseDecimalFloat(FStringView Text, float& OutValue)
{
    if (Text.IsEmpty() || Text.Len() > 64) return false;
    const bool bNegative = Text[0] == TEXT('-');
    if (bNegative || Text[0] == TEXT('+')) Text = Text.RightChop(1);
    // Preserve the short fractions used for weapon windups without relaxing unsigned columns.
    // 무기 선딜에 사용 중인 소수 표기를 허용하고 무부호 열의 문법은 유지합니다.
    float Magnitude = 0.f;
    if (!Text.IsEmpty() && Text[0] == TEXT('.'))
    {
        if (!ParseUnsignedFloat(TEXT("0") + FString(Text), Magnitude)) return false;
    }
    else if (!ParseUnsignedFloat(Text, Magnitude)) return false;
    OutValue = bNegative ? -Magnitude : Magnitude;
    return true;
}

bool ProjectACsv::ParseUnsignedInt(FStringView Text, int32& OutValue)
{
    double Value = 0.0;
    if (!ParseUnsignedNumber(Text, Value, true) || Value > MAX_int32) return false;
    OutValue = static_cast<int32>(Value);
    return true;
}

FText ProjectACsv::MakeNumberError(const TCHAR* FileName, const FCsvParser::FRows& Rows, int32 RowIndex, int32 Column)
{
    const FString Header = Rows.IsValidIndex(0) && Rows[0].IsValidIndex(Column) ? FString(Rows[0][Column]) : FString::FromInt(Column + 1);
    return FText::Format(FText::FromString(TEXT("{0} {1}행 '{2}' 열의 숫자가 형식(64자 이내 0 이상 십진수) 또는 범위를 벗어났습니다.")),
        FText::FromString(FileName), FText::AsNumber(RowIndex + 1, &FNumberFormattingOptions::DefaultNoGrouping()), FText::FromString(Header));
}
