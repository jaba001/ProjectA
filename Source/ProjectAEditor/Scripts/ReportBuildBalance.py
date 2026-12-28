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
COLUMNS = "번호,상태,빌드,기본가격합계,시드,직업,몬스터,편성,적수,결과,첫처치초,전멸초,종료초,남은HP,최대HP,남은적HP,상태피해,탈진피해".split(",")
FORMATIONS = {"단독": 1, "밀집": 2, "분산": 2}


def csv_rows(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        yield from csv.DictReader(stream, strict=True)


def read_inputs(paths):
    trials = {}
    builds = {}
    sources = []
    for path in paths:
        before = len(trials)
        for index, row in enumerate(csv_rows(path), 2):
            try:
                if list(row) != COLUMNS or None in row.values():
                    raise ValueError("전투 결과 열 구성이 다릅니다.")
                for field in ("번호", "시드", "기본가격합계", "적수"):
                    row[field] = int(row[field])
                for field in COLUMNS[10:]:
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
                key = tuple(row[k] for k in ("직업", "몬스터", "시드", "번호", "편성"))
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
    return "".join((
        prefix, mean_cell(rows, "종료초"), mean_cell(victories, "종료초"), mean_cell(victories, "전멸초"),
        mean_cell(rows, "남은HP", precision=1), mean_cell(rows, "남은HP비율", "%", 1), mean_cell(rows, "남은적HP", precision=1),
        mean_cell(rows, "기본가격합계", precision=1), mean_cell(rows, "상태피해", precision=1), mean_cell(rows, "탈진피해", precision=1)
    ))


def headings(by_formation=False):
    layout = [f"{formation} 승률" for formation in FORMATIONS] if by_formation else []
    return ["전투", "승리", "승률", *layout, "종료 초", "승리 종료 초", "승리 전멸 초", "잔여 HP", "잔여율", "적 HP", "비용", "상태 피해", "탈진 피해"]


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


def kill_comparison(pairs, field):
    def value(row):
        if field == "전멸초" and row["결과"] != "승리":
            return None
        return row[field]

    def average(times):
        valid = [time for time in times if time is not None]
        return f"{fmean(valid):.2f} ({len(valid)})" if valid else "—"

    # Compare the same trials only. A missing kill time is never a zero-second kill.
    # 두 빌드가 같은 조건에서 모두 처치한 경우만 시간 차이를 냅니다. 처치 실패를 0초로 계산하지 않습니다.
    first = [value(a) for a, _ in pairs]
    second = [value(b) for _, b in pairs]
    differences = [b - a for a, b in zip(first, second) if a is not None and b is not None]
    delta = fmean(differences) if differences else None
    return comparison(average(first), average(second), delta, 2, "초", len(differences))


def route_row(route, pairs):
    first, second = zip(*pairs)
    a, b = rate(first), rate(second)
    hp_a, hp_b = (fmean(row["남은HP"] for row in group) for group in (first, second))
    price_a, price_b = first[0]["기본가격합계"], second[0]["기본가격합계"]
    return "".join((
        "<tr>", cell(route["운용 축"]), cell(route["첫 빌드"]), cell(route["둘째 빌드"]), cell(len(pairs), len(pairs)),
        comparison(f"{a:.1f}%", f"{b:.1f}%", b - a, 1, "%p"), kill_comparison(pairs, "첫처치초"), kill_comparison(pairs, "전멸초"),
        comparison(f"{hp_a:.1f}", f"{hp_b:.1f}", hp_b - hp_a, 1), comparison(price_a, price_b, price_b - price_a, 0), "</tr>"
    ))


def route_tables(rows, routes):
    trials = defaultdict(dict)
    for row in rows:
        trials[row["빌드"]][row["시드"], row["편성"]] = row
    body = []
    layouts = defaultdict(list)
    higher = lower = cleared = 0
    for route in routes:
        first, second = trials[route["첫 빌드"]], trials[route["둘째 빌드"]]
        pairs = [(first[key], second[key]) for key in sorted(first.keys() & second.keys())]
        if not pairs:
            continue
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
    columns = ["운용 축", "첫 빌드", "둘째 빌드", "비교 쌍", "승률", "첫 처치 초", "승리 전멸 초", "잔여 HP", "장비 기본 가격 합계"]
    all_rows = table("전환 경로별 비교", columns, body, 3)
    details = "".join(table(f"전환 경로 · {name} {count}마리", columns, layouts[name], 3) for name, count in FORMATIONS.items() if layouts[name])
    return f"""<h2>전환 경로 {len(routes)}개 중 {len(body)}개 비교</h2>
<p><strong>둘째 빌드의 승률이 높은 경로 {higher}개 · 같은 경로 {len(body) - higher - lower}개 · 낮은 경로 {lower}개</strong></p>
<p>같은 조건에서 두 빌드가 모두 이긴 적이 있는 경로는 {cleared}개입니다. 같은 빌드가 여러 경로에 쓰이므로 경로 수는 독립적인 전투 횟수와 다릅니다.</p>
<ul>
<li>직업·몬스터·배치 시드·편성이 같은 두 전투를 한 쌍으로 묶었습니다. 화살표는 첫 빌드에서 둘째 빌드 순서이며 아래 줄은 둘째 값에서 첫 값을 뺀 차이입니다. 지표 열은 차이로 정렬됩니다.</li>
<li>처치 시간은 각 빌드에서 기록이 있는 전투의 평균입니다. 시간 차이는 한 쌍의 두 기록이 모두 있을 때만 계산합니다. 괄호에는 해당 전투 수 또는 쌍 수를 적었습니다.</li>
<li>두 완성 빌드를 각각 장착해 측정했습니다. 가격 차이에는 장비 재사용·판매·구매 기회·리롤이 반영되지 않습니다. 실제 전환 과정과 전환에 든 비용은 측정하지 않았습니다.</li>
</ul>{all_rows}<details><summary>적 편성별 전환 경로 비교</summary>{details}</details>"""


def data_tables(rows):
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
        table("적 편성별", ["편성", *headings()], layout_rows),
        table("시드와 적 편성별", ["시드", "편성", *headings()], seed_rows),
        table("빌드별", ["빌드", "분류", "번호", *headings(True)], builds, 2),
        table("분류 축별", ["분류", "빌드 수", *headings(True)], axes, 1)
    ))


def profile(profession, monster, rows, catalog, enemies, routes):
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
    valid = all(catalog.get(row["번호"]) == (row["상태"], row["빌드"]) for row in rows)
    if not valid:
        warning = "현재 빌드 목록과 번호 또는 이름이 다릅니다. CSV에 기록된 조건만 요약합니다."
    elif measured != expected:
        warning = f"일부만 측정했습니다. 현재 빌드 목록과 입력된 시드 기준 {expected:,}전 중 {expected - measured:,}전이 없습니다. 조건별 표본 수를 확인하세요."
    else:
        warning = ""
    notice = f'<p class="alert">{warning}</p>' if warning else ""
    summary_tiles = (
        ("승률", f"{rate(rows):.1f}%", f"{measured:,}전 {len(wins(rows)):,}승"),
        ("빌드", f"{len(numbers):,}개", f'목록 {len(catalog):,}개 · 분류 {len({row["상태"] for row in rows})}개 측정'),
        ("배치 시드", f"{len(seeds):,}개", " · ".join(map(str, seeds))),
        ("장비 기본 가격", f"{min(prices):,}–{max(prices):,}", "빌드당 합계 범위")
    )
    tiles = "".join(f"<div><span>{label}</span><strong>{value}</strong><small>{note}</small></div>" for label, value, note in summary_tiles)
    return f"""<article><h2>{escape(profession)} <span>대</span> {escape(name)}</h2>
<div class="stats">{tiles}</div>{notice}<p>{limit}</p>{data_tables(rows)}{route_tables(rows, routes) if valid else ""}</article>"""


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
    profiles = "".join(profile(*key, records, catalog, enemies, routes) for key, records in groups(rows, "직업", "몬스터"))
    originals = "".join(f"<li>{source}</li>" for source in sources)
    return f"""<!doctype html>
<html lang="ko"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>빌드별 자동 전투 비교</title><style>{STYLE}</style></head>
<body><main><header><h1>빌드별 자동 전투 비교</h1>
<p>원본 {len(sources)}개 · 총 {len(rows):,}전 · 직업과 몬스터가 같은 전투끼리 비교합니다. 열 제목을 누르면 정렬됩니다.</p></header>
<details open><summary>비교 조건과 해석 범위</summary>
<ul>
<li>영웅 1명이 완성 장비로 싸웁니다. 양쪽 모두 MP 0으로 시작하며, 전투 시작 연출을 빼고 초당 60회 판정합니다.</li>
<li>적은 전방 6m에 있습니다. 단독은 1마리, 밀집과 분산은 같은 적 2마리로 간격이 각각 1.5m, 5.5m입니다. 단독과의 차이에는 적 수의 영향도 있습니다.</li>
<li>시드는 영웅의 좌우 시작 위치를 ±0.5m 범위에서 결정합니다. 같은 시드를 빌드마다 재사용하므로 승률은 측정한 배치의 관측값이며 실제 플레이의 승률을 추정하지 않습니다.</li>
<li>비용은 장착 장비의 기본 가격 합계입니다. 같은 구매 예산으로 맞추지 않았습니다. 장비 획득, 빌드 전환, 리롤, 핵심 장비 누락과 협동 효과는 측정하지 않았습니다.</li>
</ul></details>
<details open><summary>표 읽는 법</summary>
<ul>
<li>승률은 승리 수를 전투 수로 나눈 값입니다. 분류는 원본 빌드표의 상태 열을 따릅니다. 평균은 입력된 각 전투를 한 건으로 계산합니다.</li>
<li>종료 초는 승패를 모두 포함한 평균 전투 시간입니다. 승리 종료 초는 이긴 전투의 종료 시각, 승리 전멸 초는 이긴 전투에서 마지막 적을 처치한 시각의 평균입니다.</li>
<li>잔여 HP는 쓰러졌을 때의 0을 포함합니다. 잔여율은 전투별 남은 HP를 최대 HP로 나눈 비율의 평균입니다. 적 HP는 살아남은 적의 체력 합계입니다.</li>
<li>상태 피해는 영웅이 적에게 준 상태이상 피해입니다. 상태 소모량은 기록되지 않습니다. 탈진 피해는 영웅이 받은 환경 피해입니다. —는 해당 기록이 없으며 괄호 안 숫자는 유효 표본 수입니다.</li>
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
