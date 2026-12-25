# Three realistic styles, robots and weapons

`three_styles.jpg` compares them; `renders/` holds the 15 full pictures as `<style>_<item>.png`
(a = modern military, b = converted industrial, c = sealed near-future; fighter, scout, heavy, rifle, shotgun).

These are pictures of real Blender geometry, not game models. The materials are procedural and not baked, nothing is
exported to GLB, and triangle counts (24k to 314k) are too high for the game.

`src/` rebuilds them: `pip install bpy pillow`, then `python run_style.py a --only fighter` (add `--draft` for a quick look).
