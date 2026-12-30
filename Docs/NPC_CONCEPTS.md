# NPC 교체 컨셉아트

**[황금밀밭](#황금밀밭-마을) · [오크 용병](#오크-부족) · [마법학교](#마법학교-마을) · [추가 사건 인물](#추가-사건-인물) · [보류 마을](#보류-마을) · [게임 속 주민 사진](NPCS.md)**

마을 전경에서는 모자와 어깨선으로, 상점에 다가가면 표정과 손에 든 물건으로 직업을 알아보게 한다. 같은 마을의 옷과 도구에는 특산품의 재료나 건축 문양을 반복한다.

상인은 정면을 바라보며 플레이어와 눈높이를 맞춘다. 손에 든 상품을 살필 때는 그 물건을 본다. 웃을 때에도 눈을 뜨고 입꼬리와 볼로 웃음을 표현한다. 입술을 다물거나 위아래 치아를 맞대 입 안이 보이지 않게 한다.

3D 제작용 원화는 팔을 교차하지 않고 손목을 곧게 편다. 작은 장신구는 직접 착용하거나 보석함에 고정해 손가락과 겹치지 않게 한다.

- 장갑 상인은 두 손바닥을 나란히 펴고 손등 무늬가 보이도록 장갑 한 켤레를 얹어 내민다. 손가락으로 집지 않는다.
- 신발 상인은 장화 목이나 끈을 잡지 않고 두 손바닥으로 밑창을 받친다. 한 짝을 보여 줄 때는 앞코와 굽 아래에 한 손씩 댄다. 한 켤레는 양손에 한 짝씩 올린다.

한 행에 한 명씩 **컨셉아트 · 정면 T포즈 · 후면 T포즈**를 나란히 배치했다. 각 T포즈를 누르면 원본이 열린다. 상품과 소품은 컨셉아트에서 확인한다. 3D 모델링용 전신은 양팔을 수평으로 펴고 손을 비운다. 독수리는 날개를, 거북은 앞지느러미를 펼친다.

투구는 시야가 트이고 머리에 잘 맞는 형태로 그린다. 마을의 특징은 상인의 작업복과 공구, 투구의 재질과 안감으로 드러낸다.

## 마을 찾기

| [황금밀밭 마을](#황금밀밭-마을) | [온천 마을](#온천-마을) | [용암 마을](#용암-마을) | [버섯 마을](#버섯-마을) | [사막 오아시스](#사막-오아시스) |
|:---:|:---:|:---:|:---:|:---:|
| [드워프 광산](#드워프-광산) | [피오르 항구](#피오르-항구) | [마녀 마을](#마녀-마을) | [공중섬 마을](#공중섬-마을) | [세계수 마을](#세계수-마을) |
| [벚꽃 마을](#벚꽃-마을) | [대나무 마을](#대나무-마을) | [빙하 마을](#빙하-마을) | [소금호수 마을](#소금호수-마을) | [고블린 고물상](#고블린-고물상) |
| [오크 부족](#오크-부족) | [해골 마을](#해골-마을) | [거인 마을](#거인-마을) | [수정 마을](#수정-마을) | [마법학교 마을](#마법학교-마을) |
| [시간의 마을](#시간의-마을) | [달빛 석상 유적](#달빛-석상-유적) | [뱀파이어 영지](#뱀파이어-영지) | [거미 마을](#거미-마을) | [심연 마을](#심연-마을) |
| [석호 수상마을](#석호-수상마을) | [기사단 요새](#기사단-요새) | [유랑 상단](#유랑-상단) | [도적의 뒷골목](#도적의-뒷골목) | [축제 마을](#축제-마을) |
| [왕도](#왕도) | [보물상자 마을](#보물상자-마을) | [투기장](#투기장) | [서커스와 야시장](#서커스와-야시장) | [신성 마을](#신성-마을) |
| [마탑](#마탑) | [네온 시티](#네온-시티) | [백야 정거장](#백야-정거장) | [추가 사건 인물](#추가-사건-인물) | [보류 마을 7곳](#보류-마을) |

[활성 마을](../DataCatalogs/TOWNS.csv) 38곳과 [보류 마을](#보류-마을) 7곳의 **원화 415점**을 담았다. [주민 명단](../Source/ProjectAEditor/Scripts/TownResidents.py)에 맞춘 마을별 주민 9명과 황금밀밭 촌장을 그린 406점과 [추가 사건 인물](#추가-사건-인물) 9점이다. **주민 사진** 링크가 있는 마을은 게임 속 모습과 비교할 수 있다.

- 마을별 주민은 파일명 끝 번호 `0–8` 순으로 정리했다. 0은 퀘스트나 연전 접수, 1–4와 6–7은 장비 상인, 8은 여관 주인 또는 온천 안내인이다. 촌장은 9다.
- 5는 [특수 인카운터](GAME.md#5-마을과-상점) 자리다. 물약 판매는 없으며 인물이 정해지지 않은 곳은 연출 후보를 그렸다. 사건이 없는 곳은 배경 주민 시안으로 구분했다.
- 마을별 사건과 소품은 `Docs/TOWNS.md`의 마을 기획과 [사건 데이터](../DataCatalogs/TOWN_ENCOUNTERS.csv)를 참고했다. 상품 예시는 진열이나 보상을 확정하지 않는다.

## 황금밀밭 마을

`WheatField` · [주민 사진](NPCS.md#황금밀밭-마을) · [목록](#마을-찾기)

밀 이삭은 옷에 수놓고 풍차는 금속에 새긴다. 의뢰서의 붉은 봉인과 아이의 목수건은 멀리서도 눈에 띈다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![황금밀밭 마을 퀘스트 · 봉인한 의뢰서를 건네는 서기](Images/Npcs/Concepts/WheatField_0.jpg)<br>**퀘스트** · 봉인한 의뢰서를 건네는 서기 | [![황금밀밭 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/WheatField_0.jpg)](Images/Npcs/TPoses/WheatField_0.jpg) | [![황금밀밭 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WheatField_0.jpg)](Images/Npcs/TPoses/Back/WheatField_0.jpg) |
| ![황금밀밭 마을 무기 · 검날을 살피는 대장장이](Images/Npcs/Concepts/WheatField_1.jpg)<br>**무기** · 검날을 살피는 대장장이 | [![황금밀밭 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/WheatField_1.jpg)](Images/Npcs/TPoses/WheatField_1.jpg) | [![황금밀밭 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WheatField_1.jpg)](Images/Npcs/TPoses/Back/WheatField_1.jpg) |
| ![황금밀밭 마을 투구 · 황동 테가 빛나는 투구를 든 장인](Images/Npcs/Concepts/WheatField_2.jpg)<br>**투구** · 황동 테가 빛나는 투구를 든 장인 | [![황금밀밭 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/WheatField_2.jpg)](Images/Npcs/TPoses/WheatField_2.jpg) | [![황금밀밭 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WheatField_2.jpg)](Images/Npcs/TPoses/Back/WheatField_2.jpg) |
| ![황금밀밭 마을 액세서리 · 보석함에 담긴 나이테 반지를 내미는 금세공사](Images/Npcs/Concepts/WheatField_3.jpg)<br>**액세서리** · 보석함에 담긴 나이테 반지를 내미는 금세공사 | [![황금밀밭 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/WheatField_3.jpg)](Images/Npcs/TPoses/WheatField_3.jpg) | [![황금밀밭 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WheatField_3.jpg)](Images/Npcs/TPoses/Back/WheatField_3.jpg) |
| ![황금밀밭 마을 갑옷 · 밀 이삭 흉갑을 든 갑주장이](Images/Npcs/Concepts/WheatField_4.jpg)<br>**갑옷** · 밀 이삭 흉갑을 든 갑주장이 | [![황금밀밭 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/WheatField_4.jpg)](Images/Npcs/TPoses/WheatField_4.jpg) | [![황금밀밭 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WheatField_4.jpg)](Images/Npcs/TPoses/Back/WheatField_4.jpg) |
| ![황금밀밭 마을 무작위 사건 · 용사가 되겠다는 아이](Images/Npcs/Concepts/WheatField_5.jpg)<br>**무작위 사건** · 용사가 되겠다는 아이 | [![황금밀밭 마을 무작위 사건 정면 T포즈](Images/Npcs/TPoses/Preview/WheatField_5.jpg)](Images/Npcs/TPoses/WheatField_5.jpg) | [![황금밀밭 마을 무작위 사건 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WheatField_5.jpg)](Images/Npcs/TPoses/Back/WheatField_5.jpg) |
| ![황금밀밭 마을 장갑 · 노란 이삭줍이 장갑을 손바닥에 올린 농부](Images/Npcs/Concepts/WheatField_6.jpg)<br>**장갑** · 노란 이삭줍이 장갑을 손바닥에 올린 농부 | [![황금밀밭 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/WheatField_6.jpg)](Images/Npcs/TPoses/WheatField_6.jpg) | [![황금밀밭 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WheatField_6.jpg)](Images/Npcs/TPoses/Back/WheatField_6.jpg) |
| ![황금밀밭 마을 신발 · 끈 장화를 두 손으로 받친 구두장이](Images/Npcs/Concepts/WheatField_7.jpg)<br>**신발** · 끈 장화를 두 손으로 받친 구두장이 | [![황금밀밭 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/WheatField_7.jpg)](Images/Npcs/TPoses/WheatField_7.jpg) | [![황금밀밭 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WheatField_7.jpg)](Images/Npcs/TPoses/Back/WheatField_7.jpg) |
| ![황금밀밭 마을 여관 · 빵과 수프를 내미는 안주인](Images/Npcs/Concepts/WheatField_8.jpg)<br>**여관** · 빵과 수프를 내미는 안주인 | [![황금밀밭 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/WheatField_8.jpg)](Images/Npcs/TPoses/WheatField_8.jpg) | [![황금밀밭 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WheatField_8.jpg)](Images/Npcs/TPoses/Back/WheatField_8.jpg) |

### 황금밀밭 촌장

첫 장비 세 점을 두 손으로 내민다. 밀 이삭 자수와 풍차 브로치로 길드 서기와 같은 마을 사람임을 보여 준다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![황금밀밭 촌장 · 첫 장비 선물과 미소, 풍차 브로치와 밀 이삭 자수](Images/Npcs/Concepts/WheatField_9.jpg) | [![황금밀밭 촌장 정면 T포즈](Images/Npcs/TPoses/Preview/WheatField_9.jpg)](Images/Npcs/TPoses/WheatField_9.jpg) | [![황금밀밭 촌장 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WheatField_9.jpg)](Images/Npcs/TPoses/Back/WheatField_9.jpg) |

[추가 사건 인물 보기](#추가-사건-인물)

## 온천 마을

`HotSpring` · [주민 사진](NPCS.md#온천-마을) · [목록](#마을-찾기)

눈 덮인 설송과 수증기를 옷단에 그려 넣는다. 노천탕 안내인은 수건과 차로 손님을 맞는다. 물을 뜨는 관리인은 입욕 장면에 쓸 별도 시안이다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![온천 마을 퀘스트 · 설산 지도를 펼친 길잡이](Images/Npcs/Concepts/HotSpring_0.jpg)<br>**퀘스트** · 설산 지도를 펼친 길잡이 | [![온천 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/HotSpring_0.jpg)](Images/Npcs/TPoses/HotSpring_0.jpg) | [![온천 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/HotSpring_0.jpg)](Images/Npcs/TPoses/Back/HotSpring_0.jpg) |
| ![온천 마을 무기 · 설송 활을 손질하는 사냥꾼](Images/Npcs/Concepts/HotSpring_1.jpg)<br>**무기** · 설송 활을 손질하는 사냥꾼 | [![온천 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/HotSpring_1.jpg)](Images/Npcs/TPoses/HotSpring_1.jpg) | [![온천 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/HotSpring_1.jpg)](Images/Npcs/TPoses/Back/HotSpring_1.jpg) |
| ![온천 마을 투구 · 여우털 귀덮개를 단 노장](Images/Npcs/Concepts/HotSpring_2.jpg)<br>**투구** · 여우털 귀덮개를 단 노장 | [![온천 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/HotSpring_2.jpg)](Images/Npcs/TPoses/HotSpring_2.jpg) | [![온천 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/HotSpring_2.jpg)](Images/Npcs/TPoses/Back/HotSpring_2.jpg) |
| ![온천 마을 액세서리 · 물방울 온천석을 진열한 세공사](Images/Npcs/Concepts/HotSpring_3.jpg)<br>**액세서리** · 물방울 온천석을 진열한 세공사 | [![온천 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/HotSpring_3.jpg)](Images/Npcs/TPoses/HotSpring_3.jpg) | [![온천 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/HotSpring_3.jpg)](Images/Npcs/TPoses/Back/HotSpring_3.jpg) |
| ![온천 마을 갑옷 · 정화의 예복을 펼친 재단사](Images/Npcs/Concepts/HotSpring_4.jpg)<br>**갑옷** · 정화의 예복을 펼친 재단사 | [![온천 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/HotSpring_4.jpg)](Images/Npcs/TPoses/HotSpring_4.jpg) | [![온천 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/HotSpring_4.jpg)](Images/Npcs/TPoses/Back/HotSpring_4.jpg) |
| ![온천 마을 입욕 연출 · 물을 뜨는 노천탕 관리인](Images/Npcs/Concepts/HotSpring_5.jpg)<br>**입욕 연출** · 물을 뜨는 노천탕 관리인 | [![온천 마을 입욕 연출 정면 T포즈](Images/Npcs/TPoses/Preview/HotSpring_5.jpg)](Images/Npcs/TPoses/HotSpring_5.jpg) | [![온천 마을 입욕 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/HotSpring_5.jpg)](Images/Npcs/TPoses/Back/HotSpring_5.jpg) |
| ![온천 마을 장갑 · 눈꽃 자수를 놓은 털장갑을 내미는 산장 일꾼](Images/Npcs/Concepts/HotSpring_6.jpg)<br>**장갑** · 눈꽃 자수를 놓은 털장갑을 내미는 산장 일꾼 | [![온천 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/HotSpring_6.jpg)](Images/Npcs/TPoses/HotSpring_6.jpg) | [![온천 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/HotSpring_6.jpg)](Images/Npcs/TPoses/Back/HotSpring_6.jpg) |
| ![온천 마을 신발 · 설송나무 나막신을 든 장인](Images/Npcs/Concepts/HotSpring_7.jpg)<br>**신발** · 설송나무 나막신을 든 장인 | [![온천 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/HotSpring_7.jpg)](Images/Npcs/TPoses/HotSpring_7.jpg) | [![온천 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/HotSpring_7.jpg)](Images/Npcs/TPoses/Back/HotSpring_7.jpg) |
| ![온천 마을 온천 · 차와 수건을 건네는 안내인](Images/Npcs/Concepts/HotSpring_8.jpg)<br>**온천** · 차와 수건을 건네는 안내인 | [![온천 마을 온천 정면 T포즈](Images/Npcs/TPoses/Preview/HotSpring_8.jpg)](Images/Npcs/TPoses/HotSpring_8.jpg) | [![온천 마을 온천 후면 T포즈](Images/Npcs/TPoses/Back/Preview/HotSpring_8.jpg)](Images/Npcs/TPoses/Back/HotSpring_8.jpg) |

## 용암 마을

`Lava` · [주민 사진](NPCS.md#용암-마을) · [목록](#마을-찾기)

검은 철판 사이로 화로의 주홍빛이 비친다. 기계의 외눈, 용암 심장, 각인사의 도구가 같은 빛을 낸다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![용암 마을 퀘스트 · 의뢰 동판을 든 외눈 파수꾼](Images/Npcs/Concepts/Lava_0.jpg)<br>**퀘스트** · 의뢰 동판을 든 외눈 파수꾼 | [![용암 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Lava_0.jpg)](Images/Npcs/TPoses/Lava_0.jpg) | [![용암 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Lava_0.jpg)](Images/Npcs/TPoses/Back/Lava_0.jpg) |
| ![용암 마을 무기 · 검은 화로의 장검을 든 대장장이](Images/Npcs/Concepts/Lava_1.jpg)<br>**무기** · 검은 화로의 장검을 든 대장장이 | [![용암 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Lava_1.jpg)](Images/Npcs/TPoses/Lava_1.jpg) | [![용암 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Lava_1.jpg)](Images/Npcs/TPoses/Back/Lava_1.jpg) |
| ![용암 마을 투구 · 등잔 투구를 든 광부](Images/Npcs/Concepts/Lava_2.jpg)<br>**투구** · 등잔 투구를 든 광부 | [![용암 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Lava_2.jpg)](Images/Npcs/TPoses/Lava_2.jpg) | [![용암 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Lava_2.jpg)](Images/Npcs/TPoses/Back/Lava_2.jpg) |
| ![용암 마을 액세서리 · 용암 심장 목걸이를 건 세공사](Images/Npcs/Concepts/Lava_3.jpg)<br>**액세서리** · 용암 심장 목걸이를 건 세공사 | [![용암 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Lava_3.jpg)](Images/Npcs/TPoses/Lava_3.jpg) | [![용암 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Lava_3.jpg)](Images/Npcs/TPoses/Back/Lava_3.jpg) |
| ![용암 마을 갑옷 · 흑철 흉갑을 든 드워프](Images/Npcs/Concepts/Lava_4.jpg)<br>**갑옷** · 흑철 흉갑을 든 드워프 | [![용암 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Lava_4.jpg)](Images/Npcs/TPoses/Lava_4.jpg) | [![용암 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Lava_4.jpg)](Images/Npcs/TPoses/Back/Lava_4.jpg) |
| ![용암 마을 사건 연출 · 검에 불꽃을 새기는 각인사](Images/Npcs/Concepts/Lava_5.jpg)<br>**사건 연출** · 검에 불꽃을 새기는 각인사 | [![용암 마을 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Lava_5.jpg)](Images/Npcs/TPoses/Lava_5.jpg) | [![용암 마을 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Lava_5.jpg)](Images/Npcs/TPoses/Back/Lava_5.jpg) |
| ![용암 마을 장갑 · 가죽 내열 장갑을 받쳐 든 견습공](Images/Npcs/Concepts/Lava_6.jpg)<br>**장갑** · 가죽 내열 장갑을 받쳐 든 견습공 | [![용암 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Lava_6.jpg)](Images/Npcs/TPoses/Lava_6.jpg) | [![용암 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Lava_6.jpg)](Images/Npcs/TPoses/Back/Lava_6.jpg) |
| ![용암 마을 신발 · 쇠 밑창 장화를 받쳐 든 수선공](Images/Npcs/Concepts/Lava_7.jpg)<br>**신발** · 쇠 밑창 장화를 받쳐 든 수선공 | [![용암 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Lava_7.jpg)](Images/Npcs/TPoses/Lava_7.jpg) | [![용암 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Lava_7.jpg)](Images/Npcs/TPoses/Back/Lava_7.jpg) |
| ![용암 마을 여관 · 돌솥을 든 붉은 두건의 안주인](Images/Npcs/Concepts/Lava_8.jpg)<br>**여관** · 돌솥을 든 붉은 두건의 안주인 | [![용암 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Lava_8.jpg)](Images/Npcs/TPoses/Lava_8.jpg) | [![용암 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Lava_8.jpg)](Images/Npcs/TPoses/Back/Lava_8.jpg) |

## 버섯 마을

`Mushroom` · [주민 사진](NPCS.md#버섯-마을) · [목록](#마을-찾기)

붉은 점박이 갓을 멀리서도 보이는 표식으로 쓴다. 장인은 갈색 버섯을 갑옷처럼 겹치고 연구자는 시식용 버섯을 한 송이만 내민다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![버섯 마을 퀘스트 · 채집 일지를 펼친 조사원](Images/Npcs/Concepts/Mushroom_0.jpg)<br>**퀘스트** · 채집 일지를 펼친 조사원 | [![버섯 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Mushroom_0.jpg)](Images/Npcs/TPoses/Mushroom_0.jpg) | [![버섯 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Mushroom_0.jpg)](Images/Npcs/TPoses/Back/Mushroom_0.jpg) |
| ![버섯 마을 무기 · 반달 낫을 가는 채집꾼](Images/Npcs/Concepts/Mushroom_1.jpg)<br>**무기** · 반달 낫을 가는 채집꾼 | [![버섯 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Mushroom_1.jpg)](Images/Npcs/TPoses/Mushroom_1.jpg) | [![버섯 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Mushroom_1.jpg)](Images/Npcs/TPoses/Back/Mushroom_1.jpg) |
| ![버섯 마을 투구 · 빨간 점박이 갓을 든 모자장수](Images/Npcs/Concepts/Mushroom_2.jpg)<br>**투구** · 빨간 점박이 갓을 든 모자장수 | [![버섯 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Mushroom_2.jpg)](Images/Npcs/TPoses/Mushroom_2.jpg) | [![버섯 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Mushroom_2.jpg)](Images/Npcs/TPoses/Back/Mushroom_2.jpg) |
| ![버섯 마을 액세서리 · 두꺼비 브로치를 살피는 할머니](Images/Npcs/Concepts/Mushroom_3.jpg)<br>**액세서리** · 두꺼비 브로치를 살피는 할머니 | [![버섯 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Mushroom_3.jpg)](Images/Npcs/TPoses/Mushroom_3.jpg) | [![버섯 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Mushroom_3.jpg)](Images/Npcs/TPoses/Back/Mushroom_3.jpg) |
| ![버섯 마을 갑옷 · 겹버섯 판갑을 든 숲지기](Images/Npcs/Concepts/Mushroom_4.jpg)<br>**갑옷** · 겹버섯 판갑을 든 숲지기 | [![버섯 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Mushroom_4.jpg)](Images/Npcs/TPoses/Mushroom_4.jpg) | [![버섯 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Mushroom_4.jpg)](Images/Npcs/TPoses/Back/Mushroom_4.jpg) |
| ![버섯 마을 사건 연출 · 수상한 버섯을 권하는 연구자](Images/Npcs/Concepts/Mushroom_5.jpg)<br>**사건 연출** · 수상한 버섯을 권하는 연구자 | [![버섯 마을 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Mushroom_5.jpg)](Images/Npcs/TPoses/Mushroom_5.jpg) | [![버섯 마을 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Mushroom_5.jpg)](Images/Npcs/TPoses/Back/Mushroom_5.jpg) |
| ![버섯 마을 장갑 · 버섯 자수를 놓은 자줏빛 장갑을 내미는 재봉사](Images/Npcs/Concepts/Mushroom_6.jpg)<br>**장갑** · 버섯 자수를 놓은 자줏빛 장갑을 내미는 재봉사 | [![버섯 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Mushroom_6.jpg)](Images/Npcs/TPoses/Mushroom_6.jpg) | [![버섯 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Mushroom_6.jpg)](Images/Npcs/TPoses/Back/Mushroom_6.jpg) |
| ![버섯 마을 신발 · 포자 밟는 장화를 받쳐 든 청년](Images/Npcs/Concepts/Mushroom_7.jpg)<br>**신발** · 포자 밟는 장화를 받쳐 든 청년 | [![버섯 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Mushroom_7.jpg)](Images/Npcs/TPoses/Mushroom_7.jpg) | [![버섯 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Mushroom_7.jpg)](Images/Npcs/TPoses/Back/Mushroom_7.jpg) |
| ![버섯 마을 여관 · 버섯 수프를 내미는 안주인](Images/Npcs/Concepts/Mushroom_8.jpg)<br>**여관** · 버섯 수프를 내미는 안주인 | [![버섯 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Mushroom_8.jpg)](Images/Npcs/TPoses/Mushroom_8.jpg) | [![버섯 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Mushroom_8.jpg)](Images/Npcs/TPoses/Back/Mushroom_8.jpg) |

## 사막 오아시스

`DesertOasis` · [주민 사진](NPCS.md#사막-오아시스) · [목록](#마을-찾기)

햇볕을 막는 두건과 야자 섬유에 수반의 청록빛을 얹는다. 특수 거래를 제안하는 상인은 금빛 베일과 열린 보석함으로 알아본다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![사막 오아시스 퀘스트 · 사막 지도를 펴는 길잡이](Images/Npcs/Concepts/DesertOasis_0.jpg)<br>**퀘스트** · 사막 지도를 펴는 길잡이 | [![사막 오아시스 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/DesertOasis_0.jpg)](Images/Npcs/TPoses/DesertOasis_0.jpg) | [![사막 오아시스 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DesertOasis_0.jpg)](Images/Npcs/TPoses/Back/DesertOasis_0.jpg) |
| ![사막 오아시스 무기 · 굽은 칼날을 비춰 보는 대장장이](Images/Npcs/Concepts/DesertOasis_1.jpg)<br>**무기** · 굽은 칼날을 비춰 보는 대장장이 | [![사막 오아시스 무기 정면 T포즈](Images/Npcs/TPoses/Preview/DesertOasis_1.jpg)](Images/Npcs/TPoses/DesertOasis_1.jpg) | [![사막 오아시스 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DesertOasis_1.jpg)](Images/Npcs/TPoses/Back/DesertOasis_1.jpg) |
| ![사막 오아시스 투구 · 목 가리개를 단 투구장이](Images/Npcs/Concepts/DesertOasis_2.jpg)<br>**투구** · 목 가리개를 단 투구장이 | [![사막 오아시스 투구 정면 T포즈](Images/Npcs/TPoses/Preview/DesertOasis_2.jpg)](Images/Npcs/TPoses/DesertOasis_2.jpg) | [![사막 오아시스 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DesertOasis_2.jpg)](Images/Npcs/TPoses/Back/DesertOasis_2.jpg) |
| ![사막 오아시스 액세서리 · 터키석 금사슬을 목에 건 세공사](Images/Npcs/Concepts/DesertOasis_3.jpg)<br>**액세서리** · 터키석 금사슬을 목에 건 세공사 | [![사막 오아시스 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/DesertOasis_3.jpg)](Images/Npcs/TPoses/DesertOasis_3.jpg) | [![사막 오아시스 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DesertOasis_3.jpg)](Images/Npcs/TPoses/Back/DesertOasis_3.jpg) |
| ![사막 오아시스 갑옷 · 무지갯빛 천을 펼친 직공](Images/Npcs/Concepts/DesertOasis_4.jpg)<br>**갑옷** · 무지갯빛 천을 펼친 직공 | [![사막 오아시스 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/DesertOasis_4.jpg)](Images/Npcs/TPoses/DesertOasis_4.jpg) | [![사막 오아시스 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DesertOasis_4.jpg)](Images/Npcs/TPoses/Back/DesertOasis_4.jpg) |
| ![사막 오아시스 사건 · 보석함을 여는 신기루 상인](Images/Npcs/Concepts/DesertOasis_5.jpg)<br>**사건** · 보석함을 여는 신기루 상인 | [![사막 오아시스 사건 정면 T포즈](Images/Npcs/TPoses/Preview/DesertOasis_5.jpg)](Images/Npcs/TPoses/DesertOasis_5.jpg) | [![사막 오아시스 사건 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DesertOasis_5.jpg)](Images/Npcs/TPoses/Back/DesertOasis_5.jpg) |
| ![사막 오아시스 장갑 · 금빛 매를 새긴 가죽 장갑을 받쳐 든 매 조련사](Images/Npcs/Concepts/DesertOasis_6.jpg)<br>**장갑** · 금빛 매를 새긴 가죽 장갑을 받쳐 든 매 조련사 | [![사막 오아시스 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/DesertOasis_6.jpg)](Images/Npcs/TPoses/DesertOasis_6.jpg) | [![사막 오아시스 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DesertOasis_6.jpg)](Images/Npcs/TPoses/Back/DesertOasis_6.jpg) |
| ![사막 오아시스 신발 · 야자 그늘 샌들을 내미는 장인](Images/Npcs/Concepts/DesertOasis_7.jpg)<br>**신발** · 야자 그늘 샌들을 내미는 장인 | [![사막 오아시스 신발 정면 T포즈](Images/Npcs/TPoses/Preview/DesertOasis_7.jpg)](Images/Npcs/TPoses/DesertOasis_7.jpg) | [![사막 오아시스 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DesertOasis_7.jpg)](Images/Npcs/TPoses/Back/DesertOasis_7.jpg) |
| ![사막 오아시스 여관 · 민트차를 따르는 복면 주인](Images/Npcs/Concepts/DesertOasis_8.jpg)<br>**여관** · 민트차를 따르는 복면 주인 | [![사막 오아시스 여관 정면 T포즈](Images/Npcs/TPoses/Preview/DesertOasis_8.jpg)](Images/Npcs/TPoses/DesertOasis_8.jpg) | [![사막 오아시스 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DesertOasis_8.jpg)](Images/Npcs/TPoses/Back/DesertOasis_8.jpg) |

## 드워프 광산

`DwarfMine` · [주민 사진](NPCS.md#드워프-광산) · [목록](#마을-찾기)

권양기 톱니를 작은 황동 장식으로 반복한다. 갱도 입구의 등불과 합성 화로의 빛으로 광부와 제련공을 나눈다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![드워프 광산 퀘스트 · 갱도 지도를 든 광산 감독](Images/Npcs/Concepts/DwarfMine_0.jpg)<br>**퀘스트** · 갱도 지도를 든 광산 감독 | [![드워프 광산 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/DwarfMine_0.jpg)](Images/Npcs/TPoses/DwarfMine_0.jpg) | [![드워프 광산 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DwarfMine_0.jpg)](Images/Npcs/TPoses/Back/DwarfMine_0.jpg) |
| ![드워프 광산 무기 · 전투망치를 멘 무기장](Images/Npcs/Concepts/DwarfMine_1.jpg)<br>**무기** · 전투망치를 멘 무기장 | [![드워프 광산 무기 정면 T포즈](Images/Npcs/TPoses/Preview/DwarfMine_1.jpg)](Images/Npcs/TPoses/DwarfMine_1.jpg) | [![드워프 광산 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DwarfMine_1.jpg)](Images/Npcs/TPoses/Back/DwarfMine_1.jpg) |
| ![드워프 광산 투구 · 탄광등 투구를 든 광부](Images/Npcs/Concepts/DwarfMine_2.jpg)<br>**투구** · 탄광등 투구를 든 광부 | [![드워프 광산 투구 정면 T포즈](Images/Npcs/TPoses/Preview/DwarfMine_2.jpg)](Images/Npcs/TPoses/DwarfMine_2.jpg) | [![드워프 광산 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DwarfMine_2.jpg)](Images/Npcs/TPoses/Back/DwarfMine_2.jpg) |
| ![드워프 광산 액세서리 · 금광석 목걸이를 살피는 감정사](Images/Npcs/Concepts/DwarfMine_3.jpg)<br>**액세서리** · 금광석 목걸이를 살피는 감정사 | [![드워프 광산 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/DwarfMine_3.jpg)](Images/Npcs/TPoses/DwarfMine_3.jpg) | [![드워프 광산 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DwarfMine_3.jpg)](Images/Npcs/TPoses/Back/DwarfMine_3.jpg) |
| ![드워프 광산 갑옷 · 룬 각인 갑옷을 든 장인](Images/Npcs/Concepts/DwarfMine_4.jpg)<br>**갑옷** · 룬 각인 갑옷을 든 장인 | [![드워프 광산 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/DwarfMine_4.jpg)](Images/Npcs/TPoses/DwarfMine_4.jpg) | [![드워프 광산 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DwarfMine_4.jpg)](Images/Npcs/TPoses/Back/DwarfMine_4.jpg) |
| ![드워프 광산 사건 연출 · 집게를 쥔 장비 합성공](Images/Npcs/Concepts/DwarfMine_5.jpg)<br>**사건 연출** · 집게를 쥔 장비 합성공 | [![드워프 광산 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/DwarfMine_5.jpg)](Images/Npcs/TPoses/DwarfMine_5.jpg) | [![드워프 광산 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DwarfMine_5.jpg)](Images/Npcs/TPoses/Back/DwarfMine_5.jpg) |
| ![드워프 광산 장갑 · 황동 관절 장갑을 내미는 견습공](Images/Npcs/Concepts/DwarfMine_6.jpg)<br>**장갑** · 황동 관절 장갑을 내미는 견습공 | [![드워프 광산 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/DwarfMine_6.jpg)](Images/Npcs/TPoses/DwarfMine_6.jpg) | [![드워프 광산 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DwarfMine_6.jpg)](Images/Npcs/TPoses/Back/DwarfMine_6.jpg) |
| ![드워프 광산 신발 · 징 박힌 장화를 받쳐 든 노장](Images/Npcs/Concepts/DwarfMine_7.jpg)<br>**신발** · 징 박힌 장화를 받쳐 든 노장 | [![드워프 광산 신발 정면 T포즈](Images/Npcs/TPoses/Preview/DwarfMine_7.jpg)](Images/Npcs/TPoses/DwarfMine_7.jpg) | [![드워프 광산 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DwarfMine_7.jpg)](Images/Npcs/TPoses/Back/DwarfMine_7.jpg) |
| ![드워프 광산 여관 · 톱니 잔을 든 선술집 주인](Images/Npcs/Concepts/DwarfMine_8.jpg)<br>**여관** · 톱니 잔을 든 선술집 주인 | [![드워프 광산 여관 정면 T포즈](Images/Npcs/TPoses/Preview/DwarfMine_8.jpg)](Images/Npcs/TPoses/DwarfMine_8.jpg) | [![드워프 광산 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DwarfMine_8.jpg)](Images/Npcs/TPoses/Back/DwarfMine_8.jpg) |

## 피오르 항구

`PirateHarbor` · [주민 사진](NPCS.md#피오르-항구) · [목록](#마을-찾기)

바닷물에 바랜 군청색에 붉은 띠를 두른다. 망원경을 든 선장은 일거리를 주고, 해도에 컴퍼스를 댄 항해사는 갈 곳을 보여 준다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![피오르 항구 퀘스트 · 망원경을 든 백발 선장](Images/Npcs/Concepts/PirateHarbor_0.jpg)<br>**퀘스트** · 망원경을 든 백발 선장 | [![피오르 항구 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/PirateHarbor_0.jpg)](Images/Npcs/TPoses/PirateHarbor_0.jpg) | [![피오르 항구 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PirateHarbor_0.jpg)](Images/Npcs/TPoses/Back/PirateHarbor_0.jpg) |
| ![피오르 항구 무기 · 순풍의 돛활을 당기는 선원](Images/Npcs/Concepts/PirateHarbor_1.jpg)<br>**무기** · 순풍의 돛활을 당기는 선원 | [![피오르 항구 무기 정면 T포즈](Images/Npcs/TPoses/Preview/PirateHarbor_1.jpg)](Images/Npcs/TPoses/PirateHarbor_1.jpg) | [![피오르 항구 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PirateHarbor_1.jpg)](Images/Npcs/TPoses/Back/PirateHarbor_1.jpg) |
| ![피오르 항구 투구 · 망루의 삼각모를 든 모자장수](Images/Npcs/Concepts/PirateHarbor_2.jpg)<br>**투구** · 망루의 삼각모를 든 모자장수 | [![피오르 항구 투구 정면 T포즈](Images/Npcs/TPoses/Preview/PirateHarbor_2.jpg)](Images/Npcs/TPoses/PirateHarbor_2.jpg) | [![피오르 항구 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PirateHarbor_2.jpg)](Images/Npcs/TPoses/Back/PirateHarbor_2.jpg) |
| ![피오르 항구 액세서리 · 닻 장식을 흔드는 잠수부](Images/Npcs/Concepts/PirateHarbor_3.jpg)<br>**액세서리** · 닻 장식을 흔드는 잠수부 | [![피오르 항구 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/PirateHarbor_3.jpg)](Images/Npcs/TPoses/PirateHarbor_3.jpg) | [![피오르 항구 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PirateHarbor_3.jpg)](Images/Npcs/TPoses/Back/PirateHarbor_3.jpg) |
| ![피오르 항구 갑옷 · 닻 문양 흉갑을 든 경비](Images/Npcs/Concepts/PirateHarbor_4.jpg)<br>**갑옷** · 닻 문양 흉갑을 든 경비 | [![피오르 항구 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/PirateHarbor_4.jpg)](Images/Npcs/TPoses/PirateHarbor_4.jpg) | [![피오르 항구 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PirateHarbor_4.jpg)](Images/Npcs/TPoses/Back/PirateHarbor_4.jpg) |
| ![피오르 항구 사건 연출 · 해도에 항로를 짚는 항해사](Images/Npcs/Concepts/PirateHarbor_5.jpg)<br>**사건 연출** · 해도에 항로를 짚는 항해사 | [![피오르 항구 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/PirateHarbor_5.jpg)](Images/Npcs/TPoses/PirateHarbor_5.jpg) | [![피오르 항구 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PirateHarbor_5.jpg)](Images/Npcs/TPoses/Back/PirateHarbor_5.jpg) |
| ![피오르 항구 장갑 · 밧줄용 가죽 장갑을 내미는 갑판장](Images/Npcs/Concepts/PirateHarbor_6.jpg)<br>**장갑** · 밧줄용 가죽 장갑을 내미는 갑판장 | [![피오르 항구 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/PirateHarbor_6.jpg)](Images/Npcs/TPoses/PirateHarbor_6.jpg) | [![피오르 항구 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PirateHarbor_6.jpg)](Images/Npcs/TPoses/Back/PirateHarbor_6.jpg) |
| ![피오르 항구 신발 · 접는 장화를 받쳐 든 수선공](Images/Npcs/Concepts/PirateHarbor_7.jpg)<br>**신발** · 접는 장화를 받쳐 든 수선공 | [![피오르 항구 신발 정면 T포즈](Images/Npcs/TPoses/Preview/PirateHarbor_7.jpg)](Images/Npcs/TPoses/PirateHarbor_7.jpg) | [![피오르 항구 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PirateHarbor_7.jpg)](Images/Npcs/TPoses/Back/PirateHarbor_7.jpg) |
| ![피오르 항구 여관 · 생선 스튜를 든 부두 주인](Images/Npcs/Concepts/PirateHarbor_8.jpg)<br>**여관** · 생선 스튜를 든 부두 주인 | [![피오르 항구 여관 정면 T포즈](Images/Npcs/TPoses/Preview/PirateHarbor_8.jpg)](Images/Npcs/TPoses/PirateHarbor_8.jpg) | [![피오르 항구 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PirateHarbor_8.jpg)](Images/Npcs/TPoses/Back/PirateHarbor_8.jpg) |

## 마녀 마을

`Witch` · [주민 사진](NPCS.md#마녀-마을) · [목록](#마을-찾기)

갑옷에 가시나무를 엮고 견습생의 굽은 고깔에 가죽띠를 두른다. 노마녀는 봉투의 붉은 밀랍으로, 비약을 권하는 마녀는 노란 눈과 네 가지 병으로 구별한다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![마녀 마을 퀘스트 · 검은 봉투를 든 노마녀](Images/Npcs/Concepts/Witch_0.jpg)<br>**퀘스트** · 검은 봉투를 든 노마녀 | [![마녀 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Witch_0.jpg)](Images/Npcs/TPoses/Witch_0.jpg) | [![마녀 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Witch_0.jpg)](Images/Npcs/TPoses/Back/Witch_0.jpg) |
| ![마녀 마을 무기 · 까마귀 가면의 지팡이 장인](Images/Npcs/Concepts/Witch_1.jpg)<br>**무기** · 까마귀 가면의 지팡이 장인 | [![마녀 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Witch_1.jpg)](Images/Npcs/TPoses/Witch_1.jpg) | [![마녀 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Witch_1.jpg)](Images/Npcs/TPoses/Back/Witch_1.jpg) |
| ![마녀 마을 투구 · 가죽띠를 두른 고깔을 내미는 견습생](Images/Npcs/Concepts/Witch_2.jpg)<br>**투구** · 가죽띠를 두른 고깔을 내미는 견습생 | [![마녀 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Witch_2.jpg)](Images/Npcs/TPoses/Witch_2.jpg) | [![마녀 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Witch_2.jpg)](Images/Npcs/TPoses/Back/Witch_2.jpg) |
| ![마녀 마을 액세서리 · 솥단지 부적을 목에 건 세공사](Images/Npcs/Concepts/Witch_3.jpg)<br>**액세서리** · 솥단지 부적을 목에 건 세공사 | [![마녀 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Witch_3.jpg)](Images/Npcs/TPoses/Witch_3.jpg) | [![마녀 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Witch_3.jpg)](Images/Npcs/TPoses/Back/Witch_3.jpg) |
| ![마녀 마을 갑옷 · 가시나무 갑옷을 든 숲사람](Images/Npcs/Concepts/Witch_4.jpg)<br>**갑옷** · 가시나무 갑옷을 든 숲사람 | [![마녀 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Witch_4.jpg)](Images/Npcs/TPoses/Witch_4.jpg) | [![마녀 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Witch_4.jpg)](Images/Npcs/TPoses/Back/Witch_4.jpg) |
| ![마녀 마을 사건 · 비약 네 병을 권하는 마녀](Images/Npcs/Concepts/Witch_5.jpg)<br>**사건** · 비약 네 병을 권하는 마녀 | [![마녀 마을 사건 정면 T포즈](Images/Npcs/TPoses/Preview/Witch_5.jpg)](Images/Npcs/TPoses/Witch_5.jpg) | [![마녀 마을 사건 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Witch_5.jpg)](Images/Npcs/TPoses/Back/Witch_5.jpg) |
| ![마녀 마을 장갑 · 금빛 덩굴무늬를 수놓은 보라 장갑을 내미는 마법사](Images/Npcs/Concepts/Witch_6.jpg)<br>**장갑** · 금빛 덩굴무늬를 수놓은 보라 장갑을 내미는 마법사 | [![마녀 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Witch_6.jpg)](Images/Npcs/TPoses/Witch_6.jpg) | [![마녀 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Witch_6.jpg)](Images/Npcs/TPoses/Back/Witch_6.jpg) |
| ![마녀 마을 신발 · 포자 장화를 받쳐 든 늪지 길잡이](Images/Npcs/Concepts/Witch_7.jpg)<br>**신발** · 포자 장화를 받쳐 든 늪지 길잡이 | [![마녀 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Witch_7.jpg)](Images/Npcs/TPoses/Witch_7.jpg) | [![마녀 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Witch_7.jpg)](Images/Npcs/TPoses/Back/Witch_7.jpg) |
| ![마녀 마을 여관 · 호박죽을 내미는 안주인](Images/Npcs/Concepts/Witch_8.jpg)<br>**여관** · 호박죽을 내미는 안주인 | [![마녀 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Witch_8.jpg)](Images/Npcs/TPoses/Witch_8.jpg) | [![마녀 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Witch_8.jpg)](Images/Npcs/TPoses/Back/Witch_8.jpg) |

## 공중섬 마을

`SkyIsland` · [주민 사진](NPCS.md#공중섬-마을) · [목록](#마을-찾기)

작은 종탑의 금속 장식과 흰 깃을 비행단 제복에 단다. 바람의 깃털을 주는 독수리는 사람과 같은 높이에서 눈을 마주친다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![공중섬 마을 퀘스트 · 종을 울리는 안개빛 사제](Images/Npcs/Concepts/SkyIsland_0.jpg)<br>**퀘스트** · 종을 울리는 안개빛 사제 | [![공중섬 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/SkyIsland_0.jpg)](Images/Npcs/TPoses/SkyIsland_0.jpg) | [![공중섬 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SkyIsland_0.jpg)](Images/Npcs/TPoses/Back/SkyIsland_0.jpg) |
| ![공중섬 마을 무기 · 은깃 검을 살피는 조련사](Images/Npcs/Concepts/SkyIsland_1.jpg)<br>**무기** · 은깃 검을 살피는 조련사 | [![공중섬 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/SkyIsland_1.jpg)](Images/Npcs/TPoses/SkyIsland_1.jpg) | [![공중섬 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SkyIsland_1.jpg)](Images/Npcs/TPoses/Back/SkyIsland_1.jpg) |
| ![공중섬 마을 투구 · 흰독수리 이마띠를 든 비행사](Images/Npcs/Concepts/SkyIsland_2.jpg)<br>**투구** · 흰독수리 이마띠를 든 비행사 | [![공중섬 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/SkyIsland_2.jpg)](Images/Npcs/TPoses/SkyIsland_2.jpg) | [![공중섬 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SkyIsland_2.jpg)](Images/Npcs/TPoses/Back/SkyIsland_2.jpg) |
| ![공중섬 마을 액세서리 · 종탑 목걸이를 든 세공사](Images/Npcs/Concepts/SkyIsland_3.jpg)<br>**액세서리** · 종탑 목걸이를 든 세공사 | [![공중섬 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/SkyIsland_3.jpg)](Images/Npcs/TPoses/SkyIsland_3.jpg) | [![공중섬 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SkyIsland_3.jpg)](Images/Npcs/TPoses/Back/SkyIsland_3.jpg) |
| ![공중섬 마을 갑옷 · 은빛 흉갑을 입은 비행대장](Images/Npcs/Concepts/SkyIsland_4.jpg)<br>**갑옷** · 은빛 흉갑을 입은 비행대장 | [![공중섬 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/SkyIsland_4.jpg)](Images/Npcs/TPoses/SkyIsland_4.jpg) | [![공중섬 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SkyIsland_4.jpg)](Images/Npcs/TPoses/Back/SkyIsland_4.jpg) |
| ![공중섬 마을 사건 · 바람의 깃털을 주는 독수리](Images/Npcs/Concepts/SkyIsland_5.jpg)<br>**사건** · 바람의 깃털을 주는 독수리 | [![날개를 펼친 독수리 정면 T포즈](Images/Npcs/TPoses/Preview/SkyIsland_5.jpg)](Images/Npcs/TPoses/SkyIsland_5.jpg) | [![날개를 펼친 독수리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SkyIsland_5.jpg)](Images/Npcs/TPoses/Back/SkyIsland_5.jpg) |
| ![공중섬 마을 장갑 · 날개를 새긴 활강 장갑을 내미는 조종사](Images/Npcs/Concepts/SkyIsland_6.jpg)<br>**장갑** · 날개를 새긴 활강 장갑을 내미는 조종사 | [![공중섬 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/SkyIsland_6.jpg)](Images/Npcs/TPoses/SkyIsland_6.jpg) | [![공중섬 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SkyIsland_6.jpg)](Images/Npcs/TPoses/Back/SkyIsland_6.jpg) |
| ![공중섬 마을 신발 · 영구동토 장화를 받쳐 든 노장](Images/Npcs/Concepts/SkyIsland_7.jpg)<br>**신발** · 영구동토 장화를 받쳐 든 노장 | [![공중섬 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/SkyIsland_7.jpg)](Images/Npcs/TPoses/SkyIsland_7.jpg) | [![공중섬 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SkyIsland_7.jpg)](Images/Npcs/TPoses/Back/SkyIsland_7.jpg) |
| ![공중섬 마을 여관 · 구름빵과 차를 든 안주인](Images/Npcs/Concepts/SkyIsland_8.jpg)<br>**여관** · 구름빵과 차를 든 안주인 | [![공중섬 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/SkyIsland_8.jpg)](Images/Npcs/TPoses/SkyIsland_8.jpg) | [![공중섬 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SkyIsland_8.jpg)](Images/Npcs/TPoses/Back/SkyIsland_8.jpg) |

## 세계수 마을

`WorldTree` · [주민 사진](NPCS.md#세계수-마을) · [목록](#마을-찾기)

막 돋은 잎에서 굵은 뿌리까지 나무의 성장 단계를 옷과 몸에 나눠 쓴다. 어린 정령의 씨앗은 나이테 반지와 같은 황금색이다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![세계수 마을 퀘스트 · 잎사귀 의뢰서를 든 순찰대장](Images/Npcs/Concepts/WorldTree_0.jpg)<br>**퀘스트** · 잎사귀 의뢰서를 든 순찰대장 | [![세계수 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/WorldTree_0.jpg)](Images/Npcs/TPoses/WorldTree_0.jpg) | [![세계수 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WorldTree_0.jpg)](Images/Npcs/TPoses/Back/WorldTree_0.jpg) |
| ![세계수 마을 무기 · 살아 있는 가지를 휘는 궁수](Images/Npcs/Concepts/WorldTree_1.jpg)<br>**무기** · 살아 있는 가지를 휘는 궁수 | [![세계수 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/WorldTree_1.jpg)](Images/Npcs/TPoses/WorldTree_1.jpg) | [![세계수 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WorldTree_1.jpg)](Images/Npcs/TPoses/Back/WorldTree_1.jpg) |
| ![세계수 마을 투구 · 누빔 안감의 나무 투구를 안은 숲지기](Images/Npcs/Concepts/WorldTree_2.jpg)<br>**투구** · 누빔 안감의 나무 투구를 안은 숲지기 | [![세계수 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/WorldTree_2.jpg)](Images/Npcs/TPoses/WorldTree_2.jpg) | [![세계수 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WorldTree_2.jpg)](Images/Npcs/TPoses/Back/WorldTree_2.jpg) |
| ![세계수 마을 액세서리 · 나이테 반지를 낀 고목 정령](Images/Npcs/Concepts/WorldTree_3.jpg)<br>**액세서리** · 나이테 반지를 낀 고목 정령 | [![세계수 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/WorldTree_3.jpg)](Images/Npcs/TPoses/WorldTree_3.jpg) | [![세계수 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WorldTree_3.jpg)](Images/Npcs/TPoses/Back/WorldTree_3.jpg) |
| ![세계수 마을 갑옷 · 뿌리내린 외투를 펼친 재단사](Images/Npcs/Concepts/WorldTree_4.jpg)<br>**갑옷** · 뿌리내린 외투를 펼친 재단사 | [![세계수 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/WorldTree_4.jpg)](Images/Npcs/TPoses/WorldTree_4.jpg) | [![세계수 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WorldTree_4.jpg)](Images/Npcs/TPoses/Back/WorldTree_4.jpg) |
| ![세계수 마을 사건 연출 · 씨앗을 받쳐 든 나무정령](Images/Npcs/Concepts/WorldTree_5.jpg)<br>**사건 연출** · 씨앗을 받쳐 든 나무정령 | [![세계수 마을 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/WorldTree_5.jpg)](Images/Npcs/TPoses/WorldTree_5.jpg) | [![세계수 마을 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WorldTree_5.jpg)](Images/Npcs/TPoses/Back/WorldTree_5.jpg) |
| ![세계수 마을 장갑 · 고사리 자수 장갑을 받쳐 든 할머니](Images/Npcs/Concepts/WorldTree_6.jpg)<br>**장갑** · 고사리 자수 장갑을 받쳐 든 할머니 | [![세계수 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/WorldTree_6.jpg)](Images/Npcs/TPoses/WorldTree_6.jpg) | [![세계수 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WorldTree_6.jpg)](Images/Npcs/TPoses/Back/WorldTree_6.jpg) |
| ![세계수 마을 신발 · 덩굴 끈 장화를 받쳐 든 추적자](Images/Npcs/Concepts/WorldTree_7.jpg)<br>**신발** · 덩굴 끈 장화를 받쳐 든 추적자 | [![세계수 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/WorldTree_7.jpg)](Images/Npcs/TPoses/WorldTree_7.jpg) | [![세계수 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WorldTree_7.jpg)](Images/Npcs/TPoses/Back/WorldTree_7.jpg) |
| ![세계수 마을 여관 · 도토리빵을 건네는 안주인](Images/Npcs/Concepts/WorldTree_8.jpg)<br>**여관** · 도토리빵을 건네는 안주인 | [![세계수 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/WorldTree_8.jpg)](Images/Npcs/TPoses/WorldTree_8.jpg) | [![세계수 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WorldTree_8.jpg)](Images/Npcs/TPoses/Back/WorldTree_8.jpg) |

## 벚꽃 마을

`CherryBlossom` · [주민 사진](NPCS.md#벚꽃-마을) · [목록](#마을-찾기)

누각 처마의 금선을 옷깃과 투구 가장자리에 두른다. 꽃잎이 가득한 옷 사이에서 두 손을 잇는 붉은 실 한 줄만 또렷하게 남긴다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![벚꽃 마을 퀘스트 · 꽃잎 봉투를 든 누각 서기](Images/Npcs/Concepts/CherryBlossom_0.jpg)<br>**퀘스트** · 꽃잎 봉투를 든 누각 서기 | [![벚꽃 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/CherryBlossom_0.jpg)](Images/Npcs/TPoses/CherryBlossom_0.jpg) | [![벚꽃 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/CherryBlossom_0.jpg)](Images/Npcs/TPoses/Back/CherryBlossom_0.jpg) |
| ![벚꽃 마을 무기 · 벚꽃 코등이를 단 검장](Images/Npcs/Concepts/CherryBlossom_1.jpg)<br>**무기** · 벚꽃 코등이를 단 검장 | [![벚꽃 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/CherryBlossom_1.jpg)](Images/Npcs/TPoses/CherryBlossom_1.jpg) | [![벚꽃 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/CherryBlossom_1.jpg)](Images/Npcs/TPoses/Back/CherryBlossom_1.jpg) |
| ![벚꽃 마을 투구 · 붉게 옻칠한 투구를 내미는 노장](Images/Npcs/Concepts/CherryBlossom_2.jpg)<br>**투구** · 붉게 옻칠한 투구를 내미는 노장 | [![벚꽃 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/CherryBlossom_2.jpg)](Images/Npcs/TPoses/CherryBlossom_2.jpg) | [![벚꽃 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/CherryBlossom_2.jpg)](Images/Npcs/TPoses/Back/CherryBlossom_2.jpg) |
| ![벚꽃 마을 액세서리 · 꽃술 비녀를 내미는 세공사](Images/Npcs/Concepts/CherryBlossom_3.jpg)<br>**액세서리** · 꽃술 비녀를 내미는 세공사 | [![벚꽃 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/CherryBlossom_3.jpg)](Images/Npcs/TPoses/CherryBlossom_3.jpg) | [![벚꽃 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/CherryBlossom_3.jpg)](Images/Npcs/TPoses/Back/CherryBlossom_3.jpg) |
| ![벚꽃 마을 갑옷 · 겹벚꽃 누비옷을 펼친 재단사](Images/Npcs/Concepts/CherryBlossom_4.jpg)<br>**갑옷** · 겹벚꽃 누비옷을 펼친 재단사 | [![벚꽃 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/CherryBlossom_4.jpg)](Images/Npcs/TPoses/CherryBlossom_4.jpg) | [![벚꽃 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/CherryBlossom_4.jpg)](Images/Npcs/TPoses/Back/CherryBlossom_4.jpg) |
| ![벚꽃 마을 사건 연출 · 붉은 실을 잇는 인연지기](Images/Npcs/Concepts/CherryBlossom_5.jpg)<br>**사건 연출** · 붉은 실을 잇는 인연지기 | [![벚꽃 마을 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/CherryBlossom_5.jpg)](Images/Npcs/TPoses/CherryBlossom_5.jpg) | [![벚꽃 마을 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/CherryBlossom_5.jpg)](Images/Npcs/TPoses/Back/CherryBlossom_5.jpg) |
| ![벚꽃 마을 장갑 · 금빛 낙엽을 수놓은 붉은 비단장갑을 내미는 자수공](Images/Npcs/Concepts/CherryBlossom_6.jpg)<br>**장갑** · 금빛 낙엽을 수놓은 붉은 비단장갑을 내미는 자수공 | [![벚꽃 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/CherryBlossom_6.jpg)](Images/Npcs/TPoses/CherryBlossom_6.jpg) | [![벚꽃 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/CherryBlossom_6.jpg)](Images/Npcs/TPoses/Back/CherryBlossom_6.jpg) |
| ![벚꽃 마을 신발 · 꽃무늬 갖신을 받쳐 든 장인](Images/Npcs/Concepts/CherryBlossom_7.jpg)<br>**신발** · 꽃무늬 갖신을 받쳐 든 장인 | [![벚꽃 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/CherryBlossom_7.jpg)](Images/Npcs/TPoses/CherryBlossom_7.jpg) | [![벚꽃 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/CherryBlossom_7.jpg)](Images/Npcs/TPoses/Back/CherryBlossom_7.jpg) |
| ![벚꽃 마을 여관 · 분홍 떡과 차를 든 안주인](Images/Npcs/Concepts/CherryBlossom_8.jpg)<br>**여관** · 분홍 떡과 차를 든 안주인 | [![벚꽃 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/CherryBlossom_8.jpg)](Images/Npcs/TPoses/CherryBlossom_8.jpg) | [![벚꽃 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/CherryBlossom_8.jpg)](Images/Npcs/TPoses/Back/CherryBlossom_8.jpg) |

## 대나무 마을

`Bamboo` · [주민 사진](NPCS.md#대나무-마을) · [목록](#마을-찾기)

죽간에서 찰갑까지 대나무 마디를 반복한다. 장비를 보여 주는 상인들 사이에서 사범은 빈손으로 포권한다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![대나무 마을 퀘스트 · 죽간을 펼친 백발 현자](Images/Npcs/Concepts/Bamboo_0.jpg)<br>**퀘스트** · 죽간을 펼친 백발 현자 | [![대나무 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Bamboo_0.jpg)](Images/Npcs/TPoses/Bamboo_0.jpg) | [![대나무 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Bamboo_0.jpg)](Images/Npcs/TPoses/Back/Bamboo_0.jpg) |
| ![대나무 마을 무기 · 대나무 칼집의 복면 검객](Images/Npcs/Concepts/Bamboo_1.jpg)<br>**무기** · 대나무 칼집의 복면 검객 | [![대나무 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Bamboo_1.jpg)](Images/Npcs/TPoses/Bamboo_1.jpg) | [![대나무 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Bamboo_1.jpg)](Images/Npcs/TPoses/Back/Bamboo_1.jpg) |
| ![대나무 마을 투구 · 삿갓 투구를 든 대나무 장인](Images/Npcs/Concepts/Bamboo_2.jpg)<br>**투구** · 삿갓 투구를 든 대나무 장인 | [![대나무 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Bamboo_2.jpg)](Images/Npcs/TPoses/Bamboo_2.jpg) | [![대나무 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Bamboo_2.jpg)](Images/Npcs/TPoses/Back/Bamboo_2.jpg) |
| ![대나무 마을 액세서리 · 옥 노리개를 든 세공사](Images/Npcs/Concepts/Bamboo_3.jpg)<br>**액세서리** · 옥 노리개를 든 세공사 | [![대나무 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Bamboo_3.jpg)](Images/Npcs/TPoses/Bamboo_3.jpg) | [![대나무 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Bamboo_3.jpg)](Images/Npcs/TPoses/Back/Bamboo_3.jpg) |
| ![대나무 마을 갑옷 · 대쪽 찰갑을 만든 장인](Images/Npcs/Concepts/Bamboo_4.jpg)<br>**갑옷** · 대쪽 찰갑을 만든 장인 | [![대나무 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Bamboo_4.jpg)](Images/Npcs/TPoses/Bamboo_4.jpg) | [![대나무 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Bamboo_4.jpg)](Images/Npcs/TPoses/Back/Bamboo_4.jpg) |
| ![대나무 마을 사건 · 포권하는 맨손 권법 사범](Images/Npcs/Concepts/Bamboo_5.jpg)<br>**사건** · 포권하는 맨손 권법 사범 | [![대나무 마을 사건 정면 T포즈](Images/Npcs/TPoses/Preview/Bamboo_5.jpg)](Images/Npcs/TPoses/Bamboo_5.jpg) | [![대나무 마을 사건 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Bamboo_5.jpg)](Images/Npcs/TPoses/Back/Bamboo_5.jpg) |
| ![대나무 마을 장갑 · 상아색 낙엽 비단장갑을 받쳐 든 재봉사](Images/Npcs/Concepts/Bamboo_6.jpg)<br>**장갑** · 상아색 낙엽 비단장갑을 받쳐 든 재봉사 | [![대나무 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Bamboo_6.jpg)](Images/Npcs/TPoses/Bamboo_6.jpg) | [![대나무 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Bamboo_6.jpg)](Images/Npcs/TPoses/Back/Bamboo_6.jpg) |
| ![대나무 마을 신발 · 댓잎 짚신을 받쳐 든 짚공예가](Images/Npcs/Concepts/Bamboo_7.jpg)<br>**신발** · 댓잎 짚신을 받쳐 든 짚공예가 | [![대나무 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Bamboo_7.jpg)](Images/Npcs/TPoses/Bamboo_7.jpg) | [![대나무 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Bamboo_7.jpg)](Images/Npcs/TPoses/Back/Bamboo_7.jpg) |
| ![대나무 마을 여관 · 죽통 도시락을 든 주인](Images/Npcs/Concepts/Bamboo_8.jpg)<br>**여관** · 죽통 도시락을 든 주인 | [![대나무 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Bamboo_8.jpg)](Images/Npcs/TPoses/Bamboo_8.jpg) | [![대나무 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Bamboo_8.jpg)](Images/Npcs/TPoses/Back/Bamboo_8.jpg) |

## 빙하 마을

`Glacier` · [주민 사진](NPCS.md#빙하-마을) · [목록](#마을-찾기)

커다란 어깨와 푸른 피부로 거인을 구별한다. 인간 장인의 손에는 빙벽을 닮은 푸른 결정과 하얀 서리가 남는다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![빙하 마을 퀘스트 · 석판을 든 얼음거인 예언자](Images/Npcs/Concepts/Glacier_0.jpg)<br>**퀘스트** · 석판을 든 얼음거인 예언자 | [![빙하 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Glacier_0.jpg)](Images/Npcs/TPoses/Glacier_0.jpg) | [![빙하 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Glacier_0.jpg)](Images/Npcs/TPoses/Back/Glacier_0.jpg) |
| ![빙하 마을 무기 · 푸른 첨탑 지팡이를 든 무기장](Images/Npcs/Concepts/Glacier_1.jpg)<br>**무기** · 푸른 첨탑 지팡이를 든 무기장 | [![빙하 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Glacier_1.jpg)](Images/Npcs/TPoses/Glacier_1.jpg) | [![빙하 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Glacier_1.jpg)](Images/Npcs/TPoses/Back/Glacier_1.jpg) |
| ![빙하 마을 투구 · 코 가리개 투구를 든 전사](Images/Npcs/Concepts/Glacier_2.jpg)<br>**투구** · 코 가리개 투구를 든 전사 | [![빙하 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Glacier_2.jpg)](Images/Npcs/TPoses/Glacier_2.jpg) | [![빙하 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Glacier_2.jpg)](Images/Npcs/TPoses/Back/Glacier_2.jpg) |
| ![빙하 마을 액세서리 · 얼음 송곳니 목걸이를 착용한 세공사](Images/Npcs/Concepts/Glacier_3.jpg)<br>**액세서리** · 얼음 송곳니 목걸이를 착용한 세공사 | [![빙하 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Glacier_3.jpg)](Images/Npcs/TPoses/Glacier_3.jpg) | [![빙하 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Glacier_3.jpg)](Images/Npcs/TPoses/Back/Glacier_3.jpg) |
| ![빙하 마을 갑옷 · 서리 흉갑을 든 거인 대장](Images/Npcs/Concepts/Glacier_4.jpg)<br>**갑옷** · 서리 흉갑을 든 거인 대장 | [![빙하 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Glacier_4.jpg)](Images/Npcs/TPoses/Glacier_4.jpg) | [![빙하 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Glacier_4.jpg)](Images/Npcs/TPoses/Back/Glacier_4.jpg) |
| ![빙하 마을 사건 연출 · 검에 냉기를 새기는 각인사](Images/Npcs/Concepts/Glacier_5.jpg)<br>**사건 연출** · 검에 냉기를 새기는 각인사 | [![빙하 마을 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Glacier_5.jpg)](Images/Npcs/TPoses/Glacier_5.jpg) | [![빙하 마을 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Glacier_5.jpg)](Images/Npcs/TPoses/Back/Glacier_5.jpg) |
| ![빙하 마을 장갑 · 털을 덧댄 가죽 장갑을 내미는 사냥꾼](Images/Npcs/Concepts/Glacier_6.jpg)<br>**장갑** · 털을 덧댄 가죽 장갑을 내미는 사냥꾼 | [![빙하 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Glacier_6.jpg)](Images/Npcs/TPoses/Glacier_6.jpg) | [![빙하 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Glacier_6.jpg)](Images/Npcs/TPoses/Back/Glacier_6.jpg) |
| ![빙하 마을 신발 · 영구동토 장화를 받쳐 든 노인](Images/Npcs/Concepts/Glacier_7.jpg)<br>**신발** · 영구동토 장화를 받쳐 든 노인 | [![빙하 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Glacier_7.jpg)](Images/Npcs/TPoses/Glacier_7.jpg) | [![빙하 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Glacier_7.jpg)](Images/Npcs/TPoses/Back/Glacier_7.jpg) |
| ![빙하 마을 여관 · 뜨거운 스튜를 든 주인](Images/Npcs/Concepts/Glacier_8.jpg)<br>**여관** · 뜨거운 스튜를 든 주인 | [![빙하 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Glacier_8.jpg)](Images/Npcs/TPoses/Glacier_8.jpg) | [![빙하 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Glacier_8.jpg)](Images/Npcs/TPoses/Back/Glacier_8.jpg) |

## 소금호수 마을

`SaltLake` · [주민 사진](NPCS.md#소금호수-마을) · [목록](#마을-찾기)

소금 결정처럼 밝은 옷감에 옅은 물빛을 입힌다. 호수에 비친 여행자는 수면에 일그러지는 외곽선만 공통으로 두고 얼굴은 플레이어에 따라 달라진다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![소금호수 마을 퀘스트 · 소금길 지도를 든 길잡이](Images/Npcs/Concepts/SaltLake_0.jpg)<br>**퀘스트** · 소금길 지도를 든 길잡이 | [![소금호수 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/SaltLake_0.jpg)](Images/Npcs/TPoses/SaltLake_0.jpg) | [![소금호수 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SaltLake_0.jpg)](Images/Npcs/TPoses/Back/SaltLake_0.jpg) |
| ![소금호수 마을 무기 · 작살을 가는 어부](Images/Npcs/Concepts/SaltLake_1.jpg)<br>**무기** · 작살을 가는 어부 | [![소금호수 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/SaltLake_1.jpg)](Images/Npcs/TPoses/SaltLake_1.jpg) | [![소금호수 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SaltLake_1.jpg)](Images/Npcs/TPoses/Back/SaltLake_1.jpg) |
| ![소금호수 마을 투구 · 은백색 투구를 받쳐 든 장인](Images/Npcs/Concepts/SaltLake_2.jpg)<br>**투구** · 은백색 투구를 받쳐 든 장인 | [![소금호수 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/SaltLake_2.jpg)](Images/Npcs/TPoses/SaltLake_2.jpg) | [![소금호수 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SaltLake_2.jpg)](Images/Npcs/TPoses/Back/SaltLake_2.jpg) |
| ![소금호수 마을 액세서리 · 소금 결정 목걸이를 건 세공사](Images/Npcs/Concepts/SaltLake_3.jpg)<br>**액세서리** · 소금 결정 목걸이를 건 세공사 | [![소금호수 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/SaltLake_3.jpg)](Images/Npcs/TPoses/SaltLake_3.jpg) | [![소금호수 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SaltLake_3.jpg)](Images/Npcs/TPoses/Back/SaltLake_3.jpg) |
| ![소금호수 마을 갑옷 · 갈라진 수정갑을 든 장인](Images/Npcs/Concepts/SaltLake_4.jpg)<br>**갑옷** · 갈라진 수정갑을 든 장인 | [![소금호수 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/SaltLake_4.jpg)](Images/Npcs/TPoses/SaltLake_4.jpg) | [![소금호수 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SaltLake_4.jpg)](Images/Npcs/TPoses/Back/SaltLake_4.jpg) |
| ![소금호수 마을 사건 · 호수에 비친 나](Images/Npcs/Concepts/SaltLake_5.jpg)<br>**사건** · 호수에 비친 나 | [![소금호수 마을 사건 정면 T포즈](Images/Npcs/TPoses/Preview/SaltLake_5.jpg)](Images/Npcs/TPoses/SaltLake_5.jpg) | [![소금호수 마을 사건 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SaltLake_5.jpg)](Images/Npcs/TPoses/Back/SaltLake_5.jpg) |
| ![소금호수 마을 장갑 · 결정 무늬 손싸개를 펼쳐 보이는 직조공](Images/Npcs/Concepts/SaltLake_6.jpg)<br>**장갑** · 결정 무늬 손싸개를 펼쳐 보이는 직조공 | [![소금호수 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/SaltLake_6.jpg)](Images/Npcs/TPoses/SaltLake_6.jpg) | [![소금호수 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SaltLake_6.jpg)](Images/Npcs/TPoses/Back/SaltLake_6.jpg) |
| ![소금호수 마을 신발 · 흰 장화를 받쳐 든 염전 일꾼](Images/Npcs/Concepts/SaltLake_7.jpg)<br>**신발** · 흰 장화를 받쳐 든 염전 일꾼 | [![소금호수 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/SaltLake_7.jpg)](Images/Npcs/TPoses/SaltLake_7.jpg) | [![소금호수 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SaltLake_7.jpg)](Images/Npcs/TPoses/Back/SaltLake_7.jpg) |
| ![소금호수 마을 여관 · 소금구이를 내미는 주인](Images/Npcs/Concepts/SaltLake_8.jpg)<br>**여관** · 소금구이를 내미는 주인 | [![소금호수 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/SaltLake_8.jpg)](Images/Npcs/TPoses/SaltLake_8.jpg) | [![소금호수 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/SaltLake_8.jpg)](Images/Npcs/TPoses/Back/SaltLake_8.jpg) |

## 고블린 고물상

`GoblinJunk` · [주민 사진](NPCS.md#고블린-고물상) · [목록](#마을-찾기)

버린 물건이 곧 가게 간판이다. 투구는 고철 조각을 이어 만들고 장화 밑창에는 용수철을 단다. 고블린의 긴 귀는 머리 쓰개 바깥으로 드러낸다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![고블린 고물상 퀘스트 · 못 박힌 의뢰판을 든 마법사](Images/Npcs/Concepts/GoblinJunk_0.jpg)<br>**퀘스트** · 못 박힌 의뢰판을 든 마법사 | [![고블린 고물상 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/GoblinJunk_0.jpg)](Images/Npcs/TPoses/GoblinJunk_0.jpg) | [![고블린 고물상 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/GoblinJunk_0.jpg)](Images/Npcs/TPoses/Back/GoblinJunk_0.jpg) |
| ![고블린 고물상 무기 · 고철 회수통을 든 칼잡이](Images/Npcs/Concepts/GoblinJunk_1.jpg)<br>**무기** · 고철 회수통을 든 칼잡이 | [![고블린 고물상 무기 정면 T포즈](Images/Npcs/TPoses/Preview/GoblinJunk_1.jpg)](Images/Npcs/TPoses/GoblinJunk_1.jpg) | [![고블린 고물상 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/GoblinJunk_1.jpg)](Images/Npcs/TPoses/Back/GoblinJunk_1.jpg) |
| ![고블린 고물상 투구 · 철판을 이어 만든 투구를 치켜든 땜장이](Images/Npcs/Concepts/GoblinJunk_2.jpg)<br>**투구** · 철판을 이어 만든 투구를 치켜든 땜장이 | [![고블린 고물상 투구 정면 T포즈](Images/Npcs/TPoses/Preview/GoblinJunk_2.jpg)](Images/Npcs/TPoses/GoblinJunk_2.jpg) | [![고블린 고물상 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/GoblinJunk_2.jpg)](Images/Npcs/TPoses/Back/GoblinJunk_2.jpg) |
| ![고블린 고물상 액세서리 · 불안정한 시계를 흔드는 노파](Images/Npcs/Concepts/GoblinJunk_3.jpg)<br>**액세서리** · 불안정한 시계를 흔드는 노파 | [![고블린 고물상 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/GoblinJunk_3.jpg)](Images/Npcs/TPoses/GoblinJunk_3.jpg) | [![고블린 고물상 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/GoblinJunk_3.jpg)](Images/Npcs/TPoses/Back/GoblinJunk_3.jpg) |
| ![고블린 고물상 갑옷 · 철판 흉갑을 든 갑주장이](Images/Npcs/Concepts/GoblinJunk_4.jpg)<br>**갑옷** · 철판 흉갑을 든 갑주장이 | [![고블린 고물상 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/GoblinJunk_4.jpg)](Images/Npcs/TPoses/GoblinJunk_4.jpg) | [![고블린 고물상 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/GoblinJunk_4.jpg)](Images/Npcs/TPoses/Back/GoblinJunk_4.jpg) |
| ![고블린 고물상 사건 · 두 도끼를 맞바꾸는 고물상](Images/Npcs/Concepts/GoblinJunk_5.jpg)<br>**사건** · 두 도끼를 맞바꾸는 고물상 | [![고블린 고물상 사건 정면 T포즈](Images/Npcs/TPoses/Preview/GoblinJunk_5.jpg)](Images/Npcs/TPoses/GoblinJunk_5.jpg) | [![고블린 고물상 사건 후면 T포즈](Images/Npcs/TPoses/Back/Preview/GoblinJunk_5.jpg)](Images/Npcs/TPoses/Back/GoblinJunk_5.jpg) |
| ![고블린 고물상 장갑 · 리벳 장갑을 받쳐 든 세공사](Images/Npcs/Concepts/GoblinJunk_6.jpg)<br>**장갑** · 리벳 장갑을 받쳐 든 세공사 | [![고블린 고물상 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/GoblinJunk_6.jpg)](Images/Npcs/TPoses/GoblinJunk_6.jpg) | [![고블린 고물상 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/GoblinJunk_6.jpg)](Images/Npcs/TPoses/Back/GoblinJunk_6.jpg) |
| ![고블린 고물상 신발 · 용수철 장화를 받쳐 든 수선공](Images/Npcs/Concepts/GoblinJunk_7.jpg)<br>**신발** · 용수철 장화를 받쳐 든 수선공 | [![고블린 고물상 신발 정면 T포즈](Images/Npcs/TPoses/Preview/GoblinJunk_7.jpg)](Images/Npcs/TPoses/GoblinJunk_7.jpg) | [![고블린 고물상 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/GoblinJunk_7.jpg)](Images/Npcs/TPoses/Back/GoblinJunk_7.jpg) |
| ![고블린 고물상 여관 · 냄비 모자를 쓴 안주인](Images/Npcs/Concepts/GoblinJunk_8.jpg)<br>**여관** · 냄비 모자를 쓴 안주인 | [![고블린 고물상 여관 정면 T포즈](Images/Npcs/TPoses/Preview/GoblinJunk_8.jpg)](Images/Npcs/TPoses/GoblinJunk_8.jpg) | [![고블린 고물상 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/GoblinJunk_8.jpg)](Images/Npcs/TPoses/Back/GoblinJunk_8.jpg) |

## 오크 부족

`OrcTribe` · [주민 사진](NPCS.md#오크-부족) · [목록](#마을-찾기)

적토색 군기와 거친 들소뿔로 어깨선을 넓힌다. 족장의 황동 엄니 고리와 북잡이의 흰 손자국은 갑옷 위에서도 눈에 띈다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![오크 부족 퀘스트 · 가죽 의뢰서를 펴는 붉은 족장](Images/Npcs/Concepts/OrcTribe_0.jpg)<br>**퀘스트** · 가죽 의뢰서를 펴는 붉은 족장 | [![오크 부족 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/OrcTribe_0.jpg)](Images/Npcs/TPoses/OrcTribe_0.jpg) | [![오크 부족 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/OrcTribe_0.jpg)](Images/Npcs/TPoses/Back/OrcTribe_0.jpg) |
| ![오크 부족 무기 · 흑철 도끼를 멘 트롤](Images/Npcs/Concepts/OrcTribe_1.jpg)<br>**무기** · 흑철 도끼를 멘 트롤 | [![오크 부족 무기 정면 T포즈](Images/Npcs/TPoses/Preview/OrcTribe_1.jpg)](Images/Npcs/TPoses/OrcTribe_1.jpg) | [![오크 부족 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/OrcTribe_1.jpg)](Images/Npcs/TPoses/Back/OrcTribe_1.jpg) |
| ![오크 부족 투구 · 들소뿔 전투관을 든 오크](Images/Npcs/Concepts/OrcTribe_2.jpg)<br>**투구** · 들소뿔 전투관을 든 오크 | [![오크 부족 투구 정면 T포즈](Images/Npcs/TPoses/Preview/OrcTribe_2.jpg)](Images/Npcs/TPoses/OrcTribe_2.jpg) | [![오크 부족 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/OrcTribe_2.jpg)](Images/Npcs/TPoses/Back/OrcTribe_2.jpg) |
| ![오크 부족 액세서리 · 송곳니를 꿴 고블린](Images/Npcs/Concepts/OrcTribe_3.jpg)<br>**액세서리** · 송곳니를 꿴 고블린 | [![오크 부족 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/OrcTribe_3.jpg)](Images/Npcs/TPoses/OrcTribe_3.jpg) | [![오크 부족 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/OrcTribe_3.jpg)](Images/Npcs/TPoses/Back/OrcTribe_3.jpg) |
| ![오크 부족 갑옷 · 찢긴 군기 흉갑을 든 전사](Images/Npcs/Concepts/OrcTribe_4.jpg)<br>**갑옷** · 찢긴 군기 흉갑을 든 전사 | [![오크 부족 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/OrcTribe_4.jpg)](Images/Npcs/TPoses/OrcTribe_4.jpg) | [![오크 부족 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/OrcTribe_4.jpg)](Images/Npcs/TPoses/Back/OrcTribe_4.jpg) |
| ![오크 부족 사건 · 전쟁 북을 치는 오크 용병](Images/Npcs/Concepts/OrcTribe_5.jpg)<br>**사건** · 전쟁 북을 치는 오크 용병 | [![오크 부족 사건 정면 T포즈](Images/Npcs/TPoses/Preview/OrcTribe_5.jpg)](Images/Npcs/TPoses/OrcTribe_5.jpg) | [![오크 부족 사건 후면 T포즈](Images/Npcs/TPoses/Back/Preview/OrcTribe_5.jpg)](Images/Npcs/TPoses/Back/OrcTribe_5.jpg) |
| ![오크 부족 장갑 · 뼈마디 장갑을 두 손에 올린 전사](Images/Npcs/Concepts/OrcTribe_6.jpg)<br>**장갑** · 뼈마디 장갑을 두 손에 올린 전사 | [![오크 부족 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/OrcTribe_6.jpg)](Images/Npcs/TPoses/OrcTribe_6.jpg) | [![오크 부족 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/OrcTribe_6.jpg)](Images/Npcs/TPoses/Back/OrcTribe_6.jpg) |
| ![오크 부족 신발 · 들소가죽 장화를 받쳐 든 사냥꾼](Images/Npcs/Concepts/OrcTribe_7.jpg)<br>**신발** · 들소가죽 장화를 받쳐 든 사냥꾼 | [![오크 부족 신발 정면 T포즈](Images/Npcs/TPoses/Preview/OrcTribe_7.jpg)](Images/Npcs/TPoses/OrcTribe_7.jpg) | [![오크 부족 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/OrcTribe_7.jpg)](Images/Npcs/TPoses/Back/OrcTribe_7.jpg) |
| ![오크 부족 여관 · 뿔잔을 채우는 백발 주인](Images/Npcs/Concepts/OrcTribe_8.jpg)<br>**여관** · 뿔잔을 채우는 백발 주인 | [![오크 부족 여관 정면 T포즈](Images/Npcs/TPoses/Preview/OrcTribe_8.jpg)](Images/Npcs/TPoses/OrcTribe_8.jpg) | [![오크 부족 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/OrcTribe_8.jpg)](Images/Npcs/TPoses/Back/OrcTribe_8.jpg) |

[추가 사건 인물 보기](#추가-사건-인물)

## 해골 마을

`Skeleton` · [주민 사진](NPCS.md#해골-마을) · [목록](#마을-찾기)

해골의 표정은 턱의 각도와 손짓으로 만든다. 영묘지기의 푸른 불꽃, 세공사의 붉은 렌즈가 텅 빈 눈구멍을 밝힌다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![해골 마을 퀘스트 · 검은 의뢰서를 든 리치](Images/Npcs/Concepts/Skeleton_0.jpg)<br>**퀘스트** · 검은 의뢰서를 든 리치 | [![해골 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Skeleton_0.jpg)](Images/Npcs/TPoses/Skeleton_0.jpg) | [![해골 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Skeleton_0.jpg)](Images/Npcs/TPoses/Back/Skeleton_0.jpg) |
| ![해골 마을 무기 · 녹슨 검을 닦는 해골 기사](Images/Npcs/Concepts/Skeleton_1.jpg)<br>**무기** · 녹슨 검을 닦는 해골 기사 | [![해골 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Skeleton_1.jpg)](Images/Npcs/TPoses/Skeleton_1.jpg) | [![해골 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Skeleton_1.jpg)](Images/Npcs/TPoses/Back/Skeleton_1.jpg) |
| ![해골 마을 투구 · 갈비뼈 면갑을 든 투구장이](Images/Npcs/Concepts/Skeleton_2.jpg)<br>**투구** · 갈비뼈 면갑을 든 투구장이 | [![해골 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Skeleton_2.jpg)](Images/Npcs/TPoses/Skeleton_2.jpg) | [![해골 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Skeleton_2.jpg)](Images/Npcs/TPoses/Back/Skeleton_2.jpg) |
| ![해골 마을 액세서리 · 혈석 반지를 벨벳 받침에 올린 해골 귀부인](Images/Npcs/Concepts/Skeleton_3.jpg)<br>**액세서리** · 혈석 반지를 벨벳 받침에 올린 해골 귀부인 | [![해골 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Skeleton_3.jpg)](Images/Npcs/TPoses/Skeleton_3.jpg) | [![해골 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Skeleton_3.jpg)](Images/Npcs/TPoses/Back/Skeleton_3.jpg) |
| ![해골 마을 갑옷 · 영묘 문양 흉갑을 든 근위병](Images/Npcs/Concepts/Skeleton_4.jpg)<br>**갑옷** · 영묘 문양 흉갑을 든 근위병 | [![해골 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Skeleton_4.jpg)](Images/Npcs/TPoses/Skeleton_4.jpg) | [![해골 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Skeleton_4.jpg)](Images/Npcs/TPoses/Back/Skeleton_4.jpg) |
| ![해골 마을 사건 연출 · 영혼의 불을 띄운 영묘지기](Images/Npcs/Concepts/Skeleton_5.jpg)<br>**사건 연출** · 영혼의 불을 띄운 영묘지기 | [![해골 마을 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Skeleton_5.jpg)](Images/Npcs/TPoses/Skeleton_5.jpg) | [![해골 마을 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Skeleton_5.jpg)](Images/Npcs/TPoses/Back/Skeleton_5.jpg) |
| ![해골 마을 장갑 · 뼛손 장갑을 두 손에 올린 세공사](Images/Npcs/Concepts/Skeleton_6.jpg)<br>**장갑** · 뼛손 장갑을 두 손에 올린 세공사 | [![해골 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Skeleton_6.jpg)](Images/Npcs/TPoses/Skeleton_6.jpg) | [![해골 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Skeleton_6.jpg)](Images/Npcs/TPoses/Back/Skeleton_6.jpg) |
| ![해골 마을 신발 · 납골함 장식 장화를 받쳐 든 장화공](Images/Npcs/Concepts/Skeleton_7.jpg)<br>**신발** · 납골함 장식 장화를 받쳐 든 장화공 | [![해골 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Skeleton_7.jpg)](Images/Npcs/TPoses/Skeleton_7.jpg) | [![해골 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Skeleton_7.jpg)](Images/Npcs/TPoses/Back/Skeleton_7.jpg) |
| ![해골 마을 여관 · 꽃무늬 두건의 열쇠지기](Images/Npcs/Concepts/Skeleton_8.jpg)<br>**여관** · 꽃무늬 두건의 열쇠지기 | [![해골 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Skeleton_8.jpg)](Images/Npcs/TPoses/Skeleton_8.jpg) | [![해골 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Skeleton_8.jpg)](Images/Npcs/TPoses/Back/Skeleton_8.jpg) |

## 거인 마을

`Giant` · [주민 사진](NPCS.md#거인-마을) · [목록](#마을-찾기)

참나무 술통의 무쇠 띠를 장신구와 방호구에 쓴다. 거인 주술사는 양손에 거품이 넘치는 술통을 통째로 들고 손님을 맞는다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![거인 마을 퀘스트 · 목패를 든 거인 대장](Images/Npcs/Concepts/Giant_0.jpg)<br>**퀘스트** · 목패를 든 거인 대장 | [![거인 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Giant_0.jpg)](Images/Npcs/TPoses/Giant_0.jpg) | [![거인 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Giant_0.jpg)](Images/Npcs/TPoses/Back/Giant_0.jpg) |
| ![거인 마을 무기 · 쌍날도끼를 든 바이킹](Images/Npcs/Concepts/Giant_1.jpg)<br>**무기** · 쌍날도끼를 든 바이킹 | [![거인 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Giant_1.jpg)](Images/Npcs/TPoses/Giant_1.jpg) | [![거인 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Giant_1.jpg)](Images/Npcs/TPoses/Back/Giant_1.jpg) |
| ![거인 마을 투구 · 털 안감을 댄 투구를 안은 전사](Images/Npcs/Concepts/Giant_2.jpg)<br>**투구** · 털 안감을 댄 투구를 안은 전사 | [![거인 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Giant_2.jpg)](Images/Npcs/TPoses/Giant_2.jpg) | [![거인 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Giant_2.jpg)](Images/Npcs/TPoses/Back/Giant_2.jpg) |
| ![거인 마을 액세서리 · 술통 고리를 든 서리 거인](Images/Npcs/Concepts/Giant_3.jpg)<br>**액세서리** · 술통 고리를 든 서리 거인 | [![거인 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Giant_3.jpg)](Images/Npcs/TPoses/Giant_3.jpg) | [![거인 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Giant_3.jpg)](Images/Npcs/TPoses/Back/Giant_3.jpg) |
| ![거인 마을 갑옷 · 군기 흉갑을 든 트롤](Images/Npcs/Concepts/Giant_4.jpg)<br>**갑옷** · 군기 흉갑을 든 트롤 | [![거인 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Giant_4.jpg)](Images/Npcs/TPoses/Giant_4.jpg) | [![거인 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Giant_4.jpg)](Images/Npcs/TPoses/Back/Giant_4.jpg) |
| ![거인 마을 사건 연출 · 거인화의 술을 권하는 주술사](Images/Npcs/Concepts/Giant_5.jpg)<br>**사건 연출** · 거인화의 술을 권하는 주술사 | [![거인 마을 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Giant_5.jpg)](Images/Npcs/TPoses/Giant_5.jpg) | [![거인 마을 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Giant_5.jpg)](Images/Npcs/TPoses/Back/Giant_5.jpg) |
| ![거인 마을 장갑 · 무쇠 건틀릿을 받쳐 든 오크](Images/Npcs/Concepts/Giant_6.jpg)<br>**장갑** · 무쇠 건틀릿을 받쳐 든 오크 | [![거인 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Giant_6.jpg)](Images/Npcs/TPoses/Giant_6.jpg) | [![거인 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Giant_6.jpg)](Images/Npcs/TPoses/Back/Giant_6.jpg) |
| ![거인 마을 신발 · 쇠징 장화를 받쳐 든 사냥꾼](Images/Npcs/Concepts/Giant_7.jpg)<br>**신발** · 쇠징 장화를 받쳐 든 사냥꾼 | [![거인 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Giant_7.jpg)](Images/Npcs/TPoses/Giant_7.jpg) | [![거인 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Giant_7.jpg)](Images/Npcs/TPoses/Back/Giant_7.jpg) |
| ![거인 마을 여관 · 커다란 국자를 든 인간 주인](Images/Npcs/Concepts/Giant_8.jpg)<br>**여관** · 커다란 국자를 든 인간 주인 | [![거인 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Giant_8.jpg)](Images/Npcs/TPoses/Giant_8.jpg) | [![거인 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Giant_8.jpg)](Images/Npcs/TPoses/Back/Giant_8.jpg) |

## 수정 마을

`Crystal` · [주민 사진](NPCS.md#수정-마을) · [목록](#마을-찾기)

은세공의 날카로운 선에 자수정의 보랏빛을 가둔다. 상점 물건은 각진 면을, 영혼석은 손안에서 모이는 빛을 강조한다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![수정 마을 퀘스트 · 수정 의뢰판을 내미는 서기](Images/Npcs/Concepts/Crystal_0.jpg)<br>**퀘스트** · 수정 의뢰판을 내미는 서기 | [![수정 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Crystal_0.jpg)](Images/Npcs/TPoses/Crystal_0.jpg) | [![수정 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Crystal_0.jpg)](Images/Npcs/TPoses/Back/Crystal_0.jpg) |
| ![수정 마을 무기 · 수정 검의 빛을 읽는 장인](Images/Npcs/Concepts/Crystal_1.jpg)<br>**무기** · 수정 검의 빛을 읽는 장인 | [![수정 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Crystal_1.jpg)](Images/Npcs/TPoses/Crystal_1.jpg) | [![수정 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Crystal_1.jpg)](Images/Npcs/TPoses/Back/Crystal_1.jpg) |
| ![수정 마을 투구 · 연보랏빛 강철 투구를 든 노장](Images/Npcs/Concepts/Crystal_2.jpg)<br>**투구** · 연보랏빛 강철 투구를 든 노장 | [![수정 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Crystal_2.jpg)](Images/Npcs/TPoses/Crystal_2.jpg) | [![수정 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Crystal_2.jpg)](Images/Npcs/TPoses/Back/Crystal_2.jpg) |
| ![수정 마을 액세서리 · 자수정 장막을 진열판에 펼친 세공사](Images/Npcs/Concepts/Crystal_3.jpg)<br>**액세서리** · 자수정 장막을 진열판에 펼친 세공사 | [![수정 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Crystal_3.jpg)](Images/Npcs/TPoses/Crystal_3.jpg) | [![수정 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Crystal_3.jpg)](Images/Npcs/TPoses/Back/Crystal_3.jpg) |
| ![수정 마을 갑옷 · 수정갑을 든 기계 파수꾼](Images/Npcs/Concepts/Crystal_4.jpg)<br>**갑옷** · 수정갑을 든 기계 파수꾼 | [![수정 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Crystal_4.jpg)](Images/Npcs/TPoses/Crystal_4.jpg) | [![수정 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Crystal_4.jpg)](Images/Npcs/TPoses/Back/Crystal_4.jpg) |
| ![수정 마을 사건 연출 · 기억을 영혼석에 담는 세공사](Images/Npcs/Concepts/Crystal_5.jpg)<br>**사건 연출** · 기억을 영혼석에 담는 세공사 | [![수정 마을 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Crystal_5.jpg)](Images/Npcs/TPoses/Crystal_5.jpg) | [![수정 마을 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Crystal_5.jpg)](Images/Npcs/TPoses/Back/Crystal_5.jpg) |
| ![수정 마을 장갑 · 유리 비늘 장갑을 내미는 청년](Images/Npcs/Concepts/Crystal_6.jpg)<br>**장갑** · 유리 비늘 장갑을 내미는 청년 | [![수정 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Crystal_6.jpg)](Images/Npcs/TPoses/Crystal_6.jpg) | [![수정 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Crystal_6.jpg)](Images/Npcs/TPoses/Back/Crystal_6.jpg) |
| ![수정 마을 신발 · 수정 구두를 받쳐 든 직공](Images/Npcs/Concepts/Crystal_7.jpg)<br>**신발** · 수정 구두를 받쳐 든 직공 | [![수정 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Crystal_7.jpg)](Images/Npcs/TPoses/Crystal_7.jpg) | [![수정 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Crystal_7.jpg)](Images/Npcs/TPoses/Back/Crystal_7.jpg) |
| ![수정 마을 여관 · 자수정 열쇠를 든 주인](Images/Npcs/Concepts/Crystal_8.jpg)<br>**여관** · 자수정 열쇠를 든 주인 | [![수정 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Crystal_8.jpg)](Images/Npcs/TPoses/Crystal_8.jpg) | [![수정 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Crystal_8.jpg)](Images/Npcs/TPoses/Back/Crystal_8.jpg) |

## 마법학교 마을

`MagicSchool` · [주민 사진](NPCS.md#마법학교-마을) · [목록](#마을-찾기)

남색 모직과 금실 문장을 교내 복식으로 통일한다. 종탑 앞 교수는 불꽃, 고드름, 번개로 담당 과목을 알린다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![마법학교 마을 퀘스트 · 의뢰서를 책에 끼운 학장](Images/Npcs/Concepts/MagicSchool_0.jpg)<br>**퀘스트** · 의뢰서를 책에 끼운 학장 | [![마법학교 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/MagicSchool_0.jpg)](Images/Npcs/TPoses/MagicSchool_0.jpg) | [![마법학교 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MagicSchool_0.jpg)](Images/Npcs/TPoses/Back/MagicSchool_0.jpg) |
| ![마법학교 마을 무기 · 별 지팡이를 든 연구원](Images/Npcs/Concepts/MagicSchool_1.jpg)<br>**무기** · 별 지팡이를 든 연구원 | [![마법학교 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/MagicSchool_1.jpg)](Images/Npcs/TPoses/MagicSchool_1.jpg) | [![마법학교 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MagicSchool_1.jpg)](Images/Npcs/TPoses/Back/MagicSchool_1.jpg) |
| ![마법학교 마을 투구 · 수석 학사모를 든 졸업생](Images/Npcs/Concepts/MagicSchool_2.jpg)<br>**투구** · 수석 학사모를 든 졸업생 | [![마법학교 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/MagicSchool_2.jpg)](Images/Npcs/TPoses/MagicSchool_2.jpg) | [![마법학교 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MagicSchool_2.jpg)](Images/Npcs/TPoses/Back/MagicSchool_2.jpg) |
| ![마법학교 마을 액세서리 · 오답 노트 인장을 든 기록관](Images/Npcs/Concepts/MagicSchool_3.jpg)<br>**액세서리** · 오답 노트 인장을 든 기록관 | [![마법학교 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/MagicSchool_3.jpg)](Images/Npcs/TPoses/MagicSchool_3.jpg) | [![마법학교 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MagicSchool_3.jpg)](Images/Npcs/TPoses/Back/MagicSchool_3.jpg) |
| ![마법학교 마을 갑옷 · 달 문양 로브를 펼친 노교수](Images/Npcs/Concepts/MagicSchool_4.jpg)<br>**갑옷** · 달 문양 로브를 펼친 노교수 | [![마법학교 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/MagicSchool_4.jpg)](Images/Npcs/TPoses/MagicSchool_4.jpg) | [![마법학교 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MagicSchool_4.jpg)](Images/Npcs/TPoses/Back/MagicSchool_4.jpg) |
| ![마법학교 마을 사건 · 불덩이를 띄우는 화염 교수](Images/Npcs/Concepts/MagicSchool_5.jpg)<br>**사건** · 불덩이를 띄우는 화염 교수 | [![마법학교 마을 사건 정면 T포즈](Images/Npcs/TPoses/Preview/MagicSchool_5.jpg)](Images/Npcs/TPoses/MagicSchool_5.jpg) | [![마법학교 마을 사건 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MagicSchool_5.jpg)](Images/Npcs/TPoses/Back/MagicSchool_5.jpg) |
| ![마법학교 마을 장갑 · 깃펜 장갑을 두 손에 올린 장인](Images/Npcs/Concepts/MagicSchool_6.jpg)<br>**장갑** · 깃펜 장갑을 두 손에 올린 장인 | [![마법학교 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/MagicSchool_6.jpg)](Images/Npcs/TPoses/MagicSchool_6.jpg) | [![마법학교 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MagicSchool_6.jpg)](Images/Npcs/TPoses/Back/MagicSchool_6.jpg) |
| ![마법학교 마을 신발 · 날개 단화를 받쳐 든 조교](Images/Npcs/Concepts/MagicSchool_7.jpg)<br>**신발** · 날개 단화를 받쳐 든 조교 | [![마법학교 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/MagicSchool_7.jpg)](Images/Npcs/TPoses/MagicSchool_7.jpg) | [![마법학교 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MagicSchool_7.jpg)](Images/Npcs/TPoses/Back/MagicSchool_7.jpg) |
| ![마법학교 마을 여관 · 차와 방 열쇠를 주는 사감](Images/Npcs/Concepts/MagicSchool_8.jpg)<br>**여관** · 차와 방 열쇠를 주는 사감 | [![마법학교 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/MagicSchool_8.jpg)](Images/Npcs/TPoses/MagicSchool_8.jpg) | [![마법학교 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MagicSchool_8.jpg)](Images/Npcs/TPoses/Back/MagicSchool_8.jpg) |

[추가 사건 인물 보기](#추가-사건-인물)

## 시간의 마을

`Clockwork` · [주민 사진](NPCS.md#시간의-마을) · [목록](#마을-찾기)

시곗바늘은 검의 윤곽에, 태엽은 손등에 옮긴다. 미래의 자신은 낡은 여행복과 새 장비의 선명한 주황빛으로 알아본다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![시간의 마을 퀘스트 · 시간표를 짚는 시계탑지기](Images/Npcs/Concepts/Clockwork_0.jpg)<br>**퀘스트** · 시간표를 짚는 시계탑지기 | [![시간의 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Clockwork_0.jpg)](Images/Npcs/TPoses/Clockwork_0.jpg) | [![시간의 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Clockwork_0.jpg)](Images/Npcs/TPoses/Back/Clockwork_0.jpg) |
| ![시간의 마을 무기 · 시곗바늘 장검을 든 드워프](Images/Npcs/Concepts/Clockwork_1.jpg)<br>**무기** · 시곗바늘 장검을 든 드워프 | [![시간의 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Clockwork_1.jpg)](Images/Npcs/TPoses/Clockwork_1.jpg) | [![시간의 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Clockwork_1.jpg)](Images/Npcs/TPoses/Back/Clockwork_1.jpg) |
| ![시간의 마을 투구 · 면갑의 황동 경첩을 살피는 노장](Images/Npcs/Concepts/Clockwork_2.jpg)<br>**투구** · 면갑의 황동 경첩을 살피는 노장 | [![시간의 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Clockwork_2.jpg)](Images/Npcs/TPoses/Clockwork_2.jpg) | [![시간의 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Clockwork_2.jpg)](Images/Npcs/TPoses/Back/Clockwork_2.jpg) |
| ![시간의 마을 액세서리 · 불안정한 시계를 든 세공사](Images/Npcs/Concepts/Clockwork_3.jpg)<br>**액세서리** · 불안정한 시계를 든 세공사 | [![시간의 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Clockwork_3.jpg)](Images/Npcs/TPoses/Clockwork_3.jpg) | [![시간의 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Clockwork_3.jpg)](Images/Npcs/TPoses/Back/Clockwork_3.jpg) |
| ![시간의 마을 갑옷 · 톱니 흉갑을 든 시계 파수꾼](Images/Npcs/Concepts/Clockwork_4.jpg)<br>**갑옷** · 톱니 흉갑을 든 시계 파수꾼 | [![시간의 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Clockwork_4.jpg)](Images/Npcs/TPoses/Clockwork_4.jpg) | [![시간의 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Clockwork_4.jpg)](Images/Npcs/TPoses/Back/Clockwork_4.jpg) |
| ![시간의 마을 사건 · 장비를 건네는 미래의 나](Images/Npcs/Concepts/Clockwork_5.jpg)<br>**사건** · 장비를 건네는 미래의 나 | [![시간의 마을 사건 정면 T포즈](Images/Npcs/TPoses/Preview/Clockwork_5.jpg)](Images/Npcs/TPoses/Clockwork_5.jpg) | [![시간의 마을 사건 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Clockwork_5.jpg)](Images/Npcs/TPoses/Back/Clockwork_5.jpg) |
| ![시간의 마을 장갑 · 손등에 태엽이 달린 장갑을 내미는 수리공](Images/Npcs/Concepts/Clockwork_6.jpg)<br>**장갑** · 손등에 태엽이 달린 장갑을 내미는 수리공 | [![시간의 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Clockwork_6.jpg)](Images/Npcs/TPoses/Clockwork_6.jpg) | [![시간의 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Clockwork_6.jpg)](Images/Npcs/TPoses/Back/Clockwork_6.jpg) |
| ![시간의 마을 신발 · 황동 굽 장화를 받쳐 든 장인](Images/Npcs/Concepts/Clockwork_7.jpg)<br>**신발** · 황동 굽 장화를 받쳐 든 장인 | [![시간의 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Clockwork_7.jpg)](Images/Npcs/TPoses/Clockwork_7.jpg) | [![시간의 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Clockwork_7.jpg)](Images/Npcs/TPoses/Back/Clockwork_7.jpg) |
| ![시간의 마을 여관 · 모래시계 열쇠를 든 주인](Images/Npcs/Concepts/Clockwork_8.jpg)<br>**여관** · 모래시계 열쇠를 든 주인 | [![시간의 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Clockwork_8.jpg)](Images/Npcs/TPoses/Clockwork_8.jpg) | [![시간의 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Clockwork_8.jpg)](Images/Npcs/TPoses/Back/Clockwork_8.jpg) |

## 달빛 석상 유적

`Moonlight` · [주민 사진](NPCS.md#달빛-석상-유적) · [목록](#마을-찾기)

달의 문을 닮은 반원을 검날과 옷자락에 반복한다. 저주로 변한 늑대인간은 은빛 갈기에 달빛을 받아 사제와 한 무리로 보인다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![달빛 석상 유적 퀘스트 · 달 모양 의뢰패를 든 사제](Images/Npcs/Concepts/Moonlight_0.jpg)<br>**퀘스트** · 달 모양 의뢰패를 든 사제 | [![달빛 석상 유적 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Moonlight_0.jpg)](Images/Npcs/TPoses/Moonlight_0.jpg) | [![달빛 석상 유적 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Moonlight_0.jpg)](Images/Npcs/TPoses/Back/Moonlight_0.jpg) |
| ![달빛 석상 유적 무기 · 반달검을 받쳐 든 복면인](Images/Npcs/Concepts/Moonlight_1.jpg)<br>**무기** · 반달검을 받쳐 든 복면인 | [![달빛 석상 유적 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Moonlight_1.jpg)](Images/Npcs/TPoses/Moonlight_1.jpg) | [![달빛 석상 유적 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Moonlight_1.jpg)](Images/Npcs/TPoses/Back/Moonlight_1.jpg) |
| ![달빛 석상 유적 투구 · 볼 가리개가 달린 남빛 투구를 든 석공](Images/Npcs/Concepts/Moonlight_2.jpg)<br>**투구** · 볼 가리개가 달린 남빛 투구를 든 석공 | [![달빛 석상 유적 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Moonlight_2.jpg)](Images/Npcs/TPoses/Moonlight_2.jpg) | [![달빛 석상 유적 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Moonlight_2.jpg)](Images/Npcs/TPoses/Back/Moonlight_2.jpg) |
| ![달빛 석상 유적 액세서리 · 반달 석상 펜던트를 진열한 세공사](Images/Npcs/Concepts/Moonlight_3.jpg)<br>**액세서리** · 반달 석상 펜던트를 진열한 세공사 | [![달빛 석상 유적 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Moonlight_3.jpg)](Images/Npcs/TPoses/Moonlight_3.jpg) | [![달빛 석상 유적 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Moonlight_3.jpg)](Images/Npcs/TPoses/Back/Moonlight_3.jpg) |
| ![달빛 석상 유적 갑옷 · 달의 문 예복을 펼친 재단사](Images/Npcs/Concepts/Moonlight_4.jpg)<br>**갑옷** · 달의 문 예복을 펼친 재단사 | [![달빛 석상 유적 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Moonlight_4.jpg)](Images/Npcs/TPoses/Moonlight_4.jpg) | [![달빛 석상 유적 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Moonlight_4.jpg)](Images/Npcs/TPoses/Back/Moonlight_4.jpg) |
| ![달빛 석상 유적 사건 연출 · 달 문장을 든 늑대인간](Images/Npcs/Concepts/Moonlight_5.jpg)<br>**사건 연출** · 달 문장을 든 늑대인간 | [![달빛 석상 유적 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Moonlight_5.jpg)](Images/Npcs/TPoses/Moonlight_5.jpg) | [![달빛 석상 유적 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Moonlight_5.jpg)](Images/Npcs/TPoses/Back/Moonlight_5.jpg) |
| ![달빛 석상 유적 장갑 · 은실로 달을 수놓은 장갑을 받쳐 든 직공](Images/Npcs/Concepts/Moonlight_6.jpg)<br>**장갑** · 은실로 달을 수놓은 장갑을 받쳐 든 직공 | [![달빛 석상 유적 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Moonlight_6.jpg)](Images/Npcs/TPoses/Moonlight_6.jpg) | [![달빛 석상 유적 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Moonlight_6.jpg)](Images/Npcs/TPoses/Back/Moonlight_6.jpg) |
| ![달빛 석상 유적 신발 · 연못 무늬 비단신을 든 노파](Images/Npcs/Concepts/Moonlight_7.jpg)<br>**신발** · 연못 무늬 비단신을 든 노파 | [![달빛 석상 유적 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Moonlight_7.jpg)](Images/Npcs/TPoses/Moonlight_7.jpg) | [![달빛 석상 유적 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Moonlight_7.jpg)](Images/Npcs/TPoses/Back/Moonlight_7.jpg) |
| ![달빛 석상 유적 여관 · 반달 등불을 켠 주인](Images/Npcs/Concepts/Moonlight_8.jpg)<br>**여관** · 반달 등불을 켠 주인 | [![달빛 석상 유적 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Moonlight_8.jpg)](Images/Npcs/TPoses/Moonlight_8.jpg) | [![달빛 석상 유적 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Moonlight_8.jpg)](Images/Npcs/TPoses/Back/Moonlight_8.jpg) |

## 뱀파이어 영지

`Vampire` · [주민 사진](NPCS.md#뱀파이어-영지) · [목록](#마을-찾기)

와인빛 벨벳과 검은 깃털이 길게 떨어진다. 금화 대신 체력을 받는 영지의 거래를 혈석과 은잔으로 표현한다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![뱀파이어 영지 퀘스트 · 검은 깃 망토를 두른 영주](Images/Npcs/Concepts/Vampire_0.jpg)<br>**퀘스트** · 검은 깃 망토를 두른 영주 | [![뱀파이어 영지 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Vampire_0.jpg)](Images/Npcs/TPoses/Vampire_0.jpg) | [![뱀파이어 영지 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Vampire_0.jpg)](Images/Npcs/TPoses/Back/Vampire_0.jpg) |
| ![뱀파이어 영지 무기 · 포도주빛 송곳니를 든 자객](Images/Npcs/Concepts/Vampire_1.jpg)<br>**무기** · 포도주빛 송곳니를 든 자객 | [![뱀파이어 영지 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Vampire_1.jpg)](Images/Npcs/TPoses/Vampire_1.jpg) | [![뱀파이어 영지 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Vampire_1.jpg)](Images/Npcs/TPoses/Back/Vampire_1.jpg) |
| ![뱀파이어 영지 투구 · 검은 창살 투구를 든 해골 기사](Images/Npcs/Concepts/Vampire_2.jpg)<br>**투구** · 검은 창살 투구를 든 해골 기사 | [![뱀파이어 영지 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Vampire_2.jpg)](Images/Npcs/TPoses/Vampire_2.jpg) | [![뱀파이어 영지 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Vampire_2.jpg)](Images/Npcs/TPoses/Back/Vampire_2.jpg) |
| ![뱀파이어 영지 액세서리 · 혈석 반지를 낀 귀부인](Images/Npcs/Concepts/Vampire_3.jpg)<br>**액세서리** · 혈석 반지를 낀 귀부인 | [![뱀파이어 영지 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Vampire_3.jpg)](Images/Npcs/TPoses/Vampire_3.jpg) | [![뱀파이어 영지 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Vampire_3.jpg)](Images/Npcs/TPoses/Back/Vampire_3.jpg) |
| ![뱀파이어 영지 갑옷 · 검은 첨탑 흉갑을 든 장인](Images/Npcs/Concepts/Vampire_4.jpg)<br>**갑옷** · 검은 첨탑 흉갑을 든 장인 | [![뱀파이어 영지 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Vampire_4.jpg)](Images/Npcs/TPoses/Vampire_4.jpg) | [![뱀파이어 영지 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Vampire_4.jpg)](Images/Npcs/TPoses/Back/Vampire_4.jpg) |
| ![뱀파이어 영지 사건 연출 · 성배를 권하는 흡혈 귀족](Images/Npcs/Concepts/Vampire_5.jpg)<br>**사건 연출** · 성배를 권하는 흡혈 귀족 | [![뱀파이어 영지 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Vampire_5.jpg)](Images/Npcs/TPoses/Vampire_5.jpg) | [![뱀파이어 영지 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Vampire_5.jpg)](Images/Npcs/TPoses/Back/Vampire_5.jpg) |
| ![뱀파이어 영지 장갑 · 검은 레이스 장갑을 두 손에 올린 재봉사](Images/Npcs/Concepts/Vampire_6.jpg)<br>**장갑** · 검은 레이스 장갑을 두 손에 올린 재봉사 | [![뱀파이어 영지 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Vampire_6.jpg)](Images/Npcs/TPoses/Vampire_6.jpg) | [![뱀파이어 영지 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Vampire_6.jpg)](Images/Npcs/TPoses/Back/Vampire_6.jpg) |
| ![뱀파이어 영지 신발 · 승마 장화를 받쳐 든 복면인](Images/Npcs/Concepts/Vampire_7.jpg)<br>**신발** · 승마 장화를 받쳐 든 복면인 | [![뱀파이어 영지 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Vampire_7.jpg)](Images/Npcs/TPoses/Vampire_7.jpg) | [![뱀파이어 영지 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Vampire_7.jpg)](Images/Npcs/TPoses/Back/Vampire_7.jpg) |
| ![뱀파이어 영지 여관 · 은쟁반과 열쇠를 든 집사](Images/Npcs/Concepts/Vampire_8.jpg)<br>**여관** · 은쟁반과 열쇠를 든 집사 | [![뱀파이어 영지 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Vampire_8.jpg)](Images/Npcs/TPoses/Vampire_8.jpg) | [![뱀파이어 영지 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Vampire_8.jpg)](Images/Npcs/TPoses/Back/Vampire_8.jpg) |

## 거미 마을

`Spider` · [주민 사진](NPCS.md#거미-마을) · [목록](#마을-찾기)

어두운 껍질 위에 진주처럼 반짝이는 실을 걸친다. 짙은 천 위에 펼친 거미줄 목걸이와 고치를 감싼 흰 실이 같은 빛을 낸다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![거미 마을 퀘스트 · 실에 감긴 의뢰서를 푸는 길드장](Images/Npcs/Concepts/Spider_0.jpg)<br>**퀘스트** · 실에 감긴 의뢰서를 푸는 길드장 | [![거미 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Spider_0.jpg)](Images/Npcs/TPoses/Spider_0.jpg) | [![거미 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Spider_0.jpg)](Images/Npcs/TPoses/Back/Spider_0.jpg) |
| ![거미 마을 무기 · 독거미 단검을 든 해골 기사](Images/Npcs/Concepts/Spider_1.jpg)<br>**무기** · 독거미 단검을 든 해골 기사 | [![거미 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Spider_1.jpg)](Images/Npcs/TPoses/Spider_1.jpg) | [![거미 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Spider_1.jpg)](Images/Npcs/TPoses/Back/Spider_1.jpg) |
| ![거미 마을 투구 · 눈매가 날렵한 검은 면갑을 든 복면인](Images/Npcs/Concepts/Spider_2.jpg)<br>**투구** · 눈매가 날렵한 검은 면갑을 든 복면인 | [![거미 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Spider_2.jpg)](Images/Npcs/TPoses/Spider_2.jpg) | [![거미 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Spider_2.jpg)](Images/Npcs/TPoses/Back/Spider_2.jpg) |
| ![거미 마을 액세서리 · 거미줄 목걸이를 진열판에 건 세공사](Images/Npcs/Concepts/Spider_3.jpg)<br>**액세서리** · 거미줄 목걸이를 진열판에 건 세공사 | [![거미 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Spider_3.jpg)](Images/Npcs/TPoses/Spider_3.jpg) | [![거미 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Spider_3.jpg)](Images/Npcs/TPoses/Back/Spider_3.jpg) |
| ![거미 마을 갑옷 · 껍질 흉갑을 든 해골 기사](Images/Npcs/Concepts/Spider_4.jpg)<br>**갑옷** · 껍질 흉갑을 든 해골 기사 | [![거미 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Spider_4.jpg)](Images/Npcs/TPoses/Spider_4.jpg) | [![거미 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Spider_4.jpg)](Images/Npcs/TPoses/Back/Spider_4.jpg) |
| ![거미 마을 사건 연출 · 흰 고치를 품은 리치](Images/Npcs/Concepts/Spider_5.jpg)<br>**사건 연출** · 흰 고치를 품은 리치 | [![거미 마을 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Spider_5.jpg)](Images/Npcs/TPoses/Spider_5.jpg) | [![거미 마을 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Spider_5.jpg)](Images/Npcs/TPoses/Back/Spider_5.jpg) |
| ![거미 마을 장갑 · 손끝이 트인 거미실 토시를 내미는 직조공](Images/Npcs/Concepts/Spider_6.jpg)<br>**장갑** · 손끝이 트인 거미실 토시를 내미는 직조공 | [![거미 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Spider_6.jpg)](Images/Npcs/TPoses/Spider_6.jpg) | [![거미 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Spider_6.jpg)](Images/Npcs/TPoses/Back/Spider_6.jpg) |
| ![거미 마을 신발 · 포자 장화를 받쳐 든 장인](Images/Npcs/Concepts/Spider_7.jpg)<br>**신발** · 포자 장화를 받쳐 든 장인 | [![거미 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Spider_7.jpg)](Images/Npcs/TPoses/Spider_7.jpg) | [![거미 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Spider_7.jpg)](Images/Npcs/TPoses/Back/Spider_7.jpg) |
| ![거미 마을 여관 · 실타래 열쇠를 든 주인](Images/Npcs/Concepts/Spider_8.jpg)<br>**여관** · 실타래 열쇠를 든 주인 | [![거미 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Spider_8.jpg)](Images/Npcs/TPoses/Spider_8.jpg) | [![거미 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Spider_8.jpg)](Images/Npcs/TPoses/Back/Spider_8.jpg) |

## 심연 마을

`Abyss` · [주민 사진](NPCS.md#심연-마을) · [목록](#마을-찾기)

심연의 균열을 따라 쇠사슬과 청록빛 등불을 배치한다. 두 갈래 계약을 권하는 그림자는 주인의 윤곽만 남긴다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![심연 마을 퀘스트 · 사슬로 의뢰서를 봉한 리치](Images/Npcs/Concepts/Abyss_0.jpg)<br>**퀘스트** · 사슬로 의뢰서를 봉한 리치 | [![심연 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Abyss_0.jpg)](Images/Npcs/TPoses/Abyss_0.jpg) | [![심연 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Abyss_0.jpg)](Images/Npcs/TPoses/Back/Abyss_0.jpg) |
| ![심연 마을 무기 · 심해어의 등불을 든 해골 기사](Images/Npcs/Concepts/Abyss_1.jpg)<br>**무기** · 심해어의 등불을 든 해골 기사 | [![심연 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Abyss_1.jpg)](Images/Npcs/TPoses/Abyss_1.jpg) | [![심연 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Abyss_1.jpg)](Images/Npcs/TPoses/Back/Abyss_1.jpg) |
| ![심연 마을 투구 · 녹슨 철투구를 든 복면인](Images/Npcs/Concepts/Abyss_2.jpg)<br>**투구** · 녹슨 철투구를 든 복면인 | [![심연 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Abyss_2.jpg)](Images/Npcs/TPoses/Abyss_2.jpg) | [![심연 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Abyss_2.jpg)](Images/Npcs/TPoses/Back/Abyss_2.jpg) |
| ![심연 마을 액세서리 · 혈석 반지를 붉은 벨벳에 올린 감정사](Images/Npcs/Concepts/Abyss_3.jpg)<br>**액세서리** · 혈석 반지를 붉은 벨벳에 올린 감정사 | [![심연 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Abyss_3.jpg)](Images/Npcs/TPoses/Abyss_3.jpg) | [![심연 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Abyss_3.jpg)](Images/Npcs/TPoses/Back/Abyss_3.jpg) |
| ![심연 마을 갑옷 · 균열이 빛나는 흉갑의 기사](Images/Npcs/Concepts/Abyss_4.jpg)<br>**갑옷** · 균열이 빛나는 흉갑의 기사 | [![심연 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Abyss_4.jpg)](Images/Npcs/TPoses/Abyss_4.jpg) | [![심연 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Abyss_4.jpg)](Images/Npcs/TPoses/Back/Abyss_4.jpg) |
| ![심연 마을 사건 · 복종과 반역을 제안하는 내 그림자](Images/Npcs/Concepts/Abyss_5.jpg)<br>**사건** · 복종과 반역을 제안하는 내 그림자 | [![심연 마을 사건 정면 T포즈](Images/Npcs/TPoses/Preview/Abyss_5.jpg)](Images/Npcs/TPoses/Abyss_5.jpg) | [![심연 마을 사건 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Abyss_5.jpg)](Images/Npcs/TPoses/Back/Abyss_5.jpg) |
| ![심연 마을 장갑 · 갈고리 철망을 덧댄 장갑을 내미는 해골 장인](Images/Npcs/Concepts/Abyss_6.jpg)<br>**장갑** · 갈고리 철망을 덧댄 장갑을 내미는 해골 장인 | [![심연 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Abyss_6.jpg)](Images/Npcs/TPoses/Abyss_6.jpg) | [![심연 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Abyss_6.jpg)](Images/Npcs/TPoses/Back/Abyss_6.jpg) |
| ![심연 마을 신발 · 등반 장화를 받쳐 든 가죽공](Images/Npcs/Concepts/Abyss_7.jpg)<br>**신발** · 등반 장화를 받쳐 든 가죽공 | [![심연 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Abyss_7.jpg)](Images/Npcs/TPoses/Abyss_7.jpg) | [![심연 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Abyss_7.jpg)](Images/Npcs/TPoses/Back/Abyss_7.jpg) |
| ![심연 마을 여관 · 기름등을 밝힌 주인](Images/Npcs/Concepts/Abyss_8.jpg)<br>**여관** · 기름등을 밝힌 주인 | [![심연 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Abyss_8.jpg)](Images/Npcs/TPoses/Abyss_8.jpg) | [![심연 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Abyss_8.jpg)](Images/Npcs/TPoses/Back/Abyss_8.jpg) |

## 석호 수상마을

`WaterCity` · [주민 사진](NPCS.md#석호-수상마을) · [목록](#마을-찾기)

물빛 돛천과 분홍 자개에 반사광을 준다. 피오르와 같은 돛활도 가벼운 천과 햇볕에 그을린 팔로 석호의 기후를 보여 준다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![석호 수상마을 퀘스트 · 진주를 머리에 엮은 선장](Images/Npcs/Concepts/WaterCity_0.jpg)<br>**퀘스트** · 진주를 머리에 엮은 선장 | [![석호 수상마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/WaterCity_0.jpg)](Images/Npcs/TPoses/WaterCity_0.jpg) | [![석호 수상마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WaterCity_0.jpg)](Images/Npcs/TPoses/Back/WaterCity_0.jpg) |
| ![석호 수상마을 무기 · 순풍의 돛활을 든 선원](Images/Npcs/Concepts/WaterCity_1.jpg)<br>**무기** · 순풍의 돛활을 든 선원 | [![석호 수상마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/WaterCity_1.jpg)](Images/Npcs/TPoses/WaterCity_1.jpg) | [![석호 수상마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WaterCity_1.jpg)](Images/Npcs/TPoses/Back/WaterCity_1.jpg) |
| ![석호 수상마을 투구 · 자개 테를 두른 청회색 투구를 든 노인](Images/Npcs/Concepts/WaterCity_2.jpg)<br>**투구** · 자개 테를 두른 청회색 투구를 든 노인 | [![석호 수상마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/WaterCity_2.jpg)](Images/Npcs/TPoses/WaterCity_2.jpg) | [![석호 수상마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WaterCity_2.jpg)](Images/Npcs/TPoses/Back/WaterCity_2.jpg) |
| ![석호 수상마을 액세서리 · 자개 팔찌를 찬 잠수부](Images/Npcs/Concepts/WaterCity_3.jpg)<br>**액세서리** · 자개 팔찌를 찬 잠수부 | [![석호 수상마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/WaterCity_3.jpg)](Images/Npcs/TPoses/WaterCity_3.jpg) | [![석호 수상마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WaterCity_3.jpg)](Images/Npcs/TPoses/Back/WaterCity_3.jpg) |
| ![석호 수상마을 갑옷 · 금빛 비늘 흉갑을 든 장인](Images/Npcs/Concepts/WaterCity_4.jpg)<br>**갑옷** · 금빛 비늘 흉갑을 든 장인 | [![석호 수상마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/WaterCity_4.jpg)](Images/Npcs/TPoses/WaterCity_4.jpg) | [![석호 수상마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WaterCity_4.jpg)](Images/Npcs/TPoses/Back/WaterCity_4.jpg) |
| ![석호 수상마을 사건 연출 · 낚싯대를 건네는 낚시꾼](Images/Npcs/Concepts/WaterCity_5.jpg)<br>**사건 연출** · 낚싯대를 건네는 낚시꾼 | [![석호 수상마을 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/WaterCity_5.jpg)](Images/Npcs/TPoses/WaterCity_5.jpg) | [![석호 수상마을 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WaterCity_5.jpg)](Images/Npcs/TPoses/Back/WaterCity_5.jpg) |
| ![석호 수상마을 장갑 · 등딱지 손등판이 달린 장갑을 내미는 직공](Images/Npcs/Concepts/WaterCity_6.jpg)<br>**장갑** · 등딱지 손등판이 달린 장갑을 내미는 직공 | [![석호 수상마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/WaterCity_6.jpg)](Images/Npcs/TPoses/WaterCity_6.jpg) | [![석호 수상마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WaterCity_6.jpg)](Images/Npcs/TPoses/Back/WaterCity_6.jpg) |
| ![석호 수상마을 신발 · 석호 물결신을 받쳐 든 수선공](Images/Npcs/Concepts/WaterCity_7.jpg)<br>**신발** · 석호 물결신을 받쳐 든 수선공 | [![석호 수상마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/WaterCity_7.jpg)](Images/Npcs/TPoses/WaterCity_7.jpg) | [![석호 수상마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WaterCity_7.jpg)](Images/Npcs/TPoses/Back/WaterCity_7.jpg) |
| ![석호 수상마을 여관 · 조개 열쇠를 든 주인](Images/Npcs/Concepts/WaterCity_8.jpg)<br>**여관** · 조개 열쇠를 든 주인 | [![석호 수상마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/WaterCity_8.jpg)](Images/Npcs/TPoses/WaterCity_8.jpg) | [![석호 수상마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WaterCity_8.jpg)](Images/Npcs/TPoses/Back/WaterCity_8.jpg) |

## 기사단 요새

`KnightFortress` · [주민 사진](NPCS.md#기사단-요새) · [목록](#마을-찾기)

진홍 군기와 은회색 판금 위에 수호상의 좌우 대칭을 새긴다. 맹세를 받는 기사는 면갑을 내리고 검을 곧게 세운다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![기사단 요새 퀘스트 · 출정서를 든 기사단장](Images/Npcs/Concepts/KnightFortress_0.jpg)<br>**퀘스트** · 출정서를 든 기사단장 | [![기사단 요새 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/KnightFortress_0.jpg)](Images/Npcs/TPoses/KnightFortress_0.jpg) | [![기사단 요새 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/KnightFortress_0.jpg)](Images/Npcs/TPoses/Back/KnightFortress_0.jpg) |
| ![기사단 요새 무기 · 쌍둥이 석상 방패를 든 대장장이](Images/Npcs/Concepts/KnightFortress_1.jpg)<br>**무기** · 쌍둥이 석상 방패를 든 대장장이 | [![기사단 요새 무기 정면 T포즈](Images/Npcs/TPoses/Preview/KnightFortress_1.jpg)](Images/Npcs/TPoses/KnightFortress_1.jpg) | [![기사단 요새 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/KnightFortress_1.jpg)](Images/Npcs/TPoses/Back/KnightFortress_1.jpg) |
| ![기사단 요새 투구 · 붉은 깃 투구를 든 견습 기사](Images/Npcs/Concepts/KnightFortress_2.jpg)<br>**투구** · 붉은 깃 투구를 든 견습 기사 | [![기사단 요새 투구 정면 T포즈](Images/Npcs/TPoses/Preview/KnightFortress_2.jpg)](Images/Npcs/TPoses/KnightFortress_2.jpg) | [![기사단 요새 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/KnightFortress_2.jpg)](Images/Npcs/TPoses/Back/KnightFortress_2.jpg) |
| ![기사단 요새 액세서리 · 사자 인장 반지를 낀 문장관](Images/Npcs/Concepts/KnightFortress_3.jpg)<br>**액세서리** · 사자 인장 반지를 낀 문장관 | [![기사단 요새 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/KnightFortress_3.jpg)](Images/Npcs/TPoses/KnightFortress_3.jpg) | [![기사단 요새 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/KnightFortress_3.jpg)](Images/Npcs/TPoses/Back/KnightFortress_3.jpg) |
| ![기사단 요새 갑옷 · 룬 각인 갑옷을 든 장인](Images/Npcs/Concepts/KnightFortress_4.jpg)<br>**갑옷** · 룬 각인 갑옷을 든 장인 | [![기사단 요새 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/KnightFortress_4.jpg)](Images/Npcs/TPoses/KnightFortress_4.jpg) | [![기사단 요새 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/KnightFortress_4.jpg)](Images/Npcs/TPoses/Back/KnightFortress_4.jpg) |
| ![기사단 요새 사건 연출 · 서약을 받는 고딕 기사](Images/Npcs/Concepts/KnightFortress_5.jpg)<br>**사건 연출** · 서약을 받는 고딕 기사 | [![기사단 요새 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/KnightFortress_5.jpg)](Images/Npcs/TPoses/KnightFortress_5.jpg) | [![기사단 요새 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/KnightFortress_5.jpg)](Images/Npcs/TPoses/Back/KnightFortress_5.jpg) |
| ![기사단 요새 장갑 · 판금 장갑을 내미는 장인](Images/Npcs/Concepts/KnightFortress_6.jpg)<br>**장갑** · 판금 장갑을 내미는 장인 | [![기사단 요새 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/KnightFortress_6.jpg)](Images/Npcs/TPoses/KnightFortress_6.jpg) | [![기사단 요새 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/KnightFortress_6.jpg)](Images/Npcs/TPoses/Back/KnightFortress_6.jpg) |
| ![기사단 요새 신발 · 박차 장화를 받쳐 든 기병](Images/Npcs/Concepts/KnightFortress_7.jpg)<br>**신발** · 박차 장화를 받쳐 든 기병 | [![기사단 요새 신발 정면 T포즈](Images/Npcs/TPoses/Preview/KnightFortress_7.jpg)](Images/Npcs/TPoses/KnightFortress_7.jpg) | [![기사단 요새 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/KnightFortress_7.jpg)](Images/Npcs/TPoses/Back/KnightFortress_7.jpg) |
| ![기사단 요새 여관 · 군용 외투 차림의 주인](Images/Npcs/Concepts/KnightFortress_8.jpg)<br>**여관** · 군용 외투 차림의 주인 | [![기사단 요새 여관 정면 T포즈](Images/Npcs/TPoses/Preview/KnightFortress_8.jpg)](Images/Npcs/TPoses/KnightFortress_8.jpg) | [![기사단 요새 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/KnightFortress_8.jpg)](Images/Npcs/TPoses/Back/KnightFortress_8.jpg) |

## 유랑 상단

`Caravan` · [주민 사진](NPCS.md#유랑-상단) · [목록](#마을-찾기)

해진 천막, 덧댄 조끼, 색실로 이어 붙인 가죽에 긴 여정을 남긴다. 운반을 부탁하는 상자는 붉은 봉인만 보고도 알아보게 한다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![유랑 상단 퀘스트 · 행로를 펼치는 복면 상단주](Images/Npcs/Concepts/Caravan_0.jpg)<br>**퀘스트** · 행로를 펼치는 복면 상단주 | [![유랑 상단 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Caravan_0.jpg)](Images/Npcs/TPoses/Caravan_0.jpg) | [![유랑 상단 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Caravan_0.jpg)](Images/Npcs/TPoses/Back/Caravan_0.jpg) |
| ![유랑 상단 무기 · 사막도를 든 대장장이](Images/Npcs/Concepts/Caravan_1.jpg)<br>**무기** · 사막도를 든 대장장이 | [![유랑 상단 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Caravan_1.jpg)](Images/Npcs/TPoses/Caravan_1.jpg) | [![유랑 상단 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Caravan_1.jpg)](Images/Npcs/TPoses/Back/Caravan_1.jpg) |
| ![유랑 상단 투구 · 차양 투구를 든 행상](Images/Npcs/Concepts/Caravan_2.jpg)<br>**투구** · 차양 투구를 든 행상 | [![유랑 상단 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Caravan_2.jpg)](Images/Npcs/TPoses/Caravan_2.jpg) | [![유랑 상단 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Caravan_2.jpg)](Images/Npcs/TPoses/Back/Caravan_2.jpg) |
| ![유랑 상단 액세서리 · 신기루 숄을 펼친 상인](Images/Npcs/Concepts/Caravan_3.jpg)<br>**액세서리** · 신기루 숄을 펼친 상인 | [![유랑 상단 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Caravan_3.jpg)](Images/Npcs/TPoses/Caravan_3.jpg) | [![유랑 상단 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Caravan_3.jpg)](Images/Npcs/TPoses/Back/Caravan_3.jpg) |
| ![유랑 상단 갑옷 · 덧댄 천막 조끼를 든 재봉사](Images/Npcs/Concepts/Caravan_4.jpg)<br>**갑옷** · 덧댄 천막 조끼를 든 재봉사 | [![유랑 상단 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Caravan_4.jpg)](Images/Npcs/TPoses/Caravan_4.jpg) | [![유랑 상단 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Caravan_4.jpg)](Images/Npcs/TPoses/Back/Caravan_4.jpg) |
| ![유랑 상단 사건 · 봉인된 상자를 맡기는 상인](Images/Npcs/Concepts/Caravan_5.jpg)<br>**사건** · 봉인된 상자를 맡기는 상인 | [![유랑 상단 사건 정면 T포즈](Images/Npcs/TPoses/Preview/Caravan_5.jpg)](Images/Npcs/TPoses/Caravan_5.jpg) | [![유랑 상단 사건 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Caravan_5.jpg)](Images/Npcs/TPoses/Back/Caravan_5.jpg) |
| ![유랑 상단 장갑 · 고삐용 가죽 장갑을 두 손에 올린 장인](Images/Npcs/Concepts/Caravan_6.jpg)<br>**장갑** · 고삐용 가죽 장갑을 두 손에 올린 장인 | [![유랑 상단 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Caravan_6.jpg)](Images/Npcs/TPoses/Caravan_6.jpg) | [![유랑 상단 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Caravan_6.jpg)](Images/Npcs/TPoses/Back/Caravan_6.jpg) |
| ![유랑 상단 신발 · 사막 장화를 받쳐 든 수선공](Images/Npcs/Concepts/Caravan_7.jpg)<br>**신발** · 사막 장화를 받쳐 든 수선공 | [![유랑 상단 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Caravan_7.jpg)](Images/Npcs/TPoses/Caravan_7.jpg) | [![유랑 상단 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Caravan_7.jpg)](Images/Npcs/TPoses/Back/Caravan_7.jpg) |
| ![유랑 상단 여관 · 구리 주전자로 차를 따르는 주인](Images/Npcs/Concepts/Caravan_8.jpg)<br>**여관** · 구리 주전자로 차를 따르는 주인 | [![유랑 상단 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Caravan_8.jpg)](Images/Npcs/TPoses/Caravan_8.jpg) | [![유랑 상단 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Caravan_8.jpg)](Images/Npcs/TPoses/Back/Caravan_8.jpg) |

## 도적의 뒷골목

`ThiefAlley` · [주민 사진](NPCS.md#도적의-뒷골목) · [목록](#마을-찾기)

검푸른 가죽에 등불의 붉은빛만 남긴다. 복면으로 얼굴을 가려도 봉투, 손끝이 드러난 장갑, 단검으로 직업을 구별한다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![도적의 뒷골목 퀘스트 · 접은 의뢰서를 쥔 중개인](Images/Npcs/Concepts/ThiefAlley_0.jpg)<br>**퀘스트** · 접은 의뢰서를 쥔 중개인 | [![도적의 뒷골목 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/ThiefAlley_0.jpg)](Images/Npcs/TPoses/ThiefAlley_0.jpg) | [![도적의 뒷골목 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/ThiefAlley_0.jpg)](Images/Npcs/TPoses/Back/ThiefAlley_0.jpg) |
| ![도적의 뒷골목 무기 · 골목의 은수염을 든 칼잡이](Images/Npcs/Concepts/ThiefAlley_1.jpg)<br>**무기** · 골목의 은수염을 든 칼잡이 | [![도적의 뒷골목 무기 정면 T포즈](Images/Npcs/TPoses/Preview/ThiefAlley_1.jpg)](Images/Npcs/TPoses/ThiefAlley_1.jpg) | [![도적의 뒷골목 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/ThiefAlley_1.jpg)](Images/Npcs/TPoses/Back/ThiefAlley_1.jpg) |
| ![도적의 뒷골목 투구 · 뒷골목의 복면을 펼친 재봉사](Images/Npcs/Concepts/ThiefAlley_2.jpg)<br>**투구** · 뒷골목의 복면을 펼친 재봉사 | [![도적의 뒷골목 투구 정면 T포즈](Images/Npcs/TPoses/Preview/ThiefAlley_2.jpg)](Images/Npcs/TPoses/ThiefAlley_2.jpg) | [![도적의 뒷골목 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/ThiefAlley_2.jpg)](Images/Npcs/TPoses/Back/ThiefAlley_2.jpg) |
| ![도적의 뒷골목 액세서리 · 열쇠 목걸이를 든 장물상](Images/Npcs/Concepts/ThiefAlley_3.jpg)<br>**액세서리** · 열쇠 목걸이를 든 장물상 | [![도적의 뒷골목 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/ThiefAlley_3.jpg)](Images/Npcs/TPoses/ThiefAlley_3.jpg) | [![도적의 뒷골목 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/ThiefAlley_3.jpg)](Images/Npcs/TPoses/Back/ThiefAlley_3.jpg) |
| ![도적의 뒷골목 갑옷 · 은닉용 흉갑을 든 경호원](Images/Npcs/Concepts/ThiefAlley_4.jpg)<br>**갑옷** · 은닉용 흉갑을 든 경호원 | [![도적의 뒷골목 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/ThiefAlley_4.jpg)](Images/Npcs/TPoses/ThiefAlley_4.jpg) | [![도적의 뒷골목 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/ThiefAlley_4.jpg)](Images/Npcs/TPoses/Back/ThiefAlley_4.jpg) |
| ![도적의 뒷골목 사건 연출 · 단검을 건네는 암살단장](Images/Npcs/Concepts/ThiefAlley_5.jpg)<br>**사건 연출** · 단검을 건네는 암살단장 | [![도적의 뒷골목 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/ThiefAlley_5.jpg)](Images/Npcs/TPoses/ThiefAlley_5.jpg) | [![도적의 뒷골목 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/ThiefAlley_5.jpg)](Images/Npcs/TPoses/Back/ThiefAlley_5.jpg) |
| ![도적의 뒷골목 장갑 · 손끝이 트인 장갑을 내미는 소매치기](Images/Npcs/Concepts/ThiefAlley_6.jpg)<br>**장갑** · 손끝이 트인 장갑을 내미는 소매치기 | [![도적의 뒷골목 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/ThiefAlley_6.jpg)](Images/Npcs/TPoses/ThiefAlley_6.jpg) | [![도적의 뒷골목 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/ThiefAlley_6.jpg)](Images/Npcs/TPoses/Back/ThiefAlley_6.jpg) |
| ![도적의 뒷골목 신발 · 지붕길 솜신을 내미는 도둑](Images/Npcs/Concepts/ThiefAlley_7.jpg)<br>**신발** · 지붕길 솜신을 내미는 도둑 | [![도적의 뒷골목 신발 정면 T포즈](Images/Npcs/TPoses/Preview/ThiefAlley_7.jpg)](Images/Npcs/TPoses/ThiefAlley_7.jpg) | [![도적의 뒷골목 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/ThiefAlley_7.jpg)](Images/Npcs/TPoses/Back/ThiefAlley_7.jpg) |
| ![도적의 뒷골목 여관 · 비밀방 열쇠를 건네는 주인](Images/Npcs/Concepts/ThiefAlley_8.jpg)<br>**여관** · 비밀방 열쇠를 건네는 주인 | [![도적의 뒷골목 여관 정면 T포즈](Images/Npcs/TPoses/Preview/ThiefAlley_8.jpg)](Images/Npcs/TPoses/ThiefAlley_8.jpg) | [![도적의 뒷골목 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/ThiefAlley_8.jpg)](Images/Npcs/TPoses/Back/ThiefAlley_8.jpg) |

## 축제 마을

`Festival` · [주민 사진](NPCS.md#축제-마을) · [목록](#마을-찾기)

축제 행렬을 따라 깃털, 꽃, 방울이 움직인다. 장비 상인은 각자 다른 소품을 흔들고 사회자는 주인공에게 씌울 꽃관을 높이 든다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![축제 마을 퀘스트 · 꽃을 꽂은 행렬 대장](Images/Npcs/Concepts/Festival_0.jpg)<br>**퀘스트** · 꽃을 꽂은 행렬 대장 | [![축제 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Festival_0.jpg)](Images/Npcs/TPoses/Festival_0.jpg) | [![축제 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Festival_0.jpg)](Images/Npcs/TPoses/Back/Festival_0.jpg) |
| ![축제 마을 무기 · 불꽃 행렬의 지휘검을 든 장인](Images/Npcs/Concepts/Festival_1.jpg)<br>**무기** · 불꽃 행렬의 지휘검을 든 장인 | [![축제 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Festival_1.jpg)](Images/Npcs/TPoses/Festival_1.jpg) | [![축제 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Festival_1.jpg)](Images/Npcs/TPoses/Back/Festival_1.jpg) |
| ![축제 마을 투구 · 폭죽놀이 깃털모자를 든 단원](Images/Npcs/Concepts/Festival_2.jpg)<br>**투구** · 폭죽놀이 깃털모자를 든 단원 | [![축제 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Festival_2.jpg)](Images/Npcs/TPoses/Festival_2.jpg) | [![축제 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Festival_2.jpg)](Images/Npcs/TPoses/Back/Festival_2.jpg) |
| ![축제 마을 액세서리 · 꽃잎 브로치를 든 세공사](Images/Npcs/Concepts/Festival_3.jpg)<br>**액세서리** · 꽃잎 브로치를 든 세공사 | [![축제 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Festival_3.jpg)](Images/Npcs/TPoses/Festival_3.jpg) | [![축제 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Festival_3.jpg)](Images/Npcs/TPoses/Back/Festival_3.jpg) |
| ![축제 마을 갑옷 · 햇살 흉갑을 닦는 장인](Images/Npcs/Concepts/Festival_4.jpg)<br>**갑옷** · 햇살 흉갑을 닦는 장인 | [![축제 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Festival_4.jpg)](Images/Npcs/TPoses/Festival_4.jpg) | [![축제 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Festival_4.jpg)](Images/Npcs/TPoses/Back/Festival_4.jpg) |
| ![축제 마을 사건 연출 · 주인공을 뽑는 축제 사회자](Images/Npcs/Concepts/Festival_5.jpg)<br>**사건 연출** · 주인공을 뽑는 축제 사회자 | [![축제 마을 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Festival_5.jpg)](Images/Npcs/TPoses/Festival_5.jpg) | [![축제 마을 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Festival_5.jpg)](Images/Npcs/TPoses/Back/Festival_5.jpg) |
| ![축제 마을 장갑 · 양귀비를 수놓은 장갑을 내미는 자수공](Images/Npcs/Concepts/Festival_6.jpg)<br>**장갑** · 양귀비를 수놓은 장갑을 내미는 자수공 | [![축제 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Festival_6.jpg)](Images/Npcs/TPoses/Festival_6.jpg) | [![축제 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Festival_6.jpg)](Images/Npcs/TPoses/Back/Festival_6.jpg) |
| ![축제 마을 신발 · 방울 장화를 내미는 춤꾼](Images/Npcs/Concepts/Festival_7.jpg)<br>**신발** · 방울 장화를 내미는 춤꾼 | [![축제 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Festival_7.jpg)](Images/Npcs/TPoses/Festival_7.jpg) | [![축제 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Festival_7.jpg)](Images/Npcs/TPoses/Back/Festival_7.jpg) |
| ![축제 마을 여관 · 사과주를 권하는 주인](Images/Npcs/Concepts/Festival_8.jpg)<br>**여관** · 사과주를 권하는 주인 | [![축제 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Festival_8.jpg)](Images/Npcs/TPoses/Festival_8.jpg) | [![축제 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Festival_8.jpg)](Images/Npcs/TPoses/Back/Festival_8.jpg) |

## 왕도

`Capital` · [주민 사진](NPCS.md#왕도) · [목록](#마을-찾기)

감청색 벨벳과 금실 장식을 쓰되 공무를 맡은 섭정에게 가장 무거운 어깨 갑옷을 준다. 감정관의 금장 저울은 왕실 상점가의 높은 가격을 암시한다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![왕도 퀘스트 · 왕명을 내리는 중갑 섭정](Images/Npcs/Concepts/Capital_0.jpg)<br>**퀘스트** · 왕명을 내리는 중갑 섭정 | [![왕도 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Capital_0.jpg)](Images/Npcs/TPoses/Capital_0.jpg) | [![왕도 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Capital_0.jpg)](Images/Npcs/TPoses/Back/Capital_0.jpg) |
| ![왕도 무기 · 왕실 의장검을 든 궁정 기사](Images/Npcs/Concepts/Capital_1.jpg)<br>**무기** · 왕실 의장검을 든 궁정 기사 | [![왕도 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Capital_1.jpg)](Images/Npcs/TPoses/Capital_1.jpg) | [![왕도 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Capital_1.jpg)](Images/Npcs/TPoses/Back/Capital_1.jpg) |
| ![왕도 투구 · 푸른 깃 투구를 든 노장](Images/Npcs/Concepts/Capital_2.jpg)<br>**투구** · 푸른 깃 투구를 든 노장 | [![왕도 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Capital_2.jpg)](Images/Npcs/TPoses/Capital_2.jpg) | [![왕도 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Capital_2.jpg)](Images/Npcs/TPoses/Back/Capital_2.jpg) |
| ![왕도 액세서리 · 왕관 브로치를 벨벳에 꽂은 세공사](Images/Npcs/Concepts/Capital_3.jpg)<br>**액세서리** · 왕관 브로치를 벨벳에 꽂은 세공사 | [![왕도 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Capital_3.jpg)](Images/Npcs/TPoses/Capital_3.jpg) | [![왕도 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Capital_3.jpg)](Images/Npcs/TPoses/Back/Capital_3.jpg) |
| ![왕도 갑옷 · 금사자 흉갑을 든 갑주장이](Images/Npcs/Concepts/Capital_4.jpg)<br>**갑옷** · 금사자 흉갑을 든 갑주장이 | [![왕도 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Capital_4.jpg)](Images/Npcs/TPoses/Capital_4.jpg) | [![왕도 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Capital_4.jpg)](Images/Npcs/TPoses/Back/Capital_4.jpg) |
| ![왕도 사건 연출 · 저울을 든 왕실 감정관](Images/Npcs/Concepts/Capital_5.jpg)<br>**사건 연출** · 저울을 든 왕실 감정관 | [![왕도 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Capital_5.jpg)](Images/Npcs/TPoses/Capital_5.jpg) | [![왕도 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Capital_5.jpg)](Images/Npcs/TPoses/Back/Capital_5.jpg) |
| ![왕도 장갑 · 세 겹 자물쇠 장갑을 내미는 열쇠공](Images/Npcs/Concepts/Capital_6.jpg)<br>**장갑** · 세 겹 자물쇠 장갑을 내미는 열쇠공 | [![왕도 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Capital_6.jpg)](Images/Npcs/TPoses/Capital_6.jpg) | [![왕도 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Capital_6.jpg)](Images/Npcs/TPoses/Back/Capital_6.jpg) |
| ![왕도 신발 · 은굽 승마화를 받쳐 든 장인](Images/Npcs/Concepts/Capital_7.jpg)<br>**신발** · 은굽 승마화를 받쳐 든 장인 | [![왕도 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Capital_7.jpg)](Images/Npcs/TPoses/Capital_7.jpg) | [![왕도 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Capital_7.jpg)](Images/Npcs/TPoses/Back/Capital_7.jpg) |
| ![왕도 여관 · 왕관 열쇠를 내는 주인](Images/Npcs/Concepts/Capital_8.jpg)<br>**여관** · 왕관 열쇠를 내는 주인 | [![왕도 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Capital_8.jpg)](Images/Npcs/TPoses/Capital_8.jpg) | [![왕도 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Capital_8.jpg)](Images/Npcs/TPoses/Back/Capital_8.jpg) |

## 보물상자 마을

`TreasureChest` · [주민 사진](NPCS.md#보물상자-마을) · [목록](#마을-찾기)

옥색 안감과 금빛 잠금장치로 보물상자의 안팎을 옮긴다. 갑주장이는 금고 문짝만 한 잠금갑을, 열쇠공은 손목에 자물쇠 세 개를 단 장갑을 내민다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![보물상자 마을 퀘스트 · 보물 지도를 펼친 금고장](Images/Npcs/Concepts/TreasureChest_0.jpg)<br>**퀘스트** · 보물 지도를 펼친 금고장 | [![보물상자 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/TreasureChest_0.jpg)](Images/Npcs/TPoses/TreasureChest_0.jpg) | [![보물상자 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TreasureChest_0.jpg)](Images/Npcs/TPoses/Back/TreasureChest_0.jpg) |
| ![보물상자 마을 무기 · 만금의 검을 든 드워프](Images/Npcs/Concepts/TreasureChest_1.jpg)<br>**무기** · 만금의 검을 든 드워프 | [![보물상자 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/TreasureChest_1.jpg)](Images/Npcs/TPoses/TreasureChest_1.jpg) | [![보물상자 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TreasureChest_1.jpg)](Images/Npcs/TPoses/Back/TreasureChest_1.jpg) |
| ![보물상자 마을 투구 · 금빛 투구를 어깨에 기댄 경비](Images/Npcs/Concepts/TreasureChest_2.jpg)<br>**투구** · 금빛 투구를 어깨에 기댄 경비 | [![보물상자 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/TreasureChest_2.jpg)](Images/Npcs/TPoses/TreasureChest_2.jpg) | [![보물상자 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TreasureChest_2.jpg)](Images/Npcs/TPoses/Back/TreasureChest_2.jpg) |
| ![보물상자 마을 액세서리 · 비취 목걸이를 보물함에 진열한 상인](Images/Npcs/Concepts/TreasureChest_3.jpg)<br>**액세서리** · 비취 목걸이를 보물함에 진열한 상인 | [![보물상자 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/TreasureChest_3.jpg)](Images/Npcs/TPoses/TreasureChest_3.jpg) | [![보물상자 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TreasureChest_3.jpg)](Images/Npcs/TPoses/Back/TreasureChest_3.jpg) |
| ![보물상자 마을 갑옷 · 금고지기 잠금갑을 든 갑주장이](Images/Npcs/Concepts/TreasureChest_4.jpg)<br>**갑옷** · 금고지기 잠금갑을 든 갑주장이 | [![보물상자 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/TreasureChest_4.jpg)](Images/Npcs/TPoses/TreasureChest_4.jpg) | [![보물상자 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TreasureChest_4.jpg)](Images/Npcs/TPoses/Back/TreasureChest_4.jpg) |
| ![보물상자 마을 사건 연출 · 금화를 축복하는 노사제](Images/Npcs/Concepts/TreasureChest_5.jpg)<br>**사건 연출** · 금화를 축복하는 노사제 | [![보물상자 마을 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/TreasureChest_5.jpg)](Images/Npcs/TPoses/TreasureChest_5.jpg) | [![보물상자 마을 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TreasureChest_5.jpg)](Images/Npcs/TPoses/Back/TreasureChest_5.jpg) |
| ![보물상자 마을 장갑 · 세 겹 자물쇠가 달린 황동 장갑을 받쳐 든 열쇠공](Images/Npcs/Concepts/TreasureChest_6.jpg)<br>**장갑** · 세 겹 자물쇠가 달린 황동 장갑을 받쳐 든 열쇠공 | [![보물상자 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/TreasureChest_6.jpg)](Images/Npcs/TPoses/TreasureChest_6.jpg) | [![보물상자 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TreasureChest_6.jpg)](Images/Npcs/TPoses/Back/TreasureChest_6.jpg) |
| ![보물상자 마을 신발 · 비밀 주머니가 달린 장화를 내미는 장화공](Images/Npcs/Concepts/TreasureChest_7.jpg)<br>**신발** · 비밀 주머니가 달린 장화를 내미는 장화공 | [![보물상자 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/TreasureChest_7.jpg)](Images/Npcs/TPoses/TreasureChest_7.jpg) | [![보물상자 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TreasureChest_7.jpg)](Images/Npcs/TPoses/Back/TreasureChest_7.jpg) |
| ![보물상자 마을 여관 · 보물함 열쇠를 든 주인](Images/Npcs/Concepts/TreasureChest_8.jpg)<br>**여관** · 보물함 열쇠를 든 주인 | [![보물상자 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/TreasureChest_8.jpg)](Images/Npcs/TPoses/TreasureChest_8.jpg) | [![보물상자 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TreasureChest_8.jpg)](Images/Npcs/TPoses/Back/TreasureChest_8.jpg) |

## 투기장

`Colosseum` · [주민 사진](NPCS.md#투기장) · [목록](#마을-찾기)

흠집 난 청동과 붉은 군기에 모래가 밴다. 연전 참가를 받는 전사에게는 신청서를, 다음 상대를 알리는 심판에게는 대진패를 준다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![투기장 연전 접수 · 시합 신청서를 쥔 야만전사](Images/Npcs/Concepts/Colosseum_0.jpg)<br>**연전 접수** · 시합 신청서를 쥔 야만전사 | [![투기장 연전 접수 정면 T포즈](Images/Npcs/TPoses/Preview/Colosseum_0.jpg)](Images/Npcs/TPoses/Colosseum_0.jpg) | [![투기장 연전 접수 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Colosseum_0.jpg)](Images/Npcs/TPoses/Back/Colosseum_0.jpg) |
| ![투기장 무기 · 도전자의 송곳을 든 검투사](Images/Npcs/Concepts/Colosseum_1.jpg)<br>**무기** · 도전자의 송곳을 든 검투사 | [![투기장 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Colosseum_1.jpg)](Images/Npcs/TPoses/Colosseum_1.jpg) | [![투기장 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Colosseum_1.jpg)](Images/Npcs/TPoses/Back/Colosseum_1.jpg) |
| ![투기장 투구 · 청동 창살 투구를 든 거한](Images/Npcs/Concepts/Colosseum_2.jpg)<br>**투구** · 청동 창살 투구를 든 거한 | [![투기장 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Colosseum_2.jpg)](Images/Npcs/TPoses/Colosseum_2.jpg) | [![투기장 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Colosseum_2.jpg)](Images/Npcs/TPoses/Back/Colosseum_2.jpg) |
| ![투기장 액세서리 · 사자 이빨을 꿴 세공사](Images/Npcs/Concepts/Colosseum_3.jpg)<br>**액세서리** · 사자 이빨을 꿴 세공사 | [![투기장 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Colosseum_3.jpg)](Images/Npcs/TPoses/Colosseum_3.jpg) | [![투기장 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Colosseum_3.jpg)](Images/Npcs/TPoses/Back/Colosseum_3.jpg) |
| ![투기장 갑옷 · 군기 흉갑을 든 트롤](Images/Npcs/Concepts/Colosseum_4.jpg)<br>**갑옷** · 군기 흉갑을 든 트롤 | [![투기장 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Colosseum_4.jpg)](Images/Npcs/TPoses/Colosseum_4.jpg) | [![투기장 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Colosseum_4.jpg)](Images/Npcs/TPoses/Back/Colosseum_4.jpg) |
| ![투기장 사건 연출 · 짐승 대진패를 올린 심판](Images/Npcs/Concepts/Colosseum_5.jpg)<br>**사건 연출** · 짐승 대진패를 올린 심판 | [![투기장 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Colosseum_5.jpg)](Images/Npcs/TPoses/Colosseum_5.jpg) | [![투기장 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Colosseum_5.jpg)](Images/Npcs/TPoses/Back/Colosseum_5.jpg) |
| ![투기장 장갑 · 청동 주먹 장갑을 두 손에 올린 기사](Images/Npcs/Concepts/Colosseum_6.jpg)<br>**장갑** · 청동 주먹 장갑을 두 손에 올린 기사 | [![투기장 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Colosseum_6.jpg)](Images/Npcs/TPoses/Colosseum_6.jpg) | [![투기장 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Colosseum_6.jpg)](Images/Npcs/TPoses/Back/Colosseum_6.jpg) |
| ![투기장 신발 · 징 박힌 샌들을 받쳐 든 오크](Images/Npcs/Concepts/Colosseum_7.jpg)<br>**신발** · 징 박힌 샌들을 받쳐 든 오크 | [![투기장 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Colosseum_7.jpg)](Images/Npcs/TPoses/Colosseum_7.jpg) | [![투기장 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Colosseum_7.jpg)](Images/Npcs/TPoses/Back/Colosseum_7.jpg) |
| ![투기장 여관 · 찬 음료를 권하는 주인](Images/Npcs/Concepts/Colosseum_8.jpg)<br>**여관** · 찬 음료를 권하는 주인 | [![투기장 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Colosseum_8.jpg)](Images/Npcs/TPoses/Colosseum_8.jpg) | [![투기장 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Colosseum_8.jpg)](Images/Npcs/TPoses/Back/Colosseum_8.jpg) |

## 서커스와 야시장

`Circus` · [주민 사진](NPCS.md#서커스와-야시장) · [목록](#마을-찾기)

야시장 천막의 자주색과 진홍 줄무늬, 회전목마의 금장 곡선을 쓴다. 단장은 모자를 높이고 광대는 주사위 한 알에 시선을 모은다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![서커스와 야시장 퀘스트 · 별빛 연미복의 서커스 단장](Images/Npcs/Concepts/Circus_0.jpg)<br>**퀘스트** · 별빛 연미복의 서커스 단장 | [![서커스와 야시장 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Circus_0.jpg)](Images/Npcs/TPoses/Circus_0.jpg) | [![서커스와 야시장 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Circus_0.jpg)](Images/Npcs/TPoses/Back/Circus_0.jpg) |
| ![서커스와 야시장 무기 · 지휘검을 세운 차력사](Images/Npcs/Concepts/Circus_1.jpg)<br>**무기** · 지휘검을 세운 차력사 | [![서커스와 야시장 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Circus_1.jpg)](Images/Npcs/TPoses/Circus_1.jpg) | [![서커스와 야시장 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Circus_1.jpg)](Images/Npcs/TPoses/Back/Circus_1.jpg) |
| ![서커스와 야시장 투구 · 사자 투구를 든 조련사](Images/Npcs/Concepts/Circus_2.jpg)<br>**투구** · 사자 투구를 든 조련사 | [![서커스와 야시장 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Circus_2.jpg)](Images/Npcs/TPoses/Circus_2.jpg) | [![서커스와 야시장 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Circus_2.jpg)](Images/Npcs/TPoses/Back/Circus_2.jpg) |
| ![서커스와 야시장 액세서리 · 목마 귀걸이를 단 무희](Images/Npcs/Concepts/Circus_3.jpg)<br>**액세서리** · 목마 귀걸이를 단 무희 | [![서커스와 야시장 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Circus_3.jpg)](Images/Npcs/TPoses/Circus_3.jpg) | [![서커스와 야시장 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Circus_3.jpg)](Images/Npcs/TPoses/Back/Circus_3.jpg) |
| ![서커스와 야시장 갑옷 · 마름모 흉갑을 든 드워프](Images/Npcs/Concepts/Circus_4.jpg)<br>**갑옷** · 마름모 흉갑을 든 드워프 | [![서커스와 야시장 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Circus_4.jpg)](Images/Npcs/TPoses/Circus_4.jpg) | [![서커스와 야시장 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Circus_4.jpg)](Images/Npcs/TPoses/Back/Circus_4.jpg) |
| ![서커스와 야시장 사건 · 홀짝 주사위를 던지는 광대](Images/Npcs/Concepts/Circus_5.jpg)<br>**사건** · 홀짝 주사위를 던지는 광대 | [![서커스와 야시장 사건 정면 T포즈](Images/Npcs/TPoses/Preview/Circus_5.jpg)](Images/Npcs/TPoses/Circus_5.jpg) | [![서커스와 야시장 사건 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Circus_5.jpg)](Images/Npcs/TPoses/Back/Circus_5.jpg) |
| ![서커스와 야시장 장갑 · 백합과 별을 수놓은 자줏빛 장갑을 내미는 마술사](Images/Npcs/Concepts/Circus_6.jpg)<br>**장갑** · 백합과 별을 수놓은 자줏빛 장갑을 내미는 마술사 | [![서커스와 야시장 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Circus_6.jpg)](Images/Npcs/TPoses/Circus_6.jpg) | [![서커스와 야시장 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Circus_6.jpg)](Images/Npcs/TPoses/Back/Circus_6.jpg) |
| ![서커스와 야시장 신발 · 쟁반에 줄타기 구두를 올린 곡예사](Images/Npcs/Concepts/Circus_7.jpg)<br>**신발** · 쟁반에 줄타기 구두를 올린 곡예사 | [![서커스와 야시장 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Circus_7.jpg)](Images/Npcs/TPoses/Circus_7.jpg) | [![서커스와 야시장 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Circus_7.jpg)](Images/Npcs/TPoses/Back/Circus_7.jpg) |
| ![서커스와 야시장 여관 · 별 등불을 든 주인](Images/Npcs/Concepts/Circus_8.jpg)<br>**여관** · 별 등불을 든 주인 | [![서커스와 야시장 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Circus_8.jpg)](Images/Npcs/TPoses/Circus_8.jpg) | [![서커스와 야시장 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Circus_8.jpg)](Images/Npcs/TPoses/Back/Circus_8.jpg) |

## 신성 마을

`Sanctuary` · [주민 사진](NPCS.md#신성-마을) · [목록](#마을-찾기)

흰 의례복에 스테인드글라스의 청록과 옅은 금빛을 얹는다. 사제가 펼치는 책 위로 치유의 빛이 떠오른다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![신성 마을 퀘스트 · 순례 의뢰서를 건네는 수도자](Images/Npcs/Concepts/Sanctuary_0.jpg)<br>**퀘스트** · 순례 의뢰서를 건네는 수도자 | [![신성 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Sanctuary_0.jpg)](Images/Npcs/TPoses/Sanctuary_0.jpg) | [![신성 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Sanctuary_0.jpg)](Images/Npcs/TPoses/Back/Sanctuary_0.jpg) |
| ![신성 마을 무기 · 순례자의 촛대를 든 성기사](Images/Npcs/Concepts/Sanctuary_1.jpg)<br>**무기** · 순례자의 촛대를 든 성기사 | [![신성 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Sanctuary_1.jpg)](Images/Npcs/TPoses/Sanctuary_1.jpg) | [![신성 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Sanctuary_1.jpg)](Images/Npcs/TPoses/Back/Sanctuary_1.jpg) |
| ![신성 마을 투구 · 금테를 두른 상아색 투구를 든 장인](Images/Npcs/Concepts/Sanctuary_2.jpg)<br>**투구** · 금테를 두른 상아색 투구를 든 장인 | [![신성 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Sanctuary_2.jpg)](Images/Npcs/TPoses/Sanctuary_2.jpg) | [![신성 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Sanctuary_2.jpg)](Images/Npcs/TPoses/Back/Sanctuary_2.jpg) |
| ![신성 마을 액세서리 · 유리 목걸이를 진열판에 건 세공사](Images/Npcs/Concepts/Sanctuary_3.jpg)<br>**액세서리** · 유리 목걸이를 진열판에 건 세공사 | [![신성 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Sanctuary_3.jpg)](Images/Npcs/TPoses/Sanctuary_3.jpg) | [![신성 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Sanctuary_3.jpg)](Images/Npcs/TPoses/Back/Sanctuary_3.jpg) |
| ![신성 마을 갑옷 · 정화의 예복을 펼친 의장관](Images/Npcs/Concepts/Sanctuary_4.jpg)<br>**갑옷** · 정화의 예복을 펼친 의장관 | [![신성 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Sanctuary_4.jpg)](Images/Npcs/TPoses/Sanctuary_4.jpg) | [![신성 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Sanctuary_4.jpg)](Images/Npcs/TPoses/Back/Sanctuary_4.jpg) |
| ![신성 마을 사건 · 치유를 가르치는 사제](Images/Npcs/Concepts/Sanctuary_5.jpg)<br>**사건** · 치유를 가르치는 사제 | [![신성 마을 사건 정면 T포즈](Images/Npcs/TPoses/Preview/Sanctuary_5.jpg)](Images/Npcs/TPoses/Sanctuary_5.jpg) | [![신성 마을 사건 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Sanctuary_5.jpg)](Images/Npcs/TPoses/Back/Sanctuary_5.jpg) |
| ![신성 마을 장갑 · 백합 장갑을 받쳐 든 수녀](Images/Npcs/Concepts/Sanctuary_6.jpg)<br>**장갑** · 백합 장갑을 받쳐 든 수녀 | [![신성 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Sanctuary_6.jpg)](Images/Npcs/TPoses/Sanctuary_6.jpg) | [![신성 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Sanctuary_6.jpg)](Images/Npcs/TPoses/Back/Sanctuary_6.jpg) |
| ![신성 마을 신발 · 흰 순례화를 받쳐 든 순례자](Images/Npcs/Concepts/Sanctuary_7.jpg)<br>**신발** · 흰 순례화를 받쳐 든 순례자 | [![신성 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Sanctuary_7.jpg)](Images/Npcs/TPoses/Sanctuary_7.jpg) | [![신성 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Sanctuary_7.jpg)](Images/Npcs/TPoses/Back/Sanctuary_7.jpg) |
| ![신성 마을 여관 · 더운물을 권하는 주인](Images/Npcs/Concepts/Sanctuary_8.jpg)<br>**여관** · 더운물을 권하는 주인 | [![신성 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Sanctuary_8.jpg)](Images/Npcs/TPoses/Sanctuary_8.jpg) | [![신성 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Sanctuary_8.jpg)](Images/Npcs/TPoses/Back/Sanctuary_8.jpg) |

## 마탑

`MageTower` · [주민 사진](NPCS.md#마탑) · [목록](#마을-찾기)

별빛이 흐르는 긴 로브를 입힌다. 장신구에는 천구의 궤도를 새긴다. 활시위의 별자리 무늬를 관모에 금실로 수놓는다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![마탑 퀘스트 · 의뢰 두루마리를 펼친 서고지기](Images/Npcs/Concepts/MageTower_0.jpg)<br>**퀘스트** · 의뢰 두루마리를 펼친 서고지기 | [![마탑 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/MageTower_0.jpg)](Images/Npcs/TPoses/MageTower_0.jpg) | [![마탑 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MageTower_0.jpg)](Images/Npcs/TPoses/Back/MageTower_0.jpg) |
| ![마탑 무기 · 별자리 활을 든 활장이](Images/Npcs/Concepts/MageTower_1.jpg)<br>**무기** · 별자리 활을 든 활장이 | [![마탑 무기 정면 T포즈](Images/Npcs/TPoses/Preview/MageTower_1.jpg)](Images/Npcs/TPoses/MageTower_1.jpg) | [![마탑 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MageTower_1.jpg)](Images/Npcs/TPoses/Back/MageTower_1.jpg) |
| ![마탑 투구 · 관모에 금실로 별자리를 수놓는 세공사](Images/Npcs/Concepts/MageTower_2.jpg)<br>**투구** · 관모에 금실로 별자리를 수놓는 세공사 | [![마탑 투구 정면 T포즈](Images/Npcs/TPoses/Preview/MageTower_2.jpg)](Images/Npcs/TPoses/MageTower_2.jpg) | [![마탑 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MageTower_2.jpg)](Images/Npcs/TPoses/Back/MageTower_2.jpg) |
| ![마탑 액세서리 · 천구의 목걸이를 받침대에 올린 마법사](Images/Npcs/Concepts/MageTower_3.jpg)<br>**액세서리** · 천구의 목걸이를 받침대에 올린 마법사 | [![마탑 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/MageTower_3.jpg)](Images/Npcs/TPoses/MageTower_3.jpg) | [![마탑 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MageTower_3.jpg)](Images/Npcs/TPoses/Back/MageTower_3.jpg) |
| ![마탑 갑옷 · 달의 문 예복을 펼친 재단사](Images/Npcs/Concepts/MageTower_4.jpg)<br>**갑옷** · 달의 문 예복을 펼친 재단사 | [![마탑 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/MageTower_4.jpg)](Images/Npcs/TPoses/MageTower_4.jpg) | [![마탑 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MageTower_4.jpg)](Images/Npcs/TPoses/Back/MageTower_4.jpg) |
| ![마탑 사건 연출 · 천구를 다루는 대마법사](Images/Npcs/Concepts/MageTower_5.jpg)<br>**사건 연출** · 천구를 다루는 대마법사 | [![마탑 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/MageTower_5.jpg)](Images/Npcs/TPoses/MageTower_5.jpg) | [![마탑 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MageTower_5.jpg)](Images/Npcs/TPoses/Back/MageTower_5.jpg) |
| ![마탑 장갑 · 마법진 장갑을 두 손에 올린 청년](Images/Npcs/Concepts/MageTower_6.jpg)<br>**장갑** · 마법진 장갑을 두 손에 올린 청년 | [![마탑 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/MageTower_6.jpg)](Images/Npcs/TPoses/MageTower_6.jpg) | [![마탑 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MageTower_6.jpg)](Images/Npcs/TPoses/Back/MageTower_6.jpg) |
| ![마탑 신발 · 초승달 굽 장화를 받쳐 든 자객](Images/Npcs/Concepts/MageTower_7.jpg)<br>**신발** · 초승달 굽 장화를 받쳐 든 자객 | [![마탑 신발 정면 T포즈](Images/Npcs/TPoses/Preview/MageTower_7.jpg)](Images/Npcs/TPoses/MageTower_7.jpg) | [![마탑 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MageTower_7.jpg)](Images/Npcs/TPoses/Back/MageTower_7.jpg) |
| ![마탑 여관 · 책갈피 열쇠를 든 주인](Images/Npcs/Concepts/MageTower_8.jpg)<br>**여관** · 책갈피 열쇠를 든 주인 | [![마탑 여관 정면 T포즈](Images/Npcs/TPoses/Preview/MageTower_8.jpg)](Images/Npcs/TPoses/MageTower_8.jpg) | [![마탑 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/MageTower_8.jpg)](Images/Npcs/TPoses/Back/MageTower_8.jpg) |

## 네온 시티

`Cyberpunk` · [주민 사진](NPCS.md#네온-시티) · [목록](#마을-찾기)

검은 합금 장비에 청록과 자홍색 빛을 가늘게 흘린다. 상인은 기계 사냥개가 표시된 조종기를 내밀어 판매할 로봇을 소개한다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![네온 시티 퀘스트 · 손목 단말을 켠 전령](Images/Npcs/Concepts/Cyberpunk_0.jpg)<br>**퀘스트** · 손목 단말을 켠 전령 | [![네온 시티 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Cyberpunk_0.jpg)](Images/Npcs/TPoses/Cyberpunk_0.jpg) | [![네온 시티 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cyberpunk_0.jpg)](Images/Npcs/TPoses/Back/Cyberpunk_0.jpg) |
| ![네온 시티 무기 · 네온 저격총을 든 로봇](Images/Npcs/Concepts/Cyberpunk_1.jpg)<br>**무기** · 네온 저격총을 든 로봇 | [![네온 시티 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Cyberpunk_1.jpg)](Images/Npcs/TPoses/Cyberpunk_1.jpg) | [![네온 시티 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cyberpunk_1.jpg)](Images/Npcs/TPoses/Back/Cyberpunk_1.jpg) |
| ![네온 시티 투구 · 이중 필터 방독면을 든 정비사](Images/Npcs/Concepts/Cyberpunk_2.jpg)<br>**투구** · 이중 필터 방독면을 든 정비사 | [![네온 시티 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Cyberpunk_2.jpg)](Images/Npcs/TPoses/Cyberpunk_2.jpg) | [![네온 시티 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cyberpunk_2.jpg)](Images/Npcs/TPoses/Back/Cyberpunk_2.jpg) |
| ![네온 시티 액세서리 · 번개 귀걸이를 단 청년](Images/Npcs/Concepts/Cyberpunk_3.jpg)<br>**액세서리** · 번개 귀걸이를 단 청년 | [![네온 시티 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Cyberpunk_3.jpg)](Images/Npcs/TPoses/Cyberpunk_3.jpg) | [![네온 시티 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cyberpunk_3.jpg)](Images/Npcs/TPoses/Back/Cyberpunk_3.jpg) |
| ![네온 시티 갑옷 · 합금 흉갑을 든 기계 경비](Images/Npcs/Concepts/Cyberpunk_4.jpg)<br>**갑옷** · 합금 흉갑을 든 기계 경비 | [![네온 시티 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Cyberpunk_4.jpg)](Images/Npcs/TPoses/Cyberpunk_4.jpg) | [![네온 시티 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cyberpunk_4.jpg)](Images/Npcs/TPoses/Back/Cyberpunk_4.jpg) |
| ![네온 시티 사건 · 조종기를 내미는 로봇 상인](Images/Npcs/Concepts/Cyberpunk_5.jpg)<br>**사건** · 조종기를 내미는 로봇 상인 | [![네온 시티 사건 정면 T포즈](Images/Npcs/TPoses/Preview/Cyberpunk_5.jpg)](Images/Npcs/TPoses/Cyberpunk_5.jpg) | [![네온 시티 사건 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cyberpunk_5.jpg)](Images/Npcs/TPoses/Back/Cyberpunk_5.jpg) |
| ![네온 시티 장갑 · 푸른 회로 장갑을 내미는 기술자](Images/Npcs/Concepts/Cyberpunk_6.jpg)<br>**장갑** · 푸른 회로 장갑을 내미는 기술자 | [![네온 시티 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Cyberpunk_6.jpg)](Images/Npcs/TPoses/Cyberpunk_6.jpg) | [![네온 시티 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cyberpunk_6.jpg)](Images/Npcs/TPoses/Back/Cyberpunk_6.jpg) |
| ![네온 시티 신발 · 자기부상 운동화를 든 정찰원](Images/Npcs/Concepts/Cyberpunk_7.jpg)<br>**신발** · 자기부상 운동화를 든 정찰원 | [![네온 시티 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Cyberpunk_7.jpg)](Images/Npcs/TPoses/Cyberpunk_7.jpg) | [![네온 시티 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cyberpunk_7.jpg)](Images/Npcs/TPoses/Back/Cyberpunk_7.jpg) |
| ![네온 시티 여관 · 객실 카드키를 든 주인](Images/Npcs/Concepts/Cyberpunk_8.jpg)<br>**여관** · 객실 카드키를 든 주인 | [![네온 시티 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Cyberpunk_8.jpg)](Images/Npcs/TPoses/Cyberpunk_8.jpg) | [![네온 시티 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cyberpunk_8.jpg)](Images/Npcs/TPoses/Back/Cyberpunk_8.jpg) |

## 백야 정거장

`WhiteOrbit` · [주민 사진](NPCS.md#백야-정거장) · [목록](#마을-찾기)

백색 외장과 푸른 광섬유로 궤도 관문의 곡선을 잇는다. 로봇의 눈은 원형과 세로선으로 나누고 의무관은 교체용 기계 팔의 관절을 짚어 보인다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![백야 정거장 퀘스트 · 궤도 지도를 띄운 안드로이드](Images/Npcs/Concepts/WhiteOrbit_0.jpg)<br>**퀘스트** · 궤도 지도를 띄운 안드로이드 | [![백야 정거장 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/WhiteOrbit_0.jpg)](Images/Npcs/TPoses/WhiteOrbit_0.jpg) | [![백야 정거장 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WhiteOrbit_0.jpg)](Images/Npcs/TPoses/Back/WhiteOrbit_0.jpg) |
| ![백야 정거장 무기 · 에너지 검을 든 로봇](Images/Npcs/Concepts/WhiteOrbit_1.jpg)<br>**무기** · 에너지 검을 든 로봇 | [![백야 정거장 무기 정면 T포즈](Images/Npcs/TPoses/Preview/WhiteOrbit_1.jpg)](Images/Npcs/TPoses/WhiteOrbit_1.jpg) | [![백야 정거장 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WhiteOrbit_1.jpg)](Images/Npcs/TPoses/Back/WhiteOrbit_1.jpg) |
| ![백야 정거장 투구 · 반사창 헬멧을 든 조종사](Images/Npcs/Concepts/WhiteOrbit_2.jpg)<br>**투구** · 반사창 헬멧을 든 조종사 | [![백야 정거장 투구 정면 T포즈](Images/Npcs/TPoses/Preview/WhiteOrbit_2.jpg)](Images/Npcs/TPoses/WhiteOrbit_2.jpg) | [![백야 정거장 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WhiteOrbit_2.jpg)](Images/Npcs/TPoses/Back/WhiteOrbit_2.jpg) |
| ![백야 정거장 액세서리 · 궤도 팔찌를 든 로봇](Images/Npcs/Concepts/WhiteOrbit_3.jpg)<br>**액세서리** · 궤도 팔찌를 든 로봇 | [![백야 정거장 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/WhiteOrbit_3.jpg)](Images/Npcs/TPoses/WhiteOrbit_3.jpg) | [![백야 정거장 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WhiteOrbit_3.jpg)](Images/Npcs/TPoses/Back/WhiteOrbit_3.jpg) |
| ![백야 정거장 갑옷 · 우주복 흉갑을 든 경비 로봇](Images/Npcs/Concepts/WhiteOrbit_4.jpg)<br>**갑옷** · 우주복 흉갑을 든 경비 로봇 | [![백야 정거장 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/WhiteOrbit_4.jpg)](Images/Npcs/TPoses/WhiteOrbit_4.jpg) | [![백야 정거장 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WhiteOrbit_4.jpg)](Images/Npcs/TPoses/Back/WhiteOrbit_4.jpg) |
| ![백야 정거장 사건 연출 · 기계 팔을 살피는 의무관](Images/Npcs/Concepts/WhiteOrbit_5.jpg)<br>**사건 연출** · 기계 팔을 살피는 의무관 | [![백야 정거장 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/WhiteOrbit_5.jpg)](Images/Npcs/TPoses/WhiteOrbit_5.jpg) | [![백야 정거장 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WhiteOrbit_5.jpg)](Images/Npcs/TPoses/Back/WhiteOrbit_5.jpg) |
| ![백야 정거장 장갑 · 기압 장갑을 받쳐 든 기계 파수꾼](Images/Npcs/Concepts/WhiteOrbit_6.jpg)<br>**장갑** · 기압 장갑을 받쳐 든 기계 파수꾼 | [![백야 정거장 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/WhiteOrbit_6.jpg)](Images/Npcs/TPoses/WhiteOrbit_6.jpg) | [![백야 정거장 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WhiteOrbit_6.jpg)](Images/Npcs/TPoses/Back/WhiteOrbit_6.jpg) |
| ![백야 정거장 신발 · 자석 장화를 받쳐 든 정비사](Images/Npcs/Concepts/WhiteOrbit_7.jpg)<br>**신발** · 자석 장화를 받쳐 든 정비사 | [![백야 정거장 신발 정면 T포즈](Images/Npcs/TPoses/Preview/WhiteOrbit_7.jpg)](Images/Npcs/TPoses/WhiteOrbit_7.jpg) | [![백야 정거장 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WhiteOrbit_7.jpg)](Images/Npcs/TPoses/Back/WhiteOrbit_7.jpg) |
| ![백야 정거장 여관 · 수면실 열쇠를 건네는 승무원](Images/Npcs/Concepts/WhiteOrbit_8.jpg)<br>**여관** · 수면실 열쇠를 건네는 승무원 | [![백야 정거장 여관 정면 T포즈](Images/Npcs/TPoses/Preview/WhiteOrbit_8.jpg)](Images/Npcs/TPoses/WhiteOrbit_8.jpg) | [![백야 정거장 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/WhiteOrbit_8.jpg)](Images/Npcs/TPoses/Back/WhiteOrbit_8.jpg) |

## 추가 사건 인물

[오크 부족](#오크-부족)에서는 북잡이와 함께 고를 수 있는 용병 두 명을, [마법학교](#마법학교-마을)에서는 화염 교수와 함께 수업을 맡는 교수 두 명을 더 그렸다. [황금밀밭](#황금밀밭-마을)의 무작위 사건 후보는 처음 만났을 때 정체가 드러나지 않도록 소속을 알 수 있는 휘장을 뺐다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![오크 망치병 · 가벼운 차림에 커다란 돌망치](Images/Npcs/Concepts/Encounter_0.jpg)<br>**오크 망치병**<br>가벼운 차림에 커다란 돌망치 | [![오크 망치병 정면 T포즈](Images/Npcs/TPoses/Preview/Encounter_0.jpg)](Images/Npcs/TPoses/Encounter_0.jpg) | [![오크 망치병 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Encounter_0.jpg)](Images/Npcs/TPoses/Back/Encounter_0.jpg) |
| ![붉은 도끼 오크 · 몸을 가리는 중갑과 넓은 도끼날](Images/Npcs/Concepts/Encounter_1.jpg)<br>**붉은 도끼 오크**<br>몸을 가리는 중갑과 넓은 도끼날 | [![붉은 도끼 오크 정면 T포즈](Images/Npcs/TPoses/Preview/Encounter_1.jpg)](Images/Npcs/TPoses/Encounter_1.jpg) | [![붉은 도끼 오크 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Encounter_1.jpg)](Images/Npcs/TPoses/Back/Encounter_1.jpg) |
| ![냉기 교수 · 서리빛 옷깃과 손끝의 고드름](Images/Npcs/Concepts/Encounter_2.jpg)<br>**냉기 교수**<br>서리빛 옷깃과 손끝의 고드름 | [![냉기 교수 정면 T포즈](Images/Npcs/TPoses/Preview/Encounter_2.jpg)](Images/Npcs/TPoses/Encounter_2.jpg) | [![냉기 교수 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Encounter_2.jpg)](Images/Npcs/TPoses/Back/Encounter_2.jpg) |
| ![번개 교수 · 솟은 머리카락과 주먹 위의 번개](Images/Npcs/Concepts/Encounter_3.jpg)<br>**번개 교수**<br>솟은 머리카락과 주먹 위의 번개 | [![번개 교수 정면 T포즈](Images/Npcs/TPoses/Preview/Encounter_3.jpg)](Images/Npcs/TPoses/Encounter_3.jpg) | [![번개 교수 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Encounter_3.jpg)](Images/Npcs/TPoses/Back/Encounter_3.jpg) |
| ![기억을 잃은 기사 · 문장 없는 갑옷과 부러진 검](Images/Npcs/Concepts/Encounter_4.jpg)<br>**기억을 잃은 기사**<br>문장 없는 갑옷과 부러진 검 | [![기억을 잃은 기사 정면 T포즈](Images/Npcs/TPoses/Preview/Encounter_4.jpg)](Images/Npcs/TPoses/Encounter_4.jpg) | [![기억을 잃은 기사 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Encounter_4.jpg)](Images/Npcs/TPoses/Back/Encounter_4.jpg) |
| ![거지의 동전 · 두건 아래 눈빛과 동전 한 닢](Images/Npcs/Concepts/Encounter_5.jpg)<br>**거지의 동전**<br>두건 아래 눈빛과 동전 한 닢 | [![거지의 동전 정면 T포즈](Images/Npcs/TPoses/Preview/Encounter_5.jpg)](Images/Npcs/TPoses/Encounter_5.jpg) | [![거지의 동전 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Encounter_5.jpg)](Images/Npcs/TPoses/Back/Encounter_5.jpg) |
| ![할아버지의 마지막 씨앗 · 거친 손바닥에 놓인 씨앗](Images/Npcs/Concepts/Encounter_6.jpg)<br>**할아버지의 마지막 씨앗**<br>거친 손바닥에 놓인 씨앗 | [![할아버지의 마지막 씨앗 정면 T포즈](Images/Npcs/TPoses/Preview/Encounter_6.jpg)](Images/Npcs/TPoses/Encounter_6.jpg) | [![할아버지의 마지막 씨앗 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Encounter_6.jpg)](Images/Npcs/TPoses/Back/Encounter_6.jpg) |
| ![정체불명의 알을 파는 상인 · 품에 안은 금빛 반점의 알](Images/Npcs/Concepts/Encounter_7.jpg)<br>**정체불명의 알을 파는 상인**<br>품에 안은 금빛 반점의 알 | [![정체불명의 알을 파는 상인 정면 T포즈](Images/Npcs/TPoses/Preview/Encounter_7.jpg)](Images/Npcs/TPoses/Encounter_7.jpg) | [![정체불명의 알을 파는 상인 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Encounter_7.jpg)](Images/Npcs/TPoses/Back/Encounter_7.jpg) |
| ![도망친 노예 · 망토에 가린 끊어진 족쇄](Images/Npcs/Concepts/Encounter_8.jpg)<br>**도망친 노예**<br>망토에 가린 끊어진 족쇄 | [![도망친 노예 정면 T포즈](Images/Npcs/TPoses/Preview/Encounter_8.jpg)](Images/Npcs/TPoses/Encounter_8.jpg) | [![도망친 노예 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Encounter_8.jpg)](Images/Npcs/TPoses/Back/Encounter_8.jpg) |

## 보류 마을

[용 사원](#용-사원) · [거대한 책 속 마을](#거대한-책-속-마을) · [해저 왕국](#해저-왕국) · [무법자 마을](#무법자-마을) · [디젤펑크 도시](#디젤펑크-도시) · [고양이 마을](#고양이-마을) · [거북이 등껍질 마을](#거북이-등껍질-마을)

[주민 명단](../Source/ProjectAEditor/Scripts/TownResidents.py)에 외형이 등록된 곳 중 현재 여정에 등장하지 않는 마을이다.

## 용 사원

**등장 중지** · `DragonBones` · [주민 사진](NPCS.md#용-사원) · [목록](#마을-찾기)

왕좌로 오르는 참배로의 황금과 뼛빛을 함께 쓴다. 용의 시련을 주관하는 용인은 비늘패로 세 가지 선택을 제시한다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![용 사원 퀘스트 · 서약서를 든 뿔관 전사](Images/Npcs/Concepts/DragonBones_0.jpg)<br>**퀘스트** · 서약서를 든 뿔관 전사 | [![용 사원 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/DragonBones_0.jpg)](Images/Npcs/TPoses/DragonBones_0.jpg) | [![용 사원 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DragonBones_0.jpg)](Images/Npcs/TPoses/Back/DragonBones_0.jpg) |
| ![용 사원 무기 · 용의 이빨을 벼린 북방 전사](Images/Npcs/Concepts/DragonBones_1.jpg)<br>**무기** · 용의 이빨을 벼린 북방 전사 | [![용 사원 무기 정면 T포즈](Images/Npcs/TPoses/Preview/DragonBones_1.jpg)](Images/Npcs/TPoses/DragonBones_1.jpg) | [![용 사원 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DragonBones_1.jpg)](Images/Npcs/TPoses/Back/DragonBones_1.jpg) |
| ![용 사원 투구 · 뿔투구를 내미는 해골 기사](Images/Npcs/Concepts/DragonBones_2.jpg)<br>**투구** · 뿔투구를 내미는 해골 기사 | [![용 사원 투구 정면 T포즈](Images/Npcs/TPoses/Preview/DragonBones_2.jpg)](Images/Npcs/TPoses/DragonBones_2.jpg) | [![용 사원 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DragonBones_2.jpg)](Images/Npcs/TPoses/Back/DragonBones_2.jpg) |
| ![용 사원 액세서리 · 용암 심장을 든 드워프](Images/Npcs/Concepts/DragonBones_3.jpg)<br>**액세서리** · 용암 심장을 든 드워프 | [![용 사원 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/DragonBones_3.jpg)](Images/Npcs/TPoses/DragonBones_3.jpg) | [![용 사원 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DragonBones_3.jpg)](Images/Npcs/TPoses/Back/DragonBones_3.jpg) |
| ![용 사원 갑옷 · 용골 갈비갑을 안은 기사](Images/Npcs/Concepts/DragonBones_4.jpg)<br>**갑옷** · 용골 갈비갑을 안은 기사 | [![용 사원 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/DragonBones_4.jpg)](Images/Npcs/TPoses/DragonBones_4.jpg) | [![용 사원 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DragonBones_4.jpg)](Images/Npcs/TPoses/Back/DragonBones_4.jpg) |
| ![용 사원 사건 연출 · 비늘패를 내미는 용인 심판관](Images/Npcs/Concepts/DragonBones_5.jpg)<br>**사건 연출** · 비늘패를 내미는 용인 심판관 | [![용 사원 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/DragonBones_5.jpg)](Images/Npcs/TPoses/DragonBones_5.jpg) | [![용 사원 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DragonBones_5.jpg)](Images/Npcs/TPoses/Back/DragonBones_5.jpg) |
| ![용 사원 장갑 · 발톱 장갑을 내미는 무인](Images/Npcs/Concepts/DragonBones_6.jpg)<br>**장갑** · 발톱 장갑을 내미는 무인 | [![용 사원 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/DragonBones_6.jpg)](Images/Npcs/TPoses/DragonBones_6.jpg) | [![용 사원 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DragonBones_6.jpg)](Images/Npcs/TPoses/Back/DragonBones_6.jpg) |
| ![용 사원 신발 · 용비늘 장화를 받쳐 든 수선공](Images/Npcs/Concepts/DragonBones_7.jpg)<br>**신발** · 용비늘 장화를 받쳐 든 수선공 | [![용 사원 신발 정면 T포즈](Images/Npcs/TPoses/Preview/DragonBones_7.jpg)](Images/Npcs/TPoses/DragonBones_7.jpg) | [![용 사원 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DragonBones_7.jpg)](Images/Npcs/TPoses/Back/DragonBones_7.jpg) |
| ![용 사원 여관 · 용머리 찻주전자를 든 노인](Images/Npcs/Concepts/DragonBones_8.jpg)<br>**여관** · 용머리 찻주전자를 든 노인 | [![용 사원 여관 정면 T포즈](Images/Npcs/TPoses/Preview/DragonBones_8.jpg)](Images/Npcs/TPoses/DragonBones_8.jpg) | [![용 사원 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/DragonBones_8.jpg)](Images/Npcs/TPoses/Back/DragonBones_8.jpg) |

## 거대한 책 속 마을

**등장 중지** · `PopupBook` · [주민 사진](NPCS.md#거대한-책-속-마을) · [목록](#마을-찾기)

종이의 접힌 모서리, 제본실, 붉은 책갈피 끈이 옷과 장비를 이룬다. 배경 주민 자리에는 책을 펼쳐 이야기를 들려주는 주민을 둔다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![거대한 책 속 마을 퀘스트 · 팝업 성을 펼친 서기](Images/Npcs/Concepts/PopupBook_0.jpg)<br>**퀘스트** · 팝업 성을 펼친 서기 | [![거대한 책 속 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/PopupBook_0.jpg)](Images/Npcs/TPoses/PopupBook_0.jpg) | [![거대한 책 속 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PopupBook_0.jpg)](Images/Npcs/TPoses/Back/PopupBook_0.jpg) |
| ![거대한 책 속 마을 무기 · 접어 둔 종이새를 든 활장이](Images/Npcs/Concepts/PopupBook_1.jpg)<br>**무기** · 접어 둔 종이새를 든 활장이 | [![거대한 책 속 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/PopupBook_1.jpg)](Images/Npcs/TPoses/PopupBook_1.jpg) | [![거대한 책 속 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PopupBook_1.jpg)](Images/Npcs/TPoses/Back/PopupBook_1.jpg) |
| ![거대한 책 속 마을 투구 · 종이 투구를 접는 장인](Images/Npcs/Concepts/PopupBook_2.jpg)<br>**투구** · 종이 투구를 접는 장인 | [![거대한 책 속 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/PopupBook_2.jpg)](Images/Npcs/TPoses/PopupBook_2.jpg) | [![거대한 책 속 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PopupBook_2.jpg)](Images/Npcs/TPoses/Back/PopupBook_2.jpg) |
| ![거대한 책 속 마을 액세서리 · 오답 노트 인장을 든 청년](Images/Npcs/Concepts/PopupBook_3.jpg)<br>**액세서리** · 오답 노트 인장을 든 청년 | [![거대한 책 속 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/PopupBook_3.jpg)](Images/Npcs/TPoses/PopupBook_3.jpg) | [![거대한 책 속 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PopupBook_3.jpg)](Images/Npcs/TPoses/Back/PopupBook_3.jpg) |
| ![거대한 책 속 마을 갑옷 · 책등 흉갑을 편 제본공](Images/Npcs/Concepts/PopupBook_4.jpg)<br>**갑옷** · 책등 흉갑을 편 제본공 | [![거대한 책 속 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/PopupBook_4.jpg)](Images/Npcs/TPoses/PopupBook_4.jpg) | [![거대한 책 속 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PopupBook_4.jpg)](Images/Npcs/TPoses/Back/PopupBook_4.jpg) |
| ![거대한 책 속 마을 배경 주민 · 종이 용을 펼친 이야기꾼](Images/Npcs/Concepts/PopupBook_5.jpg)<br>**배경 주민** · 종이 용을 펼친 이야기꾼 | [![거대한 책 속 마을 배경 주민 정면 T포즈](Images/Npcs/TPoses/Preview/PopupBook_5.jpg)](Images/Npcs/TPoses/PopupBook_5.jpg) | [![거대한 책 속 마을 배경 주민 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PopupBook_5.jpg)](Images/Npcs/TPoses/Back/PopupBook_5.jpg) |
| ![거대한 책 속 마을 장갑 · 깃펜 장갑을 두 손에 올린 재봉사](Images/Npcs/Concepts/PopupBook_6.jpg)<br>**장갑** · 깃펜 장갑을 두 손에 올린 재봉사 | [![거대한 책 속 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/PopupBook_6.jpg)](Images/Npcs/TPoses/PopupBook_6.jpg) | [![거대한 책 속 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PopupBook_6.jpg)](Images/Npcs/TPoses/Back/PopupBook_6.jpg) |
| ![거대한 책 속 마을 신발 · 책갈피 끈 장화를 내미는 구두장이](Images/Npcs/Concepts/PopupBook_7.jpg)<br>**신발** · 책갈피 끈 장화를 내미는 구두장이 | [![거대한 책 속 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/PopupBook_7.jpg)](Images/Npcs/TPoses/PopupBook_7.jpg) | [![거대한 책 속 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PopupBook_7.jpg)](Images/Npcs/TPoses/Back/PopupBook_7.jpg) |
| ![거대한 책 속 마을 여관 · 책 열쇠를 든 주인](Images/Npcs/Concepts/PopupBook_8.jpg)<br>**여관** · 책 열쇠를 든 주인 | [![거대한 책 속 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/PopupBook_8.jpg)](Images/Npcs/TPoses/PopupBook_8.jpg) | [![거대한 책 속 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/PopupBook_8.jpg)](Images/Npcs/TPoses/Back/PopupBook_8.jpg) |

## 해저 왕국

**등장 중지** · `Atlantis` · [목록](#마을-찾기)

물결을 따라 머리카락과 망토가 떠오른다. 분홍 산호와 푸른 녹청 사이에서 조개를 열 때만 진주의 빛이 얼굴에 닿는다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![해저 왕국 퀘스트 · 삼지창 석판을 든 전령](Images/Npcs/Concepts/Atlantis_0.jpg)<br>**퀘스트** · 삼지창 석판을 든 전령 | [![해저 왕국 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Atlantis_0.jpg)](Images/Npcs/TPoses/Atlantis_0.jpg) | [![해저 왕국 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Atlantis_0.jpg)](Images/Npcs/TPoses/Back/Atlantis_0.jpg) |
| ![해저 왕국 무기 · 왕의 삼지창을 든 대장장이](Images/Npcs/Concepts/Atlantis_1.jpg)<br>**무기** · 왕의 삼지창을 든 대장장이 | [![해저 왕국 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Atlantis_1.jpg)](Images/Npcs/TPoses/Atlantis_1.jpg) | [![해저 왕국 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Atlantis_1.jpg)](Images/Npcs/TPoses/Back/Atlantis_1.jpg) |
| ![해저 왕국 투구 · 산호 왕관을 든 장인](Images/Npcs/Concepts/Atlantis_2.jpg)<br>**투구** · 산호 왕관을 든 장인 | [![해저 왕국 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Atlantis_2.jpg)](Images/Npcs/TPoses/Atlantis_2.jpg) | [![해저 왕국 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Atlantis_2.jpg)](Images/Npcs/TPoses/Back/Atlantis_2.jpg) |
| ![해저 왕국 액세서리 · 소라 목걸이를 건 청년](Images/Npcs/Concepts/Atlantis_3.jpg)<br>**액세서리** · 소라 목걸이를 건 청년 | [![해저 왕국 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Atlantis_3.jpg)](Images/Npcs/TPoses/Atlantis_3.jpg) | [![해저 왕국 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Atlantis_3.jpg)](Images/Npcs/TPoses/Back/Atlantis_3.jpg) |
| ![해저 왕국 갑옷 · 자개 흉갑을 든 경비](Images/Npcs/Concepts/Atlantis_4.jpg)<br>**갑옷** · 자개 흉갑을 든 경비 | [![해저 왕국 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Atlantis_4.jpg)](Images/Npcs/TPoses/Atlantis_4.jpg) | [![해저 왕국 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Atlantis_4.jpg)](Images/Npcs/TPoses/Back/Atlantis_4.jpg) |
| ![해저 왕국 사건 연출 · 진주 조개를 여는 봉인술사](Images/Npcs/Concepts/Atlantis_5.jpg)<br>**사건 연출** · 진주 조개를 여는 봉인술사 | [![해저 왕국 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Atlantis_5.jpg)](Images/Npcs/TPoses/Atlantis_5.jpg) | [![해저 왕국 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Atlantis_5.jpg)](Images/Npcs/TPoses/Back/Atlantis_5.jpg) |
| ![해저 왕국 장갑 · 물결무늬 장갑을 받쳐 든 직조공](Images/Npcs/Concepts/Atlantis_6.jpg)<br>**장갑** · 물결무늬 장갑을 받쳐 든 직조공 | [![해저 왕국 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Atlantis_6.jpg)](Images/Npcs/TPoses/Atlantis_6.jpg) | [![해저 왕국 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Atlantis_6.jpg)](Images/Npcs/TPoses/Back/Atlantis_6.jpg) |
| ![해저 왕국 신발 · 지느러미 장화를 받쳐 든 장인](Images/Npcs/Concepts/Atlantis_7.jpg)<br>**신발** · 지느러미 장화를 받쳐 든 장인 | [![해저 왕국 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Atlantis_7.jpg)](Images/Npcs/TPoses/Atlantis_7.jpg) | [![해저 왕국 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Atlantis_7.jpg)](Images/Npcs/TPoses/Back/Atlantis_7.jpg) |
| ![해저 왕국 여관 · 소라 등불을 든 주인](Images/Npcs/Concepts/Atlantis_8.jpg)<br>**여관** · 소라 등불을 든 주인 | [![해저 왕국 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Atlantis_8.jpg)](Images/Npcs/TPoses/Atlantis_8.jpg) | [![해저 왕국 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Atlantis_8.jpg)](Images/Npcs/TPoses/Back/Atlantis_8.jpg) |

## 무법자 마을

**등장 중지** · `Outlaw` · [목록](#마을-찾기)

빛바랜 남빛 천과 협곡의 붉은 먼지에 황동 박차가 반짝인다. 역장의 노선도와 결투 중개인의 수배서를 모자 챙 아래로 드러낸다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![무법자 마을 퀘스트 · 노선도를 펼친 역장](Images/Npcs/Concepts/Outlaw_0.jpg)<br>**퀘스트** · 노선도를 펼친 역장 | [![무법자 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Outlaw_0.jpg)](Images/Npcs/TPoses/Outlaw_0.jpg) | [![무법자 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Outlaw_0.jpg)](Images/Npcs/TPoses/Back/Outlaw_0.jpg) |
| ![무법자 마을 무기 · 긴 총신의 권총을 든 총포상](Images/Npcs/Concepts/Outlaw_1.jpg)<br>**무기** · 긴 총신의 권총을 든 총포상 | [![무법자 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Outlaw_1.jpg)](Images/Npcs/TPoses/Outlaw_1.jpg) | [![무법자 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Outlaw_1.jpg)](Images/Npcs/TPoses/Back/Outlaw_1.jpg) |
| ![무법자 마을 투구 · 가죽띠 모자를 든 모자장이](Images/Npcs/Concepts/Outlaw_2.jpg)<br>**투구** · 가죽띠 모자를 든 모자장이 | [![무법자 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Outlaw_2.jpg)](Images/Npcs/TPoses/Outlaw_2.jpg) | [![무법자 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Outlaw_2.jpg)](Images/Npcs/TPoses/Back/Outlaw_2.jpg) |
| ![무법자 마을 액세서리 · 보안관 배지를 닦는 세공사](Images/Npcs/Concepts/Outlaw_3.jpg)<br>**액세서리** · 보안관 배지를 닦는 세공사 | [![무법자 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Outlaw_3.jpg)](Images/Npcs/TPoses/Outlaw_3.jpg) | [![무법자 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Outlaw_3.jpg)](Images/Npcs/TPoses/Back/Outlaw_3.jpg) |
| ![무법자 마을 갑옷 · 가죽 조끼를 든 퇴역 기병](Images/Npcs/Concepts/Outlaw_4.jpg)<br>**갑옷** · 가죽 조끼를 든 퇴역 기병 | [![무법자 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Outlaw_4.jpg)](Images/Npcs/TPoses/Outlaw_4.jpg) | [![무법자 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Outlaw_4.jpg)](Images/Npcs/TPoses/Back/Outlaw_4.jpg) |
| ![무법자 마을 사건 연출 · 수배서를 펼친 결투 중개인](Images/Npcs/Concepts/Outlaw_5.jpg)<br>**사건 연출** · 수배서를 펼친 결투 중개인 | [![무법자 마을 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Outlaw_5.jpg)](Images/Npcs/TPoses/Outlaw_5.jpg) | [![무법자 마을 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Outlaw_5.jpg)](Images/Npcs/TPoses/Back/Outlaw_5.jpg) |
| ![무법자 마을 장갑 · 술 달린 가죽 장갑을 내미는 마부](Images/Npcs/Concepts/Outlaw_6.jpg)<br>**장갑** · 술 달린 가죽 장갑을 내미는 마부 | [![무법자 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Outlaw_6.jpg)](Images/Npcs/TPoses/Outlaw_6.jpg) | [![무법자 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Outlaw_6.jpg)](Images/Npcs/TPoses/Back/Outlaw_6.jpg) |
| ![무법자 마을 신발 · 박차 달린 장화를 받쳐 든 구두장이](Images/Npcs/Concepts/Outlaw_7.jpg)<br>**신발** · 박차 달린 장화를 받쳐 든 구두장이 | [![무법자 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Outlaw_7.jpg)](Images/Npcs/TPoses/Outlaw_7.jpg) | [![무법자 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Outlaw_7.jpg)](Images/Npcs/TPoses/Back/Outlaw_7.jpg) |
| ![무법자 마을 여관 · 놋쇠 열쇠를 든 주인](Images/Npcs/Concepts/Outlaw_8.jpg)<br>**여관** · 놋쇠 열쇠를 든 주인 | [![무법자 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Outlaw_8.jpg)](Images/Npcs/TPoses/Outlaw_8.jpg) | [![무법자 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Outlaw_8.jpg)](Images/Npcs/TPoses/Back/Outlaw_8.jpg) |

## 디젤펑크 도시

**등장 중지** · `Steam` · [목록](#마을-찾기)

그을린 회색 철판과 겨자색 작업복을 겹친다. 불법 개조공의 부품에는 과열의 징조인 붉은빛이 남는다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![디젤펑크 도시 퀘스트 · 전차 노선표를 든 작업반장](Images/Npcs/Concepts/Steam_0.jpg)<br>**퀘스트** · 전차 노선표를 든 작업반장 | [![디젤펑크 도시 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Steam_0.jpg)](Images/Npcs/TPoses/Steam_0.jpg) | [![디젤펑크 도시 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Steam_0.jpg)](Images/Npcs/TPoses/Back/Steam_0.jpg) |
| ![디젤펑크 도시 무기 · 리벳 망치를 멘 정비공](Images/Npcs/Concepts/Steam_1.jpg)<br>**무기** · 리벳 망치를 멘 정비공 | [![디젤펑크 도시 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Steam_1.jpg)](Images/Npcs/TPoses/Steam_1.jpg) | [![디젤펑크 도시 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Steam_1.jpg)](Images/Npcs/TPoses/Back/Steam_1.jpg) |
| ![디젤펑크 도시 투구 · 유리 눈 방독면을 든 기사](Images/Npcs/Concepts/Steam_2.jpg)<br>**투구** · 유리 눈 방독면을 든 기사 | [![디젤펑크 도시 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Steam_2.jpg)](Images/Npcs/TPoses/Steam_2.jpg) | [![디젤펑크 도시 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Steam_2.jpg)](Images/Npcs/TPoses/Back/Steam_2.jpg) |
| ![디젤펑크 도시 액세서리 · 압력계 시계를 연 노장](Images/Npcs/Concepts/Steam_3.jpg)<br>**액세서리** · 압력계 시계를 연 노장 | [![디젤펑크 도시 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Steam_3.jpg)](Images/Npcs/TPoses/Steam_3.jpg) | [![디젤펑크 도시 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Steam_3.jpg)](Images/Npcs/TPoses/Back/Steam_3.jpg) |
| ![디젤펑크 도시 갑옷 · 리벳 철갑을 든 용접공](Images/Npcs/Concepts/Steam_4.jpg)<br>**갑옷** · 리벳 철갑을 든 용접공 | [![디젤펑크 도시 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Steam_4.jpg)](Images/Npcs/TPoses/Steam_4.jpg) | [![디젤펑크 도시 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Steam_4.jpg)](Images/Npcs/TPoses/Back/Steam_4.jpg) |
| ![디젤펑크 도시 사건 연출 · 달군 부품을 집은 불법 개조공](Images/Npcs/Concepts/Steam_5.jpg)<br>**사건 연출** · 달군 부품을 집은 불법 개조공 | [![디젤펑크 도시 사건 연출 정면 T포즈](Images/Npcs/TPoses/Preview/Steam_5.jpg)](Images/Npcs/TPoses/Steam_5.jpg) | [![디젤펑크 도시 사건 연출 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Steam_5.jpg)](Images/Npcs/TPoses/Back/Steam_5.jpg) |
| ![디젤펑크 도시 장갑 · 과열 건틀릿을 내미는 기술자](Images/Npcs/Concepts/Steam_6.jpg)<br>**장갑** · 과열 건틀릿을 내미는 기술자 | [![디젤펑크 도시 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Steam_6.jpg)](Images/Npcs/TPoses/Steam_6.jpg) | [![디젤펑크 도시 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Steam_6.jpg)](Images/Npcs/TPoses/Back/Steam_6.jpg) |
| ![디젤펑크 도시 신발 · 강철코 장화를 받쳐 든 철도공](Images/Npcs/Concepts/Steam_7.jpg)<br>**신발** · 강철코 장화를 받쳐 든 철도공 | [![디젤펑크 도시 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Steam_7.jpg)](Images/Npcs/TPoses/Steam_7.jpg) | [![디젤펑크 도시 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Steam_7.jpg)](Images/Npcs/TPoses/Back/Steam_7.jpg) |
| ![디젤펑크 도시 여관 · 피스톤 열쇠를 든 모텔 주인](Images/Npcs/Concepts/Steam_8.jpg)<br>**여관** · 피스톤 열쇠를 든 모텔 주인 | [![디젤펑크 도시 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Steam_8.jpg)](Images/Npcs/TPoses/Steam_8.jpg) | [![디젤펑크 도시 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Steam_8.jpg)](Images/Npcs/TPoses/Back/Steam_8.jpg) |

## 고양이 마을

**보류** · `Cat` · [목록](#마을-찾기)

지붕 정원 고양이의 귀와 수염을 드러낸다. 털빛이 같은 주민은 앞발에 든 물건으로 구분하고 여관은 검은 망토의 인간이 맡는다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![고양이 마을 퀘스트 · 두루마리를 든 치즈 고양이](Images/Npcs/Concepts/Cat_0.jpg)<br>**퀘스트** · 두루마리를 든 치즈 고양이 | [![고양이 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/Cat_0.jpg)](Images/Npcs/TPoses/Cat_0.jpg) | [![고양이 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cat_0.jpg)](Images/Npcs/TPoses/Back/Cat_0.jpg) |
| ![고양이 마을 무기 · 생선뼈 검을 든 턱시도 고양이](Images/Npcs/Concepts/Cat_1.jpg)<br>**무기** · 생선뼈 검을 든 턱시도 고양이 | [![고양이 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/Cat_1.jpg)](Images/Npcs/TPoses/Cat_1.jpg) | [![고양이 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cat_1.jpg)](Images/Npcs/TPoses/Back/Cat_1.jpg) |
| ![고양이 마을 투구 · 귀 구멍 투구를 든 은빛 고양이](Images/Npcs/Concepts/Cat_2.jpg)<br>**투구** · 귀 구멍 투구를 든 은빛 고양이 | [![고양이 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/Cat_2.jpg)](Images/Npcs/TPoses/Cat_2.jpg) | [![고양이 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cat_2.jpg)](Images/Npcs/TPoses/Back/Cat_2.jpg) |
| ![고양이 마을 액세서리 · 방울 목걸이를 건 줄무늬 고양이](Images/Npcs/Concepts/Cat_3.jpg)<br>**액세서리** · 방울 목걸이를 건 줄무늬 고양이 | [![고양이 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/Cat_3.jpg)](Images/Npcs/TPoses/Cat_3.jpg) | [![고양이 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cat_3.jpg)](Images/Npcs/TPoses/Back/Cat_3.jpg) |
| ![고양이 마을 갑옷 · 비늘 흉갑을 든 치즈 고양이](Images/Npcs/Concepts/Cat_4.jpg)<br>**갑옷** · 비늘 흉갑을 든 치즈 고양이 | [![고양이 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/Cat_4.jpg)](Images/Npcs/TPoses/Cat_4.jpg) | [![고양이 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cat_4.jpg)](Images/Npcs/TPoses/Back/Cat_4.jpg) |
| ![고양이 마을 배경 주민 · 새싹을 품은 정원사 고양이](Images/Npcs/Concepts/Cat_5.jpg)<br>**배경 주민** · 새싹을 품은 정원사 고양이 | [![고양이 마을 배경 주민 정면 T포즈](Images/Npcs/TPoses/Preview/Cat_5.jpg)](Images/Npcs/TPoses/Cat_5.jpg) | [![고양이 마을 배경 주민 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cat_5.jpg)](Images/Npcs/TPoses/Back/Cat_5.jpg) |
| ![고양이 마을 장갑 · 발바닥 무늬 장갑을 앞발에 올린 검은 고양이](Images/Npcs/Concepts/Cat_6.jpg)<br>**장갑** · 발바닥 무늬 장갑을 앞발에 올린 검은 고양이 | [![고양이 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/Cat_6.jpg)](Images/Npcs/TPoses/Cat_6.jpg) | [![고양이 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cat_6.jpg)](Images/Npcs/TPoses/Back/Cat_6.jpg) |
| ![고양이 마을 신발 · 앞발로 장화를 받친 치즈 고양이](Images/Npcs/Concepts/Cat_7.jpg)<br>**신발** · 앞발로 장화를 받친 치즈 고양이 | [![고양이 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/Cat_7.jpg)](Images/Npcs/TPoses/Cat_7.jpg) | [![고양이 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cat_7.jpg)](Images/Npcs/TPoses/Back/Cat_7.jpg) |
| ![고양이 마을 여관 · 발 모양 열쇠를 든 인간 주인](Images/Npcs/Concepts/Cat_8.jpg)<br>**여관** · 발 모양 열쇠를 든 인간 주인 | [![고양이 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/Cat_8.jpg)](Images/Npcs/TPoses/Cat_8.jpg) | [![고양이 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/Cat_8.jpg)](Images/Npcs/TPoses/Back/Cat_8.jpg) |

## 거북이 등껍질 마을

**보류** · `TurtleShell` · [목록](#마을-찾기)

거북의 등딱지 무늬를 사람의 갑옷에도 이어 간다. 항로를 읽는 거북과 붉은 망토의 선장이 항해 시장의 첫인상을 만든다.

| 컨셉아트 | 정면 T포즈 | 후면 T포즈 |
|:---:|:---:|:---:|
| ![거북이 등껍질 마을 퀘스트 · 해도를 펼친 초록 바다거북](Images/Npcs/Concepts/TurtleShell_0.jpg)<br>**퀘스트** · 해도를 펼친 초록 바다거북 | [![거북이 등껍질 마을 퀘스트 정면 T포즈](Images/Npcs/TPoses/Preview/TurtleShell_0.jpg)](Images/Npcs/TPoses/TurtleShell_0.jpg) | [![거북이 등껍질 마을 퀘스트 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TurtleShell_0.jpg)](Images/Npcs/TPoses/Back/TurtleShell_0.jpg) |
| ![거북이 등껍질 마을 무기 · 뱃사람 칼을 든 인간 선장](Images/Npcs/Concepts/TurtleShell_1.jpg)<br>**무기** · 뱃사람 칼을 든 인간 선장 | [![거북이 등껍질 마을 무기 정면 T포즈](Images/Npcs/TPoses/Preview/TurtleShell_1.jpg)](Images/Npcs/TPoses/TurtleShell_1.jpg) | [![거북이 등껍질 마을 무기 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TurtleShell_1.jpg)](Images/Npcs/TPoses/Back/TurtleShell_1.jpg) |
| ![거북이 등껍질 마을 투구 · 황동 테를 댄 투구를 써 보는 푸른 거북](Images/Npcs/Concepts/TurtleShell_2.jpg)<br>**투구** · 황동 테를 댄 투구를 써 보는 푸른 거북 | [![거북이 등껍질 마을 투구 정면 T포즈](Images/Npcs/TPoses/Preview/TurtleShell_2.jpg)](Images/Npcs/TPoses/TurtleShell_2.jpg) | [![거북이 등껍질 마을 투구 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TurtleShell_2.jpg)](Images/Npcs/TPoses/Back/TurtleShell_2.jpg) |
| ![거북이 등껍질 마을 액세서리 · 닻 목걸이를 건 노을빛 거북](Images/Npcs/Concepts/TurtleShell_3.jpg)<br>**액세서리** · 닻 목걸이를 건 노을빛 거북 | [![거북이 등껍질 마을 액세서리 정면 T포즈](Images/Npcs/TPoses/Preview/TurtleShell_3.jpg)](Images/Npcs/TPoses/TurtleShell_3.jpg) | [![거북이 등껍질 마을 액세서리 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TurtleShell_3.jpg)](Images/Npcs/TPoses/Back/TurtleShell_3.jpg) |
| ![거북이 등껍질 마을 갑옷 · 등딱지 흉갑을 든 인간 장인](Images/Npcs/Concepts/TurtleShell_4.jpg)<br>**갑옷** · 등딱지 흉갑을 든 인간 장인 | [![거북이 등껍질 마을 갑옷 정면 T포즈](Images/Npcs/TPoses/Preview/TurtleShell_4.jpg)](Images/Npcs/TPoses/TurtleShell_4.jpg) | [![거북이 등껍질 마을 갑옷 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TurtleShell_4.jpg)](Images/Npcs/TPoses/Back/TurtleShell_4.jpg) |
| ![거북이 등껍질 마을 배경 주민 · 나침반을 읽는 산호빛 거북](Images/Npcs/Concepts/TurtleShell_5.jpg)<br>**배경 주민** · 나침반을 읽는 산호빛 거북 | [![거북이 등껍질 마을 배경 주민 정면 T포즈](Images/Npcs/TPoses/Preview/TurtleShell_5.jpg)](Images/Npcs/TPoses/TurtleShell_5.jpg) | [![거북이 등껍질 마을 배경 주민 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TurtleShell_5.jpg)](Images/Npcs/TPoses/Back/TurtleShell_5.jpg) |
| ![거북이 등껍질 마을 장갑 · 밧줄 장갑을 내미는 인간 직조공](Images/Npcs/Concepts/TurtleShell_6.jpg)<br>**장갑** · 밧줄 장갑을 내미는 인간 직조공 | [![거북이 등껍질 마을 장갑 정면 T포즈](Images/Npcs/TPoses/Preview/TurtleShell_6.jpg)](Images/Npcs/TPoses/TurtleShell_6.jpg) | [![거북이 등껍질 마을 장갑 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TurtleShell_6.jpg)](Images/Npcs/TPoses/Back/TurtleShell_6.jpg) |
| ![거북이 등껍질 마을 신발 · 갑판 장화를 받쳐 든 인간 사냥꾼](Images/Npcs/Concepts/TurtleShell_7.jpg)<br>**신발** · 갑판 장화를 받쳐 든 인간 사냥꾼 | [![거북이 등껍질 마을 신발 정면 T포즈](Images/Npcs/TPoses/Preview/TurtleShell_7.jpg)](Images/Npcs/TPoses/TurtleShell_7.jpg) | [![거북이 등껍질 마을 신발 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TurtleShell_7.jpg)](Images/Npcs/TPoses/Back/TurtleShell_7.jpg) |
| ![거북이 등껍질 마을 여관 · 선실 등불을 든 인간 주인](Images/Npcs/Concepts/TurtleShell_8.jpg)<br>**여관** · 선실 등불을 든 인간 주인 | [![거북이 등껍질 마을 여관 정면 T포즈](Images/Npcs/TPoses/Preview/TurtleShell_8.jpg)](Images/Npcs/TPoses/TurtleShell_8.jpg) | [![거북이 등껍질 마을 여관 후면 T포즈](Images/Npcs/TPoses/Back/Preview/TurtleShell_8.jpg)](Images/Npcs/TPoses/Back/TurtleShell_8.jpg) |

[마을 찾기로 돌아가기](#마을-찾기)
