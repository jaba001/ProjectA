# 외부 에셋 복원 목록

- 외부 팩은 받은 그대로 원본 경로에서 참조한다. Git은 `Content/User_JeHoon`과 3절의 덮어쓰기 파일만 추적한다.
- 새 PC에서는 이 문서를 기준으로 복원한다. 구입처·버전의 빈 칸은 사용자가 채운다.

## 1 복원 순서

1. UE 5.9를 설치하고 2절의 팩을 Fab·Epic 런처에서 **같은 폴더 이름**으로 프로젝트 `Content/`에 추가한다.
2. `git clone` 또는 `git pull`을 실행해 3절의 덮어쓰기 파일을 팩 원본 위에 복원한다.
3. [README](../README.md#빌드)의 빌드 명령으로 컴파일한 뒤 에디터를 연다. 참조 오류가 나면 2절의 "참조"가 0이 아닌 팩부터 확인한다.

- Paragon 애니메이션은 따로 받지 않는다. 임포트 결과는 Git이 추적하는 `Content/User_JeHoon/Assets/ParagonAnimationsRetargetedToManny`에 있다. 원본 FBX 폴더(`Content/ParagonAnimationsRetargetedToManny`, 약 10GB)는 재임포트할 때만 필요하다.

## 2 외부 팩

마을 전용 몬스터는 아래 Fab 팩도 프로젝트에 추가한다. 메시와 애니메이션은 원본 폴더를 직접 참조한다.

| 원본 폴더 | Fab 팩 | 몬스터 |
| --- | --- | --- |
| `PackOfTreeEnts` | [Pack of Tree Ents](https://www.fab.com/listings/51547bf5-5b85-4c71-8b1c-0dd20a19c3f8) | 세계수의 수호목 |
| `FourEvilDragonsHP` | [Four Evil Dragons HP](https://www.fab.com/listings/d156922e-0e05-4251-baa7-ad0deb74fe12) | 악몽의 용 |
| `Vampyr` | [Vampire](https://www.fab.com/listings/e0b436c8-b80a-4d44-b2a9-c67323681a96) | 흡혈귀 군주 |
| `StoneGolem` | [Armored Stone Golem](https://www.fab.com/listings/e40713f0-ebea-4f4d-ad9b-b577db4432d5) | 철갑 석상 수호자 |

### 외부 팩 사용 현황

- 수치는 마지막 측정 값이다. 팩을 바꾼 뒤에는 [4절](#4-다시-측정하기)대로 다시 측정한다.
- 참조: `User_JeHoon`의 uasset/umap 중 해당 팩 경로를 포함한 파일 수.
- 코드: Source·Config·DataCatalogs에서 해당 경로를 언급한 파일 수.
- 0/0인 팩은 현재 미사용으로 보이며 정리 여부는 사용자가 판단한다.

| 폴더 | 크기(MB) | 참조 | 코드 | 구입처·버전 |
| --- | ---: | ---: | ---: | --- |
| Characters | 125 | 50 | 15 | UE 템플릿(Manny) |
| Skeleton_Guard | 318 | 45 | 7 | |
| Orasot_Bundle | 989 | 44 | 2 | |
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
| Fantastic_Dungeon_Pack | 817 | 2 | 3 | |
| stylized_dark_witch_fbx__extracted | 179 | 2 | 1 | 외부 FBX 추출본(3절 파일 추적) |
| Weapon_Pack | 1175 | 1 | 8 | |
| ROG_Modular_Armor | 6190 | 57 | 12 | 플레이어 의상과 애니메이션용 몸체 |
| CitySampleCrowd | 6204 | 1 | 3 | Epic Games · City Sample Crowds · 얼굴·헤어·수염·손 |
| DemonicUI | 297 | 0 | 2 | 코드에서 직접 참조(공통 UI 테마) |
| MageStaff_FreeWeapons | 1 | 0 | 8 | 사용 파일 전체를 Git이 추적 |
| PurePoly | 2 | 0 | 6 | |
| TopDown | 1 | 0 | 5 | UE 템플릿 |
| CR | 5 | 0 | 3 | |
| Adventures_Pack | 3148 | 0 | 4 | |
| LevelPrototyping | 3 | 0 | 2 | UE 템플릿 |
| Cursor | 0 | 0 | 1 | |
| InfinityBladeWeapons | 215 | 0 | 0 | Epic 무료 |
| CraftResourcesIcons | 56 | 0 | 0 | |
| ParagonAnimationsRetargetedToManny | 10149 | 0 | 0 | 재임포트할 때만 필요 |
| Environment | 550 | 1 | 1 | Epic 무료 Cropout 5.3 샘플의 `Content/Environment`(마을 건물·나무). `Blueprint/Core/Extras/RT_GrassMove`도 함께 복사 |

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
