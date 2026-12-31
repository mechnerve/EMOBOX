import json, numpy as np
from PIL import Image
from geom import box, cyl, disk
FP=json.load(open('/tmp/fps.json'))
SIZE={'brain':(60.,46.),'power':(56.,34.)}
NAME={'brain':'EMOBOX_brain_revE','power':'EMOBOX_power_revE'}  # texture files (updated after export)
BLK=(32,32,35); TAN=(190,152,104); MET=(196,198,202); GOLD=(214,176,92); BEIGE=(232,226,206); WHITE=(240,240,236)
def board_region(im):
    a=np.asarray(im.convert('RGB')).astype(int)
    bgc=a[2,2]; m=(np.abs(a-bgc).sum(2)>25)
    ys,xs=np.where(m); return xs.min(),xs.max()+1,ys.min(),ys.max()+1
def atlas():
    ims=[];offs={}
    y=0
    for b in ('brain','power'):
        for side in ('top','bottom'):
            im=Image.open(f'/home/claude/pcb2/out_{b}_board/{NAME[b]}_{side}.png').convert('RGB')
            x0,x1,y0,y1=board_region(im); offs[(b,side)]=(x0,x1,y0+y,y1+y); ims.append(im); y+=im.height
    W=max(i.width for i in ims); A=np.zeros((y,W,3),np.uint8); yy=0
    for im in ims: A[yy:yy+im.height,:im.width]=np.asarray(im); yy+=im.height
    return A,offs
def lk(f,key): return key in f['fp']
def build(b, offs):
    Wb,Hb=SIZE[b]; S=[]; TX=[]
    # local frame: X=u, Y=-v, Z up from the top copper; board Z -1.6..0
    def bx(u0,u1,v0,v1,z0,z1,col): S.append((box(u0,u1,-v0,-v1,z0,z1),col))
    x0,x1,y0,y1=offs[(b,'top')]
    top=np.array([[0,0,0.01],[Wb,0,0.01],[Wb,-Hb,0.01],[0,-Hb,0.01]])
    uv=np.array([[x0,y0],[x1,y0],[x1,y1],[x0,y1]],float)
    TX.append((top[[0,1,2,0,2,3]].reshape(2,3,3), uv[[0,1,2,0,2,3]].reshape(2,3,2)))
    x0,x1,y0,y1=offs[(b,'bottom')]
    bot=top.copy(); bot[:,2]=-1.61
    uvb=np.array([[x1,y0],[x0,y0],[x0,y1],[x1,y1]],float)   # mirrored plot
    TX.append((bot[[0,1,2,0,2,3]].reshape(2,3,3), uvb[[0,1,2,0,2,3]].reshape(2,3,2)))
    for t in box(0,Wb,0,-Hb,-1.6,0):
        n=np.cross(t[1]-t[0],t[2]-t[0])
        if abs(n[2])<1e-9: S.append((t[None],(70,105,62)))
    TAGS=[]; prev='board'
    for f in FP[b]['fps']:
        TAGS.extend([prev]*(len(S)-len(TAGS))); prev=f['ref']
        r=f['ref']; u0,v0,u1,v1=f['pad']; cu,cv=(u0+u1)/2,(v0+v1)/2; rot=round(f['rot'])%360
        c=f['crt'] or f['pad']
        def body(dx,dy,h,col,cx=cu,cy=cv,z0=0):
            if rot in(90,270): dx,dy=dy,dx
            bx(cx-dx/2,cx+dx/2,cy-dy/2,cy+dy/2,z0,h,col)
        def solder():
            for p in f['pads']:
                if p[4]: continue
                bx(p[0]+.05,p[2]-.05,p[1]+.05,p[3]-.05,0,.08,(205,205,208))
        def mouth():   # unit (du,dv) the connector opening faces
            return {0:(0,1),180:(0,-1),90:(1,0),270:(-1,0)}[rot]
        fp=f['fp']
        if r.startswith('H'): continue
        if fp.startswith(('R_0','C_0','C_1','LED_0')):
            L,Wd,h={'0603':(1.6,.8,.5),'0805':(2.0,1.25,1.0),'1206':(3.2,1.6,1.1)}[[k for k in('0603','0805','1206') if k in fp][0]]
            if fp.startswith('C'): h={'0603':.8,'0805':1.25,'1206':1.6}[[k for k in('0603','0805','1206') if k in fp][0]]
            col=BLK if fp.startswith('R') else TAN if fp.startswith('C') else ((255,200,200) if r=='D3' else (200,255,210))
            horiz=(u1-u0)>(v1-v0)
            if horiz:
                bx(cu-L/2+.3,cu+L/2-.3,cv-Wd/2,cv+Wd/2,0,h,col); bx(cu-L/2,cu-L/2+.3,cv-Wd/2,cv+Wd/2,0,h,MET); bx(cu+L/2-.3,cu+L/2,cv-Wd/2,cv+Wd/2,0,h,MET)
            else:
                bx(cu-Wd/2,cu+Wd/2,cv-L/2+.3,cv+L/2-.3,0,h,col); bx(cu-Wd/2,cu+Wd/2,cv-L/2,cv-L/2+.3,0,h,MET); bx(cu-Wd/2,cu+Wd/2,cv+L/2-.3,cv+L/2,0,h,MET)
            if fp.startswith('R'): S[-3]=(S[-3][0],BLK)
            continue
        solder()
        if 'SOT-23' in fp: body(1.6,2.9,1.1,BLK,cx=f['x'],cy=f['y'])
        elif 'TSSOP-28' in fp: body(4.4,9.7,1.1,BLK,cx=f['x'],cy=f['y'])
        elif 'TSSOP-8' in fp: body(4.4,3.0,1.1,BLK,cx=f['x'],cy=f['y'])
        elif 'HSOP-8' in fp: body(3.9,4.9,1.5,BLK,cx=f['x'],cy=f['y'])
        elif 'PowerPAK' in fp: body(3.3,3.3,1.0,BLK,cx=f['x'],cy=f['y'])
        elif any(k in fp for k in('DRC0010','TQFN','VQFN','LGA-14')):
            bx(u0+.35,u1-.35,v0+.35,v1-.35,0,.9,BLK if 'LGA' not in fp else (60,60,64))
        elif 'D_SMA' in fp:
            body(4.3,2.6,2.1,BLK,cx=f['x'],cy=f['y']); bx(f['x']-1.9,f['x']-1.3,f['y']-1.3,f['y']+1.3,0,2.12,(150,150,150))
        elif 'NR-40' in fp: body(4.0,4.0,1.8,(70,70,74),cx=f['x'],cy=f['y'])
        elif 'NR-80' in fp: body(8.0,8.0,4.0,(70,70,74),cx=f['x'],cy=f['y'])
        elif 'Oscillator' in fp: body(3.2,2.5,.5,(230,226,215),cx=f['x'],cy=f['y']); body(2.9,2.2,.9,MET,cx=f['x'],cy=f['y'])
        elif 'ICS-43434' in fp: body(3.5,2.65,.4,(60,80,60),cx=f['x'],cy=f['y']); body(3.3,2.45,.98,MET,cx=f['x'],cy=f['y'])
        elif 'WS2812' in fp: body(2,2,.84,WHITE,cx=f['x'],cy=f['y']); body(1.0,1.0,.86,(250,220,120),cx=f['x'],cy=f['y'])
        elif 'TS-1187' in fp:
            body(5.1,5.1,1.5,MET,cx=f['x'],cy=f['y']); S.append((cyl([f['x'],-f['y'],1.5],[f['x'],-f['y'],2.1],1.3,24),BLK))
        elif 'PCM12' in fp:
            body(6.7,2.6,1.4,MET,cx=f['x'],cy=f['y'])
            du,dv=mouth(); dv=-dv; du=-du      # lever points off the board edge (opposite of rot 0 mouth rule)
            bx(f['x']-.6,f['x']+.6,f['y']+dv*1.3,f['y']+dv*3.0,.3,1.1,(40,40,40)) if du==0 else None
        elif 'USB_C' in fp:
            ub=c[3]; bx(f['x']-4.47,f['x']+4.47,ub-7.3,ub,0,3.16,MET); bx(f['x']-3.4,f['x']+3.4,ub-0.2,ub+.02,.7,2.45,(25,25,28))
        elif 'AFC07' in fp:
            bx(c[0]+.6,c[2]-.6,c[1]+1.0,c[3]-.6,0,1.6,BEIGE); bx(c[0]+1.2,c[2]-1.2,c[1]+.6,c[1]+2.2,0,1.8,(120,80,40))
        elif ('JST_SH' in fp or 'JST_PH' in fp) and 'Vertical' in fp:
            h=4.25 if 'SH' in fp else 8.0
            bx(c[0]+.4,c[2]-.4,c[1]+.4,c[3]-.4,0,h,BEIGE); bx(c[0]+1.2,c[2]-1.2,c[1]+1.2,c[3]-1.2,h-.05,h+.02,(60,55,45))
        elif 'JST_SH' in fp or 'JST_PH' in fp:
            h=2.9 if 'SH' in fp else 4.4
            bx(c[0]+.3,c[2]-.3,c[1]+.3,c[3]-.3,0,h,BEIGE)
            du,dv=mouth(); e=.3
            if dv: vv=c[3]-e if dv>0 else c[1]+e; bx(c[0]+1.2,c[2]-1.2,vv-.05*dv,vv+.02*dv,.4,h-.5,(60,55,45))
            else: uu=c[2]-e if du>0 else c[0]+e; bx(uu-.05*du,uu+.02*du,c[1]+1.2,c[3]-1.2,.4,h-.5,(60,55,45))
        elif 'CP_Elec' in fp:
            dd,hh=(8.0,10.5) if '8x10.5' in fp else (6.3,5.4)
            S.append((box(f['x']-dd/2-.15,f['x']+dd/2+.15,-f['y']-dd/2-.15,-f['y']+dd/2+.15,0,1.0),BLK))
            S.append((cyl([f['x'],-f['y'],1.0],[f['x'],-f['y'],hh],dd/2,40),(205,207,212)))
            S.append((disk([f['x'],-f['y']+dd*.15,hh+.02],[0,0,1],dd*.33,24),(30,30,30)))
        elif 'ESP32-S3-WROOM' in fp:
            ux,vy=f['x'],f['y']
            bx(ux-9,ux+9,vy-12.75,vy+12.75,0,.8,(30,38,48))
            bx(ux-7.9,ux+7.9,vy-5.2+.4,vy+12.75-.6,.8,3.1,MET)
            for k in range(6): bx(ux-7.5+k*2.5,ux-6.5+k*2.5,vy-12.2,vy-7.0,.8,.84,GOLD)
        elif 'PinSocket' in fp:
            for p in f['pads']:
                pu,pv=(p[0]+p[2])/2,(p[1]+p[3])/2
                if f['flip']: bx(pu-1.27,pu+1.27,pv-1.27,pv+1.27,-10.1,-1.6,BLK); bx(pu-.3,pu+.3,pv-.3,pv+.3,-1.6,1.4,(200,200,205))
                else: bx(pu-1.27,pu+1.27,pv-1.27,pv+1.27,0,8.5,BLK)
        elif 'PinHeader' in fp:
            for p in f['pads']:
                pu,pv=(p[0]+p[2])/2,(p[1]+p[3])/2
                bx(pu-1.27,pu+1.27,pv-1.27,pv+1.27,0,2.5,BLK); bx(pu-.32,pu+.32,pv-.32,pv+.32,-3.0,8.5,GOLD)
        else:
            print('no model', r, fp)
    TAGS.extend([prev]*(len(S)-len(TAGS)))
    global LAST_TAGS; LAST_TAGS=TAGS
    return S,TX
