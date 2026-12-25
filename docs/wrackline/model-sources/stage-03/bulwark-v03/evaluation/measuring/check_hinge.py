"""Compare with hinge.log.  python3 -I check_hinge.py syn/hinge_v02.csv ..."""
import csv,sys
from collections import Counter
for f in sys.argv[1:]:
    H={'side':Counter(),'turret':Counter()};N=Counter();free=[]
    for r in csv.DictReader(open(f)):
        k='side' if 'side' in r['tile'] else 'turret';N[k]+=1
        l={'arm' if x.startswith('body_arm_') else x.split('=')[0] for x in r['others'].split('|') if x and not x.split('=')[1].startswith('0/')}
        H[k].update(l)
        if k=='side' and 'arm' not in l:free.append((r['tile'],r['case'],round(float(r['since']),3)))
    for k in H:print(f,k,N[k],dict(H[k].most_common()))
    if len(free)<40:print('  free of arms:',free)
