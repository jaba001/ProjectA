#include "UI/Gameplay/InventorySkillRow.h"

#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "UI/Theme/ProjectATextBlock.h"
#include "Components/VerticalBox.h"
#include "DataAsset/PartyDefinitionDataAsset.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Game/GameState/GameplayViewTypes.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunStateSubsystem.h"
#include "Game/Run/RunWeaponActives.h"
#include "GameFramework/PlayerController.h"
#include "ProjectA.h"
#include "UI/Gameplay/InventoryWidget.h"
#include "UI/Theme/DemonicUITheme.h"
#include "UI/Theme/SkillIconSet.h"

namespace
{
    using FDetail = RunItemPresentation::FItemSkillDetails;

    FDetail DescribeSkill(const USkillDefinitionDataAsset* Skill, const TArray<FRunEquipmentVisual>& Equipment)
    {
        FDetail Detail;
        if (!Skill)
        {
            Detail.Name = FText::FromString(TEXT("스킬 정보를 불러올 수 없습니다."));
            return Detail;
        }
        Detail.SkillAsset = FSoftObjectPath(Skill);
        Detail.Name = RunItemPresentation::SkillName(Skill);
        Detail.Description = RunItemPresentation::SkillDescription(Skill);
        FCombatRoundSkill Action;
        FText Error;
        if (!Skill->ResolveRoundSkill(Action, Error))
        {
            Detail.Stats = Error;
            return Detail;
        }
        float Damage = 0.f;
        if (Action.bUseEquippedWeaponDamage && EquipmentCombatRules::ResolveDamage(Equipment, Action.DamageWeaponSlot, Damage)) Action.Power = Damage;
        const FText Format = FText::FromString(TEXT("위력 {0} · MP {1} · 선딜 {2}초"));
        Detail.Stats = FText::Format(Format, FText::AsNumber(Action.Power), FText::AsNumber(Action.MPCost), FText::AsNumber(Action.WindupSeconds));
        return Detail;
    }
}

void UInventorySkillRow::ShowSkill(const FDetail& Detail, FGameplayTag ActiveTag, const FText& Source, const USkillIconSet* Icons)
{
    const UDemonicUITheme& Theme = UDemonicUITheme::Get();
    Theme.StyleInset(SkillCard);
    Theme.StyleText(SkillName, true);
    SkillName->SetText(Detail.Name);
    if (Detail.Color != FLinearColor::White) SkillName->SetColorAndOpacity(Detail.Color);
    SkillSource->SetText(Source);
    SkillSource->SetVisibility(Source.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    CastChecked<UProjectATextBlock>(SkillValues)->EnableStatusIcons();
    CastChecked<UProjectATextBlock>(SkillCondition)->EnableStatusIcons();
    SkillValues->SetText(Detail.Stats);
    SkillCondition->SetText(Detail.Description);
    SkillCondition->SetVisibility(Detail.Description.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
    for (UTextBlock* Text : {SkillName.Get(), SkillSource.Get(), SkillValues.Get(), SkillCondition.Get()}) Text->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
    const FSkillIconTile* Tile = Icons ? Icons->Find(ActiveTag, Detail.SkillAsset) : nullptr;
    if (Tile && Tile->Texture)
    {
        FSlateBrush Brush;
        Brush.SetResourceObject(Tile->Texture);
        Brush.SetUVRegion(FBox2D(Tile->UVMin, Tile->UVMax));
        Brush.SetImageSize(FVector2D(RunItemPresentation::IconSize));
        SkillIcon->SetBrush(Brush);
        return;
    }
    const auto* Skill = Cast<USkillDefinitionDataAsset>(Detail.SkillAsset.TryLoad());
    if (Skill && Skill->SkillIcon) SkillIcon->SetBrushFromTexture(Skill->SkillIcon);
    else Theme.SetItemIcon(SkillIcon, FGameplayTagContainer(FGameplayTag::RequestGameplayTag(TEXT("Item.Weapon.Spellbook"))));
}

void UInventoryWidget::RefreshSkills(const FGameplayViewState& View, const FRunPartyMember& Member, const TArray<FRunEquipmentVisual>& Equipment)
{
    UClass* RowClass = LoadClass<UInventorySkillRow>(nullptr, TEXT("/Game/User_JeHoon/UI/Gameplay/WBP_InventorySkillRow.WBP_InventorySkillRow_C"));
    if (!RowClass)
    {
        UE_LOG(LogProjectA, Warning, TEXT("WBP_InventorySkillRow를 찾을 수 없습니다."));
        SkillStatusText->SetText(FText::FromString(TEXT("스킬 목록을 불러올 수 없습니다.")));
        return;
    }
    const USkillIconSet* Icons = Cast<USkillIconSet>(USkillIconSet::DefaultPath().TryLoad());
    const auto AddSkill = [&](FDetail Detail, FGameplayTag ActiveTag)
    {
        TArray<FText> Sources;
        for (const FRunEquipmentSlot& Equipped : Member.Equipment.Slots)
        {
            if (!Member.Items.IsValidIndex(Equipped.ItemIndex)) continue;
            const FRunItemDefinition& Item = Member.Items[Equipped.ItemIndex];
            if (ActiveTag.IsValid())
            {
                if (!Item.Tags.HasTagExact(ActiveTag)) continue;
            }
            else
            {
                // Saved copies carry the same skill tuning as combat, including any granted skill variations.
                // 부여 스킬의 변형과 수치는 전투에 쓰는 저장 사본에서 가져옵니다.
                const auto Details = RunItemPresentation::SkillDetails(Item);
                const auto* Source = Details.FindByPredicate([&Detail](const FDetail& Entry) { return Entry.SkillAsset == Detail.SkillAsset; });
                if (!Source) continue;
                if (Sources.IsEmpty()) Detail = *Source;
            }
            Sources.Add(RunItemPresentation::Name(Item, View.ItemRarities));
        }
        UInventorySkillRow* Row = CreateWidget<UInventorySkillRow>(GetOwningPlayer(), RowClass);
        if (!Row) return;
        Row->ShowSkill(Detail, ActiveTag, FText::Join(FText::FromString(TEXT(" · ")), Sources), Icons);
        InventorySkills->AddChildToVerticalBox(Row);
    };

    FText Error;
    if (Member.bHasSkillLoadout)
    {
        // Share the dual-wield, shield and unarmed replacement rules with combat.
        // 쌍수·방패·비무장 스킬의 교체 조건을 전투와 공유합니다.
        FCombatRoundUnitView Entry;
        Entry.UnitId = 0;
        TSet<FSoftObjectPath> Replaced;
        TArray<FCombatRoundSkill> Actions;
        if (!RunWeaponActives::Append(Equipment, Entry, Actions, Replaced, Error))
        {
            SkillStatusText->SetText(Error);
            return;
        }
        for (const FCombatRoundSkill& Action : Actions)
        {
            const RunWeaponActives::FPreview Preview = RunWeaponActives::PreviewEquipped(Action, &Equipment);
            if (!Preview.Tag.IsValid()) continue;
            FDetail Detail;
            Detail.SkillAsset = Preview.Asset;
            Detail.Name = Preview.Name;
            Detail.Stats = Preview.Values;
            Detail.Description = Preview.Condition;
            AddSkill(Detail, Preview.Tag);
        }
        if (!Actions.IsEmpty()) Replaced.Add(GetDefault<UPartyDefinitionDataAsset>()->UnarmedStartingSkill.ToSoftObjectPath());
        for (const FSoftObjectPath& Path : Member.Skills)
        {
            if (!Replaced.Contains(Path)) AddSkill(DescribeSkill(Cast<USkillDefinitionDataAsset>(Path.TryLoad()), Equipment), FGameplayTag());
        }
    }
    else
    {
        const APlayerController* Controller = GetOwningPlayer();
        const UGameInstance* Instance = GetGameInstance();
        const URunStateSubsystem* Run = Controller && Controller->HasAuthority()
            && Instance ? Instance->GetSubsystem<URunStateSubsystem>() : nullptr;
        TArray<TObjectPtr<USkillDefinitionDataAsset>> Skills;
        if (!Run
            || !Run->PartyDefinition
            || !Run->PartyDefinition->ResolveMemberSkills(Member, Skills, Error))
        {
            SkillStatusText->SetText(FText::FromString(TEXT("이전 저장의 장착 스킬 정보를 불러올 수 없습니다.")));
            return;
        }
        for (const auto& Skill : Skills) AddSkill(DescribeSkill(Skill, Equipment), FGameplayTag());
    }
    const int32 Count = InventorySkills->GetChildrenCount();
    SkillStatusText->SetText(Count > 0 ? FText::Format(FText::FromString(TEXT("현재 스킬 {0}개")), FText::AsNumber(Count)) : FText::FromString(TEXT("보유한 스킬이 없습니다.")));
}
