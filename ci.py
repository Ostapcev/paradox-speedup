#!/usr/bin/env python3
"""Build every plugin and run the unit tests: the same on GitHub Actions and locally.

    python ci.py            build, then test
    python ci.py --build    only compile
    python ci.py --eu4       restrict the run to EU4
    python ci.py --test     only the tests (they build what they need)

Nothing here needs a game. The EU4 build scripts copy their DLLs into
"Europa Universalis IV/plugins/" next to the repository, so locally the script
also updates the plugins in that folder; when it does not exist (on CI) it is
created empty.
"""
from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

WORKSPACE = Path(__file__).resolve().parent
ZIG = WORKSPACE / ".tools" / "zig-windows-x86_64-0.13.0" / "zig.exe"

# Their build.py runs the unit tests; --tests-only stops it before the check
# against the game's exe and the copying into dist/.
EU4_TESTED = ("eu4_knowledge_patch", "eu4_trigger_patch", "eu4_modifier_patch", "eu4_speed_patch")
EU4_INSTALLING = ("eu4_ai_serial",)  # the rest is found by the eu4_*_patch folders
HOI4 = ("hoi4_loader", "hoi4_alloc_patch", "hoi4_bench_helper", "hoi4_load_patch",
        "hoi4_render_patch", "hoi4_supply_patch", "hoi4_tick_patch")
STELLARIS_TESTED = ("stellaris_path_patch",)


def run(*command: object) -> None:
    print("+", " ".join(str(value) for value in command), flush=True)
    subprocess.run([str(value) for value in command], check=True, cwd=str(WORKSPACE))


def script(name: str) -> Path:
    return WORKSPACE / name / "tools" / "build.py"


def eu4_installing() -> list[str]:
    found = [path.name for path in sorted(WORKSPACE.glob("eu4_*_patch")) if script(path.name).exists()]
    return list(EU4_INSTALLING) + [name for name in found if name not in EU4_TESTED]


def stellaris_plugins() -> list[str]:
    return [path.name for path in sorted(WORKSPACE.glob("stellaris_*_patch")) if (path / "src").is_dir()]


def build(eu4_only: bool = False) -> None:
    if not ZIG.exists():
        raise SystemExit(f"Zig 0.13.0 not found: {ZIG}")
    # the EU4 build scripts copy their DLLs here
    (WORKSPACE / "Europa Universalis IV" / "plugins").mkdir(parents=True, exist_ok=True)
    for name in eu4_installing():
        run(sys.executable, script(name))
    for name in EU4_TESTED:
        run(sys.executable, script(name), "--tests-only")
    if eu4_only:
        return
    for name in HOI4:
        run(sys.executable, script(name))
    run(sys.executable, script("stellaris_loader"))
    for name in stellaris_plugins():
        run(sys.executable, WORKSPACE / "stellaris_common" / "build_plugin.py", name)


def test(eu4_only: bool = False) -> None:
    run(sys.executable, WORKSPACE / "eu4_bench/tests/test_bench.py")
    run(sys.executable, script("eu4_country_patch"), "--tests-only")
    for name in EU4_TESTED:
        run(sys.executable, script(name), "--tests-only")
    if eu4_only:
        return
    for name in STELLARIS_TESTED:
        run(sys.executable, WORKSPACE / "stellaris_common" / "build_plugin.py", name, "--test")
    run(sys.executable, script("stellaris_loader"), "--test")


def main() -> None:
    if not ZIG.exists():
        raise SystemExit(f"Zig 0.13.0 not found: {ZIG}")
    os.environ["ZIG"] = str(ZIG)  # for the scripts that read it
    arguments = sys.argv[1:]
    eu4_only = "--eu4" in arguments
    if "--build" in arguments:
        build(eu4_only)
    elif "--test" in arguments:
        test(eu4_only)
    else:
        build(eu4_only)
        test(eu4_only)
    print("CI OK")


if __name__ == "__main__":
    main()
