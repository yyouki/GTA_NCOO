#!/usr/bin/env python3
"""Add layout-neutral accessors to pinned GTA:SA Android 2.10 ABI declarations."""

from pathlib import Path
import sys


def patch_in_class(source: str, class_name: str, anchor: str, addition: str) -> str:
    marker = f"class {class_name} :"
    start = source.find(marker)
    if start < 0:
        raise RuntimeError(f"Class not found: {class_name}")

    end = source.find("\\n};", start)
    if end < 0:
        raise RuntimeError(f"Class terminator not found: {class_name}")

    block = source[start : end + 3]
    matches = block.count(anchor)
    if matches != 1:
        raise RuntimeError(
            f"Expected exactly one anchor in {class_name}, found {matches}: {anchor!r}"
        )

    block = block.replace(anchor, anchor + addition, 1)
    return source[:start] + block + source[end + 3 :]


def main() -> None:
    if len(sys.argv) != 3:
        raise SystemExit("usage: patch_abi_headers.py <TaskAttack.h> <TaskManager.h>")

    attack_path = Path(sys.argv[1])
    attack = attack_path.read_text(encoding="utf-8")

    attack_changes = [
        (
            "CTaskComplexKillPedOnFootMelee",
            "    void SetShotFiredByPlayerFlag(bool bValue) { m_bShotFiredByPlayerFlag = bValue; }\\n",
            "    CPed *GetTargetPed() const { return m_pTargetPed; }\\n",
        ),
        (
            "CTaskComplexKillPedOnFootArmed",
            "    bool LineOfSightClearForAttack(CPed *pPed);\\n",
            "    CPed *GetTargetPed() const { return m_pTargetPed; }\\n",
        ),
        (
            "CTaskComplexDestroyCarArmed",
            "    void CalculateSearchPositionAndRanges(CPed *pPed);\\n",
            "    CVehicle *GetTargetVehicle() const { return m_pTargetVehicle; }\\n",
        ),
        (
            "CTaskComplexKillPedGroupOnFoot",
            "    virtual CTask *ControlSubTask(CPed *pPed);  // vtable 12\\n",
            "    CPed *GetCurrentPed() const { return m_pCurrentPed; }\\n",
        ),
        (
            "CTaskSimpleFight",
            "    CEntity *GetTargetEntity() const;\\n",
            "    CEntity *GetTargetEntityForNCOO() const { return m_pTargetEntity; }\\n",
        ),
        (
            "CTaskSimpleUseGun",
            "    CEntity *GetTargetEntity() const;\\n",
            "    CEntity *GetTargetEntityForNCOO() const { return m_pTargetEntity; }\\n",
        ),
    ]

    for class_name, anchor, addition in attack_changes:
        attack = patch_in_class(attack, class_name, anchor, addition)

    attack_path.write_text(attack, encoding="utf-8")

    manager_path = Path(sys.argv[2])
    manager = manager_path.read_text(encoding="utf-8")
    marker = "class CTaskManager\\n{"
    start = manager.find(marker)
    if start < 0:
        raise RuntimeError("CTaskManager class definition not found")
    end = manager.find("\\n};", start)
    if end < 0:
        raise RuntimeError("CTaskManager class terminator not found")
    block = manager[start : end + 3]

    anchor = "    CTask *GetTask(const int iTaskPriority) const { return m_tasks[iTaskPriority]; }\\n"
    if block.count(anchor) != 1:
        raise RuntimeError("CTaskManager::GetTask anchor not unique")

    addition = "    CTask *GetTaskSecondaryAt(const int iType) const { return m_tasksSecondary[iType]; }\\n"
    block = block.replace(anchor, anchor + addition, 1)
    manager = manager[:start] + block + manager[end + 3 :]
    manager_path.write_text(manager, encoding="utf-8")


if __name__ == "__main__":
    main()
