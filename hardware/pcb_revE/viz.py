import os, sys, pcbnew, importlib
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
B=os.environ.get('BOARD','power_board'); sys.path.insert(0,'.'); M=importlib.import_module(B)
b=pcbnew.LoadBoard(f'out_{B}/emobox.kicad_pcb'); TO=pcbnew.ToMM
fig,ax=plt.subplots(figsize=(M.BOARD_W/4,M.BOARD_H/4),dpi=110)
ax.add_patch(plt.Rectangle((0,0),M.BOARD_W,M.BOARD_H,fill=False,lw=1.5))
for f in b.GetFootprints():
    cy=f.GetCourtyard(pcbnew.F_CrtYd); bb=cy.BBox() if cy.OutlineCount() else f.GetBoundingBox(False,False)
    x,y,w,h=TO(bb.GetX()),TO(bb.GetY()),TO(bb.GetWidth()),TO(bb.GetHeight())
    ax.add_patch(plt.Rectangle((x,y),w,h,fill=True,alpha=.15,lw=.6,ec='k'))
    for p in f.Pads():
        pb=p.GetBoundingBox(); ax.add_patch(plt.Rectangle((TO(pb.GetX()),TO(pb.GetY())),TO(pb.GetWidth()),TO(pb.GetHeight()),color='#c80' if p.GetNetname() else '#888',lw=0))
    ax.text(x+w/2,y+h/2,f.GetReference(),ha='center',va='center',fontsize=6)
ax.set_xlim(-8 if B=='brain_board' else -1,M.BOARD_W+1); ax.set_ylim(M.BOARD_H+1,-8 if B=='brain_board' else -1); ax.set_aspect('equal'); ax.grid(alpha=.3)
plt.tight_layout(); plt.savefig(f'/tmp/{B}_place.png')
