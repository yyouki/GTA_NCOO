#!/usr/bin/env python3
"""Add layout-neutral accessors to the pinned GTA:SA 2.10 ABI reference header."""

from pathlib import Path
import sys


def patch_class(source: str, class_name: str, anchor: str, addition: str) -> str:
    marker = f"class {class_name} :"
    start = source.find(marker)
    if start < 0:
        raise RuntimeError(f"Class not found: {class_name}")

    end = source.find("\n};", start)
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
    if len(sys.argv) != 2:
        raise SystemExit("usage: patch_abi_headers.py <path-to-TaskAttack.h>")

    path = Path(sys.argv[1])
    source = path.read_text(encoding="utf-8")

    changes = [
        (
            "CTaskComplexKillPedOnFootMelee",
            "    void SetShotFiredByPlayerFlag(bool bValue) { m_bShotFiredByPlayerFlag = bValue; }\n",
            "    CPed *GetTargetPed() const { return m_pTargetPed; }\n",
        ),
        (
            "CTaskComplexKillPedOnFootArmed",
            "    bool LineOfSightClearForAttack(CPed *pPed);\n",
            "    CPed *GetTargetPed() const { return m_pTargetPed; }\n",
        ),
        (
            "CTaskComplexDestroyCarArmed",
            "    void CalculateSearchPositionAndRanges(CPed *pPed);\n",
            "    CVehicle *GetTargetVehicle() const { return m_pTargetVehicle; }\n",
        ),
        (
            "CTaskComplexKillPedGroupOnFoot",
            "    virtual CTask *ControlSubTask(CPed *pPed);  // vtable 12\n",
            "    CPed *GetCurrentPed() const { return m_pCurrentPed; }\n",
        ),
    ]

    for class_name, anchor, addition in changes:
        source = patch_class(source, class_name, anchor, addition)

    path.write_text(source, encoding="utf-8")


if __name__ == "__main__":
    main()
