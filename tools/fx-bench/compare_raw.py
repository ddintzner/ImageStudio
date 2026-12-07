# SPDX-License-Identifier: GPL-3.0-or-later
# Pixel difference between two fx_bench runs saved with FXBENCH_RAW=1:
#   python3 compare_raw.py <dir A> <dir B>
import os
import sys

a_dir, b_dir = sys.argv[1], sys.argv[2]
for name in sorted(os.listdir(a_dir)):
    if not name.endswith(".bgra"):
        continue
    a = open(os.path.join(a_dir, name), "rb").read()
    b = open(os.path.join(b_dir, name), "rb").read()
    if len(a) != len(b):
        print("%-34s size differs" % name)
        continue
    hist = [0] * 256
    worst = 0
    for x, y in zip(a, b):
        d = abs(x - y)
        hist[d] += 1
        if d > worst:
            worst = d
    changed = len(a) - hist[0]
    over4 = sum(hist[5:])
    print("%-34s max diff %3d, channels changed %.4f%%, over 4: %.4f%%" % (
        name, worst, 100.0 * changed / len(a), 100.0 * over4 / len(a)))
