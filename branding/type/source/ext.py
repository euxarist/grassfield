# Everything beyond the first alphabet: Cyrillic, Greek, more Latin, symbols. Same pen, same parameters.
from kit import *
import draw
from draw import tr,mir,rot,flip,mv,sc
CYR='Be_ Ge_ De_ Zhe_ Ze_ I_ Ka_ El_ Em_ En_ Pe_ U_c Ef_ Tse_ Che_ Sha_ Shcha_ Hard_ Yery_ Soft_ E_c Yu_ Ya_ Ie_u Dje_ Tshe_ Lje_ Nje_ Dzhe_ be_ ve_ ge_ de_ zhe_ ze_ i_ ka_ el_ em_ en_ pe_ te_ ef_ tse_ che_ sha_ shcha_ hard_ yery_ soft_ e_c yu_ ya_ ie_u dje_ tshe_ lje_ nje_ dzhe_'.split()
CYX='Gheup_ Ghebar_ Ghedesc_ Ghehook_ Zhedesc_ Kadesc_ Endesc_ Hadesc_ Chedesc_ Tedesc_ Tetse_ Enghe_ Kabar_ Kabash_ Kavert_ Chevert_ Ue_ Uebar_ Esdesc_ Zedesc_ Enhook_ Kahook_ Eltail_ Entail_ Emtail_ Chedescl_ Elhook_ Pehook_ Dekomi_ Shha_ Obar_ Yat_ Pehookm_ Haabk_ Cheabk_ Cheabkd_ gheup_ ghebar_ ghedesc_ ghehook_ zhedesc_ kadesc_ endesc_ hadesc_ chedesc_ tedesc_ tetse_ enghe_ kabar_ kabash_ kavert_ chevert_ ue_ uebar_ esdesc_ zedesc_ enhook_ kahook_ eltail_ entail_ emtail_ chedescl_ elhook_ pehook_ obar yat_ pehookm_ haabk_ cheabk_ cheabkd_ palo_'.split()
def more(g,q,L):
    globals().update(L);globals().update(q_room=q['room'],q_it=q.get('it',0),g_d=g['d'][0]);cyr(g,C,Vc,Tc,tc,1.0,True);cyr(g,X,V,T,td,.775,False);cyx(g);cyi(g) if q_it else None;grk(g);lat(g);acc(g);tight(g);capfit(g);sym(g);more2(g);minis(g,q)
def cyi(g):  # written forms of the Cyrillic italic: и й ш щ ц as u, п as n, т as m, д as g, г as a turned s
    u_,e_=g['u'][0];W=g['u'][1];fw=td*1.0;dn=lambda x:rect(x+V*.15,-128,x+V*.15+fw,T*.7)
    g['i_']=(g['u'][0],W);g['tse_']=([u_,e_,dn(W)],W);W2=2*W-V;sh=[u_,u_.moved(W-V),e_.moved(W-V)];g['sha_']=(sh,W2);g['shcha_']=(sh+[dn(W2)],W2)
    g['pe_']=g['n'];g['te_']=g['m'];g['de_']=g['g'];W=372*w;g['ge_']=(mir(ess_(W,X,V*.94,T,V*.94),W),W)
def ber(W,H,V,T,m,x=0):  # lower bowl of the soft sign
    return [P(x+V*.5,m).l(x+W*.48,m).h(x+W,m*.5,.58,.56).v(x+W*.48,0,.56,.58).l(x+V*.5,0),P(x+V-f*.2,m-T*.95,True).l(x+W*.46,m-T*.95).h(x+W-V*1.06,m*.495,.58,.56).v(x+W*.46,T*.95,.56,.58).l(x+V-f*.2,T*.95)]
def lamleg(xt,t,H,T):  # curved left leg of El
    return P(0,2).l(-8,T*1.08).c(xt*.62,T*1.05,xt,H*.34,xt,H).l(xt+t,H).c(xt+t,H*.24,xt*.92,-o*.6,0,2)
def zhe(W,H,V,t):  # W: width of one K branch
    b=draw_kk(W,H,V*.92,t);return [stem(W-V,0,H,V=V*.96)]+mv(b,W-V)+mir(b,W)
def draw_kk(W,H,V,t):return kk(W,H,V,H,V,t)
def ybr(H,V,T,t):  # У
    W=610*w*(1 if H==C else .8);wr=t*1.12;xq=W*.45+wr*.5;so=(W-xq)/(H*.8);xn=xq-wr;y=H*.2
    p=P(W+f,H);ed(p,W,H,xq,y,0).c(xq-so*H*.11,H*.09,W*.35,-o,W*.17,-o).c(W*.11,-o,W*.06,-4,W*.01,8).l(W*.045,8+T*.75+V*.25).c(W*.10,T*.95,W*.13,T*.95,W*.17,T*.95).c(W*.27,T*.95,xn-so*H*.08,H*.10,xn,y);ed(p,xn,y,W-wr,H,-f)
    yb=H*.27;c=xq+so*(yb-y)-wr*.5;return [limb(0,V*1.12,H,c-V*.60,c+V*.30,yb,(f,f)),p],W
def bee_(W,H,V,T):
    u=W*.915;m=H*.515
    return [P(V*.5,H).l(W*.46,H).h(u,H*.755,.58,.56).v(W*.46,m-T*.2,.56,.58).l(V*.5,m-T*.2),P(V-f*.2,H-T*.95,True).l(W*.43,H-T*.95).h(u-V*1.0,H*.75,.58,.56).v(W*.43,m+T*.5,.56,.58).l(V-f*.2,m+T*.5),
            P(V*.5,m+T*.3).l(W*.48,m+T*.3).h(W,H*.268,.58,.56).v(W*.48,0,.56,.58).l(V*.5,0),P(V-f*.2,m-T*.5,True).l(W*.46,m-T*.5).h(W-V*1.06,H*.265,.58,.56).v(W*.46,T*.95,.56,.58).l(V-f*.2,T*.95)]
def pee_(W,H,V,T,b):return [P(V*.5,H).l(W*.50,H).h(W,H-(H-b)*.5,.58,.56).v(W*.50,b,.56,.58).l(V*.5,b),P(V-f*.2,H-T*.95,True).l(W*.47,H-T*.95).h(W-V*1.05,H-(H-b)*.51,.58,.56).v(W*.47,b+T*.95,.56,.58).l(V-f*.2,b+T*.95)]
def foot(x1,t,T,d):return rect(x1-t,-d,x1,T*.9)
def cyr(g,H,V,T,t,z,up):
    n_=(lambda s:s) if up else (lambda s:s[0].lower()+s[1:]);G=lambda n,cs,W:g.__setitem__(n_(n),(cs,W))
    S=lambda x=0,**a:stem(x,0,H,V=V,**a);sf=V*.40;dd=(150 if up else 128);fw=t*1.12;R=lambda x:x*w*z
    if not up:sf=V*.34
    W=R(540);G('Be_',[S(),arm(V*.5,W*.94,H,T,0,sf,6)]+ber(W,H,V,T,H*.575),W)
    if not up:
        W=530*w;g['be_']=([oval(0,-o,W,X*.98),oval(V*1.05,T-o*.4,W-V,X*.98-T,True,tilt=16,ty=16),P(0,X*.40).c(0,X*.98,W*.20,A*.86,W*.56,A*.895).c(W*.72,A*.912,W*.82,A*.94,W*.88,A+8).l(W*.97,A-T*.95).c(W*.90,A*.865-T*.55,W*.78,A*.86-T*.75,W*.60,A*.84-T*.72).c(W*cut_(.24,.36),A*cut_(.855,.80)-T*.65,V*.98,X*cut_(.95,.90),V*.98,X*.46).l(V*.6,X*.30)],W)
        W=440*w;g['ve_']=([S()]+bee_(W,H,V,T),W);W=490*w;g['te_']=([stem(W/2-V/2,0,H-T*.4,V=V,tl=0,tr=0),arm(W/2,W,H,T,0,sf,6),mir([arm(W/2,W,H,T,0,sf,6)],W)[0]],W)
    W=R(462);G('Ge_',[S(),arm(V*.5,W,H,T,0,sf,6)],W);gw=W
    W=R(640) if up else 500*w;xt=W*.215;xr=W-V
    lam=lambda W:[lamleg(W*.215,t*1.06,H,T),P(W*.215+t*.4,H-T).l(W*.215+t*.4,H,W-V*.4,H,W-V*.4,H-T),stem(W-V,0,H,V=V,tr=0 if 0 else None,tl=0)]
    G('El_',lam(W),W);lw=W
    W=R(700) if up else 548*w;xr=W-fw*.95-V;xl=W*.24
    G('De_',[P(xl*.38,T*.5).c(xl*.80,H*.24,xl,H*.55,xl,H).l(xl+t*1.02,H).c(xl+t*1.02,H*.52,xl*.86+t*.9,H*.24,xl*.38+t*1.35,T*.5),rect(xl+t*.4,H-T,xr+V*.5,H),stem(xr,0,H,V=V,tl=0,bl=0,br=0),rect(0,0,W,T),foot(fw,fw,T,dd),foot(W,fw,T,dd)],W)
    W=R(500) if up else 418*w;G('Zhe_',zhe(W,H,V,t),2*W-V);zw=2*W-V
    W=R(520) if up else 404*w;G('Ze_',mir(eps(W,H,V,T),W),W)
    W=R(684) if up else 514*w;dx=t*1.55;I=[S(br=0),S(W-V,tl=0),limb(W-dx-V*.12,W-V*.12,H,V*.12,dx+V*.12,0)];G('I_',I,W)
    W=R(604) if up else 468*w;K_=[S()]+draw_kk(W,H,V,t);G('Ka_',K_,W);kw=W
    if not up:
        W=640*w;v0=t*1.06;c_,_=vee(W-v0*.55-V*.62,H,V*1.0,t*1.0,V*.32,fL=(0,0),fR=(0,0));g['em_']=([stem(0,0,H,V=v0,tr=0),c_.moved(v0*.18),stem(W-V,0,H,V=V,tl=0)],W)
        W=516*w;g['en_']=([S(),S(W-V),rect(V*.5,H*.52-T*.5,W-V*.5,H*.52+T*.5)],W)
    W=R(664) if up else 504*w;G('Pe_',[S(),S(W-V),rect(V*.5,H-T,W-V*.5,H)],W);pw=W
    if up:cs,W=ybr(H,V,T,t);g['U_c']=(cs,W)
    if up:W=780*w;g['Ef_']=([stem(W/2-V/2,-14,H+14,V=V)]+ring(W,H*.13,H*.87,V*1.02,T,tw=16,ty=14),W)
    else:W=690*w;g['ef_']=([stem(W/2-V/2,D,A,V=V)]+ring(W,0,X,V*1.02,T,tw=16,ty=12),W)
    W=pw+fw*.72;G('Tse_',[S(),S(pw-V,br=0),rect(V*.5,0,W,T),foot(W,fw,T,dd)],W)
    W=R(620) if up else 478*w;yj=H*.385
    p=P(V+f,H);ed(p,V,H,V,H*.66,0).v(W*.50,yj+T,.58,.56).c(W*.62,yj+T,W*.75,yj+T*1.05+H*.02,W-V*.5,yj+T*1.05+H*.06).l(W-V*.5,yj+H*.06).c(W*.75,yj+H*.015,W*.62,yj,W*.46,yj).h(0,H*.66,.58,.56);ed(p,0,H*.66,0,H,-f)
    G('Che_',[S(W-V),p],W);cw_=W
    W=R(930) if up else 716*w;s3=[S(),S(W/2-V/2),S(W-V)];G('Sha_',s3+[rect(V*.5,0,W-V*.5,T)],W);W2=W+fw*.72;G('Shcha_',s3[:2]+[S(W-V,br=0),rect(V*.5,0,W2,T),foot(W2,fw,T,dd)],W2)
    W=R(540) if up else 424*w;m=H*.575;sb=W;G('Soft_',[S()]+ber(W,H,V,T,m),W);x=W*.26;G('Hard_',[S(x,tl=0),mir([arm(0,x+V*.5,H,T,0,sf,6)],x+V*.5)[0]]+ber(W,H,V,T,m,x),W+x)
    x=W*.97+V*.85;G('Yery_',[S()]+ber(W*.97,H,V,T,m)+[S(x)],x+V)
    W=R(628) if up else 452*w;c=cc(W,H,V,T,e1=.895 if up else .905,cut=.70 if up else .655);bar=rect(V*.6,H*.5-T*.45,W*.74,H*.5+T*.5);G('Ie_u',[c,bar],W);G('E_c',mir([c,bar],W),W)
    ow=R(660) if up else 500*w;x=V+ow*.20;G('Yu_',[S(),rect(V*.5,H*.51-T*.5,x+V*.6,H*.51+T*.5)]+mv(ring(ow,0,H,V*1.02,T,tw=16,ty=14),x),x+ow)
    W=R(590) if up else 452*w;b=H*.43
    G('Ya_',mir([S()]+pee_(W*.93,H,V,T,b)+[P(W*.36,b+T*.5).l(W*.36+V*1.0,b+T*.6).c(W*.72,H*.27,W*.86,H*.10,W*1.05,0).l(W*1.05-V*1.55,0).c(W*cut_(.83,.64),H*.10,W*cut_(.69,.52),H*.27,W*.36,b+T*.5)],W*1.02),W*1.02)
    # Serbian and Macedonian
    W=R(740) if up else 0
    if up:
        x=590*w*.5-V*.5;lg=lambda ft:leg(W*.80,V*.55,W*.80*.60,W*.80*.54,H=H*.60,V=V,foot=ft).moved(x)
        top=[arm(590*w/2,590*w,H,T,0,sf,6),mir([arm(590*w/2,590*w,H,T,0,sf,6)],590*w)[0],stem(x,0,H-T*.4,V=V,tl=0,tr=0)];x1=x+W*.80
        g['Tshe_']=(top+[leg(W*.70,V*.55,W*.44,W*.38,H=H*.60,V=V).moved(x)],x+W*.70);g['Dje_']=(top+[leg(W*.70,V*.55,W*.44,W*.38,H=H*.60,V=V,foot=False).moved(x)],x+W*.70)
    else:
        hW=500*w;b_=P(-V*.62,A*.80-T*.45).l(-V*.62,A*.80+T*.45,hW*.56,A*.80+T*.5,hW*.56,A*.80-T*.4);g['tshe_']=(g['h'][0]+[b_],hW);g['dje_']=([head(0,A),leg(hW,V*.55,hW*.60,hW*.515,foot=False),b_],hW)
    m=H*.555;xl=lw-V;G('Lje_',lam(lw)[:2]+[stem(xl,0,H,V=V,tl=0)]+mv(ber(sb*.93,H,V,T,m),xl),xl+sb*.93)
    hw=R(640) if up else 500*w;xl=hw-V;G('Nje_',[S(),stem(xl,0,H,V=V),rect(V*.5,m-T,xl+V*.5,m)]+mv(ber(sb*.93,H,V,T,m),xl),xl+sb*.93)
    W=pw;G('Dzhe_',[S(),S(W-V),rect(V*.5,0,W-V*.5,T),rect(W/2-fw*.55,-dd,W/2+fw*.55,T*.6)],W)
    g['_'+('C' if up else 'x')]=dict(lam=lam,lw=lw,pw=pw,kw=kw,gw=gw,cw=cw_,zw=zw,sf=sf,dd=dd,fw=fw,sb=sb)
def cyz(g,up):
    H,V_,T_=(C,Vc,Tc) if up else (X,V,T);n_=(lambda s:s) if up else (lambda s:s[0].lower()+s[1:]);G=lambda n,cs,W:g.__setitem__(n_(n),(cs,W));bar=lambda x0,x1,y,T=T_*.95:P(x0,y-T*.48).l(x0,y+T*.48,x1,y+T*.55,x1,y-T*.40)
    hk=lambda x:P(x,H*.3).l(x+V_,H*.3).c(x+V_,H*.2,x+V_,0,x+V_,-20).v(x-V_*.75,D*.95,.60,.55).l(x-V_*1.0,D*.95+T_*1.2).h(x,0,.5,.5)
    c,W=g[n_('Ghebar_')];G('Ghebarhook_',[stem(V_*.62,H*.2,H,V=V_,bl=0,br=0)]+c[1:]+[hk(V_*.62)],W)
    c,W=g['X' if up else 'x'];G('Habar_',c+[bar(W*.08,W*.92,H*.5)],W);x=W-V_*.9;G('Hahook_',c+[P(x-V_*.5,0).l(x-V_*.5,T_).l(W+f,T_*.2).c(W+f+4,-70,W-V_*.1,D*.92,W-V_*1.4,D*.92).l(W-V_*1.6,D*.92+T_*1.1).c(W-V_*.8,D*.92+T_*1.1,W-V_*.6,-70,W-V_*.9,0)],W)
    hw=672*w if up else 516*w;G('Enhookl_',[stem(0,H*.2,H,V=V_,bl=0,br=0),stem(hw-V_,0,H,V=V_),rect(V_*.5,H*.52-T_*.5,hw-V_*.5,H*.52+T_*.5),hk(0)],hw)
    c,W=g[n_('Soft_')];G('Semisoft_',mv(c,V_*.5)+[bar(0,V_*2.4,H*.80)],W+V_*.5);c,W=g['P' if up else 'p'];y=H*.60;G('Ertick_',c+[sg(W*.70,y-H*.02,W*1.12,y-H*.26,T_*.95)],W)
def cyx(g):
    for up in(True,False):
        k=g.pop('_C' if up else '_x');H,V_,T_,t=(C,Vc,Tc,tc) if up else (X,V,T,td);dd,fw,sf=k['dd'],k['fw'],k['sf'];n_=(lambda s:s) if up else (lambda s:s[0].lower()+s[1:]);g_=lambda n:g[n_(n)];G=lambda n,cs,W:g.__setitem__(n_(n),(cs,W))
        S=lambda x=0,**a:stem(x,0,H,V=V_,**a);bar=lambda x0,x1,y,T=T_*.95:P(x0,y-T*.48).l(x0,y+T*.48,x1,y+T*.55,x1,y-T*.40)
        kd=lambda W:[rect(W-V_*.55,0,W+fw*.72,T_),foot(W+fw*.72,fw,T_,dd)]                      # right descender
        hk=lambda W:P(W-V_,H*.3).l(W,H*.3).c(W,H*.2,W,0,W,-20).v(W-V_*1.75,D*.95,.60,.55).l(W-V_*2.0,D*.95+T_*1.2).h(W-V_,0,.5,.5)  # right hook
        ta=lambda W:P(W-V_*.6,0).l(W-V_*.6,T_).l(W+f+4,T_).l(W+fw*.55,-dd*.9).l(W-fw*.55,-dd*.9).l(W-V_*.05,0)   # slanted tail
        c,W=g_('Ge_');G('Gheup_',c+[P(W+4-t*1.15,H-T_).l(W+4-t*1.15,H-T_*.2,W+4-t*1.05,H+(128 if up else 112),W+6,H+(128 if up else 112),W+4,H-T_)],W+4);x=V_*.62;G('Ghebar_',mv(c,x)+[bar(0,x+W*.70,H*.46)],W+x);G('Ghedesc_',[S(br=0)]+c[1:]+[rect(V_*.4,0,V_+fw*.5,T_),foot(V_+fw*.5,fw,T_,dd)],W)
        hh=H*.60;W2=W*1.06;G('Ghehook_',c+[leg(W2,V_*.55,W2*.60,W2*.52,H=hh,V=V_,foot=False)],W2)
        c,W=g_('Zhe_');G('Zhedesc_',c+kd(W),W+fw*.72);c,W=g_('Ka_');G('Kadesc_',c+kd(W),W+fw*.72);G('Kahook_',[S()]+draw_kk(W,H,V_,t)[:1]+[g_('Ka_')[0][2],P(W*.62,0).l(W*.62+V_*.9,T_).l(W+f,T_*.2).c(W+f+6,-60,W-V_*.2,D*.92,W-V_*1.5,D*.92).l(W-V_*1.7,D*.92+T_*1.1).c(W-V_*.9,D*.92+T_*1.1,W-V_*.75,-80,W-V_*1.1,0)],W)
        G('Kabar_',c+[bar(-V_*.60,V_*1.55,H*.80)],W);x=W*.24;G('Kabash_',[S(x,tl=0),mir([arm(0,x+V_*.5,H,T_,0,sf,6)],x+V_*.5)[0]]+mv(c[1:],x),W+x)
        x=W*.13;mb=H*.52;vt=t*.82;G('Kavert_',[S()]+mv(draw_kk(W,H,V_,t),x)+[rect(V_*.5,mb-T_*.5,x+V_*1.1,mb+T_*.5),rect(V_+x*.62,mb-H*.20,V_+x*.62+vt,mb+H*.20)],W+x)
        hw=672*w if up else 516*w;N=[S(),S(hw-V_),rect(V_*.5,H*.52-T_*.5,hw-V_*.5,H*.52+T_*.5)]
        G('Endesc_',[N[0],S(hw-V_,br=0),N[2]]+kd(hw),hw+fw*.72);G('Enhook_',[N[0],stem(hw-V_,H*.2,H,V=V_,bl=0,br=0),N[2],hk(hw)],hw);G('Entail_',N+[ta(hw)],hw+fw*.5)
        a=arm(V_*.5,(462*w if up else 330*w),H,T_,0,sf,6);gx=hw-V_;G('Enghe_',N+[a.moved(gx)],gx+(462*w if up else 330*w))
        c,W=g['X' if up else 'x'];G('Hadesc_',c+kd(W),W+fw*.72)
        c,W=g_('Che_');G('Chedesc_',c[:0]+[S(W-V_,br=0),c[1]]+kd(W),W+fw*.72);y0=H*.385+T_*.5;G('Chevert_',c+[rect(W*.5-vt*.5,y0-H*.20,W*.5+vt*.5,y0+H*.22)],W);G('Chedescl_',c+[rect(W-V_-fw*.72,0,W-V_*.5,T_),foot(W-V_-fw*.72+fw,fw,T_,dd)],W);G('Shha_',rot(c,W,H),W) if up else None
        c,W=g['T'] if up else g['te_'];x=W/2;G('Tedesc_',c+[rect(x,0,x+V_*.5+fw*.6,T_),foot(x+V_*.5+fw*.6,fw,T_,dd)],W)
        ct,Wt=g_('Tse_');x=W/2-V_/2;G('Tetse_',c+mv(ct,x)+[rect(x,H-T_,x+V_*.4,H)],x+Wt)
        c,W=g_('El_');G('Eltail_',c+[ta(W)],W+fw*.5);G('Elhook_',c[:2]+[stem(W-V_,H*.2,H,V=V_,tl=0,bl=0,br=0),hk(W)],W)
        c,W=g['M'] if up else g['em_'];G('Emtail_',c+[ta(W)],W+fw*.5)
        c,W=g_('Pe_');G('Pehook_',[c[0],S(W-V_,br=0),c[2]]+kd(W),W+fw*.72);G('Pehookm_',c+[leg(W*.66,V_*.55,W*.40,W*.35,H=H*.60,V=V_,foot=False).moved(W-V_)],W-V_+W*.66)
        if up:G('Dekomi_',mir(*g['Soft_']),g['Soft_'][1])
        O=g['O' if up else 'o'];G('Obar_',O[0]+[rect(V_*.6,H*.5-T_*.48,O[1]-V_*.6,H*.5+T_*.48)],O[1])
        if not up:g['obar']=g.pop('obar_')
        c,W=g_('Soft_');x=W*.26;Hy=C if up else A;G('Yat_',mv(ber(W,H,V_,T_,H*.52),x)+[stem(x,0,Hy,V=V_)]+[bar(0,x+W*.70,H*.80)],W+x)
        if up:g['Ue_']=g['Y'];c,W=g['Y'];g['Uebar_']=(c+[bar(W*.18,W*.82,C*.27)],W)
        else:
            W=490*w;c_,c=vee(W,X,V*1.08,td*1.12,V*.5);u=[c_,stem(c-V*.5,D,30,V=V,tl=0,tr=0)];g['ue_']=(u,W);g['uebar_']=(u+[bar(W*.18,W*.82,-60)],W)
        for n,s in(('Esdesc_','C' if up else 'c'),('Zedesc_',n_('Ze_'))):
            c,W=g[s];x=W*.54;G(n,c+[P(x-V_*.42,T_*.5).l(x+V_*.42,T_*.5).c(x+V_*.40,-40,x+V_*.42,-90,x+V_*.10,-dd-22).l(x-V_*.80,-dd-22).c(x-V_*.42,-90,x-V_*.42,-40,x-V_*.42,T_*.5)],W)
        W=(690 if up else 500)*w
        G('Haabk_',[P(W*cut_(.53,.60),H*cut_(.56,.60)).c(W*cut_(.50,.56),H*cut_(.67,.72),W*.48,H*.74,W*.40,H*.74).c(W*.18,H*.74,0,H*.60,0,H*.38).v(W*.44,-o).h(W,H*.52).v(W*.52,H+o).c(W*.36,H+o,W*.20,H*.97,W*.10,H*.90).l(W*.16,H*.90-V_*.8).c(W*.26,H-T_*1.4,W*.38,H-T_,W*.50,H-T_).h(W-V_*1.03,H*.52).v(W*.45,T_).h(V_*1.02,H*.38).c(V_*1.02,H*.52,W*.26,H*.74-T_*.9,W*.38,H*.74-T_*.9).c(W*.44,H*.74-T_*.9,W*.48,H*.58,W*.50,H*.54)],W)
        c,W=(ee(620*w,C,Vc,Tc),620*w) if up else g['e'];x=W*.20;b=[P(0,H*.74).l(V_*.62,H*.80).c(V_*.66,H*.60,x*.9,H*.50+T_*.5,x+V_*.6,H*.50+T_*.5).l(x+V_*.6,H*.50-T_*.42).c(x*.5,H*.50-T_*.42,0,H*.56,0,H*.74)];G('Cheabk_',mv(c,x)+b,W+x);x2=x+W*.55;G('Cheabkd_',mv(c,x)+b+[rect(x2-t*.55,-dd,x2+t*.55,T_*.4)],W+x)
    for up in(True,False):cyz(g,up)
    g['palo_']=([stem(0,0,A,V=V)],V)

GRK='Gamma_ Delta_ Theta_ Lambda_ Xi_ Pi_ Sigma_ Phi_ Psi_ Omega_ alpha_ beta_ gamma_ delta_ epsilon_ zeta_ eta_ theta_ iota_ kappa_ lambda_ mu_ nu_ xi_ omicron_ pi_ rho_ sigmaf_ sigma_ tau_ upsilon_ phi_ chi_ psi_ omega_ tonoscomb psilicomb dasiacomb perispomenicomb ypogcomb'.split()
def ztail(p,W,x0,V,T,back):  # shared ending of zeta, xi and final sigma; the pen is on the left edge at mid height
    p.c(x0,X*.10,x0+W*.20,-4,x0+W*.46,cut_(-2,-12)).c(x0+W*cut_(.76,.62),cut_(-4,-17),x0+W*cut_(.90,.68),cut_(-14,-32),x0+W*cut_(.90,.68),cut_(-52,-60)).c(x0+W*cut_(.90,.68),cut_(-98,-92),x0+W*cut_(.76,.58),cut_(-142,-124),x0+W*cut_(.62,.46),cut_(-170,-148)).l(x0+W*cut_(.62,.46)+V*.66,-182).c(x0+W*.84,-150,x0+W*.97,-104,x0+W*.97,-50).c(x0+W*.97,36,x0+W*.82,T*1.0,x0+W*.58,T*1.12)
    return p.c(x0+W*.34,T*1.24,x0+V*1.04,X*.17,x0+V*1.04,back)
def cup(W,H,V,T):  # rounded upsilon
    return P(-wf*.8,H-sl).l(V,H+4).c(V-f*.3,H*.80,V,H*.62,V,H*.42).v(W*.505,T*1.05-o*.4,.58,.56).c(W*.80,T*1.05-o*.4,W-V*.98,H*.24,W-V*.98,H*.52).c(W-V*.98,H*.70,W-V*1.04,H*.84,W-V*1.18,H-2).l(W-V*.22,H+4).c(W-V*.06,H*.86,W,H*.72,W,H*.54).c(W,H*.20,W*.80,-o,W*.49,-o).h(0,H*.40,.58,.56).c(0,H*.62,f*.3,H*.80,-wf*.8,H-sl)
def grk(g):
    g['Gamma_']=g['Ge_'];g['Pi_']=g['Pe_'];g['Phi_']=g['Ef_'];sf=V*.40
    W=672*w;c_,c=vee(W,C,tc*1.06,Vc*1.06,V*.34,sh=.10);La=flip([c_],C);g['Lambda_']=(La,W);sl_=C/(W-c-V*.34);xL=tc*1.06;g['Delta_']=(La+[P(0,0).l(tc*.75,Tc,W-Vc*.8,Tc,W,0)],W)
    O=g['O'];g['Theta_']=(O[0]+[rect(O[1]*.27,C*.5-Tc*.5,O[1]*.73,C*.5+Tc*.5)],O[1])
    W=520*w;xi2=lambda a,b,y,u,d:[arm(W/2-6,b,y,Tc,u,d,0),mir([arm(W/2-6,W-a,y,Tc,u,d,0)],W)[0]];g['Xi_']=(xi2(6,W-6,C,0,sf*.9)+[rect(W*.13,C*.52-Tc*.5,W*.87,C*.52+Tc*.5)]+xi2(0,W,Tc,sf*.9,0),W)
    W=530*w;d=Vc*.96;g['Sigma_']=([arm(W*.3,W-14,C,Tc,0,sf,6),arm(W*.3,W,Tc,Tc,sf*1.1,0,-6),P(4,C).l(W*.4,C,W*.4,C-Tc,Vc*1.02+T*.55,C-Tc,W*.60,C*.515,Vc*.98+T*.55,Tc,W*.4,Tc,W*.4,0,0,0,0,Tc*.72,W*.60-Vc*1.16,C*.505,4,C-Tc*.72)],W)
    W=770*w;H=C;yb=C*.24;cu=P(-f*.6,C).l(Vc+f*.6,C).c(Vc-2,C*.88,Vc,C*.78,Vc,C*.64).c(Vc,C*.40,W*.30,yb+Tc,W/2,yb+Tc).l(W/2,yb).c(W*.18,yb,0,C*.34,0,C*.62).c(0,C*.78,2,C*.88,-f*.6,C);g['Psi_']=([stem(W/2-Vc/2,0,C,V=Vc),cu]+mir([cu],W),W)
    c_,W=g['Horseshoe'];g['Omega_']=(flip(c_,C),W)
    W=520*w;b,_=g['alpha'];g['alpha_']=(b[1:]+[il_(X+4,V).moved(W-V)],W+100) if not q_it else g['alpha'];g['epsilon_']=g['eopen'];g['iota_']=g['iota'];g['nu_']=g['v'];g['omicron_']=g['o'];g['kappa_']=g['ka_'];g['phi_']=g['ef_']
    W=528*w;u=W*.93;m=A*.575
    g['beta_']=([P(-f*.4,D).c(0,D*.7,0,-40,0,X*.4).l(0,A-215).v(W*.47,A+o,.60,.56).h(u,A*.785,.56,.56).c(u,A*.69,W*.78,m+T*.9,W*.68,m+T*.35).c(W*.86,m-T*.4,W,A*.44,W,A*.27).v(W*.52,-o,.56,.56).c(W*.38,-o,V*1.3,X*.05,V,X*.14).c(V,-40,V,D*.7,V+f*.4,D),
        P(V,A-228,True).v(W*.46,A-T,.60,.56).h(u-V*.98,A*.785,.56,.56).v(W*.44,m+T*.55,.56,.56).l(W*.30,m+T*.55).l(W*.30,m-T*.45).l(W*.47,m-T*.45).h(W-V*1.04,A*.265,.56,.56).v(W*.50,T*1.05,.56,.56).c(W*.36,T*1.05,V,X*.16,V,X*.34)],W)
    W=478*w;c_,c=vee(W,X,V*1.08,td*1.10,V*.46);g['gamma_']=([c_,stem(c-V*.46,D,30,V=V*.92,tl=0,tr=0,bl=0,br=0)],W)
    W=520*w;g['delta_']=([oval(0,-o,W,X*.97),oval(V*1.05,T-o*.4,W-V*1.03,X*.97-T,True,tilt=16,ty=14),
        P(W*.90,A*.955).c(W*.78,A+4,W*.66,A+o,W*.54,A+o).h(W*.12,A*.855,.56,.56).c(W*.12,A*cut_(.80,.755),W*cut_(.29,.34),X*cut_(1.06,.985),W*cut_(.46,.50),X*cut_(1.0,.93)).l(W*cut_(.83,.80),X*cut_(.76,.66)).l(W*.86,X*.822+4).c(W*.86-70*w,X*.822+80,W*.12+V*.98,A*.78,W*.12+V*.98,A*.862).v(W*.56,A-T*.95,.56,.56).c(W*.68,A-T*.95,W*.78,A*.90,W*.86,A*.955-T*.95-V*.35)],W)
    W=432*w;p=P(W*.96,A).l(W*.10,A,W*.08,A-T,W*.66,A-T).c(W*.28,A*.70,0,X*.68,0,X*.34);ztail(p,W,0,V,T,X*.36);p.c(V*1.04,X*.66,W*.48,A*.70,W*.98,A-T*.62);g['zeta_']=([p],W)
    W=500*w;rl=P(V*.55,X*.70).v(W*.60,X+o,.62,.60).h(W,X*.56,.58,k).l(W,-20).c(W,D*.5,W,D*.7,W+f*.4,D).l(W-V-f*.4,D).c(W-V,D*.7,W-V,D*.5,W-V,-20).l(W-V,X*.56).v(W*.515,X-T*1.18,.60,.52).h(V*.55,X*.60,.60,.60);g['eta_']=([head(0,X+4),rl],W)
    W=500*w;g['theta_']=(ring(W,0,A,V*1.04,T,tw=12,ty=24)+[rect(V*.6,A*.5-T*.48,W-V*.6,A*.5+T*.48)],W)
    W=500*w;xa=W*.30-V*.55;x1,y1,x2,y2=xa+V*1.20,A*.83,W-V*.02,X*.10;un=lambda a,b,c,d,L:((c-a)/math.hypot(c-a,d-b)*L,(d-b)/math.hypot(c-a,d-b)*L);u=un(x1,y1,x2,y2,62);x3,y3=W-V*1.20,X*.14;v=un(x3,y3,xa,A*.86,62)
    g['lambda_']=([P(W*.03,A-T*.35).c(W*.05,A+2,W*.10,A+o,W*.16,A+o).c(xa+V*.66,A+o,x1-u[0],y1-u[1],x1,y1).l(x2,y2).c(x2+u[0]*.5,y2+u[1]*.5,W+4,T*.75,W+V*.35,T*.75).l(W+V*.40,4).c(W+V*.15,-o,W+V*.02,-o,W-V*.12,-o).c(W-V*.62,-o,x3-v[0],y3-v[1],x3,y3).l(xa,A*.86).c(xa+v[0]*.5,A*.86+v[1]*.5,W*.16,A-T*.8,W*.13,A-T*.8).c(W*.10,A-T*.8,W*.07,A-T*.9,W*.05,A-T*1.05),limb(W*.40,W*.40+td*1.1,X*.80,0,td*1.12,0,(0,0),(f,f))],W+V*.2)
    c,W=g['u'];g['mu_']=(c+[P(0,X*.45).l(V,X*.45).c(V,X*.2,V,D*.6,V+f*.4,D).l(-f*.4,D).c(0,D*.6,0,X*.2,0,X*.45)],W)
    W=440*w;p=P(W*.44,A-T*.5).c(W*.22,A*.955,W*.07,A*.90,W*.07,A*.80).c(W*.07,A*.70,W*.17,A*.625,W*.33,A*.595).c(W*.13,A*.55,0,X*.62,0,X*.33);ztail(p,W,0,V,T,X*.35);p.c(V*1.04,A*.43,W*.34,A*.545,W*.55,A*.545).l(W*.80,A*.545,W*.82,A*.545+T,W*.56,A*.545+T).c(W*.32,A*.545+T,W*.07+V*.94,A*.70,W*.07+V*.94,A*.795).c(W*.07+V*.94,A*.87,W*.32,A-T*.95,W*.48,A-T*.95);g['xi_']=([p,P(W*.10,A-T).l(W*.11,A,W*.90,A,W*.88,A-T)],W)
    W=560*w;xr=W*.84-V;g['pi_']=([P(0,X-T-4).c(20,X-T*.3,46,X,84,X).l(W,X,W,X-T,84,X-T).c(56,X-T,34,X-T*1.3,18,X-T*1.7),P(W*.17,X-T*.5).c(W*.17,X*.5,W*.14,X*.2,W*.09,0).l(W*.09+V*1.02,0).c(W*.14+V*.9,X*.2,W*.17+V*.86,X*.5,W*.17+V*.86,X-T*.5),
        P(xr,X-T*.5).l(xr+V,X-T*.5).l(xr+V,X*.28).v(xr+V+46,T*1.1,.62,.60).c(xr+V+60,T*1.1,xr+V+72,T*1.1+4,xr+V+84,T*1.1+16).l(xr+V+95,T*.58).c(xr+V+66,2,xr+V+54,-o,xr+V+30,-o).h(xr,X*.25,.60,.58)],W)
    W=536*w;g['rho_']=(ring(W,0,X,V*1.05,T)+[P(0,X*.5).l(V,X*.5).c(V,0,V,D*.7,V+f*.4,D).l(-f*.4,D).c(0,D*.7,0,0,0,X*.5)],W)
    W=448*w;p=P(W*.95,X*.915).c(W*.84,X*.98,W*.70,X+o,W*.56,X+o).c(W*.24,X+o,0,X*.78,0,X*.44);ztail(p,W,0,V,T,X*.45);p.v(W*.55,X-T*.9,.55,.52).c(W*.68,X-T*.9,W*.80,X*.82,W*.90,X*.665);g['sigmaf_']=([p],W)
    W=542*w;g['sigma_']=(ring(W*.98,0,X,V*1.06,T)+[P(W*.49,X-T*.7).l(W*.49,X+o).c(W*.68,X+o,W*.84,X,W*1.10,X).l(W*1.11,X-T).l(W*.78,X-T*1.02)],W*1.10)
    W=430*w;x=W*.44-V/2;g['tau_']=([P(0,X-T-4).c(18,X-T*.3,42,X,76,X).l(W,X,W-4,X-T,76,X-T).c(52,X-T,32,X-T*1.3,18,X-T*1.7),P(x,X-T*.5).l(x+V,X-T*.5).l(x+V,X*.28).v(x+V+50,T*1.1,.62,.60).c(x+V+66,T*1.1,x+V+80,T*1.1+4,x+V+94,T*1.1+18).l(x+V+105,T*.60).c(x+V+74,2,x+V+60,-o,x+V+34,-o).h(x,X*.25,.60,.58)],W)
    W=500*w;g['upsilon_']=([cup(W,X,V,T)],W)
    W=488*w;xl=V*1.10;g['chi_']=([limb(4,4+xl,X,W-4-xl,W-4,D,(f,f),(f,f)),limb(W-18-td*1.12,W-18,X,14,14+td*1.12,D,(f,f),(f,f))],W)
    W=680*w;g['psi_']=([cup(W,X,V,T),stem(W/2-V*.48,D,A,V=V*.96)],W)
    W=730*w;h1=P(W*.20,X-2).c(W*.08,X*.86,0,X*.66,0,X*.41).v(W*.26,-o,.58,.56).h(W/2+V*.42,X*.34,.56,.56).l(W/2+V*.42,X*.66,W/2-V*.42,X*.66,W/2-V*.42,X*.36).v(W*.285,T*1.05,.56,.56).h(V*1.03,X*.42,.56,.56).c(V*1.03,X*.62,W*.10+V*.75,X*.82,W*.20+V*.62,X-V*.30);g['omega_']=([h1]+mir([h1],W),W)
    y=X+84;g['tonoscomb']=([P(0,y+2).l(V*.62,y+172,V*1.56,y+156,V*.42,y-6)],V*1.2)
    m9=lambda s:P(dm*.05*s,y+40+dm*1.5*s).c(dm*.05*s,y+40+dm*2.1*s,dm*.5*s,y+40+dm*2.5*s,dm*1.05*s,y+40+dm*2.5*s).c(dm*1.7*s,y+40+dm*2.5*s,dm*2.05*s,y+40+dm*2.0*s,dm*2.05*s,y+40+dm*1.4*s).c(dm*2.05*s,y+40+dm*.4*s,dm*1.3*s,y+34,dm*.5*s,y+6).l(dm*.1*s,y+30).c(dm*.7*s,y+52,dm*1.15*s,y+40+dm*.5*s,dm*1.15*s,y+40+dm*.75*s).c(dm*.6*s,y+40+dm*.6*s,dm*.05*s,y+40+dm*.9*s,dm*.05*s,y+40+dm*1.5*s)
    s=.80;g['psilicomb']=([m9(s)],dm*2.1*s);g['dasiacomb']=(mir([m9(s)],dm*2.1*s),dm*2.1*s)
    c,Wt=g['tildecomb'];g['perispomenicomb']=([p.moved(0) for p in c],Wt)
    g['ypogcomb']=([P(0,-60).l(V*.72,-60).l(V*.72,-60-90).c(V*.72,-60-128,V*.9,-60-132,V*1.25,-60-118).l(V*1.35,-60-150).c(V*1.1,-60-168,V*.9,-60-172,V*.62,-60-172).c(V*.2,-60-172,0,-60-150,0,-60-108)],V*.72)
def il_(H,V):return P(-wf*.6,H-sl*.7).l(V,H).c(V-f*.4,H*.72,V,H*.5,V,X*.28).v(V+50,T*1.1,.62,.60).c(V+68,T*1.1,V+84,T*1.1+4,V+100,T*1.1+22).l(V+111,T*.62).c(V+82,2,V+62,-o,V+34,-o).h(0,X*.25,.60,.58).c(0,H*.45,f*.4,H*.72,-wf*.6,H-sl*.7)

LAT='eth ezh Ezh lambdabar hhook Hhook lbelt Lbelt ghook_ Ghook_ turnedv Gstroke gstroke whook Whook glottalrev Rsc Isc Ismcap Rstroke rstroke Astroke astroke Estroke estroke lbar Lbar click1 click2 click3 phook Phook chook Chook thook Thook ldot Ldot napos longs germandblsC ij IJ ohorn uhorn Ohorn Uhorn macronbelowcomb tildebelowcomb circumflexbelowcomb hookabovecomb doublegravecomb invbrevecomb dieresisbelowcomb ringbelowcomb brevebelowcomb invbrevedblcomb turnedm gscript'.split()
def ez(W,H,V,T):return [arm(W*.30,W*.95,H,T,0,0,0),mir([arm(W*.30,W*.96,H,T,0,V*.26,4)],W*1.0)[0],P(W*.95,H).l(W*.95,H-T*.9,W*cut_(.42,.50),H*.60).c(W*.80,H*.60,W,H*.48,W,H*.292).v(W*.45,-o,.56,.56).c(W*.28,-o,W*.12,H*.02,0,H*.085).l(W*.04,H*.085+V*.6+T*1.4).c(W*.15,H*.18,W*.28,T*.98,W*.42,T*.98).h(W-V*1.04,H*.29,.56,.56).v(W*.42,H*.60-T*1.15,.56,.56).l(W*.26,H*.60-T*1.15).l(W*.26,H*.60-T*.55).l(W*.95-td*1.35,H)]
def lat(g):
    W=520*w;sf=V*.4
    g['eth']=([oval(0,-o,W,X*.95),oval(V*1.05,T-o*.4,W-V,X*.95-T,True,tilt=14,ty=14),P(W*cut_(.17,.24),A*cut_(.93,1)+cut_(0,4)).c(W*cut_(.56,.68),A*cut_(.89,.96),W,A*.72,W,X*.46).l(W-V*.7,X*.30).l(W-V*1.0,X*.60).c(W-V*1.12,X*1.02,W*.52,A*.82,W*.14,A-T*1.15),P(W*.20,A*.755-T*.40).l(W*.17,A*.755+T*.45,W*.86,A*.93+T*.5,W*.89,A*.93-T*.35)],W)
    W=468*w;H=X-D;g['ezh']=(mv(ez(W,H,V,T),0,D),W);W=520*w;g['Ezh']=(ez(W,C,Vc,Tc),W)
    c,W=g['lambda_'];g['lambdabar']=(c+[P(W*.08,A*.72-T*.5).l(W*.06,A*.72+T*.4,W*.70,A*.88+T*.4,W*.72,A*.88-T*.5)],W)
    W=500*w;g['hhook']=([P(-f,0).c(0,A*.12,0,A*.3,0,A*.5).l(V,A*.5).c(V,A*.3,V,A*.12,V+f,0),hk(0),leg(W,V*.55,W*.60,W*.515)],W);g['Hhook']=(g['H'][0]+[capk(0)],g['H'][1])
    bw=V*2.0+130*w;bl=lambda x,y,s=1:mv([oval(0,0,bw,190+T*.6),oval(V*.60,T*.80,bw-V*.60,190-T*.2,True)],x,y);c,W=g['l'];g['lbelt']=(c+bl(V/2-bw/2,A*.47-95),W);c,W=g['L'];g['Lbelt']=(c+bl(Vc/2-bw/2,C*.50-95,1.08),W)
    W=520*w;gt=lambda y1:P(W-V,y1).l(W,y1).c(W,X*.4,W,X*.2,W,-20).v(W-V*2.2,D,.60,.55).c(W*.36,D,W*.22,D+T*.3,W*.12,D+T*.8).l(W*.15,D+T*.8+V*.85).c(W*.26,D+T*1.3,W*.36,D+T*1.05,W*.46,D+T*1.05).h(W-V,0,.5,.5).c(W-V,X*.2,W-V,X*.4,W-V,y1)
    B=draw_bowl();g['gscript']=(B+[gt(X+4)],W);g['ghook_']=(B+[gt(X*.66),hk(W-V,H=X+176)],W)
    hr=lambda x,y,V=V:P(x-V*.85,y+T*.10).c(x-V*.45,y+T*.25,x-V*.50,y+124,x+V*.60,y+124).l(x+V*.80,y+124-T*1.25).c(x+V*.25,y+124-T*1.25,x+V*.15,y+T*.2,x,y-T*.9)   # hook rising from a right end
    c,W=g['G'];g['Ghook_']=(c+[hr(W*.905,C*.90)],W);c,W=g['c'];g['chook']=(c+[hr(W*.965,X*.905)],W);c,W=g['C'];g['Chook']=(c+[hr(W*.965,C*.895)],W)
    c,W=g['v'];g['turnedv']=(flip(c,X),W);ba=lambda x0,x1,y:P(x0,y-T*.45).l(x0,y+T*.45,x1,y+T*.55,x1,y-T*.35)
    c,W=g['G'];g['Gstroke']=(c+[ba(W*.60,W*1.08,C*.235)],W);c,W=g['g'];g['gstroke']=(c+[ba(W*.50,W*1.08,-70)],W)
    yhk=lambda W,H,t:P(W-t*1.6,H*.93).l(W+f,H*.94).c(W+V*.45,H*.94,W+V*.6,H*.88,W+V*.6,H*.74).l(W+V*1.4,H*.72).c(W+V*1.45,H*.94,W+V*.9,H+4,W-10,H+4).l(W-t*1.4,H)
    c,W=g['w'];g['whook']=(c+[yhk(W,X,td)],W);c,W=g['W'];g['Whook']=(c+[yhk(W,C,tc)],W);c,W=g['glottal'];g['glottalrev']=(mir(c,W),W)
    H=X;W=452*w;g['Rsc']=([stem(0,0,H)]+pee_(W*.915,H,V,T,H*.42)+[P(W*.36,H*.42+T*.5).l(W*.36+V*1.0,H*.42+T*.6).c(W*.72,H*.27,W*.86,H*.10,W*1.05,0).l(W*1.05-V*1.55,0).c(W*cut_(.83,.64),H*.10,W*cut_(.69,.52),H*.27,W*.36,H*.42+T*.5)],W*1.02)
    ser=lambda H,V,T,e:[stem(e,0,H,V=V,tl=0,tr=0,bl=0,br=0),rect(0,0,V+2*e,T),rect(0,H-T,V+2*e,H)];g['Isc']=(ser(X,V,T,V*.95),V*2.9);g['Ismcap']=(ser(C,Vc,Tc,Vc*.95),Vc*2.9)
    cr=lambda n,x0,x1,y:(g[n][0]+[ba(x0*g[n][1],x1*g[n][1],y)],g[n][1]);g['Rstroke']=cr('R',-.13,.62,C*.24);g['rstroke']=cr('r',-.20,.86,X*.34);sl_=lambda W,H:P(W*.10-6,-36).l(W*.90-td*1.0,H+40,W*.90+6,H+30,W*.10+td*1.0,-46)
    for a,b,H in(('Astroke','A',C),('astroke','a',X),('Estroke','E',C),('estroke','e',X)):g[a]=(g[b][0]+[sl_(g[b][1],H)],g[b][1])
    c,W=g['l'];g['lbar']=(c+[ba(-V*.75,V*1.75,A*.47)],W);c,W=g['L'];g['Lbar']=(c+[ba(-V*.6,W*.62,C*.48)],W)
    v1=td*1.05;g['click1']=([rect(0,D,v1,A)],v1);g['click2']=([rect(0,D,v1,A),rect(v1*2.2,D,v1*3.2,A)],v1*3.2);W=300*w;g['click3']=([rect(W/2-v1/2,D,W/2+v1/2,A),ba(0,W,X*.62),ba(0,W,X*.32)],W)
    W=520*w;g['phook']=([P(-f,D).c(0,D*.7,0,0,0,A*.5).l(V,A*.5).c(V,0,V,D*.7,V+f,D),hk(0)]+rot(B,W,X),W);g['Phook']=(g['P'][0]+[capk(0)],g['P'][1]);W=590*w;g['Thook']=(g['T'][0]+[capk(W*.10)],W)
    x=70;g['thook']=([hk(x),P(x,A*.5).l(x+V,A*.5).l(x+V,X*.28).v(x+V+50,T*1.1,.62,.60).c(x+V+68,T*1.1,x+V+84,T*1.1+4,x+V+100,T*1.1+22).l(x+V+111,T*.62).c(x+V+82,2,x+V+62,-o,x+V+34,-o).h(x,X*.25,.60,.58),rect(0,X-T,x+V+124,X)],x+V+130)
    c,W=g['l'];g['ldot']=(c+[dia(V+dm+44,X*.62)],W+20);c,W=g['L'];g['Ldot']=(c+[dia(Vc+dm+W*.24,C*.50)],W);c,W=g['n'];x=dm*2+V*.7;g['napos']=([com(dm,A-dm*.2)]+mv(c,x),W+x)
    c,W=g['f'];g['longs']=([c[0],P(6,X-T-6).l(12,X,62+V*.5,X,62+V*.5,X-T)],W)
    W=640*w;H=C;g['germandblsC']=([P(-f,0).l(0,H*.60).v(W*.50,H+o,.58,.56).c(W*.68,H+o,W*.82,H*.985,W*.93,H*.93).l(W*.93,H*.93-T*.3).l(W*cut_(.47,.62),H*cut_(.555,.595)).c(W*.86,H*.59,W,H*.46,W,H*.285).v(W*.60,-o,.56,.56).c(W*.50,-o,W*.42,H*.01,W*.35,H*.04).l(W*.375,H*.04+V*.95).c(W*.44,Tc*1.3,W*.5,Tc*1.02,W*.57,Tc*1.02).h(W-Vc*1.05,H*.285,.56,.56).c(W-Vc*1.05,H*.42,W*.72,H*.49,W*.52,H*.49).l(W*.42,H*.49).l(W*.42,H*.49+Tc*.8).l(W*.74,H*.89).c(W*.66,H-Tc*.95,W*.60,H-Tc*.95,W*.52,H-Tc*.95).h(Vc,H*.59,.56,.58).l(Vc+f,0)],W)
    gp=V*.55+q_room;ci=g['i'];cj=g['j'];x=V+gp;g['ij']=(ci[0]+mv(cj[0],x),x+V);x=Vc+gp*1.05;g['IJ']=(g['I'][0]+mv(g['J'][0],x),x+g['J'][1])
    hn=lambda x,H,V=V:P(x-V*1.3,H-T*.20).c(x-V*.55,H-T*.1,x-V*.25,H+T*.35,x-V*.28,H+T*1.5+14).l(x+V*.55,H+T*1.75+14).c(x+V*.75,H+T*.2,x+V*.1,H-T*1.35,x-V*1.0,H-T*1.45)
    for n,b,H in(('ohorn','o',X),('uhorn','u',X),('Ohorn','O',C),('Uhorn','U',C)):c,W=g[b];g[n]=(c+[hn(W+(V*.12 if b in'uU' else -V*(.10+.34*(1-min(1,tx)))),H-(0 if b in'uU' else T*.8+26*(1-min(1,tx))))],W)
    c,W=g['m'];g['turnedm']=(rot(c,W,X),W)
    # marks
    y=X+84;cw=V*1.1+190;top=lambda n:g[n]
    dn=lambda n,dy:(mv(g[n][0],0,dy),g[n][1]);g['macronbelowcomb']=([rect(0,-96-T*.95,cw,-96)],cw);low=lambda n:(mv(g[n][0],0,-y-80-150),g[n][1])
    g['tildebelowcomb']=(mv(g['tildecomb'][0],0,-y-190),g['tildecomb'][1]);g['circumflexbelowcomb']=low('circumflexcomb');g['brevebelowcomb']=low('brevecomb');g['ringbelowcomb']=(mv(g['ringcomb'][0],0,-y-74-g['ringcomb'][1]),g['ringcomb'][1]);c,W=g['dieresiscomb'];g['dieresisbelowcomb']=(mv(c,0,-y-80-dm*1.9),W)
    hw_=V*1.15+66;g['hookabovecomb']=([P(0,y+150).c(hw_*.12,y+196,hw_*.34,y+212,hw_*.52,y+212).c(hw_*.86,y+212,hw_,y+184,hw_,y+146).c(hw_,y+98,hw_*.62,y+82,hw_*.62,y+36).l(hw_*.62,y+18).l(hw_*.62-V*.62,y+18).l(hw_*.62-V*.62,y+40).c(hw_*.62-V*.62,y+96,hw_-V*.72,y+112,hw_-V*.72,y+146).c(hw_-V*.72,y+162,hw_*.58,y+212-T*.8,hw_*.46,y+212-T*.8).c(hw_*.34,y+212-T*.8,hw_*.24,y+150,hw_*.18,y+118)],hw_)
    c,W=g['gravecomb'];g['doublegravecomb']=(c+mv(c,W*.98),W*1.98);g['invbrevecomb']=(flip(g['brevecomb'][0],2*y+142),cw)
    W=560*w;g['invbrevedblcomb']=([P(0,y+30).c(W*.12,y+196,W*.88,y+196,W,y+30).l(W-T*1.1,y+22).c(W*.82,y+196-T*1.5,W*.18,y+196-T*1.5,T*1.1,y+22)],W)
def draw_bowl():return g_d[:2] if q_it else g_d[1:]
SYM='backslash asciicircum braceleft braceright section paragraph brokenbar copyright registered logicalnot plusminus divide cent sterling currency yen Bitcoin naira cedi rupee ruble lira hryvnia won shekel dong kip tugrik peso guarani tenge manat lari franc trademark numero litre estimated perthousand dagger daggerdbl quotesinglbase quotedblbase prime primedbl infinity approxequal notequal lessequal greaterequal radical partialdiff integral increment_ product_ summation_ lozenge fraction arrowboth arrowupdn arrowne arrownw arrowse arrowsw arrowtab arrowtabl arrowret command option shift capslock control delete deletefw escape space_ triup tridown triright trileft check cross_ circlefill circle_ squarefill square_ emptyset element_ figuredash'.split()
def ring_(cx,cy,r,t,rx=None):rx=rx or r;return [oval(cx-rx,cy-r,cx+rx,cy+r),oval(cx-rx+t,cy-r+t,cx+rx-t,cy+r-t,True)]
def turn(cs,deg,cx,cy):
    a=math.radians(deg);c_,s_=math.cos(a),math.sin(a);return tr(cs,lambda x,y:(cx+(x-cx)*c_-(y-cy)*s_,cy+(x-cx)*s_+(y-cy)*c_))
def pg(*xy,hole=False):return P(xy[0],xy[1],hole).l(*xy[2:])
def sg(x0,y0,x1,y1,t):  # straight bar with square ends
    d=math.hypot(x1-x0,y1-y0);nx,ny=-(y1-y0)/d*t/2,(x1-x0)/d*t/2;return pg(x0+nx,y0+ny,x1+nx,y1+ny,x1-nx,y1-ny,x0-nx,y0-ny)
def sym(g):
    mc=C*.46;mt=(T+V)*.42;mw=440*w;nl=.55*mt
    W=350*w;g['backslash']=(mir(g['slash'][0],W),W);W=430*w;g['asciicircum']=([pg(0,C*.46,W/2-mt*.55,C,W/2+mt*.55,C,W,C*.46,W-mt*1.15,C*.46,W/2,C-mt*1.55,mt*1.15,C*.46)],W)
    W=236*w;y0,y1=D+26,A+4;ym=(y0+y1)/2;t=V*.86;a=W*.42;br=P(W,y1).c(W*.62,y1,a-t*.30,y1-T*.4,a-t*.30,y1-150).l(a-t*.30,ym+110).c(a-t*.30,ym+50,a*.55,ym+T*.45,0,ym+T*.42).l(0,ym-T*.42).c(a*.55,ym-T*.45,a-t*.30,ym-50,a-t*.30,ym-110).l(a-t*.30,y0+150).c(a-t*.30,y0+T*.4,W*.62,y0,W,y0).l(W,y0+T*.9).c(W*.76,y0+T*.9,a+t*.70,y0+T*1.2,a+t*.70,y0+160).l(a+t*.70,ym-116).c(a+t*.70,ym-50,a+t*.45,ym-14,a+t*.1,ym).c(a+t*.45,ym+14,a+t*.70,ym+50,a+t*.70,ym+116).l(a+t*.70,y1-160).c(a+t*.70,y1-T*1.2,W*.76,y1-T*.9,W,y1-T*.9);g['braceleft']=([br],W);g['braceright']=(mir([br],W),W)
    W=430*w;yc=(C-80)/2;vq=V*.80;tq=T*.86;y1=C*.81;hh=C*.245;l=W*.07;di=min(V*.16,(C-tq-y1)*.3);do_=V*.42;Ha=y1-do_-yc-C*.02;a_=.46
    h=vq*.50;xc=W*.52;tn=.40;lo=C*.655-h;hi=C*.655+h
    hook=P(W*.90,C*.94).c(W*.78,C*.99,W*.66,C+o,W*.52,C+o).h(l,(C+o+lo)/2,.60,.56);spine(hook,l,xc,lo,W-vq,yc,tn,W*.16);hook.l(W-vq,yc-6).l(W,yc-6).l(W,yc);spine(hook,W,xc,hi,l+vq*1.05,(C-tq+hi)/2,tn,W*.16);hook.v(W*.53,C-tq,.60,.60).c(W*.66,C-tq,W*.77,C*.895,W*.87,C*.80)
    xe=W*.47;eo_=hi+(xc-xe)*tn-3;ei_=lo+(xc-xe)*tn+3
    arc=P(0,yc-6).l(0,yc).c(0,yc+(eo_-yc)*.60,xe*.40,eo_+xe*.42*tn*.6,xe,eo_).l(xe,ei_).c(xe-(xe-vq)*.52,ei_+(xe-vq)*.52*tn,vq,yc+(ei_-yc)*.66,vq,yc).l(vq,yc-6)
    g['section']=([hook,arc]+rot([hook,arc],W,2*yc),W);H=C;W=520*w;g['paragraph']=([P(W*.52,H).l(W*.42,H).h(0,H*.71,.58,.56).v(W*.42,H*.42,.56,.58).l(W*.52,H*.42),rect(W*.44,-90,W*.44+mt*.95,H),rect(W-mt*.95,-90,W,H),rect(W*.44,H-T*.9,W,H)],W);g['brokenbar']=([rect(0,D,td,D+(A-D)*.40),rect(0,A-(A-D)*.40,td,A)],td)
    W=mw;g['logicalnot']=([rect(0,mc+30-mt/2,W,mc+30+mt/2),rect(W-mt,mc-150,W,mc+30)],W);g['plusminus']=(mv(g['plus'][0],0,70)+[rect(0,mc-W/2-30-mt/2,W,mc-W/2-30+mt/2)],W);g['divide']=([rect(0,mc-mt/2,W,mc+mt/2),dia(W/2,mc+W*.34),dia(W/2,mc-W*.34)],W)
    g['approxequal']=(mv(g['asciitilde'][0],0,W*.17)+mv(g['asciitilde'][0],0,-W*.17),W);g['notequal']=(g['equal'][0]+[sg(W*.28,mc-W*.42,W*.72,mc+W*.42,mt*.95)],W);le=mv(g['less'][0],0,62);ln=[rect(0,mc-W*.42-mt*.55,W,mc-W*.42+mt*.45)];g['lessequal']=(le+ln,W);g['greaterequal']=(mir(le,W)+ln,W)
    tk=lambda x,y0,y1,t=None:rect(x-(t or T*.9)/2,y0,x+(t or T*.9)/2,y1);hb2=lambda x0,x1,ym,d,t=None:[rect(x0,ym+d-(t or T*.85)/2,x1,ym+d+(t or T*.85)/2),rect(x0,ym-d-(t or T*.85)/2,x1,ym-d+(t or T*.85)/2)]
    c,W=g['c'];g['cent']=(c+[tk(W*.56,X-6,X+92),tk(W*.56,-92,6)],W);c,W=g['C'];g['cedi']=(c+[tk(W*.56,-90,C+90)],W)
    W=520*w;x=W*.20;g['sterling']=([P(W*.94,C*.86).c(W*.86,C*.96,W*.74,C+o,W*.60,C+o).h(x,C*.70,.58,.56).c(x,C*.52,x+W*.05,C*.42,x+W*.05,C*.28).c(x+W*.05,C*cut_(.10,.16),x-W*cut_(0,.04),C*cut_(.05,.09),0,T*.8).l(0,0,W,0).l(W+6,T*1.0+sfv()).c(W*.82,T,W*.62,T,W*cut_(.24,.34),T).c(x+W*.05+Vc*.96,C*cut_(.06,.12),x+W*.05+Vc,C*.20,x+W*.05+Vc,C*.29).c(x+W*.05+Vc,C*.44,x+Vc*1.0,C*.54,x+Vc*1.0,C*.70).v(W*.61,C-T*.95,.56,.56).c(W*.72,C-T*.95,W*.80,C*.82,W*.86,C*.70),rect(0,C*.44-T*.5,W*.76,C*.44+T*.5)],W)
    r=150*w+mt*.4;cx=r+90;cy=mc;g['currency']=(ring_(cx,cy,r,mt)+[sg(cx+sx*(r-mt)*.77,cy+sy*(r-mt)*.77,cx+sx*(r*.70+80),cy+sy*(r*.70+80),mt*.95) for sx in(-1,1) for sy in(-1,1)],2*cx)
    c,W=g['Y'];g['yen']=(c+hb2(W*.12,W*.88,C*.27,C*.075),W);c,W=g['B'];g['Bitcoin']=(c+[tk(W*.36,C-6,C+88),tk(W*.62,C-10,C+88),tk(W*.36,-88,6),tk(W*.62,-88,10)],W);c,W=g['N'];g['naira']=(c+hb2(-V*.6,W+V*.6,C*.5,C*.085,T*.8),W)
    W=500*w;g['rupee']=([rect(0,C-Tc,W,C),rect(0,C*.70-Tc*.5,W,C*.70+Tc*.5),P(W*.06,C).l(W*.36,C).h(W*.80,C*.70,.58,.56).v(W*.36,C*.40,.56,.58).l(W*.06,C*.40).l(W*.06,C*.40+Tc).l(W*.33,C*.40+Tc).h(W*.80-Vc*1.02,C*.70,.58,.56).v(W*.33,C-Tc,.56,.58).l(W*.06,C-Tc),P(W*.06,C*.40+Tc*.5).l(W*.06+Vc*1.25,C*.40+Tc*.5,W*.84,0,W*.84-Vc*1.45,0)],W)
    c,W=g['P'];g['ruble']=(c+[rect(-V*.75,C*.385,W*.30,C*.385+Tc*.95),rect(-V*.75,C*.20-T*.45,W*.66,C*.20+T*.45)],W);c,W=g['F'];g['franc']=(c+[rect(-V*.6,C*.22-T*.45,W*.66,C*.22+T*.45)],W);c,W=g['K'];g['kip']=(c+[rect(-V*.6,C*.50-T*.5,W*.92,C*.50+T*.5)],W);c,W=g['P'];g['peso']=(c+hb2(-V*.75,W+V*.5,C*.70,C*.075,T*.8),W);c,W=g['W'];g['won']=(c+hb2(-V*.1,W+V*.1,C*.5,C*.08,T*.8),W)
    c,W=g['G'];g['guarani']=(c+[tk(W*.55,-86,C+86)],W);c,W=g['T'];g['tugrik']=(c+[sg(W*.24,C*.36,W*.76,C*.50,T*.85),sg(W*.24,C*.20,W*.76,C*.34,T*.85)],W);W=560*w;g['tenge']=([rect(0,C-Tc,W,C),rect(0,C*.76-Tc,W,C*.76),stem(W/2-Vc/2,0,C*.76-Tc*.4,V=Vc,tl=0,tr=0)],W)
    W=470*w;x=W*.20;g['lira']=([P(x,C).l(x+Vc,C).l(x+Vc,Tc).c(W*.70,Tc,W-Vc*1.0,C*.18,W-Vc*1.0,C*.44).l(W,C*.44).c(W,C*.14,W*.78,0,W*.46,0).l(x,0),sg(0,C*.40,W*.80,C*.60,T*.95),sg(0,C*.56,W*.80,C*.76,T*.95)],W)
    W=500*w;g['hryvnia']=(mir(ess_(W,C,Vc,Tc,Vc),W)+hb2(-V*.3,W+V*.3,C*.5,C*.075,T*.85),W);W=640*w;t=Vc*.92;x=W*.30;g['shekel']=([P(0,0).l(0,C,W*.40,C).h(W*.72,C*.66,.58,.56).l(W*.72,C*.26,W*.72-t,C*.26,W*.72-t,C*.65).v(W*.37,C-Tc,.56,.58).l(t,C-Tc,t,0),P(W,C).l(W-t,C,W-t,C*.35).v(W*.63,Tc,.56,.58).l(x+t-W*.02,Tc,x+t-W*.02,C*.74,x-W*.02,C*.74,x-W*.02,0,W*.60,0).h(W,C*.34,.58,.56)],W)
    c,W=g['dcroat'];g['dong']=(mv(c,0,60)+[rect(W*.08,-70-T*.9,W*.92,-70)],W);W=640*w;g['manat']=([P(0,0).l(0,C*.38).v(W/2,C*.86,.58,.56).h(W,C*.38,.56,.58).l(W,0,W-Vc,0,W-Vc,C*.38).v(W/2,C*.86-Tc,.56,.56).h(Vc,C*.38,.56,.56).l(Vc,0),rect(W/2-T*.6,0,W/2+T*.6,C)],W)
    W=600*w;g['lari']=([P(0,0).l(W*.96,0,W*.96,Tc,W*.62,Tc).c(W*.30,Tc,Vc*1.05,C*.20,Vc*1.05,C*.46).v(W*.52,C*.90-Tc,.56,.56).h(W-Vc*.95,C*.44,.56,.56).l(W,C*.44).v(W*.52,C*.90,.56,.56).h(0,C*.44,.56,.56).c(0,C*.26,W*.09,C*.14,W*.20,Tc).l(0,Tc),rect(W*.34,C*.44,W*.34+T*.95,C+4),rect(W*.56,C*.44,W*.56+T*.95,C+4)],W)
    # signs of reference
    g['quotesinglbase']=([com(dm,d0)],dm*2);dd=dm*2+V*.32;g['quotedblbase']=([com(dm,d0),com(dm+dd,d0)],dm*2+dd);pr=lambda x:pg(x,C*.62,x+V*.55,C+20,x+V*1.45,C+20,x+V*.55,C*.62);g['prime']=([pr(0)],V*1.45);g['primedbl']=([pr(0),pr(V*1.45)],V*2.9)
    W=420*w;g['dagger']=([P(W/2-V*.36,D*.55).l(W/2-V*.60,A,W/2+V*.60,A,W/2+V*.36,D*.55),rect(0,X-T*1.1,W,X)],W);g['daggerdbl']=([rect(W/2-V*.46,D*.55,W/2+V*.46,A),rect(0,X-T*1.1,W,X),rect(0,X*.18,W,X*.18+T*1.1)],W)
    c,W=g['percent'];g['perthousand']=(c+mv([p for p in c[2:4]],300*w+V*.75),W+300*w+V*.75);ew=524*w;g['infinity']=(tr(g['eight'][0],lambda x,y:(y*.98,mc+(ew/2-x)*.64)),C*.98)
    W=560*w;g['radical']=([pg(0,C*.40,mt*.2,C*.40+mt*.95,W*.26,C*.40+mt*.95+6,W*.42,C*.14,W*.72,C+90,W,C+90,W,C+90-mt*.9,W*.72+mt*.8,C+90-mt*.9,W*.42+mt*.45,-60,W*.42-mt*.35,-60,W*.20,C*.40)],W)
    W=520*w;g['partialdiff']=([P(W*cut_(.145,.12),A*cut_(.865,.93)).c(W*.22,A*cut_(.96,1)+cut_(0,2),W*.34,A+o,W*.46,A+o).h(W,A*.52,.58,.56).v(W*.44,-o,.56,.56).h(0,X*.40,.56,.56).v(W*.44,X*.86,.56,.56).c(W*.62,X*.86,W*cut_(.88,.76),X*cut_(.74,.78),W-V*1.0,X*.62).c(W-V*.98,A*.82,W*.66,A-T,W*.44,A-T).c(W*.32,A-T,W*.24,A*cut_(.89,.86),W*.16,A*cut_(.85,.80)),P(V*1.05,X*.40,True).v(W*.45,X*.86-T,.56,.56).h(W-V*1.05,X*.42,.56,.56).v(W*.45,T-o*.4,.56,.56).h(V*1.05,X*.40,.56,.56)],W)
    W=380*w;x=W/2;g['integral']=([P(x-mt*.5,40).l(x-mt*.5,A-150).v(W*.84,A+40,.60,.56).c(W*.90,A+40,W*.96,A+36,W,A+26).l(W-10,A+26-T*1.05).c(W*.72,A+40-T,x+mt*.5,A+30-T,x+mt*.5,A-170).l(x+mt*.5,20).v(W*.16,D+20,.60,.56).c(W*.10,D+20,W*.04,D+24,0,D+34).l(10,D+34+T*1.05).c(W*.28,D+20+T,x-mt*.5,D+30+T,x-mt*.5,40)],W)
    g['increment_']=g['Delta_'];g['product_']=(tr(g['Pi_'][0],lambda x,y:(x,y*1.24-120)),g['Pi_'][1]);g['summation_']=(tr(g['Sigma_'][0],lambda x,y:(x,y*1.24-120)),g['Sigma_'][1])
    W=430*w;lz=lambda k_:(W/2,C*.46+k_*C*.52,W/2+k_*W/2,C*.46,W/2,C*.46-k_*C*.52,W/2-k_*W/2,C*.46);g['lozenge']=([pg(*lz(1)),pg(*lz(1-mt*2.4/W),hole=True)],W);g['fraction']=([limb(250*w,250*w+td*.92,C,0,td*.92,0)],250*w+td*.92)
    W=690*w;g['numero']=(g['N'][0]+mv([oval(0,0,250*w,260),oval(V*.72,T*.75,250*w-V*.72,260-T*.75,True)],W+V*.55,C-260)+[rect(W+V*.55,C-260-T*2.1,W+V*.55+250*w,C-260-T*1.2)],W+V*.55+250*w)
    W=400*w;g['litre']=([P(0,C*.17).l(T*.9,C*.11).c(W*.62,C*.42,W*.98,C*.66,W*.98,C*.86).c(W*.98,C*.96,W*.90,C+o,W*.76,C+o).c(W*.44,C+o,W*.22,C*.66,W*.22,C*.28).c(W*.22,C*.08,W*.34,-o,W*.54,-o).c(W*.74,-o,W*.90,C*.08,W,C*.18).l(W-T*.8,C*.24).c(W*.78,C*.14,W*.70,T*.95,W*.58,T*.95).c(W*.44,T*.95,W*.22+V*.9,C*.16,W*.22+V*.9,C*.30).c(W*.22+V*.9,C*.62,W*.62,C-T*.9,W*.74,C-T*.9).c(W*.80,C-T*.9,W*.98-V*.62,C*.90,W*.98-V*.62,C*.84).c(W*.98-V*.62,C*.68,W*.50,C*.44,0,C*.17)],W)
    c,W=g['e'];g['estimated']=(sc(c,1.06),W*1.06);W=560*w;g['emptyset']=(ring_(W/2,mc,W/2-6,mt)+[sg(20,mc-W*.44,W-20,mc+W*.44,mt*.9)],W);W=500*w;g['element_']=([P(W,mc+W*.46).l(W*.5,mc+W*.46).h(0,mc,.56,.56).v(W*.5,mc-W*.46,.56,.56).l(W,mc-W*.46,W,mc-W*.46+mt,W*.52,mc-W*.46+mt).h(mt*1.05,mc,.56,.56).v(W*.52,mc+W*.46-mt,.56,.56).l(W,mc+W*.46-mt),rect(mt*.5,mc-mt/2,W*.92,mc+mt/2)],W)
    R0=C*.52;cx=R0;cy=C/2;t=mt*.72;small=lambda n,k_,x,y:mv(sc(g[n][0],k_),x-g[n][1]*k_/2,y);g['copyright']=(ring_(cx,cy,R0,t)+small('C',.50,cx,cy-C*.25),2*R0);g['registered']=(ring_(cx,cy,R0,t)+small('R',.46,cx+6,cy-C*.23),2*R0)
    k_=.50;xT=g['T'][1]*k_;g['trademark']=(mv(sc(g['T'][0],k_),0,C*.5)+mv(sc(g['M'][0],k_),xT+V*.42,C*.5),xT+V*.42+g['M'][1]*k_)
    # arrows and keys
    aW=620*w;ar=g['arrowright'][0];hd=170*w;y=mc
    hl=lambda x,d,y=y:pg(x,y,x-d*(hd+mt*.2),y+hd+mt*.3,x-d*(hd-mt*.7),y+hd+mt*.9,x+d*mt*.9+0*x,y,x-d*(hd-mt*.7),y-hd-mt*.9,x-d*(hd+mt*.2),y-hd-mt*.3)
    W=aW*1.12;g['arrowboth']=([rect(mt*.7,y-mt/2,W-mt*.7,y+mt/2)]+[ar[1].moved(W-aW)]+mir([ar[1].moved(W-aW)],W),W);c=g['arrowboth'][0];g['arrowupdn']=(tr(c,lambda x,Y:(y-Y+hd+mt,x+y-W/2)),2*(hd+mt))
    for n,a in(('arrowne',45),('arrownw',135),('arrowsw',225),('arrowse',315)):g[n]=(mv(turn(ar,a,aW/2,y),-aW*.10),aW*.80)
    tb=ar+[rect(aW+mt*.3,y-hd-mt*.6,aW+mt*1.3,y+hd+mt*.6)];W=aW+mt*1.3;g['arrowtab']=(tb,W);g['arrowtabl']=(mir(tb,W),W);la=g['arrowleft'][0];g['arrowret']=(mv(la,0,-C*.16)+[rect(aW-mt*1.2,y-C*.16-mt/2,aW-mt*.2,C*.86)],aW-mt*.2)
    u=C*.50;s=C*.135;c0=C*.36;r=c0-s;m2=mt*.94;K34=K
    def loop(sx,sy):
        ro,ri=r+m2/2,r-m2/2;p=P(c0,s-m2/2).h(c0+ro,c0).v(c0,c0+ro).h(c0-ro,c0).l(c0-ri,c0).v(c0,c0+ri).h(c0+ri,c0).v(c0,s+m2/2);return tr([p],lambda x,y_:(u+sx*x,C*.5+sy*y_))[0]
    g['command']=([loop(a,b) for a in(-1,1) for b in(-1,1)]+[rect(u-c0-6,C*.5+z*s-m2/2,u+c0+6,C*.5+z*s+m2/2) for z in(-1,1)]+[rect(u+z*s-m2/2,C*.5-c0-6,u+z*s+m2/2,C*.5+c0+6) for z in(-1,1)],2*u)
    W=640*w;yt,yb=C*.80,C*.16;g['option']=([pg(0,yt-mt/2,0,yt+mt/2,W*.34,yt+mt/2,W*.70,yb+mt/2,W,yb+mt/2,W,yb-mt/2,W*.70-mt*.55,yb-mt/2,W*.34-mt*.55,yt-mt/2),rect(W*.60,yt-mt/2,W,yt+mt/2)],W)
    W=640*w;so=lambda y0,b:[pg(W/2,C+10,0,C*.46,W*.25,C*.46,W*.25,y0,W*.75,y0,W*.75,C*.46,W,C*.46),pg(W/2,C+10-mt*1.45,W-mt*2.3,C*.46+mt*.95,W*.75-mt*.95,C*.46+mt*.95,W*.75-mt*.95,y0+mt*.95,W*.25+mt*.95,y0+mt*.95,W*.25+mt*.95,C*.46+mt*.95,mt*2.3,C*.46+mt*.95,hole=True)];g['shift']=(so(C*.04,0),W);g['capslock']=(so(C*.22,0)+[pg(W*.25,-C*.02,W*.25,C*.02+mt,W*.75,C*.02+mt,W*.75,-C*.02)],W)
    W=470*w;g['control']=([pg(0,C*.42,W/2,C*.86,W,C*.42,W,C*.42-mt*1.35,W/2,C*.86-mt*1.35,0,C*.42-mt*1.35)],W)
    W=820*w;h=C*.64;y0=C*.18;xb=W*.28;bx=[pg(0,y0+h/2,xb,y0+h,W,y0+h,W,y0,xb,y0),pg(mt*1.35,y0+h/2,xb+mt*.42,y0+mt*.9,W-mt*.95,y0+mt*.9,W-mt*.95,y0+h-mt*.9,xb+mt*.42,y0+h-mt*.9,hole=True)];xm=W*.62;ym=y0+h/2;e=h*.19;bx+=[sg(xm-e,ym-e,xm+e,ym+e,mt*.9),sg(xm-e,ym+e,xm+e,ym-e,mt*.9)];g['delete']=(bx,W);g['deletefw']=(mir(bx,W),W)
    r=C*.40;W=2*r+60;cx=r+60;cy=C*.44;g['escape']=(ring_(cx,cy,r,mt*.9)+[pg(cx-r*1.0-60,cy+r*1.12,cx-r*.20-60,cy+r*1.12,cx-r*1.0-60,cy+r*.32),sg(cx-r*.75-30,cy+r*.86-30,cx+r*.14,cy-r*.10,mt*.9)],W);W=560*w;g['space_']=([rect(0,-110,W,-110+mt),rect(0,-110,mt,80),rect(W-mt,-110,W,80)],W)
    W=600*w;h=W*.84;yy=C*.46-h/2;t_=pg(0,yy,W/2,yy+h,W,yy);g['triup']=([t_],W);g['tridown']=(mv(flip([t_],0),0,2*yy+h),W);t2=pg(0,mc-W/2,0,mc+W/2,h,mc);g['triright']=([t2],h);g['trileft']=(mir([t2],h),h)
    W=600*w;g['check']=([pg(0,C*.40,mt*.95,C*.40+mt*.9,W*.36,C*.24+mt*.2,W-mt*.95,C*.90,W,C*.90-mt*.85,W*.36,C*.04)],W);W=500*w;g['cross_']=([sg(mt*.4,mc-W/2+mt*.4,W-mt*.4,mc+W/2-mt*.4,mt*1.1),sg(mt*.4,mc+W/2-mt*.4,W-mt*.4,mc-W/2+mt*.4,mt*1.1)],W)
    r=C*.36;g['circlefill']=([oval(0,mc-r,2*r,mc+r)],2*r);g['circle_']=(ring_(r,mc,r,mt),2*r);r=C*.33;g['squarefill']=([rect(0,mc-r,2*r,mc+r)],2*r);g['square_']=([rect(0,mc-r,2*r,mc+r),rect(mt,mc-r+mt,2*r-mt,mc+r-mt,True)],2*r);g['figuredash']=([rect(0,X*.47-T*.55,520*w,X*.47+T*.55)],520*w)
def sfv():return V*.42
def more2(g):  # living-language letters, turned letters, digraphs, stress marks and the signs a system uses
    ba=lambda x0,x1,y,T=T:P(x0,y-T*.45).l(x0,y+T*.45,x1,y+T*.55,x1,y-T*.35);cr=lambda n,x0,x1,y:(g[n][0]+[ba(x0*g[n][1],x1*g[n][1],y)],g[n][1]);sl_=lambda W,H:P(W*.10-6,-36).l(W*.90-td*1.0,H+40,W*.90+6,H+30,W*.10+td*1.0,-46)
    W=300*w;x=W*.50;h=V*.5;g['esh']=([P(x-h,60).l(x-h,A-150).v(W*.84,A+o,.60,.56).c(W*.90,A+o,W*.96,A+6,W,A-4).l(W-10,A-4-T*1.05).c(W*.72,A+o-T,x+h,A-T,x+h,A-190).l(x+h,20).v(W*.16,D,.60,.56).c(W*.10,D,W*.04,D+4,0,D+14).l(10,D+14+T*1.05).c(W*.28,D+T,x-h,D+10+T,x-h,60)],W)
    k=C-X;c,W=g['turnedm'];g['Turnedm']=(tr(c,lambda x,y:(x*1.18,y+k*(lambda t:t*t*(3-2*t))(max(0,min(1,y/X))))),W*1.18)
    g['jstroke']=(g['j'][0]+[ba(-V*1.0,V*2.0,X*.46)],g['j'][1]);g['Jstroke']=cr('J',.35,1.22,C*.46);g['Ystroke']=cr('Y',.10,.90,C*.27);g['ystroke']=cr('y',.14,.86,X*.34);g['Bstroke']=cr('B',-.14,.55,C*.24);g['bstroke']=(g['b'][0]+[ba(-V*.75,g['b'][1]*.52,A*.80)],g['b'][1]);g['Zstroke']=cr('Z',.14,.86,C*.47);g['zstroke']=cr('z',.12,.88,X*.47)
    for a,b,H in(('Cstroke','C',C),('cstroke','c',X),('Tstroke_','T',C),('tstroke_','t',X)):g[a]=(g[b][0]+[sl_(g[b][1],H)],g[b][1])
    for a,b in(('turneda','a'),('turnedh','h'),('turnedr','r'),('turnedt','t'),('turnedy','y'),('turnedw','w'),('turnedk','k')):c,W=g[b];g[a]=(rot(c,W,X),W)
    c,W=g['turnedh'];g['Turnedh']=(tr(c,lambda x,y:(x*1.16,y*C/A+(C-X*C/A)*max(0,min(1,(y+D*0-D)/(X-D))) if 0 else (y-(X-A))*C/A)),W*1.16)
    H=C;W=530*w;pe=pee_(W*.94,H,Vc,Tc,H*.44);g['Rsc_c']=([stem(0,0,H,V=Vc)]+pe+[P(W*.36,H*.44+Tc*.5).l(W*.36+Vc*1.0,H*.44+Tc*.6).c(W*.72,H*.28,W*.86,H*.10,W*1.05,0).l(W*1.05-Vc*1.55,0).c(W*cut_(.83,.64),H*.10,W*cut_(.69,.52),H*.28,W*.36,H*.44+Tc*.5)],W*1.02);g['Yr_']=g.pop('Rsc_c')
    gp=V*.55+q_room;cm_,cw=g['caroncomb'][:2]
    for a,b in(('D','Z'),('L','J'),('N','J')):
        for x,y,nm in((a,b,a+b),(a,b.lower(),a+b.lower()),(a.lower(),b.lower(),a.lower()+b.lower())):
            W0=g[x][1];d=W0+gp*(.72 if x=='L' else 1);c=g[x][0]+mv(g[y][0],d);W=d+g[y][1];g[nm+'_']=(c,W)
            if b=='Z':g[nm+'car_']=(c+mv(cm_,d+g[y][1]/2-cw/2,C-X if y=='Z' else 0),W)
    # stress, length, half rings, Greek number signs
    v1=V*.8;g['stress']=([rect(0,C-190,v1,C+20)],v1);g['stresslow']=([rect(0,D+20,v1,D+230)],v1);b=V*1.5;g['length_']=([pg(0,X,b,X,b/2,X-150),pg(0,0,b,0,b/2,150)],b)
    hr=[P(0,A).c(b*1.15,A,b*1.15,A-190,0,A-190).l(0,A-190+T*.9).c(b*.55,A-190+T*.9,b*.55,A-T*.9,0,A-T*.9)];g['halfringr']=(hr,b*.9);g['halfringl']=(mir(hr,b*.9),b*.9)
    c,W=g['prime'];g['primelow']=(mv(mir(flip(c,0),W),0,C-90),W);dc,dw=g['dieresis'][:2];tc_,tw=g['tonos'][:2];s_=max(0,(tw+T*1.1+20-(dw-4*dm))/2);g['dialytikatonos']=([dc[0].moved(0),dc[1].moved(s_*2)]+mv(tc_,s_+dw/2-tw/2,34),dw+s_*2)
    # doubled and combined punctuation
    def two_(a,b):W0=g[a][1];d=W0+V*.95+dm*.3;return g[a][0]+mv(g[b][0],d),d+g[b][1]
    g['exclamdbl']=two_('exclam','exclam');g['questiondbl']=two_('question','question');g['questionexclam']=two_('question','exclam');g['exclamquestion']=two_('exclam','question');g['twodot']=two_('period','period')
    g['parallel']=([rect(0,D,td*.95,A),rect(td*2.4,D,td*3.35,A)],td*3.35);mc=C*.46;mt=(T+V)*.42;W=250*w;g['bullettri']=([pg(0,mc-W/2,0,mc+W/2,W*.9,mc)],W*.9)
    # currencies and units
    c,W=g['C'];g['colonmon']=(c+[sg(W*.34,-70,W*.62,C+70,T*.85),sg(W*.54,-70,W*.82,C+70,T*.85)],W);c,W=g['sterling'];g['liramon']=(c+[rect(0,C*.42-T*.45,W*.70,C*.42+T*.45),rect(0,C*.56-T*.45,W*.70,C*.56+T*.45)] if 0 else c+[rect(0,C*.53-T*.42,W*.70,C*.53+T*.42)],W);c,W=g['m'];g['mill']=(c+[sg(W*.20,-90,W*.80,X+90,T*.85)],W)
    c,W=g['R'];d=W+V*.45;g['rupeemon']=(c+mv(g['s'][0],d),d+g['s'][1])
    for n,b in(('celsius','C'),('fahrenheit','F')):c,W=g['degree'];d=W+V*.75;g[n]=(c+mv(g[b][0],d),d+g[b][1])
    R0=C*.52;t=mt*.72;c=sc(g['P'][0],.50);g['published']=(ring_(R0,C/2,R0,t)+mv(c,R0-g['P'][1]*.23,C*.25),2*R0)
    # double, hooked and page arrows, eject, small squares
    aW=700*w;hd=190*w;y=mc;z=80*w;hl=pg(aW-hd-mt*.2,y+hd+mt*.3,aW-hd+mt*.7,y+hd+mt*.9,aW+mt*.55,y,aW-hd+mt*.7,y-hd-mt*.9,aW-hd-mt*.2,y-hd-mt*.3,aW-mt*.95,y);br=lambda x0,x1,yy:rect(x0,yy-mt*.45,x1,yy+mt*.45)
    g['dblright']=([hl]+[br(0,aW-z,y+s_*z) for s_ in(-1,1)],aW+mt*.5);W=aW+mt*.5;g['dblleft']=(mir(g['dblright'][0],W),W);W=aW*1.15;g['dblboth']=([hl.moved(W-aW)]+mir([hl.moved(W-aW)],W)+[br(z,W-z,y+s_*z) for s_ in(-1,1)],W)
    ar,W=g['arrowleft'][:2];r=C*.17;hk_=P(W-r,y+mt/2).l(W-r,y-mt/2).c(W+r*.55,y-mt/2,W+r*.55,y+2*r+mt/2,W-r,y+2*r+mt/2).l(W-r*1.7,y+2*r+mt/2,W-r*1.7,y+2*r-mt/2,W-r,y+2*r-mt/2).c(W-r*.05,y+2*r-mt/2,W-r*.05,y+mt/2,W-r,y+mt/2);u=[p.moved(0) for p in ar]+[hk_];g['undo']=(u,W+r*.2);g['redo']=(mir(u,W+r*.2),W+r*.2)
    c,W=g['arrowup'][:2];g['pageup']=(c+[rect(W/2-W*.30,C*.16,W/2+W*.30,C*.16+mt*.9),rect(W/2-W*.30,C*.32,W/2+W*.30,C*.32+mt*.9)],W);g['pagedown']=(flip(g['pageup'][0],C*.92),W)
    W=600*w;g['eject']=([pg(0,C*.30,W/2,C*.88,W,C*.30),rect(0,C*.06,W,C*.06+mt*1.1)],W);r=C*.18;g['smallsquare']=([rect(0,mc-r,2*r,mc+r)],2*r);g['smallsquareo']=([rect(0,mc-r,2*r,mc+r),rect(mt*.9,mc-r+mt*.9,2*r-mt*.9,mc+r-mt*.9,True)],2*r)
    W=560*w;z=W/2;g['diamond']=([pg(0,mc,z,mc+z,W,mc,z,mc-z)],W);e=mt*1.4;g['diamondo']=([pg(0,mc,z,mc+z,W,mc,z,mc-z),pg(e,mc,z,mc+z-e,W-e,mc,z,mc-z+e,hole=True)],W)
FIG='zero one two three four five six seven eight nine'.split()
MOD='a b c d e f g h i j k l m n o p r s t u v w x y z schwa eopen oopen istroke ubar eng gamma alpha glottal AE_ parenleft parenright plus minus equal'.split()
def minis(g,q):
    kv=min(1.5,1.40-.005*(q['V']-90));h=draw.make(dict(q,V=q['V']*kv,T=q['T']*min(1.75,max(1.2,1.5-.0075*(q['T']-66))),w=q['w']*1.05,fl=q['fl']*.8),mini=True);s=.60;up=C*(1-s)
    for n in MOD+FIG:
        if n in h:c,W=h[n];g[n+'.sup']=(mv(sc(c,s),0,up),W*s)
    for n in FIG:c,W=h[n];g[n+'.dn']=(sc(c,s),W*s)
    for n in FIG+['parenleft','parenright','plus','minus','equal']:c,W=h[n];g[n+'.sub']=(mv(sc(c,s),0,-C*.17),W*s)
    k_=draw.M;W=500*q['w'];V2,T2=q['V']*kv,q['T']*1.4;g['theta.sup']=(mv(sc([oval(0,-10,W,A),oval(V2,T2,W-V2,A-T2,True),rect(V2*.6,A*.5-T2*.48,W-V2*.6,A*.5+T2*.48)],s),0,up),W*s)
    for n,b in(('ordfeminine','a'),('ordmasculine','o')):c,W=h[b];g[n]=(mv(sc(c,s),0,C-X*s)+[rect(0,C-X*s-T*2.0,W*s,C-X*s-T*1.15)],W*s)
    fr,fw=g['fraction'];gap=V*.18
    for n,a,b in(('onehalf','one','two'),('onequarter','one','four'),('threequarters','three','four'),('onethird','one','three'),('twothirds','two','three'),('oneeighth','one','eight'),('threeeighths','three','eight'),('fiveeighths','five','eight'),('seveneighths','seven','eight')):
        ca,Wa=h[a];cb,Wb=h[b];x=Wa*s-fw*.30+gap;y=x+fw*.70+gap;g[n]=(mv(sc(ca,s),0,up)+mv(fr,x)+mv(sc(cb,s),y),y+Wb*s)
    MINI.clear();MINI.extend([n for n in g if n.endswith('.sup') or n.endswith('.sub')]+['ordfeminine','ordmasculine','onehalf','threequarters','onethird','fiveeighths'])
MINI=[]

def band(ps,t):return pg(*[z for p in ps for z in p],*[z for x,y in ps[::-1] for z in (x,y-t)])
def tight(g):
    TW=1.06*(V*.8+q_room*2);y=X+84;gp=V*.12+8;d=min(dm*.94,(TW-gp)/4);yc=y+d*.95+(dm-d)*.45-6
    lz=lambda x:P(x-d,yc).l(x-d*.09,yc+d*.98,x+d,yc+d*.09,x+d*.09,yc-d*.98)
    g['dieresisnarrowcomb']=([lz(d),lz(d*3+gp)],d*4+gp)
    for n in NARROW:
        if n!='dieresis':c,W=g[n+'comb'];k_=min(1,TW*(1.28 if n=='macron' else 1.5 if n in('breve','invbreve','tilde') else .97)/W);g[n+'narrowcomb']=(sc(c,1,k_),W*k_)
    up=lambda c,kx,ky:tr(c,lambda x,z:(x*kx,y+(z-y)*ky))
    for n,kx,ky in(('circumflex',.86,.78),('breve',.88,.78),('acute',.84,.84),('grave',.84,.84),('hookabove',.80,.80),('tilde',.90,.80)):c,W=g[n+'comb'];g[n+'vietcomb']=(up(c,kx,ky),W*kx)
CAPFIT='ring hookabove acute circumflex caron dotaccent dieresis commaturn'.split()
def capfit(g):  # lower marks for capitals and tall letters, so that they stay inside the line (968)
    for n in CAPFIT:
        c,W=g[n+'comb'];ys=[y for p in c for o in p.o for _,y in o[1:]];a,b=min(ys),max(ys)
        for s,up in(('cap',(C-X)*.80),('tall',A-X),('low',0)):
            k=min(1,max(.66,(963-up-a)/(b-a)));kx=1-(1-k)*.55;g[n+s+'comb']=(tr(c,lambda x,y:(x*kx,a+(y-a)*k)),W*kx)
NARROW='dieresis circumflex caron tilde macron breve invbreve doublegrave hungarumlaut acute grave'.split()
def acc(g):
    y=X+84;cw=V*1.1+200;t=T*.92;u=y+t*1.15+4;h=y+146
    g['macrongravecomb']=([band([(0,h),(cw*.52,h),(cw,u)],t*1.12)],cw);g['acutemacroncomb']=([band([(0,u),(cw*.48,h),(cw,h)],t*1.12)],cw);g['macronacutecomb']=([band([(0,u),(cw*.52,u),(cw,h)],t*1.12)],cw);g['gravemacroncomb']=([band([(0,h),(cw*.48,u),(cw,u)],t*1.12)],cw)
    c2=cw*1.2;g['graveacutegravecomb']=([band([(0,h),(c2*.34,u),(c2*.66,h),(c2,u)],t*1.3)],c2);g['acutegraveacutecomb']=([band([(0,u),(c2*.34,h),(c2*.66,u),(c2,h)],t*1.3)],c2)
    c,W=g['invbrevecomb'];g['invbrevebelowcomb']=(mv(c,0,-y-230),W);g['horncomb']=([p.moved(-(g['o'][1]-V*.10)+V*.4) for p in g['ohorn'][0][-1:]],V*.8)
    qy=C+6-dm*.2;g['commaturncomb']=(mv(g['quoteleft'][0],0,X+86-(qy-2.28*dm)),dm*2)
    for n,m in dict(acute='acute',grave='grave',dieresis='dieresis',macron='macron',cedilla='cedilla',circumflex='circumflex',caron='caron',breve='breve',dotaccent='dotaccent',ring='ring',ogonek='ogonek',tilde='tilde',hungarumlaut='hungarumlaut',tonos='tonos').items():g[n]=g[m+'comb']
H=lambda s:{k:int(v,16) for k,v in (x.split(':') for x in s.split())}
def two(s):  # Name:CAP,low
    o={}
    for x in s.split():
        n,c=x.split(':');a,b=(c.split(',')+[None])[:2];o[n]=int(a,16)
        if b:o[n[0].lower()+n[1:]]=int(b,16)
    return o
UNI={**two('Be_:411,431 Ge_:413,433 De_:414,434 Zhe_:416,436 Ze_:417,437 I_:418,438 El_:41b,43b Pe_:41f,43f Ef_:424,444 Tse_:426,446 Che_:427,447 Sha_:428,448 Shcha_:429,449 Hard_:42a,44a Yery_:42b,44b Soft_:42c,44c E_c:42d,44d Yu_:42e,44e Ya_:42f,44f Ie_u:404,454 Dje_:402,452 Tshe_:40b,45b Lje_:409,459 Nje_:40a,45a Dzhe_:40f,45f Yat_:462,463 Gheup_:490,491 Ghebar_:492,493 Ghehook_:494,495 Zhedesc_:496,497 Zedesc_:498,499 Kadesc_:49a,49b Kavert_:49c,49d Kabar_:49e,49f Kabash_:4a0,4a1 Endesc_:4a2,4a3 Enghe_:4a4,4a5 Pehookm_:4a6,4a7 Haabk_:4a8,4a9 Esdesc_:4aa,4ab Tedesc_:4ac,4ad Uebar_:4b0,4b1 Hadesc_:4b2,4b3 Tetse_:4b4,4b5 Chedesc_:4b6,4b7 Chevert_:4b8,4b9 Cheabk_:4bc,4bd Cheabkd_:4be,4bf Kahook_:4c3,4c4 Eltail_:4c5,4c6 Enhook_:4c7,4c8 Entail_:4c9,4ca Chedescl_:4cb,4cc Emtail_:4cd,4ce Ghedesc_:4f6,4f7 Elhook_:512,513 Pehook_:524,525 Ghebarhook_:4fa,4fb Habar_:4fe,4ff Hahook_:4fc,4fd Enhookl_:528,529 Semisoft_:48c,48d Ertick_:48e,48f'),
 **H('U_c:423 ve_:432 ka_:43a em_:43c en_:43d te_:442 ue_:4af Shha_:4ba palo_:4cf Dekomi_:500 Obar_:4e8 obar:4e9'),
 **H('Delta_:394 Theta_:398 Lambda_:39b Xi_:39e Sigma_:3a3 Psi_:3a8 Omega_:3a9 alpha_:3b1 beta_:3b2 gamma_:3b3 delta_:3b4 zeta_:3b6 eta_:3b7 theta_:3b8 lambda_:3bb mu_:3bc xi_:3be pi_:3c0 rho_:3c1 sigmaf_:3c2 sigma_:3c3 tau_:3c4 upsilon_:3c5 chi_:3c7 psi_:3c8 omega_:3c9 tonos:384 psilicomb:313 dasiacomb:314 perispomenicomb:342 ypogcomb:345 commaturncomb:312 macrongravecomb:1dc6 acutemacroncomb:1dc7 macronacutecomb:1dc4 gravemacroncomb:1dc5 graveacutegravecomb:1dc8 acutegraveacutecomb:1dc9 invbrevebelowcomb:32f horncomb:31b'),
 **H('eth:f0 ezh:292 Ezh:1b7 lambdabar:19b hhook:266 Hhook:a7aa lbelt:26c Lbelt:a7ad ghook_:260 Ghook_:193 gstroke:1e5 Gstroke:1e4 whook:2c73 Whook:2c72 glottalrev:295 Rsc:280 Isc:26a Ismcap:a7ae Rstroke:24c rstroke:24d Astroke:23a astroke:2c65 Estroke:246 estroke:247 lbar:19a Lbar:23d click1:1c0 click2:1c1 click3:1c2 phook:1a5 Phook:1a4 chook:188 Chook:187 thook:1ad Thook:1ac ldot:140 Ldot:13f napos:149 longs:17f germandblsC:1e9e ij:133 IJ:132 ohorn:1a1 Ohorn:1a0 uhorn:1b0 Uhorn:1af turnedm:26f gscript:261 turnedv:28c macronbelowcomb:331 tildebelowcomb:330 circumflexbelowcomb:32d hookabovecomb:309 doublegravecomb:30f invbrevecomb:311 dieresisbelowcomb:324 ringbelowcomb:325 brevebelowcomb:32e invbrevedblcomb:361'),
 **H('esh:283 Turnedm:19c jstroke:249 Jstroke:248 Ystroke:24e ystroke:24f Bstroke:243 bstroke:180 Zstroke:1b5 zstroke:1b6 Cstroke:23b cstroke:23c Tstroke_:23e tstroke_:2c66 Turnedh:a78d Yr_:1a6 turneda:250 turnedh:265 turnedr:279 turnedt:287 turnedy:28e turnedw:28d turnedk:29e DZ_:1f1 Dz_:1f2 dz_:1f3 DZcar_:1c4 Dzcar_:1c5 dzcar_:1c6 LJ_:1c7 Lj_:1c8 lj_:1c9 NJ_:1ca Nj_:1cb nj_:1cc stress:2c8 stresslow:2cc length_:2d0 halfringr:2be halfringl:2bf primelow:375 dialytikatonos:385 exclamdbl:203c questiondbl:2047 questionexclam:2048 exclamquestion:2049 twodot:2025 parallel:2016 bullettri:2023 colonmon:20a1 liramon:20a4 mill:20a5 rupeemon:20a8 celsius:2103 fahrenheit:2109 published:2117 dblright:21d2 dblleft:21d0 dblboth:21d4 undo:21a9 redo:21aa pageup:21de pagedown:21df eject:23cf smallsquare:25aa smallsquareo:25ab diamond:25c6 diamondo:25c7'),
 **H('dcaron_:10f tcaron_:165 lcaron_:13e Lcaron_:13d'),
 **H('acute:b4 grave:60 dieresis:a8 macron:af cedilla:b8 circumflex:2c6 caron:2c7 breve:2d8 dotaccent:2d9 ring:2da ogonek:2db tilde:2dc hungarumlaut:2dd'),
 **H('backslash:5c asciicircum:5e braceleft:7b braceright:7d section:a7 paragraph:b6 brokenbar:a6 copyright:a9 registered:ae logicalnot:ac plusminus:b1 divide:f7 cent:a2 sterling:a3 currency:a4 yen:a5 Bitcoin:20bf naira:20a6 cedi:20b5 rupee:20b9 ruble:20bd lira:20ba hryvnia:20b4 won:20a9 shekel:20aa dong:20ab kip:20ad tugrik:20ae peso:20b1 guarani:20b2 tenge:20b8 manat:20bc lari:20be franc:20a3 trademark:2122 numero:2116 litre:2113 estimated:212e perthousand:2030 dagger:2020 daggerdbl:2021 quotesinglbase:201a quotedblbase:201e prime:2032 primedbl:2033 infinity:221e approxequal:2248 notequal:2260 lessequal:2264 greaterequal:2265 radical:221a partialdiff:2202 integral:222b increment_:2206 product_:220f summation_:2211 lozenge:25ca fraction:2044 arrowboth:2194 arrowupdn:2195 arrowne:2197 arrownw:2196 arrowse:2198 arrowsw:2199 arrowtab:21e5 arrowtabl:21e4 arrowret:21b5 command:2318 option:2325 shift:21e7 capslock:21ea control:2303 delete:232b deletefw:2326 escape:238b space_:2423 triup:25b2 tridown:25bc triright:25b6 trileft:25c0 check:2713 cross_:2715 circlefill:25cf circle_:25cb squarefill:25a0 square_:25a1 emptyset:2205 element_:2208 figuredash:2012'),
 **H('ordfeminine:aa ordmasculine:ba onehalf:bd onequarter:bc threequarters:be onethird:2153 twothirds:2154 oneeighth:215b threeeighths:215c fiveeighths:215d seveneighths:215e zero.sup:2070 one.sup:b9 two.sup:b2 three.sup:b3 four.sup:2074 five.sup:2075 six.sup:2076 seven.sup:2077 eight.sup:2078 nine.sup:2079 plus.sup:207a minus.sup:207b equal.sup:207c parenleft.sup:207d parenright.sup:207e plus.sub:208a minus.sub:208b equal.sub:208c parenleft.sub:208d parenright.sub:208e theta.sup:1dbf'),
 **{f+'.sub':0x2080+i for i,f in enumerate(FIG)},
 **{n+'.sup':ord(c) for n,c in zip('a b c d e f g h i j k l m n o p r s t u v w x y z schwa eopen oopen istroke ubar eng gamma alpha glottal'.split(),'ᵃᵇᶜᵈᵉᶠᵍʰⁱʲᵏˡᵐⁿᵒᵖʳˢᵗᵘᵛʷˣʸᶻᵊᵋᵓᶤᶶᵑˠᵅˀ')}}
def al(s):return {int(c,16):n for n,cs in (x.split(':') for x in s.split()) for c in cs.split(',')}
ALIAS=al('A:410,391 B:412,392 E:415,395 K:41a,39a M:41c,39c H:41d,397 O:41e,39f P:420,3a1 C:421 T:422,3a4 X:425,3a7 S:405 I:406,399,4c0 J:408,37f Y:4ae,3a5 Z:396 N:39d V:474 W:51c Q:51a a:430 e:435 o:43e,3bf p:440 c:441 y:443 x:445 s:455 i:456 j:458,3f3 h:4bb v:475,3bd w:51d q:51b d:501 AE:4d4 ae:4d5 Schwa:4d8 schwa:4d9 Ezh:4e0 ezh:4e1 Obar_:472,19f obar:473,275 Eopen:510 eopen:511,3b5 iota:3b9 ka_:138,3ba Ge_:393 Pe_:3a0 Ef_:3a6 ef_:3c6,278 Lambda_:245 Omega_:2126 mu_:b5 hyphen:ad fraction:2215 periodcentered:2219,387 semicolon:37e emdash:2015 exclam:1c3 quoteleft:2bb prime:2b9 arrowret:23ce,21b2 Sigma_:1a9 K:212a prime:374 colon:2236 triright:25ba trileft:25c4 check:2714 cross_:2717 tonos:1ffd dasiacomb:485')
DROP=set('Ka_ Ue_ Gamma_ Pi_ Phi_ Em_ En_ Te_ kappa_ phi_ epsilon_ iota_ nu_ omicron_ Saltillo_'.split())
UPR=set('GRK CYR CYX'.split())
TURN='Yr_ turneda turnedh turnedr turnedt turnedy turnedw turnedk esh Turnedm jstroke Jstroke'.split()
G_=set('Delta_ Theta_ Lambda_ Xi_ Sigma_ Psi_ Omega_ alpha_ beta_ gamma_ delta_ zeta_ eta_ theta_ lambda_ mu_ xi_ pi_ rho_ sigmaf_ sigma_ tau_ upsilon_ chi_ psi_ omega_'.split())
GS=set('A B E K M H O P T X I Y Z N o v eopen iota ka_ Ge_ Pe_ Ef_ ef_'.split())
CS=set('A B E K M H O P C T X S I J Y a e o p c y x s i j h AE ae Schwa schwa Ezh ezh Obar_ obar Eopen eopen q w Q W d'.split())
C_=[n for n in CYR+CYX if n not in DROP and n not in('Kabar_','kabar_','Haabk_','haabk_','Cheabk_','cheabk_','Cheabkd_','cheabkd_','Pehookm_','pehookm_','Emtail_','emtail_')]
LX='eth ezh Ezh Whook whook turnedv Astroke Lbar ohorn uhorn Ohorn Uhorn germandblsC gstroke Gstroke phook Phook Thook thook'.split()
TALLX=set('be_ delta_ beta_ theta_ lambda_ zeta_ xi_ hhook lbelt thook phook ghook_ eth ldot lbar psi_ ef_ yat_ dje_ tshe_ lambdabar palo_ glottalrev longs'.split())
