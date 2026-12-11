#include "Types/ProjectATextValidation.h"

bool ProjectATextValidation::IsPrintableText(const FString& Value, int32 MaxLength, bool bAllowBlank)
{
    if (Value.Len() > MaxLength || (!bAllowBlank && Value.TrimStartAndEnd().IsEmpty())) return false;
    for (const TCHAR Character : Value) if (Character < TEXT(' ') || Character == 0x7f) return false;
    return true;
}

bool ProjectATextValidation::IsAsciiIdentifier(const FString& Value)
{
    if (Value.IsEmpty() || Value.Len() > 64 || FName(Value).IsNone()) return false;
    for (const TCHAR Character : Value)
    {
        if ((Character < TEXT('A') || Character > TEXT('Z')) && (Character < TEXT('a') || Character > TEXT('z')) && (Character < TEXT('0') || Character > TEXT('9')) && Character != TEXT('_')) return false;
    }
    return true;
}
