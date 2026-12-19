// Copyright Epic Games, Inc. All Rights Reserved.

#include "GenerateUiScaffoldCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "HAL/FileManager.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ListView.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/Viewport.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WrapBox.h"
#include "Engine/Texture2D.h"
#include "FileHelpers.h"
#include "IAssetTools.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "MainMenuLayout.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UI/Gameplay/CharacterEquipmentPanel.h"
#include "UI/Gameplay/CharacterInventoryPanel.h"
#include "UI/Gameplay/GameplayActionButton.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "UI/MainMenu/CharacterCreationWidget.h"
#include "UI/Theme/DemonicUITheme.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace
{
struct FUiScaffoldWidgetSpec
{
	FString Name;
	FString Type;
	FString Parent;
	FString Text;
	FString EntryWidgetClass;
	FString Texture;
	FVector2D BrushSize = FVector2D::ZeroVector;
	FBox2f UVRegion = FBox2f(ForceInit);
	int32 FontSize = 0;
	FString HorizontalAlignment = TEXT("Center");
	FString VerticalAlignment = TEXT("Center");
	FString SizeRule = TEXT("Auto");
	FMargin Padding = FMargin(0.0f);
	FLinearColor Color = FLinearColor::White;
	float FillValue = 1.0f;
	float WidthOverride = 0.0f;
	float HeightOverride = 0.0f;
	bool bBind = false;
	bool bCollapsed = false;
	bool bAutoWrapText = false;
	bool bHasPadding = false;
	bool bHasColor = false;
	bool bHasWidthOverride = false;
	bool bHasHeightOverride = false;
};

struct FUiScaffoldSpec
{
	FString NativeClass;
	FString NativeHeaderPath;
	FString NativeSourcePath;
	FString BlueprintName;
	FString AssetPath;
	FString ParentClass;
	bool bGenerateNativeSource = true;
	TArray<FUiScaffoldWidgetSpec> Widgets;
};

const FString DefaultSpecPath = TEXT("Source/ProjectAEditor/UiScaffoldSpecs/MainMenuRootWidget.json");

const TCHAR* BoolText(bool bValue)
{
	if (bValue)
	{
		return TEXT("true");
	}

	return TEXT("false");
}

FString MakeProjectFullPath(const FString& Path)
{
	if (FPaths::IsRelative(Path))
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Path);
	}

	return FPaths::ConvertRelativePathToFull(Path);
}

FString GetReflectedClassName(const FString& NativeClassName)
{
	if (NativeClassName.StartsWith(TEXT("U")) && NativeClassName.Len() > 1)
	{
		return NativeClassName.RightChop(1);
	}

	return NativeClassName;
}

bool TryReadRequiredString(const TSharedPtr<FJsonObject>& JsonObject, const FString& FieldName, FString& OutValue)
{
	if (!JsonObject.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] JSON object is invalid while reading field '%s'."), *FieldName);
		return false;
	}

	if (!JsonObject->TryGetStringField(FieldName, OutValue) || OutValue.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Missing or empty required JSON field: %s"), *FieldName);
		return false;
	}

	return true;
}

bool TryReadNumberArray(const TSharedPtr<FJsonObject>& JsonObject, const FString& FieldName, int32 ExpectedCount, TArray<double>& OutValues, bool& bOutFound)
{
	bOutFound = false;
	const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;

	if (!JsonObject->TryGetArrayField(FieldName, Values))
	{
		return true;
	}

	bOutFound = true;
	if (!Values || Values->Num() != ExpectedCount)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] JSON field '%s' must contain exactly %d numbers."), *FieldName, ExpectedCount);
		return false;
	}

	for (const TSharedPtr<FJsonValue>& Value : *Values)
	{
		double Number = 0.0;
		if (!Value.IsValid() || !Value->TryGetNumber(Number))
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] JSON field '%s' contains a non-number value."), *FieldName);
			return false;
		}

		OutValues.Add(Number);
	}

	return true;
}

bool IsSupportedParentClass(const FString& ParentClass)
{
	return ParentClass == TEXT("UUserWidget") || ParentClass == TEXT("UCommonUserWidget") || ParentClass == TEXT("UCommonActivatableWidget");
}

EHorizontalAlignment GetHorizontalAlignment(const FString& Alignment)
{
	if (Alignment == TEXT("Fill"))
	{
		return HAlign_Fill;
	}

	if (Alignment == TEXT("Left"))
	{
		return HAlign_Left;
	}

	if (Alignment == TEXT("Right"))
	{
		return HAlign_Right;
	}

	return HAlign_Center;
}

EVerticalAlignment GetVerticalAlignment(const FString& Alignment)
{
	if (Alignment == TEXT("Fill"))
	{
		return VAlign_Fill;
	}

	if (Alignment == TEXT("Top"))
	{
		return VAlign_Top;
	}

	if (Alignment == TEXT("Bottom"))
	{
		return VAlign_Bottom;
	}

	return VAlign_Center;
}

// Single table of scaffold widget types: spec type name, C++ type name, class getter, child rules.
// 스캐폴드 위젯 타입 단일 표: 스펙 타입 이름, C++ 타입 이름, 클래스 함수, 자식 규칙.
struct FScaffoldWidgetType
{
	const TCHAR* Name;
	const TCHAR* CppType;
	UClass* (*StaticClassFn)();
	bool bCanHaveChildren;
	bool bSingleContent;
};

const FScaffoldWidgetType ScaffoldWidgetTypes[] =
{
	{ TEXT("CanvasPanel"), TEXT("UCanvasPanel"), &UCanvasPanel::StaticClass, true, false },
	{ TEXT("Overlay"), TEXT("UOverlay"), &UOverlay::StaticClass, true, false },
	{ TEXT("WidgetSwitcher"), TEXT("UWidgetSwitcher"), &UWidgetSwitcher::StaticClass, true, false },
	{ TEXT("Button"), TEXT("UButton"), &UButton::StaticClass, true, true },
	{ TEXT("GameplayActionButton"), TEXT("UGameplayActionButton"), &UGameplayActionButton::StaticClass, true, true },
	{ TEXT("ProjectATextBlock"), TEXT("UProjectATextBlock"), &UProjectATextBlock::StaticClass, false, false },
	{ TEXT("AppearanceCycleButton"), TEXT("UAppearanceCycleButton"), &UAppearanceCycleButton::StaticClass, true, true },
	{ TEXT("DemonicComboBoxString"), TEXT("UDemonicComboBoxString"), &UDemonicComboBoxString::StaticClass, false, false },
	{ TEXT("ScrollBox"), TEXT("UScrollBox"), &UScrollBox::StaticClass, true, false },
	{ TEXT("ListView"), TEXT("UListView"), &UListView::StaticClass, false, false },
	{ TEXT("WrapBox"), TEXT("UWrapBox"), &UWrapBox::StaticClass, false, false },
	{ TEXT("Viewport"), TEXT("UViewport"), &UViewport::StaticClass, false, false },
	{ TEXT("TextBlock"), TEXT("UTextBlock"), &UTextBlock::StaticClass, false, false },
	{ TEXT("VerticalBox"), TEXT("UVerticalBox"), &UVerticalBox::StaticClass, true, false },
	{ TEXT("Border"), TEXT("UBorder"), &UBorder::StaticClass, true, true },
	{ TEXT("EditableTextBox"), TEXT("UEditableTextBox"), &UEditableTextBox::StaticClass, false, false },
	{ TEXT("HorizontalBox"), TEXT("UHorizontalBox"), &UHorizontalBox::StaticClass, true, false },
	{ TEXT("Image"), TEXT("UImage"), &UImage::StaticClass, false, false },
	{ TEXT("ScaleBox"), TEXT("UScaleBox"), &UScaleBox::StaticClass, true, true },
	{ TEXT("Spacer"), TEXT("USpacer"), &USpacer::StaticClass, false, false },
	{ TEXT("CharacterEquipmentPanel"), TEXT("UCharacterEquipmentPanel"), &UCharacterEquipmentPanel::StaticClass, false, false },
	{ TEXT("CharacterInventoryPanel"), TEXT("UCharacterInventoryPanel"), &UCharacterInventoryPanel::StaticClass, false, false },
	{ TEXT("SizeBox"), TEXT("USizeBox"), &USizeBox::StaticClass, true, true },
	{ TEXT("CommonActivatableWidgetStack"), TEXT("UCommonActivatableWidgetStack"), &UCommonActivatableWidgetStack::StaticClass, false, false }
};

// Case-insensitive lookup, matching the previous FString comparisons.
// 이전 FString 비교와 같게 대소문자를 구분하지 않고 찾는다.
const FScaffoldWidgetType* FindWidgetType(const FString& Type)
{
	for (const FScaffoldWidgetType& Row : ScaffoldWidgetTypes)
	{
		if (Type == Row.Name)
		{
			return &Row;
		}
	}

	return nullptr;
}

bool IsSupportedWidgetType(const FString& Type)
{
	return FindWidgetType(Type) != nullptr;
}

FString GetWidgetCppType(const FString& Type)
{
	const FScaffoldWidgetType* Row = FindWidgetType(Type);
	return Row ? FString(Row->CppType) : FString();
}

UClass* GetWidgetClass(const FString& Type)
{
	const FScaffoldWidgetType* Row = FindWidgetType(Type);
	return Row ? Row->StaticClassFn() : nullptr;
}

bool CanParentHaveChildren(const FString& Type)
{
	const FScaffoldWidgetType* Row = FindWidgetType(Type);
	return Row && Row->bCanHaveChildren;
}

bool IsSingleContentParent(const FString& Type)
{
	const FScaffoldWidgetType* Row = FindWidgetType(Type);
	return Row && Row->bSingleContent;
}

bool ParseSpecFile(const FString& SpecFullPath, FUiScaffoldSpec& OutSpec)
{
	FString JsonText;
	if (!FFileHelper::LoadFileToString(JsonText, *SpecFullPath))
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Failed to read JSON spec: %s"), *SpecFullPath);
		return false;
	}

	TSharedPtr<FJsonObject> RootObject;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, RootObject) || !RootObject.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Failed to parse JSON spec: %s"), *SpecFullPath);
		return false;
	}

	bool bValid = true;
	bValid &= TryReadRequiredString(RootObject, TEXT("nativeClass"), OutSpec.NativeClass);
	bValid &= TryReadRequiredString(RootObject, TEXT("nativeHeaderPath"), OutSpec.NativeHeaderPath);
	bValid &= TryReadRequiredString(RootObject, TEXT("nativeSourcePath"), OutSpec.NativeSourcePath);
	bValid &= TryReadRequiredString(RootObject, TEXT("blueprintName"), OutSpec.BlueprintName);
	bValid &= TryReadRequiredString(RootObject, TEXT("assetPath"), OutSpec.AssetPath);
	bValid &= TryReadRequiredString(RootObject, TEXT("parentClass"), OutSpec.ParentClass);
	RootObject->TryGetBoolField(TEXT("generateNativeSource"), OutSpec.bGenerateNativeSource);

	const TArray<TSharedPtr<FJsonValue>>* WidgetsArray = nullptr;
	if (!RootObject->TryGetArrayField(TEXT("widgets"), WidgetsArray) || !WidgetsArray || WidgetsArray->Num() == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Missing or empty required JSON array: widgets"));
		bValid = false;
	}

	if (!bValid)
	{
		return false;
	}

	for (const TSharedPtr<FJsonValue>& WidgetValue : *WidgetsArray)
	{
		TSharedPtr<FJsonObject> WidgetObject = WidgetValue->AsObject();
		if (!WidgetObject.IsValid())
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Every widgets entry must be a JSON object."));
			return false;
		}

		FUiScaffoldWidgetSpec WidgetSpec;
		bool bWidgetValid = true;
		bWidgetValid &= TryReadRequiredString(WidgetObject, TEXT("name"), WidgetSpec.Name);
		bWidgetValid &= TryReadRequiredString(WidgetObject, TEXT("type"), WidgetSpec.Type);
		WidgetObject->TryGetStringField(TEXT("parent"), WidgetSpec.Parent);
		WidgetObject->TryGetBoolField(TEXT("bind"), WidgetSpec.bBind);
		WidgetObject->TryGetBoolField(TEXT("collapsed"), WidgetSpec.bCollapsed);
		WidgetObject->TryGetBoolField(TEXT("autoWrapText"), WidgetSpec.bAutoWrapText);
		WidgetObject->TryGetStringField(TEXT("text"), WidgetSpec.Text);
		WidgetObject->TryGetStringField(TEXT("entryWidgetClass"), WidgetSpec.EntryWidgetClass);
		if (WidgetSpec.Type == TEXT("Image"))
		{
			WidgetObject->TryGetStringField(TEXT("texture"), WidgetSpec.Texture);
			TArray<double> Size;
			bool bHasSize = false;
			bWidgetValid &= TryReadNumberArray(WidgetObject, TEXT("brushSize"), 2, Size, bHasSize);
			if (bHasSize && Size.Num() == 2) WidgetSpec.BrushSize = FVector2D(Size[0], Size[1]);
			TArray<double> UV;
			bool bHasUV = false;
			bWidgetValid &= TryReadNumberArray(WidgetObject, TEXT("uv"), 4, UV, bHasUV);
			if (bHasUV && UV.Num() == 4) WidgetSpec.UVRegion = FBox2f(FVector2f(UV[0], UV[1]), FVector2f(UV[2], UV[3]));
		}
		WidgetObject->TryGetNumberField(TEXT("fontSize"), WidgetSpec.FontSize);
		WidgetObject->TryGetStringField(TEXT("horizontalAlignment"), WidgetSpec.HorizontalAlignment);
		WidgetObject->TryGetStringField(TEXT("verticalAlignment"), WidgetSpec.VerticalAlignment);
		WidgetObject->TryGetStringField(TEXT("sizeRule"), WidgetSpec.SizeRule);

		double FillValue = 1.0;
		if (WidgetObject->TryGetNumberField(TEXT("fill"), FillValue))
		{
			WidgetSpec.FillValue = static_cast<float>(FillValue);
		}

		double WidthOverride = 0.0;
		if (WidgetObject->TryGetNumberField(TEXT("widthOverride"), WidthOverride))
		{
			WidgetSpec.WidthOverride = static_cast<float>(WidthOverride);
			WidgetSpec.bHasWidthOverride = true;
		}

		double HeightOverride = 0.0;
		if (WidgetObject->TryGetNumberField(TEXT("heightOverride"), HeightOverride))
		{
			WidgetSpec.HeightOverride = static_cast<float>(HeightOverride);
			WidgetSpec.bHasHeightOverride = true;
		}

		TArray<double> PaddingValues;
		bool bPaddingFound = false;
		bWidgetValid &= TryReadNumberArray(WidgetObject, TEXT("padding"), 4, PaddingValues, bPaddingFound);
		if (bPaddingFound && PaddingValues.Num() == 4)
		{
			WidgetSpec.Padding = FMargin(static_cast<float>(PaddingValues[0]), static_cast<float>(PaddingValues[1]), static_cast<float>(PaddingValues[2]), static_cast<float>(PaddingValues[3]));
			WidgetSpec.bHasPadding = true;
		}

		TArray<double> ColorValues;
		bool bColorFound = false;
		bWidgetValid &= TryReadNumberArray(WidgetObject, TEXT("color"), 4, ColorValues, bColorFound);
		if (bColorFound && ColorValues.Num() == 4)
		{
			WidgetSpec.Color = FLinearColor(static_cast<float>(ColorValues[0]), static_cast<float>(ColorValues[1]), static_cast<float>(ColorValues[2]), static_cast<float>(ColorValues[3]));
			WidgetSpec.bHasColor = true;
		}

		if (!bWidgetValid)
		{
			return false;
		}

		OutSpec.Widgets.Add(WidgetSpec);
	}

	return true;
}

bool ValidateSpec(const FUiScaffoldSpec& Spec)
{
	bool bValid = true;

	if (!Spec.NativeClass.StartsWith(TEXT("U")) || Spec.NativeClass.Len() <= 1)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] nativeClass must begin with U and contain a reflected class name: %s"), *Spec.NativeClass);
		bValid = false;
	}

	if (Spec.AssetPath != TEXT("/Game/User_JeHoon") && !Spec.AssetPath.StartsWith(TEXT("/Game/User_JeHoon/"), ESearchCase::CaseSensitive))
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] assetPath must be inside /Game/User_JeHoon: %s"), *Spec.AssetPath);
		bValid = false;
	}

	if (!IsSupportedParentClass(Spec.ParentClass))
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Unsupported parentClass: %s"), *Spec.ParentClass);
		bValid = false;
	}

	if (Spec.bGenerateNativeSource && Spec.ParentClass != TEXT("UUserWidget"))
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Native source generation currently supports only UUserWidget as parentClass."));
		bValid = false;
	}

	TSet<FName> Names;
	TMap<FString, int32> IndexByName;
	int32 RootCount = 0;

	for (int32 Index = 0; Index < Spec.Widgets.Num(); ++Index)
	{
		const FUiScaffoldWidgetSpec& Widget = Spec.Widgets[Index];
		if (Widget.FontSize < 0 || Widget.FontSize > 256
			|| (Widget.FontSize > 0 && Widget.Type != TEXT("TextBlock")
				&& Widget.Type != TEXT("ProjectATextBlock")))
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] fontSize must be 1..256 and belongs only to TextBlock: %s"), *Widget.Name);
			bValid = false;
		}

		const FName WidgetName(*Widget.Name);
		if (WidgetName.IsNone() || Names.Contains(WidgetName))
		{
			UE_LOG(LogTemp, Error, TEXT("위젯 이름이 비어 있거나 중복되었습니다. %s"), *Widget.Name);
			bValid = false;
		}
		else
		{
			Names.Add(WidgetName);
			IndexByName.Add(Widget.Name, Index);
		}

		if (!IsSupportedWidgetType(Widget.Type))
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Unsupported widget type for %s: %s"), *Widget.Name, *Widget.Type);
			bValid = false;
		}

		if (Widget.SizeRule != TEXT("Auto") && Widget.SizeRule != TEXT("Fill"))
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Unsupported sizeRule for %s: %s"), *Widget.Name, *Widget.SizeRule);
			bValid = false;
		}

		if (Widget.SizeRule == TEXT("Fill") && Widget.FillValue <= 0.0f)
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Fill value must be greater than zero for %s."), *Widget.Name);
			bValid = false;
		}

		if (Widget.bHasWidthOverride && Widget.WidthOverride <= 0.0f)
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] widthOverride must be greater than zero for %s."), *Widget.Name);
			bValid = false;
		}

		if (Widget.bHasHeightOverride && Widget.HeightOverride <= 0.0f)
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] heightOverride must be greater than zero for %s."), *Widget.Name);
			bValid = false;
		}

		if (Widget.Parent.IsEmpty())
		{
			++RootCount;
		}
	}

	if (RootCount != 1)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Spec must contain exactly one root widget. RootCount=%d"), RootCount);
		bValid = false;
	}

	for (const FUiScaffoldWidgetSpec& Widget : Spec.Widgets)
	{
		if (Widget.Parent.IsEmpty())
		{
			continue;
		}

		if (!IndexByName.Contains(Widget.Parent))
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Missing parent '%s' for widget '%s'."), *Widget.Parent, *Widget.Name);
			bValid = false;
		}
	}

	TMap<FString, int32> ChildCountByParent;
	for (const FUiScaffoldWidgetSpec& Widget : Spec.Widgets)
	{
		if (!Widget.Parent.IsEmpty())
		{
			int32& ChildCount = ChildCountByParent.FindOrAdd(Widget.Parent);
			++ChildCount;
		}
	}

	for (const FUiScaffoldWidgetSpec& Widget : Spec.Widgets)
	{
		const int32* ChildCount = ChildCountByParent.Find(Widget.Name);
		if (!ChildCount)
		{
			continue;
		}

		if (!CanParentHaveChildren(Widget.Type))
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Widget '%s' of type '%s' cannot have children."), *Widget.Name, *Widget.Type);
			bValid = false;
		}

		if (IsSingleContentParent(Widget.Type) && *ChildCount > 1)
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Widget '%s' of type '%s' supports only one child but has %d."), *Widget.Name, *Widget.Type, *ChildCount);
			bValid = false;
		}
	}

	for (const FUiScaffoldWidgetSpec& Widget : Spec.Widgets)
	{
		TSet<FString> VisitedNames;
		FString CurrentParent = Widget.Parent;

		while (!CurrentParent.IsEmpty())
		{
			if (CurrentParent == Widget.Name || VisitedNames.Contains(CurrentParent))
			{
				UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Circular parent reference detected at widget '%s'."), *Widget.Name);
				bValid = false;
				break;
			}

			VisitedNames.Add(CurrentParent);
			const int32* ParentIndex = IndexByName.Find(CurrentParent);
			if (!ParentIndex)
			{
				break;
			}

			CurrentParent = Spec.Widgets[*ParentIndex].Parent;
		}
	}

	return bValid;
}

FString ConvertHeaderPathToIncludePath(const FString& NativeHeaderPath)
{
	FString IncludePath = NativeHeaderPath;
	IncludePath.ReplaceInline(TEXT("\\"), TEXT("/"));

	const FString RuntimePrefix = TEXT("Source/ProjectA/");
	if (IncludePath.StartsWith(RuntimePrefix))
	{
		IncludePath.RightChopInline(RuntimePrefix.Len());
	}

	return IncludePath;
}

void AppendUniqueBoundTypes(const FUiScaffoldSpec& Spec, TArray<FString>& OutTypes)
{
	for (const FUiScaffoldWidgetSpec& Widget : Spec.Widgets)
	{
		if (!Widget.bBind)
		{
			continue;
		}

		const FString CppType = GetWidgetCppType(Widget.Type);
		if (!CppType.IsEmpty())
		{
			OutTypes.AddUnique(CppType);
		}
	}
}

FString BuildNativeHeaderText(const FUiScaffoldSpec& Spec)
{
	TArray<FString> BoundTypes;
	AppendUniqueBoundTypes(Spec, BoundTypes);

	const FString GeneratedHeader = FPaths::GetBaseFilename(Spec.NativeHeaderPath) + TEXT(".generated.h");
	FString Text;
	Text += TEXT("// Copyright Epic Games, Inc. All Rights Reserved.\n\n");
	Text += TEXT("#pragma once\n\n");
	Text += TEXT("#include \"CoreMinimal.h\"\n");
	Text += TEXT("#include \"Blueprint/UserWidget.h\"\n");
	Text += FString::Printf(TEXT("#include \"%s\"\n\n"), *GeneratedHeader);

	for (const FString& BoundType : BoundTypes)
	{
		Text += FString::Printf(TEXT("class %s;\n"), *BoundType);
	}

	if (BoundTypes.Num() > 0)
	{
		Text += TEXT("\n");
	}

	Text += TEXT("UCLASS()\n");
	Text += FString::Printf(TEXT("class PROJECTA_API %s : public UUserWidget\n"), *Spec.NativeClass);
	Text += TEXT("{\n");
	Text += TEXT("\tGENERATED_BODY()\n\n");
	Text += TEXT("protected:\n");
	Text += TEXT("\tvirtual void NativeConstruct() override;\n");

	for (const FUiScaffoldWidgetSpec& Widget : Spec.Widgets)
	{
		if (!Widget.bBind)
		{
			continue;
		}

		Text += TEXT("\n");
		Text += TEXT("\tUPROPERTY(meta = (BindWidget))\n");
		Text += FString::Printf(TEXT("\tTObjectPtr<%s> %s;\n"), *GetWidgetCppType(Widget.Type), *Widget.Name);
	}

	Text += TEXT("};\n");
	return Text;
}

FString BuildNativeSourceText(const FUiScaffoldSpec& Spec)
{
	const FString IncludePath = ConvertHeaderPathToIncludePath(Spec.NativeHeaderPath);
	FString Text;
	Text += TEXT("// Copyright Epic Games, Inc. All Rights Reserved.\n\n");
	Text += FString::Printf(TEXT("#include \"%s\"\n\n"), *IncludePath);
	Text += FString::Printf(TEXT("void %s::NativeConstruct()\n"), *Spec.NativeClass);
	Text += TEXT("{\n");
	Text += TEXT("\tSuper::NativeConstruct();\n\n");
	Text += FString::Printf(TEXT("\tUE_LOG(LogTemp, Log, TEXT(\"[%s] Generated scaffold widget constructed.\"));\n"), *Spec.NativeClass);
	Text += TEXT("}\n");
	return Text;
}

bool WriteTextFileIfNeeded(const FString& RelativeOrFullPath, const FString& DesiredText, bool bOverwrite)
{
	const FString FullPath = MakeProjectFullPath(RelativeOrFullPath);
	FString ExistingText;
	const bool bExists = FPaths::FileExists(FullPath);

	if (bExists && FFileHelper::LoadFileToString(ExistingText, *FullPath) && ExistingText == DesiredText)
	{
		UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] Source file is already up to date: %s"), *FullPath);
		return true;
	}

	if (bExists && !bOverwrite)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Source file exists with different content and -Overwrite was not provided: %s"), *FullPath);
		return false;
	}

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(FullPath), true);
	if (!FFileHelper::SaveStringToFile(DesiredText, *FullPath))
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Failed to write source file: %s"), *FullPath);
		return false;
	}

	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] Source file written: %s"), *FullPath);
	return true;
}

bool GenerateNativeSourceFiles(const FUiScaffoldSpec& Spec, bool bOverwrite)
{
	const FString HeaderText = BuildNativeHeaderText(Spec);
	const FString SourceText = BuildNativeSourceText(Spec);

	if (!WriteTextFileIfNeeded(Spec.NativeHeaderPath, HeaderText, bOverwrite))
	{
		return false;
	}

	return WriteTextFileIfNeeded(Spec.NativeSourcePath, SourceText, bOverwrite);
}

UClass* FindGeneratedNativeClass(const FUiScaffoldSpec& Spec)
{
	const FString ReflectedClassName = GetReflectedClassName(Spec.NativeClass);
	UClass* FoundClass = FindFirstObject<UClass>(*ReflectedClassName, EFindFirstObjectOptions::None, ELogVerbosity::Warning, TEXT("GenerateUiScaffoldCommandlet native class lookup"));

	if (!FoundClass)
	{
		FoundClass = FindFirstObject<UClass>(*Spec.NativeClass, EFindFirstObjectOptions::None, ELogVerbosity::Warning, TEXT("GenerateUiScaffoldCommandlet native class lookup"));
	}

	if (!FoundClass)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Native class is not loaded yet: %s. Regenerate project files and build the editor target, then run again."), *Spec.NativeClass);
		return nullptr;
	}

	if (!FoundClass->IsChildOf(UUserWidget::StaticClass()))
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Native class is not a UUserWidget subclass: %s"), *FoundClass->GetName());
		return nullptr;
	}

	return FoundClass;
}

FString GetObjectPath(const FUiScaffoldSpec& Spec)
{
	const FString PackageName = Spec.AssetPath / Spec.BlueprintName;
	return PackageName + TEXT(".") + Spec.BlueprintName;
}

bool DoesAssetExist(const FUiScaffoldSpec& Spec)
{
	const FString PackageName = Spec.AssetPath / Spec.BlueprintName;
	const FString ObjectPath = GetObjectPath(Spec);

	if (FindObject<UObject>(nullptr, *ObjectPath))
	{
		return true;
	}

	return FPackageName::DoesPackageExist(PackageName);
}

UWidgetBlueprint* LoadExistingWidgetBlueprint(const FUiScaffoldSpec& Spec)
{
	UObject* ExistingAsset = LoadObject<UObject>(nullptr, *GetObjectPath(Spec));
	UWidgetBlueprint* WidgetBlueprint = Cast<UWidgetBlueprint>(ExistingAsset);

	if (!WidgetBlueprint)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Existing asset is not a Widget Blueprint: %s"), *GetObjectPath(Spec));
		return nullptr;
	}

	return WidgetBlueprint;
}

UWidgetBlueprint* CreateWidgetBlueprintAsset(const FUiScaffoldSpec& Spec, UClass* NativeClass)
{
	UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
	if (!Factory)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Failed to allocate UWidgetBlueprintFactory."));
		return nullptr;
	}

	Factory->BlueprintType = BPTYPE_Normal;
	Factory->ParentClass = NativeClass;

	FAssetToolsModule& AssetToolsModule = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools"));
	UObject* CreatedAsset = AssetToolsModule.Get().CreateAsset(Spec.BlueprintName, Spec.AssetPath, UWidgetBlueprint::StaticClass(), Factory, FName(TEXT("GenerateUiScaffoldCommandlet")));
	UWidgetBlueprint* WidgetBlueprint = Cast<UWidgetBlueprint>(CreatedAsset);

	if (!WidgetBlueprint)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Failed to create Widget Blueprint asset at %s."), *GetObjectPath(Spec));
		return nullptr;
	}

	FAssetRegistryModule::AssetCreated(WidgetBlueprint);
	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] Widget Blueprint asset created: %s."), *GetObjectPath(Spec));
	return WidgetBlueprint;
}

UWidgetBlueprint* CreateOrLoadWidgetBlueprint(const FUiScaffoldSpec& Spec, UClass* NativeClass, bool bOverwrite)
{
	const bool bAssetExists = DoesAssetExist(Spec);
	if (bAssetExists && !bOverwrite)
	{
		UE_LOG(LogTemp, Warning, TEXT("[GenerateUiScaffoldCommandlet] Target asset already exists and -Overwrite was not provided. Asset will not be modified: %s"), *GetObjectPath(Spec));
		return nullptr;
	}

	if (bAssetExists)
	{
		UWidgetBlueprint* ExistingBlueprint = LoadExistingWidgetBlueprint(Spec);
		if (ExistingBlueprint && ExistingBlueprint->ParentClass != NativeClass)
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Existing Widget Blueprint parent differs from requested native class. Overwrite aborted: %s"), *GetObjectPath(Spec));
			return nullptr;
		}

		UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] Existing Widget Blueprint loaded for overwrite: %s"), *GetObjectPath(Spec));
		return ExistingBlueprint;
	}

	return CreateWidgetBlueprintAsset(Spec, NativeClass);
}

void RegisterDesignerWidget(UWidgetBlueprint* WidgetBlueprint, UWidget* Widget, bool bBind)
{
	if (!WidgetBlueprint || !Widget)
	{
		return;
	}

	Widget->bIsVariable = bBind;
	if (!WidgetBlueprint->WidgetVariableNameToGuidMap.Contains(Widget->GetFName())) WidgetBlueprint->OnVariableAdded(Widget->GetFName());
}

template <typename TSlot>
void ApplyScaffoldSlotLayout(TSlot* Slot, const FUiScaffoldWidgetSpec& Spec)
{
	Slot->SetHorizontalAlignment(GetHorizontalAlignment(Spec.HorizontalAlignment));
	Slot->SetVerticalAlignment(GetVerticalAlignment(Spec.VerticalAlignment));
	if (Spec.bHasPadding) Slot->SetPadding(Spec.Padding);
}

bool AddChildWidget(UWidget* Parent, UWidget* Child, const FUiScaffoldWidgetSpec& ChildSpec)
{
	UPanelWidget* Panel = Cast<UPanelWidget>(Parent);
	if (!Panel || !Child) return false;
	// AddChild refuses occupied single-child slots and leaves the designer's content in place.
	// 자식이 하나뿐인 슬롯에 기존 위젯이 있으면 AddChild가 추가를 거부하므로 디자이너 작업을 보존합니다.
	UPanelSlot* Slot = Panel->AddChild(Child);
	if (!Slot) return false;

	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Slot))
	{
		CanvasSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		CanvasSlot->SetOffsets(FMargin(0.0f));
		CanvasSlot->SetAlignment(FVector2D(0.0f, 0.0f));
	}
	else if (UOverlaySlot* OverlaySlot = Cast<UOverlaySlot>(Slot)) ApplyScaffoldSlotLayout(OverlaySlot, ChildSpec);
	else if (UHorizontalBoxSlot* HorizontalSlot = Cast<UHorizontalBoxSlot>(Slot))
	{
		ApplyScaffoldSlotLayout(HorizontalSlot, ChildSpec);
		FSlateChildSize Size(ChildSpec.SizeRule == TEXT("Auto") ? ESlateSizeRule::Automatic : ESlateSizeRule::Fill);
		if (Size.SizeRule == ESlateSizeRule::Fill) Size.Value = ChildSpec.FillValue;
		HorizontalSlot->SetSize(Size);
	}
	else if (UVerticalBoxSlot* VerticalSlot = Cast<UVerticalBoxSlot>(Slot))
	{
		ApplyScaffoldSlotLayout(VerticalSlot, ChildSpec);
		if (ChildSpec.SizeRule == TEXT("Fill"))
		{
			FSlateChildSize Size(ESlateSizeRule::Fill);
			Size.Value = ChildSpec.FillValue;
			VerticalSlot->SetSize(Size);
		}
	}
	else if (UButtonSlot* ButtonSlot = Cast<UButtonSlot>(Slot)) ApplyScaffoldSlotLayout(ButtonSlot, ChildSpec);
	else if (UBorder* Border = Cast<UBorder>(Parent))
	{
		if (ChildSpec.bHasPadding) Border->SetPadding(ChildSpec.Padding);
	}
	else if (UScaleBoxSlot* ScaleSlot = Cast<UScaleBoxSlot>(Slot))
	{
		ScaleSlot->SetHorizontalAlignment(GetHorizontalAlignment(ChildSpec.HorizontalAlignment));
		ScaleSlot->SetVerticalAlignment(GetVerticalAlignment(ChildSpec.VerticalAlignment));
	}
	else if (USizeBoxSlot* SizeSlot = Cast<USizeBoxSlot>(Slot)) ApplyScaffoldSlotLayout(SizeSlot, ChildSpec);
	return true;
}

bool ApplyWidgetProperties(const FUiScaffoldWidgetSpec& WidgetSpec, UWidget* Widget)
{
	Widget->SetVisibility(WidgetSpec.bCollapsed ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);

	if (UListView* List = Cast<UListView>(Widget))
	{
		UClass* Row = LoadClass<UUserWidget>(nullptr, *WidgetSpec.EntryWidgetClass);
		FClassProperty* Property = FindFProperty<FClassProperty>(List->GetClass(), TEXT("EntryWidgetClass"));
		if (!Row || !Row->ImplementsInterface(UUserObjectListEntry::StaticClass())
			|| !Property) return false;
		Property->SetObjectPropertyValue_InContainer(List, Row);
	}

	if (WidgetSpec.Type == TEXT("TextBlock") || WidgetSpec.Type == TEXT("ProjectATextBlock"))
	{
		UTextBlock* TextBlock = Cast<UTextBlock>(Widget);
		if (!TextBlock)
		{
			return false;
		}

		if (WidgetSpec.bAutoWrapText) TextBlock->SetAutoWrapText(true);
		if (!WidgetSpec.Text.IsEmpty())
		{
			TextBlock->SetText(FText::FromString(WidgetSpec.Text));
		}
		if (WidgetSpec.FontSize > 0)
		{
			FSlateFontInfo Font = TextBlock->GetFont();
			Font.Size = WidgetSpec.FontSize;
			TextBlock->SetFont(Font);
		}

		if (WidgetSpec.bHasColor)
		{
			TextBlock->SetColorAndOpacity(FSlateColor(WidgetSpec.Color));
		}
	}

	if (UImage* Image = Cast<UImage>(Widget))
	{
		FSlateBrush Brush = Image->GetBrush();
		if (!WidgetSpec.Texture.IsEmpty())
		{
			UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *WidgetSpec.Texture);
			if (!Texture)
			{
				UE_LOG(LogTemp, Error, TEXT("위젯 %s의 텍스처를 찾을 수 없습니다. %s"), *WidgetSpec.Name, *WidgetSpec.Texture);
				return false;
			}
			Brush.SetResourceObject(Texture);
		}
		if (WidgetSpec.BrushSize.X > 0 && WidgetSpec.BrushSize.Y > 0) Brush.SetImageSize(WidgetSpec.BrushSize);
		if (WidgetSpec.UVRegion.bIsValid) Brush.SetUVRegion(WidgetSpec.UVRegion);
		Image->SetBrush(Brush);
		if (WidgetSpec.bHasColor) Image->SetColorAndOpacity(WidgetSpec.Color);
	}

	if (WidgetSpec.bHasColor && WidgetSpec.Type == TEXT("Border"))
	{
		UBorder* Border = Cast<UBorder>(Widget);
		if (!Border)
		{
			return false;
		}

		Border->SetBrushColor(WidgetSpec.Color);
	}

	if (WidgetSpec.Type == TEXT("SizeBox"))
	{
		USizeBox* SizeBox = Cast<USizeBox>(Widget);
		if (!SizeBox)
		{
			return false;
		}

		if (WidgetSpec.bHasWidthOverride)
		{
			SizeBox->SetWidthOverride(WidgetSpec.WidthOverride);
		}

		if (WidgetSpec.bHasHeightOverride)
		{
			SizeBox->SetHeightOverride(WidgetSpec.HeightOverride);
		}
	}

	return true;
}

// Inspect the entire tree before creating widgets or assigning designer GUIDs, even when children precede their parents in the spec.
// 명세에서 자식이 부모보다 앞서더라도 위젯 생성과 디자이너 GUID 배정 전에 전체 트리를 검사합니다.
bool FindMissingDesignerWidgets(const FUiScaffoldSpec& Spec, UWidgetTree* Tree, TArray<int32>& OutMissing, FString& OutError)
{
	OutMissing.Reset();
	OutError.Reset();
	if (!Tree || !Tree->RootWidget)
	{
		OutError = TEXT("추가할 대상에 기존 루트 위젯이 없습니다.");
		return false;
	}
	TMap<FName, UWidget*> ExistingWidgets;
	Tree->ForEachWidget([&ExistingWidgets](UWidget* Widget)
	{
		ExistingWidgets.Add(Widget->GetFName(), Widget);
	});
	TArray<int32> Missing;
	for (int32 Index = 0; Index < Spec.Widgets.Num(); ++Index)
	{
		const FUiScaffoldWidgetSpec& WidgetSpec = Spec.Widgets[Index];
		UClass* WidgetClass = GetWidgetClass(WidgetSpec.Type);
		if (!WidgetClass)
		{
			OutError = FString::Printf(TEXT("위젯 형식을 찾을 수 없습니다. %s"), *WidgetSpec.Type);
			return false;
		}
		UWidget* Existing = ExistingWidgets.FindRef(FName(*WidgetSpec.Name));
		if (Existing)
		{
			if (!Existing->IsA(WidgetClass))
			{
				OutError = FString::Printf(TEXT("기존 위젯의 형식이 명세와 다릅니다. %s"), *WidgetSpec.Name);
				return false;
			}
			continue;
		}
		if (WidgetSpec.Parent.IsEmpty())
		{
			OutError = FString::Printf(TEXT("명세에 지정한 루트 위젯을 찾을 수 없습니다. %s"), *WidgetSpec.Name);
			return false;
		}
		UPanelWidget* Parent = Cast<UPanelWidget>(ExistingWidgets.FindRef(FName(*WidgetSpec.Parent)));
		if (Parent && !Parent->CanAddMoreChildren())
		{
			OutError = FString::Printf(TEXT("%s에 이미 %s 위젯이 있어 새 위젯 %s 추가를 취소했습니다."), *WidgetSpec.Parent, *GetNameSafe(Parent->GetChildAt(0)), *WidgetSpec.Name);
			return false;
		}
		Missing.Add(Index);
	}
	OutMissing = MoveTemp(Missing);
	return true;
}

bool AddMissingDesignerWidgets(const FUiScaffoldSpec& Spec, UWidgetBlueprint* WidgetBlueprint, const TArray<int32>& Missing)
{
	UWidgetTree* Tree = WidgetBlueprint->WidgetTree;
	WidgetBlueprint->Modify();
	TMap<FString, UWidget*> AddedWidgets;
	for (int32 Index : Missing)
	{
		const FUiScaffoldWidgetSpec& WidgetSpec = Spec.Widgets[Index];
		UWidget* Widget = Tree->ConstructWidget<UWidget>(GetWidgetClass(WidgetSpec.Type), FName(*WidgetSpec.Name));
		if (!Widget || !ApplyWidgetProperties(WidgetSpec, Widget))
		{
			UE_LOG(LogTemp, Error, TEXT("명세에 따라 위젯을 만들 수 없습니다. %s"), *WidgetSpec.Name);
			return false;
		}
		RegisterDesignerWidget(WidgetBlueprint, Widget, WidgetSpec.bBind);
		AddedWidgets.Add(WidgetSpec.Name, Widget);
	}
	for (int32 Index : Missing)
	{
		const FUiScaffoldWidgetSpec& WidgetSpec = Spec.Widgets[Index];
		UWidget* Parent = AddedWidgets.FindRef(WidgetSpec.Parent);
		if (!Parent) Parent = Tree->FindWidget(FName(*WidgetSpec.Parent));
		UWidget* Child = AddedWidgets.FindChecked(WidgetSpec.Name);
		if (!AddChildWidget(Parent, Child, WidgetSpec))
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Failed to attach widget '%s' to parent '%s'."), *WidgetSpec.Name, *WidgetSpec.Parent);
			return false;
		}
		// Insert before the next existing sibling while preserving the designer's relative order.
		// 기존 위젯의 상대 순서를 유지하면서 명세상 다음에 오는 형제 위젯 앞에 삽입합니다.
		UPanelWidget* Panel = Cast<UPanelWidget>(Parent);
		if (!Panel) continue;
		for (int32 Next = Index + 1; Next < Spec.Widgets.Num(); ++Next)
		{
			const FUiScaffoldWidgetSpec& Sibling = Spec.Widgets[Next];
			if (Sibling.Parent != WidgetSpec.Parent || AddedWidgets.Contains(Sibling.Name)) continue;
			const int32 Position = Panel->GetChildIndex(Tree->FindWidget(FName(*Sibling.Name)));
			if (Position == INDEX_NONE) continue;
			Panel->ShiftChild(Position, Child);
			break;
		}
	}
	if (Spec.NativeClass == TEXT("UMainMenuScreenWidget") && !MainMenuLayout::Apply(AddedWidgets)) return false;
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WidgetBlueprint);
	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] Added %d missing widgets; existing Designer properties and hierarchy preserved."), AddedWidgets.Num());
	return true;
}

bool PopulateDesignerTree(const FUiScaffoldSpec& Spec, UWidgetBlueprint* WidgetBlueprint)
{
	if (!WidgetBlueprint || !WidgetBlueprint->WidgetTree)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Widget Blueprint or WidgetTree is missing."));
		return false;
	}

	WidgetBlueprint->Modify();
	// Preserve references to designer widgets that survive an explicit rebake.
	// 명시적으로 다시 구워도 유지되는 디자이너 위젯의 참조는 보존합니다.
	TSet<FName> RemovedWidgets;
	WidgetBlueprint->WidgetVariableNameToGuidMap.GetKeys(RemovedWidgets);

	UWidgetTree* PreviousWidgetTree = WidgetBlueprint->WidgetTree;
	PreviousWidgetTree->ClearFlags(RF_ArchetypeObject | RF_DefaultSubObject);
	PreviousWidgetTree->SetFlags(RF_Transient);
	if (!PreviousWidgetTree->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty))
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Failed to detach the previous WidgetTree before overwrite."));
		return false;
	}

	UWidgetTree* WidgetTree = NewObject<UWidgetTree>(WidgetBlueprint, TEXT("WidgetTree"), RF_Transactional | RF_ArchetypeObject);
	if (!WidgetTree)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Failed to create a replacement WidgetTree."));
		return false;
	}

	WidgetBlueprint->WidgetTree = WidgetTree;

	TMap<FString, UWidget*> CreatedWidgets;
	FString RootWidgetName;

	for (const FUiScaffoldWidgetSpec& WidgetSpec : Spec.Widgets)
	{
		UClass* WidgetClass = GetWidgetClass(WidgetSpec.Type);
		if (!WidgetClass)
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] No UClass mapping for widget type: %s"), *WidgetSpec.Type);
			return false;
		}

		UWidget* Widget = WidgetTree->ConstructWidget<UWidget>(WidgetClass, FName(*WidgetSpec.Name));
		if (!Widget)
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Failed to construct widget '%s' of type '%s'."), *WidgetSpec.Name, *WidgetSpec.Type);
			return false;
		}

		RegisterDesignerWidget(WidgetBlueprint, Widget, WidgetSpec.bBind);
		if (!ApplyWidgetProperties(WidgetSpec, Widget))
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Failed to apply properties for widget '%s'."), *WidgetSpec.Name);
			return false;
		}

		CreatedWidgets.Add(WidgetSpec.Name, Widget);
		RemovedWidgets.Remove(Widget->GetFName());

		if (WidgetSpec.Parent.IsEmpty())
		{
			RootWidgetName = WidgetSpec.Name;
		}
	}

	UWidget** RootWidgetPtr = CreatedWidgets.Find(RootWidgetName);
	if (!RootWidgetPtr || !*RootWidgetPtr)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Root widget was not created: %s"), *RootWidgetName);
		return false;
	}

	WidgetTree->RootWidget = *RootWidgetPtr;

	for (const FUiScaffoldWidgetSpec& WidgetSpec : Spec.Widgets)
	{
		if (WidgetSpec.Parent.IsEmpty())
		{
			continue;
		}

		UWidget** ParentPtr = CreatedWidgets.Find(WidgetSpec.Parent);
		UWidget** ChildPtr = CreatedWidgets.Find(WidgetSpec.Name);

		if (!ParentPtr || !ChildPtr || !*ParentPtr || !*ChildPtr)
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Failed to resolve parent-child pair '%s' -> '%s'."), *WidgetSpec.Parent, *WidgetSpec.Name);
			return false;
		}

		if (!AddChildWidget(*ParentPtr, *ChildPtr, WidgetSpec))
		{
			UE_LOG(LogTemp, Error, TEXT("%s에 %s 위젯을 추가하지 못했습니다."), *WidgetSpec.Parent, *WidgetSpec.Name);
			return false;
		}
	}

	for (FName Removed : RemovedWidgets) WidgetBlueprint->OnVariableRemoved(Removed);
	if (Spec.NativeClass == TEXT("UMainMenuScreenWidget") && !MainMenuLayout::Apply(CreatedWidgets)) return false;
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WidgetBlueprint);
	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] Designer tree populated from JSON spec."));
	return true;
}

bool CompileGeneratedWidgetBlueprint(UWidgetBlueprint* WidgetBlueprint)
{
	if (!WidgetBlueprint)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Cannot compile a null Widget Blueprint."));
		return false;
	}

	FKismetEditorUtilities::CompileBlueprint(WidgetBlueprint);
	const bool bCompiled = WidgetBlueprint->Status != BS_Error;
	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] Blueprint compile result: %s"), BoolText(bCompiled));
	return bCompiled;
}

bool SaveGeneratedWidgetBlueprint(UWidgetBlueprint* WidgetBlueprint)
{
	if (!WidgetBlueprint)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Cannot save a null Widget Blueprint."));
		return false;
	}

	UPackage* Package = WidgetBlueprint->GetOutermost();
	if (!Package)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] Generated Widget Blueprint has no outer package."));
		return false;
	}

	Package->MarkPackageDirty();

	TArray<UPackage*> PackagesToSave;
	PackagesToSave.Add(Package);

	const bool bSaved = UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, false);
	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] Asset save result: %s"), BoolText(bSaved));
	return bSaved;
}

void LogDryRunSummary(const FUiScaffoldSpec& Spec, bool bOverwrite)
{
	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] DryRun validated spec."));
	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] DryRun nativeClass=%s parentClass=%s generateNativeSource=%s"), *Spec.NativeClass, *Spec.ParentClass, BoolText(Spec.bGenerateNativeSource));
	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] DryRun header=%s source=%s"), *Spec.NativeHeaderPath, *Spec.NativeSourcePath);
	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] DryRun blueprint=%s assetPath=%s overwrite=%s"), *Spec.BlueprintName, *Spec.AssetPath, BoolText(bOverwrite));
	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] DryRun widgetCount=%d"), Spec.Widgets.Num());
}
}

int32 UGenerateUiScaffoldCommandlet::Main(const FString& Params)
{
	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] Started."));
	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] Params: %s"), *Params);
	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] Project file path: %s"), *FPaths::GetProjectFilePath());

	FString SpecPath = DefaultSpecPath;
	FParse::Value(*Params, TEXT("Spec="), SpecPath);

	const bool bOverwrite = FParse::Param(*Params, TEXT("Overwrite"));
	const bool bDryRun = FParse::Param(*Params, TEXT("DryRun"));
	const bool bAddMissing = FParse::Param(*Params, TEXT("AddMissing"));
	if (bAddMissing && bOverwrite)
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] AddMissing and Overwrite cannot be combined."));
		return 1;
	}
	const FString SpecFullPath = MakeProjectFullPath(SpecPath);

	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] Spec path: %s"), *SpecFullPath);
	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] Overwrite=%s DryRun=%s"), BoolText(bOverwrite), BoolText(bDryRun));

	FUiScaffoldSpec Spec;
	if (!ParseSpecFile(SpecFullPath, Spec))
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] JSON spec parsing failed."));
		return 1;
	}

	if (!ValidateSpec(Spec))
	{
		UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] JSON spec validation failed."));
		return 1;
	}

	TArray<int32> Missing;
	UWidgetBlueprint* Existing = nullptr;
	if (bAddMissing)
	{
		if (!DoesAssetExist(Spec))
		{
			UE_LOG(LogTemp, Error, TEXT("-AddMissing 대상 위젯 블루프린트가 없습니다. %s"), *GetObjectPath(Spec));
			return 1;
		}
		Existing = LoadExistingWidgetBlueprint(Spec);
		if (!Existing) return 1;
		UClass* ExpectedClass = FindGeneratedNativeClass(Spec);
		if (!ExpectedClass || Existing->ParentClass != ExpectedClass)
		{
			UE_LOG(LogTemp, Error, TEXT("대상 위젯 블루프린트의 부모 클래스가 명세와 다릅니다. %s"), *GetObjectPath(Spec));
			return 1;
		}
		FString Error;
		if (!FindMissingDesignerWidgets(Spec, Existing->WidgetTree, Missing, Error))
		{
			UE_LOG(LogTemp, Error, TEXT("[GenerateUiScaffoldCommandlet] -AddMissing %s"), *Error);
			return 1;
		}
		UE_LOG(LogTemp, Display, TEXT("-AddMissing 추가 대상 위젯 %d개"), Missing.Num());
	}

	if (bDryRun)
	{
		LogDryRunSummary(Spec, bOverwrite);
		return 0;
	}

	if (bAddMissing && Missing.IsEmpty()) return 0;
	if (Spec.bGenerateNativeSource && !GenerateNativeSourceFiles(Spec, bOverwrite))
	{
		return 1;
	}

	if (!Spec.bGenerateNativeSource)
	{
		UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] Reusing existing native class without generating source files: %s"), *Spec.NativeClass);
	}

	UWidgetBlueprint* WidgetBlueprint = Existing;
	if (!bAddMissing)
	{
		UClass* NativeClass = FindGeneratedNativeClass(Spec);
		if (!NativeClass) return 1;
		const bool bSkipExisting = !bOverwrite && DoesAssetExist(Spec);
		WidgetBlueprint = CreateOrLoadWidgetBlueprint(Spec, NativeClass, bOverwrite);
		if (!WidgetBlueprint) return bSkipExisting ? 0 : 1;
	}

	if (!(bAddMissing ? AddMissingDesignerWidgets(Spec, WidgetBlueprint, Missing) : PopulateDesignerTree(Spec, WidgetBlueprint)))
	{
		return 1;
	}

	if (!CompileGeneratedWidgetBlueprint(WidgetBlueprint))
	{
		return 1;
	}

	if (!SaveGeneratedWidgetBlueprint(WidgetBlueprint))
	{
		return 1;
	}

	UE_LOG(LogTemp, Display, TEXT("[GenerateUiScaffoldCommandlet] UI scaffold generation completed."));
	return 0;
}

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUiScaffoldPreserveContentTest, "ProjectA.Editor.UiScaffold.PreserveContent", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FUiScaffoldPreserveContentTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Type : {TEXT("Button"), TEXT("Border"), TEXT("SizeBox"), TEXT("ScaleBox")})
	{
		FUiScaffoldSpec Spec;
		FUiScaffoldWidgetSpec& Label = Spec.Widgets.AddDefaulted_GetRef();
		Label.Name = TEXT("Label");
		Label.Type = TEXT("TextBlock");
		Label.Parent = TEXT("Frame");
		FUiScaffoldWidgetSpec& Frame = Spec.Widgets.AddDefaulted_GetRef();
		Frame.Name = TEXT("Frame");
		Frame.Type = Type;

		UWidgetTree* Tree = NewObject<UWidgetTree>(GetTransientPackage(), NAME_None, RF_Transient);
		UPanelWidget* Root = Cast<UPanelWidget>(Tree->ConstructWidget<UWidget>(GetWidgetClass(Type), TEXT("Frame")));
		if (!TestNotNull(Type, Root)) return false;
		Tree->RootWidget = Root;
		UTextBlock* Custom = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CustomLabel"));
		if (!TestNotNull(TEXT("디자이너의 기존 자식 슬롯"), Root->AddChild(Custom))) return false;
		TArray<int32> Missing;
		FString Error;
		TestFalse(TEXT("사용 중인 단일 슬롯의 교체를 거부한다"), FindMissingDesignerWidgets(Spec, Tree, Missing, Error));
		TestTrue(TEXT("충돌한 기존 자식을 알리고 추가 목록을 비운다"), Error.Contains(TEXT("CustomLabel")) && Missing.IsEmpty());
		UTextBlock* Candidate = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Label"));
		TestFalse(TEXT("직접 추가해도 기존 자식을 교체하지 않는다"), AddChildWidget(Root, Candidate, Spec.Widgets[0]));
		TestTrue(TEXT("디자이너의 자식과 연결을 보존한다"), Root->GetChildAt(0) == Custom && Custom->GetParent() == Root);
		Root->RemoveChild(Custom);
		TestTrue(TEXT("빈 슬롯에 추가할 위젯 하나를 찾는다"), FindMissingDesignerWidgets(Spec, Tree, Missing, Error) && Missing == TArray<int32>{0});
		if (!TestTrue(TEXT("빈 슬롯에는 추가한다"), AddChildWidget(Root, Candidate, Spec.Widgets[0]))) return false;
		TestTrue(TEXT("다시 실행하면 추가할 위젯이 없다"), FindMissingDesignerWidgets(Spec, Tree, Missing, Error) && Missing.IsEmpty());
		TestTrue(TEXT("다시 실행해도 새 자식을 유지한다"), Root->GetChildAt(0) == Candidate && Root->GetChildrenCount() == 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUiScaffoldSpecTest, "ProjectA.Editor.UiScaffold.ProjectSpecs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FUiScaffoldSpecTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::GetPath(MakeProjectFullPath(DefaultSpecPath));
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Directory / TEXT("*.json")), true, false);
	if (!TestFalse(TEXT("프로젝트 UI 명세가 있다"), Files.IsEmpty())) return false;
	for (const FString& File : Files)
	{
		FUiScaffoldSpec Spec;
		TestTrue(*File, ParseSpecFile(Directory / File, Spec) && ValidateSpec(Spec));
	}
	AddInfo(FString::Printf(TEXT("UI 명세 %d개 검사"), Files.Num()));
	return true;
}

#endif
