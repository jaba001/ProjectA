# ProjectA

Unreal Engine 5.9 파티 오토배틀 로그라이트. 게임 규칙·구조는 [GAME](Docs/GAME.md), 남은 작업은 [TODO](Docs/TODO.md), 작업 규칙은 [AGENTS.md](AGENTS.md).

## 실행

1. `ProjectA.uproject`를 열고 `/Game/User_JeHoon/LEVEL/Core/MainMenu`를 연다.
2. **게임 시작 → 싱글플레이**에서 캐릭터 1~4명을 만들고 Start Game.
3. 황금밀밭 광장의 **촌장**과 대화해 초보자 지원 세트를 받는다. 일반 **여관**에서 특산 요리나 투숙객의 제안을 고른다. 온천은 별도로 이용한다. [마을 이용 규칙](Docs/GAME.md#5-마을과-상점)
4. 퀘스트 복귀 후 협동은 성문에서 전원이 준비하면 출발한다. Snapshot 전투 정산 후 [다음 마을](Docs/TOWNS.md#다음-마을-선택)을 고른다. 협동은 한 사람당 한 표다.
5. `I` 내 캐릭터·가방·장비(상점은 소지칸만), 가방 장비 우클릭으로 판매·버리기·전달. `Esc`/`O` 설정. PIE에서는 `Esc`가 에디터 종료라 독립 게임 창에서 확인한다.

| 진입점 | 용도 |
|---|---|
| 로컬 PIE·에디터 독립 실행 중 `~` → `DebugTown list` | [마을 전경 미리보기](Docs/GAME.md#5-마을과-상점). `DebugTown Lava` 또는 `DebugTown 용암 마을`로 바로 이동 |
| `/Game/User_JeHoon/LEVEL/Development/NpcReview`를 열고 플레이 | 마을별 주민과 미배치 모델 검수. `←/→` 또는 `B/N` 이전·다음, `1~9/0` 왼쪽부터 선택, `Tab` 모아보기·개별 보기, `Page Up/Down` 마을 이동. `A/D` 회전, `Space` 자동 회전, 휠 확대·축소, `W/S` 위아래, `R` 초기화, `H` 안내 숨기기 |
| `/Game/User_JeHoon/LEVEL/Development/MonsterReview`를 열고 플레이 | `N`/`B` 몬스터 선택, `1`~`9` 스킬·이펙트 검수(3번부터는 검수 전용 원본 스킬), `0` 번갈아 재생. `M`/`J` 공격 동작만 보기, 보는 중 `[`/`]` 페이지·`3`~`9` 동작 선택, `K` 연속 재생. `F` 고정·`G` 자유 카메라 |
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
- [전투 분석 자동화](Source/ProjectAEditor/Scripts/README.md#전투-분석)는 장비와 빌드별 전투 결과를 `Saved/BalanceProbes`에 기록한다.
- 첫 PvE 검사는 패키지 실행 파일에 `-ExecCmds="Automation RunTests ProjectA.Package.PveEntry" -Windowed -ProjectAReviewLeftMonitor`를 지정해 왼쪽 모니터에서 실행한다. 같은 조건의 독립 실행과 패키지 기록은 [비교 도구](Source/ProjectAEditor/Scripts/ComparePveEntry.py)로 집계한다.
- 저장은 `-UserDir="<전용 폴더>" -ProjectAPackagedTargetId=<ID> -ProjectASaveSlot=ProjectA_Automation_TargetPackage_<ID>`로 격리한다. 두 ID에는 같은 새 32자리 GUID를 사용한다.
- 에셋은 `Content/User_JeHoon`, 외부 리소스는 원본을 직접 참조한다.
- Visual Studio 2022 17.14. C++·리플렉션 변경 후 UE 재시작.

## 문서

| 문서 | 내용 |
|---|---|
| [GAME](Docs/GAME.md) | 현재 게임 규칙·구조 |
| [TODO](Docs/TODO.md) | 남은 작업·미결정 |
| [TOWNS](Docs/TOWNS.md) | 마을별 등장 구간·몬스터·특산품·특수 인카운터 |
| [MONSTERS](Docs/MONSTERS.md) | 몬스터 초상화·공격·능력치·구간별 가중치 목록 |
| [MONSTER_CONCEPTS](Docs/MONSTER_CONCEPTS.md) | 몬스터 교체 원화·마을별 색과 형태·3D 모델링 기준 |
| [NPCS](Docs/NPCS.md) | 마을 주민 사진·역할과 NPC 후보 목록 |
| [NPC_CONCEPTS](Docs/NPC_CONCEPTS.md) | 마을 주민·추가 사건 인물 원화와 모델링용 T포즈 |
| [MULTIPLAYER](Docs/MULTIPLAYER.md) | 멀티플레이 계약 |
| [EXTERNAL_ASSETS](Docs/EXTERNAL_ASSETS.md) | 외부 에셋 팩 목록 |
| [Scripts README](Source/ProjectAEditor/Scripts/README.md) | 에셋 도구 명령 |
| [DataCatalogs](Docs/GAME.md#게임-데이터) | 게임이 읽는 CSV와 용도별 안내 |
| `Docs/<분야>/*_ASSETS.csv` | 기획·에셋 참고 목록 16종(게임은 읽지 않음). 아래 폴더 참고 |

| 폴더 | 목록(`_ASSETS.csv` 생략) |
|---|---|
| `Docs/Items` | `ITEM`·`ITEM_MODIFIER`·`HELMET_AI`·`SHOE_MOVEMENT`·`WEAPON_SKILL` |
| `Docs/Skills` | `ACTIVE_SKILL`·`SKILL`·`SKILL_EFFECT`·`SKILL_SOUND`·`SKILL_VARIANT` |
| `Docs/Builds` | `STATUS_BUILD`·`BUILD_ROUTE` |
| `Docs/Towns` | `TOWN`·`TOWN_PROBABILITY` |
| `Docs/Monsters` | `MONSTER`·`MONSTER_DROP` |
