import csv
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import BuildTownThemes as towns
import BuildWhiteOrbit as orbit
import TownFronts as fronts
import TownPortraits as portraits
import TownResidents as residents
import TownServices as services
import TownThemeLib as L


def district_for(key):
    return orbit.Station() if key == orbit.KEY else towns.District(key, False)


def selection(options):
    with (L.ROOT / "DataCatalogs/TOWNS.csv").open(encoding="utf-8-sig", newline="") as stream:
        tags = [row["마을 태그"] for row in csv.DictReader(stream) if row["활성 여부"] == "1"]
    keys = {district_for(key).tag: key for key in [*towns.DISTRICTS, orbit.KEY]}
    L.require(tags and len(tags) == len(set(tags)), "활성 마을 태그가 없거나 중복됩니다.")
    L.require(set(tags).issubset(keys), "마을 레시피 누락 " + str(set(tags) - set(keys)))
    active = [keys[tag] for tag in tags]
    if "TownOnly" in options:
        chosen = [key.strip() for key in options["TownOnly"].split(",")]
        L.require(set(chosen).issubset(active), "활성 마을이 아닙니다. " + str(set(chosen) - set(active)))
        active = [key for key in active if key in chosen]
    for key in active:
        path = district_for(key).t.level
        L.require(L.ASSETS.does_asset_exist(path), path + " 레벨 없음")
    return active


def process(key, apply, switches):
    # Open the existing map directly. Town.open and Town.finish rebuild generated actors and highlight lists.
    # 생성 액터와 강조 목록을 다시 쓰는 Town.open과 Town.finish를 거치지 않고 기존 맵을 직접 연다.
    district = district_for(key)
    t = district.t
    L.require(not unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages(), "저장하지 않은 레벨이 있습니다.")
    L.require(L.LEVELS.load_level(t.level), t.level + " 열기 실패")
    changed = services.install(district, apply)
    # The station's facade and collision volumes are authored together in BuildWhiteOrbit.
    # 정거장의 외관과 클릭 범위는 BuildWhiteOrbit에서 함께 제작한다.
    if "TownShopfronts" in switches and key != orbit.KEY:
        changed |= fronts.update(district, apply)
    if "TownResidents" in switches:
        changed |= residents.update(district, apply)
    if "TownPortraits" in switches or "TownResidents" in switches:
        changed |= portraits.update(district, apply)
    if apply and changed:
        t.save()
    t.report["saved"] = apply and changed
    L.write_report(key + "/Services.json", t.report)
    unreal.log(f"{t.level} 추가 대상 {t.report['services']} 외관 {t.report.get('fronts', [])} 주민 {t.report.get('residents', [])} 카메라 {t.report.get('portraits', [])} 저장 {t.report['saved']}")
    return changed


def run():
    _, switches, options = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    apply = "TownServicesApply" in switches
    keys = selection(options)
    if apply:
        dirty = {package.get_name() for package in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
        L.require(not dirty.intersection({services.SIGN, services.SURFACE}), "저장하지 않은 여관 간판 또는 재질이 있습니다.")
    changed = [key for key in keys if process(key, apply, switches)]
    unreal.log(f"마을 서비스 검사 {len(keys)}곳, 변경 대상 {len(changed)}곳, 저장 {len(changed) if apply else 0}곳")


if __name__ == "__main__":
    run()
