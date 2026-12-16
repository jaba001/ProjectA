# ProjectA 현재 상태

쿨타임 기반 풀 오토배틀 로그라이트. 파티를 꾸려 마을과 전투를 오가며 장비로 빌드를 만든다. 수치는 모두 시험값이다. 남은 작업은 [TODO](TODO.md).

## 1 Run

```text
파티 생성(1~4명) → [마을(퀘스트 NPC) → (퀘스트 시) 세 몬스터 중 선택 → PvE → 마을 → Snapshot 전투] × 10구간(PvP 10승까지, 진 PvP마다 +1구간) → 결과
```

- 레벨: `Core/MainMenu` → `Core/Town`. 마을 Run 전투는 방문 마을의 전투 레벨에서, 그 밖은 시험 그리드에서 한다.
- 디버그 전투: `Development/DebugCombat`(`BP_CombatDebugGameMode`). Run과 무관하게 전사 1 vs 기본 적 1로 시작하며, 디버그 패널에서 유닛 추가·장비/스킬 변경·자동 전투 전환을 한다. 기본은 라운드 계획 흐름이다.
- PvE는 마을 퀘스트 NPC에게 받는다. 받지 않고 성문으로 떠나면 그 PvE를 건너뛰고(전투·보상·성장 없음) 바로 Snapshot 전투로 간다.
- 퀘스트 PvE와 그 뒤 Snapshot 전투는 같은 마을(같은 건물 구성)을 쓴다. PvE를 마치면 떠났던 마을로 돌아온다. 마을과 상점 진열(상품·판매 표시·리롤 가격)은 Snapshot 전투 뒤(승패 무관)에 바뀌며, 퀘스트 전후에는 그대로 유지한다.
- 퀘스트 게시판 카드는 난이도와 몬스터 초상화·이름만 보인다(능력치 비공개). 몬스터를 고르기 전 "마을로 돌아가기"로 같은 마을·같은 상점 진열로 돌아간다. 초상화는 `UI/MonsterPortraits/T_MonsterPortrait_<몬스터 ID>`(`BakeMonsterPortraits.py`)이며 없으면 경고 후 이름만 보인다.
- PvE 승리: 최대 HP +5·속도 +1, 생존자 HP 20~40 회복, 아이템 3택1, 공통 골드.
- Snapshot 상대(로컬 더미): 파티 인원만큼, 전사·궁수·마법사·도적 순. 직업 능력치 + 구간당 힘·지능 +1, HP·추가 속도는 `MONSTER_ENCOUNTERS` Snapshot 열(HP 100+5/구간). 직업 시작 무기와 같은 형태 무기 + 투구·갑옷·장갑·신발을 구간 단계 등급(흰→파→보→주, 첫 단계 투구는 초록 포함)으로 Run 생성 때 시드로 골라 파티와 같은 규칙으로 착용한다(능력치·스킬·외형).
- Snapshot 전투·패배는 보상 없음.
- 목숨 1개(+ Run에 저장하는 추가 목숨 `BonusLives`, 이를 주는 아이템·효과는 아직 없음): 전멸(퀘스트 PvE·Snapshot 모두)하면 목숨 1개를 잃고 전원 최대 HP·MP로 부활한다. 진 PvE는 보상·성장 없이, 진 PvP는 승수 없이 넘기고 다음 단계로 간다(진 PvP 뒤에는 다음 마을·다음 구간). Run은 PvP 10승에 끝난다. 목숨으로 넘긴 PvP 패배마다 경로 끝에 구간이 하나 늘고, 10구간 뒤의 추가 구간은 10구간의 몬스터·상대·보상·성장·휴식을 반복한다. 목숨이 없을 때 전멸하면 Run 종료. 목숨·PvP 승수는 골드 패널에 표시. Run 종료 시 MMR만 반영(정산 미구현).
- 시작 골드 10G(직접 조작 캐릭터만). 오토배틀에서는 전원 AI로 행동한다.
- 편성·HP·골드는 Run 생성 시 CSV에서 읽어 저장한다.

| 데이터 | CSV |
|---|---|
| 난이도 배율 | `PVE_DIFFICULTIES` |
| 지역·편성 | `MONSTER_ENCOUNTERS` (최소 적 2마리) |
| HP 곡선 | `PVE_HEALTH_CURVE` |

## 2 직업과 능력치

| 직업 | HP | 힘 | 민첩 | 지능 | 시작 장비 |
|---|---:|---:|---:|---:|---|
| 전사 | 100 | 10 | 5 | 1 | 한손검·방패 |
| 마법사 | 100 | 1 | 5 | 10 | 스태프 |
| 궁수 | 100 | 5 | 7 | 4 | 일반 활·화살통 |
| 도적 | 100 | 5 | 10 | 1 | 단검 2 |

- 힘: 근접 스킬 피해 +1/점. 지능: 마법 스킬 피해 +1/점, 최대 MP = 지능 × 10.
- 민첩: 근접 이동 속도. 오토배틀에는 속도에 따른 첫 행동 지연이 없다(속도 시차는 디버그 라운드 계획 흐름에만 남음).
- MP는 전투 중 자연 회복 없이 다음 전투로 이월한다. 스킬 MP 비용은 현재 전부 0.

## 3 전투(오토배틀)

- 충전: 전투 시작부터 유닛의 모든 스킬이 동시에 차오르고(5초 스킬은 5초에 완충), 어떤 스킬이든 쓰면 그 유닛의 충전이 전부 0이 된다. 충전 시간은 `SKILL_COOLDOWNS`(전부 3초 시험값, 행 없는 스킬 3초). 입력 없음.
- AI 스킬 선택(행동이 끝날 때마다):
  1. 위험한 아군(HP 50% 이하, `ProtectAlly`는 조금이라도 다친 아군)이 있으면 회복·보호막 스킬을 기다려 가장 다친 아군에게 쓴다.
  2. 아니면 충전이 가장 긴 공격 스킬을 기다려 쓴다(`HighestDamage`는 위력 최고, 같으면 장착 순서). MP·탄약·대상이 없는 스킬은 후보에서 빠진다.
  3. 공격 스킬이 하나도 쓸 수 없으면 대체 스킬(`Skill.AI.Fallback`): 비무장 공격과 기본 무기 타격(`BasicWeaponAttacks`).
- 무기 타격은 `AM_WeaponStrike`(Greystone 중간 공격)로 무기를 휘두른다. 주먹 몽타주는 비무장 공격만. `ConfigureWeaponStrikeMontage.py`로 연결.
- 혼란: 충전된 스킬 중 무작위를 무작위 유효 대상에게.
- 적중은 서버 충돌 판정(근접 sweep·범위 overlap·투사체). 명중 확률 없음.
- 마법 시전 몽타주(Paragon, 선딜 0.3초에 발동): 투사체·직선·연쇄 Gideon `AM_MagicProjectileCast`(1.2초), 범위 Muriel `AM_MagicAreaCast`(2.3초), 회복·보호막 Muriel `AM_MagicSupportCast`(1.3초).
- 시점: 탑뷰 2.5초 → 자기 캐릭터 3인칭(뒤 위쪽, 자동 전투는 아군이 모두 AI라 첫 생존 아군). 따라가던 캐릭터가 쓰러지면 다른 아군으로 넘어가지 않고 생존 유닛 전체를 담는 쿼터뷰, 종료 시 탑뷰. `V`로 탑뷰 전환.
- 체크포인트는 전투 시작 시점. 강제 종료 시 전투를 처음부터 다시 한다.
- 설정: `DefaultGame.ini` `[/Script/ProjectA.ProjectAAutoBattleSettings]`.

**상태이상**(상태 펄스 3초마다 처리, 전투 종료 시 제거)

| 상태 | 효과 |
|---|---|
| 화상 | B 피해 후 `max(0, floor(B/2)-1)`로 감소 |
| 중독 | P 피해 후 1 감소 |
| 출혈 | 현재 피해 없음 |
| 냉각 | 속도 −수치 |
| 빙결 | 다음 펄스부터 펄스 1회 동안 행동 차단 |
| 스턴 | 적중 즉시 1초 행동 차단 |
| 혼란 | 다음 펄스부터 펄스 1회 동안 무작위 행동 |
| 감전 | 다음 피격 시 인접 아군에게 번개 피해 |

- 빙결·혼란: 발동 전에 겹쳐 맞아도 펄스 1회뿐이다. 발동 중에 다시 맞으면 풀리지 않고 펄스 1회 연장된다. 같은 펄스 안에서는 1회만 연장되고, 연장 중에 또 맞으면 다시 1회 연장된다.

## 4 장비

- 슬롯: 무기 2(양손 무기 2칸)·투구·갑옷·장갑·신발·액세서리 1.
- 무기 외형은 아이템 ID로 기획표에서 읽는다. 검·단검·활 각 4종, 방패 5종, 스태프·화살통 각 7종은 [전용 메시](../Source/ProjectAEditor/Scripts/README.md#41-장착-무기-외형)를 사용한다.
- 아이템: `ITEM_DESIGN_DRAFT` 112종. 등급 흰·초록·파랑·보라·주황(상점·보상 확률 50/30/15/4/1%).
- 스킬은 장착 무기의 고정 스킬. 장비 스킬이 하나도 없을 때만 비무장 기본 공격을 쓴다. 고유 효과 문구는 표시만 하고 미적용.
- 쌍수 단검: 이중타격. 일반 활: `사격`(화살통 탄약 소모, 0발이면 사용 불가). 화살통은 전투마다 보충.
- 적용 수치: 물리·마법 피해, 물리 피해 감소(최대 90%), 최대 HP·HP%·힘·민첩·지능·최대 MP.

**투구 AI 줄**(CSV `AI 줄`에 태그를 `;`로 고정 작성, 투구 전용. 이동 줄만 전투 미반영)

| 그룹 | 한도 | 태그(`AI.` 생략) |
|---|---:|---|
| 대상 조건 | 2 | `Target.Filter.` RangedWeapon(투사체 스킬 보유)·Healer·LastAttacker·NoStatus·Disabled(빙결·스턴)·AllyAttacker(HP 비율 최저 아군 공격자)·GuardedAllyAttacker(가장 가까운 아군 공격자) |
| 대상 정렬 | 1 | `Target.Sort.` LowestHealth·HighestHealth·Farthest·HighestIntelligence·HighestPower(힘·지능 중 큰 값)·MostCrowded(반경 4m 적 수) |
| 스킬 | 1 | `Skill.` HighestDamage·Defensive(자신 HP 50% 이하면 회복·보호막을 자신에게)·ProtectAlly(다친 아군 회복·보호막 우선) |
| 이동 | 1 | `Move.` Kite·StayNearAlly·Backline |
| 파티 | 1 | `Party.ShareTarget` |

- 투구당 최대 2줄. 흰 0줄(기본: 가장 가까운 적), 초록·파랑 1줄, 보라·주황 2줄로 작성했다.
- 판정(공격 스킬): 대상 조건을 작성 순서대로 적용(맞는 적이 없으면 그 줄 무시) → `ShareTarget`이면 아군이 가장 많이 노리는 적 → 정렬, 정렬이 없으면 가장 가까운 적. 공격자는 진행 중 행동의 대상 또는 마지막으로 피해를 준 적.

## 5 마을과 상점

- 활성 마을 29종을 `TOWNS` 가중치로 뽑는다. `TOWNS.csv`는 56개 컨셉을 담고 나머지 27종은 에셋 부족으로 보류(비활성)다. 콘셉트를 그대로 못 만드는 마을은 보유 에셋 기준으로 다시 기획한다(예: 해적 항구→피오르 항구). 마을별 상태·부족 에셋은 [TOWN_ASSETS](TOWN_ASSETS.csv). 기존 ID·태그(`Town_Basic`·`Snow`·`Volcano`)는 저장 호환을 위해 유지한다.
- 마을마다 고유 레벨 `LEVEL/Towns/Town_<이름>`(지형·건물·NPC·조명·카메라 포함)을 둔다. `DA_TownTheme_<이름>`(`Town/Themes`)이 태그→레벨·소리를 잇고 `DefaultGame.ini`의 `ProjectATownSettings.Themes`에 등록한다. `UTownLevelSubsystem`이 방문 마을 레벨을 로컬 스트리밍하고 고유 조명 마을이면 `WorldLighting` 태그 조명을 숨긴다. 전투(준비·전투·결과)에서는 테마 `CombatLevel`(`LEVEL/Arenas/Arena_<이름>`, `BakeTownCombatArenas.py`로 구움: 마을 조명·지형에 마을 자체 조각(광장 바닥·소품·바위·건물·웅덩이·효과·등불)으로 그리드 둘레를 새로 꾸밈, 충돌 없음)을 마을 방문 중 미리 불러 두었다 보이고 `WorldLighting`·`CombatFloor` 태그 액터를 숨긴다. 로컬 연출이라 복제하지 않는다. 마을 추가는 레벨·테마 에셋·CSV 행만 더하고 C++는 건드리지 않는다.
- 레벨은 `BuildTownThemes.py`·`BuildTownThemes2.py`(`TownThemeLib.py`) 레시피로 굽고 에디터에서 고친다. 다시 굽기는 아웃라이너 `Generated` 폴더만 교체한다.
- 슬롯 7칸: 1 무기, 2 투구, 3 액세서리, 4 갑옷, 5 물약(`POTIONS`), 6 장갑, 7 신발. 장비 상점은 해당 분류 상품을 등급 확률로 진열한다. 상점마다 가판대와 상인 NPC 하나를 둔다. 배치는 마을마다 다르지만 모든 상점·출구·이름표가 전경 카메라에 겹침 없이 보여야 한다(`ProjectA.Town.ThemeLevels` 검사).
- 마을 Run은 전투 사이에 노드 진행 지도를 띄우지 않는다.
- 마을 전경에서 건물을 직접 클릭해 들어가며 건물 위에 상점 이름표를 띄운다. 외곽선은 상점 건물에만 그린다.
- 선택 건물(포커스)은 호버와 별개 상태다. `AGameplayPlayerController::SetFocusedTownBuilding`이 단일 진입점이고 지금은 마우스 호버가 호출한다(패드·키보드도 같은 함수 + `ActivateFocusedTownBuilding`). 들어갈 수 있는 건물(상점·출구·퀘스트 가능 시 NPC)만 포커스된다.
- 포커스 표시: `HighlightActors`에 스텐실 1 → `M_Town_Outline`이 상점 전체 바깥 둘레에만 금색 테두리+옅은 채움(`Focus*` 파라미터, 안쪽 틈은 채움). 잎(마스크드 양면 식생)은 강조에서 뺀다, 건물의 `FocusLight` 점등, 이름표는 배너·큰 금색 글씨로 살짝 떠오름. 스텐실은 `r.CustomDepth=3` 필요. `HighlightActors`·조명 위치는 마을 레시피가 굽고 레벨에서 수정한다.
- 성문 길의 출구("출발 · 다음 전투", `TownBuilding` 출발 지점)를 클릭하면 다음 전투로 떠난다. 출구가 없는 마을에서만 하단 출발 버튼을 보인다. 퀘스트 NPC는 광장 가장자리에서 성문 쪽을 보고 서 있으며 퀘스트가 있을 때만 이름표가 뜬다(NPC가 없는 마을은 하단 퀘스트 버튼).
- 회복의 샘물(HP 25/1G)은 `ENCOUNTER_POOL`에 남아 있지만 마을에 배치하지 않는다.
- 상품 최대 5개, 가격·리롤 1G. 판매는 미장착품 절반 가격.
- 물약은 전투 밖에서만 쓴다.

## 6 멀티플레이

- 같은 PC Listen Server 2·4인 개발 협동, Steam 480 개발 연결 시제품.
- PvP는 로컬 Snapshot 상대. 온라인 저장·매칭·MMR은 미구현. 계약은 [MULTIPLAYER](MULTIPLAYER.md).

## 7 구조

| 위치 | 내용 |
|---|---|
| `Source/ProjectA` | 런타임 모듈(GAS·CommonUI·UMG) |
| `Source/ProjectAEditor` | 에디터 도구·자동화 테스트, `Scripts/` Python 도구 |
| `DataCatalogs/*.csv` | 밸런스·콘텐츠 데이터(런타임 로드) |
| `Docs/*_ASSETS.csv` | 에셋·제작 현황 참고 목록(게임은 읽지 않음) |
| `Content/User_JeHoon` | 프로젝트 에셋. `LEVEL/Core`에 MainMenu·Town, `LEVEL/Towns`에 마을 테마 레벨, `LEVEL/Arenas`에 마을 전투 레벨, `LEVEL/Development`에 DebugCombat |
| `Config/DefaultGame.ini` | 오토배틀·상태이상 설정 |
