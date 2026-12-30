"""Turns a TTF font into the format used by the firmware.

Needs:  pip install pillow fonttools
Start:  python3 tools/make_font.py tools/PermanentMarker-Regular.ttf firmware/LyricHologramCube 40 33 27 22 18
"""
import struct,sys
from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont
def vlw(path,size,chars):
    f=ImageFont.truetype(path,size); cmap=TTFont(path).getBestCmap(); g=[]
    for c in chars:
        if c not in cmap or c==32: continue
        x0,y0,x1,y1=f.getbbox(chr(c),anchor="ls"); adv=round(f.getlength(chr(c)))
        w,h=x1-x0,y1-y0
        if w<=0 or h<=0: w=h=1; x0=0; y0=-1; px=b"\0"
        else:
            i=Image.new("L",(w,h)); ImageDraw.Draw(i).text((-x0,-y0),chr(c),font=f,fill=255,anchor="ls"); px=i.tobytes()
        g.append((c,h,w,adv,-y0,x0,px))
    cap=-f.getbbox("H",anchor="ls")[1]
    out=struct.pack(">6i",len(g),11,size,0,cap,size//5)
    for c,h,w,a,dy,dx,px in g: out+=struct.pack(">7i",c,h,w,a,dy,dx,0)
    return out+b"".join(x[6] for x in g),len(g),cap
CH=list(range(0x21,0x7F))+list(range(0xA1,0x180))+[0x2010,0x2011,0x2013,0x2014,0x2018,0x2019,0x201A,0x201C,0x201D,0x201E,0x2026]
if __name__=="__main__":
    path,out,sizes=sys.argv[1],sys.argv[2],[int(x) for x in sys.argv[3:]]
    h=["// Permanent Marker by Font Diner, Apache License 2.0 (see FONT_LICENSE.txt). Made by tools/make_font.py.","#pragma once","#include <stdint.h>",f"static const int LYRIC_FONT_COUNT = {len(sizes)};  // largest first","struct LyricFont { const uint8_t* data; uint32_t size; int capHeight; };","extern const LyricFont LYRIC_FONTS[LYRIC_FONT_COUNT];",""]
    c=['#include "lyric_fonts.h"']; t=[]
    for s in sizes:
        d,n,cap=vlw(path,s,CH); print(s,n,"glyphs",len(d),"bytes, cap",cap)
        c.append(f"static const uint8_t FONT_{s}[] = {{"); c+=[",".join(map(str,d[i:i+64]))+"," for i in range(0,len(d),64)]; c.append("};"); t.append(f"{{FONT_{s}, sizeof(FONT_{s}), {cap}}}")
    c.append("const LyricFont LYRIC_FONTS[LYRIC_FONT_COUNT] = {"+", ".join(t)+"};")
    open(out+"/lyric_fonts.h","w").write("\n".join(h)); open(out+"/lyric_fonts.cpp","w").write("\n".join(c)+"\n")
