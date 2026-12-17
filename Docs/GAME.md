# ProjectA 현재 상태

쿨타임 기반 풀 오토배틀 로그라이트. 파티를 꾸려 마을과 전투를 오가며 장비로 빌드를 만든다. 수치는 모두 시험값이다. 남은 작업은 [TODO](TODO.md).

## 1 Run

```text
파티 생성(1~4명) → [마을(퀘스트 NPC) → (퀘스트 시) 세 몬스터 중 선택 → PvE → 마을 → Snapshot 전투] × 10구간(PvP 10승까지, 진 PvP마다 +1구간) → 결과
```

- 레벨: `Core/MainMenu` → `Core/Town`. 마을 Run 전투는 방문 마을의 전투 레벨에서, 그 밖은 시험 그리드에서 한다.
- 메인 메뉴 제목은 `UI/MainMenu/WBP_MainMenuScreenWidget`의 `Text_Title`에서 편집한다. 이어갈 싱글플레이 저장이 있으면 맨 위에 이어하기와 항복하기가 보인다.
- 공통 UI의 글꼴·색·브러시는 `UI/Shared/DA_JourneyStyle`, 파티 편성 배치는 `UI/MainMenu/WBP_CharacterCreationWidget`에서 편집한다.
- 파티 편성의 돌바닥·바위·풀과 황금밀밭 원경은 `Core/MainMenu` 레벨의 `PartyStage` 폴더에 있다. 풍차 속도·밀밭 바람·캐릭터 확대 시 원경 흐림은 `UI/MainMenu/PartyStage/M_WheatfieldHills`에서 조절한다.
- 디버그 전투: `Development/DebugCombat`(`BP_CombatDebugGameMode`). Run과 무관하게 전사 1 vs 기본 적 1로 시작하며, 디버그 패널에서 유닛 추가·장비/스킬 변경·자동 전투 전환을 한다. 기본은 라운드 계획 흐름이다.
- PvE는 마을 퀘스트 NPC에게 받는다. 받지 않고 성문으로 떠나면 그 PvE를 건너뛰고(전투·보상·성장 없음) 바로 Snapshot 전투로 간다.
- 퀘스트 PvE와 그 뒤 Snapshot 전투는 같은 마을(같은 건물 구성)을 쓴다. PvE를 마치면 떠났던 마을로 돌아온다. 마을과 상점 진열(상품·판매 표시·리롤 가격)은 Snapshot 전투 뒤(승패 무관)에 바뀌며, 퀘스트 전후에는 그대로 유지한다.
- 퀘스트 게시판 카드는 난이도와 몬스터 초상화·이름만 보인다(능력치 비공개). 몬스터를 고르기 전 "마을로 돌아가기"로 같은 마을·같은 상점 진열로 돌아간다. 초상화는 `UI/MonsterPortraits/T_MonsterPortrait_<몬스터 ID>`(`BakeMonsterPortraits.py`)이며 없으면 경고 후 이름만 보인다.
- PvE 승리: 최대 HP +5·속도 +1, 생존자 HP 20~40 회복, 아이템 3택1, 공통 골드.
- Snapshot 상대: Snapshot 전투로 출발할 때(성문·퀘스트 건너뛰기) 그 회차 상대를 정해 Run에 저장하며 미리보기·전투·이어하기가 같은 상대를 쓴다. 게시된 Snapshot이 없어 지금은 항상 로컬 더미다. 더미는 파티 인원만큼, 전사·궁수·마법사·도적 순. 직업 능력치 + 구간당 힘·지능 +1, HP·추가 속도는 `MONSTER_ENCOUNTERS` Snapshot 열(HP 100+5/구간). 직업 시작 무기와 같은 형태 무기 + 투구·갑옷·장갑·신발을 구간 단계 등급(흰→파→보→주, 첫 단계 투구는 초록 포함)으로 골라 파티와 같은 규칙으로 착용한다(능력치·스킬·외형). 고르는 시드가 0으로 고정이라 모든 Run의 상대 장비가 같다.
- Snapshot 전투·패배는 보상 없음.
- 목숨 1개(+ Run에 저장하는 추가 목숨 `BonusLives`, 이를 주는 아이템·효과는 아직 없음): 전멸(퀘스트 PvE·Snapshot 모두)하면 목숨 1개를 잃고 전원 최대 HP·MP로 부활한다. 진 PvE는 보상·성장 없이, 진 PvP는 승수 없이 넘기고 다음 단계로 간다(진 PvP 뒤에는 다음 마을·다음 구간). Run은 PvP 10승에 끝난다. 목숨으로 넘긴 PvP 패배마다 경로 끝에 구간이 하나 늘고, 10구간 뒤의 추가 구간은 10구간의 몬스터·PvP 회차·보상·성장·휴식을 반복한다. 목숨이 없을 때 전멸하면 Run 종료. 목숨·PvP 승수는 골드 패널에 표시. Run이 끝나면 PvP 승패를 합산해 MMR에 한 번 반영하고 결과창에 전후 평점·계급을 보인다(PvP 결과창에는 예상 변동). 계급은 아이언~다이아 각 5등급과 전설이며 아이언 V에서 시작한다.
- 시작 골드 10G(직접 조작 캐릭터만). 오토배틀에서는 전원 AI로 행동한다.
- 편성·HP·골드는 Run 생성 시 CSV에서 읽어 저장한다.
- 선택 기록: 새 Run은 건물 입장·상점 진열·리롤·구매·판매·서비스·전투 보상·난이도·퀘스트 건너뛰기·전투 결과를 제시된 후보와 함께 Run 저장에 기록한다(장비 장착·물약 사용은 제외). 기본 저장 슬롯의 플레이는 `Saved/RunHistory/<RunId>.json`으로 내보내며 계정·캐릭터 이름은 넣지 않는다. 집계는 [Scripts README 42번](../Source/ProjectAEditor/Scripts/README.md#42-run-선택-통계).

| 데이터 | CSV |
|---|---|
| 난이도 배율 | `PVE_DIFFICULTIES` |
| 지역·편성 | `MONSTER_ENCOUNTERS` (최소 적 2마리) |
| HP 곡선 | `PVE_HEALTH_CURVE` |

## 2 직업과 능력치

| 직업 | HP | 힘 | 민첩 | 지능 | 시작 장비 |
|---|---:|---:|---:|---:|---|
| 전사 | 100 | 10 | 5 | 1 | 보병 장검·철테 방패 |
| 마법사 | 100 | 1 | 5 | 10 | 견습생의 지팡이 |
| 궁수 | 100 | 5 | 7 | 4 | 물푸레나무 활·생가죽 화살통 |
| 도적 | 100 | 5 | 10 | 1 | 여행용 단도 2자루 |

- 힘: 근접 스킬 피해 +1/점. 지능: 마법 스킬 피해 +1/점, 최대 MP = 지능 × 10.
- 민첩: 근접 이동 속도. 오토배틀에는 속도에 따른 첫 행동 지연이 없다(속도 시차는 디버그 라운드 계획 흐름에만 남음).
- MP는 전투 중 자연 회복 없이 다음 전투로 이월한다. 무기 액티브별 비용은 [액티브 표](../DataCatalogs/WEAPON_ACTIVES.csv)를 따른다.

## 3 전투(오토배틀)

- **액티브**는 AI가 선택하는 무기 스킬이다. 전투 시작부터 동시에 충전되며 하나를 쓰면 해당 유닛의 충전이 초기화된다. [무기별 액티브](../DataCatalogs/WEAPON_LOADOUTS.csv)의 충전·MP·탄약·위력은 [액티브 63종](../DataCatalogs/WEAPON_ACTIVES.csv)과 장비 태그로 정한다. 그 밖의 스킬은 `SKILL_COOLDOWNS`와 기본 충전 시간을 따른다.
- 휩쓸기는 기본 2.5m·100°·3.5초, 최소 2명이다. 장비에 따라 각도·길이·폭·원형·직선·최소 인원·위력·충전이 달라진다. 행동 선택·예고·충돌은 유닛별 변형 정보를 사용한다. [조합별 시험값](TODO.md#참격의-크기)
- AI 스킬 선택(행동이 끝날 때마다):
  1. 위험한 아군(HP 50% 이하, `ProtectAlly`는 조금이라도 다친 아군)이 있으면 회복·보호막 스킬을 기다려 가장 다친 아군에게 쓴다.
  2. 아니면 충전이 가장 긴 공격 스킬을 기다려 쓴다(`HighestDamage`는 위력 최고, 같으면 장착 순서). MP·탄약·대상이 없는 스킬은 후보에서 빠진다.
  3. 공격 스킬이 하나도 쓸 수 없으면 대체 스킬(`Skill.AI.Fallback`): 비무장 공격과 기본 무기 타격(`BasicWeaponAttacks`).
- 무기 타격은 `AM_WeaponStrike`(Greystone 중간 공격)로 무기를 휘두른다. 주먹 몽타주는 비무장 공격만. `ConfigureWeaponStrikeMontage.py`로 연결.
- 혼란: 충전된 스킬 중 무작위를 무작위 유효 대상에게.
- 적중은 서버 충돌 판정(근접 sweep·범위 overlap·투사체). 명중 확률 없음.
- 근접 유닛은 공격한 위치와 방향을 유지한다. **전열 보호**는 근접 스킬로 적을 고를 때 현재 수평 위치로 판정한다. 공격자와 대상 사이에서 대상과 2m 이내, 공격선에서 좌우 1m 이내인 대상 팀 생존자가 공격자에게 더 가까우면 해당 대상을 직접 고를 수 없다. 측면으로 돌아가면 다시 판정한다. 범위 피해는 그대로 맞는다.
- 전열 보호 표시는 하나 이상의 적 방향에서 보호받는다는 뜻이다. 실제 선택 가능 여부는 공격자마다 다르다. **횡베기**는 조준점에서 공격 방향과 직각으로 좌우 각각 스킬의 설정 폭(`MeleeAreaHalfExtent.Y`, 기본 2.5m)만큼 쓸어 캡슐 충돌과 가림을 검사한다.
- **지면 공격**은 행동 확정 시 선택한 유닛의 현재 위치에 조준점을 고정한다. 판정 전에 떠나면 피할 수 있다. 디버그에서 직접 지점을 선택하면 해당 위치를 쓴다. 접근 지점이 필요한 AI 스킬은 예약 가능한 곳 중 목표와 수평 거리가 가장 짧은 곳으로 간다. 간편 스킬의 범위는 `AreaRadiusCm`, 직접 작성한 라운드 스킬은 해당 충돌 설정을 쓴다.
- 마법 시전 몽타주(Paragon, 선딜 0.3초에 발동): 투사체·직선·연쇄 Gideon `AM_MagicProjectileCast`(1.2초), 범위 Muriel `AM_MagicAreaCast`(2.3초), 회복·보호막 Muriel `AM_MagicSupportCast`(1.3초).
- 시점: 탑뷰 2.5초 → 자기 캐릭터 3인칭(뒤 위쪽, 자동 전투는 아군이 모두 AI라 첫 생존 아군). 따라가던 캐릭터가 쓰러지면 다른 아군으로 넘어가지 않고 생존 유닛 전체를 담는 쿼터뷰, 종료 시 탑뷰. `V`로 탑뷰 전환.
- 체크포인트는 전투 시작 시점. 강제 종료 시 전투를 처음부터 다시 한다.
- 설정: `DefaultGame.ini` `[/Script/ProjectA.ProjectAAutoBattleSettings]`.

**상태이상**(상태 펄스 3초마다 처리, 전투 종료 시 제거)

| 상태 | 효과 |
|---|---|
| 화상 | B 피해 후 `max(0, floor(B/2)-1)`로 감소 |
| 중독 | P 피해 후 1 감소 |
| 출혈 | 오토배틀에서 공격 액티브 시작 시 수치만큼 피해 후 1 감소. 기본 상한 5 |
| 냉각 | 속도 −수치 |
| 빙결 | 다음 펄스부터 펄스 1회 동안 행동 차단 |
| 스턴 | 적중 즉시 1초 행동 차단 |
| 혼란 | 다음 펄스부터 펄스 1회 동안 무작위 행동 |
| 감전 | 다음 직접 피해 적중 순간 피격자와 그 중심에서 수평 반경 1m 이내인 같은 팀 생존자에게 감전 수치만큼 번개 피해를 1회씩 주고 소모한다. 전도 피해는 다른 감전을 발동시키지 않는다. |

- 장비 전투에서 빙결은 대상마다 9초, 혼란은 6초 간격을 둔다. 스턴과 빙결은 서로의 연속 발동을 제한한다. 장비가 없는 기본 상태 처리에서는 진행 중인 빙결·혼란이 한 펄스까지 연장된다.
- 직접 적중 시 기존 상태를 먼저 확인한다. 장비가 출혈을 중독으로, 중독을 화상으로, 화상을 냉각으로 바꾸거나 상태량을 늘릴 수 있다. 일반 직격의 화상은 시전당 8·보유 16, 중독은 시전당 6·보유 10이 상한이다.

## 4 장비

- 슬롯: 무기 2(양손 무기 2칸)·투구·갑옷·장갑·신발·액세서리 1.
- 무기 외형은 아이템 ID로 기획표에서 읽는다. 검·단검·활 각 4종, 방패 5종, 스태프·화살통 각 7종은 [전용 메시](../Source/ProjectAEditor/Scripts/README.md#41-장착-무기-외형)를 사용한다.
- [장비 405종](../DataCatalogs/ITEM_DESIGN_DRAFT.csv)은 무기·보조 102종, 투구 70종, 갑옷 53종, 장갑 56종, 신발 60종, 액세서리 64종이다. 공통 323종·특산품 58종·몬스터 유니크 24종으로 구분한다. 공통 등급 가중치는 흰·초록·파랑·보라·주황 순으로 50/30/15/4/1이다.
- 40개 마을마다 파란 특산 1종과 보라 공유 특산 1종을 서로 다른 부위 상점에 추가한다. 일반 진열 5칸을 리롤해도 특산품과 판매 상태는 유지한다.
- 몬스터 12종마다 전용 장비 후보가 2종씩 있다. [드롭 표](../DataCatalogs/MONSTER_DROPS.csv)는 새 Run에서 PvE 번호·목표·아이템·만분율을 고정한다. 실제 편성에 있는 목표의 당첨품만 공통 무기 1개를 대신한다. 현재 확률은 미지정으로 공통 무기 3종을 제시한다.
- 상점·가방·장착·전리품은 `/Game/User_JeHoon/UI/Shared/ItemIcons/T_Item_<아이템 ID>`의 일러스트를 공유한다. 기본 크기는 44×44이며 등급은 UI에서 표시한다. [임포트 도구](../Source/ProjectAEditor/Scripts/BakeItemIcons.py)는 `Saved/ArmoryIcons/Tiles`의 같은 이름 PNG를 읽는다. 덮어쓰기는 `-ItemIconOverwrite`로만 한다.
- 상점·가방·장착·전리품 툴팁과 사전은 장비 수치, 투구 AI, 패시브 발동 조건·한도, 스킬 변형, 액티브별 조건·기본 수치를 함께 표시한다. 사전은 새 여정의 장비를, 툴팁은 해당 여정에 저장된 장비를 기준으로 한다.
- 액티브는 장착 무기로 정해진다. 무기 스킬이 하나도 없을 때만 비무장 기본 공격을 쓴다.
- **패시브**는 액티브 충전과 별도로 처리한다. [효과별 수치](../DataCatalogs/ITEM_PASSIVES.csv)에 내부 쿨타임·전투당 한도·이동 속도·거리를 둔다. 명시적으로 충전을 바꾸는 효과만 무기 충전에 영향을 준다.
- [신발](SHOE_MOVEMENT_ASSETS.csv)은 기본형 34종·기동 17종·회피 9종이다. 도보 증가율은 49종, 조건부 가속은 그중 8종이다. 전용 동작은 도보 가속을 적용하지 않는다.
- 회피는 전투당 2점과 신발별 횟수·쿨타임을 함께 소모한다. 근접 공격 후 구르기는 1점, 점멸은 2점이다. 피해 무효화 없이 실제 움직인 위치에서 피격을 판정한다. 투구는 목표와 이동 후보의 우선순위를 바꾼다.
- 쌍수 단검은 이중타격을 쓴다. 물푸레나무 활의 `사격`은 화살통 탄약을 소모하며 0발이면 사용할 수 없다. 화살통은 전투마다 보충한다.
- 적용 수치: 물리·마법 피해, 물리 피해 감소(최대 90%), 최대 HP·HP%·힘·민첩·지능·최대 MP.

**투구 AI 줄**의 대표 태그는 아래와 같다. 전체 조건은 [장비 카탈로그](../DataCatalogs/ITEM_DESIGN_DRAFT.csv)의 `AI 줄`과 [태그 정의](../Source/ProjectA/Game/Run/RunItemAiRules.cpp)를 따른다.

| 그룹 | 한도 | 태그(`AI.` 생략) |
|---|---:|---|
| 대상 조건 | 2 | `Target.Filter.` RangedWeapon(투사체 스킬 보유)·Healer·LastAttacker·NoStatus·Disabled(빙결·스턴)·AllyAttacker(HP 비율 최저 아군 공격자)·GuardedAllyAttacker(가장 가까운 아군 공격자) |
| 대상 정렬 | 1 | `Target.Sort.` LowestHealth·HighestHealth·Farthest·HighestIntelligence·HighestPower(힘·지능 중 큰 값)·MostCrowded(반경 4m 적 수) |
| 스킬 | 1 | `Skill.` HighestDamage·Defensive(자신 HP 50% 이하면 회복·보호막을 자신에게)·ProtectAlly(다친 아군 회복·보호막 우선) |
| 이동 | 1 | `Move.` Kite·StayNearAlly·Backline·Retreat·Regroup·ClearLine·CounterRange·HoldPosition |
| 파티 | 1 | `Party.ShareTarget` |

- 투구당 최대 2줄. 흰 0줄(기본: 가장 가까운 적), 초록·파랑 1줄, 보라·주황 2줄로 작성했다.
- 판정(공격 스킬): 대상 조건을 작성 순서대로 적용(맞는 적이 없으면 그 줄 무시) → `ShareTarget`이면 아군이 가장 많이 노리는 적 → 정렬, 정렬이 없으면 가장 가까운 적. 공격자는 진행 중 행동의 대상 또는 마지막으로 피해를 준 적.

## 5 마을과 상점

- 로컬 개발 플레이에서 콘솔(`~`)로 `DebugTown list`를 입력하면 활성 마을 목록이 나온다. `DebugTown 3`, `DebugTown 용암 마을`, `DebugTown Lava`, `DebugTown Town_Volcano`, `DebugTown Town.Theme.Volcano`는 모두 용암 마을을 연다. 번호는 활성 행 순서다.
- `Development/DebugTown`은 런·상점 거래·저장 없이 마을 전경을 보여 준다. 직접 열거나 `DebugTown`만 입력하면 황금밀밭 마을이 나온다. 같은 명령으로 마을을 바꾸고 `open MainMenu`로 돌아간다.
- 1구간은 황금밀밭 마을로 고정한다. 2~4구간은 초반, 5~7구간은 중반, 8구간부터는 후반이다. [TOWNS.csv](../DataCatalogs/TOWNS.csv)에서 활성 마을 40종의 등장 구간 태그와 가중치를 런 시작 시 고정한다. 여러 구간은 `|`로 연결한다.
- 방문한 마을은 다른 구간에서도 제외한다. 남은 후보 중 한 곳을 가중치에 비례해 뽑고, 추가 구간에서 후반 후보를 모두 소진하면 후반 후보만 다시 채운다. 퀘스트 복귀는 새 방문으로 세지 않는다.
- [마을별 확률표](TOWN_PROBABILITY_ASSETS.csv)는 기본 10구간을 모두 방문할 때의 이론값이다. 구간별 열은 이전 추첨 결과를 모두 고려한 확률이다. [마을 목록](TOWN_ASSETS.csv)에서 희귀로 분류한 4종의 가중치는 0.5~1, 일반 추첨 마을은 3~12다.
- `Town/Themes/DA_TownTheme_<이름>`이 태그와 소리, 마을(`LEVEL/Towns/Town_<이름>`), 전투장(`LEVEL/Arenas/Arena_<이름>`)을 연결한다. 테마 목록은 `DefaultGame.ini`의 `ProjectATownSettings.Themes`에 둔다.
- 새 게임·이어하기와 마을 간 이동은 도착지 테마의 `LoadingIllustration`(`UI/Loading/Towns/T_Loading_<이름>`)을 표시한다. 마을 스트리밍과 카메라 전환이 끝나면 닫히며, 같은 마을의 상점 이동에는 표시하지 않는다.
- `UTownLevelSubsystem`은 마을 방문 중 전투장을 미리 불러온다. 테마 조명 사용 시 `WorldLighting`, 전투장 표시 시 `CombatFloor`도 숨긴다. 전투장 배경은 충돌·내비게이션에 참여하지 않는다. 두 레벨은 로컬로 스트리밍한다.
- 광장과 전투장에는 같은 마을 문장을 새긴다. 건축 모듈은 `Town/Architecture`, 표면은 ROG 원본 텍스처를 쓰는 `M_Armory`의 자식 `MI_TownAlloy`다. [에디터 제작 도구](../Source/ProjectAEditor/Scripts/README.md)로 구운 배치는 레벨에서 수정한다.
- 마을별 퀘스트 담당자와 상인 7명의 종족·복식은 `TownResidents.py`의 `ROSTERS`에 둔다. 캐릭터와 대기 동작은 원본을 참조하고 `Town/Wardrobe`의 모자·망토·예복은 레벨에서 인물의 뼈에 연결한다.
- 슬롯 7칸: 1 무기, 2 투구, 3 액세서리, 4 갑옷, 5 물약(`POTIONS`), 6 장갑, 7 신발. 장비 상점은 해당 분류 상품을 등급 확률로 진열한다. 상점마다 가판대와 상인 NPC 하나를 둔다. 배치는 마을마다 다르지만 모든 상점·출구·이름표가 전경 카메라에 겹침 없이 보여야 한다(`ProjectA.Town.ThemeLevels` 검사).
- 마을 Run은 전투 사이에 노드 진행 지도를 띄우지 않는다.
- 마을 전경에서 건물을 직접 클릭해 들어가며 건물 위에 상점 이름표를 띄운다. 외곽선은 상점 건물에만 그린다.
- 황금밀밭 무기 상점(`Town.Theme.Basic` + `Encounter.Shop.Item.Basic`)은 `UI/Gameplay/WheatField/WBP_WheatShop`을 쓴다. 왼쪽에서 상품을 선택·구매하고 오른쪽에서 장비 비교와 가방 드래그를 한다. `I`로 판매·물약 사용 등 가방 상세를 연다.
- 일반 상점은 `UI/Gameplay/WBP_RunEncounterWidget`에서 왼쪽에 상품, 오른쪽에 가방과 장비를 배치한다. 전체 가방 창은 `UI/Gameplay/WBP_InventoryWidget`을 쓴다.
- 선택 건물(포커스)은 호버와 별개 상태다. `AGameplayPlayerController::SetFocusedTownBuilding`이 단일 진입점이고 지금은 마우스 호버가 호출한다(패드·키보드도 같은 함수 + `ActivateFocusedTownBuilding`). 들어갈 수 있는 건물(상점·출구·퀘스트 가능 시 NPC)만 포커스된다.
- 포커스 표시: `HighlightActors`에 스텐실 1 → `M_Town_Outline`이 상점 전체 바깥 둘레에만 금색 테두리+옅은 채움(`Focus*` 파라미터, 안쪽 틈은 채움). 잎(마스크드 양면 식생)은 강조에서 뺀다, 건물의 `FocusLight` 점등, 이름표는 금색 배경에 진한 글씨로 커지며 살짝 떠오름. 스텐실은 `r.CustomDepth=3` 필요. `HighlightActors`·조명 위치는 마을 레시피가 굽고 레벨에서 수정한다.
- 성문 길의 출구("출발 · 다음 전투", `TownBuilding` 출발 지점)를 클릭하면 다음 전투로 떠난다. 출구가 없는 마을에서만 하단 출발 버튼을 보인다. 퀘스트 NPC는 광장 가장자리에서 성문 쪽을 보고 서 있으며 퀘스트가 있을 때만 이름표가 뜬다(NPC가 없는 마을은 하단 퀘스트 버튼).
- 회복의 샘물(HP 25/1G)은 `ENCOUNTER_POOL`에 남아 있지만 마을에 배치하지 않는다.
- 상품 최대 5개, 가격·리롤 1G. 판매는 미장착품 절반 가격.
- 물약은 전투 밖에서만 쓴다.

## 6 멀티플레이

- 같은 PC Listen Server 2·4인 개발 협동, Steam 480 개발 연결 시제품.
- PvP 상대는 회차마다 로컬에서 배정해 Run에 저장한다(게시 Snapshot이 없어 항상 더미). MMR·계급은 이 PC의 로컬 프로필에만 저장한다(서버 검증 없음). 온라인 게시·매칭·서버 MMR은 미구현. 계약은 [MULTIPLAYER](MULTIPLAYER.md).

## 7 구조

| 위치 | 내용 |
|---|---|
| `Source/ProjectA` | 런타임 모듈(GAS·CommonUI·UMG) |
| `Source/ProjectAEditor` | 에디터 도구·자동화 테스트, `Scripts/` Python 도구 |
| `DataCatalogs/*.csv` | 밸런스·콘텐츠 데이터(런타임 로드) |
| `Docs/*_ASSETS.csv` | 에셋·제작 현황 참고 목록(게임은 읽지 않음) |
| `Content/User_JeHoon` | 프로젝트 에셋. `LEVEL/Core`에 MainMenu·Town, `LEVEL/Towns`에 마을 테마 레벨, `LEVEL/Arenas`에 마을 전투 레벨, `LEVEL/Development`에 DebugCombat·DebugTown |
| `Config/DefaultGame.ini` | 오토배틀·상태이상 설정 |
