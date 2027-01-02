#pragma once

#include "CoreMinimal.h"
#include "Components/TextBlock.h"
#include "ProjectATextBlock.generated.h"

// Text block that wraps Korean and other spaced languages only at word boundaries.
// 한국어 등 띄어쓰기 언어를 단어 경계에서만 줄바꿈하는 텍스트 블록입니다.
UCLASS(meta = (DisplayName = "ProjectA Text"))
class PROJECTA_API UProjectATextBlock : public UTextBlock
{
    GENERATED_BODY()

public:
    void EnableStatusIcons(UTextBlock* InHelp = nullptr);
    void EnableItemLabel() { bItemLabel = true; }
    static bool ContainsStatus(const FText& Text);
    static bool MakeStatusBrush(const FString& Name, float Size, FSlateBrush& Brush);
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
    virtual void OnTextChanged() override;
    virtual void OnFontChanged() override;
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void SynchronizeProperties() override;

private:
    bool bItemLabel = false;
    TWeakObjectPtr<UTextBlock> Help;
    UPROPERTY(Transient)
    TObjectPtr<UTexture2D> StatusSheet;

    TSharedPtr<class SRichTextBlock> RichText;
};
