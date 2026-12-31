# Signs for terminals: box drawing, blocks, braille, Powerline. They fill the cell from edge to edge, so lines join.
import unicodedata as _U
YT,YB,CX_,CY_=968,-242,300,363
def poly(*z):
    z=[(z[i],z[i+1]) for i in range(0,len(z),2)];a=sum(p[0]*q[1]-q[0]*p[1] for p,q in zip(z,z[1:]+z[:1]))
    if a>0:z=z[::-1]
    return [('moveTo',[z[0]])]+[('lineTo',[p]) for p in z[1:]]+[('closePath',[])]
def rc(x0,y0,x1,y1):return poly(x0,y0,x0,y1,x1,y1,x1,y0)
def arms(name):
    D={};first=None
    for cl in name.split(' AND '):
        w=cl.split();s=[x for x in w if x in('LIGHT','HEAVY','DOUBLE','SINGLE')];s={'LIGHT':1,'SINGLE':1,'HEAVY':2,'DOUBLE':3}[s[0]] if s else first;first=first or s
        for x in w:
            for y in {'HORIZONTAL':('LEFT','RIGHT'),'VERTICAL':('UP','DOWN')}.get(x,(x,) if x in('LEFT','RIGHT','UP','DOWN') else ()):D[y]=s
    return D
def box(D):
    def f(q):
        L=round(q['T']*.92);th={1:L,2:round(L*1.9)+20,3:round(L*.86)};g=round(L*.95+38);out=[]
        lap=lambda A:[(a,b,st or -6) for a,b,st in A]  # strokes that meet in the centre overlap a little: no hairline between them
        def arm(a,b,pa,pb):  # a: this arm, b: the opposite one, pa / pb: perpendicular arms on the + and - side; coordinates run from the centre outwards
            s=D.get(a,0);o=D.get(b,0);u,d=D.get(pa,0),D.get(pb,0);v=max(u,d);r=[]
            if not s:return r
            if s<3:
                if v==3:st=0 if o else g if u and d else -g-th[3]/2
                else:st=-(th[v]/2 if v else 0) if not o or o!=s else 0
                if v and v<3 and o and s!=o:st=min(0,-th[v]/2) if s>o else 0
                r.append((-th[s]/2,th[s]/2,st))
            else:
                for sg,near,far in((1,u,d),(-1,d,u)):
                    if v==3:st=g-th[3]/2 if near else (0 if o else -g-th[3]/2)
                    elif v:st=0 if o else -th[v]/2
                    else:st=0
                    r.append((sg*g-th[3]/2,sg*g+th[3]/2,st))
            return r
        for a0,a1,st in lap(arm('RIGHT','LEFT','UP','DOWN')):out.append(rc(CX_+st,CY_+a0,CELL,CY_+a1))
        for a0,a1,st in lap(arm('LEFT','RIGHT','UP','DOWN')):out.append(rc(0,CY_+a0,CX_-st,CY_+a1))
        for a0,a1,st in lap(arm('UP','DOWN','RIGHT','LEFT')):out.append(rc(CX_+a0,CY_+st,CX_+a1,YT))
        for a0,a1,st in lap(arm('DOWN','UP','RIGHT','LEFT')):out.append(rc(CX_+a0,YB,CX_+a1,CY_-st))
        return out
    return f
def dash(n,heavy,vert):
    def f(q):
        t=round(q['T']*.92);t=round(t*1.9)+20 if heavy else t;H=YT-YB if vert else CELL;u=H/n;gp=u*.30
        return [rc(CX_-t/2,YB+i*u+gp/2,CX_+t/2,YB+(i+1)*u-gp/2) if vert else rc(i*u+gp/2,CY_-t/2,(i+1)*u-gp/2,CY_+t/2) for i in range(n)]
    return f
def arc(sx,sy):  # from the side sx to the side sy
    def f(q):
        t=round(q['T']*.92)/2;r=250;k=.4142;P0=lambda x,y:(CX_+sx*x,CY_+sy*y)
        def bow(R):return [(r-0,r-R),(r-R*k,r-R),(r-R*.7071,r-R*.7071),(r-R,r-R*k),(r-R,r)]  # quarter seen from the corner (r,r)
        o=bow(r+t);i=bow(r-t)[::-1];X=300;Y=YT-CY_ if sy>0 else CY_-YB
        c=[('moveTo',[P0(X,-t)]),('lineTo',[P0(*o[0])]),('qCurveTo',[P0(*o[1]),P0(*o[2])]),('qCurveTo',[P0(*o[3]),P0(*o[4])]),('lineTo',[P0(-t,Y)]),('lineTo',[P0(t,Y)]),('lineTo',[P0(*i[0])]),('qCurveTo',[P0(*i[1]),P0(*i[2])]),('qCurveTo',[P0(*i[3]),P0(*i[4])]),('lineTo',[P0(X,t)]),('closePath',[])]
        return [c if sx*sy<0 else back(c)]
    return f
def back(c):
    p=[];cur=c[0][1][0]
    for op,a in c[1:-1]:p.append((op,[cur,*a]));cur=a[-1]
    out=[('moveTo',[cur])]
    for op,a in p[::-1]:out.append((op,a[::-1][1:]))
    return out+[('closePath',[])]
def dg(up,dn):
    def f(q):
        t=round(q['T']*.92)*.56;o=[]
        if up:o.append(poly(0,YB,0,YB+t*2.2,CELL-t,YT,CELL,YT,CELL,YT-t*2.2,t,YB))
        if dn:o.append(poly(0,YT,t,YT,CELL,YB+t*2.2,CELL,YB,CELL-t,YB,0,YT-t*2.2))
        return o
    return f
BOX={}
for cp in range(0x2500,0x2580):
    nm=_U.name(chr(cp))[13:]
    if 'DASH' in nm:BOX[cp]=dash({'DOUBLE':2,'TRIPLE':3,'QUADRUPLE':4}[nm.split()[1]],'HEAVY' in nm,'VERTICAL' in nm)
    elif 'ARC' in nm:BOX[cp]=arc(1 if 'RIGHT' in nm else -1,1 if ' UP' in nm else -1)
    elif 'DIAGONAL' in nm:BOX[cp]=dg('RIGHT TO LOWER' in nm or 'CROSS' in nm,'LEFT TO LOWER' in nm or 'CROSS' in nm)
    else:BOX[cp]=box(arms(nm))
R_=lambda *r:lambda q:[rc(*x) for x in r]
hh=YT-YB;ye=lambda n:YB+hh*n/8;xe_=lambda n:CELL*n/8
BOX[0x2580]=R_((0,ye(4),CELL,YT))
for i in range(1,9):BOX[0x2580+i]=R_((0,YB,CELL,ye(i)))
for i in range(7,0,-1):BOX[0x2590-i]=R_((0,YB,xe_(i),YT))
BOX[0x2590]=R_((xe_(4),YB,CELL,YT));BOX[0x2594]=R_((0,ye(7),CELL,YT));BOX[0x2595]=R_((xe_(7),YB,CELL,YT))
def shade(k):
    def f(q):
        o=[];n,m=8,16;w,h=CELL/n,hh/m
        for i in range(n):
            for j in range(m):
                on=(i%2==0 and j%2==0) if k==1 else (i+j)%2==0 if k==2 else not(i%2==1 and j%2==1)
                if on:o.append(rc(i*w,YB+j*h,(i+1)*w,YB+(j+1)*h))
        return o
    return f
for k in(1,2,3):BOX[0x2590+k]=shade(k)
QD=dict(a=(0,ye(4),300,YT),b=(300,ye(4),CELL,YT),c=(0,YB,300,ye(4)),d=(300,YB,CELL,ye(4)))
for cp,s in zip(range(0x2596,0x25a0),'c d a acd ad abc abd b bc bcd'.split()):BOX[cp]=R_(*[QD[x] for x in s])
def braille(b):
    def f(q):
        r=70;o=[]
        for i,(cx,cy) in enumerate([(0,0),(0,1),(0,2),(1,0),(1,1),(1,2),(0,3),(1,3)]):
            if b>>i&1:x=150+300*cx;y=YT-hh*(cy+.5)/4;o.append(poly(x-r,y,x,y+r,x+r,y,x,y-r))
        return o
    return f
for b in range(256):BOX[0x2800+b]=braille(b)
def line_(a,b,c,d,t):
    l=math.hypot(c-a,d-b);nx,ny=-(d-b)/l*t/2,(c-a)/l*t/2;return poly(a+nx,b+ny,c+nx,d+ny,c-nx,d-ny,a-nx,b-ny)
BOX[0xe0b0]=lambda q:[poly(0,YB,0,YT,CELL,CY_)];BOX[0xe0b2]=lambda q:[poly(CELL,YB,CELL,YT,0,CY_)]
BOX[0xe0b1]=lambda q:[(lambda t:poly(0,YT,t,YT,CELL,CY_,t,YB,0,YB,CELL-t,CY_))(q['T']*.9)];BOX[0xe0b3]=lambda q:[(lambda t:poly(CELL,YT,CELL-t,YT,0,CY_,CELL-t,YB,CELL,YB,t,CY_))(q['T']*.9)]
def half(s,fill):
    def f(q):
        X=(lambda x:x) if s>0 else (lambda x:CELL-x);h=hh/2;k=.4142;w=CELL
        def bow(w,h):return [(X(0),CY_+h),(X(w*k),CY_+h),(X(w*.7071),CY_+h*.7071),(X(w),CY_+h*k),(X(w),CY_),(X(w),CY_-h*k),(X(w*.7071),CY_-h*.7071),(X(w*k),CY_-h),(X(0),CY_-h)]
        o=bow(w,h);c=[('moveTo',[o[0]])]+[('qCurveTo',[o[i],o[i+1]]) for i in(1,3,5,7)]
        if not fill:t=q['T']*.9;i_=bow(w-t,h-t)[::-1];c+=[('lineTo',[i_[0]])]+[('qCurveTo',[i_[i],i_[i+1]]) for i in(1,3,5,7)]
        c+=[('closePath',[])];return [c if s>0 else back(c)]
    return f
BOX[0xe0b4]=half(1,1);BOX[0xe0b5]=half(1,0);BOX[0xe0b6]=half(-1,1);BOX[0xe0b7]=half(-1,0)
def branch(q):
    t=q['T']*.95;r=t*.55+44;d=lambda x,y:poly(x-r,y,x,y+r,x+r,y,x,y-r);return [d(180,40),d(180,680),d(430,560),rc(180-t/2,40,180+t/2,680),line_(430,560,430,400,t),line_(430-t*.0,400+t*.3,180,230,t)]
def lock(q):
    t=q['T']*.95;o=[rc(110,0,490,380)];return o+[rc(170,380,170+t,560),rc(430-t,380,430,560),poly(170,555,170,600,235,680,365,680,430,600,430,555,430-t,555,430-t,600-t*.25,365-t*.42,680-t,235+t*.42,680-t,170+t,600-t*.25,170+t,555)]
BOX[0xe0a0]=branch;BOX[0xe0a2]=lock
