import sys; sys.path.insert(0,"/tmp/a/src")
import human, designs as DS
from wearer import *
for n in sys.argv[1:]:
    R.begin(); F=Fig(human.load(**DS.BODY[n])); 
    try: getattr(DS,n)(F); print(n,"ok")
    except Exception as e:
        import traceback; traceback.print_exc()
