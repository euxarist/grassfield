"""outlines of a symbol by layer, exact booleans (for SVG)"""
import sys,numpy as np,pathops
from sym import *
def path(cs):
    P=pathops.Path()
    pen=P.getPen()
    for c in cs:
        pen.moveTo(tuple(map(float,c[0][1])))
        for op in c[1:]:
            if op[0]=='L':pen.lineTo(tuple(map(float,op[1])))
            else:pen.curveTo(*[tuple(map(float,q)) for q in op[1:]])
        pen.closePath()
    return P
def un(ps):
    P=pathops.Path();pen=P.getPen()
    for p in ps:p.draw(pen)
    P.simplify(fix_winding=True,keep_starting_points=False);return P
def diff(a,b):return pathops.op(a,b,pathops.PathOp.DIFFERENCE)
def inter(a,b):return pathops.op(a,b,pathops.PathOp.INTERSECTION)
def d(P,n=2):
    o=[];f=lambda q:' '.join(('%.*f'%(n,v)).rstrip('0').rstrip('.').replace('-0.','-.') if abs(v)>1e-9 else '0' for v in q)
    for op,a in P.segments:
        if op=='moveTo':o.append('M'+f(a[0]))
        elif op=='lineTo':o.append('L'+f(a[0]))
        elif op=='curveTo':o.append('C'+' '.join(map(f,a)))
        elif op=='qCurveTo':
            a=list(a);cur=a[:]
            for i in range(len(a)-1):
                e=a[i+1] if i==len(a)-2 else ((a[i][0]+a[i+1][0])/2,(a[i][1]+a[i+1][1])/2);o.append('Q'+f(a[i])+' '+f(e))
        elif op in('closePath','endPath'):o.append('Z')
    return ''.join(o)
SL=dict(slash=[line((3.8,3.8),(20.2,20.2))])
def lerp(t,D):ks=sorted(D);return float(np.interp(t,ks,[D[k] for k in ks]))
import json,os
def width(s,wt):return lerp(wt,W) # one stroke for the whole set at each weight, with no exception
def pick(s,wt):return s['g'] if wt>=BOLD and s.get('g') else s
def layers(s,wt=400,mode='line',gap=None):
    """[(layer, path)]; mode line | fill. The mark laid over a form is cut out of it; a slash or a badge clears its own room"""
    s=pick(s,wt);w=width(s,wt);fl=lerp(wt,FL);L=[];K=[];g=gap if gap is not None else .95+w*.24;big=lambda seg,w:ring2(seg,w)[0]
    fr=[path([big(seg,w+2*g)]) for p in s['parts'] if (p.f or p.h) and not p.b and any(q.b for q in s['parts']) for seg,cl in p.sub if cl]
    def ext(c,p): # a cut that goes right through the filled form: the same curve, wide enough to leave it on both sides
        if not p.e:return c
        a,b=p.sub[0][0][0][0],p.sub[0][0][-1][3];m=(a[0]+b[0])/2;k=1+1.6*w/abs(b[0]-a[0]);return un([path([orient(x,1) for x in outline([[np.array([m+(q[0]-m)*k,q[1]]) for q in c] for c in sg],False,w,0)]) for sg,cl in p.sub])
    for p in s['parts']:
        if p.o and mode=='fill' or p.F and mode=='line':continue
        c=path(contours(p,w,fl))
        if mode=='fill' and p.k:c=ext(c,p);K.append(diff(un([c]),un(fr)) if p.b else c);continue
        if mode=='fill' and (p.f or p.F):c=un([c]+[path([big(seg,w if not p.F else .02)]) for seg,cl in p.sub if cl])
        if p.b:c=clean(diff(un([c]),un(fr)),w)
        L.append((p.layer,c))
    if K:
        k=un(K);L=[(l,diff(un([p]),k)) for l,p in L]
    m=s.get('mod')
    if m:
        if m=='slash':
            x=path([orient(c,1) for c in outline(SL['slash'],False,w,fl)]);z=path([orient(c,1) for c in outline([line((2.4,2.4),(21.6,21.6))],False,w+2*g,0)])
            if s['name'].startswith('wifi'):z=un([z,path([orient(c,1) for c in outline([line((.57,5.09),(10.68,15.2))],False,6.4,0)])]) # the three stubs left of the slash read as crumbs
        elif m=='badge!': # an upright mark and its dot, with a long room of their own
            x=path([orient(c,1) for c in outline([line((19.2,12.6),(19.2,17.4))],False,w*1.08,0)]);q=Part();q.kind='d';q.s=True;q.at=(19.2,20.9,1.35);x=un([x,path(contours(q,w,fl))]);z=path([orient(c,1) for c in outline([line((19.2,10.6),(19.2,23.4))],False,w+2*g+.8,0)])
        else:
            q=Part();q.kind='+';q.v=(18.8,18.2,3.7);q.s=q.f=False;x=path(contours(q,w,fl));z=path([orient(oval(18.8,18.2,3.7+g+w/2,3.7+g+w/2),1)])
        L=[(l,clean(diff(un([p]),z),w*(1.3 if m=="slash" else 1))) for l,p in L]+[(9,x)]
    out={}
    for l,p in L:out.setdefault(l,[]).append(p)
    return [(l,un(ps)) for l,ps in sorted(out.items())]
def clean(P,w):
    """drops the crumbs a cut leaves behind"""
    lim=w*w*1.15;keep=[c for c in P.contours if abs(c.area)>lim or not c.clockwise and abs(c.area)>.4]
    o=pathops.Path();pen=o.getPen()
    for c in keep:c.draw(pen)
    return o
