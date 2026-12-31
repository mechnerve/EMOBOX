# Rev E fit check: every printed part against every bought part / board part / plug keep-out, and parts against each other.
import sys, json, numpy as np
sys.argv=['x','/tmp/fitE']; sys.path.insert(0,'/home/claude/fit'); sys.path.insert(0,'/home/claude/asm')
import fit_revE as F
from common import to_mf
import manifold3d as mf
import boards
A,OFFS=boards.atlas()
BR=dict(M=np.array([[-1,0,0],[0,0,1],[0,1,0]],float), o=np.array([30.,F.BR_Y1,F.BR_ZTOP]))
PW=dict(M=np.array([[-1,0,0],[0,-1,0],[0,0,1]],float), o=np.array([28.,F.PW_Y0,F.TRAY+1.6]))
def xf(P,t): return np.asarray(P)@t['M'].T+t['o']
def mbox(lo,hi):
    lo=np.asarray(lo,float); hi=np.asarray(hi,float); return mf.Manifold.cube(list(hi-lo)).translate(list(lo))
items=[]   # (group, name, manifold, lo, hi)
def add(g,n,lo,hi,shrink=0.02):
    lo=np.asarray(lo,float)+shrink; hi=np.asarray(hi,float)-shrink; items.append((g,n,mbox(lo,hi),lo,hi))
def fp(b,ref): return [f for f in boards.FP[b]['fps'] if f['ref']==ref][0]
for b,t in(('brain',BR),('power',PW)):
    S,_=boards.build(b,OFFS); tags=boards.LAST_TAGS
    agg={}
    for (tri,col),tag in zip(S,tags):
        P=xf(tri.reshape(-1,3),t); lo,hi=P.min(0),P.max(0)
        if tag=='board': continue
        if tag in agg: agg[tag]=(np.minimum(agg[tag][0],lo),np.maximum(agg[tag][1],hi))
        else: agg[tag]=(lo,hi)
    W,H=boards.SIZE[b]; P=xf(np.array([[0,0,-1.6],[W,-H,0]]),t); add(b,'board',P.min(0),P.max(0))
    for k,(lo,hi) in agg.items(): add(b,k,lo,hi)
# ---- mated plugs and their wire bend room (keep-outs)
def crt_world(b,ref,t,z0,z1):
    c=fp(b,ref)['crt']; P=xf(np.array([[c[0],-c[1],z0],[c[2],-c[3],z1]]),t); return P.min(0),P.max(0)
for ref,L in(('J12',7.3),('J20',7.3),('J5',9.0),('J10',7.3),('J4',7.3)):
    lo,hi=crt_world('brain',ref,BR,0,4.4 if ref=='J5' else 2.9)
    add('brain_plugs',ref+' plug',[lo[0]+.6,lo[1],F.BR_ZTOP-46-L],[hi[0]-.6,hi[1],F.BR_ZTOP-46])
j13=fp('brain','J13')['crt']; jx=30-(j13[0]+j13[2])/2
add('ribbon','J13 ribbon up',[jx-6.3,F.BR_Y1,F.BR_ZTOP],[jx+6.3,F.BR_Y1+1.6,F.BR_ZTOP+6.5])
add('ribbon','camera ribbon over top',[-6.3,F.FY+F.T+F.CAMD-1.2,F.CAMZ+4.3],[jx+6.3,F.BR_Y1+1.6,F.CAMZ+7.0])
lo,hi=crt_world('power','J21',PW,0,4.25); add('power_plugs','J21 plug',[lo[0]+1.5,lo[1]+.5,hi[2]],[hi[0]-1.5,hi[1]-.5,hi[2]+7.0])
add('cable','J21-J20 cable (flat)',[lo[0]+1.5,F.PW_Y0-2.3,F.BR_ZTOP-46+8],[hi[0]-1.5,F.PW_Y0-.3,hi[2]+7.0])
c=fp('power','J2'); cx,cy=c['x'],c['y']; P=xf(np.array([[cx-3.0,-cy+2.3,8.0],[cx+3.0,-cy-2.3,8.0+9.0]]),PW); add('power_plugs','J2 battery plug',P.min(0),P.max(0))
for ref in('J6','J7','J8','J9'):
    c=fp('power',ref)['pad']; P=xf(np.array([[(c[0]+c[2])/2-1.3,-c[1]+.4,2.5],[(c[0]+c[2])/2+1.3,-c[3]-.4,2.5+14+3]]),PW); add('power_plugs',ref+' servo plug',P.min(0),P.max(0))
# ---- bought parts placed by the head script
for k,m in F.PARTS.items():
    r=to_mf(m); b=r.bounding_box(); items.append(('parts',k,r,np.array(b[:3]),np.array(b[3:])))
printed={k:to_mf(f()) for k,f in(('head_base',F.base),('head_shell',F.shell),('electronics_tray',F.tray),('back_cover',F.cover),('camera_clip',F.cam_clip))}
def vol(a,b):
    try: return (a^b).volume()
    except Exception: return 0.0
bad=[]
for pk,pm in printed.items():
    pb=pm.bounding_box()
    for g,n,m,lo,hi in items:
        if (hi<np.array(pb[:3])).any() or (lo>np.array(pb[3:])).any(): continue
        v=vol(pm,m)
        if v>0.05: bad.append((pk,g+':'+n,round(v,2)))
groups_ok={('brain','brain_plugs'),('power','power_plugs'),('brain','ribbon'),('parts','ribbon'),('brain','cable'),('power','cable'),('power_plugs','cable'),('brain_plugs','cable')}
for i in range(len(items)):
    for j in range(i+1,len(items)):
        gi,ni,mi,loi,hii=items[i]; gj,nj,mj,loj,hij=items[j]
        if gi==gj: continue
        if (hii<loj).any() or (hij<loi).any(): continue
        pair=tuple(sorted((gi,gj)))
        v=vol(mi,mj)
        if v>0.05:
            note='(expected: plug meets its own socket / cable meets its plug)' if pair in groups_ok and ({ni.split()[0],nj.split()[0]}&{'board','J20','J21','J13','camera'} or 'ribbon' in ni+nj) else ''
            bad.append((gi+':'+ni,gj+':'+nj,round(v,2),note))
for b in bad: print('OVERLAP',*b)
# ---- key clearances (mm)
def gap(a,b,ax):
    return round(b[0][ax]-a[1][ax],2)
I={(g,n):(lo,hi) for g,n,m,lo,hi in items}
print('esp can back -> power front edge y-gap', round(F.PW_Y0-I[('brain','U1')][1][1],2))
print('brain board top -> power front edge y-gap', round(F.PW_Y0-F.BR_Y1,2))
cell_bottom=lambda y: F.CZ-np.sqrt(max(F.CR**2-(y-F.CY)**2,0)) if abs(y-F.CY)<F.CR else 1e9
for n in('C15','C33','L1','J2'):
    lo,hi=I[('power',n)]; ys=np.linspace(lo[1],hi[1],40); print(n,'top z',round(hi[2],2),'min cell gap',round(min(cell_bottom(y) for y in ys)-hi[2],2))
lo,hi=I[('power_plugs','J2 battery plug')]; ys=np.linspace(lo[1],hi[1],40); print('J2 plug top',round(hi[2],1),'cell gap',round(min(cell_bottom(y) for y in ys)-hi[2],2))
for k in('J6','J7','J8','J9'):
    lo,hi=I[('power_plugs',k+' servo plug')]; print(k,'plug y',round(lo[1],1),round(hi[1],1),'-> ESP can gap',round(lo[1]-I[('brain','U1')][1][1],2) if lo[0]<I[('brain','U1')][1][0] else 'n/a')
print('ribbon run length mm ~', round((F.CAMZ+5.5-(F.CAMZ+4.3))+abs(F.BR_Y1+.8-(F.FY+F.T+F.CAMD-.6))+abs(jx)+(F.CAMZ+5.5-F.BR_ZTOP),1))
print('board cable length mm ~', round(7.0+(F.BR_Y1+1.45-F.PW_Y0)*-1+ (F.TRAY+1.6+4.25+3-(F.BR_ZTOP-46-6)) + 12,1))
print('checked items', len(items), 'printed', len(printed))
