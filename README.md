# ProjectA

Unreal Engine 5.9 파티 오토배틀 로그라이트. 게임 규칙·구조는 [GAME](Docs/GAME.md), 남은 작업은 [TODO](Docs/TODO.md), 작업 규칙은 [AGENTS.md](AGENTS.md).

## 실행

1. `ProjectA.uproject`를 열고 `/Game/User_JeHoon/LEVEL/Core/MainMenu`를 연다.
2. **게임 시작 → 싱글플레이**에서 캐릭터 1~4명을 만들고 Start Game.
3. 황금밀밭 광장의 **촌장**을 클릭하면 초보자 지원 세트를 받는다. 각 마을의 **여관**에서 휴식·명상·치료를 선택한다. [마을 이용 규칙](Docs/GAME.md#5-마을과-상점)
4. 퀘스트 복귀 후 협동은 성문에서 전원이 준비하면 출발한다. Snapshot 전투 정산 후 [다음 마을](Docs/TOWNS.md#다음-마을-선택)을 고른다. 협동은 한 사람당 한 표다.
5. `I` 내 캐릭터·가방·장비(상점은 소지칸만), 가방 장비 우클릭으로 판매·버리기·전달. `Esc`/`O` 설정. PIE에서는 `Esc`가 에디터 종료라 독립 게임 창에서 확인한다.

| 진입점 | 용도 |
|---|---|
| 로컬 PIE·에디터 독립 실행 중 `~` → `DebugTown list` | [마을 전경 미리보기](Docs/GAME.md#5-마을과-상점). `DebugTown Lava` 또는 `DebugTown 용암 마을`로 바로 이동 |
| `/Game/User_JeHoon/LEVEL/Development/MonsterReview`를 열고 플레이 | `N`/`B` 몬스터 선택, `1`/`2` 전투 스킬·이펙트 검수. `M`/`J` 공격 동작만 보기, `[`/`]` 페이지, `3`~`9` 선택, `K` 연속 재생, `0` 전투 복귀. `F` 고정·`G` 자유 카메라 |
| 독립 게임 창 2개 → 멀티플레이 | 개발 협동(두 번째 창이 `127.0.0.1:7777`로 참가). [MULTIPLAYER](Docs/MULTIPLAYER.md) |
| `UnrealEditor-Cmd -run=BalanceSim -nullrhi` | 밸런스 측정 자동 Run. [Scripts README](Source/ProjectAEditor/Scripts/README.md) |
| `-CustomConfig=SteamDev -ProjectASteamDev` | Steam 480 연결 확인(Win64 Development 게임) |

- 외부 에셋 팩은 Git에 없다. [EXTERNAL_ASSETS](Docs/EXTERNAL_ASSETS.md)대로 설치한다.

## 빌드

```powershell
$ueRoot = "$env:USERPROFILE\Epic Games\UE_5.9"
& "$ueRoot\Engine\Build\BatchFiles\Build.bat" ProjectAEditor Win64 Development "-Project=$PWD\ProjectA.uproject" -WaitMutex -FromMsBuild -architecture=x64
```

C++ 파일 추가·삭제 후 프로젝트 파일 재생성:

```powershell
& "$ueRoot\Engine\Build\BatchFiles\Build.bat" -ProjectFiles "-Project=$PWD\ProjectA.uproject" -Game -Engine
```

- 모듈: `Source/ProjectA` 런타임, `Source/ProjectAEditor` 에디터 도구·테스트(런타임에 Editor 의존성 금지).
- 자동화용 Win64 Development 패키지는 `RunUAT.bat BuildCookRun`에 `-ubtargs=-WithTestsFolder`를 추가해 런타임 모듈의 `Tests`를 포함한다.
- [전투 분석 자동화](Source/ProjectAEditor/Scripts/README.md#전투-분석)는 장비 405종과 빌드별 전투 결과를 `Saved/BalanceProbes`에 기록한다.
- 첫 PvE 검사는 패키지 실행 파일에 `-ExecCmds="Automation RunTests ProjectA.Package.PveEntry" -Windowed -ProjectAReviewLeftMonitor`를 지정해 왼쪽 모니터에서 실행한다.
- 저장은 `-UserDir="<전용 폴더>" -ProjectAPackagedTargetId=<ID> -ProjectASaveSlot=ProjectA_Automation_TargetPackage_<ID>`로 격리한다. 두 ID에는 같은 새 32자리 GUID를 사용한다.
- 에셋은 `Content/User_JeHoon`, 외부 리소스는 원본을 직접 참조한다.
- Visual Studio 2022 17.14. C++·리플렉션 변경 후 UE 재시작.

## 문서

| 문서 | 내용 |
|---|---|
| [GAME](Docs/GAME.md) | 현재 게임 규칙·구조 |
| [TODO](Docs/TODO.md) | 남은 작업·미결정 |
| [TOWNS](Docs/TOWNS.md) | 마을별 등장 구간·몬스터·특산품·특수 인카운터 |
| [MONSTERS](Docs/MONSTERS.md) | 몬스터 초상화·공격·능력치·등장 구간 목록 |
| [MONSTER_CONCEPTS](Docs/MONSTER_CONCEPTS.md) | 몬스터 교체 원화·마을별 색과 형태·3D 모델링 기준 |
| [NPCS](Docs/NPCS.md) | 마을 주민 사진·역할과 NPC 후보 목록 |
| [MULTIPLAYER](Docs/MULTIPLAYER.md) | 멀티플레이 계약 |
| [EXTERNAL_ASSETS](Docs/EXTERNAL_ASSETS.md) | 외부 에셋 팩 목록 |
| [Scripts README](Source/ProjectAEditor/Scripts/README.md) | 에셋 도구 명령 |
| `Docs/<분야>/*_ASSETS.csv` | 기획·에셋 참고 목록 16종(게임은 읽지 않음). 아래 폴더 참고 |

| 폴더 | 목록(`_ASSETS.csv` 생략) |
|---|---|
| `Docs/Items` | `ITEM`·`ITEM_MODIFIER`·`HELMET_AI`·`SHOE_MOVEMENT`·`WEAPON_SKILL` |
| `Docs/Skills` | `ACTIVE_SKILL`·`SKILL`·`SKILL_EFFECT`·`SKILL_SOUND`·`SKILL_VARIANT` |
| `Docs/Builds` | `STATUS_BUILD`·`BUILD_ROUTE` |
| `Docs/Towns` | `TOWN`·`TOWN_PROBABILITY` |
| `Docs/Monsters` | `MONSTER`·`MONSTER_DROP` |

## DataCatalogs

`*` 표시는 새 Run 생성 시 읽어 Run에 고정한다(수정은 새 Run부터 반영).

| CSV | 내용 |
|---|---|
| `ITEM_DESIGN_DRAFT`* | 장비 405종과 획득처·AI·옵션 태그 |
| `ITEM_PASSIVES` | 패시브 효과·내부 쿨타임·기동 비용 |
| `ITEM_HIT_RULES` | 무기·화살통이 직접 적중에 더하는 상태·피해 보정과 발동 조건 |
| `STARTING_OUTFITS` | 보유 중인 회색 의상 8벌의 외형·아이콘과 장비 검증 정보 |
| `MONSTER_DROPS`* | PvE별 사냥 목표와 유니크 드롭 만분율. 비어 있으면 공통 무기 3종 |
| `WEAPON_LOADOUTS` · `WEAPON_ACTIVES` | 무기별 액티브 연결과 63종의 판정·충전·자원 |
| `ITEM_RARITY_PROBABILITIES`* | 등급 확률 |
| `SKILL_BALANCE`* | 스킬 62종 위력·MP·선딜 |
| `SKILL_RARITY_PROBABILITIES`* | 장비×스킬 등급 가중치 |
| `SKILL_STATUS_EFFECTS`* | 스킬별 상태이상 |
| `ENCOUNTER_POOL`* | 마을 건물 후보 가중치 |
| `TOWNS`* | 마을 62개 콘셉트(활성 38종)·등장 구간·가중치·건물 슬롯. [마을별 확률표](Docs/Towns/TOWN_PROBABILITY_ASSETS.csv) |
| `ARMORS`* | 방어구 에셋·가격·등급 |
| `INN_SERVICES` | 여관 서비스 요금과 HP·MP 회복 비율 |
| `MONSTER_STATS`* · `MONSTER_SPAWN_PROBABILITIES`* · `MONSTER_ENCOUNTERS`* · `MONSTER_QUEST_WEIGHTS`* | 몬스터 수치·편성·구간별 출현과 마을 배율 |
| `PVE_DIFFICULTIES`* · `PVE_HEALTH_CURVE`* | 난이도 배율·HP 곡선 |
| `SKILL_COOLDOWNS` | 쿨타임(전투 시작마다 읽음) |
