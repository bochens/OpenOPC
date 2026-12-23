"""Is a copied circuit page wired exactly like the checked original?

Export a netlist from each board (Eeschema: File > Export > Netlist, or
`kicad-cli sch export netlist`), then for the laser page run:

    python check_block.py main-board.net laser other-board.net laser

It compares every part of the page: value, footprint, part number, whether it is
fitted, and which pins are joined. Reference numbers must be kept from the
original. Net names may differ. Joins that leave the page are listed at the end,
because what they connect to is up to you to check.
"""
import re
import sys


def parse(text):
    """Netlist text to nested lists."""
    stack = [[]]
    for quoted, word, bracket in re.findall(r'"((?:[^"\\]|\\.)*)"|([^\s()"]+)|([()])', text):
        if bracket == "(":
            stack.append([])
        elif bracket == ")":
            item = stack.pop()
            stack[-1].append(item)
        else:
            stack[-1].append(word or quoted)
    return stack[0][0]


def all_of(node, key):
    return [n for n in node if isinstance(n, list) and n and n[0] == key]


def value(node, key):
    found = all_of(node, key)
    return found[0][1] if found and len(found[0]) > 1 else ""


def page(path, name):
    """Parts of one page, and every group of joined pins that touches it."""
    with open(path, encoding="utf-8") as f:
        tree = parse(f.read())
    parts = {}
    for c in all_of(all_of(tree, "components")[0], "comp"):
        ref = value(c, "ref")
        fields = {value(p, "name"): value(p, "value") for p in all_of(c, "property")}
        if fields.get("Sheetfile", "").rsplit("/", 1)[-1] != f"{name}.kicad_sch":
            continue
        parts[ref] = (value(c, "value"), value(c, "footprint"), fields.get("MPN", ""),
                      fields.get("Tolerance", ""), "not fitted" if "dnp" in fields else "fitted")
    if not parts:
        sys.exit(f"{path} has no page called '{name}'")
    joined, leaving = {}, {}
    for n in all_of(all_of(tree, "nets")[0], "net"):
        pins = {(value(p, "ref"), value(p, "pin")) for p in all_of(n, "node")}
        inside = frozenset(p for p in pins if p[0] in parts)
        if inside:
            joined[inside] = value(n, "name")
            if inside != pins:
                leaving[inside] = value(n, "name"), sorted(f"{r}.{p}" for r, p in pins - inside)
    return parts, joined, leaving


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    (p1, j1, l1), (p2, j2, l2) = page(*sys.argv[1:3]), page(*sys.argv[3:5])
    faults = []
    for ref in sorted(p1.keys() | p2.keys()):
        if p1.get(ref) != p2.get(ref):
            faults.append(f"{ref}: {p1.get(ref, 'missing')} in the original, {p2.get(ref, 'missing')} in the copy")
    show = lambda pins: ", ".join(sorted(f"{r}.{p}" for r, p in pins))
    faults += [f"joined only in the original: {show(pins)}" for pins in j1.keys() - j2.keys()]
    faults += [f"joined only in the copy: {show(pins)}" for pins in j2.keys() - j1.keys()]
    faults += [f"{l1.get(pins, l2.get(pins))[0]} leaves the page on one board only" for pins in (l1.keys() ^ l2.keys()) & j1.keys() & j2.keys()]
    for f in faults:
        print("DIFFERENT ", f)
    print(f"\nWhere the copy's page meets the rest of its board ({len(l2)} joins):")
    for pins, (name, others) in sorted(l2.items(), key=lambda x: x[1][0]):
        print(f"  {name}: {len(others)} pins" if len(others) > 6 else f"  {name}: {', '.join(others)}")
    print(f"\n{len(p1)} parts and {len(j1)} joins compared: " + (f"{len(faults)} differences" if faults else "identical"))
    return bool(faults)


if __name__ == "__main__":
    sys.exit(main())
