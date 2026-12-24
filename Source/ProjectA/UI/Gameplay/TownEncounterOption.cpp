#include "UI/Gameplay/TownEncounterOption.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "UI/Theme/DemonicUITheme.h"

void UTownEncounterOption::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    UDemonicUITheme::Get().StyleButton(Button_Option);
    Button_Option->OnClicked.AddUniqueDynamic(this, &UTownEncounterOption::Pick);
}

void UTownEncounterOption::Show(const FText& Name, const FText& Description, const FText& Note, bool bSelected, bool bSelectable)
{
    OptionName->SetText(Name);
    OptionDescription->SetText(Description);
    OptionNote->SetText(Note);
    SelectedMark->SetVisibility(bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    Button_Option->SetIsEnabled(bSelectable);
}

void UTownEncounterOption::Pick()
{
    OnPicked.ExecuteIfBound();
}