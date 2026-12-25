# The shell's paint is laid on by place: even warm grey, thin streaks that run back from the nose and down the flanks, dust, light wear at edges. Everything else keeps the clean parts' colours.
def vn(p, s_, seed):
    q = p / s_; i = np.floor(q).astype(np.int64); f = (q - i).astype(np.float32); f = f * f * (3 - 2 * f); out = 0
    for k in range(8):
        o_ = np.array([k & 1, k >> 1 & 1, k >> 2 & 1]); h = i + o_; n = (h[:, 0] * 73856093 ^ h[:, 1] * 19349663 ^ h[:, 2] * 83492791 ^ seed * 2654435761) & 0xffffffff; n = ((n ^ n >> 15) * 2246822519) & 0xffffffff; n = ((n ^ n >> 13) * 3266489917) & 0xffffffff
        out = out + ((n ^ n >> 16) & 0xffff) / 65535. * np.prod(np.where(o_, f, 1 - f), 1)
    return out.astype(np.float32)
A_ = cn.copy(); o_ = np.clip(M_["ormN"], 0, 1).copy(); m_ = mk[:, :, 0].ravel(); u_ = np.flatnonzero(m_ > .01); P_ = (M_["pos"] - 2).reshape(-1, 3)[u_].astype(np.float64)
ss = lambda a, b, v: (lambda t: t * t * (3 - 2 * t))(np.clip((v - a) / (b - a), 0, 1))
nz = dec(pics["normal"])                                       # tangent space: how far the picture bends the surface = edges
sh = np.array([0xB4, 0xB3, 0xAA], np.float32) / 255; hx = lambda t: np.array([int(t[i:i + 2], 16) / 255 for i in (1, 3, 5)], np.float32)
c_ = np.tile(sh, (len(u_), 1)); r_ = np.full(len(u_), .50, np.float32)
fi, mi, bi = vn(P_, .0011, 1), vn(P_, .008, 2), vn(P_, .060, 3)
c_ *= (1 + .022 * (fi - .5) + .030 * (mi - .5) + .055 * (bi - .5))[:, None]; r_ += .05 * (fi - .5) + .10 * (mi - .5) + .08 * (bi - .5)
flat = ss(.040, .054, np.abs(P_[:, 2] - .30))                  # top and bottom decks against the flanks
st = vn(P_ * [1, .045, 1], .0045, 4) * .6 + vn(P_ * [1, .06, 1], .0020, 5) * .4; w_ = ss(.40, .75, vn(P_ * [1, .5, 1], .045, 6))
f = flat * ss(.52, .82, st) * w_ * .20; c_ = c_ * (1 - f[:, None]) + hx("#6A6357") * f[:, None]; r_ += f * .4
st = vn(P_ * [1, 1, .05], .0045, 7) * .6 + vn(P_ * [1, 1, .07], .0020, 8) * .4; w_ = ss(.42, .75, vn(P_ * [1, 1, .4], .040, 9))
f = (1 - flat) * ss(.52, .80, st) * w_ * .20; c_ = c_ * (1 - f[:, None]) + hx("#5E574B") * f[:, None]; r_ += f * .4
ao = OA[:, :, 0].ravel()[u_]
f = ss(.45, .95, 1 - ao) * (.35 + .65 * mi) * .38; c_ = c_ * (1 - f[:, None]) + hx("#4E4840") * f[:, None]; r_ += f * .3       # dirt sits in corners
f = ss(.62, .80, vn(P_, .030, 10)) * ss(.3, .7, vn(P_, .004, 11)) * .10; c_ = c_ * (1 - f[:, None]) + hx("#8C8271") * f[:, None]
m1 = m_[u_][:, None]; a_ = A_.reshape(-1, 3); a_[u_] = c_ * m1 + a_[u_] * (1 - m1); q_ = o_.reshape(-1, 3); q_[u_, 1] = r_ * m1[:, 0] + q_[u_, 1] * (1 - m1[:, 0]); q_[u_, 2] *= 1 - m1[:, 0]
o_[:, :, 0] = OA[:, :, 0]; pics["albedo"] = (np.clip(A_, 0, 1) * 255 + .5).astype(np.uint8); pics["orm"] = (np.clip(o_, 0, 1) * 255 + .5).astype(np.uint8)
