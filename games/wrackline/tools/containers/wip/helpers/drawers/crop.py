import sys
from PIL import Image
s,o,z=sys.argv[1],sys.argv[2],float(sys.argv[3])
ims=[]
for a in sys.argv[4:]:
    b=tuple(map(int,a.split(',')));im=Image.open(s).convert('RGB').crop(b);ims.append(im.resize((int(im.width*z),int(im.height*z)),3))
W=max(i.width for i in ims);H=sum(i.height for i in ims)
c=Image.new('RGB',(W,H));y=0
for i in ims:c.paste(i,(0,y));y+=i.height
c.save(o,quality=92)
