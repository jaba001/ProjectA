"""Play 200 imaginary players through the real shop, gold and reward tables and save the party each one reached.
가상 유저 200명이 실제 상점·골드·보상 표로 여정을 진행한 뒤 도달한 파티를 저장합니다.

Runs without Unreal. An existing table is kept unless --overwrite is given.
언리얼 없이 실행하며 --overwrite를 지정하지 않으면 기존 표를 유지합니다.
"""
import argparse
import csv
import io
import random
import re
import statistics
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
DATA = ROOT / "DataCatalogs"
OUTPUT = DATA / "PVP_DUMMIES.csv"
HEADER = ["더미 ID", "유저 이름", "회차", "평점 차이", "PvE 승리", "슬롯", "캐릭터 이름", "직업 ID", "현재 HP(%)", "장비 ID", "체형", "얼굴", "머리 모양", "피부색", "머리색", "투구", "복장"]
SEED = 20261224
STAGES = 10
USERS_PER_STAGE = 20
CLASS_NAMES = {"Warrior": "전사", "Mage": "마법사", "Archer": "궁수", "Rogue": "도적"}
RARITIES = {"흰색": 0, "초록색": 1, "파란색": 2, "보라색": 3, "주황색": 4}
RARITY_VALUE = [1.0, 2.0, 3.2, 5.0, 7.0]
STATUSES = ["화상", "중독", "출혈", "냉각", "감전"]
ARMOR_TYPES = {"투구": "head", "갑옷": "body", "장갑": "hands", "신발": "feet", "반지": "accessory", "목걸이": "accessory", "망토": "accessory"}
ARMOR_SLOTS = ["head", "body", "hands", "feet", "accessory"]

NICKNAMES = """
새벽세시반 감자는옳다 퇴근하고한판 붕어빵두마리 이불밖은위험 라면물조절실패 초코우유 월요일싫어 고양이집사7 바람의길목
김치만두 딜은내가한다 힐좀주세요 느긋한거북 별헤는밤에 민트초코단장 두부한모 비오는화요일 까만콩 그냥지나가던사람
노을빛검사 방패뒤에숨음 야근요정 참치마요 졸린다람쥐 구름위산책 한방에간다 도토리묵 골드가없어요 리롤중독자
이자만모음 겨울바다 떡볶이국물 은하수여행 허수아비 막차놓침 낮잠전문가 귤까먹는중 조용한암살자 불타는금요일
식빵테두리 모닥불앞에서 삼각김밥 내일은맑음 아메리카노샷추가 덕배아빠 단풍길 소금빵 전설의초보 우주먼지
할머니손맛 푸른이끼 달빛소나타 계란후라이 심심해서켬 돌다리두들김 오이싫어요 서리꽃 양말한짝 비밀의정원
Nightowl_kr mango99 SilverFern PotatoKnight lazyfox 0xBread moonrabbit Zzz_player hotpot77 Rainy_Day
justonemore TinyWhale kimchi_mage no_potion Driftwood coffeebean3 AFKagain blue_lemon OldTurtle Pixelcat
snowpea Luckydraw7 redpanda_ quietstorm GG_noodle Sundaynap BoxOfNails papercrane iron_tofu Wolfberry
솔방울 회사에서몰래 숭늉한그릇 천천히갑니다 다람이네 파전에막걸리 밤산책 별사탕 수박씨 도서관구석
만렙백수 돌격대장콩순이 유리병편지 초승달아래 엄마게임한판만 군고구마 눈사람만들기 빙글빙글 하얀늑대 느낌표
운빨로이김 상점털이범 화살비내린다 독바른단검 불지르는사람 얼음땡 번개조심 탱커구함 마법은주먹 칼두자루
옥수수수염 커피는식었다 잠깐만요 보리차 해질녘 오늘도평화롭게 치즈스틱 토끼굴 나무늘보 물음표살인마
강냉이 바삭한돈까스 연필깎이 우산두고옴 지하철3호선 호빵은팥 꿀떡꿀떡 새우튀김도둑 서른즈음 산들바람
북쪽마을사람 검은고양이둘 도전열번째 마지막한판 졌지만잘싸움 초보환영 연습중입니다 매운맛 하늘다리 종이비행기
라떼한잔 깡통로봇 복숭아밭 유자차 안개낀아침 별자리운세 모래시계 등대지기 장작패는사람 이름짓기어려움
버섯돌이 물안개 감귤상자 세모네모 풀잎이슬 여우비 간장종지 메밀국수 자전거도둑 빨간우체통
한여름밤 배고픈하마 토마토스파게티 은방울꽃 뒷북치는중 고래등 멍때리기 양파껍질 도시락반찬 첫눈오는날
기억상실 노란장화 동네형 바둑이 시골쥐 오징어다리 창문밖풍경 흔들의자 천둥벌거숭이 미역국
콩나물국밥 비둘기조심 세수하고올게 돋보기안경 한입만 뜨끈한국수 느티나무그늘 밀린빨래 호떡뒤집기 막내삼촌 겨울잠 달팽이관 mossy_rock tealight
""".split()

# Four names chosen together by one player, in slot order.
# 한 유저가 함께 지은 네 이름이며 슬롯 순서입니다.
THEMES = """
김치 단무지 깍두기 장아찌|봄 여름 가을 겨울|동 서 남 북|첫째 둘째 셋째 막내|콩이 보리 두부 초코
청룡 백호 주작 현무|아빠 엄마 누나 나|짜장 짬뽕 탕수육 군만두|월 화 수 목|떡볶이 순대 튀김 어묵
하나 둘 셋 넷|불 물 바람 흙|사과 바나나 포도 딸기|별 달 해 구름
도레 미파 솔라 시도|라떼 모카 카푸치노 에스프레소|나 너 우리 모두|토르크 미라엘 레인 카즈
감자 고구마 옥수수 당근|진 선 미 덤|호랑이 여우 매 족제비|밥 국 반찬 물
아서린 멜리사 로웬 네로|바위 가위 보 꽝|천둥 번개 폭풍 안개|김대리 박과장 이부장 최인턴|멍멍 야옹 짹짹 찍찍
소금 후추 설탕 식초|노랑 빨강 파랑 검정|철수 영희 민수 지영
브람 이졸데 핀 셰이드|순무 양파 대파 마늘|해솔 가람 다솜 나래
곰 부엉이 독수리 살쾡이|월급 야근 연차 퇴근|쿵 펑 슝 샥|모래 자갈 이끼 안개|가온 마루 누리 아라
""".replace("\n", "|").strip("|").split("|")

# Names that describe the class fit only the warrior, mage, archer, rogue order.
# 직업을 설명하는 이름은 전사·마법사·궁수·도적 순서의 파티에만 어울립니다.
CLASS_THEMES = """
검은칼 붉은지팡이 푸른활 하얀단검|강철벽 유리대포 저격수 그림자|방패 지팡이 화살 단검|벽 불꽃 바늘 연기|장군 책사 명궁 자객|고기방패 힐러아님 백발일중 뒷통수
""".strip().split("|")

SINGLES = """
아린 카이 로한 세나 유진 리안 다온 하람 태오 이든 루카 노아 시온 벨라 엘라 제인 마리 소라 하루 유키
브론 가렛 토빈 올가 헬가 롤프 에단 마일로 루시 에밀 비올라 헥터 니콜 오스카 필립 아멜리 테사 카야 준 레오
한별 새봄 미르 단비 은솔 보람 슬기 초롱 달래 진솔 라온 도담 여울 예솔 시내 푸름 바론 케인 듀크 울프
돌쇠 마당쇠 삼식이 춘삼이 봉구 덕구 칠복이 순심이 말자 복실이 뭉치 까미 나비 망치 대포 번개 천둥이 쪼꼬 호두 땅콩
""".split()

# Names that read as one gender keep the matching body.
# 성별이 드러나는 이름은 어울리는 체형을 씁니다.
NAME_BODIES = {
    **dict.fromkeys("아린 세나 유진 벨라 엘라 제인 마리 소라 유키 올가 헬가 루시 비올라 니콜 아멜리 테사 카야 한별 새봄 단비 은솔 보람 슬기 초롱 달래 예솔 순심이 말자 복실이 멜리사 이졸데 엄마 누나 영희 지영".split(), "Female"),
    **dict.fromkeys("카이 로한 리안 태오 루카 노아 시온 브론 가렛 토빈 롤프 에단 마일로 에밀 헥터 오스카 필립 레오 바론 케인 듀크 울프 돌쇠 마당쇠 삼식이 춘삼이 봉구 덕구 칠복이 아서린 로웬 네로 브람 핀 토르크 레인 카즈 아빠 철수 민수".split(), "Male"),
}

FACES = {"Male": ["Rune", "Oak", "Flint", "Ash", "Rowan", "Elm"], "Female": ["Ember", "Briar", "Hazel", "Ivy", "Laurel", "Rose"]}
HAIRS = {"Male": ["Full", "Wave", "Ranger", "Short", "Tie", "Moustache", "Shaved"], "Female": ["Pony", "Bun", "Crop", "Wave", "Coil"]}
SKINS = ["Neutral", "Fair", "Warm", "Tan", "Deep"]
HAIR_COLORS = ["Walnut", "Raven", "Copper", "Honey", "Silver", "Ash"]
HELMETS = ["Knight", "Steel", "Iron", "Hunter", "Dusk"]
CLOTHES = ["GreenRobe", "GreenWrap", "WhiteWrap", "GreenTunic", "RedTunic", "WhiteTunic", "GreenMantle", "RedMantle"]

# Effect words that only pay off with another class's weapon.
# 다른 직업의 무기를 들어야 효과가 있는 단어입니다.
MISFIT = {
    "Warrior": r"활|화살|투사체|직사|단검|쌍수|마력탄|주문|지팡이|탄약|발사",
    "Mage": r"활|화살|탄약|단검|쌍수|근접|방패|휩쓸|물리 스킬|출혈",
    "Archer": r"근접|방패|단검|쌍수|주문|마력탄|지팡이|휩쓸",
    "Rogue": r"활|화살|투사체|직사|주문|마력탄|방패|지팡이|탄약|발사|휩쓸",
}
STAT_WEIGHTS = {
    "Warrior": {"최대 HP": 0.09, "힘": 0.95, "민첩": 0.6, "지능": 0.02, "물리 피해": 0.22, "마법 피해": 0.0, "물리 피해 감소": 0.12},
    "Mage": {"최대 HP": 0.07, "힘": 0.02, "민첩": 0.7, "지능": 1.1, "물리 피해": 0.02, "마법 피해": 0.24, "물리 피해 감소": 0.05},
    "Archer": {"최대 HP": 0.06, "힘": 0.2, "민첩": 1.1, "지능": 0.1, "물리 피해": 0.24, "마법 피해": 0.03, "물리 피해 감소": 0.05},
    "Rogue": {"최대 HP": 0.06, "힘": 0.9, "민첩": 1.1, "지능": 0.02, "물리 피해": 0.24, "마법 피해": 0.0, "물리 피해 감소": 0.05},
}
WEAPON_CLASS = {"검": "Warrior", "방패": "Warrior", "스태프": "Mage", "활": "Archer", "화살통": "Archer", "단검": "Rogue"}
# One item ID per member is worn once, so a new rogue holds the two white daggers.
# 한 사람은 같은 장비 ID를 한 번만 착용하므로 시작 도적은 흰색 단검 두 종을 듭니다.
STARTING = {
    "Warrior": ["Weapon_Sword_White", "Shield_White"],
    "Mage": ["Weapon_Staff_White"],
    "Archer": ["Weapon_Bow_White", "Quiver_White"],
    "Rogue": ["Weapon_Dagger_White", "Common_Dagger_Hide"],
}


def read_table(name):
    with open(DATA / name, encoding="utf-8-sig", newline="") as source:
        return list(csv.DictReader(source))


def number(text):
    match = re.search(r"-?\d+(?:\.\d+)?", (text or "").replace("−", "-"))
    return float(match.group()) if match else 0.0


class Item:
    def __init__(self, row):
        self.id = row["아이템 ID"]
        self.type = row["장비 종류"]
        self.rarity = RARITIES[row["등급"]]
        self.price = int(number(row["가격(G)"]))
        self.two_handed = row["손"] == "두손"
        self.text = row["효과"] + " " + row["빌드 축"]
        self.stats = {name: number(row[name]) for name in STAT_WEIGHTS["Warrior"]}
        self.statuses = {status for status in STATUSES if status in row["상태이상"] or status in row["빌드 축"]}
        self.support = bool(re.search(r"회복|치유|보호|지원", row["빌드 축"]))
        self.source = row["획득 구분"]
        self.town = row["획득 조건"]
        self.suspended = "Item.Generation.Suspended" in row["옵션 태그"]
        self.slot = ARMOR_TYPES.get(self.type, "weapon")


class Tables:
    def __init__(self):
        self.items = {row["아이템 ID"]: Item(row) for row in read_table("ITEM_DESIGN_DRAFT.csv")}
        usable = [item for item in self.items.values() if not item.suspended]
        self.common = [item for item in usable if item.source == "공통"]
        self.special = [item for item in usable if item.source == "마을 특산"]
        self.shop_odds = {row["등장 구간 태그"]: [number(row[f"Item.Rarity.{name}"]) for name in ["White", "Green", "Blue", "Purple", "Orange"]] for row in read_table("TOWN_SHOP_RARITIES.csv")}
        self.reward_odds = [number(row["확률(%)"]) for row in read_table("ITEM_RARITY_PROBABILITIES.csv")]
        self.gold = [(int(row["골드 최소"]), int(row["골드 최대"])) for row in read_table("MONSTER_ENCOUNTERS.csv")]
        self.difficulty_gold = [number(row["골드 배율"]) for row in read_table("PVE_DIFFICULTIES.csv")]
        self.towns = [row for row in read_table("TOWNS.csv") if row["활성 여부"] == "1"]


class Member:
    def __init__(self, class_id):
        self.class_id = class_id
        self.bag = []
        self.worn = []


class Player:
    def __init__(self, rng, tables, stage):
        self.rng = rng
        self.tables = tables
        self.stage = stage
        self.skill = min(1.0, max(0.05, rng.gauss(0.55, 0.22)))
        self.saver = rng.random() < 0.2 + 0.35 * self.skill
        self.focus = rng.choice(STATUSES) if rng.random() < 0.55 else ""
        self.support = rng.random() < 0.3
        self.taste = {}
        self.gold = 10
        self.wins = 0
        self.last_difficulty = None
        self.members = [Member(class_id) for class_id in self.pick_classes()]
        self.main = rng.randrange(4)
        for member in self.members:
            member.bag = [tables.items[item_id] for item_id in STARTING[member.class_id]]
            self.dress(member)

    def pick_classes(self):
        roll = self.rng.random()
        classes = list(CLASS_NAMES)
        if roll < 0.42:
            if self.rng.random() < 0.5:
                self.rng.shuffle(classes)
            return classes
        if roll < 0.9:
            # Leave out one class and double another, front line first more often than not.
            # 한 직업을 빼고 다른 직업을 둘로 하며 대체로 전열을 앞에 둡니다.
            classes.remove(self.rng.choices(classes, [1, 3, 3, 4])[0])
            classes.append(self.rng.choices(classes, [3 if name == "Warrior" else 2 for name in classes])[0])
            return sorted(classes, key=list(CLASS_NAMES).index) if self.rng.random() < 0.7 else self.rng.sample(classes, 4)
        if roll < 0.97:
            pair = self.rng.sample(classes, 2)
            return [pair[0], pair[0], pair[1], pair[1]]
        return [self.rng.choice(classes)] * 4

    def value(self, member, item):
        # Less experienced players misjudge equipment, consistently for the same item.
        # 서툰 유저는 장비의 가치를 잘못 판단하며 같은 장비에는 같은 판단을 유지합니다.
        if item.id not in self.taste:
            self.taste[item.id] = max(0.3, self.rng.gauss(1.0, 0.08 + 0.35 * (1.0 - self.skill)))
        score = RARITY_VALUE[item.rarity] + sum(weight * item.stats[name] for name, weight in STAT_WEIGHTS[member.class_id].items())
        if item.slot != "weapon" and re.search(MISFIT[member.class_id], item.text):
            score -= 3.0
        if self.focus and self.focus in item.statuses:
            score += 1.8
        if self.support and item.support and member.class_id in ("Mage", "Warrior"):
            score += 1.6
        return score * self.taste[item.id]

    def weapon_sets(self, member):
        weapons = [item for item in {item.id: item for item in member.bag}.values() if WEAPON_CLASS.get(item.type) == member.class_id]
        mains = [item for item in weapons if item.type in ("검", "스태프", "활", "단검")]
        for main in mains:
            yield [main]
            if main.two_handed:
                continue
            for off in weapons:
                if (main.type, off.type) in (("검", "방패"), ("활", "화살통"), ("단검", "단검")) and off is not main and not off.two_handed:
                    yield [main, off]

    def best(self, member):
        def set_value(pair):
            # A two-handed weapon gives up the off hand; a bow without a quiver has no ammunition.
            # 양손 무기는 보조 손을 포기하며 화살통 없는 활은 탄약이 없습니다.
            total = self.value(member, pair[0]) * (1.45 if pair[0].two_handed else 1.0)
            if len(pair) > 1:
                total += self.value(member, pair[1]) * (0.8 if pair[1].type == "단검" else 1.0)
            return total - (20.0 if pair[0].type == "활" and len(pair) == 1 else 0.0)

        worn = max(self.weapon_sets(member), key=set_value)
        total = set_value(worn)
        worn = list(worn)
        for slot in ARMOR_SLOTS:
            options = [item for item in member.bag if item.slot == slot]
            if options:
                pick = max(options, key=lambda item: self.value(member, item))
                if self.value(member, pick) > 0:
                    worn.append(pick)
                    total += self.value(member, pick)
        return worn, total

    def dress(self, member):
        member.worn, member.power = self.best(member)

    def gain(self, index, item):
        member = self.members[index]
        if item.slot == "weapon" and WEAPON_CLASS[item.type] != member.class_id:
            return 0.0
        if any(owned.id == item.id for owned in member.bag):
            return 0.0
        member.bag.append(item)
        _, total = self.best(member)
        member.bag.pop()
        # Players spend on the character they control first.
        # 유저는 직접 조작하는 캐릭터에 먼저 투자합니다.
        return (total - member.power) * (1.35 if index == self.main else 1.0)

    def take(self, item):
        index = max(range(4), key=lambda candidate: self.gain(candidate, item))
        if self.gain(index, item) <= 0.3:
            return False
        self.members[index].bag.append(item)
        self.dress(self.members[index])
        return True

    def stock(self, slot, odds, town_tag):
        pool = [item for item in self.tables.common + [entry for entry in self.tables.special if town_tag in entry.town.split("|")] if item.slot == slot]
        shelf = []
        while len(shelf) < 5:
            rarity = self.rng.choices(range(5), odds)[0]
            options = [item for item in pool if item.rarity == rarity and item not in shelf]
            if options:
                shelf.append(self.rng.choice(options))
        return shelf

    def shop(self, shelves, reserve):
        while True:
            offers = []
            for shelf in shelves:
                for item in shelf:
                    if item.price <= self.gold - reserve:
                        gain = max(self.gain(index, item) for index in range(4))
                        if gain > 0.5:
                            offers.append((gain / (item.price + 0.6), gain, shelf, item))
            if not offers:
                return
            _, _, shelf, item = max(offers, key=lambda offer: (offer[0] if self.gold < 12 else offer[1], offer[3].id))
            if not self.take(item):
                return
            shelf.remove(item)
            self.gold -= item.price

    def sell_leftovers(self):
        for member in self.members:
            for item in [item for item in member.bag if item not in member.worn]:
                if self.rng.random() < 0.35 + 0.5 * self.skill:
                    self.gold += max(1, item.price // 2)
                    member.bag.remove(item)

    def pick_town(self, visit, visited):
        tag = "Town.Visit." + ("Start" if visit == 1 else "Early" if visit <= 4 else "Middle" if visit <= 7 else "Late")
        towns = [row for row in self.tables.towns if tag in row["등장 구간 태그"].split("|") and row["마을 ID"] not in visited]
        town = self.rng.choices(towns, [number(row["가중치"]) for row in towns])[0]
        visited.add(town["마을 ID"])
        return town["마을 태그"], self.tables.shop_odds[tag]

    def play(self):
        visited = set()
        for visit in range(1, self.stage + 1):
            town_tag, odds = self.pick_town(visit, visited)
            if visit == 1:
                # The village elder gives every member three white common items.
                # 촌장은 파티원마다 흰색 공통 장비 세 개를 줍니다.
                gifts = [item for item in self.tables.common if item.rarity == 0]
                for index, item in enumerate(self.rng.choices(gifts, k=12)):
                    # Experienced players hand a gift to whoever needs it; others leave it with its receiver.
                    # 능숙한 유저는 필요한 파티원에게 넘기고 나머지는 받은 캐릭터가 그대로 씁니다.
                    if self.rng.random() < self.skill * 0.6:
                        self.take(item)
                    elif self.gain(index // 3, item) > 0.3:
                        self.members[index // 3].bag.append(item)
                        self.dress(self.members[index // 3])
            else:
                self.gold += min(5, self.gold // 10)
            slots = [slot for slot in ["weapon"] + ARMOR_SLOTS if self.rng.random() > (0.55 if visit <= 2 else 0.35) * (1.25 - self.skill)]
            shelves = {slot: self.stock(slot, odds, town_tag) for slot in slots}
            reserve = min(30, self.gold // 10 * 10) if self.saver and 1 < visit < self.stage - 1 else 0
            self.shop(shelves.values(), reserve)

            self.last_difficulty = None
            if self.rng.random() > 0.07:
                difficulty = self.rng.choices([0, 1, 2], [4, 5, 0.6 + 2.2 * self.skill])[0]
                low, high = self.tables.gold[visit - 1]
                self.gold += max(1, round(self.rng.randint(low, high) * self.tables.difficulty_gold[difficulty]))
                self.wins += 1
                self.last_difficulty = difficulty
                rewards = []
                while len(rewards) < 3:
                    rarity = self.rng.choices(range(5), self.tables.reward_odds)[0]
                    rewards.append(self.rng.choice([item for item in self.tables.common if item.slot == "weapon" and item.rarity == rarity and item not in rewards]))
                self.take(max(rewards, key=lambda item: max(self.gain(index, item) for index in range(4))))
                self.sell_leftovers()

            reroll_cost = 1
            while slots and self.gold - reserve >= reroll_cost + 6 and self.rng.random() < 0.15 + 0.4 * self.skill:
                slot = self.rng.choice(slots)
                shelves[slot] = self.stock(slot, odds, town_tag)
                self.gold -= reroll_cost
                reroll_cost += 1
                self.shop([shelves[slot]], reserve)
            # Some gold goes to the inn before leaving.
            # 떠나기 전 일부 골드는 여관에서 씁니다.
            self.rested = self.gold - reserve >= visit and self.rng.random() < 0.4
            if self.rested:
                self.gold -= visit
            self.shop(shelves.values(), reserve)

    def health(self, member, index):
        low, high = {None: (72, 100), 0: (84, 100), 1: (58, 96), 2: (42, 90)}[self.last_difficulty]
        if index == self.main and self.rested:
            return 100
        percent = self.rng.randint(low, high)
        if member.class_id == "Warrior":
            percent -= self.rng.randint(0, 12)
        return max(35, min(100, percent))

    def power(self):
        return sum(member.power for member in self.members) + self.wins * 2.0


def pick_names(rng, player, nickname, themes, class_themes):
    roll = rng.random()
    if [member.class_id for member in player.members] == list(CLASS_NAMES) and class_themes and rng.random() < 0.35:
        return class_themes.pop().split()
    if roll < 0.2:
        return [f"{CLASS_NAMES[member.class_id]} {index + 1}" for index, member in enumerate(player.members)]
    if roll < 0.44 and themes:
        return themes.pop().split()
    if roll < 0.56 and len(nickname) <= 8:
        # The controlled character carries the nickname and the rest keep simple names.
        # 직접 조작하는 캐릭터만 닉네임을 쓰고 나머지는 평범한 이름을 씁니다.
        names = rng.sample(SINGLES, 4)
        names[player.main] = nickname
        return names
    if roll < 0.64:
        stem = rng.choice(SINGLES)
        return [f"{stem}{suffix}" for suffix in rng.choice([["1", "2", "3", "4"], ["", "투", "쓰리", "포"], ["A", "B", "C", "D"]])]
    if roll < 0.74:
        names = [f"{CLASS_NAMES[member.class_id]} {index + 1}" for index, member in enumerate(player.members)]
        names[player.main] = rng.choice(SINGLES)
        return names
    return rng.sample(SINGLES, 4)


def pick_looks(rng, characters):
    clothes = rng.choice(CLOTHES) if rng.random() < 0.15 else None
    color = rng.choice(HAIR_COLORS) if rng.random() < 0.15 else None
    bodies = rng.choices([None, "Female", "Male"], [7, 2, 1])[0]
    looks = []
    for name in characters:
        body = NAME_BODIES.get(name) or bodies or rng.choice(["Male", "Female"])
        looks.append([
            body, rng.choice(FACES[body]), rng.choice(HAIRS[body]), rng.choices(SKINS, [3, 4, 3, 2, 2])[0], color or rng.choice(HAIR_COLORS),
            rng.choice(HELMETS) if rng.random() < 0.15 else "", clothes or (rng.choice(CLOTHES) if rng.random() < 0.55 else ""),
        ])
    return looks


def generate():
    rng = random.Random(SEED)
    tables = Tables()
    count = STAGES * USERS_PER_STAGE
    names = list(dict.fromkeys(NICKNAMES))
    if len(names) < count:
        raise RuntimeError(f"유저 이름이 {count}개 필요하지만 {len(names)}개입니다.")
    rng.shuffle(names)
    themes = list(THEMES)
    rng.shuffle(themes)
    class_themes = list(CLASS_THEMES)
    rng.shuffle(class_themes)
    rows = []
    for stage in range(1, STAGES + 1):
        players = [Player(random.Random(rng.random()), tables, stage) for _ in range(USERS_PER_STAGE)]
        for player in players:
            player.play()
        powers = [player.power() for player in players]
        mean, spread = statistics.mean(powers), statistics.pstdev(powers)
        for index, player in enumerate(players):
            nickname = names.pop()
            # Stronger builds belong to higher rated players, with some noise.
            # 강한 빌드일수록 평점이 높은 유저이며 약간의 오차를 둡니다.
            offset = round(max(-240, min(240, 85 * (powers[index] - mean) / spread + player.rng.gauss(0, 30))))
            characters = pick_names(player.rng, player, nickname, themes, class_themes)
            looks = pick_looks(player.rng, characters)
            for slot, member in enumerate(player.members):
                rows.append([f"Dummy_{(stage - 1) * USERS_PER_STAGE + index + 1:03d}", nickname, stage, offset, player.wins, slot, characters[slot], member.class_id,
                    player.health(member, slot), "|".join(item.id for item in member.worn), *looks[slot]])
    return rows, tables


def report(rows, tables):
    print(f"유저 {len({row[0] for row in rows})}명, 파티원 {len(rows)}명, 서로 다른 장비 {len({item for row in rows for item in row[9].split('|')})}종")
    for stage in range(1, STAGES + 1):
        members = [row for row in rows if row[2] == stage]
        worn = [tables.items[item] for row in members for item in row[9].split("|")]
        rarity = Counter(item.rarity for item in worn)
        print(f"{stage:2d}회차 파티당 장비 {len(worn) / USERS_PER_STAGE:4.1f}개, 흰/초/파/보/주 " + "/".join(f"{rarity[index] * 100 / len(worn):.0f}%" for index in range(5)))


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description="PvP 더미 유저 표 생성")
    parser.add_argument("--overwrite", action="store_true", help="기존 PVP_DUMMIES.csv 교체")
    parser.add_argument("--dry-run", action="store_true", help="파일을 쓰지 않고 통계만 출력")
    options = parser.parse_args()
    rows, tables = generate()
    report(rows, tables)
    if options.dry_run:
        return
    if OUTPUT.exists() and not options.overwrite:
        print(f"{OUTPUT.name}을 유지했습니다. 교체하려면 --overwrite를 지정하세요.")
        return
    text = io.StringIO()
    writer = csv.writer(text, quoting=csv.QUOTE_ALL, lineterminator="\r\n")
    writer.writerow(HEADER)
    writer.writerows(rows)
    OUTPUT.write_text(text.getvalue(), encoding="utf-8-sig", newline="")
    print(f"{OUTPUT.name} 저장")


if __name__ == "__main__":
    main()
