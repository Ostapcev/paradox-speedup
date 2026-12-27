"""Rank direct children of the EU4 daily country update by sampled main-thread CPU time."""
import argparse
import csv
from collections import Counter
from pathlib import Path

from analyze_stacks import Resolver, read_stacks

DAILY = 0x1402EE280
SUBMIT = 0x1401798A0


def summarize(profile):
    rows = list(read_stacks(profile))
    counts = Counter()
    for thread, _, samples, _ in rows:
        counts[thread] += samples
    if not counts:
        raise ValueError(f"No stacks in {profile}")
    main = max(counts, key=counts.get)
    resolver = Resolver(profile)
    time, submit, hits = Counter(), Counter(), Counter()
    workers = Counter()
    total = 0
    for thread, ms, samples, frames in rows:
        stack = [resolver.resolve(frame)[1] for frame in frames]
        if thread != main:
            if 0x140432D00 in stack or 0x140432E70 in stack:
                workers["callback_ms"] += ms
                workers["samples"] += samples
                if 0x1403839B0 in stack:
                    workers["opinion_ms"] += ms
            continue
        total += ms
        if DAILY not in stack:
            continue
        tail = stack[stack.index(DAILY) + 1:]
        key = (f"{tail[0]:x}" if tail[0] else "external") if tail else "self"
        time[key] += ms
        hits[key] += samples
        if SUBMIT in tail:
            submit[key] += ms
    daily = sum(time.values())
    if not daily:
        raise ValueError(f"No daily country stacks in {profile}")
    with (profile / "daily_country.csv").open("w", newline="", encoding="utf8") as out:
        writer = csv.writer(out)
        writer.writerow(["child", "samples", "ms", "daily_pct", "main_pct", "submit_ms"])
        for key, ms in time.most_common():
            writer.writerow([key, hits[key], round(ms, 3), round(100*ms/daily, 2),
                             round(100*ms/total, 2), round(submit[key], 3)])
    print(profile, main, round(total), round(daily), sum(hits.values()), dict(workers))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profiles", type=Path, nargs="+")
    for folder in parser.parse_args().profiles:
        summarize(folder)
