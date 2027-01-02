# 멀티플레이 설계·개발 계약

게임 규칙은 [GAME](GAME.md), 남은 작업은 [TODO](TODO.md)를 따른다.

## 1 현재 상태

| 범위 | 상태 |
|---|---|
| 전투 | 기본은 쿨타임 기반 풀 오토배틀(아군·적 전원 서버 AI, 행동 요청 거절). 라운드 계획·시간차 실행은 DebugCombat·`bEnableAutoBattle=False`에만 적용. 두 방식 모두 `ACombatRoundCoordinator`가 서버 계획·시각·위치·충돌·피해를 소유 |
| 같은 PC 협동 | Listen Server 2~4인 개발 협동. 개인별 건물·상점·보상, 퀘스트·다음 마을 투표, 전원 준비 후 PvP 조기 출발. 같은 개발 클라이언트에서 같은 서버 주소로 재입장할 수 있다. 관리 모드는 재실행 후 [파티 저장](#7-관리-v4-재개와-lease)에서 재개한다 |
| 복구 | 비전투 관리 재개와 [전투 경계 복구](#6-준비-완료-경계와-파일-저장) |
| 마을 Run | [싱글과 개발 협동](GAME.md#1-run)은 마을마다 선택형 퀘스트 PvE와 로컬 Snapshot 전투를 진행한다. |
| Steam | 480 개발 설정의 친구 전용 방에서 SteamAuth로 확인한 계정으로 협동 마을 Run을 시작한다. 실제 Steam 접속은 미확인. 기본 실행은 Steam 비활성 |
| 미구현 | PlayFab, 공유 저장, 방장이 종료한 온라인 Run 재개, 관전, 결과 검증, 서버 MMR(로컬 프로필만 있음), 실제 2PC 확인 |

- 같은 PC 협동은 시험 계정 수동 배정과 HP 보정 조건이다. 정상 난이도·Steam 다중 PC·지연과 손실·온라인 저장은 별도 검증 대상이다.

## 2 확정 정책

| 항목 | 규칙 |
|---|---|
| 인원 | 최대 4명. `GameSession.MaxPlayers=4`는 Listen Host 포함 |
| 캐릭터 배정 | 협동은 인간 1인 1캐릭터, 부족 슬롯은 비움. 일반 싱글은 직접 조작 1명 + 동료 AI |
| 인간 조작 | 원래 자기 캐릭터만 조작. Host도 타인 캐릭터를 조작하지 못함 |
| 소유권 | Host·연결·AI 모드가 바뀌어도 `CharacterId`와 원래 소유자 유지 |
| 참가자 | 원래 Run 참가자 외 대체 참가 불가 |
| 최초 번호 | 최초 Host 1번, 합류 순서대로 2·3·4번. 재접속·슬롯으로 재부여하지 않음 |
| 중단 | 정상 종료·끊김만으로 Host나 AI 모드를 바꾸지 않음 |
| 명시적 Run 재개 | 이전 실행이 끝나면 재개에 참여하는 원래 인간 참가자 중 최초 참가 번호가 가장 작은 사람이 Host가 된다. |
| 단독 전환 | 혼자 전환하면 본인이 Host, 나머지 원래 캐릭터는 AI |
| AI 결정 | 명시적 재개 또는 마을에서 연결이 끊긴 참가자의 AI 전환은 Host가 단독 확정한다. 소유권은 유지하고 인간 조작은 해당 Run 종료까지 복구하지 않는다. |
| 영구 AI | Human 목록과 Host 승계 후보에서 제외 |
| 초대·관전(목표) | 비공개 Steam 친구 초대로 새 Run 참가, 원래 참가자는 관리 Run 목록에서 재접속. AI 전환된 원래 소유자는 읽기 전용 관전 |
| 진행 결정 | 투표와 전원 준비가 필요한 경우를 제외한 노드 선택과 Continue는 현재 Host가 결정한다. 건물 출입·개인 사건·개인 보상은 각자 결정한다. |
| 투표 | 퀘스트 난이도·건너뛰기와 [다음 마을](TOWNS.md#다음-마을-선택)은 인간 참가자마다 한 표다. 전원 투표 시 최다 득표로 정하고 동점이면 서버가 추첨한다. 퀘스트는 확정 전까지 표를 바꿀 수 있다. 다음 마을 투표는 변경할 수 없으며 후보 순서와 표를 저장하고 마지막 표와 도착을 함께 저장한다. |
| 퀘스트 투표 마감 | 투표 자체로는 시계를 멈추지 않는다. 0초가 되면 그때까지 받은 표만 하·중·상·건너뛰기 네 선택지별로 집계한다. 최다 득표가 난이도면 해당 PvE로, 건너뛰기면 PvP로 출발한다. 동점이면 서버가 최다 득표 선택지 중 하나를 추첨한다. 총 0표면 PvP로 출발한다. |
| 마을 체류 시간 | 서버가 파티 공용 시계를 관리하며 연결된 참가자 모두 마을을 불러온 뒤에 흐른다. [퀘스트 PvE 승리 후](GAME.md#5-마을과-상점) 마을로 돌아오면 인원과 관계없이 남은 시간에 15초를 한 번 더한다. 복귀 후 0초가 되면 재투표 없이 PvP로 출발한다. |
| 마을 연결 중단 | 인간 참가자의 연결이 끊기면 서버가 파티 전체의 게임 진행과 체류 시계를 즉시 무기한 정지한다. 끊긴 참가자들이 재접속해 마을을 불러오거나 현재 Host가 재개를 선택하면 남은 시간부터 이어 간다. 시간 경과만으로 재개하거나 AI로 전환하지 않는다. |
| 재접속 대기 중 | Host를 포함한 모든 참가자의 건물 이용·거래·장비 변경·전달·회복·사건·투표·준비·출발·Continue와 서버 AI 행동을 막는다. 대기 중에는 전원 투표·전원 준비·시간 만료 조건을 충족해도 출발하지 않는다. |
| PvP 조기 출발 | 퀘스트 복귀 후 Host를 포함한 현재 인간 참가자 전원이 준비하면 즉시 PvP로 출발한다. AI와 관전자는 제외한다. Host도 본인만 준비할 수 있고 별도 승인은 필요 없다. 퀘스트 건너뛰기 확정이나 시간 만료 시에는 준비를 기다리지 않는다. |
| 개발용 재접속 | 접속 키는 클라이언트 메모리에만 보관한다. 같은 서버의 원래 슬롯으로 복귀한다. 대기 중에는 표와 준비를 유지하며 AI 전환 시 대상에서 뺀다. 결과 화면은 끊긴 참가자가 복귀할 때까지 기다린다. |
| 개인 상점 | 같은 상점에서도 캐릭터마다 상품을 따로 뽑는다. 구매·품절·리롤 횟수와 가격은 본인에게만 적용한다. 퀘스트 복귀·재개·AI 전환 때 유지하고 다음 마을에서 초기화한다. |
| 거래 권한 | 인간은 자기 생존 캐릭터로만 구매·판매·리롤·회복 가능. Host도 타인·AI의 거래를 대신할 수 없음 |
| 마을 AI | 서버 AI가 자기 자원으로 구매·회복하고 개인 사건을 선택한다. 전리품·약탈도 자동으로 받으며, 이미 뽑아 둔 보상이 있으면 그 보상을 받는다. 일시 끊김이나 전투 중 자동 행동만으로 마을 조작권이 AI에 넘어가지 않는다. |
| 마을 사건 | 싱글에서 파티당 한 명만 받는 [특수 인카운터](TOWNS.md#마을별-특수-인카운터)는 협동에서 방문당 각자 한 번씩 자기 캐릭터로 선택할 수 있다. 여러 명이 같은 전직·제약을 선택해도 된다. [붉은 실](TOWNS.md#12-벚꽃-마을)은 두 소유자가 같은 쌍에 모두 동의한 뒤에만 확정하고 저장한다. 한 명의 제안은 재접속 때 유지하고, 철회하거나 상대가 AI로 바뀌면 무효로 한다. |
| 개인 가방 | 장비와 소지품 목록은 소유자 연결에만 복제. 본인이 착용하지 않은 장비를 다른 생존 아군에게 즉시 전달 가능 |
| PvP 약탈 | [약탈 대상](GAME.md#4-장비)에서 서버가 참가자별로 서로 다른 장비를 최대 3종씩 독립 추첨한다. 각자 하나를 선택하며 다른 참가자와 후보·선택이 겹쳐도 각자 별도 사본을 받는다. |
| 마을 Run 부활 | [싱글과 동일](GAME.md#1-run). 마을 복귀·도착 때마다 사망자를 포함한 전원이 최대 HP·MP로 회복하며 목숨 유지. 목숨 3개는 파티가 공유하고 전멸 시 1개로 전원 HP·MP를 채우며, 세 번째 전멸에 Run 종료 |
| 개발용 10전투 경로 | HP와 사망을 유지하며 소모품 사용·부활은 본인만 할 수 있다. |
| 마을 재개 후 출발 | Host가 시계를 재개해도 미복귀 인간이 남아 있으면 시간 만료·전원 준비·퀘스트 투표 결과에 따른 출발을 보류한다. 복귀하거나 Host가 AI 전환을 확정해야 한다. |
| 복구 지점 | 오토배틀은 전투 시작, 수동 라운드는 마지막 저장 계획·Ready 경계 |
| MMR(목표) | Run 종료 시 현재 Human에게만 반영 |
| Run 간 이월 | MMR만 반영. 성장·골드·장비·스킬·소모품은 이월하지 않음 |

- 대기 중에도 재접속과 Host의 재개·AI 전환 결정은 허용한다. 게임을 재개하는 것만으로는 Host·참가자·조작권이 바뀌지 않는다. AI 전환을 확정하면 원래 소유권은 유지하고 해당 참가자를 인간 투표·출발 준비 대상에서 제외한다.
- Listen Host의 연결이 끊겨 서버가 종료되면 마지막 확정 기록으로 새 서버를 여는 [명시적 재개](#7-관리-v4-재개와-lease)를 따른다. Host를 자동 승계하지 않는다.
- 기존 실행이 살아 있으면 다른 참가자가 같은 기록을 획득할 수 없다. 파일 복사나 계정 입력을 승계 승인으로 쓰지 않는다.
- 구매·판매 RPC는 캐릭터 ID·상품(또는 사본) ID만 받고 서버가 연결에서 계정을 조회해 Human 참여와 소유권을 검증한다. 서버가 단계·잔액·Revision을 확인하고 거래 결과를 한 번에 저장한다. 클라이언트는 응답 GUID와 복제 Revision을 확인한 뒤 거래 잠금을 푼다.
- 협동 마을 Run에서는 서버가 캐릭터별 진열을 검증한다. AI 거래는 서버에서 해당 캐릭터의 AI 전환 여부를 확인한 뒤 인간과 같은 거래 규칙을 적용한다.
- `ValidateNewRunRoster`(`InitializeIdentifiedRun`·`CreateManagedRun` 공통): 새 협동 생성 시 참가자마다 한 캐릭터만 허용한다.
- 전달·폐기는 서버에서 소유권과 장비 버전, 대상 사본을 검사한다. 양쪽 가방과 착용 상태를 함께 저장한 뒤 수신자에게만 알린다. [AI의 전달 장비 처리](GAME.md#5-마을과-상점)는 단독 플레이와 같다.
- 화면 분할과 온라인 재접속 시 표·준비 유지 여부는 [협동 마을 Run의 미결정 사항](TODO.md#제안-65--협동-마을-run)을 따른다.

## 3 식별자와 저장 버전

영속 DTO에 Actor·Controller·Ability 인스턴스·실행 핸들을 저장하지 않는다.

| 식별자 | 수명과 의미 |
|---|---|
| `RunId` | Run 전체. 재개 후에도 유지 |
| `FRunAccountId` | 공급자와 불투명 Subject. 표시명·PIE PlayerId·접속 순서가 아님 |
| `JoinOrdinal` | 최초 합류 번호. 승계 순서 결정 |
| `CharacterId` / `OwnerAccountId` | 원래 캐릭터와 소유자. 이전하지 않음 |
| `HostAccountId` / `HostEpoch` | 현재 Host와 실행 세대. 관리 재개 시 epoch 증가 |
| `AttemptId` | 전투 저장 묶음. schema 3의 Ready 경계 갱신은 같은 값 |
| 체크포인트 `Revision` | 저장 성공마다 증가. `RoundNumber`·`PlanRevision`과 구분 |
| 저장소 stamp | RunId·저장소 revision·HostEpoch·SessionId |
| Runtime ID | CombatId·RoundNumber·PlanRevision·서버 유닛 ID. Run 영속 ID와 구분 |

| 저장 계층 | 마을 Run에서 쓰는 값 |
|---|---|
| Opponent Snapshot | schema 1, 카탈로그와 일치하는 ContentVersion |
| Run SaveGame v2 | 일반 Run의 전투 밖 진행과 식별/소유권 |
| Run SaveGame v4 | 관리 진행·Human 목록·lease·Ready 경계. LocalDevelopment 참가자 2~4명 |
| Run SaveGame v5 | 일반 Run의 CombatCheckpoint schema 3 Ready 경계 |
| Identity schema 2 | 최초 참가 번호 1~N은 고유하고 연속적이다. |
| CombatCheckpoint schema 3 | Actor 없는 양 팀 유닛 값·라운드/수정 번호·스킬/대상·Ready·차감 전 자원 |
| EncounterProgress schema 3 | 마을 방문·퀘스트 복귀·상점 진행 상태(`TownSchemaVersion`) |
| TargetRun schema 1 | 편성·성장·보상·로컬 Snapshot과 마을 목록. 경로 노드 수는 `(10 + 목숨으로 넘긴 PvP 패배 수) × 2`다. 건너뛴 PvE도 경로에 포함한다. |
| GoldReward schema 2 / 3 / 4 | 2는 전리품 생성 불가 시 대체 무기 3택1, 3은 전리품 1~2개 전부, 4는 약탈 1~3개 중 1개. 협동은 캐릭터별로 `PersonalStates`에 저장한다. |
| Recovery schema 3 | 소모품 없이 회복 서비스만 사용(`ServiceSchemaVersion`) |

**무기 스킬 획득 버전 1**

- 서버가 사본 GUID·등급·확정 스킬·생성 버전과 저장된 후보/태그 조건·소유권을 검증한다. 새 사본의 등급은 저장된 `CatalogRarityTag`와 일치해야 한다.
- Client는 장착 사본 인덱스·슬롯·Revision만 요청하며 스킬이나 등급을 지정하지 않는다.
- 생성 결과와 규칙을 Run에 저장해 구매·재장착·Continue로 재추첨하지 않는다. `SchemaVersion=1`·`BalanceVersion=1`·사본의 `SkillBalanceVersion/GrantedSkillBalances`는 서버가 확정한 값이다.
- 등급 확률은 `FRunItemShopState.RarityProbabilities` 스키마 1로 고정한다.
- 개별 장비 GUID·등급의 Snapshot 공개와 경쟁 서버 검증은 미구현이다.

**저장 처리**

- 협동 마을 Run에서는 투표 결과를 먼저 저장하고 출발하며, 그 사이 중단되면 저장한 결과로 이어서 출발한다. 퀘스트 승리 후에는 마을 복귀와 15초가 더해진 잔여 시간을 함께 저장해 재개 시 재추첨·중복 지급을 막는다.
- 협동 약탈은 전투·캐릭터별로 후보와 수령 기록을 저장한다. 다른 사람의 선택으로 내 후보가 줄지 않으며 재개해도 다시 뽑거나 같은 보상을 두 번 받지 않는다.
- 식별 Run 초기화는 첫 저장과 상태 공개를 `CommitSaveCandidate`로 묶는다. 저장 실패는 생성 실패다.
- 인카운터 선택·상점 퇴장은 저장한 뒤 공개하고 실패하면 이전 상태로 되돌린다. 관리 Run은 `EncounterChoice`·`Shop`도 전투 밖 재개를 허용한다.
- `DungeonState` 계획은 읽기 전용 GameState 뷰로 복제하며 클라이언트는 추첨하지 않는다.
- 스킬·클래스 동작 계약을 변경할 때 콘텐츠 버전도 검토한다.

## 4 서버 실행과 화면

| 구성 | 책임 |
|---|---|
| GameMode / Encounter | 서버 Arena·파티·참가자·Run 시작/종료, Host 진행 권한 |
| RunState / GameState | 영속 진행·관리 lease, 읽기 전용 진행/결과 뷰 |
| CombatManager / RoundCoordinator | 전투 등록·계획·준비·시각표·이동·공격·결과 |
| CombatActionAuthority | 캐릭터 소유권·연결·SessionId/lease·Human/AI 검증 |
| CombatRoundPlayerController | 소유 연결의 Reliable 계획/준비 RPC, 서버 응답·복제 대기 |
| Unit / Projectile | 서버 HP·위치·사망·피격체/투사체와 복제 표현 |

- `AssignRunParticipant`는 신뢰 C++가 서버 연결에 계정을 배정한다. 계정 입력·표시 이름으로 소유권을 주장할 수 없다.
- 일반 협동은 원래 참가자 전원, 관리 Run은 승인된 현재 Human 전원이 필요하다.
- 오토배틀은 계획·준비 요청을 거절하고 전원을 서버 AI로 행동시키며 MP는 스킬 사용 시 차감한다. 아래 계획·Ready 규칙은 라운드 계획 방식에 적용한다.
- 계획 요청은 CombatId·RoundNumber·PlanRevision·UnitId·SkillId·대상 유닛 ID 또는 지면의 월드 좌표를 전달한다. 피해량·시각은 서버 데이터에서 결정한다.
- 이전 라운드, 낡은 수정 번호, 해결 중 편집, 대체 연결의 요청은 거절한다.
- 계획 변경은 해당 소유자의 Ready만 해제한다. [저장과 비용 차감](#6-준비-완료-경계와-파일-저장)은 서버가 처리한다.
- 서버는 0.01초 단위로 실행하며 이동·사거리·충돌은 월드 좌표로 판정한다. 피해·사망·잔여 공격 종료는 같은 예정 시각에도 서버 순서대로 확정해 복제한다. Client의 프레임·충돌 통지·애니메이션 알림은 결과를 확정하지 않는다. 같은 계획으로 다시 실행해도 물리 충돌까지 같은 결과를 보장하지 않는다.

## 5 Async PvP 상대 Snapshot

`UPartySnapshotSaveGame`에 `FPartySnapshot`을 담아 SaveGame API로 저장한다(동기 I/O). 실시간 상대 접속 없이 상대 빌드 하나로 Encounter를 만든다.

- 상대 빌드와 실행 중인 전투의 계획·명령은 분리한다. Snapshot에는 ID·표시 이름·직업·능력치·스킬·장비·배치·버전과 외형·스킬 우선순위·마을 효과·전투 시작 골드를 담는다. 착용 효과 계산에는 각 멤버의 0 이상인 출발 잔액을 쓴다.
- 카탈로그가 고정 ID를 신뢰된 Enemy 클래스/스킬로 해석한다. 임의 클래스 경로는 실행하지 않는다.
- 1~4명, FormationSlot 0~3, 스킬 1개 이상(상한 없음). ID·배치·스킬 중복과 별칭 중복을 거절한다.
- `ResolveSkills`는 `RunRecoveryRules::IsConsumable`로 `Item.Consumable` 태그 스킬을 거절한다.
- 검증 상한: HP 1,000,000, 최대 MP 10,000, 스킬 MP 비용·SubAP 100, 이동 범위 32.
- EquipmentIds는 아이템 카탈로그 ID를 파티원과 같은 규칙으로 착용하고 없는 ID는 건너뛴다. TacticsId는 빈 값만 지원한다. HP 0은 저장 가능하나 Encounter에서는 거절한다.
- 게시 상대는 `FormationSlot`에 대응하는 `Arena.EnemyCoords`에 배치한다. 로컬 복제 상대는 같은 아군을 여러 번 복제해도 각자 다른 슬롯에 배치한다.
- 실패하면 오류와 함께 준비를 정리하며 PvE 적으로 대체하지 않는다. 잘못된 저장/로드는 기존 파일을 보존한다.
- 상대에게 무작위 장비나 회복약을 지급하지 않는다. 개별 GAS 효과와 전술 전체를 게시·복원하는 기능은 미구현이다.

**Run의 회차별 상대 배정 (로컬)**

- 회차는 Run의 몇 번째 PvP인지(1부터)다. 진 PvP로 늘어난 구간(11번째 이후)은 10회차로 매칭한다.
- Run 생성 시 매칭 규칙과 Run 평점을 `FRunPvpMatchState`에 고정한다. 평점을 매기는 싱글플레이는 로컬 프로필 평점을 쓴다.
- 성문에서 Snapshot 전투로 출발하거나 퀘스트를 건너뛸 때 `RunPvpMatch::Assign`이 `MatchOpponent`의 후보 추첨 결과를 받는다. 추첨에는 Run 시드와 회차를 쓰며 이미 만난 Snapshot ID는 제외한다.
- 적격 후보가 없으면 [생존 아군 복제 규칙](GAME.md#1-run)으로 상대 4명을 채운다. 아군과 게시 상대의 인원은 그대로 유지한다.
- 출발과 함께 상대를 `PvpMatch.Rounds`에 저장한다. 미리보기·전투·체크포인트·이어하기는 같은 상대를 쓴다. 배정에 실패하면 출발을 거절한다.
- `URunStateSubsystem::SetLocalSnapshotCandidates`로 넣은 로컬 후보 목록은 저장하지 않는다.
- 게시 상대가 생기기 전까지 일반 플레이의 후보는 [더미 유저 표](../DataCatalogs/PVP_DUMMIES.csv)다. 회차 1~10마다 20명씩 200명이며 파티는 4명이다. 11회차부터는 10회차 더미를 쓴다. 기본 저장 슬롯(`ProjectA_Run`)에서만 쓰고 분리한 저장 슬롯은 복제 상대와 싸운다.
- 더미 평점은 Run 평점 + 표의 차이(±240, 최저 시작 평점)다. 능력치는 직업 기본값 + PvE 승리 수만큼의 성장 + 장비 보너스이며 현재 HP는 최대 HP의 비율이다.
- 표를 읽지 못하면 경고를 남기고 복제 상대를 쓴다. 표는 `GeneratePvpDummies.py`로 만든다.
- 회차 결과(`GetPvpRoundResult`: 미정·승·패)는 따로 저장하지 않고 진행 기록(넘긴 패배·Run 종료)에서 읽는다.
- 저장 검증: 회차 수 = 끝난 PvP 수(출발했으면 +1), 회차 값 일치, 게시 Snapshot 중복 없음. 치를 회차는 카탈로그·Run이 고정한 콘텐츠로 생성 가능해야 하고 끝난 회차는 형태만 확인한다.

**로컬 MMR·계급 (서버 검증 없음)**

- 기본 저장 슬롯의 싱글플레이 Run만 로컬 프로필 `ProjectA_PlayerRating`에 평점, 최근 정산 Run 32개, 마지막 정산의 전후 평점을 저장한다.
- 판마다 `K × (결과 − 기대 승률)`을 Run 시작 평점 기준으로 계산해 합한 뒤 한 번 반올림한다. 기대 승률은 `1 / (1 + 10^((상대 − 내 평점) / 400))`이다. 우리 파티로 편성한 상대의 평점은 내 Run 평점과 같다.
- 반영: Run이 결정될 때(Run을 끝낸 전멸, 10번째 승리의 결과) 한 번 정산한다. Run ID로 중복 반영을 막는다. 결과가 정해지기 전에 포기·중단한 Run은 반영하지 않는다.
- 정산 대기: Run 종료 저장에 Run ID와 변동량을 함께 남기고 프로필에 반영되면 지운다. 반영에 실패하면 이어하기, 메인 메뉴 진입, 새 게임, 결과가 정해진 Run의 항복에서 다시 시도한다. 반영될 때까지 새 게임과 그 항복을 거절하고 이유를 표시한다.
- 계급: 아이언·브론즈·실버·골드·플래티넘·다이아(각 V~I 5등급)·전설. 전설은 등급 대신 등수로 나누며 등수 집계는 미구현이다.
- 메인 메뉴는 로컬 프로필의 현재 MMR·계급을 조회한다. 로컬 이름이나 Steam 개발 연결의 닉네임은 표시용이며 계정 식별·저장 소유권·평점 정산에 쓰지 않는다.
- 정산이 끝난 최종 결과창에 누적 PvP 승패·정산 전후 MMR·실제 변동량·계급을 표시한다. 전멸 전 승리와 부활한 PvP 패배를 포함하며 PvE 전멸은 PvP 패배로 세지 않는다.
- 프로젝트 설정 `ProjectA Player Rating`의 시작 평점은 아이언 V 하한이자 평점 하한이다. 임시값은 시작 1000, K 32, 단계당 500점(아이언 1000 ~ 전설 4000)이다.
- 프로필 파일이 손상되면 덮어쓰지 않고 새 Run 시작과 정산을 거절한다.

**상대 선정 API (로컬 개발, `MatchOpponent`만 기본 Run 연결)**

- `UPartySnapshotSelectionLibrary::SelectOpponent`: 진행 단계·콘텐츠 버전·GameplayTagQuery와 생존/배치/스킬 검증을 통과한 후보 중 가중치 1로 추첨한다. 중복 Snapshot ID는 거절한다. 실패 시 출력·난수 상태를 보존한다.
- `LoadAndSelectOpponent`: `FPartySnapshotSlotCandidate`(슬롯 ID·진행 단계·태그)를 받아 조건에 맞는 파일만 읽는다. 누락·손상이면 실패하며 후보를 빼고 다시 추첨하지 않는다. 원본 슬롯은 쓰지 않는다.
- `UPartySnapshotSelectionLibrary::MatchOpponent`는 같은 회차·콘텐츠 버전·태그 조건의 후보를 평점 차이 밴드 가중치로 추첨해 결과만 반환한다. 제외 ID(이미 만난 상대·자기 게시물)와 마지막 밴드 밖 후보는 뽑지 않는다. 적격 후보가 없으면 난수를 쓰지 않는다. 적격 후보의 ID가 중복되면 출력·난수 상태를 보존하고 거절한다.
- 프로젝트 설정 `ProjectA Snapshot Matching`의 임시 가중치는 평점 차이 100·200·400 이하에 각각 1·0.5·0.25다.
- 호출자가 준 진행·태그·평점은 인증된 게시 정보가 아니다.

**온라인(제안 12 선택 1, 미구현)**

- 지원 범위의 생존 상대·저장 HP·스킬·배치를 회차·평점과 함께 게시하고, 같은 콘텐츠 버전·회차의 태그 조건 후보 중 평점 밴드 가중치로 추첨한다.
- 게시·매칭의 미결정 사항은 [온라인 서비스](TODO.md#온라인계정무료-조건-준비-후)에 모은다.

## 6 준비 완료 경계와 파일 저장

- 저장 시점: Map·Result·EncounterChoice·Shop·종료 결과, 첫·다음 라운드 Planning, 준비 완료·수정·취소.
- 오토배틀은 전투 시작 경계만 저장한다. 강제 종료 후 처음부터 다시 진행하며 진행 중인 시전·투사체를 임의 시점으로 복원하지 않는다. 아래 Ready 규칙은 수동 라운드에 적용한다.
- 서버가 저장 성공을 확인한 뒤 Ready를 공개한다. 실패하면 이전 파일·계획·준비를 유지하고 전투를 시작하지 않는다.
- 수동 라운드는 양 팀 유닛·자원·배치·계획과 Ready를 비용 차감 전에 저장한다. 전원 준비 후 Ready Phase가 끝날 때 MP를 한 번 차감한다. 강제 종료 후에는 마지막 저장 경계에서 다시 실행한다.
- 회복 서비스 구매는 서비스 revision으로 중복 요청을 거절한다.
- 전투 체크포인트는 일반 Continue에서 v5, 관리 Resume에서 v4의 schema 3을 복구한다.
- 승패와 Continue는 저장 성공 뒤 공개한다.
- 파일 쓰기: USaveGame 직렬화 → 같은 디렉터리 임시 파일 flush·바이트 검사 → Win64 파일 교체. 기존 파일을 먼저 지우지 않는다. 로컬 어댑터는 온라인 정본 권위를 보장하지 않는다.

## 7 관리 v4 재개와 lease

- 같은 PC에서 개발 창마다 서로 다른 `-GameUserSettingsINI=<절대 경로>`와 `-ProjectAManagedCoop`을 사용한다. 재실행 때 같은 설정 경로와 옆의 `.party`, `Saved/ManagedCoop` 프로필을 유지한다. SteamDev와 Shipping에서는 켜지지 않는다.
- 메인 메뉴의 파티 저장에서 자신의 미완료 마을 Run과 참가 번호를 확인한다. 재개할 인간 중 최초 참가 번호가 가장 낮은 사람이 방을 열고 나머지는 같은 저장에 참가한다. AI 전환은 재확인하며 이미 AI인 캐릭터는 돌아오지 않는다.

- `FRunParticipationData.HumanParticipants`가 현재 Human인 원래 소유자를 전투 밖에도 보존한다. 목록에 없는 원래 캐릭터는 AI다. 사망만으로 목록을 바꾸지 않는다.

| API | 계약 |
|---|---|
| `ConfigureLocalDevelopmentCaller` | 신뢰 C++가 Development 계정·namespace 주입. 같은 GameInstance에서 변경 불가 |
| `CreateManagedRun` | Host 1번·epoch 1·원래 2~4명 전원 Human. 기록·lease 생성 성공 뒤 적용 |
| `ReadManagedRun` | 최신 본문/stamp 조회. 권한·현재 Run을 바꾸지 않음 |
| `ResumeManagedRun` | 닫힌 실행·최신 stamp·Human 부분집합·번호순 Host 검증 후 새 본문/세대/lease 획득 |
| `ConfirmManagedResumeStarted` | Gameplay 복구 성공 뒤 pending 해제. 실패하면 유지 |
| `BeginManagedMenuTravel` | 같은 SessionId·WorldContext의 TravelFailure 감시 |
| `CloseManagedRun` | 전투/콜백 중단 후 lease·활성 상태 해제 |

- 로컬 저장소는 같은 PC의 공유 경로에서 배타적인 OS 파일 핸들을 유지하고, 별도 트랜잭션 잠금으로 읽기·stamp 비교·본문 교체를 직렬화한다.
- Create/Acquire/Commit 실패는 기존 기록·lease를 유지한다. 충돌 후 일반 SaveSlot으로 우회하지 않는다.
- 프로세스가 종료되어도 Host는 자동으로 바뀌지 않는다. 명시적 Resume에서만 새 epoch·SessionId를 만든다.
- 현재 Human이 Host 한 명이면 Standalone으로 복구한다. Listen Server는 현재 Human 전원이 배정될 때까지 멈추며 자동 AI 전환하지 않는다.
- pending 중에는 Human 명령·노드·Continue를 막는다.
- 정상 종료 순서: `ShutdownGameplay → CloseManagedRun`.
- Authority는 관리 실행 여부를 `Reset` 후에도 유지하고 lease·Identity·Host·SessionId를 재검사한다.
- 이 저장소는 같은 PC 개발용이며 중앙 저장·계정 인증·네트워크 장애 판정이 아니다.

## 8 메뉴와 아군 AI

- 일반 이어하기는 단일 참가자 LocalDevelopment Run의 비전투 상태 또는 [전투 체크포인트](#6-준비-완료-경계와-파일-저장)를 복구한다. 클릭 시 본문을 다시 검증한다. 협동·계정 서비스·관리 Run은 일반 이어하기로 열지 않는다.
- 새 싱글은 목표 Run의 첫 마을 방문(`EncounterChoice` 단계)으로 진입한다. `-ProjectAPrototypeRun`(비 Shipping/Test)은 개발용 10전투 경로를 쓴다.
- 관리 패널은 신뢰 개발 경로가 호출자·재개 대상을 설정했을 때만 표시한다. 메뉴 이동 실패는 확정 Host/AI 기록을 되돌리지 않고 lease를 해제해 재시도를 허용한다.
- 로컬 개발 협동은 새 비관리 Listen 방을 만들고 참가자별 캐릭터 한 명만 만든다. 주소 참가는 소유자 인증이 아니다.
- [오토배틀 AI](GAME.md#3-전투오토배틀)와 별개로 수동 라운드에서는 RoundCoordinator가 인간 초안 전에 적·ServerAI 아군의 명령을 한 번 고정한다. 가까운 적과 단일 공격을 고른다.
- 온라인 로그인·관리 저장 검색·수동 협동 재개 UI는 미구현이다.

## 9 Steam·PlayFab와 남은 서비스 정책

- 기준: Steam + PlayFab, 전투 연결은 Unreal Listen Server·Steam P2P/SDR. 운영비 회피가 조건이다.
- 전투 서버를 임대하지 않아도 공동 Run 저장·승계 승인·결과 검증·MMR의 비용과 권위는 별도다.
- Steam Cloud는 같은 사용자의 PC 간 동기화이며 참가자 간 단일 최신 Run을 확정하지 않는다. Steam Leaderboards는 전투 정당성을 검증하지 않는다.
- publisher key·Web API Key·Secret Key를 Listen Host 클라이언트·저장소·Git·채팅에 넣지 않는다.
- 개발 무료 한도를 영구 무료 운영으로 보지 않는다. 유료 리소스·과금 전환을 임의로 켜지 않는다.
- 로그인 성공·표시명·PIE ID·Client Verified 플래그는 서버 인증 증거가 아니다. 서버가 검증한 티켓 계정을 연결에 대응한다.
- 온라인 실패를 Development 계정이나 로컬 저장 성공으로 대체하지 않는다.
- 참고: [Steam 인증](https://partner.steamgames.com/doc/features/auth?l=english), [Steam Cloud](https://partner.steamgames.com/doc/features/cloud?l=english), [PlayFab 개발 모드](https://learn.microsoft.com/en-us/gaming/playfab/pricing/development-mode).

| 제안 | 채택 방향 | 미정 |
|---|---|---|
| 11 정본 저장 | PlayFab을 쓰는 신뢰 서비스가 Run 본문·소유권·revision/epoch·lease를 함께 승인. 정확한 이전 revision/epoch의 한 갱신만 승인 | 조건부 갱신·무료 범위 |
| 13 MMR | 공격 Run의 PvP 승패를 합산해 파티 공통 변동량을 현재 Human에게 한 번 적용. Snapshot 방어는 통계만. 로컬 계산식·계급은 5절 | [평점 정책](TODO.md#온라인계정무료-조건-준비-후)·이탈 악용 방지 |
| 14 결과 검증 | 서비스가 확정 명령·시드·콘텐츠 버전·판정 입력을 저장하고 전투 종료 후 재검증 | 재현 가능한 판정 범위·실패/이탈 처리 |

- 같은 요청 ID·같은 본문은 기존 결과를 조회하고, 같은 ID·다른 본문은 거절한다. 전투 Attempt 결과와 MMR은 각각 한 번만 반영한다.
- 로컬 전투의 물리 판정까지 결정성이 확보된 것으로 보지 않는다.

## 10 서비스 준비

Steam 480 개발 연결과 친구 초대에 서로 다른 계정의 PC 2대가 필요하다. PlayFab Title은 미준비다.

### 10-1 비용과 준비 순서

1. [PlayFab Game Manager](https://developer.playfab.com/)에서 Studio와 Title(`ProjectA-Dev` 등)을 만들고 Title ID와 서비스 모드를 확인한다. [시작 안내](https://learn.microsoft.com/en-us/xbox/playfab/live-service-management/gamemanager/quickstart)
2. 무료 모드와 사용량 조건을 확인한다. [Foundation 온보딩](https://learn.microsoft.com/en-us/xbox/playfab/get-started/foundation-onboarding)은 Xbox 출시 계획 등을 전제하므로 자격을 추정하지 않는다. 유료 전환만 보이면 비용을 확인한 뒤 방향을 정한다.
3. 개발 연결은 공유 테스트 ID `480`을 쓴다([Epic App ID 안내](https://dev.epicgames.com/documentation/en-us/unreal-engine/online-subsystem-steam-interface-in-unreal-engine), [SpaceWar 예제](https://partner.steamgames.com/doc/sdk/api/example)). 출시는 자체 App ID가 필요하다.
4. 자체 ID는 [Steamworks 온보딩](https://partner.steamgames.com/doc/gettingstarted/onboarding)을 사용자가 진행한다. [Steam Direct 수수료](https://partner.steamgames.com/doc/gettingstarted/appfee)는 앱당 USD 100 상당이다.
5. App ID·Title이 준비되면 PlayFab의 Steam 연동에 앱 ID와 Web API Key를 연결한다. Steam 티켓 로그인은 [공식 API](https://learn.microsoft.com/en-us/xbox/playfab/api-references/c/pfauthentication/functions/pfauthenticationloginwithsteamasync)를 따른다. CustomID 로그인이나 로그인 성공을 결과 검증으로 대신하지 않는다.

### 10-2 로컬 엔진 점검과 다음 구현

| 대상 | 현재 설정 |
|---|---|
| 프로젝트 | `ProjectA.uproject`·Build.cs에 OnlineSubsystemSteam/SteamSockets를 Win64·비 Shipping/Test로 명시. PlayFab은 비활성 |
| 기본 실행 | `Config/DefaultEngine.ini`의 Steam `bEnabled=false` |
| 개발 옵션 | `Config/Custom/SteamDev/DefaultEngine.ini`가 Steam·480·SteamAuth·SteamSockets 설정. `-CustomConfig=SteamDev -ProjectASteamDev`로 활성화 |
| P2P transport | `/Script/SteamSockets.SteamSocketsNetDriver`를 기본·fallback으로 요구 |
| IP 전용 경로 | `SocketSubsystemSteamIP`는 NAT punchthrough를 제공하지 않음. SteamSockets와 구분 |
| PlayFab | 엔진의 `PlayFabParty` 플러그인은 기본 비활성. SDK 도입 시 UE 5.9 지원 버전을 먼저 고정 |
| 관리 저장 | `FLocalRunAuthorityStore`는 같은 PC 파일/OS lease만 지원. Steam 계정 ID만으로 온라인 관리 Run으로 승격하지 않음 |

- `USteamDevelopmentSubsystem`: 세션 생성·검색·참가·종료와 친구 초대 수락. 2~4명, `PROJECTA_ROOM` 표식·빌드 ID·lobby 설정을 검사하고 서버가 친구 관계를 확인한다. 방은 `Core/Town`을 `ProjectASteamCoop` 옵션으로 연다. Run 생성과 자리 배정은 `ADevelopmentCoopLobby`와 `AGameplayGameModeBase`가 맡는다.
- 친구 전용 로비는 `ReadFriendsList(InGamePlayers)` 후 친구마다 `FindFriendSession`을 순차 호출해 찾는다. 요청 번호로 오래되거나 중복된 완료를 거절한다.
- 인증은 공식 `FOnlineAuthUtilsSteam::OnAuthenticationResultDelegate`의 성공 판정만 인정하고 기본 인증 실패 추방을 유지한다. Steam 로그인·UniqueNetId 문자열은 인증 완료가 아니다. [SteamAuth 계약](https://dev.epicgames.com/documentation/en-us/unreal-engine/online-subsystem-steam-interface-in-unreal-engine#steam-online-authentication)
- 서버는 SteamSockets가 알려 준 상대 Steam ID와 로그인 ID가 같고 인증에 성공한 연결에만 계정을 배정한다. 15초 안에 확인되지 않으면 내보낸다. 전원 확인과 준비가 끝나야 시작한다.
- Run 신원은 `AccountProvider`·`Steam`·SteamID64이며 저장은 방장 PC의 `ProjectA_SteamCoop_<RunId>`다.
- 시작 전에 나간 자리는 비워 다른 친구를 받는다. 시작 후 마을에서 끊긴 원래 계정은 방이 열려 있는 동안 자기 자리로 돌아온다. 전투 중 끊기거나 방장이 종료하면 이어 갈 수 없다.
- 실패는 명시적 실패로 남기며 Development 계정으로 치환하지 않는다.

## 11 개발 실행 참조

프로젝트 루트 PowerShell 기준이다.

```powershell
$editor = "$env:USERPROFILE/Epic Games/UE_5.9/Engine/Binaries/Win64/UnrealEditor.exe"
$editorCmd = "$env:USERPROFILE/Epic Games/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
$project = "$PWD/ProjectA.uproject"
& $editorCmd $project -run=pythonscript -EnablePlugins=PythonScriptPlugin "-script=$PWD/Source/ProjectAEditor/Scripts/ConfigureSnapshotContent.py" -unattended -nullrhi -nop4
& $editor $project -ProjectAPrototypeRun -ProjectAOpponentSnapshot=SampleOpponent
```

- 샘플 생성은 로컬 에셋·저장을 쓰므로 최초 준비 때만 실행한다. 샘플은 `SampleOpponentV1`: Archer 1명(`SampleArcher`)·최대/현재 HP 100·SubAP 1·이동 1·배치 0·DefaultAttack이며, 기존 슬롯이 있으면 덮어쓰지 않는다.
- SlotId는 영문·숫자·밑줄 1~64자, 저장 이름은 `ProjectA_Opponent_<SlotId>`. 샘플 `.sav`는 Git·패키지에 넣지 않는다.
- Snapshot Run은 `ProjectA_SnapshotRun_<SlotId>`, PvE는 `ProjectA_Run`. `-ProjectASaveSlot=...`이 우선한다.
- 이 명령은 개발 프로토타입이다. 기본 메뉴의 목표 Run은 Run 본문에 고정된 로컬 Snapshot을 쓴다.

Steam 협동(Steam 친구인 서로 다른 계정·PC 2대에서 각각 실행):

```powershell
& $editor $project /Game/User_JeHoon/LEVEL/Core/MainMenu -game -CustomConfig=SteamDev -ProjectASteamDev -windowed -ResX=1280 -ResY=720
```

- 멀티플레이 화면에서 방장이 방을 만들고 친구는 검색 또는 초대로 참가한다. 전원이 준비하면 방장이 시작한다.
- 일반 작업에서는 두 옵션을 뺀다.

소유권·저장·lease 자동화(PIE·실제 네트워크 접속 시험이 아니다):

```powershell
& $editorCmd $project -unattended -nop4 -RenderOffscreen -nosound '-ExecCmds=Automation RunTests ProjectA.Run.Managed+ProjectA.Checkpoint+ProjectA.RunAuthority+ProjectA.Coop.+ProjectA.Run.Coop.' '-TestExit=Automation Test Queue Empty'
```

| 필터/옵션 | 범위 |
|---|---|
| `ProjectA.Run.Managed` | 관리 저장·전이·호환, 번호순 재개, 단독 전환·영구 AI, 상점·회복·보상 소유권 |
| `ProjectA.Checkpoint` | 확정 경계·손상·거절, LegacyOffline 복구 |
| `ProjectA.RunAuthority` | 로컬 lease·원자 실패·기록 검증 |
| `ProjectA.Coop.PartyAI.ControlAndOwnership` | 조작 모드와 소유권 |
| `ProjectA.Run.Coop.` | 마을 개인 상점·전리품·투표·체류 만료·중단과 재개·AI 동료 |
| `ProjectA.RunAuthority.ProcessProbe` | 선택 실행. `-T14AuthorityProbe=Holder\|BusyReader\|ResumeReader`, 공통 `-T14AuthorityNamespace`·`-T14AuthorityRunId`·`-T14AuthorityProbeId` |
| `ProjectA.Persistence.ProcessRestart` | 별도 프로세스 이어하기. 옵션은 [Scripts README](../Source/ProjectAEditor/Scripts/README.md) |

- Listen Server PIE에서 `ProjectA.RunRoundPIE.{1,2,4}Players`는 전투·상점·개인 보상·재로드·Host 진행 권한을, `ProjectA.CoopTownPIE`는 2인 마을 협동을, `ProjectA.SteamCoopLobbyPIE`는 Steam 계정의 자리 배정·시작·재입장 규칙을 Steam 접속 없이 검사한다.
