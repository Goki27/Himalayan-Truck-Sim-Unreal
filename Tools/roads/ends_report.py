"""Why do main roads (NH / SH / MDR) still have free ends? Classifies every free end of a class 0-2 road in the final network (not a pad arm, not
touching another road end): near a road at the same level, near a road at another level, facing another free end across a gap, short spur, dead end.
Writes Data/Generated/road_ends.json (x, y, category) for the sweeps. Usage: python -I Tools/roads/ends_report.py [roads.json]"""
import json, math, collections, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo
GEN = os.path.join(geo.ROOT, 'Data', 'Generated')
path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(GEN, 'kumaon_roads.json')
d=json.load(open(path))
R=d['roads']; J=d['junctions']
uid_idx={r['uid']:i for i,r in enumerate(R)}
arm={(uid_idx[u],sd) for j in J for u,sd in j['arms'] if u in uid_idx}
G=40.0
pg=collections.defaultdict(list)
for i,r in enumerate(R):
    p=np.asarray(r['pts']); dd=np.concatenate([[0],np.cumsum(np.hypot(*np.diff(p[:,:2],axis=0).T))])
    s=np.arange(0,dd[-1]+1e-6,3.0)
    for x,y,z in zip(np.interp(s,dd,p[:,0]),np.interp(s,dd,p[:,1]),np.interp(s,dd,p[:,2])): pg[(int(x//G),int(y//G))].append((i,x,y,z))
eg=collections.defaultdict(list)
for i,r in enumerate(R):
    for sd in (0,1):
        e=np.asarray(r['pts'][0] if sd==0 else r['pts'][-1]); eg[(int(e[0]//G),int(e[1]//G))].append((i,sd,e))
free=[]
for i,r in enumerate(R):
    if r['cls']>2 or r.get('structure'): continue
    for sd in (0,1):
        if (i,sd) in arm: continue
        e=np.asarray(r['pts'][0] if sd==0 else r['pts'][-1])
        joined=any(j!=i and math.hypot(f[0]-e[0],f[1]-e[1])<=1.5 for di in (-1,0,1) for dj in (-1,0,1) for j,s2,f in eg.get((int(e[0]//G)+di,int(e[1]//G)+dj),()))
        if joined: continue
        free.append((i,sd,e))
print('free main-road ends:',len(free))
cat=collections.Counter(); ex=collections.defaultdict(list); allrec=[]
for i,sd,e in free:
    r=R[i]; p=np.asarray(r['pts']); q=p[min(4,len(p)-1)] if sd==0 else p[max(len(p)-5,0)]
    h=e[:2]-q[:2]; h=h/max(np.hypot(*h),1e-9)
    L=float(np.hypot(*np.diff(p[:,:2],axis=0).T).sum())
    best=None
    for di in (-2,-1,0,1,2):
        for dj in (-2,-1,0,1,2):
            for j,x,y,z in pg.get((int(e[0]//G)+di,int(e[1]//G)+dj),()):
                if j==i: continue
                dd_=math.hypot(x-e[0],y-e[1])
                if best is None or dd_<best[0]: best=(dd_,j,z)
    part=None
    for di in (-2,-1,0,1,2):
        for dj in (-2,-1,0,1,2):
            for j,s2,f in eg.get((int(e[0]//G)+di,int(e[1]//G)+dj),()):
                if j==i or (j,s2) in arm: continue
                v=f[:2]-e[:2]; dv=float(np.hypot(*v))
                if dv<0.5 or dv>90: continue
                if float(h@(v/dv))>0.5 and (part is None or dv<part[0]): part=(dv,j,abs(float(f[2])-float(e[2])))
    if best is None: k='nothing near'
    else:
        dz=abs(best[2]-float(e[2]))
        if best[0]<=15 and dz<=3: k='near road (<=15 m) same level'
        elif best[0]<=15: k='near road (<=15 m) OTHER level (%s)'%('>6 m' if dz>6 else '3-6 m')
        elif part is not None: k='facing free end 15-90 m'
        else: k='far from everything (dead end)'
    if L<30: k+=' [short road <30 m]'
    cat[k]+=1; ex[k].append((round(float(e[0])),round(float(e[1])),r['cls'],round(L))); allrec.append(dict(x=round(float(e[0]),1), y=round(float(e[1]),1), cls=r['cls'], len=round(L), why=k))
for k,v in cat.most_common(): print('%4d  %s   e.g. %s'%(v,k,ex[k][:3]))

json.dump(allrec, open(os.path.join(GEN, 'road_ends.json'), 'w'))
