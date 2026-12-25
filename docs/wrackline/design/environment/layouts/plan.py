"""Plans as editable SVG, drawn from the same data as the 3D files. Labels are added in Figma."""
import json, math, sys
from layout import SITES
import flats as F, numpy as np, contourpy
INK, LINE = "#17191B", "#54585A"
FILL = dict(ground="#8E8373", concrete="#DEDAD1", thin="#A9ADAE", walk="#C9C4B8", hull="#B9BDC0", loot="#17191B", small="#3C4043", ramp="#A89C8A")
def simplify(P, eps=.45):
    if len(P) < 3: return P
    (ax, _, az), (bx, _, bz) = P[0], P[-1]; L = math.hypot(bx - ax, bz - az) or 1e-9; d = [abs((bx - ax) * (az - p[2]) - (ax - p[0]) * (bz - az)) / L if L > 1e-6 else math.dist(P[0], p) for p in P]; i = max(range(len(P)), key=lambda k: d[k])
    return simplify(P[:i + 1], eps)[:-1] + simplify(P[i:], eps) if d[i] > eps else [P[0], P[-1]]
ROUTE = dict(open=("#ECE9E2", ""), covered=("#ECE9E2", ' stroke-dasharray="1.6 1.2"'), low=("#4DA3FF", ""))
def site(key, S):
    s = SITES[key](); paths = json.load(open(f"{key}.json"))["paths"]; W, H = (s.x1 - s.x0), (s.z1 - s.z0); o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W * S:.0f}" height="{H * S:.0f}" viewBox="{s.x0} {s.z0} {W} {H}">']
    R = lambda q, fill, extra="": f'<rect x="{q["lo"][0]:.2f}" y="{q["lo"][2]:.2f}" width="{q["hi"][0] - q["lo"][0]:.2f}" height="{q["hi"][2] - q["lo"][2]:.2f}" fill="{fill}" {extra}/>'
    o.append(f'<g id="Ground"><rect x="{s.x0}" y="{s.z0}" width="{W}" height="{H}" fill="{FILL["ground"]}"/>')
    for i in range(math.ceil(s.x0 / 10) * 10, int(s.x1) + 1, 10): o.append(f'<path d="M{i} {s.z0}V{s.z1}" stroke="#7E7364" stroke-width=".12"/>')
    for i in range(math.ceil(s.z0 / 10) * 10, int(s.z1) + 1, 10): o.append(f'<path d="M{s.x0} {i}H{s.x1}" stroke="#7E7364" stroke-width=".12"/>')
    o.append('</g><g id="Sunk ground">')
    for x0, x1, z0, z1, y, roofed in s.cuts:
        o.append(f'<rect x="{x0}" y="{z0}" width="{x1 - x0}" height="{z1 - z0}" fill="{"none" if roofed else "#5C5347"}" {"stroke=\"#4DA3FF\" stroke-width=\".18\" stroke-dasharray=\".8 .6\"" if roofed else ""}/>')
    o.append('</g>')
    for x0, x1, z0, z1 in getattr(s, "lanes", []): o.append(f'<rect id="Rocket lane" x="{x0}" y="{z0}" width="{x1 - x0}" height="{z1 - z0}" fill="#E5412F" fill-opacity=".13" stroke="#E5412F" stroke-width=".2" stroke-dasharray="1 .8"/>')
    ln = getattr(s, "lane", None)
    if ln:
        a = ln["arena"]; o.append(f'<g id="Gantry ground"><rect x="{ln["x0"]}" y="{ln["z0"]}" width="{ln["x1"] - ln["x0"]}" height="{ln["z1"] - ln["z0"]}" fill="#17191B" fill-opacity=".14"/><rect x="{a[0]}" y="{a[2]}" width="{a[1] - a[0]}" height="{a[3] - a[2]}" fill="#17191B" fill-opacity=".14" stroke="#17191B" stroke-width=".2" stroke-dasharray="1.4 1"/></g>')
    low = [q for q in s.solids if q["kind"] != "roof" and q["lo"][1] < 2.0 and q["name"] not in ("walk_rail",)]; low.sort(key=lambda q: q["hi"][1])
    o.append('<g id="Walls and cover">')
    for q in low:
        k = q["kind"]; h = q["hi"][1]; f = FILL[k]
        if k == "concrete": f = "#17191B" if h > 5 else "#3C4043" if h >= 2.2 and q["name"] != "dock_wall" and q["name"] != "dock_head" else "#DEDAD1" if h >= .9 else "#C9C4B8"
        if q["name"] == "env_step": f = "#ECE9E2"
        if q["name"] == "barge_floor": f = "#A7ADB1"
        if k == "hull" and h > 3: f = "#17191B"
        if q["name"] in ("dock_wall", "dock_head"): f = "#C9C4B8"
        if q["name"] == "dock_step": f = "#B7AE9F"
        if k == "loot" or q["name"] == "env_keel_block": continue
        o.append(R(q, f, f'stroke="#17191B" stroke-width=".1" id="{q["name"]}"'))
    o.append('</g><g id="Upper level">')
    for q in s.solids:
        if q["kind"] == "walk" and q["lo"][1] > 2.7: o.append(R(q, "#ECE9E2", 'fill-opacity=".55" stroke="#17191B" stroke-width=".18"'))
        if q["name"] in ("env_canopy_slab", "switch_roof", "cabin_roof", "vault_roof"): o.append(R(q, "none", 'stroke="#ECE9E2" stroke-width=".25" stroke-dasharray=".7 .5"'))
        if q["name"] == "cabin_wall": o.append(R(q, "#17191B"))
    o.append('</g><g id="Routes">')
    for k in ("open", "covered", "low"):
        P = simplify([tuple(p) for p in paths[k]]); c, dash = ROUTE[k]; d = "M" + "L".join(f"{p[0]:.1f} {p[2]:.1f}" for p in P)
        o.append(f'<path d="{d}" fill="none" stroke="#17191B" stroke-width="1.15" stroke-linejoin="round" stroke-opacity=".55"/><path id="{k}" d="{d}" fill="none" stroke="{c}" stroke-width=".62" stroke-linejoin="round"{dash}/>')
    o.append('</g><g id="Loot">')
    for m in s.marks:
        if m["what"] == "loot": o.append(f'<path d="M{m["x"]} {m["z"] - 1.25}l1.25 1.25l-1.25 1.25l-1.25 -1.25z" fill="{["#ECE9E2", "#C9C4B8", "#17191B"][0] if m["tier"] < 3 else "#17191B"}" stroke="{"#17191B" if m["tier"] < 3 else "#ECE9E2"}" stroke-width=".28"/>')
        if m["what"] == "hatch": o.append(f'<rect x="{m["x"] - 1}" y="{m["z"] - 1}" width="2" height="2" fill="#4DA3FF" stroke="#17191B" stroke-width=".25"/>')
    o.append('</g><g id="Robots">')
    for m in s.marks:
        if m["what"] in ("loot", "hatch"): continue
        r = 1.7 if m["what"] != "Gantry" else 6; o.append(f'<g transform="translate({m["x"]} {m["z"]}) rotate({-m["face"]})"><path d="M0 {-r - 1.3}L{r * .62:.2f} {-r * .72:.2f}H{-r * .62:.2f}Z" fill="#E5412F" stroke="#17191B" stroke-width=".2"/><circle r="{r}" fill="#E5412F" stroke="#17191B" stroke-width=".25"/></g>')
    o.append('</g></svg>'); open(f"out/plan_{key}.svg", "w").write("\n".join(o)); print(key, len("".join(o)) // 1024, "KB")
def flat(S=960 / 900):
    h = F.ground(); g = contourpy.contour_generator(F.X[:, 0], F.Z[0], h.T, fill_type="OuterOffset"); o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="960" height="960" viewBox="0 0 900 900">']
    lv = [-9.5, -8, -7, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 12]; lo, hi = (0x5b, 0x51, 0x44), (0xd6, 0xcf, 0xc1)
    o.append('<g id="Ground heights">')
    for i, (a, b) in enumerate(zip(lv, lv[1:])):
        c = "#%02x%02x%02x" % tuple(round(p + (q - p) * i / (len(lv) - 2)) for p, q in zip(lo, hi)); polys, offs = g.filled(a, b); d = ""
        for P, O in zip(polys, offs):
            for u, v in zip(O, O[1:]):
                Q = P[u:v - 1]
                if len(Q) < 8: continue
                d += "M" + "L".join(f"{x:.0f} {y:.0f}" for x, y in Q[::3]) + "Z"
        o.append(f'<path id="{a} to {b} m" d="{d}" fill="{c}" fill-rule="evenodd" stroke="{c}" stroke-width="1.2"/>')
    o.append('</g><g id="Creeks">')
    for p in F.CREEKS: o.append(f'<path d="M{"L".join(f"{x} {z}" for x, z in p)}" fill="none" stroke="#4DA3FF" stroke-width="4" stroke-opacity=".8" stroke-linejoin="round"/>')
    o.append('</g><g id="Roads">')
    for p in F.ROADS: o.append(f'<path d="M{"L".join(f"{x} {z}" for x, z in p)}" fill="none" stroke="#ECE9E2" stroke-width="5" stroke-linejoin="round"/>')
    o.append('</g><g id="Cover">')
    for x, z, y, hi_, a in F.cover(h): o.append(f'<rect x="{x - 3:.0f}" y="{z - 1.5:.0f}" width="6" height="3" transform="rotate({a:.0f} {x:.0f} {z:.0f})" fill="#17191B"/>')
    for x, z, a, L, b in F.SHIPS: o.append(f'<path transform="translate({x} {z}) rotate({a})" d="M{-b * .4} {-L / 2}H{b * .4}L{b / 2} {-L * .3}V{L * .2}L0 {L / 2}L{-b / 2} {L * .2}V{-L * .3}Z" fill="#3C4043" stroke="#ECE9E2" stroke-width="1"/>')
    o.append('</g><g id="Sites">')
    for n, (x, z, y) in F.SITES.items():
        a, b = F.FOOT[n]; ox, oz = F.CENTRE.get(n, (0, 0)); a, b = {"CableHalls": (60, 48), "Keelyard": (88, 50)}.get(n, (a * .8, b * .8)); o.append(f'<rect id="{n}" x="{x + ox - a}" y="{z + oz - b}" width="{2 * a}" height="{2 * b}" rx="3" fill="#17191B" fill-opacity=".82" stroke="#ECE9E2" stroke-width="1.4"/>')
    o.append('<rect id="Morrow Barrage" x="0" y="876" width="900" height="24" fill="#17191B"/></g><g id="Exits">')
    for x, z in F.SKIPS: o.append(f'<rect x="{x - 8}" y="{z - 8}" width="16" height="16" fill="#4DA3FF" stroke="#17191B" stroke-width="2"/>')
    for x, z in F.BELLS: o.append(f'<path d="M{x} {z - 11}l11 19h-22z" fill="#ECE9E2" stroke="#17191B" stroke-width="2"/>')
    o.append('</g></svg>'); open("out/plan_flats.svg", "w").write("\n".join(o)); print("flats", len("".join(o)) // 1024, "KB")
site("cable-halls", 9.6); site("keelyard", 9.8); flat()
