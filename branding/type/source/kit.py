# Clean outlines: every curve leaves and arrives horizontally or vertically (or along a given direction), so joins are smooth by construction.
import math
K=.5523
class P:
    def __init__(s,x,y,hole=False):s.o=[('M',(x,y))];s.x,s.y=x,y;s.hole=hole
    def l(s,*xy):
        for x,y in zip(xy[::2],xy[1::2]):s.o.append(('L',(x,y)));s.x,s.y=x,y
        return s
    def c(s,a,b,c,d,x,y):s.o.append(('C',(a,b),(c,d),(x,y)));s.x,s.y=x,y;return s
    def v(s,x,y,a=K,b=K):return s.c(s.x,s.y+a*(y-s.y),x-b*(x-s.x),y,x,y)   # leaves vertical, arrives horizontal
    def h(s,x,y,a=K,b=K):return s.c(s.x+a*(x-s.x),s.y,x,y-b*(y-s.y),x,y)   # leaves horizontal, arrives vertical
    def pts(s):return [q for op in s.o for q in op[1:]]
    def moved(s,dx,dy=0):
        n=P(0,0,s.hole);n.o=[(op[0],*[(x+dx,y+dy) for x,y in op[1:]]) for op in s.o];return n
    def area(s):
        A=0;last=s.o[0][1];first=last
        for op in s.o[1:]:
            q=op[1:]
            if op[0]=='L':Q=[last,q[0]]
            else:
                Q=[last]+[tuple((1-t)**3*last[i]+3*(1-t)**2*t*q[0][i]+3*(1-t)*t*t*q[1][i]+t**3*q[2][i] for i in(0,1)) for t in(.25,.5,.75,1)]
            for a,b in zip(Q,Q[1:]):A+=a[0]*b[1]-b[0]*a[1]
            last=q[-1]
        return A+last[0]*first[1]-first[0]*last[1]
    def oriented(s):
        # solid clockwise, hole counter-clockwise
        if (s.area()<0)!=s.hole:return s.o
        seq=[];cur=s.o[0][1];rev=[]
        for op in s.o[1:]:rev.append((op[0],cur,*op[1:]));cur=op[-1]
        out=[('M',cur)]
        for r in rev[::-1]:
            if r[0]=='L':out.append(('L',r[1]))
            else:out.append(('C',r[3],r[2],r[1]))
        return out
def rect(x0,y0,x1,y1,hole=False):return P(x0,y0,hole).l(x0,y1,x1,y1,x1,y0)
def oval(x0,y0,x1,y1,hole=False,kt=K,kb=K,tilt=0,ty=0):
    cx,cy=(x0+x1)/2,(y0+y1)/2;p=P(x0,cy+ty,hole);p.v(cx-tilt,y1,kt,kt).h(x1,cy-ty,kt,kt).v(cx+tilt,y0,kb,kb).h(x0,cy+ty,kb,kb);return p
def ess(W,X,V,Ht,Hb,Sp,top,bot,o=8,y1=.735,y2=.265,xl=.03,ang=-24,b=.30,a=.62,ox=0,ix=0,kt=K):
    """spine built from two smooth sides. top/bot: function(p) that draws the ending"""
    cx=W/2;d=(math.cos(math.radians(ang)),math.sin(math.radians(ang)));n=(-d[1],d[0])
    lo=(cx-n[0]*Sp/2,X*.5-n[1]*Sp/2);hi=(cx+n[0]*Sp/2,X*.5+n[1]*Sp/2);B=b*W
    return cx,d,lo,hi,B,a
def smooth(p,lo=.3,hi=26):
    """two curves that meet almost straight are made exactly straight"""
    o=p.o;n=len(o)
    for i in range(1,n):
        j=i+1
        closed=False
        if j==n:
            if math.dist(o[-1][-1],o[0][1])>1e-6:continue
            j=1
        if o[i][0]!='C' or o[j][0]!='C':continue
        q=o[i][-1];a=o[i][2];b=o[j][1];u=(q[0]-a[0],q[1]-a[1]);w=(b[0]-q[0],b[1]-q[1]);lu,lw=math.hypot(*u),math.hypot(*w)
        if lu<1e-6 or lw<1e-6:continue
        d=abs((math.degrees(math.atan2(u[1],u[0])-math.atan2(w[1],w[0]))+180)%360-180)
        if lo<d<hi:
            m=(u[0]/lu+w[0]/lw,u[1]/lu+w[1]/lw);k=math.hypot(*m);m=(m[0]/k,m[1]/k)
            o[i]=(o[i][0],o[i][1],(q[0]-m[0]*lu,q[1]-m[1]*lu),q);o[j]=(o[j][0],(q[0]+m[0]*lw,q[1]+m[1]*lw),*o[j][2:])
    return p
