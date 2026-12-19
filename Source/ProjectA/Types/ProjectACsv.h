#pragma once

#include "CoreMinimal.h"
#include "Serialization/Csv/CsvParser.h"

namespace ProjectACsv
{
    // Reads DataCatalogs/<FileName> relative to the project directory.
    // 프로젝트 디렉터리 기준 DataCatalogs/<FileName>을 읽습니다.
    PROJECTA_API bool LoadDataCatalog(const TCHAR* FileName, FString& OutText);

    // Modification time of DataCatalogs/<FileName>, so a parsed table can be reused until the file changes.
    // DataCatalogs/<FileName>의 수정 시각이며, 파일이 바뀔 때까지 해석한 표를 재사용하는 데 씁니다.
    PROJECTA_API FDateTime GetDataCatalogTimeStamp(const TCHAR* FileName);

    // True when the first row exists and exactly equals Headers in count and order.
    // 첫 행이 있고 개수와 순서가 Headers와 정확히 같으면 참입니다.
    PROJECTA_API bool HasExactHeader(const FCsvParser::FRows& Rows, TConstArrayView<const TCHAR*> Headers);

    // Unsigned decimal of at most 64 characters: digits with at most one inner point (none for integers), finite and no larger than MAX_flt.
    // Callers trim first when their column allows surrounding spaces.
    // 64자 이내의 무부호 십진수입니다. 숫자와 안쪽 소수점 하나까지(정수는 소수점 없음)만 허용하며 유한하고 MAX_flt 이하여야 합니다.
    // 앞뒤 공백을 허용하는 열은 호출부가 먼저 제거합니다.
    PROJECTA_API bool ParseUnsignedNumber(FStringView Text, double& OutValue, bool bInteger = false);

    // The unsigned decimal grammar narrowed to a finite float.
    // 무부호 십진수 문법을 유한한 float로 좁힙니다.
    PROJECTA_API bool ParseUnsignedFloat(FStringView Text, float& OutValue);

    // Decimal columns may use a leading sign or omit the zero before the decimal point.
    // 일반 소수 열은 부호를 붙이거나 소수점 앞의 0을 생략할 수 있습니다.
    PROJECTA_API bool ParseDecimalFloat(FStringView Text, float& OutValue);

    // The unsigned integer grammar, at most MAX_int32.
    // 무부호 정수 문법이며 MAX_int32 이하입니다.
    PROJECTA_API bool ParseUnsignedInt(FStringView Text, int32& OutValue);

    // Error naming the file, the 1-based row counting the header, and the column header of a rejected number.
    // 거절한 숫자의 파일명, 헤더를 포함해 1부터 센 행 번호와 열 이름을 담은 오류입니다.
    PROJECTA_API FText MakeNumberError(const TCHAR* FileName, const FCsvParser::FRows& Rows, int32 RowIndex, int32 Column);
}
