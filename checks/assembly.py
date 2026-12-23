"""Read an assembly STEP file into named shapes placed in the instrument's coordinates.

    from assembly import load
    parts = load("light/cad/openopc_light.step")   # list of Part(name, shape)

Repeated names get #2, #3 and so on, in file order. Needs cadquery-ocp.
"""
from dataclasses import dataclass, field

from OCP.Bnd import Bnd_Box
from OCP.BRepBndLib import BRepBndLib
from OCP.BRepGProp import BRepGProp
from OCP.GProp import GProp_GProps
from OCP.IFSelect import IFSelect_RetDone
from OCP.STEPCAFControl import STEPCAFControl_Reader
from OCP.TCollection import TCollection_ExtendedString
from OCP.TDataStd import TDataStd_Name
from OCP.TDF import TDF_LabelSequence, TDF_Label
from OCP.TDocStd import TDocStd_Document
from OCP.TopAbs import TopAbs_SOLID
from OCP.TopExp import TopExp_Explorer
from OCP.TopLoc import TopLoc_Location
from OCP.XCAFDoc import XCAFDoc_DocumentTool


@dataclass
class Part:
    name: str
    shape: object
    box: tuple = field(default=None)


def bounds(shape):
    b = Bnd_Box()
    BRepBndLib.AddOptimal_s(shape, b, False, False)
    return b.Get()              # xmin ymin zmin xmax ymax zmax


def volume(shape):
    g = GProp_GProps()
    BRepGProp.VolumeProperties_s(shape, g)
    return g.Mass()


def solids(shape):
    e, out = TopExp_Explorer(shape, TopAbs_SOLID), []
    while e.More():
        out.append(e.Current())
        e.Next()
    return out


def _name(label):
    a = TDataStd_Name()
    return a.Get().ToExtString() if label.FindAttribute(TDataStd_Name.GetID_s(), a) else "?"


def load(path):
    r = STEPCAFControl_Reader()
    r.SetNameMode(True)
    if r.ReadFile(str(path)) != IFSelect_RetDone:
        raise SystemExit(f"cannot read {path}")
    doc = TDocStd_Document(TCollection_ExtendedString("doc"))
    r.Transfer(doc)
    tool = XCAFDoc_DocumentTool.ShapeTool_s(doc.Main())
    roots = TDF_LabelSequence()
    tool.GetFreeShapes(roots)
    parts, seen = [], {}
    for i in range(1, roots.Length() + 1):
        kids = TDF_LabelSequence()
        tool.GetComponents_s(roots.Value(i), kids)
        base = tool.GetLocation_s(roots.Value(i))
        for k in range(1, kids.Length() + 1):
            label = kids.Value(k)
            shape = tool.GetShape_s(label)
            if not base.IsIdentity():
                shape = shape.Moved(base)
            n = _name(label)
            seen[n] = seen.get(n, 0) + 1
            parts.append(Part(n if seen[n] == 1 else f"{n} #{seen[n]}", shape, bounds(shape)))
    return parts
