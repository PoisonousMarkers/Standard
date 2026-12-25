"""Puts the painted sets into the game: one set of models that name their pictures, and a folder of pictures for each set."""
import os,sys,cv2,shutil
from build import build,M
from sets import SETS
R=int(sys.argv[1]);S=M+'stage-03/';out=S+'player/';os.makedirs(out+'shared',exist_ok=True)
for g in('cloth','hard','gear'):
    for k in('normal','orm'): shutil.copy(f'out/{R}/shared/{g}_{k}.png',out+f'shared/{g}_{k}.png')
for C in SETS:
    os.makedirs(out+C['id'],exist_ok=True)
    for g in('cloth','hard','gear'): cv2.imwrite(out+f"{C['id']}/{g}.jpg",cv2.imread(f"out/{R}/{C['id']}/{g}.png"),[cv2.IMWRITE_JPEG_QUALITY,93,cv2.IMWRITE_JPEG_SAMPLING_FACTOR,cv2.IMWRITE_JPEG_SAMPLING_FACTOR_444])
build(R,SETS[0]['id'],'glb/game',inside=False,ext='jpg',uri=lambda g,k,e:f"player/{SETS[0]['id'] if k=='colour' else 'shared'}/{g+'.jpg' if k=='colour' else g+'_'+k+'.png'}")
for f in os.listdir('glb/game'): shutil.copy('glb/game/'+f,S+f)
src=S+'../../../src/PlayerColours.cpp';s=open(src).read();a=s.index('kSets[] = {\n')+len('kSets[] = {\n');b=s.index('};',a)
open(src,'w').write(s[:a]+''.join('    {"%s", "%s"},\n'%(C['id'],C['name']) for C in SETS)+s[b:])
