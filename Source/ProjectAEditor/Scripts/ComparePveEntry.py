"""동일 사양과 편성에서 수집한 첫 PvE 진입 기록을 비교한다.

각 빌드에 같은 -ProjectAPveLabel=버전 -ProjectAPveCache=Cold 또는 Warm 값을 지정한다.
ProjectA.Standalone.PveEntry와 ProjectA.Package.PveEntry를 각 조건에서 세 번 이상 실행한다.
python ComparePveEntry.py <독립 실행 Saved/Profiling/PveEntry> <개발 패키지 Saved/Profiling/PveEntry> --out 결과.csv
--baseline <기준 버전>은 같은 실행 방식 안에서 기준 버전 대비 변화도 보여 준다.
패키지와 독립 실행, 변경 전후 모두 뒤쪽 수치에서 앞쪽 수치를 뺀 값이다.
"""

import argparse
import csv
import math
import statistics
import sys
from collections import Counter, defaultdict
from pathlib import Path

CONDITIONS = ("Engine", "CPU", "GPU", "Driver", "RHI", "Screen", "Settings", "Cache", "Roster", "FirstSkill")
META = ("Run", "Mode", "Label", *CONDITIONS, "BoardMs", "BoardSyncLoads")
COUNTS = ("PendingBefore", "PendingAfter", "Created", "GraphicsSlow", "ComputeSlow", "PrecachedSlow", "CounterReset", "SyncLoads")
REQUIRED = set(META) | set(COUNTS) | {"Frame", "Phase", "EndMs", "FrameMs", "Packages"}


def number(text):
    value = float(text)
    if not math.isfinite(value) or value < 0:
        raise ValueError(f"유효하지 않은 측정값 {text}")
    return value


def percentile(samples, fraction):
    return samples[math.ceil(len(samples) * fraction) - 1] if samples else None


def summarize(rows):
    if not rows or not REQUIRED.issubset(rows[0]):
        raise ValueError("현재 형식의 전투 진입 표본이 아닙니다.")
    meta = {key: rows[0][key] for key in META}
    if meta["Mode"] not in ("Standalone", "Package") or not meta["Run"]:
        raise ValueError("실행 방식 또는 실행 ID를 확인하세요.")
    metrics = {"BoardMs": number(meta["BoardMs"]), "BoardSyncLoads": number(meta["BoardSyncLoads"])}
    samples = {"Entry": [], "Action": []}
    packages = Counter()
    last = 0
    for sequence, row in enumerate(rows):
        if any(row[key] != value for key, value in meta.items()) or int(row["Frame"]) != sequence:
            raise ValueError("다른 실행이 섞였거나 프레임 순서가 잘못되었습니다.")
        phase = row["Phase"]
        if phase not in samples or (phase == "Entry" and samples["Action"]):
            raise ValueError("진입과 첫 행동의 순서가 잘못되었습니다.")
        end, duration = number(row["EndMs"]), number(row["FrameMs"])
        if end < last or (sequence and abs(end - last - duration) > 0.002):
            raise ValueError("프레임 간격과 시점이 맞지 않습니다.")
        counts = {key: int(row[key]) for key in COUNTS}
        if min(counts.values()) < 0 or counts["CounterReset"]:
            raise ValueError("렌더러 카운터가 초기화된 표본은 따로 측정하세요.")
        loaded = row["Packages"].split("|") if row["Packages"] else []
        if len(loaded) != counts["SyncLoads"]:
            raise ValueError("동기 로드 건수와 패키지 목록이 다릅니다.")
        packages.update(f"{phase}/{name}" for name in loaded)
        samples[phase].append((duration, counts))
        if phase == "Entry":
            metrics["EntryMs"] = end
        last = end
    if not samples["Entry"]:
        raise ValueError("진입 프레임이 없습니다.")
    metrics["FirstActionMs"] = last
    metrics["ReadyToActionMs"] = last - metrics["EntryMs"]
    for phase, data in samples.items():
        values = sorted(ms for ms, _ in data)
        rates = {key: percentile(values, pct) for key, pct in (("P50Ms", .50), ("P95Ms", .95), ("P99Ms", .99), ("PeakMs", 1))}
        rates["Frames"] = len(values)
        rates["Over33ms"] = sum(ms > 1000 / 30 for ms in values)
        rates["Over50ms"] = sum(ms > 50 for ms in values)
        rates["ExcessMs"] = sum(max(ms - 1000 / 30, 0) for ms in values)
        rates["PendingPeak"] = max((max(c["PendingBefore"], c["PendingAfter"]) for _, c in data), default=0)
        rates["PendingFrames"] = sum(max(c["PendingBefore"], c["PendingAfter"]) > 0 for _, c in data)
        rates["SlowPSOFrames"] = sum(c["GraphicsSlow"] + c["ComputeSlow"] > 0 for _, c in data)
        rates["SyncPeakMs"] = max((ms for ms, c in data if c["SyncLoads"]), default=None)
        for key in ("Created", "GraphicsSlow", "ComputeSlow", "PrecachedSlow", "SyncLoads"):
            rates[key] = sum(c[key] for _, c in data)
        metrics.update({phase + key: value for key, value in rates.items()})
    return meta, metrics, packages


def group(paths):
    groups = defaultdict(list)
    seen = {}
    for path in sorted(paths):
        with path.open(encoding="utf-8-sig", newline="") as handle:
            try:
                meta, metrics, packages = summarize(list(csv.DictReader(handle)))
            except (ValueError, TypeError, KeyError, csv.Error) as exc:
                raise ValueError(f"{path} · {exc}") from exc
        run = meta["Run"]
        if run in seen:
            raise ValueError(f"같은 실행 기록을 두 번 지정했습니다. {seen[run]} · {path}")
        seen[run] = path
        groups[tuple(meta[key] for key in CONDITIONS), meta["Label"], meta["Mode"]].append((metrics, packages))
    return groups


def median_metrics(batch):
    result = {}
    for key in batch[0][0]:
        values = [metrics[key] for metrics, _ in batch if metrics[key] is not None]
        result[key] = statistics.median(values) if values else None
    return result


def compare(groups, baseline, minimum):
    rows = []
    for (conditions, label, mode), batch in sorted(groups.items()):
        common = dict(zip(CONDITIONS, conditions))
        after = median_metrics(batch)
        packages = Counter()
        for _, names in batch:
            packages.update(names)
        names = " | ".join(f"{name} ×{count}" for name, count in packages.most_common())
        current = f"{label}/{mode}"
        rows.append(dict(common, From="", To=current, FromRuns=0, ToRuns=len(batch), Statistic="중앙값", Packages=names, **after))
        pairs = []
        if mode == "Package":
            pairs.append((label, "Standalone"))
        if baseline and label != baseline:
            pairs.append((baseline, mode))
        for old_label, old_mode in pairs:
            old = groups.get((conditions, old_label, old_mode))
            if not old or min(len(old), len(batch)) < minimum:
                continue
            before = median_metrics(old)
            changes = {key: value - before[key] if value is not None and before[key] is not None else None for key, value in after.items()}
            rows.append(dict(common, From=f"{old_label}/{old_mode}", To=current, FromRuns=len(old), ToRuns=len(batch), Statistic="차이", Packages="", **changes))
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("paths", nargs="+", type=Path)
    parser.add_argument("--out", type=Path, help="비교 결과 CSV")
    parser.add_argument("--baseline", help="기준 버전의 ProjectAPveLabel")
    parser.add_argument("--min-runs", type=int, default=3, help="비교에 필요한 조건별 최소 반복 수")
    args = parser.parse_args()
    if args.min_runs < 1:
        parser.error("최소 반복 수는 1 이상이어야 합니다.")
    paths = set()
    for source in args.paths:
        if not source.exists():
            parser.error(f"경로를 찾지 못했습니다. {source}")
        paths.update(source.rglob("PveEntry_*.csv") if source.is_dir() else [source])
    if not paths:
        parser.error("PveEntry_*.csv가 없습니다.")
    try:
        runs = group(paths)
    except (ValueError, OSError) as exc:
        parser.error(str(exc))
    rows = compare(runs, args.baseline, args.min_runs)
    if args.out:
        if args.out.resolve() in {path.resolve() for path in paths} or args.out.name.startswith("PveEntry_"):
            parser.error("표본 경로와 다른 이름으로 저장하세요.")
        with args.out.open("w", encoding="utf-8-sig", newline="") as handle:
            writer = csv.DictWriter(handle, fieldnames=rows[0].keys())
            writer.writeheader()
            writer.writerows(rows)
    print(f"실행 {len(paths)}회 · 조건 {len(runs)}개 · 각 실행의 프레임 백분위를 구한 뒤 실행 간 중앙값을 계산합니다.")
    for row in rows:
        source = row["From"] + " → " if row["From"] else ""
        print(f'{row["Statistic"]} · {source}{row["To"]} · {row["GPU"]} {row["Screen"]} {row["Cache"]} · {row["ToRuns"]}회')
        slow = row["EntryGraphicsSlow"] + row["EntryComputeSlow"]
        print(f'  진입 {row["EntryMs"]:.2f}ms · 첫 행동 {row["FirstActionMs"]:.2f}ms · 진입 P95 {row["EntryP95Ms"]:.2f}ms · 동기 로드 {row["EntrySyncLoads"]:g}건 · 느린 PSO 생성 {slow:g}건')
        if row["Packages"] and not args.out:
            print("  " + row["Packages"])
    if any("unspecified" in (row["Cache"], row["To"].split("/")[0]) for row in rows):
        print("버전 또는 캐시 조건이 지정되지 않았습니다. 동일 조건의 표본만 입력했는지 확인하세요.", file=sys.stderr)
    if not any(row["From"] for row in rows):
        print("비교 가능한 짝이 없습니다. 사양, 설정, 편성, 첫 기술, 버전·캐시 표시와 조건별 반복 수를 확인하세요.", file=sys.stderr)
    print("PSO 대기열과 느린 생성 건수는 지연 원인의 단서입니다. 실제 대기 시간은 Unreal Insights의 CPU·렌더링 추적에서 확인하세요.")


if __name__ == "__main__":
    main()
