"""Common builder for the Hebrew and Arabic files: same axes, same metrics and same Latin punctuation as Grassfield Sans."""
import os,math,numpy as np
import make,draw
from make import *
KSX=['t4','t1','t9','x4','x1','x9']
def quads(ms,KS_):
    Q={k:{} for k in KS_}
    for n in ms[KS_[0]]:
        sets=[[p.oriented() for p in ms[k][n][0]] for k in KS_]
        if len({tuple(tuple(o[0] for o in c) for c in s) for s in sets})>1:raise SystemExit('structure '+n)
        for k in KS_:Q[k][n]=[]
        for cs in zip(*sets):
            res=[[] for _ in KS_];last=[None]*len(KS_)
            for j,ops in enumerate(zip(*cs)):
                t=ops[0][0]
                if t=='M':[r.append(('moveTo',[o[1]])) for r,o in zip(res,ops)]
                elif t=='L':
                    if j==len(cs[0])-1 and all(math.dist(o[1],c[0][1])<.01 for o,c in zip(ops,cs)):pass
                    else:[r.append(('lineTo',[o[1]])) for r,o in zip(res,ops)]
                else:
                    z=curves_to_quadratic([[l,*o[1:]] for l,o in zip(last,ops)],[.6]*len(KS_));[r.append(('qCurveTo',w[1:])) for r,w in zip(res,z)]
                last=[o[-1] for o in ops]
            for k,r in zip(KS_,res):Q[k][n].append(r+[('closePath',[])])
    return Q
def prof2(cs):  # both edges of every row, from 420 under the baseline to 1200 above it
    lo=mask([p.moved(0,120) for p in cs])[::-1];hi=mask([p.moved(0,-350) for p in cs])[::-1];r=np.vstack([lo,hi[680:]]);ys=r.any(1)
    return np.where(ys,r.argmax(1)-300.,np.nan),np.where(ys,1500-r[:,::-1].argmax(1)-300.,np.nan)
def bearings(cs,q,y0,y1,room=1.0,d=95,cut=.80):
    """side bearings from the white beside the letter between y0 and y1, as in the Latin"""
    L,R=prof(cs);a,b=L[int(y0)+4:int(y1)-4],R[int(y0)+4:int(y1)-4];ok=~np.isnan(a)
    if not ok.any():z=[p for c in cs for p in flat(c)];return min(p[0] for p in z),max(p[0] for p in z),q['room']*.5,q['room']*.5
    x0,x1=np.nanmin(a),np.nanmax(b);Fl=lambda z:np.where(np.isnan(z),d,z);l=np.minimum(Fl(a-x0),d).mean();r=np.minimum(Fl(x1-b),d).mean();T=(q['room']-q['V']*.10)*room
    return x0,x1,max(T-l*cut,q['room']*.14),max(T-r*cut,q['room']*.14)
LATIN='zero one two three four five six seven eight nine period comma colon semicolon exclam question parenleft parenright bracketleft bracketright braceleft braceright hyphen endash emdash slash quotesingle quotedbl quoteleft quoteright quotedblleft quotedblright guillemotleft guillemotright guilsinglleft guilsinglright percent plus minus equal less greater asterisk bullet periodcentered ellipsis underscore at numbersign ampersand bar backslash multiply divide degree Euro dollar sterling sheqel'.split()
def latin(k):
    m=master(k)[1];r=draw.M[k]['room'];out={}
    for n in LATIN:
        if n in m:
            cs,adv=m[n][:2]
            if n in('question','comma','semicolon'):  # no pair kerning here: keep the whole sign in its cell
                z=[a[0] for p in cs for a in flat(p)];a,b=min(z),max(z);e=max(r*.30,14);lo=max(0,e-a);cs=[p.moved(lo) for p in cs];adv=max(adv+lo,b+lo+e)
            out[n]=(cs,adv)
    return out
def build_vf(family,ps,ms,UNx,feaf,KS_,zero=(),sample=None,pre='h'):
    """ms: {master: {glyph: (contours, advance)}}; feaf(k, ms[k]) gives the feature text"""
    Q=quads(ms,KS_);SP={32:'space',0xa0:'nbspace'};ZW_=[0x200b,0x200c,0x200d,0x200e,0x200f,*range(0x202a,0x202f),*range(0x2066,0x206a),0x34f,0x61c]
    for k in KS_:
        q=draw.M[k];R={}
        for u,n in SP.items():R[n]=dict(pc=[],adv=q['sp'],un=[u])
        R['zerowidth']=dict(pc=[],adv=0,un=ZW_)
        for n,(cs,adv) in ms[k].items():R[n]=dict(pc=[(n,0,0)] if cs else [],adv=round(adv),un=UNx.get(n,[]))
        make.PRE=pre;build((k,None,Q[k],R,feaf(k,ms[k])))
    d=DesignSpaceDocument();op=len(KS_)>3
    for tag,name,a,b,c in(('wght','Weight',100,400,900),('opsz','Optical Size',13,13,72))[:2 if op else 1]:
        x=AxisDescriptor();x.map=[(13,13),(40,57.25),(72,72)] if tag=='opsz' else [];x.tag,x.name,x.minimum,x.default,x.maximum=tag,name,a,b,c;d.addAxis(x)
    for k in KS_:
        s=SourceDescriptor();s.path=os.path.abspath(f'{pre}-{k}.ttf');s.name=k;s.familyName=family;s.location=dict(zip(('Weight','Optical Size') if op else ('Weight',),LOC[k]));d.addSource(s)
    from fontTools.designspaceLib import InstanceDescriptor
    W=((100,'Thin'),(200,'XLight'),(300,'Light'),(400,'Regular'),(500,'Medium'),(600,'SemiBold'),(700,'Bold'),(800,'XBold'),(900,'Black'))
    for w,nm in W:
        i=InstanceDescriptor();i.familyName=family;i.styleName=nm;i.postScriptFontName=ps+'-'+nm;i.location={'Weight':w,**({'Optical Size':13} if op else {})};d.addInstance(i)
    f,_,_=varLib.build(d);make.KS=KS_;make.PRE=pre;finish(f);N=f['name'];f['head'].fontRevision=.801;N.setName('Version 0.801',5,3,1,0x409)
    for i,v in {1:family,2:'Regular',3:f'0.801;GRSF;{ps}-Regular',4:family,6:ps+'-Regular',25:ps}.items():N.setName(v,i,3,1,0x409)
    from fontTools.otlLib.builder import buildStatTable
    buildStatTable(f,[dict(tag='wght',name='Weight',values=[dict(value=v,name=n,**(dict(flags=2,linkedValue=700) if v==400 else {})) for v,n in W])]+([dict(tag='opsz',name='Optical Size',values=[dict(value=13,name='Text',flags=2)])] if op else [])+[dict(tag='ital',name='Italic',values=[dict(value=0,name='Roman',flags=2,linkedValue=1)])],macNames=False)
    O=ps+'-VF';f.save(O+'.ttf');g=TTFont(O+'.ttf');g.flavor='woff2';g.save(O+'.woff2');print(O,len(f.getGlyphOrder()),'glyphs',len(f.getBestCmap()),'characters',os.path.getsize(O+'.ttf')//1024,'KB');return f
