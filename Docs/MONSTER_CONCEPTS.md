# 몬스터 교체 컨셉아트

**[마을별 원화](#마을별-원화) · [계열별 도감](#계열별-도감) · [모델링 기준](#모델링-기준) · [현재 프로토타입](MONSTERS.md)**

황금밀밭에서 만난 늑대와 백야 정거장의 기계병이 한 전장에 서도 같은 게임의 적으로 보이게 한다. 몸은 손으로 깎은 듯 큰 면으로 나누고, 어디서 왔는지는 마을의 재료로, 어떻게 공격하는지는 몸에서 가장 멀리 뻗은 부위로 보여 준다.

| [황금밀밭의 야수](#밀밭의-불청객) | [고물상의 전사](#고물상과-적토-언덕) | [백야의 기계병](#새벽-순찰대) |
|:---:|:---:|:---:|
| ![숲 늑대](Images/Monsters/Concepts/Wolf.png) | ![고블린 방패 전사](Images/Monsters/Concepts/GoblinWarrior.png) | ![새벽핵 쌍검병](Images/Monsters/Concepts/DawnCoreBlade.png) |
| 이삭처럼 겹치는 목털 | 못으로 덧댄 뚜껑 방패 | 궤도 관문을 닮은 가슴핵 |

[출전 후보](../DataCatalogs/MONSTER_SPAWN_PROBABILITIES.csv) **235종**의 교체 시안이다. [활성 마을](../DataCatalogs/TOWNS.csv) 38곳의 [추첨 가능한 편성](../DataCatalogs/TOWN_SQUADS.csv) 283개에서 쓰는 종은 **205종**이다. 나머지 **30종**은 도감에 **예비**로 표시한다. 이름과 ID는 현행 데이터 대조용이며 원화와 동작 설명은 제작 방향이다.

## 모델링 기준

| 구분 | 공통 기준 | 마을에 따른 변주 |
|---|---|---|
| 비율 | 얼굴과 공격 부위를 키우고 몸통과 팔다리 사이를 비운다. 무리에서는 머리와 등선만 보여도 종을 가른다. | 늑대의 주둥이와 앞발은 유지하고 목털을 이삭, 수증기, 겹잎으로 바꾼다. |
| 표면 | 털·천·비늘은 굵은 덩어리로 겹치고, 금속은 모서리에만 짧은 밝은 면을 둔다. 관절 안쪽은 어둡게 남긴다. | 열을 품은 돌은 속이 갈라지고, 얼음은 바깥으로 자라며, 기계는 판과 판 사이가 열린다. |
| 색과 빛 | 몸의 중간색이 가장 넓다. 작은 화면에서 시선을 끌 강조색은 한 군데에 모은다. 조명과 그림자는 재질에 굽지 않는다. | 용암의 화구, 심연의 틈, 백야의 둥근 핵에만 강한 빛을 모은다. |
| 전투 | [퀘스트 초상화](GAME.md#1-run)에서는 얼굴과 무기, [오토배틀](GAME.md#3-전투오토배틀)에서는 등과 양팔의 윤곽을 먼저 읽는다. | 창은 길이, 쇠뇌는 가로 폭, 쌍검은 양손 사이의 간격을 지킨다. 방패나 갑주가 전투 수치나 새 능력을 뜻하지는 않는다. |

**AI 모델링 입력** · [개별 전신 PNG](Images/Monsters/Concepts)의 파일명은 몬스터 ID와 같다. 한 장만 받는 도구에는 `Wolf.png`처럼 한 개체만 보이는 그림을 넣는다. `_Views`는 같은 개체를 세 방향에서 비교하는 시트다. 그림의 크기는 게임 안에서의 상대 크기와 무관하다.

- **본체와 장비** · 턱, 어깨, 손목, 무릎의 굽힘 자리를 비운다. 검·방패·투척물은 손에서 분리하고 발광·연기·잔상은 형상에서 뺀다.
- **보조 시점** · 아래 세 장은 왼쪽부터 정면·측면·후면이다. [흑요석의 용](#심연의-흑요석-용)은 날개와 네 다리를 확인할 수 있게 세 방향을 각각 제공한다. 시점마다 달라지는 작은 장식은 기본 전신화를 따른다.
- **파생형** · 같은 체형은 얼굴·어깨·발의 비율과 관절 위치를 공유한다. [그런틀링](#주문을-품은-작은-뿔)은 귀와 손을 유지하고 완드와 두건을 바꾼다. [황혼](#황혼-순찰대)과 [새벽](#새벽-순찰대)은 병종별 무기 폭을 맞추고 가슴핵 모양과 외장 곡률을 달리한다.

### 숲 늑대

![숲 늑대의 정면·측면·후면](Images/Monsters/Concepts/Wolf_Views.png)

목털 아래의 가슴 깊이와 뒷다리의 꺾임을 맞춘다. 금빛 이삭은 목털과 같은 방향으로 눕힌다.

### 고블린 방패 전사

![검과 방패를 내려놓은 고블린의 정면·측면·후면](Images/Monsters/Concepts/GoblinWarrior_Views.png)

오른손에 검, 왼팔에 방패를 붙인다. 한쪽 어깨판과 헬멧 아래로 빠져나온 귀가 겹치지 않게 한다.

**본체 생성용 문구 예시**

> 검과 방패를 내려놓은 고블린 전사 한 명을 만든다. 작은 키와 큰 코, 귀를 덮지 않는 찌그러진 투구, 오른쪽 어깨판과 붉은 목수건을 유지한다. 팔은 몸통에서 살짝 벌리고 빈손의 손가락은 구분한다. 무릎을 약간 굽히고 두 발을 같은 바닥선에 놓는다. 가죽은 넓은 색면으로, 금속은 짧고 밝은 모서리로 표현한다. 받침대와 바닥 그림자는 제외한다.

### 새벽핵 쌍검병

![칼날을 거둔 새벽핵 쌍검병의 정면·측면·후면](Images/Monsters/Concepts/DawnCoreBlade_Views.png)

동력핵은 흉갑 앞에만 돌출된다. 검은 관절 위로 백색 외장을 얹되 손목의 칼날이 팔꿈치까지 이어지지 않게 한다.

## 마을별 원화

마을 이름을 누르면 편성표가 열리고, 몬스터 이름을 누르면 해당 전신 PNG가 열린다. 여러 마을에 나오는 같은 ID는 원화 한 장을 공유한다. 마을의 재료와 색은 [주민 원화](NPC_CONCEPTS.md#마을-찾기)와 맞춘다.

| 마을 | 전투에서 보이는 마을의 특징 | 편성에 쓰는 원화 |
|---|---|---|
| [황금밀밭 마을](TOWNS.md#1-황금밀밭-마을) | 말벌 날개에 풍차 살을, 짐승 등에는 익은 이삭을 옮긴다. 황소 떼는 뿔의 붉은 매듭으로 찾는다. | [황금 말벌](Images/Monsters/Concepts/Wasp.png) · [묘지 까마귀](Images/Monsters/Concepts/Crow.png) · [숲 늑대](Images/Monsters/Concepts/Wolf.png) · [멧돼지](Images/Monsters/Concepts/Boar.png) · [성난 황소](Images/Monsters/Concepts/Cow.png) · [숲 곰](Images/Monsters/Concepts/Bear.png) |
| [온천 마을](TOWNS.md#2-온천-마을) | 설송에 얹힌 눈처럼 어깨는 희고 발은 짙다. 늑대의 볼털만 김처럼 휜다. | [빙하 멧돼지](Images/Monsters/Concepts/IceBoar.png) · [설원 곰](Images/Monsters/Concepts/SnowBear.png) · [절벽 독수리](Images/Monsters/Concepts/Eagle.png) · [서리발 랩터](Images/Monsters/Concepts/FrostRaptor.png) · [설원 늑대](Images/Monsters/Concepts/SnowWolf.png) · [설산 백호](Images/Monsters/Concepts/SnowTiger.png) · [피오르 바이킹](Images/Monsters/Concepts/Viking.png) · [눈사태 그런틀링](Images/Monsters/Concepts/AvalancheGrunt.png) · [부족의 나르바시](Images/Monsters/Concepts/WarDrummerTribal.png) · [빙정 골렘](Images/Monsters/Concepts/FrostGolem.png) · [백호 카이메라](Images/Monsters/Concepts/PeltHunterWhiteTiger.png) |
| [용암 마을](TOWNS.md#3-용암-마을) | 검은 돌 사이로 주홍빛 화구가 열린다. 골렘은 등에, 거한은 양손에 열을 모은다. | [불꽃등 랩터](Images/Monsters/Concepts/Raptor.png) · [잿불 스코치](Images/Monsters/Concepts/EmberRider.png) · [화염 골렘](Images/Monsters/Concepts/EmberGolem.png) · [잿빛 레버넌트](Images/Monsters/Concepts/AshGunner.png) · [그런트 우두머리](Images/Monsters/Concepts/FurnaceGrunt.png) · [용암 거한](Images/Monsters/Concepts/MagmaFist.png) · [용암 골렘](Images/Monsters/Concepts/MagmaGolem.png) · [대장간의 왕](Images/Monsters/Concepts/ForgeKing.png) |
| [버섯 마을](TOWNS.md#4-버섯-마을) | 붉은 갓 아래 숨는 작은 생물에서 갓을 등에 지고 걷는 큰 짐승까지 크기를 달리한다. | [황금 말벌](Images/Monsters/Concepts/Wasp.png) · [새끼 거미](Images/Monsters/Concepts/Spiderling.png) · [늪 두꺼비](Images/Monsters/Concepts/Toad.png) · [핏빛 구더기](Images/Monsters/Concepts/ClotWorm.png) · [그런틀링](Images/Monsters/Concepts/HexGrunt.png) · [늪비늘 도마뱀인간](Images/Monsters/Concepts/MarshReptile.png) · [뜀거미](Images/Monsters/Concepts/SkitterSpider.png) · [독늪 트롤](Images/Monsters/Concepts/VenomTroll.png) · [늪지 독사](Images/Monsters/Concepts/Snake.png) · [거미 여왕](Images/Monsters/Concepts/BroodMatron.png) |
| [사막 오아시스](TOWNS.md#5-사막-오아시스) | 청록 수반과 야자 잎을 두건과 어깨에 두른다. 모래 위로 휘어진 칼끝이 남는다. | [늪지 독사](Images/Monsters/Concepts/Snake.png) · [늪 악어](Images/Monsters/Concepts/Crocodile.png) · [큰강 악어](Images/Monsters/Concepts/RiverCrocodile.png) · [해골 척탄병](Images/Monsters/Concepts/TombGrenadier.png) · [푸른 터번 해골 검사](Images/Monsters/Concepts/TurbanSwordsman.png) · [거구 오우거](Images/Monsters/Concepts/SandOgre.png) · [베일 쓴 해골 검객](Images/Monsters/Concepts/VeiledDuelist.png) · [붉은 장막의 마녀](Images/Monsters/Concepts/BrassSorceress.png) · [오우거 집행자](Images/Monsters/Concepts/SandExecutioner.png) |
| [드워프 광산](TOWNS.md#6-드워프-광산) | 권양기 톱니와 광맥의 금을 곡괭이, 돌주먹, 방패 테에서 되풀이한다. | [동굴 거미](Images/Monsters/Concepts/Spider.png) · [동굴 고블린](Images/Monsters/Concepts/Goblin.png) · [중갑 곰](Images/Monsters/Concepts/StoneBear.png) · [뜀거미](Images/Monsters/Concepts/SkitterSpider.png) · [오크 망치병](Images/Monsters/Concepts/Orc.png) · [화염 골렘](Images/Monsters/Concepts/EmberGolem.png) · [그런트 우두머리](Images/Monsters/Concepts/FurnaceGrunt.png) · [드워프 난동꾼](Images/Monsters/Concepts/Dwarf.png) · [균열 바위 골렘](Images/Monsters/Concepts/CragGolem.png) · [산맥 대장간 테라](Images/Monsters/Concepts/BulwarkAxeForge.png) |
| [피오르 항구](TOWNS.md#7-피오르-항구) | 바랜 돛천과 닻을 무기로 쓴다. 부두 위 쌍도끼와 물 아래 촉수는 끝이 갈고리처럼 휜다. | [절벽 독수리](Images/Monsters/Concepts/Eagle.png) · [늪비늘 도마뱀인간](Images/Monsters/Concepts/MarshReptile.png) · [떠돌이 전사](Images/Monsters/Concepts/Warrior.png) · [피오르 바이킹](Images/Monsters/Concepts/Viking.png) · [두건 쓴 야만인](Images/Monsters/Concepts/HoodedBarbarian.png) · [황야의 야만인](Images/Monsters/Concepts/Barbarian.png) · [심해 크라켄](Images/Monsters/Concepts/Kraken.png) · [쌍도끼 그럭스](Images/Monsters/Concepts/TwinCrusher.png) |
| [마녀 마을](TOWNS.md#8-마녀-마을) | 고목의 가시가 마견의 목을 에워싼다. 독을 품은 턱은 솥처럼 부푼다. | [떠도는 좀비](Images/Monsters/Concepts/Zombie.png) · [늪지 독사](Images/Monsters/Concepts/Snake.png) · [자수정 거미](Images/Monsters/Concepts/VenomSpider.png) · [바게스트](Images/Monsters/Concepts/Barghest.png) · [황금빛 공룡](Images/Monsters/Concepts/NightFang.png) · [그런틀링](Images/Monsters/Concepts/HexGrunt.png) · [고블린 마법사](Images/Monsters/Concepts/GoblinWizard.png) · [독늪 트롤](Images/Monsters/Concepts/VenomTroll.png) · [붉은 장막의 마녀](Images/Monsters/Concepts/BrassSorceress.png) · [속삭이는 망령](Images/Monsters/Concepts/Whisper.png) · [거미 여왕](Images/Monsters/Concepts/BroodMatron.png) |
| [공중섬 마을](TOWNS.md#9-공중섬-마을) | 종탑의 금속 장식과 흰 깃을 짝짓는다. 발톱을 세운 맹금과 바람을 주는 주민을 구별한다. | [절벽 독수리](Images/Monsters/Concepts/Eagle.png) · [바위산 그리핀](Images/Monsters/Concepts/Griffon.png) · [푸른 날개불](Images/Monsters/Concepts/SkySpark.png) · [질풍 그런틀링](Images/Monsters/Concepts/ScudGrunt.png) · [눈사태 그런틀링](Images/Monsters/Concepts/AvalancheGrunt.png) · [구름봉 오공](Images/Monsters/Concepts/SkyStaff.png) · [정령 기갑대장](Images/Monsters/Concepts/ElementalTitan.png) · [산맥의 비룡](Images/Monsters/Concepts/MountainDragon.png) |
| [세계수 마을](TOWNS.md#11-세계수-마을) | 금빛 나이테는 영혼 늑대의 옆구리와 잘린 가지에 남는다. 어린 정령과 달리 굵은 뿌리로 선다. | [신비의 영혼 늑대](Images/Monsters/Concepts/SpiritWolf.png) · [켄타우로스 검객](Images/Monsters/Concepts/Centaur.png) · [산기슭 불곰](Images/Monsters/Concepts/Grizzly.png) · [절벽 독수리](Images/Monsters/Concepts/Eagle.png) · [자작나무 정령](Images/Monsters/Concepts/BirchEnt.png) · [물푸레나무 정령](Images/Monsters/Concepts/AshEnt.png) · [가시껍질 나무 거인](Images/Monsters/Concepts/BarkGiant.png) · [가문비나무 정령](Images/Monsters/Concepts/SpruceEnt.png) · [참나무 정령](Images/Monsters/Concepts/TreeEnt.png) · [용군주 그레이스톤](Images/Monsters/Concepts/SwordShielderDragon.png) |
| [벚꽃 마을](TOWNS.md#12-벚꽃-마을) | 꽃잎이 겹치는 방향을 멧돼지 갈기와 근위대 갑찰에 맞춘다. 누각의 금선을 날에 둔다. | [숲 늑대](Images/Monsters/Concepts/Wolf.png) · [황금 말벌](Images/Monsters/Concepts/Wasp.png) · [큰엄니 멧돼지](Images/Monsters/Concepts/TuskBoar.png) · [대숲 호랑이](Images/Monsters/Concepts/Tiger.png) · [근위대 펭마오](Images/Monsters/Concepts/GlaiveMonkGuard.png) · [내면의 불꽃 펭마오](Images/Monsters/Concepts/GlaiveMonkFire.png) · [자작나무 정령](Images/Monsters/Concepts/BirchEnt.png) · [기린 그럭스](Images/Monsters/Concepts/TwinCrusherQilin.png) |
| [대나무 마을](TOWNS.md#13-대나무-마을) | 대나무 마디가 호랑이의 줄과 봉의 손잡이에서 이어진다. 머리 장식보다 긴 무기가 먼저 보인다. | [숲 늑대](Images/Monsters/Concepts/Wolf.png) · [땅거미 늑대](Images/Monsters/Concepts/DuskWolf.png) · [그림자 표범](Images/Monsters/Concepts/Panther.png) · [대숲 호랑이](Images/Monsters/Concepts/Tiger.png) · [늪지 독사](Images/Monsters/Concepts/Snake.png) · [언월도 펭마오](Images/Monsters/Concepts/GlaiveMonk.png) · [겨울 펭마오](Images/Monsters/Concepts/GlaiveMonkWinter.png) · [제천대성 오공](Images/Monsters/Concepts/SkyStaffSage.png) · [벵골호랑이 카이메라](Images/Monsters/Concepts/PeltHunterBengal.png) · [뱀사냥꾼 카이메라](Images/Monsters/Concepts/PeltHunterSnake.png) |
| [빙하 마을](TOWNS.md#14-빙하-마을) | 빙벽의 층은 대장의 방패로, 성채의 포대는 거인의 어깨로 옮긴다. | [설원 늑대](Images/Monsters/Concepts/SnowWolf.png) · [빙하 멧돼지](Images/Monsters/Concepts/IceBoar.png) · [설원 곰](Images/Monsters/Concepts/SnowBear.png) · [설산 백호](Images/Monsters/Concepts/SnowTiger.png) · [서리발 랩터](Images/Monsters/Concepts/FrostRaptor.png) · [빙하 그런틀링](Images/Monsters/Concepts/GlacierGrunt.png) · [서리왕 레버넌트](Images/Monsters/Concepts/AshGunnerFrost.png) · [푸른 흉갑 그럭스](Images/Monsters/Concepts/TwinCrusherPlate.png) · [서리거인 포격수](Images/Monsters/Concepts/IceArtillery.png) · [서리거인 주술사](Images/Monsters/Concepts/IceOracle.png) · [서리거인 대장](Images/Monsters/Concepts/IceCommander.png) · [상아뿔 지룡](Images/Monsters/Concepts/IvoryDragon.png) |
| [소금호수 마을](TOWNS.md#15-소금호수-마을) | 네모난 소금 결정이 유충의 등에서 암초 거수의 주먹만큼 굵어진다. | [가시갑각 유충](Images/Monsters/Concepts/SpineLarva.png) · [갯바위 소라게](Images/Monsters/Concepts/HermitCrab.png) · [바다거북](Images/Monsters/Concepts/Turtle.png) · [암초의 램페이지](Images/Monsters/Concepts/ReefBrute.png) · [도마뱀 광전사](Images/Monsters/Concepts/ScaleBerserker.png) · [늪지 독사](Images/Monsters/Concepts/Snake.png) · [심연의 추적자](Images/Monsters/Concepts/AbyssStalker.png) · [원소의 램페이지](Images/Monsters/Concepts/ReefBruteElemental.png) |
| [고블린 고물상](TOWNS.md#16-고블린-고물상) | 뚜껑은 방패, 용수철은 뒷다리, 리벳 공구는 포가 된다. 고블린의 귀는 투구 밖으로 뺀다. | [멧돼지](Images/Monsters/Concepts/Boar.png) · [동굴 고블린](Images/Monsters/Concepts/Goblin.png) · [기계 사냥개](Images/Monsters/Concepts/SteelHound.png) · [리벳포 로봇](Images/Monsters/Concepts/RivetBot.png) · [화약통 해골](Images/Monsters/Concepts/PowderRunner.png) · [그런틀링](Images/Monsters/Concepts/HexGrunt.png) · [오크 망치병](Images/Monsters/Concepts/Orc.png) · [고블린 방패 전사](Images/Monsters/Concepts/GoblinWarrior.png) · [고블린 마법사](Images/Monsters/Concepts/GoblinWizard.png) · [황무지 그림봇](Images/Monsters/Concepts/DroneGunnerWasteland.png) |
| [오크 부족](TOWNS.md#17-오크-부족) | 적토색 군기와 들소뿔로 어깨를 벌린다. 동료 북잡이의 흰 손자국은 쓰지 않는다. | [오크 망치병](Images/Monsters/Concepts/Orc.png) · [큰엄니 멧돼지](Images/Monsters/Concepts/TuskBoar.png) · [고블린 방패 전사](Images/Monsters/Concepts/GoblinWarrior.png) · [붉은 도끼 오크](Images/Monsters/Concepts/RedOrc.png) · [그럭스 가죽 카이메라](Images/Monsters/Concepts/PeltHunterGrux.png) · [독늪 트롤](Images/Monsters/Concepts/VenomTroll.png) · [대족장 그럭스](Images/Monsters/Concepts/TwinCrusherWarchief.png) · [북치는 나르바시](Images/Monsters/Concepts/WarDrummer.png) |
| [해골 마을](TOWNS.md#18-해골-마을) | 영묘 아치처럼 목받이를 세운다. 멀리서는 무기 폭으로, 가까이서는 턱 각도로 병종을 나눈다. | [묘지의 해골 검사](Images/Monsters/Concepts/GraveSwordsman.png) · [묘지의 해골 궁수](Images/Monsters/Concepts/GraveArcher.png) · [떠도는 좀비](Images/Monsters/Concepts/Zombie.png) · [철창 해골](Images/Monsters/Concepts/CageCharger.png) · [무덤 구울](Images/Monsters/Concepts/Ghoul.png) · [고대 리치](Images/Monsters/Concepts/Lich.png) · [해골 도끼 기사](Images/Monsters/Concepts/BoneAxeman.png) · [성벽 해골 장창병](Images/Monsters/Concepts/BonePikeman.png) · [해골 쇠뇌병](Images/Monsters/Concepts/BoneCrossbowman.png) · [타락한 기사](Images/Monsters/Concepts/Knight.png) · [철갑 해골 근위병](Images/Monsters/Concepts/BoneGuard.png) |
| [거인 마을](TOWNS.md#19-거인-마을) | 술통의 널판과 쇠테를 손목에서 머리까지 두른다. 들이받는 개체는 눈보다 투구가 앞선다. | [중갑 곰](Images/Monsters/Concepts/StoneBear.png) · [숲 곰](Images/Monsters/Concepts/Bear.png) · [성난 코뿔소](Images/Monsters/Concepts/Rhino.png) · [황야의 야만인](Images/Monsters/Concepts/Barbarian.png) · [쌍도끼 그럭스](Images/Monsters/Concepts/TwinCrusher.png) · [거구 오우거](Images/Monsters/Concepts/SandOgre.png) · [곡검 오우거](Images/Monsters/Concepts/SaberOgre.png) · [동굴 트롤](Images/Monsters/Concepts/Troll.png) · [쇠갈고리 오우거](Images/Monsters/Concepts/IronClawOgre.png) · [돌격 오우거](Images/Monsters/Concepts/SiegeOgre.png) · [종말의 스틸](Images/Monsters/Concepts/IronTacklerDoom.png) · [균열 바위 골렘](Images/Monsters/Concepts/CragGolem.png) |
| [수정 마을](TOWNS.md#20-수정-마을) | 자수정은 거미의 배, 기갑의 어깨, 지팡이 끝에 한 덩어리씩 둔다. | [자수정 거미](Images/Monsters/Concepts/VenomSpider.png) · [거대 집게거미](Images/Monsters/Concepts/PincerSpider.png) · [신비의 영혼 늑대](Images/Monsters/Concepts/SpiritWolf.png) · [정령 기갑병](Images/Monsters/Concepts/ElementalSentry.png) · [수호 그런틀링](Images/Monsters/Concepts/WardGrunt.png) · [균열 바위 골렘](Images/Monsters/Concepts/CragGolem.png) · [푸른 날개불](Images/Monsters/Concepts/SkySpark.png) · [정령 기갑대장](Images/Monsters/Concepts/ElementalTitan.png) · [바위 골렘](Images/Monsters/Concepts/Golem.png) |
| [마법학교 마을](TOWNS.md#21-마법학교-마을) | 교복의 남색과 금선을 수호자의 방패에 남긴다. 마법의 계통은 완드 끝 모양으로 가른다. | [그런틀링](Images/Monsters/Concepts/HexGrunt.png) · [푸른 날개불](Images/Monsters/Concepts/SkySpark.png) · [서리발 랩터](Images/Monsters/Concepts/FrostRaptor.png) · [자수정 거미](Images/Monsters/Concepts/VenomSpider.png) · [고블린 마법사](Images/Monsters/Concepts/GoblinWizard.png) · [호랑무늬 아기용](Images/Monsters/Concepts/TigerDrake.png) · [빙하 그런틀링](Images/Monsters/Concepts/GlacierGrunt.png) · [수호 그런틀링](Images/Monsters/Concepts/WardGrunt.png) |
| [시간의 마을](TOWNS.md#22-시간의-마을) | 태엽을 감는 손잡이는 등, 시계추는 꼬리, 톱니는 주먹이 된다. | [기계 사냥개](Images/Monsters/Concepts/SteelHound.png) · [리벳포 로봇](Images/Monsters/Concepts/RivetBot.png) · [요정 그림봇](Images/Monsters/Concepts/DroneGunner.png) · [황동 기계 표범](Images/Monsters/Concepts/BrassFang.png) · [시간의 레버넌트](Images/Monsters/Concepts/AshGunnerChrono.png) · [청동 릭터](Images/Monsters/Concepts/ChainWardenBronze.png) · [이지스 스틸](Images/Monsters/Concepts/IronTacklerAegis.png) · [기계 스코치](Images/Monsters/Concepts/EmberRiderMecha.png) · [철퇴 기계 골렘](Images/Monsters/Concepts/MaceGolem.png) · [포격 기계 골렘](Images/Monsters/Concepts/RocketGolem.png) · [고대 태엽 골렘](Images/Monsters/Concepts/WheelGolem.png) |
| [달빛 석상 유적](TOWNS.md#23-달빛-석상-유적) | 달의 문을 갈기와 투구 뒤에 반원으로 세운다. 검은 갑옷 사이로 은빛이 보인다. | [신비의 영혼 늑대](Images/Monsters/Concepts/SpiritWolf.png) · [철갑 늑대](Images/Monsters/Concepts/ArmoredWolf.png) · [속삭이는 망령](Images/Monsters/Concepts/Whisper.png) · [달빛 갈기 늑대인간](Images/Monsters/Concepts/MoonHowler.png) · [까마귀깃 레버넌트](Images/Monsters/Concepts/AshGunnerRaven.png) · [묘지 까마귀](Images/Monsters/Concepts/Crow.png) · [타락한 기사](Images/Monsters/Concepts/Knight.png) · [묘지의 해골 궁수](Images/Monsters/Concepts/GraveArcher.png) · [철갑 석상 골렘](Images/Monsters/Concepts/ArmoredGolem.png) · [가면 사신 세바로그](Images/Monsters/Concepts/SoulMaulReaper.png) |
| [뱀파이어 영지](TOWNS.md#24-뱀파이어-영지) | 와인빛 첨탑을 닮은 옷깃과 박쥐 날개가 위로 뻗는다. 손에 든 혈석은 작고 선명하다. | [떠도는 좀비](Images/Monsters/Concepts/Zombie.png) · [무덤 구울](Images/Monsters/Concepts/Ghoul.png) · [붉은 날개 박쥐](Images/Monsters/Concepts/Bat.png) · [늑대인간](Images/Monsters/Concepts/Werewolf.png) · [등불 감독관](Images/Monsters/Concepts/Taskmaster.png) · [흡혈귀 군주](Images/Monsters/Concepts/Vampire.png) · [핏빛 세바로그](Images/Monsters/Concepts/SoulMaulBlood.png) |
| [거미 마을](TOWNS.md#25-거미-마을) | 실을 뽑는 배와 먹이를 붙드는 앞발을 달리 키운다. 고치의 진주색은 어린 개체와 여왕이 공유한다. | [새끼 거미](Images/Monsters/Concepts/Spiderling.png) · [뜀거미](Images/Monsters/Concepts/SkitterSpider.png) · [동굴 거미](Images/Monsters/Concepts/Spider.png) · [가시갑각 유충](Images/Monsters/Concepts/SpineLarva.png) · [핏빛 구더기](Images/Monsters/Concepts/ClotWorm.png) · [붉은 갑충 그럭스](Images/Monsters/Concepts/TwinCrusherBeetle.png) · [거미 여왕](Images/Monsters/Concepts/BroodMatron.png) · [용암 갑충 그럭스](Images/Monsters/Concepts/TwinCrusherMolten.png) |
| [심연 마을](TOWNS.md#26-심연-마을) | 매달린 광장의 사슬과 균열을 족쇄와 흉갑에 옮긴다. 청록색은 벌어진 틈에만 쓴다. | [바게스트](Images/Monsters/Concepts/Barghest.png) · [무덤 구울](Images/Monsters/Concepts/Ghoul.png) · [그림자 표범](Images/Monsters/Concepts/Panther.png) · [고대 리치](Images/Monsters/Concepts/Lich.png) · [심연의 추적자](Images/Monsters/Concepts/AbyssStalker.png) · [암흑 기사](Images/Monsters/Concepts/DarkKnightM.png) · [암흑 여기사](Images/Monsters/Concepts/DarkKnightF.png) · [영혼의 세바로그](Images/Monsters/Concepts/SoulMaul.png) · [흑요석의 용](Images/Monsters/Concepts/OnyxDragon.png) · [균열의 헬릭스](Images/Monsters/Concepts/RiftWarden.png) |
| [석호 수상마을](TOWNS.md#27-석호-수상마을) | 돛 같은 지느러미가 길을 가르고, 거북 등과 소라 껍질에는 분홍 자개가 돈다. | [늪비늘 도마뱀인간](Images/Monsters/Concepts/MarshReptile.png) · [늪 악어](Images/Monsters/Concepts/Crocodile.png) · [큰강 악어](Images/Monsters/Concepts/RiverCrocodile.png) · [강변 하마](Images/Monsters/Concepts/Hippo.png) · [바다거북](Images/Monsters/Concepts/Turtle.png) · [늪 두꺼비](Images/Monsters/Concepts/Toad.png) · [늪지 독사](Images/Monsters/Concepts/Snake.png) · [암초의 램페이지](Images/Monsters/Concepts/ReefBrute.png) · [심해 크라켄](Images/Monsters/Concepts/Kraken.png) · [갯바위 소라게](Images/Monsters/Concepts/HermitCrab.png) · [심연의 추적자](Images/Monsters/Concepts/AbyssStalker.png) |
| [기사단 요새](TOWNS.md#28-기사단-요새) | 쌍둥이 수호상처럼 좌우가 맞는 방패와 갈라진 진홍 군기로 대열을 구분한다. | [묘지의 해골 검사](Images/Monsters/Concepts/GraveSwordsman.png) · [오크 망치병](Images/Monsters/Concepts/Orc.png) · [타락한 기사](Images/Monsters/Concepts/Knight.png) · [성벽 해골 장창병](Images/Monsters/Concepts/BonePikeman.png) · [해골 쇠뇌병](Images/Monsters/Concepts/BoneCrossbowman.png) · [바위산 그리핀](Images/Monsters/Concepts/Griffon.png) · [상아 파수병](Images/Monsters/Concepts/IvoryGuard.png) · [켄타우로스 검객](Images/Monsters/Concepts/Centaur.png) · [노바본 그레이스톤](Images/Monsters/Concepts/SwordShielderNova.png) · [그리폰 기사 테라](Images/Monsters/Concepts/BulwarkAxeGryphon.png) · [역전의 그레이스톤](Images/Monsters/Concepts/SwordShielderTough.png) |
| [유랑 상단](TOWNS.md#29-유랑-상단) | 기운 천막천과 짐끈을 안장과 어깨에 쓴다. 맹수의 갈기는 수레바퀴 모양을 따른다. | [숲 늑대](Images/Monsters/Concepts/Wolf.png) · [절벽 독수리](Images/Monsters/Concepts/Eagle.png) · [초원 수사자](Images/Monsters/Concepts/Lion.png) · [초원 암사자](Images/Monsters/Concepts/Lioness.png) · [큰상아 코끼리](Images/Monsters/Concepts/Elephant.png) · [떠돌이 전사](Images/Monsters/Concepts/Warrior.png) · [푸른 터번 해골 검사](Images/Monsters/Concepts/TurbanSwordsman.png) · [사냥꾼 카이메라](Images/Monsters/Concepts/PeltHunter.png) · [곡검 오우거](Images/Monsters/Concepts/SaberOgre.png) |
| [도적의 뒷골목](TOWNS.md#30-도적의-뒷골목) | 검푸른 그늘에서 칼 두 자루가 먼저 보인다. 적은 벽돌색 복면으로 전직자와 구별한다. | [동굴 거미](Images/Monsters/Concepts/Spider.png) · [기계 사냥개](Images/Monsters/Concepts/SteelHound.png) · [그림자 표범](Images/Monsters/Concepts/Panther.png) · [동굴 고블린](Images/Monsters/Concepts/Goblin.png) · [철창 해골](Images/Monsters/Concepts/CageCharger.png) · [까마귀깃 레버넌트](Images/Monsters/Concepts/AshGunnerRaven.png) · [골목 암살자](Images/Monsters/Concepts/Assassin.png) · [베일 쓴 해골 검객](Images/Monsters/Concepts/VeiledDuelist.png) · [잿빛 레버넌트](Images/Monsters/Concepts/AshGunner.png) · [청바지 램페이지](Images/Monsters/Concepts/ReefBruteRedneck.png) |
| [축제 마을](TOWNS.md#31-축제-마을) | 방울과 깃을 크게 달아 북채와 도끼의 움직임이 행렬 뒤에서도 보인다. | [황금 말벌](Images/Monsters/Concepts/Wasp.png) · [화약통 해골](Images/Monsters/Concepts/PowderRunner.png) · [멧돼지](Images/Monsters/Concepts/Boar.png) · [그런틀링](Images/Monsters/Concepts/HexGrunt.png) · [할로윈 카이메라](Images/Monsters/Concepts/PeltHunterHalloween.png) · [호박등 나르바시](Images/Monsters/Concepts/WarDrummerPumpkin.png) · [진저잼 나르바시](Images/Monsters/Concepts/WarDrummerGinger.png) · [할로윈 그럭스](Images/Monsters/Concepts/TwinCrusherHalloween.png) · [나쁜 산타 릭터](Images/Monsters/Concepts/ChainWardenSanta.png) · [징글벨 스코치](Images/Monsters/Concepts/EmberRiderJingle.png) |
| [왕도](TOWNS.md#32-왕도) | 왕관의 세 꼭짓점을 감청색 방패와 봉 끝에 얹는다. 금빛 맹수도 이마에 한 점을 둔다. | [상아 파수병](Images/Monsters/Concepts/IvoryGuard.png) · [떠돌이 전사](Images/Monsters/Concepts/Warrior.png) · [황금 호랑이](Images/Monsters/Concepts/CaveTiger.png) · [타락한 기사](Images/Monsters/Concepts/Knight.png) · [왕실의 오공](Images/Monsters/Concepts/SkyStaffRoyal.png) · [기린 그럭스](Images/Monsters/Concepts/TwinCrusherQilin.png) · [큰방패 테라](Images/Monsters/Concepts/BulwarkAxe.png) · [검방패 그레이스톤](Images/Monsters/Concepts/SwordShielder.png) |
| [보물상자 마을](TOWNS.md#34-보물상자-마을) | 옥색 안감은 관절 안쪽으로 숨기고, 금고의 열쇠 구멍은 주먹 한가운데에 낸다. | [거대 집게거미](Images/Monsters/Concepts/PincerSpider.png) · [그림자 표범](Images/Monsters/Concepts/Panther.png) · [황금 호랑이](Images/Monsters/Concepts/CaveTiger.png) · [드워프 난동꾼](Images/Monsters/Concepts/Dwarf.png) · [골목 암살자](Images/Monsters/Concepts/Assassin.png) · [황금 장갑 크런치](Images/Monsters/Concepts/GearBoxerGold.png) |
| [투기장](TOWNS.md#35-투기장) | 청동에 패인 자국을 방패와 양 주먹에 모은다. 손을 펼쳤을 때 닿을 범위가 보인다. | [떠돌이 전사](Images/Monsters/Concepts/Warrior.png) · [납골당 해골](Images/Monsters/Concepts/TombBrawler.png) · [해골 도끼 기사](Images/Monsters/Concepts/BoneAxeman.png) · [대숲 호랑이](Images/Monsters/Concepts/Tiger.png) · [초원 수사자](Images/Monsters/Concepts/Lion.png) · [붉은 도끼 오크](Images/Monsters/Concepts/RedOrc.png) · [성난 코뿔소](Images/Monsters/Concepts/Rhino.png) · [황야의 야만인](Images/Monsters/Concepts/Barbarian.png) · [쌍도끼 그럭스](Images/Monsters/Concepts/TwinCrusher.png) · [강철 크런치](Images/Monsters/Concepts/GearBoxer.png) · [쇠갈고리 오우거](Images/Monsters/Concepts/IronClawOgre.png) · [쇠사슬 릭터](Images/Monsters/Concepts/ChainWarden.png) · [그런트 우두머리](Images/Monsters/Concepts/FurnaceGrunt.png) · [분노한 오공](Images/Monsters/Concepts/SkyStaffFury.png) · [강철 돌격수 스틸](Images/Monsters/Concepts/IronTackler.png) |
| [서커스와 야시장](TOWNS.md#36-서커스와-야시장) | 줄무늬 천막과 회전목마의 깃을 불공과 맹수 가면에 옮긴다. | [절벽 독수리](Images/Monsters/Concepts/Eagle.png) · [초원 암사자](Images/Monsters/Concepts/Lioness.png) · [대숲 호랑이](Images/Monsters/Concepts/Tiger.png) · [큰상아 코끼리](Images/Monsters/Concepts/Elephant.png) · [떠돌이 전사](Images/Monsters/Concepts/Warrior.png) · [베일 쓴 해골 검객](Images/Monsters/Concepts/VeiledDuelist.png) · [벵골호랑이 카이메라](Images/Monsters/Concepts/PeltHunterBengal.png) · [불덩이 스코치](Images/Monsters/Concepts/EmberRiderFireball.png) |
| [신성 마을](TOWNS.md#37-신성-마을) | 쌍첨탑의 긴 선과 유리창의 청록색을 창끝, 백호의 이마, 방패에 나눈다. | [바위산 그리핀](Images/Monsters/Concepts/Griffon.png) · [설산 백호](Images/Monsters/Concepts/SnowTiger.png) · [철갑 곰 보리스](Images/Monsters/Concepts/IronBear.png) · [절벽 독수리](Images/Monsters/Concepts/Eagle.png) · [상아 파수병](Images/Monsters/Concepts/IvoryGuard.png) · [수호 그런틀링](Images/Monsters/Concepts/WardGrunt.png) · [타락한 기사](Images/Monsters/Concepts/Knight.png) · [백호 그레이스톤](Images/Monsters/Concepts/SwordShielderTiger.png) · [균열의 헬릭스](Images/Monsters/Concepts/RiftWarden.png) |
| [마탑](TOWNS.md#38-마탑) | 천구를 손에 쥘 수 있는 결정과 구체로 줄인다. 지팡이 꼭대기마다 주문의 모양이 다르다. | [눈사태 그런틀링](Images/Monsters/Concepts/AvalancheGrunt.png) · [자수정 거미](Images/Monsters/Concepts/VenomSpider.png) · [푸른 날개불](Images/Monsters/Concepts/SkySpark.png) · [질풍 그런틀링](Images/Monsters/Concepts/ScudGrunt.png) · [골목 암살자](Images/Monsters/Concepts/Assassin.png) · [서리거인 주술사](Images/Monsters/Concepts/IceOracle.png) · [숯악마 스코치](Images/Monsters/Concepts/EmberRiderDemon.png) · [고대 리치](Images/Monsters/Concepts/Lich.png) · [붉은 장막의 마녀](Images/Monsters/Concepts/BrassSorceress.png) |
| [네온 시티](TOWNS.md#39-네온-시티) | 검은 합금 위에 자홍색 마름모와 가는 틈을 쓴다. 동료나 전직자와 달리 얼굴 전체를 가린다. | [기계 사냥개](Images/Monsters/Concepts/SteelHound.png) · [합금 추격병](Images/Monsters/Concepts/AlloyHunter.png) · [황혼의 소총병](Images/Monsters/Concepts/DuskRifle.png) · [포신팔 사이보그](Images/Monsters/Concepts/GunArmCyborg.png) · [황혼의 포격수](Images/Monsters/Concepts/DuskSiege.png) · [검은 탄소 스틸](Images/Monsters/Concepts/IronTacklerCarbon.png) · [황혼핵 소총병](Images/Monsters/Concepts/DuskCoreRifle.png) · [쌍날 기계 황소](Images/Monsters/Concepts/BladeBull.png) · [미래왕 오공](Images/Monsters/Concepts/SkyStaffFuture.png) · [황혼핵 쌍검병](Images/Monsters/Concepts/DuskCoreBlade.png) |
| [백야 정거장](TOWNS.md#40-백야-정거장) | 흰 궤도 관문을 어깨와 가슴의 푸른 원으로 줄인다. 포병은 둥근 포신이 어깨 너머로 솟는다. | [리벳포 로봇](Images/Monsters/Concepts/RivetBot.png) · [새벽핵 소총병](Images/Monsters/Concepts/DawnCoreRifle.png) · [요정 그림봇](Images/Monsters/Concepts/DroneGunner.png) · [새벽의 쌍검병](Images/Monsters/Concepts/DawnBlade.png) · [새벽의 소총병](Images/Monsters/Concepts/DawnRifle.png) · [토끼 하위처](Images/Monsters/Concepts/CannonPilot.png) · [새벽의 돌격대장](Images/Monsters/Concepts/DawnVanguard.png) · [새벽의 포격수](Images/Monsters/Concepts/DawnSiege.png) · [새벽핵 돌격대장](Images/Monsters/Concepts/DawnCoreVanguard.png) · [새벽핵 쌍검병](Images/Monsters/Concepts/DawnCoreBlade.png) |

## 계열별 도감

그림 아래에 현재 이름, 파일 ID, 모델에서 살릴 특징을 적었다. 같은 줄의 개체는 형태를 비교하기 위한 묶음이다. 실제 동시 출전 여부는 [마을 편성](TOWNS.md#스쿼드)을 따른다.

| 야수와 정령 | 마물과 망자 | 전사와 사냥꾼 | 화기와 기계 |
|---|---|---|---|
| [밀밭의 불청객](#밀밭의-불청객) | [빙벽 수비대](#빙벽-수비대) | [피오르의 떠돌이](#피오르의-떠돌이) | [잿빛 사수](#잿빛-사수) |
| [설송 숲의 추적자](#설송-숲의-추적자) | [주문을 품은 작은 뿔](#주문을-품은-작은-뿔) | [균열의 망치](#균열의-망치) | [톱니와 강철 이빨](#톱니와-강철-이빨) |
| [검은 제련소](#검은-제련소) | [광맥의 파수꾼](#광맥의-파수꾼) | [성문을 지키는 검](#성문을-지키는-검) | [리벳과 권투 기계](#리벳과-권투-기계) |
| [포자 웅덩이](#포자-웅덩이) | [소금 갑각과 암초](#소금-갑각과-암초) | [방패와 사슬](#방패와-사슬) | [충돌 방패](#충돌-방패) |
| [진주실 군락](#진주실-군락) | [고물상과 적토 언덕](#고물상과-적토-언덕) | [누각 아래 무인](#누각-아래-무인) | [비행포와 공성포](#비행포와-공성포) |
| [자개 여울](#자개-여울) | [술통 골짜기의 거인](#술통-골짜기의-거인) | [여섯 갈래 봉술](#여섯-갈래-봉술) | [중장 포대](#중장-포대) |
| [세계수의 사계](#세계수의-사계) | [납골당의 육인대](#납골당의-육인대) | [사냥 가면](#사냥-가면) | [황혼 순찰대](#황혼-순찰대) |
| [죽림과 산길](#죽림과-산길) | [모래 아래 왕릉](#모래-아래-왕릉) | [비틀린 축제 행렬](#비틀린-축제-행렬) | [새벽 순찰대](#새벽-순찰대) |
| [대상로의 거수](#대상로의-거수) | [장송 등불](#장송-등불) | [결투장의 거한](#결투장의-거한) |  |
| [종탑과 뿌리 다리](#종탑과-뿌리-다리) | [그믐의 사냥꾼](#그믐의-사냥꾼) | [불씨를 나르는 짐승](#불씨를-나르는-짐승) |  |
|  | [봉인된 용의 회랑](#봉인된-용의-회랑) |  |  |
|  | [심연의 흑요석 용](#심연의-흑요석-용) |  |  |

### 밀밭의 불청객

수확철에 밭과 숲의 경계가 사라진다. 날개는 벌리고, 이빨은 앞으로, 뿔은 낮게 둔다. 황소의 돌진 준비는 머리를 낮춰 뿔과 등을 일직선으로 맞추는 동작으로 읽힌다.

| | | |
|:---:|:---:|:---:|
| ![황금 말벌](Images/Monsters/Concepts/Wasp.png)<br>**황금 말벌**<br>`Wasp`<br>풍차처럼 펼친 날개와 뾰족한 꼬리침 | ![묘지 까마귀](Images/Monsters/Concepts/Crow.png)<br>**묘지 까마귀**<br>`Crow`<br>푸른 날개깃과 가슴에 선 금빛 이삭 | ![숲 늑대](Images/Monsters/Concepts/Wolf.png)<br>**숲 늑대**<br>`Wolf`<br>밀알 모양 목덜미 털과 낮게 떨어지는 꼬리 |
| ![멧돼지](Images/Monsters/Concepts/Boar.png)<br>**멧돼지**<br>`Boar`<br>한쪽으로 빗은 이삭 갈기와 위로 휘는 엄니 | ![성난 황소](Images/Monsters/Concepts/Cow.png)<br>**성난 황소**<br>`Cow`<br>쟁기 모양 뿔 한쪽에 묶은 붉은 천 | ![숲 곰](Images/Monsters/Concepts/Bear.png)<br>**숲 곰**<br>`Bear`<br>밀단 무늬 아래 넓게 벌어진 검은 앞발 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 설송 숲의 추적자

설원에서는 입김이 사라져도 털의 방향이 남는다. 땅을 딛는 곰의 발은 넓게, 도약하는 랩터의 뒤꿈치는 높게 잡는다.

| | | |
|:---:|:---:|:---:|
| ![빙하 멧돼지](Images/Monsters/Concepts/IceBoar.png)<br>**빙하 멧돼지**<br>`IceBoar`<br>얼어붙은 등갈기와 두꺼운 얼음 엄니 | ![설원 곰](Images/Monsters/Concepts/SnowBear.png)<br>**설원 곰**<br>`SnowBear`<br>눈이 쌓인 둥근 어깨 아래 짙은 앞발 | ![설원 늑대](Images/Monsters/Concepts/SnowWolf.png)<br>**설원 늑대**<br>`SnowWolf`<br>양 볼에서 수증기처럼 휘어 올라가는 털 |
| ![설산 백호](Images/Monsters/Concepts/SnowTiger.png)<br>**설산 백호**<br>`SnowTiger`<br>설송 가지처럼 갈라지는 옆구리 줄무늬 | ![서리발 랩터](Images/Monsters/Concepts/FrostRaptor.png)<br>**서리발 랩터**<br>`FrostRaptor`<br>머리의 흰 깃과 발끝의 얼음 갈고리 | ![절벽 독수리](Images/Monsters/Concepts/Eagle.png)<br>**절벽 독수리**<br>`Eagle`<br>흰 눈썹과 짙은 날개 끝, 돌을 움켜쥐는 발 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 검은 제련소

화로에서 열이 빠져나오는 자리가 공격 부위다. 주먹을 쓰는 개체는 손목을 열고 분출하는 개체는 등에 분화구를 둔다.

| | | |
|:---:|:---:|:---:|
| ![불꽃등 랩터](Images/Monsters/Concepts/Raptor.png)<br>**불꽃등 랩터**<br>`Raptor`<br>꼬리 시작점까지 이어지는 구리빛 지느러미 | ![화염 골렘](Images/Monsters/Concepts/EmberGolem.png)<br>**화염 골렘**<br>`EmberGolem`<br>화구처럼 벌어진 입과 숯덩이 주먹 | ![용암 골렘](Images/Monsters/Concepts/MagmaGolem.png)<br>**용암 골렘**<br>`MagmaGolem`<br>분화구처럼 솟은 등과 돌기둥 같은 팔 |
| ![그런트 우두머리](Images/Monsters/Concepts/FurnaceGrunt.png)<br>**그런트 우두머리**<br>`FurnaceGrunt`<br>들어 올린 용접면과 달아오른 넓적칼 | ![용암 거한](Images/Monsters/Concepts/MagmaFist.png)<br>**용암 거한**<br>`MagmaFist`<br>양손을 감싼 도가니와 두꺼운 허리띠 | ![대장간의 왕](Images/Monsters/Concepts/ForgeKing.png)<br>**대장간의 왕**<br>`ForgeKing`<br>굴뚝 왕관 아래 네모난 수염과 모루 망치 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 포자 웅덩이

낮에는 버섯처럼 웅크리고 먹잇감이 오면 목이나 턱을 편다. 갓은 등에 붙이고 목주머니가 부푸는 자리는 비워 둔다.

| | | |
|:---:|:---:|:---:|
| ![늪 두꺼비](Images/Monsters/Concepts/Toad.png)<br>**늪 두꺼비**<br>`Toad`<br>점박이 갓처럼 부푼 등과 둥근 목주머니 | ![늪지 독사](Images/Monsters/Concepts/Snake.png)<br>**늪지 독사**<br>`Snake`<br>삼각 머리 밑으로 드러나는 흰 주름과 독니 | ![핏빛 구더기](Images/Monsters/Concepts/ClotWorm.png)<br>**핏빛 구더기**<br>`ClotWorm`<br>붉은 마디와 안으로 맞물리는 검은 집게턱 |
| ![늪비늘 도마뱀인간](Images/Monsters/Concepts/MarshReptile.png)<br>**늪비늘 도마뱀인간**<br>`MarshReptile`<br>붉은 목주름과 길게 편 물갈퀴 손톱 | ![독늪 트롤](Images/Monsters/Concepts/VenomTroll.png)<br>**독늪 트롤**<br>`VenomTroll`<br>어깨의 층버섯, 턱밑 독주머니와 쇠망치 | ![황금빛 공룡](Images/Monsters/Concepts/NightFang.png)<br>**황금빛 공룡**<br>`NightFang`<br>검은 가시깃 아래 금빛 턱과 연두색 독낭 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 진주실 군락

여왕이 품은 흰 알집과 새끼의 등껍질이 한 쌍이다. 점프는 뒷다리, 포획은 앞집게에 무게를 둔다. 보행 다리 네 쌍과 입 주변 부속지는 따로 센다.

| | | |
|:---:|:---:|:---:|
| ![새끼 거미](Images/Monsters/Concepts/Spiderling.png)<br>**새끼 거미**<br>`Spiderling`<br>알껍데기 같은 흰 배와 검은 발끝 | ![뜀거미](Images/Monsters/Concepts/SkitterSpider.png)<br>**뜀거미**<br>`SkitterSpider`<br>도약용으로 접힌 뒷다리와 청록색 실샘 | ![동굴 거미](Images/Monsters/Concepts/Spider.png)<br>**동굴 거미**<br>`Spider`<br>납작한 등껍질과 길게 뻗은 마디 다리 |
| ![자수정 거미](Images/Monsters/Concepts/VenomSpider.png)<br>**자수정 거미**<br>`VenomSpider`<br>자수정 한 덩어리로 각진 배와 보랏빛 독니 | ![거대 집게거미](Images/Monsters/Concepts/PincerSpider.png)<br>**거대 집게거미**<br>`PincerSpider`<br>몸통 폭을 넘는 구릿빛 앞집게 한 쌍 | ![거미 여왕](Images/Monsters/Concepts/BroodMatron.png)<br>**거미 여왕**<br>`BroodMatron`<br>왕관형 머리판과 등에 짊어진 진주빛 알집 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 자개 여울

등판만 보여도 늪 악어와 강 악어를 구별한다. 하마의 아래턱, 게의 큰 집게, 크라켄의 촉수는 각각 따로 움직일 공간을 둔다.

| | | |
|:---:|:---:|:---:|
| ![늪 악어](Images/Monsters/Concepts/Crocodile.png)<br>**늪 악어**<br>`Crocodile`<br>늪에 붙는 낮은 등판과 넓고 짧은 주둥이 | ![큰강 악어](Images/Monsters/Concepts/RiverCrocodile.png)<br>**큰강 악어**<br>`RiverCrocodile`<br>긴 턱 위로 치솟은 물빛 돛 돌기 | ![강변 하마](Images/Monsters/Concepts/Hippo.png)<br>**강변 하마**<br>`Hippo`<br>분홍 주둥이 양옆으로 솟은 아래 송곳니 |
| ![바다거북](Images/Monsters/Concepts/Turtle.png)<br>**바다거북**<br>`Turtle`<br>분홍 자개 테를 두른 등딱지와 노 모양 발 | ![갯바위 소라게](Images/Monsters/Concepts/HermitCrab.png)<br>**갯바위 소라게**<br>`HermitCrab`<br>나선형 소라껍데기와 한쪽만 큰 집게 | ![심해 크라켄](Images/Monsters/Concepts/Kraken.png)<br>**심해 크라켄**<br>`Kraken`<br>뾰족한 외투막 아래 분홍 빨판이 보이는 촉수 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 세계수의 사계

수종마다 공격하는 부위가 다르게 자란다. 자작나무는 주먹 단면, 물푸레는 팔 길이, 가문비는 뿌리발, 참나무는 짧은 가시를 먼저 잡는다.

| | | |
|:---:|:---:|:---:|
| ![산기슭 불곰](Images/Monsters/Concepts/Grizzly.png)<br>**산기슭 불곰**<br>`Grizzly`<br>높이 솟은 어깨에 새겨진 금빛 발톱 자국 | ![신비의 영혼 늑대](Images/Monsters/Concepts/SpiritWolf.png)<br>**신비의 영혼 늑대**<br>`SpiritWolf`<br>겹잎 같은 갈기와 옆구리의 금빛 나이테 | ![자작나무 정령](Images/Monsters/Concepts/BirchEnt.png)<br>**자작나무 정령**<br>`BirchEnt`<br>검은 가로결이 박힌 흰 주먹과 서리 꽃눈 |
| ![물푸레나무 정령](Images/Monsters/Concepts/AshEnt.png)<br>**물푸레나무 정령**<br>`AshEnt`<br>길게 갈라지는 팔과 휘어진 잔가지 손가락 | ![가문비나무 정령](Images/Monsters/Concepts/SpruceEnt.png)<br>**가문비나무 정령**<br>`SpruceEnt`<br>삼각형 가지 층 아래 따로 뻗은 두 뿌리발 | ![참나무 정령](Images/Monsters/Concepts/TreeEnt.png)<br>**참나무 정령**<br>`TreeEnt`<br>옹이 얼굴과 도토리 어깨, 가시 박힌 주먹 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 죽림과 산길

줄무늬를 지워도 갈기 폭과 꼬리의 곡선으로 구별한다. 큰엄니 멧돼지는 머리보다 두 엄니가 앞서 닿는다.

| | | |
|:---:|:---:|:---:|
| ![대숲 호랑이](Images/Monsters/Concepts/Tiger.png)<br>**대숲 호랑이**<br>`Tiger`<br>대나무 마디를 닮은 끊어진 먹줄 | ![그림자 표범](Images/Monsters/Concepts/Panther.png)<br>**그림자 표범**<br>`Panther`<br>긴 등줄기와 갈고리처럼 감은 꼬리 끝 | ![큰엄니 멧돼지](Images/Monsters/Concepts/TuskBoar.png)<br>**큰엄니 멧돼지**<br>`TuskBoar`<br>꽃잎빛으로 휘는 거대한 엄니 |
| ![땅거미 늑대](Images/Monsters/Concepts/DuskWolf.png)<br>**땅거미 늑대**<br>`DuskWolf`<br>눈가 붉은 띠와 긴 검은 정강이 | ![황금 호랑이](Images/Monsters/Concepts/CaveTiger.png)<br>**황금 호랑이**<br>`CaveTiger`<br>황금 줄무늬 아래 부채처럼 벌어진 볼털 | ![회색늑대](Images/Monsters/Concepts/GrayWolf.png)<br>**회색늑대** · 예비<br>`GrayWolf`<br>곧은 귀와 검게 물든 꼬리 끝 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 대상로의 거수

대상로에서 주운 쇠붙이와 천이 몸집에 맞게 변했다. 코끼리의 코와 상아, 곰의 돌장갑과 어깨 사이를 띄운다.

| | | |
|:---:|:---:|:---:|
| ![큰상아 코끼리](Images/Monsters/Concepts/Elephant.png)<br>**큰상아 코끼리**<br>`Elephant`<br>기운 천막천 아래로 내민 한 쌍의 상아 | ![초원 수사자](Images/Monsters/Concepts/Lion.png)<br>**초원 수사자**<br>`Lion`<br>청동 원반처럼 둘러친 짙은 갈기 | ![초원 암사자](Images/Monsters/Concepts/Lioness.png)<br>**초원 암사자**<br>`Lioness`<br>눈 아래 짙은 선과 날렵한 허리 |
| ![성난 코뿔소](Images/Monsters/Concepts/Rhino.png)<br>**성난 코뿔소**<br>`Rhino`<br>청동을 씌운 코뿔과 판갑 같은 주름 | ![흑굴 곰](Images/Monsters/Concepts/CaveBear.png)<br>**흑굴 곰** · 예비<br>`CaveBear`<br>밝은 주둥이만 도드라진 검은 털 | ![중갑 곰](Images/Monsters/Concepts/StoneBear.png)<br>**중갑 곰**<br>`StoneBear`<br>광석 어깨판에서 앞발까지 이어지는 돌갑옷 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 종탑과 뿌리 다리

작은 종, 흰 깃, 구름 아래 뿌리가 세 높이를 이룬다. 비룡의 날개 관절은 뒷다리와, 검객의 검은 말 앞다리와 겹치지 않게 한다.

| | | |
|:---:|:---:|:---:|
| ![바위산 그리핀](Images/Monsters/Concepts/Griffon.png)<br>**바위산 그리핀**<br>`Griffon`<br>높게 접은 흰 날개와 갈고리 앞발 | ![산맥의 비룡](Images/Monsters/Concepts/MountainDragon.png)<br>**산맥의 비룡**<br>`MountainDragon`<br>산마루 같은 목덜미와 날개 끝의 갈고리 | ![푸른 날개불](Images/Monsters/Concepts/SkySpark.png)<br>**푸른 날개불**<br>`SkySpark`<br>푸른 불씨를 양쪽에서 감싸는 흰 깃 |
| ![호랑무늬 아기용](Images/Monsters/Concepts/TigerDrake.png)<br>**호랑무늬 아기용**<br>`TigerDrake`<br>호랑이 줄무늬와 불을 머금는 둥근 턱 | ![켄타우로스 검객](Images/Monsters/Concepts/Centaur.png)<br>**켄타우로스 검객**<br>`Centaur`<br>말의 앞다리를 비켜 빼 든 장검 | ![가시껍질 나무 거인](Images/Monsters/Concepts/BarkGiant.png)<br>**가시껍질 나무 거인**<br>`BarkGiant`<br>어깨 가시와 주먹을 뚫고 자란 굵은 뿌리 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 빙벽 수비대

같은 푸른 피부 위에서 방패는 세로로, 지팡이는 위로, 포신은 앞으로 뻗는다. 얼음 갑주 아래 팔꿈치와 어깨의 축을 남긴다.

| | | |
|:---:|:---:|:---:|
| ![빙정 골렘](Images/Monsters/Concepts/FrostGolem.png)<br>**빙정 골렘**<br>`FrostGolem`<br>얼음 기둥이 모여 생긴 짧고 굵은 주먹 | ![서리거인 대장](Images/Monsters/Concepts/IceCommander.png)<br>**서리거인 대장**<br>`IceCommander`<br>성벽을 본뜬 방패와 각진 얼음 관 | ![서리거인 주술사](Images/Monsters/Concepts/IceOracle.png)<br>**서리거인 주술사**<br>`IceOracle`<br>흰 모피 위로 솟은 결정 지팡이 |
| ![서리거인 포격수](Images/Monsters/Concepts/IceArtillery.png)<br>**서리거인 포격수**<br>`IceArtillery`<br>어깨에 고정한 고드름 포신 | ![상아뿔 지룡](Images/Monsters/Concepts/IvoryDragon.png)<br>**상아뿔 지룡**<br>`IvoryDragon`<br>이마를 감싸는 거대한 상아색 뿔 한 쌍 | ![철갑 곰 보리스](Images/Monsters/Concepts/IronBear.png)<br>**철갑 곰 보리스**<br>`IronBear`<br>금테를 두른 백색 갑주와 강철 발톱 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 주문을 품은 작은 뿔

그런틀링은 짧은 다리와 긴 귀를 공유한다. 독은 한 방울, 우박은 여러 알, 관통은 한 줄기다. 마녀의 긴 장막과 지팡이가 무리 위로 솟는다.

| | | |
|:---:|:---:|:---:|
| ![그런틀링](Images/Monsters/Concepts/HexGrunt.png)<br>**그런틀링**<br>`HexGrunt`<br>점박이 두건과 독주머니 모양 완드 | ![눈사태 그런틀링](Images/Monsters/Concepts/AvalancheGrunt.png)<br>**눈사태 그런틀링**<br>`AvalancheGrunt`<br>우박이 송이로 맺힌 짧은 지팡이 | ![빙하 그런틀링](Images/Monsters/Concepts/GlacierGrunt.png)<br>**빙하 그런틀링**<br>`GlacierGrunt`<br>직선으로 뻗는 긴 고드름과 뾰족한 두건 |
| ![수호 그런틀링](Images/Monsters/Concepts/WardGrunt.png)<br>**수호 그런틀링**<br>`WardGrunt`<br>몸 앞에 펼치는 서리꽃 방패 | ![질풍 그런틀링](Images/Monsters/Concepts/ScudGrunt.png)<br>**질풍 그런틀링**<br>`ScudGrunt`<br>뒤로 젖혀진 날개귀와 나선형 바람봉 | ![붉은 장막의 마녀](Images/Monsters/Concepts/BrassSorceress.png)<br>**붉은 장막의 마녀**<br>`BrassSorceress`<br>겹겹이 두른 붉은 장막과 황동 갈고리 지팡이 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 광맥의 파수꾼

바위 덩이는 깨진 면, 정령은 빛이 갇힌 핵, 석상은 다듬은 아치로 구별한다. 색을 빼도 손과 어깨의 외곽선이 다르다.

| | | |
|:---:|:---:|:---:|
| ![바위 골렘](Images/Monsters/Concepts/Golem.png)<br>**바위 골렘**<br>`Golem`<br>둥근 바위팔과 몸통의 초록색 핵 | ![균열 바위 골렘](Images/Monsters/Concepts/CragGolem.png)<br>**균열 바위 골렘**<br>`CragGolem`<br>갈라진 틈과 돌주먹 끝에 돋은 쐐기 | ![정령 기갑병](Images/Monsters/Concepts/ElementalSentry.png)<br>**정령 기갑병**<br>`ElementalSentry`<br>은빛 흉갑 틈의 주황색 불씨 |
| ![정령 기갑대장](Images/Monsters/Concepts/ElementalTitan.png)<br>**정령 기갑대장**<br>`ElementalTitan`<br>양어깨 보라 결정 아래 푸른 얼음 주먹 | ![철갑 석상 골렘](Images/Monsters/Concepts/ArmoredGolem.png)<br>**철갑 석상 골렘**<br>`ArmoredGolem`<br>달문 같은 머리 장식과 철판을 댄 석재 | ![보물고의 괴수](Images/Monsters/Concepts/VaultBeast.png)<br>**보물고의 괴수** · 예비<br>`VaultBeast`<br>자물쇠처럼 닫히는 금빛 턱과 옥 발톱 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 소금 갑각과 암초

소금이 등에 쌓이면 가시와 포구가 되고 팔에 쌓이면 주먹이 된다. 팔을 짚는 자세에서도 손목과 몸통 사이에 틈을 남긴다.

| | | |
|:---:|:---:|:---:|
| ![가시갑각 유충](Images/Monsters/Concepts/SpineLarva.png)<br>**가시갑각 유충**<br>`SpineLarva`<br>등줄기를 세운 소금 가시와 앞집게 | ![가시갑각 거수](Images/Monsters/Concepts/SpineTitan.png)<br>**가시갑각 거수** · 예비<br>`SpineTitan`<br>겹갑각을 뚫고 치솟은 독포 | ![도마뱀 광전사](Images/Monsters/Concepts/ScaleBerserker.png)<br>**도마뱀 광전사**<br>`ScaleBerserker`<br>하얀 볏과 이가 빠진 넓은 도끼 |
| ![암초의 램페이지](Images/Monsters/Concepts/ReefBrute.png)<br>**암초의 램페이지**<br>`ReefBrute`<br>너울무늬가 감긴 산호 주먹 | ![원소의 램페이지](Images/Monsters/Concepts/ReefBruteElemental.png)<br>**원소의 램페이지**<br>`ReefBruteElemental`<br>소금 결정이 네모나게 뭉친 양팔 | ![청바지 램페이지](Images/Monsters/Concepts/ReefBruteRedneck.png)<br>**청바지 램페이지**<br>`ReefBruteRedneck`<br>기운 남빛 작업복과 손등을 감싼 쇠사슬 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 고물상과 적토 언덕

같은 폐품을 작은 손은 도구로 쓰고 큰 손은 무기로 쓴다. 고블린은 긴 귀, 드워프는 땋은 수염, 오크는 아래 엄니를 공통 기준으로 잡는다.

| | | |
|:---:|:---:|:---:|
| ![동굴 고블린](Images/Monsters/Concepts/Goblin.png)<br>**동굴 고블린**<br>`Goblin`<br>용수철 손목띠를 감은 맨주먹 | ![고블린 방패 전사](Images/Monsters/Concepts/GoblinWarrior.png)<br>**고블린 방패 전사**<br>`GoblinWarrior`<br>리벳 박은 뚜껑 방패와 짧은 검 | ![고블린 마법사](Images/Monsters/Concepts/GoblinWizard.png)<br>**고블린 마법사**<br>`GoblinWizard`<br>덩굴 지팡이 끝 불씨와 땜질한 고깔 |
| ![드워프 난동꾼](Images/Monsters/Concepts/Dwarf.png)<br>**드워프 난동꾼**<br>`Dwarf`<br>권양기 톱니 모양 도끼와 구릿빛 수염 | ![오크 망치병](Images/Monsters/Concepts/Orc.png)<br>**오크 망치병**<br>`Orc`<br>들소 머리 어깨판과 각진 쇠망치 | ![붉은 도끼 오크](Images/Monsters/Concepts/RedOrc.png)<br>**붉은 도끼 오크**<br>`RedOrc`<br>굵은 아래 엄니와 적토색 도끼날 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 술통 골짜기의 거인

통테 두른 손목, 갈고리 손, 이마의 널판이 각각 어디로 부딪칠지 보여 준다. 곡검과 도끼는 손아귀에서 분리한다.

| | | |
|:---:|:---:|:---:|
| ![동굴 트롤](Images/Monsters/Concepts/Troll.png)<br>**동굴 트롤**<br>`Troll`<br>긴 팔과 쇠테 곤봉 | ![거구 오우거](Images/Monsters/Concepts/SandOgre.png)<br>**거구 오우거**<br>`SandOgre`<br>통테를 끼운 손목과 큰 맨주먹 | ![곡검 오우거](Images/Monsters/Concepts/SaberOgre.png)<br>**곡검 오우거**<br>`SaberOgre`<br>어깨에 두른 차양천과 거대한 초승달 곡검 |
| ![오우거 집행자](Images/Monsters/Concepts/SandExecutioner.png)<br>**오우거 집행자**<br>`SandExecutioner`<br>눈만 보이는 두건과 넓은 집행 도끼 | ![쇠갈고리 오우거](Images/Monsters/Concepts/IronClawOgre.png)<br>**쇠갈고리 오우거**<br>`IronClawOgre`<br>나란히 휘어진 쇠갈고리 손 | ![돌격 오우거](Images/Monsters/Concepts/SiegeOgre.png)<br>**돌격 오우거**<br>`SiegeOgre`<br>술통 널판을 맞댄 박치기 투구 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 피오르의 떠돌이

몸통은 같은 가죽 옷의 무게를 유지한다. 손과 무기를 허리 바깥에 두고 후드와 포대가 팔꿈치를 덮지 않게 한다.

| | | |
|:---:|:---:|:---:|
| ![피오르 바이킹](Images/Monsters/Concepts/Viking.png)<br>**피오르 바이킹**<br>`Viking`<br>소금에 바랜 군청 망토와 손도끼 | ![떠돌이 전사](Images/Monsters/Concepts/Warrior.png)<br>**떠돌이 전사**<br>`Warrior`<br>해진 봇짐과 옆으로 내린 직검 | ![황야의 야만인](Images/Monsters/Concepts/Barbarian.png)<br>**황야의 야만인**<br>`Barbarian`<br>거친 털 어깨와 묵직한 돌도끼 |
| ![두건 쓴 야만인](Images/Monsters/Concepts/HoodedBarbarian.png)<br>**두건 쓴 야만인**<br>`HoodedBarbarian`<br>삼각 두건과 이가 나간 대형 칼날 | ![골목 암살자](Images/Monsters/Concepts/Assassin.png)<br>**골목 암살자**<br>`Assassin`<br>벽돌색 복면과 양손으로 벌린 단검 | ![타락한 기사](Images/Monsters/Concepts/Knight.png)<br>**타락한 기사**<br>`Knight`<br>낡은 휘장과 깨진 검은 판금, 무뎌진 검 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 납골당의 육인대

갈비뼈 사이를 어둡게 두고 턱과 무기를 밝은 면으로 남긴다. 활은 세로의 빈 공간, 쇠뇌는 가로 팔과 굵은 몸통으로 구분한다.

| | | |
|:---:|:---:|:---:|
| ![묘지의 해골 검사](Images/Monsters/Concepts/GraveSwordsman.png)<br>**묘지의 해골 검사**<br>`GraveSwordsman`<br>비스듬한 아래턱과 가느다란 검 | ![묘지의 해골 궁수](Images/Monsters/Concepts/GraveArcher.png)<br>**묘지의 해골 궁수**<br>`GraveArcher`<br>두건 너머 화살통과 휜 활 | ![철갑 해골 근위병](Images/Monsters/Concepts/BoneGuard.png)<br>**철갑 해골 근위병**<br>`BoneGuard`<br>높은 철제 목받이와 방패 밖으로 내민 검 |
| ![성벽 해골 장창병](Images/Monsters/Concepts/BonePikeman.png)<br>**성벽 해골 장창병**<br>`BonePikeman`<br>턱이 드러난 철모와 수직으로 뻗은 장창 | ![해골 도끼 기사](Images/Monsters/Concepts/BoneAxeman.png)<br>**해골 도끼 기사**<br>`BoneAxeman`<br>뺨 받침과 넓은 푸른 도끼날 | ![해골 쇠뇌병](Images/Monsters/Concepts/BoneCrossbowman.png)<br>**해골 쇠뇌병**<br>`BoneCrossbowman`<br>한쪽 눈 조준경과 가로로 넓은 쇠뇌 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 모래 아래 왕릉

천과 철창은 비어 있는 뼈대를 돋보이게 한다. 투척탄은 허리의 예비탄과 손에 쥔 한 발로 나누고, 철창은 머리 전체를 따라간다.

| | | |
|:---:|:---:|:---:|
| ![푸른 터번 해골 검사](Images/Monsters/Concepts/TurbanSwordsman.png)<br>**푸른 터번 해골 검사**<br>`TurbanSwordsman`<br>높이 감은 푸른 터번과 곡검 | ![베일 쓴 해골 검객](Images/Monsters/Concepts/VeiledDuelist.png)<br>**베일 쓴 해골 검객**<br>`VeiledDuelist`<br>얼굴을 가린 긴 보랏빛 베일과 가는 칼 | ![왕릉 해골 창병](Images/Monsters/Concepts/TombSpearman.png)<br>**왕릉 해골 창병** · 예비<br>`TombSpearman`<br>해를 새긴 금속 관과 창끝 |
| ![해골 척탄병](Images/Monsters/Concepts/TombGrenadier.png)<br>**해골 척탄병**<br>`TombGrenadier`<br>허리에 찬 예비탄과 높이 치켜든 투척탄 | ![납골당 해골](Images/Monsters/Concepts/TombBrawler.png)<br>**납골당 해골**<br>`TombBrawler`<br>넓은 갈비뼈와 돌을 댄 양 손등 | ![철창 해골](Images/Monsters/Concepts/CageCharger.png)<br>**철창 해골**<br>`CageCharger`<br>머리와 어깨를 통째로 감싸는 쇠창살 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 장송 등불

손이 닿는 높이로 구울과 좀비를 가른다. 망령의 마른 손, 감독관의 등불, 군주의 혈석은 옷자락에 묻히지 않는다.

| | | |
|:---:|:---:|:---:|
| ![떠도는 좀비](Images/Monsters/Concepts/Zombie.png)<br>**떠도는 좀비**<br>`Zombie`<br>낡은 수의 밖으로 굳은 채 뻗은 양손 | ![무덤 구울](Images/Monsters/Concepts/Ghoul.png)<br>**무덤 구울**<br>`Ghoul`<br>바닥을 짚는 길고 검은 손톱 | ![고대 리치](Images/Monsters/Concepts/Lich.png)<br>**고대 리치**<br>`Lich`<br>둘로 갈라진 관과 사슬 달린 지팡이 |
| ![속삭이는 망령](Images/Monsters/Concepts/Whisper.png)<br>**속삭이는 망령**<br>`Whisper`<br>빈 장막에서 뻗은 은빛 가면과 두 손 | ![등불 감독관](Images/Monsters/Concepts/Taskmaster.png)<br>**등불 감독관**<br>`Taskmaster`<br>몸 옆으로 크게 내린 금속 등롱 | ![흡혈귀 군주](Images/Monsters/Concepts/Vampire.png)<br>**흡혈귀 군주**<br>`Vampire`<br>검은 깃을 댄 포도주색 옷깃과 손바닥의 혈석 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 그믐의 사냥꾼

빛을 받는 은빛 곡선이 턱에서 어깨로, 갈기에서 손톱으로 이어진다. 네 발과 두 발로 걷는 몸의 골반 높이를 구분한다.

| | | |
|:---:|:---:|:---:|
| ![붉은 날개 박쥐](Images/Monsters/Concepts/Bat.png)<br>**붉은 날개 박쥐**<br>`Bat`<br>양 귀를 감싸듯 펼친 진홍빛 날개막 | ![바게스트](Images/Monsters/Concepts/Barghest.png)<br>**바게스트**<br>`Barghest`<br>목둘레 가시와 턱을 덮는 흰 송곳니 | ![철갑 늑대](Images/Monsters/Concepts/ArmoredWolf.png)<br>**철갑 늑대**<br>`ArmoredWolf`<br>이마의 쐐기형 투구와 반달 어깨판 |
| ![늑대인간](Images/Monsters/Concepts/Werewolf.png)<br>**늑대인간**<br>`Werewolf`<br>포도주빛 허리천 양옆으로 내린 갈고리 손 | ![달빛 갈기 늑대인간](Images/Monsters/Concepts/MoonHowler.png)<br>**달빛 갈기 늑대인간**<br>`MoonHowler`<br>머리 뒤를 둥글게 감싼 은빛 갈기와 초승달 발톱 | ![심연의 추적자](Images/Monsters/Concepts/AbyssStalker.png)<br>**심연의 추적자**<br>`AbyssStalker`<br>눈 없는 매끈한 머리와 청록색 앞발 끝 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 봉인된 용의 회랑

봉인된 회랑을 위한 예비 시안이다. 날개, 턱, 꼬리로 공격하는 종마다 해당 돌출부를 가장 크게 둔다. 현재 활성 편성에는 없다.

| | | |
|:---:|:---:|:---:|
| ![악몽의 용](Images/Monsters/Concepts/Dragon.png)<br>**악몽의 용** · 예비<br>`Dragon`<br>눈무늬 날개막과 낮게 갈라진 턱 | ![공포의 용](Images/Monsters/Concepts/TerrorDragon.png)<br>**공포의 용** · 예비<br>`TerrorDragon`<br>큰 앞발톱과 뒤로 누운 붉은 목가시 | ![찬탈의 용](Images/Monsters/Concepts/UsurperDragon.png)<br>**찬탈의 용** · 예비<br>`UsurperDragon`<br>왕관처럼 솟은 금빛 뿔과 드러난 송곳니 |
| ![혼을 삼키는 용](Images/Monsters/Concepts/SoulEaterDragon.png)<br>**혼을 삼키는 용** · 예비<br>`SoulEaterDragon`<br>흰 등뼈에서 이어져 앞으로 감기는 꼬리날 | ![녹청빛 비룡](Images/Monsters/Concepts/BronzeDragon.png)<br>**녹청빛 비룡** · 예비<br>`BronzeDragon`<br>녹청이 덮인 날개와 구릿빛 부리 | ![잿불의 용](Images/Monsters/Concepts/CinderDragon.png)<br>**잿불의 용** · 예비<br>`CinderDragon`<br>겹겹이 포개진 주홍빛 숯불 등지느러미 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 균열의 망치

검사는 검끝, 망치병은 망치머리가 먼저 보인다. 빈 갑옷은 목 안을 어둡게 닫고 가슴판과 무기에 같은 문양을 새긴다.

| | | |
|:---:|:---:|:---:|
| ![암흑 여기사](Images/Monsters/Concepts/DarkKnightF.png)<br>**암흑 여기사**<br>`DarkKnightF`<br>뒤로 뻗은 투구 날개와 청록빛 검 | ![암흑 기사](Images/Monsters/Concepts/DarkKnightM.png)<br>**암흑 기사**<br>`DarkKnightM`<br>암흑 남기사 · 각진 턱받이와 넓은 흑검 | ![영혼의 세바로그](Images/Monsters/Concepts/SoulMaul.png)<br>**영혼의 세바로그**<br>`SoulMaul`<br>영혼의 간수 · 흉갑 사슬과 청록색 자물쇠 망치 |
| ![시간의 세바로그](Images/Monsters/Concepts/SoulMaulChronos.png)<br>**시간의 세바로그** · 예비<br>`SoulMaulChronos`<br>시간의 간수 · 시계추를 닮은 볏과 원통형 황동 망치 | ![핏빛 세바로그](Images/Monsters/Concepts/SoulMaulBlood.png)<br>**핏빛 세바로그**<br>`SoulMaulBlood`<br>핏빛 간수 · 갈빗대 모양 갑주와 혈석 망치 | ![가면 사신 세바로그](Images/Monsters/Concepts/SoulMaulReaper.png)<br>**가면 사신 세바로그**<br>`SoulMaulReaper`<br>가면 사신 · 밝은 반달 가면과 양쪽으로 굽은 망치머리 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 성문을 지키는 검

방패는 정면에서 소속을, 옆에서는 두께와 손잡이 위치를 보여 준다. 장창병은 긴 세로선으로 검방패 무리에서 빠져나온다.

| | | |
|:---:|:---:|:---:|
| ![검방패 그레이스톤](Images/Monsters/Concepts/SwordShielder.png)<br>**검방패 그레이스톤**<br>`SwordShielder`<br>왕도 검방패 기사 · 감청 망토와 금테 왕관 방패 | ![용군주 그레이스톤](Images/Monsters/Concepts/SwordShielderDragon.png)<br>**용군주 그레이스톤**<br>`SwordShielderDragon`<br>세계수 용기사 · 잎맥 같은 용비늘 방패와 뿔 투구 | ![노바본 그레이스톤](Images/Monsters/Concepts/SwordShielderNova.png)<br>**노바본 그레이스톤**<br>`SwordShielderNova`<br>별빛 기사 · 방사형 별을 새긴 은색 방패와 남색 검 |
| ![역전의 그레이스톤](Images/Monsters/Concepts/SwordShielderTough.png)<br>**역전의 그레이스톤**<br>`SwordShielderTough`<br>역전의 기사 · 진홍 군기와 긁힌 사각 방패 | ![백호 그레이스톤](Images/Monsters/Concepts/SwordShielderTiger.png)<br>**백호 그레이스톤**<br>`SwordShielderTiger`<br>백호 기사 · 흰 범 얼굴 방패와 청록색 유리 장식 | ![상아 파수병](Images/Monsters/Concepts/IvoryGuard.png)<br>**상아 파수병**<br>`IvoryGuard`<br>상아색 긴 투구와 곧게 세운 장창 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 방패와 사슬

도끼병은 방패와 도끼를 양손에 나누고 간수는 주먹과 사슬을 나눈다. 사슬의 고리는 팔에 붙지 않게 별도 부품으로 둔다.

| | | |
|:---:|:---:|:---:|
| ![큰방패 테라](Images/Monsters/Concepts/BulwarkAxe.png)<br>**큰방패 테라**<br>`BulwarkAxe`<br>왕실 근위병 · 감청색 큰방패와 금날 도끼 | ![그리폰 기사 테라](Images/Monsters/Concepts/BulwarkAxeGryphon.png)<br>**그리폰 기사 테라**<br>`BulwarkAxeGryphon`<br>요새 근위병 · 그리핀 부리를 본뜬 은방패와 도끼 | ![산맥 대장간 테라](Images/Monsters/Concepts/BulwarkAxeForge.png)<br>**산맥 대장간 테라**<br>`BulwarkAxeForge`<br>광산 근위병 · 황동 톱니 방패와 대장간 도끼 |
| ![쇠사슬 릭터](Images/Monsters/Concepts/ChainWarden.png)<br>**쇠사슬 릭터**<br>`ChainWarden`<br>투기장 간수 · 흠집 난 청동 팔과 굵은 사슬 채찍 | ![청동 릭터](Images/Monsters/Concepts/ChainWardenBronze.png)<br>**청동 릭터**<br>`ChainWardenBronze`<br>시간의 간수 · 태엽을 감은 청동 주먹과 사슬 | ![나쁜 산타 릭터](Images/Monsters/Concepts/ChainWardenSanta.png)<br>**나쁜 산타 릭터**<br>`ChainWardenSanta`<br>겨울 축제 악당 · 수염과 붉은 털옷, 방울 달린 쇠사슬 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 누각 아래 무인

위로 올려 베는 긴 날과 양옆으로 휘두르는 짧은 두 무기를 대비한다. 무승의 자루는 곧게, 수인의 무기는 몸 바깥으로 둔다.

| | | |
|:---:|:---:|:---:|
| ![언월도 펭마오](Images/Monsters/Concepts/GlaiveMonk.png)<br>**언월도 펭마오**<br>`GlaiveMonk`<br>죽림 무승 · 대나무 찰갑과 마디가 있는 언월도 | ![내면의 불꽃 펭마오](Images/Monsters/Concepts/GlaiveMonkFire.png)<br>**내면의 불꽃 펭마오**<br>`GlaiveMonkFire`<br>불꽃 무승 · 붉은 띠와 불꽃 모양 언월도 | ![겨울 펭마오](Images/Monsters/Concepts/GlaiveMonkWinter.png)<br>**겨울 펭마오**<br>`GlaiveMonkWinter`<br>겨울 무승 · 흰 삿갓과 서리처럼 날이 선 언월도 |
| ![근위대 펭마오](Images/Monsters/Concepts/GlaiveMonkGuard.png)<br>**근위대 펭마오**<br>`GlaiveMonkGuard`<br>누각 근위대 · 꽃잎 모양 갑찰과 금테 언월도 | ![기린 그럭스](Images/Monsters/Concepts/TwinCrusherQilin.png)<br>**기린 그럭스**<br>`TwinCrusherQilin`<br>기린 수인 · 사슴뿔과 옥비늘, 한 손에 하나씩 쌍철퇴 | ![붉은 갑충 그럭스](Images/Monsters/Concepts/TwinCrusherBeetle.png)<br>**붉은 갑충 그럭스**<br>`TwinCrusherBeetle`<br>붉은 갑충 수인 · 장수풍뎅이 뿔과 양손의 집게 무기 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 여섯 갈래 봉술

꼬리의 큰 고리와 구부린 무릎을 공유한다. 봉을 돌릴 때 손이 미끄러질 가운데 구간은 비우고 장식은 양 끝에 둔다.

| | | |
|:---:|:---:|:---:|
| ![구름봉 오공](Images/Monsters/Concepts/SkyStaff.png)<br>**구름봉 오공**<br>`SkyStaff`<br>구름 원숭이 무사 · 흰 깃 어깨와 종탑 장식 봉 | ![분노한 오공](Images/Monsters/Concepts/SkyStaffFury.png)<br>**분노한 오공**<br>`SkyStaffFury`<br>투기장 원숭이 무사 · 붉은 볏과 굵은 청동봉 | ![미래왕 오공](Images/Monsters/Concepts/SkyStaffFuture.png)<br>**미래왕 오공**<br>`SkyStaffFuture`<br>미래 원숭이 무사 · 탄소 가면과 자홍빛 분절봉 |
| ![제천대성 오공](Images/Monsters/Concepts/SkyStaffSage.png)<br>**제천대성 오공**<br>`SkyStaffSage`<br>죽림 원숭이 무사 · 비취색 도포와 대나무 마디봉 | ![지옥불 오공](Images/Monsters/Concepts/SkyStaffInfernal.png)<br>**지옥불 오공** · 예비<br>`SkyStaffInfernal`<br>화염 원숭이 무사 · 숯불 갈기와 갈라진 용암봉 | ![왕실의 오공](Images/Monsters/Concepts/SkyStaffRoyal.png)<br>**왕실의 오공**<br>`SkyStaffRoyal`<br>왕실 원숭이 무사 · 감청색 어깨 덧옷과 금관 장봉 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 사냥 가면

얼굴을 둘러싼 가면과 한 손 도끼가 같은 짐승의 특징을 나눠 가진다. 어깨 털과 도끼날 사이에 손목이 보인다.

| | | |
|:---:|:---:|:---:|
| ![사냥꾼 카이메라](Images/Monsters/Concepts/PeltHunter.png)<br>**사냥꾼 카이메라**<br>`PeltHunter`<br>상단 추적자 · 덧댄 갈색 가죽 두건과 돌날 손도끼 | ![할로윈 카이메라](Images/Monsters/Concepts/PeltHunterHalloween.png)<br>**할로윈 카이메라**<br>`PeltHunterHalloween`<br>가면 사냥꾼 · 웃는 호박 가면과 구부러진 도끼 | ![뱀사냥꾼 카이메라](Images/Monsters/Concepts/PeltHunterSnake.png)<br>**뱀사냥꾼 카이메라**<br>`PeltHunterSnake`<br>뱀 사냥꾼 · 코브라 목덜미와 독니 도끼 |
| ![벵골호랑이 카이메라](Images/Monsters/Concepts/PeltHunterBengal.png)<br>**벵골호랑이 카이메라**<br>`PeltHunterBengal`<br>벵골 사냥꾼 · 주황 줄무늬 호랑이 두건과 갈퀴 도끼 | ![백호 카이메라](Images/Monsters/Concepts/PeltHunterWhiteTiger.png)<br>**백호 카이메라**<br>`PeltHunterWhiteTiger`<br>설산 사냥꾼 · 백호 털가죽과 얼음 도끼 | ![그럭스 가죽 카이메라](Images/Monsters/Concepts/PeltHunterGrux.png)<br>**그럭스 가죽 카이메라**<br>`PeltHunterGrux`<br>뿔가죽 사냥꾼 · 두꺼운 들소 가죽과 적토색 도끼 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 비틀린 축제 행렬

북을 치는 배 앞의 원과 화약통을 짊어진 등의 원은 보는 방향이 다르다. 북채와 북가죽, 도화선과 머리카락을 분리한다.

| | | |
|:---:|:---:|:---:|
| ![북치는 나르바시](Images/Monsters/Concepts/WarDrummer.png)<br>**북치는 나르바시**<br>`WarDrummer`<br>오크 북잡이 · 적토색 가죽북과 들소뿔 북채 | ![호박등 나르바시](Images/Monsters/Concepts/WarDrummerPumpkin.png)<br>**호박등 나르바시**<br>`WarDrummerPumpkin`<br>호박등 북잡이 · 웃는 호박 북통과 줄기 북채 | ![진저잼 나르바시](Images/Monsters/Concepts/WarDrummerGinger.png)<br>**진저잼 나르바시**<br>`WarDrummerGinger`<br>과자 북잡이 · 당밀색 둥근 북과 흰 설탕 장식 북채 |
| ![부족의 나르바시](Images/Monsters/Concepts/WarDrummerTribal.png)<br>**부족의 나르바시**<br>`WarDrummerTribal`<br>설산 부족 북잡이 · 설송 무늬 북과 흰 털 북채 | ![화약통 해골](Images/Monsters/Concepts/PowderRunner.png)<br>**화약통 해골**<br>`PowderRunner`<br>등에 가로로 멘 술통 모양 폭탄과 도화선 | ![할로윈 그럭스](Images/Monsters/Concepts/TwinCrusherHalloween.png)<br>**할로윈 그럭스**<br>`TwinCrusherHalloween`<br>가면 축제 괴수 · 호박 탈과 양손의 검은 쌍도끼 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 결투장의 거한

무기를 쥔 두 손, 집게가 된 두 손, 주먹 자체가 무기인 기계를 비교한다. 휘두를 때 팔과 흉곽이 만나는 부분을 비운다.

| | | |
|:---:|:---:|:---:|
| ![쌍도끼 그럭스](Images/Monsters/Concepts/TwinCrusher.png)<br>**쌍도끼 그럭스**<br>`TwinCrusher`<br>항구 쌍도끼 수인 · 군청색 띠와 닻날 쌍도끼 | ![대족장 그럭스](Images/Monsters/Concepts/TwinCrusherWarchief.png)<br>**대족장 그럭스**<br>`TwinCrusherWarchief`<br>부족 전쟁대장 · 들소뿔과 붉은 쌍도끼 | ![푸른 흉갑 그럭스](Images/Monsters/Concepts/TwinCrusherPlate.png)<br>**푸른 흉갑 그럭스**<br>`TwinCrusherPlate`<br>빙벽 수인 · 푸른 흉갑과 서리 쌍도끼 |
| ![용암 갑충 그럭스](Images/Monsters/Concepts/TwinCrusherMolten.png)<br>**용암 갑충 그럭스**<br>`TwinCrusherMolten`<br>용암 갑충 수인 · 뜨거운 등딱지와 양손의 집게날 | ![강철 크런치](Images/Monsters/Concepts/GearBoxer.png)<br>**강철 크런치**<br>`GearBoxer`<br>투기장 권투 기계 · 긁힌 청동 주먹과 낮은 머리 | ![황금 장갑 크런치](Images/Monsters/Concepts/GearBoxerGold.png)<br>**황금 장갑 크런치**<br>`GearBoxerGold`<br>금고 권투 기계 · 자물쇠 황금 주먹과 옥색 안감 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 불씨를 나르는 짐승

도롱뇽의 목이 밝아지면 숨결, 손에 든 구체가 들리면 투척이 읽힌다. 목주머니는 몸에 붙이고 던질 물체는 손에서 뗀다.

| | | |
|:---:|:---:|:---:|
| ![잿불 스코치](Images/Monsters/Concepts/EmberRider.png)<br>**잿불 스코치**<br>`EmberRider`<br>잿불 도롱뇽 · 숯덩이 같은 등과 주홍빛이 새는 폭탄 | ![숯악마 스코치](Images/Monsters/Concepts/EmberRiderDemon.png)<br>**숯악마 스코치**<br>`EmberRiderDemon`<br>악마 도롱뇽 · 뒤로 휜 뿔과 별무늬 흑구 | ![불덩이 스코치](Images/Monsters/Concepts/EmberRiderFireball.png)<br>**불덩이 스코치**<br>`EmberRiderFireball`<br>곡예 도롱뇽 · 자주색 깃과 마름모무늬 불공 |
| ![징글벨 스코치](Images/Monsters/Concepts/EmberRiderJingle.png)<br>**징글벨 스코치**<br>`EmberRiderJingle`<br>축제 도롱뇽 · 털 두건과 금방울 폭탄 | ![기계 스코치](Images/Monsters/Concepts/EmberRiderMecha.png)<br>**기계 스코치**<br>`EmberRiderMecha`<br>기계 도롱뇽 · 황동 태엽과 압력솥 폭탄 | ![불사조 스코치](Images/Monsters/Concepts/EmberRiderPhoenix.png)<br>**불사조 스코치** · 예비<br>`EmberRiderPhoenix`<br>불사조 도롱뇽 · 부채꼴 붉은 깃과 알 모양 폭탄 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 잿빛 사수

사수는 모자와 총구를 짝으로 읽는다. 손에 든 총은 손잡이에서, 포신팔은 팔꿈치의 회전축에서 나눈다.

| | | |
|:---:|:---:|:---:|
| ![잿빛 레버넌트](Images/Monsters/Concepts/AshGunner.png)<br>**잿빛 레버넌트**<br>`AshGunner`<br>잿빛 망령 사수 · 재 묻은 외투와 화로 총구 | ![시간의 레버넌트](Images/Monsters/Concepts/AshGunnerChrono.png)<br>**시간의 레버넌트**<br>`AshGunnerChrono`<br>시곗바늘 망령 사수 · 황동 장총신과 태엽 탄창 | ![서리왕 레버넌트](Images/Monsters/Concepts/AshGunnerFrost.png)<br>**서리왕 레버넌트**<br>`AshGunnerFrost`<br>서리왕 망령 사수 · 얼음 왕관과 서리 총신 |
| ![까마귀깃 레버넌트](Images/Monsters/Concepts/AshGunnerRaven.png)<br>**까마귀깃 레버넌트**<br>`AshGunnerRaven`<br>까마귀 망령 사수 · 검은 깃 어깨와 부리 모양 총구 | ![합금 추격병](Images/Monsters/Concepts/AlloyHunter.png)<br>**합금 추격병**<br>`AlloyHunter`<br>청록 조준경과 길쭉한 흑색 합금 소총 | ![포신팔 사이보그](Images/Monsters/Concepts/GunArmCyborg.png)<br>**포신팔 사이보그**<br>`GunArmCyborg`<br>매끈한 금속 얼굴과 한쪽 팔을 대신한 포신 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 톱니와 강철 이빨

태엽의 동그란 축을 어깨와 고관절에 반복한다. 돌진할 때는 사냥개의 용수철과 황소의 두 날이 먼저 보인다.

| | | |
|:---:|:---:|:---:|
| ![고대 태엽 골렘](Images/Monsters/Concepts/WheelGolem.png)<br>**고대 태엽 골렘**<br>`WheelGolem`<br>등에서 솟은 태엽 손잡이와 원판 주먹 | ![철퇴 기계 골렘](Images/Monsters/Concepts/MaceGolem.png)<br>**철퇴 기계 골렘**<br>`MaceGolem`<br>굵은 사슬에 매단 양팔 철퇴 | ![포격 기계 골렘](Images/Monsters/Concepts/RocketGolem.png)<br>**포격 기계 골렘**<br>`RocketGolem`<br>어깨에 열린 황동 미사일 발사관 |
| ![황동 기계 표범](Images/Monsters/Concepts/BrassFang.png)<br>**황동 기계 표범**<br>`BrassFang`<br>시계추 꼬리와 긴 황금 송곳니 | ![기계 사냥개](Images/Monsters/Concepts/SteelHound.png)<br>**기계 사냥개**<br>`SteelHound`<br>노출된 용수철 뒷다리와 강철 이빨 | ![쌍날 기계 황소](Images/Monsters/Concepts/BladeBull.png)<br>**쌍날 기계 황소**<br>`BladeBull`<br>앞을 향한 청록 쌍날과 검은 합금 등판 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 리벳과 권투 기계

공구형은 한쪽 팔, 권투형은 양 주먹이 크다. 손등의 모양을 다르게 해도 팔꿈치에서 주먹까지의 비율은 유지한다.

| | | |
|:---:|:---:|:---:|
| ![리벳포 로봇](Images/Monsters/Concepts/RivetBot.png)<br>**리벳포 로봇**<br>`RivetBot`<br>고물상 리벳 로봇 · 작은 몸과 한쪽 팔의 굵은 리벳 총구 | ![군용 크런치](Images/Monsters/Concepts/GearBoxerMilitary.png)<br>**군용 크런치** · 예비<br>`GearBoxerMilitary`<br>군용 권투 기계 · 올리브색 장갑과 각진 탄약통 주먹 | ![티타늄 크런치](Images/Monsters/Concepts/GearBoxerTitanium.png)<br>**티타늄 크런치** · 예비<br>`GearBoxerTitanium`<br>티타늄 권투 기계 · 은백색 적층판과 타원형 주먹 |
| ![밸런타인 크런치](Images/Monsters/Concepts/GearBoxerValentine.png)<br>**밸런타인 크런치** · 예비<br>`GearBoxerValentine`<br>축제 권투 기계 · 하트형 가슴판과 분홍 권투 장갑 | ![블랙사이트 크런치](Images/Monsters/Concepts/GearBoxerBlackSite.png)<br>**블랙사이트 크런치** · 예비<br>`GearBoxerBlackSite`<br>비밀 기지 권투 기계 · 검은 차폐판과 주먹 옆 붉은 렌즈 | ![추락지 크런치](Images/Monsters/Concepts/GearBoxerCrashSite.png)<br>**추락지 크런치** · 예비<br>`GearBoxerCrashSite`<br>추락지 권투 기계 · 비대칭 주황 수리판과 노출된 주먹 피스톤 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 충돌 방패

돌격 자세에서 방패가 머리보다 앞선다. 둥근 판, 쐐기, 범퍼는 서로 다른 외곽선을 쓰며 방패 뒤 팔의 접점을 공통으로 둔다.

| | | |
|:---:|:---:|:---:|
| ![강철 돌격수 스틸](Images/Monsters/Concepts/IronTackler.png)<br>**강철 돌격수 스틸**<br>`IronTackler`<br>투기장 돌격수 · 모래빛 흉갑과 찌그러진 청동 팔 방패 | ![이지스 스틸](Images/Monsters/Concepts/IronTacklerAegis.png)<br>**이지스 스틸**<br>`IronTacklerAegis`<br>시계탑 돌격수 · 태엽 문양 원형 방패와 황동 테 | ![검은 탄소 스틸](Images/Monsters/Concepts/IronTacklerCarbon.png)<br>**검은 탄소 스틸**<br>`IronTacklerCarbon`<br>탄소 돌격수 · 검은 쐐기 방패와 자홍빛 시야 틈 |
| ![코발트 스틸](Images/Monsters/Concepts/IronTacklerCobalt.png)<br>**코발트 스틸** · 예비<br>`IronTacklerCobalt`<br>코발트 돌격수 · 짙은 남청색 이중 사각 방패 | ![디젤 스틸](Images/Monsters/Concepts/IronTacklerDiesel.png)<br>**디젤 스틸** · 예비<br>`IronTacklerDiesel`<br>디젤 돌격수 · 어깨 배기관과 노란 범퍼 방패 | ![종말의 스틸](Images/Monsters/Concepts/IronTacklerDoom.png)<br>**종말의 스틸**<br>`IronTacklerDoom`<br>종말 돌격수 · 성문을 닮은 거대한 무쇠 방패와 아래턱 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 비행포와 공성포

비행포는 날개 사이에 포신이 있고, 보행 포격수는 어깨 위에 있다. 날갯짓과 포신 반동이 한 축으로 굳지 않게 한다.

| | | |
|:---:|:---:|:---:|
| ![요정 그림봇](Images/Monsters/Concepts/DroneGunner.png)<br>**요정 그림봇**<br>`DroneGunner`<br>요정 비행포 · 반투명 날개와 푸른 전격 총구 | ![녹색 금속 그림봇](Images/Monsters/Concepts/DroneGunnerGreen.png)<br>**녹색 금속 그림봇** · 예비<br>`DroneGunnerGreen`<br>녹색 비행포 · 잎 모양 금속 날개와 둥근 총구 | ![불꽃무늬 그림봇](Images/Monsters/Concepts/DroneGunnerRazor.png)<br>**불꽃무늬 그림봇** · 예비<br>`DroneGunnerRazor`<br>화염 비행포 · 붉은 불꽃무늬 칼날 날개와 뾰족한 총구 |
| ![황무지 그림봇](Images/Monsters/Concepts/DroneGunnerWasteland.png)<br>**황무지 그림봇**<br>`DroneGunnerWasteland`<br>황무지 비행포 · 고철 날개와 천을 댄 낡은 총구 | ![황혼의 포격수](Images/Monsters/Concepts/DuskSiege.png)<br>**황혼의 포격수**<br>`DuskSiege`<br>검은 합금 외피와 자홍빛 대구경 어깨포 | ![새벽의 포격수](Images/Monsters/Concepts/DawnSiege.png)<br>**새벽의 포격수**<br>`DawnSiege`<br>백색 곡면 외피와 푸른 궤도형 어깨포 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 중장 포대

토끼 조종석은 포의 조준 방향과 별도로 돌아간다. 무인 포대는 낮은 다리와 중앙의 핵으로 유인 기갑과 구별한다.

| | | |
|:---:|:---:|:---:|
| ![토끼 하위처](Images/Monsters/Concepts/CannonPilot.png)<br>**토끼 하위처**<br>`CannonPilot`<br>궤도 정거장 토끼 조종 기갑 · 하얀 조종석과 푸른 장포신 | ![핫로드 하위처](Images/Monsters/Concepts/CannonPilotHotrod.png)<br>**핫로드 하위처** · 예비<br>`CannonPilotHotrod`<br>경주용 토끼 조종 기갑 · 빨간 배기관과 뒤로 기운 로켓통 | ![황무지 하위처](Images/Monsters/Concepts/CannonPilotWasteland.png)<br>**황무지 하위처** · 예비<br>`CannonPilotWasteland`<br>황무지 토끼 조종 기갑 · 모래색 철판과 묶어 댄 발사관 |
| ![돔 장갑 하위처](Images/Monsters/Concepts/CannonPilotDomed.png)<br>**돔 장갑 하위처** · 예비<br>`CannonPilotDomed`<br>돔 토끼 조종 기갑 · 둥근 유리 조종석과 양옆 포대 | ![새벽핵 포격수](Images/Monsters/Concepts/DawnCoreSiege.png)<br>**새벽핵 포격수** · 예비<br>`DawnCoreSiege`<br>중앙에 드러난 푸른 원형 동력핵과 흰 포신 | ![균열의 헬릭스](Images/Monsters/Concepts/RiftWarden.png)<br>**균열의 헬릭스**<br>`RiftWarden`<br>심연의 균열 수호 기계 · 사슬로 묶은 검은 나선 포신과 청록색 균열 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 황혼 순찰대

기동병은 두 가는 칼, 사수는 긴 총, 돌격대장은 무거운 쌍날이다. 아래 세 개체는 같은 장비에 마름모형 핵을 드러낸다.

| | | |
|:---:|:---:|:---:|
| ![황혼의 쌍검병](Images/Monsters/Concepts/DuskBlade.png)<br>**황혼의 쌍검병** · 예비<br>`DuskBlade`<br>양손에 짧고 가는 자홍빛 쌍검 | ![황혼의 소총병](Images/Monsters/Concepts/DuskRifle.png)<br>**황혼의 소총병**<br>`DuskRifle`<br>한쪽 눈 조준경과 긴 합금 소총 | ![황혼의 돌격대장](Images/Monsters/Concepts/DuskVanguard.png)<br>**황혼의 돌격대장** · 예비<br>`DuskVanguard`<br>넓은 어깨와 두꺼운 쌍대검 |
| ![황혼핵 쌍검병](Images/Monsters/Concepts/DuskCoreBlade.png)<br>**황혼핵 쌍검병**<br>`DuskCoreBlade`<br>마름모 가슴핵과 가는 쌍검 | ![황혼핵 소총병](Images/Monsters/Concepts/DuskCoreRifle.png)<br>**황혼핵 소총병**<br>`DuskCoreRifle`<br>마름모 가슴핵과 긴 소총 | ![황혼핵 돌격대장](Images/Monsters/Concepts/DuskCoreVanguard.png)<br>**황혼핵 돌격대장** · 예비<br>`DuskCoreVanguard`<br>마름모 가슴핵과 쌍대검 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 새벽 순찰대

황혼 부대의 무기 폭과 자세를 맞추고 외장만 밝고 둥글게 바꾼다. 열린 가슴핵은 투구의 가는 세로선과 구별한다.

| | | |
|:---:|:---:|:---:|
| ![새벽의 쌍검병](Images/Monsters/Concepts/DawnBlade.png)<br>**새벽의 쌍검병**<br>`DawnBlade`<br>손목에서 나란히 뻗는 두 푸른 칼날 | ![새벽의 소총병](Images/Monsters/Concepts/DawnRifle.png)<br>**새벽의 소총병**<br>`DawnRifle`<br>흰 장총신과 푸른 조준경 | ![새벽의 돌격대장](Images/Monsters/Concepts/DawnVanguard.png)<br>**새벽의 돌격대장**<br>`DawnVanguard`<br>넓은 원호 어깨와 한 쌍의 대검 |
| ![새벽핵 쌍검병](Images/Monsters/Concepts/DawnCoreBlade.png)<br>**새벽핵 쌍검병**<br>`DawnCoreBlade`<br>원형 가슴핵과 가는 쌍검 | ![새벽핵 소총병](Images/Monsters/Concepts/DawnCoreRifle.png)<br>**새벽핵 소총병**<br>`DawnCoreRifle`<br>원형 가슴핵과 흰 장총신 | ![새벽핵 돌격대장](Images/Monsters/Concepts/DawnCoreVanguard.png)<br>**새벽핵 돌격대장**<br>`DawnCoreVanguard`<br>원형 가슴핵과 쌍대검 |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)

### 심연의 흑요석 용

족쇄를 끌던 앞발과 가슴에 벌어진 틈이 공격의 중심이다. 네 다리 위에 날개 한 쌍을 따로 붙인다. 옆면에서 날개 뿌리를, 뒷면에서 고리뿔과 등판의 대칭을 본다.

![흑요석의 용 · OnyxDragon](Images/Monsters/Concepts/OnyxDragon.png)

**흑요석의 용** · `OnyxDragon` · 흑요석 판 사이의 청록 균열과 갈고리 앞발, 한 쌍의 고리뿔

| 측면 · 날개와 다리의 간격 | 후면 · 고리뿔과 등판 |
|:---:|:---:|
| ![흑요석의 용 측면](Images/Monsters/Concepts/OnyxDragon_Side.png) | ![흑요석의 용 후면](Images/Monsters/Concepts/OnyxDragon_Back.png) |

[계열 찾기](#계열별-도감) · [마을 찾기](#마을별-원화)
