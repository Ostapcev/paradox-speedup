"""Build EU4 Country Patch with the workspace-local Zig compiler and install it."""
from __future__ import annotations

import sys
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WORKSPACE = ROOT.parent
ZIG = WORKSPACE / ".tools" / "zig-windows-x86_64-0.13.0" / "zig.exe"
BUILD = ROOT / "build"
PLUGINS = WORKSPACE / "Europa Universalis IV" / "plugins"


def main() -> None:
    BUILD.mkdir(exist_ok=True)
    if "--tests-only" in sys.argv:
        for name in ("batch_gate_tests", "opinion_tests"):
            test = BUILD / f"{name}.exe"
            subprocess.run([ZIG, "c++", "-target", "x86_64-windows-gnu", "-std=c++17", "-O2",
                            "-Wall", "-Wextra", "-Werror", "-static", "-I", ROOT / "src",
                            ROOT / "tests" / f"{name}.cpp", "-o", test], check=True)
            subprocess.run([test], check=True, timeout=30)
        return
    command = [ZIG, "c++", "-target", "x86_64-windows-gnu", "-std=c++17", "-O2", "-Wall",
               "-Wextra", "-Werror", "-shared", "-static",
               ROOT / "src" / "eu4_country_patch.cpp", ROOT / "src" / "call_patch.cpp",
               "-I", ROOT / "src", "-I", WORKSPACE / "eu4_port" / "include", "-o", BUILD / "eu4_country_patch.dll"]
    print("+", " ".join(map(str, command)), flush=True)
    subprocess.run([str(value) for value in command], check=True, cwd=WORKSPACE)
    shutil.copy2(BUILD / "eu4_country_patch.dll", PLUGINS / "eu4_country_patch.dll")
    if not (PLUGINS / "eu4_country_patch.ini").exists():
        shutil.copy2(ROOT / "eu4_country_patch.ini", PLUGINS / "eu4_country_patch.ini")
    print(f"Installed into {PLUGINS}")


if __name__ == "__main__":
    main()
