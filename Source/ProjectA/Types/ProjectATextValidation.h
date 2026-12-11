#pragma once

#include "CoreMinimal.h"

namespace ProjectATextValidation
{
    // Rejects text longer than MaxLength, control characters, and (unless allowed) blank text.
    // MaxLength 초과, 제어 문자, (허용하지 않으면) 공백뿐인 문자열을 거절합니다.
    PROJECTA_API bool IsPrintableText(const FString& Value, int32 MaxLength, bool bAllowBlank = false);
    // ASCII letters, digits and underscore, 1..64 characters, and a non-None FName.
    // ASCII 영문·숫자·밑줄 1~64자이며 None이 아닌 FName입니다.
    PROJECTA_API bool IsAsciiIdentifier(const FString& Value);
}
