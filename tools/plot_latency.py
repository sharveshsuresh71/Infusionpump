#!/usr/bin/env python3
"""Plot controller jitter and flow tracking from /tmp/latency.csv.

usage: python3 tools/plot_latency.py latency.csv [out.png]
"""
import csv
import sys

import matplotlib.pyplot as plt

src = sys.argv[1] if len(sys.argv) > 1 else "latency.csv"
out = sys.argv[2] if len(sys.argv) > 2 else "latency.png"

with open(src) as f:
    rows = list(csv.DictReader(f))

tick = [int(r["tick"]) for r in rows]
jitter = [int(r["jitter_us"]) for r in rows]
flow = [float(r["flow"]) for r in rows]
target = [float(r["target"]) for r in rows]

jsorted = sorted(jitter)
p50 = jsorted[len(jsorted) // 2]
p99 = jsorted[int(len(jsorted) * 0.99)]
print(f"ticks={len(rows)}  jitter p50={p50} us  p99={p99} us  max={jsorted[-1]} us")

fig, (ax1, ax2, ax3) = plt.subplots(3, 1, figsize=(9, 9))

ax1.plot(tick, jitter, linewidth=0.6)
ax1.set_title("Control loop wake-up jitter (us)")
ax1.set_xlabel("tick (10 ms period)")

ax2.hist(jitter, bins=60)
ax2.set_title(f"Jitter distribution: p50={p50} us, p99={p99} us")
ax2.set_xlabel("jitter (us)")

ax3.plot(tick, flow, linewidth=0.6, label="flow")
ax3.plot(tick, target, linestyle="--", label="target")
ax3.set_title("Flow tracking (ml/h)")
ax3.set_xlabel("tick")
ax3.legend()

fig.tight_layout()
fig.savefig(out, dpi=120)
print(f"saved {out}")
