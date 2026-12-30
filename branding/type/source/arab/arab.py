"""Grassfield Sans Arabic: skeletons of the letters, drawn with one pen, in their joined forms.  python arab.py"""
import sys
from scr import *
from pen import *
from multiprocessing import Pool
def shapes(q):
    V,T,w,A=q['V'],q['T'],q['w'],q['A'];kx=q['X']/534;v=V if V<=90 else 90+(V-90)*.74;tx=min(1,q['tx']);hb=v*(.40+.03*(1-tx))+T*.075;hv=v*(.44-.085*(1-tx));hu=v*.40;hm=(hb+hv)/2;ex=max(0,hb-41);b=hb;J=9
    th=round(278*kx+ex*.6);Ah=round(708*kx**.5+ex*.1);Lh=round(742*kx**.5+ex*.1);bot=-206-ex*.35;G={}
    E=lambda p:[p]
    fl=hv*.12
    def stem(x,y0,y1,h=hv,c=0):return [P(x-h,y0).c(x-h,y0+(y1-y0)*.3,x-h,y1-(y1-y0)*.35,x-h-fl,y1+c).l(x+h+fl,y1-c).c(x+h,y1-(y1-y0)*.35,x+h,y0+(y1-y0)*.3,x+h,y0)]
    bar=lambda x0,x1:[rect(x0,b-hb,x1,b+hb)]
    # every entry: contours, width, top mark (x,y), bottom mark (x,y)
    def put(n,cs,W,top,low=None):G[n]=(cs,W,top,low or (W/2,0))
    def tooth(x,h=th,lean=0):return stroke([(x+lean,h,270-lean*.3,hv),(x,b,270,hv)],c0=T*.35)
    turn=lambda x,h,r,W=None,xe=-J:stroke([(x,h,270,hv),(x,b+r,270,hv),(x-r,b,180,hb),(xe,b,180,hb)],c0=T*.35)
    cap=T*.35
    # alef
    W=2*hv;put('alef.isol',stem(hv,0,Ah,c=cap*.5),W,(hv,Ah));r=96+ex*.4
    put('alef.fina',stroke([(hv+r+46,b,180,hb),(hv+r,b,180,hb),(hv,b+r,90,hv),(hv,Ah,90,hv)],c1=-cap*.6),hv+r+46-J,(hv,Ah))
    # beh family: a long shallow bowl
    r=104+ex*.5
    W=640*w;put('beh.isol',stroke([(W-hv,th,268,hv),(W-r-26,b,180,hb),(r+20,b,180,hb),(hv,th*.96,96,hv)],c0=cap,c1=-cap,te=1.04),W,(W/2,th*.72),(W/2,0))
    W=640*w;put('beh.fina',stroke([(W+J,b,180,hb),(r+20,b,180,hb),(hv,th*.96,96,hv)],c1=-cap,te=1.04),W,(W*.46,th*.72),(W*.46,0))
    W=(208+ex*1.2)*w;put('beh.init',turn(W-hv,th,72+ex*.3),W,(W-hv-10,th),(W-hv-24,0));W=(236+ex*1.5)*w;put('beh.medi',bar(-J,W+J)+tooth(W*.52),W,(W*.52,th),(W*.52,0))
    # noon family: a deep bowl
    def bowl(W,y0,y1,x0=None):return [(W-hv,y0,268,hv),(W-hv-2,26,268,hv),(W*.49,bot+hb,180,hb),(hv,-22,90,hv),(hv+10,y1,84,hv)]
    W=(438+ex*1.3)*w;put('noon.isol',stroke(bowl(W,th*.92,th*.52),c0=cap,c1=-cap),W,(W*.49,th*.62),(W*.49,bot))
    W=(486+ex*1.3)*w;xr=W-62*w;put('noon.fina',bar(xr-hv,W+J)+stroke([(xr-hv,th*.60,269,hv)]+bowl(xr,0,th*.52)[1:],c1=-cap,c0=cap),W,(xr*.49,th*.62),(xr*.49,bot))
    # hah
    def belly(xs,ys,W,hl=1):return [(xs,ys,196,hb*.92),(hv+4,-34,266,hv),(W*.56,-262-ex*.35+hb,0,hb),(W-20,-196-ex*.2,24,hb*.86)]
    W=(500+ex*1.1)*w;hd=lambda x0,x1,y1:[(x0,316,38,hb*.8),(x0+(x1-x0)*.30,348+ex*.5,-4,hb),(x1,y1,-22,hb*.80)]
    put('hah.isol',stroke(hd(34,W-24,282),c0=0)+stroke([(W-24-hb*.2,282+hb*.3,200,hb*.55)]+belly(0,0,W)[1:],c1=cap*.6),W,(W*.50,346+ex),(W*.55,bot))
    W2=W+40;put('hah.fina',stroke(hd(34,W-24,282))+stroke([(W-24-hb*.2,282+hb*.3,200,hb*.55)]+belly(0,0,W)[1:],c1=cap*.6)+stroke([(W2+J,b,180,hb),(W2-18,b,180,hb),(W*.62,226,150,hb*.7)]),W2,(W*.50,346+ex),(W*.55,bot))
    W=(470+ex*1.2)*w;xv=W-70
    wedge=lambda W,xv:stroke([(26,330,20,hb*.8),(W*.30,356+ex*.4,-3,hb),(W*.62,300,-31,hb),(xv-28,b,-58,hb*.80)])
    put('hah.init',wedge(W-10,xv)+bar(-J,xv+2),W-28,(W*.42,350+ex),(W*.48,0));put('hah.medi',wedge(W-10,xv)+bar(-J,W+J),W,(W*.42,350+ex),(W*.48,0))
    # dal, reh, waw
    W=(330+ex*1.1)*w;dal=lambda W:[(W*.40,396+ex*.4,-36,hb*.92),(W-hv,196,270,hv),(W*.58,b,180,hb),(4,b+6,176,hb*.94)]
    put('dal.isol',stroke(dal(W),c0=cap*.5,c1=cap*.6),W,(W*.44,410+ex));W2=W+52;put('dal.fina',stroke(dal(W),c0=cap*.5,c1=cap*.6)+[rect(W*.55,b-hb,W2+J,b+hb)],W2,(W*.44,410+ex))
    reh=lambda W,y0:[(W-hv,y0,268,hv),(W-hv-6,60,264,hv),(W*.42,-150-ex*.2,212,hm),(6,-206-ex*.3+hb*.5,186,hb*.86)]
    W=(296+ex*.9)*w;put('reh.isol',stroke(reh(W,th*.88),c0=cap,c1=cap*.6),W,(W-hv-8,th*.9),(W*.6,bot));W2=W+58;put('reh.fina',stroke([(W-hv,th*.60,269,hv)]+reh(W,0)[1:],c0=cap,c1=cap*.6)+bar(W-2*hv,W2+J),W2,(W-hv-8,th*.72),(W*.6,bot))
    def loop(cx,cy,rx,ry,h1=hv,h2=hb):return ring([(cx+rx,cy,90,h1),(cx,cy+ry,180,h2),(cx-rx,cy,270,h1),(cx,cy-ry,0,h2)])
    rr=100+(hv-39.6)*.72
    def waw(W):cx=W-hv-rr;return loop(cx,150+ex*.3,rr,rr*1.0)+stroke([(W-hv,150+ex*.3,270,hv),(W-hv-14,18,258,hv),(W*.40,-158-ex*.2,206,hm),(6,-206-ex*.3+hb*.5,184,hb*.86)],c1=cap*.6)
    W=(352+ex*1.3)*w;put('waw.isol',waw(W),W,(W-hv-rr,150+rr+hb+ex*.3),(W*.5,bot));W2=W+46;put('waw.fina',waw(W)+[rect(W-hv*1.6,b-hb,W2+J,b+hb)],W2,(W-hv-rr,150+rr+hb+ex*.3),(W*.5,bot))
    # seen, sad: teeth or loop on the bar, then the bowl
    st=(176+ex*1.25)*w;rt=62+ex*.75 # the foot of the last tooth turns wider than half its stem
    def teeth(x,last=1):return tooth(x)+tooth(x+st,th*.86)+(tooth(x+2*st,th) if last else [])
    W=2*st+2*hv+76*w;x0=76*w+hv;put('seen.init',tooth(x0,th*.92)+tooth(x0+st,th*.84)+bar(-J,x0+2*st-rt+2)+stroke([(x0+2*st,th,270,hv),(x0+2*st,b+rt-2,270,hv),(x0+2*st-rt,b,180,hb)],c0=cap),W,(x0+st,th*.95),(x0+st,0))
    put('seen.medi',tooth(x0,th*.92)+tooth(x0+st,th*.84)+tooth(x0+2*st)+bar(-J,W+60*w+J),W+60*w,(x0+st,th*.95),(x0+st,0))
    Wb=(410+ex*1.3)*w;W=Wb+2*st;xb=Wb-hv
    s_=stroke(bowl(Wb,th*.92,th*.46),c0=cap,c1=-cap);put('seen.isol',s_+tooth(xb+st,th*.84)+bar(xb,xb+2*st-rt+2)+stroke([(xb+2*st,th,270,hv),(xb+2*st,b+rt-2,270,hv),(xb+2*st-rt,b,180,hb)],c0=cap),W,(xb+st,th*.95),(xb*.5,bot))
    put('seen.fina',s_+tooth(xb+st,th*.84)+tooth(xb+2*st)+bar(xb,W+56*w+J),W+56*w,(xb+st,th*.95),(xb*.5,bot))
    sw=(400+ex*1.5)*w
    def almond(x):return ring([(x,b,0,hb),(x+sw*.62,b,0,hb),(x+sw,150+ex*.5,90,hv),(x+sw*.66,302+ex,180,hb),(x+sw*.22,b+92+ex*.6,213,hm)])
    x0=92*w+hv;W=x0+34+sw+hv;put('sad.init',almond(x0+34)+tooth(x0,th*.72)+bar(-J,x0+34+sw*.5),W,(x0+34+sw*.62,302+ex+hb),(W*.55,0))
    put('sad.medi',almond(x0+34)+tooth(x0,th*.72)+bar(-J,W+44+J),W+44,(x0+34+sw*.62,302+ex+hb),(W*.55,0))
    xb=Wb-hv;W=xb+34+sw+hv;s_=stroke(bowl(Wb,th*.76,th*.46),c0=cap,c1=-cap);put('sad.isol',almond(xb+34)+s_+bar(xb,xb+34+sw*.5),W,(xb+34+sw*.62,302+ex+hb),(xb*.5,bot));put('sad.fina',almond(xb+34)+s_+bar(xb,W+44+J),W+44,(xb+34+sw*.62,302+ex+hb),(xb*.5,bot))
    x0=62*w+hv;W=x0+30+sw+hv
    for f,a,c in(('isol',0,0),('init',-J,0),('medi',-J,44),('fina',0,44)):put('tah.'+f,almond(x0+30)+stem(x0,b,Ah,c=cap*.5)+bar(a,(W+44+J) if c else x0+30+sw*.5),W+c,(x0+30+sw*.60,302+ex+hb),(W*.5,0))
    # ain
    W=(414+ex*1.2)*w
    put('ain.init',stroke([(W-94*w+ex*.5,306+ex*.9,112,hv*.86-ex*.12),(W*.50,372+ex*.9,182,hb),(W*.21,236+ex*.4,270,hv),(W*.50,90,-20,hb*.96),(W-22,b,-3,hb)],c0=-cap)+bar(-J,W-24),W-12,(W*.52,374+ex*2),(W*.5,0))
    e5=ex*.55;td=lambda cx:ring([(cx,b,180,hb),(cx-112-e5,250+ex*.6,84,hv),(cx-52-e5*.4,316+ex,0,hb),(cx+52+e5*.4,316+ex,0,hb),(cx+112+e5,250+ex*.6,276,hv)])
    W=(330+ex*1.4)*w;put('ain.medi',td(W*.5)+bar(-J,W+J),W,(W*.5,320+ex*2),(W*.5,0))
    W=(452+ex*1.1)*w;put('ain.isol',stroke([(W-74*w+ex*.5,322+ex*.9,112,hv*.86-ex*.12),(W*.58,384+ex*.9,182,hb),(W*.33,274+ex*.4,270,hv),(W*.70,158,6,hb*.9)],c0=-cap)+stroke([(W*.70,158,184,hb*.9)]+belly(0,0,W)[1:],c1=cap*.6),W,(W*.56,386+ex*2),(W*.55,bot))
    cx=W*.60;put('ain.fina',td(cx)+stroke([(cx+20,b,180,hb)]+belly(0,0,W)[1:],c1=cap*.6)+bar(cx,W+J),W,(cx,320+ex*2),(W*.55,bot))
    # feh, qaf
    rf=97+(hv-39.6)*.72;cy=236+ex*.8
    W=(262+ex*1.4)*w+20;cx=W-hv-rf;neck=lambda W,cy:stroke([(W-hv,cy,270,hv),(W-hv-88,b,180,hb),(-J,b,180,hb)])
    put('feh.init',loop(cx,cy,rf,rf)+neck(W,cy),W,(cx,cy+rf+hb),(cx,0));W=(318+ex*1.6)*w;put('feh.medi',loop(W*.5,b+rf*.98,rf*1.03,rf*.98)+bar(-J,W+J),W,(W*.5,b+rf*1.96+hb),(W*.5,0))
    W=(690+ex*.9)*w;cx=W-hv-rf;tail=[(r+20,b,180,hb),(hv,th*.92,96,hv)];put('feh.isol',loop(cx,cy,rf,rf)+stroke([(W-hv,cy,270,hv),(W-hv-104,b,180,hb),*tail],c1=-cap),W,(cx,cy+rf+hb),(W*.42,0))
    W2=W;cx=W-60*w-rf;put('feh.fina',loop(cx,b+rf*.98,rf*1.03,rf*.98)+stroke([(W+J,b,180,hb),*tail],c1=-cap),W,(cx,b+rf*1.96+hb),(W*.40,0))
    W=(448+ex*1.4)*w;cy=150+ex*.6;cx=W-hv-rf;qb=[(W-hv,cy,270,hv),(W-hv-4,20,266,hv),(W*.47,bot+hb,180,hb),(hv,-30,90,hv),(hv+10,th*.44,84,hv)]
    put('qaf.isol',loop(cx,cy,rf,rf)+stroke(qb,c1=-cap),W,(cx,cy+rf+hb),(W*.47,bot));W2=W+44;put('qaf.fina',loop(cx,cy,rf,rf)+stroke(qb,c1=-cap)+[rect(W-hv*1.6,b-hb,W2+J,b+hb)],W2,(cx,cy+rf+hb),(W*.47,bot))
    # lam, kaf
    W=(150+ex)*w+hv;put('lam.init',turn(W-hv,Lh,82+ex*.3),W,(W-hv,Lh),(W*.5,0));W=(212+ex*1.5)*w;put('lam.medi',bar(-J,W+J)+stem(W*.52,b,Lh,c=cap*.5),W,(W*.52,Lh),(W*.5,0))
    lb=lambda W:stroke([(W-hv,Lh,270,hv*1.05),(W-hv,60,269,hv),(W*.48,bot+30+hb,180,hb),(hv,8,90,hv),(hv+10,th*.60,84,hv)],c0=cap,c1=-cap)
    W=(424+ex*1.3)*w;put('lam.isol',lb(W),W,(W-hv,Lh),(W*.48,bot));put('lam.fina',lb(W)+bar(W-2*hv,W+54+J),W+54,(W-hv,Lh),(W*.48,bot))
    W=(580+ex*.8)*w;kf=stroke([(W-hv,Lh,270,hv*1.05),(W-hv,b+100+ex*.4,270,hv),(W-hv-100-ex*.4,b,180,hb),(r+6,b,180,hb),(hv,th*.80,96,hv)],c0=cap,c1=-cap)
    def ess3(x,y,s):h=hb*.62;return stroke([(x+66*s,y+64*s,160,h),(x+4*s,y+34*s,250,h),(x+58*s,y-14*s,250,h),(x-14*s,y-52*s,186,h)])
    xm=(W-2*hv)*.50;ym=b+hb+158+ex*.2;put('kaf.isol',kf+ess3(xm,ym,1.08),W,(W*.42,ym+110),(W*.45,0));put('kaf.fina',stroke([(W-hv,b,90,hv),(W-hv,Lh,90,hv*1.05)],c1=-cap)+stroke([(W+48+J,b,180,hb),(r+6,b,180,hb),(hv,th*.80,96,hv)],c1=-cap)+ess3(xm,ym,1.08),W+48,(W*.42,ym+110),(W*.45,0))
    def arm(W,xv,x1):return stroke([(x1,640+ex*.2,204,hb*.86),(xv+70,488,206,hb),(xv,392,268,hv*.9),(xv+80,300,-34,hb),(W-hv,166,270,hv),(W-hv-92,b,180,hb)],c0=cap*.6,te=.98)
    W=(430+ex*1.2)*w;xv=74+ex*.4;put('keheh.init',arm(W,xv,W-16)+bar(-J,W-hv-80),W,(W*.42,610),(W*.45,0));put('keheh.medi',arm(W,xv,W-16)+bar(-J,W+44+J),W+44,(W*.42,610),(W*.45,0))
    o_=300*w;WW=W+o_;sh=lambda cs:[p.moved(o_) for p in cs];kt=stroke([(WW-hv-80,b,180,hb),(r+6,b,180,hb),(hv,th*.80,96,hv)],c1=-cap)
    put('keheh.isol',sh(arm(W,xv,W-16))+kt,WW,(o_+W*.42,610),(WW*.45,0));put('keheh.fina',sh(arm(W,xv,W-16))+kt+bar(WW-hv-92,WW+44+J),WW+44,(o_+W*.42,610),(WW*.45,0))
    for f in('init','medi'):G['kaf.'+f]=G['keheh.'+f]
    # meem
    rm=92+(hv-39.6)*.72
    W=(248+ex*1.6)*w;put('meem.init',loop(W-hv-rm,b+rm*.98,rm,rm*.98)+bar(-J,W-hv-rm),W,(W-hv-rm,b+2*rm+hb),(W*.5,0));W=(296+ex*1.7)*w;put('meem.medi',loop(W*.5,b+rm*.80,rm*1.06,rm*.98)+bar(-J,W+J),W,(W*.5,b+2*rm+hb),(W*.5,-40))
    mt=lambda cx:stroke([(cx,b,180,hb),(hv+4,-86,266,hv),(hv+4,-262,270,hv)],c1=cap*.6);W=(332+ex*1.4)*w;cx=W-hv-rm;put('meem.isol',loop(cx,b+rm*.98,rm,rm*.98)+mt(cx),W,(cx,b+2*rm+hb),(cx+62,-6));put('meem.fina',loop(cx,b+rm*.98,rm,rm*.98)+mt(cx)+bar(cx,W+40+J),W+40,(cx,b+2*rm+hb),(cx+62,-6))
    # heh
    hr=lambda W:ring([(W*.46,378+ex*.8,-38,hb),(W-hv,168+ex*.3,270,hv),(W*.50,b,180,hb),(hv,158+ex*.3,90,hv)],te=1.0)
    W=(340+ex*1.4)*w;put('heh.isol',hr(W),W,(W*.48,416+ex*2.2),(W*.5,0));W2=W+34;put('heh.fina',hr(W)+bar(W*.5,W2+J),W2,(W*.48,416+ex*2.2),(W*.5,0))
    W=(450+ex*1.6)*w;rg=ring([(W-hv,190+ex*.3,270,hv),(W*.56,b,180,hb),(W*.18+hv*.4,170+ex*.3,90,hv),(W*.52,364+ex,8,hb)]);ey=lambda:rg+stroke([(W*.36,322+ex*.7,-28,hb*.80),(W*.62,176,250,hv*.80),(W*.44,b+4,200,hb*.8)]);put('hehd.isol',ey(),W,(W*.54,370+ex*2));put('hehd.init',ey()+bar(-J,W*.5),W,(W*.54,370+ex*2));put('hehd.medi',ey()+bar(-J,W+44+J),W+44,(W*.54,370+ex*2));put('hehd.fina',ey()+bar(W*.5,W+44+J),W+44,(W*.54,370+ex*2));put('heh.init',rg+stroke([(W*.36,322+ex*.7,-28,hb*.80),(W*.62,176,250,hv*.80),(W*.44,b+4,200,hb*.8)])+bar(-J,W*.5),W,(W*.54,370+ex*2),(W*.5,0))
    W=(318+ex*1.6)*w;ry=84+hb*.42;put('heh.medi',loop(W*.5,b+ry,ry*1.0,ry)+loop(W*.5,b-ry,ry*.94,ry*.94)+bar(-J,W+J),W,(W*.5,b+2*ry+hb),(W*.5,-2*ry))
    # yeh
    W=(520+ex*1.3)*w;by=bot+44;tl=[(W*.52,by+hb,180,hb),(hv,-14,90,hv),(hv+8,th*.42,86,hv)]
    put('yeh.isol',stroke([(W-34,252+ex*.5,150,hb*.86),(W*.70,284+ex*.8,186,hb),(W*.57,196+ex*.3,268,hv),(W*.76,86,-38,hm),(W-hv-16,-26,262,hv),*tl],c0=-cap*.8,c1=-cap),W,(W*.70,300+ex*1.5),(W*.52,by))
    xk=W*.60;put('yeh.fina',stroke([(W+J,b,180,hb),(xk+20,b+6,182,hb),(xk+10,b-40-hb*.3,-18,hb*.7),(W-hv-46,-84,262,hv),(W*.48,by+hb-4,180,hb),(hv,-14,90,hv),(hv+8,th*.42,86,hv)],c1=-cap),W,(xk,th*.72),(W*.50,by))
    # yeh barree
    W=(520+ex)*w;bt=-118-ex*.6;put('barree.isol',stroke([(W-40,238+ex*.5,152,hb*.86),(W*.74,266+ex*.6,186,hb),(W*.42,150,214,hm),(hv,-14,268,hv),(W*.30,bt+hb-20,0,hb),(W-6,bt+hb-14,3,hb*.9)],c0=-cap*.8),W,(W*.7,280+ex*1.4),(W*.5,bt))
    put('barree.fina',stroke([(W+30+J,b,180,hb),(W*.42,b,184,hb),(hv,-52,262,hv),(W*.30,bt+hb-44,0,hb),(W+10,bt+hb-38,3,hb*.9)]),W+30,(W*.5,th*.7),(W*.5,bt-24))
    # hamza, tatweel, lam-alef
    def ham(x,y,s,h=1.0):hh=hb*.66*h;return stroke([(x+92*s,y+112*s,128,hh),(x+48*s,y+140*s,184,hh),(x+4*s,y+86*s,270,hh),(x+64*s,y+30*s,-6,hh)])+stroke([(x+112*s,y+48*s,200,hh),(x-14*s,y+4*s,202,hh)])
    put('hamza.isol',[p.moved(24) for p in ham(hb,40,1.72,1.24)],270,(130,330),(130,0));put('tatweel',bar(-J,300+J),300,(150,2*hb),(150,0))
    W=(520+ex*1.2)*w;xr=W-hv-4;xl=hv+44
    al=stroke([(xl,Ah-10,276,hv),(xl+26,Ah*.66,278,hv),(W*.62,b+20,-44,hm*.8)],c0=cap)
    put('lamalef.isol',al+stroke([(xr,Lh,268,hv),(xr-18,236,262,hv),(W*.50,b,180,hb),(W*.18,b+10,176,hb*.9)],c0=cap,c1=0),W,(xl,Ah),(W*.5,0));W=(470+ex*1.4)*w;xr=W-hv-54*w
    al=stroke([(xl-14,Ah-10,276,hv),(xl+10,Ah*.66,278,hv),(xr-30,b+30,-42,hm*.8)],c0=cap)
    put('lamalef.fina',al+stroke([(xr,Lh,270,hv),(xr,b,270,hv)],c0=cap)+bar(xr-66,W+J),W,(xl-14,Ah),(W*.4,0))
    G['ae.isol']=G['heh.isol'];G['ae.fina']=G['heh.fina']
    # small tah, marks and dots
    d=V*.50+13 if V<=90 else 58+(V-90)*.34;gp=2*d+max(12,V*.12);dia=lambda x,y,s=1:P(x-d*s,y).l(x-d*.09*s,y+d*.98*s,x+d*s,y+d*.09*s,x+d*.09*s,y-d*.98*s);M={}
    row=lambda z,y0:[dia(a*gp,y0+b_*gp) for a,b_ in z]
    D1=[(0,0)];D2_=[(-.5,0),(.5,0)];D3=[(-.5,0),(.5,0),(0,.86)];D3i=[(-.5,0),(.5,0),(0,-.86)];D4=[(-.5,0),(.5,0),(-.5,1),(.5,1)];D2v=[(0,0),(0,1)]
    y=54+d
    for n,z in(('dot1',D1),('dot2',D2_),('dot3',D3),('dot4',D4),('dot2v',D2v),('dot3i',[(-.5,.86),(.5,.86),(0,0)])):M[n]=row(z,y)
    for n,z in(('dot1b',D1),('dot2b',D2_),('dot3b',D3i),('dot4b',[(a,-c) for a,c in D4]),('dot2vb',[(a,-c) for a,c in D2v]),('dot3ib',[(-.5,-.86),(.5,-.86),(0,0)])):M[n]=row(z,-y)
    t=hb*.62;hw=92+V*.22;yt=64
    sl=lambda y,x=0:[P(x-hw,y).l(x-hw+t*.2,y+t*1.7).l(x+hw,y+t*1.7+74).l(x+hw-t*.2,y+74)]
    M['fatha']=sl(yt);M['kasra']=sl(-yt-74-t*1.7);M['fathatan']=sl(yt)+sl(yt+t*2.6+34);M['kasratan']=sl(-yt-74-t*1.7)+sl(-yt-74-t*4.3-34)
    dm=lambda x,y,s=1:ring([(x+38*s,y+118*s,90,t),(x,y+158*s,180,t),(x-38*s,y+118*s,270,t),(x,y+78*s,0,t)])+stroke([(x+38*s,y+118*s,270,t),(x-6*s,y+22*s,214,t),(x-72*s,y-6*s,190,t*.8)])
    M['damma']=dm(18,yt+t);M['dammatan']=dm(74,yt+t,.94)+dm(-62,yt+t+34,.94);r_=46+t*.6;M['sukun']=loop(0,yt+r_+t,r_,r_,t,t)
    M['shadda']=stroke([(96+t*.4,yt+142,268,t),(84,yt+t+22,250,t),(46,yt+t,180,t),(6,yt+t+40,96,t),(4,yt+112,90,t)])+stroke([(4,yt+112,270,t),(-6,yt+t+20,240,t),(-46,yt+t,180,t),(-88,yt+t+44,100,t),(-94,yt+118,96,t)])
    M['maddah']=stroke([(-118,yt+30,50,t*.8),(-52,yt+70,-8,t),(44,yt+38,-6,t),(122,yt+80,52,t*.8)]);M['alefabove']=[rect(-t*1.05,yt-6,t*1.05,yt+186)];M['alefbelow']=[rect(-t*1.05,-yt-180,t*1.05,-yt+6)]
    M['hamzaabove']=[p.moved(0) for p in ham(-50,yt-6,1.02,.95)];M['hamzabelow']=ham(-50,-yt-6-146,1.02,.95);xs=(-70);M['tahabove']=ring([(xs+20,yt+t,0,t),(xs+120,yt+t,0,t),(xs+158,yt+t+44,90,t),(xs+110,yt+t+84,180,t),(xs+50,yt+t+34,215,t)])+[rect(xs-t,yt,xs+t+4,yt+216)]+[rect(xs-34,yt,xs+60,yt+2*t)]
    vv=lambda y,s=1:stroke([(-78,y+s*96+0,-64 if s>0 else 64,t),(0,y,0,t),(78,y+s*96,64 if s>0 else -64,t)],te=.7)
    M['vabove']=stroke([(-80,yt+128,-62,t),(-4,yt+t,-30,t*.8)])+stroke([(80,yt+128,242,t),(4,yt+t,210,t*.8)]);M['vbelow']=stroke([(-80,-yt-20,-62,t),(-4,-yt-128,-30,t*.8)])+stroke([(80,-yt-20,242,t),(4,-yt-128,210,t*.8)])
    M['ringabove']=M['sukun'];M['ringbelow']=loop(0,-yt-r_-t,r_*.8,r_*.8,t,t);M['tailbelow']=stroke([(20,8,250,t),(-34,-70,200,t),(-104,-78,176,t*.8)]);M['gafbar']=stroke([(118,218,204,hb*.86),(-150,86,206,hb*.86)],c0=cap*.6)
    M['wasla']=ring([(-96,yt+t,0,t),(24,yt+t,0,t),(66,yt+t+46,90,t),(14,yt+t+88,180,t),(-52,yt+t+34,215,t)])+stroke([(66,yt+t+46,270,t),(102,yt+t,0,t),(136,yt+t+30,58,t*.8)])
    M['maddah']=draw.tr(M['maddah'],lambda x,y:(x*.80,yt+(y-yt)*.92))
    M['wasla']=draw.tr(M['wasla'],lambda x,y:(x*.70,yt+(y-yt)*.78))
    M['stroke']=stroke([(96,40,214,t),(-96,-60,214,t)])
    for n in M:M[n]=[p for p in M[n]]
    # figures
    F={};H=round(q['C']*.90);h=hb*.94
    def fg(n,cs,W):F[n]=(cs,W)
    R=(262+ex*1.3)*w;fg('f0',[P(R*.0,H*.40).l(d*.95,H*.40+d*1.05).l(2*d*1.05,H*.40+d*.1).l(d*1.1,H*.40-d*1.05)],2.1*d)
    fg('f1',stroke([(hv+6,H,274,hv*.96),(hv+34,H*.55,276,hv),(hv+44,0,270,hv)],c0=cap),2*hv+50);W=R*1.02
    f2=lambda W:stroke([(hv,H,272,hv*.96),(hv+30,H*.50,275,hv),(hv+40,0,270,hv)],c0=cap)
    fg('f2',f2(W)+stroke([(hv+16,H*.72,-52,h*.8),(W*.58,H*.60,2,h),(W-hv,H-6,86,hv*.92)],c1=-cap*.6),W);W=R*1.42
    fg('f3',f2(W)+stroke([(hv+16,H*.72,-52,h*.8),(W*.38,H*.60,2,h),(W*.58,H*.86,84,hv*.8)])+stroke([(W*.58,H*.86,274,hv*.8),(W*.76,H*.60,0,h),(W-hv,H-6,88,hv*.92)],c1=-cap*.6),W);W=R*1.06
    fg('f4',stroke([(W-26,H-h*.7,172,h*.9),(W*.40,H*.845,232,h),(W*.66,H*.56,232,h*.86)])+stroke([(W*.68,H*.58,196,h*.8),(hv,H*.26,268,hv),(W*.52,h,0,h),(W-14,h+36,22,h*.9)]),W);W=R*1.24
    fg('f5',ring([(W*.50,H*.80,-28,h),(W-hv,H*.32,270,hv),(W*.50,h,180,h),(hv,H*.32,90,hv)]),W);W=R*1.06
    fg('f6',stroke([(10,H*.80,40,h*.8),(W*.40,H-h,0,h),(W-hv-6,H*.80,268,hv),(W-hv+4,0,270,hv)]),W);W=R*1.34;c_,_=(0,0)
    lg=lambda x0,y0,x1,y1:stroke([(x0,y0,math.degrees(math.atan2(y1-y0,x1-x0)),hv*.98),(x1,y1,math.degrees(math.atan2(y1-y0,x1-x0)),hv*.98)])
    fg('f7',lg(hv,H,W*.5,hv*.6)+lg(W-hv,H,W*.5,hv*.6),W);fg('f8',lg(hv,0,W*.5,H-hv*.6)+lg(W-hv,0,W*.5,H-hv*.6),W);W=R*1.06;r9=78+hv*.42;fg('f9',loop(hv+r9*.96,H-h-r9,r9*.96,r9,hv,h)+stroke([(hv+r9*1.92,H-h-r9,270,hv),(hv+r9*1.92+16,0,272,hv)]),2*hv+r9*1.92+18)
    W=R*1.10;fg('p4',f2(W)+stroke([(W-18,H-h*.8,176,h*.9),(W*.50,H*.80,268,hv*.86),(W*.70,H*.60,0,h*.9),(W-8,H*.64,16,h*.8)])+stroke([(hv+18,H*.66,-40,h*.8),(W*.72,H*.60,0,h*.9)]),W);W=R*1.30
    fg('p5',stroke([(W*.5,H-h*1.2,212,h),(hv,H*.30,270,hv),(W*.28,h,0,h),(W*.5,H*.26,88,hv*.8)])+stroke([(W*.5,H-h*1.2,-32,h),(W-hv,H*.30,270,hv),(W*.72,h,180,h),(W*.5,H*.26,92,hv*.8)]),W);W=R*1.10
    fg('p6',stroke([(W-24,H-h*1.6,150,h*.9),(W*.52,H-h,184,h),(hv+4,H*.70,268,hv),(W*.46,H*.48,-4,h),(W-10,H*.54,18,h*.9)])+stroke([(W*.66,H*.50,226,h*.86),(hv+10,0,250,hv)]),W)
    return G,M,F,dict(hb=hb,hv=hv,d=d,H=H,Ah=Ah,th=th,bot=bot)
if __name__=='__main__':
    # contact sheet of the skeletons
    from PIL import Image,ImageDraw
    k,o=sys.argv[1],sys.argv[2];G,M,F,_=shapes(dict(draw.M[k]));L=[(n,v[0],v[1]) for n,v in G.items()]+[(n,v,0) for n,v in M.items()]+[(n,*v) for n,v in F.items()];N=11;cw,ch=170,230;S=.16;im=Image.new('L',(N*cw,((len(L)-1)//N+1)*ch),255);dr=ImageDraw.Draw(im);Z=3
    for i,(n,cs,W) in enumerate(L):
        a=np.zeros((ch*Z,cw*Z),np.int8);ox=(cw/2-W*S/2)*Z
        for p in cs:
            t=Image.new('1',(cw*Z,ch*Z));ImageDraw.Draw(t).polygon([(ox+x*S*Z,(150-y*S)*Z) for x,y in flat(p,20)],fill=1);a+=np.asarray(t).astype(np.int8)*(-1 if p.hole else 1)
        im.paste(Image.fromarray(np.where(a>0,0,255).astype(np.uint8)).resize((cw,ch),Image.LANCZOS),((i%N)*cw,(i//N)*ch));dr.line([((i%N)*cw,(i//N)*ch+150),((i%N)*cw+cw,(i//N)*ch+150)],fill=205);dr.text(((i%N)*cw+4,(i//N)*ch+4),n,fill=90)
    im.save(o);print(im.size)
