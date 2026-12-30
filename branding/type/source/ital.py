# Italic forms: single-storey a and g, exit strokes on a d h i m n u; the slant itself is applied in make.py
from kit import *
SL=math.tan(math.radians(9.5))
def ital(g,L):
    L={k_:v_ for k_,v_ in L.items() if k_ not in('ital','la','tr','g','q')};globals().update(L);H=X+4
    ex=lambda x,Ht=H,top=None:P(x-wf*.8,Ht-sl).l(x+V,Ht).c(x+V-f*.4,Ht*.72,x+V,Ht*.5,x+V,X*.28).v(x+V+44,T*1.08,.62,.60).c(x+V+60,T*1.08,x+V+74,T*1.08+4,x+V+88,T*1.08+20).l(x+V+99,T*.60).c(x+V+72,2,x+V+54,-o,x+V+28,-o).h(x,X*.25,.60,.58).c(x,Ht*.45,x+f*.4,Ht*.72,x-wf*.8,Ht-sl)
    def lg(W,x0,xm,xi):return P(x0,X*.66).v(xm,X+o,.62,.60).h(W,X*.56,.58,k).l(W,X*.30).v(W+44,T*1.08,.62,.60).c(W+60,T*1.08,W+74,T*1.08+4,W+88,T*1.08+20).l(W+99,T*.60).c(W+72,2,W+54,-o,W+28,-o).h(W-V,X*.25,.60,.58).l(W-V,X*.56).v(xi,X-T*1.18,.60,.52).h(x0,X*.56,.60,.60)
    W=482*w;g['n']=([head(0,H),lg(W,V*.55,W*.61,W*.525)],W);g['h']=([head(0,A),lg(W,V*.55,W*.61,W*.525)],W)
    c,Wm=g['m'];W2=Wm*.965;m=(W2+V)/2;g['m']=([head(0,H),leg(m,V*.55,m*.62,m*.54),lg(W2-m+V,V*.55,(W2-m+V)*.62,(W2-m+V)*.54).moved(m-V)],W2)
    W=494*w;ub=g['u'][0][0];s_=W/(506*w);g['u']=(tr([ub],lambda x,y:(x*s_,y))+[ex(W-V)],W)
    W=520*w;B=g['d'][0][1:];g['a']=(B+[ex(W-V)],W);g['d']=(B+[ex(W-V,A)],W)
    g['idotless']=([ex(0)],V);g['i']=([ex(0),dia(V*.46,yd)],V)
    gt=P(W-V,H).l(W,H).c(W,X*.4,W,X*.2,W,-20).v(W*.50,D,.62,.55).c(W*.36,D,W*.22,D+T*.3,W*.12,D+T*.8).l(W*.15,D+T*.8+V*.85).c(W*.26,D+T*1.3,W*.36,D+T*1.05,W*.46,D+T*1.05).h(W-V,0,.5,.5).c(W-V,X*.2,W-V,X*.4,W-V,H);g['g']=(B+[gt],W)
    g['alpha']=(la(W*1.02,V,T),W*1.02)
    ew=488*w;g['ae']=(B+[stem(W-V,T*.9,H,tl=0,tr=0,bl=0,br=0)]+[p.moved(W-V) for p in g['e'][0]],W-V+ew)
    hW=482*w;g['hbar']=(g['h'][0]+[P(-V*.62,A*.80-T*.45).l(-V*.62,A*.80+T*.45,hW*.56,A*.80+T*.5,hW*.56,A*.80-T*.4)],hW)
    dW=W;g['dcroat']=(g['d'][0]+[P(dW-V-dW*.42,A*.80-T*.45).l(dW-V-dW*.42,A*.80+T*.45,dW+V*.55,A*.80+T*.5,dW+V*.55,A*.80-T*.4)],dW)
    g['istroke']=(g['i'][0]+cross('i',V,X*.46,ex=1.0),V);g['ubar']=(g['u'][0]+cross('u',494*w,X*.46),494*w);g['istroke.dl']=(g['idotless'][0]+cross('i',V,X*.46,ex=1.0),V)
    for n,b,x in(('dcaron_','d',W+V*.46),('lcaron_','l',V*1.46)):g[n]=(g[b][0]+[g[n][0][-1].moved(0) if n[0]=='l' else g[n][0][-1].moved(W-520*w)],g[b][1])
def la(W,V,T):  # looped alpha: stays apart from the single-storey a (Fe'fe' and others use both letters)
    X=globals()['X'];o=10;x=W*.42
    return [P(x,X+o).h(0,X*.49,.56,.56).v(x,-o,.56,.56).l(x,T).h(V*1.05,X*.50,.55,.55).v(x,X-T,.55,.55),
        P(x-6,-o).c(W*.68,-o,W*.90,X*.42,W+10,X).l(W+10-td*1.05,X).c(W*.80,X*.46,W*.64,T,x-6,T),
        P(x-6,X+o).c(W*.70,X+o,W*.84,X*.50,W+34,0).l(W+34-V*1.12,0).c(W*.70,X*.42,W*.60,X-T,x-6,X-T)]
def tr(cs,fn):
    out=[]
    for p in cs:
        n=P(0,0,p.hole);n.o=[(op[0],*[fn(x,y) for x,y in op[1:]]) for op in p.o];out.append(n)
    return out
