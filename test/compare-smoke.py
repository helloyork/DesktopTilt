"""Compare two complete normal Windows smoke runs (same desktop, display, settings and fixture).
Usage: python test/compare-smoke.py baseline.csv candidate.csv
Does not execute or install DesktopTilt. Missing counters stay unknown.
"""
import csv
import math
import statistics
import sys
from pathlib import Path


def value(row, key):
    try:
        n = float(row.get(key, ""))
        return n if math.isfinite(n) and n >= 0 else None
    except (TypeError, ValueError):
        return None


def median(rows, key):
    values = [value(r,key) for r in rows]
    values = [v for v in values if v is not None]
    return statistics.median(values) if values else None


def p95(rows, key):
    values = sorted(v for r in rows if (v := value(r,key)) is not None)
    return values[math.ceil(.95 * len(values))-1] if values else None


def diff(first, last, key):
    a, b = value(first,key), value(last,key)
    return b-a if a is not None and b is not None else None


def summarize(rows):
    if any("RunCompleted" in r and r["RunCompleted"].lower() != "true" for r in rows):
        raise ValueError("Smoke run did not complete successfully")
    phases = {phase: [r for r in rows if r["Phase"] == phase] for phase in ("IdleStart","IdleEnd","Open","Hidden")}
    start,end,opens,hides = (phases[k] for k in ("IdleStart","IdleEnd","Open","Hidden"))
    if len(start) != 1 or len(end) != 1 or not opens or not hides:
        raise ValueError("Incomplete smoke data: missing idle/open/hide phases")
    expected = list(range(1,len(opens)+1))
    if [int(r["Cycle"]) for r in opens] != expected or [int(r["Cycle"]) for r in hides] != expected:
        raise ValueError("Incomplete or duplicated cycle numbers")
    elapsed = diff(start[0],end[0],"ElapsedSeconds")
    cpu = diff(start[0],end[0],"MainCPUSeconds")
    idle_cpu = 100*cpu/elapsed if elapsed and elapsed>0 and cpu is not None and cpu>=0 else None
    helper_cpu = None
    if start[0].get("HelperPids") and start[0].get("HelperPids") == end[0].get("HelperPids"):
        n = diff(start[0],end[0],"HelperCPUSeconds")
        if n is not None and n>=0 and elapsed and elapsed>0:
            helper_cpu = 100*n/elapsed
    elif start[0].get("HelperCount") == end[0].get("HelperCount") == "0":
        helper_cpu = 0.0
    return len(opens), {
        "Idle main CPU (% of one logical core)":idle_cpu,
        "Idle helper CPU (% of one core; same PIDs only)":helper_cpu,
        "Open command-to-visible median ms":median(opens,"ToggleMs"),
        "Open command-to-visible p95 ms":p95(opens,"ToggleMs"),
        "Hide command-to-hidden median ms":median(hides,"ToggleMs"),
        "Hide command-to-hidden p95 ms":p95(hides,"ToggleMs"),
        "Open main private median MiB":median(opens,"MainPrivateMiB"),
        "Hidden main private median MiB":median(hides,"MainPrivateMiB"),
        "Open helper private median MiB":median(opens,"HelperPrivateMiB"),
        "Hidden helper private median MiB":median(hides,"HelperPrivateMiB"),
        "Open owned dedicated GPU median MiB":median(opens,"OwnedDedicatedGPUMiB"),
        "Hidden owned dedicated GPU median MiB":median(hides,"OwnedDedicatedGPUMiB"),
        "Main handle count growth (last-first hidden)":diff(hides[0],hides[-1],"Handles"),
        "Main private growth MiB (last-first hidden)":diff(hides[0],hides[-1],"MainPrivateMiB"),
    }


def read(path):
    with Path(path).open(encoding="utf-8-sig",newline="") as f:
        return summarize(list(csv.DictReader(f)))


def main():
    n,a=read(sys.argv[1]);m,b=read(sys.argv[2])
    if n!=m:
        raise ValueError("Different cycle counts: rerun under identical conditions")
    print(f"{n} cycles in each file; verify identical test conditions. Timing includes toggle process and polling, not animation completion or FPS.")
    print(f'{"Metric":56} {"Baseline":>10} {"Candidate":>10} {"Delta":>10}')
    fmt=lambda v: "unknown" if v is None else f"{v:.2f}"
    for k in a:
        x,y=a[k],b[k]
        print(f"{k:56} {fmt(x):>10} {fmt(y):>10} {fmt(None if x is None or y is None else y-x):>10}")


if __name__=="__main__":
    if len(sys.argv)!=3: sys.exit(__doc__)
    try: main()
    except (ValueError,KeyError,OSError) as e: sys.exit(f"Invalid report: {e}")
