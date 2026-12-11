"""Add Skill.Attack.Melee/Magic tags to skill DataAssets. 스킬 DataAsset에 근접·마법 공격 분류 태그를 추가합니다."""

import sys
import unreal

# Read the dry-run flag from the editor command line like the other tools, and from script arguments for compatibility.
# 다른 도구처럼 에디터 명령줄에서 드라이런 옵션을 읽고, 호환을 위해 스크립트 인수도 확인합니다.
dry_run = "-SkillAttackTagDryRun" in unreal.SystemLibrary.get_command_line() or "-SkillAttackTagDryRun" in sys.argv
result = unreal.SkillAttackTagLibrary.tag_skill_attack_categories(not dry_run)
# Python returns the out report alone or with the success flag depending on the binding.
# 바인딩에 따라 출력 보고서만 또는 성공 여부와 함께 반환합니다.
ok, report = result if isinstance(result, tuple) else (True, result)
unreal.log(("SKILL_ATTACK_TAGS_OK " if ok else "SKILL_ATTACK_TAGS_FAILED ") + str(report))
# Fail the commandlet so automation can detect a tagging or save failure.
# 태그 추가나 저장 실패를 자동화가 감지하도록 명령을 실패시킵니다.
if not ok:
    raise RuntimeError("SKILL_ATTACK_TAGS_FAILED " + str(report))
