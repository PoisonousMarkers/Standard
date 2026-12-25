S = (960, 540)
SHOTS = {
 "cable-halls": {
  "aerial": dict(eye=(-88, 92, 104), look=(1, 0, 6), fov=29, cut=True),
  "yard": dict(eye=(12.6, 1.9, 33), look=(4, 2.4, -4), fov=60, size=S, people=[(12.2, 0, 29.8, 10)]),
  "hall_b": dict(eye=(24.4, 2.0, 35), look=(29, 2.6, 0), fov=62, size=S, people=[(25.4, 0, 31.4, 10)]),
  "hall_a": dict(eye=(-33.3, 1.9, 30.5), look=(-33.6, 1.8, 0), fov=60, size=S, lamps=[(-38, 6.5, 22), (-29, 6.5, 22), (-33, 6.5, 8), (-38, 6.5, -2), (-28, 6.5, -2), (-33, 6.5, -20)], people=[(-32.6, 0, 23.4, 0)]),
  "bridge": dict(eye=(-23.6, 6.2, -4.3), look=(2, 2.2, -1), fov=60, size=S, people=[(-17.5, 3.6, -4, 90)]),
  "flood1": dict(eye=(-88, 92, 104), look=(1, 0, 6), fov=29, cut=True, size=S, water=-4.8),
  "flood2": dict(eye=(-88, 92, 104), look=(1, 0, 6), fov=29, cut=True, size=S, water=-3.3),
  "flood3": dict(eye=(-88, 92, 104), look=(1, 0, 6), fov=29, cut=True, size=S, water=-0.4)},
 "keelyard": {
  "aerial": dict(eye=(-86, 112, 128), look=(16, 0, 3), fov=31, cut=True),
  "dock": dict(eye=(-9.4, 1.4, 34), look=(-6.5, 1.6, 0), fov=60, size=S, people=[(-7.6, -2, 28.6, 0)]),
  "apron": dict(eye=(14, 5.0, 27), look=(38, 1, -2), fov=60, size=S, people=[(15.3, 3, 21.4, 60)]),
  "gantry": dict(eye=(58, 1.9, 18), look=(82, 6.0, -5), fov=60, size=S, people=[(61.4, 0, 15.4, -45)]),
  "bays": dict(eye=(-36, 1.9, 12), look=(-57, 2.6, -14), fov=60, size=S, people=[(-39.4, 0, 8.6, 40)]),
  "flood1": dict(eye=(-86, 112, 128), look=(16, 0, 3), fov=31, cut=True, size=S, water=-7),
  "flood2": dict(eye=(-86, 112, 128), look=(16, 0, 3), fov=31, cut=True, size=S, water=-5.3),
  "flood3": dict(eye=(-86, 112, 128), look=(16, 0, 3), fov=31, cut=True, size=S, water=-3.4)},
 "flats": {
  "aerial": dict(eye=(-330, 420, -420), look=(455, -10, 455), fov=31, water=-9),
  "t15": dict(eye=(-330, 420, -420), look=(455, -10, 455), fov=31, size=S, water=-7.0),
  "t18": dict(eye=(-330, 420, -420), look=(455, -10, 455), fov=31, size=S, water=-3.1),
  "t21": dict(eye=(-330, 420, -420), look=(455, -10, 455), fov=31, size=S, water=2.8),
  "ground": dict(eye=(452, 8.0, 88), look=(430, -4, 700), fov=45, size=S)}}
