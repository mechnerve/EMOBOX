# EMOBOX - head rev E: fitted to the rev E brain + power boards, OV2640 camera above the screen, all plug-in.
# (from fit.py v3.1)
# Outside shape is the original EMOBOX. Inside is re-done for exact part sizes.
import sys,os
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from common import *
OUT=sys.argv[1]; os.makedirs(OUT,exist_ok=True)
ZT=44.0; XC=19.2; HW,HD,HH,C,T=76.,58.,74.,8.,2.4
ZC=ZT+HH/2; TOP=ZT+HH; SPLIT=ZT+13; FY=-HD/2; BI=HD/2-T
outer=cbox(0,0,ZC,HW,HD,HH,C); inner=cbox(0,0,ZC,HW-2*T,HD-2*T,HH-2*T,C-1); hollow=outer-inner
JOIN=[(sx*32,y) for sx in(-1,1) for y in(-18,19)]   # front pair 2 mm forward: clears the brain board's bottom corners
CB=[(sx*(HW/2-T-3.6),z) for sx in(-1,1) for z in(SPLIT+3.8,TOP-T-3.0)]   # upper pair raised 1.5 mm: clears the battery clips
YS=21.0                   # body/lid seam: the edge line where the flat side face meets the back corner chamfer
ZFLAT=109.5               # below this the outer side faces are flat (top chamfer starts at TOP-C)

# ---- part sizes (from datasheets / listings) ----
BAT=(16.4,40.5,25.5)       # 2 x 802540 1200mAh 25C side by side (2x8.2 thick, 40.5 long, 25.5 tall)
BSH=ZT+5.0
CL,CR=65.6,9.35            # 18650 cell: max length, radius (18.5 mm dia + margin)
CZ,CY=ZT+53.5,13.25        # cell axis height and depth (axis runs left-right)
EP=33.9                    # inner face of the contact end plates (|x|) -> 67.8 mm between plates
TP=(15.0,34.5,5.0)         # IP2312 3A USB-C fast charger (largest listed size 34.5 x 15)
ESP=(18.0,22.52,4.5)       # ESP32-C3 Super Mini
MT=(17.0,37.0,6.5)         # MT3608 boost
CAP=(10.0,13.0)            # 470uF 16V radial, d x l
GD=35.6                    # 1.28in GC9A01 round glass diameter
GLEDGE=38.1                # glass incl. FPC ledge (toward the pin tab)
ACT=32.4                   # active circle
PCBD,PCBL,PCBT=32.2,38.6,3.2   # round board dia, length incl. pin tab, thickness (measured on the real module)
TABW=20.8                  # pin tab width (measured)
FPCW=11.0                  # flex cable wraps the glass edge at 90 deg to the pin tab: relief notch width
ZD=ZT+HH/2+1.5             # display centre height (face centred on the taller head)
GREC=0.4                   # glass recess into front wall
TRAY=ZT+36                 # board seat height
USBZ=TRAY+2.8              # USB-C socket centre height on these boards
WALL,WH=0.8,1.4
# ---- rev E electronics (head coordinates, mm) ----
BR_Y0,BR_Y1=-12.8,-11.2           # brain board bottom / top face (bottom faces the display; parts on the back)
BR_ZTOP=ZD+23.0                   # brain board top edge (board 60 x 46, centred on the display)
BR_HOLES=[(2.6,9.0),(2.6,36.0),(57.4,36.0)]                     # board coords (u right, v down, top view)
def br_xz(u,v): return 30.0-u, BR_ZTOP-v
PW_U0,PW_Y0,PW_Z=28.0,-7.7,TRAY   # power board: x = 28-u, y = -7.7+v, bottom face on the tray at z 80
PW_HOLES=[(31.6,13.2),(53.4,31.54),(2.6,31.54)]
def pw_xy(u,v): return PW_U0-u, PW_Y0+v
CAMZ=106.3; CAMH=8.6; CAMD=6.4    # OV2640 lens-holder square, module depth incl. stiffener
CAMHOLE=7.2                       # lens looks through the wall (no barrel fit needed)
SPK=(15.4,4.0); SPKY=11.5         # 15 mm round speaker on the floor (clear of the leg slots and the bottom chamfer)
M2P=0.85                          # M2 self-tapping pilot radius (1.7 mm hole)            # pocket fence wall / height
# pocket x ranges (inner), y ranges; USB ends flush with inside of back cover
X_TP=(-27.05,-11.45); X_MT=(-9.6,8.0); X_ESP=(8.8,27.1)
Y_TP=(BI-35.2,BI); Y_ESP=(BI-22.9,BI); Y_MT=(-16.6,20.9)

def base():
    h=(hollow^box(-60,60,-60,60,0,SPLIT))+(inner^box(-60,60,-60,60,ZT,ZT+3))
    hz=ZT+7.8; yc=22.8/2-5.9
    for s in(-1,1):
        x=s*XC
        for dy in(-13.9,13.9):
            h=h+(cyl(3.4,ZT+2,hz,x,yc+dy)^outer)-cyl(.85,hz-6,hz+1,x,yc+dy)
        h=h-box(x-6.5,x+6.5,yc-11.7,yc+11.7,ZT+3,TOP)
        h=h-M.batch_hull([cyl(6.4,ZT-1,ZT+4,x,0),cyl(4.6,ZT-1,ZT+4,x,6.5)])
        p=[(x-s*11*np.cos(np.radians(a)),11*np.sin(np.radians(a))) for a in np.linspace(-35,35,8)]
        for i in range(7): h=h-slot_z(2.6,ZT-1,ZT+4,p[i],p[i+1])
    for x,y in JOIN:
        h=h+(cyl(3.6,ZT,SPLIT,x,y)^outer)-cyl(1.15,ZT-1,SPLIT+1,x,y)-cyl(2.3,ZT-1,SPLIT-3,x,y)
    return h-cyl_y(2.55,FY-1,FY+4,z=ZT+8)

def shell():
    # The back lid now wraps round both back corner chamfers: the body stops at the seam line YS
    # (hidden in the side-face/chamfer edge), so the opening is the full inside width and the tray
    # and the 18650 slide in from the back.
    h=(hollow^box(-60,60,-60,60,SPLIT,200))-box(-60,60,YS,60,SPLIT-1,TOP-T)
    h=h-box(-HW/2+T,HW/2-T,BI-7.5,YS+.01,SPLIT+.5,ZFLAT)          # square the inside corners up to the seam (wall stays 2.4)
    h=h-box(-HW/2+T-.4,HW/2-T+.4,-20,YS+.01,ZT+34,ZFLAT)          # 0.4 mm side grooves: the 70.8 mm tray slides freely
    # porthole face: two-step round recess (bezel ring), round window, glass seat
    y0=FY+T
    h=h-cyl_y(22.0,FY-1,FY+.6,z=ZD)-cyl_y(20.0,FY-1,FY+1.2,z=ZD)
    h=h-cyl_y(GD/2+.3,y0-GREC,y0+1,z=ZD)-M.batch_hull([cyl_y(GD/2+.3,y0-GREC,y0+1,z=ZD),box(0,GLEDGE-GD/2+.5,y0-GREC,y0+1,ZD-12.5,ZD+12.5)])   # glass + its flat FPC ledge (restored)
    # relief for the flex cable folded round the glass edge (it sits 90 deg from the pin tab; cut both sides)
    for sz_ in(-1,1):
        h=h-box(-FPCW/2,FPCW/2,y0-GREC,y0+1,min(sz_*(GD/2-2),sz_*(GD/2+2.2))+ZD,max(sz_*(GD/2-2),sz_*(GD/2+2.2))+ZD)
    h=h-cyl_y(GD/2-.8,FY-2,y0+.5,z=ZD)
    # holder: ring around the round board + cradle for the pin tab (pins point right, to the tray notch)
    rr=19.6                    # ring inside radius: 0.25 mm roomier than the first design, which the module fitted
    tw=TABW/2+.6               # half-width of the opening for the pin tab
    ring=(cyl_y(rr+1.5,y0,y0+4.5,z=ZD)-cyl_y(rr,y0-1,y0+6,z=ZD)-box(10,40,y0-1,y0+6,ZD-tw,ZD+tw)
          -box(-FPCW/2,FPCW/2,y0-1,y0+6,ZD-30,ZD+30))
    tab=box(rr-1,PCBL-PCBD/2+.8,y0,y0+4.5,ZD-tw-1.5,ZD-tw)+box(rr-1,PCBL-PCBD/2+.8,y0,y0+4.5,ZD+tw,ZD+tw+1.5)
    h=h+((ring+tab)^inner^box(-60,60,-60,60,SPLIT+.6,200))-box(0,GLEDGE-GD/2+.5,y0-1,y0+1.2,ZD-12.5,ZD+12.5)   # keep the glass-ledge pocket clear
    for x,y in JOIN:
        sx=1 if x>0 else -1
        pad=M.batch_hull([box(x-3.6,x+3.6,y-3.6,y+3.6,SPLIT,SPLIT+7),box(min(sx*(HW/2-T-.2),sx*HW/2),max(sx*(HW/2-T-.2),sx*HW/2),y-3.6-6.4,y+3.6,SPLIT,SPLIT+7)])
        h=h+(pad^outer^box(-60,60,-60,YS,-10,200))   # trimmed at the lid seam (base unchanged)-cyl(.85,SPLIT-1,SPLIT+6,x,y)
    for x,z in CB:
        sx=1 if x>0 else -1
        bos=M.batch_hull([box(x-3.6,x+3.6,YS-7,YS,z-3.6,z+3.6),box(min(sx*(HW/2-T-.2),sx*HW/2),max(sx*(HW/2-T-.2),sx*HW/2),YS-7-7.4,YS,z-3.6,z+3.6)])
        h=h+(bos^outer)-cyl_y(.85,YS-7.5,YS+1,x=x,z=z)            # screws come from the lid's back face
    for s in(-1,1):
        h=h+(M.batch_hull([box(min(s*32.4,s*37),max(s*32.4,s*37),-16,BI-8,ZT+31,ZT+34),box(min(s*35.4,s*37),max(s*35.4,s*37),-19.2,BI-8,ZT+31,ZT+34)])^outer)
        h=h-cyl_x(1.65,min(s*34,s*40),max(s*34,s*40),z=ZC+4)
    # rev E: the power switch is on the power board (reached through the back cover), so no side switch hole.
    # ---- camera bay above the screen: lens window, square socket for the holder, 2 screw bosses for the clip
    yw=FY+T; hc=CAMH/2+.2
    bay=box(-hc,hc,yw-1.6,yw+CAMD+.6,CAMZ-hc,CAMZ+hc)                 # socket also eats into the inner top chamfer
    h=h+((box(-hc-1.6,hc+1.6,yw,yw+3.0,CAMZ-hc-1.6,CAMZ+hc+1.6))^inner)   # socket walls
    for sx in(-1,1):
        h=h+((cyl_y(2.6,yw-.5,yw+CAMD+.6,x=sx*9.2,z=CAMZ))^inner)-cyl_y(M2P,yw+1.0,yw+CAMD+1,x=sx*9.2,z=CAMZ)
    h=h-bay-cyl_y(CAMHOLE/2,FY-1,yw+.1,z=CAMZ)
    h=h-M.batch_hull([cyl_y(CAMHOLE/2+.7,FY-1,FY+.3,z=CAMZ),cyl_y(CAMHOLE/2,FY+.3,FY+1.0,z=CAMZ)])   # small chamfer on the face
    # ---- three M2 bosses from the front wall carry the brain board (its bottom face sits on them)
    for u,v in BR_HOLES:
        x,z=br_xz(u,v)
        h=h+((cyl_y(3.0,yw-.5,BR_Y0,x=x,z=z))^inner)-cyl_y(M2P,BR_Y0-7.0,BR_Y0+1,x=x,z=z)
    return h-cyl(1.65,TOP-4,TOP+1,14,10)

def fence(x0,x1,y0,y1,lips=()):
    """low walls around a board pocket; lips = which ends get a stop ('f','b')"""
    z0,z1=TRAY,TRAY+WH; f=box(x0-WALL,x0,y0,y1,z0,z1)+box(x1,x1+WALL,y0,y1,z0,z1)
    if 'f' in lips: f=f+box(x0-WALL,x1+WALL,y0-WALL,y0,z0,TRAY+1.0)
    if 'b' in lips: f=f+box(x0-WALL,x1+WALL,y1,y1+WALL,z0,TRAY+1.0)
    return f
def tray():
    clip=cbox(0,0,ZC,HW-2*T-.5,HD-2*T-.5,HH-2*T,C-1)
    t=(box(-35.4,35.4,-16,BI-.3,ZT+34,TRAY)+box(X_MT[0]-WALL,X_MT[1]+WALL,-17.6,-16,ZT+34,TRAY))
    t=t+fence(*X_TP,Y_TP[0],Y_TP[1]-1,'f')+fence(*X_MT,*Y_MT,'fb')+fence(*X_ESP,Y_ESP[0],Y_ESP[1]-1,'f')
    # capacitor cradle (lies along x)
    ccx,cy0,cy1=14.4,-15.6,-1.8
    t=t+box(ccx-CAP[0]/2-WALL,ccx-CAP[0]/2,cy0,cy1,TRAY,TRAY+3)+box(ccx+CAP[0]/2,ccx+CAP[0]/2+WALL,cy0,cy1,TRAY,TRAY+3)
    t=t^clip
    # wire passes: left (battery + left servos), right (right servos + display header clearance)
    t=t-M.batch_hull([cyl(1.5,ZT+30,ZT+40,x,y) for x in(-33,-29) for y in(-14.5,-7)])
    t=t-box(20,40,-20,-11.5,ZT+30,ZT+40)
    # 18650 cradle: end plates carry the spring/flat contacts, cups hold the cell ends; open towards the back lid
    y0,y1=CY-CR-2.0,CY+CR-3.0
    for s_ in(-1,1):
        xa,xb=sorted((s_*EP,s_*(EP+1.3)))
        plate=box(xa,xb,y0,y1,TRAY,CZ+7)
        cup=box(*sorted((s_*29.0,s_*EP)),y0,y1,CZ-CR-2.0,CZ-2.0)+box(*sorted((s_*29.0,s_*EP)),y0,y0+1.8,CZ-CR-2,CZ+1)
        post=box(*sorted((s_*31.0,s_*EP)),y0,y0+3,TRAY,CZ-CR-2)
        post=post+M.batch_hull([box(*sorted((s_*(EP-.01),s_*EP)),y0,y1,CZ-CR-2-4.9,CZ-CR-2),box(*sorted((s_*29.0,s_*EP)),y0,y1,CZ-CR-2.05,CZ-CR-2)])   # 45 deg support under the cup
        # snap clip: 1.5 mm ring around the cell end, wraps ~230 deg, 17.4 mm mouth facing the back lid
        xr=sorted((s_*29.0,s_*EP))
        ring=cyl_x(CR+1.5,xr[0],xr[1],y=CY,z=CZ)
        ring=ring-box(xr[0]-1,xr[1]+1,CY,60,CZ-8.7,CZ+8.7)
        piece=(plate+cup+post+ring)-cyl_x(CR,-40,40,y=CY,z=CZ)
        piece=piece-box(*sorted((s_*(EP-.01),s_*(EP+.6))),CY-6,CY+6,CZ-6,CZ+6)        # contact plate seat 12x12x0.6
        piece=piece-box(*sorted((s_*(EP-.01),s_*(EP+1.4))),CY-1.5,CY+1.5,TRAY,CZ-5)    # slot for the contact solder tab / wire
        t=t+(piece^clip)
    return t

def cover():
    # lid = back face + both back corner chamfers (wraps round to the seam line YS on each side),
    # 0.2 mm seams top, bottom and sides. Inside it keeps a 45 deg corner with a full 2.4 mm wall.
    z0,z1=SPLIT+.2,TOP-T-.2
    cav=inner+(M.batch_hull([box(-HW/2+T,HW/2-T,YS-2,YS-1,z0-1,ZFLAT),box(-29.0,29.0,BI-.01,BI,z0-1,ZFLAT)])
               +box(-HW/2+T,HW/2-T,YS-2,BI-6.6,z0-1,ZFLAT))
    v=(outer^box(-60,60,YS+.2,60,z0,z1))-cav
    for x,z in CB:                                                              # screw columns (body side has the threads)
        sx=1 if x>0 else -1
        col=M.batch_hull([box(x-3.6,x+3.6,YS+.2,BI,z-3.6,z+3.6),box(min(sx*(HW/2-T-.2),sx*HW/2),max(sx*(HW/2-T-.2),sx*HW/2),YS+.2,BI,z-3.6,z+3.6)])
        v=v+(col^outer^box(-60,60,YS+.2,60,z0,z1))
    for za,zb in((z0+1.0,z0+3.0),(z1-3.0,z1-1.0)):                          # hidden locating lips (top + bottom)
        v=v+(box(-24,24,BI-1.2,BI+.1,za,zb)^inner)
    v=v+box(-24,24,CY+9.25+.4,BI+.1,CZ-3,CZ+3)                                 # long cell retainer rib (add 1 mm foam tape on its face)
    for x,z in CB: v=v-cyl_y(1.15,YS-1,BI+T+1,x=x,z=z)-M.cylinder(1.3,1.15,2.3,32).rotate([-90,0,0]).translate([x,BI+T-1.29,z])
    for ux in((X_TP[0]+X_TP[1])/2,(X_ESP[0]+X_ESP[1])/2):
        v=v-M.batch_hull([cyl_y(2.0,BI-2,BI+T+1,x=ux+d,z=USBZ) for d in(-2.8,2.8)])
        v=v-M.batch_hull([cyl_y(3.6,BI+1.0,BI+T+1,x=ux+d,z=USBZ) for d in(-3.0,3.0)])
    for i in range(3):
        z=ZT+47+i*3.6; v=v-M.batch_hull([cyl_y(1,BI-2,BI+T+1,x=d,z=z) for d in(-12,12)])
    return v


# ======================= rev E overrides =======================
_base_v31=base
def base():
    h=_base_v31()
    # 20 mm speaker cradle on the floor, between the hip servos; sound leaves through the floor grill
    r_in=SPK[0]/2; ring=cyl(r_in+.8,ZT+3,ZT+3+3.5,0,SPKY)-cyl(r_in,ZT+2,ZT+8,0,SPKY)
    for a in(90,210,330):                                                       # 3 snap lips hold the speaker rim
        ca,sa=np.cos(np.radians(a)),np.sin(np.radians(a))
        lip=box(-1.5,1.5,-.45,.45,ZT+3+SPK[1]-.05,ZT+3+SPK[1]+.6).rotate([0,0,a+90]).translate([ca*(r_in-.1),SPKY+sa*(r_in-.1),0])
        ring=ring+lip
    ring=ring-box(-2.5,2.5,SPKY-r_in-2,SPKY-r_in+1,ZT+3,ZT+8)                 # gap for the speaker's lead
    h=h+ring
    for k,gy in enumerate(np.arange(-5.0,5.1,2.165)):
        for gx in np.arange(-5.0,5.1,2.5):
            xx=gx+(1.25 if k%2 else 0)
            if xx*xx+gy*gy<5.4**2: h=h-cyl(.75,ZT-1,ZT+4,xx,SPKY+gy)
    return h

def tray():
    clip=cbox(0,0,ZC,HW-2*T-.5,HD-2*T-.5,HH-2*T,C-1)
    t=box(-35.4,35.4,-8.5,BI-.3,ZT+34,TRAY)                                    # 2 mm plate on the side ledges
    # the power board sits flat on the plate: 3 x M2 x 6 screws + M2 nuts (fit it to the tray before the tray goes in)
    t=t-box(-1.5,19.5,-9,-3.6,ZT+30,TRAY+1)                                  # board-cable notch (J21 cable runs down here)
    t=t-box(-26.5,-7.5,-9,1.6,ZT+30,TRAY+1)                                  # servo plugs: pin tails + servo leads come up here
    t=t-box(-35.6,-28.6,-9,1.6,ZT+30,TRAY+1)                                 # left lead pass
    x0,y0=pw_xy(18.6,27.0); x1,y1=pw_xy(7.4,34.5); t=t-box(x1,x0,y0,y1+1,TRAY-1.2,TRAY+1)   # USB-C shell pegs
    for u,v in PW_HOLES:
        x,y=pw_xy(u,v); t=t-cyl(1.15,TRAY-7,TRAY+1,x,y)
        t=t-M.cylinder(1.3,2.4,2.4,6).translate([x,y,ZT+34-.1])          # hex nut pocket from below (M2 nut, 4 mm A/F)
    t=t^clip
    # 18650 cradle (unchanged from v3.1)
    y0,y1=CY-CR-2.0,CY+CR-3.0
    for s_ in(-1,1):
        xa,xb=sorted((s_*EP,s_*(EP+1.3)))
        plate=box(xa,xb,y0,y1,TRAY,CZ+7)
        cup=box(*sorted((s_*29.0,s_*EP)),y0,y1,CZ-CR-2.0,CZ-2.0)+box(*sorted((s_*29.0,s_*EP)),y0,y0+1.8,CZ-CR-2,CZ+1)
        post=box(*sorted((s_*31.0,s_*EP)),y0,y0+3,TRAY,CZ-CR-2)
        post=post+M.batch_hull([box(*sorted((s_*(EP-.01),s_*EP)),y0,y1,CZ-CR-2-4.9,CZ-CR-2),box(*sorted((s_*29.0,s_*EP)),y0,y1,CZ-CR-2.05,CZ-CR-2)])
        xr=sorted((s_*29.0,s_*EP))
        ring=cyl_x(CR+1.5,xr[0],xr[1],y=CY,z=CZ)
        ring=ring-box(xr[0]-1,xr[1]+1,CY,60,CZ-8.7,CZ+8.7)
        piece=(plate+cup+post+ring)-cyl_x(CR,-40,40,y=CY,z=CZ)
        piece=piece-box(*sorted((s_*(EP-.01),s_*(EP+.6))),CY-6,CY+6,CZ-6,CZ+6)
        piece=piece-box(*sorted((s_*(EP-.01),s_*(EP+1.4))),CY-1.5,CY+1.5,TRAY,CZ-5)
        t=t+(piece^clip)
    return t

def cover():
    z0,z1=SPLIT+.2,TOP-T-.2
    cav=inner+(M.batch_hull([box(-HW/2+T,HW/2-T,YS-2,YS-1,z0-1,ZFLAT),box(-29.0,29.0,BI-.01,BI,z0-1,ZFLAT)])
               +box(-HW/2+T,HW/2-T,YS-2,BI-6.6,z0-1,ZFLAT))
    v=(outer^box(-60,60,YS+.2,60,z0,z1))-cav
    for x,z in CB:
        sx=1 if x>0 else -1
        col=M.batch_hull([box(x-3.6,x+3.6,YS+.2,BI,z-3.6,z+3.6),box(min(sx*(HW/2-T-.2),sx*HW/2),max(sx*(HW/2-T-.2),sx*HW/2),YS+.2,BI,z-3.6,z+3.6)])
        v=v+(col^outer^box(-60,60,YS+.2,60,z0,z1))
    for za,zb in((z0+1.0,z0+3.0),(z1-3.0,z1-1.0)):
        v=v+(box(-24,24,BI-1.2,BI+.1,za,zb)^inner)
    v=v+box(-24,24,CY+9.25+.4,BI+.1,CZ-3,CZ+3)                                 # cell retainer rib
    for x,z in CB: v=v-cyl_y(1.15,YS-1,BI+T+1,x=x,z=z)-M.cylinder(1.3,1.15,2.3,32).rotate([-90,0,0]).translate([x,BI+T-1.29,z])
    # USB-C of the power board (J1): opening + recess for the plug's overmould
    ux=pw_xy(13.0,0)[0]; uz=TRAY+1.6+1.58
    v=v-M.batch_hull([cyl_y(3.8,BI-2,BI+T+1,x=ux+d,z=uz) for d in(-3.0,3.0)])        # plug overmould passes right through
    # power switch SW3 lever: slot (lever travel 1.5 mm each way) + finger dimple
    sx_=pw_xy(35.6,0)[0]; sz_=TRAY+1.6+.75
    v=v-box(sx_-3.4,sx_+3.4,BI-2,BI+T+1,sz_-1.3,sz_+1.3)
    v=v-M.batch_hull([cyl_y(2.2,BI+1.2,BI+T+1,x=sx_+d,z=sz_) for d in(-3.0,3.0)])
    return v

def cam_clip():
    # presses the OV2640 into its socket; 2 x M2 x 6 into the shell bosses; ribbon leaves over the top
    c=box(-11.6,11.6,0,2.0,-6.0,3.6)+box(-4.6,4.6,-.8,0,-4.0,3.0)
    for sx in(-1,1): c=c-cyl_y(1.15,-1,3,x=sx*9.2,z=0)
    return c.translate([0,FY+T+CAMD+.6,CAMZ])

# ---- dummies of the bought parts, placed where they go (rev E) ----
yg=FY+T-GREC
PARTS={
 'servo_L':box(-XC-6.1,-XC+6.1,-5.8,16.8,ZT+11,ZT+26),'servo_R':box(XC-6.1,XC+6.1,-5.8,16.8,ZT+11,ZT+26),
 'battery_18650':cyl_x(9.25,-32.8,32.8,y=CY,z=CZ),
 'contacts':box(-EP+.05,-32.85,CY-5,CY+5,CZ-5,CZ+5)+box(32.85,EP-.05,CY-5,CY+5,CZ-5,CZ+5),
 'display_glass':cyl_y(GD/2,yg+.05,yg+1.5,z=ZD),
 'display_pcb':cyl_y(PCBD/2,yg+1.5,yg+1.5+PCBT-1.5,z=ZD)+box(0,PCBL-PCBD/2,yg+1.5,yg+1.5+1.6,ZD-TABW/2,ZD+TABW/2),
 'display_pins':box(PCBL-PCBD/2-3.5,PCBL-PCBD/2-1,yg+3.2,yg+5.7,ZD-10.15,ZD+10.15),      # male header plastic only (pins go into the socket)
 'camera':box(-CAMH/2,CAMH/2,FY+T+.05,FY+T+CAMD,CAMZ-CAMH/2,CAMZ+CAMH/2),
 'speaker':cyl(SPK[0]/2-.1,ZT+3.05,ZT+3+SPK[1],0,SPKY),
 'ear_bolt_head':cyl_x(5.5,HW/2,HW/2+4,y=0,z=ZC+4),
 'usb_plug':box(pw_xy(13,0)[0]-6.2,pw_xy(13,0)[0]+6.2,BI+.3,BI+T+12,TRAY+3.18-3.2,TRAY+3.18+3.2),
}
if __name__=='__main__':
    import json
    P={'head_base':base(),'head_shell':shell(),'electronics_tray':tray(),'back_cover':cover(),'camera_clip':cam_clip()}
    built={}
    for k,m in P.items():
        v,f,r=exact(m); built[k]=v[f]; o=orient(k,v) if k!='camera_clip' else v-[(v[:,0].max()+v[:,0].min())/2,v[:,1].min(),(v[:,2].max()+v[:,2].min())/2]
        if k=='camera_clip': o=o[:,[0,2,1]]
        save(f'{OUT}/EMOBOX_{k}.stl',o[f])
        print(k,'exact solid ok, genus',r.genus(),'tris',len(f),'vol',round(r.volume()),np.ptp(o,axis=0).round(1),flush=True)
    np.save(f'{OUT}/_built.npy',np.array([built[k] for k in P],dtype=object),allow_pickle=True)
