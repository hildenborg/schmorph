#!/usr/bin/env python3
"""Writes src/sintab.h: 1024 sines in 2.14 fixed point."""
import math, sys
v = [round(16384 * math.sin(2 * math.pi * i / 1024)) for i in range(1024)]
print("/* made by tools/mktab.py: sin(2 pi i / 1024) * 16384 */")
print("const s16 sintab[1024] = {")
for i in range(0, 1024, 12):
    print("    " + ", ".join(map(str, v[i:i + 12])) + ",")
print("};")
