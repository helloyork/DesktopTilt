"""Synthetic data test of analyzer only; not a Windows runtime measurement."""
from importlib.machinery import SourceFileLoader
from pathlib import Path
mod=SourceFileLoader("compare_smoke",str(Path(__file__).with_name("compare-smoke.py"))).load_module()
rows=[dict(Phase="IdleStart",Cycle="0",ElapsedSeconds="10",MainCPUSeconds="1",HelperPids="11",HelperCPUSeconds=".5"),
      dict(Phase="IdleEnd",Cycle="0",ElapsedSeconds="20",MainCPUSeconds="1.5",HelperPids="11",HelperCPUSeconds=".6")]
for i in range(1,5):
    rows += [dict(Phase="Open",Cycle=str(i),ToggleMs=str(10*i),MainPrivateMiB="400"),
             dict(Phase="Hidden",Cycle=str(i),ToggleMs=str(20*i),MainPrivateMiB=str(200+i),Handles=str(100+i))]
n,s=mod.summarize(rows)
assert n==4 and s["Idle main CPU (% of one logical core)"]==5
assert abs(s["Idle helper CPU (% of one core; same PIDs only)"]-1)<1e-9
assert s["Open command-to-visible median ms"]==25 and s["Open command-to-visible p95 ms"]==40
assert s["Open owned dedicated GPU median MiB"] is None
assert s["Main handle count growth (last-first hidden)"]==3
assert s["Main private growth MiB (last-first hidden)"]==3
rows[1]["HelperPids"]="22"
assert mod.summarize(rows)[1]["Idle helper CPU (% of one core; same PIDs only)"] is None
try:
    mod.summarize(rows[:-1])
    raise AssertionError("Incomplete report accepted")
except ValueError: pass
print("PASS: A/B analyzer test, latency percentiles, missing GPU counters, idle CPU, process identity and incomplete report.")
