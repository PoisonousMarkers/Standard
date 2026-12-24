"""Icons of the models in tools/items/models.py, in the light and view of the other loot: icon_<id>.png, 256 px.

  python tools/items/icons.py MODELS_FOLDER OUT_FOLDER [id ...]     (TH=2: two threads; SIZE=512: larger, to look at)
"""
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '../../../../tools/art/wrackline_ui'))
import kit
import bpy

IDS = ('bolts', 'wiring', 'copper_cable', 'pump_valve', 'battery', 'gun_barrels', 'power_cell', 'books', 'tools', 'tinned_food', 'weapon_drawing', 'workshop_drawing')
VIEW = dict(elevation=35, azimuth=225, fill=.915, light=1.4, samples=64)  # measured on the pictures that were there

if __name__ == '__main__':
    models, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    os.makedirs(out, exist_ok=True)
    for item in sys.argv[3:] or IDS:
        kit.reset()
        bpy.context.scene.render.threads_mode, bpy.context.scene.render.threads = 'FIXED', int(os.environ.get('TH', '4'))
        kit.load(os.path.join(models, f'item_{item}.glb'))
        kit.picture(os.path.join(out, f'icon_{item}.png'), size=int(os.environ.get('SIZE', 256)), **VIEW)
