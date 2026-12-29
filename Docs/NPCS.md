# NPC 목록

**[NPC 교체 컨셉아트 415점](NPC_CONCEPTS.md)** · 사진 아래 **원화**를 누르면 해당 자리의 그림이 열린다.

[주민 사진](GAME.md#5-마을과-상점)은 40개 마을 361장(인간 247명, 그 밖 114명)이다. 사진 목록에는 [등장 중지](TOWNS.md#마을-목록) 마을도 포함한다.

- [주민 번호](NPC_CONCEPTS.md#마을-찾기)는 퀘스트 담당자(0), 장비 상인(1~4·6~7), 특수 인카운터 담당자 또는 배경 주민(5), 여관 주인 또는 온천 안내인(8), 황금밀밭 촌장(9) 순이다.
- 사진은 게임 안 마을에서 각 주민의 카메라로 찍은 모습이다.
- 칸 아래 ID는 [TownResidents.py](../Source/ProjectAEditor/Scripts/TownResidents.py)의 `ROSTERS` 값이다. 조립형 인간은 [TownHumanResidents.py](../Source/ProjectAEditor/Scripts/TownHumanResidents.py)에서 외형을 조합하고 단일 전신 모델은 `CAST`에서 지정한다.

마을: [황금밀밭 마을](#황금밀밭-마을) · [버섯 마을](#버섯-마을) · [세계수 마을](#세계수-마을) · [벚꽃 마을](#벚꽃-마을) · [대나무 마을](#대나무-마을) · [온천 마을](#온천-마을) · [용암 마을](#용암-마을) · [사막 오아시스](#사막-오아시스) · [빙하 마을](#빙하-마을) · [소금호수 마을](#소금호수-마을) · [드워프 광산](#드워프-광산) · [고블린 고물상](#고블린-고물상) · [오크 부족](#오크-부족) · [해골 마을](#해골-마을) · [거인 마을](#거인-마을) · [마녀 마을](#마녀-마을) · [수정 마을](#수정-마을) · [마법학교 마을](#마법학교-마을) · [시간의 마을](#시간의-마을) · [달빛 석상 유적](#달빛-석상-유적) · [뱀파이어 영지](#뱀파이어-영지) · [거미 마을](#거미-마을) · [심연 마을](#심연-마을) · [용 사원](#용-사원) · [피오르 항구](#피오르-항구) · [석호 수상마을](#석호-수상마을) · [기사단 요새](#기사단-요새) · [유랑 상단](#유랑-상단) · [도적의 뒷골목](#도적의-뒷골목) · [축제 마을](#축제-마을) · [왕도](#왕도) · [공중섬 마을](#공중섬-마을) · [거대한 책 속 마을](#거대한-책-속-마을) · [보물상자 마을](#보물상자-마을) · [투기장](#투기장) · [서커스와 야시장](#서커스와-야시장) · [신성 마을](#신성-마을) · [마탑](#마탑) · [네온 시티](#네온-시티) · [백야 정거장](#백야-정거장) · **[NPC 후보](#npc-후보)**

## NPC 후보

새로 들어온 팩에서 고른 외형이며 아직 마을에 배치하지 않았다. 이름과 그림 아래 자리는 제안이다. [출전 몬스터](MONSTERS.md)로 쓰는 외형도 나중에 NPC로 겸용할 수 있다.

### 바다·무법자

`Pirate`, `Bandit` 팩. 사진에 총을 뺀 도적 외형을 썼다.

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![해적 선장](Images/Npcs/Candidates/Pirate_SKM_Pirate_Full_01.jpg)<br>**해적 선장**<br>피오르 항구 퀘스트 담당자 | ![해적 갑판장](Images/Npcs/Candidates/Pirate_SKM_Pirate_Full_02.jpg)<br>**해적 갑판장**<br>피오르 항구 무기 상인 | ![해적 선원](Images/Npcs/Candidates/Pirate_SKM_Pirate_Full_03.jpg)<br>**해적 선원**<br>석호 수상마을 장갑 상인 | ![황야의 도적](Images/Npcs/Candidates/Bandit_BanditNoGun.jpg)<br>**황야의 도적**<br>유랑 상단 신발 상인 | ![복면 도적](Images/Npcs/Candidates/Bandit_BanditMaskUpNoGun.jpg)<br>**복면 도적**<br>도적의 뒷골목 퀘스트 담당자 |

### 용병

`QuangPhan` 팩의 현대풍 복장 6벌이다.

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![용병 LP287 B](Images/Npcs/Candidates/QuangPhan_SK_LP287_MercB.jpg)<br>**용병 LP287 B**<br>네온 시티 무기 상인 | ![용병 LP287 C](Images/Npcs/Candidates/QuangPhan_SK_LP287_MercC.jpg)<br>**용병 LP287 C**<br>네온 시티 갑옷 상인 | ![용병 LP287 D](Images/Npcs/Candidates/QuangPhan_SK_LP287_MercD.jpg)<br>**용병 LP287 D**<br>네온 시티 여관 주인 | ![용병 PP801 B](Images/Npcs/Candidates/QuangPhan_SK_PP801_MercB.jpg)<br>**용병 PP801 B**<br>백야 정거장 무기 상인 | ![용병 PP801 C](Images/Npcs/Candidates/QuangPhan_SK_PP801_MercC.jpg)<br>**용병 PP801 C**<br>백야 정거장 장갑 상인 |
| ![용병 PP801 D](Images/Npcs/Candidates/QuangPhan_SK_PP801_MercD.jpg)<br>**용병 PP801 D**<br>네온 시티 신발 상인 |  |  |  |  |

### 오로라

`ParagonAurora` 팩. 모두 검을 든 외형이다.

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![오로라](Images/Npcs/Candidates/Aurora_Aurora.jpg)<br>**오로라**<br>빙하 마을 퀘스트 담당자 | ![모피 망토 오로라](Images/Npcs/Candidates/Aurora_Aurora_FrozenHearth.jpg)<br>**모피 망토 오로라**<br>빙하 마을 갑옷 상인 | ![빙하 여제 오로라](Images/Npcs/Candidates/Aurora_Aurora_GlacialEmpress.jpg)<br>**빙하 여제 오로라**<br>빙하 마을 특수 인물 | ![월광석 오로라](Images/Npcs/Candidates/Aurora_Aurora_MoonCrystal.jpg)<br>**월광석 오로라**<br>수정 마을 퀘스트 담당자 | ![봄맞이 오로라](Images/Npcs/Candidates/Aurora_Aurora_SpringCeremony.jpg)<br>**봄맞이 오로라**<br>벚꽃 마을 액세서리 상인 |

### 페이

`ParagonFey` 팩의 날개 달린 요정이다. 떠 있는 자세라 진열대 높이 조정이 필요하다.

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![페이](Images/Npcs/Candidates/Fey_Fey_GDC.jpg)<br>**페이**<br>세계수 마을 퀘스트 담당자 | ![가을지기 페이](Images/Npcs/Candidates/Fey_Fey_AutumnKeeper.jpg)<br>**가을지기 페이**<br>버섯 마을 광장 주민 | ![서리꽃 페이](Images/Npcs/Candidates/Fey_Fey_Frostbloom.jpg)<br>**서리꽃 페이**<br>빙하 마을 광장 주민 | ![밤그늘 페이](Images/Npcs/Candidates/Fey_Fey_Nightshade.jpg)<br>**밤그늘 페이**<br>마녀 마을 광장 주민 | ![오팔 페이](Images/Npcs/Candidates/Fey_Fey_Opaline.jpg)<br>**오팔 페이**<br>세계수 마을 액세서리 상인 |

### 신비·인

`ParagonShinbi`, `ParagonYin` 팩.

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![신비](Images/Npcs/Candidates/Shinbi_Shinbi.jpg)<br>**신비**<br>서커스와 야시장 퀘스트 담당자 | ![왕조 신비](Images/Npcs/Candidates/Shinbi_ShinbiDynasty.jpg)<br>**왕조 신비**<br>축제 마을 액세서리 상인 | ![비취 신비](Images/Npcs/Candidates/Shinbi_ShinbiJade.jpg)<br>**비취 신비**<br>대나무 마을 무기 상인 | ![인](Images/Npcs/Candidates/Yin_Yin.jpg)<br>**인**<br>대나무 마을 퀘스트 담당자 | ![묘실 여신 인](Images/Npcs/Candidates/Yin_Yin_CryptGoddess.jpg)<br>**묘실 여신 인**<br>사막 오아시스 퀘스트 담당자 |
| ![바람 장갑 인](Images/Npcs/Candidates/Yin_Yin_WindGauntlet.jpg)<br>**바람 장갑 인**<br>벚꽃 마을 장갑 상인 |  |  |  |  |

### 세라스

`ParagonSerath` 팩. 날개를 펴면 폭이 커서 상점보다 광장에 어울린다.

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![세라스](Images/Npcs/Candidates/Serath_Serath.jpg)<br>**세라스**<br>신성 마을 퀘스트 담당자 | ![서리 세라스](Images/Npcs/Candidates/Serath_SerathFrost.jpg)<br>**서리 세라스**<br>공중섬 마을 퀘스트 담당자 | ![미래 세라스](Images/Npcs/Candidates/Serath_Serath_Future.jpg)<br>**미래 세라스**<br>백야 정거장 특수 인물 | ![황금 세라스](Images/Npcs/Candidates/Serath_SerathGold.jpg)<br>**황금 세라스**<br>왕도 특수 인물 | ![밸런타인 세라스](Images/Npcs/Candidates/Serath_SerathValentine.jpg)<br>**밸런타인 세라스**<br>축제 마을 특수 인물 |

## 황금밀밭 마을

- 무기 상인 [전신 모델 GLB](Models/Npcs/WheatSmith.glb) · [원화](Images/Npcs/Concepts/WheatField_1.jpg). TripoSG로 생성한 검과 인물은 단일 메시이며, [제작 도구](../Source/ProjectAEditor/Scripts/BakeWheatSmith.py)가 매니 뼈대에 상점 전용 대기 동작을 연결한다.

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/WheatField_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/WheatField_0.jpg)<br>인간<br>`Stag/Barley` | ![무기 상인](Images/Npcs/WheatField_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/WheatField_1.jpg)<br>인간<br>`WheatSmith` | ![투구 상인](Images/Npcs/WheatField_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/WheatField_2.jpg)<br>인간<br>`Rowan/Mill` | ![액세서리 상인](Images/Npcs/WheatField_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/WheatField_3.jpg)<br>인간<br>`Hazel/Hay` | ![갑옷 상인](Images/Npcs/WheatField_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/WheatField_4.jpg)<br>인간<br>`Ash/Brass` |
| ![배경 주민](Images/Npcs/WheatField_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/WheatField_5.jpg)<br>인간<br>`Lily/Fern` | ![장갑 상인](Images/Npcs/WheatField_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/WheatField_6.jpg)<br>인간<br>`Rose/Cider` | ![신발 상인](Images/Npcs/WheatField_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/WheatField_7.jpg)<br>인간<br>`Ember/Rider` | ![여관 주인](Images/Npcs/WheatField_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/WheatField_8.jpg)<br>인간<br>`Laurel/Silk` | ![촌장](Images/Npcs/WheatField_9.jpg)<br>**촌장** · [원화](Images/Npcs/Concepts/WheatField_9.jpg)<br>인간<br>`Rune/Gold` |

## 버섯 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Mushroom_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Mushroom_0.jpg)<br>인간<br>`Poppy/Ribbon` | ![무기 상인](Images/Npcs/Mushroom_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Mushroom_1.jpg)<br>인간<br>`Oak/Moss` | ![투구 상인](Images/Npcs/Mushroom_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Mushroom_2.jpg)<br>인간<br>`Ash/Ranger` | ![액세서리 상인](Images/Npcs/Mushroom_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Mushroom_3.jpg)<br>인간<br>`Lily/Bloom` | ![갑옷 상인](Images/Npcs/Mushroom_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Mushroom_4.jpg)<br>인간<br>`Pine/Bark` |
| ![사건 담당자](Images/Npcs/Mushroom_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/Mushroom_5.jpg)<br>인간<br>`Ember/Fern` | ![장갑 상인](Images/Npcs/Mushroom_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Mushroom_6.jpg)<br>인간<br>`Hazel/Silk` | ![신발 상인](Images/Npcs/Mushroom_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Mushroom_7.jpg)<br>인간<br>`Rowan/Fox` | ![여관 주인](Images/Npcs/Mushroom_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Mushroom_8.jpg)<br>인간<br>`Wren/Cider` |  |

## 세계수 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/WorldTree_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/WorldTree_0.jpg)<br>인간<br>`Dove/Leaf` | ![무기 상인](Images/Npcs/WorldTree_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/WorldTree_1.jpg)<br>인간<br>`Rowan/Bark` | ![투구 상인](Images/Npcs/WorldTree_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/WorldTree_2.jpg)<br>인간<br>`Elm/Ranger` | ![액세서리 상인](Images/Npcs/WorldTree_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/WorldTree_3.jpg)<br>인간<br>`Mist/Moss` | ![갑옷 상인](Images/Npcs/WorldTree_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/WorldTree_4.jpg)<br>인간<br>`Bear/Scale` |
| ![사건 담당자](Images/Npcs/WorldTree_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/WorldTree_5.jpg)<br>인간<br>`Wren/Venom` | ![장갑 상인](Images/Npcs/WorldTree_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/WorldTree_6.jpg)<br>인간<br>`Rose/Fern` | ![신발 상인](Images/Npcs/WorldTree_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/WorldTree_7.jpg)<br>비취빛 암살자<br>`jade` | ![여관 주인](Images/Npcs/WorldTree_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/WorldTree_8.jpg)<br>인간<br>`Dawn/Hay` |  |

## 벚꽃 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/CherryBlossom_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/CherryBlossom_0.jpg)<br>인간<br>`Lily/Bloom` | ![무기 상인](Images/Npcs/CherryBlossom_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/CherryBlossom_1.jpg)<br>인간<br>`Flint/Rider` | ![투구 상인](Images/Npcs/CherryBlossom_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/CherryBlossom_2.jpg)<br>인간<br>`Rowan/Guard` | ![액세서리 상인](Images/Npcs/CherryBlossom_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/CherryBlossom_3.jpg)<br>인간<br>`Swan/Petal` | ![갑옷 상인](Images/Npcs/CherryBlossom_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/CherryBlossom_4.jpg)<br>인간<br>`Ash/Lion` |
| ![사건 담당자](Images/Npcs/CherryBlossom_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/CherryBlossom_5.jpg)<br>인간<br>`Rosefinch/Silk` | ![장갑 상인](Images/Npcs/CherryBlossom_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/CherryBlossom_6.jpg)<br>인간<br>`Wren/Fern` | ![신발 상인](Images/Npcs/CherryBlossom_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/CherryBlossom_7.jpg)<br>인간<br>`Finch/Moss` | ![여관 주인](Images/Npcs/CherryBlossom_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/CherryBlossom_8.jpg)<br>인간<br>`Olive/Gold` |  |

## 대나무 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Bamboo_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Bamboo_0.jpg)<br>인간<br>`Pine/Leaf` | ![무기 상인](Images/Npcs/Bamboo_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Bamboo_1.jpg)<br>비취빛 암살자<br>`jade` | ![투구 상인](Images/Npcs/Bamboo_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Bamboo_2.jpg)<br>인간<br>`Flint/Ranger` | ![액세서리 상인](Images/Npcs/Bamboo_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Bamboo_3.jpg)<br>인간<br>`Wren/Moss` | ![갑옷 상인](Images/Npcs/Bamboo_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Bamboo_4.jpg)<br>인간<br>`Elm/Bark` |
| ![사건 담당자](Images/Npcs/Bamboo_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/Bamboo_5.jpg)<br>인간<br>`Olive/Fern` | ![장갑 상인](Images/Npcs/Bamboo_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Bamboo_6.jpg)<br>인간<br>`Lily/Hay` | ![신발 상인](Images/Npcs/Bamboo_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Bamboo_7.jpg)<br>인간<br>`Rowan/Mill` | ![여관 주인](Images/Npcs/Bamboo_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Bamboo_8.jpg)<br>인간<br>`Rosefinch/Sail` |  |

## 온천 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/HotSpring_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/HotSpring_0.jpg)<br>인간<br>`Oak/Fur` | ![무기 상인](Images/Npcs/HotSpring_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/HotSpring_1.jpg)<br>인간<br>`Elm/Fox` | ![투구 상인](Images/Npcs/HotSpring_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/HotSpring_2.jpg)<br>인간<br>`Ash/Winter` | ![액세서리 상인](Images/Npcs/HotSpring_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/HotSpring_3.jpg)<br>인간<br>`Pearl/Mist` | ![갑옷 상인](Images/Npcs/HotSpring_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/HotSpring_4.jpg)<br>인간<br>`Hawk/Scale` |
| ![배경 주민](Images/Npcs/HotSpring_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/HotSpring_5.jpg)<br>인간<br>`Dove/Snow` | ![장갑 상인](Images/Npcs/HotSpring_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/HotSpring_6.jpg)<br>인간<br>`Wren/Hay` | ![신발 상인](Images/Npcs/HotSpring_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/HotSpring_7.jpg)<br>인간<br>`Dawn/Moss` | ![온천 안내인](Images/Npcs/HotSpring_8.jpg)<br>**온천 안내인** · [원화](Images/Npcs/Concepts/HotSpring_8.jpg)<br>인간<br>`Swan/Winter` |  |

## 용암 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Lava_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Lava_0.jpg)<br>기계 파수꾼<br>`titan` | ![무기 상인](Images/Npcs/Lava_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Lava_1.jpg)<br>인간<br>`Bear/Coal` | ![투구 상인](Images/Npcs/Lava_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Lava_2.jpg)<br>인간<br>`Hawk/Ore` | ![액세서리 상인](Images/Npcs/Lava_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Lava_3.jpg)<br>인간<br>`Ember/Brass` | ![갑옷 상인](Images/Npcs/Lava_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Lava_4.jpg)<br>드워프<br>`dwarf` |
| ![배경 주민](Images/Npcs/Lava_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/Lava_5.jpg)<br>인간<br>`Fox/Ember` | ![장갑 상인](Images/Npcs/Lava_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Lava_6.jpg)<br>인간<br>`Pine/Forge` | ![신발 상인](Images/Npcs/Lava_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Lava_7.jpg)<br>인간<br>`Ash/Iron` | ![여관 주인](Images/Npcs/Lava_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Lava_8.jpg)<br>인간<br>`Poppy/Blood` |  |

## 사막 오아시스

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/DesertOasis_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/DesertOasis_0.jpg)<br>인간<br>`Olive/Dune` | ![무기 상인](Images/Npcs/DesertOasis_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/DesertOasis_1.jpg)<br>인간<br>`Ram/Sand` | ![투구 상인](Images/Npcs/DesertOasis_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/DesertOasis_2.jpg)<br>인간<br>`Hawk/Brass` | ![액세서리 상인](Images/Npcs/DesertOasis_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/DesertOasis_3.jpg)<br>인간<br>`Lily/Sun` | ![갑옷 상인](Images/Npcs/DesertOasis_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/DesertOasis_4.jpg)<br>인간<br>`Flint/Tide` |
| ![배경 주민](Images/Npcs/DesertOasis_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/DesertOasis_5.jpg)<br>인간<br>`Kite/Pearl` | ![장갑 상인](Images/Npcs/DesertOasis_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/DesertOasis_6.jpg)<br>인간<br>`Dawn/Hay` | ![신발 상인](Images/Npcs/DesertOasis_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/DesertOasis_7.jpg)<br>인간<br>`Elm/Mill` | ![여관 주인](Images/Npcs/DesertOasis_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/DesertOasis_8.jpg)<br>모래빛 암살자<br>`sand` |  |

## 빙하 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Glacier_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Glacier_0.jpg)<br>서리 거인 주술사<br>`iceSeer` | ![무기 상인](Images/Npcs/Glacier_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Glacier_1.jpg)<br>바이킹<br>`viking` | ![투구 상인](Images/Npcs/Glacier_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Glacier_2.jpg)<br>인간<br>`Crow/Winter` | ![액세서리 상인](Images/Npcs/Glacier_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Glacier_3.jpg)<br>인간<br>`Frost/Mist` | ![갑옷 상인](Images/Npcs/Glacier_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Glacier_4.jpg)<br>서리 거인 대장<br>`iceGuard` |
| ![배경 주민](Images/Npcs/Glacier_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/Glacier_5.jpg)<br>인간<br>`Pearl/Snow` | ![장갑 상인](Images/Npcs/Glacier_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Glacier_6.jpg)<br>인간<br>`Elm/Fur` | ![신발 상인](Images/Npcs/Glacier_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Glacier_7.jpg)<br>인간<br>`Oak/Fox` | ![여관 주인](Images/Npcs/Glacier_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Glacier_8.jpg)<br>인간<br>`Mist/Ice` |  |

## 소금호수 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/SaltLake_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/SaltLake_0.jpg)<br>인간<br>`Mist/Pearl` | ![무기 상인](Images/Npcs/SaltLake_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/SaltLake_1.jpg)<br>인간<br>`Reed/Tide` | ![투구 상인](Images/Npcs/SaltLake_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/SaltLake_2.jpg)<br>모래빛 암살자<br>`sand` | ![액세서리 상인](Images/Npcs/SaltLake_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/SaltLake_3.jpg)<br>인간<br>`Dove/Glass` | ![갑옷 상인](Images/Npcs/SaltLake_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/SaltLake_4.jpg)<br>인간<br>`Bear/Halo` |
| ![배경 주민](Images/Npcs/SaltLake_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/SaltLake_5.jpg)<br>인간<br>`Hazel/Sun` | ![장갑 상인](Images/Npcs/SaltLake_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/SaltLake_6.jpg)<br>인간<br>`Poppy/Sail` | ![신발 상인](Images/Npcs/SaltLake_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/SaltLake_7.jpg)<br>인간<br>`Stag/Dune` | ![여관 주인](Images/Npcs/SaltLake_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/SaltLake_8.jpg)<br>인간<br>`Dawn/Petal` |  |

## 드워프 광산

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/DwarfMine_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/DwarfMine_0.jpg)<br>인간<br>`Oak/Forge` | ![무기 상인](Images/Npcs/DwarfMine_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/DwarfMine_1.jpg)<br>기사<br>`knight` | ![투구 상인](Images/Npcs/DwarfMine_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/DwarfMine_2.jpg)<br>드워프<br>`dwarf` | ![액세서리 상인](Images/Npcs/DwarfMine_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/DwarfMine_3.jpg)<br>인간<br>`Duke/Brass` | ![갑옷 상인](Images/Npcs/DwarfMine_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/DwarfMine_4.jpg)<br>인간<br>`Elm/Coal` |
| ![배경 주민](Images/Npcs/DwarfMine_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/DwarfMine_5.jpg)<br>인간<br>`Hawk/Ember` | ![장갑 상인](Images/Npcs/DwarfMine_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/DwarfMine_6.jpg)<br>인간<br>`Ash/Ore` | ![신발 상인](Images/Npcs/DwarfMine_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/DwarfMine_7.jpg)<br>인간<br>`Ember/Smith` | ![여관 주인](Images/Npcs/DwarfMine_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/DwarfMine_8.jpg)<br>인간<br>`Flint/Iron` |  |

## 고블린 고물상

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/GoblinJunk_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/GoblinJunk_0.jpg)<br>고블린 마법사<br>`scrapChief` | ![무기 상인](Images/Npcs/GoblinJunk_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/GoblinJunk_1.jpg)<br>갑옷 고블린<br>`scrapBlade` | ![투구 상인](Images/Npcs/GoblinJunk_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/GoblinJunk_2.jpg)<br>투구 쓴 고블린<br>`scrapCap` | ![액세서리 상인](Images/Npcs/GoblinJunk_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/GoblinJunk_3.jpg)<br>망토 고블린<br>`scrapJewel` | ![갑옷 상인](Images/Npcs/GoblinJunk_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/GoblinJunk_4.jpg)<br>얼음 갑옷 고블린<br>`scrapPlate` |
| ![배경 주민](Images/Npcs/GoblinJunk_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/GoblinJunk_5.jpg)<br>물약 고블린<br>`scrapBrew` | ![장갑 상인](Images/Npcs/GoblinJunk_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/GoblinJunk_6.jpg)<br>가죽 고블린<br>`scrapGlove` | ![신발 상인](Images/Npcs/GoblinJunk_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/GoblinJunk_7.jpg)<br>각반 고블린<br>`scrapBoot` | ![여관 주인](Images/Npcs/GoblinJunk_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/GoblinJunk_8.jpg)<br>모자 쓴 고블린<br>`scrapInn` |  |

## 오크 부족

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/OrcTribe_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/OrcTribe_0.jpg)<br>붉은 오크<br>`redOrc` | ![무기 상인](Images/Npcs/OrcTribe_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/OrcTribe_1.jpg)<br>트롤<br>`troll` | ![투구 상인](Images/Npcs/OrcTribe_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/OrcTribe_2.jpg)<br>오크 망치병<br>`orc` | ![액세서리 상인](Images/Npcs/OrcTribe_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/OrcTribe_3.jpg)<br>망토 고블린<br>`scrapJewel` | ![갑옷 상인](Images/Npcs/OrcTribe_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/OrcTribe_4.jpg)<br>야만인<br>`barbarian` |
| ![배경 주민](Images/Npcs/OrcTribe_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/OrcTribe_5.jpg)<br>물약 고블린<br>`scrapBrew` | ![장갑 상인](Images/Npcs/OrcTribe_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/OrcTribe_6.jpg)<br>전사<br>`warrior` | ![신발 상인](Images/Npcs/OrcTribe_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/OrcTribe_7.jpg)<br>두건 쓴 야만인<br>`hooded` | ![여관 주인](Images/Npcs/OrcTribe_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/OrcTribe_8.jpg)<br>바이킹<br>`viking` |  |

## 해골 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Skeleton_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Skeleton_0.jpg)<br>리치<br>`lich` | ![무기 상인](Images/Npcs/Skeleton_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Skeleton_1.jpg)<br>해골 기사 3형<br>`skull3` | ![투구 상인](Images/Npcs/Skeleton_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Skeleton_2.jpg)<br>해골 기사 5형<br>`skull5` | ![액세서리 상인](Images/Npcs/Skeleton_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Skeleton_3.jpg)<br>해골 기사 1형<br>`skull1` | ![갑옷 상인](Images/Npcs/Skeleton_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Skeleton_4.jpg)<br>해골 기사 7형<br>`skull7` |
| ![사건 담당자](Images/Npcs/Skeleton_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/Skeleton_5.jpg)<br>해골 기사 6형<br>`skull6` | ![장갑 상인](Images/Npcs/Skeleton_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Skeleton_6.jpg)<br>해골 기사 4형<br>`skull4` | ![신발 상인](Images/Npcs/Skeleton_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Skeleton_7.jpg)<br>해골 기사 2형<br>`skull2` | ![여관 주인](Images/Npcs/Skeleton_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Skeleton_8.jpg)<br>해골<br>`bones` |  |

## 거인 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Giant_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Giant_0.jpg)<br>서리 거인 대장<br>`iceGuard` | ![무기 상인](Images/Npcs/Giant_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Giant_1.jpg)<br>바이킹<br>`viking` | ![투구 상인](Images/Npcs/Giant_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Giant_2.jpg)<br>야만인<br>`barbarian` | ![액세서리 상인](Images/Npcs/Giant_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Giant_3.jpg)<br>서리 거인 사수<br>`iceScout` | ![갑옷 상인](Images/Npcs/Giant_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Giant_4.jpg)<br>트롤<br>`troll` |
| ![사건 담당자](Images/Npcs/Giant_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/Giant_5.jpg)<br>서리 거인 주술사<br>`iceSeer` | ![장갑 상인](Images/Npcs/Giant_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Giant_6.jpg)<br>오크 망치병<br>`orc` | ![신발 상인](Images/Npcs/Giant_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Giant_7.jpg)<br>두건 쓴 야만인<br>`hooded` | ![여관 주인](Images/Npcs/Giant_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Giant_8.jpg)<br>인간<br>`Pine/Fur` |  |

## 마녀 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Witch_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Witch_0.jpg)<br>인간<br>`Ivy/Venom` | ![무기 상인](Images/Npcs/Witch_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Witch_1.jpg)<br>검은 암살자<br>`raven` | ![투구 상인](Images/Npcs/Witch_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Witch_2.jpg)<br>인간<br>`Rose/Veil` | ![액세서리 상인](Images/Npcs/Witch_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Witch_3.jpg)<br>인간<br>`Pearl/Crow` | ![갑옷 상인](Images/Npcs/Witch_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Witch_4.jpg)<br>인간<br>`Elm/Coal` |
| ![사건 담당자](Images/Npcs/Witch_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/Witch_5.jpg)<br>인간<br>`Dove/Leaf` | ![장갑 상인](Images/Npcs/Witch_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Witch_6.jpg)<br>인간<br>`Fox/Blood` | ![신발 상인](Images/Npcs/Witch_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Witch_7.jpg)<br>비취빛 암살자<br>`jade` | ![여관 주인](Images/Npcs/Witch_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Witch_8.jpg)<br>인간<br>`Wren/Ink` |  |

## 수정 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Crystal_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Crystal_0.jpg)<br>인간<br>`Pearl/Glass` | ![무기 상인](Images/Npcs/Crystal_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Crystal_1.jpg)<br>인간<br>`Crow/Steel` | ![투구 상인](Images/Npcs/Crystal_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Crystal_2.jpg)<br>인간<br>`Frost/Halo` | ![액세서리 상인](Images/Npcs/Crystal_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Crystal_3.jpg)<br>인간<br>`Mist/Quill` | ![갑옷 상인](Images/Npcs/Crystal_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Crystal_4.jpg)<br>기계 파수꾼<br>`titan` |
| ![배경 주민](Images/Npcs/Crystal_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/Crystal_5.jpg)<br>인간<br>`Dove/Moon` | ![장갑 상인](Images/Npcs/Crystal_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Crystal_6.jpg)<br>인간<br>`Wolf/Mist` | ![신발 상인](Images/Npcs/Crystal_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Crystal_7.jpg)<br>인간<br>`Swan/Pearl` | ![여관 주인](Images/Npcs/Crystal_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Crystal_8.jpg)<br>인간<br>`Rune/Chapel` |  |

## 마법학교 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/MagicSchool_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/MagicSchool_0.jpg)<br>인간<br>`Rune/Quill` | ![무기 상인](Images/Npcs/MagicSchool_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/MagicSchool_1.jpg)<br>인간<br>`Rowan/Star` | ![투구 상인](Images/Npcs/MagicSchool_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/MagicSchool_2.jpg)<br>인간<br>`Ash/Page` | ![액세서리 상인](Images/Npcs/MagicSchool_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/MagicSchool_3.jpg)<br>인간<br>`Laurel/Glass` | ![갑옷 상인](Images/Npcs/MagicSchool_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/MagicSchool_4.jpg)<br>인간<br>`Crow/Moon` |
| ![배경 주민](Images/Npcs/MagicSchool_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/MagicSchool_5.jpg)<br>인간<br>`Mist/Leaf` | ![장갑 상인](Images/Npcs/MagicSchool_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/MagicSchool_6.jpg)<br>인간<br>`Rosefinch/Petal` | ![신발 상인](Images/Npcs/MagicSchool_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/MagicSchool_7.jpg)<br>인간<br>`Finch/Ink` | ![여관 주인](Images/Npcs/MagicSchool_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/MagicSchool_8.jpg)<br>인간<br>`Hazel/Bloom` |  |

## 시간의 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Clockwork_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Clockwork_0.jpg)<br>인간<br>`Duke/Brass` | ![무기 상인](Images/Npcs/Clockwork_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Clockwork_1.jpg)<br>드워프<br>`dwarf` | ![투구 상인](Images/Npcs/Clockwork_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Clockwork_2.jpg)<br>인간<br>`Oak/Iron` | ![액세서리 상인](Images/Npcs/Clockwork_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Clockwork_3.jpg)<br>인간<br>`Ember/Gold` | ![갑옷 상인](Images/Npcs/Clockwork_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Clockwork_4.jpg)<br>기계 파수꾼<br>`titan` |
| ![배경 주민](Images/Npcs/Clockwork_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/Clockwork_5.jpg)<br>인간<br>`Rose/Page` | ![장갑 상인](Images/Npcs/Clockwork_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Clockwork_6.jpg)<br>인간<br>`Flint/Forge` | ![신발 상인](Images/Npcs/Clockwork_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Clockwork_7.jpg)<br>인간<br>`Reed/Mill` | ![여관 주인](Images/Npcs/Clockwork_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Clockwork_8.jpg)<br>인간<br>`Hawk/Ore` |  |

## 달빛 석상 유적

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Moonlight_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Moonlight_0.jpg)<br>인간<br>`Mist/Moon` | ![무기 상인](Images/Npcs/Moonlight_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Moonlight_1.jpg)<br>검은 암살자<br>`raven` | ![투구 상인](Images/Npcs/Moonlight_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Moonlight_2.jpg)<br>인간<br>`Wolf/Halo` | ![액세서리 상인](Images/Npcs/Moonlight_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Moonlight_3.jpg)<br>인간<br>`Pearl/Chapel` | ![갑옷 상인](Images/Npcs/Moonlight_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Moonlight_4.jpg)<br>인간<br>`Crow/Steel` |
| ![사건 담당자](Images/Npcs/Moonlight_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/Moonlight_5.jpg)<br>인간<br>`Swan/Mist` | ![장갑 상인](Images/Npcs/Moonlight_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Moonlight_6.jpg)<br>인간<br>`Rosefinch/Glass` | ![신발 상인](Images/Npcs/Moonlight_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Moonlight_7.jpg)<br>인간<br>`Dove/Ink` | ![여관 주인](Images/Npcs/Moonlight_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Moonlight_8.jpg)<br>인간<br>`Frost/Pearl` |  |

## 뱀파이어 영지

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Vampire_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Vampire_0.jpg)<br>인간<br>`Crow/Bat` | ![무기 상인](Images/Npcs/Vampire_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Vampire_1.jpg)<br>밤빛 암살자<br>`night` | ![투구 상인](Images/Npcs/Vampire_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Vampire_2.jpg)<br>해골 기사 5형<br>`skull5` | ![액세서리 상인](Images/Npcs/Vampire_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Vampire_3.jpg)<br>인간<br>`Ivy/Blood` | ![갑옷 상인](Images/Npcs/Vampire_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Vampire_4.jpg)<br>인간<br>`Elm/Coal` |
| ![사건 담당자](Images/Npcs/Vampire_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/Vampire_5.jpg)<br>인간<br>`Pearl/Crow` | ![장갑 상인](Images/Npcs/Vampire_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Vampire_6.jpg)<br>인간<br>`Rose/Ink` | ![신발 상인](Images/Npcs/Vampire_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Vampire_7.jpg)<br>검은 암살자<br>`raven` | ![여관 주인](Images/Npcs/Vampire_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Vampire_8.jpg)<br>인간<br>`Wolf/Ember` |  |

## 거미 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Spider_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Spider_0.jpg)<br>인간<br>`Pearl/Venom` | ![무기 상인](Images/Npcs/Spider_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Spider_1.jpg)<br>해골 기사 3형<br>`skull3` | ![투구 상인](Images/Npcs/Spider_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Spider_2.jpg)<br>검은 암살자<br>`raven` | ![액세서리 상인](Images/Npcs/Spider_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Spider_3.jpg)<br>인간<br>`Ivy/Ink` | ![갑옷 상인](Images/Npcs/Spider_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Spider_4.jpg)<br>해골 기사 4형<br>`skull4` |
| ![사건 담당자](Images/Npcs/Spider_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/Spider_5.jpg)<br>리치<br>`lich` | ![장갑 상인](Images/Npcs/Spider_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Spider_6.jpg)<br>인간<br>`Wren/Crow` | ![신발 상인](Images/Npcs/Spider_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Spider_7.jpg)<br>밤빛 암살자<br>`night` | ![여관 주인](Images/Npcs/Spider_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Spider_8.jpg)<br>인간<br>`Swan/Veil` |  |

## 심연 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Abyss_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Abyss_0.jpg)<br>리치<br>`lich` | ![무기 상인](Images/Npcs/Abyss_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Abyss_1.jpg)<br>해골 기사 4형<br>`skull4` | ![투구 상인](Images/Npcs/Abyss_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Abyss_2.jpg)<br>검은 암살자<br>`raven` | ![액세서리 상인](Images/Npcs/Abyss_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Abyss_3.jpg)<br>인간<br>`Frost/Crow` | ![갑옷 상인](Images/Npcs/Abyss_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Abyss_4.jpg)<br>해골 기사 5형<br>`skull5` |
| ![배경 주민](Images/Npcs/Abyss_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/Abyss_5.jpg)<br>인간<br>`Ivy/Moon` | ![장갑 상인](Images/Npcs/Abyss_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Abyss_6.jpg)<br>해골<br>`bones` | ![신발 상인](Images/Npcs/Abyss_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Abyss_7.jpg)<br>인간<br>`Wolf/Veil` | ![여관 주인](Images/Npcs/Abyss_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Abyss_8.jpg)<br>인간<br>`Dove/Blood` |  |

## 용 사원

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/DragonBones_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/DragonBones_0.jpg)<br>야만인<br>`barbarian` | ![무기 상인](Images/Npcs/DragonBones_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/DragonBones_1.jpg)<br>바이킹<br>`viking` | ![투구 상인](Images/Npcs/DragonBones_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/DragonBones_2.jpg)<br>해골 기사 7형<br>`skull7` | ![액세서리 상인](Images/Npcs/DragonBones_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/DragonBones_3.jpg)<br>드워프<br>`dwarf` | ![갑옷 상인](Images/Npcs/DragonBones_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/DragonBones_4.jpg)<br>기사<br>`knight` |
| ![배경 주민](Images/Npcs/DragonBones_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/DragonBones_5.jpg)<br>두건 쓴 야만인<br>`hooded` | ![장갑 상인](Images/Npcs/DragonBones_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/DragonBones_6.jpg)<br>전사<br>`warrior` | ![신발 상인](Images/Npcs/DragonBones_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/DragonBones_7.jpg)<br>인간<br>`Ash/Fang` | ![여관 주인](Images/Npcs/DragonBones_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/DragonBones_8.jpg)<br>인간<br>`Oak/Scale` |  |

## 피오르 항구

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/PirateHarbor_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/PirateHarbor_0.jpg)<br>인간<br>`Pine/Tide` | ![무기 상인](Images/Npcs/PirateHarbor_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/PirateHarbor_1.jpg)<br>바이킹<br>`viking` | ![투구 상인](Images/Npcs/PirateHarbor_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/PirateHarbor_2.jpg)<br>인간<br>`Hawk/Mill` | ![액세서리 상인](Images/Npcs/PirateHarbor_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/PirateHarbor_3.jpg)<br>인간<br>`Dawn/Sail` | ![갑옷 상인](Images/Npcs/PirateHarbor_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/PirateHarbor_4.jpg)<br>기사<br>`knight` |
| ![배경 주민](Images/Npcs/PirateHarbor_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/PirateHarbor_5.jpg)<br>인간<br>`Olive/Dune` | ![장갑 상인](Images/Npcs/PirateHarbor_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/PirateHarbor_6.jpg)<br>인간<br>`Kite/Rider` | ![신발 상인](Images/Npcs/PirateHarbor_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/PirateHarbor_7.jpg)<br>전사<br>`warrior` | ![여관 주인](Images/Npcs/PirateHarbor_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/PirateHarbor_8.jpg)<br>인간<br>`Oak/Fur` |  |

## 석호 수상마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/WaterCity_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/WaterCity_0.jpg)<br>인간<br>`Dawn/Pearl` | ![무기 상인](Images/Npcs/WaterCity_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/WaterCity_1.jpg)<br>인간<br>`Hawk/Tide` | ![투구 상인](Images/Npcs/WaterCity_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/WaterCity_2.jpg)<br>인간<br>`Stag/Sand` | ![액세서리 상인](Images/Npcs/WaterCity_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/WaterCity_3.jpg)<br>인간<br>`Mist/Sun` | ![갑옷 상인](Images/Npcs/WaterCity_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/WaterCity_4.jpg)<br>인간<br>`Ash/Brass` |
| ![사건 담당자](Images/Npcs/WaterCity_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/WaterCity_5.jpg)<br>인간<br>`Pearl/Sail` | ![장갑 상인](Images/Npcs/WaterCity_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/WaterCity_6.jpg)<br>인간<br>`Laurel/Petal` | ![신발 상인](Images/Npcs/WaterCity_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/WaterCity_7.jpg)<br>인간<br>`Wren/Hay` | ![여관 주인](Images/Npcs/WaterCity_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/WaterCity_8.jpg)<br>인간<br>`Bear/Dune` |  |

## 기사단 요새

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/KnightFortress_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/KnightFortress_0.jpg)<br>기사<br>`knight` | ![무기 상인](Images/Npcs/KnightFortress_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/KnightFortress_1.jpg)<br>인간<br>`Oak/Steel` | ![투구 상인](Images/Npcs/KnightFortress_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/KnightFortress_2.jpg)<br>인간<br>`Rowan/Guard` | ![액세서리 상인](Images/Npcs/KnightFortress_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/KnightFortress_3.jpg)<br>인간<br>`Duke/Crown` | ![갑옷 상인](Images/Npcs/KnightFortress_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/KnightFortress_4.jpg)<br>인간<br>`Flint/Lion` |
| ![사건 담당자](Images/Npcs/KnightFortress_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/KnightFortress_5.jpg)<br>인간<br>`Swan/Chapel` | ![장갑 상인](Images/Npcs/KnightFortress_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/KnightFortress_6.jpg)<br>인간<br>`Ash/Forge` | ![신발 상인](Images/Npcs/KnightFortress_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/KnightFortress_7.jpg)<br>전사<br>`warrior` | ![여관 주인](Images/Npcs/KnightFortress_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/KnightFortress_8.jpg)<br>인간<br>`Stag/Ember` |  |

## 유랑 상단

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Caravan_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Caravan_0.jpg)<br>모래빛 암살자<br>`sand` | ![무기 상인](Images/Npcs/Caravan_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Caravan_1.jpg)<br>인간<br>`Bear/Smith` | ![투구 상인](Images/Npcs/Caravan_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Caravan_2.jpg)<br>인간<br>`Stag/Sand` | ![액세서리 상인](Images/Npcs/Caravan_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Caravan_3.jpg)<br>인간<br>`Hazel/Gold` | ![갑옷 상인](Images/Npcs/Caravan_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Caravan_4.jpg)<br>인간<br>`Hawk/Brass` |
| ![배경 주민](Images/Npcs/Caravan_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/Caravan_5.jpg)<br>인간<br>`Wren/Sun` | ![장갑 상인](Images/Npcs/Caravan_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Caravan_6.jpg)<br>인간<br>`Olive/Ribbon` | ![신발 상인](Images/Npcs/Caravan_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Caravan_7.jpg)<br>인간<br>`Dawn/Rider` | ![여관 주인](Images/Npcs/Caravan_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Caravan_8.jpg)<br>인간<br>`Ram/Dune` |  |

## 도적의 뒷골목

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/ThiefAlley_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/ThiefAlley_0.jpg)<br>밤빛 암살자<br>`night` | ![무기 상인](Images/Npcs/ThiefAlley_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/ThiefAlley_1.jpg)<br>검은 암살자<br>`raven` | ![투구 상인](Images/Npcs/ThiefAlley_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/ThiefAlley_2.jpg)<br>인간<br>`Ash/Veil` | ![액세서리 상인](Images/Npcs/ThiefAlley_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/ThiefAlley_3.jpg)<br>인간<br>`Kite/Blood` | ![갑옷 상인](Images/Npcs/ThiefAlley_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/ThiefAlley_4.jpg)<br>전사<br>`warrior` |
| ![사건 담당자](Images/Npcs/ThiefAlley_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/ThiefAlley_5.jpg)<br>인간<br>`Ivy/Venom` | ![장갑 상인](Images/Npcs/ThiefAlley_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/ThiefAlley_6.jpg)<br>비취빛 암살자<br>`jade` | ![신발 상인](Images/Npcs/ThiefAlley_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/ThiefAlley_7.jpg)<br>인간<br>`Hawk/Fang` | ![여관 주인](Images/Npcs/ThiefAlley_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/ThiefAlley_8.jpg)<br>인간<br>`Flint/Ink` |  |

## 축제 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Festival_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Festival_0.jpg)<br>인간<br>`Hawk/Ribbon` | ![무기 상인](Images/Npcs/Festival_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Festival_1.jpg)<br>인간<br>`Oak/Rider` | ![투구 상인](Images/Npcs/Festival_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Festival_2.jpg)<br>인간<br>`Dawn/Silk` | ![액세서리 상인](Images/Npcs/Festival_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Festival_3.jpg)<br>인간<br>`Lily/Gold` | ![갑옷 상인](Images/Npcs/Festival_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Festival_4.jpg)<br>인간<br>`Fox/Lion` |
| ![사건 담당자](Images/Npcs/Festival_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/Festival_5.jpg)<br>인간<br>`Hazel/Bloom` | ![장갑 상인](Images/Npcs/Festival_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Festival_6.jpg)<br>인간<br>`Poppy/Petal` | ![신발 상인](Images/Npcs/Festival_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Festival_7.jpg)<br>인간<br>`Reed/Barley` | ![여관 주인](Images/Npcs/Festival_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Festival_8.jpg)<br>인간<br>`Olive/Cider` |  |

## 왕도

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Capital_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Capital_0.jpg)<br>인간<br>`Duke/Crown` | ![무기 상인](Images/Npcs/Capital_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Capital_1.jpg)<br>기사<br>`knight` | ![투구 상인](Images/Npcs/Capital_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Capital_2.jpg)<br>인간<br>`Rowan/Guard` | ![액세서리 상인](Images/Npcs/Capital_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Capital_3.jpg)<br>인간<br>`Pearl/Gold` | ![갑옷 상인](Images/Npcs/Capital_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Capital_4.jpg)<br>인간<br>`Elm/Lion` |
| ![배경 주민](Images/Npcs/Capital_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/Capital_5.jpg)<br>인간<br>`Dove/Chapel` | ![장갑 상인](Images/Npcs/Capital_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Capital_6.jpg)<br>인간<br>`Crow/Steel` | ![신발 상인](Images/Npcs/Capital_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Capital_7.jpg)<br>인간<br>`Reed/Page` | ![여관 주인](Images/Npcs/Capital_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Capital_8.jpg)<br>인간<br>`Lily/Glass` |  |

## 공중섬 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/SkyIsland_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/SkyIsland_0.jpg)<br>인간<br>`Swan/Mist` | ![무기 상인](Images/Npcs/SkyIsland_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/SkyIsland_1.jpg)<br>인간<br>`Wolf/Ice` | ![투구 상인](Images/Npcs/SkyIsland_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/SkyIsland_2.jpg)<br>인간<br>`Dawn/Winter` | ![액세서리 상인](Images/Npcs/SkyIsland_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/SkyIsland_3.jpg)<br>인간<br>`Dove/Pearl` | ![갑옷 상인](Images/Npcs/SkyIsland_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/SkyIsland_4.jpg)<br>인간<br>`Mist/Halo` |
| ![사건 담당자](Images/Npcs/SkyIsland_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/SkyIsland_5.jpg)<br>인간<br>`Pearl/Snow` | ![장갑 상인](Images/Npcs/SkyIsland_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/SkyIsland_6.jpg)<br>인간<br>`Crow/Glass` | ![신발 상인](Images/Npcs/SkyIsland_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/SkyIsland_7.jpg)<br>인간<br>`Finch/Fox` | ![여관 주인](Images/Npcs/SkyIsland_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/SkyIsland_8.jpg)<br>인간<br>`Frost/Chapel` |  |

## 거대한 책 속 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/PopupBook_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/PopupBook_0.jpg)<br>인간<br>`Finch/Page` | ![무기 상인](Images/Npcs/PopupBook_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/PopupBook_1.jpg)<br>인간<br>`Fox/Ribbon` | ![투구 상인](Images/Npcs/PopupBook_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/PopupBook_2.jpg)<br>인간<br>`Wren/Ranger` | ![액세서리 상인](Images/Npcs/PopupBook_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/PopupBook_3.jpg)<br>인간<br>`Hazel/Bloom` | ![갑옷 상인](Images/Npcs/PopupBook_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/PopupBook_4.jpg)<br>인간<br>`Rowan/Lion` |
| ![배경 주민](Images/Npcs/PopupBook_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/PopupBook_5.jpg)<br>인간<br>`Lily/Leaf` | ![장갑 상인](Images/Npcs/PopupBook_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/PopupBook_6.jpg)<br>인간<br>`Swan/Quill` | ![신발 상인](Images/Npcs/PopupBook_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/PopupBook_7.jpg)<br>인간<br>`Dawn/Silk` | ![여관 주인](Images/Npcs/PopupBook_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/PopupBook_8.jpg)<br>인간<br>`Duke/Barley` |  |

## 보물상자 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/TreasureChest_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/TreasureChest_0.jpg)<br>인간<br>`Lion/Crown` | ![무기 상인](Images/Npcs/TreasureChest_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/TreasureChest_1.jpg)<br>드워프<br>`dwarf` | ![투구 상인](Images/Npcs/TreasureChest_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/TreasureChest_2.jpg)<br>인간<br>`Stag/Guard` | ![액세서리 상인](Images/Npcs/TreasureChest_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/TreasureChest_3.jpg)<br>인간<br>`Dawn/Gold` | ![갑옷 상인](Images/Npcs/TreasureChest_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/TreasureChest_4.jpg)<br>기사<br>`knight` |
| ![사건 담당자](Images/Npcs/TreasureChest_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/TreasureChest_5.jpg)<br>인간<br>`Poppy/Glass` | ![장갑 상인](Images/Npcs/TreasureChest_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/TreasureChest_6.jpg)<br>인간<br>`Hawk/Brass` | ![신발 상인](Images/Npcs/TreasureChest_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/TreasureChest_7.jpg)<br>모래빛 암살자<br>`sand` | ![여관 주인](Images/Npcs/TreasureChest_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/TreasureChest_8.jpg)<br>인간<br>`Flint/Lion` |  |

## 투기장

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Colosseum_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Colosseum_0.jpg)<br>야만인<br>`barbarian` | ![무기 상인](Images/Npcs/Colosseum_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Colosseum_1.jpg)<br>전사<br>`warrior` | ![투구 상인](Images/Npcs/Colosseum_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Colosseum_2.jpg)<br>두건 쓴 야만인<br>`hooded` | ![액세서리 상인](Images/Npcs/Colosseum_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Colosseum_3.jpg)<br>인간<br>`Lion/Scale` | ![갑옷 상인](Images/Npcs/Colosseum_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Colosseum_4.jpg)<br>트롤<br>`troll` |
| ![배경 주민](Images/Npcs/Colosseum_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/Colosseum_5.jpg)<br>인간<br>`Ember/Fang` | ![장갑 상인](Images/Npcs/Colosseum_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Colosseum_6.jpg)<br>기사<br>`knight` | ![신발 상인](Images/Npcs/Colosseum_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Colosseum_7.jpg)<br>오크 망치병<br>`orc` | ![여관 주인](Images/Npcs/Colosseum_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Colosseum_8.jpg)<br>인간<br>`Hawk/Rider` |  |

## 서커스와 야시장

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Circus_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Circus_0.jpg)<br>인간<br>`Fox/Star` | ![무기 상인](Images/Npcs/Circus_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Circus_1.jpg)<br>두건 쓴 야만인<br>`hooded` | ![투구 상인](Images/Npcs/Circus_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Circus_2.jpg)<br>인간<br>`Lion/Ribbon` | ![액세서리 상인](Images/Npcs/Circus_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Circus_3.jpg)<br>인간<br>`Poppy/Gold` | ![갑옷 상인](Images/Npcs/Circus_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Circus_4.jpg)<br>드워프<br>`dwarf` |
| ![사건 담당자](Images/Npcs/Circus_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/Circus_5.jpg)<br>인간<br>`Ivy/Crow` | ![장갑 상인](Images/Npcs/Circus_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Circus_6.jpg)<br>인간<br>`Ember/Bloom` | ![신발 상인](Images/Npcs/Circus_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Circus_7.jpg)<br>인간<br>`Finch/Silk` | ![여관 주인](Images/Npcs/Circus_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Circus_8.jpg)<br>인간<br>`Hazel/Petal` |  |

## 신성 마을

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Sanctuary_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Sanctuary_0.jpg)<br>인간<br>`Pearl/Halo` | ![무기 상인](Images/Npcs/Sanctuary_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Sanctuary_1.jpg)<br>기사<br>`knight` | ![투구 상인](Images/Npcs/Sanctuary_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Sanctuary_2.jpg)<br>인간<br>`Crow/Chapel` | ![액세서리 상인](Images/Npcs/Sanctuary_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Sanctuary_3.jpg)<br>인간<br>`Lily/Pearl` | ![갑옷 상인](Images/Npcs/Sanctuary_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Sanctuary_4.jpg)<br>인간<br>`Duke/Steel` |
| ![배경 주민](Images/Npcs/Sanctuary_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/Sanctuary_5.jpg)<br>인간<br>`Dove/Chapel` | ![장갑 상인](Images/Npcs/Sanctuary_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Sanctuary_6.jpg)<br>인간<br>`Rose/Hay` | ![신발 상인](Images/Npcs/Sanctuary_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Sanctuary_7.jpg)<br>인간<br>`Wolf/Mist` | ![여관 주인](Images/Npcs/Sanctuary_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Sanctuary_8.jpg)<br>인간<br>`Elm/Pearl` |  |

## 마탑

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/MageTower_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/MageTower_0.jpg)<br>인간<br>`Crow/Moon` | ![무기 상인](Images/Npcs/MageTower_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/MageTower_1.jpg)<br>인간<br>`Elm/Star` | ![투구 상인](Images/Npcs/MageTower_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/MageTower_2.jpg)<br>인간<br>`Frost/Quill` | ![액세서리 상인](Images/Npcs/MageTower_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/MageTower_3.jpg)<br>인간<br>`Ivy/Glass` | ![갑옷 상인](Images/Npcs/MageTower_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/MageTower_4.jpg)<br>인간<br>`Wolf/Crown` |
| ![사건 담당자](Images/Npcs/MageTower_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/MageTower_5.jpg)<br>인간<br>`Rose/Venom` | ![장갑 상인](Images/Npcs/MageTower_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/MageTower_6.jpg)<br>인간<br>`Pearl/Ink` | ![신발 상인](Images/Npcs/MageTower_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/MageTower_7.jpg)<br>밤빛 암살자<br>`night` | ![여관 주인](Images/Npcs/MageTower_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/MageTower_8.jpg)<br>인간<br>`Duke/Quill` |  |

## 네온 시티

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/Cyberpunk_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/Cyberpunk_0.jpg)<br>네온 모험가<br>`runner` | ![무기 상인](Images/Npcs/Cyberpunk_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/Cyberpunk_1.jpg)<br>황혼 미니언 쌍검병<br>`duskBlade` | ![투구 상인](Images/Npcs/Cyberpunk_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/Cyberpunk_2.jpg)<br>방독면 모험가<br>`respirator` | ![액세서리 상인](Images/Npcs/Cyberpunk_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/Cyberpunk_3.jpg)<br>선글라스 모험가<br>`shades` | ![갑옷 상인](Images/Npcs/Cyberpunk_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/Cyberpunk_4.jpg)<br>황혼핵 미니언 소총병<br>`duskShield` |
| ![배경 주민](Images/Npcs/Cyberpunk_5.jpg)<br>**배경 주민** · [원화](Images/Npcs/Concepts/Cyberpunk_5.jpg)<br>약제사 모험가<br>`chemist` | ![장갑 상인](Images/Npcs/Cyberpunk_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/Cyberpunk_6.jpg)<br>기술자 모험가<br>`tech` | ![신발 상인](Images/Npcs/Cyberpunk_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/Cyberpunk_7.jpg)<br>정찰 모험가<br>`scout` | ![여관 주인](Images/Npcs/Cyberpunk_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/Cyberpunk_8.jpg)<br>정비공 모험가<br>`mechanic` |  |

## 백야 정거장

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| ![퀘스트 담당자](Images/Npcs/WhiteOrbit_0.jpg)<br>**퀘스트 담당자** · [원화](Images/Npcs/Concepts/WhiteOrbit_0.jpg)<br>안드로이드<br>`android` | ![무기 상인](Images/Npcs/WhiteOrbit_1.jpg)<br>**무기 상인** · [원화](Images/Npcs/Concepts/WhiteOrbit_1.jpg)<br>새벽 미니언 쌍검병<br>`dawnBlade` | ![투구 상인](Images/Npcs/WhiteOrbit_2.jpg)<br>**투구 상인** · [원화](Images/Npcs/Concepts/WhiteOrbit_2.jpg)<br>조종사 모험가<br>`pilot` | ![액세서리 상인](Images/Npcs/WhiteOrbit_3.jpg)<br>**액세서리 상인** · [원화](Images/Npcs/Concepts/WhiteOrbit_3.jpg)<br>새벽핵 미니언 소총병<br>`dawnCore` | ![갑옷 상인](Images/Npcs/WhiteOrbit_4.jpg)<br>**갑옷 상인** · [원화](Images/Npcs/Concepts/WhiteOrbit_4.jpg)<br>새벽 미니언 소총병<br>`dawnShield` |
| ![사건 담당자](Images/Npcs/WhiteOrbit_5.jpg)<br>**사건 담당자** · [원화](Images/Npcs/Concepts/WhiteOrbit_5.jpg)<br>의무관 모험가<br>`medic` | ![장갑 상인](Images/Npcs/WhiteOrbit_6.jpg)<br>**장갑 상인** · [원화](Images/Npcs/Concepts/WhiteOrbit_6.jpg)<br>기계 파수꾼<br>`titan` | ![신발 상인](Images/Npcs/WhiteOrbit_7.jpg)<br>**신발 상인** · [원화](Images/Npcs/Concepts/WhiteOrbit_7.jpg)<br>방독면 모험가<br>`respirator` | ![여관 주인](Images/Npcs/WhiteOrbit_8.jpg)<br>**여관 주인** · [원화](Images/Npcs/Concepts/WhiteOrbit_8.jpg)<br>정찰 모험가<br>`scout` |  |
