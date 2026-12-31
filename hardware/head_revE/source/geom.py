import numpy as np
def box(x0,x1,y0,y1,z0,z1):
    x0,x1=sorted((x0,x1)); y0,y1=sorted((y0,y1)); z0,z1=sorted((z0,z1))
    v=np.array([[x0,y0,z0],[x1,y0,z0],[x1,y1,z0],[x0,y1,z0],[x0,y0,z1],[x1,y0,z1],[x1,y1,z1],[x0,y1,z1]])
    f=[(0,2,1),(0,3,2),(4,5,6),(4,6,7),(0,1,5),(0,5,4),(1,2,6),(1,6,5),(2,3,7),(2,7,6),(3,0,4),(3,4,7)]
    return v[np.array(f)]
def _frame(axis):
    a=np.asarray(axis,float); a/=np.linalg.norm(a)
    t=np.array([1,0,0]) if abs(a[0])<.9 else np.array([0,1,0])
    u=np.cross(a,t); u/=np.linalg.norm(u); w=np.cross(a,u); return a,u,w
def cyl(p0,p1,r,n=32,caps=True):
    p0=np.asarray(p0,float); p1=np.asarray(p1,float); a,u,w=_frame(p1-p0)
    th=np.linspace(0,2*np.pi,n+1); ring=np.cos(th)[:,None]*u+np.sin(th)[:,None]*w
    T=[]
    for i in range(n):
        A=p0+r*ring[i]; B=p0+r*ring[i+1]; Cc=p1+r*ring[i+1]; D=p1+r*ring[i]
        T+=[[A,B,Cc],[A,Cc,D]]
        if caps: T+=[[p0,B,A],[p1,D,Cc]]
    return np.array(T)
def disk(c,normal,r,n=48,r0=0):
    c=np.asarray(c,float); a,u,w=_frame(normal); th=np.linspace(0,2*np.pi,n+1); T=[]
    for i in range(n):
        A=c+r*(np.cos(th[i])*u+np.sin(th[i])*w); B=c+r*(np.cos(th[i+1])*u+np.sin(th[i+1])*w)
        if r0>0:
            A0=c+r0*(np.cos(th[i])*u+np.sin(th[i])*w); B0=c+r0*(np.cos(th[i+1])*u+np.sin(th[i+1])*w); T+=[[A0,A,B],[A0,B,B0]]
        else: T+=[[c,A,B]]
    return np.array(T)
def smooth(pts,k=6):
    # Chaikin smoothing of a polyline, keeps ends
    P=np.asarray(pts,float)
    for _ in range(k):
        Q=[P[0]]
        for i in range(len(P)-1):
            Q+=[.75*P[i]+.25*P[i+1],.25*P[i]+.75*P[i+1]]
        Q.append(P[-1]); P=np.array(Q)
    return P
def tube(pts,r,n=8,sm=4):
    P=smooth(pts,sm) if sm else np.asarray(pts,float)
    T=[]; prev=None
    d=np.gradient(P,axis=0); d/=np.linalg.norm(d,axis=1)[:,None]+1e-12
    u=np.cross(d[0],[0,0,1.]); 
    if np.linalg.norm(u)<1e-3: u=np.cross(d[0],[1.,0,0])
    u/=np.linalg.norm(u); rings=[]
    for i in range(len(P)):
        u=u-d[i]*(u@d[i]); u/=np.linalg.norm(u); w=np.cross(d[i],u)
        th=np.linspace(0,2*np.pi,n+1); rings.append(P[i]+r*(np.cos(th)[:,None]*u+np.sin(th)[:,None]*w))
    for i in range(len(P)-1):
        A,B=rings[i],rings[i+1]
        for j in range(n): T+=[[A[j],A[j+1],B[j+1]],[A[j],B[j+1],B[j]]]
    return np.array(T), P
def length(P): return float(np.linalg.norm(np.diff(P,axis=0),axis=1).sum())
def strip(pts,wvec,width,sm=4):
    P=smooth(pts,sm) if sm else np.asarray(pts,float); wv=np.asarray(wvec,float); wv/=np.linalg.norm(wv); T=[]
    for i in range(len(P)-1):
        a,b=P[i],P[i+1]; h=wv*width/2
        T+=[[a-h,b-h,b+h],[a-h,b+h,a+h]]
    return np.array(T),P
