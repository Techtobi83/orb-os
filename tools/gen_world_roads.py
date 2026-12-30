#!/usr/bin/env python3
"""Make the world's main roads for the Orb: tools/pages/roads/v1/, 648 packets of 10 x 10 degrees.

    python tools/gen_world_roads.py <work dir> [<yyyymmdd of a Protomaps build>]

Copies zoom 7 (about 180 MB, once, kept in the work dir) out of Protomaps' daily world build, which
is OpenStreetMap data under the ODbL, takes motorway and trunk (and primary where there is little of
either), cuts it into the 1-degree tiles roads_sd.cpp reads, and packs those by tens of degrees:
b<lat>_<lon>.bin, named by the packet's south-west corner. Every packet exists, the empty ones too,
so a missing file is always a fault and never the sea. road_maps.cpp fetches and unpacks them.

Packet, little-endian: "RDB1", u16 tiles, then per tile i16 lat, i16 lon, u32 length, then the tiles
one after another, each in the format of tools/gen_road_tiles.py.
"""
import collections,datetime,gzip,math,os,pickle,struct,sys,time,urllib.request
from concurrent.futures import ThreadPoolExecutor
from multiprocessing import Pool

HERE=os.path.dirname(os.path.abspath(__file__))

UA={'User-Agent':'pmtiles-extract/1.0'}


# The archive: https://github.com/protomaps/PMTiles/blob/main/spec/v3/spec.md

class PM:
    def __init__(s,url):
        s.url=url; h=s.get(0,16384); assert h[:7]==b'PMTiles',h[:20]
        v=struct.unpack('<11Q',h[8:96]); s.root=v[0:2]; s.meta=v[2:4]; s.leaf=v[4:6]; s.data=v[6:8]
        s.icomp,s.tcomp,s.type,s.minz,s.maxz=h[97],h[98],h[99],h[100],h[101]
        s.dir=s.parse(h[s.root[0]:s.root[0]+s.root[1]]); s.leaves={}
    def get(s,o,n,tries=5):
        for k in range(tries):
            try:
                with urllib.request.urlopen(urllib.request.Request(s.url,headers={**UA,'Range':f'bytes={o}-{o+n-1}'}),timeout=60) as r:
                    d=r.read()
                    if r.status==206 and len(d)==n or o==0: return d
            except Exception as e:
                if k==tries-1: raise
            time.sleep(1+2*k)
        raise IOError('range')
    def parse(s,b):
        if s.icomp==2: b=gzip.decompress(b)
        p=0
        def vi():
            nonlocal p
            r=sh=0
            while 1:
                c=b[p]; p+=1; r|=(c&127)<<sh
                if c<128: return r
                sh+=7
        n=vi(); ids=[];l=0
        for _ in range(n): l+=vi(); ids.append(l)
        run=[vi() for _ in range(n)]; ln=[vi() for _ in range(n)]; off=[]
        for i in range(n):
            v=vi(); off.append(off[i-1]+ln[i-1] if v==0 and i else v-1)
        return list(zip(ids,run,ln,off))


# The vector tiles inside it, as much of the format as roads need.
def vint(b,p):
    r=sh=0
    while 1:
        c=b[p]; p+=1; r|=(c&127)<<sh
        if c<128: return r,p
        sh+=7
def fields(b,p=0,e=None):
    e=len(b) if e is None else e
    while p<e:
        t,p=vint(b,p); w=t&7
        if w==0: v,p=vint(b,p)
        elif w==2: n,p=vint(b,p); v=b[p:p+n]; p+=n
        elif w==5: v=b[p:p+4]; p+=4
        elif w==1: v=b[p:p+8]; p+=8
        yield t>>3,v
def packed(b):
    p=0; o=[]
    while p<len(b): v,p=vint(b,p); o.append(v)
    return o
def roads(tile):
    "[(props, [lines])], extent"
    for f,l in fields(tile):
        if f!=3: continue
        L=list(fields(l))
        if next(v for k,v in L if k==1)!=b'roads': continue
        keys=[v.decode() for k,v in L if k==3]; vals=[]
        for k,v in L:
            if k==4:
                x=next(fields(v)); vals.append(x[1].decode() if x[0]==1 else x[1])
        ext=next((v for k,v in L if k==5),4096); out=[]
        for k,v in L:
            if k!=2: continue
            F=dict(fields(v)); t=packed(F.get(2,b'')); pr={keys[t[i]]:vals[t[i+1]] for i in range(0,len(t),2)}
            g=packed(F.get(4,b'')); i=x=y=0; lines=[]
            while i<len(g):
                c=g[i]; i+=1; n=c>>3
                if c&7==1: lines.append([])
                for _ in range(n):
                    a,b=g[i],g[i+1]; i+=2; x+=(a>>1)^-(a&1); y+=(b>>1)^-(b&1); lines[-1].append((x,y))
            out.append((pr,lines))
        return out,ext
    return [],4096


TOL=0.0025; SC=180
def xy(z,i):
    i-=(4**z-1)//3; x=y=0; s=1
    while s<(1<<z):
        rx=1&(i//2); ry=1&(i^rx)
        if ry==0:
            if rx: x,y=s-1-x,s-1-y
            x,y=y,x
        x+=s*rx; y+=s*ry; i//=4; s*=2
    return x,y
def clip(a,b,E):
    (x0,y0),(x1,y1)=a,b; dx,dy=x1-x0,y1-y0; t0,t1=0.,1.
    for p,q in((-dx,x0),(dx,E-x0),(-dy,y0),(dy,E-y0)):
        if p==0:
            if q<0: return None
        else:
            r=q/p
            if p<0: t0=max(t0,r)
            else: t1=min(t1,r)
            if t0>t1: return None
    return (x0+t0*dx,y0+t0*dy),(x0+t1*dx,y0+t1*dy)
def dp(p):
    if len(p)<3: return p
    keep=[False]*len(p); keep[0]=keep[-1]=True; st=[(0,len(p)-1)]
    while st:
        i,j=st.pop(); ax,ay=p[i]; dx,dy=p[j][0]-ax,p[j][1]-ay; L=dx*dx+dy*dy; m=-1; k=0
        for n in range(i+1,j):
            ux,uy=p[n][0]-ax,p[n][1]-ay; t=0 if L==0 else max(0,min(1,(ux*dx+uy*dy)/L)); d=(ux-t*dx)**2+(uy-t*dy)**2
            if d>m: m,k=d,n
        if m>TOL*TOL: keep[k]=True; st+=[(i,k),(k,j)]
    return [q for q,k in zip(p,keep) if k]
def work(a):
    src,z,x,y,off,ln=a
    with open(src,'rb') as f: f.seek(off); t=gzip.decompress(f.read(ln))
    out={}; rs,E=roads(t)
    for pr,lines in rs:
        kd=pr.get('kind_detail')
        if kd not in('motorway','trunk','primary'): continue
        c=1 if kd=='primary' else 0
        for l in lines:
            runs=[]; cur=[]
            for a_,b_ in zip(l,l[1:]):
                s=clip(a_,b_,E)
                if s is None or s[0]==s[1]: 
                    if cur: runs.append(cur); cur=[]
                    continue
                if cur and cur[-1]==s[0]: cur.append(s[1])
                else:
                    if cur: runs.append(cur)
                    cur=[s[0],s[1]]
            if cur: runs.append(cur)
            for r in runs:
                g=[((x+u/E)/128*360-180,math.degrees(math.atan(math.sinh(math.pi*(1-2*(y+v/E)/128))))) for u,v in r]
                g=dp(g); cell=None; seg=[]
                def put():
                    if cell is None: return
                    q=[]
                    for lo,la in seg:
                        k=(round(la*SC),round(lo*SC))
                        if not q or q[-1]!=k: q.append(k)
                    if len(q)>1: out.setdefault(cell,([],[]))[c].append(q)
                for p,q in zip(g,g[1:]):
                    ce=(math.floor((p[1]+q[1])/2),math.floor((p[0]+q[0])/2))
                    if ce!=cell: put(); cell=ce; seg=[p]
                    seg.append(q)
                put()
    return out
def km(ls):
    s=0
    for l in ls:
        for a,b in zip(l,l[1:]): s+=math.hypot(a[0]-b[0],(a[1]-b[1])*math.cos(math.radians(a[0]/SC)))
    return s/SC*111.2


def copy_zoom7(W,day):
    if os.path.exists(W+'/z7.idx'): return
    p=PM('https://build.protomaps.com/%s.pmtiles'%day); lo,hi=(4**7-1)//3,(4**8-1)//3
    ents=[e for e in p.dir if e[1]]
    for e in p.dir:
        if e[1]==0 and e[0]<hi: ents+=p.parse(p.get(p.leaf[0]+e[3],e[2]))
    ents=[e for e in ents if e[0]+e[1]>lo and e[0]<hi]
    a=min(e[3] for e in ents); b=max(e[3]+e[2] for e in ents); C=8<<20
    assert b-a<400e6,'zoom 7 is not one piece any more'
    with ThreadPoolExecutor(4) as ex, open(W+'/z7.bin','wb') as f:
        for d in ex.map(lambda o:p.get(p.data[0]+o,min(C,b-o)),range(a,b,C)): f.write(d)
    pickle.dump((a,lo,hi,ents),open(W+'/z7.idx','wb'))


def main(W,day):
    os.makedirs(W,exist_ok=True); copy_zoom7(W,day)
    a,lo,hi,ents=pickle.load(open(W+'/z7.idx','rb'))
    jobs=[(W+'/z7.bin',7)+xy(7,i+k)+(o-a,l) for i,r,l,o in ents for k in range(r) if lo<=i+k<hi]
    n=collections.Counter(j[4] for j in jobs)
    jobs=sorted((j for j in jobs if n[j[4]]<20),key=lambda j:-j[5])     # one picture shared by many tiles is sea or empty land
    cells={}
    with Pool(max(2,os.cpu_count()-3)) as pool:
        for d in pool.imap_unordered(work,jobs,chunksize=4):
            for k,(m,p) in d.items():
                c=cells.setdefault(k,([],[])); c[0].extend(m); c[1].extend(p)
    ml={k:km(v[0]) for k,v in cells.items()}
    packs={(la,lo_):[] for la in range(-90,90,10) for lo_ in range(-180,180,10)}
    for (la,lo_),(m,p) in sorted(cells.items()):
        near=sum(ml.get((la+i,(lo_+j+180)%360-180),0) for i in(-1,0,1) for j in(-1,0,1))
        ls=m+p if near<250 else m; parts=[]                              # km of motorway and trunk in the nine cells
        for l in ls:
            while len(l)>2000: parts.append(l[:2000]); l=l[1999:]        # roads_sd.cpp takes 2048 points a line
            parts.append(l)
        parts=sorted({tuple(q) for q in parts})
        if not parts: continue
        assert len(parts)<16000 and -90<=la<90 and -180<=lo_<180
        packs[la//10*10,lo_//10*10].append((la,lo_,struct.pack('<HI',len(parts),sum(map(len,parts)))
            +struct.pack('<%dH'%len(parts),*map(len,parts))+b''.join(struct.pack('<hh',*q) for l in parts for q in l)))
    out=os.path.join(HERE,'pages','roads','v1'); os.makedirs(out,exist_ok=True); big=0; tot=0
    for (la,lo_),t in packs.items():
        b=b'RDB1'+struct.pack('<H',len(t))+b''.join(struct.pack('<hhI',a,o,len(d)) for a,o,d in t)+b''.join(d for *_,d in t)
        open('%s/b%d_%d.bin'%(out,la,lo_),'wb').write(b); big=max(big,len(b)); tot+=len(b)
    print(sum(map(len,packs.values())),'tiles in',len(packs),'packets, %.1f MB, largest %d KB'%(tot/1e6,big//1024))


if __name__=='__main__':
    main(sys.argv[1],sys.argv[2] if len(sys.argv)>2 else datetime.date.today().strftime('%Y%m%d'))
