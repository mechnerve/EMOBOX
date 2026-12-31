import numpy as np
from skimage.measure import marching_cubes
from csg import Manifold as M
def box(x0,x1,y0,y1,z0,z1): return M.cube([x1-x0,y1-y0,z1-z0]).translate([x0,y0,z0])
def cyl(r,z0,z1,x=0,y=0): return M.cylinder(z1-z0,r).translate([x,y,z0])
def cyl_x(r,x0,x1,y=0,z=0): return M.cylinder(x1-x0,r).rotate([0,90,0]).translate([x0,y,z])
def cyl_y(r,y0,y1,x=0,z=0): return M.cylinder(y1-y0,r).rotate([-90,0,0]).translate([x,y0,z])
def slot_z(r,z0,z1,p,q): return M.batch_hull([cyl(r,z0,z1,*p),cyl(r,z0,z1,*q)])
def cbox(cx,cy,cz,w,d,h,c):
    return M.batch_hull([box(cx-w/2+a,cx+w/2-a,cy-d/2+b,cy+d/2-b,cz-h/2+e,cz+h/2-e) for a,b,e in((c,c,0),(0,c,c),(c,0,c))])
def mesh(m,r=.45):
    lo,hi=m.bounds(); ax=[np.arange(l-1.013,h+1.4,r) for l,h in zip(lo,hi)]
    v,f,_,_=marching_cubes(m.sdf(ax),0.0,spacing=(r,r,r),gradient_direction='ascent')
    return v+[a[0] for a in ax],f
def watertight(f):
    e=np.sort(np.vstack([f[:,[0,1]],f[:,[1,2]],f[:,[2,0]]]),axis=1); _,c=np.unique(e,axis=0,return_counts=True); return bool((c==2).all())
def save(path,t):
    n=np.cross(t[:,1]-t[:,0],t[:,2]-t[:,0])
    if np.einsum('ij,ij->i',t[:,0]-t.reshape(-1,3).mean(0),n).sum()<0: t=t[:,::-1]; n=-n
    n/=np.linalg.norm(n,axis=1)[:,None]+1e-12
    a=np.zeros(len(t),dtype=[('n','<f4',3),('v','<f4',(3,3)),('a','<u2')]); a['n']=n; a['v']=t
    open(path,'wb').write(b'\0'*80+np.uint32(len(t)).tobytes()+a.tobytes())
def load(p): return np.frombuffer(open(p,'rb').read()[84:],dtype=[('n','<f4',3),('v','<f4',(3,3)),('a','<u2')])['v'].astype(float)
def volume(t): return float(np.einsum('ij,ij->i',t[:,0],np.cross(t[:,1],t[:,2])).sum()/6)
def orient(k,v):
    o=v.copy()
    if k=='head_shell': o=o[:,[0,2,1]]*[1,-1,1]
    if k=='back_cover': o=o[:,[0,2,1]]*[1,-1,-1]          # outside face on the bed
    return o-[(o[:,0].max()+o[:,0].min())/2,(o[:,1].max()+o[:,1].min())/2,o[:,2].min()]

# ---- exact meshing with the manifold3d library (true flats, sharp edges) ----
import manifold3d as _mf
def _align(ax):
    ax=np.asarray(ax,float); ax/=np.linalg.norm(ax); z=np.array([0,0,1.])
    v=np.cross(z,ax); c=float(z@ax)
    if np.linalg.norm(v)<1e-9: return np.eye(3) if c>0 else np.diag([1,-1,-1])
    vx=np.array([[0,-v[2],v[1]],[v[2],0,-v[0]],[-v[1],v[0],0]])
    return np.eye(3)+vx+vx@vx*(1/(1+c))
def to_mf(m):
    if m.k=='hull': return _mf.Manifold.hull_points(np.asarray(m.a[0],float))
    if m.k=='cyl':
        c,ax,h,r,r2,seg=m.a; R=_align(ax)
        M_=np.hstack([R,np.asarray(c,float).reshape(3,1)])
        return _mf.Manifold.cylinder(float(h),float(r),float(r2),128).transform(M_)
    a,b=to_mf(m.a[0]),to_mf(m.a[1])
    return a+b if m.k=='u' else (a-b if m.k=='d' else a^b)
def exact(m):
    r=to_mf(m); assert r.status()==_mf.Error.NoError; me=r.to_mesh()
    v=np.array(me.vert_properties)[:,:3].astype(float); f=np.array(me.tri_verts).astype(np.int64)
    return v,f,r
