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
}
