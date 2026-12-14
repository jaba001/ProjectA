#include "UI/Theme/ProjectATextBlock.h"
#include "UI/Theme/ProjectALineBreakIterator.h"
#include "Widgets/Text/STextBlock.h"

TSharedRef<SWidget> UProjectATextBlock::RebuildWidget()
{
    // The line-break policy is a construction argument, so the Slate widget is created here; SynchronizeProperties applies the rest.
    // 줄바꿈 정책은 생성 인자이므로 여기서 Slate 위젯을 만들고 나머지 속성은 SynchronizeProperties가 적용합니다.
    MyTextBlock = SNew(STextBlock).SimpleTextMode(bSimpleTextMode).LineBreakPolicy(MakeShared<FProjectALineBreakIterator>());
    return MyTextBlock.ToSharedRef();
}

void UProjectATextBlock::SynchronizeProperties()
{
    Super::SynchronizeProperties();
    // Never split inside a word: at small UI scales rounded glyphs make a tight word slightly wider than its box, and per-character wrapping turned that into broken words.
    // 단어 안에서는 절대 자르지 않습니다. 작은 UI 배율에서 반올림된 글자가 좁은 칸보다 조금 넓어지면 글자 단위 줄바꿈이 단어를 깨뜨렸습니다.
    if (MyTextBlock.IsValid())
    {
        MyTextBlock->SetWrappingPolicy(ETextWrappingPolicy::DefaultWrapping);
    }
}
