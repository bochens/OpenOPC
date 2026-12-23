#!/usr/bin/env python3
"""Write core/response_table.c from the calculated pulse heights.

Usage: make_response_table.py pulse_height_table.csv > core/response_table.c

The input is light/analysis/pulse_height_table.csv. Its smoothed columns always
rise with size, which a size table needs.
"""
import csv
import sys

# No class is narrower than two sizes that the shared sizing test (checks/sizing) can tell apart 90% right.
EDGES = (0.2, 0.22, 0.24, 0.26, 0.28, 0.3, 0.33, 0.36, 0.43, 0.55, 0.67, 0.79, 0.88, 1.3, 2.2, 2.7, 3.4, 3.8, 5.1, 6.7, 10)
# In the order of particles_t in sizing.h: column, name shown in the results
TABLES = (("smoothed_nA", "polystyrene spheres, index 1.59"),
          ("smoothed_index_1.50_nA", "outdoor air, index 1.50"))

rows = list(csv.DictReader(open(sys.argv[1])))
rows = [r for i, r in enumerate(rows) if i % 2 == 0 or i == len(rows) - 1]


def number(v):
    text = "%.5g" % v
    return text + "f" if "." in text else text + ".0f"


print("/* Made by tools/make_response_table.py from light/analysis/pulse_height_table.csv.")
print(" * Pulse heights at 54 mW in the jet. Calculated, not measured. */")
print('#include "sizing.h"\n')
print("const float response_um[RESPONSE_POINTS] = {")
for r in rows:
    print("    %sf," % r["diameter_um"])
print("};")
print("_Static_assert(RESPONSE_POINTS == %d, \"RESPONSE_POINTS\");\n" % len(rows))
print("const response_t response_tables[PARTICLE_KINDS] = {")
for column, name in TABLES:
    na = [float(r[column]) for r in rows]
    assert all(a < b for a, b in zip(na, na[1:])), column + " does not always rise"
    print('    {"%s", {' % name)
    for v in na:
        print("        %s," % number(v))
    print("    }},")
print("};")
print("const float bin_edges_um[BINS + 1] = {%s};" % ", ".join("%.2ff" % e for e in EDGES))
