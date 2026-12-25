import sys,os
os.environ["STYLES_SRC"]="/home/user/work/refsrc"
import shape as H, real as R
H.make()
print({n:H.tris(n) for n in R.S.parts}, sum(H.tris(n) for n in R.S.parts))
import bpy
v={"ref":(-1,-.30,.16),"rear":(-.8,.9,.35),"front":(.7,-1,.3),"below":(-1,-.2,-.6),"side":(-1,0,0)}
for k in sys.argv[1].split(","):
    print(k,R.render(f"/home/user/work/hal/d_{k}.png",view=v[k],size=(1000,500),samples=10,scale=.22,floating=True,dof=False))
