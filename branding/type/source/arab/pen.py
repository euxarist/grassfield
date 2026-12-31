"""A pen: a stroke is a list of nodes (x, y, direction in degrees, half width). Its two edges are cubic curves fitted on the exact offsets, so the same
nodes always give the same outline structure in every weight."""
import math,numpy as np
from kit import P
D2=math.pi/180
def _h(a,b):  # Hobby's velocity
    s=math.sin;c=math.cos;return max(.35,min(2.2,(2+math.sqrt(2)*(s(a)-s(b)/16)*(s(b)-s(a)/16)*(c(a)-c(b)))/(1+.5*(math.sqrt(5)-1)*c(a)+.5*(3-math.sqrt(5))*c(b))))
def seg(n0,n1,te=1.0):
    (x0,y0,t0),(x1,y1,t1)=n0[:3],n1[:3];dx,dy=x1-x0,y1-y0;d=math.hypot(dx,dy) or 1e-6;ps=math.atan2(dy,dx);w=lambda a:(a+math.pi)%(2*math.pi)-math.pi;a=w(t0*D2-ps);b=w(ps-t1*D2) if 0 else w(t1*D2-ps);b=-b
    l0=_h(a,b)*d/3*te;l1=_h(b,a)*d/3*te;return (x0,y0),(x0+l0*math.cos(t0*D2),y0+l0*math.sin(t0*D2)),(x1-l1*math.cos(t1*D2),y1-l1*math.sin(t1*D2)),(x1,y1)
TT=np.linspace(0,1,33)
def bz(c,t):c=np.array(c,float);t=t[:,None];return (1-t)**3*c[0]+3*(1-t)**2*t*c[1]+3*(1-t)*t*t*c[2]+t**3*c[3]
def dbz(c,t):c=np.array(c,float);t=t[:,None];return 3*(1-t)**2*(c[1]-c[0])+6*(1-t)*t*(c[2]-c[1])+3*t*t*(c[3]-c[2])
def edge(c,h0,h1,side,u0,u1):
    p=bz(c,TT);v=dbz(c,TT);v/=np.maximum(np.hypot(v[:,0],v[:,1]),1e-9)[:,None];v[0]=u0;v[-1]=u1;s=TT*TT*(3-2*TT);h=h0+(h1-h0)*s;q=p+side*h[:,None]*np.stack([-v[:,1],v[:,0]],1)
    L=np.r_[0,np.cumsum(np.hypot(*np.diff(q,axis=0).T))];tot=L[-1] or 1;t=L/tot;A,B_=q[0],q[-1];al=be=tot/3
    for _ in range(6):
        b0,b1,b2,b3=(1-t)**3,3*(1-t)**2*t,3*(1-t)*t*t,t**3;r=q-np.outer(b0+b1,A)-np.outer(b2+b3,B_);M=np.stack([np.outer(b1,u0).ravel(),np.outer(b2,-u1).ravel()],1);G=M.T@M+np.eye(2)*1e-3;x=np.linalg.solve(G,M.T@r.ravel()+1e-3*np.array([al,be]));al,be=np.clip(x,tot*.06,tot*1.1)
        cc=np.array([A,A+al*u0,B_-be*u1,B_]);z=bz(cc,t)-q;d1=dbz(cc,t);t=np.clip(t-(z*d1).sum(1)/np.maximum((d1*d1).sum(1),1e-6),0,1);t[0],t[-1]=0,1;t=np.maximum.accumulate(t)
    return [tuple(A),tuple(A+al*u0),tuple(B_-be*u1),tuple(B_)]
U=lambda t:np.array([math.cos(t*D2),math.sin(t*D2)])
def edges(N,te=1.0):
    Ls=[];Rs=[]
    for a,b in zip(N,N[1:]):
        k=b[4] if len(b)>4 else te;c=seg(a,b,k);u0,u1=U(a[2]),U(b[2]);Ls.append(edge(c,a[3],b[3],1,u0,u1));Rs.append(edge(c,a[3],b[3],-1,u0,u1))
    return Ls,Rs
def cut(c,s):
    """the piece of an edge that is left once its first s units are cut away: a slanted end shortens the edge along its own curve"""
    c=np.array(c,float);z=np.linspace(0,1,257);q=bz(c,z);L=np.r_[0,np.cumsum(np.hypot(*np.diff(q,axis=0).T))];assert s<L[-1]*.8,('end longer than its edge',s,L[-1]);t=float(np.interp(s,L,z))
    a,b,d=c[0]+(c[1]-c[0])*t,c[1]+(c[2]-c[1])*t,c[2]+(c[3]-c[2])*t;e,f=a+(b-a)*t,b+(d-b)*t;return [tuple(e+(f-e)*t),tuple(f),tuple(d),tuple(c[3])]
def stroke(N,c0=0,c1=0,te=1.0):
    """c0, c1: slant of the two ends (how far the left edge goes past the right one). The long side goes on straight, the short side stops earlier on its curve"""
    Ls,Rs=edges(N,te);u0,u1=U(N[0][2]),U(N[-1][2]);f=lambda p,u,k:(p[0]+u[0]*k,p[1]+u[1]*k);back=lambda c,s:cut(c[::-1],s)[::-1]
    if c0>0:Rs[0]=cut(Rs[0],c0/2)
    if c0<0:Ls[0]=cut(Ls[0],-c0/2)
    if c1<0:Ls[-1]=back(Ls[-1],-c1/2)
    if c1>0:Rs[-1]=back(Rs[-1],c1/2)
    p=P(*(f(Rs[0][0],u0,c0/2) if c0<0 else Rs[0][0]))
    if c0>0:p.l(*f(Ls[0][0],u0,-c0/2))
    p.l(*Ls[0][0])
    for c in Ls:p.c(*c[1],*c[2],*c[3])
    if c1>0:p.l(*f(Ls[-1][3],u1,c1/2))
    if c1<0:p.l(*f(Rs[-1][3],u1,-c1/2))
    p.l(*Rs[-1][3])
    for c in Rs[::-1]:p.c(*c[2],*c[1],*c[0])
    return [p]
def ring(N,te=1.0):
    Ls,Rs=edges([*N,N[0]],te);out=[]
    for E in(Ls,Rs):
        p=P(*E[0][0])
        for c in E:p.c(*c[1],*c[2],*c[3])
        out.append(p)
    i=0 if abs(out[0].area())<abs(out[1].area()) else 1;out[i].hole=True;return out[::-1] if i==0 else out
