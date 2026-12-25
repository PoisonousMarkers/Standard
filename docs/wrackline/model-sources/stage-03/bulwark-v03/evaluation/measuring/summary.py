"""python3 -I summary.py REC.csv [...] [--out DIR]   prints short tables; writes NAME.contact.csv / .meshes.csv / .cams.csv (all rows)"""
import csv,sys,os,statistics as st
from collections import defaultdict
a=sys.argv[1:];out=None
if '--out' in a:i=a.index('--out');out=a[i+1];del a[i:i+2]
def group(p):
    n=p.split('+')[0]
    if n.startswith('plate_side_'):return n[6:]
    for k in('turret','front','louvre'):
        if n.startswith('plate_'+k):return k
    return n
med=lambda x:st.median(x) if x else 0
def runs(steps):
    """longest unbroken run in a sorted list of step numbers"""
    b=c=0;l=None
    for s in steps:c=c+1 if l is not None and s==l+1 else 1;b=max(b,c);l=s
    return b
for f in a:
    rows=list(csv.DictReader(open(f)))
    if not rows:print(f,'empty');continue
    name=os.path.splitext(os.path.basename(f))[0];d=out or os.path.dirname(os.path.abspath(f));cams=[c[2:] for c in rows[0] if c.startswith('v_')]
    G=defaultdict(lambda:defaultdict(list))  # (case,group,phase) -> (case,trial,piece) -> rows
    for r in rows:
        r['oth']={}
        for x in r['others'].split('|'):
            if x:n,v=x.split('=');v=v.split('/');r['oth'][n]=(int(v[0]),float(v[1]),float(v[2]),float(v[3]))
        r['parent']='body_turret' if 'turret' in r['piece'] else 'body_hull'
        r['step']=int(r['step']);r['since']=float(r['since'])
        g=group(r['piece']);ph='hanging' if r['hanging']=='1' else 'free'
        for c in(r['case'],'ALL'):
            for gg in {g,'side_all' if g.startswith('side_') else g}:
                for p in(ph,'both'):G[c,gg,p][r['case'],r['trial'],r['piece']].append(r)
    C=[];M=[];V=[]
    for (c,g,p),T in sorted(G.items()):
        for t in T.values():t.sort(key=lambda r:r['step'])
        n=len(T);N=sum(map(len,T.values()));base=dict(rec=name,case=c,group=g,phase=p,trials=n,steps=N)
        for what in('any','not_parent'):
            hit=lambda r:any(what=='any' or k!=r['parent'] for k in r['oth'])
            H={k:[r for r in t if hit(r)] for k,t in T.items()};h=[x for x in H.values() if x]
            dep=[max([v[2] for r in x for k,v in r['oth'].items() if what=='any' or k!=r['parent']]) for x in h]
            ln=[max(float(r['length' if what=='any' else 'length_x']) for r in x) for x in h]
            cnt=[len(x) for x in h]
            C.append(base|dict(contact=what,steps_hit=sum(cnt),steps_hit_pct=round(100*sum(cnt)/N,1),trials_hit=len(h),trials_hit_pct=round(100*len(h)/n,1),
                first_s_median=round(med([x[0]['since'] for x in h]),3) if h else '',first_s_min=round(min(x[0]['since'] for x in h),3) if h else '',
                last_s_median=round(med([x[-1]['since'] for x in h]),3) if h else '',last_s_max=round(max(x[-1]['since'] for x in h),3) if h else '',
                steps_per_hit_trial_median=med(cnt),ms_median=round(med(cnt)*1000/60),ms_max=round(max(cnt,default=0)*1000/60),
                longest_run_steps_median=med([runs([r['step'] for r in x]) for x in h]),
                depth_mm_median=round(1000*med(dep),1),depth_mm_max=round(1000*max(dep,default=0),1),line_m_median=round(med(ln),2),line_m_max=round(max(ln,default=0),2)))
            for cam in cams:
                pre='v_' if what=='any' else 'x_';q=[[int(r[pre+cam] or 0) for r in t] for t in T.values()];m=[max(x) for x in q]
                ar=[float(r['a_'+cam]) for t in T.values() for r in t if r['a_'+cam]!='']
                V.append(base|dict(contact=what,cam=cam,px_median=med(m),px_max=max(m),**{f'steps_gt{k}':sum(y>k for x in q for y in x) for k in(0,5,20)},
                    **{f'steps_gt{k}_per_trial_median':med([sum(y>k for y in x) for x in q]) for k in(0,5,20)},**{f'trials_gt{k}':sum(y>k for y in m) for k in(0,5,20)},tile_area_px_median=round(med(ar))))
        per=defaultdict(lambda:defaultdict(list))
        for k,t in T.items():
            for r in t:
                for o,v in r['oth'].items():per[o][k].append((r,v))
        for o,t in sorted(per.items(),key=lambda x:-sum(map(len,x[1].values()))):
            al=[x for y in t.values() for x in y]
            M.append(base|dict(mesh=o,trials_hit=len(t),steps_hit=len(al),first_s_min=round(min(r['since'] for r,_ in al),3),last_s_max=round(max(r['since'] for r,_ in al),3),depth_mm_max=round(1000*max(v[2] for _,v in al),1),line_m_max=round(max(v[1] for _,v in al),2),area_inside_cm2_max=round(1e4*max(v[3] for _,v in al))))
    for suf,R in(('contact',C),('meshes',M),('cams',V)):
        if R:
            with open(f'{d}/{name}.{suf}.csv','w',newline='') as o:w=csv.DictWriter(o,R[0].keys());w.writeheader();w.writerows(R)
    print(f'\n== {name}: {len(rows)} piece-steps. "not_parent" leaves out the hull (side, front) or turret shell (turret) the tile is bolted to')
    print(f"{'case':10}{'group':10}{'phase':9}{'contact':11}{'trials':>9}{'steps':>8}{'first s':>9}{'last s':>8}{'med ms':>8}{'max ms':>8}{'mm med':>8}{'mm max':>8}")
    for r in C:
        if r['phase']!='both':print(f"{r['case'][:9]:10}{r['group'][:9]:10}{r['phase']:9}{r['contact']:11}{str(r['trials_hit'])+'/'+str(r['trials']):>9}{r['steps_hit_pct']:>7}%{str(r['first_s_median']):>9}{str(r['last_s_max']):>8}{r['ms_median']:>8}{r['ms_max']:>8}{r['depth_mm_median']:>8}{r['depth_mm_max']:>8}")
    print('\nmeshes met, all cases, both phases');
    for r in M:
        if r['case']=='ALL' and r['phase']=='both' and r['group'] in('side_all','turret','front','louvre'):print(f"  {r['group']:9}{r['mesh']:26}trials {r['trials_hit']}/{r['trials']}  steps {r['steps_hit']}/{r['steps']}  deepest {r['depth_mm_max']} mm  {r['first_s_min']}..{r['last_s_max']} s")
    if V:
        print('\nvisible seam not counting the parent, all cases: px median/max of each trial\'s worst step; trials >0/>5/>20 px; steps a trial >0/>5/>20 px (median)')
        for r in V:
            if r['case']=='ALL' and r['contact']=='not_parent' and r['phase']!='both' and not r['group'].startswith(('side_L','side_R')):print(f"  {r['group']:9}{r['phase']:8}{r['cam']:13}{r['px_median']:>6}/{r['px_max']:<6} trials {r['trials_gt0']}/{r['trials_gt5']}/{r['trials_gt20']} of {r['trials']}  steps {r['steps_gt0_per_trial_median']}/{r['steps_gt5_per_trial_median']}/{r['steps_gt20_per_trial_median']}")
