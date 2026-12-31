from kit import *
import math
def tr(cs,fn):
    out=[]
    for p in cs:
        n=P(0,0,p.hole);n.o=[(op[0],*[fn(x,y) for x,y in op[1:]]) for op in p.o];out.append(n)
    return out
mir=lambda cs,W:tr(cs,lambda x,y:(W-x,y))
rot=lambda cs,W,H:tr(cs,lambda x,y:(W-x,H-y))
flip=lambda cs,H:tr(cs,lambda x,y:(x,H-y))
mv=lambda cs,dx,dy=0:tr(cs,lambda x,y:(x+dx,y+dy))
sc=lambda cs,k,kx=None:tr(cs,lambda x,y:(x*(kx or k),y*k))
M=dict(  # four reference drawings: small/large, regular/bold
 t4=dict(V=90,T=72,X=534,C=714,A=776,D=-204,w=.985,fl=.13,room=90,sp=232,dt=.76),
 t7=dict(V=138,T=98,X=538,C=714,A=776,D=-204,w=1.045,fl=.10,room=79,sp=224,dt=.70),
 d4=dict(V=84,T=42,X=502,C=704,A=768,D=-214,w=1.0,fl=.16,room=70,sp=208,dt=.68),
 d7=dict(V=136,T=62,X=508,C=704,A=768,D=-214,w=1.045,fl=.14,room=58,sp=200,dt=.66))
B4=M
def lin(a,b,t):return {k:a[k]+(b[k]-a[k])*t for k in a}
for k_,v_ in dict(t4=1,t7=1,d4=0,d7=0).items():B4[k_]['tx']=v_
_x4,_x7=(lin(B4['t'+n],B4['d'+n],1.3333) for n in'47');_x4['tx']=_x7['tx']=0
# eight reference drawings: s = 9 px, t = 13 px, x = 72 px; 1, 4, 9 = weights 100, 400, 900
_s4,_s7=(lin(B4['t'+n],B4['d'+n],-.25) for n in'47')
M=dict(t4=B4['t4'],t1=lin(B4['t4'],B4['t7'],-.96),t9=lin(B4['t4'],B4['t7'],1.6667),x4=_x4,x1=lin(_x4,_x7,-.96),x9=lin(_x4,_x7,1.6667),s4={**_s4,'tx':1.2},s9={**lin(_s4,_s7,1.6667),'tx':1.2})
M['x9']['room']=50;M['x4']['room']=65
for v_ in M.values():v_.update({k:round(v_[k]) for k in('X','C','A','D','room','sp')})
def make(q,mini=False):
    V,T,X,C,A,D,w=(q[k] for k in'VTXCADw');g={};tx=q['tx'];it=q.get('it',0);o=10;f=V*q['fl'];k=K;sl=26;wf=V*.40
    tk=min(1,.06+.94*V/84);cut_=lambda a,b:a+(b-a)*tk;cut2=lambda c,a,b,z=.72:c+(cut_(a,b)-b)*z  # light weights: the cut ends of curves get lighter with the letter
    Vc=V*1.10;Tc=T*1.06;td=T*.80+V*.20;tc=td*1.06
    def stem(x,y0,y1,V=V,tl=None,tr=None,bl=None,br=None,slant=0):
        tl=f if tl is None else tl;tr=f if tr is None else tr;bl=f if bl is None else bl;br=f if br is None else br;h=y1-y0;z=.24
        return P(x-bl,y0).c(x+(bl+tl)/6,y0+z*h,x+(bl+tl)/6,y1-slant-z*h,x-tl,y1-slant).l(x+V+tr,y1).c(x+V-(br+tr)/6,y1-z*h,x+V-(br+tr)/6,y0+z*h,x+V+br,y0)
    def ed(p,xa,ya,xb,yb,fb):  # nearly straight edge that flares by fb on arrival
        return p.c(xa+(xb-xa)*.30,ya+(yb-ya)*.30,xa+(xb-xa)*.72,ya+(yb-ya)*.72,xb+fb,yb)
    def limb(t0,t1,yt,b0,b1,yb,ft=(0,0),fb=(0,0)):
        p=P(b0-fb[0],yb);ed(p,b0,yb,t0,yt,-ft[0]);p.l(t1+ft[1],yt);return ed(p,t1,yt,b1,yb,fb[1])
    def vee(W,H,wl,wr,a,fL=(f,f),fR=(f,f),sh=.10):
        c=W*.5+(wl-wr)*sh;s=(W-wr-wl)/(W-2*a);yi=H*(1-s);xi=wl+(c-a)*s
        p=P(c-a,0);ed(p,c-a,0,0,H,-fL[0]);p.l(wl+fL[1],H);ed(p,wl,H,xi,yi,0);ed(p,xi,yi,W-wr,H,-fR[0]);p.l(W+fR[1],H);return ed(p,W,H,c+a,0,0),c
    def arm(x0,x1,y,Th,up,dn,s=0):
        L=x1-x0;return P(x0,y-Th).l(x0,y).c(x0+L*.45,y,x0+L*.78,y+up*.10,x1,y+up).l(x1+s,y-Th-dn).c(x0+L*.80,y-Th-dn*.12,x0+L*.50,y-Th,x0,y-Th)
    def leg(W,x0,xm,xi,H=X,V=V,foot=True):
        yo,yi=H*.70,H*.60;p=P(x0,yo).v(xm,H+o,.62,.60)
        if foot:p.h(W,H*.56,.58,k).c(W,H*.30,W,H*.15,W+f*1.1,0).l(W-V-f*1.1,0).c(W-V,H*.15,W-V,H*.30,W-V,H*.56)
        else:p.h(W,H*.56,.58,k).c(W,H*.30,W,H*.2,W,-20).v(W-V*1.9,D,.60,.55).l(W-V*2.15,D+T*1.25).h(W-V,0,.5,.5).c(W-V,H*.15,W-V,H*.30,W-V,H*.56)
        return p.v(xi,H-T*1.18,.60,.52).h(x0,yi,.60,.60)
    ring=lambda W,y0,y1,V,T,tw=20,ty=16:[oval(0,y0-o,W,y1+o),oval(V,y0+T-o*.4,W-V,y1-T+o*.4,True,tilt=tw-30*it,ty=ty-26*it)]
    dm=V*q['dt']*(1+.75*(1-tk));dia=lambda x,y,s=1:P(x-dm*s,y).l(x-6*s,y+dm*.98*s,x+dm*s,y+6*s,x+6*s,y-dm*.98*s)
    head=lambda x,y1,y0=0:stem(x,y0,y1,tl=wf,tr=0,slant=sl)
    # --- n family
    W=500*w;g['n']=([head(0,X+4),leg(W,V*.55,W*.60,W*.515)],W);g['h']=([head(0,A),leg(W,V*.55,W*.60,W*.515)],W)
    W=776*w+V*.3;m=(W+V)/2;L2=lambda b,x:P(0,0) 
    l1=leg(m,V*.55,m*.62,m*.54);l2=tr([leg(W-m+V,V*.55,(W-m+V)*.62,(W-m+V)*.54)],lambda x,y:(x+m-V,y))[0];g['m']=([head(0,X+4),l1,l2],W)
    W=500*w;g['eng']=([head(0,X+4),leg(W,V*.55,W*.60,W*.515,foot=False)],W)
    g['nhookl']=([P(-wf,X+4-sl).l(V,X+4).c(V,X*.6,V,X*.2,V,-20).v(-V*.75,D,.60,.55).l(-V*1.0,D+T*1.25).h(0,0,.5,.5).c(0,X*.3,0,X*.6,-wf,X+4-sl),leg(W,V*.55,W*.60,W*.515)],W)
    W=542*w;g['o']=(ring(W,0,X,V*1.06,T),W)
    W=506*w;ub=P(-wf*.9,X-sl).l(V,X+4).c(V-f*.3,X*.80,V,X*.62,V,X*.40).v(W*.475,T*1.18-o,.62,.52).h(W-V*.55,X*.40,.60,.60).l(W-V*.55,X*.30).v(W*.40,-o,.60,.60).h(0,X*.40,.58,k).c(0,X*.62,f*.3,X*.80,-wf*.9,X-sl)
    g['u']=([ub,stem(W-V,0,X+4,tl=wf*.9,tr=0,slant=sl)],W)
    def bowl(W):
        return [P(W-V*.5,X*.80).c(W*.80,X*.96,W*.66,X+o,W*.54,X+o).h(0,X*.485,.56,k).v(W*.40,-o,.55,.55).c(W*.60,-o,W*.76,X*.09,W-V*.5,X*.26),
                P(W-V,X*.75,True).c(min(W*.72,W-V*1.32),X-T*.9,min(W*.62,W-V*1.50),X-T*.86,W*.52,X-T*.86).h(V*1.06,X*.52,.55,.55).v(W*.49,T*1.16,.55,.55).c(min(W*.62,W-V*1.45),T*1.16,min(W*.70,W-V*1.32),X*.18,W-V,X*.30)]
    W=520*w;B=bowl(W)
    g['d']=([stem(W-V,0,A,tl=wf*.9,tr=0,bl=0,slant=sl)]+B,W);g['q']=([stem(W-V,D,X+4,tl=0,tr=f*.4)]+B,W)
    g['b']=([stem(0,0,A,tl=wf,tr=0,bl=0,br=0,slant=sl)]+rot(B,W,X),W);g['p']=([stem(0,D,X+4,tl=wf,tr=0,slant=sl)]+rot(B,W,X),W)
    hk=lambda x,H=A,V=V:P(x,H*.45).c(x,H*.6,x,H*.66,x,H-190).v(x+V+104,H+o,.66,.60).c(x+V+132,H+o,x+V+150,H+2,x+V+168,H-12).l(x+V+146,H-V*.8-6).c(x+V+116,H-T*1.4,x+V+104,H-T*1.2,x+V+84,H-T*1.2).h(x+V,H-226,.62,.60).c(x+V,H*.66,x+V,H*.6,x+V,H*.45)  # hooked head
    g['bhook']=([P(0,0).l(0,A*.5,V,A*.5,V,0),hk(0)]+rot(B,W,X),W);g['dhook']=([stem(W-V,0,A*.5,tl=0,tr=0,bl=0),hk(W-V)]+B,W)
    g['dtail']=([P(W-V-wf*.9,A-sl).l(W,A).c(W,X,W,X*.3,W,-20).v(W+V*.95,D+T*1.1,.6,.5).l(W+V*1.15,D+T*.1).c(W+V*.8,D-6,W+V*.6,D-8,W+V*.45,D-8).h(W-V,-10,.6,.55).c(W-V,X*.3,W-V,X,W-V-wf*.9,A-sl)]+B,W)
    g['alpha']=([stem(W-V,0,X+4,tl=0,tr=f*.5,bl=0)]+B,W);kc=C/X;g['Alpha']=([stem(W*1.22-Vc,0,C+4,V=Vc,tl=0,tr=f*.5,bl=0)]+tr(bowl(W),lambda x,y:(x*1.22,y*kc)),W*1.22)
    W=542*w;g['oslash']=(g['o'][0]+[P(-6,-34).l(W-tc*.9,X+44,W+6,X+34,tc*.9,-44)],W)
    W=462*w
    st=P(28+20*(1-tk),X*cut_(.892,.675)).l(48,X*.892).c(106,X*.975,170*w,X+o,238*w,X+o).h(W,X*.64,.60,.56).c(W,X*.34,W,X*.16,W+f*1.1,0).l(W-V-f*.5,0).c(W-V,X*.15,W-V,X*.34,W-V,X*.62).v(222*w,X-T*1.10,.60,.56).c(150*w,X-T*1.10,92,X*cut2(.80,.892,.675),28+20*(1-tk),X*cut_(.892,.675))
    bo=P(W-V*.5,X*.60).c(W*.62,X*.57,0,X*.60,0,X*.255).v(W*.33,-o,.58,.56).c(W*.52,-o,W*.68,X*.07,W-V*.5,X*.24)
    bi=P(W-V,X*.60-T*1.05,True).c(W*.56,X*.57-T*1.05,V*1.02,X*.47,V*1.02,X*.265).v(W*.445,T*1.22,.56,.56).c(W*.55,T*1.22,W*.64,X*.17,W-V,X*.27)
    g['a']=([st,bo,bi],W)
    def ee(W,H,V,T):
        yb=H*.50;r=26
        e=P(W-4,yb+r+T*.5).v(W*.525,H+o,.60,.55).h(0,H*.49,.56,.56).v(W*.53,-o,.56,.56).c(W*.72,-o,W*.88,H*.09,W*.985,H*.225).l(W*.955,H*.225+T*.55).c(W*.86,H*.105+T*.85,W*.75,T*1.18,W*.63,T*1.18).h(V*1.06,yb-T*.42,.55,.50).l(W-4,yb+r-T*.42)
        return [e,P(V*1.08,yb+T*.5+4,True).c(V*1.12,H*.76,W*.37,H-T*.80,W*.50,H-T*.80).c(W*.66,H-T*.80,W-V*1.02,H*.80,W-V*1.02,yb+r*.82+T*.5)]
    W=488*w;g['e']=(ee(W,X,V,T),W);g['schwa']=(rot(g['e'][0],W,X),W)
    def cc(W,X,V,T,m=.49,e1=.905,cut=.655):
        return P(W*.965,X*e1).c(W*.86,X*.975,W*.72,X+o,W*.565,X+o).h(0,X*m,.56,.56).v(W*.555,-o,.56,.56).c(W*.76,-o,W*.91,X*.085,W,X*.215).l(W*.97,X*.215+T*.55).c(W*.88,X*.095+T*.85,W*.78,T*1.18,W*.66,T*1.18).h(V*1.06,X*(m+.03),.55,.55).v(W*.55,X-T*.9,.55,.52).c(W*.68,X-T*.9,W*.82,X*cut2(.80,e1,cut),W*cut_(.965,.925),X*cut_(e1,cut))
    W=452*w;g['c']=([cc(W,X,V,T,e1=.905+.012*tx,cut=.655+.05*tx)],W);g['oopen']=(mir(g['c'][0],W),W)
    def spine(p,x0,xc,yc,x1,y1,tn,B):  # from the side (x0, current y) through the middle to the other side; no curvature left at the middle, so no flat part
        s_=1 if x1>x0 else -1;at=lambda x:yc+(xc-x)*tn;a=at(x0);b=at(x1);u=1 if s_>0 else -1
        a=min(a,p.y-12) if u>0 else max(a,p.y+12);b=max(b,y1+12) if u>0 else min(b,y1-12)
        return p.c(x0,a,xc-s_*B,at(xc-s_*B),xc,yc).c(xc+s_*B,at(xc+s_*B),x1,b,x1,y1)
    def ess_(W,X,V,T,Sp,ang=22):
        l=10;Vb=V*.88;tn=math.tan(math.radians(ang));xc=W*.505;h=Sp/2/math.cos(math.radians(ang));lo,hi=X*.503-h,X*.503+h;top,ti=X+o,X-T*.92;eo=(top+lo)/2;ei=(ti+hi)/2;fo=(hi-o)/2;fi=(lo+T*.92)/2;B=W*.21;Bi=W*.13
        p=P(W*.93,X*.915).c(W*.80,X*.98,W*.68,X+o,W*.52,X+o).h(l,eo,.60,.56);spine(p,l,xc,lo,W-Vb,fi,tn,(B+Bi)/2)
        p.v(W*.47,T*.92,.60,.60).c(W*.32,T*.92,W*.17,X*cut2(.18,.085,.345),W*cut_(0,.045),X*cut_(.085,.345)).l(0,X*.085).c(W*.14,X*.02,W*.30,-o,W*.47,-o).h(W,fo,.60,.56);spine(p,W,xc,hi,l+Vb,ei,tn,(B+Bi)/2)
        p.v(W*.53,X-T*.92,.60,.60).c(W*.67,X-T*.92,W*.80,X*cut2(.83,.915,.675),W*cut_(.93,.90),X*cut_(.915,.675));return [p]
    W=398*w;g['s']=(ess_(W,X,V,T,V*1.04),W)
    W=V+176+64*tx;sh=70+34*tx;tu_=22+22*tx
    def bar(x0,x1,y,T):return P(x0,y-T-6).l(x0+6,y).l(x1+6,y+4).l(x1,y-T-10).c(x1-40,y-T+4,x0+40,y-T+2,x0,y-T-6)
    t=P(V,X+140+tu_).c(V-6,X*.80,V,X*.60,V,X*.32).v(V+92,T*1.1,.62,.60).c(V+124,T*1.1,V+152,X*.03+T*.95,W,X*.09+T*.85).l(W+12,X*.04+T*.8).c(W-30,X*.03,V+118,-o,V+62,-o).h(0,X*.27,.60,.58).c(0,X*.6,0,X*.8,-2,X*(.90+.05*tx)).c(V*(.35-.38*tx),X+30+25*tx,V*(.72-.76*tx),X+82+18*tx,V*(1-1.05*tx),X+140-8*tx).l(V,X+140+tu_)
    g['t']=([t.moved(sh),bar(0,sh+W-10-14*tx,X,T)],sh+W)
    W=V+100;g['l']=([P(-wf*.9,A-sl).l(V,A).c(V-f*.4,A*.72,V,A*.5,V,X*.28).v(V+50,T*1.1,.62,.60).c(V+68,T*1.1,V+84,T*1.1+4,W,T*1.1+22).l(W+11,T*.62).c(W-18,2,V+62,-o,V+34,-o).h(0,X*.25,.60,.58).c(0,A*.45,f*.4,A*.72,-wf*.9,A-sl)],W)
    yd=X+max(152,dm+72);g['idotless']=([head(0,X+4)],V);g['i']=(g['idotless'][0]+[dia(V*.46,yd)],V)
    jj=P(-wf,X+4-sl).l(V,X+4).c(V,X*.6,V,X*.2,V,-20).v(-V*.80,D,.60,.55).l(-V*1.05,D+T*1.25).h(0,0,.5,.5).c(0,X*.3,0,X*.6,-wf,X+4-sl)
    g['jdotless']=([jj],V);g['j']=([jj,dia(V*.46,yd)],V)
    W=(336-12*tx)*w;g['r']=([head(0,X+4),P(V*.55,X*.70).c(V*.95,X*.90,W*.58,X+o+2,W*.80,X+o+2).c(W*.88,X+o+2,W*.95,X+4,W,X-6).l(W-24,X-V*.98).c(W*.82,X+7-V*.90,W*.75,X+10-V*.86,W*.67,X+8-V*.87).c(W*.50,X-V*.92,V*1.05,X*.72,V*.55,X*.54)],W)
    W=V+(192 if tx else 178);sh=80 if tx else 66;fb=lambda y0:P(-f,y0).c(f*.3,X*.2,0,X*.45,0,A-190).v(V+112,A+o,.66,.60).c(V+140,A+o,V+160,A+2,W,A-12).l(W-24,A-V*.92-6).c(V+122,A-T*1.5,V+112,A-T*1.24,V+90,A-T*1.24).h(V,A-226,.62,.60).c(V,X*.45,V-f*.3,X*.2,V+f,y0).moved(sh)
    g['f']=([fb(0),bar(0,sh+V+124,X,T)],sh+W-16)
    g['fhook']=([fb(0),P(sh,X*.3).l(sh+V,X*.3).c(sh+V,X*.2,sh+V,0,sh+V,-20).v(sh-V*.80,D,.60,.55).l(sh-V*1.05,D+T*1.25).h(sh,0,.5,.5),bar(0,sh+V+124,X,T)],sh+W-16)
    W=476*w;w1=W*.86;yb=X*.31;vg=V*.92;tg=T*.88;low_=D+4
    up=[oval(8,yb-o,8+w1,X+o),oval(8+vg,yb+tg-o*.3,8+w1-vg,X-tg+o*.3,True,tilt=14,ty=8)]
    ear=P(w1*.80,X*.915).c(w1*.95,X*.93,W*.90,X*.965,W+4,X+16).l(W+14,X+16-T*.55-V*.5).c(W*.96,X-T*.4-V*.55,W*.90,X-T*.4-V*.55,w1*.90,X*.80)
    y1=max(V*.62,T*.95)
    link=P(w1*.30,yb+18).c(w1*.18,yb-6,V*.34,X*.225,V*.34,X*.135).c(V*.34,X*.05,w1*.26,y1-T*.95+6,w1*.46,y1-T*.95).l(w1*.66,y1).c(w1*.46,y1,V*1.02,y1,V*1.02,X*.185).c(V*1.02,X*.225,w1*.34,yb-4,w1*.46,yb+6)
    low=[P(-6,-92).c(-6,-30,w1*.12,V*.16,w1*.32,y1-12).l(w1*.58,y1,W*.62,y1).c(W*.87,y1,W+2,V*.22,W+2,-62).v(W*.45,low_-o,.58,.56).h(-6,-92,.58,.60),
         P(V*.76,-86,True).c(V*.76,-44,w1*.24,y1-T*1.34,W*.43,y1-T*1.34).c(W*.70,y1-T*1.34,W-V*.78,-40,W-V*.78,-80).v(W*.48,low_+T*.80,.56,.56).h(V*.76,-86,.56,.58)]
    g['g']=(up+[ear,link]+low,W)
    # --- diagonals
    W=486*w;c_,_=vee(W,X,V*1.05,td*1.10,V*.30);g['v']=([c_],W)
    W=490*w;wr=td*1.10;a=wr/2;c_,c=vee(W,X,V*1.10,wr,a);s_=(W-c-a)/X;xo=lambda y:W-s_*(X-y);xn=lambda y:W-wr-s_*(X-y)
    tail=P(W+f,X);ed(tail,W,X,xo(24),24,0).c(xo(-82),-82,W*.34,D,W*.12,D).l(W*.02,D+T*.35+V*.62).c(W*.16,D+T*1.0+V*.12,xn(-100),-100,xn(2),2);ed(tail,xn(2),2,W-wr,X,-f)
    # The left arm ends inside the long stroke: a whole v under it would lay two edges on one line, which a screen draws darker.
    sv=(W-wr-V*1.10)/(W-2*a);yi=X*(1-sv);xi=V*1.10+(c-a)*sv;arm_=P(c-a,0);ed(arm_,c-a,0,0,X,-f);arm_.l(V*1.10+f,X);ed(arm_,V*1.10,X,xi,yi,0);arm_.l(xi+wr*.5,yi).l(xn(8)+wr*.5,8)
    g['y']=([arm_,tail],W)
    hy=P(xn(X*.6),X*.6).l(xn(X*.72),X*.72).c(xn(X*.92),X*.92,W*1.02,X+o,W*1.16,X+o).l(W*1.25,X-4).l(W*1.20,X-T*1.05-V*.35).c(W*1.10,X-T*1.1-V*.1,xo(X*.86),X*.86,xo(X*.72),X*.72).l(xo(X*.6),X*.6)
    c2,_=vee(W,X,V*1.10,wr,a,fR=(0,0));cutv=P(c-a,0);ed(cutv,c-a,0,0,X,-f);cutv.l(V*1.10+f,X);xi=V*1.10+(c-a)*((W-wr-V*1.1)/(W-2*a));yi=X*(1-(W-wr-V*1.1)/(W-2*a));ed(cutv,V*1.1,X,xi,yi,0);cutv.l(xn(X*.64),X*.64,xo(X*.64),X*.64,c+a,0)
    tl2=P(xo(X*.3),X*.3).l(xo(-40),-40).c(xo(-105),-105,W*.36,D,W*.12,D).l(W*.02,D+T*.35+V*.62).c(W*.12,D+T*1.05+V*.2,xn(-100),-100,xn(-30),-30).l(xn(X*.3),X*.3)
    g['yhook']=([cutv,hy,tl2],W)
    W1=404*w;v1,_=vee(W1,X,V*.99,td*1.04,V*.28,fR=(0,0));v2,_=vee(W1,X,V*.99,td*1.04,V*.28,fL=(0,0));ov=td*1.04;g['w']=([v1,v2.moved(W1-ov)],2*W1-ov)
    W=482*w;xl=V*1.08;xt=td*1.16;g['x']=([limb(4,4+xl,X,W-4-xl,W-4,0,(f,f),(f,f)),limb(W-20-xt,W-20,X,14,14+xt,0,(f,f),(f,f))],W)
    def kk(W,H,V,top,vd,tdg):
        xt=tdg*1.16;xl=vd*1.06;y0=H*.32;x0=V*.86-xt;mx=(W-xt-16-x0)/(H-y0);ya=H*.55;lx=x0+mx*(ya-y0)+xt*.25;yz=ya+(xl-xt*.5)/mx
        p=P(lx,ya).l(lx+xl,yz);ed(p,lx+xl,yz,W+4,0,f*.5);p.l(W+4-xl*1.02-f*.5,0);ed(p,W+4-xl*1.02,0,lx,ya,0);return [limb(W-xt-16,W-16,H,x0,x0+xt,y0,(f,f)),p]
    W=488*w;g['k']=([head(0,A)]+kk(W,X,V,A,V,td),W);g['khook']=([P(-f,0).c(0,A*.12,0,A*.3,0,A*.5).l(V,A*.5).c(V,A*.3,V,A*.12,V+f,0),hk(0)]+kk(W,X,V,A,V,td),W)
    def zz(W,H,V,Th):
        xl=V*1.06;return [P(W-22,H).l(W-14,H-Th*.7).l(xl+4,Th*.6).l(4,0).l(0,Th*.7).l(W-22-xl,H-Th*.6).l(W-22-xl+10,H),mir([arm(0,W-30,H,Th,0,V*.30,4)],W-8)[0],arm(6,W,Th,Th,V*.32,0,-4)]
    W=430*w;g['z']=(zz(W,X,V,T*1.04),W)
    g['upsilon']=([P(-wf*.8,X-sl).l(V*1.05,X+4).c(V*1.0,X*.7,V*1.05,X*.45,W*.50,T*1.15).c(W*.80,T*1.6,W-V*.98,X*.36,W-V*.98,X*.56).c(W-V*.98,X*.70,W*cut_(.93,.72),X*cut_(.90,.72),W*cut_(.81,.64),X*cut_(.965,.86)).c(W*cut_(.82,.70),X*1.0,W*.80,X+o,W*.84,X+o).c(W*.96,X*.96,W,X*.80,W,X*.60).c(W,X*.24,W*.72,-o,W*.44,-o).c(W*.18,-o,V*.10,X*.40,-wf*.8,X-sl)],W)
    W=486*w;c_,c=vee(W,X,V*1.10,td*1.10,td*.55);lo=[P(c-td*.55,24).l(c+td*.55,24).c(c+td*.7,-60,c+V*.75,-90,c+V*.75,D*.62).v(c,D-4,.55,.55).h(c-V*.75,D*.62,.55,.55).c(c-V*.75,-90,c-td*.7,-60,c-td*.55,24),P(c,-54,True).c(c+V*.10,-90,c+V*.20,-108,c+V*.20,D*.62).v(c,D+T*.8,.5,.5).h(c-V*.20,D*.62,.5,.5).c(c-V*.20,-108,c-V*.10,-90,c,-54)];g['gamma']=([c_]+lo,W)
    # --- open e / three
    def eps(W,H,V,T,l=16):
        yb=H*.512-T*.5;yt=yb+T
        return [P(W*.93,H*.905).c(W*.82,H*.97,W*.70,H+o,W*.55,H+o).h(l,H*.745,.58,.56).c(l,H*.63,W*.14,H*.555,W*.32,H*.522).c(W*.11,H*.49,0,H*.40,0,H*.262).v(W*.53,-o,.58,.56).c(W*.70,-o,W*.86,H*.03,W*.985,H*.105).l(W*cut_(.985,.945),H*cut_(.105,.33)).c(W*.84,H*cut2(.19,.105,.33),W*.68,T*.95,W*.54,T*.95).h(V*1.02,H*.272,.56,.55).v(W*.52,yb,.56,.5).l(W*.72,yb).l(W*.74,yt).l(W*.52,yt).h(l+V*.96,H*.742,.5,.55).v(W*.56,H-T*.95,.55,.55).c(W*.68,H-T*.95,W*.80,H*cut2(.82,.905,.69),W*cut_(.93,.90),H*cut_(.905,.69))]
    W=418*w;g['eopen']=(eps(W,X,V,T),W)
    # --- bars through letters
    def cross(n,W0,y,x0=None,x1=None,ex=.62):return [P(-V*ex,y-T*.45).l(-V*ex,y+T*.45,W0+V*ex,y+T*.55,W0+V*ex,y-T*.35)]
    g['istroke']=(g['i'][0]+cross('i',V,X*.46,ex=1.0),V);g['ubar']=(g['u'][0]+cross('u',506*w,X*.46),506*w)
    # --- capitals
    W=672*w;c_,c=vee(W,C,tc*1.06,Vc*1.06,V*.34,sh=.10);yb=C*.235;xL=(c-V*.34)*yb/C+tc*.5;xR=W-(W-c-V*.34)*yb/C-Vc*.5;g['A']=(flip([c_],C)+[rect(xL,yb,xR,yb+Tc)],W)
    def dee(W,x0=0):return [P(x0+Vc*.5,C).l(x0+W*.40,C).h(x0+W,C*.5,.58,.56).v(x0+W*.40,0,.56,.58).l(x0+Vc*.5,0),P(x0+Vc-f*.2,C-Tc,True).l(x0+W*.385,C-Tc).h(x0+W-Vc*1.08,C*.505,.58,.56).v(x0+W*.385,Tc,.56,.58).l(x0+Vc-f*.2,Tc)]
    capst=lambda x=0:stem(x,0,C,V=Vc)
    W=652*w;g['D']=([capst()]+dee(W),W)
    def bee(W):
        u=W*.915;m=C*.515
        return [P(Vc*.5,C).l(W*.46,C).h(u,C*.755,.58,.56).v(W*.46,m-Tc*.2,.56,.58).l(Vc*.5,m-Tc*.2),P(Vc-f*.2,C-Tc*.95,True).l(W*.43,C-Tc*.95).h(u-Vc*1.0,C*.75,.58,.56).v(W*.43,m+Tc*.5,.56,.58).l(Vc-f*.2,m+Tc*.5),
                P(Vc*.5,m+Tc*.3).l(W*.48,m+Tc*.3).h(W,C*.268,.58,.56).v(W*.48,0,.56,.58).l(Vc*.5,0),P(Vc-f*.2,m-Tc*.5,True).l(W*.46,m-Tc*.5).h(W-Vc*1.06,C*.265,.58,.56).v(W*.46,Tc*.95,.56,.58).l(Vc-f*.2,Tc*.95)]
    W=560*w;g['B']=([capst()]+bee(W),W)
    kx_=V*1.35+70*(1-tk);ki_=kx_-V*.93;capk=lambda x:P(x-kx_,C*.70).c(x-kx_,C*.88,x-kx_*.67,C,x+Vc*.6,C).l(x+Vc*.6,C-Tc*1.0).c(x-ki_*.24,C-Tc*1.0,x-ki_,C*.86,x-ki_,C*.70)
    g['Bhook']=(g['B'][0]+[capk(0)],W);g['Dhook']=(g['D'][0]+[capk(0)],652*w)
    W=628*w;g['C']=([cc(W,C,Vc,Tc,e1=.895,cut=.70)],W);g['Oopen']=(mir(g['C'][0],W),W)
    sf=V*.40
    W=486*w;m=C*.525;E_=[capst(),arm(Vc*.5,W-12,C,Tc,0,sf,6),arm(Vc*.5,W*.88,m+Tc*.5,Tc,sf*.42,sf*.42),arm(Vc*.5,W,Tc,Tc,sf*1.1,0,-6)];g['E']=(E_,W)
    W=466*w;g['F']=([capst(),arm(Vc*.5,W,C,Tc,0,sf,6),arm(Vc*.5,W*.88,C*.49+Tc*.5,Tc,sf*.42,sf*.42)],W)
    g['Fhook']=([P(-f,C).l(Vc+f,C).c(Vc,C*.8,Vc,C*.3,Vc,-20).v(-V*.80,D,.60,.55).l(-V*1.05,D+T*1.25).h(0,0,.5,.5).c(0,C*.3,0,C*.8,-f,C)]+g['F'][0][1:],W)
    W=664*w
    p=P(W*.905,C*.90).c(W*.80,C*.975,W*.68,C+o,W*.55,C+o).h(0,C*.49,.56,.56).v(W*.55,-o,.56,.56).c(W*.70,-o,W*.84,C*.03,W*.945,C*.10).l(W*.945-Vc*.55,C*.10+T*.9).c(W*.74,C*.03+T*1.0,W*.68,Tc*1.2,W*.60,Tc*1.2).h(Vc*1.08,C*.51,.55,.55).v(W*.545,C-Tc,.55,.55).c(W*.66,C-Tc,W*.77,C*cut2(.85,.90,.70),W*cut_(.905,.885),C*cut_(.90,.70))
    g['G']=([p,P(W*.945-Vc,C*.08).c(W*.945-Vc,C*.2,W*.945-Vc+f*.3,C*.32,W*.945-Vc-f*1.2,C*.415).l(W*.945+f*1.8,C*.43).c(W*.945-f*.2,C*.32,W*.945,C*.22,W*.945,C*.10)],W)
    W=672*w;hb=lambda y=C*.525:rect(Vc*.5,y-Tc*.5,W-Vc*.5,y+Tc*.5);g['H']=([capst(),capst(W-Vc),hb()],W)
    g['I']=([capst()],Vc);g['Istroke']=([capst()]+cross('I',Vc,C*.5,ex=.8),Vc)
    W=330*w;g['J']=([P(W-Vc-f,C).l(W+f,C).c(W-f*.2,C*.75,W,C*.5,W,C*.26).v(W*.40,-o,.62,.58).c(W*.24,-o,W*.10,C*.02,0,C*.075).l(W*.05,C*.075+V*1.12).c(W*.14,C*.10+T*.6,W*.26,Tc*1.05,W*.36,Tc*1.05).h(W-Vc,C*.29,.55,.60).c(W-Vc,C*.5,W-Vc+f*.2,C*.75,W-Vc-f,C)],W)
    W=608*w;g['K']=([capst()]+kk(W,C,Vc,C,Vc,tc),W);g['Khook']=(g['K'][0]+[P(W-16-tc*1.16,C*.94).l(W-16,C*.94).c(W+V*.2,C*.94,W+V*.5,C*.90,W+V*.5,C*.72).l(W+V*1.3,C*.70).c(W+V*1.35,C*.94,W+V*.8,C+4,W-16,C+4).l(W-16-tc*1.16,C)],W)
    W=470*w;g['L']=([capst(),arm(Vc*.5,W,Tc,Tc,sf*1.2,0,-6)],W)
    W=800*w;v0=tc*1.05;c_,_=vee(W-v0*.55-Vc*.62,C,Vc*1.02,tc*1.0,V*.32,fL=(0,0),fR=(0,0));g['M']=([stem(0,0,C,V=v0,tr=0),c_.moved(v0*.18),stem(W-Vc,0,C,V=Vc,tl=0)],W)
    W=684*w;Nn=[stem(0,0,C,V=v0,tr=0),limb(0,Vc*1.24,C,W-Vc*1.24,W,0,(f,0),(0,0)),stem(W-v0,0,C,V=v0,bl=0,br=0)];g['N']=(Nn,W)
    g['Nhookl']=(Nn[1:]+[P(-f,C).l(v0,C).c(v0,C*.6,v0,C*.2,v0,-20).v(-V*.85,D,.60,.55).l(-V*1.1,D+T*1.25).h(0,0,.5,.5).c(0,C*.3,0,C*.8,-f,C)],W)
    W=640*w;g['Eng']=([stem(0,0,C,V=Vc,tl=wf,tr=0,slant=sl),leg(W,Vc*.55,W*.60,W*.515,H=C,V=Vc,foot=False)],W)
    W=726*w;O_=ring(W,0,C,Vc*1.05,Tc,tw=20,ty=24);g['O']=(O_,W);g['Oslash']=(O_+[P(8,-36).l(W-tc,C+46,W-8,C+36,tc,-46)],W);g['Q']=(O_+[P(W*.50,C*.205).c(W*.60,C*.19,W*.66,C*.06,W*.80,-C*.035).c(W*.90,-C*.10,W*1.0,-C*.12,W*1.08,-C*.115).l(W*1.06,-C*.115-V*.62).c(W*.88,-C*.115-V*.72,W*cut_(.87,.74),-C*cut_(.10,.13)-T*.3,W*cut_(.77,.62),-C*cut_(.028,.02)).c(W*cut_(.66,.55),C*cut_(.055,.04),W*cut_(.60,.52),C*cut_(.17,.10),W*cut_(.49,.42),C*cut_(.19,.13))],W)
    def pee(W,b):return [P(Vc*.5,C).l(W*.50,C).h(W,C-(C-b)*.5,.58,.56).v(W*.50,b,.56,.58).l(Vc*.5,b),P(Vc-f*.2,C-Tc*.95,True).l(W*.47,C-Tc*.95).h(W-Vc*1.05,C-(C-b)*.51,.58,.56).v(W*.47,b+Tc*.95,.56,.58).l(Vc-f*.2,b+Tc*.95)]
    W=544*w;g['P']=([capst()]+pee(W,C*.385),W)
    W=590*w;g['R']=([capst()]+pee(W*.915,C*.43)+[P(W*.36,C*.45).l(W*.36+Vc*1.0,C*.47).c(W*.72,C*.27,W*.86,C*.10,W*1.05,0).l(W*1.05-Vc*1.62,0).c(W*cut_(.83,.64),C*.10,W*cut_(.69,.52),C*.27,W*.36,C*.45)],W*1.02)
    W=(500+40*tx)*w;g['S']=(ess_(W,C,Vc,Tc,Vc*1.04,22+3*tx),W)
    W=590*w;g['T']=([stem(W/2-Vc/2,0,C-Tc*.4,V=Vc,tl=0,tr=0),arm(W/2,W,C,Tc,0,sf,6),mir([arm(W/2,W,C,Tc,0,sf,6)],W)[0]],W)
    W=650*w;vr=T*.42+V*.58
    U_=P(-f,C).l(Vc+f,C);ed(U_,Vc,C,Vc,C*.36,0).v(W*.505,Tc*1.05-o*.4,.58,.56).h(W-vr,C*.36,.56,.58);ed(U_,W-vr,C*.36,W-vr,C,-f).l(W+f,C);ed(U_,W,C,W,C*.36,0).v(W*.5,-o,.58,.56).h(0,C*.36,.56,.58);ed(U_,0,C*.36,0,C,-f);g['U']=([U_],W);g['Ubar']=([U_]+cross('U',W,C*.52,ex=.6),W)
    W=654*w;c_,_=vee(W,C,Vc*1.07,tc*1.07,V*.32);g['V']=([c_],W)
    g['Vhook']=([P(-wf*.4,C).l(Vc*1.05,C).c(Vc*1.0,C*.7,Vc*1.05,C*.42,W*.48,Tc*1.15).c(W*.80,Tc*1.6,W-Vc*.98,C*.36,W-Vc*.98,C*.60).c(W-Vc*.98,C*.72,W*cut_(.94,.76),C*cut_(.92,.76),W*cut_(.845,.70),C*cut_(.97,.87)).c(W*cut_(.85,.75),C*1.0,W*.84,C+o,W*.87,C+o).c(W*.97,C*.96,W,C*.82,W,C*.62).c(W,C*.24,W*.72,-o,W*.44,-o).c(W*.18,-o,Vc*.10,C*.40,-wf*.4,C)],W)
    W1=520*w;v1,_=vee(W1,C,Vc*1.04,tc*1.04,V*.30,fR=(0,0));v2,_=vee(W1,C,Vc*1.04,tc*1.04,V*.30,fL=(0,0));ov=tc*1.04;g['W']=([v1,v2.moved(W1-ov)],2*W1-ov)
    W=632*w;xl=Vc*1.14;xt=tc*1.16;g['X']=([limb(6,6+xl,C,W-xl,W,0,(f,f),(f,f)),limb(W-26-xt,W-26,C,10,10+xt,0,(f,f),(f,f))],W)
    W=610*w;c_,c=vee(W,C*.60,Vc*1.12,tc*1.14,Vc*.5);g['Y']=(mv([c_],0,C*.40)+[stem(c-Vc*.5,0,C*.42,V=Vc,tl=0,tr=0)],W)
    g['Yhook']=(g['Y'][0]+[P(W-tc*1.6,C*.93).l(W+f,C*.94).c(W+V*.45,C*.94,W+V*.6,C*.88,W+V*.6,C*.72).l(W+V*1.4,C*.70).c(W+V*1.45,C*.94,W+V*.9,C+4,W-10,C+4).l(W-tc*1.4,C)],W)
    W=560*w;g['Z']=(zz(W,C,Vc,Tc),W)
    W=520*w;g['Eopen']=(eps(W,C,Vc,Tc),W);W=640*w;g['Schwa']=(rot(ee(W,C,Vc,Tc),W,C),W)
    W=640*w;c_,c=vee(W,C,Vc*1.07,tc*1.07,td*.55);g['Gamma']=([c_]+[x.moved(c-(486*w*.5+(V*1.10-td*1.10)*.10)) for x in lo],W)
    g['Dstroke']=(g['D'][0]+[P(-V*.7,C*.5-Tc*.45).l(-V*.7,C*.5+Tc*.5,652*w*.52,C*.5+Tc*.5,652*w*.52,C*.5-Tc*.45)],652*w)
    # --- figures
    F_=w;W=(556+14*tx)*F_;g['zero']=(ring(W,0,C,Vc,Tc,tw=16,ty=26),W)
    x=95*(1-tk)+1.36*min(V,100)+.9*max(0,V-100)+(.94*min(V,100)+34)*tx;fy=.735-.085*tx;g['one']=([stem(x,0,C,V=Vc,tl=0,tr=0),P(0,C*fy).c(x*.45,C*(fy+.055),x*.78,C*.88,x-3,C).l(x+Vc*.7,C).l(x+Vc*.5,C-V*1.35).c(x*.86,C-V*1.1,x*.50,C*(fy-.01)-T*(.35+.3*tx),10,C*fy-T*(.95+.35*tx))],x+Vc)
    of=x+Vc*.5;g['onefoot']=(g['one'][0]+[arm(of,of+V*2.15,Tc,Tc,V*.10,0,-3),mir([arm(0,V*2.15,Tc,Tc,V*.10,0,-3)],0)[0].moved(of)],of+V*2.15)
    W=508*F_
    g['two']=([P(cut_(32,10),C*cut_(.902,.685)).l(32,C*.902).c(92*w,C*.975,168*w,C+o,236*w,C+o).h(W-26,C*.72,.58,.56).c(W-26,C*.52,W*cut_(.50,.62),C*cut_(.33,.36),W*cut_(.05,.30),Tc*1.30).c(W*.55,Tc*1.18,W*.78,Tc*1.22,W-8,Tc*1.2+V*.62).l(W+8,0,0,0,0,Tc*.62).c(W*.36,C*.30,W-26-Vc*1.08,C*.50,W-26-Vc*1.08,C*.70).v(212*w,C-Tc*1.05,.56,.56).c(140*w,C-Tc*1.05,72,C*cut2(.80,.902,.685),cut_(32,10),C*cut_(.902,.685))],W)
    W=496*F_;g['three']=(mir(eps(W,C,Vc,Tc),W),W)
    W=568*F_;xs=W*.60;yb=C*.215;bt=max(Tc*1.12,1)
    g['four']=([stem(xs,0,C,V=Vc,tl=0,tr=0),rect(0,yb,W,yb+bt),P(0,yb+bt*.3).l(0,yb+bt,xs+Vc*.12,C,xs+Vc*.6,C,xs+Vc*.5,C-V*1.15,bt*1.27,yb+bt*.8,bt*1.16,yb+bt*.3)],W)
    W=(506-14*tx)*F_;tb=C*(.628+.026*tx);v5=T*1.15+(V*.98-T*1.15)*.75*tx;xb=W*(.075+.02*tx);xt_=W*(.12+.0*tx);g['five']=([arm(xt_+v5*.3,W*.97,C,Tc*(1.08+.10*tx),0,sf*.9,6),limb(xt_,xt_+v5,C,xb,xb+v5,C*.44),
        P(xb,C*.44).c(W*.18,C*.555,W*.32,tb,W*.47,tb).h(W,C*.31,.56,.56).v(W*.44,-o,.56,.56).c(W*.28,-o,W*.12,C*.02,-14*tx,C*(.095-.02*tx)).l(W*cut_(0,.035+.01*tx)-14*tx,C*cut_(.095-.02*tx,.31-.075*tx)).c(W*.14,C*cut2(.19-.02*tx,.095-.02*tx,.31-.075*tx),W*.28,Tc*.98,W*.41,Tc*.98).h(W-Vc*1.05,C*.305,.56,.55).v(W*.43,tb-Tc*1.05,.55,.55).c(W*.32,tb-Tc*1.05,W*.27,C*.50,xb+v5,C*.44)],W)
    W=536*F_;H6=C*.625;six=[oval(0,-o,W,H6),oval(Vc*1.05,Tc-o*.4,W-Vc,H6-Tc,True,tilt=14,ty=18),P(0,C*.29).c(0,C*.68,W*.34,C*.96,W*.80,C+o).l(W*.88,C-Tc*.85).c(W*cut_(.40,.56),C*cut_(.945,.86),Vc*.98,C*cut_(.67,.62),Vc*.98,C*.34).l(Vc*.6,C*.24)];g['six']=(six,W);g['nine']=(rot(six,W,C),W)
    W=500*F_;g['seven']=([P(W-10,C).l(W,C-Tc*.75).c(W*.74,C*.62,W*.52,C*.32,W*.455,0).l(W*.455-Vc*1.06-f,0).c(W*cut_(.50,.345),C*.34,W*cut_(.70,.535),C*cut_(.62,.64),W*cut_(.95,.765),C-Tc*.8).l(W*cut_(.88,.70),C),mir([arm(0,W*.86,C,Tc*1.08,0,sf,4)],W*.86)[0]],W)
    W=524*F_;m=C*.535;x1=26
    m=C*.53;g['eight']=([oval(x1,m-Tc*.40,W-x1,C+o),oval(x1+Vc*.88,m+Tc*.46,W-x1-Vc*.88,C-Tc*.92+o*.4,True,tilt=10,ty=10),oval(0,-o,W,m+Tc*.40),oval(Vc*.98,Tc*.92-o*.4,W-Vc*.98,m-Tc*.46,True,tilt=12,ty=12)],W)
    # --- ligature letters
    ew=488*w;aw=462*w;g['ae']=(g['a'][0]+[p.moved(aw-V) for p in g['e'][0]],aw-V+ew);ow=542*w;g['oe']=(g['o'][0]+[p.moved(ow-V*1.0) for p in g['e'][0]],ow-V+ew)
    OE=640*w;xe=OE-Vc*.98;g['OE']=([P(xe+Vc*.5,C).l(OE*.55,C).h(0,C*.5,.58,.56).v(OE*.55,0,.56,.58).l(xe+Vc*.5,0),P(xe+f,C-Tc,True).l(OE*.56,C-Tc).h(Vc*1.05,C*.5,.58,.56).v(OE*.56,Tc,.56,.58).l(xe+f,Tc)]+[p.moved(xe) for p in E_],xe+486*w)
    AE=W=420*w;g['AE']=([limb(W-tc*.2,W+Vc*.5,C,0,tc*1.12,0,(0,0),(f,0)),rect(W*.36,C*.235,W+Vc*.5,C*.235+Tc)]+[p.moved(W) for p in E_]+[P(W-tc*.3,C).l(W+Vc,C,W+Vc,C-Tc,W-tc*.3,C-Tc)],W+486*w)
    hW=500*w;g['hbar']=(g['h'][0]+[P(-V*.62,A*.80-T*.45).l(-V*.62,A*.80+T*.45,hW*.56,A*.80+T*.5,hW*.56,A*.80-T*.4)],hW)
    dW=520*w;g['dcroat']=(g['d'][0]+[P(dW-V-dW*.42,A*.80-T*.45).l(dW-V-dW*.42,A*.80+T*.45,dW+V*.55,A*.80+T*.5,dW+V*.55,A*.80-T*.4)],dW)
    g['tbar']=(g['t'][0]+[P(0,X*.52-T*.45).l(0,X*.52+T*.45,sh+V+140,X*.52+T*.5,sh+V+140,X*.52-T*.4)],g['t'][1])
    slh=lambda x0,x1,y:P(x0,y-60-T*.5).l(x0,y-60+T*.5,x1,y+60+T*.5,x1,y+60-T*.5)
    g['lslash']=(g['l'][0]+[slh(-V*.78,V*1.78,A*.47)],g['l'][1]);g['Lslash']=(g['L'][0]+[slh(-V*.80,Vc+V*1.5,C*.48)],g['L'][1])
    g['Tbar']=(g['T'][0]+cross('T',0,0)[:0]+[P(590*w*.22,C*.46-T*.45).l(590*w*.22,C*.46+T*.45,590*w*.78,C*.46+T*.5,590*w*.78,C*.46-T*.4)],590*w)
    HW=672*w;g['Hbar']=(g['H'][0]+[P(-V*.55,C*.76-T*.45).l(-V*.55,C*.76+T*.45,HW+V*.55,C*.76+T*.5,HW+V*.55,C*.76-T*.4)],HW)
    g['Ereversed']=(rot(E_,486*w,C),486*w)
    W=528*w;g['germandbls']=([P(-f,0).l(0,A-210).v(W*.46,A+o,.6,.56).h(W*.90,A*.77,.56,.56).c(W*.90,A*.67,W*cut_(.66,.70),A*cut_(.60,.63),W*cut_(.50,.62),A*cut_(.565,.585)).c(W*.80,A*.55,W,A*.46,W,A*.27).v(W*.60,-o,.56,.56).c(W*.50,-o,W*.42,A*.01,W*.36,A*.035).l(W*.385,A*.035+V*.95).c(W*.44,T*1.35,W*.5,T*1.05,W*.57,T*1.05).h(W-V*1.04,A*.26,.56,.56).c(W-V*1.04,A*.42,W*.68,A*.50,W*.42,A*.545).l(W*.42,A*.545+T).c(W*.58,A*.60+T*.6,W*.90-V*.98,A*.68,W*.90-V*.98,A*.775).v(W*.47,A-T,.56,.56).h(V,A-220,.56,.6).l(V+f,0)],W)
    il=lambda H,V:P(-wf*.9,H-sl).l(V,H).c(V-f*.4,H*.72,V,H*.5,V,X*.28).v(V+50,T*1.1,.62,.60).c(V+68,T*1.1,V+84,T*1.1+4,V+100,T*1.1+22).l(V+111,T*.62).c(V+82,2,V+62,-o,V+34,-o).h(0,X*.25,.60,.58).c(0,H*.45,f*.4,H*.72,-wf*.9,H-sl)
    g['iota']=([il(X+4,V)],V+100);g['Iota']=([il(C,Vc)],Vc+100)
    def ups(W,X,V,T):return [P(W*.02,X).l(W*cut_(.23,.34),X,W*cut_(.23,.34),X-T*.9).c(W*cut_(.11,.20),X*cut_(.88,.80),V*1.02,X*cut_(.76,.66),V*1.02,X*.45).v(W*.5,T*1.1).h(W-V*1.02,X*.45).c(W-V*1.02,X*cut_(.76,.66),W*cut_(.89,.80),X*cut_(.88,.80),W*cut_(.77,.66),X-T*.9).l(W*cut_(.77,.66),X,W*.98,X,W*.98,X-T*.95,W*.84,X-T*.95).c(W*.95,X*.76,W,X*.60,W,X*.42).v(W*.5,-o).h(0,X*.42).c(0,X*.60,W*.05,X*.76,W*.16,X-T*.95).l(W*.02,X-T*.95)]
    g['horseshoe']=(ups(540*w,X,V,T),540*w);g['Horseshoe']=(ups(720*w,C,Vc,Tc),720*w)
    g['thorn']=([stem(0,D,A,tl=wf,tr=0,slant=sl)]+rot(B,520*w,X),520*w);g['Thorn']=([capst()]+mv(pee(544*w,C*.385),0,-C*.19),544*w)
    W=420*w;g['glottal']=([P(cut_(28,8),C*cut_(.905,.70)).l(28,C*.905).c(86,C*.975,140,C+o,206*w,C+o).h(W,C*.745,.58,.56).c(W,C*.55,W*.62,C*.50,W*.62,C*.30).c(W*.62,C*.2,W*.62,C*.1,W*.62+f,0).l(W*.62-V-f,0).c(W*.62-V,C*.1,W*.62-V,C*.2,W*.62-V,C*.30).c(W*.62-V,C*.50,W-V*1.06,C*.58,W-V*1.06,C*.73).v(190*w,C-T*1.05,.56,.56).c(120*w,C-T*1.05,62,C*cut2(.82,.905,.70),cut_(28,8),C*cut_(.905,.70))],W)
    # --- punctuation
    d0=dm*.98-4;g['period']=([dia(dm,d0)],dm*2);tl_=1+.24*tx;com=lambda x,y,s=1:P(x-dm*.95*s,y+dm*.05*s).l(x-2*s,y+dm*.98*s,x+dm*1.02*s,y+dm*.05*s).c(x+dm*.95*s,y-dm*1.1*s,x+dm*.35*s,y-dm*2.3*s*tl_,x-dm*.70*s,y-dm*2.95*s*tl_).l(x-dm*1.08*s,y-dm*2.55*s*tl_).c(x-dm*.45*s,y-dm*1.9*s*tl_,x-dm*.15*s,y-dm*1.2*s,x-dm*.22*s,y-dm*.7*s)
    g['comma']=([com(dm,d0)],dm*2);g['colon']=([dia(dm,d0),dia(dm,X-d0)],dm*2);g['colon.num']=([dia(dm,C*.5-C*.185,.92),dia(dm,C*.5+C*.185,.92)],dm*2);g['semicolon']=([com(dm,d0),dia(dm,X-d0)],dm*2)
    g['periodcentered']=([dia(dm,C*.38)],dm*2);g['bullet']=([dia(dm*1.5,C*.38,1.5)],dm*3);g['ellipsis']=([dia(dm+i*(dm*2+V*.95),d0) for i in range(3)],dm*6+V*1.9)
    ex=[P(dm-V*.36,C*.30).l(dm-V*.62,C+4,dm+V*.62,C+4,dm+V*.36,C*.30),dia(dm,d0)];g['exclam']=(ex,dm*2)
    W=420*w;g['question']=([P(cut_(28,8),C*cut_(.905,.70)).l(28,C*.905).c(86,C*.975,140,C+o,206*w,C+o).h(W,C*.745,.58,.56).c(W,C*.55,W*.60,C*.50,W*.60,C*.30).l(W*.60-V*.92,C*.30).c(W*.60-V*.92,C*.50,W-V*1.06,C*.58,W-V*1.06,C*.73).v(190*w,C-T*1.05,.56,.56).c(120*w,C-T*1.05,62,C*cut2(.82,.905,.70),cut_(28,8),C*cut_(.905,.70)),dia(W*.60-V*.46,d0)],W)
    g['questiondown']=(rot(g['question'][0],W,X),W);g['exclamdown']=(rot(ex,dm*2,X),dm*2)
    qy=C+6-dm*.2;g['quoteright']=([com(dm,qy)],dm*2);g['quoteleft']=(rot([com(dm,qy)],dm*2,2*(qy-dm*.65)),dm*2);dd=dm*2+V*.32
    g['quotedblright']=([com(dm,qy),com(dm+dd,qy)],dm*2+dd);g['quotedblleft']=(g['quoteleft'][0]+mv(g['quoteleft'][0],dd),dm*2+dd)
    qs=lambda x:P(x+V*.14,C*.62).l(x-V*.10,C+30,x+V*.95,C+30,x+V*.70,C*.62);g['quotesingle']=([qs(0)],V*.85);g['quotedbl']=([qs(0),qs(V*1.5)],V*2.35);g['saltillo']=([qs(0)],V*.85);g['Saltillo']=([qs(0)],V*.85)
    ch=lambda x,s=1:P(x,X*.46).l(x+158*w,X*.85,x+158*w+T*1.12,X*.85-T*.44,x+T*1.4,X*.46,x+158*w+T*1.12,X*.07+T*.44,x+158*w,X*.07);gw=158*w+T*1.12;g['guilsinglleft']=([ch(0)],gw);gd=122*w+V*.55;g['guillemotleft']=([ch(0),ch(gd)],gw+gd);g['guilsinglright']=(mir([ch(0)],gw),gw);g['guillemotright']=(mir(g['guillemotleft'][0],gw+gd),gw+gd)
    W=236*w;e_=V*.80;y1_,y0_=A+4,D+26;ym_=(y0_+y1_)/2;hp=(y1_-y0_)/2;pr=P(W-e_,y1_).c(W*.36,y1_-hp*.30,0,ym_+hp*.54,0,ym_).c(0,ym_-hp*.54,W*.36,y0_+hp*.30,W-e_,y0_).l(W,y0_).c(W*.68,y0_+hp*.32,V*.96,ym_-hp*.52,V*.96,ym_).c(V*.96,ym_+hp*.52,W*.68,y1_-hp*.32,W,y1_);g['parenleft']=([pr],W);g['parenright']=(mir([pr],W),W)
    W=190*w;br_=[rect(0,D+26,V*.88,A+4),rect(0,A+4-T,W,A+4),rect(0,D+26,W,D+26+T)];g['bracketleft']=(br_,W);g['bracketright']=(mir(br_,W),W)
    hy_=lambda W,y=X*.47:P(0,y-T*.55).l(6,y+T*.55,W,y+T*.62,W-6,y-T*.48);g['hyphen']=([hy_(270*w)],270*w);g['endash']=([hy_(480*w)],480*w);ym=X*.47;g['emdash']=([rect(-3,ym-T*.55,903*w,ym+T*.55)],900*w);g['underscore']=([rect(-3,-90-T,500*w+3,-90)],500*w)
    W=350*w;g['slash']=([limb(W-td,W,A,0,td,D*.3)],W);g['bar']=([rect(0,D,td,A)],td)
    mc=C*.46;mw=440*w;mt=(T+V)*.42;g['plus']=([rect(0,mc-mt/2,mw,mc+mt/2),rect(mw/2-mt/2,mc-mw/2,mw/2+mt/2,mc+mw/2)],mw);g['minus']=([rect(0,mc-mt/2,mw,mc+mt/2)],mw);g['equal']=([rect(0,mc+mw*.12,mw,mc+mw*.12+mt),rect(0,mc-mw*.12-mt,mw,mc-mw*.12)],mw)
    r_=mw*.34;h_=mt*.36;g['multiply']=([P(mw/2-r_-h_,mc+r_-h_).l(mw/2-r_+h_,mc+r_+h_,mw/2+r_+h_,mc-r_+h_,mw/2+r_-h_,mc-r_-h_),P(mw/2-r_-h_,mc-r_+h_).l(mw/2-r_+h_,mc-r_-h_,mw/2+r_+h_,mc+r_-h_,mw/2+r_-h_,mc+r_+h_)],mw)
    lt=P(0,mc-mt*.45).l(0,mc+mt*.45,mw,mc+mw*.42,mw,mc+mw*.42-mt*1.05,mt*1.25,mc,mw,mc-mw*.42+mt*1.05,mw,mc-mw*.42);g['less']=([lt],mw);g['greater']=(mir([lt],mw),mw)
    W=560*w;g['numbersign']=([limb(W*.40-mt*.5+40,W*.40+mt*.5+40,C,W*.30-mt*.5-20,W*.30+mt*.5-20,0),limb(W*.72-mt*.5+40,W*.72+mt*.5+40,C,W*.62-mt*.5-20,W*.62+mt*.5-20,0),rect(20,C*.63-mt*.45,W,C*.63+mt*.45),rect(0,C*.33-mt*.45,W-20,C*.33+mt*.45)],W)
    W=330*w;ay=C-W*.46;rr=W*.48;sp=lambda a_:(lambda ca,sa:P(W/2-sa*mt*.28,ay+ca*mt*.28).l(W/2+ca*rr-sa*mt*.62,ay+sa*rr+ca*mt*.62,W/2+ca*rr+sa*mt*.62,ay+sa*rr-ca*mt*.62,W/2+sa*mt*.28,ay-ca*mt*.28))(math.cos(math.radians(a_)),math.sin(math.radians(a_)));g['asterisk']=([sp(90+72*i) for i in range(5)],W)
    g['asciitilde']=([P(0,mc-mt*.3).c(mw*.06,mc+mt*1.5,mw*.24,mc+mt*1.6,mw*.42,mc+mt*.6).c(mw*.62,mc-mt*.5,mw*.80,mc-mt*.4,mw*.88,mc+mt*.9).l(mw,mc+mt*.4).c(mw*.94,mc-mt*1.5,mw*.74,mc-mt*1.6,mw*.56,mc-mt*.55).c(mw*.38,mc+mt*.5,mw*.20,mc+mt*.4,mw*.12,mc-mt*.8)],mw)
    aW=620*w;hd=170*w;ar=[rect(0,mc-mt*.5,aW-mt*.7,mc+mt*.5),P(aW-hd-mt*.2,mc+hd+mt*.3).l(aW-hd+mt*.7,mc+hd+mt*.9,aW,mc,aW-hd+mt*.7,mc-hd-mt*.9,aW-hd-mt*.2,mc-hd-mt*.3,aW-mt*1.35,mc)];g['arrowright']=(ar,aW);g['arrowleft']=(mir(ar,aW),aW);tu=lambda x,y:(mc-y+aW*.32,x+mc-aW/2);g['arrowup']=(tr(ar,tu),aW*.64);g['arrowdown']=(tr(ar,lambda x,y:(y-mc+aW*.32,mc+aW/2-x)),aW*.64)
    zr=lambda x,y,k_=.56:mv([oval(0,0,300*w,C*k_-8+8),oval(V*.80,T*.80,300*w-V*.80,C*k_-T*.80,True,tilt=6,ty=8)],x,y);W=806*w+V*.4;g['percent']=(zr(0,C*.44+o)+zr(W-300*w,-o)+[limb(W*.72,W*.72+td,C+4,W*.28-td,W*.28,-4)],W)
    W=290*w;g['degree']=(mv([oval(0,0,W,W),oval(T*1.05,T*1.0,W-T*1.05,W-T*1.0,True)],0,C-W+8),W)
    W=610*w;eu=cc(W*.92,C,Vc,Tc,e1=.895,cut=.70);g['Euro']=([eu.moved(W*.08),rect(0,C*.545,W*.60,C*.545+T*.92),rect(0,C*.455-T*.92,W*.56,C*.455)],W)
    W=500*w;g['dollar']=(ess_(W,C,Vc*.96,Tc,Vc)+[rect(W*.5-T*.42,C-4,W*.5+T*.42,C+84),rect(W*.5-T*.42,-84,W*.5+T*.42,4)],W)
    W=690*w;am=[P(W*.16,C*.755).v(W*.41,C+o,.56,.56).h(W*.655,C*.77,.56,.56).c(W*.655,C*.62,W*.50,C*.56,W*.32,C*.49).c(W*.20,C*.44,Vc*1.02,C*.36,Vc*1.02,C*.235).v(W*.36,Tc,.55,.56).c(W*.60,Tc,W*.78,C*.22,W*.80,C*.46).l(W*.80+tc*1.15,C*.46).c(W*.90,C*.18,W*.66,-o,W*.34,-o).h(0,C*.215,.56,.56).c(0,C*.36,W*.10,C*.44,W*.26,C*.50).c(W*.20,C*.60,W*.16,C*.67,W*.16,C*.755),
        P(W*.16+Vc*.86,C*.775,True).c(W*.16+Vc*.86,C*.70,W*cut_(.29,.34),C*cut_(.60,.62),W*cut_(.33,.37),C*cut_(.525,.575)).c(W*.46,C*cut_(.575,.62),W*.655-Vc*.74,C*.68,W*.655-Vc*.74,C*.785).v(W*.41,C-Tc*.86,.5,.5).h(W*.16+Vc*.86,C*.775,.5,.5),limb(W*.235,W*.235+Vc*1.0,C*.575,W-Vc*1.45,W+4,0,(0,0),(0,f)),arm(W*.66,W*1.0,C*.46+Tc*.5,Tc*.95,sf*.2,sf*.2)];g['ampersand']=(am,W)
    W=880*w;vs=V*.72;ts=T*.80;x1_=W*.665;x0_=W*.255;yb_=C*.13;yt_=C*.13+X*.70;g['at']=([P(W*.80,D*.10).c(W*.70,D*.42,W*.60,D*.62,W*.47,D*.62).h(0,C*.38,.56,.56).v(W*.50,C+o,.56,.56).h(W,C*.42,.56,.56).c(W,C*.20,W*.90,yb_-8,W*.785,yb_-8).c(W*.70,yb_-8,x1_-vs,yb_+C*.02,x1_-vs,yb_+C*.12).l(x1_-vs,yt_-6,x1_,yt_-6,x1_,yb_+C*.13).c(x1_,yb_+ts*1.0,W*.73,yb_+ts*.92,W*.785,yb_+ts*.92).c(W*.86,yb_+ts*.92,W-T*1.1,C*.25,W-T*1.1,C*.42).v(W*.50,C-T*.85,.56,.56).h(T*1.25,C*.38,.56,.56).v(W*.48,D*.62+T*.85,.56,.56).c(W*.60,D*.62+T*.85,W*.68,D*.32,W*.76,D*.10+T*.55),
        oval(x0_,yb_-8,x1_-vs*.25,yt_+8),oval(x0_+vs,yb_+ts-8,x1_-vs,yt_+8-ts,True,tilt=8,ty=8)],W)
    # --- marks, drawn on the x-height
    y=X+84;ac=P(0,y+4).l(V*.86,y+164,V*1.92,y+138,V*.32,y-8);g['acutecomb']=([ac],V*1.5);g['gravecomb']=(mir([ac],V*1.5),V*1.5)
    cw=V*1.1+190;ci=P(0,y).l(cw/2-V*.42,y+148,cw/2+V*.42,y+148,cw,y,cw-T*.95-V*.25,y-6,cw/2,y+148-T*.55-V*.55,T*.95+V*.25,y-6);g['circumflexcomb']=([ci],cw);g['caroncomb']=(mv(flip([ci],0),0,2*y+142),cw)
    ds=dm*2+V*.62;g['dieresiscomb']=([dia(dm,y+dm*.95-12,.94),dia(dm+ds,y+dm*.95-12,.94)],ds+dm*2);g['dotaccentcomb']=([dia(dm,y+dm*.95-12)],dm*2)
    g['macroncomb']=([rect(0,y+22,cw,y+22+T*.95)],cw);tw=cw*1.08;g['tildecomb']=([P(0,y+18).c(tw*.10,y+118+T*.2,tw*.26,y+66+T*.9,tw*.40,y+52+T*.75).c(tw*.62,y+26+T*.6,tw*.78,y+20+T*.4,tw*.88,y+110).l(tw,y+96).c(tw*.92,y-24,tw*.74,y-14,tw*.58,y+18).c(tw*.36,y+58,tw*.22,y+60,tw*.12,y+4)],tw)
    rg=V*.80+T*1.2+60;g['ringcomb']=([oval(0,y+4,rg,y+4+rg),oval(T*.85,y+4+T*.8,rg-T*.85,y+4+rg-T*.8,True)],rg)
    g['brevecomb']=([P(0,y+142).c(cw*.06,y-8,cw*.94,y-8,cw,y+142).l(cw-T*.95,y+142).c(cw*.80,y+T*.9+16,cw*.20,y+T*.9+16,T*.95,y+142)],cw)
    g['hungarumlautcomb']=([ac.moved(-V*.2),ac.moved(V*1.35)],V*2.8)
    g['ogonekcomb']=([P(V*.72,14).c(V*.30,-30,0,-78,0,-128).c(0,-186,V*.42,-210,V*.92,-210).c(V*1.2,-210,V*1.4,-204,V*1.55,-196).l(V*1.45,-196+T*.8).c(V*1.1,-166,V*.80,-156,V*.80,-118).c(V*.80,-70,V*1.1,-30,V*1.45,14)],V*1.5)
    cs_=.74*min(1,(68/dm)**.8);g['commabelowcomb']=([com(dm,-54-dm*.98*cs_,cs_)],dm*2)
    g['dotbelowcomb']=([dia(dm,-86-dm*.95)],dm*2);cz=P(W*0+T*.55,8).l(T*.55+T*.95,8).l(T*1.32,-30).c(V*1.9,-34,V*2.15,-70,V*2.15,-112).c(V*2.15,-176,V*1.6,-212,V*.85,-212).c(V*.45,-212,V*.2,-204,0,-192).l(T*.35,-192+T*.85).c(V*.6,-158,V*1.18,-160,V*1.18,-112).c(V*1.18,-82,V*.8,-72,T*.10,-76);g['cedillacomb']=([cz],V*1.9)
    ca=lambda x,y1:P(x,y1-6).l(x+V*.86,y1+8,x+V*.44,y1-186,x+V*.04,y1-186)
    g['dcaron_']=(g['d'][0]+[ca(g['d'][1]+V*.46+26*tx,A)],g['d'][1]);g['tcaron_']=(g['t'][0]+[ca(70+34*tx+V*1.95+16*tx,X+244)],g['t'][1]);g['lcaron_']=(g['l'][0]+[ca(V*1.46+26*tx,A)],g['l'][1]);g['Lcaron_']=(g['L'][0]+[ca(Vc*1.0+V*.62,C)],g['L'][1])
    g['istroke.dl']=(g['idotless'][0]+cross('i',V,X*.46,ex=1.0),V);g['jstroke.dl']=(g['jdotless'][0]+[P(-V*1.0,X*.46-T*.45).l(-V*1.0,X*.46+T*.45,V*2.0,X*.46+T*.55,V*2.0,X*.46-T*.35)],V)
    if it:
        import ital;ital.ital(g,dict(locals()))
    if mini:return g
    import ext;ext.more(g,q,dict(locals()));return g
