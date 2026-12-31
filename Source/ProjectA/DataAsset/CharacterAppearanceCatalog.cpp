#include "DataAsset/CharacterAppearanceCatalog.h"
#include "Components/MeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NativeGameplayTags.h"
#include "Game/Run/RunEquipmentRules.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "Interfaces/Interface_AsyncCompilation.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceSlot, "Appearance.Slot");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceSlotHead, "Appearance.Slot.Head");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceSlotTorso, "Appearance.Slot.Torso");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceSlotLegs, "Appearance.Slot.Legs");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceSlotFeet, "Appearance.Slot.Feet");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceSlotHands, "Appearance.Slot.Hands");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceSlotShoulders, "Appearance.Slot.Shoulders");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceSlotBracers, "Appearance.Slot.Bracers");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceSlotBack, "Appearance.Slot.Back");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceBody, "Appearance.Body");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceBodyHead, "Appearance.Body.Head");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceBodyTorso, "Appearance.Body.Torso");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceBodyArms, "Appearance.Body.Arms");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceBodyHands, "Appearance.Body.Hands");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceBodyLegs, "Appearance.Body.Legs");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AppearanceBodyFeet, "Appearance.Body.Feet");

namespace
{
    template<typename Option>
    const Option* ResolveOption(const TArray<Option>& Options, FName Id)
    {
        if (Options.IsEmpty()) return nullptr;
        if (Id.IsNone()) return &Options[0];
        return Options.FindByPredicate([Id](const Option& Entry) { return Entry.Id == Id; });
    }

    template<typename Option>
    bool ValidOptions(const TArray<Option>& Options)
    {
        if (Options.IsEmpty() || Options.Num() > 64) return false;
        TSet<FName> Ids;
        for (const Option& Entry : Options)
        {
            if (Entry.Id.IsNone() || Ids.Contains(Entry.Id)) return false;
            Ids.Add(Entry.Id);
        }
        return true;
    }
}

void FCharacterStyleColor::ApplyTo(UMeshComponent& Mesh) const
{
    if (ScalarParameters.IsEmpty())
    {
        if (UMaterialInstanceDynamic* Material = Mesh.CreateDynamicMaterialInstance(0)) Material->SetVectorParameterValue(TEXT("Tint"), Tint);
        return;
    }
    for (const auto& Parameter : ScalarParameters) Mesh.SetScalarParameterValueOnMaterials(Parameter.Key, Parameter.Value);
}

const FCharacterStyleColor* UCharacterAppearanceCatalog::FindSkinTone(FName Id) const
{
    return ResolveOption(SkinTones, Id);
}

const FCharacterStyleColor* UCharacterAppearanceCatalog::FindHairColor(FName Id) const
{
    return ResolveOption(HairColors, Id);
}

const FCharacterHelmetStyle* FCharacterAppearanceBodyVariant::FindHelmet(FName Id) const
{
    return Id.IsNone() ? nullptr : ResolveOption(Helmets, Id);
}

const FCharacterClothesStyle* FCharacterAppearanceBodyVariant::FindClothes(FName Id) const
{
    return Id.IsNone() ? nullptr : ResolveOption(Clothes, Id);
}

const TArray<FCharacterStyleMesh>& FCharacterAppearanceBodyVariant::GetClothesLayers(FName Id) const
{
    const FCharacterClothesStyle* Style = FindClothes(Id);
    return Style ? Style->Layers : BaseLayers;
}

const FGameplayTagContainer& FCharacterAppearanceBodyVariant::GetHiddenBodyParts(FName Id) const
{
    const FCharacterClothesStyle* Style = FindClothes(Id);
    return Style ? Style->HiddenBodyParts : BaseHiddenBodyParts;
}

const FCharacterHairStyle* UCharacterAppearanceCatalog::FindHair(const FCharacterAppearanceSelection& Selection) const
{
    const FCharacterAppearanceBodyVariant* Body = FindBodyVariant(Selection.BodyId);
    const FCharacterFaceStyle* Face = Body ? ResolveOption(Body->Faces, Selection.FaceId) : nullptr;
    return Face ? Face->ResolveHair(Selection.HairId) : nullptr;
}

void UCharacterAppearanceCatalog::GetVisibleGrooms(const FCharacterAppearanceSelection& Selection, TArray<FCharacterGroomPart>& OutGrooms) const
{
    OutGrooms.Reset();
    const FCharacterHairStyle* Hair = FindHair(Selection);
    const FCharacterAppearanceBodyVariant* Body = FindBodyVariant(Selection.BodyId);
    if (!Hair || !Body) return;
    const FCharacterHelmetStyle* Helmet = Body->FindHelmet(Selection.HelmetId);
    for (const FCharacterGroomPart& Groom : Hair->Grooms)
    {
        if (!Helmet || !Helmet->CoversHair(Groom.HiddenBySlot)) OutGrooms.Add(Groom);
    }
}

void UCharacterAppearanceCatalog::CollectAssets(const FCharacterAppearanceSelection& Selection, TArray<FSoftObjectPath>& OutAssets) const
{
    const auto Add = [&OutAssets](const FSoftObjectPath& Path) { if (!Path.IsNull()) OutAssets.AddUnique(Path); };
    const auto AddLayer = [&Add](const FCharacterStyleMesh& Part)
    {
        Add(Part.Mesh.ToSoftObjectPath());
        Add(Part.Material.ToSoftObjectPath());
    };
    if (const FCharacterAppearanceBodyVariant* Body = FindBodyVariant(Selection.BodyId))
    {
        Add(Body->Mesh.ToSoftObjectPath());
        Add(Body->AnimationClass.ToSoftObjectPath());
        if (!Body->Faces.IsEmpty())
        {
            for (const FCharacterStyleMesh& Layer : Body->GetClothesLayers(Selection.ClothesId)) AddLayer(Layer);
        }
    }
    TArray<FCharacterGroomPart> Grooms;
    GetVisibleGrooms(Selection, Grooms);
    for (const FCharacterGroomPart& Groom : Grooms) Add(Groom.Binding.ToSoftObjectPath());
    ForEachBodyMesh(Selection, [&AddLayer](const FCharacterStyleMesh& Part, const FCharacterStyleColor*) { AddLayer(Part); });
    FGameplayTagContainer HiddenParts;
    if (bEnableOutfits)
    {
        for (FName ItemId : Selection.ItemIds)
        {
            if (const FCharacterAppearanceItem* Item = FindItem(ItemId))
            {
                HiddenParts.AppendTags(Item->HiddenBodyParts);
                for (const auto& Mesh : Item->Meshes) Add(Mesh.ToSoftObjectPath());
            }
        }
    }
    if (HiddenParts.IsEmpty()) return;
    for (const FCharacterAppearanceBodyPart& Part : BodyParts)
    {
        if (HiddenParts.HasTagExact(Part.PartTag)) continue;
        Add(Part.Mesh.ToSoftObjectPath());
        for (const auto& Material : Part.MaterialOverrides) Add(Material.ToSoftObjectPath());
    }
}

bool UCharacterAppearanceCatalog::IsCompilingAssets(const FCharacterAppearanceSelection& Selection) const
{
#if WITH_EDITOR
    const auto IsCompiling = [](const UObject* Asset)
    {
        const IInterface_AsyncCompilation* Compilable = Cast<IInterface_AsyncCompilation>(Asset);
        return Compilable && Compilable->IsCompiling();
    };
    TArray<FSoftObjectPath> Assets;
    CollectAssets(Selection, Assets);
    for (const FSoftObjectPath& Path : Assets)
    {
        const UObject* Asset = Path.ResolveObject();
        if (IsCompiling(Asset)) return true;
        // A hair binding also waits for its groom and both faces it was built from.
        // 헤어 바인딩은 헤어와 바인딩을 만든 두 얼굴의 빌드도 기다립니다.
        const UGroomBindingAsset* Binding = Cast<UGroomBindingAsset>(Asset);
        if (Binding && (IsCompiling(Binding->GetGroom()) || Binding->HasAnyDependenciesCompiling())) return true;
    }
#endif
    return false;
}

const FCharacterHairStyle* FCharacterFaceStyle::ResolveHair(FName HairId) const
{
    const FName* Alias = HairAliases.Find(HairId);
    return ResolveOption(HairStyles, Alias ? *Alias : HairId);
}

void UCharacterAppearanceCatalog::GetStyleOptions(const FCharacterAppearanceSelection& Selection, FName Field, TArray<FCharacterStyleOption>& OutOptions) const
{
    OutOptions.Reset();
    const FCharacterAppearanceBodyVariant* Body = FindBodyVariant(Selection.BodyId);
    if (!Body || Body->Faces.IsEmpty()) return;
    const auto Append = [&OutOptions](const auto& Entries)
    {
        for (const FCharacterStyleOption& Entry : Entries) OutOptions.Add(Entry);
    };
    if (Field == TEXT("Helmet") && !Body->Helmets.IsEmpty())
    {
        OutOptions.AddDefaulted_GetRef().DisplayName = FText::FromString(TEXT("착용 안 함"));
        Append(Body->Helmets);
    }
    else if (Field == TEXT("Clothes") && !Body->Clothes.IsEmpty())
    {
        OutOptions.AddDefaulted_GetRef().DisplayName = FText::FromString(TEXT("기본 복장"));
        Append(Body->Clothes);
    }
    else if (Field == TEXT("Face")) Append(Body->Faces);
    else if (Field == TEXT("SkinTone")) Append(SkinTones);
    else if (Field == TEXT("HairColor"))
    {
        const FCharacterHairStyle* Hair = FindHair(Selection);
        if (Hair
            && (!Hair->Parts.IsEmpty() || !Hair->Grooms.IsEmpty())) Append(HairColors);
    }
    else if (Field == TEXT("Hair"))
    {
        if (const FCharacterFaceStyle* Face = ResolveOption(Body->Faces, Selection.FaceId)) Append(Face->HairStyles);
    }
}

FCharacterAppearanceSelection UCharacterAppearanceCatalog::MakeRandomSelection(FRandomStream& Random) const
{
    FCharacterAppearanceSelection Selection;
    if (!BodyVariants.IsEmpty()) Selection.BodyId = BodyVariants[Random.RandHelper(BodyVariants.Num())].BodyId;
    const auto Roll = [this, &Random, &Selection](const TCHAR* Field, FName& Id)
    {
        TArray<FCharacterStyleOption> Options;
        GetStyleOptions(Selection, Field, Options);
        if (!Options.IsEmpty()) Id = Options[Random.RandHelper(Options.Num())].Id;
    };
    // Each roll reads the earlier ones, so hair always fits the face and hair color is skipped for a shaved head.
    // 앞에서 뽑은 결과로 후보를 고르므로 머리는 얼굴에 맞고 삭발이면 머리색을 뽑지 않습니다.
    Roll(TEXT("Face"), Selection.FaceId);
    Roll(TEXT("Hair"), Selection.HairId);
    Roll(TEXT("SkinTone"), Selection.SkinToneId);
    Roll(TEXT("HairColor"), Selection.HairColorId);
    Roll(TEXT("Clothes"), Selection.ClothesId);
    return Selection;
}

// Keep skin on the body even under a long sleeve so a clothes swap only changes visibility.
// 긴소매 안에서도 피부는 체형에 유지하고 복장을 교체할 때 표시 여부만 바꿉니다.
void UCharacterAppearanceCatalog::ForEachBodyMesh(const FCharacterAppearanceSelection& Selection, TFunctionRef<void(const FCharacterStyleMesh&, const FCharacterStyleColor*)> Visit) const
{
    const FCharacterAppearanceBodyVariant* Body = FindBodyVariant(Selection.BodyId);
    if (!Body) return;
    const FCharacterFaceStyle* Face = ResolveOption(Body->Faces, Selection.FaceId);
    if (!Face) return;
    const FCharacterHairStyle* Hair = Face->ResolveHair(Selection.HairId);
    const FCharacterStyleColor* Skin = FindSkinTone(Selection.SkinToneId);
    const FCharacterStyleColor* Color = FindHairColor(Selection.HairColorId);
    if (!Hair || !Skin || !Color) return;
    Visit(Face->Face, Skin);
    const FCharacterHelmetStyle* Helmet = Body->FindHelmet(Selection.HelmetId);
    if (Helmet) Visit(Helmet->Part, nullptr);
    for (const FCharacterStyleMesh& Part : Hair->Parts)
    {
        if (!Helmet || !Helmet->CoversHair(Part.HiddenBySlot)) Visit(Part, Color);
    }
    for (const FCharacterStyleMesh& Part : Body->SkinParts) Visit(Part, nullptr);
}

const FCharacterAppearanceItem* UCharacterAppearanceCatalog::FindItem(FName ItemId) const
{
    if (ItemId.IsNone() || Items.Num() > MaxItems) return nullptr;
    return Items.FindByPredicate([ItemId](const FCharacterAppearanceItem& Item) { return Item.ItemId == ItemId; });
}

const FCharacterAppearanceBodyVariant* UCharacterAppearanceCatalog::FindBodyVariant(FName BodyId) const
{
    if (BodyVariants.Num() > MaxBodyVariants) return nullptr;
    const FName ResolvedBodyId = BodyId.IsNone() ? DefaultBodyId : BodyId;
    if (ResolvedBodyId.IsNone()) return nullptr;
    return BodyVariants.FindByPredicate([ResolvedBodyId](const FCharacterAppearanceBodyVariant& Body) { return Body.BodyId == ResolvedBodyId; });
}

bool UCharacterAppearanceCatalog::ValidateSelection(const FCharacterAppearanceSelection& InSelection, FText& OutError) const
{
    OutError = FText::GetEmpty();
    const auto Fail = [&OutError](const FText& Reason)
    {
        OutError = Reason;
        return false;
    };
    if (BodyVariants.Num() > MaxBodyVariants || Slots.Num() > MaxSlots || Items.Num() > MaxItems || BodyParts.Num() > MaxBodyParts || InSelection.ItemIds.Num() > MaxSelectedItems || ((bEnableOutfits || BodyVariants.IsEmpty()) && (Slots.IsEmpty() || BodyParts.IsEmpty())))
    {
        return Fail(NSLOCTEXT("CharacterAppearance", "InvalidCatalogSize", "의상 목록 또는 선택 개수가 올바르지 않습니다."));
    }

    TSet<FName> BodyIds;
    for (const FCharacterAppearanceBodyVariant& Body : BodyVariants)
    {
        if (Body.BodyId.IsNone() || BodyIds.Contains(Body.BodyId) || Body.Mesh.IsNull() || !Body.MeshTransform.IsValid() || !Body.PreviewMeshTransform.IsValid() || Body.MeshTransform.GetScale3D().GetAbsMin() <= SMALL_NUMBER || Body.PreviewMeshTransform.GetScale3D().GetAbsMin() <= SMALL_NUMBER)
        {
            return Fail(NSLOCTEXT("CharacterAppearance", "InvalidBodyVariant", "몸체 식별자·메시·변환 설정이 없거나 올바르지 않습니다."));
        }
        BodyIds.Add(Body.BodyId);
    }
    if ((!BodyVariants.IsEmpty() && !BodyIds.Contains(DefaultBodyId)) || (BodyVariants.IsEmpty() && !DefaultBodyId.IsNone()))
    {
        return Fail(NSLOCTEXT("CharacterAppearance", "InvalidDefaultBody", "기본 몸체가 몸체 목록에 등록되지 않았습니다."));
    }
    if (!InSelection.BodyId.IsNone() && !BodyIds.Contains(InSelection.BodyId))
    {
        return Fail(NSLOCTEXT("CharacterAppearance", "InvalidSelectedBody", "목록에 없는 몸체가 선택되었습니다."));
    }

    if (!InSelection.OutfitId.IsNone() && !RunEquipmentRules::IsStartingOutfitId(InSelection.OutfitId))
    {
        return Fail(FText::FromString(TEXT("선택한 시작 의상을 사용할 수 없습니다.")));
    }
    const FCharacterAppearanceBodyVariant* SelectedBody = FindBodyVariant(InSelection.BodyId);
    if (!InSelection.HelmetId.IsNone())
    {
        static const FGameplayTag HeadSlot = FGameplayTag::RequestGameplayTag(TEXT("Equipment.Slot.Head"));
        const FCharacterHelmetStyle* Helmet = SelectedBody ? SelectedBody->FindHelmet(InSelection.HelmetId) : nullptr;
        if (!Helmet || SelectedBody->Faces.IsEmpty() || !ValidOptions(SelectedBody->Helmets)
            || Helmet->Part.Mesh.IsNull() || Helmet->Part.BodyPartTag.IsValid() || Helmet->Part.HiddenBySlot != HeadSlot)
        {
            return Fail(FText::FromString(TEXT("이 체형에 맞는 투구를 선택하세요.")));
        }
    }
    const auto MissingLayer = [](const FCharacterStyleMesh& Layer) { return Layer.Mesh.IsNull() || (Layer.bMaterialOnAllSlots && Layer.Material.IsNull()); };
    TSet<FSoftObjectPath> SkinMeshes;
    if (SelectedBody && !SelectedBody->Faces.IsEmpty())
    {
        FGameplayTagContainer SkinTags;
        for (const FCharacterStyleMesh& Part : SelectedBody->SkinParts)
        {
            if (MissingLayer(Part) || !Part.BodyPartTag.MatchesTag(TAG_AppearanceBody)
                || Part.BodyPartTag == TAG_AppearanceBody || SkinTags.HasTagExact(Part.BodyPartTag)
                || SkinMeshes.Contains(Part.Mesh.ToSoftObjectPath()))
            {
                return Fail(FText::FromString(TEXT("체형의 피부 메시 또는 부위 태그가 올바르지 않습니다.")));
            }
            SkinTags.AddTag(Part.BodyPartTag);
            SkinMeshes.Add(Part.Mesh.ToSoftObjectPath());
        }
        if (SkinTags.Num() > MaxBodyParts || !SkinTags.HasAllExact(SelectedBody->GetHiddenBodyParts(InSelection.ClothesId)))
        {
            return Fail(FText::FromString(TEXT("복장이 가리는 신체 부위가 체형과 맞지 않습니다.")));
        }
    }
    const auto InvalidGarment = [&SkinMeshes, MissingLayer](const FCharacterStyleMesh& Layer)
    {
        return MissingLayer(Layer) || Layer.BodyPartTag.IsValid()
            || SkinMeshes.Contains(Layer.Mesh.ToSoftObjectPath());
    };
    if (!InSelection.ClothesId.IsNone())
    {
        const FCharacterClothesStyle* Clothes = SelectedBody ? SelectedBody->FindClothes(InSelection.ClothesId) : nullptr;
        if (!Clothes || SelectedBody->Faces.IsEmpty() || !ValidOptions(SelectedBody->Clothes)
            || Clothes->Layers.IsEmpty() || Clothes->Layers.Num() > MaxMeshesPerItem || Clothes->Layers.ContainsByPredicate(InvalidGarment))
        {
            return Fail(FText::FromString(TEXT("이 체형에 맞는 복장을 선택하세요.")));
        }
    }
    if (SelectedBody && !SelectedBody->Faces.IsEmpty())
    {
        const FCharacterFaceStyle* Face = ResolveOption(SelectedBody->Faces, InSelection.FaceId);
        const auto InvalidPart = [](const FCharacterStyleMesh& Part)
        {
            return Part.Mesh.IsNull() || Part.Material.IsNull()
                || Part.BodyPartTag.IsValid();
        };
        if (!ValidOptions(SelectedBody->Faces) || !Face || InvalidPart(Face->Face)
            || !ValidOptions(Face->HairStyles) || !ValidOptions(SkinTones) || !ValidOptions(HairColors)
            || !ResolveOption(SkinTones, InSelection.SkinToneId) || !ResolveOption(HairColors, InSelection.HairColorId))
        {
            return Fail(FText::FromString(TEXT("선택한 얼굴이나 색상을 사용할 수 없습니다.")));
        }
        const FCharacterHairStyle* Hair = Face->ResolveHair(InSelection.HairId);
        if (!Hair || Hair->Parts.Num() + Hair->Grooms.Num() > MaxMeshesPerItem || Hair->Parts.ContainsByPredicate(InvalidPart)
            || Hair->Grooms.ContainsByPredicate([](const FCharacterGroomPart& Part) { return Part.Binding.IsNull(); })
            || SelectedBody->BaseLayers.Num() > MaxMeshesPerItem || SelectedBody->BaseLayers.ContainsByPredicate(InvalidGarment))
        {
            return Fail(FText::FromString(TEXT("선택한 머리 모양이나 기본 복장을 사용할 수 없습니다.")));
        }
    }
    else if (!InSelection.FaceId.IsNone() || !InSelection.HairId.IsNone()
        || !InSelection.SkinToneId.IsNone() || !InSelection.HairColorId.IsNone())
    {
        return Fail(FText::FromString(TEXT("이 체형에는 얼굴과 머리 모양을 지정할 수 없습니다.")));
    }

    TSet<FGameplayTag> SlotTags;
    for (const FCharacterAppearanceSlot& Slot : Slots)
    {
        if (!Slot.SlotTag.MatchesTag(TAG_AppearanceSlot) || Slot.SlotTag == TAG_AppearanceSlot || SlotTags.Contains(Slot.SlotTag))
        {
            return Fail(NSLOCTEXT("CharacterAppearance", "InvalidSlot", "의상 부위 태그가 없거나 중복되었습니다."));
        }
        SlotTags.Add(Slot.SlotTag);
    }

    FGameplayTagContainer BodyTags;
    for (const FCharacterAppearanceBodyPart& Part : BodyParts)
    {
        if (!Part.PartTag.MatchesTag(TAG_AppearanceBody) || Part.PartTag == TAG_AppearanceBody || Part.Mesh.IsNull() || Part.MaterialOverrides.Num() > MaxMaterialOverrides)
        {
            return Fail(NSLOCTEXT("CharacterAppearance", "InvalidBody", "기본 신체 파츠가 올바르지 않습니다."));
        }
        for (const TSoftObjectPtr<UMaterialInterface>& Material : Part.MaterialOverrides)
        {
            if (Material.IsNull()) return Fail(NSLOCTEXT("CharacterAppearance", "MissingBodyMaterial", "기본 신체 파츠의 교체 재질이 지정되지 않았습니다."));
        }
        BodyTags.AddTag(Part.PartTag);
    }

    TSet<FName> CatalogIds;
    for (const FCharacterAppearanceItem& Item : Items)
    {
        if (Item.ItemId.IsNone() || CatalogIds.Contains(Item.ItemId) || !SlotTags.Contains(Item.SlotTag) || Item.Meshes.IsEmpty() || Item.Meshes.Num() > MaxMeshesPerItem || Item.HiddenBodyParts.Num() > MaxHiddenBodyParts || !BodyTags.HasAllExact(Item.HiddenBodyParts))
        {
            return Fail(NSLOCTEXT("CharacterAppearance", "InvalidItem", "의상 항목의 식별자·부위·메시 설정이 올바르지 않습니다."));
        }
        for (const TSoftObjectPtr<USkeletalMesh>& Mesh : Item.Meshes)
        {
            if (Mesh.IsNull()) return Fail(NSLOCTEXT("CharacterAppearance", "MissingItemMesh", "의상 메시가 지정되지 않았습니다."));
        }
        CatalogIds.Add(Item.ItemId);
    }

    TSet<FName> SelectedIds;
    TSet<FGameplayTag> SelectedSlots;
    int32 MeshCount = BodyParts.Num();
    for (FName ItemId : InSelection.ItemIds)
    {
        const FCharacterAppearanceItem* Item = FindItem(ItemId);
        if (!Item || SelectedIds.Contains(ItemId) || SelectedSlots.Contains(Item->SlotTag))
        {
            return Fail(NSLOCTEXT("CharacterAppearance", "InvalidSelection", "목록에 없는 의상 또는 같은 부위의 중복 의상이 선택되었습니다."));
        }
        SelectedIds.Add(ItemId);
        SelectedSlots.Add(Item->SlotTag);
        MeshCount += Item->Meshes.Num();
        if (MeshCount > MaxTotalMeshes) return Fail(NSLOCTEXT("CharacterAppearance", "TooManyMeshes", "선택한 의상 파츠가 너무 많습니다."));
    }
    return true;
}
