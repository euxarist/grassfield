#!/usr/bin/env python3
"""Grassfield mark "Horizon" (owner's choice of 2026-12-13): writes the two logo files on the 24-unit grid and the brand
kit's symbols and lockups, from one geometry.

  python3 -I branding/brandkit-proposal/build-horizon.py --check   exit 1 if a committed file differs (`just check-brand`)
  python3 -I branding/brandkit-proposal/build-horizon.py     rewrite branding/icons/symbolic/grassfield-logo{,-full}.svg,
      ui/Grassfield/Ui/mark/grassfield-mark-hills{,-optical}.svg and branding/brandkit-proposal/assets/*.svg
      (the PNG exports: rsvg-convert -w 1024)

The UI draws the mark with GrassfieldMark (ui/Grassfield/Ui/GrassfieldMark.qml): the hills from a hills-only file (its
viewBox the mark's width by the hills' height, so the baseline is its bottom edge) and the horizon line as a rounded
rectangle on whole device pixels at every size and scale; one static file cannot put the line on whole pixels at 16, 20, 30
and 40 px at once. Its proportions are the `mark.*` tokens of ui/tokens/tokens.json: `--check` also fails when they differ
from this geometry.

Horizon mark as one filled path (true holes, no background-coloured shapes), on the 24-unit grid.
Built on a 100-unit design grid: two bell-shaped hills (cubic Beziers), the mist cut = the front hill's right flank
offset outward by `mist` and continued straight below the baseline, the horizon line a fully rounded bar."""
import json
import math
import re
import sys

def bez(p0,p1,p2,p3,n):
    out=[]
    for i in range(n+1):
        t=i/n; u=1-t
        out.append((u**3*p0[0]+3*u*u*t*p1[0]+3*u*t*t*p2[0]+t**3*p3[0], u**3*p0[1]+3*u*u*t*p1[1]+3*u*t*t*p2[1]+t**3*p3[1]))
    return out
def dbez(p0,p1,p2,p3,t):
    u=1-t
    return (3*u*u*(p1[0]-p0[0])+6*u*t*(p2[0]-p1[0])+3*t*t*(p3[0]-p2[0]), 3*u*u*(p1[1]-p0[1])+6*u*t*(p2[1]-p1[1])+3*t*t*(p3[1]-p2[1]))

def seg_inter(a,b,c,d):
    r=(b[0]-a[0],b[1]-a[1]); s=(d[0]-c[0],d[1]-c[1]); den=r[0]*s[1]-r[1]*s[0]
    if abs(den)<1e-12: return None
    t=((c[0]-a[0])*s[1]-(c[1]-a[1])*s[0])/den; u=((c[0]-a[0])*r[1]-(c[1]-a[1])*r[0])/den
    return (t,u) if 0<=t<=1 and 0<=u<=1 else None

GEOM={
 'full':dict(base=68, back=[((26,68),(42,66),(50,28),(68,28)),((68,28),(84,28),(88,64),(98,68))],
             front=[((2,68),(16,66),(20,42),(33,42)),((33,42),(45,42),(50,56),(58,68))], mist=3.5, line=(76,7)),
 'optical':dict(base=66, back=[((30,66),(44,64),(50,26),(68,26)),((68,26),(84,26),(88,62),(98,66))],
             front=[((2,66),(16,64),(20,40),(34,40)),((34,40),(46,40),(52,54),(60,66))], mist=8.5, line=(75,10)),
}
N=160
def shapes(g):
    base=g['base']; r=g['mist']
    front=[]
    for i,s in enumerate(g['front']): front+=bez(*s,N)[(1 if i else 0):]
    # offset of the right flank (front[1]) outward, then its straight continuation past the foot
    s=g['front'][1]; off=[]
    for i in range(N+1):
        t=i/N; p=bez(*s,N)[i]; d=dbez(*s,t)
        L=math.hypot(*d) or 1; n=(d[1]/L,-d[0]/L)      # right-hand normal = away from the hill
        off.append((p[0]+n[0]*r,p[1]+n[1]*r))
    d=dbez(*s,1); L=math.hypot(*d); d=(d[0]/L,d[1]/L)
    e=off[-1]; k=(base-e[1])/d[1]; P2=(e[0]+d[0]*k, base)   # where the cut meets the baseline
    off.append(P2)
    # back outline polyline, then where the cut enters it (first crossing from the peak side)
    back=[]
    for i,sg in enumerate(g['back']): back+=bez(*sg,N)[(1 if i else 0):]
    hit=None
    for i in range(len(off)-1):
        for j in range(len(back)-1):
            x=seg_inter(off[i],off[i+1],back[j],back[j+1])
            if x: hit=(i,j,x); break
        if hit: break
    i,j,(t,u)=hit
    P1=(off[i][0]+(off[i+1][0]-off[i][0])*t, off[i][1]+(off[i+1][1]-off[i][1])*t)
    visible=[P1]+back[j+1:]+[(back[-1][0],base),P2]+list(reversed(off[i+1:-1]))
    return front, visible
def bar(y,h,x0=2,x1=98):
    r=h/2; return (x0+r,y,x1-r,y+h,r)

def hills_path(kind, s, tx, ty):
    """The front hill and the visible part of the far hill, as path data (design grid scaled by s, moved by tx, ty)."""
    g=GEOM[kind]; front,vis=shapes(g)
    f=lambda p: f'{p[0]*s+tx:.3f} {p[1]*s+ty:.3f}'
    def poly(pts):
        out=[pts[0]]
        for p in pts[1:]:
            if math.hypot(p[0]-out[-1][0],p[1]-out[-1][1])*s>0.02: out.append(p)
        if math.hypot(out[-1][0]-out[0][0],out[-1][1]-out[0][1])*s<=0.02: out.pop()
        return 'M'+f(out[0])+'L'+' '.join(f(p) for p in out[1:])+'Z'
    return poly(front)+poly(vis)

def path(kind, s, tx, ty, line=None):
    """The mark as one path: the front hill, the visible part of the far hill, the horizon line. `line` (y0, y1), on the
    24 grid, replaces the design line with a bar on whole pixels (the optical version)."""
    g=GEOM[kind]
    y,h=g['line']
    xa=2*s+tx; xb=98*s+tx
    ya,yb=(line if line else (y*s+ty,(y+h)*s+ty))
    R=(yb-ya)/2
    barp=(f'M{xa+R:.3f} {ya:.3f}H{xb-R:.3f}A{R:.3f} {R:.3f} 0 0 1 {xb-R:.3f} {yb:.3f}'
          f'H{xa+R:.3f}A{R:.3f} {R:.3f} 0 0 1 {xa+R:.3f} {ya:.3f}Z')
    return hills_path(kind,s,tx,ty)+barp

# The two versions on the 24 grid (the design grid at S24): the hills' foot and the line (y0, y1).
S24=0.235
GRID24={
    # the hills' foot on y 13.5 and the line on 15..18: at 16 px a 2 px line on whole pixels, 1 px of mist above it
    'optical':dict(foot=13.5, line=(15,18)),
    # the hills' foot on y 15 and the line on 16.5..18: whole pixels at 32 and 64 px, the space above the line as thick
    # as the line
    'full':dict(foot=15, line=(16.5,18)),
}

def svg24(kind, fill='#000'):
    s=S24
    tx=(24-96*s)/2-2*s
    g=GRID24[kind]
    d=path(kind,s,tx,g['foot']-GEOM[kind]['base']*s,line=g['line'])
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="{fill}" d="{d}"/></svg>\n'


def hills_top(kind):
    """The highest point of the hills on the design grid (the far hill's summit)."""
    front,vis=shapes(GEOM[kind])
    return min(p[1] for p in front+vis)


def hills_svg(kind):
    """The hills alone, without the line (GrassfieldMark): one filled path of the two shapes on the design grid, its viewBox
    the mark's width (x 2 to 98) by the hills' height, so the baseline is the bottom edge. preserveAspectRatio="none": the
    component decodes it at whole device pixels in both directions and the baseline stays on the bottom row."""
    top=hills_top(kind)
    d=hills_path(kind, 1, -2, -top)
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 96 {GEOM[kind]["base"]-top:g}" preserveAspectRatio="none">'
            f'<path fill="#000" d="{d}"/></svg>\n')


def mark_tokens():
    """The `mark.*` tokens GrassfieldMark draws with, as shares of the mark's width: the hills' height, the gap under them
    and the line's thickness of each version (the 24-grid files' proportions)."""
    out={}
    width=96*S24
    for kind in ('optical','full'):
        g=GRID24[kind]; y0,y1=g['line']
        out[f'{kind}Hills']=(GEOM[kind]['base']-hills_top(kind))/96
        out[f'{kind}Gap']=(y0-g['foot'])/width
        out[f'{kind}Line']=(y1-y0)/width
    return out

from pathlib import Path

INK, GREEN, WHITE = '#0C1A15', '#27723F', '#FFFFFF'   # color.brand.ink, color.brand.green (ui/tokens/tokens.json)
# The name "Grassfield" as outlines of Fraunces (ui/Grassfield/Ui/fonts/Fraunces-VF.ttf: weight 500, SOFT 50, WONK 0, optical size
# 144; cahier R-5.3.2 and Q-106), its left edge on x 0 and its baseline on y 0, 869 units wide. No font is needed to show it.
NAME_WIDTH = 869.2
NAME = (
    'M128 -3.1Q128 0 127 1.4Q125.9 2.7 123.6 2.7Q122 2.7 119.8 1Q117.6 -0.7 115.3 -2.9Q113 -5.1 110.8 -6.8Q108.6 -8.5 106.9 '
    '-8.5Q105.6 -8.5 103.1 -6.9Q100.5 -5.3 96.3 -3.1Q92.1 -1 85.9 0.6Q79.7 2.2 71 2.2Q54.8 2.2 41.7 -3.5Q28.6 -9.1 19.3 '
    '-19.5Q10 -29.8 5 -44Q0 -58.2 0 -75.3Q0 -93.1 5.5 -107.9Q11.1 -122.7 21.1 -133.5Q31.1 -144.3 44.6 -150.2Q58.2 -156.1 '
    '74.2 -156.1Q85 -156.1 91.7 -153.9Q98.5 -151.7 102.2 -149.4Q105.9 -147.1 107.5 -147.1Q109.2 -147.1 111.1 -149.4Q113.1 '
    '-151.6 115.1 -153.8Q117.1 -156 119 -156Q120.3 -156 121.1 -155.1Q121.9 -154.2 122.6 -151.5L131.9 -110.5Q132.4 -108.8 '
    '131.8 -107.5Q131.1 -106.2 129.5 -105.8Q127.9 -105.5 126.6 -106.2Q125.2 -106.9 124.4 -108.7Q118.7 -123.4 111.5 '
    '-132.2Q104.2 -141 95.3 -144.9Q86.5 -148.7 76.1 -148.7Q62 -148.7 51.1 -140.6Q40.2 -132.5 33.9 -117.1Q27.7 -101.7 27.7 '
    '-79.8Q27.7 -57.2 34.5 -41Q41.3 -24.9 52.8 -16.2Q64.4 -7.5 78.3 -7.5Q83.4 -7.5 88 -8.6Q92.5 -9.6 96 -11.6Q99.5 -13.6 '
    '101.5 -16.5Q103.5 -19.4 103.5 -23V-55.2Q103.5 -57.4 102.3 -58.5Q101.2 -59.6 98.8 -60.1L88.4 -61.5Q86.7 -62.1 85.7 '
    '-62.9Q84.7 -63.8 84.7 -65.3Q84.7 -66.9 85.8 -67.8Q86.8 -68.8 88.9 -68.8H137.5Q139.7 -68.8 140.7 -67.8Q141.7 -66.9 '
    '141.7 -65.3Q141.7 -63.9 140.9 -63.1Q140.1 -62.2 138.5 -61.6L132.1 -60.4Q130.2 -59.9 129.1 -58.7Q128 -57.5 128 '
    '-55.2ZM180.9 -53.7Q180.9 -68.6 184.9 -78.5Q188.9 -88.4 195.4 -93.3Q201.9 -98.2 209.3 -98.2Q217.7 -98.2 222.2 '
    '-93.1Q226.7 -88.1 226.7 -78.6Q226.7 -70.8 223.4 -67.1Q220.2 -63.3 215.1 -63.3Q210.1 -63.3 207.6 -66Q205 -68.7 204.9 '
    '-73.9L204.9 -77.3Q204.8 -80.7 203.4 -82.4Q201.9 -84.1 198.7 -84.1Q194.8 -84.1 191.3 -80.7Q187.8 -77.3 185.6 '
    '-70.6Q183.4 -63.8 183.4 -53.8ZM182.7 -93.2M183.4 -63.5V-13.4Q183.4 -10.9 184.3 -9.5Q185.3 -8 187.5 -7.7L196.6 '
    '-6.4Q198.3 -6.1 199 -5.2Q199.7 -4.3 199.7 -3.1Q199.7 -1.7 198.8 -0.8Q197.9 0 196.1 0H152.7Q151 0 150 -0.8Q149.1 -1.7 '
    '149.1 -3.1Q149.1 -4.3 149.8 -5.1Q150.4 -5.9 151.7 -6.5L156.7 -7.4Q158.5 -7.9 159.3 -9.2Q160 -10.4 160 -12.9V-78.9Q160 '
    '-81 159.5 -81.9Q158.9 -82.8 157.4 -83.1L150.8 -83.3Q149.6 -83.7 149 -84.4Q148.4 -85.1 148.4 -86.2Q148.4 -87.3 149.2 '
    '-88.2Q149.9 -89.1 151.8 -89.7L174.1 -96.1Q176.2 -96.9 177.5 -97.1Q178.7 -97.4 179.6 -97.4Q181 -97.4 181.8 -96.4Q182.6 '
    '-95.5 182.7 -93.2ZM290.7 -11.9V-13.7L289.2 -13.6V-75.3Q289.2 -83.7 285.4 -88.1Q281.7 -92.5 274.8 -92.5Q267.8 -92.5 '
    '264.3 -89.3Q260.7 -86.1 260.7 -81.7V-75.2Q260.7 -69.7 257.3 -66.4Q254 -63.2 248.2 -63.2Q243.4 -63.2 240.7 -65.9Q238.1 '
    '-68.6 238.1 -73.5Q238.1 -79.7 242.7 -85.4Q247.3 -91.1 256.3 -94.7Q265.2 -98.3 278.4 -98.3Q295.4 -98.3 304 -90.8Q312.6 '
    '-83.4 312.6 -70V-15.8Q312.6 -12.5 313.8 -10.8Q315 -9.1 317.3 -9.1Q319 -9.1 320.3 -9.9Q321.5 -10.8 322.1 -12.6Q322.3 '
    '-13.1 322.7 -13.4Q323.1 -13.6 323.6 -13.6Q324.5 -13.6 325 -12.9Q325.4 -12.2 325.4 -11Q325.4 -8.2 323.5 -5.2Q321.5 -2.2 '
    '317.6 -0.1Q313.6 2.1 307.6 2.1Q299.5 2.1 295.1 -1.8Q290.7 -5.6 290.7 -11.9ZM233.4 -21.6Q233.4 -34.1 243.7 -41.6Q254 '
    '-49.1 273.6 -49.1Q279.8 -49.1 284.8 -48Q289.7 -46.9 293.6 -45.1L292.1 -40.3Q288.3 -42 284.3 -43Q280.3 -44 275.5 '
    '-44Q266.7 -44 261.8 -39.1Q256.9 -34.2 256.9 -25.5Q256.9 -17.1 261.3 -12.7Q265.7 -8.2 272.8 -8.2Q278.4 -8.2 283.5 '
    '-10.8Q288.6 -13.4 292.1 -18L293.8 -13.7Q288.8 -6.2 280.2 -2Q271.5 2.1 261.3 2.1Q248.6 2.1 241 -4.5Q233.4 -11 233.4 '
    '-21.6ZM371.2 -4.1Q378.7 -4.1 382.9 -7.9Q387.1 -11.7 387.1 -17.7Q387.1 -21.8 385.3 -25Q383.5 -28.2 378.9 -30.9Q374.4 '
    '-33.7 366.4 -36.1Q353.1 -40.1 345.5 -44.9Q337.9 -49.7 334.7 -55.8Q331.6 -61.9 331.6 -69.9Q331.6 -82.9 340.6 '
    '-90.6Q349.6 -98.4 366.1 -98.4Q372.5 -98.4 376.8 -97.1Q381 -95.9 383.5 -94.6Q386.1 -93.4 387.3 -93.4Q388.5 -93.4 390.2 '
    '-94.6Q391.9 -95.9 393.6 -97.1Q395.4 -98.4 396.8 -98.4Q398 -98.4 398.9 -97.7Q399.9 -96.9 400.5 -94.6L406 -71.9Q406.8 '
    '-69.2 406.5 -67.5Q406.2 -65.7 404.7 -65.1Q403.2 -64.5 401.7 -65.1Q400.2 -65.8 399 -67.6Q394.2 -76.7 389.3 -82.1Q384.4 '
    '-87.4 379 -89.8Q373.5 -92.1 367.2 -92.1Q358.6 -92.1 354.2 -88.1Q349.9 -84 349.9 -77.8Q349.9 -73.6 351.9 -70.2Q353.9 '
    '-66.7 359 -63.8Q364.1 -60.9 373.3 -58.4Q384.6 -55.2 391.7 -50.8Q398.9 -46.3 402.2 -40.2Q405.5 -34.1 405.5 -26.2Q405.5 '
    '-17.7 401.4 -11.3Q397.2 -4.9 389.7 -1.3Q382.3 2.3 372.5 2.3Q365.9 2.3 361.7 0.7Q357.4 -0.9 355 -2.5Q352.7 -4.1 351.7 '
    '-4.1Q350.7 -4.1 349.3 -2.6Q347.9 -1 346.3 0.5Q344.8 2 343.3 2Q342.1 2 341.3 1.2Q340.4 0.4 340 -1.7L335.6 -23Q335 -26.3 '
    '335.2 -27.9Q335.5 -29.5 337.1 -30Q338.5 -30.5 339.9 -29.7Q341.3 -29 342.5 -26.9Q349 -14.5 356.1 -9.3Q363.3 -4.1 371.2 '
    '-4.1ZM456 -4.1Q463.5 -4.1 467.7 -7.9Q471.9 -11.7 471.9 -17.7Q471.9 -21.8 470.1 -25Q468.3 -28.2 463.8 -30.9Q459.2 -33.7 '
    '451.2 -36.1Q437.9 -40.1 430.3 -44.9Q422.7 -49.7 419.5 -55.8Q416.4 -61.9 416.4 -69.9Q416.4 -82.9 425.4 -90.6Q434.4 '
    '-98.4 450.9 -98.4Q457.4 -98.4 461.6 -97.1Q465.8 -95.9 468.3 -94.6Q470.9 -93.4 472.1 -93.4Q473.3 -93.4 475 -94.6Q476.7 '
    '-95.9 478.4 -97.1Q480.2 -98.4 481.6 -98.4Q482.8 -98.4 483.7 -97.7Q484.7 -96.9 485.3 -94.6L490.8 -71.9Q491.6 -69.2 '
    '491.3 -67.5Q491 -65.7 489.5 -65.1Q488 -64.5 486.5 -65.1Q485 -65.8 483.8 -67.6Q479.1 -76.7 474.1 -82.1Q469.2 -87.4 '
    '463.8 -89.8Q458.3 -92.1 452 -92.1Q443.4 -92.1 439 -88.1Q434.7 -84 434.7 -77.8Q434.7 -73.6 436.7 -70.2Q438.7 -66.7 '
    '443.8 -63.8Q448.9 -60.9 458.1 -58.4Q469.4 -55.2 476.6 -50.8Q483.7 -46.3 487 -40.2Q490.4 -34.1 490.4 -26.2Q490.4 -17.7 '
    '486.2 -11.3Q482 -4.9 474.5 -1.3Q467.1 2.3 457.3 2.3Q450.8 2.3 446.5 0.7Q442.2 -0.9 439.9 -2.5Q437.5 -4.1 436.5 '
    '-4.1Q435.5 -4.1 434.1 -2.6Q432.7 -1 431.1 0.5Q429.6 2 428.1 2Q426.9 2 426.1 1.2Q425.2 0.4 424.8 -1.7L420.4 -23Q419.8 '
    '-26.3 420 -27.9Q420.3 -29.5 421.9 -30Q423.3 -30.5 424.7 -29.7Q426.1 -29 427.3 -26.9Q433.8 -14.5 441 -9.3Q448.1 -4.1 '
    '456 -4.1ZM537.6 -13.1Q537.6 -10.7 538.5 -9.4Q539.4 -8 541.7 -7.7L552.4 -6.5Q554.2 -6.3 555 -5.4Q555.9 -4.5 555.9 '
    '-3.1Q555.9 0 552.4 0H504.9Q503.4 0 502.5 -0.8Q501.6 -1.6 501.6 -3Q501.6 -4.3 502.3 -5.2Q503 -6 504.5 -6.4L510.6 '
    '-7.6Q512.7 -8.1 513.6 -9.4Q514.6 -10.6 514.6 -12.9V-82.7Q514.6 -84.6 513.8 -85.6Q513 -86.6 510.8 -87.3L502.5 '
    '-89.3Q500.6 -90.1 499.8 -91Q499 -91.9 499 -93.2Q499 -94.4 499.9 -95.2Q500.7 -96 502.2 -96H518.7L514.8 -93V-95.8Q514.8 '
    '-99.6 513.2 -103.2Q511.6 -106.8 509.6 -110.6Q507.5 -114.5 506 -119.1Q504.4 -123.7 504.4 -129.4Q504.4 -142.1 512.5 '
    '-149.7Q520.7 -157.4 535 -157.4Q543.8 -157.4 549.7 -154.4Q555.7 -151.5 558.7 -146.6Q561.7 -141.8 561.7 -136Q561.7 '
    '-130.1 558.8 -127.1Q555.9 -124.1 551.4 -124.1Q546.5 -124.1 543.5 -127.3Q540.5 -130.5 540.5 -136.1V-142.7Q540.5 -147 '
    '538.4 -149.3Q536.3 -151.6 531.9 -151.6Q525.8 -151.6 522.4 -147.6Q519 -143.6 519 -136.5Q519 -131.7 520.7 -127.3Q522.5 '
    '-122.9 525.2 -118.8Q527.8 -114.7 530.5 -110.9Q533.1 -107 534.9 -103.2Q536.7 -99.4 536.7 -95.6V-92.3L534.1 '
    '-96H555.1Q556.9 -96 557.9 -95.3Q558.8 -94.6 558.8 -93.3Q558.8 -91.1 557 -89.8Q555.2 -88.5 551.4 -88.5H537.6ZM598.4 '
    '-93.8V-13.1Q598.4 -10.4 599.2 -9.2Q599.9 -7.9 601.8 -7.4L606.7 -6.4Q608 -5.9 608.6 -5.1Q609.2 -4.3 609.2 -3.1Q609.2 '
    '-1.6 608.3 -0.8Q607.4 0 605.7 0H567.6Q565.9 0 565 -0.8Q564.1 -1.6 564.1 -3.1Q564.1 -4.2 564.7 -5Q565.3 -5.8 566.6 '
    '-6.4L571.7 -7.4Q573.5 -7.9 574.3 -9.2Q575.1 -10.4 575.1 -13V-78.8Q575.1 -80.8 574.5 -81.6Q573.9 -82.5 572.4 '
    '-82.8L565.9 -83Q564.6 -83.4 564 -84.1Q563.5 -84.9 563.5 -85.9Q563.5 -87.1 564.2 -87.9Q565 -88.8 566.8 -89.4L588.8 '
    '-96.2Q591.3 -97.1 592.5 -97.4Q593.8 -97.7 594.9 -97.7Q596.6 -97.7 597.5 -96.6Q598.4 -95.6 598.4 -93.8ZM585.8 '
    '-113.9Q579.1 -113.9 575 -118Q570.9 -122.2 570.9 -128.6Q570.9 -135 575 -139.2Q579.1 -143.3 585.8 -143.3Q592.5 -143.3 '
    '596.7 -139.2Q600.8 -135 600.8 -128.6Q600.8 -122.2 596.7 -118Q592.5 -113.9 585.8 -113.9ZM702.8 -59.5Q702.8 -55.7 700.7 '
    '-53.6Q698.6 -51.6 694.7 -51.6H631.8V-57.4H675.1Q679 -57.4 679 -61.4Q679 -75.8 673.7 -83.5Q668.4 -91.1 660.3 '
    '-91.1Q653.5 -91.1 648.4 -87Q643.3 -82.8 640.5 -74.9Q637.7 -66.9 637.7 -55.4Q637.7 -34.6 646.8 -23.8Q656 -13.1 670.6 '
    '-13.1Q680.9 -13.1 688.2 -18.5Q695.5 -23.9 697.7 -32.3Q698.5 -33.5 699.2 -33.9Q699.9 -34.3 700.6 -34.3Q701.5 -34.3 '
    '702.1 -33.6Q702.6 -32.9 702.5 -31.4Q701.9 -22.2 696.6 -14.6Q691.2 -7 682.3 -2.4Q673.4 2.2 661.8 2.2Q648 2.2 637.7 '
    '-3.9Q627.4 -10 621.8 -21Q616.1 -32 616.1 -46.6Q616.1 -61.6 621.8 -73.3Q627.5 -84.9 638.1 -91.6Q648.7 -98.3 663.3 '
    '-98.3Q675.2 -98.3 684.1 -93.3Q693 -88.2 697.9 -79.4Q702.8 -70.7 702.8 -59.5ZM746.3 -158.7V-13.1Q746.3 -10.4 747 '
    '-9.2Q747.8 -7.9 749.6 -7.4L754.6 -6.4Q755.9 -5.9 756.5 -5.1Q757.1 -4.3 757.1 -3.1Q757.1 -1.6 756.2 -0.8Q755.3 0 753.6 '
    '0H715.4Q713.8 0 712.9 -0.8Q712 -1.6 712 -3.1Q712 -4.2 712.6 -5.1Q713.3 -5.9 714.6 -6.5L719.6 -7.4Q721.4 -7.9 722.2 '
    '-9.2Q722.9 -10.4 722.9 -13V-143.6Q722.9 -145.6 722.3 -146.5Q721.7 -147.4 720.3 -147.7L713.8 -147.9Q712.5 -148.3 711.9 '
    '-149Q711.3 -149.7 711.3 -150.8Q711.3 -152 712.1 -152.8Q712.9 -153.6 714.7 -154.3L736.7 -161.1Q739.2 -162 740.4 '
    '-162.3Q741.7 -162.6 742.8 -162.6Q744.5 -162.6 745.4 -161.5Q746.3 -160.4 746.3 -158.7ZM835.5 -15.9M835 -16.7V-143.6Q835 '
    '-145.6 834.4 -146.5Q833.8 -147.4 832.4 -147.7L825.9 -147.9Q824.6 -148.3 824 -149Q823.4 -149.7 823.4 -150.8Q823.4 -152 '
    '824.2 -152.8Q825 -153.6 826.8 -154.3L848.8 -161.1Q851.2 -162 852.5 -162.3Q853.8 -162.6 854.9 -162.6Q856.6 -162.6 857.5 '
    '-161.5Q858.4 -160.4 858.4 -158.7V-13.1Q858.4 -10.4 859.2 -9.2Q860 -7.9 861.7 -7.4L866.7 -6.4Q868 -5.8 868.6 -5Q869.2 '
    '-4.3 869.2 -3.1Q869.2 -1.6 868.3 -0.8Q867.4 0 865.7 0H843Q839.7 0 837.6 -2Q835.5 -4.1 835.5 -7.6ZM765 -45.6Q765 -62.3 '
    '771.1 -74.1Q777.1 -85.8 787.3 -92Q797.6 -98.2 810.2 -98.2Q821.6 -98.2 829.8 -93.1Q838 -87.9 843 -79L838.9 -73.7Q834.9 '
    '-81.6 828.7 -85.7Q822.5 -89.8 814.7 -89.8Q807.5 -89.8 801.6 -85.3Q795.8 -80.8 792.4 -71.5Q788.9 -62.2 788.9 -48Q788.9 '
    '-34.8 792.1 -25.9Q795.3 -17 800.9 -12.5Q806.5 -8.1 813.6 -8.1Q820.6 -8.1 826.9 -12Q833.3 -16 838.5 -24.1L841.1 '
    '-20Q833.3 -8.8 824.3 -3.3Q815.4 2.2 804.5 2.2Q793 2.2 784.1 -3.6Q775.1 -9.4 770.1 -20.2Q765 -30.9 765 -45.6Z')


def name_path(k, tx, ty):
    """The name scaled by k, its left edge on tx and its baseline on ty."""
    out = []
    for c, args in re.findall(r'([MLHVQZ])([^MLHVQZ]*)', NAME):
        v = [float(z) for z in args.split()]
        if c == 'V':
            v = [z * k + ty for z in v]
        else:
            v = [z * k + (ty if i % 2 else tx) for i, z in enumerate(v)]
        out.append(c + ' '.join(f'{z:.1f}' for z in v))
    return ''.join(out)


def kit():
    """The brand kit: the symbol alone (1000 units wide, centred) and the two lockups with the name in Fraunces, outlined (Q-106);
    in the horizontal lockup the hills' foot sits on the name's baseline."""
    out = {}
    s = 1000 / 96
    for n, c in (('black', INK), ('green', GREEN), ('white', WHITE)):
        out[f'symbol-{n}'] = ('-50 -50 1100 1100', f'<path fill="{c}" d="{path("full", s, -2 * s, 500 - 55.5 * s)}"/>')
    # Margins of 70 at the sides; the mark 430 wide, centred in the height; 76 between it and the name.
    s = 430 / 96
    ty = 275 - 55.5 * s
    name = name_path(1, 576, 68 * s + ty)
    for n, c in (('black', INK), ('white', WHITE)):
        out[f'lockup-horizontal-{n}'] = (f'0 0 {576 + NAME_WIDTH + 70:.0f} 550', f'<path fill="{c}" d="{path("full", s, 70 - 2 * s, ty)}"/>'
                                         f'<path fill="{c}" d="{name}"/>')
    # The mark 700 wide over the name, 664 wide, both centred.
    s = 700 / 96
    ty = 490 - 55.5 * s
    k = 0.7637
    name = name_path(k, 500 - NAME_WIDTH * k / 2, 905)
    for n, c in (('black', INK), ('white', WHITE)):
        out[f'lockup-stacked-{n}'] = ('0 0 1000 1280', f'<path fill="{c}" d="{path("full", s, 150 - 2 * s, ty)}"/>'
                                      f'<path fill="{c}" d="{name}"/>')
    return out


def outputs(root):
    out = {}
    for rel, kind in (('branding/icons/symbolic/grassfield-logo.svg', 'optical'),
                      ('branding/icons/symbolic/grassfield-logo-full.svg', 'full')):
        out[root / rel] = svg24(kind)
    for rel, kind in (('ui/Grassfield/Ui/mark/grassfield-mark-hills-optical.svg', 'optical'),
                      ('ui/Grassfield/Ui/mark/grassfield-mark-hills.svg', 'full')):
        out[root / rel] = hills_svg(kind)
    for name, (vb, body) in kit().items():
        out[root / 'branding/brandkit-proposal/assets' / f'{name}.svg'] = (
            f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{vb}">{body}</svg>\n')
    return out


if __name__ == '__main__':
    root = Path(__file__).resolve().parents[2]
    check = sys.argv[1:] == ['--check']
    if sys.argv[1:] not in ([], ['--check']):
        sys.exit('usage: build-horizon.py [--check]')
    stale = []
    for path, text in outputs(root).items():
        if check:
            if not path.exists() or path.read_text() != text:
                stale.append(str(path.relative_to(root)))
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
    tokens = json.loads((root / 'ui/tokens/tokens.json').read_text(encoding='utf-8')).get('mark', {})
    drift = []
    for name, value in mark_tokens().items():
        have = tokens.get(name, {}).get('value')
        if not isinstance(have, (int, float)) or abs(have - round(value, 4)) > 1e-9:
            drift.append(f'mark.{name} is {have}, the geometry gives {value:.4f}')
    if drift:
        print('build-horizon: the mark.* tokens of ui/tokens/tokens.json differ from the geometry; write its values (four '
              'decimals) and run python3 ui/tools/gen-tokens.py: ' + '; '.join(drift))
    if stale:
        print('build-horizon: the mark drifted from its geometry; run python3 -I '
              'branding/brandkit-proposal/build-horizon.py and re-export the PNGs: ' + ', '.join(stale))
    if stale or drift:
        sys.exit(1)
    print('build-horizon: ok' if check else 'build-horizon: written')
