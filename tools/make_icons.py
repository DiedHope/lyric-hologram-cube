"""Draws the pixel pictures (32 x 32 pixels, 4 frames, 16 colours) and writes them into the firmware.

Needs Pillow:  pip install pillow
Start:         python3 tools/make_icons.py
A new picture is a function marked with @icon. Then add its words in firmware/LyricHologramCube/keywords.h.
"""
from pathlib import Path
import math
from PIL import Image, ImageDraw
P=[(0,0,0),(255,255,255),(150,158,175),(72,80,100),(235,40,60),(255,120,140),(255,130,20),(255,215,50),
   (60,200,90),(25,110,60),(60,150,255),(150,215,255),(30,60,170),(180,90,240),(140,80,40),(255,180,140)]
K,W,G,D,R,PK,O,Y,GN,DG,B,LB,NB,V,BR,SK=range(16)
N=32
def new():
    i=Image.new("P",(N,N),0); i.putpalette(sum(P,())+(0,)*(768-48)); return i,ImageDraw.Draw(i)
def heart(d,cx,cy,s,c=R,hi=PK):
    for y in range(N):
        for x in range(N):
            u=(x-cx)/s; v=-(y-cy)/s
            if (u*u+v*v-1)**3-u*u*v**3<=0: d.point((x,y),c)
    if hi is not None:
        r=max(1,int(s*.16)); d.ellipse((cx-s*.62-r,cy-s*.62-r,cx-s*.62+r,cy-s*.62+r),hi)
def star(d,x,y,big,c=Y):
    d.point((x,y),W if big else c)
    if big:
        for a,b in((1,0),(-1,0),(0,1),(0,-1)): d.point((x+a,y+b),c)
def rows(d,x0,y0,art,m):
    for y,l in enumerate(art):
        for x,ch in enumerate(l):
            if ch in m: d.point((x0+x,y0+y),m[ch])
I={}
def icon(f): I[f.__name__]=f; return f
@icon
def note(d,f):
    y=[0,-1,-2,-1][f]
    d.rectangle((11,6+y,12,23+y),W); d.rectangle((24,3+y,25,20+y),W)
    d.polygon([(11,6+y),(25,3+y),(25,8+y),(11,11+y)],W)
    d.ellipse((5,20+y,12,26+y),LB); d.ellipse((18,17+y,25,23+y),LB)
@icon
def heart_(d,f): heart(d,15.5,16.5,[10,11,12,11][f])
@icon
def broken_heart(d,f):
    o=[0,1,2,1][f]; t,td=new(); heart(td,15.5,16.5,10.5,R,None); px=t.load()
    for y in range(N):
        e=16+[0,1,2,1,0,-1,-2,-1][y%8]
        for x in range(N):
            if px[x,y]:
                nx=x-1-o if x<e else x+1+o
                if 0<=nx<N: d.point((nx,y+(0 if x<e else o//2)),R)
    d.ellipse((7-o,8,9-o,10),PK)
@icon
def fire(d,f):
    for (w,h,c) in((9.5,25,R),(7,19,O),(4.5,12,Y),(2,6,W)):
        for i in range(int(h)):
            t=i/h; r=w*(math.sin(math.pi*min(.5,.28+t*.9))*(1-max(0,t-.24)/.76)**1.15 if t>.06 else .72)
            sway=math.sin(t*4.2+f*math.pi/2)*3.4*t
            y=29-i; d.line((round(15.5-r+sway),y,round(15.5+r+sway),y),c)
    star(d,[6,25,8,24][f],[9,7,5,10][f],False,O)
@icon
def rain(d,f):
    d.ellipse((4,6,14,15),G); d.ellipse((9,2,22,15),G); d.ellipse((18,6,28,15),G); d.rectangle((9,9,23,15),G)
    d.ellipse((11,3,18,8),W)
    for x,s in((6,0),(11,7),(16,3),(21,10),(26,5)):
        y=18+(s+f*3)%12
        d.line((x,y,x,y+2),B); 
        if y+3<N: d.point((x,y+3),LB)
@icon
def night(d,f):
    d.ellipse((4,6,24,26),Y); d.ellipse((10,3,28,21),K)
    for n,(x,y) in enumerate(((21,8),(27,15),(16,3),(25,25))): star(d,x,y,(n+f)%4<2)
@icon
def waves(d,f):
    for k,(y0,c,h) in enumerate(((12,NB,W),(18,B,LB),(24,NB,B))):
        for x in range(N):
            y=round(y0+2.4*math.sin((x+(f*4)*(1 if k%2 else -1)+k*5)*2*math.pi/16))
            d.line((x,y,x,min(N-1,y+(9 if k==2 else 11))),c); d.point((x,y),h); d.point((x,y-1),h)
@icon
def sun(d,f):
    for a in range(8):
        w=a*math.pi/4; o=1 if (a+f)%2 else 0; L=13+o*2 if f%2==0 else 14
        for r in range(11,int(L)+1):
            x,y=15.5+r*math.cos(w),15.5+r*math.sin(w); d.rectangle((round(x-.5),round(y-.5),round(x+.4),round(y+.4)),O)
    d.ellipse((7,7,24,24),Y); d.ellipse((10,10,14,14),W)
@icon
def tear(d,f):
    d.polygon([(3,12),(9,6),(16,4),(23,6),(28,12),(23,17),(16,19),(9,17)],W)
    d.ellipse((11,6,21,16),B); d.ellipse((13,8,19,14),K); d.rectangle((17,8,18,9),W)
    d.arc((1,2,30,22),205,335,G)
    y=[17,20,23,25][f]; d.polygon([(8,y-1),(11,y+4),(5,y+4)],LB); d.ellipse((5,y+2,11,min(31,y+6)),LB); d.point((7,y+4),W)
@icon
def disco(d,f):
    d.line((16,0,16,5),G)
    for y in range(N):
        for x in range(N):
            u,v=(x-15.5)/11,(y-17)/11
            if u*u+v*v<=1:
                a=math.asin(max(-1,min(1,u/math.sqrt(max(1e-6,1-v*v))))); c=int((a+math.pi/2)/math.pi*7); r=int((v+1)*3.5)
                h=(c*3+r*5+f*2)%7
                d.point((x,y),[G,D,V,LB,G,PK,W][h])
    for n,(x,y,c) in enumerate(((3,6,Y),(28,8,PK),(2,26,LB),(29,27,V))):
        if (n+f)%2: star(d,x,y,True,c)
@icon
def car(d,f):
    y=[0,-1,0,0][f]
    d.polygon([(8,15+y),(12,8+y),(21,8+y),(25,15+y)],R); d.rectangle((2,15+y,29,22+y),R)
    d.polygon([(10,14+y),(13,10+y),(16,10+y),(16,14+y)],LB); d.polygon([(18,10+y),(20,10+y),(23,14+y),(18,14+y)],LB)
    d.rectangle((28,16+y,29,18+y),Y); d.rectangle((2,16+y,3,18+y),PK); d.line((2,22+y,29,22+y),D)
    for x in(8,23):
        d.ellipse((x-4,18,x+4,26),D); d.ellipse((x-2,20,x+2,24),G)
        a=f*math.pi/4; d.point((round(x+1.6*math.cos(a)),round(22+1.6*math.sin(a))),W)
    for x in range(-8,N,8): d.line((x-f*2+8,29,x-f*2+12,29),W)
@icon
def bird(d,f):
    b=[0,1,0,-1][f]
    d.ellipse((8,13+b,23,21+b),B); d.ellipse((19,9+b,27,17+b),B); d.polygon([(27,12+b),(31,13+b),(27,15+b)],O)
    d.rectangle((23,11+b,24,12+b),W); d.point((24,12+b),K); d.polygon([(9,16+b),(1,12+b),(2,19+b)],NB); d.ellipse((12,17+b,20,21+b),LB)
    w=[(9,1),(9,8),(9,29),(9,24)][f]; d.polygon([(12,16+b),(19,16+b),w],LB if f<2 else NB)
@icon
def house(d,f):
    d.rectangle((21,4,24,11),BR)
    d.polygon([(2,16),(15.5,4),(29,16)],R); d.rectangle((6,16,25,29),SK)
    lit=[Y,Y,O,Y][f]; d.rectangle((8,18,14,24),lit); d.line((11,18,11,24),BR); d.line((8,21,14,21),BR)
    d.rectangle((18,20,23,29),BR); d.point((22,25),Y); d.line((0,30,31,30),GN); d.line((0,31,31,31),DG)
    x,y=[(22,2),(23,1),(24,0),(24,-3)][f]; d.rectangle((x,y,x+1,y+1),G)
@icon
def clock(d,f):
    d.ellipse((3,3,28,28),Y); d.ellipse((5,5,26,26),W)
    for a in range(12):
        w=a*math.pi/6; d.point((round(15.5+9*math.sin(w)),round(15.5-9*math.cos(w))),D)
    d.line((15.5,15.5,10,13),D,2)
    w=f*math.pi/2; d.line((15.5,15.5,round(15.5+8*math.sin(w)),round(15.5-8*math.cos(w))),R,2); d.rectangle((15,15,16,16),D)
@icon
def coins(d,f):
    for k in range(3):
        y=26-k*4; d.ellipse((3,y-3,16,y+3),O); d.ellipse((3,y-4,16,y+1),Y)
    w=[7,5,1,5][f]; d.ellipse((23-w,8,23+w,22),O)
    if w>1: d.ellipse((23-w+1,9,23+w-1,21),Y); d.rectangle((23-w//4,12,23+w//4,18),O)
    star(d,[6,29,12,18][f],[8,5,5,3][f],True)
@icon
def snow(d,f):
    def flake(cx,cy,r,c,rot):
        for a in range(6):
            w=a*math.pi/3+rot; ex,ey=cx+r*math.cos(w),cy+r*math.sin(w); d.line((cx,cy,round(ex),round(ey)),c)
            if r>5:
                mx,my=cx+r*.6*math.cos(w),cy+r*.6*math.sin(w)
                for s in(.8,-.8): d.line((round(mx),round(my),round(mx+3.4*math.cos(w+s)),round(my+3.4*math.sin(w+s))),LB)
    flake(15.5,14.5,11,W,math.pi/6+f*math.pi/12*(1 if f<3 else 1/3))
    for x,s in((3,0),(28,5),(5,11),(26,15)):
        y=15+(s+f*4)%16; d.rectangle((x,y,x+1,y+1),LB)
@icon
def crown(d,f):
    d.polygon([(4,24),(3,9),(10,16),(15.5,5),(21,16),(28,9),(27,24)],Y); d.rectangle((4,24,27,27),O)
    for x,y,c in((3,8,R),(15.5,4,B),(28,8,R)): d.ellipse((x-1.5,y-1.5,x+1.5,y+1.5),c)
    for x,c in((9,GN),(15,R),(21,GN)): d.rectangle((x,21,x+2,22),c)
    star(d,*[(8,14),(16,10),(24,14),(20,19)][f],True,W)
@icon
def phone(d,f):
    s=[-1,1,-1,0][f]
    d.rounded_rectangle((9+s,3,22+s,29),3,G); d.rectangle((11+s,6,20+s,23),NB); d.rectangle((14+s,26,17+s,27),D); d.line((14+s,4,17+s,4),D)
    d.ellipse((12+s,10,19+s,17),GN); d.line((14+s,12,14+s,14),W); d.line((14+s,14,17+s,15),W); d.point((17+s,14),W); d.point((15+s,12),W)
    if f<3:
        for r in(3,6): 
            d.arc((24-r,8-r//2,26+r,12+r),-50,50,Y); d.arc((5-r,8-r//2,7+r,12+r),130,230,Y)
NAMES=[k.rstrip('_') for k in I]
def frames(name):
    fn=I.get(name) or I[name+'_']; out=[]
    for f in range(4):
        i,d=new(); fn(d,f); out.append(i)
    return out
def export(folder):
    h = ["// Pixel pictures: 32 x 32 pixels, 4 bits per pixel, 4 frames each. Made by tools/make_icons.py.", "#pragma once", "#include <stdint.h>", "enum Icon {"]
    h += [f"  ICON_{n.upper()}," for n in NAMES] + ["  ICON_COUNT", "};", "static const int ICON_SIZE = 32, ICON_FRAMES = 4;", "extern const uint8_t ICON_COLORS[16][3];",
          "extern const uint8_t ICON_DATA[ICON_COUNT][ICON_FRAMES][ICON_SIZE * ICON_SIZE / 2];", ""]
    c = ['#include "icons.h"', "const uint8_t ICON_COLORS[16][3] = {" + ", ".join("{%d,%d,%d}" % p for p in P) + "};",
         "const uint8_t ICON_DATA[ICON_COUNT][ICON_FRAMES][ICON_SIZE * ICON_SIZE / 2] = {"]
    for n in NAMES:
        c.append(" {  // " + n)
        for f in frames(n):
            p = f.tobytes()
            c.append("  {" + ",".join(str(p[i] << 4 | p[i + 1]) for i in range(0, 1024, 2)) + "},")
        c.append(" },")
    (folder / "icons.h").write_text("\n".join(h))
    (folder / "icons.cpp").write_text("\n".join(c) + "\n};\n")


def preview(path):
    sheets = []
    for f in range(4):
        s = Image.new("RGB", (6 * 140 + 10, 3 * 140 + 10), (18, 20, 26))
        for n, k in enumerate(NAMES[:18]):
            s.paste(frames(k)[f].convert("RGB").resize((128, 128), 0), (12 + n % 6 * 140, 12 + n // 6 * 140))
        sheets.append(s)
    sheets[0].save(path, save_all=True, append_images=sheets[1:], duration=250, loop=0)


if __name__ == "__main__":
    root = Path(__file__).resolve().parent.parent
    export(root / "firmware" / "LyricHologramCube")
    preview(root / "docs" / "images" / "pictures.gif")
    print(len(NAMES), "pictures written")
