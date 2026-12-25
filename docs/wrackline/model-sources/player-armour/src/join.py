import sys
from PIL import Image
out,*f=sys.argv[1:]
a=[Image.open(x).convert('RGB') for x in f]; h=max(i.height for i in a)
a=[i if i.height==h else i.resize((int(i.width*h/i.height),h)) for i in a]
s=Image.new('RGB',(sum(i.width for i in a),h)); x=0
for i in a: s.paste(i,(x,0)); x+=i.width
s.thumbnail((2000,1100)); s.save(out,quality=90)
