"""Проверки bench.py без запуска игры: ini-правки на копиях, разбор tsv, сравнение прогонов.

Запуск: python eu4_bench/tests/test_bench.py
"""
from __future__ import annotations

import io
import json
import sys
import tempfile
from contextlib import redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import bench  # noqa: E402

DAYS_IN_MONTH = [31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31]


def dates(start_year: int, count: int):
    year, month, day = start_year, 1, 1
    for _ in range(count):
        yield year, month, day
        day += 1
        if day > DAYS_IN_MONTH[month - 1]:
            day, month = 1, month + 1
            if month > 12:
                month, year = 1, year + 1


def write_tsv(path: Path, base_ms: float, count: int) -> None:
    lines = ["Game Date \tTime Unit \tSeconds\n"]
    for index, (y, m, d) in enumerate(dates(1659, count)):
        ms = base_ms * (3.0 if d == 2 else 1.0) * (1.0 + 0.05 * ((index * 7919) % 11 - 5) / 5)
        if index == 100:
            ms = 60_000.0  # пауза
        if index == 200:
            ms = base_ms * 40  # автосохранение
        lines.append(f"{y}.{m}.{d}\tMicro\t0.000100\n")
        lines.append(f"{y}.{m}.{d}\tDay\t{ms / 1000:.6f}\n")
        if d == 1:
            lines.append(f"{y}.{m}.{d}\tMonth\t{ms * 30 / 1000:.6f}\n")
    path.write_text("".join(lines), encoding="utf-8")


def check(condition: bool, message: str) -> None:
    if not condition:
        raise SystemExit("FAIL: " + message)


def test_ini(tmp: Path) -> None:
    plugins = tmp / "plugins"
    plugins.mkdir()
    for ini in {value[0] for value in bench.PLUGIN_KEYS.values()}:
        (plugins / ini).write_text("; keep comment\n", encoding="utf-8")
        (plugins / ini).with_suffix(".dll").write_bytes(b"")
    original = {ini.name: ini.read_text(encoding="utf-8") for ini in plugins.glob("*.ini")}
    bench.PLUGINS, bench.STATE = plugins, tmp / "state"
    bench.apply_modes(bench.PRESETS["all"])
    modes = bench.read_modes()
    check(all(modes[k] == v for k, v in bench.PRESETS["all"].items()), f"режимы после apply: {modes}")
    knowledge = (plugins / "eu4_knowledge_patch.ini").read_text(encoding="utf-8")
    check(knowledge.count("; keep comment") == 1, "комментарии ini должны сохраниться")
    bench.apply_modes({"opinion": "1", "strategy": "3", "reladdr": "1"})
    bench.apply_modes(bench.PRESETS["vanilla"])
    check(bench.read_modes()["strategy"] == "0", "vanilla: strategy")
    check(bench.read_modes()["reladdr"] == "0", "vanilla: reladdr")
    check(bench.read_modes()["opinion"] == "0", "vanilla: opinion")
    modes = bench.read_modes()
    for key in "merc hist colony reforms cb relguard relpf pmpf save savewrite pipe saveformat flagscan det".split():
        check(modes[key] == "off", f"vanilla: {key}")
    bench.apply_modes({"savewrite": "on", "save": "off"})
    check(bench.read_modes()["savewrite"] == "on" and bench.read_modes()["save"] == "off", "save keys")
    log = plugins / "eu4_country_patch.log"
    log.write_bytes(b"REFUSED\n")
    offset = {log.name: log.stat().st_size}
    with log.open("ab") as stream:
        stream.write(b"initialized\nmerge refused=0 mismatches=0\n")
    check(bench.log_status(offset)[log.name] == "initialized", "ignore old errors")
    check(bench.log_status(offset, {"opinion": "1"})[log.name] == "opinion unverified", "no batch")
    with log.open("ab") as stream:
        stream.write(b"opinion_serial first batch size=1380\n")
    check(bench.log_status(offset, {"opinion": "1"})[log.name] == "initialized", "batch ran")
    with log.open("ab") as stream:
        stream.write(b"strategy site=191b3d first batch size=516\n")
    check(bench.log_status(offset, {"strategy": "1"})[log.name] == "initialized", "loop A")
    check(bench.log_status(offset, {"reladdr": "1"})[log.name] == "relation address unverified", "missing reladdr")
    with log.open("ab") as stream:
        stream.write(b"relation_address installed (experimental)\n")
    check(bench.log_status(offset, {"reladdr": "1"})[log.name] == "initialized", "reladdr installed")
    check(bench.log_status(offset, {"strategy": "3"})[log.name] == "strategy unverified", "missing B")
    with log.open("ab") as stream:
        stream.write(b"strategy site=19200d first batch size=4942\n")
    check(bench.log_status(offset, {"strategy": "3"})[log.name] == "initialized", "both loops")
    with log.open("ab") as stream:
        stream.write(b"strategy site=19200d fallback\n")
    check(bench.log_status(offset, {"strategy": "2"})[log.name] == "strategy fallback", "fallback B")
    log.write_bytes(b"REFUSED: test\ninitialized\n")
    check(bench.log_status({log.name: 0})[log.name] == "refused/partial", "partial installation")
    log.write_bytes(b"initialized\nparallel_mismatches=1\n")
    check(bench.log_status({log.name: 0})[log.name] == "mismatch", "shadow mismatch")
    log.write_bytes(b"format=on installed\nparallel write disabled by configuration\n")
    check(bench.log_status({log.name: 0})[log.name] == "initialized", "partial save features")
    for settings in ({"ai": "timing", "memo": "on", "speed": "profile"}, {"cbatch": "0"}):
        try:
            bench.apply_modes(settings)
        except SystemExit:
            pass
        else:
            raise AssertionError(settings)
    bench.restore_modes()
    restored = {ini.name: ini.read_text(encoding="utf-8") for ini in plugins.glob("*.ini")}
    check(restored == original, "restore должен вернуть ini байт в байт")
    check(bench.ini_set("[a]\nx=1\n", "b", "y", "2").endswith("[b]\ny=2\n"), "новая секция")
    check(bench.ini_set("[a]\nx=1\n[b]\n", "a", "z", "3") == "[a]\nx=1\nz=3\n[b]\n", "новый параметр в секции")
    print("PASS ini")


def test_parse_and_compare(tmp: Path) -> None:
    base, fast = tmp / "base.tsv", tmp / "fast.tsv"
    write_tsv(base, 100.0, 730)
    write_tsv(fast, 90.0, 730)
    check(bench.parse_date("03_11_1446") == bench.parse_date("1446_11_03") == (1446, 11, 3), "date order")
    reversed_dates = tmp / "dmy.tsv"
    reversed_dates.write_text("02_01_1446\tDay\t0.600\n03_01_1446\tDay\t0.100\n", encoding="utf-8")
    localized = bench.summarize(reversed_dates, 0, None, 15000.0)
    check(localized["month_start_mean_ms"] == 600 and localized["other_day_mean_ms"] == 100,
          "месячные тики в формате DD_MM_YYYY")
    summary = bench.summarize(base, 30, None, 15000.0)
    check(summary["days"] == 699, f"дней {summary['days']}")  # 730 − 30 разгон − 1 пауза
    check(summary["paused_days_dropped"] == 1, "пауза должна отброситься")
    check(len(summary["spikes"]) == 1 and summary["spikes"][0][0] == "1659.7.20", f"выброс {summary['spikes']}")
    check(abs(summary["median_ms"] - 100.0) < 6, f"медиана {summary['median_ms']}")
    check(summary["month_start_mean_ms"] > 2.5 * summary["other_day_mean_ms"], "1-е числа дороже")
    results = tmp / "results"
    results.mkdir()
    bench.RESULTS = results
    for label, path in (("base", base), ("fast", fast)):
        data = bench.summarize(path, 30, None, 15000.0)
        data["label"] = label
        (results / f"{label}_1.json").write_text(json.dumps(data), encoding="utf-8")
    buffer = io.StringIO()
    with redirect_stdout(buffer):
        bench.command_compare(type("A", (), {"base": "base", "other": "fast"})())
    text = buffer.getvalue()
    check("-10.0%" in text, "ожидалось −10.0%:\n" + text)
    check("×1.111" in text, "ожидалось ×1.111:\n" + text)
    print("PASS parse/compare")
    print(text)


def main() -> None:
    if not sys.stdout.isatty():
        sys.stdout.reconfigure(encoding="utf-8")
    with tempfile.TemporaryDirectory() as name:
        tmp = Path(name)
        test_ini(tmp)
        test_parse_and_compare(tmp)
    print("ALL PASS")


if __name__ == "__main__":
    main()
