"""python3 -I compare.py REC.csv ... : the hull's side tiles, one number a trial, everything but the hull they are bolted to"""
import csv,sys,re,statistics as st
from collections import defaultdict,Counter
med=lambda x:st.median(x) if x else 0
for f in sys.argv[1:]:
    rows=[r for r in csv.DictReader(open(f)) if r['piece'].startswith('plate_side')]
    cams=[c[2:] for c in rows[0] if c.startswith('x_')]
    for name,sel in(('standing/bumps/driving/wheel gone',lambda r:r['case']!='dying'),('dying',lambda r:r['case']=='dying')):
        T=defaultdict(lambda:defaultdict(list))
        for r in rows:
            if sel(r):
                k=(r['trial'],re.sub(' (upper|lower)','',r['piece']));o={}
                for x in r['others'].split('|'):
                    if x:
                        n,v=x.split('=');v=v.split('/')
                        if n!='body_hull' and int(v[0])>0 and not n.startswith('loose:'+re.sub(' (upper|lower)','',r['piece'])+' '):o[n]=(float(v[1]),float(v[2]))
                T[k][int(r['step'])].append((o,r))
        n=len(T);first=[];dur=[];dep=[];who=Counter();stepshit=0;steps=0;hang=[0,0];hull=0
        for t in T.values():
            s0=min(t);hit=[s for s in sorted(t) if any(o for o,_ in t[s])];steps+=len(t);stepshit+=len(hit)
            for s in t:
                for o,r in t[s]:
                    if r['hanging']=='1':hang[1]+=1;hang[0]+=bool(o)
            hull+=any('body_hull=' in r['others'] for s in t for _,r in t[s])
            if hit:first.append((hit[0]-s0)*1000/60);dur.append(len(hit)*1000/60);dep.append(max(v[1] for s in hit for o,_ in t[s] for v in o.values())*1000)
            who.update({re.sub('_[FMR][LR]$','',m) if 'plate' not in m else 'other tile' for s in hit for o,_ in t[s] for m in o})
        print(f"\n{f} {name}: {n} tiles; {len(dur)} touch something ({len(dur)/n:.0%}); steps {stepshit}/{steps}; swing/slide steps {hang[0]}/{hang[1]} ({hang[0]/max(hang[1],1):.0%}); touch hull {hull}")
        print(f"   contact lasts median {med(dur):.0f} ms, max {max(dur,default=0):.0f}; first after median {med(first):.0f} ms; depth median {med(dep):.0f} max {max(dep,default=0):.0f} mm; with {dict(who.most_common(8))}")
        for c in sorted({k0 for k0 in {r['case'] for r in rows if sel(r)}}):
            w=defaultdict(Counter);tr=defaultdict(set)
            for k,t in T.items():
                if next(iter(t.values()))[0][1]['case']!=c:continue
                s0=min(t)
                for s in t:
                    for o,r in t[s]:
                        for m in o:
                            m2=re.sub('_[FMR][LR]$','',m) if 'plate' not in m else 'tile';tr[m2,(s-s0)<=30].add(k)
            print('     ',c,'tiles touching, within 0.5 s:',{m:len(v) for (m,e),v in sorted(tr.items()) if e},' later:',{m:len(v) for (m,e),v in sorted(tr.items()) if not e})
        if name=='dying':continue
        for c in cams:
            m=[max(sum(int(r['x_'+c] or 0) for o,r in t[s] if o) for s in t) for t in T.values()]
            g=[sum(sum(int(r['x_'+c] or 0) for o,r in t[s] if o)>5 for s in t) for t in T.values()]
            print(f"   {c:12} visible seam px: median {med(m):.0f} max {max(m)}; >5 px in {sum(x>5 for x in m)}/{n}; time >5 px median {med(g)*1000/60:.0f} ms max {max(g)*1000/60:.0f}")
