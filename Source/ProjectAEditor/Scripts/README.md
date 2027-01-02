# Gameplay 에셋 도구

에셋 작성·검사 도구의 실행 명령과 옵션만 적는다. 게임 규칙·구조는 [GAME](../../../Docs/GAME.md)을 따른다.

- UE 5.9 Development Editor / Win64 빌드를 쓴다. 제작 경로는 `/Game/User_JeHoon`이다.
- 에디터가 열려 있으면 에셋 작업·PIE·자동화 테스트에 [Unreal MCP](../../../AGENTS.md#unreal-mcp)를 쓴다. 에디터가 꺼져 있으면 아래 commandlet 명령을 사용한다.
- 번호는 다른 문서가 참조하므로 바꾸지 않는다.

## 공통 명령

프로젝트 루트에서 실행한다.

```powershell
$editorExecutable = "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$projectFile = Join-Path $PWD 'ProjectA.uproject'
$projectDirectory = Split-Path $projectFile -Parent
$scriptDirectory = Join-Path $projectDirectory 'Source/ProjectAEditor/Scripts'
```

기본형(이하 표의 `스크립트`와 `옵션`만 바꿔 쓴다):

```powershell
& $editorExecutable $projectFile -run=pythonscript ("-script=$scriptDirectory/<스크립트>.py") <옵션> -EnablePlugins=PythonScriptPlugin -unattended -nop4 -NullRHI
```

- 20~22번과 25~29번은 끝에 `-NoTraceServer -AssetGatherAll=false`를 붙인다.
- 30번은 `-EnablePlugins` 없이 `-unattended -nop4 -NullRHI -nosound -NoTraceServer`를 쓴다.
- 옵션이 없는 기본 실행이 작성인지 검사인지는 도구마다 다르다. 아래 표의 "기본 실행"을 확인한다.
- 작성 후에는 별도 프로세스에서 검사 옵션으로 다시 읽는다.

Navigation 빌드(맵 하나 또는 폴더):

```powershell
& $editorExecutable $projectFile -run=ResavePackages '-Package=<맵 경로>' -BuildNavigationData -ProjectOnly '-ini:Engine:[/Script/NavigationSystem.NavigationSystemV1]:bWaitForAsyncLoadingBeforeBuildingNavigationAutomatically=False' -unattended -nop4 -NullRHI -NoTraceServer -AssetGatherAll=false
& $editorExecutable $projectFile -run=ResavePackages ("-PackageFolder=" + (Join-Path (Split-Path $projectFile) 'Content/User_JeHoon/LEVEL/Environment')) -BuildNavigationData -ProjectOnly '-ini:Engine:[/Script/NavigationSystem.NavigationSystemV1]:bWaitForAsyncLoadingBeforeBuildingNavigationAutomatically=False' -unattended -nop4 -NullRHI -NoTraceServer -AssetGatherAll=false
```

`-ini`는 해당 프로세스에서만 비동기 로딩 대기를 끄며 프로젝트 설정을 저장하지 않는다.

## 1~9 Gameplay 기본 구성

| 번호 | 도구 | 기본 실행 | 옵션·결과 |
|---|---|---|---|
| 1 | `AuditGameplayAssets.py` | 읽기 전용 감사 | 결과 `Saved/Automation/GameplayAssetAudit.json` |
| 2 | `GenerateUiScaffold` commandlet | WBP 생성 | `GameplayRootWidget`·`RunMapWidget`·`EncounterResultWidget`·`CombatHUDWidget` 명세 |
| 3 | `ConfigureGameplayAssets.py` | 신규 Gameplay·GameMode·Controller·Party/Encounter DA 생성 | 기존 TestMap이 필요하다. 대상이 하나라도 있으면 중단 |
| 4 | Navigation 빌드 | `-Package=/Game/User_JeHoon/LEVEL/Core/Town` | 저장된 경로 데이터가 없으면 이동 요청이 실패한다 |
| 5 | `ValidateGameplayAssets.py` | 읽기 전용 검사 | 결과 `Saved/Automation/GameplayAssetValidation.json` |
| 6 | 스킬 목록 PIE 테스트 | 아래 명령 | 실행마다 빈 전용 저장 슬롯 지정 |
| 9 | `ConfigureTestEnemies.py` | Arena의 적 배치 작성 | `-TestEnemiesVerifyOnly`. 에디터를 닫고 실행한다 |

2번:

```powershell
& $editorExecutable $projectFile -run=GenerateUiScaffold '-Spec=Source/ProjectAEditor/UiScaffoldSpecs/GameplayRootWidget.json' -unattended -nop4 -NullRHI
```

6번:

```powershell
$skillTestSlot = 'ProjectA_Automation_SkillLoadout_' + [Guid]::NewGuid().ToString('N')
& $editorExecutable $projectFile -unattended -nop4 -RenderOffscreen -nosound -Windowed -ResX=1280 -ResY=720 -WinX=0 -WinY=0 ("-ProjectASaveSlot=$skillTestSlot") '-ExecCmds=Automation RunTests ProjectA.VerticalSlice.SavedSkillLoadout' '-TestExit=Automation Test Queue Empty' ("-ReportExportPath=$projectDirectory/Saved/Automation/SkillLoadoutPIE")
```

- 종료 코드와 함께 JSON의 테스트 상태·오류, `Test Completed. Result={Success}`를 확인한다. 캡처는 `Saved/Automation/SkillLoadoutScreenshots`.
- 관련 필터: 메뉴 `ProjectA.VerticalSlice.SavedMenuLifecycle`, 항복 `ProjectA.Menu.GameMenuSurrender`(`-ProjectASaveSlot=ProjectA_Automation_Surrender_<고유값>`).
- 별도 프로세스 이어하기: `-T11CheckpointSlot=ProjectA_Automation_Restart_<고유값> -T11WriteCheckpoint`로 `ProjectA.Persistence.ProcessRestart` 실행 → 같은 슬롯을 `-ProjectASaveSlot`으로 준 `-game` 프로세스에서 `ProjectA.Menu.PackagedContinue`. `UnrealEditor-Cmd -game`은 패키징 검증이 아니다.
- `ProjectA.Combat.Round.MeleeAreaPhysicalContacts`·`MeleeTargetAndSides`는 공통 기능 회귀로 유지한다.

## 10~17 캐릭터·외형·애니메이션

| 번호 | 도구 | 기본 실행 | 옵션·결과 |
|---|---|---|---|
| 10 | `ConfigureWarriorContent.py` | 이전 GKnight 전사·Skeleton_Guard 적 작성(현행 외형 카탈로그가 있으면 차단) | `-WarriorVerifyOnly`, `-WarriorRebuildRetargets`(시퀀스 48개 재작성) |
| 11 | `ImportParagonAnimations.py` | Kwang 공격·복귀 FBX 2개 임포트 | `-ParagonVerifyOnly`, `-ParagonImportAll`, `-ParagonAnimationPaths=<상대경로,...>`, `-ParagonImportLimit=<양수>` |
| 13 | `ImportMageStaff.py` | 마법사 스태프 수동 임포트 | 원본 FBX가 있을 때만 실행 |
| 14 | `ConsolidateCopiedAssets.py` | 읽기 전용 사전검사 | `-CopiedAssetsApply`, `-CopiedAssetsVerifyOnly`(적용 기록 필요) |
| 15 | `ConfigureWitchAssassin.py` · `VerifyWitchAssassin.py` | 이전 마녀·Assassin 구성(현행 구성에서는 차단) | `-WitchRebuildRetargets` |
| 16 | `ConfigureRogAppearance.py` · `VerifyRogAppearance.py` | 이전 Manny 의상 구성(현행 몸체 선택에서는 차단) | `-RogAppearanceMaterialsOnly` |
| 17 | `ConfigurePrimitiveAppearance.py` · `VerifyPrimitiveAppearance.py` | `DA_MannyAppearance.BodyVariants`에 Male·Female 등록, 네 직업 기본 메시 연결 | `-PrimitiveBodies`·`-RogBodies`(전체 구성 시 하나 필수), `-RogBodyMaterialOnly`, `-PrimitiveMageDefaultsOnly`, `-PrimitivePreviewFacingOnly` |

- 10번 작성은 `("-ExecutePythonScript=$scriptDirectory/ConfigureWarriorContent.py") -EnablePlugins=PythonScriptPlugin -unattended -nop4 -NullRHI -RenderOffscreen -nosplash` 형태로 실행한다. 재실행하면 수동 장착·부착·직업 연결을 다시 설정한다.
- 10번 관련 공통 코드: `WarriorContentPaths.py`(파생 결과 경로), `RetargetContentLibrary.py`(Rig·리타깃·골반 이동 검증).
- 검 수치: `unreal.Rotator(pitch=0, yaw=0, roll=180)`, `BladeBase`/`BladeTip` 소켓, 활성 0.23~0.43초·반경 4cm. 몽타주는 공격 1.2초 + 복귀(첫 0.2초 제외) = 1.933333초, 블렌드 0.08/0.12초.
- 11번: `-ParagonImportAll`과 `-ParagonAnimationPaths`는 함께 쓸 수 없다. 기존 결과는 재사용하고 누락분만 가져온다. 원본 FBX 5,385개는 보존한다. 결과 `Saved/Automation/ParagonAnimationsImport.json`·`ParagonAnimationsReload.json`.
- 14번: `User_JeHoon`에 복사한 Manny·GKnight·Skeleton_Guard 메시·뼈대 6개만 원본으로 통합하고 옛 경로에 Redirector를 남긴다. 결과 `Saved/Automation/CopiedAssetsMigration.json`·`CopiedAssetsReload.json`.
- 17번: 전체 구성은 몸체 세트를 `-PrimitiveBodies`(남자 `SKM_Primitive_Charater_01_Body`, 여자 `SKM_Primitive_02_Body`) 또는 `-RogBodies`(ROG `SK_Manny`·`SK_Quinn`, 현재 사용) 중 하나로 지정해야 하며 없으면 중단한다. `-RogBodies`는 없는 물리 에셋을 `Common/PA_Mannequin`으로 채우고 부위별 시연 색을 중립 재질 `MI_RogBody_Neutral`로 바꾼다. `-RogBodyMaterialOnly`는 재질만 다시 적용한다. 재실행해도 Male/Female 외 항목은 보존한다. `BodyId` 누락 저장은 `DefaultBodyId=Male`. 검사는 카탈로그 Male 메시로 세트를 판별한다.
  - `-PrimitiveMageDefaultsOnly`: 마법사 Blueprint 3개의 기본 스태프만 처리. 결과 `MageDefaultStaffConfigure.json`·`MageDefaultStaffReload.json`.
  - `-PrimitivePreviewFacingOnly`: 프리뷰 회전 `0°`, MainMenu 카메라 X `-500`, 앵커 Yaw `90°`. 결과 `PreviewFacingReload.json`.
  - 전체 결과 `Saved/Automation/PrimitiveAppearanceConfigure.json`·`PrimitiveAppearanceReload.json`.

## 20~22 레벨·환경·정리

| 번호 | 도구 | 기본 실행 | 옵션·결과 |
|---|---|---|---|
| 20 | `ConfigureEnvironmentSurfaces.py` | 환경 표면 재질 작성 | 아래 참조 |
| 21 | `ConfigureMonsterContent.py` | 몬스터 Blueprint·애니메이션·스킬 DA와 `DA_DefaultEncounter` 작성 | `-MonsterVerifyOnly`. 결과 `Saved/Automation/Monsters/` |
| 22 | `CleanupUnusedProjectAssets.py` | 삭제 계획 감사 | `-CleanupUnusedApply`, `-CleanupUnusedVerifyOnly`(함께 쓸 수 없음) |

- 20번 명세 `EnvironmentLevelSpecs.json`의 `surfaces`·`instances`. 19·23번은 사용하지 않는 번호다.

| 20번 옵션 | 동작 |
|---|---|
| `-EnvironmentSurfacesVerifyOnly` | 재질 읽기 전용 검사 |
| `-EnvironmentSurfacesOnly` | surface 9개만 처리(MI 44개 보존) |
| `-EnvironmentSurfacesRebuild` | 기존 결과 재작성(수동 수정 덮어씀) |
| `-EnvironmentSurfacesReportDir=Saved/Automation/<폴더>` | 재질 도구 보고서 위치 |

- 20번 지면 명세 키: `color_low`·`color_high`(색상 범위), `macro_texture`·`macro_uv_scale`, `detail_weight`(색상 범위 모드), `macro_strength`(원본 RGB 모드), `normal_strength`. 생략하면 이전 그래프를 유지한다. 기본 보고서 `Saved/Automation/Environments/`.
- 21번은 [MonsterContentSpecs.json](MonsterContentSpecs.json)의 신규 에셋만 생성한다. `-MonsterOnly=Tiger,Goat`로 대상을 한정하고 `-MonsterUpdateCatalog`로 전체 목록에 추가한다. `-MonsterOverwrite`는 도구가 소유한 기존 에셋의 설정을 갱신한다.
- [BakeMonsterCombatMotion.py](BakeMonsterCombatMotion.py)는 쌍수·발톱·활·거대 무기·주문 전용 시퀀스를 굽는다. 기존 시퀀스는 `-MonsterMotionOverwrite`로만 교체한다. `motion_speed`는 몽타주 재생 배율이고 `motion_split`은 원본에서 `motion_end_speed`로 바꾸는 초다. `windup`과 `strike_delay`는 배율 적용 후의 발동 시각과 추가 타격 간격이다.
- 전용 스킬의 `SkillId`는 기본 공격 `Monster_<몬스터 ID>Attack`, 추가 마법 `Monster_<몬스터 ID>Magic`이다. 전투와 저장에는 `PrimaryAssetId`를 사용하고 도감에는 한국어 표시명을 쓴다.
- Infinity Blade와 Paragon의 전투 동작은 Git에서 복원한다. 누락된 동작을 다시 만들 때는 21번 실행 전에 [BakeAdversaryMotion.py](BakeAdversaryMotion.py) 또는 [BakeParagonMonsterMotion.py](BakeParagonMonsterMotion.py)를 실행한다. 두 도구는 기존 결과를 검증하고 없는 동작만 생성한다.
- 같은 골격의 스킨 변형은 `share_animation`에 본체 ID를 적어 본체의 동작을 공유한다. `share_magic`에도 같은 ID를 적으면 특수기 명세와 몽타주를 공유한다. AI가 기본 공격과 짝지을 수 있게 스킬 에셋은 변형별 ID로 저장한다.
- [MONSTER_REVIEW_MOTIONS.csv](../../../DataCatalogs/MONSTER_REVIEW_MOTIONS.csv)는 M/J로 볼 공격만 순서대로 담는다. 같은 동작을 쓰는 몬스터 ID는 `|`로 묶고 카메라 거리 0은 기본 구도를 쓴다.
- 전투에 쓰지 않는 원본 팩 스킬은 본체 명세의 `extra_skills`에 적고 `-MonsterExtraOnly`로 만든다. 21번이 [MONSTER_REVIEW_SKILLS.csv](../../../DataCatalogs/MONSTER_REVIEW_SKILLS.csv)를 명세에서 다시 쓰며, 스킨 변형은 본체 스킬을 함께 쓴다. 검수 레벨에서만 3번 칸부터 보인다. `radius`는 시전자 중심 범위, `vfx_offset`은 이펙트 위치다.
- 합금 추격병과 리벳포 로봇의 무장 동작 7개는 [BakeRobotMonsterMotion.py](BakeRobotMonsterMotion.py)로 검증한다. 누락된 동작을 복원하려면 21번 실행 전에 `-RobotBakeMissing`을 지정한다.
- 마법을 사용하는 몬스터는 [MonsterContentSpecs.json](MonsterContentSpecs.json)의 `magic`에 기본 공격과 다른 `sequence`, 발동 시각 `windup`, 소모량 `mp_cost`를 지정한다. 골격이 맞으면 원본을 직접 사용한다. 이식이 필요하면 `retarget_from`에 원본 경로, `retarget_range`에 초 단위 시작·끝·결과 길이를 기록한다. [BakeMonsterMagicMotion.py](BakeMonsterMagicMotion.py)는 설정 단계에서 누락된 시퀀스만 생성한다. `-MonsterVerifyOnly`를 쓰면 저장 없이 검증한다.
- [MONSTER_STATS.csv](../../../DataCatalogs/MONSTER_STATS.csv)에서 스킬 경로는 `기본 공격|마법` 순서로 기록하고 `DA_SkillIcons`에도 각 마법을 연결한다. 신규 표는 비고 뒤에 힘·지능·방어도·HP 배율 열을 두며 최대 MP는 지능 × 10과 일치해야 한다. HP 배율은 스쿼드의 총 HP를 나눈 뒤 그 몬스터에만 곱한다. 기존 11열 표는 저장된 MP를 유지한다.
- 심연의 추적자는 ASC Teuthisan의 대기·포복·기립 시퀀스에서 구운 `AS_AbyssStalker_*` 3개를 Git에서 복원한다. 전투에는 샘플 맵이나 Control Rig가 필요하지 않다.
- 골렘 재질은 `ConfigureGolemMaterials.py`를 `-AllowCommandletRendering -RenderOffscreen`으로 먼저 실행한다. 검증은 `-GolemMaterialsVerifyOnly`, 명시적 재작성은 `-GolemMaterialsOverwrite`를 사용한다.
- 22번: 검토한 `Saved/Automation/AssetCleanup/DeletionPlan.json`만 처리한다(`schema_version=1`, `base_commit`, `retained_roots`, 대상별 `package`·`asset_class`·`file`·`bytes`·`sha256`). 계획을 자동 생성하지 않으며 `/Game/User_JeHoon/`의 AnimSequence·몽타주·AnimBlueprint·BlendSpace만 허용한다. 계획과 HEAD가 일치해야 하므로 검증은 커밋 전에 실행한다.

## 25~29 스킬·VFX

| 번호 | 도구 | 기본 실행 | 옵션·결과 |
|---|---|---|---|
| 25 | `AuditDrGameVfx.py` | 구입 VFX/SFX 6팩 읽기 전용 감사 | 결과 `Saved/Automation/DrGameSkills/Inventory.json` |
| 26 | `CreateDrGameSkills.py` | 스킬 60개·상점 풀·Run 풀 작성, 기본 파티 연결 | 아래 참조 |
| 27 | `AuditSkillVfxDirections.py` | 스킬 DA의 체인·Niagara 방향 값 감사 | `-ChainSkillsAudit`. 결과 `Saved/Automation/SkillVfxDirection/AssetAudit.json` |
| 28 | `CreateSkillVfxDirectionDerivatives.py` | 기존 파생본 읽기 전용 검사 | `-SkillVfxDirectionAuthor`(가시엄니 파생본 1개 작성) |
| 29 | `ConfigureMagicCastMontages.py` | 마법 시전 몽타주 3개 작성, DrGame 마법 스킬 54개의 빈 `CastMontage`만 채움 | `-MagicCastVerifyOnly` 검증, `-MagicCastAddRelease` 기존 몽타주에 누락된 `SpellRelease` 섹션만 추가. 결과 `Saved/Automation/MagicCastMontages.json`. 원본은 11번 `-ParagonAnimationPaths=gideonManny/Attack/Primary_Attack_A_Medium,MurielManny/ConsecratedGround_Cast,MurielManny/LifeLock_Fire` |
| 29b | `ConfigureBowAttackMontage.py` | Sparrow 활 몽타주 `AM_BowAttack` 검증, 활 스킬 3개(`DA_BowShot`·정밀 화살·화염 화살비)의 빈 또는 공통 마법 시전 `CastMontage`만 교체 | `-BowAttackVerifyOnly`. 결과 `Saved/Automation/BowAttackMontage.json`. 29번은 이 3개를 건너뜀 |
| 29c | `ConfigureWeaponStrikeMontage.py` | 무기 타격 몽타주 `AM_WeaponStrike`(+Skeleton Guard) 작성, `BPDA_Strike`·`DA_MeleeAttack`의 빈 또는 주먹 `CastMontage`만 교체, Skeleton Guard 유닛 교체 추가 | `-WeaponStrikeVerifyOnly`, `-WeaponStrikeOverwrite`. 결과 `Saved/Automation/WeaponStrikeMontage.json` |
| 29d | `RelinkMonsterAttackMontages.py` | 몬스터 공격 스킬의 `CastMontage`를 각 골격의 `AM_Monster_*`로 연결 | 기본 검증, `-MonsterMontageOverwrite`로 누락된 연결 수정. 결과 `Saved/Automation/MonsterAttackMontages.json`. 회귀 테스트 `ProjectA.Content.Monster` |

- 26번 명세 [DrGameSkillSpecs.json](DrGameSkillSpecs.json). 재실행으로 수동 수정을 덮어쓰지 않는다. 각 옵션에 `-DrGameSkillsVerifyOnly`를 함께 주면 읽기 전용 검사다. 마이그레이션 옵션끼리는 함께 쓸 수 없다.

| 26번 옵션 | 동작 | 결과 폴더(`Saved/Automation/`) |
|---|---|---|
| (없음) | 신규 작성 | `DrGameSkills/` |
| `-DrGameSkillsAddClassificationTags` | 선언된 분류 태그만 추가(`link` 5종에 `Skill.Shape.Chain`) | `ChainSkillFilter/` |
| `-DrGameSkillsUpdateVfxDirections` | 끝점 좌표 공간과 Niagara 참조 쌍 전환 | `SkillVfxDirection/` |
| `-DrGameSkillsEnableChain` | `link` 5종에 체인 설정 적용 | `ChainSkills/` |
| `-DrGameSkillsUpdateChainTiming` | 체인 간격 0.15 → 0.4초 | `ChainTiming/` |

- 체인 명세 `profiles.link.chain`의 필수 키: `max_targets`·`jump_distance`·`jump_interval_seconds`·`damage_multiplier_per_jump`.
- 방향 수정 순서: 28번 작성 → 26번 `-DrGameSkillsUpdateVfxDirections` → 별도 프로세스에서 28번 기본 검사·26번 방향 VerifyOnly·27번 감사.

## 30 회복 스킬

| 번호 | 도구 | 기본 실행 | 옵션·결과 |
|---|---|---|---|
| 30 | `CreateRecoverySkill.py` | `DA_HealthPotion` 작성 | `-RecoverySkillVerifyOnly`. 결과 `Saved/Automation/RecoverySkill/` |

- 30번: `Item.Consumable.Healing`·Instant Heal·HP 25·MP 0. 기존 목적지는 소유 메타데이터와 프로필이 일치해야 하며 다른 값은 덮어쓰지 않는다.

## 34 밸런스 측정 commandlet

실제 Run을 구동하므로 사용자가 프로젝트 루트 PowerShell에서 직접 실행한다.

```powershell
& "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\ProjectA.uproject" -run=BalanceSim -nullrhi -nosound -unattended -nop4 -NoTraceServer -nowrite -Players=1 -Difficulty=Medium -Repeats=2 -Seed=31001 -TimeScale=20 -MaxSteps=80
```

| 인자 | 범위 | 기본값 |
|---|---|---|
| `Players` | 1..4 | 1 |
| `Difficulty` | `Low`·`Medium`·`High`·`Random` | `Medium` |
| `Repeats` | 1..100000 (시드는 1씩 증가) | 1 |
| `Seed` | int32 | 1 |
| `TimeScale` | 1..1000 | 20 |
| `MaxSteps` | 1..80 | 80 |
| `MaxSeconds` | > 0 (Run당 실제 시간) | 7200 |

- `-Players`는 아군 시작 인원만 정한다. PvE 적 편성·HP·직접 피해는 4인 기준이며, Snapshot 후보가 없으면 생존 아군을 슬롯 순으로 반복 복제해 상대 4명을 채운다.
- 선택 인자 `-FirstSnapshot`은 첫 PvE부터 첫 Snapshot까지 실제 전투 2회를 측정한다. `-ProbeCombat=N`(1~24)과 함께 쓸 수 없다.
- `-ProbeCombat=N`은 앞 N−1전의 결과를 합성한다. 21·22전 측정은 18전을 패배로, 23·24전 측정은 18·20전을 패배로 제출하고 나머지는 승리로 처리한다. 기존 마을·성장·보상·매칭 절차를 거쳐 N번째 전투를 실제로 실행하고 결과 처리 뒤 종료한다. N은 구간이 아니라 전투 순번이다(홀수 PvE, 짝수 Snapshot).
- 두 방식 모두 목표가 Snapshot일 때만 `-RefillHP`·`-RefillMP`로 출전한 아군의 HP·MP를 각각 회복하고 `-WeaponsOnly`로 상대의 방어구만 벗겨 비교할 수 있다. 옵션이 없으면 일반 전투 조건을 유지한다.
- 비교 결과는 `Saved/BalanceProbes/<실행>/`로 분리한다. `probe.csv`에 합성 승패 수와 조건, `runs.csv`에 목표 전투의 `ProbeVictory`·`ProbeDefeat`를 기록한다. 일반 완주율에 합산하지 않는다.
- `units.csv`는 양 팀 출전자의 슬롯, 전투 직전 HP·MP와 비교 조건 적용 후 수치, 능력치, 장비 ID와 스킬을 기록한다. `equipment_visuals`는 실제 장착된 메시를 `슬롯 태그:소켓:에셋 경로` 형식으로 기록하고 여러 메시는 `|`로 구분한다. 사망으로 출전하지 않은 캐릭터는 제외한다.
- 시간 배율은 1/60초 월드 tick 사이의 실제 대기만 줄인다. time dilation·스킬 타이밍·판정 간격은 그대로다.
- 정책 v3는 마을 방문마다 장비 상점 한 곳을 이용하고 출발한다. 생성 UI와 같은 직업 순서·기본 장비로 새 기본 Run을 만들고 전원을 서버 동료 AI에 배정한다. 인카운터·난이도·보상·상점 구매는 시드로 고른다. 골드·구매 권한은 싱글플레이의 선택 캐릭터 규칙을 따른다.
- 결과: `Saved/BalanceSim/<UTC 타임스탬프_UUID>/runs.csv`·`combats.csv`(UTF-8), Run별 선택 기록 `RunHistory/<RunId>.json`(집계는 42번).
- `combats.csv`의 `result`는 부활해도 전투 패배를 `Defeat`로 기록한다. `loadouts`는 전투 시작 시점의 `슬롯:장비ID|장비ID`를 파티원별로 `;`로 구분한다.
- Run 결과: `Complete`·`Defeat`는 완주·자연 패배, `StepLimit`·`Timeout`·`CheckpointRetry`·`Error` 및 단계별 오류는 미완료.
- 종료 코드: 0 전체 기록 성공, 1 인자 오류, 2 미완료 포함.
- 열: `progress_steps`는 완료 선택 + 승리 전투 수, `final_gold`는 파티 골드 합, `gold_earned`는 전투와 보상 선택의 골드 순증. Snapshot 난이도는 `N/A`. 중단된 전투는 행을 만들지 않는다.
- 저장은 메모리에만 게시하고 Run 저장 파일의 읽기·쓰기·삭제를 막는다. CSV·콘텐츠는 바꾸지 않는다.

## 35 스킬 공격 분류 태그

`TagSkillAttackCategories.py`(`USkillAttackTagLibrary`)가 `Skills` 폴더의 RoundDefinition에 `Skill.Attack.Melee`·`Skill.Attack.Magic`을 추가한다. 회복·보호막·활·석궁은 제외하고 기존 태그는 지우지 않는다. `-SkillAttackTagDryRun`은 저장하지 않는다.

```powershell
& "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\ProjectA.uproject" -run=pythonscript -script="$PWD\Source\ProjectAEditor\Scripts\TagSkillAttackCategories.py" -unattended -nop4 -nosplash -NoSound
```

## 36 단검 쌍수 이중타격

- 쌍수 단검의 공격은 `Skills/Weapons/DA_DoubleStrike`에서 편집한다.

## 37 방패 가격과 돌진

- 가격은 `Skills/Weapons/DA_ShieldBash`의 `AM_ShieldBash`, 돌진은 `DA_ShieldCharge`의 접근 루프와 마무리 몽타주를 쓴다.
- `DA_MannyAppearance`의 `TowerShieldPose`에 연결된 `ABP_TowerShield`에서 양손 방패의 기본 위치·보조 손 위치·밀어내는 거리를 조정한다.

## 39 기타 도구

기본형 명령으로 실행한다.

| 도구 | 기본 실행 | 옵션·결과 |
|---|---|---|
| `RestoreSwordTraceMesh.py` | 유닛 BP 6종의 판정 전용 `Sword` 컴포넌트에 `SM_Sword`(BladeBase/BladeTip 소켓) 복구 | 결과 `Saved/RestoreSwordTraceMesh.json`. |
| `ImportTownArchitecture.py` | 건축·문장을 `Saved/Atelier`에 GLB로 작성. `Town/Architecture`에 없는 메시만 임포트하고 `MI_TownAlloy` 연결 | `-DistrictsOnly`는 11종 테마, `-WorkshopsOnly`는 목조 여관·대장간. 개별 선택은 `-ArchitectureOnly=SM_Bower`, 갱신은 `-ArchitectureOverwrite` |
| `BuildTownThemes.py` | `DISTRICTS`에서 테마를 골라 마을·전투장을 작성하고 두 레벨을 연결할 테마 에셋이 없으면 생성. 기존 레벨은 기본 보존 | `-TownOnly=WheatField,Lava`, `-TownOverwrite`로 `Generated`만 교체. 검사 결과 `Saved/Automation/TownThemes/<이름>/Square.json`·`Court.json`. PIE 검사 `ProjectA.Town.ThemeLevels`는 `-ProjectATownTheme=Town.Theme.Cyberpunk`로 한 곳만 선택 가능 |
| `BakeTownServices.py` | 활성 마을의 여관·촌장 역할과 클릭 범위 검사. `-TownShopfronts`는 외관·조명·클릭 범위, `-TownPortraits`는 상인 6명·용병 길드·여관 주인·인카운터 담당자의 카메라 구도도 비교. `-TownResidents`는 주민과 카메라를 함께 검사 | 기본은 검사만 수행. `-TownServicesApply`를 함께 지정하면 없는 간판과 역할(`TOWN_ENCOUNTERS.csv`에 있는 마을의 인카운터 장소 포함)을 추가하고 선택한 항목을 레벨에 저장. `-TownOnly=WheatField,Lava`로 선택. 결과 `Saved/Automation/TownThemes/<이름>/Services.json` |
| `ImportTownLoading.py` | `UI/Loading/Towns/T_Loading_<이름>.png`를 UI 텍스처로 임포트하고 마을 테마의 빈 `LoadingIllustration`에 연결 | 기존 텍스처와 그림 지정은 유지. `ProjectA.Run.Towns.LoadingIllustrations`로 활성 마을의 배경 확인 |
| `TownDistricts.py` | 거북등·팝업북 마을의 포장·출구·배경·조명 배치와 네온 시티 연결 | 회전 메시의 속도는 레벨의 `RotatingMovementComponent`에서 수정 |
| `NeonArchitecture.py`·`NeonShopSigns.py` | 네온 시티의 영문 간판 8종·NEON CITY 세로 광고탑·황소 표식·충전 구역·성문·광장·외곽 건물 메시 제작 | `ImportTownArchitecture.py`에서 실행 |
| `NeonMarket.py` | 원본 SF 팩의 상점 모듈·정비 설비·차량과 기계 야수를 마을에 배치하고 전투장 중앙은 비워 둠 | `BuildTownThemes.py -TownOnly=Cyberpunk`에서 호출. [외부 팩 복원](../../../Docs/EXTERNAL_ASSETS.md) |
| `TownKits.py` | 팩 메시로 조립하는 마을 등록표. `WorldTreeGrove.py`(세계수)·`BazaarOasis.py`(사막 오아시스)·`CastleKeep.py`(기사단 요새)·`HarvestVillage.py`(황금밀밭)·`FrostHold.py`(빙하)·`SnowOnsen.py`(온천)·`FjordHarbor.py`(피오르 항구)·`LavaForge.py`(용암)·`DwarfHold.py`(드워프 광산)·`MushroomHollow.py`(버섯)·`WitchFen.py`(마녀)·`OrcWarcamp.py`(오크)·`SaltSanctum.py`(소금호수)·`GoblinShanty.py`(고블린)·`LagoonStilts.py`(석호)·`BambooHermitage.py`(대나무)·`CrimsonAbbey.py`(뱀파이어)·`MoonTemple.py`(달빛)·`DragonHollow.py`(용의 유골)·`GothicAcademy.py`(마법학교)·`GiantSanctum.py`(거인)·`SakuraTown.py`(벚꽃)·`CanalAlley.py`(도적의 뒷골목)·`ArenaForum.py`(투기장)·`CaravanCamp.py`(유랑 상단)·`RoyalCapital.py`(왕도)·`SkyHaven.py`(공중섬)·`SpiderHamlet.py`(거미)·`TreasureVault.py`(보물상자)·`CryptQuarter.py`(해골)·`SanctuaryTemple.py`(신성)·`CircusTents.py`(서커스와 야시장)·`CrystalGeode.py`(수정)·`ArcaneLibrary.py`(마탑)·`AbyssRift.py`(심연)·`ClockQuarter.py`(시간)·`FestivalGreen.py`(축제)가 상점 외관·광장·원경·조명·전경 카메라를 정하고 `TownSetPieces.py`가 지형·벽 조립을 맡는다 | `BuildTownThemes.py`에서 호출. 전투장은 `BakeTownArenas.py`가 마을 레벨에서 만든다. 지형 메시와 재질은 있으면 유지하므로 다시 만들려면 해당 에셋을 먼저 삭제한다. [외부 팩 복원](../../../Docs/EXTERNAL_ASSETS.md) |
| `BakeTownArenas.py` | 완성된 마을 레벨을 불러와 상점·주민·간판과 격자·카메라를 가리는 물체를 걷어내고, 바닥 높이를 유닛 발밑에 맞춘 뒤 전투장 레벨로 저장 | `BuildTownThemes.py`·`BuildWhiteOrbit.py`·`BakeTownCombatArenas.py`에서 호출. 마을을 고친 뒤 덮어쓰기 옵션으로 다시 구우면 전투장에도 반영된다. 전투장 레벨 전체를 새로 만들므로 전투장에서 직접 고친 내용은 사라진다 |
| `BuildWhiteOrbit.py` | 백야 정거장의 광장·전투장·테마 에셋 생성. `DebugTown WhiteOrbit`로 전경 확인 | 기존 에셋은 기본 보존. `-TownOverwrite`는 광장의 `Generated`만 교체하고 `-ArenaOverwrite`는 전투장을 마을에서 다시 만든다. 광장에 `-ArchitectureOverwrite`를 함께 쓰면 전용 메시도 갱신 |
| `BakeTownChoices.py` | 다음 마을 선택 화면·카드·썸네일 생성 | 기본은 없는 위젯만 생성하며 `-TownChoicesOverwrite`로 덮어쓴다. |
| `ReportTownProbabilities.py` | 마을별 후보 노출과 균등 선택 시 방문 확률 계산 | 일반 Python으로 실행하면 [확률표](../../../Docs/Towns/TOWN_PROBABILITY_ASSETS.csv)와 비교한다. `--write`로 갱신 |
| `TownResidents.py` | [주민 번호별](../../../Docs/NPC_CONCEPTS.md#마을-찾기) 외형은 `ROSTERS`, 황금밀밭 촌장은 `resident`에서 지정 | 원본 팩 캐릭터와 호환 대기 동작을 연결한다. 고블린 장비는 같은 뼈대에 연결하고 백야 정거장 외관은 `BuildWhiteOrbit.py`에서 관리한다. |
| `TownHumanResidents.py` | `인물/복장` 조합은 `PORTRAITS`와 `OUTFITS`, 옷감 색은 `DYES`로 지정. 반소매 로브(`2_`)에는 플레이어 장비와 같은 맨팔을 함께 입힘 | `-TownResidents`로 검사. `-TownServicesApply`를 함께 지정하면 주민별 부위를 레벨에 저장하고 없는 염색 재질만 생성 |
| `ConfigureTownOutline.py` | 포커스 테두리를 상점 전체 바깥 둘레에만 그리도록 `M_Town_Outline` 노드 갱신(FocusClosing 픽셀 안에서 둘러싸인 틈은 안쪽 취급), 모든 마을 `HighlightActors`에서 잎(마스크드 양면 식생) 제거 | `-TownOutlineOverwrite`(노드·FocusClosing 다시 씀), `-TownOutlineVerifyOnly`, `-TownOutlineCapture=<Key>`(렌더링 에디터, `Saved/Automation/TownOutline/<Key>`), `-TownOutlineQuit`. 결과 `Saved/Automation/TownOutline.json` |
| `BakeTownCombatArenas.py` | 전투장만 작성. 전투 카메라와 파티 뒤 시점 캡처는 렌더링 에디터에서 `-ExecCmds="py <스크립트 절대 경로>"` 사용 | `-TownArenaOnly=A,B`, `-TownArenaOverwrite`, `-TownArenaCapture`, `-TownArenaQuit`. 출력 `Saved/Automation/TownArenas` |
| `BakeMonsterPortraits.py` | `MONSTER_STATS.csv` 몬스터마다 유닛 Blueprint를 빈 무대에서 대기 포즈로 렌더링해 `UI/MonsterPortraits/T_MonsterPortrait_<ID>` 텍스처로 굽기(기존 보존). 전체 에디터 `"-ExecCmds=py <스크립트>" -RenderOffscreen`로 실행(셰이더 대기) | `-MonsterPortraitOverwrite`, `-MonsterPortraitOnly=A,B`, `-MonsterPortraitQuit`. 명세의 `portrait`에서 화면 중심·확대율·노출 보정(`exposure`, 기본 10) 지정. 결과 `Saved/Automation/MonsterPortraits.json`, PNG `Saved/Automation/MonsterPortraits` |
| `BuildMonsterReview.py` | `MONSTER_STATS.csv`의 모든 몬스터를 크기별로 줄 세운 검수 레벨 `LEVEL/Development/MonsterReview` 생성. 기존 레벨은 표와 배치만 비교 | 몬스터를 추가하면 `-MonsterReviewOverwrite`로 `Generated`만 다시 배치. 결과 `Saved/Automation/MonsterReview.json`. PIE 검사 `ProjectA.Content.MonsterReviewLevel`·`MonsterReviewEffects` |
| `BuildNpcReview.py` | [NpcReview](../../../README.md#실행) 무대 생성 또는 검사. [주민 등록](../../../AGENTS.md#엔진-콘텐츠-위치) 후 PIE를 다시 시작하면 등록된 마을과 미배치 모델을 읽는다. | `-NpcReviewOverwrite`는 무대의 `Generated`만 교체. 위젯 명세 `NpcReviewWidget.json`. PIE 검사 `ProjectA.Content.NpcReviewLevel`에 `-NpcReviewAll`을 더하면 전체 순회 |
| `BakeCombatArenaEnvironments.py` | `Blueprint/Environment/`에 전투장 환경 Blueprint 3종(MeadowBloom·DungeonStone·IceCitadel) 작성(기존 보존) | `-ArenaEnvironmentOverwrite`, `-ArenaEnvironmentVerifyOnly`. |
| `BakeEncounterStageVisuals.py` | `DA_EncounterStageVisuals` 작성(기존 보존) | `-EncounterVisualsOverwrite`(Warden 손 부착 변환 갱신) |
| `ConfigureSnapshotContent.py` | 로컬 Snapshot 검증용 콘텐츠·샘플 슬롯 작성 | [실행 명령](../../../Docs/MULTIPLAYER.md#11-개발-실행-참조) |
| `ConfigureMenuPreview.py` | MainMenu 스테이지·표시 전용 프리뷰 설정(Designer 위젯 보존) | 없음 |
| `ConfigureCombatContent.py` | 검토된 폐기 스킬 DA 제거 | 없음 |

## 40 FormFrame 스태틱 메시 검사

- [FormFrame 소스](https://github.com/sungkue/FormFrame/tree/8434eb662da77d49bdbfb4be82f08489773fc9cc) 루트에서 Rust 2024 환경으로 `cargo install --path . --offline --locked` 후 실행 파일을 PATH에 둔다. 게임 실행에는 필요 없다.
- `formframe tool index --json`으로 작업 종류, `formframe guide`로 사용법, `formframe make-model spec`으로 모델링 문법을 확인한다.
- `Saved/FormFrame`에 UTF-8로 `.mm` 명세를 둔다. 좌표는 미터 단위이며 높이는 +Y다. 예를 들어 `Pedestal.mm`에 `base = box(1.2, 1, 1.2, bevel=0.03) | align_ymin(0)`을 쓴다.
- 공통 명령의 기본형에서 `CheckFormFrame.py`와 `-FormFrameSource=Pedestal.mm`을 사용한다. 에디터에서는 MCP로 Python의 `runpy.run_path(스크립트절대경로)["check_formframe"]("Pedestal.mm")`을 호출한다.
- 실행마다 `Saved/FormFrame` 하위 새 폴더에 GLB·PNG·`model.json`과 UE 임시 임포트 결과 `unreal.json`(메시별 XYZ 크기 cm·재질 슬롯 수)을 쓴다. 채택한 GLB만 에디터에서 `/Game/User_JeHoon/`의 해당 폴더로 임포트한다.

## 41 장착 무기 외형

- `FormFrameEquipment.py`는 일반 Python으로 실행한다. `FormFrameRegalia.py`·`FormFrameShields.py`·`FormFrameStaves.py`의 장비별 형상과 공통 색상표로 `Saved/FormFrame/Atelier`에 모델·미리보기를 만든다. 한 종은 `--item Shield_White`, 생성 파일 교체는 `--overwrite`를 붙인다.
- `BakeFormFrameEquipment.py`는 기본형 명령으로 카탈로그 경로·재질을 검사한다. 생성 명세가 있으면 크기도 대조한다. 작성할 때는 `-NullRHI`를 `-AllowCommandletRendering -RenderOffscreen`으로 바꾼다.
- `-FormFrameCreate`는 없는 에셋만 생성한다. `-FormFrameUpdate`는 메시, `-FormFrameUpdateMaterial`은 공통 재질을 덮어쓴다. `-FormFrameItem=Shield_White`는 메시 대상을 한정한다.
- `/Game/User_JeHoon/Assets/Weapons/SM_<아이템 ID>`는 한 재질 슬롯을 쓴다. `M_Armory`는 ROG의 `T_Detail_N`·`T_MacroVariation`을 직접 참조한다. 정점 RGB는 표면색, 알파는 발광, UV0은 무늬, UV1은 금속성·거칠기다.

## 42 Run 선택 통계

`ReportRunChoices.py`는 일반 Python으로 실행한다. Run 선택 기록(JSON)을 읽어 선택률·완주율 CSV를 쓴다.

```powershell
& "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\ThirdParty\Python3\3.13\Win64\python.exe" Source\ProjectAEditor\Scripts\ReportRunChoices.py
```

| 인자 | 내용 |
|---|---|
| `--input <폴더>` | 기록 폴더(하위 폴더 포함, 여러 번 지정 가능). 기본 `Saved/RunHistory`. 34번 결과는 `Saved/BalanceSim/<실행>/RunHistory` |
| `--output <폴더>` | CSV 위치. 기본은 첫 입력 폴더 |
| `--source` | `Play` 또는 `BalanceSim`만 집계 |

- 기록: 기본 저장 슬롯의 플레이와 관리 Run만 `Saved/RunHistory/<RunId>.json`에 쓴다. 자동화 테스트와 분리한 저장 슬롯은 쓰지 않는다. 선택이 확정될 때마다 Run 전체 기록으로 덮어쓰며 `outcome`은 `InProgress`·`Complete`·`Defeat`·`Surrendered`다.
- `CHOICE_STATS.csv`: 데이터 버전·분류·ID별 제시·선택·선택률과, 그 항목을 고르거나 보유한 결정 Run 수·완주율. 분류는 상점·전투 보상·건물·난이도·직업·서비스·보유 아이템.
- `COMBAT_STATS.csv`: 전투 종류·난이도별 전투 수·승률.
- 데이터 버전은 Run 생성 시점의 `DataCatalogs/*.csv` 해시 8자리다. 진행 중인 Run은 선택률에만 반영하고 완주율에서는 뺀다.
- 다른 PC의 기록은 받은 JSON을 한 폴더에 모아 `--input`으로 지정한다. 같은 Run이 여러 번 있으면 기록이 많은 사본 하나만 센다.

## 43 PvP 더미 유저

`GeneratePvpDummies.py`는 일반 Python으로 실행한다. 가상 유저 200명이 실제 상점·골드·보상 표로 여정을 진행한 결과를 `DataCatalogs/PVP_DUMMIES.csv`에 쓴다. 기존 표는 유지하며 교체는 `--overwrite`, 통계만 보려면 `--dry-run`을 붙인다. 표를 직접 고쳐도 된다.

## 전투 분석

- 에디터 자동화 `ProjectA.Combat.Equipment.EquippedCatalog`에 `-ProjectAEquipmentAudit`를 지정하면 `Saved/BalanceProbes/EquipmentAudit.csv`에 장비 설명·태그·발동 기록·직격과 회복 결과를 저장한다. 발동 기록이 0이면 해당 조건은 개별 시험으로 확인한다.
- `ProjectA.Balance.Builds`에 `-ProjectABuildBalance`를 지정하면 `Saved/BalanceProbes/Builds_<GUID>.csv`에 전투별 결과를 저장한다. 기본은 궁수와 늑대, 단독·밀집·분산이다. `-ProjectABuildSeed=31001`은 좌우 배치를 정한다. `-ProjectABuildFirst=1 -ProjectABuildLast=121`로 범위를 정한다.
- `python Source/ProjectAEditor/Scripts/ReportBuildBalance.py <CSV 경로> [추가 CSV 경로 ...]`로 빌드·전환 경로·편성별 HTML을 만든다. 장비 가격은 장착품 기본가 합계다.
- `ProjectA.Standalone.PveEntry`에 `-ProjectAResultPortraits`를 추가하면 첫 행동 측정을 끝낸 뒤 저장한 출전 명단으로 초상화를 다시 찍어 검사한다.
