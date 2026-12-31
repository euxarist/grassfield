import os;os.environ['SOURCE_DATE_EPOCH']='1798588800'
import sys,os,json,unicodedata as U,numpy as np
from multiprocessing import Pool
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.cu2qu import curves_to_quadratic
from fontTools.feaLib.builder import addOpenTypeFeaturesFromString
from fontTools.designspaceLib import DesignSpaceDocument,AxisDescriptor,SourceDescriptor
from fontTools.ttLib import TTFont
from fontTools import varLib
from PIL import Image,ImageDraw
from kit import *;import draw,ext,kerning
IT=bool(os.environ.get('IT'));SL=__import__('math').tan(__import__('math').radians(9.5)) if IT else 0;PRE='i' if IT else 'm';FAST=bool(os.environ.get('VITE'))
LOC={'t4':(400,13),'t1':(100,13),'t9':(900,13),'x4':(400,72),'x1':(100,72),'x9':(900,72),'s4':(400,9),'s9':(900,9)};KS=list(LOC)
UN={'eng':0x14b,'Eng':0x14a,'nhookl':0x272,'Nhookl':0x19d,'bhook':0x253,'Bhook':0x181,'dhook':0x257,'Dhook':0x18a,'dtail':0x256,'schwa':0x259,'Schwa':0x18f,'oopen':0x254,'Oopen':0x186,'fhook':0x192,'Fhook':0x191,'yhook':0x1b4,'Yhook':0x1b3,'khook':0x199,'Khook':0x198,'upsilon':0x28b,'Vhook':0x1b2,'gamma':0x263,'Gamma':0x194,'eopen':0x25b,'Eopen':0x190,'istroke':0x268,'Istroke':0x197,'ubar':0x289,'Ubar':0x244,'Dstroke':0x189,'hbar':0x127,'Hbar':0x126,'dcroat':0x111,'tbar':0x167,'Tbar':0x166,'lslash':0x142,'Lslash':0x141,'Ereversed':0x18e,'germandbls':0xdf,'iota':0x269,'Iota':0x196,'horseshoe':0x28a,'Horseshoe':0x1b1,'thorn':0xfe,'Thorn':0xde,'glottal':0x294,'questiondown':0xbf,'exclamdown':0xa1,'ringcomb':0x30a,'brevecomb':0x306,'hungarumlautcomb':0x30b,'ogonekcomb':0x328,'commabelowcomb':0x326,'alpha':0x251,'Alpha':0x2c6d,'oslash':0xf8,'Oslash':0xd8,'ae':0xe6,'AE':0xc6,'less':0x3c,'greater':0x3e,'numbersign':0x23,'asterisk':0x2a,'asciitilde':0x7e,'arrowright':0x2192,'arrowleft':0x2190,'arrowup':0x2191,'arrowdown':0x2193,'oe':0x153,'OE':0x152,'idotless':0x131,'jdotless':0x237,
**{n:ord(c) for n,c in dict(zero='0',one='1',two='2',three='3',four='4',five='5',six='6',seven='7',eight='8',nine='9',period='.',comma=',',colon=':',semicolon=';',exclam='!',question='?',quotesingle="'",quotedbl='"',parenleft='(',parenright=')',bracketleft='[',bracketright=']',hyphen='-',underscore='_',slash='/',bar='|',plus='+',equal='=',percent='%',dollar='$',ampersand='&',at='@').items()},
'periodcentered':0xb7,'bullet':0x2022,'ellipsis':0x2026,'quoteright':0x2019,'quoteleft':0x2018,'quotedblright':0x201d,'quotedblleft':0x201c,'saltillo':0xa78c,'Saltillo':0xa78b,'guilsinglleft':0x2039,'guilsinglright':0x203a,'guillemotleft':0xab,'guillemotright':0xbb,'endash':0x2013,'emdash':0x2014,'minus':0x2212,'multiply':0xd7,'degree':0xb0,'Euro':0x20ac,
'acutecomb':0x301,'gravecomb':0x300,'circumflexcomb':0x302,'caroncomb':0x30c,'dieresiscomb':0x308,'dotaccentcomb':0x307,'macroncomb':0x304,'tildecomb':0x303,'dotbelowcomb':0x323,'cedillacomb':0x327}
ALT={0x1dd:'schwa',0x110:'Dstroke',0xd0:'Dstroke',0x2bc:'quoteright',0x2010:'hyphen',0x2011:'hyphen',0x320:'macronbelowcomb'}
UN.update(ext.UNI);ALT.update(ext.ALIAS)
MK={UN[n]:n for n in UN if n.endswith('comb')}
FIG='zero one two three four five six seven eight nine'.split()
LOW=('dotbelowcomb','cedillacomb','ogonekcomb','commabelowcomb','macronbelowcomb','tildebelowcomb','circumflexbelowcomb','dieresisbelowcomb','ringbelowcomb','brevebelowcomb','ypogcomb')
CAPS=lambda n:n[0].isupper() or n in FIG or n in('onefoot','ampersand','at','percent','dollar','slash')
TALL=set('bdhklf')|{'hbar','dcroat','lslash','germandbls','thorn','bhook','dhook','khook','fhook','dtail'}|ext.TALLX
CX={'a':.47,'d':.44,'h':.5,'g':.44,'j':.5,'r':.52,'A':.5,'E':.5,'L':.3,'eng':.5,'Eng':.5,'alpha_':.40,'iota':.32,'tau_':.45,'pi_':.45,'Rsc':.5,'ohorn':.5}
PAREN=set('parenleft parenright bracketleft bracketright braceleft braceright'.split());CARON={'dcaron_','tcaron_','lcaron_','Lcaron_'}
GUARD=PAREN|CARON|set(ext.SYM)-{'fraction'}|{'DZ_','DZcar_','trademark','integral','radical','tugrik'}
STRAIGHT=set('copyright registered arrowboth arrowupdn arrowne arrownw arrowse arrowsw arrowtab arrowtabl arrowret arrowright arrowleft arrowup arrowdown command option shift capslock control delete deletefw escape space_ triup tridown triright trileft check cross_ circlefill circle_ squarefill square_ lozenge bullet dblright dblleft dblboth undo redo pageup pagedown eject smallsquare smallsquareo diamond diamondo published bullettri'.split())
MATH=set(ext.SYM)-set('paragraph section numero trademark'.split())
def flat(p,n=8):
    out=[];last=None
    for op in p.o:
        if op[0]=='C':
            a,(b,c,d)=last,op[1:];out+=[tuple((1-t)**3*a[i]+3*(1-t)**2*t*b[i]+3*(1-t)*t*t*c[i]+t**3*d[i] for i in(0,1)) for t in np.linspace(0,1,n)[1:]]
        else:out.append(op[1])
        last=op[-1]
    return out
def mask(cs):
    a=np.zeros((1150,1500),np.int8)
    for p in cs:
        im=Image.new('1',(1500,1150));ImageDraw.Draw(im).polygon([(x+300,850-y) for x,y in flat(p)],fill=1);a+=np.asarray(im).astype(np.int8)*(-1 if p.hole else 1)
    return a>0
def prof(cs):  # left and right edge of each row, y from -250 to 800
    r=mask(cs);ys=r.any(1);L=np.where(ys,r.argmax(1)-300.,np.nan);R=np.where(ys,1500-r[:,::-1].argmax(1)-300.,np.nan);return L[::-1][300:1150],R[::-1][300:1150]  # index 0 = baseline
def master(k):
    q={**draw.M[k],'it':int(IT)};g=draw.make(q);X,C,V=q['X'],q['C'],q['V'];pr={};mt={};out={}
    for n,(cs,W) in g.items():
        if n in ext.DROP or not(n.endswith(('.dn','.num','.dl','narrowcomb','vietcomb','capcomb','tallcomb','lowcomb')) or len(n)==1 or n in UN or n in ALT.values() or n in('onefoot','idotless','jdotless','tonoscomb')):continue
        cs=[smooth(p) for p in cs]
        if n.endswith('comb'):out[n]=(cs,W,0,W);continue
        L,R=prof(cs);H=int(C if CAPS(n) else X);a,b=L[4:H-4],R[4:H-4];ok=~np.isnan(a)
        if not ok.any():ok=~np.isnan(L);a,b=L,R
        if not ok.any():a=np.zeros(9);b=a+W
        x0,x1=np.nanmin(a),np.nanmax(b);d=95;Fl=lambda z:np.where(np.isnan(z),d,z)
        l=np.minimum(Fl(a-x0),d).mean();r=np.minimum(Fl(x1-b),d).mean();T=(q['room']-V*.10)*(.94 if IT else 1)
        kf=1.20 if n[0].isupper() else 1.16 if n in FIG else 1
        if n in('period','comma','colon','semicolon','ellipsis','quoteright','quoteleft','quotedblright','quotedblleft','quotesingle','quotedbl','saltillo','Saltillo','periodcentered','bullet','exclam','bracketleft','bracketright','parenleft','parenright'):l=r=4 if 'quote' in n else 20
        if n[-4:] in('.sup','.sub') or n.endswith('.dn') or n in('ordfeminine','ordmasculine'):l=r=0;T=q['room']*.40;kf=1
        elif n in MATH and not n[0].isupper():l=r=min(l,r)*.6;T=q['room']*.80;kf=1
        if n=='colon.num':lb0=q['room']*.72
        if n in('fraction','quotesinglbase','quotedblbase','brokenbar'):l=r=10
        r-=(10 if n=='r' else 0);lb=max(T*kf-l*.80,q['room']*.14);rb=max(T*kf-r*.80,q['room']*.10)
        if n=='fraction':lb=rb=-W*.27
        if n=='colon.num':lb=rb=lb0
        if n in STRAIGHT and n!='bullet':x0,x1=np.nanmin(L),np.nanmax(R);lb=rb=q['room']*.50
        if n in GUARD:
            e0,e1=np.nanmin(L),np.nanmax(R);u=q['room']*(.34 if n in PAREN else .30 if n in CARON else .12);lb=max(lb,x0-e0+u);rb=max(rb,e1-x1+u)
        if n in('underscore','emdash'):out[n]=(cs,W,0,W);continue  # they join, like a rule
        out[n]=([p.moved(lb-x0) for p in cs],lb+(x1-x0)+rb,lb-x0,W)
    return k,out
CP={**{ord(c):c for c in map(chr,range(65,123)) if c.isalpha()},**{c:n for n,c in UN.items() if not n.endswith('comb')},**ALT}
HORN={'o':'ohorn','O':'Ohorn','u':'uhorn','U':'Uhorn'}
def comps():  # code point -> (base glyph, marks, accents to the left of the letter)
    todo={}
    for cp in [*range(0xc0,0x250),*range(0x386,0x3cf),*range(0x400,0x530),*range(0x1e00,0x2000),0x212b]:
        if cp in CP:continue
        dc=U.normalize('NFD',chr(cp))
        if len(dc)<2 or ord(dc[0]) not in CP:continue
        b=CP[ord(dc[0])];ms=[ord(c) for c in dc[1:]]
        if 0x31b in ms and b in HORN:b=HORN[b];ms.remove(0x31b)
        if any(m not in MK for m in ms):continue
        gk=0x370<=cp<0x400 or cp>=0x1f00;ms=['tonoscomb' if gk and m==0x301 else MK[m] for m in ms]
        ms=['commaturncomb'] if cp==0x123 else ms;ms=['commabelowcomb'] if cp in(0x122,0x136,0x137,0x13b,0x13c,0x145,0x146,0x156,0x157) else ms;side=gk and b[0].isupper() and any(m in('tonoscomb','gravecomb','psilicomb','dasiacomb') for m in ms);todo[cp]=(b,ms,gk,side)
    return todo
BASES=[*'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ','ae','hbar','Hbar','dcroat','tbar','Tbar','lslash','Lslash','Dstroke','Ereversed','germandbls','iota','Iota','horseshoe','Horseshoe','thorn','Thorn','glottal','alpha','Alpha','oslash','Oslash','AE','oe','OE','eng','Eng','nhookl','Nhookl','bhook','Bhook','dhook','Dhook','dtail','schwa','Schwa','oopen','Oopen','fhook','khook','upsilon','yhook','gamma','eopen','Eopen','istroke','ubar','Ubar',*FIG,'period','comma','colon','semicolon','quoteright','quoteleft','quotedblright','guillemotleft','guillemotright','hyphen','parenleft','parenright','slash','question','exclam']
L_=[*BASES];SH=ext.GS|ext.CS;BASES+=[n for n in ext.LX if n not in BASES];L_=set(BASES);BASES=list(dict.fromkeys([*BASES,*sorted(ext.G_),*sorted(ext.C_),*sorted(SH)]));PU={n for n in L_ if UN.get(n,65)<65 and n not in FIG or n[:5] in('quote','guill','excla','quest')}
GR=np.array([[n in L_,n in ext.G_ or n in ext.GS or n in PU,n in ext.C_ or n in ext.CS or n in PU] for n in BASES])
def kern(k,m):
    q=draw.M[k];X=q['X'];Ls,Rs=[],[];cap=300.;st=6
    for n in BASES:
        cs,adv,*_=m[n];L,R=prof(cs);L=L[4:q['C']:st];R=R[4:q['C']:st];Ls.append(np.where(np.isnan(L),cap,L));Rs.append(np.where(np.isnan(R),cap,adv-R))
    Ls=np.array(Ls);Rs=np.array(Rs);nb=int((X-8)//st);G=np.clip(Rs[:,None,:]+Ls[None],0,q['room']*2.9)
    A=np.where(1,G[:,:,:nb].mean(2),0);iN=BASES.index('n');tgt=A[iN,iN];mn=(Rs[:,None,:]+Ls[None]).min(2)
    up=np.array([n[0].isupper() or n in FIG or n.startswith('quote') for n in BASES]);both=up[:,None]&up[None];Ac=G.mean(2);iH=BASES.index('H');Ab=np.where(both,Ac-(Ac[iH,iH]-tgt),A)
    dz=np.array([n in'AVWYT' for n in BASES]);K=-(Ab-tgt*1.06)*np.where(dz[:,None]&dz[None],1.25,.80);AA=np.array([n=='A' for n in BASES]);VV=np.array([n in('V','W','Y') for n in BASES]);av=(AA[:,None]&VV[None])|(VV[:,None]&AA[None]);TT=np.array([n in('T','V','W','Y') for n in BASES]);lw=np.array([n in('a','e','o','c','q','d','g','s','ae','oe','oslash','oopen','eopen') for n in BASES]);tl=(TT[:,None]&lw[None])|(lw[:,None]&TT[None]);K=np.where(av,K*1.55,np.where(tl,K*1.28,K));K=np.where(K>0,0,K);room=mn-q['room']*.66;dg=np.array([n in'AVWYTLvwy' for n in BASES]);room=np.where(dg[:,None]&dg[None],mn-q['room']*.34,room);room=np.where(av,mn-q['room']*.20,np.where(tl,mn-q['room']*.44,room));K=np.maximum(K,-np.maximum(room,0));K=np.where(K>-5,0,K)
    tight=mn<q['room']*.36;K=np.where(tight,np.minimum(q['room']*.36-mn,60),K)
    qi=[BASES.index(z) for z in('quoteright','quoteleft','quotedblright')];K[qi]=np.maximum(K[qi]*.35,-q['room']*.32);K[:,qi]=np.maximum(K[:,qi]*.35,-q['room']*.32)
    fi=[BASES.index(f) for f in FIG];K[np.ix_(fi,fi)]*=.2;co=BASES.index('colon');K[fi,co]=0;K[co,fi]=0
    K[BASES.index('c'),[BASES.index(z) for z in('l','lslash')]]=38 if k[0] in 'st' else 0  # keeps cl apart from d
    if k[0] in 'st':  # keeps ri apart from n and rn apart from m
        r_=BASES.index('r')
        for z,lo in(('i',16),('n',-10),('m',-10),('u',-10),('p',-10),('r',-10),('l',-10)):
            if z in BASES:K[r_,BASES.index(z)]=max(K[r_,BASES.index(z)],lo)
    K=np.where((GR[:,None]&GR[None]).any(2),K,0);K=np.where((np.abs(K)<9)&~(GR[:,None,0]&GR[None,:,0]),0,K);return np.round(K).astype(int)
def STEP(m,x,q):return max(118,round(max(b for p in m[x][0] for op in p.o for _,b in op[1:])-q['X']-84+14+q['T']*.32))  # height of a mark plus a clear gap
def clusters(Ks):
    A=np.stack([Ks[k] for k in KS])
    def go(Z):  # Z: glyph x everything
        rep=[];own=[]
        for z in Z:
            for i,m in enumerate(rep):
                if np.abs(np.mean(m,0)-z).max()<=7:m.append(z);own.append(i);break
            else:rep.append([z]);own.append(len(rep)-1)
        return own
    n=len(BASES);l=go(A.transpose(1,0,2).reshape(n,-1));r=go(A.transpose(2,0,1).reshape(n,-1));L=[[i for i in range(n) if l[i]==c] for c in range(max(l)+1)];R=[[i for i in range(n) if r[i]==c] for c in range(max(r)+1)]
    V={k:np.array([[round(Ks[k][np.ix_(a,b)].mean()) for b in R] for a in L]) for k in KS};return L,R,V
CASE=set('hyphen endash guilsinglleft guilsinglright guillemotleft guillemotright parenleft parenright bracketleft bracketright braceleft braceright periodcentered bullet questiondown exclamdown'.split())
ZERO=[*range(0x200b,0x2010),0x2028,0x2029,*range(0x202a,0x202f),*range(0x2060,0x2065),*range(0x2066,0x206a),0xfeff,0x34f];SPACES={0x2000:500,0x2001:1000,0x2002:500,0x2003:1000,0x2004:333,0x2005:250,0x2006:167,0x200a:100,0x205f:222}
NB={'i','j','I','iota_','iota','Iota_','l'};DL={'i':'idotless','j':'jdotless','istroke':'istroke.dl','jstroke':'jstroke.dl'}
def cloud(cs,n=16):return np.array([z for p in cs for z in flat(p,n)]+[(a[0]*(1-t)+b[0]*t,a[1]*(1-t)+b[1]*t) for p in cs for a,b in zip(flat(p,4),flat(p,4)[1:]+flat(p,4)[:1]) for t in(.2,.4,.6,.8)])
def apart(A,B,v,g,hi=420):  # smallest shift of B along v that keeps g units between the two marks
    f=lambda t:np.sqrt(((A[:,None]-B[None]-np.array(v)*t)**2).sum(2)).min();lo=0;ok=hi
    for t in range(hi,-1,-6):
        if f(t)<g:lo=t;break
        ok=t
    for _ in range(10):
        c=(lo+ok)/2;lo,ok=(lo,c) if f(c)>=g else (c,ok)
    return ok
VIET={(a+'comb',b+'comb'):(a+'vietcomb',b+'vietcomb') for a in('circumflex','breve') for b in('acute','grave','hookabove','tilde')}
def viet(m,q,a,b):  # the tone beside the circumflex, or above it with a gap; positions from the middle of the pair
    A,B=VIET[a,b];wa,wb=m[A][3],m[B][3];g=q['T']*.42+12;Ca=cloud(m[A][0])-[wa/2,0];Cb=cloud(m[B][0])-[wb/2,0]
    if a=='circumflexcomb' and b!='tildecomb':
        s=-1 if b=='gravecomb' else 1;up=52;start=np.array([s*wa*.10,up]);t=apart(Ca,Cb+start,(s,0),g);bx=s*wa*.10+s*t;sh=-(bx+s*wb/2-s*wa/2)*.36;return [(A,sh-wa/2,0),(B,sh+bx-wb/2,up)]
    t=apart(Ca,Cb+[0,40],(0,1),g);return [(A,-wa/2,0),(B,-wb/2,40+t)]
def ext_x(q,seqs):P_=[a for sq in seqs for op in sq for a,_ in op[1]];return min(P_),max(P_)
def plan(k,m,quad,todo,tf):
    """one record per glyph: pieces (name, dx, dy), advance, code points, anchor. The font and the editable sources both read it"""
    q=draw.M[k];R={};anc={};var={};tops=[];sp=q['sp'];al={}
    for cp,n in ALT.items():al.setdefault(n,[]).append(cp)
    def add(n,pc,adv,un=()):R[n]=dict(pc=pc,adv=round(adv),un=list(un))
    for n,a,u in(('space',sp,[32]),('nbspace',sp,[160]),('thinspace',sp*.55,[0x2009]),('nnbsp',sp*.55,[0x202f]),('figurespace',tf,[0x2007]),('punctspace',m['period'][1],[0x2008]),('zerowidth',0,ZERO)):add(n,[],a,u)
    for u,a in SPACES.items():add('uni%04X'%u,[],a,[u])
    for n,(cs,adv,off,W) in m.items():
        cb=n.endswith('comb');add(n,[(n,0,0)],0 if cb else adv,([UN[n]] if n in UN else [ord(n)] if len(n)==1 else [])+al.get(n,[]))
        cx=W/2 if cb else off+W*CX.get(n,.5);H=0 if cb else (q['C']-q['X'] if n[0].isupper() else q['A']-q['X'] if n in TALL else 0);anc[n]=(round(cx),round(H))
    for f in FIG:z='onefoot' if f=='one' else f;add(f+'.tf',[(z,round((tf-m[z][1])/2),0)],tf)
    for n in m:
        if n in CASE:add(n+'.case',[(n,0,round((q['C']-q['X'])/2) if n not in PAREN else round((q['C']-q['A']-q['D'])/2-15))],m[n][1])
    for cp,ns in((0xfb00,'ff'),(0xfb01,'fi'),(0xfb02,'fl'),(0xfb03,'ffi'),(0xfb04,'ffl')):
        x=0;pc=[]
        for c in ns:pc.append((c,round(x),0));x+=m[c][1]
        add('uni%04X'%cp,pc,x,[cp])
    def low(x,b,cx):
        V=q['V']
        if x in('dotbelowcomb','dieresisbelowcomb') and b in('y','gamma'):cx+=round(m[b][3]*.24)
        if x not in('ogonekcomb','cedillacomb') or b in 'gGkKlLnNrRhH':return (x,cx-anc[x][0],0)
        dx=cx-anc[x][0]+(round(m[b][3]*.24) if x=='ogonekcomb' else 0);a,b_=(dx+V*.72,dx+V*1.45) if x=='ogonekcomb' else (dx+q['T']*.55,dx+q['T']*1.5)
        ys=[y for p in m[b][0] if not p.hole for (x1,y1),(x2,y2) in zip(flat(p,30),flat(p,30)[1:]+flat(p,30)[:1]) for y in np.linspace(y1,y2,9)[[a-4<=x1+(x2-x1)*t<=b_+4 for t in np.linspace(0,1,9)]] if y<200]
        return (x,dx,max(0,round(min(ys))-2) if ys else 0)
    for cp,(b,ms,gk,side) in todo.items():
        if b in NB:ms=[x[:-4]+'narrowcomb' if x[:-4] in ext.NARROW and not(b=='l' and x=='acutecomb') else x for x in ms]
        if sum(x not in LOW for x in ms)==1:
            sf='cap' if b[0].isupper() else 'tall' if b in TALL else 'low' if b=='g' else ''
            if sf:ms=[x[:-4]+sf+'comb' if x[:-4] in ext.CAPFIT else x for x in ms]
        up=[x for x in ms if x not in LOW];src=DL.get(b,b) if up else b
        n='uni%04X'%cp;pc=[(src,0,0)];hb=anc[b][1];h=hb*(.80 if b[0].isupper() else 1) if b!='t' else round(max(z[1] for p in m['t'][0] for z in flat(p))-q['X']-34+q['T']*.2);cx=anc[b][0]
        if b=='dieresis':h=STEP(m,'dieresiscomb',q)
        if gk and len(up)==2 and up[0] in('psilicomb','dasiacomb') and up[1] in('tonoscomb','gravecomb'):grp=[(up[0],0),(up[1],apart(cloud(m[up[0]][0]),cloud(m[up[1]][0]),(1,0),q['T']*.42+12))];wt=grp[1][1]+m[up[1]][3];rest=[]
        else:grp=[];rest=up;wt=max([m[x][3] for x in up] or [0])
        if side:
            dx=wt+q['V']*.45;y0=q['C']-q['X']-240;pc=[(src,dx,0)];cx+=dx;pc+=[(x,x0,y0) for x,x0 in grp]+[(x,(wt-m[x][3])/2,y0+(i and apart(cloud(m[rest[0]][0]),cloud(m[x][0])+[(m[rest[0]][3]-m[x][3])/2,0],(0,1),q['T']*.42+12))) for i,x in enumerate(rest)]+[(x,cx-anc[x][0],0) for x in ms if x in LOW]
            add(n,[(s_,a+q['V']*.25,c) for s_,a,c in pc],m[b][1]+dx+q['V']*.25,[cp]);continue
        for x,x0 in grp:pc.append((x,cx-wt/2+x0,h))
        vt=viet(m,q,*up) if tuple(up) in VIET else [];pc+=[(x,cx+a,h+c_) for x,a,c_ in vt];rest=[] if vt else rest
        for x in ms:
            if x in LOW:pc.append(low(x,b,cx))
            elif x in rest:
                if x[:4]=='ring' and b=='A':h-=q['T']*.24
                pc.append((x,cx-anc[x][0],h));h+=STEP(m,x,q)
        # an accent wider than its letter pushes the sides out (ï î Î)
        adv=m[b][1];c=-q['room']*.02;e=[ext_x(q,quad[x]) for x,_,_ in pc[1:] if x not in LOW];dx=0
        if e:
            lo=min(a+p[1] for (a,_),p in zip(e,[p for p in pc[1:] if p[0] not in LOW]));hi=max(a+p[1] for (_,a),p in zip(e,[p for p in pc[1:] if p[0] not in LOW]))
            c-=q['room']*.45+q['V']*.10  # above the x-height the neighbour leaves room; tall neighbours are kerned one by one
            dx=max(0,c-lo,hi+c-adv) if b in('i','j','I','iota_','iota','l','f','t','r') else 0
        add(n,[(s_,round(a+dx),round(y)) for s_,a,y in pc],adv+2*dx,[cp]);var.setdefault(b,[]).append(n);anc[n]=(round(anc[b][0]+dx),round(h));tops.append(n)
    for n in('uni1ECB','uni012F','uni1E2D'):
        if n in R:R[n+'.dl']=dict(pc=[('idotless',*R[n]['pc'][0][1:])]+R[n]['pc'][1:],adv=R[n]['adv'],un=[]);anc[n+'.dl']=anc[n];tops.append(n+'.dl')
    let=[n for n in m if not n.endswith('comb') and (len(n)==1 or n in('ae','oe','OE','AE','oslash','Oslash','Alpha','eth') or 0x100<UN.get(n,0)<0x530 and n not in('circumflex','caron','breve','dotaccent','ring','ogonek','tilde','hungarumlaut','tonos'))]+['idotless','jdotless','istroke.dl','jstroke.dl']+tops
    return R,anc,var,list(dict.fromkeys(let))
def fea_subs(R,m):
    cl=lambda e:'['+' '.join(x+e for x in FIG)+']';top=' '.join(n for n in m if n.endswith('comb') and n not in LOW);D={**DL,**{n[:-3]:n for n in R if n.startswith('uni') and n.endswith('.dl')}};cs=[n[:-5] for n in R if n.endswith('.case')]
    return f"""@TOPM=[{top}];
@LOWM=[{' '.join(n for n in LOW if n in m)}];
@DOT=[{' '.join(D)}];
@FI={cl('')};
@SU={cl('.sup')};
@SB={cl('.sub')};
@DN={cl('.dn')};
@TF={cl('.tf')};
@NB=[{' '.join(x for x in ('idotless','jdotless','istroke.dl','jstroke.dl','uni1ECB.dl','uni012F.dl','uni1E2D.dl','I','Istroke','iota','iota_','l') if x in R)}];
@WD=[{' '.join(x+'comb' for x in ext.NARROW)}];
lookup NARROW {{ sub @WD by [{' '.join(x+'narrowcomb' for x in ext.NARROW)}]; }} NARROW;
lookup DLESS {{ sub @DOT by [{' '.join(D.values())}]; }} DLESS;
feature ccmp {{
  sub @DOT' lookup DLESS @TOPM;
  sub @DOT' lookup DLESS @LOWM @TOPM;
  sub @DOT' lookup DLESS @LOWM @LOWM @TOPM;
  lookup NW {{
    sub @NB @WD' lookup NARROW;
    sub @NB @LOWM @WD' lookup NARROW;
  }} NW;
}} ccmp;
@N=[@FI @TF];
@CO=[colon colon.num];
@AL=[{' '.join(n for n in R if len(n)==1)}];
lookup TIME {{ sub colon by colon.num; }} TIME;
feature calt {{
  ignore sub colon' @N @N [@N @AL], colon' @N @N @CO @N @N [@N @AL @CO], colon' @N @N @CO @N @AL, colon' @N @N @CO [@AL @CO];
  ignore sub [@N @AL] @N @N colon', @AL @N colon', @CO @N colon', [@AL @CO] @CO @N @N colon', @AL @N @CO @N @N colon', @CO @N @CO @N @N colon', [@CO @N @AL] @N @N @CO @N @N colon';
  sub @N colon' lookup TIME @N @N;
}} calt;
feature case {{ sub [{' '.join(cs)} colon] by [{' '.join(c+'.case' for c in cs)} colon.num]; }} case;
feature tnum {{ sub @FI by @TF; }} tnum;
feature sups {{ sub @FI by @SU; }} sups;
feature subs {{ sub @FI by @SB; }} subs;
feature sinf {{ sub @FI by @SB; }} sinf;
feature frac {{
  lookup F1 {{ sub @FI by @SU; sub slash by fraction; }} F1;
  lookup F2 {{ sub [fraction @DN] @SU' by @DN; }} F2;
}} frac;
feature ordn {{ sub @FI a' by ordfeminine; sub @FI o' by ordmasculine; }} ordn;
"""
ROW=5;Y0=-300;NR=330;TT_=np.linspace(0,1,120)
def edges(seqs):  # leftmost and rightmost ink of each 5-unit row
    L=np.full(NR,9e3,np.float32);R=np.full(NR,-9e3,np.float32);xs,ys=[],[]
    for sq in seqs:
        st=cur=None
        for op,pts in sq:
            if op=='moveTo':st=cur=pts[0];continue
            if op=='closePath':seg=[(cur,cur,st)] if False else [((cur,st),)]
            elif op=='lineTo':seg=[((cur,pts[0]),)]
            else:
                off=pts[:-1];seg=[];a=cur
                for i,c in enumerate(off):
                    b=pts[-1] if i==len(off)-1 else ((c[0]+off[i+1][0])/2,(c[1]+off[i+1][1])/2);seg.append(((a,c,b),));a=b
            for (z,) in seg:
                z=np.array(z,float)
                if len(z)==2:p=z[0][:,None]*(1-TT_)+z[1][:,None]*TT_
                else:p=z[0][:,None]*(1-TT_)**2+2*z[1][:,None]*(1-TT_)*TT_+z[2][:,None]*TT_**2
                xs.append(p[0]);ys.append(p[1])
            cur=pts[-1] if pts else st
    if xs:
        x=np.concatenate(xs);i=((np.concatenate(ys)-Y0)//ROW).astype(int);ok=(i>=0)&(i<NR);np.minimum.at(L,i[ok],x[ok]);np.maximum.at(R,i[ok],x[ok])
    return L,R
def grow(a,f,n=3):return f.reduce([np.roll(a,i,-1) for i in range(-n,n+1)])
def script(u):return 1 if u<0x250 or 0x1e00<=u<0x1f00 or 0x2c60<=u<0x2c80 or 0xa700<=u<0xa800 or 0x250<=u<0x2b0 else 2 if 0x370<=u<0x400 or 0x1f00<=u<0x2000 else 4 if 0x400<=u<0x530 else 0
JOIN={'underscore','emdash','endash','hyphen'}
FLAT=kerning.FLAT  # two of them in a row stand apart by 1.45 times the room between two stems (130 units at 13): --force, a == b, >> file
def names_kern(R,m):  # the glyphs whose neighbours are checked, with their scripts
    out={}
    for n,v in R.items():
        if n.endswith('comb') or not v['pc'] or n in ext.SYM and n not in('backslash','braceleft','braceright','asciicircum','quotesinglbase','quotedblbase','section','copyright','degree','cent','sterling','yen') and n not in PAREN:continue
        if n.endswith('.case') or n=='colon.num':f=7
        else:
            f=0
            for u in v['un']:f|=7 if u<0x41 or 0x5b<=u<0x61 or 0x7b<=u<0xc0 and u not in(0xaa,0xb5,0xba) or 0x2010<=u<0x2070 or u in(0xd7,0xf7,0x20ac) else script(u)
            if n.endswith('.dl'):f=1
        if f:out[n]=f
    return out
def touch(a):
    """pairs that would touch or almost touch in this drawing, after class kerning: missing space, in units"""
    k,R,quad,cl,cr,K,E=a;q=draw.M[k];thr=q['room']*.24;P={}
    for n in E:P[n]=edges([[(o,[(x+dx,y+dy) for x,y in p]) for o,p in sq] for s_,dx,dy in R[n]['pc'] for sq in quad[s_]])
    L=np.stack([P[n][0] for n in E]);Rr=grow(np.stack([P[n][1] for n in E]),np.maximum);adv=np.array([R[n]['adv'] for n in E],np.float32);KK=np.pad(K,((0,1),(0,1)));lc=np.array([cl.get(n,-1) for n in E]);rc=np.array([cr.get(n,-1) for n in E]);G=np.empty((len(E),len(E)),np.float32)
    for i in range(len(E)):G[i]=(L-Rr[i]).min(1)+adv[i]+KK[lc[i],rc]
    near=G;j=np.array([n in JOIN or n.removesuffix('.case') in JOIN for n in E]);t=np.where(j[:,None]|j[None],q['room']*.45,thr);G=np.where(j[:,None]&j[None],9e3,G)
    b=np.array([n.removesuffix('.case') in FLAT for n in E]);b=b[:,None]&b[None];G=np.where(b,near,G);t=np.where(b,q['room']*1.45,t);return k,np.maximum(0,t-G)
def italic(p,q):return (p[0]+(p[1]-q['X']/2)*SL,p[1])
def build(a):
    k,m,quad,R,fea=a;q=draw.M[k];gl={};nd=TTGlyphPen(None);z=q['C'];order=['.notdef',*R]
    for pts in([(60,0),(60,z),(440,z),(440,0)],[(110,50),(390,50),(390,z-50),(110,z-50)]):nd.moveTo(pts[0]);[nd.lineTo(p) for p in pts[1:]];nd.closePath()
    gl['.notdef']=nd.glyph();mt={'.notdef':600 if os.environ.get('MONO') else 500};cm={}
    for n,v in R.items():
        pen=TTGlyphPen(None)
        for s_,dx,dy in v['pc']:
            for sq in quad[s_]:
                for op in sq:getattr(pen,op[0])(*[(a_+dx,b_+dy) for a_,b_ in op[1]])
        G=pen.glyph()
        if SL and v['pc'] and v['pc'][0][0] not in STRAIGHT:G.coordinates=type(G.coordinates)([(x+(y-q['X']/2)*SL,y) for x,y in G.coordinates])
        if v['pc']:G.coordinates.toInt()
        gl[n]=G;mt[n]=v['adv']
        for u in v['un']:cm[u]=n
    f=FontBuilder(1000,isTTF=True);f.setupGlyphOrder(order);f.setupCharacterMap(cm);f.setupGlyf(gl);G=f.font['glyf'];f.setupHorizontalMetrics({n:(mt[n],G[n].xMin if G[n].numberOfContours else 0) for n in order})
    f.setupHorizontalHeader(ascent=ASC,descent=DSC);f.setupNameTable(dict(familyName='Grassfield Sans',styleName='Regular',uniqueFontIdentifier='0.800;GRSF;GrassfieldSans-Regular',fullName='Grassfield Sans',psName='GrassfieldSans-Regular',version='Version 0.800'));w,o=LOC[k]
    f.setupOS2(version=4,sTypoAscender=ASC,sTypoDescender=DSC,sTypoLineGap=0,usWinAscent=1100,usWinDescent=300,usWeightClass=w,sxHeight=q['X'],sCapHeight=q['C'],fsSelection=64|128,achVendID='GRSF',fsType=0,yStrikeoutSize=60,yStrikeoutPosition=320,ySubscriptXSize=600,ySubscriptYSize=600,ySubscriptXOffset=0,ySubscriptYOffset=120,ySuperscriptXSize=600,ySuperscriptYSize=600,ySuperscriptXOffset=0,ySuperscriptYOffset=285);f.setupPost(underlinePosition=-110,underlineThickness=60)
    addOpenTypeFeaturesFromString(f.font,fea);f.font['post'].italicAngle=-9.5 if IT else 0;f.save(f'{PRE}-{k}.ttf')
ASC,DSC=968,-242
def fea_all(k,m,R,anc,var,let,K,CL,CR,pairs,exc,q):
    fam=lambda b:' '.join([b,*var.get(b,[])]);F=[f'@L{i}=['+' '.join(fam(BASES[b]) for b in c)+'];' for i,c in enumerate(CL)]+[f'@R{i}=['+' '.join(fam(BASES[b]) for b in c)+'];' for i,c in enumerate(CR)]
    s=fea_subs(R,m)+'\n'.join(F)+'\nfeature kern {\n'+''.join(f'enum pos [{" ".join(a)}] [{" ".join(b)}] {v[k]};\n' for a,b,v in exc)+''.join(f'pos @L{i} @R{j} {K[i,j]};\n' for i,j in pairs)+'} kern;\n'
    top=[n for n in m if n.endswith('comb') and n not in LOW];lw=[n for n in LOW if n in m]
    s+=''.join(f'markClass {n} <anchor {anc[n][0]} 0> @TOP;\n' for n in top)+''.join(f'markClass {n} <anchor {anc[n][0]} 0> @BOT;\n' for n in lw)
    s+='feature mark {\n'+''.join(f'pos base {n} <anchor {round(anc[n][0]+anc[n][1]*SL)} {anc[n][1]}> mark @TOP <anchor {anc[n][0]} 0> mark @BOT;\n' for n in let)+'} mark;\n'
    return s+'feature mkmk {\n'+''.join(f'pos mark {n} <anchor {round(anc[n][0]+STEP(m,n,q)*SL)} {STEP(m,n,q)}> mark @TOP;\n' for n in top)+'} mkmk;\n'
def group(D):
    """exceptions as class pairs: left glyphs that need the same thing of the same right glyphs go together"""
    T=np.stack([D[k] for k in KS],2);T=np.where(T>0,np.ceil(T/6)*6,0).astype(int);rows={}
    for i in range(len(T)):
        if T[i].any():rows.setdefault(T[i].tobytes(),[]).append(i)
    out=[]
    for a in rows.values():
        t=T[a[0]];cols={}
        for j in np.nonzero(t.any(1))[0]:cols.setdefault(tuple(t[j]),[]).append(int(j))
        out+=[(a,b,v) for v,b in cols.items()]
    return out
def finish(f):
    from fontTools.otlLib.builder import buildStatTable
    from fontTools.ttLib import newTable
    from fontTools.ttLib.tables import ttProgram
    f['head'].fontRevision=0.8;o=f['OS/2'];o.ulCodePageRange1=sum(1<<b for b in(0,1,2,3,4,7,8));o.ulCodePageRange2=0;MS=[TTFont(f'{PRE}-{k}.ttf') for k in KS];lo=min(t['head'].yMin for t in MS);hi=max(t['head'].yMax for t in MS);o.usWinDescent=max(300,-lo+40);o.usWinAscent=max(1100,hi+40)
    f['name'].names=[n for n in f['name'].names if n.platformID==3]
    if IT:
        N=f['name']
        for i,v in {2:'Italic',3:'0.800;GRSF;GrassfieldSans-Italic',4:'Grassfield Sans Italic',6:'GrassfieldSans-Italic'}.items():N.setName(v,i,3,1,0x409)
        f['OS/2'].fsSelection=1|128;f['head'].macStyle=2;f['hhea'].caretSlopeRise=1000;f['hhea'].caretSlopeRun=round(1000*SL)
    N=f['name'];N.setName('GrassfieldSans'+('Italic' if IT else ''),25,3,1,0x409);N.setName('Copyright 2026 the Grassfield contributors',0,3,1,0x409);N.setName('Grassfield',8,3,1,0x409);N.setName('SIL Open Font License, Version 1.1',13,3,1,0x409)
    buildStatTable(f,[dict(tag='wght',name='Weight',values=[dict(value=100,name='Thin'),dict(value=200,name='ExtraLight'),dict(value=300,name='Light'),dict(value=400,name='Regular',flags=2,linkedValue=700),dict(value=500,name='Medium'),dict(value=600,name='SemiBold'),dict(value=700,name='Bold'),dict(value=800,name='ExtraBold'),dict(value=900,name='Black')]),dict(tag='opsz',name='Optical Size',values=[dict(value=9,name='Mini'),dict(value=13,name='Text',flags=2),dict(value=40,name='Head'),dict(value=72,name='Big')]),dict(tag='ital',name='Italic',values=[dict(value=1,name='Italic')] if IT else [dict(value=0,name='Roman',flags=2,linkedValue=1)])],macNames=False)
    p=newTable('prep');p.program=ttProgram.Program();p.program.fromBytecode([0xb8,0x01,0xff,0x85,0xb0,0x04,0x8d]);f['prep']=p;g=newTable('gasp');g.version=1;g.gaspRange={0xffff:15};f['gasp']=g;f['maxp'].maxStackElements=max(f['maxp'].maxStackElements,4)
TF={'t':624,'x':564,'s':638}
def spacing(po,ms,Q,Ks):
    CL,CR,Kc=clusters(Ks);S=sum((Kc[k]!=0) for k in KS)>0;pairs=[(int(i),int(j)) for i,j in zip(*np.nonzero(S)) if not FAST or any(GR[a,0] for a in CL[i]) and any(GR[b,0] for b in CR[j])]
    todo=comps();Rk=dict(zip(KS,po.starmap(plan,[(k,ms[k],Q[k],todo,TF[k[0]]) for k in KS])));R,_,var,_=Rk['t4'];E=names_kern(R,ms['t4']);N=list(E);f=np.array([E[n] for n in N])
    cl={n:i for i,c in enumerate(CL) for b in c for n in[BASES[b],*var.get(BASES[b],[])]};cr={n:i for i,c in enumerate(CR) for b in c for n in[BASES[b],*var.get(BASES[b],[])]}
    D=dict(po.map(touch,[(k,Rk[k][0],Q[k],cl,cr,np.where(S,Kc[k],0) if not FAST else Kc[k],N) for k in KS],1));okp=(f[:,None]&f[None])>0;D={k:np.where(okp,d,0) for k,d in D.items()}
    G=group(D);exc=[]
    for a,b,v in G:  # the exception replaces the class value, so it carries it
        sub={}
        for x in a:
            for y in b:
                i,j=cl.get(N[x],-1),cr.get(N[y],-1);sub.setdefault((i,j) if i>=0 and j>=0 else None,[[],[]]);z=sub[(i,j) if i>=0 and j>=0 else None];z[0]+=[x] if x not in z[0] else [];z[1]+=[y] if y not in z[1] else []
        for ij,(p,q_) in sub.items():exc.append(([N[x] for x in p],[N[y] for y in q_],{k:int(v[t])+(int(Kc[k][ij]) if ij else 0) for t,k in enumerate(KS)}))
    print('exceptions',len(exc),'pairs',sum(len(a)*len(b) for a,b,_ in exc),flush=True);return CL,CR,Kc,pairs,Rk,exc
if __name__=='__main__':
    with Pool(4) as po:
        ms=dict(po.map(master,KS));Ks=dict(zip(KS,po.starmap(kern,[(k,ms[k]) for k in KS])))
        Q={k:{} for k in KS}
        for n in ms['t4']:
            sets=[[p.oriented() for p in ms[k][n][0]] for k in KS]
            for k in KS:Q[k][n]=[]
            for cs in zip(*sets):
                res=[[] for _ in KS]
                last=[None]*len(KS)
                for j,ops in enumerate(zip(*cs)):
                    t=ops[0][0]
                    if t=='M':[r.append(('moveTo',[o[1]])) for r,o in zip(res,ops)]
                    elif t=='L':
                        if j==len(cs[0])-1 and all(math.dist(o[1],c[0][1])<.01 for o,c in zip(ops,cs)):pass
                        else:[r.append(('lineTo',[o[1]])) for r,o in zip(res,ops)]
                    else:
                        z=curves_to_quadratic([[l,*o[1:]] for l,o in zip(last,ops)],[.5]*len(KS));[r.append(('qCurveTo',w[1:])) for r,w in zip(res,z)]
                    last=[o[-1] for o in ops]
                for k,r in zip(KS,res):Q[k][n].append(r+[('closePath',[])])
        CL,CR,Kc,pairs,Rk,exc=spacing(po,ms,Q,Ks)
        po.map(build,[(k,ms[k],Q[k],Rk[k][0],fea_all(k,ms[k],*Rk[k],Kc[k],CL,CR,pairs,exc,draw.M[k])) for k in KS],1)
    d=DesignSpaceDocument()
    for tag,name,a,b,c in(('wght','Weight',100,400,900),('opsz','Optical Size',9,13,72)):
        x=AxisDescriptor();x.map=[(9,9),(13,13),(40,57.25),(72,72)] if tag=='opsz' else [];x.tag,x.name,x.minimum,x.default,x.maximum=tag,name,a,b,c;d.addAxis(x)
    for k in KS:
        s=SourceDescriptor();s.path=os.path.abspath(f'{PRE}-{k}.ttf');s.name=k;s.familyName='Grassfield Sans';s.location=dict(zip(('Weight','Optical Size'),LOC[k]))
        d.addSource(s)
    from fontTools.designspaceLib import InstanceDescriptor
    for w,nm in((100,'Thin'),(200,'ExtraLight'),(300,'Light'),(400,'Regular'),(500,'Medium'),(600,'SemiBold'),(700,'Bold'),(800,'ExtraBold'),(900,'Black')):
        i=InstanceDescriptor();i.familyName='Grassfield Sans';i.styleName=(nm+' Italic').replace('Regular Italic','Italic') if IT else nm;i.postScriptFontName='GrassfieldSans-'+(nm+('Italic' if IT else '')).replace('RegularItalic','Italic');i.location={'Weight':w,'Optical Size':13};d.addInstance(i)
    vf,_,_=varLib.build(d);finish(vf);O='GrassfieldSans'+('-Italic' if IT else '')+'-VF';vf.save(O+'.ttf');vf.flavor='woff2';vf.save(O+'.woff2')
    print(O,'glyphs',len(vf.getGlyphOrder()),'characters',len(vf.getBestCmap()),'axes',[(a.axisTag,a.minValue,a.defaultValue,a.maxValue) for a in vf['fvar'].axes],'classes',len(CL),len(CR),'pairs',len(pairs),'ttf KB',os.path.getsize(O+'.ttf')//1024,'woff2 KB',os.path.getsize(O+'.woff2')//1024)
