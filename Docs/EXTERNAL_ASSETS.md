# 외부 에셋 복원 목록

- 외부 팩은 받은 그대로 원본 경로에서 참조한다. Git은 `Content/User_JeHoon`과 3절의 덮어쓰기 파일만 추적한다.
- 새 PC에서는 이 문서를 기준으로 복원한다. 구입처·버전의 빈 칸은 사용자가 채운다.

## 1 복원 순서

1. UE 5.9를 설치하고 2절의 팩을 Fab·Epic 런처에서 **같은 폴더 이름**으로 프로젝트 `Content/`에 추가한다.
2. `git clone` 또는 `git pull`을 실행해 3절의 덮어쓰기 파일을 팩 원본 위에 복원한다.
3. [README](../README.md#빌드)의 빌드 명령으로 컴파일한 뒤 에디터를 연다. 참조 오류가 나면 2절의 "참조"가 0이 아닌 팩부터 확인한다.

- Manny용 Paragon 애니메이션은 Git에서 `Content/User_JeHoon/Assets/ParagonAnimationsRetargetedToManny`로 복원한다. 원본 FBX 폴더(`Content/ParagonAnimationsRetargetedToManny`, 약 10GB)는 재임포트할 때만 필요하다.
- 몬스터는 2절 표의 Paragon 원본 팩 19개에서 메시와 애니메이션을 직접 참조한다. Minions와 캐릭터 팩 18개를 모두 설치한다.

## 2 외부 팩

- 몬스터별 원본 메시와 프로젝트용 Blueprint 경로는 [몬스터 에셋 목록](Monsters/MONSTER_ASSETS.csv)을 참고한다.
- `Goblin`과 함께 제공되는 `Demo`는 고블린의 Epic 스켈레톤 메시가 참조한다.
- `Orc`는 Fab에서 별도 프로젝트로 만든다. 에디터의 이주(Migrate)로 `/Game/Orc/Mesh/SK_Orc_red`와 `/Game/Orc/Animations`의 `axe_IDLE1_1`·`axe_walk1`·`axe_run`·`axe_crit1` 및 의존 에셋을 ProjectA의 `Content/`로 가져온다.
- `ASC Teuthisan`은 Fab에서 별도 프로젝트로 만든다. 에디터의 이주(Migrate)로 `/Game/Characters/Teuthisan/Rig/SKM_Teuthisan_rig_v001`과 의존 에셋을 ProjectA의 `Content/`로 가져온다. 표에서 `Characters/Teuthisan`은 UE 템플릿 `Characters`와 따로 집계한다.
- 네온 시티의 건물과 호버 차량은 `/Game/Modular_Sci_Fi`, 연구소 설비는 `/Game/SciFiWorld`, 자기부상열차와 환기구는 `/Game/TokyoStylizedEnvironment`에서 불러온다.
- 네온 시티의 기계 사냥개와 쌍날 기계 황소는 각각 `/Game/SciFi_Dog`와 `/Game/SciFi_Beast06`의 원본 메시와 대기 애니메이션을 사용한다.
- 백야 정거장(`Town_WhiteOrbit`)은 `/Game/Modular_Sci_Fi`의 건물 모듈·식생·호버 차량·가로 시설, `/Game/SciFiWorld`의 바닥·화면 벽·연구 설비, `/Game/SciFi_Dog`의 기계견을 사용한다.
- 세계수 마을(`Town_WorldTree`)은 Natural Foliage를 `/Game/NaturePackage`에 설치한다. MedievalVillage 별도 프로젝트의 `/Game/MedievalVillage/Meshes`에서 아래 메시와 의존 에셋을 Unreal 이주(Migrate)로 ProjectA의 `Content/`에 가져온다.
  - `Structure`의 `SM_Floor_2mx2m_001`, `Props`의 `SM_Decorative_Stone_001`~`003`
  - `Structure_Components`의 `SM_wall_3mx3m_001`, `SM_Roof_M_001`, `SM_Chimney_Inclined_001`, `SM_Pole_001`, `SM_Window_003`, `SM_Door_Exterior_001_new`, `SM_Door_Exterior_Frame_001`, `SM_Fence_H_01`
- 사막 오아시스(`Town_DesertOasis`)와 기사단 요새(`Town_KnightFortress`)의 광장은 각각 `/Game/Bazaar_Meshingun`과 `/Game/Medieval_Environment`의 원본 메시로 조립한다. 사막 오아시스의 바위·풀·물과 두 마을의 지형 텍스처도 `/Game/Medieval_Environment/Real_Landscape`를 쓴다.
- 황금밀밭 마을(`Town_WheatField`)의 광장은 위 MedievalVillage 메시와 `/Game/Medieval_Environment`·`/Game/NaturePackage`(밀·꽃)·`/Game/Bazaar_Meshingun`(소품), 빙하 마을(`Town_Glacier`)의 광장은 `/Game/InfinityBladeIceLands`의 원본 메시로 조립한다. 두 마을의 지형 텍스처는 `/Game/Medieval_Environment/Real_Landscape`를 쓴다.
- 온천 마을(`Town_HotSpring`)의 광장은 `/Game/ModularJAP`(가옥·담장·석등)와 `/Game/InfinityBladeIceLands`(바위·소나무·절벽), 피오르 항구(`Town_PirateHarbor`)의 광장은 `/Game/PolyPixel/MedievalDocks`(가옥·부두·배·등대)와 `/Game/NaturePackage`(침엽수)의 원본 메시로 조립한다. 바닥돌·물·지형 텍스처는 `/Game/Medieval_Environment`, 항구의 차양 천과 등은 `/Game/Bazaar_Meshingun`을 쓴다.
- 용암 마을(`Town_Lava`)의 광장은 `/Game/Medieval_Environment`(성벽·탑·가옥, 검은 자식 재질)와 `/Game/Nanite_Env_Bundle_1`(화산·용암), 드워프 광산(`Town_DwarfMine`)의 광장은 `/Game/Dwarven_city`(가옥·열주·석상·화로), 버섯 마을(`Town_Mushroom`)의 광장은 `/Game/DeepElderCaves`(거대 버섯·암벽·석등·자연 아치)의 원본 메시로 조립한다.
- 마녀 마을(`Town_Witch`)과 석호 수상마을(`Town_WaterCity`)의 광장은 `/Game/LakeTown`(목조 가옥·차양·잔교, 눈을 끈 자식 재질), 오크 부족(`Town_OrcTribe`)의 광장은 `/Game/ModularLostRuinKit`(석벽·망루·말뚝 울타리), 소금호수(`Town_SaltLake`)의 광장은 `/Game/ModularTemplePlaza`(흰 벽·돔·원형 신전), 고블린 고물상(`Town_GoblinJunk`)의 광장은 `/Game/ShantyTown`(골함석·판자 가옥), 대나무 마을(`Town_Bamboo`)의 광장은 `/Game/ModularJAP`(가옥·담장)·`/Game/Kobo_Nature`(대나무, 녹색 자식 재질)·`/Game/Traditional_Chinese_Style_Park`(석상·향로), 뱀파이어 영지(`Town_Vampire`)의 광장은 `/Game/Abandoned_Cathedral`(성당 문·벽·묘비·종탑), 달빛 석상 유적(`Town_Moonlight`)의 광장은 `/Game/TemplesOfCambodia`(사원 문·탑·석상)의 원본 메시로 조립한다.
- 용 사원(`Town_DragonBones`)의 광장은 `/Game/Dragon_Rise`(용 석상·왕좌·회랑)와 `/Game/DragonCave`(석판·기둥·용), 마법학교(`Town_MagicSchool`)의 광장은 `/Game/Gothic_Cathedral`(성당 벽·첨탑·분수, 밝은 자식 재질), 거인 마을(`Town_Giant`)의 광장은 `/Game/AncientTempleRuins`(신전 벽·지붕·거대 석상·밀림), 벚꽃 마을(`Town_CherryBlossom`)의 광장은 `/Game/Asian_town`(가옥·성벽·벚나무·다리), 도적의 뒷골목(`Town_ThiefAlley`)의 광장은 `/Game/Singapore_Canal`(가옥·석축·등불)과 `/Game/Asian_town`(배·다리), 투기장(`Town_Colosseum`)의 광장은 `/Game/Arena`(경기장 벽·관중석·차양)와 `/Game/City_of_Brass_Props`(항아리)의 원본 메시로 조립한다.
- 유랑 상단(`Town_Caravan`)의 광장은 `/Game/SkyTown`(차양·천막)과 `/Game/Asian_town`(수레), 왕도(`Town_Capital`)의 광장은 `/Game/PalaceHall`(기둥·석상)과 `/Game/ModularTemplePlaza`(벽·지붕), 공중섬 마을(`Town_SkyIsland`)의 광장은 `/Game/SkyTown`(가옥·종탑), 거미 마을(`Town_Spider`)의 광장은 `/Game/Village`(통나무집)와 `/Game/FantasyInterior01`(거미줄), 보물상자 마을(`Town_TreasureChest`)의 광장은 `/Game/DeepElderCaves`(상자)와 `/Game/ModularLostRuinKit`(보물), 해골 마을(`Town_Skeleton`)의 광장은 `/Game/Dungeon_Modular_V1`(납골당 석조), 신성 마을(`Town_Sanctuary`)의 광장은 `/Game/ModularTemplePlaza`(신전)와 `/Game/PalaceHall`(석상)의 원본 메시로 조립한다. 서커스와 야시장(`Town_Circus`)의 천막은 직접 구운 `SM_CircusTent`에 `/Game/Bazaar_Meshingun` 천 질감을 입히고 `/Game/SkyTown` 깃발·수레로 꾸민다.
- 해골 마을(`Town_Skeleton`)의 광장은 `/Game/Necropolis`(납골당·영묘·묘비), 해저 왕국(`Town_Atlantis`)의 광장은 `/Game/Atlantis_Ruins`(신전 벽·볼트·석상·산호), 무법자 마을(`Town_Outlaw`)의 광장은 `/Game/Wild_West`(목조 건물·절벽·비행선), 디젤펑크 도시(`Town_Steam`)의 광장은 `/Game/dieselpunk`(공장·굴뚝·탱크·전차)의 원본 메시로 조립한다. 바닥·지형 재질과 문장, 반복 재생용 `Town/Audio`의 Sound Cue만 새로 만든다.
- 수정 마을(`Town_Crystal`)의 광장은 `/Game/InfinityBladeIceLands`·`/Game/__GroundAttackVFX`(수정)와 `/Game/Dungeon_Modular_V1`(석조), 마탑(`Town_MageTower`)의 광장은 `/Game/MagicianLabatory`(서가·회랑·궁륭·천구의, 책은 낱권을 책장 단위로 구운 `SM_MageTowerBooks0`~`2`), 심연 마을(`Town_Abyss`)의 광장은 `/Game/DeepElderCaves`(석벽)·`/Game/DragonCave`(첨석)와 `/Game/Kraken`, 시간의 마을(`Town_Clockwork`)의 광장은 `/Game/Medieval_Environment`(공방)과 `/Game/SkyTown`(종탑), `/Game/PalaceHall`(황동 재질), 축제 마을(`Town_Festival`)의 광장은 `/Game/MedievalVillage`(가옥)와 `/Game/SkyTown`(차양·깃발)의 원본 메시로 조립한다.
- 위 마을의 전투장(`Arena_<이름>`)은 같은 마을 레벨에서 만들어 같은 팩을 쓴다. 네온 시티 전투장은 전용 배치를 쓴다.

### 외부 팩 사용 현황

- 수치는 마지막 측정 값이다. 팩을 바꾼 뒤에는 [4절](#4-다시-측정하기)대로 다시 측정한다.
- 참조: `User_JeHoon`의 uasset/umap 중 해당 팩 경로를 포함한 파일 수.
- 코드: Source·Config·DataCatalogs에서 해당 경로를 언급한 파일 수.
- 0/0은 직접 참조를 찾지 못한 경우다. 다른 팩의 의존 에셋은 별도로 확인한다.

| 폴더 | 크기(MB) | 참조 | 코드 | 구입처·버전 |
| --- | ---: | ---: | ---: | --- |
| Characters | 125 | 75 | 16 | UE 템플릿(Manny) |
| Characters/Teuthisan | 785 | 7 | 1 | [ASC Teuthisan](https://www.fab.com/listings/932b69b8-cc42-4586-be9b-d327d8195736) |
| Skeleton_Guard | 318 | 18 | 6 | [Skeleton Guard (Modular)](https://www.fab.com/listings/e6d40511-9e66-4fd9-be1c-7032099c0d75) |
| Orasot_Bundle | 989 | 108 | 2 | |
| GKnight | 196 | 33 | 4 | |
| StylizedCreaturesBundle | 661 | 26 | 2 | |
| InfinityBladeIceLands | 1877 | 22 | 2 | Epic 무료 |
| Fantasy_Pack | 541 | 22 | 3 | |
| ProjectileHitVFX | 313 | 15 | 4 | |
| __GroundAttackVFX | 217 | 15 | 5 | |
| TurnBasedStrategyRPGTemplate | 50 | 15 | 0 | |
| Primitive_Characters_Pack | 2871 | 13 | 6 | |
| __AoeVFX | 275 | 12 | 5 | |
| _LevelUpSpawn | 186 | 11 | 5 | |
| Dungeon_Modular_V1 | 3307 | 5 | 3 | |
| ___LinkChainVFX | 147 | 5 | 4 | |
| SlashHitVFX | 154 | 4 | 6 | |
| Kobo_Nature | 631 | 4 | 1 | |
| Assassin | 1057 | 20 | 9 | [Dary Palasky · Assassin](https://www.fab.com/listings/c12ff2cb-2548-4b5a-bca6-7f52f7a85ce6) · 검은 그림자 의상과 골목 암살자 |
| BossyEnemy | 32 | 2 | 1 | |
| Fantastic_Dungeon_Pack | 817 | 76 | 8 | |
| stylized_dark_witch_fbx__extracted | 179 | 2 | 1 | 외부 FBX 추출본(3절 파일 추적) |
| Weapon_Pack | 1175 | 47 | 7 | |
| ROG_Modular_Armor | 6190 | 58 | 14 | 플레이어 의상과 애니메이션용 몸체 |
| CitySampleCrowd | 6204 | 43 | 3 | Epic Games · City Sample Crowds · 얼굴·헤어·수염·손·맨팔 피부 재질 |
| DemonicUI | 297 | 0 | 2 | 코드에서 직접 참조(공통 UI 테마) |
| MageStaff_FreeWeapons | 1 | 0 | 8 | 사용 파일 전체를 Git이 추적 |
| PurePoly | 2 | 44 | 5 | |
| TopDown | 1 | 0 | 5 | UE 템플릿 |
| CR | 5 | 0 | 3 | |
| Adventures_Pack | 3148 | 0 | 4 | |
| LevelPrototyping | 3 | 0 | 2 | UE 템플릿 |
| Cursor | 0 | 0 | 1 | |
| InfinityBladeWeapons | 215 | 0 | 0 | Epic 무료 |
| CraftResourcesIcons | 56 | 0 | 0 | |
| ParagonAnimationsRetargetedToManny | 10149 | 0 | 0 | 재임포트할 때만 필요 |
| Modular_Sci_Fi | 5036 | 2 | 2 | [Modular Sci-Fi Village](https://www.fab.com/listings/19a89859-a7aa-4b53-a62c-a1d95c3b6e3b) |
| SciFiWorld | 914 | 3 | 2 | [Sci-Fi Creatures Research Lab](https://www.fab.com/listings/c2494db5-55d2-4e35-9c57-540d0f2cf455) |
| TokyoStylizedEnvironment | 607 | 2 | 1 | 자기부상열차·환기구 |
| Medieval_Environment | 3558 | 10 | 6 | Fab · Medieval Castle Modular Vol 1 |
| Bazaar_Meshingun | 4972 | 5 | 2 | Fab · The Bazaar |
| SkyTown | 6050 | 9 | 7 | Fab · Sky Town |
| PalaceHall | 1973 | 9 | 3 | Fab · Palace Hall |
| Village | 7028 | 2 | 2 | Fab · Village |
| FantasyInterior01 | 3392 | 2 | 1 | Fab · Fantasy Interior |
| MagicianLabatory | 6939 | 7 | 1 | [Magician's Library Environment and VFX Pack](https://www.fab.com/listings/25a46fa5-1f75-44e0-806c-026cfc1d45f8) |
| DragonCave | 5050 | 1 | 1 | Fab · Dragon Cave |
| Gothic_Cathedral | 7830 | 25 | 1 | Fab · Gothic Cathedral |
| AncientTempleRuins | 2805 | 4 | 4 | Fab · Ancient Temple Ruins |
| Asian_town | 1018 | 4 | 4 | Fab · Asian Town |
| Singapore_Canal | 2134 | 1 | 1 | Fab · Singapore Canal |
| Arena | 2714 | 2 | 2 | Fab · Arena |
| City_of_Brass_Props | 472 | 2 | 2 | Fab · City of Brass Props |
| LakeTown | 1628 | 9 | 2 | Fab · Lake Town |
| ModularLostRuinKit | 1344 | 10 | 8 | Fab · Modular Lost Ruins Kit |
| ModularTemplePlaza | 5288 | 1 | 1 | Fab · Modular Temple Plaza |
| ShantyTown | 2375 | 3 | 3 | Fab · Shanty Town |
| TemplesOfCambodia | 7852 | 1 | 1 | Fab · Temples of Cambodia |
| Abandoned_Cathedral | 7228 | 2 | 1 | Fab · Abandoned Cathedral |
| Traditional_Chinese_Style_Park | 21234 | 1 | 1 | Fab · Traditional Chinese Style Park |
| DeepElderCaves | 3009 | 17 | 2 | Fab · Deep Elder Caves |
| Dwarven_city | 1597 | 4 | 2 | Fab · Dwarven City |
| Nanite_Env_Bundle_1 | 12416 | 2 | 1 | Fab · Nanite Environment(VolcanicEnvironment) |
| ModularJAP | 1015 | 3 | 1 | Fab · Modular Japanese Architecture |
| PolyPixel | 2400 | 2 | 1 | Fab · Medieval Docks |
| Environment | 550 | 1 | 1 | Epic 무료 Cropout 5.3 샘플의 `Content/Environment`(마을 건물·나무). `Blueprint/Core/Extras/RT_GrassMove`도 함께 복사 |
| AfricanAnimalsPack | 615 | 26 | 1 | [AFRICAN ANIMALS PACK](https://www.fab.com/listings/9d73ed2e-7917-4afe-9f89-e68420e6b1b7) |
| Ancient_Golem | 187 | 5 | 1 | [Ancient Golem](https://www.fab.com/listings/211cded8-631a-4d3f-ad1f-e94e09cfa8e6) |
| AnimalVarietyPack | 494 | 8 | 1 | [ANIMAL VARIETY PACK](https://www.fab.com/listings/2dd7964c-a601-4264-a53d-465dcae1644c) |
| CityofBrass_Enemies | 309 | 28 | 1 | [City of Brass: Enemies](https://www.fab.com/listings/396e34fb-2ac1-45f9-858b-836fdd3e3892) |
| Demo | 53 | 0 | 0 | `Goblin` 팩의 공용 스켈레톤과 예제 |
| Dark_Knight | 480 | 14 | 1 | |
| FuturisticWarrior | 462 | 4 | 1 | |
| ForestAnimalsPack | 520 | 28 | 1 | [FOREST ANIMALS PACK](https://www.fab.com/listings/7097a489-67e6-47f7-a85d-55ad2674277a) |
| FourEvilDragonsHP | 150 | 16 | 1 | [Four Evil Dragons HP](https://www.fab.com/listings/d156922e-0e05-4251-baa7-ad0deb74fe12) |
| FourEvilDragonsPBR | 313 | 17 | 1 | [Dragon for Boss Monster : PBR](https://www.fab.com/listings/6c4bd321-0263-44fe-a3d9-82599eeee12c) |
| Goblin | 690 | 6 | 1 | [Goblin warrior. Modular](https://www.fab.com/listings/0c7313ce-2bf8-4987-848b-6b38dbc38ee5) |
| InfinityBladeAdversaries | 479 | 171 | 2 | [Infinity Blade: Adversaries](https://www.fab.com/listings/dbe6441f-a676-4948-a784-6393c2230271) |
| Kraken | 343 | 4 | 1 | [Kraken](https://www.fab.com/listings/6c03486a-a6fe-4c81-b699-f0c533ebf87d) |
| LittleDragons | 346 | 4 | 1 | [Little Dragons Tiger](https://www.fab.com/listings/a41b614a-f2b7-44e7-b3a5-c18b2eb3776e) |
| Lizardman_Berserker | 522 | 5 | 1 | [Lizardman Berserker](https://www.fab.com/listings/19b4b76a-d473-4e0c-82b4-0ca67dcb56f5) |
| Megaspikan | 425 | 8 | 1 | [SCI FI: MEGASPIKAN](https://www.fab.com/listings/a4e97f05-2d19-4f2a-b839-40e5af3c0bc7) |
| Monster | 330 | 6 | 1 | [Monster](https://www.fab.com/listings/6fc1668f-c5d9-4146-8da1-ee3d7f958026) |
| Orc | 142 | 6 | 1 | [Orc warrior axe and shield.](https://www.fab.com/listings/b02e780e-1078-4766-ad1f-cbd1c556800c) |
| PackOfTreeEnts | 1106 | 16 | 1 | [Pack of Tree Ents](https://www.fab.com/listings/51547bf5-5b85-4c71-8b1c-0dd20a19c3f8) |
| ParagonBoris | 1331 | 4 | 1 | [Paragon: Boris](https://www.fab.com/listings/2e32cbb8-b415-4c39-962f-a687c64263bd) |
| ParagonCrunch | 2041 | 4 | 1 | [Paragon: Crunch](https://www.fab.com/listings/c23ee3a7-4a73-4a83-9061-30b682d269f8) |
| ParagonFengMao | 2750 | 11 | 1 | Paragon: Feng Mao |
| ParagonGRIMexe | 2078 | 5 | 1 | [Paragon: GRIM.exe](https://www.fab.com/listings/75578197-6f11-4839-8b9f-88009839e1eb) |
| ParagonGreystone | 2161 | 13 | 1 | Paragon: Greystone |
| ParagonGrux | 2967 | 5 | 1 | [Paragon: Grux](https://www.fab.com/listings/8c4bac2c-f7f7-4632-a644-47f4e104f5d8) |
| ParagonHowitzer | 1997 | 6 | 2 | [Paragon: Howitzer](https://www.fab.com/listings/7397dd8d-2e47-4e68-9e9d-a10c6fa0a9c7) |
| ParagonIggyScorch | 3357 | 5 | 1 | [Paragon: Iggy & Scorch](https://www.fab.com/listings/67570f6d-3290-4482-819d-b18853bd8307) |
| ParagonKhaimera | 2126 | 15 | 1 | Paragon: Khaimera |
| ParagonMinions | 4869 | 47 | 2 | [Paragon: Minions](https://www.fab.com/listings/039ea035-9360-4e76-ad06-5d3a92da6f65) |
| ParagonNarbash | 2691 | 11 | 1 | Paragon: Narbash |
| ParagonRampage | 3324 | 5 | 2 | [Paragon: Rampage](https://www.fab.com/listings/0807cf74-08fd-4a33-8c8d-f33c9439fb1f) |
| ParagonRevenant | 1677 | 4 | 1 | [Paragon: Revenant](https://www.fab.com/listings/a5f05f30-d6bd-48b4-9b41-5f3012c7e95d) |
| ParagonRiktor | 1472 | 5 | 1 | [Paragon: Riktor](https://www.fab.com/listings/edaa6546-f31e-4894-9ee9-0600829e0fff) |
| ParagonSevarog | 1382 | 5 | 1 | [Paragon: Sevarog](https://www.fab.com/listings/a4882b5e-cfad-4830-a3dd-46a6c31a79b2) |
| ParagonShinbi | 915 | 5 | 1 | Paragon: Shinbi |
| ParagonSteel | 2171 | 15 | 1 | Paragon: Steel |
| ParagonSunWukong | 2274 | 4 | 1 | [Paragon: Wukong](https://www.fab.com/listings/27054d0c-c26e-4fe3-b6f9-fa778dfcb8b6) |
| ParagonTerra | 1979 | 9 | 1 | Paragon: Terra |
| QuadrapedCreatures | 566 | 16 | 1 | [Quadruped Fantasy Creatures](https://www.fab.com/listings/52d686b6-1180-4f26-901f-ce3c69a14767) |
| RadicalMike | 111 | 7 | 2 | [Radical Robots - Mike the Customizable Robot](https://www.fab.com/listings/c366c6f1-a0af-4083-8d16-0a08ead490c7) |
| Reptile | 71 | 5 | 1 | [Reptile](https://www.fab.com/listings/c9e334bc-3453-425a-a556-a9de07f5d4cf) |
| Robot3 | 135 | 8 | 2 | [Robot 3](https://www.fab.com/listings/82a8b003-9073-48e5-8749-fe9879c5a5b0) |
| Sabertooth | 648 | 4 | 1 | [Steampunk Mechanical Creature](https://www.fab.com/listings/3413113f-147a-4fc9-bd9f-7c543934969a) |
| SciFi_Beast06 | 396 | 5 | 2 | [SciFi Beast06 Bull](https://www.fab.com/listings/126120a3-996e-4dc3-94f1-6550f0adac03) |
| SciFi_Dog | 226 | 6 | 3 | [Sci-Fi Dog](https://www.fab.com/listings/377bc711-2e99-4889-a3df-5d6ad82cd62f) |
| SKnight_modular | 1080 | 15 | 2 | [Skeleton Knight Modular](https://www.fab.com/listings/fc3a309a-a3eb-46de-bebe-dcb40dc31e48) |
| Stone_Golem | 141 | 5 | 1 | [Stone Golem](https://www.fab.com/listings/89b16c3a-47ea-486e-ac09-bc2237af93f9) |
| StoneGolem | 899 | 4 | 1 | [Armored Stone Golem - Dark Fantasy Boss](https://www.fab.com/listings/e40713f0-ebea-4f4d-ad9b-b577db4432d5) |
| UndeadPack | 321 | 24 | 1 | [Undead Pack](https://www.fab.com/listings/c25845ff-9f3f-49f8-a846-583ac91ca534) |
| Vampyr | 497 | 4 | 1 | [Vampire](https://www.fab.com/listings/e0b436c8-b80a-4d44-b2a9-c67323681a96) |
| Werewolf | 427 | 4 | 1 | ["Werewolf" - Mythical Creature](https://www.fab.com/listings/94218420-4a38-41a6-8e4f-f6eefa1defa1) |
| Whisper | 100 | 4 | 1 | [Whisper](https://www.fab.com/listings/bdddda7a-e1c0-41ff-b9ac-329648e68a69) |
| Wood_Monster | 572 | 6 | 1 | [Wood Monster](https://www.fab.com/listings/c123025e-bf13-4f87-8fc9-40cf1eafedab) |

## 3 Git이 추적하는 덮어쓰기 파일

팩 원본 위에 Git의 프로젝트 수정본(스켈레톤 호환·리타깃용)이 덮어쓰인다.

- `Assassin/Mesh/SK_Assassin_Skeleton`
- `GKnight/Meshes/SK_GothicKnight_Skeleton`
- `Primitive_Characters_Pack/Demoscene_UE5/Mesh/SKM_Manny_Skeleton`
- `Skeleton_Guard/Demoscene_UE4/Mesh/UE4_Mannequin_Skeleton`
- `ROG_Modular_Armor/Characters/UE5_Mannequins/Manny/Body_parts/SK_Manny_{Arms,Head,Legs}`
- `ROG_Modular_Armor/Characters/UE5_Mannequins/{Manny/SK_Manny,Quinn/SK_Quinn,Common/SK_Mannequin}`: 플레이어 몸체의 물리 에셋·애니메이션 호환·중립 재질(`User_JeHoon/Assets/ROG_Modular_Armor/MI_RogBody_Neutral`) 설정
- `stylized_dark_witch_fbx__extracted/Stylized_Dark_Witch{,_Skeleton,_PhysicsAsset}`
- `MageStaff_FreeWeapons/` 중 사용 파일 5개

## 4 다시 측정하기

- 팩을 추가하거나 정리한 뒤 2절 표를 다시 만든다.
- 방법: `User_JeHoon`의 uasset/umap에서 `/Game/<폴더>/` 문자열을 검색해 파일 수를 센다.
- 바이너리 검색이므로 소프트 참조나 이름 일부가 겹치는 경우 오차가 있다.
