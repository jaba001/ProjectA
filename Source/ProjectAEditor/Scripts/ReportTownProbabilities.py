import argparse
import csv
import io
import math
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
REPORT = ROOT / "Docs/Towns/TOWN_PROBABILITY_ASSETS.csv"
PHASES = {"Town.Visit.Start": "첫 마을", "Town.Visit.Early": "초반", "Town.Visit.Middle": "중반", "Town.Visit.Late": "후반"}
VISITS = ["Town.Visit.Start"] + ["Town.Visit.Early"] * 3 + ["Town.Visit.Middle"] * 4 + ["Town.Visit.Late"] * 4
# Ten wins need ten towns; losing two PvPs adds the last two.
# 10승에는 마을 10곳이 필요하고 PvP에서 두 번 지면 마지막 두 곳이 더해집니다.
BASE_VISITS = 10


def rows(path):
    with (ROOT / path).open(encoding="utf-8-sig", newline="") as source:
        return list(csv.DictReader(source))


def calculate(towns):
    # Equal weights and phase tags make the remaining towns in a group interchangeable.
    # 가중치와 등장 구간이 같은 마을은 남은 수만 추적해도 개별 확률을 구할 수 있습니다.
    groups = Counter(towns.values())
    initial = tuple(groups.values())
    distribution = {initial: 1.0}
    chances = {key: [] for key in groups}
    any_rare = []
    rare = [i for i, (_, _, kind) in enumerate(groups) if kind == "희귀"]
    for phase in VISITS:
        next_states = defaultdict(float)
        drawn = Counter()
        for remaining, probability in distribution.items():
            weights = [count * weight if phase in tags else 0.0 for count, (tags, weight, _) in zip(remaining, groups)]
            total = sum(weights)
            if total <= 0:
                raise ValueError(f"{phase} 후보 부족")
            for i, weight in enumerate(weights):
                if not weight:
                    continue
                mass = probability * weight / total
                after = remaining[:i] + (remaining[i] - 1,) + remaining[i + 1:]
                next_states[after] += mass
                drawn[i] += mass
        if not math.isclose(sum(drawn.values()), 1.0):
            raise ValueError("구간별 추첨 확률 합계 오류")
        for i, key in enumerate(groups):
            chances[key].append(drawn[i] / initial[i])
        distribution = next_states
        any_rare.append(sum(p for state, p in distribution.items() if any(state[i] < initial[i] for i in rare)))
    return chances, any_rare


def report():
    kinds = {r["마을 ID"]: r["분류"] for r in rows("Docs/Towns/TOWN_ASSETS.csv")}
    active = [r for r in rows("DataCatalogs/TOWNS.csv") if r["활성 여부"] == "1"]
    towns = {}
    for row in active:
        key = row["마을 ID"]
        tags = frozenset(row["등장 구간 태그"].split("|"))
        weight = float(row["가중치"])
        if (key in towns or not tags.issubset(PHASES)
                or not 0 < weight <= 1000000):
            raise ValueError(key)
        kind = "고정" if "Town.Visit.Start" in tags else "희귀" if kinds[key] == "희귀" else "일반"
        towns[key] = (tags, weight, kind)
    chances, any_rare = calculate(towns)
    table = io.StringIO(newline="")
    writer = csv.writer(table, quoting=csv.QUOTE_ALL)
    headers = ["마을 ID", "게임 내 이름", "분류", "등장 구간", "가중치", "기본 10구간 내 방문", "최대 12구간 내 방문", "초반 방문(2~4)", "중반 방문(5~8)", "후반 방문(9~12)"]
    writer.writerow(headers + [f"{i}구간" for i in range(1, len(VISITS) + 1)])
    for row in active:
        key = row["마을 ID"]
        tags, _, kind = towns[key]
        values = chances[towns[key]]
        # No town repeats without bonus lives, so visit probabilities add across slots.
        # 추가 목숨이 없으면 재방문이 없어 각 구간의 등장 확률을 더하면 누적 방문 확률이 됩니다.
        totals = [sum(values[:BASE_VISITS]), sum(values), sum(values[1:4]), sum(values[4:8]), sum(values[8:])]
        phase = "·".join(label for tag, label in PHASES.items() if tag in tags)
        writer.writerow([key, row["게임 내 이름"], kind, phase, row["가중치"]] + [f"{p:.3%}" for p in totals + values])
    print(f"활성 마을 {len(towns)}종, 희귀 마을 1곳 이상 방문 확률은 기본 10구간 {any_rare[BASE_VISITS - 1]:.3%}, 최대 12구간 {any_rare[-1]:.3%}")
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
