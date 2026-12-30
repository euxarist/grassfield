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
# The name "Grassfield" as outlines of Grassfield Sans (ui/Grassfield/Ui/fonts/GrassfieldSans-Regular.ttf: weight 500, optical
# size 72; cahier R-5.3.2 and Q-174), its left edge on x 0 and its baseline on y 0, 869 units wide. No font is needed to show it.
NAME_WIDTH = 869.2
NAME = (
    'M846.2 0L869.2 0Q868.4 -7.7 867.9 -17.8Q867.3 -27.9 866.9 -39.6Q866.5 -51.2 866.2 -63.6Q866 -76 865.8 -88.3Q865.7 '
    '-100.7 865.7 -112.3Q865.8 -123.9 865.8 -134Q865.9 -144.1 866 -151.9L839.1 -146.7Q841.1 -137.6 842.5 -125.8Q844 -114 '
    '844.9 -100.6Q845.3 -95.2 845.6 -89.7Q841.6 -93 837.5 -95Q832.5 -97.5 827.4 -98.7Q822.3 -99.9 817.7 -99.9Q808.2 -99.9 '
    '799.7 -97.2Q791.1 -94.5 784 -89.7Q776.9 -84.9 771.7 -78.4Q766.5 -71.8 763.7 -64Q760.9 -56.2 760.9 -47.4Q760.9 -37.3 '
    '764.2 -28.3Q767.4 -19.3 773.3 -12.5Q779.1 -5.8 786.7 -1.9Q794.4 2 803 2Q813.4 2 822.6 -1.4Q831.8 -4.8 840.1 -11Q843.4 '
    '-13.4 846.6 -16.2Q846.5 -7.3 846.2 0ZM221.5 -66.5Q226.3 -71.1 230.9 -75.2Q235.6 -79.3 240.4 -82.6Q245.3 -85.8 250.3 '
    '-87.7Q255.4 -89.6 260.8 -89.6Q266.8 -89.6 272 -87.6Q277.2 -85.5 281.2 -81.7Q285.2 -77.8 287.3 -72.5Q289.5 -67.1 289.5 '
    '-60.6Q289.5 -59.2 289.5 -57.8Q288.2 -57.7 286.8 -57.6Q279.6 -57.2 271.7 -56.6Q263.8 -56 255.9 -54.8Q248 -53.7 240.8 '
    '-51.6Q233.6 -49.4 228 -46Q222.4 -42.5 219.2 -37.4Q215.9 -32.3 215.9 -24.9Q215.9 -19.1 218.3 -14.2Q220.6 -9.3 224.8 '
    '-5.6Q229 -2 234.7 0Q240.3 2 246.7 2Q253.4 2 259.7 0.4Q266 -1.3 272.3 -4.5Q278.6 -7.8 285.3 -12.6Q287.1 -13.9 289 '
    '-15.3Q288.7 -7 287.9 0L312.8 0Q311.1 -7.8 310.3 -16.7Q309.5 -25.5 309.4 -36.8Q309.3 -48 309.3 -62.6Q309.3 -70.4 306.1 '
    '-77.2Q302.9 -84 296.9 -89Q290.8 -94.1 282.5 -97Q274.2 -99.9 264.1 -99.9Q253.7 -99.9 243.9 -96.7Q234.1 -93.5 225.5 '
    '-87.4ZM118.9 -97.9L121.5 -125.3Q111 -133 99.1 -137.1Q87.1 -141.2 73.8 -141.2Q61.6 -141.2 50.5 -137.5Q39.3 -133.8 30.1 '
    '-127.3Q20.9 -120.7 14.2 -111.6Q7.5 -102.4 3.8 -91.4Q0 -80.4 0 -68.1Q0 -56.4 3.8 -45.9Q7.5 -35.3 14.2 -26.6Q20.9 -17.9 '
    '30.1 -11.4Q39.3 -5 50.4 -1.5Q61.6 2 73.8 2Q89.1 2 102.8 -2.3Q116.5 -6.6 126.9 -13.9Q126.9 -22.2 127.1 -29.9Q127.2 '
    '-37.5 128.4 -44.9Q129.5 -52.2 132.7 -59.8L101.4 -57.8Q103.8 -51.2 104.5 -43.6Q105.2 -35.9 105.2 -27.7Q105.2 -21.6 '
    '105.2 -15.5Q104.9 -15.4 104.6 -15.2Q99.9 -13 96 -11.8Q92.1 -10.5 88.4 -10.1Q84.7 -9.7 80.7 -9.7Q71.3 -9.7 62.7 '
    '-12.7Q54.1 -15.8 47 -21.4Q39.8 -27.1 34.7 -34.7Q29.5 -42.4 26.5 -51.6Q23.6 -60.8 23.6 -71.1Q23.6 -81 26.2 -89.9Q28.7 '
    '-98.9 33.3 -106.4Q37.9 -114 44.1 -119.5Q50.3 -125.1 57.7 -128.1Q65 -131.1 73.3 -131.1Q77.9 -131.1 82.5 -129.6Q87.1 '
    '-128.2 91.6 -125.4Q96.2 -122.6 100.7 -118.6Q105.2 -114.6 109.7 -109.4Q114.2 -104.1 118.9 -97.9ZM704.3 -51L704.3 '
    '-58Q704.3 -67.4 700.7 -75.1Q697.1 -82.8 690.7 -88.4Q684.4 -94 676 -96.9Q667.7 -99.9 658.2 -99.9Q647.2 -99.9 637.8 '
    '-95.9Q628.4 -91.9 621.4 -84.8Q614.3 -77.8 610.3 -68.3Q606.3 -58.8 606.3 -48Q606.3 -37.5 610.4 -28.4Q614.4 -19.4 621.5 '
    '-12.5Q628.6 -5.6 638.1 -1.8Q647.6 2 658.6 2Q668.1 2 676.3 -1.3Q684.6 -4.6 691.4 -10Q698.3 -15.4 703.5 -22L700.5 '
    '-26.1Q695.9 -21.4 690.7 -17.5Q685.5 -13.6 679.9 -11.2Q674.3 -8.9 668.5 -8.9Q661.6 -8.9 655.5 -10.9Q649.4 -12.9 644.2 '
    '-16.5Q639 -20.2 635.3 -24.8Q631.6 -29.5 629.4 -34.8Q627.3 -40.2 627.3 -45.8ZM846.2 -73.4L846.2 -29.4Q842 -25.9 838.4 '
    '-22.8Q834.9 -19.6 831.7 -17Q828.6 -14.5 825.6 -12.7Q822.6 -10.9 819.3 -9.8Q816.1 -8.7 812.5 -8.7Q806.2 -8.7 800.6 '
    '-12Q795.1 -15.3 790.9 -21.1Q786.6 -26.9 784.3 -34.6Q781.9 -42.2 781.9 -50.9Q781.9 -59.3 784.6 -66.7Q787.3 -74 791.8 '
    '-79.5Q796.4 -85.1 802.5 -88.3Q808.6 -91.4 815.7 -91.4Q818.9 -91.4 822.3 -91.1Q825.8 -90.7 829.6 -89.1Q833.3 -87.5 '
    '837.5 -83.7Q841.6 -80 846.2 -73.4ZM506.1 0L532.2 0Q531 -5.8 530.3 -12.6Q529.6 -19.5 529.3 -28.1Q529 -36.6 529 '
    '-47.7L529 -90.4Q529.7 -90.4 530.3 -90.4Q535.5 -90.4 540.2 -90.1Q544.9 -89.7 548.5 -89.3Q552.1 -88.9 553.7 -88.3L554.9 '
    '-98.7L529 -98.3L529 -107Q529 -117.6 531.2 -125.7Q533.4 -133.7 537.4 -138.1Q541.4 -142.5 546.9 -142.5Q548.5 -142.5 '
    '549.9 -142.1Q551.3 -141.7 552.6 -140.5Q553.9 -139.4 555.6 -137.4Q557.2 -135.5 559.6 -132.5L564.4 -149.5Q561.8 -151.7 '
    '558.6 -152.8Q555.4 -153.9 551.3 -153.9Q538.7 -153.9 529.3 -149.4Q519.9 -144.9 514.6 -136.1Q509.2 -127.3 509.2 '
    '-114.2Q509.2 -105.7 509.3 -98.1L497.3 -97.9L496.1 -89.1Q497.9 -89.6 501.4 -89.8Q504.8 -89.9 509.3 -90.1Q509.3 -83.3 '
    '509.4 -77.2Q509.5 -61.2 509.4 -49.3Q509.2 -37.4 509 -28.5Q508.8 -19.6 508.1 -12.7Q507.4 -5.8 506.1 0ZM484 -66.5L486.4 '
    '-89.5Q478.5 -94.4 470.8 -97.1Q463.1 -99.9 453.4 -99.9Q444.5 -99.9 437.1 -97.5Q429.8 -95.2 424.5 -90.9Q419.2 -86.7 '
    '416.4 -81.1Q413.6 -75.4 413.6 -69Q413.6 -64.4 416.2 -60.5Q418.8 -56.5 423.2 -53.1Q427.6 -49.8 432.7 -47Q437.9 -44.2 '
    '443 -42Q448.2 -39.8 452.2 -38.1Q457.4 -36.1 461.5 -34.3Q465.6 -32.5 468.5 -30.7Q471.5 -29 473 -27Q474.6 -24.9 474.6 '
    '-22.5Q474.6 -17.8 471.5 -14.3Q468.3 -10.8 462.6 -8.9Q457 -6.9 449.4 -6.9Q444.9 -6.9 440.4 -8.8Q435.9 -10.7 431.6 '
    '-14.1Q427.3 -17.5 423.1 -22.4Q419 -27.2 415.1 -33.4L411.6 -8.4Q420 -3.6 429.5 -0.8Q439.1 2 449.4 2Q459 2 466.8 '
    '-0.4Q474.7 -2.7 480.3 -7Q486 -11.4 489 -17.1Q492 -22.7 492 -29.1Q492 -33.7 489.3 -37.7Q486.6 -41.7 482.1 -45.1Q477.6 '
    '-48.4 472.2 -51.3Q466.9 -54.1 461.6 -56.4Q456.2 -58.7 452.2 -60.4Q447.2 -62.4 443.2 -64.1Q439.2 -65.9 436.5 '
    '-67.6Q433.7 -69.3 432.3 -71.2Q431 -73.2 431 -75.7Q431 -80.4 433.9 -83.7Q436.9 -87.1 442 -89.1Q447.2 -91.1 454.2 '
    '-91.1Q458.5 -91.1 462.5 -89.3Q466.5 -87.6 470.3 -84.4Q474.1 -81.2 477.5 -76.7Q480.9 -72.1 484 -66.5ZM395.4 -66.5L397.9 '
    '-89.5Q390 -94.4 382.3 -97.1Q374.5 -99.9 364.9 -99.9Q356 -99.9 348.6 -97.5Q341.2 -95.2 335.9 -90.9Q330.7 -86.7 327.8 '
    '-81.1Q325 -75.4 325 -69Q325 -64.4 327.6 -60.5Q330.2 -56.5 334.6 -53.1Q339 -49.8 344.2 -47Q349.4 -44.2 354.5 -42Q359.6 '
    '-39.8 363.7 -38.1Q368.8 -36.1 372.9 -34.3Q377 -32.5 380 -30.7Q382.9 -29 384.5 -27Q386.1 -24.9 386.1 -22.5Q386.1 -17.8 '
    '382.9 -14.3Q379.8 -10.8 374.1 -8.9Q368.4 -6.9 360.8 -6.9Q356.4 -6.9 351.8 -8.8Q347.3 -10.7 343 -14.1Q338.7 -17.5 334.6 '
    '-22.4Q330.4 -27.2 326.6 -33.4L323 -8.4Q331.4 -3.6 341 -0.8Q350.6 2 360.8 2Q370.4 2 378.3 -0.4Q386.2 -2.7 391.8 '
    '-7Q397.4 -11.4 400.5 -17.1Q403.5 -22.7 403.5 -29.1Q403.5 -33.7 400.8 -37.7Q398 -41.7 393.5 -45.1Q389 -48.4 383.7 '
    '-51.3Q378.3 -54.1 373 -56.4Q367.7 -58.7 363.6 -60.4Q358.6 -62.4 354.7 -64.1Q350.7 -65.9 347.9 -67.6Q345.1 -69.3 343.8 '
    '-71.2Q342.4 -73.2 342.4 -75.7Q342.4 -80.4 345.4 -83.7Q348.3 -87.1 353.5 -89.1Q358.7 -91.1 365.6 -91.1Q369.9 -91.1 '
    '373.9 -89.3Q378 -87.6 381.8 -84.4Q385.6 -81.2 389 -76.7Q392.4 -72.1 395.4 -66.5ZM709.6 -146.7Q712.7 -132.7 714.2 '
    '-118.1Q715.8 -103.4 716.3 -88Q716.8 -72.6 716.8 -56.8L716.8 -24.6Q716.8 -16.9 720.1 -10.9Q723.4 -4.9 729.4 -1.4Q735.4 '
    '2 743.3 2Q746.1 2 748.5 1.3Q750.9 0.5 753.3 -1Q755.6 -2.5 758.6 -4.8L756.4 -12.6Q754.1 -10.1 751.6 -9.2Q749.1 -8.3 '
    '746.5 -8.3Q741.9 -8.3 739.3 -13.4Q736.6 -18.5 736.6 -27.4Q736.6 -45.6 736.4 -61.4Q736.1 -77.2 736 -91.9Q735.9 -106.6 '
    '736 -121.3Q736.1 -136 736.6 -151.9ZM145.1 0L171.2 0Q170.4 -6 169.8 -13.9Q169.2 -21.8 168.7 -30.8Q168.3 -39.9 168.1 '
    '-49.3Q167.9 -57.5 167.8 -65.3Q170 -68 172.3 -70.2Q175.8 -73.7 179.4 -76.2Q183.1 -78.7 186.7 -80.2Q190.3 -81.7 193.8 '
    '-82.3Q197.9 -83 201.9 -81.9Q205.8 -80.8 211.5 -78.6L216.3 -96.7Q213.7 -98.3 210.2 -99.3Q206.7 -100.3 202.6 '
    '-100.3Q198.1 -100.3 193.2 -98.9Q188.3 -97.5 183.3 -94.8Q178.2 -92.1 173.6 -88.3Q170.6 -85.7 167.9 -82.6Q167.9 -83.8 '
    '167.9 -84.9Q168 -92.8 168.1 -98.7L140.3 -93.5Q142.9 -87.6 144.5 -80.1Q146.1 -72.6 147 -64.1Q148 -55.6 148.3 '
    '-46.8Q148.6 -37.9 148.3 -29.5Q148 -21 147.2 -13.5Q146.5 -6 145.1 0ZM567.8 0L593.9 0Q593 -6 592.4 -13.9Q591.9 -21.8 '
    '591.4 -30.8Q591 -39.9 590.8 -49.3Q590.5 -58.8 590.5 -67.9Q590.5 -77 590.6 -84.9Q590.7 -92.8 590.8 -98.7L563 '
    '-93.5Q565.6 -87.6 567.2 -80.1Q568.7 -72.6 569.7 -64.1Q570.7 -55.6 571 -46.8Q571.3 -37.9 571 -29.5Q570.7 -21 569.9 '
    '-13.5Q569.1 -6 567.8 0ZM289.3 -26.4Q285.2 -23.4 281.8 -20.8Q278.3 -18.2 275.1 -16.1Q271.9 -14 269 -12.5Q266 -10.9 '
    '263.2 -10.1Q260.4 -9.2 257.4 -9.2Q252.9 -9.2 249.1 -10.5Q245.3 -11.8 242.3 -14.1Q239.4 -16.4 237.7 -19.4Q236 -22.4 236 '
    '-25.9Q236 -30.9 238.5 -34.5Q241 -38.1 245.3 -40.7Q249.5 -43.2 254.9 -44.9Q260.3 -46.5 266.3 -47.5Q272.3 -48.6 278.1 '
    '-49.3Q284 -50 289.5 -50.8Q289.5 -43 289.4 -36.1Q289.4 -31 289.3 -26.4ZM684.8 -57L627.9 -53.6Q628 -59.8 629.7 '
    '-65.5Q631.4 -71.2 634.2 -76Q637 -80.8 640.6 -84.4Q644.1 -88 648 -89.9Q651.8 -91.8 655.6 -91.8Q660.4 -91.8 664.7 '
    '-90.3Q669 -88.7 672.7 -85.7Q676.5 -82.7 679.2 -78.5Q681.8 -74.2 683.3 -68.8Q684.8 -63.4 684.8 -57ZM567.2 -129.3L581.3 '
    '-116.6L593 -130.4L578.9 -142Z')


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
    """The brand kit: the symbol alone (1000 units wide, centred) and the two lockups with the name in Grassfield Sans, outlined (Q-174);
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
