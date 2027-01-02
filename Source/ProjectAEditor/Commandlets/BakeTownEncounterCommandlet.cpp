#include "BakeTownEncounterCommandlet.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/VerticalBox.h"
#include "FileHelpers.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "UI/Gameplay/TownEncounterOption.h"
#include "UI/Gameplay/TownEncounterWidget.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "WheatShopLayout.h"
#include "WidgetBlueprint.h"

namespace TownEncounterLayout
{
    using WheatLayout::Box;
    using WheatLayout::Label;
    using WheatLayout::Place;
    const FColor Ivory(251, 238, 208);
    const FColor Muted(196, 188, 166);
    const FColor Gold(240, 200, 118);
    const FColor Coral(255, 161, 132);

    UTextBlock* MakeText(UWidgetTree* Tree, const TCHAR* Name, const TCHAR* Text, int32 Size, FColor Color)
    {
        UTextBlock* Block = Tree->ConstructWidget<UProjectATextBlock>(UProjectATextBlock::StaticClass(), FName(Name));
        Block->bIsVariable = true;
        FSlateFontInfo Font = Block->GetFont();
        Font.Size = Size;
        Block->SetFont(Font);
        Block->SetText(FText::FromString(Text));
        Block->SetColorAndOpacity(FLinearColor::FromSRGBColor(Color));
        return Block;
    }

    void Button(UCanvasPanel* Canvas, const TCHAR* Name, const TCHAR* LabelName, const TCHAR* Text, float X, float Y, float W, float H, int32 Size)
    {
        UButton* Control = CastChecked<UButton>(Place(Canvas, UButton::StaticClass(), Name, X, Y, W, H));
        UButtonSlot* Slot = CastChecked<UButtonSlot>(Control->AddChild(MakeText(CastChecked<UWidgetTree>(Canvas->GetOuter()), LabelName, Text, Size, FColor::White)));
        Slot->SetHorizontalAlignment(HAlign_Center);
        Slot->SetVerticalAlignment(VAlign_Center);
    }

    UTextBlock* Paragraph(UCanvasPanel* Canvas, const TCHAR* Name, float X, float Y, float W, float H, int32 Size, FColor Color)
    {
        UTextBlock* Block = CastChecked<UTextBlock>(Place(Canvas, UProjectATextBlock::StaticClass(), Name, X, Y, W, H));
        FSlateFontInfo Font = Block->GetFont();
        Font.Size = Size;
        Block->SetFont(Font);
        Block->SetColorAndOpacity(FLinearColor::FromSRGBColor(Color));
        Block->SetAutoWrapText(true);
        Block->SetVisibility(ESlateVisibility::HitTestInvisible);
        return Block;
    }

    void BuildOption(UWidgetTree* Tree)
    {
        UCanvasPanel* Canvas = WheatLayout::Root(Tree);
        Place(Canvas, UButton::StaticClass(), TEXT("Button_Option"), 0, 0, 700, 58);
        Box(Canvas, TEXT("SelectedMark"), 0, 0, 6, 58, Gold);
        Label(Canvas, TEXT("OptionName"), TEXT("선택지"), 22, 6, 560, 25, 17, Ivory);
        Label(Canvas, TEXT("OptionDescription"), TEXT("설명"), 22, 31, 580, 22, 14, Muted);
        Label(Canvas, TEXT("OptionNote"), TEXT("50%"), 600, 17, 84, 25, 17, Gold, ETextJustify::Right);
    }

    void BuildScreen(UWidgetTree* Tree)
    {
        UCanvasPanel* Root = WheatLayout::Root(Tree);
        UCanvasPanel* Stage = CastChecked<UCanvasPanel>(Place(Root, UCanvasPanel::StaticClass(), TEXT("Stage"), -40, 0, 1180, 860));
        UCanvasPanelSlot* Slot = CastChecked<UCanvasPanelSlot>(Stage->Slot);
        Slot->SetAnchors(FAnchors(1.f, 0.5f));
        Slot->SetAlignment(FVector2D(1.0, 0.5));
        Stage->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        Place(Stage, UBorder::StaticClass(), TEXT("EncounterPanel"), 0, 0, 1180, 860);
        Label(Stage, TEXT("EncounterTitle"), TEXT("특수 인카운터"), 48, 24, 700, 46, 32, Gold);
        Label(Stage, TEXT("Balance"), TEXT("보유 골드  0G"), 812, 30, 320, 28, 18, Gold, ETextJustify::Right)->SetVisibility(ESlateVisibility::Visible);
        Label(Stage, TEXT("EncounterSpeech"), UTownEncounterWidget::UnwrittenSpeech, 48, 70, 1084, 28, 18, Ivory);
        Paragraph(Stage, TEXT("EncounterGuide"), 48, 100, 1084, 50, 16, Muted);

        Place(Stage, UBorder::StaticClass(), TEXT("GuestPanel"), 48, 150, 350, 420);
        Label(Stage, TEXT("GuestName"), TEXT("이름"), 74, 172, 300, 32, 22, Ivory);
        const TCHAR* Stats[] = {TEXT("StatHealth"), TEXT("StatMana"), TEXT("StatStrength"), TEXT("StatAgility"), TEXT("StatIntelligence")};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Stats); ++Index) Label(Stage, Stats[Index], TEXT("능력치"), 74, 222 + Index * 42, 300, 28, 18, Ivory);
        Paragraph(Stage, TEXT("StatEffects"), 74, 444, 300, 110, 15, Coral);

        Label(Stage, TEXT("UsesText"), TEXT("남은 횟수  1 / 1"), 48, 590, 350, 28, 18, Ivory);
        UBorder* Dice = CastChecked<UBorder>(Place(Stage, UBorder::StaticClass(), TEXT("DicePanel"), 48, 630, 84, 84));
        Dice->SetVisibility(ESlateVisibility::HitTestInvisible);
        Dice->SetHorizontalAlignment(HAlign_Center);
        Dice->SetVerticalAlignment(VAlign_Center);
        Dice->SetContent(MakeText(Tree, TEXT("DiceFace"), TEXT("6"), 40, Gold));

        UScrollBox* Scroll = CastChecked<UScrollBox>(Place(Stage, UScrollBox::StaticClass(), TEXT("OptionScroll"), 424, 150, 716, 566));
        UVerticalBox* List = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("OptionList"));
        List->bIsVariable = true;
        Scroll->AddChild(List);

        UCanvasPanel* Wager = CastChecked<UCanvasPanel>(Place(Stage, UCanvasPanel::StaticClass(), TEXT("WagerPanel"), 424, 300, 716, 150));
        Label(Wager, TEXT("WagerTitle"), TEXT("걸 골드"), 0, 0, 200, 28, 18, Muted);
        Button(Wager, TEXT("Button_WagerLess"), TEXT("WagerLessLabel"), TEXT("－"), 0, 40, 64, 56, 22);
        Label(Wager, TEXT("WagerAmount"), TEXT("1G"), 74, 50, 170, 38, 26, Gold, ETextJustify::Center);
        Button(Wager, TEXT("Button_WagerMore"), TEXT("WagerMoreLabel"), TEXT("＋"), 254, 40, 64, 56, 22);
        Button(Wager, TEXT("Button_WagerMinimum"), TEXT("WagerMinimumLabel"), TEXT("1G"), 342, 40, 110, 56, 17);
        Button(Wager, TEXT("Button_WagerHalf"), TEXT("WagerHalfLabel"), TEXT("절반"), 462, 40, 110, 56, 17);
        Button(Wager, TEXT("Button_WagerAll"), TEXT("WagerAllLabel"), TEXT("전부"), 582, 40, 118, 56, 17);

        Label(Stage, TEXT("EncounterResult"), TEXT("결과"), 48, 728, 1084, 28, 19, Gold);
        Label(Stage, TEXT("EncounterStatus"), TEXT("안내"), 48, 780, 560, 28, 17, Coral);
        Button(Stage, TEXT("Button_Use"), TEXT("UseLabel"), TEXT("실행"), 640, 766, 280, 60, 19);
        Button(Stage, TEXT("Button_Leave"), TEXT("LeaveLabel"), TEXT("나가기"), 936, 766, 196, 60, 18);
    }

    // Put an emblem in front of the nameplate text once and leave the rest of the layout as authored.
    // 이름표 글자 앞에 문장 자리를 한 번만 추가하고 나머지 배치는 그대로 둡니다.
    bool AddNameplateEmblem(bool bCheckOnly)
    {
        UWidgetBlueprint* BP = LoadObject<UWidgetBlueprint>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_TownNameplate.WBP_TownNameplate"));
        UWidgetTree* Tree = BP ? BP->WidgetTree : nullptr;
        UBorder* Border = Tree ? Cast<UBorder>(Tree->FindWidget(TEXT("NameplateBorder"))) : nullptr;
        UWidget* Text = Tree ? Tree->FindWidget(TEXT("NameplateText")) : nullptr;
        if (!Border || !Text)
        {
            UE_LOG(LogTemp, Error, TEXT("WBP_TownNameplate의 배경과 글자를 찾지 못했습니다."));
            return false;
        }
        if (bCheckOnly || Tree->FindWidget(TEXT("NameplateEmblem"))) return true;
        if (Border->GetContent() != Text)
        {
            UE_LOG(LogTemp, Error, TEXT("이름표 배치가 바뀌어 문장을 자동으로 넣지 않습니다. 디자이너에서 NameplateEmblem 이미지를 추가하세요."));
            return false;
        }
        UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("NameplateRow"));
        UImage* Emblem = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("NameplateEmblem"));
        Emblem->bIsVariable = true;
        Emblem->SetDesiredSizeOverride(FVector2D(26.0, 26.0));
        Emblem->SetVisibility(ESlateVisibility::Collapsed);
        Border->SetContent(Row);
        UHorizontalBoxSlot* EmblemSlot = Row->AddChildToHorizontalBox(Emblem);
        EmblemSlot->SetVerticalAlignment(VAlign_Center);
        EmblemSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
        Row->AddChildToHorizontalBox(Text)->SetVerticalAlignment(VAlign_Center);
        for (const UWidget* Added : TArray<UWidget*>{Row, Emblem}) BP->OnVariableAdded(Added->GetFName());
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
        FKismetEditorUtilities::CompileBlueprint(BP);
        return BP->Status != BS_Error && UEditorLoadingAndSavingUtils::SavePackages({BP->GetOutermost()}, false);
    }
}

int32 UBakeTownEncounterCommandlet::Main(const FString& Params)
{
    const bool bReplace = FParse::Param(*Params, TEXT("Replace"));
    return UiBake::Run(Params, [bReplace](bool bCheckOnly)
    {
        const UiBake::FOptions Options{bReplace, bCheckOnly};
        const FString Folder = TEXT("/Game/User_JeHoon/UI/Gameplay");
        return WheatLayout::BakeAt(Folder, UTownEncounterOption::StaticClass(), TEXT("WBP_TownEncounterOption"), Options, TownEncounterLayout::BuildOption)
            && WheatLayout::BakeAt(Folder, UTownEncounterWidget::StaticClass(), TEXT("WBP_TownEncounterWidget"), Options, TownEncounterLayout::BuildScreen)
            && TownEncounterLayout::AddNameplateEmblem(bCheckOnly);
    });
}