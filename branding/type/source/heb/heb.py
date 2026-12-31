"""Grassfield Sans Hebrew: 22 letters, 5 final forms, vowel points, punctuation. Heavy horizontals and lighter verticals, flared ends, diamond dots.  python heb.py"""
from scr import *
from multiprocessing import Pool
E_={'alef':0x5d0,'bet':0x5d1,'gimel':0x5d2,'dalet':0x5d3,'he':0x5d4,'vav':0x5d5,'zayin':0x5d6,'het':0x5d7,'tet':0x5d8,'yod':0x5d9,'finalkaf':0x5da,'kaf':0x5db,'lamed':0x5dc,'finalmem':0x5dd,'mem':0x5de,'finalnun':0x5df,'nun':0x5e0,'samekh':0x5e1,'ayin':0x5e2,'finalpe':0x5e3,'pe':0x5e4,'finaltsadi':0x5e5,'tsadi':0x5e6,'qof':0x5e7,'resh':0x5e8,'shin':0x5e9,'tav':0x5ea}
def letters(q):
    V,T=q['V'],q['T'];H=round(q['X']*1.09);A=q['A'];D=q['D']+10;B=V*.97;S=V*.36+T*.66;f=V*q['fl']*.9;w=q['w'];o=9;g={};tk=min(1,.06+.94*V/84);cu=lambda a,b:a+(b-a)*tk
    r_=min(1,max(0,(V-90)/80))  # how heavy the drawing is
    def bar(x0,x1,y=H,B=B,cut=1,end=0):  # horizontal stroke, left end cut on a slant and flared; end: flare of the right end
        e=f*.9;L=x1-x0;return P(x0+(7 if cut else 0)-0,y+e).c(x0+L*.28,y,x0+L*.6,y,x1,y+end).l(x1,y-B-end).c(x0+L*.6,y-B,x0+L*.28,y-B,x0-(7 if cut else 0),y-B-e)
    def stem(x,y0,y1,S=S,ft=0,fb=f):h=y1-y0;return P(x-fb,y0).c(x,y0+h*.26,x,y1-h*.3,x-ft,y1).l(x+S+ft,y1).c(x+S,y1-h*.3,x+S,y0+h*.26,x+S+fb,y0)
    def hook(x0,W,y0,R,Ri,fb=f):  # roof that turns down into the right stem
        e=f*.9;L=W-R-x0;p=P(x0+7,H+e).c(x0+L*.35,H,x0+L*.7,H,W-R,H).h(W,H-R,.60,.58);p.c(W,(H-R)*.6+y0*.4,W,y0+(H-y0)*.22,W+fb,y0).l(W-S-fb,y0).c(W-S,y0+(H-y0)*.22,W-S,(H-B-Ri)*.6+y0*.4,W-S,H-B-Ri)
        return p.v(W-S-Ri,H-B,.60,.58).c(x0+(W-S-Ri-x0)*.7,H-B,x0+(W-S-Ri-x0)*.35,H-B,x0-7,H-B-e)
    # resh, dalet, he, het, tav
    W=436*w;R=150*w;Ri=R*.52*(1-.45*r_);g['resh']=([hook(0,W,0,R,Ri)],W)
    W=470*w;g['dalet']=([bar(0,W,end=f*.6),stem(W-S-46*w,0,H-B*.4)],W)
    W=478*w;g['he']=([hook(0,W,0,64*w,20*w),stem(18*w,0,H*cu(.66,.60)-B*.10,ft=f*.3)],W)
    W=496*w;g['het']=([hook(0,W,0,64*w,20*w),stem(20*w,0,H-B*.4)],W)
    W=536*w;x=78*w;ft=P(x+S,H-B*.4).l(x+S,H*.30).c(x+S,H*.09,x*.9,-o,0,-o+2).l(-6,B*.90).c(x*.7,B*.92,x,H*.18,x,H*.36).l(x,H-B*.4);g['tav']=([hook(x-44*w,W,0,64*w,20*w),ft],W)
    # bet, kaf, pe
    W=430*w;ov=44*w;R=120*w;Ri=R*.5*(1-.45*r_);h_=hook(6,W,B*.5,R,Ri,fb=0);g['bet']=([h_,mir_bar(0,W+ov,B,f)],W+ov)
    def cee(W,R,Ri):  # kaf: roof, round side, base
        e=f*.9;m=H/2;return P(7,H+e).c(W*.2,H,W*.3,H,W-R,H).h(W,m,.60,.56).v(W-R,0,.56,.60).c(W*.3,0,W*.2,0,1,-e).l(-7,B+e).c(W*.2,B,W*.3,B,W-R,B).h(W-S*1.06,m,.60,.52).v(W-R,H-B,.52,.60).c(W*.3,H-B,W*.2,H-B,-7,H-B-e)
    W=446*w;g['kaf']=([cee(W,196*w,0)],W)
    def curl(W,xr):  # the inner stroke of pe
        yb=H*cu(.40,.415)-B*.12;t=B*.86;return P(-6,H-B*.9).c(-5,H*.72,-4,yb+t*.9,4,yb+t*.52).v(S*1.0+44*w,yb-t*.42,.56,.56).c(S+80*w,yb-t*.42,xr-30,yb-t*.42,xr,yb-t*.30).l(xr-6,yb+t*.52).c(xr-36,yb+t*.44,S+90*w,yb+t*.42,S+62*w,yb+t*.42).h(S,yb+t*.98+20*(1-r_),.60,.56).l(S,H-B*.4)
    W=486*w;c_=cee(W,200*w,0);g['pe']=([c_,curl(W,W*cu(.50,.54))],W)
    # finals with a tail
    W=430*w;g['finalkaf']=([hook(0,W,D,130*w,60*w*(1-.45*r_))],W)
    W=470*w;g['finalpe']=([hook(0,W,D,150*w,74*w*(1-.45*r_)),curl(W,W*cu(.50,.54))],W)
    # vav, yod, zayin, nuns
    W=S+92*w;vv=lambda y0:hook(0,W,y0,74*w,14*w);g['vav']=([vv(0)],W);g['finalnun']=([vv(D)],W);g['yod']=([vv(H*cu(.52,.46))],W)
    W=268*w;x=W*.52-S*.42;g['zayin']=([bar(0,W,end=f*.6),stem(x,0,H-B*.4)],W)
    W=300*w;g['nun']=([hook(W-S-104*w,W-10,B*.5,74*w,14*w,fb=0),mir_bar(0,W,B,f)],W)
    # gimel: a stem that opens into two feet
    W=330*w;xs=W-S-66*w;g['gimel']=([hook(xs-78*w,xs+S,H*.42,74*w,14*w,fb=0),P(xs,H*.46).l(xs+S,H*.46).c(xs+S+2,H*.30,W-8,H*.14,W+f,0).l(W-S*1.08-f,0).c(W-S*1.05,H*.12,xs,H*.28,xs,H*.46),P(xs+S*.45,H*.42).l(xs+S*.85,H*.22).c(xs-20,B*1.05,W*.30,B*.98,-4,B*.96).l(4,-2).c(W*.30,0,xs*.85,B*.2,xs+S*.85,H*.22)],W)
    # tet
    W=528*w;Rb=104*w;ri=Rb*.42*(1-.45*r_);g['tet']=([P(-7,H+f*.6).l(S+f*.3,H).c(S,H*.7,S,H*.5,S,B+ri).v(S+ri,B,.58,.58).l(W-S-ri*1.6,B).h(W-S,B+ri*1.6,.58,.58).l(W-S,H*.52).c(W-S,H*.70,W*.72,H-B*1.0,W*.60,H-B*1.0).c(W*.54,H-B*1.0,W*.49,H-B*1.12,W*.45,H-B*1.30).l(W*.40,H-B*.36).c(W*.46,H-B*.06,W*.55,H+o,W*.64,H+o).h(W,H*.56,.58,.56).l(W,Rb*1.2).v(W-Rb*1.2,0,.58,.58).l(Rb,0).h(0,Rb,.58,.58).c(0,H*.5,0,H*.7,-7,H+f*.6)],W)
    # samekh and final mem
    W=516*w;m=H*.5;g['samekh']=([P(7,H+f*.9).c(W*.2,H,W*.35,H,W*.52,H).h(W,H*.52,.60,.58).v(W*.50,-o,.58,.56).h(20*w,H*.50,.56,.58).c(20*w,H*.62,6*w,H*.72,-6,H-B-f*.9),P(W*.52,H-B,True).c(W*cu(.16,.38),H-B,20*w+S,H*cu(.90,.74),20*w+S,H*.50).v(W*.50,B*.96,.54,.56).h(W-S,H*.52,.56,.54).v(W*.52,H-B,.54,.58)],W)
    W=506*w;R=62*w;x=24*w;g['finalmem']=([P(7,H+f*.9).c(W*.2,H,W*.4,H,W-R,H).h(W,H-R,.58,.58).l(W,0).l(x,0).l(x,H*.46).c(x,H*.60,4*w,H*.70,-6,H-B-f*.9),P(x+S,H-B,True).l(x+S,B,W-S,B,W-S,H-B)],W)
    # mem
    W=556*w;R=170*w;Ri=R*.52*(1-.45*r_);xl=122*w;yl=H*.60
    g['mem']=([P(xl+S*cu(.3,0)-10*w,H*cu(.56,1)-B*cu(0,1.1)).c(W*.36,H-B*.35,W*.44,H+o,W*.58,H+o).h(W,H*.55,.58,.56).c(W,H*.35,W,H*.2,W,0).l(W*.44,0).l(W*.43,B*.98).l(W-S,B*.98).l(W-S,H*.55).v(W*.57,H-B*.98,.56,.58).c(W*cu(.42,.46),H-B*.98,W*cu(.33,.38),H*cu(.83,.66),xl+S*.9,H*cu(.50,.46)),
        P(14,H+f*.5).l(14+S*1.02,H+2).c(14+(xl-14)*.42+S*1.14,H*.80,xl+S*1.1,H*.62,xl+S*.86,H*.40).c(xl+S*.70,H*.25,S+18,H*.14,S+8+f,0).l(-f,0).c(6,H*.16,xl-S*.30,H*.26,xl-S*.10,H*.42).c(xl-S*.02,H*.60,14+(xl-14)*.42,H*.77,14,H+f*.5)],W)
    # ayin
    W=492*w;g['ayin']=([P(W-S-f*.6,H).l(W+f*.6,H).c(W,H*.80,W,H*.62,W,H*.50).c(W,H*.20,W*.62,-H*.02,8,-H*.115).l(-10,B*.86-H*.115).c(W*.50,H*.05+B*.2,W-S,H*.26,W-S,H*.52).c(W-S,H*.64,W-S,H*.80,W-S-f*.6,H),
        P(-4,H).l(S*1.08+f,H).c(S*1.02+6,H*.74,W*.36,H*.36,W*.50,H*.125).l(W*.50-S*1.0,H*.01).c(W*.50-S*1.0-W*.14,H*.32,10,H*.70,-4,H)],W)
    # tsadi
    W=488*w;dg=lambda x0,y0,x1,y1,b0,b1:P(x0,y0).l(x0+b0,y0).c(x0+b0+(x1-x0)*.30,y0+(y1-y0)*.34,x1+b1-(x1-x0)*.30,y1-(y1-y0)*.34,x1+b1,y1).l(x1,y1).c(x1-(x1-x0)*.36,y1-(y1-y0)*.32,x0+(x1-x0)*.24,y0+(y1-y0)*.36,x0,y0)
    d1=S*cu(1.12,1.30);arm=lambda xr,xj,yj:P(xr-S-f*.6,H).l(xr+f*.6,H).c(xr,H*.88,xr+4,H*.80,xr+2,H*.72).c(xr-2,H*.56,xj+S*.95,yj+H*.10,xj+S*.5,yj-H*.045).l(xj-S*.15,yj+H*.085).c(xj+S*.45,yj+H*.18,xr-S-2,H*.62,xr-S-2,H*.74).c(xr-S,H*.82,xr-S,H*.88,xr-S-f*.6,H)
    g['tsadi']=([dg(-4,H,W-d1-2,B*.55,d1,d1),arm(W-26*w,W*.46,H*.44),mir_bar(0,W,B,f,0)],W)
    W=462*w;xs=W*.36;g['finaltsadi']=([P(-6,H).l(d1*.98,H).c(d1+14*w,H*.80,xs+S*.72,H*.66,xs+S,H*.44).c(xs+S,H*.1,xs+S,D*.6,xs+S+f,D).l(xs-f,D).c(xs,D*.6,xs,H*.1,xs,H*.36).c(xs-4,H*.60,16,H*.76,-6,H),arm(W-6*w,xs+S*.52,H*.20)],W)
    # qof
    W=488*w;g['qof']=([P(7,H+f*.9).c(W*.2,H,W*.4,H,W*.54,H).h(W,H*.62,.60,.56).c(W,H*.36,W*.86,H*.20,W*.76,-0).l(W*.76-S*1.12,0).c(W*.68,H*.22,W-S,H*.40,W-S,H*.60).v(W*.54,H-B,.54,.60).c(W*.4,H-B,W*.2,H-B,-7,H-B-f*.9),stem(30*w,D,H*cu(.62,.565),ft=f*.3)],W)
    # lamed
    W=430*w;g['lamed']=([P(-f*.6+10,A+6).l(S*.98+10+f*.5,A).c(S+12,A*.9,S+10,H*1.14,S+10,H-B*.3).l(S+10,H-B).l(10,H-B).c(10,H*1.12,8,A*.9,-f*.6+10,A+6),P(10,H).c(W*.4,H,W*.6,H,W,H).c(W+4,H*.62,W*.90,H*.24,W*.56,-4).l(W*.56-S*1.24,-4).c(W*.66,H*.22,W-S*1.02,H*.46,W-S*.98,H-B).c(W*.6,H-B,W*.4,H-B,10,H-B)],W)
    # shin
    W=640*w;g['shin']=([P(-f*.6,H).l(S+f*.6,H).c(S,H*.78,S*1.02,H*.60,S*1.06+4,H*.46).c(S*1.12+8,H*.26,W*.30,B*.94,W*.50,B*.94).c(W*.74,B*.94,W-S*1.02,H*.36,W-S*1.02,H*.64).c(W-S,H*.78,W-S,H*.86,W-S-f*.6,H).l(W+f*.6,H).c(W,H*.86,W+2,H*.78,W,H*.62).c(W-2,H*.22,W*.76,-o,W*.47,-o).c(W*.22,-o,10,H*.04,4,H*.44).c(2,H*.62,0,H*.78,-f*.6,H),
        P(W*.5-S*.5-f*.5,H).l(W*.5+S*.5+f*.5,H).c(W*.5+S*.5,H*.80,W*.5+S*.55,H*.72,W*.5+S*.45,H*.62).c(W*.5+S*.25,H*.36,W*.36,H*.26,S*1.0,H*.235).l(S*.8,H*.235+B*.78).c(W*.30,H*.235+B*.84,W*.5-S*.55,H*.46,W*.5-S*.55,H*.66).c(W*.5-S*.5,H*.76,W*.5-S*.5,H*.84,W*.5-S*.5-f*.5,H)],W)
    # alef
    W=520*w;d2=S*cu(1.18,1.42);xj=W*.60;yj=H*.36;g['alef']=([dg(-4,H,W-d2+4,0,d2,d2),
        P(W-S-34*w-f*.6,H).l(W-34*w+f*.6,H).c(W-34*w,H*.88,W-30*w,H*.80,W-31*w,H*.72).c(W-36*w,H*.54,xj+S*1.3,H*.46,xj+S*.42,H*.30).l(xj-S*.10,H*.44).c(xj+S*.62,H*.54,W-S-34*w,H*.62,W-S-34*w,H*.74).c(W-S-34*w,H*.82,W-S-34*w,H*.88,W-S-34*w-f*.6,H),
        P(W*.30,H*.72).l(W*.44,H*.56).c(W*.24,H*.50,S+34*w,H*.38,S+32*w,H*.24).c(S+30*w,H*.16,S+32*w,H*.08,S+32*w+f*.6,0).l(32*w-f*.6,0).c(32*w,H*.08,30*w,H*.16,30*w,H*.25).c(30*w,H*.46,W*.16,H*.58,W*.30,H*.72)],W)
    return g,H,B,S,D
def mir_bar(x0,x1,B,f,rf=1):  # base: flat at the right, cut and flared at the left
    e=f*.9;L=x1-x0;return P(x0+5,B+e*.6).c(x0+L*.3,B,x0+L*.6,B,x1-6*rf,B+e*rf*.5).l(x1+5*rf,-e*rf*.3).c(x0+L*.6,0,x0+L*.3,0,x0-5,-e*.4)
MK_={'sheva':0x5b0,'hatafsegol':0x5b1,'hatafpatah':0x5b2,'hatafqamats':0x5b3,'hiriq':0x5b4,'tsere':0x5b5,'segol':0x5b6,'patah':0x5b7,'qamats':0x5b8,'holam':0x5b9,'holamhaser':0x5ba,'qubuts':0x5bb,'dagesh':0x5bc,'meteg':0x5bd,'rafe':0x5bf,'shindot':0x5c1,'sindot':0x5c2,'qamatsqatan':0x5c7}
def points(q,H):
    V=q['V'];d=min(V*.52+10,74);T=max(q['T']*.62,V*.40);g={};y0=-74;tk=min(1,.06+.94*V/84);gp=d*2+max(10,V*.12);dia=lambda x,y,s=1:P(x-d*s,y).l(x-d*.09*s,y+d*.98*s,x+d*s,y+d*.09*s,x+d*.09*s,y-d*.98*s)
    y=y0-d;row=lambda *z:[dia(a*gp,y+b*gp) for a,b in z]
    g['hiriq']=row((0,0));g['tsere']=row((-.5,0),(.5,0));g['segol']=row((-.5,0),(.5,0),(0,-.86));g['sheva']=row((0,0),(0,-1));bw=V*.30+92
    pt=lambda x:[rect(x-bw,y0-T-6,x+bw,y0-6)];g['patah']=pt(0);qm=lambda x:pt(x)+[P(x-T*.55,y0-8).l(x+T*.55,y0-8).l(x+T*.42,y0-T-6-V*.35-40).l(x-T*.42,y0-T-6-V*.35-40)];g['qamats']=qm(0);g['qamatsqatan']=pt(0)+[P(-T*.55,y0-8).l(T*.55,y0-8).l(T*.42,y0-T-6-V*.55-70).l(-T*.42,y0-T-6-V*.55-70)]
    s=bw+gp*.5+d*.2;sh=[dia(s,y),dia(s,y-gp)];c=(d*1.0)/1
    half=lambda cs:[p.moved(-(d+gp*.1)) for p in cs]
    g['hatafpatah']=half(pt(0)+[p.moved(d*.7) for p in sh]);g['hatafqamats']=half(qm(0)+[p.moved(d*.7) for p in sh]);g['hatafsegol']=half(row((-.5,0),(.5,0),(0,-.86))+[dia(gp*1.55+d*.2,y),dia(gp*1.55+d*.2,y-gp)])
    g['qubuts']=[dia(-gp*.82,y+gp*.05),dia(0,y-gp*.38),dia(gp*.82,y-gp*.81)];g['holam']=[dia(0,H+66+d*.6)];g['holamhaser']=[dia(0,H+66+d*.6)];g['dagesh']=[dia(0,0)];g['meteg']=[rect(-T*.55,y0-V*.6-92,T*.55,y0-6)];g['rafe']=[rect(-bw,H+58,bw,H+58+T)];g['shindot']=[dia(0,H+66+d*.6)];g['sindot']=[dia(0,H+66+d*.6)]
    return g,d,dia
DAG={'bet':(.42,.52),'gimel':(.30,.60),'dalet':(.34,.44),'he':(.52,.34),'vav':(-.9,.48),'zayin':(.02,.40),'tet':(.50,.56),'yod':(-.55,.68),'finalkaf':(.40,.60),'kaf':(.44,.50),'lamed':(.44,.42),'mem':(.64,.40),'nun':(.24,.50),'samekh':(.52,.49),'finalpe':(.56,.10),'pe':(.60,.20),'tsadi':(.24,.36),'qof':(.52,.44),'resh':(.38,.42),'shin':(.72,.42),'tav':(.56,.36),'alef':(.5,.05)}
BOTX={'gimel':.52,'dalet':.78,'resh':.80,'qof':.60,'yod':.62,'vav':.62,'zayin':.55,'nun':.55,'lamed':.45,'finalnun':.6,'tav':.55,'finalkaf':.34,'finalpe':.40,'finaltsadi':.5}
def mk(k):
    q=dict(draw.M[k]);g,H,B,S,D=letters(q);ms=latin(k);AN={}
    for n,(cs,W) in g.items():
        x0,x1,lb,rb=bearings(cs,q,0,H,1.0);cs=[p.moved(lb-x0) for p in cs];ms[n]=(cs,lb+x1-x0+rb);off=lb-x0;dx,dy=DAG.get(n,(.5,.45))
        AN[n]=dict(W=ms[n][1],BOT=(off+W*BOTX.get(n,.5),0 if n!='finalkaf' else H*.40),HOL=(off+W*(.06 if n!='lamed' else .60),0 if n!='lamed' else 0),DAG=(off+W*dx,H*dy),SHIN=(off+W-S*.45,0),SIN=(off+S*.45,0),MET=(off+W*BOTX.get(n,.5),0))
    pts,d,dia=points(q,H)
    for n,cs in pts.items():ms[n]=(cs,0)
    room=q['room'];z=room*.9
    # signs of their own
    ms['maqaf']=([rect(z*.3,H-B*.86,z*.3+230*q['w'],H)],z*.6+230*q['w']);t=lambda x:P(x+V_(q)*.95,H+30).l(x+V_(q)*1.95,H+16).l(x+V_(q)*.80,H*.62).l(x,H*.62+6)
    ms['geresh']=([t(z*.4)],z*.7+V_(q)*2);ms['gershayim']=([t(z*.4),t(z*.4+V_(q)*1.5+26)],z*.7+V_(q)*3.5+26);ms['sofpasuq']=([dia(z*.5+d,d*.95,1.1),dia(z*.5+d,H*.68,1.1)],z+2*d);ms['paseq']=([rect(z*.7,-60,z*.7+S*.9,H+60)],z*1.4+S*.9)
    nh=draw.mir(ms['nun'][0],ms['nun'][1]);ms['nunhafukha']=(nh,ms['nun'][1])
    def join(a,b,dx=0):A,wa=ms[a];Bc,wb=ms[b];return ([p.moved(wb+dx) for p in A]+Bc,wa+wb+dx)
    ms['vavvav']=join('vav','vav',-room*.25);ms['vavyod']=join('vav','yod',-room*.25);ms['yodyod']=join('yod','yod',-room*.25)
    pad=2*d+20-(AN['vav']['W']*0+z*.25);x=pad;ms['vavdagesh']=([p.moved(pad) for p in ms['vav'][0]]+[dia(z*.42+d,H*.47)],ms['vav'][1]+pad);AN['vavdagesh']={**{a:(v[0]+pad,v[1]) if a!='W' else v+pad for a,v in AN['vav'].items()}}
    for a in('vavvav','vavyod','yodyod'):AN[a]={**AN['vav'],'BOT':(ms[a][1]/2,0),'HOL':(20,0),'DAG':(ms[a][1]*.5,H*.5)}
    return k,(ms,AN,H,d)
V_=lambda q:q['V']*.52+18
UH={**{n:[u] for n,u in {**E_,**MK_,'maqaf':0x5be,'geresh':0x5f3,'gershayim':0x5f4,'sofpasuq':0x5c3,'paseq':0x5c0,'nunhafukha':0x5c6,'vavvav':0x5f0,'vavyod':0x5f1,'yodyod':0x5f2,'vavdagesh':0xfb35}.items()}}
def cps():
    r=dict(UH)
    for n in LATIN:
        c=UN.get(n)
        if c:r[n]=[c]
    return r
def pairs(ms,AN,H,q):  # kerning: letters open at the side come closer, measured on the drawing
    n=[*E_];P_={x:prof2(ms[x][0]) for x in n};out={}
    for a in n:
        for b in n:  # a stands to the right of b
            L,_=P_[a];_,R=P_[b];wb=ms[b][1];lo,hi=(440,420+int(H)-20);l=L[lo:hi];r=wb-R[lo:hi];s=np.where(np.isnan(l),200,l)+np.where(np.isnan(r),200,r);m=np.minimum(s,190).mean();c=np.nanmin(np.where(np.isnan(L)|np.isnan(R),500,L+wb-R)[:]);k=-min(max(0,m-104)*.55,60);k=max(k,max(q['room']*.78,40)-c)
            if abs(k)>=8:out[a,b]=round(k)
    return out
def fea(k,D):
    ms,AN,H,d=D;s='languagesystem DFLT dflt;\nlanguagesystem hebr dflt;\nlanguagesystem hebr IWR;\nlanguagesystem hebr JII;\n';cl={'BOT':'sheva hatafsegol hatafpatah hatafqamats hiriq tsere segol patah qamats qubuts qamatsqatan'.split(),'HOL':['holam','holamhaser'],'DAG':['dagesh'],'SHIN':['shindot'],'SIN':['sindot'],'MET':['meteg'],'RAF':['rafe']}
    for c,g in cl.items():s+=''.join(f'markClass {n} <anchor 0 0> @{c};\n' for n in g)
    s+='feature ccmp {\n  sub vav dagesh by vavdagesh;\n} ccmp;\nfeature mark {\n'
    for n,a in AN.items():
        for c in cl:
            if c in('SHIN','SIN') and n!='shin':continue
            if c=='DAG' and n=='vavdagesh':continue
            x,y=a['BOT'] if c=='RAF' else a[c];x=a['W']/2 if c=='RAF' else x;s+=f'pos base {n} <anchor {round(x)} {round(y if c!="RAF" else 0)}> mark @{c};\n'
    w=ms['patah'][0][0].pts();hw=max(p[0] for p in w);s+='} mark;\nfeature mkmk {\n'+''.join(f'pos mark {n} <anchor {round(-hw*.9-d*1.1)} 0> mark @MET;\n' for n in cl['BOT'])+'} mkmk;\n'
    kp=pairs(ms,AN,H,draw.M[k]);return s,kp
if __name__=='__main__':
    with Pool(4) as po:R=dict(po.map(mk,KSX));fs=dict(zip(KSX,po.starmap(fea,[(k,R[k]) for k in KSX])))
    keys=sorted(set().union(*[f[1] for f in fs.values()]));txt={k:fs[k][0]+'feature kern {\n'+''.join(f'pos {a} {b} <{fs[k][1].get((a,b),0)} 0 {fs[k][1].get((a,b),0)} 0>;\n' for a,b in keys)+'} kern;\n' for k in KSX}
    ms={k:R[k][0] for k in KSX};build_vf('Grassfield Sans Hebrew','GrassfieldSansHebrew',ms,cps(),lambda k,m:txt[k],KSX)
