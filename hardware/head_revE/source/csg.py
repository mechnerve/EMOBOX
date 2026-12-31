import numpy as np
from scipy.spatial import ConvexHull
class Manifold:
    def __init__(s,k,*a): s.k,s.a=k,a
    @staticmethod
    def cube(d):
        x,y,z=d; return Manifold('hull',np.array([[i,j,k] for i in(0,x) for j in(0,y) for k in(0,z)],float))
    @staticmethod
    def cylinder(h,r,r2=None,seg=96):
        if r2 is None or r2<0: r2=r
        return Manifold('cyl',np.zeros(3),np.array([0,0,1.]),h,r,r2,seg)
    def verts(s):
        if s.k=='hull': return s.a[0]
        c,ax,h,r,r2,n=s.a
        u=np.cross(ax,[1,0,0] if abs(ax[0])<.9 else [0,1,0]); u/=np.linalg.norm(u); v=np.cross(ax,u)
        t=np.linspace(0,2*np.pi,int(n),endpoint=False)
        ring=np.outer(np.cos(t),u)+np.outer(np.sin(t),v)
        return np.vstack([c+ring*r,c+ax*h+ring*r2])
    @staticmethod
    def batch_hull(l): return Manifold('hull',np.vstack([m.verts() for m in l]))
    def _map(s,R,t):
        if s.k=='hull': return Manifold('hull',s.a[0]@R.T+t)
        if s.k=='cyl': c,ax,*r=s.a; return Manifold('cyl',R@c+t,R@ax,*r)
        return Manifold(s.k,s.a[0]._map(R,t),s.a[1]._map(R,t))
    def translate(s,t): return s._map(np.eye(3),np.array(t,float))
    def rotate(s,d):
        R=np.eye(3)
        for i,a in enumerate(np.radians(d)):
            c,n=np.cos(a),np.sin(a); m=np.eye(3); j,k=[(1,2),(2,0),(0,1)][i]
            m[j,j]=m[k,k]=c; m[j,k]=-n; m[k,j]=n; R=m@R
        return s._map(R,np.zeros(3))
    def __add__(s,o): return Manifold('u',s,o)
    def __sub__(s,o): return Manifold('d',s,o)
    def __xor__(s,o): return Manifold('i',s,o)
    def bounds(s):
        if s.k in('hull','cyl'): v=s.verts(); return v.min(0),v.max(0)
        a,b=s.a[0].bounds(),s.a[1].bounds()
        if s.k=='u': return np.minimum(a[0],b[0]),np.maximum(a[1],b[1])
        if s.k=='i': return np.maximum(a[0],b[0]),np.minimum(a[1],b[1])
        return a
    def sdf(s,ax):
        sh=tuple(len(a) for a in ax)
        if s.k=='u': return np.minimum(s.a[0].sdf(ax),s.a[1].sdf(ax))
        if s.k=='i': return np.maximum(s.a[0].sdf(ax),s.a[1].sdf(ax))
        if s.k=='d': return np.maximum(s.a[0].sdf(ax),-s.a[1].sdf(ax))
        out=np.full(sh,1.5,np.float32); lo,hi=s.bounds()
        sl=[slice(np.searchsorted(a,l-1.5),np.searchsorted(a,h+1.5)) for a,l,h in zip(ax,lo,hi)]
        sub=[a[q] for a,q in zip(ax,sl)]
        if not all(len(a) for a in sub): return out
        X,Y,Z=np.meshgrid(*[a.astype(np.float32) for a in sub],indexing='ij')
        if s.k=='cyl':
            c,d,h,r,r2,_=s.a
            px,py,pz=X-c[0],Y-c[1],Z-c[2]; t=px*d[0]+py*d[1]+pz*d[2]
            rho=np.sqrt(np.maximum(px*px+py*py+pz*pz-t*t,0))
            v=np.maximum(rho-(r+(r2-r)*np.clip(t/h,0,1)),np.maximum(-t,t-h))
        else:
            eq=np.unique(np.round(ConvexHull(s.a[0]).equations,6),axis=0)
            v=np.full(X.shape,-1e9,np.float32)
            for a,b,c,d in eq: np.maximum(v,X*a+Y*b+Z*c+d,out=v)
        out[tuple(sl)]=np.minimum(v,1.5); return out
