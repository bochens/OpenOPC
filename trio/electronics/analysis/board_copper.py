"""Which 0.5 mm cells of each copper layer hold copper. Run inside KiCad: python3 raster.py board.kicad_pcb out.json"""
import sys, json, pcbnew as k
b=k.LoadBoard(sys.argv[1]); bb=b.GetBoardEdgesBoundingBox(); S=0.5; mm=1e6
W,H=bb.GetWidth()/mm,bb.GetHeight()/mm; nx,ny=round(W/S),round(H/S); L=list(b.GetEnabledLayers().CuStack()); out={'nx':nx,'ny':ny,'cell':S,'layers':[]}
ox,oy=bb.GetX(),bb.GetY(); N=5
for l in L:
    ps=k.SHAPE_POLY_SET()
    for z in b.Zones():
        if z.IsOnLayer(l) and not z.GetIsRuleArea(): ps.Append(z.GetFilledPolysList(l))
    for t in b.GetTracks():
        if t.IsOnLayer(l): t.TransformShapeToPolygon(ps,l,0,10000,k.ERROR_INSIDE)
    for p in b.GetPads():
        if p.IsOnLayer(l): p.TransformShapeToPolygon(ps,l,0,10000,k.ERROR_INSIDE)
    ps.Simplify(); ps.BuildBBoxCaches(); c=[]
    for j in range(ny):
        for i in range(nx):
            n=0
            for a in range(2):
                for d in range(2): n+=ps.Contains(k.VECTOR2I(int(ox+(i+.25+.5*a)*S*mm),int(oy+(j+.25+.5*d)*S*mm)),-1,0,True)
            c.append(n/4)
    out['layers'].append(c); print(b.GetLayerName(l),round(sum(c)/len(c),2))
out['vias']=[[(t.GetPosition().x-ox)/mm,(t.GetPosition().y-oy)/mm,t.GetDrillValue()/mm] for t in b.GetTracks() if t.Type()==k.PCB_VIA_T]
out['holes']=[[(p.GetPosition().x-ox)/mm,(p.GetPosition().y-oy)/mm,p.GetDrillSize().x/mm] for p in b.GetPads() if p.GetAttribute()==k.PAD_ATTRIB_PTH]
out['pads']={}
for f in b.GetFootprints():
    out['pads'][f.GetReference()]=[[p.GetNumber(),(p.GetPosition().x-ox)/mm,(p.GetPosition().y-oy)/mm,p.GetSize().x/mm,p.GetSize().y/mm,1 if f.GetLayer()==k.B_Cu else 0,p.GetOrientation().AsDegrees()] for p in f.Pads()]
json.dump(out,open(sys.argv[2],'w'))
