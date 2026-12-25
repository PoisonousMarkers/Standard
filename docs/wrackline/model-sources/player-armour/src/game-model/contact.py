"""approved picture and game model side by side: python contact.py OUT.jpg H a.png b.png ..."""
import sys
from PIL import Image
H = int(sys.argv[2]); t = [Image.open(f).convert("RGB") for f in sys.argv[3:]]; t = [i.resize((round(i.width * H / i.height), H), Image.LANCZOS) for i in t]; g = Image.new("RGB", (sum(i.width for i in t) + 8 * (len(t) - 1), H), (240, 240, 240)); x = 0
for i in t: g.paste(i, (x, 0)); x += i.width + 8
g.save(sys.argv[1], quality=93)
