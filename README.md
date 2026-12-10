# ProjectA

Unreal Engine 5.8 기반의 파티·Grid 오토배틀 로그라이트다. UI 중심으로 Run을 진행하고 파티 빌드를 성장시키며, 상대 Snapshot을 쓰는 Async PvP와 최대 4인 Co-op을 목표로 한다.

README에는 개요·실행·빌드·문서 안내만 둔다. 기능별 상세 규칙은 [GAME_STATUS](Docs/GAME_STATUS.md)·[PROJECT_PLAN](Docs/PROJECT_PLAN.md)·[UI_README](Docs/UI_README.md)·[MULTIPLAYER](Docs/MULTIPLAYER.md)에 있다. 완료 이력과 검증 근거는 커밋 본문으로 관리하며, 이전 HISTORY·기획 문서는 커밋 `28adbfd6`까지의 Git 이력에서 볼 수 있다.

프로젝트 리소스는 `Content/User_JeHoon/Assets/`에 모으고 `Blueprint`·`LEVEL`·`UI`·현지화는 역할별 폴더를 유지하며 메뉴 검증 위젯은 `UI/Validation/T12`에 둔다.

## 게임 구성

| 영역 | 현재 구현 | 기준 문서 |
|---|---|---|
| Run | (인카운터 3회 → PvE → 인카운터 3회 → 로컬 Snapshot) × 10. Run 종료 시 MMR만 반영하는 정책(정산 미구현) | [Run 진행](Docs/GAME_STATUS.md#2-run-진행) |
| 전투 | 스킬별 쿨타임 기반 풀 오토배틀(탑뷰 전장 소개 후 1인칭 시점). 스킬 MP(GAS). 서버 충돌 판정 | [전투 규칙](Docs/GAME_STATUS.md#6-오토배틀-전투) |
| 장비·스킬 | 무기 2·방어구 4·액세서리 1칸. 무기는 고정 등급과 태그 조건으로 추첨한 스킬 1개 | [장비](Docs/GAME_STATUS.md#3-장비와-무기-스킬) |
| 상점·인카운터 | 기본·등급별·태그별 상점, 회복의 샘물·물약 상점. 구매·판매·리롤 | [상점 분류](Docs/GAME_STATUS.md#4-상점과-인카운터) |
| PvE 난이도 | 하·중·상(초원·석조 던전·얼음 성채). 편성·체력 곡선·골드는 CSV | [난이도 규칙](Docs/PROJECT_PLAN.md#5-1-목표-run과-회복-시험-데이터) |
| 저장 | 전투 밖 일반 저장, 전투 중 Ready 경계 체크포인트. 저장 실패 시 준비 완료를 막음 | [저장 경계](Docs/PROJECT_PLAN.md#5-저장과-멀티플레이-연결-경계) |
| 멀티플레이 | 같은 PC Listen Server 2·4인 개발 협동, Steam 480 연결 시제품. PlayFab·중앙 저장·2PC 확인은 대기 | [멀티플레이 계약](Docs/MULTIPLAYER.md) |
| UI·현지화 | DemonicUI 테마, 1920×1080 기준 DPI, 한국어·English, Async Loading Screen | [UI 구조](Docs/UI_README.md) |
| 백과사전 | 메인메뉴에서 장비·스킬·직업·상태이상·공식·모험·몬스터 조회 | [화면 기준](Docs/UI_README.md#8-4-시작-메뉴-백과사전) |

남은 작업은 [TODO](Docs/TODO.md)·[ITEM_DESIGN](Docs/ITEM_DESIGN.md), 사용자 확인 항목은 [REVIEW](Docs/REVIEW.md)에서 관리한다.

## 실행

1. UE 5.8에서 `ProjectA.uproject`를 열고 `/Game/User_JeHoon/LEVEL/Core/MainMenu`를 연다.
2. **게임 시작 → 싱글플레이**에서 캐릭터를 1~4명 만들고, 직접 조작할 1명을 선택한 뒤 Start Game을 누른다.
3. 전투는 입력 없이 자동 진행되며 각 유닛이 쿨타임이 끝난 스킬을 사용한다. DebugCombat은 기존 라운드 계획(대상 클릭 → 스킬 선택 → 준비 완료)을 유지한다.
4. Gameplay에서 `I`는 장비·가방, `Esc`/`O`는 설정을 연다. 기본 PIE에서는 `Esc`가 에디터 종료에 쓰이므로 단축키는 독립 게임 창에서 확인한다.

| 진입점 | 용도 |
|---|---|
| `/Game/User_JeHoon/LEVEL/Core/Town` | 새 Run 레벨. 마을 전경·건물(`TownBuilding`)·시험 그리드 전투. `Core/Gameplay`는 기존 미궁 저장용 레거시다. [굽기 스크립트](Source/ProjectAEditor/Scripts/ConfigureTownLevel.py) |
| `/Game/User_JeHoon/LEVEL/Development/DebugCombat` | 전투 디버그. 스킬·장비·캐릭터/체력·스킬 타이밍 탭을 제공한다. [상세](Docs/PROJECT_PLAN.md#4-2-전투-디버그-레벨) |
| `/Game/User_JeHoon/LEVEL/Environment/` | 환경 12맵과 지하 던전 2맵의 비교 레벨. [맵 목록](Docs/PROJECT_PLAN.md#4-4-환경-비교-레벨) |
| 독립 게임 창 2개 → 멀티플레이 | 개발 협동. 첫 창이 방을 만들고 두 번째 창이 `127.0.0.1:7777`로 참가한다. [실행 명령](Docs/MULTIPLAYER.md#11-개발-실행-참조) |
| `UnrealEditor-Cmd -run=BalanceSim -nullrhi` | 밸런스 측정용 자동 Run. [인자·실행 명령](Source/ProjectAEditor/Scripts/README.md#34-밸런스-측정-commandlet). 사용자 실행 확인 대기. |
| `-CustomConfig=SteamDev -ProjectASteamDev` | Win64 Development 게임 전용의 Steam 480 연결 확인 패널. 기본 설정은 Steam 비활성이다. |

외부 에셋 팩은 Git에 포함되지 않으므로 다른 PC에서는 같은 경로에 따로 설치해야 한다. [에셋 구성](Docs/PROJECT_PLAN.md#6-gameplay-에셋과-배치)

## 개발 환경과 빌드

- 엔진: Unreal Engine 5.8.3, C++, GAS, CommonUI, UMG. 타깃은 `BuildSettingsVersion.V7`·`EngineIncludeOrderVersion.Unreal5_8`을 사용한다.
- 모듈: `Source/ProjectA`는 런타임, `Source/ProjectAEditor`는 에셋 도구와 에디터 테스트다. 런타임 모듈에는 Editor 의존성을 추가하지 않는다.
- 제작 에셋은 `Content/User_JeHoon`(`/Game/User_JeHoon`)에 두고, 외부 리소스는 원본을 직접 참조한다. 에셋 도구는 [Scripts README](Source/ProjectAEditor/Scripts/README.md)를 따른다.

Development Editor / Win64 빌드:

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" ProjectAEditor Win64 Development -Project="C:\Users\jaba0\Desktop\MyProjects\ProjectA\ProjectA.uproject" -WaitMutex -FromMsBuild -architecture=x64
```

C++ 파일을 추가·삭제하거나 이름을 바꾼 뒤에는 프로젝트 파일을 재생성한다:

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" -ProjectFiles -Project="C:\Users\jaba0\Desktop\MyProjects\ProjectA\ProjectA.uproject" -Game -Engine
```

`Build.bat`이 UE 5.8에 번들된 .NET을 선택하므로 UnrealBuildTool을 직접 호출하지 않는다. 현지화 정적 검사는 `python Source/ProjectAEditor/Scripts/BuildLocalization.py --check`로 실행한다. C++·리플렉션을 변경한 뒤에는 UE를 재시작한다.

## 문서

문서는 Codex와 Claude가 함께 `Docs/`에서 관리한다.

| 문서 | 내용 |
|---|---|
| [GAME_STATUS](Docs/GAME_STATUS.md) | 현재 구현된 게임 규칙과 진행 상황 요약 |
| [PROJECT_PLAN](Docs/PROJECT_PLAN.md) | 모듈·전투·UI·에셋·설정의 현재 구조 |
| [UI_README](Docs/UI_README.md) | UI 구조·JSON 명세·생성 옵션 |
| [MULTIPLAYER](Docs/MULTIPLAYER.md) | 식별·소유권·저장·네트워크 계약 |
| [TODO](Docs/TODO.md) | 남은 작업·미결정 제안 |
| [ITEM_DESIGN](Docs/ITEM_DESIGN.md) | 무기·방어구·액세서리·가격의 남은 작업과 제안 |
| [EXTERNAL_ASSETS](Docs/EXTERNAL_ASSETS.md) | 외부 에셋 팩 복원 목록 |
| [REVIEW](Docs/REVIEW.md) | 사용자가 직접 확인할 검수 목록 |

스크린샷과 갤러리는 `Docs/ScreanShoot/`에 로컬 보관하며 Git에서 제외한다. 새 clone에는 포함되지 않는다.

`DataCatalogs/`에는 CSV 17개가 있다. 새 기본 Run은 아래에서 *표시한 11개를 생성 시 읽어 결과를 저장한다. 그래서 CSV를 수정하면 그 뒤에 만드는 새 Run에만 반영되며 기존 저장은 바뀌지 않는다.

| CSV | 내용 |
|---|---|
| [WEAPON_ASSETS](DataCatalogs/WEAPON_ASSETS.csv)* | 장착 지원 무기·방패·화살통 14개의 종류·경로·가격·이름·고정 등급 |
| [ITEM_RARITY_PROBABILITIES](DataCatalogs/ITEM_RARITY_PROBABILITIES.csv)* | 5등급 기본 등장 확률 50·30·15·4·1% |
| [SKILL_BALANCE](DataCatalogs/SKILL_BALANCE.csv)* | 무기 후보 스킬 62종의 등급·가중치·위력·MP/SAP·선딜 |
| [SKILL_RARITY_PROBABILITIES](DataCatalogs/SKILL_RARITY_PROBABILITIES.csv)* | 장비 5등급×스킬 5등급 가중치 |
| [SKILL_STATUS_EFFECTS](DataCatalogs/SKILL_STATUS_EFFECTS.csv)* | 공격 스킬별 잠정 상태이상 태그·수치 |
| [ENCOUNTER_POOL](DataCatalogs/ENCOUNTER_POOL.csv)* | 인카운터 활성 13개·비활성 15개의 그룹/변형 가중치·상품 필터 |
| [POTIONS](DataCatalogs/POTIONS.csv)* | 물약 상점의 회복약·마나 물약 4등급 회복량·가격 |
| [MONSTER_STATS](DataCatalogs/MONSTER_STATS.csv)* | 몬스터 13종의 태그·HP/최대 MP/SAP/속도·원본 스킬 |
| [MONSTER_SPAWN_PROBABILITIES](DataCatalogs/MONSTER_SPAWN_PROBABILITIES.csv)* | 활성 12종의 출현 가중치(합 100) |
| [MONSTER_ENCOUNTERS](DataCatalogs/MONSTER_ENCOUNTERS.csv)* | 10묶음의 지역·선봉·적 수·배율·골드·성장·휴식 |
| [PVE_DIFFICULTIES](DataCatalogs/PVE_DIFFICULTIES.csv)* | 하·중·상 속도·골드 배율 |
| [PVE_HEALTH_CURVE](DataCatalogs/PVE_HEALTH_CURVE.csv)* | 10묶음×3난이도의 기준 HP |
| [ARMOR_ASSETS](DataCatalogs/ARMOR_ASSETS.csv) | ROG 시범 방어구·망토 6종(디버그 전투 장비 목록 전용) |
| [ITEM_DESIGN_DRAFT](DataCatalogs/ITEM_DESIGN_DRAFT.csv) | 새 아이템 기획 목록(런타임 미사용, [ITEM_DESIGN 3절](Docs/ITEM_DESIGN.md#3-새-아이템-목록-초안)) |
| [MONSTER_ASSETS](DataCatalogs/MONSTER_ASSETS.csv) | 몬스터 13종의 원본 팩·Blueprint·메시 경로(참고 자료) |
| [SKILL_EFFECT_ASSETS](DataCatalogs/SKILL_EFFECT_ASSETS.csv) · [SKILL_CREATION_STATUS](DataCatalogs/SKILL_CREATION_STATUS.csv) · [SKILL_SOUND_ASSETS](DataCatalogs/SKILL_SOUND_ASSETS.csv) | VFX·스킬 생성 현황·SFX 원본 목록과 연결 기록 |

무기 이름이 겹치면 행 순서대로 `이름 1`, `이름 2`처럼 번호를 붙인다. 이 번호는 등급이나 강화 단계와 무관하다. [표시명 규칙](Docs/PROJECT_PLAN.md#4-1-스킬-이펙트-에셋-목록)

## 작업 규칙

[AGENTS.md](AGENTS.md)를 공통 기준으로 한다. Codex와 Claude가 함께 작업하며 커밋 제목은 각각 `[codex] `와 `[claude] `로 시작한다. 작동 테스트는 사용자가 수행하고, 에이전트는 컴파일과 정적 검사까지 한다. 아이템·적·스킬·효과 확장은 GAS·GameplayTag 분류와 데이터 기반 가중치를 원칙으로 한다.
