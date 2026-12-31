"""Grassfield Glyphs: the drawing engine. A symbol is a list of centre lines on a 24 grid (y down); this file turns them into outlines whose structure
never changes, so weight and fill move continuously. Strokes open at their free ends like the stems of Grassfield Sans; dots are its diamonds."""
import re,math,numpy as np
W={100:.85,400:1.75,900:3.05}            # stroke width at each master, in grid units
FL={100:.10,400:.08,900:.04};FLEN=6.5    # how much a free end opens, and over which length: a slow swelling, never a foot
CT=.07                                   # level strokes are a little lighter than upright ones
TT=np.linspace(0,1,25)
def bz(c,t):c=np.asarray(c,float);t=t[:,None];return (1-t)**3*c[0]+3*(1-t)**2*t*c[1]+3*(1-t)*t*t*c[2]+t**3*c[3]
def dbz(c,t):c=np.asarray(c,float);t=t[:,None];return 3*(1-t)**2*(c[1]-c[0])+6*(1-t)*t*(c[2]-c[1])+3*t*t*(c[3]-c[2])
def cut(c,t):
    a,b,d,e=map(lambda p:np.asarray(p,float),c);ab,bd,de=a+(b-a)*t,b+(d-b)*t,d+(e-d)*t;x,y=ab+(bd-ab)*t,bd+(de-bd)*t;m=x+(y-x)*t;return [a,ab,x,m],[m,y,de,e]
def length(c):return np.hypot(*np.diff(bz(c,TT),axis=0).T).sum()
line=lambda a,b:[np.array(a,float),np.array(a,float)+(np.array(b,float)-a)/3,np.array(b,float)-(np.array(b,float)-a)/3,np.array(b,float)]
def arc(p0,rx,ry,phi,la,sw,p1):
    if rx==0 or ry==0 or p0==p1:return [line(p0,p1)]
    ph=math.radians(phi);c,s=math.cos(ph),math.sin(ph);dx,dy=(p0[0]-p1[0])/2,(p0[1]-p1[1])/2;x,y=c*dx+s*dy,-s*dx+c*dy;rx,ry=abs(rx),abs(ry);l=x*x/rx/rx+y*y/ry/ry
    if l>1:rx*=math.sqrt(l);ry*=math.sqrt(l)
    q=max(0,(rx*rx*ry*ry-rx*rx*y*y-ry*ry*x*x)/(rx*rx*y*y+ry*ry*x*x));k=(-1 if la==sw else 1)*math.sqrt(q);cx,cy=k*rx*y/ry,-k*ry*x/rx;X,Y=c*cx-s*cy+(p0[0]+p1[0])/2,s*cx+c*cy+(p0[1]+p1[1])/2
    a=math.atan2((y-cy)/ry,(x-cx)/rx);b=math.atan2((-y-cy)/ry,(-x-cx)/rx);d=b-a
    if sw and d<0:d+=2*math.pi
    if not sw and d>0:d-=2*math.pi
    n=max(1,math.ceil(abs(d)/(math.pi/2)-1e-6));o=[];h=4/3*math.tan(d/n/4);f=lambda u,v:np.array([X+c*rx*u-s*ry*v,Y+s*rx*u+c*ry*v])
    for i in range(n):t,u=a+d*i/n,a+d*(i+1)/n;o.append([f(math.cos(t),math.sin(t)),f(math.cos(t)-h*math.sin(t),math.sin(t)+h*math.cos(t)),f(math.cos(u)+h*math.sin(u),math.sin(u)-h*math.cos(u)),f(math.cos(u),math.sin(u))])
    return o
NUM=re.compile(r'[-+]?(?:\d+\.\d*|\.\d+|\d+)')
def parse(d):
    out=[];cur=(0,0);st=None;seg=[];last=None
    for cm,ar in re.findall(r'([MmLlHhVvCcSsQqAaZz])([^MmLlHhVvCcSsQqAaZz]*)',d):
        if cm in 'Aa':  # flags may be glued
            v=[];s=ar
            while s.strip(' ,'):
                s=s.lstrip(' ,')
                m=re.match(r'[01]',s) if len(v)%7 in(3,4) else NUM.match(s);v.append(float(m[0]));s=s[m.end():]
        else:v=[float(x) for x in NUM.findall(ar)]
        r=cm.islower();C=cm.upper();i=0;ab=lambda x,y:(x+cur[0],y+cur[1]) if r else (x,y)
        if C=='Z':
            if math.dist(cur,st)>1e-6:seg.append(line(cur,st))
            out.append((seg,True));seg=[];cur=st;continue
        while i<len(v):
            if C=='M':
                if i==0:
                    if seg:out.append((seg,False))
                    seg=[];cur=ab(v[0],v[1]);st=cur
                else:n=ab(v[i],v[i+1]);seg.append(line(cur,n));cur=n
                i+=2
            elif C=='L':n=ab(v[i],v[i+1]);seg.append(line(cur,n));cur=n;i+=2
            elif C=='H':n=(v[i]+(cur[0] if r else 0),cur[1]);seg.append(line(cur,n));cur=n;i+=1
            elif C=='V':n=(cur[0],v[i]+(cur[1] if r else 0));seg.append(line(cur,n));cur=n;i+=1
            elif C in 'CS':
                if C=='C':a,b,n=ab(v[i],v[i+1]),ab(v[i+2],v[i+3]),ab(v[i+4],v[i+5]);i+=6
                else:a=(2*cur[0]-last[0],2*cur[1]-last[1]) if last is not None else cur;b,n=ab(v[i],v[i+1]),ab(v[i+2],v[i+3]);i+=4
                seg.append([np.array(z,float) for z in(cur,a,b,n)]);last=b;cur=n;continue
            elif C=='Q':q,n=ab(v[i],v[i+1]),ab(v[i+2],v[i+3]);seg.append([np.array(z,float) for z in(cur,(cur[0]+(q[0]-cur[0])*2/3,cur[1]+(q[1]-cur[1])*2/3),(n[0]+(q[0]-n[0])*2/3,n[1]+(q[1]-n[1])*2/3),n)]);cur=n;i+=4
            elif C=='A':n=ab(v[i+5],v[i+6]);seg+=arc(cur,v[i],v[i+1],v[i+2],int(v[i+3]),int(v[i+4]),n);cur=n;i+=7
            last=None
    if seg:out.append((seg,False))
    return out
X2=lambda a,b:float(a[0]*b[1]-a[1]*b[0])
def U(v):n=math.hypot(*v);return np.array(v)/n if n>1e-9 else np.array([1.,0.])
t0=lambda c:U(c[1]-c[0]) if math.dist(c[1],c[0])>1e-6 else U(c[2]-c[0])
t1=lambda c:U(c[3]-c[2]) if math.dist(c[3],c[2])>1e-6 else U(c[3]-c[1])
straight=lambda c:abs(X2(c[1]-c[0],c[3]-c[0]))+abs(X2(c[2]-c[0],c[3]-c[0]))<1e-6
def soften(seg,closed,r):
    """corners become soft ones: the bend starts early and turns late, as in the bowls of the letters. Lines and curves alike"""
    n=len(seg);S=[list(map(np.array,c)) for c in seg];o=[];cor={};LN=[length(c) for c in S]
    for i in range(n if closed else n-1):
        a,b=S[i],S[(i+1)%n];dt=np.dot(t1(a),t0(b))
        if dt<(.985 if straight(a) and straight(b) else .9):
            ang=math.acos(max(-1,min(1,dt)));cor[i]=(min(r*1.18*math.tan(ang/2),LN[i]*.49,LN[(i+1)%n]*.49),ang)
    def at(c,L,e,head): # the parameter at a distance e from one end
        ts=np.r_[0,np.cumsum(np.hypot(*np.diff(bz(c,TT),axis=0).T))];return float(np.interp(e if head else ts[-1]-e,ts,TT))
    R=[]
    for i in range(n):
        c=S[i];a=cor.get((i-1)%n) if closed or i else None;b=cor.get(i);k0=0. if not a else a[0]/LN[i] if straight(c) else at(c,LN[i],a[0],1);k1=1. if not b else 1-b[0]/LN[i] if straight(c) else at(c,LN[i],b[0],0)
        if straight(c):p,q=c[0]+(c[3]-c[0])*k0,c[0]+(c[3]-c[0])*k1;c=line(p,q)
        else:
            if k1<1:c=cut(c,k1)[0]
            if k0>0:c=cut(c,k0/k1)[1]
        R.append(c)
    for i in range(n):
        if math.dist(R[i][0],R[i][3])>1e-3:o.append(R[i])
        if i in cor:a=R[i][3];b=R[(i+1)%n][0];e,ang=cor[i];k=.60 if ang>1 else .5;o.append([a,a+t1(R[i])*e*k,b-t0(R[(i+1)%n])*e*k,b])
    return o
def edge(c,h,side,u0,u1,e0=False,e1=False):
    """offset of a cubic with the half widths h(t): one cubic, fitted"""
    p=bz(c,TT);v=dbz(c,TT);v/=np.maximum(np.hypot(v[:,0],v[:,1]),1e-9)[:,None];v[0]=u0;v[-1]=u1;q=p+side*h[:,None]*np.stack([-v[:,1],v[:,0]],1);L=np.r_[0,np.cumsum(np.hypot(*np.diff(q,axis=0).T))];tot=L[-1] or 1e-6;t=L/tot;A,B=q[0],q[-1]
    g0,g1=U(q[1]-q[0]),U(q[-1]-q[-2])
    if straight(c) and abs(h[0]-h[-1])<1e-9:return [A,A+(B-A)/3,B-(B-A)/3,B]
    bk=(np.diff(q,axis=0)*(v[1:]+v[:-1])/2).sum(1);bk=0 if e0 or e1 else min(1,max(0,(float(-bk[bk<0].sum())-.1)/.12));fold=None
    if bk>0: # the bend is tighter than half the stroke: this edge runs back over itself. An even arc, the same from both ends, takes over as the fold grows
        th=math.acos(max(-1,min(1,float(np.dot(u0,u1)))));ch=math.dist(A,B)*(1 if float(np.dot(B-A,U(np.array(u0)+u1)))>0 else -1);k=ch*(2/3)*math.tan(th/4)/max(math.sin(th/2),1e-6) if th>1e-3 else ch/3
        fold=(A+k*np.array(u0),B-k*np.array(u1))
    d0=g0 if e0 else u0;d1=g1 if e1 else u1;al=be=tot/3 # only a free end may turn away from its line: everywhere else the two pieces meet smoothly
    for _ in range(5):
        b0,b1,b2,b3=(1-t)**3,3*(1-t)**2*t,3*(1-t)*t*t,t**3;r=q-np.outer(b0+b1,A)-np.outer(b2+b3,B);M=np.stack([np.outer(b1,d0).ravel(),np.outer(b2,-d1).ravel()],1);G=M.T@M+np.eye(2)*1e-6*tot;x=np.linalg.solve(G,M.T@r.ravel()+1e-6*tot*np.array([al,be]));al,be=np.clip(x,tot*.04,tot*1.2)
        cc=[A,A+al*d0,B-be*d1,B];z=bz(cc,t)-q;dd=dbz(cc,t);t=np.clip(t-(z*dd).sum(1)/np.maximum((dd*dd).sum(1),1e-9),0,1);t[0],t[-1]=0,1;t=np.maximum.accumulate(t)
    if fold:return [A,(1-bk)*(A+al*d0)+bk*fold[0],(1-bk)*(B-be*d1)+bk*fold[1],B]
    return [A,A+al*d0,B-be*d1,B]
def flare(L):
    """one law for every line: a short mark stays a plain block, the ends open as the line grows, in full from 16 units on"""
    return min(1,max(0,(L-6)/10))
def outline(seg,closed,w,fl,f0=True,f1=True):
    """contours of a stroked path: [left+right] when open, [one edge, the other] when closed. A contour is a list of ('M'|'L'|'C', points)"""
    seg=[[np.asarray(p,float) for p in c] for c in seg]
    prof=[None]*len(seg);LT=sum(length(c) for c in seg);fl=fl*flare(LT);FN=min(FLEN,LT*.42) if len(seg)==1 and LT>FLEN*1.25 else FLEN # a single line opens the same way at both ends
    if fl==0:f0=f1=False # a plain cut: its length may follow the weight, so its structure must not
    if not closed:
        def split(i,head):
            c=seg[i];L=length(c)
            if L<=FN*1.25:return False
            ts=np.r_[0,np.cumsum(np.hypot(*np.diff(bz(c,TT),axis=0).T))];k=float(np.interp(FN if head else L-FN,ts,TT));a,b=cut(c,k);seg[i:i+1]=[a,b];return True
        if f1 and split(len(seg)-1,False):pass
        if f0 and split(0,True):pass
        prof=[None]*len(seg)
        if f0:prof[0]=True
        if f1:prof[-1]=(prof[-1],False) if prof[-1] else False
    n=len(seg);ht=lambda u:w/2*(1-CT*abs(u[0])**2);E={1:[],-1:[]};S=TT*TT*(3-2*TT);uu=[(t0(c),t1(c)) for c in seg]
    H=[]
    for i,c in enumerate(seg):
        h=ht(uu[i][0])+(ht(uu[i][1])-ht(uu[i][0]))*S
        k=min(1,length(c)/FN+1e-3) if prof[i] is not None else 1;up=1+fl*k*TT**1.9
        if prof[i] is True:h=h*up[::-1]
        elif prof[i] is False:h=h*up
        elif isinstance(prof[i],tuple):h=h*np.maximum(1+fl*k*np.clip(1-2*TT,0,1)**1.9,1+fl*k*np.clip(2*TT-1,0,1)**1.9)
        H.append(h)
        for s in(1,-1):E[s].append(edge(c,h,s,*uu[i],prof[i] is True or isinstance(prof[i],tuple),prof[i] is False or isinstance(prof[i],tuple)))
    def corner(i,j,s):  # points between the offset end of i and the offset start of j on side s; may move the two ends (inner side of two straight lines)
        u,v=uu[i][1],uu[j][0];cr=X2(u,v);dt=np.dot(u,v)
        if dt>.992:return []
        h=H[i][-1];a,b=E[s][i][3],E[s][j][0];ph=math.acos(max(-1,min(1,dt)));e=h*math.tan(ph/2)
        if cr*s<0:m=min(e,h*1.9);return [a+u*m,b-v*m]
        if straight(seg[i]) and straight(seg[j]) and e<min(length(seg[i]),length(seg[j]))*.98:
            x=a-u*e;ci,cj=E[s][i],E[s][j]
            E[s][i]=[ci[0],ci[0]+(x-ci[0])/3,x-(x-ci[0])/3,x];y=b+v*e;E[s][j]=[y,y+(cj[3]-y)/3,cj[3]-(cj[3]-y)/3,cj[3]];return [(x+y)/2,(x+y)/2]
        return [seg[i][3],seg[i][3]]
    J={s:{} for s in(1,-1)}
    for s in(1,-1):
        for i in range(n if closed else n-1):J[s][i]=corner(i,(i+1)%n,s)
    def fwd(s):
        o=[]
        for i in range(n):
            c=E[s][i];o.append(('C',c[1],c[2],c[3]))
            if i in J[s]:
                if J[s][i]:o+=[('L',p) for p in J[s][i]]+[('L',E[s][(i+1)%n][0])]
        return o
    def back(s):
        o=[]
        for i in range(n-1,-1,-1):
            if i in J[s] and J[s][i]:o+=[('L',p) for p in J[s][i][::-1]]+[('L',E[s][i][3])]
            c=E[s][i];o.append(('C',c[2],c[1],c[0]))
        return o
    if closed:
        A=[('M',E[1][0][0])]+fwd(1);B=[('M',E[-1][0][0])]+fwd(-1);return [A,B]
    return [[('M',E[1][0][0])]+fwd(1)+[('L',E[-1][n-1][3])]+back(-1)]
def flat(c,n=10):
    o=[c[0][1]];t=np.linspace(0,1,n+1)[1:]
    for op in c[1:]:o+=[op[1]] if op[0]=='L' else list(bz([o[-1],op[1],op[2],op[3]],t))
    return np.array(o)
def area(c):p=flat(c);x,y=p[:,0],p[:,1];return float((x*np.roll(y,-1)-np.roll(x,-1)*y).sum()/2)
def rev(c):
    P=[c[0][1]]+[op[-1] for op in c[1:]];o=[('M',P[-1])]
    for i in range(len(c)-1,0,-1):op=c[i];o.append(('L',P[i-1]) if op[0]=='L' else ('C',op[2],op[1],P[i-1]))
    return o
def orient(c,sg):return c if area(c)*sg>=0 else rev(c)
def to(c,p,k=0):p=np.asarray(p,float);return [(op[0],*[p+(np.asarray(q)-p)*k for q in op[1:]]) for op in c]
def centre(c):p=flat(c);return (p.min(0)+p.max(0))/2

def oval(x,y,rx,ry):
    """a true circle or ellipse, four cubics, as ink"""
    k=.5522847;P=[(1,0),(0,1),(-1,0),(0,-1)];f=lambda u,v:np.array([x+rx*u,y+ry*v]);o=[('M',f(1,0))]
    for i in range(4):(a,b),(c,d)=P[i],P[(i+1)%4];o.append(('C',f(a+k*c,b+k*d),f(c+k*a,d+k*b),f(c,d)))
    return o
def oring(x,y,r,w):
    """the ring of a circle: the outside is a circle, the inside an ellipse, so the level parts are a little lighter with no angle anywhere"""
    return oval(x,y,r+w/2,r+w/2),rev(oval(x,y,max(.02,r-w/2),max(.02,r+w/2-w*(1-CT))))
def ring2(seg,w):
    """(outer edge as ink, inner edge as a hole) of a closed line, told apart by the way the line runs, never by their areas"""
    A,B=outline(seg,True,w,0);p=np.concatenate([bz(c,TT)[:-1] for c in seg]);x,y=p[:,0],p[:,1];a=float((x*np.roll(y,-1)-np.roll(x,-1)*y).sum())
    return (B,rev(A)) if a>0 else (rev(A),B)
