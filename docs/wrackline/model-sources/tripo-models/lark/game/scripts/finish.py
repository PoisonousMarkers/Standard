# puts the pieces together (also used alone, after a change of the pictures)
s = inspect.getsource(gk.write)
a, b = s.index("        me = ob.data\n"), s.index("        tri = tri.astype(np.uint16")
body = s[a:b]
body = "".join("    " + l + "\n" if l else "\n" for l in body.split("\n")[:-1])
body = body.replace("G @ np.array((mtx or Matrix.Identity(4)) @ ob.matrix_world)", "G @ np.array(mm @ ob.matrix_world)")
s = s[:a] + "        RO, TR, base = [], [], 0\n        for ob, mm in ob:\n" + body + "            RO.append(rows); TR.append(tri + base); base += len(rows)\n        rows, tri = np.concatenate(RO), np.concatenate(TR)\n        _, first, ix = np.unique(np.round(rows, 5), axis=0, return_index=True, return_inverse=True)\n        rows, tri = rows[first], ix.ravel()[tri]\n" + s[b:]
ns = dict(gk.__dict__); exec(s, ns)
I, MX, AX = Matrix.Identity(4), Matrix.Scale(-1, 4, (1, 0, 0)), Matrix.Translation((DX, 0, 0))
turn = lambda a: Matrix.Rotation(a, 4, "Z")
lo = {p: D.objects["low_" + p] for p in PARTS}
duct = [(lo["duct"], I), (lo["wing"], I), (lo["motor"], AX)] + [(lo["spoke"], AX @ turn(.2 + k * 2 * math.pi / 5)) for k in range(5)]
fan = [(lo["hub"], AX)] + [(lo["blade"], AX @ Matrix.Translation((0, 0, .3360)) @ turn(.5 + k * 2 * math.pi / 5)) for k in range(5)]
mir = lambda l: [(o, MX @ m) for o, m in l]
one = lambda n: [(D.objects[n], I)]
sk = skeleton("/mnt/project-files/art/wrackline/codex-night/robots/v02/lark.glb", move=dict(fan_L=(-DX, 0, 0), fan_R=(DX, 0, 0), muzzle_L=(-.090, -.055, -.585), muzzle_R=(.090, -.055, -.585)))
pieces = [("body_core", one("low_core"), "body", None, None), ("body_duct_L", duct, "duct_L", None, None), ("body_duct_R", mir(duct), "duct_R", None, None),
          ("body_gun", one("low_gun") + mir(one("low_gun")), "body", None, None), ("body_skid_L", one("low_skid"), "skid_L", None, None), ("body_skid_R", mir(one("low_skid")), "skid_R", None, None),
          ("body_tail", one("low_tail"), "tail", None, None), ("eye_lamp", one("eye_lamp"), "body", None, "Status"), ("part_fan_L", fan, "fan_L", None, None), ("part_fan_R", mir(fan), "fan_R", None, None),
          ("weak_camera", one("low_camera"), "camera", None, None), ("weak_camera_ring", one("weak_camera_ring"), "camera", None, "Radiator")]
ns["write"](OUT, sk, pieces, {"albedo": jpeg(pics["albedo"], 93), "orm": jpeg(pics["orm"], 91), "normal": jpeg(pics["normal"], 95)}, "lark", 1.0, (0, -.30, 0),
            glow={"Status": dict(color=(1, 1, 1), strength=2), "Radiator": dict(color=(1, .26, .008), strength=2)})
