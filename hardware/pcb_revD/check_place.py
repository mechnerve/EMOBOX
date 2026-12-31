# list courtyard overlaps and parts outside the board after `build.py place`
import os, sys, itertools, pcbnew
B=os.environ.get('BOARD','power_board'); P=f'out_{B}/emobox.kicad_pcb'
b=pcbnew.LoadBoard(P); TO=pcbnew.ToMM
W=H=None
import importlib; sys.path.insert(0,'.'); M=importlib.import_module(B); W,H=M.BOARD_W,M.BOARD_H
boxes={}
for f in b.GetFootprints():
    r=f.GetReference()
    cy=f.GetCourtyard(pcbnew.F_CrtYd)
    if cy.OutlineCount()==0: bb=f.GetBoundingBox(False,False)
    else: bb=cy.BBox()
    boxes[r]=(TO(bb.GetX()),TO(bb.GetY()),TO(bb.GetRight()),TO(bb.GetBottom()))
    pb=[(TO(p.GetBoundingBox().GetX()),TO(p.GetBoundingBox().GetY()),TO(p.GetBoundingBox().GetRight()),TO(p.GetBoundingBox().GetBottom())) for p in f.Pads()]
    if pb:
        x0=min(q[0] for q in pb); y0=min(q[1] for q in pb); x1=max(q[2] for q in pb); y1=max(q[3] for q in pb)
        if x0<0.5 or y0<0.5 or x1>W-0.5 or y1>H-0.5: print('PADS NEAR/OUT EDGE', r, round(x0,2),round(y0,2),round(x1,2),round(y1,2))
skip=set(os.environ.get('SKIP','').split(','))
for a,c in itertools.combinations(sorted(boxes),2):
    if a in skip or c in skip: continue
    A,Cc=boxes[a],boxes[c]
    ox=min(A[2],Cc[2])-max(A[0],Cc[0]); oy=min(A[3],Cc[3])-max(A[1],Cc[1])
    if ox>0.05 and oy>0.05: print('overlap', a, c, round(ox,2), round(oy,2))
