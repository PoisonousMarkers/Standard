"""head + wear + new kinds + old rest, while the others are still the old ones"""
import os
d='/tmp/h/cabinets/'; r=lambda n: open(d+n).read()
old=r('old_cabinets.py')
new=[f for f in ('locker','medicine','wall','switch') if os.path.exists(d+f+'.py')]
out=r('head.py')
mats=''.join(r(f+'.mats') for f in new if os.path.exists(d+f+'.mats'))
out=out.replace('#MATS\n',mats)
print(new)
out+="\n\n"+r('wear.py')+"".join(r(f+'.py') for f in new)+"SHOTS = {}\n"
open('/home/user/standard/games/wrackline/tools/containers/cabinets.py','w').write(out)
