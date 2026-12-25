from PIL import Image, ImageDraw, ImageFont
A="/mnt/project-files/art/wrackline/player-armour/regular-rounder/"; F="/tmp/a/fin/a_"
f=lambda s:ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf" ,s)
W=990*4+30; g=Image.new("RGB",(W,110+1320+10+990),(24,26,28)); d=ImageDraw.Draw(g)
for i,(t,p) in enumerate((("Approved picture",A+"front.jpg"),("Game model",F+"front.png"),("Approved picture",A+"back.jpg"),("Game model",F+"back.png"))):
    g.paste(Image.open(p).convert("RGB").resize((990,1320),Image.LANCZOS),(i*1000,110)); d.text((i*1000+20,28),t,font=f(48),fill=(240,240,240) if i%2==0 else (120,190,255))
def sq(p,w=990):
    a=Image.open(p).convert("RGB"); x,y=a.size; s=min(x,y); return a.crop(((x-s)//2,(y-s)//2,(x+s)//2,(y+s)//2)).resize((w,w),Image.LANCZOS)
for i,p in enumerate((A+"head.jpg",F+"head.png",A+"legs.jpg",F+"legs.png")): g.paste(sq(p),(i*1000,1440))
g.save("/tmp/a/fin/model-sheet.jpg",quality=92); print(g.size)
