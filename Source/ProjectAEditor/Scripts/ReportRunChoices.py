import argparse
import csv
import json
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
DEFAULT_INPUT = ROOT / "Saved/RunHistory"
DECIDED = {"Complete", "Defeat", "Surrendered"}
SHOP, REWARD, BUILDING, DIFFICULTY, CLASS, SERVICE, OWNED = "상점", "전투 보상", "건물", "난이도", "직업", "서비스", "보유 아이템"


def load(directories):
    runs, skipped = {}, 0
    for directory in directories:
        for path in sorted(Path(directory).rglob("*.json")):
            try:
                run = json.loads(path.read_text(encoding="utf-8-sig"))
            except (OSError, ValueError):
                skipped += 1
                continue
            if not isinstance(run, dict) or run.get("schema") != 1 or not run.get("runId"):
                skipped += 1
                continue
            # The same Run copied into two folders counts once, keeping the copy with more records.
            # 같은 Run이 두 폴더에 있으면 기록이 더 많은 사본 하나만 셉니다.
            known = runs.get(run["runId"])
            if not known or len(run.get("records", [])) > len(known.get("records", [])):
                runs[run["runId"]] = run
    return list(runs.values()), skipped


def aggregate(runs):
    offered, picked = Counter(), Counter()
    holders = defaultdict(set)
    combats = defaultdict(lambda: [0, 0])
    outcomes = Counter()
    for run in runs:
        version = run.get("dataVersion", "")
        run_id = run["runId"]
        outcomes[(version, run.get("outcome", ""))] += 1
        seen_doors = set()
        for record in run.get("records", []):
            kind, pick, options = record.get("kind"), record.get("picked", ""), record.get("offered", [])
            step, context = record.get("step", 0), record.get("context", "")

            def offer(category, keys):
                for key in keys:
                    offered[(version, category, key)] += 1

            def choose(category, key, held=True):
                picked[(version, category, key)] += 1
                if held:
                    holders[(version, category, key)].add(run_id)

            # Starting, bought and rewarded items all count as owned, whatever their source.
            # 시작·구매·보상 아이템은 획득처와 무관하게 모두 보유로 셉니다.
            if kind == "Start":
                choose(CLASS, pick)
                for item in options:
                    holders[(version, OWNED, item)].add(run_id)
            elif kind in ("Stock", "Reroll"):
                offer(SHOP, options)
            elif kind == "Purchase":
                choose(SHOP, pick)
                holders[(version, OWNED, pick)].add(run_id)
            elif kind == "Service":
                choose(SERVICE, pick)
            elif kind == "Reward":
                offer(REWARD, options)
                choose(REWARD, pick)
                if not pick.startswith("Gold_"):
                    holders[(version, OWNED, pick)].add(run_id)
            elif kind == "Building":
                # A town building can be entered many times; count each door once per visit.
                # 마을 건물은 여러 번 드나들 수 있으므로 방문마다 문 하나를 한 번만 셉니다.
                if (step, context) not in seen_doors:
                    seen_doors.add((step, context))
                    offer(BUILDING, options)
                if (step, context, pick) not in seen_doors:
                    seen_doors.add((step, context, pick))
                    choose(BUILDING, pick)
            elif kind == "QuestSkip":
                offer(DIFFICULTY, options)
                choose(DIFFICULTY, pick)
            elif kind == "Combat":
                if pick:
                    offer(DIFFICULTY, options)
                    choose(DIFFICULTY, pick)
                tally = combats[(version, context, pick)]
                tally[0] += 1
                tally[1] += record.get("outcome") == "Victory"
    decided = {run["runId"]: run.get("outcome") == "Complete" for run in runs if run.get("outcome") in DECIDED}
    return offered, picked, holders, combats, outcomes, decided


def rate(part, whole):
    return f"{part / whole:.4f}" if whole else ""


def write(path, header, rows):
    # UTF-8 BOM keeps Korean headers readable in Excel.
    # 엑셀에서 한글 머리글이 깨지지 않도록 UTF-8 BOM으로 씁니다.
    with path.open("w", encoding="utf-8-sig", newline="") as target:
        writer = csv.writer(target)
        writer.writerow(header)
        writer.writerows(rows)


def main():
    parser = argparse.ArgumentParser(description="Run 선택 기록(JSON)을 선택률·완주율 CSV로 집계합니다.")
    parser.add_argument("--input", action="append", type=Path, help="기록 폴더(하위 폴더 포함). 여러 번 줄 수 있으며 기본값은 Saved/RunHistory")
    parser.add_argument("--output", type=Path, help="CSV를 쓸 폴더. 기본값은 첫 입력 폴더")
    parser.add_argument("--source", choices=["Play", "BalanceSim"], help="이 출처의 Run만 집계")
    arguments = parser.parse_args()
    inputs = arguments.input or [DEFAULT_INPUT]
    output = arguments.output or inputs[0]
    runs, skipped = load(inputs)
    if arguments.source:
        runs = [run for run in runs if run.get("source") == arguments.source]
    if not runs:
        raise SystemExit(f"집계할 Run 기록이 없습니다: {', '.join(str(path) for path in inputs)}")
    offered, picked, holders, combats, outcomes, decided = aggregate(runs)
    choice_rows = []
    for key in sorted(set(offered) | set(picked) | set(holders)):
        held = [run_id for run_id in holders.get(key, ()) if run_id in decided]
        wins = sum(decided[run_id] for run_id in held)
        choice_rows.append([*key, offered[key], picked[key], rate(picked[key], offered[key]), len(held), wins, rate(wins, len(held))])
    combat_rows = [[*key, total, wins, rate(wins, total)] for key, (total, wins) in sorted(combats.items())]
    output.mkdir(parents=True, exist_ok=True)
    write(output / "CHOICE_STATS.csv", ["데이터 버전", "분류", "ID", "제시", "선택", "선택률", "결정 Run", "완주 Run", "완주율"], choice_rows)
    write(output / "COMBAT_STATS.csv", ["데이터 버전", "전투", "난이도", "전투 수", "승리", "승률"], combat_rows)
    for (version, outcome), count in sorted(outcomes.items()):
        print(f"dataVersion={version} outcome={outcome} runs={count}")
    print(f"runs={len(runs)} skipped_files={skipped} output={output}")


if __name__ == "__main__":
    main()
