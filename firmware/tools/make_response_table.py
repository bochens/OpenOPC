#!/usr/bin/env python3
"""Write core/response_table.c from the calculated pulse heights.

Usage: make_response_table.py pulse_height_table.csv > core/response_table.c

The input is light/analysis/pulse_height_table.csv. Its smoothed_nA column always
rises with size, which a size table needs.
"""
import csv
import sys

EDGES = (0.3, 0.4, 0.55, 0.75, 1.0, 1.5, 2.5, 3.5, 5, 7, 10)

rows = [(float(r["diameter_um"]), float(r["smoothed_nA"]))
        for r in csv.DictReader(open(sys.argv[1]))]
rows = [r for i, r in enumerate(rows) if i % 2 == 0 or i == len(rows) - 1]
assert all(a[0] < b[0] and a[1] < b[1] for a, b in zip(rows, rows[1:]))

print("/* Made by tools/make_response_table.py from light/analysis/pulse_height_table.csv.")
print(" * Calibration spheres, index 1.59, 54 mW at the jet. Calculated, not measured. */")
print('#include "sizing.h"\n')
print("const response_point_t response_table[] = {")
for d, i in rows:
    print("    {%.4ff, %.5gf}," % (d, i) if "." in "%.5g" % i else "    {%.4ff, %.1ff}," % (d, i))
print("};")
print("const int response_points = sizeof response_table / sizeof response_table[0];")
print("const float bin_edges_um[BINS + 1] = {%s};" % ", ".join("%.2ff" % e for e in EDGES))
