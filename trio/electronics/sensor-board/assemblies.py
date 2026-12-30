"""Export the four Trio sensor assemblies from the common KiCad board."""
import csv
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
# File suffix, detector, feedback resistor and capacitor, capacitor part number.
VARIANTS = (
    ("ring", "S5971", "75k", "0.8p C0G", "GJM1555C1HR80BB01D"),
    ("45", "S5971", "200k", "0.3p C0G", "GJM1555C1HR30BB01D"),
    ("90-135-tilted", "S5971", "499k", "0.3p C0G", "GJM1555C1HR30BB01D"),
    ("violet", "S12053-10", "200k", "0.3p C0G", "GJM1555C1HR30BB01D"),
)


def export(path, *args):
    subprocess.run(["kicad-cli", *args, "-o", path], cwd=HERE, check=True)
    with path.open(newline="") as f:
        return list(csv.DictReader(f))


def save(name, rows, quoting):
    with (HERE / "output" / name).open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=rows[0], quoting=quoting, lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


def variant(bom, positions, name, sensor, resistor, capacitor, part):
    bias = "R1" if sensor == "S12053-10" else "R7"
    omit = "R7" if bias == "R1" else "R1"
    parts = {row["Reference"]: row.copy() for row in bom if row["Reference"] != omit}
    parts["D1"].update({"Value": sensor, "Part number": sensor})
    parts["R2"]["Value"] = resistor
    parts["C2"].update({"Value": capacitor, "Part number": part})
    values = {ref: row["Value"] for row in parts.values() for ref in row["Reference"].split(",")}
    # J2 is a hand-wired pad, never a component placement.
    placed = [dict(row, Val=values[row["Ref"]]) for row in positions if row["Ref"] not in (omit, "J2")]
    refs = {row["Ref"] for row in placed}
    if refs != values.keys() or len(placed) != len(refs) or refs & {"R1", "R7"} != {bias}:
        raise ValueError(f"{name}: check placements and detector bias")
    save(f"sensor-board-{name}-bom.csv", list(parts.values()), csv.QUOTE_ALL)
    save(f"sensor-board-{name}-positions.csv", placed, csv.QUOTE_MINIMAL)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        bom = export(Path(tmp) / "bom.csv", "sch", "export", "bom", "sensor-board.kicad_sch",
                     "--fields", "Reference,${QUANTITY},Value,Footprint,MPN,Alternative,Tolerance,${DNP}",
                     "--labels", "Reference,Qty,Value,Footprint,Part number,Alternative,Tolerance,Not fitted",
                     "--group-by", "Value,Footprint,MPN,Tolerance", "--sort-asc", "--ref-delimiter", ",", "--exclude-dnp")
        positions = export(Path(tmp) / "positions.csv", "pcb", "export", "pos", "sensor-board.kicad_pcb",
                           "--format", "csv", "--units", "mm", "--exclude-dnp")
    for spec in VARIANTS:
        variant(bom, positions, *spec)
