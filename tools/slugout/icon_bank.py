"""From Slugout's icon_bank.py (Rakki and the Slugout team): only the texture helpers its level 5 / 6 menu uses."""


def rgb5a3_to_rgba(v):
    """uint16 RGB5A3 array -> uint8 RGBA (..., 4), as the GPU expands it."""
    import numpy as np
    v = np.asarray(v, np.uint32)
    op = (v & 0x8000) != 0
    r = np.where(op, ((v >> 10) & 31) * 255 // 31, ((v >> 8) & 15) * 17)
    g = np.where(op, ((v >> 5) & 31) * 255 // 31, ((v >> 4) & 15) * 17)
    b = np.where(op, (v & 31) * 255 // 31, (v & 15) * 17)
    a = np.where(op, 255, ((v >> 12) & 7) * 255 // 7)
    return np.stack([r, g, b, a], -1).astype(np.uint8)


def rgba_to_rgb5a3(c):
    """uint8 RGBA (..., 4) -> uint16 RGB5A3 (opaque form when alpha >= 0xE0, as captain_art.rgb5a3)."""
    import numpy as np
    c = np.asarray(c, np.uint32)
    r, g, b, a = c[..., 0], c[..., 1], c[..., 2], c[..., 3]
    opaque = 0x8000 | ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3)
    trans = ((a >> 5) << 12) | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4)
    return np.where(a >= 0xE0, opaque, trans).astype(np.uint16)


def ci8(tex, colors=256, rounds=24):
    """A portrait's RGB5A3 texels (uint16 h x w) -> (uint8 indices h x w, uint16 palette[colors], exact). Exact
    (the same texels back) when it has <= `colors` distinct values; else a weighted k-means over its distinct
    colours (alpha counted like a colour channel), the fully transparent texels kept as one exact entry, every texel
    mapped to its nearest palette colour as the GPU will show it. Deterministic."""
    import numpy as np
    uniq, inv, cnt = np.unique(tex.ravel(), return_inverse=True, return_counts=True)
    if len(uniq) <= colors:
        pal = np.zeros(colors, np.uint16)
        pal[:len(uniq)] = uniq
        return inv.reshape(tex.shape).astype(np.uint8), pal, True
    rgba = rgb5a3_to_rgba(uniq).astype(np.float64)
    clear = rgba[:, 3] == 0
    pts, w = rgba[~clear], cnt[~clear].astype(np.float64)
    k = colors - (1 if clear.any() else 0)
                                                                    
    rng = np.random.default_rng(0x5106)
    cent = [pts[np.argmax(w)]]
    d2 = ((pts - cent[0]) ** 2).sum(1)
    for _ in range(1, k):
        p = d2 * w
        cent.append(pts[rng.choice(len(pts), p=p / p.sum())] if p.sum() > 0 else pts[0])
        d2 = np.minimum(d2, ((pts - cent[-1]) ** 2).sum(1))
    cent = np.array(cent)
    for _ in range(rounds):
        lab = ((pts[:, None, :] - cent[None]) ** 2).sum(2).argmin(1)
        for j in range(k):
            m = lab == j
            if m.any():
                cent[j] = (pts[m] * w[m, None]).sum(0) / w[m].sum()
    pal16 = rgba_to_rgb5a3(np.clip(np.rint(cent), 0, 255))
    shown = rgb5a3_to_rgba(pal16).astype(np.float64)
    lab = np.zeros(len(uniq), np.int64)
    lab[~clear] = ((pts[:, None, :] - shown[None]) ** 2).sum(2).argmin(1)
    pal = np.zeros(colors, np.uint16)
    pal[:k] = pal16
    if clear.any():
        pal[k] = 0x0000
        lab[clear] = k
    return lab[inv].reshape(tex.shape).astype(np.uint8), pal, False


def _tile_ci8(idx):
    """uint8 h x w indices -> GX CI8 (8 x 4 tiles)."""
    h, w = idx.shape
    return idx.reshape(h // 4, 4, w // 8, 8).transpose(0, 2, 1, 3).tobytes()


def _untile_ci8(blob, w, h):
    import numpy as np
    return np.frombuffer(blob[:w * h], np.uint8).reshape(h // 4, w // 8, 4, 8).transpose(0, 2, 1, 3).reshape(h, w).copy()
