"""Grassfield Mono: every sign in a cell 600 units wide. The Latin, Greek and Cyrillic come from the same drawing as Grassfield Sans, asked for at the
width that fills the cell; signs with three stems use a lighter stem; i j l r f t I 1 0 are drawn for the cell.   python mono.py   (IT=1 for the italic)"""
import os;os.environ['MONO']='1'
import os,sys,math,time,pickle,hashlib,numpy as np
from multiprocessing import Pool
import make,draw,ext
from make import *
CELL=600
def lin(a,b,t):return {k:a[k]+(b[k]-a[k])*t for k in a}
B=draw.B4;BASE={'m4':{**B['t4'],'V':84,'T':70},'m1':{**draw.M['t1']},'m8':{**lin(B['t4'],B['t7'],1.3333),'V':140,'T':98}}
for v in BASE.values():v.update(room=62,tx=1);v.update({k:round(v[k]) for k in('X','C','A','D','sp')})
RED={'m1':(1,1),'m4':(.86,.94),'m8':(.70,.82)}  # stems and thin strokes of m, w, M, W, ж…
KS_=['m4','m1','m8'];make.KS=KS_;make.LOC={'m4':(400,13),'m1':(100,13),'m8':(800,13)};make.PRE='ni' if IT else 'n'
GRID=[.52,.60,.68,.76,.84,.92,1.0,1.08,1.16,1.24,1.32]
def one(a):
    k,r,w=a;q=dict(BASE[k]);q['w']=w
    if r:q['V']*=RED[k][0];q['T']*=RED[k][1]
    draw.M['tmp']=q;m=master('tmp')[1];return (k,r,w),{n:([p for p in v[0]],*map(float,v[1:])) for n,v in m.items()}
def lerp(c0,c1,t):
    out=[]
    for p,q in zip(c0,c1):
        n=P(0,0,p.hole);n.o=[(a[0],*[(x0+(x1-x0)*t,y0+(y1-y0)*t) for (x0,y0),(x1,y1) in zip(a[1:],b[1:])]) for a,b in zip(p.o,q.o)];out.append(n)
    return out
def ext_(cs):
    z=[a for p in cs for a in flat(p,16)];return min(a[0] for a in z),max(a[0] for a in z),min(a[1] for a in z),max(a[1] for a in z)
tr=lambda cs,f:draw.tr(cs,f)
def slab(x0,x1,y0,T,up,e):  # foot (up=1) or head (up=-1) with flared ends
    a=(x1-x0)*.34;return P(x0,y0).l(x0,y0+up*(T+e)).c(x0+a,y0+up*T,x1-a,y0+up*T,x1,y0+up*(T+e)).l(x1,y0)
def special(q,g):
    V,T,X,C,A,D=(q[k] for k in'VTXCAD');o=10;f=V*q['fl'];e=T*.16;Vc=V*1.08;Tc=T*1.05;S={};sl=20
    dm=max(p[0] for p in g['i'][0][1].pts())-min(p[0] for p in g['i'][0][1].pts());dm/=2;yd=X+max(152,dm+72);dia=lambda x,y,s=1:P(x-dm*s,y).l(x-6*s,y+dm*.98*s,x+dm*s,y+6*s,x+6*s,y-dm*.98*s)
    st=lambda x,y0,y1,V=V,b=f:P(x-b,y0).c(x,y0+.25*(y1-y0),x,y1-.2*(y1-y0),x,y1).l(x+V,y1).c(x+V,y1-.2*(y1-y0),x+V,y0+.25*(y1-y0),x+V+b,y0)
    flag=lambda x0,x1,y,T=T:P(x0,y-T-e-sl*.3).l(x0,y-sl*.3).c(x0+(x1-x0)*.4,y,x1-60,y+4,x1,y+4).l(x1,y-T).c(x1-60,y-T,x0+(x1-x0)*.4,y-T,x0,y-T-e-sl*.3)
    xs=304-V*.5;S['idotless']=[st(xs,0,X,b=0),flag(106,xs+V,X),slab(66,548,0,T,1,e)];S['i']=S['idotless']+[dia(xs+V*.42,yd)]
    xl=270-V*.55
    S['l']=[P(xl,A-T*.5).l(xl+V,A+4).l(xl+V,X*.30).v(xl+V+118,T*1.04,.62,.60).c(xl+V+164,T*1.04,500,T*1.04+6,538,T*1.04+26).l(550,T*.5).c(500,-2,xl+V+130,-o,xl+V+86,-o).h(xl,X*.27,.60,.58).l(xl,A-T*.5),flag(88,xl+V,A)]
    xj=356-V*.5;j_=[P(xj,X-T*.5).l(xj+V,X+4).l(xj+V,-14).v(xj-V*.20-96,D-4,.60,.56).c(xj-V*.2-150,D-4,xj-V*.2-190,D+4,104,D+22).l(118,D+22+T*1.0).c(160,D+T*1.02+8,xj-V*.2-120,D+T*1.0,xj-V*.2-76,D+T*1.0).h(xj,-8,.58,.58).l(xj,X-T*.5),flag(120,xj+V,X)]
    S['jdotless']=j_;S['j']=j_+[dia(xj+V*.42,yd)]
    xr=176-V*.12;W=548-xr;S['r']=[st(xr,0,X,b=0),flag(72,xr+V,X),slab(62,408,0,T,1,e),P(xr+V*.55,X*.66).c(xr+V*1.0,X*.88,xr+W*.52,X+o+2,xr+W*.76,X+o+2).c(xr+W*.88,X+o+2,xr+W*.95,X+3,xr+W,X-8).l(xr+W-26,X-T*1.05-V*.18).c(xr+W*.86,X-T*.98,xr+W*.78,X-T*.94,xr+W*.70,X-T*.94).c(xr+W*.48,X-T*.94,xr+V*1.02,X*.66,xr+V*.55,X*.46)]
    xf=232-V*.30;S['f']=[P(xf-f,0).c(xf,X*.22,xf,X*.45,xf,A-206).v(xf+V+150,A+o,.64,.60).c(xf+V+200,A+o,520,A+2,546,A-14).l(524,A-T*1.02-V*.16).c(490,A-T*.96,xf+V+176,A-T*.98,xf+V+138,A-T*.98).h(xf+V,A-236,.60,.60).c(xf+V,X*.45,xf+V,X*.22,xf+V+f,0),P(74,X-T).l(74,X).l(500,X).l(500,X-T)]
    xt=216-V*.36;S['t']=[P(xt,X-T*.5).l(xt,X+128).l(xt+V,X+152).l(xt+V,X*.32).v(xt+V+136,T*1.06,.62,.60).c(xt+V+190,T*1.06,490,T*1.06+10,530,X*.05+T).l(544,X*.05+T*.35).c(500,2,xt+V+160,-o,xt+V+100,-o).h(xt,X*.28,.60,.58).l(xt,X-T*.5),P(66,X-T).l(66,X).l(516,X).l(516,X-T)]
    xi=300-Vc*.5;S['I']=[P(xi,0).l(xi,C,xi+Vc,C,xi+Vc,0),slab(84,516,C,Tc,-1,e),slab(84,516,0,Tc,1,e)]
    x1=312-Vc*.5;sx=(C*.20)/(x1+Vc*.25-96);S['one']=[P(x1,0).l(x1,C-Tc*1.55-(96+0)*0-V*.1).l(96,C*.80-Tc*1.2).l(96,C*.80).l(x1+Vc*.25,C).l(x1+Vc,C).l(x1+Vc,0),slab(76,552,0,Tc,1,e)]
    return S,dia
COVER='zero'
THREE={**dict.fromkeys("m turnedm Turnedm sha_ Sha_ shcha_ Shcha_ yu_ Yu_ yery_ Yery_ omega_ psi_ Psi_ oe OE ae AE lje_ Lje_ nje_ Nje_ percent permille at zhe_ Zhe_ em_".split(),1),**dict.fromkeys('perthousand numero onehalf onequarter threequarters onethird twothirds oneeighth threeeighths fiveeighths seveneighths'.split(),1.7),**dict.fromkeys("M W w ef_ Ef_ phi phi_ Phi_ zhedesc_ Zhedesc_ whook Whook ampersand tetse_ Tetse_ pehookm_ Pehookm_".split(),.8)}
WX={'section':.92,'currency':1.0}
def width(G,n):  # the value of w that fills the cell
    ws=[w for w in GRID if w in G and n in G[w]];a=[G[w][n][1] for w in ws]
    if max(a)-min(a)<4:return None
    return ws[0]-(a[0]-CELL)/((a[1]-a[0])/(ws[1]-ws[0])) if a[0]>CELL else float(np.interp(CELL,a,ws))
def at_(G,n,w):  # the sign at any width
    ws=[x for x in GRID if x in G];w=min(max(w,ws[0]),ws[-1]);i=min(max(int(np.searchsorted(ws,w))-1,0),len(ws)-2);z=(w-ws[i])/(ws[i+1]-ws[i]);a,b=G[ws[i]][n],G[ws[i+1]][n];return (lerp(a[0],b[0],z),*[a[j]+(b[j]-a[j])*z for j in(1,2,3)])
def solve(n,R0,R1,k):
    """the sign with its advance brought to the cell, stems lighter when the letter has three of them or is crowded"""
    w0=width(R0,n)
    if w0 is None:return R0[1.0][n],None
    b=max(THREE.get(n,0),min(1,max(0,(.70-w0)/.12)));lo,hi=.40,1.32
    w0=min(w0,WX.get(n,1.24))
    if b<=0:return at_(R0,n,w0),w0
    f=lambda w:(lambda a,c:(lerp(a[0],c[0],b),*[a[j]+(c[j]-a[j])*b for j in(1,2,3)]))(at_(R0,n,min(w,1.0)),at_(R1,n,min(w,1.0)))
    for _ in range(12):
        w=(lo+hi)/2;lo,hi=(w,hi) if f(w)[1]<CELL else (lo,w)
    return f(lo),lo
def cellm(k,RR):
    R0=RR[k,0];R1=RR[k,1];q=BASE[k];S,dia=special(q,R0[1.0]);out={};Rf=RR['m4',0]
    for n in R0[1.0]:
        base=n.rsplit('.',1)[0]
        if n.endswith('comb'):out[n]=R0[1.0][n];continue
        if n in S:cs=S[n];out[n]=(cs,CELL,0,CELL);continue
        w4=width(Rf,n);small=n.endswith(('.sup','.sub','.dn','.num'))
        if small or w4 is None:v=R0[1.0][n];cs,adv,W=v[0],v[1],v[3]
        else:
            v,w=solve(n,R0,R1,k);cs,adv,W=v[0],v[1],v[3]
        x0,x1,y0,y1=ext_(cs);iw=x1-x0;lim=CELL-2*max(14,q['room']*.42);lim-=14*(base in('ya_','Ya_','R','ka_','Ka_','K'))
        if n in STRAIGHT and iw>lim*.94:
            s=lim*.94/iw;ym=q['C']/2 if y0>-60 else (y0+y1)/2;cs=tr(cs,lambda x,y:(x*s,ym+(y-ym)*s))
        elif iw>lim:s=lim/iw;cs=tr(cs,lambda x,y:(x*s,y))
        if adv>CELL+1 or adv<CELL-1 or iw>lim or n in STRAIGHT:x0,x1,*_=ext_(cs);dx=(CELL-x0-x1)/2;off=None
        else:dx=0
        cs=tr(cs,lambda x,y:(x+dx,y));out[n]=(cs,CELL,0,CELL)
    z=out['zero'][0];out['zero']=(z+[dia(300,q['C']/2-3,.98)],CELL,0,CELL)
    T=q['T'];C=q['C'];mc=C/2
    out['underscore']=([rect(0,-110,CELL,-110+T)],CELL,0,CELL);y=out['endash'][0][0].pts();h0,h1=min(p[1] for p in y),max(p[1] for p in y);out['endash']=([rect(56,h0,544,h1)],CELL,0,CELL);out['emdash']=([rect(0,h0,CELL,h1)],CELL,0,CELL)
    e=out['ellipsis'][0];out['ellipsis']=([tr([p],lambda x,y:(x-(ext_([p])[0]+ext_([p])[1])/2+c,y))[0] for p,c in zip(e,(104,300,496))],CELL,0,CELL)
    for n,b,f in(('lslash','l',-26),('tbar','t',0),('istroke','i',0),('istroke.dl','idotless',0)):
        if n in R0[1.0]:
            add=R0[1.0][n][0][len(R0[1.0][b][0]):];x0,x1,*_=ext_(add);sx=S[b][0].pts();xm=270 if b=='l' else 300 if b[0]=='i' else 216+f;s=1.35 if b[0]=='i' else 1.15;out[n]=(S[b]+tr(add,lambda x,y:((x-(x0+x1)/2)*s+xm,y)),CELL,0,CELL)
    for n,b,xr in(('lcaron_','l',270+q['V']*.45+44),('tcaron_','t',216+q['V']*.64+62)):
        add=R0[1.0][n][0][-1:];x0,x1,*_=ext_(add);out[n]=(tr(S[b],lambda x,y:(x-(16 if b=='l' else 0),y))+tr(add,lambda x,y:(x-x0+xr-(16 if b=='l' else 0),y)),CELL,0,CELL)
    return out
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'box.py')).read())
def quads(ms):
    Q={k:{} for k in KS_}
    for n in ms['m4']:
        sets=[[p.oriented() for p in ms[k][n][0]] for k in KS_]
        for k in KS_:Q[k][n]=[]
        for cs in zip(*sets):
            res=[[] for _ in KS_];last=[None]*3
            if len({tuple(o[0] for o in c) for c in cs})>1:raise SystemExit('structure '+n)
            for j,ops in enumerate(zip(*cs)):
                t=ops[0][0]
                if t=='M':[r.append(('moveTo',[o[1]])) for r,o in zip(res,ops)]
                elif t=='L':
                    if j==len(cs[0])-1 and all(math.dist(o[1],c[0][1])<.01 for o,c in zip(ops,cs)):pass
                    else:[r.append(('lineTo',[o[1]])) for r,o in zip(res,ops)]
                else:
                    z=curves_to_quadratic([[l,*o[1:]] for l,o in zip(last,ops)],[.5]*3);[r.append(('qCurveTo',w[1:])) for r,w in zip(res,z)]
                last=[o[-1] for o in ops]
            for k,r in zip(KS_,res):Q[k][n].append(r+[('closePath',[])])
    return Q
ZW=set(ZERO)
def records(k,m,Q,todo):
    draw.M[k]=BASE[k];make.NB=set();R,anc,var,let=plan(k,m,Q,todo,CELL)
    for n in list(R):
        if n.endswith('.tf') or n.startswith('uniFB0') or n.startswith('uni') and any(p[0].endswith(('narrowcomb',)) for p in R[n]['pc']):del R[n]
    for n,v in R.items():
        if n.endswith('comb') or n=='zerowidth':v['adv']=0;continue
        v['adv']=CELL
        if len(v['pc'])>1:
            e=[(x+dx) for s,dx,_ in v['pc'] for sq in Q[s] for op in sq for x,_y in op[1]];lo,hi=min(e),max(e)
            if lo<-4 or hi>CELL+4:
                s=min(1,(CELL-24)/(hi-lo));c=(lo+hi)/2;Q[n]=[[(op[0],[((x+dx-c)*s+300,y+dy) for x,y in op[1]]) for op in sq] for t,dx,dy in v['pc'] for sq in Q[t]];v['pc']=[(n,0,0)]
    for cp,shape in BOX.items():n='uni%04X'%cp;Q[n]=shape(BASE[k]);R[n]=dict(pc=[(n,0,0)],adv=CELL,un=[cp])
    let=[n for n in let if n in R];return R,anc,var,let,Q
def feats(R,m,anc,let,q):
    s=fea_subs(R,m);a=s.index('feature calt');b=s.index('feature case');s=s[:a]+s[b:];s=re.sub(r'feature tnum.*?tnum;\n','',s,flags=re.S);s=re.sub(r'@TF=.*?;\n','',s).replace('@N=[@FI @TF];\n','')
    s=re.sub(r'  lookup NW \{.*?\} NW;\n','',s,flags=re.S);s=re.sub(r'@NB=.*?;\n|@WD=.*?;\n|lookup NARROW .*?NARROW;\n|@CO=.*?;\n|@AL=.*?;\n|lookup TIME .*?TIME;\n','',s)
    top=[n for n in m if n.endswith('comb') and n not in LOW and n in R];lw=[n for n in LOW if n in m]
    s+=''.join(f'markClass {n} <anchor {anc[n][0]} 0> @TOP;\n' for n in top)+''.join(f'markClass {n} <anchor {anc[n][0]} 0> @BOT;\n' for n in lw)
    s+='feature mark {\n'+''.join(f'pos base {n} <anchor {round(anc[n][0]+anc[n][1]*SL)} {anc[n][1]}> mark @TOP <anchor {anc[n][0]} 0> mark @BOT;\n' for n in let)+'} mark;\n'
    return s+'feature mkmk {\n'+''.join(f'pos mark {n} <anchor {round(anc[n][0]+STEP(m,n,q)*SL)} {STEP(m,n,q)}> mark @TOP;\n' for n in top)+'} mkmk;\n'
import re
def names(f):
    from fontTools.otlLib.builder import buildStatTable
    make.finish(f);N=f['name'];st='Italic' if IT else 'Regular'
    for i,v in {1:'Grassfield Mono',2:st,3:f'0.800;GRSF;GrassfieldMono-{st}',4:'Grassfield Mono'+(' Italic' if IT else ''),6:f'GrassfieldMono-{st}',25:'GrassfieldMono'+('Italic' if IT else '')}.items():N.setName(v,i,3,1,0x409)
    buildStatTable(f,[dict(tag='wght',name='Weight',values=[dict(value=v,name=n,**(dict(flags=2,linkedValue=700) if v==400 else {})) for v,n in WN]),dict(tag='ital',name='Italic',values=[dict(value=1,name='Italic')] if IT else [dict(value=0,name='Roman',flags=2,linkedValue=1)])],macNames=False)
    f['post'].isFixedPitch=1;o=f['OS/2'];o.panose.bFamilyType=2;o.panose.bProportion=9;o.xAvgCharWidth=CELL
WN=((100,'Thin'),(200,'ExtraLight'),(300,'Light'),(400,'Regular'),(500,'Medium'),(600,'SemiBold'),(700,'Bold'),(800,'ExtraBold'))
def grid(po):
    key=hashlib.md5((''.join(open(os.path.join(os.path.dirname(make.__file__),f)).read() for f in('draw.py','ext.py','make.py','ital.py','kit.py'))+repr((BASE,RED,GRID,IT))).encode()).hexdigest()[:12];fn=f'grid-{key}.pkl'
    if os.path.exists(fn):return pickle.load(open(fn,'rb'))
    jobs=[(k,0,w) for k in KS_ for w in GRID]+[(k,1,w) for k in KS_ for w in GRID if w<=1.0];RR={}
    for (k,r,w),m in po.imap_unordered(one,jobs):RR.setdefault((k,r),{})[w]=m
    pickle.dump(RR,open(fn,'wb'));return RR
if __name__=='__main__':
    t0=time.time()
    with Pool(4) as po:
        RR=grid(po);print('grid %.0f s'%(time.time()-t0),flush=True);ms={k:cellm(k,RR) for k in KS_};Q=quads(ms);todo=comps();Rk={k:records(k,ms[k],Q[k],todo) for k in KS_}
        for k in KS_:draw.M[k]=BASE[k]
    for k in KS_:R,anc,var,let,Qk=Rk[k];build((k,ms[k],Qk,R,feats(R,ms[k],anc,let,BASE[k])))
    d=DesignSpaceDocument();x=AxisDescriptor();x.tag,x.name,x.minimum,x.default,x.maximum='wght','Weight',100,400,800;d.addAxis(x)
    for k in KS_:
        s=SourceDescriptor();s.path=os.path.abspath(f'{make.PRE}-{k}.ttf');s.name=k;s.familyName='Grassfield Mono';s.location={'Weight':make.LOC[k][0]};d.addSource(s)
    from fontTools.designspaceLib import InstanceDescriptor
    for w,nm in WN:
        i=InstanceDescriptor();i.familyName='Grassfield Mono';i.styleName=(nm+' Italic').replace('Regular Italic','Italic') if IT else nm;i.postScriptFontName='GrassfieldMono-'+(nm+('Italic' if IT else '')).replace('RegularItalic','Italic');i.location={'Weight':w};d.addInstance(i)
    vf,_,_=varLib.build(d);names(vf);O='GrassfieldMono'+('-Italic' if IT else '')+'-VF';vf.save(O+'.ttf');vf.flavor='woff2';vf.save(O+'.woff2');W=set(a for n,(a,_) in vf['hmtx'].metrics.items());print(O,len(vf.getGlyphOrder()),'glyphs',len(vf.getBestCmap()),'characters, widths',W,os.path.getsize(O+'.ttf')//1024,'KB %.0f s'%(time.time()-t0))
