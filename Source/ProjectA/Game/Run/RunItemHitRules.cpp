#include "Game/Run/RunItemHitRules.h"
#include "Combat/Round/CombatStatusRules.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "ProjectA.h"
#include "Serialization/Csv/CsvParser.h"
#include "Types/ProjectACsv.h"

namespace
{
    using namespace RunItemHitRules;

    bool ParseTiming(const FString& Text, ETiming& Timing)
    {
        static const TMap<FString, ETiming> Table =
        {
            {TEXT("대상별"), ETiming::EachTarget},
            {TEXT("첫 적중"), ETiming::FirstHit},
            {TEXT("적마다 한 번"), ETiming::OncePerEnemy},
            {TEXT("두 번째부터"), ETiming::Repeat},
            {TEXT("모든 적중"), ETiming::EveryHit},
            {TEXT("시전당 한 번"), ETiming::OncePerCast},
            {TEXT("이미 맞힌 적"), ETiming::Known},
            {TEXT("전투당 한 번"), ETiming::Once},
            {TEXT("둘째 적중"), ETiming::SecondHit},
            {TEXT("누적 적중"), ETiming::PerHit}
        };
        const ETiming* Found = Table.Find(Text);
        if (!Found) return false;
        Timing = *Found;
        return true;
    }

    bool ParseCondition(const FString& Text, ECondition& Condition)
    {
        static const TMap<FString, ECondition> Table =
        {
            {TEXT(""), ECondition::None},
            {TEXT("단독 적"), ECondition::LoneEnemy},
            {TEXT("다중 적중"), ECondition::MultiHit},
            {TEXT("단일 적중"), ECondition::SingleHit},
            {TEXT("첫 시전"), ECondition::FirstCast},
            {TEXT("마지막 공격자"), ECondition::LastAttacker},
            {TEXT("착용자 보호막"), ECondition::OwnerShield},
            {TEXT("대상 HP 이하"), ECondition::TargetLife},
            {TEXT("거리 이상"), ECondition::Far},
            {TEXT("거리 미만"), ECondition::Near},
            {TEXT("정지"), ECondition::Still},
            {TEXT("연속 시전"), ECondition::CastStreak},
            {TEXT("연속 적중"), ECondition::HitStreak},
            {TEXT("착용자 HP 이하"), ECondition::OwnerLife},
            {TEXT("대상 최대 HP"), ECondition::FullLife},
            {TEXT("대상 HP 손실"), ECondition::Injured},
            {TEXT("더 높은 HP"), ECondition::HigherLife},
            {TEXT("더 낮은 힘"), ECondition::LowerStrength},
            {TEXT("착용자 보호막 이상"), ECondition::OwnerShieldValue},
            {TEXT("대상 보호막"), ECondition::Shielded},
            {TEXT("방패 착용"), ECondition::HasShield},
            {TEXT("검 공격"), ECondition::WeaponOnly},
            {TEXT("빈 보조 손"), ECondition::EmptyHand},
            {TEXT("상태 없음"), ECondition::NoStatus},
            {TEXT("착용자 상태"), ECondition::OwnerStatus},
            {TEXT("이동 거리"), ECondition::Travel},
            {TEXT("사거리 끝"), ECondition::RangeEnd},
            {TEXT("남은 탄약 이하"), ECondition::RemainingAmmo},
            {TEXT("다른 대상"), ECondition::ChangedEnemy},
            {TEXT("준비 완료"), ECondition::Primed},
            {TEXT("잃은 HP 이상"), ECondition::LostHealth},
            {TEXT("첫 약한 피해"), ECondition::WeakHit},
            {TEXT("포위"), ECondition::Surrounded},
            {TEXT("고립"), ECondition::Isolated},
            {TEXT("외곽"), ECondition::Edge},
            {TEXT("첫 이동"), ECondition::FirstFlight},
            {TEXT("이동 중"), ECondition::InFlight},
            {TEXT("둘째부터"), ECondition::AfterFirst},
            {TEXT("정지 연속 피격"), ECondition::StillHits},
            {TEXT("최고 체력"), ECondition::HighestHealth},
            {TEXT("참격 변형"), ECondition::ConvertedSlash},
            {TEXT("피해 이상"), ECondition::DamageTaken},
            {TEXT("첫 직격"), ECondition::FirstContact},
            {TEXT("동료 미지정"), ECondition::Unclaimed},
            {TEXT("이동 직후"), ECondition::AfterWalk},
            {TEXT("첫 피격"), ECondition::FirstReceived},
            {TEXT("고립 비냉각"), ECondition::IsolatedWarm},
            {TEXT("준비한 검"), ECondition::PrimedSword},
            {TEXT("양손 적중"), ECondition::DualContact},
            {TEXT("누적 이동"), ECondition::TravelTotal},
            {TEXT("관통"), ECondition::Piercing},
            {TEXT("첫 접근 거리"), ECondition::FirstTravel},
            {TEXT("중독 없음"), ECondition::NonPoisoned},
            {TEXT("단독 지점"), ECondition::SinglePoint},
            {TEXT("경과 시간"), ECondition::Quiet},
            {TEXT("공격 스킬"), ECondition::Offense},
            {TEXT("지정한 적"), ECondition::Marked},
            {TEXT("냉각과 화상"), ECondition::FrostFire},
            {TEXT("혼자"), ECondition::Solo},
            {TEXT("근접 재사용"), ECondition::MeleeCooldown},
            {TEXT("보호막 스킬"), ECondition::SupportShield},
            {TEXT("둘째 대상"), ECondition::SecondContact},
            {TEXT("화상 또는 냉각"), ECondition::FireOrCold},
            {TEXT("가까운 동료"), ECondition::ClosestAlly},
            {TEXT("근접"), ECondition::Melee},
            {TEXT("기억한 적"), ECondition::TaggedEnemy},
            {TEXT("단일 공격"), ECondition::SingleAttack},
            {TEXT("두 적"), ECondition::DoubleInflict},
            {TEXT("무피격 공격"), ECondition::UnhurtStreak},
            {TEXT("밀어냄"), ECondition::HasPush},
            {TEXT("반격"), ECondition::Counter},
            {TEXT("보호막 외곽"), ECondition::ShieldEdge},
            {TEXT("보호막 지점"), ECondition::ShieldGround},
            {TEXT("세 공격자"), ECondition::ThreeAttackers},
            {TEXT("세 적 적중"), ECondition::TripleHit},
            {TEXT("아군 치유"), ECondition::AllyHeal},
            {TEXT("원거리 약자"), ECondition::FarInjured},
            {TEXT("이동 후 지점"), ECondition::MovingGround},
            {TEXT("잔탄 관통"), ECondition::LastPierce},
            {TEXT("절반 미만"), ECondition::BelowHalf},
            {TEXT("준비한 접근"), ECondition::PrimeWalk},
            {TEXT("준비한 중심"), ECondition::PrimeCenter},
            {TEXT("중심"), ECondition::Center},
            {TEXT("지점 공격"), ECondition::Ground},
            {TEXT("지점 시전 중"), ECondition::CastingGround},
            {TEXT("지점 전 도보"), ECondition::WalkGround},
            {TEXT("첫 다중 시전"), ECondition::FirstMulti},
            {TEXT("첫 정지 지점"), ECondition::StationaryGround},
            {TEXT("첫 팀 피격"), ECondition::FirstTeam},
            {TEXT("체력 완전 회복"), ECondition::FullHeal},
            {TEXT("추격 약자"), ECondition::Pursued},
            {TEXT("표적 전환 이동"), ECondition::SwitchWalk},
            {TEXT("피해 저장"), ECondition::Stored},
            {TEXT("화상 접근"), ECondition::BurnWalk},
            {TEXT("아군 보호막"), ECondition::OtherShield},
            {TEXT("내가 당긴 적"), ECondition::MinePulled},
            {TEXT("당겨진 적"), ECondition::Pulled},
            {TEXT("동료 적중"), ECondition::CoHit},
            {TEXT("두 번째 연속"), ECondition::SecondStreak},
            {TEXT("멀어진 적"), ECondition::Away},
            {TEXT("부채꼴 끝"), ECondition::FanEdge},
            {TEXT("부채꼴 중앙"), ECondition::FanCenter},
            {TEXT("아군 곁"), ECondition::Beside},
            {TEXT("연타 피격"), ECondition::ReceivedTwin},
            {TEXT("원거리 지점"), ECondition::FarPoint},
            {TEXT("자신 중심"), ECondition::CasterCircle},
            {TEXT("접근 공격자"), ECondition::Approacher},
            {TEXT("중심선 최근접"), ECondition::NearestMidline},
            {TEXT("첫 접근"), ECondition::FirstMove},
            {TEXT("첫 지점 공격"), ECondition::FirstGround},
            {TEXT("최근 동료 적중"), ECondition::RecentCoHit},
            {TEXT("최원거리 지점"), ECondition::FarGround},
            {TEXT("추격 거리"), ECondition::Chase},
            {TEXT("측면 이동"), ECondition::SideStep},
            {TEXT("팀 최초 근접"), ECondition::TeamFirstMelee},
            {TEXT("협공 접근"), ECondition::CoWalk},
            {TEXT("화상 후 전환"), ECondition::SwitchBurn},
            {TEXT("효과 시간"), ECondition::Timed},
            {TEXT("돌진 거리"), ECondition::Dash},
            {TEXT("단일 준비"), ECondition::PrimedSingle},
            {TEXT("한 명 범위"), ECondition::AreaSingle},
            {TEXT("반복 접근"), ECondition::SameWalk},
            {TEXT("가려진 적"), ECondition::Hidden},
            {TEXT("마지막 탄약"), ECondition::LastAmmo},
            {TEXT("직전 피해자"), ECondition::LastVictim},
            {TEXT("직사 주문"), ECondition::MagicShot},
            {TEXT("거리 경감"), ECondition::GuardDistance},
            {TEXT("세 대상 전환"), ECondition::ThreeShots},
            {TEXT("직선 이동"), ECondition::LineWalk},
            {TEXT("화상 사망"), ECondition::BurnDeath},
            {TEXT("다중 범위"), ECondition::AreaMany},
            {TEXT("시전 처치"), ECondition::CastKill},
            {TEXT("냉각 기억"), ECondition::TaggedChill},
            {TEXT("약자 지점"), ECondition::LowGround},
            {TEXT("재현 시각"), ECondition::ReplayClock},
            {TEXT("첫 타 빗나감"), ECondition::FirstMiss}
        };
        const ECondition* Found = Table.Find(Text);
        if (!Found) return false;
        Condition = *Found;
        return true;
    }

    bool ParseItemEvent(const FString& Text, EEvent& Event)
    {
        static const TMap<FString, EEvent> Table =
        {
            {TEXT("공격"), EEvent::Strike},
            {TEXT("방어"), EEvent::Guard},
            {TEXT("명중 후"), EEvent::Impact},
            {TEXT("피격 후"), EEvent::Hurt},
            {TEXT("처치"), EEvent::Kill},
            {TEXT("보호막 파괴"), EEvent::Break},
            {TEXT("보호막 소진"), EEvent::Broken},
            {TEXT("상태 소멸"), EEvent::Expire},
            {TEXT("스턴 종료"), EEvent::Recover},
            {TEXT("밀려남"), EEvent::Shove},
            {TEXT("상태 수신"), EEvent::Receive},
            {TEXT("상태 감소"), EEvent::Decrease},
            {TEXT("비피격"), EEvent::Idle},
            {TEXT("적 사망"), EEvent::EnemyDeath},
            {TEXT("상태 피해"), EEvent::Tick},
            {TEXT("지원"), EEvent::Support},
            {TEXT("시작"), EEvent::Start},
            {TEXT("상태 부여"), EEvent::Inflict},
            {TEXT("아군 사망"), EEvent::AllyDeath},
            {TEXT("시전"), EEvent::Cast},
            {TEXT("방전"), EEvent::Discharge},
            {TEXT("이동"), EEvent::Move},
            {TEXT("적 접근"), EEvent::Proximity},
            {TEXT("차단"), EEvent::Interrupt},
            {TEXT("동료 회복"), EEvent::TeamHeal},
            {TEXT("보호막 획득"), EEvent::Ward},
            {TEXT("아군 피격"), EEvent::TeamHurt},
            {TEXT("자기 상태"), EEvent::SelfStatus},
            {TEXT("흡혈"), EEvent::Leech},
            {TEXT("끌기"), EEvent::Pull},
            {TEXT("끌려감"), EEvent::Pulled},
            {TEXT("적 시전"), EEvent::EnemyCast},
            {TEXT("동료 합류"), EEvent::Join},
            {TEXT("도착"), EEvent::Arrive},
            {TEXT("공격 완료"), EEvent::Settle},
            {TEXT("밀기 완료"), EEvent::PushEnd},
            {TEXT("밀기 실패"), EEvent::PushFail}
        };
        const EEvent* Found = Table.Find(Text);
        if (!Found) return false;
        Event = *Found;
        return true;
    }

    bool ParseItemBonus(const FString& Text, EBonus& Bonus)
    {
        static const TMap<FString, EBonus> Table =
        {
            {TEXT(""), EBonus::None},
            {TEXT("회복"), EBonus::Heal},
            {TEXT("잃은 HP 회복"), EBonus::RecoverMissing},
            {TEXT("보호막"), EBonus::Shield},
            {TEXT("보호막 제거"), EBonus::Strip},
            {TEXT("다음 피해"), EBonus::NextDamage},
            {TEXT("다음 잃은 HP"), EBonus::NextMissing},
            {TEXT("다음 경감"), EBonus::Reduce},
            {TEXT("반사"), EBonus::Reflect},
            {TEXT("준비"), EBonus::Prime},
            {TEXT("다음 충전"), EBonus::Charge},
            {TEXT("탄약"), EBonus::Ammo},
            {TEXT("정화"), EBonus::Cleanse},
            {TEXT("자기 화상"), EBonus::SelfBurn},
            {TEXT("주변 전파"), EBonus::Splash},
            {TEXT("아군 회복"), EBonus::AllyHeal},
            {TEXT("아군 보호막"), EBonus::AllyShield},
            {TEXT("보호막 흡수"), EBonus::DrainShield},
            {TEXT("공격 전 경감"), EBonus::GuardUntilAttack},
            {TEXT("상태 이전"), EBonus::Transfer},
            {TEXT("파괴 보호막 흡수"), EBonus::BreakShare},
            {TEXT("무효 반사"), EBonus::BlockReflect},
            {TEXT("해독 회복"), EBonus::DetoxHeal},
            {TEXT("좌우 전파"), EBonus::Sides},
            {TEXT("변경 대상 접근 가속"), EBonus::SwitchSpeed},
            {TEXT("무효 후 근접 충전"), EBonus::BlockCharge},
            {TEXT("첫 접근 가속"), EBonus::FirstSpeed},
            {TEXT("근처 아군 보호막"), EBonus::NearShield},
            {TEXT("그대로 되돌림"), EBonus::Mirror},
            {TEXT("지연 회복"), EBonus::Delayed},
            {TEXT("되돌림"), EBonus::ReturnStatus},
            {TEXT("각도 감소"), EBonus::Narrow},
            {TEXT("최저 HP 피해"), EBonus::Weakest},
            {TEXT("대상 회복"), EBonus::Aid},
            {TEXT("밀기"), EBonus::Push},
            {TEXT("지정"), EBonus::Mark},
            {TEXT("근처 아군 회복"), EBonus::NearHeal},
            {TEXT("변환 보호막"), EBonus::Convert},
            {TEXT("최원거리 피해"), EBonus::Farthest},
            {TEXT("무효 후 강화"), EBonus::BlockBoost},
            {TEXT("관통"), EBonus::Pierce},
            {TEXT("당김"), EBonus::Pull},
            {TEXT("자기 냉각"), EBonus::SelfChill},
            {TEXT("가속"), EBonus::Speed},
            {TEXT("무효 후 준비"), EBonus::BlockPrime},
            {TEXT("파티 보호막"), EBonus::GroupShield},
            {TEXT("지원 강화"), EBonus::SupportBoost},
            {TEXT("잔여 전파"), EBonus::Carry},
            {TEXT("재생"), EBonus::Regen},
            {TEXT("경감 상한"), EBonus::Cap},
            {TEXT("다음 접근 가속"), EBonus::NextSpeed},
            {TEXT("정화 보호막"), EBonus::DetoxShield},
            {TEXT("적중점 전파"), EBonus::Centered},
            {TEXT("다음 시전 준비"), EBonus::PrimeCast},
            {TEXT("세 번째 배가 보호막"), EBonus::ThirdShield},
            {TEXT("근접 저장"), EBonus::MeleeStore},
            {TEXT("강타 충전"), EBonus::HeavyCharge},
            {TEXT("경감 저장"), EBonus::KeepGuard},
            {TEXT("공격자 지정"), EBonus::TagEnemy},
            {TEXT("근접 누적"), EBonus::MeleeCap},
            {TEXT("다음 주문 피해"), EBonus::SpellDamage},
            {TEXT("다음 회복 약화"), EBonus::WeakenHeal},
            {TEXT("도보 경감"), EBonus::WalkGuard},
            {TEXT("두 차례 경감"), EBonus::DoubleGuard},
            {TEXT("뒤쪽 한 명"), EBonus::Behind},
            {TEXT("반격 준비"), EBonus::Counter},
            {TEXT("반경 증가"), EBonus::Grow},
            {TEXT("보호막 공유"), EBonus::WardShare},
            {TEXT("보호막 복사"), EBonus::CopyShield},
            {TEXT("보호막 충전"), EBonus::WardCharge},
            {TEXT("보호막 피해 저장"), EBonus::StoreBreak},
            {TEXT("사거리"), EBonus::Reach},
            {TEXT("사망 전파"), EBonus::DeathSplash},
            {TEXT("상대 충전 지연"), EBonus::SlowCharge},
            {TEXT("상대 피해 감소"), EBonus::WeakenHit},
            {TEXT("상태 추가"), EBonus::Amplify},
            {TEXT("아군 반격"), EBonus::AllyCounter},
            {TEXT("아군 충전"), EBonus::AllyCharge},
            {TEXT("옆 적 밀기"), EBonus::PushNearby},
            {TEXT("저장 피해"), EBonus::SpendStore},
            {TEXT("주문 할인"), EBonus::Discount},
            {TEXT("지점 충전"), EBonus::GroundCharge},
            {TEXT("첫 상태 피해"), EBonus::FirstStatus},
            {TEXT("함께 보호막"), EBonus::TwinShield},
            {TEXT("회복 복사"), EBonus::CopyHeal},
            {TEXT("추가 피해"), EBonus::ExtraDamage},
            {TEXT("가까운 적 밀기"), EBonus::PushNearest},
            {TEXT("각도 증가"), EBonus::Widen},
            {TEXT("강타 누적"), EBonus::HeavyStore},
            {TEXT("거리 가속"), EBonus::ShortSpeed},
            {TEXT("거리 누적"), EBonus::StoreReach},
            {TEXT("공격자 당김"), EBonus::PullAttacker},
            {TEXT("그물 반경"), EBonus::WiderNet},
            {TEXT("근접 전 가속"), EBonus::SpeedToMelee},
            {TEXT("근처 절반"), EBonus::HalfNearby},
            {TEXT("기본 충전"), EBonus::BasicCharge},
            {TEXT("냉각 밀기"), EBonus::IcePush},
            {TEXT("누적 사거리"), EBonus::Stretch},
            {TEXT("대상 할인"), EBonus::TargetDiscount},
            {TEXT("동료 충전 전체"), EBonus::PartyCharge},
            {TEXT("동행 가속"), EBonus::MatchSpeed},
            {TEXT("마나"), EBonus::Mana},
            {TEXT("밀고 지정"), EBonus::PushMark},
            {TEXT("반경 거리"), EBonus::LargerRadius},
            {TEXT("받은 피해 저장"), EBonus::StoreLoss},
            {TEXT("보호막 약화"), EBonus::WeakenWard},
            {TEXT("보호막 전환 피해"), EBonus::ConvertShield},
            {TEXT("상태 가속"), EBonus::StatusSpeed},
            {TEXT("아군 피해"), EBonus::AllyDamage},
            {TEXT("옆 적 끌기"), EBonus::PullOther},
            {TEXT("인접 보호막"), EBonus::TwinNear},
            {TEXT("일시 경감"), EBonus::TimedGuard},
            {TEXT("저장 화상"), EBonus::SpendBurn},
            {TEXT("적 끌기"), EBonus::PullNext},
            {TEXT("제한 충전"), EBonus::CapCharge},
            {TEXT("지혈 회복"), EBonus::StopBleed},
            {TEXT("탄속 증가"), EBonus::FasterBolt},
            {TEXT("파티 회복"), EBonus::PartyHeal},
            {TEXT("한정 반사"), EBonus::Thorns},
            {TEXT("협공 보호막"), EBonus::CoShield},
            {TEXT("협공 회복"), EBonus::CoHeal},
            {TEXT("화상 감소"), EBonus::CoolOff},
            {TEXT("화상 저장"), EBonus::RememberBurn},
            {TEXT("후방 절반"), EBonus::HalfBehind},
            {TEXT("자기 상태"), EBonus::SelfStatus},
            {TEXT("흡혈"), EBonus::Leech},
            {TEXT("지점 재현"), EBonus::GroundEcho},
            {TEXT("재현 사격"), EBonus::ReplayShot},
            {TEXT("화상 회복"), EBonus::BurnRestore},
            {TEXT("보호막 복원"), EBonus::RestoreWard},
            {TEXT("밀기 피해"), EBonus::DistanceDamage},
            {TEXT("처치 관통"), EBonus::KillPierce},
            {TEXT("적중 보호막"), EBonus::WardByHit},
            {TEXT("거리 경감 준비"), EBonus::ArmDistance},
            {TEXT("분열탄"), EBonus::Split},
            {TEXT("불씨"), EBonus::Embers},
            {TEXT("강타 재현"), EBonus::HeavyEcho},
            {TEXT("거리 밀기"), EBonus::DistancePush},
            {TEXT("돌진 불길"), EBonus::Trail},
            {TEXT("보호막 추가 피해"), EBonus::ShieldHit},
            {TEXT("지연 화상"), EBonus::Afterburn},
            {TEXT("끝 대상 당김"), EBonus::LastPull},
            {TEXT("최원거리 상태"), EBonus::FarStatus},
            {TEXT("무효 보호막"), EBonus::BlockWard},
            {TEXT("덩굴"), EBonus::Vine},
            {TEXT("도약"), EBonus::Leap},
            {TEXT("후방 참격"), EBonus::Rear},
            {TEXT("근접 재현"), EBonus::MeleeEcho},
            {TEXT("범위 배율"), EBonus::RangeScale},
            {TEXT("협공 저체력"), EBonus::WeakerAid},
            {TEXT("끝 대상 밀기"), EBonus::LastPush},
            {TEXT("보조탄"), EBonus::ExtraShot},
            {TEXT("원형 전환"), EBonus::Circle},
            {TEXT("불덩이 분기"), EBonus::FireBranch},
            {TEXT("동료 재생"), EBonus::AllyRegen},
            {TEXT("상태 무효"), EBonus::BlockStatus},
            {TEXT("나머지 대상"), EBonus::Remaining},
            {TEXT("적중 최저 피해"), EBonus::FinishLowest},
            {TEXT("상태 경감"), EBonus::StatusGuard},
            {TEXT("빗나감 준비"), EBonus::MissPrime},
            {TEXT("후퇴"), EBonus::Backstep}
        };
        const EBonus* Found = Table.Find(Text);
        if (!Found) return false;
        Bonus = *Found;
        return true;
    }

    bool ParseFlag(const TCHAR* Text, bool& bValue)
    {
        int32 Value = 0;
        if (!ProjectACsv::ParseUnsignedInt(Text, Value) || Value > 1) return false;
        bValue = Value == 1;
        return true;
    }

    // An empty cell means no status. A filled cell must name a status the combat rules support.
    // 빈 칸은 상태 없음이며, 값이 있으면 전투 규칙이 지원하는 상태여야 합니다.
    bool ParseStatus(const TCHAR* Text, FGameplayTag& Status)
    {
        if (!*Text) return true;
        Status = FGameplayTag::RequestGameplayTag(FName(Text), false);
        return CombatStatusRules::IsSupportedStatus(Status);
    }

    struct FHitRuleTable
    {
        TMap<FName, FGameplayTag> Items;
        TMap<FName, FName> IconSources;
        TMap<FGameplayTag, FName> Owners;
        TMap<FGameplayTag, TArray<FRule>> Rules;
        bool bLoaded = false;

        FHitRuleTable()
        {
            bLoaded = Load(false) && Load(true);
            if (!bLoaded) UE_LOG(LogProjectA, Error, TEXT("장비 적중 효과 표가 잘못되었습니다."));
        }

        bool Load(bool bMonster)
        {
            FString Text;
            if (!ProjectACsv::LoadDataCatalog(bMonster ? TEXT("MONSTER_ITEM_EFFECTS.csv") : TEXT("ITEM_HIT_RULES.csv"), Text)) return false;
            const FCsvParser Parser(MoveTemp(Text));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] =
            {
                TEXT("아이템 ID"), TEXT("효과 태그"), TEXT("스킬 태그"), TEXT("탄약 스킬"), TEXT("이 무기"), TEXT("발동"), TEXT("시전 주기"), TEXT("시전 순번"), TEXT("조건"),
                TEXT("조건 상태"), TEXT("조건 수치"), TEXT("소모"), TEXT("부여 상태"), TEXT("수치"), TEXT("추가 피해"), TEXT("피해 배율(%)"), TEXT("방어 무시"), TEXT("설명")
            };
            const TCHAR* Extra[] = {TEXT("발동 시점"), TEXT("부가 효과"), TEXT("부가 수치"), TEXT("범위(m)"), TEXT("아이콘 원본")};
            TArray<const TCHAR*> Columns;
            Columns.Append(Headers, UE_ARRAY_COUNT(Headers));
            if (bMonster) Columns.Append(Extra, UE_ARRAY_COUNT(Extra));
            if (Rows.Num() < 2 || !ProjectACsv::HasExactHeader(Rows, Columns)) return false;
            const FGameplayTag Root = FGameplayTag::RequestGameplayTag(TEXT("Item.Hit"), false);
            const auto Fail = [bMonster](int32 Index)
            {
                UE_LOG(LogProjectA, Error, TEXT("%s %d행 오류"), bMonster ? TEXT("MONSTER_ITEM_EFFECTS.csv") : TEXT("ITEM_HIT_RULES.csv"), Index + 1);
                return false;
            };
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                const auto& Row = Rows[Index];
                if (Row.Num() != Columns.Num()) return Fail(Index);
                const FName Item(Row[0]);
                FRule Rule;
                Rule.Tag = FGameplayTag::RequestGameplayTag(FName(Row[1]), false);
                // One tag links one item to all of its rows. Sharing a tag between items would merge their effects.
                // 태그 하나가 아이템 하나의 모든 행을 묶습니다. 아이템끼리 태그를 공유하면 효과가 합쳐지므로 막습니다.
                if (Item.IsNone()
                    || !Root.IsValid()
                    || !Rule.Tag.MatchesTag(Root)
                    || Rule.Tag == Root
                    || Owners.FindOrAdd(Rule.Tag, Item) != Item
                    || Items.FindOrAdd(Item, Rule.Tag) != Rule.Tag) return Fail(Index);
                TArray<FString> Skills;
                FString(Row[2]).ParseIntoArray(Skills, TEXT(";"));
                for (const FString& Skill : Skills)
                {
                    const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Skill.TrimStartAndEnd()), false);
                    if (!Tag.IsValid()) return Fail(Index);
                    Rule.Skills.AddTag(Tag);
                }
                float Percent = 0.f;
                if (!ParseFlag(Row[3], Rule.bAmmo)
                    || !ParseFlag(Row[4], Rule.bOwnWeapon)
                    || !ParseTiming(Row[5], Rule.Timing)
                    || !ProjectACsv::ParseUnsignedInt(Row[6], Rule.Period)
                    || !ProjectACsv::ParseUnsignedInt(Row[7], Rule.Phase)
                    || !ParseCondition(Row[8], Rule.Condition)
                    || !ParseStatus(Row[9], Rule.RequiredStatus)
                    || !ProjectACsv::ParseUnsignedInt(Row[10], Rule.RequiredValue)
                    || !ProjectACsv::ParseUnsignedInt(Row[11], Rule.Consume)
                    || !ParseStatus(Row[12], Rule.Status)
                    || !ProjectACsv::ParseUnsignedInt(Row[13], Rule.Value)
                    || !ProjectACsv::ParseDecimalFloat(Row[14], Rule.Damage)
                    || !ProjectACsv::ParseDecimalFloat(Row[15], Percent)
                    || !ProjectACsv::ParseDecimalFloat(Row[16], Rule.ArmorIgnore)) return Fail(Index);
                Rule.Scale = Percent / 100.f;
                if (bMonster)
                {
                    const FName Icon(Row[22]);
                    if (Icon.IsNone() || Item == Icon
                        || IconSources.FindOrAdd(Item, Icon) != Icon
                        || !ParseItemEvent(Row[18], Rule.Event)
                        || !ParseItemBonus(Row[19], Rule.Bonus)
                        || !ProjectACsv::ParseUnsignedInt(Row[20], Rule.Amount)
                        || !ProjectACsv::ParseDecimalFloat(Row[21], Rule.Radius)
                        || Rule.Radius < 0.f
                        || Rule.Radius > 30.f) return Fail(Index);
                    Rule.Radius *= 100.f;
                }
                const bool bRequires = Rule.RequiredStatus.IsValid();
                const bool bNumber = UsesNumber(Rule.Condition);
                const bool bGrants = Rule.Status.IsValid();
                // The condition number belongs either to a required status or to a numeric condition, never to both.
                // 조건 수치는 조건 상태나 수치 조건 중 하나에만 쓰며 둘을 함께 쓰지 않습니다.
                if (Rule.Period < 1
                    || Rule.Phase >= Rule.Period
                    || (bRequires && bNumber)
                    || (bRequires || bNumber) != (Rule.RequiredValue > 0)
                    || Rule.Consume > (bRequires ? Rule.RequiredValue : 0)
                    || bGrants != (Rule.Value > 0)
                    || Rule.Damage < 0.f
                    || Rule.Scale <= 0.f
                    || Rule.ArmorIgnore < 0.f
                    || Rule.ArmorIgnore > RunArmorRules::Highest
                    || (!bGrants
                        && Rule.Damage <= 0.f
                        && Rule.Scale == 1.f
                        && Rule.ArmorIgnore <= 0.f
                        && Rule.Bonus == EBonus::None)) return Fail(Index);
                Rule.DescriptionTemplate = Row[17];
                Rules.FindOrAdd(Rule.Tag).Add(MoveTemp(Rule));
            }
            return true;
        }

    };

    const FHitRuleTable& HitRuleTable()
    {
        static const FHitRuleTable Table;
        return Table;
    }
}

bool RunItemHitRules::UsesNumber(ECondition Condition)
{
    return Condition == ECondition::TargetLife
        || Condition == ECondition::OwnerLife
        || Condition == ECondition::OwnerShieldValue
        || Condition == ECondition::Travel
        || Condition == ECondition::Dash
        || Condition == ECondition::LineWalk
        || Condition == ECondition::LowGround
        || Condition == ECondition::ReplayClock
        || Condition == ECondition::Away
        || Condition == ECondition::FarPoint
        || Condition == ECondition::RecentCoHit
        || Condition == ECondition::Chase
        || Condition == ECondition::SideStep
        || Condition == ECondition::UnhurtStreak
        || Condition == ECondition::FarInjured
        || Condition == ECondition::LastPierce
        || Condition == ECondition::PrimeCenter
        || Condition == ECondition::Center
        || Condition == ECondition::WalkGround
        || Condition == ECondition::Pursued
        || Condition == ECondition::SwitchWalk
        || Condition == ECondition::BurnWalk
        || Condition == ECondition::TravelTotal
        || Condition == ECondition::FirstTravel
        || Condition == ECondition::Quiet
        || Condition == ECondition::MeleeCooldown
        || Condition == ECondition::RangeEnd
        || Condition == ECondition::RemainingAmmo
        || Condition == ECondition::WeakHit
        || Condition == ECondition::LostHealth
        || Condition == ECondition::StillHits
        || Condition == ECondition::DamageTaken
        || Condition == ECondition::Far
        || Condition == ECondition::Near
        || Condition == ECondition::Still
        || Condition == ECondition::CastStreak
        || Condition == ECondition::HitStreak;
}

bool RunItemHitRules::IsLoaded()
{
    return HitRuleTable().bLoaded;
}

void RunItemHitRules::AppendTags(FName ItemId, FGameplayTagContainer& Tags)
{
    const FHitRuleTable& Table = HitRuleTable();
    if (!Table.bLoaded) return;
    if (const FGameplayTag* Tag = Table.Items.Find(ItemId)) Tags.AddTag(*Tag);
}

TConstArrayView<RunItemHitRules::FRule> RunItemHitRules::Find(FGameplayTag Tag)
{
    const FHitRuleTable& Table = HitRuleTable();
    const TArray<FRule>* Found = Table.bLoaded ? Table.Rules.Find(Tag) : nullptr;
    return Found ? TConstArrayView<FRule>(*Found) : TConstArrayView<FRule>();
}

const TMap<FName, FGameplayTag>& RunItemHitRules::Items()
{
    return HitRuleTable().Items;
}

FName RunItemHitRules::IconSource(FName ItemId)
{
    const FName* Source = HitRuleTable().IconSources.Find(ItemId);
    return Source ? *Source : ItemId;
}

FText RunItemHitRules::Description(const FRule& Rule)
{
    FString Text = Rule.DescriptionTemplate;
    Text.ReplaceInline(TEXT("{수치}"), *FString::FromInt(Rule.Value));
    Text.ReplaceInline(TEXT("{부가 수치}"), *FString::FromInt(Rule.Amount));
    Text.ReplaceInline(TEXT("{피해}"), *FString::Printf(TEXT("%g"), Rule.Damage));
    Text.ReplaceInline(TEXT("{배율}"), *FString::Printf(TEXT("%g%%"), FMath::Abs(Rule.Scale - 1.f) * 100.f));
    Text.ReplaceInline(TEXT("{조건 수치}"), *FString::FromInt(Rule.RequiredValue));
    Text.ReplaceInline(TEXT("{소모}"), *FString::FromInt(Rule.Consume));
    Text.ReplaceInline(TEXT("{방어 무시}"), *FString::Printf(TEXT("%g"), Rule.ArmorIgnore));
    return FText::FromString(MoveTemp(Text));
}
