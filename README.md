# ProjectA

Unreal Engine 5.9 기반의 파티·Grid 오토배틀 로그라이트다. UI 중심으로 Run을 진행하며 파티 빌드를 성장시키고, 상대 Snapshot을 쓰는 Async PvP와 최대 4인 Co-op을 목표로 한다.

- README에는 개요·실행·빌드·문서 안내만 둔다. 기능별 상세는 [문서](#3-문서)의 기준 문서, 완료 이력·검증 근거는 커밋 본문에 둔다.
- 남은 작업은 [TODO](Docs/TODO.md)·[ITEM_DESIGN](Docs/ITEM_DESIGN.md), 사용자 확인 항목은 [REVIEW](Docs/REVIEW.md)에서 관리한다.

## 게임 구성

| 영역 | 현재 구현 | 기준 문서 |
|---|---|---|
| Run | [마을 → 하·중·상 선택 → PvE → 마을 → 로컬 Snapshot] × 10. Run 종료 시 MMR만 반영하는 정책(정산 미구현) | [Run 진행](Docs/GAME_STATUS.md#2-run-진행) |
| 전투 | 스킬별 쿨타임 기반 풀 오토배틀(탑뷰 전장 소개 후 1인칭 시점). 스킬 MP(GAS, 최대 MP = 지능 × 10). 서버 충돌 판정 | [전투 규칙](Docs/GAME_STATUS.md#6-오토배틀-전투) |
| 장비·스킬 | 무기 2·방어구 4·액세서리 1칸. 새 Run 아이템은 기획 103종이며 무기는 기획 고정 스킬을 부여 | [장비](Docs/GAME_STATUS.md#3-장비와-무기-스킬) |
| 마을·상점 | 마을(맑은·설원·화산) 건물 5칸: 무기·방어구·잡화상점, 등급·태그 전문점, 회복의 샘물 또는 물약 상점. 구매·판매·리롤 | [상점 분류](Docs/GAME_STATUS.md#4-상점과-인카운터) |
| PvE 난이도 | 하·중·상(초원·석조 던전·얼음 성채). 편성·체력 곡선·골드는 CSV | [난이도 규칙](Docs/PROJECT_PLAN.md#5-1-목표-run과-회복-시험-데이터) |
| 저장 | 전투 밖 일반 저장, 전투 경계 체크포인트(오토배틀은 전투 시작, 라운드 계획은 준비 완료). 저장 실패 시 이전 상태 유지 | [저장 경계](Docs/PROJECT_PLAN.md#5-저장과-멀티플레이-연결-경계) |
| 멀티플레이 | 같은 PC Listen Server 2·4인 개발 협동, Steam 480 연결 시제품. PlayFab·중앙 저장·2PC 확인은 대기 | [멀티플레이 계약](Docs/MULTIPLAYER.md) |
| UI·현지화 | DemonicUI 테마, 1920×1080 기준 DPI, 한국어·English, Async Loading Screen | [UI 구조](Docs/UI_README.md) |
| 백과사전 | 메인메뉴에서 장비·스킬·직업·상태이상·공식·모험·몬스터 조회 | [화면 기준](Docs/UI_README.md#8-4-시작-메뉴-백과사전) |

## 1 실행

1. UE 5.9에서 `ProjectA.uproject`를 열고 `/Game/User_JeHoon/LEVEL/Core/MainMenu`를 연다.
2. **게임 시작 → 싱글플레이**에서 캐릭터를 1~4명 만들고 직접 조작할 1명을 선택한 뒤 Start Game을 누른다.
3. 전투는 입력 없이 자동 진행되며 각 유닛이 쿨타임이 끝난 스킬을 사용한다. DebugCombat은 기존 라운드 계획(대상 클릭 → 스킬 선택 → 준비 완료)을 유지한다.
4. Gameplay에서 `I`는 장비·가방, `Esc`/`O`는 설정을 연다. 기본 PIE에서는 `Esc`가 에디터 종료에 쓰이므로 단축키는 독립 게임 창에서 확인한다.

| 진입점 | 용도 |
|---|---|
| `/Game/User_JeHoon/LEVEL/Core/Town` | 새 Run 레벨. 마을 전경·건물(`TownBuilding`)·시험 그리드 전투. [굽기 스크립트](Source/ProjectAEditor/Scripts/ConfigureTownLevel.py) |
| `/Game/User_JeHoon/LEVEL/Core/Gameplay` | 기존 미궁 저장용 레거시 레벨 |
| 독립 게임 창 2개 → 멀티플레이 | 개발 협동. 첫 창이 방을 만들고 두 번째 창이 `127.0.0.1:7777`로 참가. [실행 명령](Docs/MULTIPLAYER.md#11-개발-실행-참조) |
| `UnrealEditor-Cmd -run=BalanceSim -nullrhi` | 밸런스 측정용 자동 Run. [인자·실행 명령](Source/ProjectAEditor/Scripts/README.md#34-밸런스-측정-commandlet). 사용자 실행 확인 대기 |
| `-CustomConfig=SteamDev -ProjectASteamDev` | Win64 Development 게임 전용 Steam 480 연결 확인 패널. 기본 설정은 Steam 비활성 |

- 외부 에셋 팩은 Git에 포함되지 않는다. 다른 PC에서는 [EXTERNAL_ASSETS](Docs/EXTERNAL_ASSETS.md)에 따라 같은 경로에 설치한다. [에셋 구성](Docs/PROJECT_PLAN.md#6-gameplay-에셋과-배치)

## 2 개발 환경과 빌드

- 엔진: Unreal Engine 5.9.0, C++, GAS, CommonUI, UMG. 타깃은 `BuildSettingsVersion.V8`·`EngineIncludeOrderVersion.Unreal5_9`.
- 모듈: `Source/ProjectA`는 런타임, `Source/ProjectAEditor`는 에셋 도구와 에디터 테스트. 런타임 모듈에는 Editor 의존성을 추가하지 않는다.
- 제작 에셋은 `Content/User_JeHoon`(`/Game/User_JeHoon`), 프로젝트 리소스는 `Content/User_JeHoon/Assets/`에 둔다. `Blueprint`·`LEVEL`·`UI`·현지화는 역할별 폴더를 유지하며 게임 동작에 쓰이지 않는 에셋은 두지 않는다. 외부 리소스는 원본을 직접 참조한다.
- 에셋 도구 명령은 [Scripts README](Source/ProjectAEditor/Scripts/README.md)를 따른다.

프로젝트 루트 PowerShell에서 Development Editor / Win64를 빌드한다. 엔진 설치 위치가 다르면 `$ueRoot`를 바꾼다.

```powershell
$ueRoot = "$env:USERPROFILE\Epic Games\UE_5.9"
& "$ueRoot\Engine\Build\BatchFiles\Build.bat" ProjectAEditor Win64 Development "-Project=$PWD\ProjectA.uproject" -WaitMutex -FromMsBuild -architecture=x64
```

C++ 파일을 추가·삭제하거나 이름을 바꾼 뒤 프로젝트 파일 재생성:

```powershell
& "$ueRoot\Engine\Build\BatchFiles\Build.bat" -ProjectFiles "-Project=$PWD\ProjectA.uproject" -Game -Engine
```

- `Build.bat`은 UE 5.9에 포함된 .NET SDK를 사용한다.
- C++ 솔루션은 Visual Studio 2022 17.14에서 사용할 수 있다. .NET 10 기반 `Automation_ProjectA` 솔루션은 Visual Studio 2026이 필요하다.
- 현지화 정적 검사: `python Source/ProjectAEditor/Scripts/BuildLocalization.py --check`.
- C++·리플렉션 변경 후에는 UE를 재시작한다.

## 3 문서

문서는 Codex와 Claude가 함께 `Docs/`에서 관리한다.

| 문서 | 내용 |
|---|---|
| [GAME_STATUS](Docs/GAME_STATUS.md) | 현재 구현된 게임 규칙과 진행 상황 요약 |
| [PROJECT_PLAN](Docs/PROJECT_PLAN.md) | 모듈·전투·UI·에셋·설정·도구의 현재 구조 |
| [UI_README](Docs/UI_README.md) | UI 구조·JSON 명세·생성 옵션 |
| [MULTIPLAYER](Docs/MULTIPLAYER.md) | 식별·소유권·저장·네트워크 계약 |
| [TODO](Docs/TODO.md) | 남은 작업·미결정 제안 |
| [ITEM_DESIGN](Docs/ITEM_DESIGN.md) | 아이템 남은 작업·제안·새 아이템 목록 초안 |
| [EXTERNAL_ASSETS](Docs/EXTERNAL_ASSETS.md) | 외부 에셋 팩 복원 목록 |
| [REVIEW](Docs/REVIEW.md) | 사용자가 직접 확인할 검수 목록 |
| [Scripts README](Source/ProjectAEditor/Scripts/README.md) | 에셋 도구 명령·옵션 |

- 스크린샷과 갤러리는 `Docs/ScreanShoot/`에 로컬 보관하며 Git에서 제외한다(새 clone에 없음).

### 3-1 DataCatalogs

- `DataCatalogs/`의 CSV는 20개다. `*` 표시 13개는 새 Run 생성 시 읽어 Run에 고정한다.
- CSV 수정은 이후 새 Run에만 반영되며 기존 저장은 바뀌지 않는다. 예외: `SKILL_COOLDOWNS`는 전투 시작마다 읽는다.
- 로더·패키징 등록 상세는 [런타임 CSV](Docs/PROJECT_PLAN.md#3-2-상점-인카운터)를 따른다.

| CSV | 내용 |
|---|---|
| [ITEM_DESIGN_DRAFT](DataCatalogs/ITEM_DESIGN_DRAFT.csv)* | 아이템 103종(무기 31·방어구 56·액세서리 16)의 분류·등급·수치·고정 스킬·외형·가격. 백과사전도 사용 |
| [ITEM_RARITY_PROBABILITIES](DataCatalogs/ITEM_RARITY_PROBABILITIES.csv)* | 5등급 기본 등장 확률 50·30·15·4·1% |
| [SKILL_BALANCE](DataCatalogs/SKILL_BALANCE.csv)* | 스킬 62종의 등급·가중치·위력·MP/SAP·선딜 |
| [SKILL_RARITY_PROBABILITIES](DataCatalogs/SKILL_RARITY_PROBABILITIES.csv)* | 장비 5등급×스킬 5등급 가중치 |
| [SKILL_STATUS_EFFECTS](DataCatalogs/SKILL_STATUS_EFFECTS.csv)* | 공격 스킬별 잠정 상태이상 태그·수치 |
| [ENCOUNTER_POOL](DataCatalogs/ENCOUNTER_POOL.csv)* | 인카운터 활성 13개·비활성 17개의 그룹/변형 가중치·상품 필터 |
| [TOWNS](DataCatalogs/TOWNS.csv)* | 마을 3종(맑은·설원·화산)의 가중치·건물 슬롯 5개 태그 |
| [POTIONS](DataCatalogs/POTIONS.csv)* | 회복약·마나 물약 4등급 회복량·가격 |
| [MONSTER_STATS](DataCatalogs/MONSTER_STATS.csv)* | 몬스터 13종의 태그·HP/최대 MP/SAP/속도·원본 스킬. 백과사전도 사용 |
| [MONSTER_SPAWN_PROBABILITIES](DataCatalogs/MONSTER_SPAWN_PROBABILITIES.csv)* | 활성 12종의 출현 가중치(합 100) |
| [MONSTER_ENCOUNTERS](DataCatalogs/MONSTER_ENCOUNTERS.csv)* | 10묶음의 지역·선봉·적 수·배율·골드·성장·휴식 |
| [PVE_DIFFICULTIES](DataCatalogs/PVE_DIFFICULTIES.csv)* | 하·중·상 속도·골드 배율 |
| [PVE_HEALTH_CURVE](DataCatalogs/PVE_HEALTH_CURVE.csv)* | 10묶음×3난이도의 기준 HP |
| [SKILL_COOLDOWNS](DataCatalogs/SKILL_COOLDOWNS.csv) | 스킬 62종의 쿨타임(현재 전부 3초 시험값). Run에 저장하지 않음 |
| [ARMOR_ASSETS](DataCatalogs/ARMOR_ASSETS.csv) | 퇴역한 ROG 시범 방어구·망토 6종(DebugCombat 장비 목록 전용) |
| [WEAPON_ASSETS](DataCatalogs/WEAPON_ASSETS.csv) | 퇴역한 무기 목록 14행. 런타임 미사용, 테스트 형식으로만 유지 |
| [MONSTER_ASSETS](DataCatalogs/MONSTER_ASSETS.csv) | 몬스터 13종의 원본 팩·Blueprint·메시 경로(참고 자료) |
| [SKILL_EFFECT_ASSETS](DataCatalogs/SKILL_EFFECT_ASSETS.csv) · [SKILL_CREATION_STATUS](DataCatalogs/SKILL_CREATION_STATUS.csv) · [SKILL_SOUND_ASSETS](DataCatalogs/SKILL_SOUND_ASSETS.csv) | VFX·스킬 생성 현황·SFX 원본 목록과 연결 기록(참고 자료) |

## 4 작업 규칙

- 커밋 규칙·작동 테스트 책임·GAS/GameplayTag 확장 원칙 등 공통 작업 규칙은 [AGENTS.md](AGENTS.md)를 따른다.
