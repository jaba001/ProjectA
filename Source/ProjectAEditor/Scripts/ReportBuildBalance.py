import argparse
import csv
from collections import defaultdict
from html import escape
from itertools import groupby
from math import isfinite
from pathlib import Path
from statistics import fmean

ROOT = Path(__file__).resolve().parents[3]
OUTPUT = ROOT / "Saved" / "BalanceProbes"
BASE = "번호,상태,빌드,기본가격합계,시드,직업,몬스터,편성,적수,결과,첫처치초,전멸초,종료초,남은HP,최대HP,남은적HP,상태피해,탈진피해".split(",")
SHOP = "예산,구매비,리롤수,리롤비,중반지출,경로,전략,시작장비,핵심미획득,목표착용,목표수,착용장비,중반마을,후반마을".split(",")
STATUS_SPENT = "화상소모,중독소모,출혈소모,감전소모,냉각소모".split(",")
SPENT = STATUS_SPENT + ["파쇄표식소모"]
COLUMNS = BASE + SHOP + SPENT
FORMATS = (BASE, BASE + SHOP + STATUS_SPENT, COLUMNS)
FORMATIONS = {"단독": 1, "밀집": 2, "분산": 2, "삼각": 3}


def csv_rows(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        yield from csv.DictReader(stream, strict=True)


def purchase(row):
    if list(row) == BASE:
        row.update(dict.fromkeys(SHOP + SPENT))
        row.update(예산=0, 경로="", 전략="완성")
        return
    for field in SHOP[:5] + ["목표착용", "목표수"] + SPENT:
        if field not in row:
            row[field] = None
            continue
        row[field] = int(row[field])
        if row[field] < 0:
            raise ValueError(f"{field}에 음수를 쓸 수 없습니다.")
    if not 0 <= row["목표착용"] <= row["목표수"] or not row["목표수"]:
        raise ValueError("목표 장비 수와 착용 수가 맞지 않습니다.")
    cost = row["구매비"] + row["리롤비"]
    if not 0 <= row["중반지출"] <= min(row["예산"] // 2, cost) or cost > row["예산"] or row["리롤수"] > row["리롤비"]:
        raise ValueError("구매비·리롤비 또는 단계별 예산이 잘못됐습니다.")
    if not row["예산"]:
        if row["경로"] or row["전략"] != "완성":
            raise ValueError("완성 장비 비교에 상점 전략이 지정됐습니다.")
        return
    if not all(row[field] for field in ("중반마을", "후반마을", "착용장비")):
        raise ValueError("실제 방문 마을이나 장비가 누락됐습니다.")
    if row["경로"]:
        if row["전략"] not in ("유지", "전환") or row["시작장비"] not in ("확보", "대체", "미획득"):
            raise ValueError("경로의 전략 또는 시작 장비 판정이 잘못됐습니다.")
    elif row["전략"] != "직행" or row["시작장비"]:
        raise ValueError("단독 구매 기록에 경로 정보가 섞였습니다.")
    row.update(지출=cost, 잔액=row["예산"] - cost, 미획득률=100 * int(bool(row["핵심미획득"])), 착용률=100 * row["목표착용"] / row["목표수"])


def read_inputs(paths):
    trials = {}
    builds = {}
    sources = []
    for path in paths:
        before = len(trials)
        for index, row in enumerate(csv_rows(path), 2):
            try:
                if list(row) not in FORMATS or None in row.values():
                    raise ValueError("전투 결과 열 구성이 다릅니다.")
                purchase(row)
                for field in ("번호", "시드", "기본가격합계", "적수"):
                    row[field] = int(row[field])
                for field in BASE[10:]:
                    if field in ("첫처치초", "전멸초") and not row[field]:
                        row[field] = None
                        continue
                    row[field] = float(row[field])
                    if not isfinite(row[field]) or row[field] < 0:
                        raise ValueError(f"{field} 값이 올바르지 않습니다.")
                if row["결과"] not in ("승리", "패배") or FORMATIONS.get(row["편성"]) != row["적수"]:
                    raise ValueError("결과 또는 적 편성이 잘못됐습니다.")
                if row["최대HP"] <= 0 or row["번호"] < 1 or row["기본가격합계"] < 0:
                    raise ValueError("최대 HP, 빌드 번호 또는 비용을 확인하세요.")
                if not all(row[field].strip() for field in ("빌드", "상태", "직업", "몬스터")):
                    raise ValueError("빌드 또는 비교 조건이 비어 있습니다.")
                row["남은HP비율"] = 100 * row["남은HP"] / row["최대HP"]
                identity = (row["상태"], row["빌드"], row["기본가격합계"])
                if builds.setdefault(row["번호"], identity) != identity:
                    raise ValueError(f'빌드 {row["번호"]}의 이름, 분류 또는 가격이 다릅니다.')
                # One layout seed identifies one trial per build, class, enemy and formation.
                # 같은 빌드·직업·몬스터·편성의 배치 시드는 한 번만 집계합니다.
                key = tuple(row[k] for k in ("직업", "몬스터", "시드", "번호", "편성", "예산", "경로", "전략"))
                if key in trials:
                    raise ValueError(f"중복된 전투입니다. {key}")
                trials[key] = row
            except ValueError as error:
                raise ValueError(f"{path.name} {index}행 · {error}") from error
        if len(trials) == before:
            raise ValueError(f"{path.name}에 전투 기록이 없습니다.")
        sources.append(f"{escape(path.name)} · {len(trials) - before:,}전")
    return list(trials.values()), sources


def groups(rows, *fields):
    def key(row):
        return tuple(row[field] for field in fields)

    for values, members in groupby(sorted(rows, key=key), key):
        yield values, list(members)


def wins(rows):
    return [row for row in rows if row["결과"] == "승리"]


def rate(rows):
    return 100 * len(wins(rows)) / len(rows)


def cell(label, sort=None):
    value = f' data-value="{sort:.8f}"' if sort is not None else ""
    return f"<td{value}>{escape(str(label))}</td>"


def mean_cell(rows, field, suffix="", precision=2):
    values = [row[field] for row in rows if row[field] is not None]
    if not values:
        return cell("—")
    value = fmean(values)
    count = f" ({len(values)})" if len(values) < len(rows) else ""
    return cell(f"{value:.{precision}f}{suffix}{count}", value)


def rate_cell(rows):
    if not rows:
        return cell("—")
    value = rate(rows)
    return f'<td class="rate" data-value="{value:.8f}" style="--rate:{value:.1f}%">{value:.1f}%</td>'


def summary(rows, by_formation=False):
    victories = wins(rows)
    prefix = cell(len(rows), len(rows)) + cell(len(victories), len(victories)) + rate_cell(rows)
    if by_formation:
        for formation in FORMATIONS:
            prefix += rate_cell([row for row in rows if row["편성"] == formation])
    if rows[0]["예산"]:
        prefix += "".join(mean_cell(rows, field, "%" if field.endswith("률") else "", 1) for field in ("지출", "구매비", "리롤수", "리롤비", "잔액", "착용률", "미획득률"))
    return "".join((
        prefix, mean_cell(rows, "종료초"), mean_cell(victories, "종료초"), mean_cell(victories, "전멸초"),
        mean_cell(rows, "남은HP", precision=1), mean_cell(rows, "남은HP비율", "%", 1), mean_cell(rows, "남은적HP", precision=1),
        mean_cell(rows, "기본가격합계", precision=1), mean_cell(rows, "상태피해", precision=1), mean_cell(rows, "탈진피해", precision=1),
        *(mean_cell(rows, field, precision=1) for field in SPENT)
    ))


def headings(budget, by_formation=False):
    layout = [f"{formation} 승률" for formation in FORMATIONS] if by_formation else []
    shop = ["총지출", "구매비", "리롤 수", "리롤비", "잔액", "목표 착용률", "핵심 미획득률"] if budget else []
    return ["전투", "승리", "승률", *layout, *shop, "종료 초", "승리 종료 초", "승리 전멸 초", "잔여 HP", "잔여율", "적 HP", "목표 정가", "상태 피해", "탈진 피해", *SPENT]


def table(title, columns, body, search_columns=0):
    header = "".join(f'<th scope="col"><button type="button">{label}</button></th>' for label in columns)
    search = f'<label>검색 <input type="search" data-columns="{search_columns}" placeholder="빌드명 또는 분류"></label>' if search_columns else ""
    return f"""<section><div class="tools"><h3>{title}</h3>{search}</div>
<div class="scroll" tabindex="0"><table aria-label="{title}"><thead><tr>{header}</tr></thead>
<tbody>{''.join(body)}</tbody></table></div></section>"""


def comparison(first, second, difference, precision, unit="", count=None):
    display = "—"
    order = " data-missing"
    if difference is not None:
        order = f' data-value="{difference:.8f}"'
        display = f"{difference:+.{precision}f}{unit}" if difference else "동일"
        if count is not None:
            display += f" ({count})"
    return f'<td{order}>{first} → {second}<small class="change">{display}</small></td>'


def measured_comparison(pairs, field):
    is_time = field in ("첫처치초", "전멸초")
    precision = 2 if is_time else 1

    def value(row):
        if field == "전멸초" and row["결과"] != "승리":
            return None
        return row[field]

    def average(values):
        valid = [entry for entry in values if entry is not None]
        if not valid:
            return "—"
        count = f" ({len(valid)})" if is_time or len(valid) < len(values) else ""
        return f"{fmean(valid):.{precision}f}{count}"

    # Use only paired measurements for the difference. Missing records are not zeros.
    # 양쪽에서 모두 측정한 전투 쌍으로만 차이를 계산합니다. 미측정은 0으로 세지 않습니다.
    first = [value(a) for a, _ in pairs]
    second = [value(b) for _, b in pairs]
    if all(entry is None for entry in first + second):
        return cell("—")
    differences = [b - a for a, b in zip(first, second) if a is not None and b is not None]
    delta = fmean(differences) if differences else None
    count = len(differences) if is_time or len(differences) < len(pairs) else None
    return comparison(average(first), average(second), delta, precision, "초" if is_time else "", count)


def route_row(route, pairs):
    first, second = zip(*pairs)
    a, b = rate(first), rate(second)
    hp_a, hp_b = (fmean(row["남은HP"] for row in group) for group in (first, second))
    foe_a, foe_b = (fmean(row["남은적HP"] for row in group) for group in (first, second))
    metrics = []
    if first[0]["예산"]:
        metrics.append(cell(f'{sum(row["시작장비"] == "미획득" for row in first) / len(first):.1%}'))
        for field in ("지출", "리롤수", "리롤비", "착용률", "미획득률"):
            x, y = (fmean(row[field] for row in group) for group in (first, second))
            metrics.append(comparison(f"{x:.1f}", f"{y:.1f}", y - x, 1, "%p" if field.endswith("률") else ""))
    else:
        price_a, price_b = first[0]["기본가격합계"], second[0]["기본가격합계"]
        metrics.append(comparison(price_a, price_b, price_b - price_a, 0))
    metrics.extend(measured_comparison(pairs, field) for field in SPENT)
    return "".join((
        "<tr>", cell(route["운용 축"]), cell(route["첫 빌드"]), cell(route["둘째 빌드"]), cell(len(pairs), len(pairs)),
        comparison(f"{a:.1f}%", f"{b:.1f}%", b - a, 1, "%p"), measured_comparison(pairs, "첫처치초"), measured_comparison(pairs, "전멸초"),
        comparison(f"{hp_a:.1f}", f"{hp_b:.1f}", hp_b - hp_a, 1), comparison(f"{foe_a:.1f}", f"{foe_b:.1f}", foe_b - foe_a, 1), *metrics, "</tr>"
    ))


def route_tables(rows, routes):
    shopping = bool(rows[0]["예산"])
    trials = defaultdict(dict)
    for row in rows:
        key = (row["경로"], row["전략"], row["빌드"]) if shopping else row["빌드"]
        trials[key][row["시드"], row["편성"]] = row
    body = []
    layouts = defaultdict(list)
    higher = lower = cleared = 0
    for route in routes:
        if shopping:
            first = trials[route["운용 축"], "유지", route["첫 빌드"]]
            second = trials[route["운용 축"], "전환", route["둘째 빌드"]]
        else:
            first, second = trials[route["첫 빌드"]], trials[route["둘째 빌드"]]
        pairs = [(first[key], second[key]) for key in sorted(first.keys() & second.keys())]
        if not pairs:
            continue
        same = ("시작장비", "중반마을", "후반마을", "중반지출")
        if shopping and any(a[k] != b[k] for a, b in pairs for k in same):
            raise ValueError(f'{route["운용 축"]} 비교군의 상점 또는 시작 조건이 일치하지 않습니다.')
        body.append(route_row(route, pairs))
        for name in FORMATIONS:
            subset = [(a, b) for a, b in pairs if a["편성"] == name]
            if subset:
                layouts[name].append(route_row(route, subset))
        difference = sum((b["결과"] == "승리") - (a["결과"] == "승리") for a, b in pairs)
        higher += difference > 0
        lower += difference < 0
        cleared += any(a["결과"] == b["결과"] == "승리" for a, b in pairs)
    if not body:
        return f"<h3>전환 경로</h3><p>{len(routes)}개 경로 중 두 빌드의 시드와 적 편성이 일치하는 기록이 없습니다.</p>"
    columns = ["운용 축", "첫 빌드", "둘째 빌드", "비교 쌍", "승률", "첫 처치 초", "승리 전멸 초", "잔여 HP", "잔여 적 HP"]
    if shopping:
        columns += ["시작 미획득률", "지출", "리롤 수", "리롤비", "목표 착용률(%)", "핵심 미획득률(%)"]
        note = "중반에 경로의 두 시작 장비와 대체품을 우선해 첫 빌드를 준비합니다. 같은 구매분과 잔액으로 후반에도 첫 빌드를 유지하거나 둘째 빌드로 전환합니다. 기존 장비는 팔지 않습니다."
    else:
        columns.append("장비 기본 가격 합계")
        note = "두 완성 빌드를 각각 장착해 측정했습니다. 가격은 장비의 기본 가격 합계이며 구매와 전환은 모의하지 않았습니다."
    columns.extend(SPENT)
    all_rows = table("전환 경로별 비교", columns, body, 3)
    details = "".join(table(f"전환 경로 · {name} {count}마리", columns, layouts[name], 3) for name, count in FORMATIONS.items() if layouts[name])
    return f"""<h2>전환 경로 {len(routes)}개 중 {len(body)}개 비교</h2>
<p><strong>둘째 빌드의 승률이 높은 경로 {higher}개 · 같은 경로 {len(body) - higher - lower}개 · 낮은 경로 {lower}개</strong></p>
<p>같은 조건에서 두 빌드가 모두 이긴 적이 있는 경로는 {cleared}개입니다. 같은 빌드가 여러 경로에 쓰이므로 경로 수는 독립적인 전투 횟수와 다릅니다.</p>
<ul>
<li>직업·몬스터·배치 시드·편성이 같은 두 전투를 한 쌍으로 묶었습니다. 화살표는 첫 빌드에서 둘째 빌드 순서이며 아래 줄은 둘째 값에서 첫 값을 뺀 차이입니다. 지표 열은 차이로 정렬됩니다.</li>
<li>처치 시간과 소모량은 각 빌드에서 기록이 있는 전투의 평균입니다. 차이는 두 기록이 모두 있는 쌍으로만 계산합니다. 괄호에는 해당 전투 수 또는 쌍 수를 적었습니다.</li>
<li>{note}</li>
</ul>{all_rows}<details><summary>적 편성별 전환 경로 비교</summary>{details}</details>"""


def data_tables(rows):
    budget = rows[0]["예산"]
    layouts = defaultdict(list)
    conditions = defaultdict(list)
    for row in rows:
        layouts[row["편성"]].append(row)
        conditions[row["시드"], row["편성"]].append(row)
    layout_rows = [f'<tr>{cell("전체")}{summary(rows)}</tr>']
    seed_rows = []
    for name, count in FORMATIONS.items():
        label = cell(f"{name} {count}마리")
        if layouts[name]:
            layout_rows.append(f"<tr>{label}{summary(layouts[name])}</tr>")
    for (seed,), records in groups(rows, "시드"):
        seed_rows.append(f'<tr>{cell(seed, seed)}{cell("전체")}{summary(records)}</tr>')
        for name in FORMATIONS:
            subset = conditions[seed, name]
            if subset:
                seed_rows.append(f"<tr>{cell(seed, seed)}{cell(name)}{summary(subset)}</tr>")

    builds = []
    for (number,), records in groups(rows, "번호"):
        first = records[0]
        identification = cell(first["빌드"]) + cell(first["상태"]) + cell(number, number)
        builds.append(f"<tr>{identification}{summary(records, True)}</tr>")
    axes = []
    for (axis,), records in groups(rows, "상태"):
        size = len({row["번호"] for row in records})
        axes.append(f"<tr>{cell(axis)}{cell(size, size)}{summary(records, True)}</tr>")
    return "".join((
        table("적 편성별", ["편성", *headings(budget)], layout_rows),
        table("시드와 적 편성별", ["시드", "편성", *headings(budget)], seed_rows),
        table("빌드별", ["빌드", "분류", "번호", *headings(budget, True)], builds, 2),
        table("분류 축별", ["분류", "빌드 수", *headings(budget, True)], axes, 1)
    ))


def receipts(rows):
    columns = ["빌드", "경로", "전략", "시드", "중반마을", "후반마을", "시작장비", "핵심미획득", "목표착용", "목표수", "중반지출", "지출", "구매비", "리롤수", "리롤비", "잔액", "착용장비"]
    body = []
    decisions = []
    for _, group in groups(rows, "시드", "번호", "경로", "전략"):
        first = group[0]
        if any(row[field] != first[field] for row in group for field in columns):
            raise ValueError(f'{first["빌드"]}의 적 편성별 구매 조건이 다릅니다.')
        decisions.append(first)
        body.append("<tr>" + "".join(cell(first[field] if first[field] != "" else "—") for field in columns) + "</tr>")
    stats = []
    # Count a purchase once regardless of how many formations fought in that loadout.
    # 동일 구매 결과로 여러 적 편성과 싸워도 구매 표본은 한 건으로 집계합니다.
    for strategy in ("직행", "유지", "전환"):
        records = [row for row in decisions if row["전략"] == strategy]
        if not records:
            continue
        start = [sum(row["시작장비"] == result for row in records) for result in ("확보", "대체", "미획득")]
        missing = sum(bool(row["핵심미획득"]) for row in records)
        empty = sum(row["목표착용"] == 0 for row in records)
        stats.append("".join((
            "<tr>", cell(strategy), cell(len(records), len(records)), cell(missing, missing), cell(empty, empty),
            cell(" / ".join(map(str, start)) if strategy != "직행" else "—"),
            *(mean_cell(records, field) for field in ("구매비", "리롤수", "리롤비", "잔액")), "</tr>"
        )))
    summary_columns = ["전략", "구매 표본", "핵심 미획득", "목표 착용 0개", "시작 확보 / 대체 / 미획득", "평균 구매비", "평균 리롤 수", "평균 리롤비", "평균 잔액"]
    summary_table = table("전략별 구매 결과", summary_columns, stats)
    details = table("같은 장비의 반복 전투는 한 건으로 표시", columns, body, 8)
    return f"{summary_table}<details><summary>진열·구매와 실제 장착 결과</summary>{details}</details>"


def profile(profession, monster, budget, trials, catalog, enemies, routes):
    rows = [row for row in trials if not row["경로"]]
    if not rows:
        raise ValueError("직행 빌드 없이 전환 기록만 있습니다.")
    seeds = sorted({row["시드"] for row in rows})
    numbers = {row["번호"] for row in rows}
    prices = [row["기본가격합계"] for row in rows]
    enemy = enemies.get(monster)
    name = f'{enemy["몬스터 이름"]} ({monster})' if enemy else monster
    role = enemy["분류 태그"].split("|") if enemy else []
    if "Monster.Role.Common" in role:
        limit = "일반 몬스터만 측정했으며 보스 전투는 없습니다."
    else:
        limit = "입력된 몬스터만 측정했습니다. 별도의 보스 전투 규칙은 비교하지 않았습니다."
    expected = len(seeds) * len(FORMATIONS) * len(catalog)
    measured = len(rows)
    valid = all(catalog.get(row["번호"]) == (row["상태"], row["빌드"]) for row in trials)
    if not valid:
        warning = "현재 빌드 목록과 번호 또는 이름이 다릅니다. CSV에 기록된 조건만 요약합니다."
    elif measured != expected:
        warning = f"일부만 측정했습니다. 현재 빌드 목록과 입력된 시드 기준 {expected:,}전 중 {expected - measured:,}전이 없습니다. 조건별 표본 수를 확인하세요."
    else:
        warning = ""
    notice = f'<p class="alert">{warning}</p>' if warning else ""
    if budget and not wins(rows):
        notice += '<p class="alert">직행 빌드의 승리가 없습니다. 같은 적 편성에서 잔여 적 HP가 낮을수록 적의 체력을 더 많이 깎았습니다.</p>'
    summary_tiles = (
        ("승률", f"{rate(rows):.1f}%", f"{measured:,}전 {len(wins(rows)):,}승"),
        ("빌드", f"{len(numbers):,}개", f'목록 {len(catalog):,}개 · 분류 {len({row["상태"] for row in rows})}개 측정'),
        ("배치 시드", f"{len(seeds):,}개", " · ".join(map(str, seeds))),
        ("장비 기본 가격", f"{min(prices):,}–{max(prices):,}", "빌드당 합계 범위")
    )
    tiles = "".join(f"<div><span>{label}</span><strong>{value}</strong><small>{note}</small></div>" for label, value, note in summary_tiles)
    mode = f"구매 예산 {budget}G · 직행 빌드" if budget else "완성 장비"
    return f"""<article><h2>{escape(profession)} <span>대</span> {escape(name)} · {mode}</h2>
<div class="stats">{tiles}</div>{notice}<p>{limit}</p>{receipts(trials) if budget else ""}{data_tables(rows)}{route_tables(trials, routes) if valid else ""}</article>"""


STYLE = """
:root
{
    color-scheme: light;
    --ink: #162e35;
    --muted: #49616b;
    --line: #d9e3e4;
    --teal: #006755;
}
* {box-sizing: border-box}
body
{
    margin: 0;
    background: #f5f8f7;
    color: var(--ink);
    font: 15px/1.6 "Malgun Gothic", "Apple SD Gothic Neo", sans-serif;
    word-break: keep-all;
    font-variant-numeric: tabular-nums;
}
main {max-width: 1680px; margin: auto; padding: 30px clamp(14px, 3vw, 52px) 70px}
h1, h2, h3, p {margin: 0}
h1 {font-size: clamp(26px, 3vw, 36px); letter-spacing: -.04em}
h2 {font-size: 23px; margin: 24px 0 14px}
h2 span {color: var(--muted); font-size: .75em}
p, li, footer {color: var(--muted)}
details {margin: 16px 0; border-top: 1px solid var(--line); padding-top: 12px}
summary {cursor: pointer; color: var(--teal); font-weight: bold}
ul {margin: 8px 0; padding-left: 20px}
.stats {display: grid; grid-template-columns: repeat(auto-fit, minmax(210px, 1fr)); gap: 12px; margin-bottom: 14px}
.stats div {padding: 16px 20px; background: white; border: 1px solid var(--line); border-radius: 12px}
.stats div:first-child {background: #124b47; color: white}
.stats strong {display: block; font-size: 27px}
.stats small {opacity: .87}
.alert {margin-bottom: 12px; background: #fff1d4; padding: 10px 14px; color: #693a03; border-left: 4px solid #c27c15}
.tools {display: flex; align-items: center; justify-content: space-between; flex-wrap: wrap; gap: 8px; margin: 28px 0 10px}
input {font: inherit; border: 1px solid #96aeac; padding: 5px 10px; border-radius: 6px}
.scroll {overflow: auto; max-height: 70vh; border: 1px solid var(--line); border-radius: 10px}
table {font-size: 14px; width: 100%; white-space: nowrap; border-spacing: 0; text-align: right; background: white}
td, th {padding: 10px 11px; border-bottom: 1px solid #e4ebeb}
th {position: sticky; top: 0; z-index: 2; background: #213e46; color: white}
td:first-child, th:first-child {text-align: left; position: sticky; left: 0; font-weight: bold}
td:first-child {z-index: 1; background: inherit}
th:first-child {z-index: 3}
tbody tr {background: white}
tbody tr:nth-child(even) {background: #f4f8f9}
tbody tr:hover {background: #e4f3ed}
button {border: none; padding: 0; background: none; color: inherit; font: inherit; cursor: pointer}
button:hover {text-decoration: underline}
th[aria-sort=descending] button::after {content: " ↓"}
th[aria-sort=ascending] button::after {content: " ↑"}
.rate {color: var(--teal); font-weight: bold; background: linear-gradient(90deg,#bfe6d8 var(--rate), transparent var(--rate)) left bottom / 100% 4px no-repeat}
.change {display: block; color: var(--teal); font-weight: bold; font-size: .92em}
footer {margin-top: 32px; overflow-wrap: anywhere}
@media print
{
    @page {size: landscape}
    main {padding: 0}
    label {display: none}
    .scroll {overflow: visible; max-height: none}
    table {font-size: 8pt}
    td, th {padding: 3px; color: black; position: static}
    tr {break-inside: avoid}
}
"""


SCRIPT = """
for (const section of document.querySelectorAll("section"))
{
    const body = section.querySelector("tbody");
    const search = section.querySelector("input");
    if (search) search.addEventListener("input", () =>
    {
        const term = search.value.trim().toLowerCase();
        for (const row of body.rows) row.hidden = Array.from(row.cells).slice(0, Number(search.dataset.columns)).every(cell => !cell.textContent.toLowerCase().includes(term));
    });
    section.querySelectorAll("th").forEach((header, index) =>
    {
        header.querySelector("button").addEventListener("click", () =>
        {
            const descending = header.getAttribute("aria-sort") !== "descending";
            section.querySelectorAll("th").forEach(other => other.removeAttribute("aria-sort"));
            header.setAttribute("aria-sort", descending ? "descending" : "ascending");
            const rows = Array.from(body.rows).sort((left, right) =>
            {
                const a = left.cells[index], b = right.cells[index];
                const missing = cell => cell.textContent === "—" || cell.hasAttribute("data-missing");
                if (missing(a) || missing(b)) return Number(missing(a)) - Number(missing(b));
                const delta = a.hasAttribute("data-value") ? Number(a.dataset.value) - Number(b.dataset.value) : a.textContent.localeCompare(b.textContent, "ko");
                return descending ? -delta : delta;
            });
            body.append(...rows);
        });
    });
}
"""


def render(rows, sources):
    catalog_file = ROOT / "Docs" / "Builds" / "STATUS_BUILD_ASSETS.csv"
    catalog = {index: (row["상태"], row["빌드"]) for index, row in enumerate(csv_rows(catalog_file), 1)}
    enemies = {row["몬스터 ID"]: row for row in csv_rows(ROOT / "DataCatalogs" / "MONSTER_STATS.csv")}
    routes = list(csv_rows(catalog_file.with_name("BUILD_ROUTE_ASSETS.csv")))
    profiles = "".join(profile(*key, records, catalog, enemies, routes) for key, records in groups(rows, "직업", "몬스터", "예산"))
    originals = "".join(f"<li>{source}</li>" for source in sources)
    return f"""<!doctype html>
<html lang="ko"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>빌드별 자동 전투 비교</title><style>{STYLE}</style></head>
<body><main><header><h1>빌드별 자동 전투 비교</h1>
<p>원본 {len(sources)}개 · 총 {len(rows):,}전 · 직업·몬스터·예산별로 직행과 전환 실험을 나눕니다. 열 제목을 누르면 정렬됩니다.</p></header>
<details open><summary>비교 조건과 해석 범위</summary>
<ul>
<li>영웅 1명이 싸웁니다. 양쪽 모두 MP 0으로 시작하며, 전투 시작 연출을 빼고 초당 60회 판정합니다.</li>
<li>단독은 전방 6m에 적 한 마리, 밀집과 분산은 같은 거리에서 두 마리의 간격이 각각 1.5m, 5.5m입니다. 삼각은 전방 4m에 한 마리, 6m에 두 마리가 서로 4m 떨어져 있습니다.</li>
<li>시드는 영웅의 좌우 시작 위치를 ±0.5m 범위에서 결정합니다. 같은 시드를 빌드마다 재사용하므로 승률은 측정한 배치의 관측값이며 실제 플레이의 승률을 추정하지 않습니다.</li>
<li>예산이 있는 경우 같은 시드로 중반·후반 마을 상점 6곳씩의 첫 진열과 점포당 최대 3회 리롤을 뽑습니다. HP 결제 마을은 같은 구간의 다음 마을로 대체합니다. 중반에는 예산 절반까지 쓰며 잔액은 후반으로 넘깁니다.</li>
<li>각 단계에서 무료 진열을 먼저 봅니다. 필요한 장비가 등장할 수 있고 갱신 후에도 살 돈이 남는 점포만 리롤합니다. 목표 장비부터 입고 빈칸은 이전 구매품과 직업 시작 장비로 채웁니다. 판매·드롭·협동은 제외합니다.</li>
<li>빌드명은 구매 목표를 표시합니다. 보조 장비를 먼저 갖추면 양손 시작 무기를 쓸 수 없는 등 실전 조합은 목표와 다를 수 있습니다. 전략별 구매 결과 아래에서 실제 착용 목록을 확인할 수 있습니다.</li>
<li>목표 정가는 빌드표 합계입니다. 지출은 실제 구매비와 리롤비의 합입니다. 핵심 미획득은 목표 무기·보조 장비 중 하나라도 갖추지 못한 경우로, 경로의 두 시작 장비와 대체품 확보 여부는 별도로 기록합니다.</li>
</ul></details>
<details open><summary>표 읽는 법</summary>
<ul>
<li>승률은 승리 수를 전투 수로 나눈 값입니다. 분류는 원본 빌드표의 상태 열을 따릅니다. 평균은 입력된 각 전투를 한 건으로 계산합니다.</li>
<li>종료 초는 승패를 모두 포함한 평균 전투 시간입니다. 승리 종료 초는 이긴 전투의 종료 시각, 승리 전멸 초는 이긴 전투에서 마지막 적을 처치한 시각의 평균입니다.</li>
<li>잔여 HP는 쓰러졌을 때의 0을 포함합니다. 잔여율은 전투별 남은 HP를 최대 HP로 나눈 비율의 평균입니다. 적 HP는 살아남은 적의 체력 합계입니다.</li>
<li>상태 피해는 영웅이 적에게 준 상태이상 피해입니다. 상태 소모는 적에게서 스킬과 장비로 소모한 수치이며 감전 방전과 냉각 파쇄를 포함합니다. 자연 감소와 정화는 제외합니다. 탈진 피해는 영웅이 받은 환경 피해입니다.</li>
<li>냉각소모는 파쇄로 없앤 냉각 중첩 수이며 파쇄표식소모는 적별로 소모한 표식 수입니다. 감속이 끝난 뒤 남은 표식만 소모하면 냉각소모는 0입니다. 표식을 측정하지 않은 기록은 —로 표시합니다.</li>
<li>직행 집계에는 유지·전환 실험을 포함하지 않습니다. —는 기록이 없다는 뜻이며 괄호 안 숫자는 유효 표본 수입니다.</li>
</ul></details>
{profiles}<footer><details><summary>원본 파일과 표본 수</summary><ul>{originals}</ul></details></footer>
</main><script>{SCRIPT}</script></body></html>
"""


def main():
    parser = argparse.ArgumentParser(description="ProjectA.Balance.Builds 전투 결과를 한국어 HTML로 집계합니다.")
    parser.add_argument("csv", nargs="+", type=Path, help="전투 결과 CSV 경로")
    parser.add_argument("--name", help="Saved/BalanceProbes에 저장할 HTML 파일명")
    args = parser.parse_args()
    if args.name and (Path(args.name).name != args.name or Path(args.name).suffix.lower() != ".html"):
        parser.error("--name에는 .html 파일명만 지정하세요.")
    try:
        rows, sources = read_inputs(args.csv)
        seeds = sorted({row["시드"] for row in rows})
        span = str(seeds[0]) if len(seeds) == 1 else f"{seeds[0]}-{seeds[-1]}"
        output = OUTPUT / (args.name or f"BuildBalance_{span}.html")
        report = render(rows, sources)
        OUTPUT.mkdir(parents=True, exist_ok=True)
        output.write_text(report, encoding="utf-8")
    except (OSError, ValueError, csv.Error, KeyError) as error:
        parser.error(str(error))
    print(f'{len(rows):,}전 {len(wins(rows)):,}승 · 승률 {rate(rows):.1f}% · {output}')


if __name__ == "__main__":
    main()
