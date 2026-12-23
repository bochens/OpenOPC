"""Save a table as CSV in results/ and print it."""
import csv, os, sys
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "results")


def write(name, header, rows):
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, name + ".csv"), "w", newline="") as f:
        w = csv.writer(f); w.writerow(header); w.writerows(rows)
    print("==", name); print(*header, sep="\t")
    for r in rows: print(*[f"{v:.3g}" if isinstance(v, float) else v for v in r], sep="\t")
    sys.stdout.flush()
