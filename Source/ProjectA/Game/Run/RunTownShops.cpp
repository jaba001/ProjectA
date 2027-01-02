#include "Game/Run/RunTownShops.h"

#include "Game/Run/RunItemRarityProbabilities.h"
#include "Game/Run/RunItemShopCatalog.h"
#include "Game/Run/RunTypes.h"
#include "ProjectA.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"

namespace
{
    // Grade columns follow the fixed columns; five empty cells keep the zone's grades.
    // 고정 열 뒤에 등급 열이 이어지며 다섯 칸이 모두 비면 구간의 등급 확률을 씁니다.
    const TCHAR* RuleHeaders[] =
    {
        TEXT("마을 태그"), TEXT("가격 배율"), TEXT("첫 리롤(G)"), TEXT("1G당 HP"), TEXT("이름표 문장"),
        TEXT("흰색"), TEXT("초록색"), TEXT("파란색"), TEXT("보라색"), TEXT("주황색")
    };
    constexpr int32 FirstRarityColumn = 5;

    bool ReadRule(const TArray<const TCHAR*>& Row, RunTownShops::FRule& Rule)
    {
        if (!ProjectACsv::ParseUnsignedFloat(Row[1], Rule.PriceScale)
            || !ProjectACsv::ParseUnsignedInt(Row[2], Rule.FirstReroll)
            || !ProjectACsv::ParseUnsignedInt(Row[3], Rule.HPPerGold)
            || Rule.PriceScale < 1.f
            || Rule.FirstReroll < 1
            || (Row[4][0] != 0 && FCString::Strcmp(Row[4], TEXT("O")) != 0)) return false;
        Rule.bNameplateEmblem = Row[4][0] != 0;
        if (Row[FirstRarityColumn][0] == 0) return true;
        Rule.Rarities.SchemaVersion = 1;
        for (int32 Column = FirstRarityColumn; Column < static_cast<int32>(UE_ARRAY_COUNT(RuleHeaders)); ++Column)
        {
            FRunItemRarityProbability& Entry = Rule.Rarities.Entries.AddDefaulted_GetRef();
            Entry.RarityTag = RunItemShopCatalog::ResolveRarityTag(RuleHeaders[Column]);
            if (!RunItemRarityProbabilities::ParseProbability(Row[Column], Entry.ProbabilityBasisPoints)) return false;
        }
        FText Error;
        return RunItemRarityProbabilities::Validate(Rule.Rarities, Error);
    }

    TMap<FGameplayTag, RunTownShops::FRule> LoadRules()
    {
        TMap<FGameplayTag, RunTownShops::FRule> Rules;
        FString Text;
        const bool bRead = ProjectACsv::LoadDataCatalog(TEXT("TOWN_SHOP_RULES.csv"), Text);
        const FCsvParser Parser(MoveTemp(Text));
        const auto& Rows = Parser.GetRows();
        if (!bRead || Rows.IsEmpty() || !ProjectACsv::HasExactHeader(Rows, RuleHeaders))
        {
            UE_LOG(LogProjectA, Error, TEXT("TOWN_SHOP_RULES.csv를 읽을 수 없거나 열 이름과 순서가 다릅니다."));
            return Rules;
        }
        for (int32 Index = 1; Index < Rows.Num(); ++Index)
        {
            const FGameplayTag Town = FGameplayTag::RequestGameplayTag(FName(Rows[Index][0]), false);
            RunTownShops::FRule Rule;
            if (Rows[Index].Num() == UE_ARRAY_COUNT(RuleHeaders)
                && Town.IsValid()
                && !Rules.Contains(Town)
                && ReadRule(Rows[Index], Rule)) Rules.Add(Town, MoveTemp(Rule));
            else UE_LOG(LogProjectA, Error, TEXT("TOWN_SHOP_RULES.csv %d행을 확인하세요."), Index + 1);
        }
        return Rules;
    }
}

const RunTownShops::FRule& RunTownShops::Find(FGameplayTag TownTag)
{
    static const TMap<FGameplayTag, FRule> Rules = LoadRules();
    static const FRule Common;
    const FRule* Rule = Rules.Find(TownTag);
    return Rule ? *Rule : Common;
}

int32 RunTownShops::Price(const FRunItemDefinition& Item, FGameplayTag TownTag)
{
    return FMath::CeilToInt32(Item.Price * Find(TownTag).PriceScale);
}

RunTownShops::FCost RunTownShops::GetCost(FGameplayTag TownTag, int32 Gold)
{
    const int32 HPPerGold = Find(TownTag).HPPerGold;
    FCost Cost;
    if (HPPerGold > 0) Cost.HP = Gold * HPPerGold;
    else Cost.Gold = Gold;
    return Cost;
}

bool RunTownShops::CanPay(const FRunPartyMember& Member, const FCost& Cost)
{
    return Member.Gold >= Cost.Gold && (Cost.HP == 0 || Member.CurrentHP - Cost.HP >= 1.f);
}

void RunTownShops::Pay(FRunPartyMember& Member, const FCost& Cost)
{
    Member.Gold -= Cost.Gold;
    if (Cost.HP <= 0) return;
    Member.CurrentHP -= Cost.HP;
    Member.PaidHP += Cost.HP;
}

FRunItemDefinition RunTownShops::MakePurchase(const FRunItemDefinition& Item, const FCost& Cost)
{
    FRunItemDefinition Copy = Item;
    Copy.bSaleLocked = Cost.HP > 0;
    return Copy;
}

FText RunTownShops::CostText(const FCost& Cost)
{
    return Cost.HP > 0 ? FText::Format(FText::FromString(TEXT("HP {0}")), FText::AsNumber(Cost.HP)) : FText::Format(FText::FromString(TEXT("{0}G")), FText::AsNumber(Cost.Gold));
}

FText RunTownShops::DescribePrice(const FRunItemDefinition& Item, FGameplayTag TownTag, const FRunPartyMember* Buyer)
{
    const int32 Gold = Price(Item, TownTag);
    const FCost Cost = GetCost(TownTag, Gold);
    const FText Text = CostText(Cost);
    if (Cost.HP > 0 && Buyer && CanPay(*Buyer, Cost)) return FText::Format(FText::FromString(TEXT("{0} (남는 HP {1})")), Text, FText::AsNumber(FMath::FloorToInt32(Buyer->CurrentHP - Cost.HP)));
    return Gold == Item.Price ? Text : FText::Format(FText::FromString(TEXT("{0} (원래 {1}G)")), Text, FText::AsNumber(Item.Price));
}
