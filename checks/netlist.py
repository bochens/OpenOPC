"""Read a KiCad netlist: what is joined to what, taken from the schematic itself.

    kicad-cli sch export netlist -o board.net board.kicad_sch
    python netlist.py board.net [NET or REF ...]
"""
import re
import sys


def parse(path):
    toks = re.findall(r'"(?:[^"\\]|\\.)*"|[()]|[^\s()]+', open(path, encoding="utf8").read())
    stack = [[]]
    for t in toks:
        if t == "(":
            stack.append([])
        elif t == ")":
            x = stack.pop()
            stack[-1].append(x)
        else:
            stack[-1].append(t[1:-1] if t[0] == '"' else t)
    return stack[0][0]


def kids(x, name):
    return [k for k in x if isinstance(k, list) and k and k[0] == name]


def left_empty(comp):
    """True for parts marked 'do not populate'."""
    return any((k[1][1] if isinstance(k[1], list) else k[1]).lower() == "dnp" for k in kids(comp, "property"))


def read(path):
    """(values, nets): {ref: value} and {net: [(ref, pin, function)]}, without parts left empty."""
    root = parse(path)
    one = lambda x, n: (kids(x, n) or [[n, ""]])[0][1]
    values = {one(c, "ref"): one(c, "value") for c in kids(kids(root, "components")[0], "comp")
              if not left_empty(c)}
    nets = {one(n, "name"): [(one(p, "ref"), one(p, "pin"), one(p, "pinfunction")) for p in kids(n, "node")
                            if one(p, "ref") in values]
            for n in kids(kids(root, "nets")[0], "net")}
    return values, nets


if __name__ == "__main__":
    values, nets = read(sys.argv[1])
    want = set(sys.argv[2:])
    for n, pins in nets.items():
        if not want or n in want or want & {p[0] for p in pins}:
            print(n, "  ", ", ".join(f"{r}.{p}({f})={values[r]}" for r, p, f in pins))
