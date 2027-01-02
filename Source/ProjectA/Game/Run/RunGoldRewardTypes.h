#pragma once

#include "CoreMinimal.h"
#include "Game/Run/RunItemShopTypes.h"
#include "RunGoldRewardTypes.generated.h"

USTRUCT(BlueprintType)
struct PROJECTA_API FRunGoldRewardClaim
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Reward")
    FGuid CharacterId;

    UPROPERTY(BlueprintReadOnly, Category = "Reward")
    int32 ChoiceIndex = INDEX_NONE;

    // Keep the claim after selling its awarded copy; absent data preserves older unsold receipts.
    // 지급 사본을 판매한 뒤에도 수령 기록을 유지하며 누락된 값은 이전 미판매 기록을 보존합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Reward")
    bool bItemSold = false;

    // A transfer changes the holder, never the character who used the reward choice.
    // 아이템을 전달해도 보상 선택을 사용한 캐릭터는 그대로 두고 현재 보유자만 바꿉니다.
    UPROPERTY(SaveGame)
    FGuid TransferredTo;

    UPROPERTY(SaveGame)
    bool bItemDiscarded = false;

    FGuid GetHolderId() const { return TransferredTo.IsValid() ? TransferredTo : CharacterId; }
    bool IsRemoved() const { return bItemSold || bItemDiscarded; }
};

// Store generated offers and individual claims together so loading never rerolls or pays twice.
// 저장을 불러와도 재추첨하거나 중복 지급하지 않도록 생성된 선택지와 개인 수령 내역을 함께 보관합니다.
USTRUCT(BlueprintType)
struct PROJECTA_API FRunGoldRewardState
{
    GENERATED_BODY()

    static constexpr int32 GoldChoiceVersion = 1;
    static constexpr int32 ItemChoiceVersion = 2;
    static constexpr int32 LootVersion = 3;
    static constexpr int32 PlunderVersion = 4;
    static constexpr int32 PortraitVersion = 5;

    // Existing saves remain compatible without granting rewards retroactively.
    // 기존 저장은 보상을 소급 지급하지 않고 호환성을 유지합니다.
    UPROPERTY()
    int32 SchemaVersion = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Reward")
    FName NodeId;

    UPROPERTY(BlueprintReadOnly, Category = "Reward")
    TArray<int32> GoldChoices;

    UPROPERTY(BlueprintReadOnly, Category = "Reward")
    TArray<FRunGoldRewardClaim> Claims;

    // Version two freezes three item copies and one gold award independently of the selected card.
    // 버전 2는 선택한 카드와 무관하게 아이템 사본 3개와 골드 보상 하나를 고정합니다.
    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Reward")
    TArray<FRunItemDefinition> ItemChoices;

    UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Reward")
    int32 BonusGold = 0;

    // A portrait offers two ordinary items and still grants the optional unique with the selected item.
    // 초상화는 일반 장비 둘 중 하나를 고르고 고유 장비가 있다면 함께 지급합니다.
    bool IsPortrait() const { return SchemaVersion == PortraitVersion; }
    bool IsLoot() const { return SchemaVersion == LootVersion || IsPortrait(); }
    bool Grants(int32 Picked, int32 Index) const { return IsLoot() ? !IsPortrait() || Index == 2 || Index == Picked : Index == Picked; }
    bool CanPick(int32 Index) const { return Index >= 0 && Index < (IsPortrait() ? 2 : GetChoiceCount()); }
    TArray<FName> LoggedChoices(const TArray<FName>& Choices, int32 Index) const
    {
        if (!IsLoot()) return Choices;
        if (IsPortrait() && Index < 2) return {Choices[0], Choices[1]};
        return {Choices[Index]};
    }
    // Plunder grants one of the copies drawn from the defeated opponent's worn equipment, without gold.
    // 약탈은 이긴 상대의 착용 장비에서 뽑은 사본 중 하나를 골드 없이 지급합니다.
    bool IsPlunder() const { return SchemaVersion == PlunderVersion; }
    bool HasItemChoices() const { return SchemaVersion >= ItemChoiceVersion && SchemaVersion <= PortraitVersion; }
    int32 GetChoiceCount() const { return HasItemChoices() ? ItemChoices.Num() : GoldChoices.Num(); }
    bool HasValidChoiceCount() const
    {
        if (IsPortrait()) return FMath::IsWithinInclusive(ItemChoices.Num(), 2, 3);
        if (IsLoot()) return FMath::IsWithinInclusive(ItemChoices.Num(), 1, 2);
        if (IsPlunder()) return FMath::IsWithinInclusive(ItemChoices.Num(), 1, 3);
        return (SchemaVersion == GoldChoiceVersion || SchemaVersion == ItemChoiceVersion) && GetChoiceCount() == 3;
    }

    FRunGoldRewardClaim* FindItemClaim(FGuid ItemInstanceId)
    {
        if (!HasItemChoices() || !ItemInstanceId.IsValid()) return nullptr;
        return Claims.FindByPredicate([this, ItemInstanceId](const FRunGoldRewardClaim& Claim)
        {
            return ItemChoices.IsValidIndex(Claim.ChoiceIndex) && ItemChoices[Claim.ChoiceIndex].ItemInstanceId == ItemInstanceId;
        });
    }
};
