# SPDX-License-Identifier: GPL-3.0-only
"""Correlate gpiolog.py output with marks.txt windows: which pins toggled and how often."""
import sys
log = sys.argv[1] if len(sys.argv) > 1 else "log1.txt"
marks = [l.split(None, 1) for l in open("marks.txt") if l.strip()]
marks = [(float(t), m.strip()) for t, m in marks]
ev = []
for l in open(log):
    p = l.split()
    if len(p) == 2 and not l.startswith("#"):
        try: ev.append((float(p[0]), int(p[1], 16)))
        except ValueError: pass
windows = []
for i, (t, m) in enumerate(marks):
    if m.endswith("_START"):
        name = m[:-6]
        end = next((tt for tt, mm in marks[i+1:] if mm == name + "_END"), 1e12)
        windows.append((name, t, end))
for name, t0, t1 in windows:
    prev = None
    for t, v in ev:
        if t < t0: prev = v
    if prev is None: prev = ev[0][1]
    toggles = {}
    seq = []
    for t, v in ev:
        if t0 <= t <= t1:
            d = v ^ prev
            for b in range(32):
                if d >> b & 1:
                    toggles[b] = toggles.get(b, 0) + 1
                    seq.append((t - t0, b, v >> b & 1))
            prev = v
    print(f"{name}: " + (", ".join(f"P0.{b:02d} x{c}" for b, c in sorted(toggles.items())) or "no activity"))
    if "-v" in sys.argv:
        for dt, b, lvl in seq[:80]: print(f"   +{dt:7.3f}s P0.{b:02d} -> {lvl}")
