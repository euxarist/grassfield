"""Editable sources for a type designer: 8 UFO masters and one designspace, with cubic outlines, components, anchors and kerning groups.
   python ufo.py OUT            (IT=1 for the italic)
   The pair-by-pair corrections that keep accented letters from touching their neighbours are made by make.py and are not written here."""
import sys,os,math,shutil
from make import *
import make
from fontTools.agl import UV2AGL,toUnicode
import defcon
from fontTools.pens.pointPen import ReverseContourPointPen
from fontTools.designspaceLib import InstanceDescriptor
OUT=sys.argv[1];FAMILY='Grassfield Sans';BASE='GrassfieldSans'+('Italic' if IT else '')
STY={'t1':'Text Thin','t4':'Text Regular','t9':'Text Black','x1':'Large Thin','x4':'Large Regular','x9':'Large Black','s4':'Micro Regular','s9':'Micro Black'}
def names(R):  # working names -> names that font editors know
    new={};used=set()
    for n,v in R.items():
        if not v['un']:continue
        c=v['un'][0];a=UV2AGL.get(c);t=toUnicode(n)
        z=n if len(n)==1 else a if a and a not in used and '.' not in n else n if '_' not in n and not n.startswith('uni') and (not t or t==chr(c)) else 'uni%04X'%c
        if z in used:z='uni%04X'%c
        assert z not in used,(n,z);used.add(z);new[n]=z
    for n in R:
        if n not in new:
            b,_,e=n.partition('.');z=new.get(b,b.replace('_',''))+('.'+e if e else '');assert z not in used,(n,z);used.add(z);new[n]=z
    return new
def smooths(cs):  # True where a node is smooth in every master
    out=[]
    for i in range(len(cs[0])):
        ok=True
        for c in cs:
            n=len(c)
            if c[i][1] is None or (c[i-1][1] is not None and c[(i+1)%n][1] is not None):ok=False;break
            a,b,d=c[i-1][0],c[i][0],c[(i+1)%n][0];u=(b[0]-a[0],b[1]-a[1]);w=(d[0]-b[0],d[1]-b[1]);lu,lw=math.hypot(*u),math.hypot(*w)
            if lu<1 or lw<1 or abs(math.degrees(math.atan2(u[0]*w[1]-u[1]*w[0],u[0]*w[0]+u[1]*w[1])))>1.6:ok=False;break
        out.append(ok)
    return out
def points(sets):  # the same contour in every master -> lists of (point, type)
    close=all(math.dist(o[-1][-1],o[0][1])<.01 for o in sets);res=[]
    for ops in sets:
        L=[] if close else [(ops[0][1],'line')]
        for op in ops[1:]:L+=[(op[1],'line')] if op[0]=='L' else [(op[1],None),(op[2],None),(op[3],'curve')]
        res.append([L[-1]]+L[:-1] if close else L)
    return res
def one(a):
    k,m,PT,K,R,anc,var,let,CL,CR,nm,S=a;q=draw.M[k];X=q['X'];f=defcon.Font();i=f.info;w,o=LOC[k]
    i.familyName=FAMILY;i.styleName=STY[k]+(' Italic' if IT else '');i.unitsPerEm=1000;i.ascender=q['A'];i.descender=q['D'];i.xHeight=X;i.capHeight=q['C'];i.italicAngle=-9.5 if IT else 0;i.versionMajor=0;i.versionMinor=800;i.copyright='Copyright 2026 the Grassfield contributors'
    i.openTypeHheaAscender=i.openTypeOS2TypoAscender=ASC;i.openTypeHheaDescender=i.openTypeOS2TypoDescender=DSC;i.openTypeHheaLineGap=i.openTypeOS2TypoLineGap=0;i.openTypeOS2WinAscent=1100;i.openTypeOS2WinDescent=300;i.openTypeOS2VendorID='GRSF';i.openTypeOS2WeightClass=w;i.openTypeOS2Selection=[7];i.openTypeOS2Type=[];i.postscriptUnderlinePosition=-110;i.postscriptUnderlineThickness=60
    i.note='Drawn by program, outlines rounded to the unit. SIL Open Font License 1.1.';order=['.notdef'];cat={}
    g=f.newGlyph('.notdef');g=f['.notdef'];g.width=500;z=q['C'];pen=g.getPen()
    for pts in([(60,0),(440,0),(440,z),(60,z)],[(110,50),(110,z-50),(390,z-50),(390,50)]):pen.moveTo(pts[0]);[pen.lineTo(p) for p in pts[1:]];pen.closePath()
    for n,v in R.items():
        z=nm[n];f.newGlyph(z);g=f[z];g.width=v['adv'];g.unicodes=v['un'];order.append(z);pp=g.getPointPen();rp=ReverseContourPointPen(pp)  # outer contours counter-clockwise, as editors expect for cubic outlines
        if v['pc']:cat[z]='mark' if n.endswith('comb') else 'base'
        for s_,dx,dy in v['pc']:
            if s_!=n:pp.addComponent(nm[s_],(1,0,0,1,round(dx+dy*SL),round(dy)));continue
            for c,sm in PT[n]:
                rp.beginPath()
                for ((x,y),t),b in zip(c,sm):rp.addPoint((round(x+((y-X/2)*SL if n not in STRAIGHT else 0)),round(y)),t,smooth=b)
                rp.endPath()
    up,dn=(X/2)*SL,-(X/2)*SL;anchor=lambda n,a,x,y:f[nm[n]].appendAnchor(dict(name=a,x=round(x),y=round(y)))
    for n in let:x,y=anc[n];anchor(n,'top',x+y*SL+up,X+y);anchor(n,'bottom',x+dn,0)
    for n in m:
        if n.endswith('comb'):
            x=anc[n][0]
            if n in LOW:anchor(n,'_bottom',x+dn,0)
            else:s=STEP(m,n,q);anchor(n,'_top',x+up,X);anchor(n,'top',x+s*SL+up,X+s)
    G=[[],[]]
    for z,C_,s in((G[0],CL,1),(G[1],CR,2)):
        for c in C_:n=f'public.kern{s}.'+nm[BASES[c[0]]];f.groups[n]=[nm[y] for b in c for y in [BASES[b],*var.get(BASES[b],[])]];z.append(n)
    for a_,b_ in zip(*np.nonzero(S)):f.kerning[(G[0][a_],G[1][b_])]=int(K[a_,b_])
    import re;f.features.text=re.sub(r"(?<![\w@.])[A-Za-z][\w.]*",lambda z:nm.get(z[0],z[0]) if z[0] not in('feature','lookup','sub','by') else z[0],fea_subs(R,m))
    f.lib['public.glyphOrder']=order;f.lib['public.openTypeCategories']=cat;f.save(f'{OUT}/{BASE}-{STY[k].replace(" ","")}.ufo');return k,len(order),len(f.kerning)
if __name__=='__main__':
    if os.path.isdir(OUT) and all(z.endswith(('.ufo','.designspace')) for z in os.listdir(OUT)):shutil.rmtree(OUT)
    os.makedirs(OUT,exist_ok=True)
    with Pool(4) as po:
        ms=dict(po.map(master,KS));Ks=dict(zip(KS,po.starmap(kern,[(k,ms[k]) for k in KS])))
        PT={k:{} for k in KS}
        for n in ms['t4']:
            RR=[[] for _ in KS]
            for cs in zip(*[[p.oriented() for p in ms[k][n][0]] for k in KS]):
                L=points(cs);sm=smooths(L);[r.append((l,sm)) for r,l in zip(RR,L)]
            for k,r in zip(KS,RR):PT[k][n]=r
        CL,CR,Kc=clusters(Ks);S=sum((Kc[k]!=0) for k in KS)>0;todo=comps()
        flat_=lambda k:{n:[[('p',[pt for pt,_ in c])] for c,_ in PT[k][n]] for n in PT[k]}  # only the extents are read
        Rk={k:plan(k,ms[k],flat_(k),todo,TF[k[0]]) for k in KS};nm=names(Rk['t4'][0])
        print(po.map(one,[(k,ms[k],PT[k],Kc[k],*Rk[k],CL,CR,nm,S) for k in KS],1))
    d=DesignSpaceDocument()
    for tag,name,a,b,c in(('wght','Weight',100,400,900),('opsz','Optical Size',9,13,72)):
        x=AxisDescriptor();x.map=[(9,9),(13,13),(40,57.25),(72,72)] if tag=='opsz' else [];x.tag,x.name,x.minimum,x.default,x.maximum=tag,name,a,b,c;d.addAxis(x)
    for k in KS:
        s=SourceDescriptor();s.path=os.path.abspath(f'{OUT}/{BASE}-{STY[k].replace(" ","")}.ufo');s.filename=os.path.basename(s.path);s.name=k;s.familyName=FAMILY;s.styleName=STY[k]+(' Italic' if IT else '');s.location=dict(zip(('Weight','Optical Size'),LOC[k]))
        if k=='t4':s.copyInfo=s.copyLib=s.copyGroups=s.copyFeatures=True
        d.addSource(s)
    for w,n in((100,'Thin'),(200,'ExtraLight'),(300,'Light'),(400,'Regular'),(500,'Medium'),(600,'SemiBold'),(700,'Bold'),(800,'ExtraBold'),(900,'Black')):
        i=InstanceDescriptor();i.familyName=FAMILY;i.styleName=(n+' Italic').replace('Regular Italic','Italic') if IT else n;i.location={'Weight':w,'Optical Size':13};d.addInstance(i)
    d.write(f'{OUT}/{BASE}.designspace')
