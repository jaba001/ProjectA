import argparse
import csv
import io
import math
from collections import Counter, defaultdict
from functools import lru_cache
from pathlib import Path
from typing import NamedTuple

ROOT = Path(__file__).resolve().parents[3]
REPORT = ROOT / "Docs/Towns/TOWN_PROBABILITY_ASSETS.csv"
PHASES = {"Town.Visit.Start": "첫 마을", "Town.Visit.Early": "초반", "Town.Visit.Middle": "중반", "Town.Visit.Late": "후반"}
VISITS = ["Town.Visit.Start"] + ["Town.Visit.Early"] * 3 + ["Town.Visit.Middle"] * 4 + ["Town.Visit.Late"] * 4
# Ten wins need ten towns; losing two PvPs adds the last two.
# 10승에는 마을 10곳이 필요하고 PvP에서 두 번 지면 마지막 두 곳이 더해집니다.
BASE_VISITS = 10
HARBOR = "Town.Theme.PirateHarbor"
PERIODS = [("기본 10구간", 0, BASE_VISITS), ("최대 12구간", 0, len(VISITS)), ("초반 2~4구간", 1, 4), ("중반 5~8구간", 4, 8), ("후반 9~12구간", 8, 12)]


class Group(NamedTuple):
    tags: frozenset
    weight: float
    kind: str
    harbor: bool


class History:
    def __init__(self, size):
        self.mass = 0.0
        # Joint mass of this remaining pool and one specific town per group still unseen since the Run or phase began.
        # 현재 남은 마을 구성과 각 묶음의 특정 마을이 런 또는 구간 시작부터 아직 노출되지 않았을 결합 확률입니다.
        self.unseen = [0.0] * size
        self.unseen_in_phase = [0.0] * size


def rows(path):
    with (ROOT / path).open(encoding="utf-8-sig", newline="") as source:
        return list(csv.DictReader(source))


def choices(groups, available, count):
    # Each pick removes one candidate from this slate only, matching GameplayTagCandidateSelection::Select.
    # GameplayTagCandidateSelection::Select처럼 후보를 한 곳 뽑을 때마다 이번 목록에서만 제외합니다.
    drawn = {(0,) * len(groups): 1.0}
    for _ in range(count):
        updated = defaultdict(float)
        for slate, probability in drawn.items():
            weights = [(n - k) * group.weight for n, k, group in zip(available, slate, groups)]
            total = sum(weights)
            for i, weight in enumerate(weights):
                if not weight:
                    continue
                after = slate[:i] + (slate[i] + 1,) + slate[i + 1:]
                updated[after] += probability * weight / total
        drawn = updated

    # Joint probability of selecting group i and showing a particular remaining town in group j.
    # i번 묶음을 선택하고 동시에 j번 묶음의 남은 특정 마을을 제시할 결합 확률입니다.
    selected = defaultdict(float)
    joint = defaultdict(lambda: [0.0] * len(groups))
    for slate, probability in drawn.items():
        present = [i for i, n in enumerate(slate) if n]
        for i in present:
            mass = probability * slate[i] / count
            selected[i] += mass
            for j in present:
                joint[i][j] += mass * slate[j] / available[j]
    return [(i, mass, joint[i]) for i, mass in selected.items()]


def calculate(towns):
    grouped = Counter(towns.values())
    groups = tuple(grouped)
    size = len(groups)
    initial = tuple(grouped.values())
    starts = [i for i, group in enumerate(groups) if VISITS[0] in group.tags]
    if (len(starts) != 1
            or initial[starts[0]] != 1
            or len(groups[starts[0]].tags) != 1):
        raise ValueError("첫 마을은 시작 구간 전용 한 곳이어야 합니다.")
    start = starts[0]
    rare = [i for i, group in enumerate(groups) if group.kind == "희귀"]
    any_rare = [0.0]
    shown, visited, first, first_in_phase = [[[0.0] * len(VISITS) for _ in groups] for _ in range(4)]
    # The first town is fixed and never appears on a choice screen.
    # 첫 마을은 고정 방문하며 후보 화면에는 표시하지 않습니다.
    visited[start][0] = 1.0
    pool = initial[:start] + (0,) + initial[start + 1:]
    history = History(size)
    history.mass = 1.0
    history.unseen = [n / total for n, total in zip(pool, initial)]
    distribution = {(pool, groups[start].harbor): history}

    @lru_cache(maxsize=None)
    def transitions(available, count):
        return choices(groups, available, count)

    for step, phase in enumerate(VISITS[1:], 1):
        next_states = defaultdict(lambda: History(size))
        expected_count = 0.0
        for (remaining, from_harbor), path in distribution.items():
            available = tuple(n if phase in group.tags else 0 for n, group in zip(remaining, groups))
            count = min(9 if from_harbor else 3, sum(available))
            if not count:
                raise ValueError(f"{step + 1}구간에 남은 마을이 없습니다.")
            expected_count += path.mass * count
            if phase != VISITS[step - 1]:
                path.unseen_in_phase = [path.mass * n / total for n, total in zip(remaining, initial)]
            for i, probability, joint in transitions(available, count):
                mass = path.mass * probability
                visited[i][step] += mass / initial[i]
                # Uniform choice gives each displayed town a 1/count chance of being chosen on this path.
                # 균등 선택이면 이 경로에서 표시된 각 마을을 고를 확률은 후보 수의 역수입니다.
                shown[i][step] += mass * count / initial[i]
                after = remaining[:i] + (remaining[i] - 1,) + remaining[i + 1:]
                successor = next_states[after, groups[i].harbor]
                successor.mass += mass
                # Only the chosen destination leaves the pool. Count the first exposure once, even after a repeat offer.
                # 방문지 한 곳만 이후 추첨에서 빼고, 같은 후보가 다시 떠도 누적 노출에는 처음 한 번만 셉니다.
                for j, seen in enumerate(joint):
                    first[j][step] += path.unseen[j] * seen
                    first_in_phase[j][step] += path.unseen_in_phase[j] * seen
                    successor.unseen[j] += path.unseen[j] * (probability - seen)
                    successor.unseen_in_phase[j] += path.unseen_in_phase[j] * (probability - seen)
        if not math.isclose(sum(n * row[step] for n, row in zip(initial, visited)), 1.0):
            raise ValueError(f"{step + 1}구간 방문 확률 합계 오류")
        if not math.isclose(sum(n * row[step] for n, row in zip(initial, shown)), expected_count):
            raise ValueError(f"{step + 1}구간 후보 수 합계 오류")
        distribution = next_states
        any_rare.append(sum(path.mass for (remaining, _), path in distribution.items() if any(remaining[i] < initial[i] for i in rare)))
    result = {}
    for i, group in enumerate(groups):
        exposure = [sum((first[i] if begin == 0 else first_in_phase[i])[begin:end]) for _, begin, end in PERIODS] + shown[i]
        visits = [sum(visited[i][begin:end]) for _, begin, end in PERIODS] + visited[i]
        if any(p < -1e-10 or p > 1 + 1e-10 for p in exposure + visits):
            raise ValueError("마을 확률 범위 오류")
        if i != start and any(v > e + 1e-10 for v, e in zip(visits, exposure)):
            raise ValueError("방문 확률이 후보 노출 확률을 초과합니다.")
        result[group] = exposure, visits
    return result, any_rare


def report():
    kinds = {r["마을 ID"]: r["분류"] for r in rows("Docs/Towns/TOWN_ASSETS.csv")}
    active = [r for r in rows("DataCatalogs/TOWNS.csv") if r["활성 여부"] == "1"]
    towns = {}
    themes = set()
    for row in active:
        key = row["마을 ID"]
        theme = row["마을 태그"]
        raw_tags = row["등장 구간 태그"].split("|")
        tags = frozenset(raw_tags)
        weight = float(row["가중치"])
        if (key in towns or theme in themes
                or not theme.startswith("Town.Theme.")
                or not tags.issubset(PHASES)
                or len(tags) != len(raw_tags)
                or not 0 < weight <= 1000000):
            raise ValueError(key)
        kind = "고정" if "Town.Visit.Start" in tags else "희귀" if kinds[key] == "희귀" else "일반"
        themes.add(theme)
        towns[key] = Group(tags, weight, kind, theme == HARBOR)
    chances, any_rare = calculate(towns)
    table = io.StringIO(newline="")
    writer = csv.writer(table, quoting=csv.QUOTE_ALL)
    headers = ["마을 ID", "게임 내 이름", "분류", "등장 구간", "가중치", "지표", "선택 가정", "실측 방문률"] + [f"{label} 내 1회 이상" for label, _, _ in PERIODS]
    writer.writerow(headers + [f"{i}구간" for i in range(1, len(VISITS) + 1)])
    for row in active:
        key = row["마을 ID"]
        group = towns[key]
        phase = "·".join(label for tag, label in PHASES.items() if tag in group.tags)
        assumption = "후보 없이 고정 방문" if group.kind == "고정" else "후보 중 균등 선택"
        for metric, values in zip(("후보 노출 확률", "방문 확률 추정"), chances[group]):
            fields = [key, row["게임 내 이름"], group.kind, phase, row["가중치"], metric, assumption, "미집계"]
            writer.writerow(fields + [f"{p:.3%}" for p in values])
    print(f"활성 마을 {len(towns)}종, 후보 중 균등 선택 가정, 실측 방문률 미집계")
    print(f"희귀 마을 1곳 이상 방문 추정치는 기본 10구간 {any_rare[BASE_VISITS - 1]:.3%}, 최대 12구간 {any_rare[-1]:.3%}")
    return table.getvalue().encode("utf-8-sig")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--write", action="store_true", help="확률표 CSV 갱신")
    args = parser.parse_args()
    data = report()
    if args.write:
        REPORT.write_bytes(data)
    elif not REPORT.exists() or REPORT.read_bytes().replace(b"\r\n", b"\n") != data.replace(b"\r\n", b"\n"):
        raise SystemExit("확률표를 --write로 갱신하세요.")
