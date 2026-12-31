"""Assembles the letters (skeleton + dots) in their four forms and writes the variable font.   python font.py"""
from arab import *
import unicodedata as U2
R_,D_='R','D'
TAB='''0621 hamza U|0622 alef R maddah|0623 alef R hamzaabove|0624 waw R hamzaabove|0625 alef R hamzabelow|0626 yeh D hamzaabove|0627 alef R|0628 beh D dot1b|0629 heh R dot2|062a beh D dot2|062b beh D dot3|062c hah D dot1b|062d hah D|062e hah D dot1|062f dal R|0630 dal R dot1|0631 reh R|0632 reh R dot1|0633 seen D|0634 seen D dot3|0635 sad D|0636 sad D dot1|0637 tah D|0638 tah D dot1|0639 ain D|063a ain D dot1|063b keheh D dot2|063c keheh D dot3b|063d fyeh D vabove|0641 feh D dot1|0642 qaf D dot2|0643 kaf D|0644 lam D|0645 meem D|0646 noon D dot1|0647 heh D|0648 waw R|0649 yeh D|064a yeh D dot2b|066e beh D|066f qaf D|0671 alef R wasla|0679 beh D tahabove|067a beh D dot2v|067b beh D dot2vb|067c beh D dot2 ringbelow|067d beh D dot3i|067e beh D dot3b|067f beh D dot4|0680 beh D dot4b|0681 hah D hamzaabove|0682 hah D dot2v|0683 hah D dot2b|0684 hah D dot2vb|0685 hah D dot3|0686 hah D dot3b|0687 hah D dot4b|0688 dal R tahabove|0689 dal R ringbelow|068a dal R dot1b|068b dal R tahabove dot1b|068c dal R dot2|068d dal R dot2b|068e dal R dot3|068f dal R dot3i|0690 dal R dot4|0691 reh R tahabove|0692 reh R vabove|0693 reh R ringbelow|0694 reh R dot1b|0695 reh R vbelow|0696 reh R dot1 dot1b|0697 reh R dot2|0698 reh R dot3|0699 reh R dot4|069a seen D dot1 dot1b|069b seen D dot3b|069c seen D dot3 dot3b|069d sad D dot2b|069e sad D dot3|069f tah D dot3|06a0 ain D dot3|06a1 feh D|06a2 feh D dot1b|06a3 feh D dot1 dot1b|06a4 feh D dot3|06a5 feh D dot3b|06a6 feh D dot4|06a7 qaf D dot1|06a8 qaf D dot3|06a9 keheh D|06aa keheh D|06ab keheh D ringabove|06ac kaf D dot1|06ad kaf D dot3|06ae kaf D dot3b|06af gaf D|06b0 gaf D ringbelow|06b1 gaf D dot2|06b2 gaf D dot2b|06b3 gaf D dot2vb|06b4 gaf D dot3|06b5 lam D vabove|06b6 lam D dot1|06b7 lam D dot3|06b8 lam D dot3b|06b9 noon D dot1 dot1b|06ba noon D|06bb noon D tahabove|06bc noon D dot1 ringbelow|06bd noon D dot3|06be hehd D|06bf hah D dot1 dot3b|06c0 heh R hamzaabove|06c1 hehg D|06c2 hehg D hamzaabove|06c3 heh R dot2|06c4 waw R ringabove|06c5 waw R stroke|06c6 waw R vabove|06c7 waw R damma|06c8 waw R alefabove|06c9 waw R viabove|06ca waw R dot2|06cb waw R dot3|06cc fyeh D dot2b|06cd yeh R tailbelow|06ce yeh D vabove|06cf waw R dot1|06d0 yeh D dot2vb|06d1 yeh D dot3b|06d2 barree R|06d3 barree R hamzaabove|06d5 heh R|06ee dal R viabove|06ef reh R viabove|06fa seen D dot3 dot1b|06fb sad D dot1 dot1b|06fc ain D dot1 dot1b|06ff heh D viabove|0751 beh D dot3 dot1b|0752 beh D dot3ib|0753 beh D dot2 dot3ib|0754 beh D dot1 dot2b|0755 beh D vibelow|0756 beh D vabove|0757 hah D dot2|0758 hah D dot3ib|0759 dal R tahabove dot2vb|075a dal R vibelow|075b reh R stroke|075c seen D dot4|075d ain D dot2|075e ain D dot3i|075f ain D dot2v|0760 feh D dot2b|0761 feh D dot3ib|0762 keheh D dot1|0763 keheh D dot3|0764 keheh D dot3ib|0765 meem D dot1|0766 meem D dot1b|0767 noon D dot2b|0768 noon D dot1 tahabove|0769 noon D vabove|076a lam D stroke|076b reh R dot2v|076c reh R hamzaabove|076d seen D dot2v|08a0 beh D vbelow|08a1 beh D dot1b hamzaabove|08a2 hah D dot2b|08a3 tah D dot2|08a4 feh D dot3 dot1b|08a5 qaf D dot1b|08a7 meem D dot3|08a8 yeh D hamzaabove dot2b|08a9 yeh D dot1 dot2b|08ae dal R dot3b|08af sad D dot3b|08b2 reh R dot1 vabove|08b4 keheh D dot1b'''
LET={}
for e in TAB.split('|'):
    a=e.split();LET[int(a[0],16)]=(a[1],a[2],a[3:])
SK=dict(fyeh='yeh',gaf='keheh',hehg='heh')
def skel(s,f):
    if s=='fyeh' and f in('init','medi') or s in('yeh','noon') and f in('init','medi'):return 'beh.'+f
    if s=='qaf' and f in('init','medi'):return 'feh.'+f
    if s=='hehg' and f in('init','medi'):return 'beh.'+f
    return f'{SK.get(s,s)}.{f}'
def ink(cs):z=[a for p in cs for a in flat(p,12)];return [f(a[i] for a in z) for i,f in((0,min),(0,max),(1,min),(1,max))]
def mk(k):
    q=dict(draw.M[k]);G,M,F,K_=shapes(q);room=q['room'];ms={};AN={};SKL={};L=latin(k);mr=lambda cs:draw.mir(cs,0)
    M['viabove']=draw.flip(M['vabove'],0);yy=ink(M['viabove']);M['viabove']=draw.mv(M['viabove'],0,64-yy[2]);M['vibelow']=draw.flip(M['vbelow'],0);yy=ink(M['vibelow']);M['vibelow']=draw.mv(M['vibelow'],0,-64-yy[3]);d=K_['d']
    pos={}
    for n,(cs,W,t,l) in G.items():  # white at the free sides
        f=n.split('.')[-1];jl=f in('init','medi') or n=='tatweel';jr=f in('fina','medi') or n=='tatweel';x0,x1,lb,rb=bearings(cs,q,-40,q['X']*(1.25 if n[:3] in('ale','lam','kaf','keh','tah') else .72),room=.92,cut=.62);i0,i1,*_=ink(cs)
        lb=max(lb,(x0-i0)-room*.35);sh=0 if jl else lb-x0;adv=W+sh if jr else x1+sh+max(rb,(i1-x1)-room*.35);pos[n]=(sh,adv);SKL[n]=([p.moved(sh) for p in cs],adv,(t[0]+sh,t[1]),(l[0]+sh,l[1]))
    def letter(s,f,mk_):
        n=skel(s,f);cs,adv,t,l=SKL[n];cs=list(cs);tx,ty=t;lx,ly=l
        if s=='gaf':cs+=[p.moved(tx-10,ty-44) for p in M['gafbar']];ty+=112
        if s=='hehg' and f in('init','medi') and 'tailbelow' not in mk_:mk_=[*mk_,'tailbelow']
        if s=='fyeh' and f in('isol','fina') and mk_==['dot2b']:mk_=[]
        if s=='noon' and f in('init','medi') and 0:pass
        for m in mk_:
            b_=M[m];below=ink(b_)[3]<0 or m in('tailbelow',)
            if m=='stroke':x,y={'waw':(tx-pos[n][0]*0-6,18),'reh':(lx+40,60),'lam':(tx,ty*.62)}.get(s,(tx,ty*.5));cs+=[p.moved(x,y) for p in b_];continue
            if below:
                if s=='hah' and f in('isol','fina'):
                    e=ink(b_);W=adv;x,y=lx+34,-92-(e[2]+e[3])/2;cs+=[p.moved(x,y) for p in b_];continue
                y=ly+(24 if ly<-60 else 10);cs+=[p.moved(lx,y) for p in b_];ly=min(ly,ink([p.moved(0,y) for p in b_])[2])
            else:
                if s in('kaf',) and f in('isol','fina'):y=ty-10
                else:y=ty-12
                cs+=[p.moved(tx,y) for p in b_];ty=ink([p.moved(0,y) for p in b_])[3]
        return cs,adv,(tx,ty),(lx,ly)
    base={};KG={}
    for u,(s,j,mk_) in LET.items():
        for f in {'U':('isol',),'R':('isol','fina'),'D':('isol','fina','init','medi')}[j]:
            n='uni%04X'%u+('' if f=='isol' else '.'+f);cs,adv,t,l=letter(s,f,mk_);ms[n]=(cs,adv);AN[n]=(t,l);kk='_'.join([skel(s,f),*[x for x in mk_ if x in BELOW or s in('alef','lam','reh','dal','feh')]]);base[n]=kk;KG.setdefault(kk,(cs,adv))
    for u,mk_ in((0x622,['maddah']),(0x623,['hamzaabove']),(0x625,['hamzabelow']),(0x627,[]),(0x671,['wasla'])):
        for f in('isol','fina'):
            cs,adv,t,l=letter('lamalef',f,mk_);n='lamalef%04X'%u+('' if f=='isol' else '.fina');ms[n]=(cs,adv);tw=G['lamalef.'+f];AN[n]=((t,l),((adv-60-(54 if f=='fina' else 0),K_['Ah']+30),(adv*.62,0)));base[n]='lamalef.'+f+''.join('_'+x for x in mk_);KG.setdefault(base[n],(cs,adv))
    cs,adv,*_=SKL['tatweel'];ms['uni0640']=(cs,300);AN['uni0640']=((150,2*K_['hb']+60),(150,0));base['uni0640']='tatweel'
    for n in MARKS:ms[n]=(M[n],0)
    tab=round((262+K_['hb']*0+max(0,K_['hb']-41)*1.3)*q['w']*1.42+room*1.1)
    for i in range(10):
        for u,n in((0x660+i,f'f{i}'),(0x6f0+i,f'p{i}' if i in(4,5,6) else f'f{i}')):
            cs,W=F[n];z=ink(cs);ms['uni%04X'%u]=([p.moved((tab-z[0]-z[1])/2) for p in cs],tab)
    for u,n in((0x60c,'comma'),(0x61b,'semicolon')):cs,adv=L[n];z=ink(cs);ms['uni%04X'%u]=(draw.rot(cs,adv,(z[2]+z[3]) if n=='semicolon' else 118),adv)
    if 1:cs,adv=L['semicolon'];z=ink(cs);ms['uni061B']=(draw.mv(draw.rot(cs,adv,0),0,z[3]),adv);cs,adv=L['comma'];z=ink(cs);ms['uni060C']=(draw.mv(draw.rot(cs,adv,0),0,z[3]),adv)
    cs,adv=L['question'];ms['uni061F']=(draw.mir(cs,adv),adv);cs,adv=L['period'];ms['uni06D4']=(list(cs),adv);H=K_['H'];hv=K_['hv'];W=300*q['w']+room;ms['uni066A']=(stroke([(room*.6+30,0,60,hv*.8),(W-room*.6-30,H,60,hv*.8)])+[p.moved(room*.6+d,H-d) for p in dmd(d)]+[p.moved(W-room*.6-d,d) for p in dmd(d)],W)
    cs,adv=L['comma'];ms['uni066B']=(list(cs),adv);ms['uni066C']=([p.moved(0,H-60) for p in cs],adv);ms['uni066D']=L['asterisk']
    ms.update(L);return k,(ms,AN,base,KG,K_)
def dmd(d):return [P(-d,0).l(-d*.09,d*.98).l(d,d*.09).l(d*.09,-d*.98)]
MARKS={'fathatan':0x64b,'dammatan':0x64c,'kasratan':0x64d,'fatha':0x64e,'damma':0x64f,'kasra':0x650,'shadda':0x651,'sukun':0x652,'maddah':0x653,'hamzaabove':0x654,'hamzabelow':0x655,'alefbelow':0x656,'vabove':0x65a,'viabove':0x65b,'alefabove':0x670,'tahabove':0x615}
LOWM_={'kasratan','kasra','hamzabelow','alefbelow'}
def cps():
    r={}
    for n in LATIN:
        if n in UN:r[n]=[UN[n]]
    for u in[*LET,0x640,0x60c,0x61b,0x61f,0x66a,0x66b,0x66c,0x66d,0x6d4,*range(0x660,0x66a),*range(0x6f0,0x6fa)]:r['uni%04X'%u]=[u]
    for n,u in MARKS.items():r[n]=[u]
    r['uni061F'].append(0x2e2e)
    for cp in[*range(0xfb50,0xfbe9),*range(0xfbfc,0xfc00),*range(0xfe80,0xfefd)]:  # old presentation forms, for programs that do not join letters
        dc=U2.decomposition(chr(cp)).split()
        if len(dc)==2 and int(dc[1],16) in LET:
            f=dc[0][1:-1];n='uni'+dc[1]+{'isolated':'','final':'.fina','initial':'.init','medial':'.medi'}[f]
            if f in('isolated','final') or LET[int(dc[1],16)][1]=='D':r[n].append(cp) if n in r else r.setdefault(n,[]).append(cp)
        elif len(dc)==3 and dc[1]=='0644' and int(dc[2],16) in(0x622,0x623,0x625,0x627):r.setdefault('lamalef'+dc[2]+('' if dc[0]=='<isolated>' else '.fina'),[]).append(cp)
    return r
BELOW={'dot1b','dot2b','dot3b','dot4b','dot2vb','dot3ib','ringbelow','vbelow','vibelow','hamzabelow'}
def kerns(SKL,q):
    """letters that do not join their left neighbour, measured on the drawing so that every pair keeps the same white"""
    Rg=[n for n in SKL if n.split('.')[0] in('alef','dal','reh','waw','heh','lamalef','hamza','barree') and n.split('.')[1].split('_')[0] in('isol','fina')]+[n for n in SKL if n.split('.')[0] in('beh','noon','yeh','meem','qaf','hah','ain','feh','seen','sad','kaf','keheh','lam','tah') and n.split('.')[1].split('_')[0] in('isol','fina')]
    Lf=[n for n in SKL if n.split('.')[1].split('_')[0] in('isol','init')];Lp={n:prof2(SKL[n][0])[0] for n in Rg};Rp={n:SKL[n][1]-prof2(SKL[n][0])[1] for n in Lf};out={}
    from scipy.ndimage import minimum_filter1d as mf
    for a in Rg:
        l=mf(np.where(np.isnan(Lp[a]),400,Lp[a]),61)
        for b in Lf:
            r=np.where(np.isnan(Rp[b]),400,Rp[b]);s=l+r;c=np.nanmin(s);tg=max(q['room']*.92,46);k=0
            if c<tg:k=tg-c
            elif c>tg*1.35:k=-min((c-tg*1.35)*.75,72)
            if abs(k)>=6:out[a,b]=round(k)
    return out
def fea(k,D):
    ms,AN,base,SKL,K_=D;q=draw.M[k];s='languagesystem DFLT dflt;\nlanguagesystem arab dflt;\n'+''.join(f'languagesystem arab {l};\n' for l in('ARA ','FAR ','URD ','KUR ','SND ','UYG ','HAU ','FUL ','PAS '))
    tp=[n for n in MARKS if n not in LOWM_];lw=[n for n in MARKS if n in LOWM_];s+=''.join(f'markClass {n} <anchor 0 0> @TP;\n' for n in tp)+''.join(f'markClass {n} <anchor 0 0> @BT;\n' for n in lw)
    for f in('fina','medi','init'):
        z=[(n[:-5],n) for n in ms if n.endswith('.'+f) and n.startswith('uni')];s+=f'feature {f} {{\n  sub [{" ".join(a for a,_ in z)}] by [{" ".join(b for _,b in z)}];\n}} {f};\n'
    s+='@AM=['+' '.join(MARKS)+'];\nfeature rlig {\n  lookupflag IgnoreMarks;\n'
    lams=[u for u,(sk,_,m) in LET.items() if sk=='lam' and not m]
    for a in('0622','0623','0625','0627','0671'):s+=f'  sub uni0644.init uni{a}.fina by lamalef{a};\n  sub uni0644.medi uni{a}.fina by lamalef{a}.fina;\n'
    s+='} rlig;\nfeature mark {\n'
    for n,a in AN.items():
        if n.startswith('lamalef'):
            (t,l),(t2,l2)=a;s+=f'  pos ligature {n} <anchor {round(t2[0])} {round(t2[1])}> mark @TP <anchor {round(l2[0])} {round(l2[1])}> mark @BT ligComponent <anchor {round(t[0])} {round(t[1])}> mark @TP <anchor {round(l[0]-60)} {round(l[1])}> mark @BT;\n'
        else:t,l=a;s+=f'  pos base {n} <anchor {round(t[0])} {round(max(t[1],K_["th"]*1.0))}> mark @TP <anchor {round(l[0])} {round(l[1]+ (20 if l[1]<-60 else 0))}> mark @BT;\n'
    s+='} mark;\nfeature mkmk {\n'
    for n in tp:s+=f'  pos mark {n} <anchor 0 {round(ink(ms[n][0])[3]-30)}> mark @TP;\n'
    for n in lw:s+=f'  pos mark {n} <anchor 0 {round(ink(ms[n][0])[2]+30)}> mark @BT;\n'
    return s+'} mkmk;\n',kerns(SKL,q)
if __name__=='__main__':
    with Pool(4) as po:R=dict(po.map(mk,KSX));fs=dict(zip(KSX,po.starmap(fea,[(k,R[k]) for k in KSX])))
    base=R['t4'][2];A=sorted({a for f in fs.values() for a,_ in f[1]});inv={}
    for n,b in base.items():inv.setdefault(b,[]).append(n)
    A=[a for a in A if a in inv];B_=[b for b in sorted({b for f in fs.values() for _,b in f[1]}) if b in inv];txt={}
    for k in KSX:
        d=fs[k][1];s=fs[k][0]+''.join(f'@KA{i}=[{" ".join(inv[a])}];\n' for i,a in enumerate(A))+''.join(f'@KB{i}=[{" ".join(inv[b])}];\n' for i,b in enumerate(B_))+'feature kern {\n  lookupflag IgnoreMarks;\n'
        for i,a in enumerate(A):
            for j,b in enumerate(B_):
                if any((a,b) in f[1] for f in fs.values()):v=d.get((a,b),0);s+=f'  pos @KA{i} @KB{j} <{v} 0 {v} 0>;\n'
        txt[k]=s+'} kern;\n'
    build_vf('Grassfield Sans Arabic','GrassfieldSansArabic',{k:R[k][0] for k in KSX},cps(),lambda k,m:txt[k],KSX,pre='a')
