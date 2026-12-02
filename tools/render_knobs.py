#!/usr/bin/env python3
"""Rendu 3D des potards de Mechant Master (lancer de rayons sur champ de distance, numpy).

Produit des bandes d'images (filmstrips) verticales : une image par position du potard,
de -135 a +135 degres, vue en plongee comme une photo produit (environ 35 degres).
Variantes : 'cap' (corps gris strie + capuchon noir + trait blanc), 'grey' (tout gris, trait sombre),
'metal' (aluminium moletee, dessus brosse, trait noir).
Usage : python3 tools/render_knobs.py [dossier_sortie]
"""
import sys, math
import numpy as np
from PIL import Image

OUT = sys.argv[1] if len(sys.argv) > 1 else "Assets"
FRAMES = 64
W, H_PX = 128, 128          # taille finale d'une image
SS = 3                      # sur-echantillonnage
ELEV = math.radians(90)     # vue de dessus
KH = 1.4                   # hauteur du potard (rayon = 1)
VIEW = 1.5                 # demi-largeur visible en unites monde

def norm(v):
    return v / np.linalg.norm(v, axis=-1, keepdims=True)

def sd_round_cyl(p, r, y0, y1, rr):
    q = np.stack([np.sqrt(p[:, 0] ** 2 + p[:, 2] ** 2) - (r - rr),
                  np.abs(p[:, 1] - (y0 + y1) / 2) - ((y1 - y0) / 2 - rr)], -1)
    return np.minimum(np.maximum(q[:, 0], q[:, 1]), 0) + np.linalg.norm(np.maximum(q, 0), axis=-1) - rr

class Knob:
    def __init__(self, kind):
        self.kind = kind
        self.ribs = 60 if kind == "metal" else 32
        self.ribDepth = 0.018 if kind == "metal" else 0.032

    def body_radius(self, p):
        th = np.arctan2(p[:, 0], p[:, 2])
        rib = 0.5 + 0.5 * np.cos(self.ribs * th)
        taper = 1.0 - 0.09 * np.clip(p[:, 1] / KH, 0, 1)
        # les stries s'arretent un peu sous l'arete du dessus
        fade = np.clip((KH - 0.1 - p[:, 1]) / 0.12, 0, 1)
        return taper - self.ribDepth * rib ** 2 * fade

    def sdf(self, p):
        r = self.body_radius(p)
        body = sd_round_cyl(p, 1.0, 0.0, KH, 0.14)
        rxz = np.sqrt(p[:, 0] ** 2 + p[:, 2] ** 2)
        w = np.clip((rxz - 0.8) / 0.15, 0, 1)
        body = body + (1.0 - r) * w * w * (3 - 2 * w)
        if self.kind == "cap":
            cap = sd_round_cyl(p, 0.74, KH - 0.1, KH + 0.045, 0.035)
            body = np.minimum(body, cap)
        floor = p[:, 1] + 0.0
        return body, floor

    def scene(self, p):
        b, f = self.sdf(p)
        return np.minimum(b, f), b, f

def env(r):
    """Studio : grande boite a lumiere en haut a gauche, bandeau a droite, sol sombre."""
    up = np.clip(r[:, 1], -1, 1)
    sky = 0.25 + 0.55 * np.clip(up, 0, 1) ** 0.7
    soft = np.exp(-((r[:, 0] + 0.55) ** 2 * 6 + (r[:, 1] - 0.7) ** 2 * 5 + (r[:, 2] - 0.35) ** 2 * 3)) * 2.6
    strip = np.exp(-((r[:, 0] - 0.85) ** 2 * 30 + (r[:, 1] - 0.25) ** 2 * 2)) * 1.1
    # grande boite a lumiere au-dessus, legerement derriere : reflet satine sur les dessus
    back = np.exp(-((r[:, 0] + 0.35) ** 2 * 3 + (r[:, 1] - 0.85) ** 2 * 4 + (r[:, 2] + 0.35) ** 2 * 3)) * 1.2
    floor = np.where(up < 0, 0.06 + 0.1 * (1 + up), 0)
    v = np.where(up < 0, floor, sky) + soft + strip + back
    return v

def render(kind):
    k = Knob(kind)
    fw, fh = W * SS, H_PX * SS
    xs = (np.arange(fw) + 0.5) / fw * 2 - 1
    ys = (np.arange(fh) + 0.5) / fh * 2 - 1
    X, Y = np.meshgrid(xs * VIEW, -ys * VIEW * fh / fw)
    d = np.array([0.0, -math.sin(ELEV), -math.cos(ELEV)])
    right = np.array([1.0, 0, 0])
    upc = np.cross(right, d)
    upc = upc / np.linalg.norm(upc)
    centre = np.array([0.08, KH * 0.45, 0.08])
    o = centre[None, :] + X.reshape(-1, 1) * right + Y.reshape(-1, 1) * upc - d * 8
    dirs = np.broadcast_to(d, o.shape).copy()

    t = np.zeros(len(o))
    hit = np.zeros(len(o), bool)
    for _ in range(220):
        p = o + dirs * t[:, None]
        dist, _, _ = k.scene(p)
        hit |= dist < 1e-4
        t = np.where(hit, t, t + dist * 0.8)
        if np.all(hit | (t > 30)):
            break
    p = o + dirs * t[:, None]
    _, db, df = k.scene(p)
    onKnob = hit & (db <= df + 1e-4)
    onFloor = hit & ~onKnob

    e = 1e-3
    def grad(fn):
        g = np.zeros_like(p)
        for i in range(3):
            dp = np.zeros(3); dp[i] = e
            g[:, i] = fn(p + dp) - fn(p - dp)
        return norm(g)
    n = grad(lambda q: k.sdf(q)[0])

    L = norm(np.array([-0.32, 0.9, -0.28]))
    # ombre douce vers la lumiere
    def soft_shadow(pos, kk=10.0):
        res = np.ones(len(pos)); tt = np.full(len(pos), 0.02)
        for _ in range(60):
            q = pos + L * tt[:, None]
            h = k.sdf(q)[0]
            res = np.minimum(res, kk * h / tt)
            tt += np.clip(h, 0.01, 0.2)
        return np.clip(res, 0, 1)
    def ao(pos, nn):
        occ = np.zeros(len(pos)); sca = 1.0
        for i in range(5):
            hh = 0.02 + 0.08 * i
            dd = k.sdf(pos + nn * hh)[0]
            occ += (hh - dd) * sca; sca *= 0.75
        return np.clip(1 - 2.2 * occ, 0, 1)

    sh = soft_shadow(p + n * 0.004)
    occ = ao(p, n)

    rxz = np.sqrt(p[:, 0] ** 2 + p[:, 2] ** 2)
    top = onKnob & (n[:, 1] > 0.9) & (p[:, 1] > KH - 0.15)
    isCap = onKnob & (kind == "cap") & (rxz < 0.745) & (p[:, 1] > KH - 0.1)

    v = -dirs
    refl = dirs - 2 * np.sum(dirs * n, 1)[:, None] * n
    ndl = np.clip(np.sum(n * L, 1), 0, 1)
    hvec = norm(L[None, :] + v)
    ndh = np.clip(np.sum(n * hvec, 1), 0, 1)
    fres = lambda f0: f0 + (1 - f0) * (1 - np.clip(np.sum(n * v, 1), 0, 1)) ** 5
    envr = env(refl)

    # matieres (lineaire)
    grey = np.array([0.80, 0.81, 0.82])
    base = np.tile(grey, (len(p), 1))
    col = np.zeros_like(p)
    if kind == "metal":
        alu = np.array([0.78, 0.79, 0.80])
        # brossage circulaire sur le dessus, moletage sur le cote
        ring = 0.94 + 0.06 * np.sin(rxz * 90)
        f = fres(0.55)
        spec = envr[:, None] * alu * np.where(top, ring, 1.0)[:, None]
        col = 0.35 * alu * (0.3 + 0.7 * ndl * sh)[:, None] + spec * f[:, None] * 0.8 \
              + (ndh ** 60 * sh * 1.5)[:, None]
    else:
        diff = base * (0.18 + 0.82 * ndl * sh)[:, None] * (0.55 + 0.45 * occ)[:, None]
        f = fres(0.04)
        spec = (envr * f * 0.35 + ndh ** 28 * sh * 0.35)[:, None]
        col = diff * 0.95 + spec
        # le corps reflete aussi la grande boite du dessus (plastique satine)
        col += (envr * 0.06)[:, None]
        if kind == "cap":
            black = np.array([0.018, 0.019, 0.021])
            fc = fres(0.06)
            capc = black * (0.3 + ndl * sh)[:, None] + (envr * fc * 0.9 + ndh ** 180 * sh * 3.0)[:, None]
            col = np.where(isCap[:, None], capc, col)

    # ambiance generale
    col *= (0.6 + 0.4 * occ)[:, None]

    # ombre portee sur le panneau (alpha seul)
    floorShadow = np.zeros(len(p))
    if onFloor.any():
        pf = p[onFloor]
        nf = np.tile(np.array([0, 1.0, 0]), (len(pf), 1))
        s = soft_shadow(pf + nf * 0.002, 3.0)
        a = ao(pf, nf)
        floorShadow[onFloor] = np.clip((1 - s) * 0.38 + (1 - a) * 0.6, 0, 0.75)
        # l'ombre s'eteint avant le bord de l'image : aucun coin carre visible sur le panneau
        rr = np.hypot(pf[:, 0], pf[:, 2])
        t = np.clip((0.94 * VIEW - rr) / (0.3 * VIEW), 0, 1)
        floorShadow[onFloor] *= t * t * (3 - 2 * t)
    from PIL import ImageFilter
    fsImg = Image.fromarray((floorShadow.reshape(fh, fw) * 255).astype(np.uint8), "L").filter(ImageFilter.GaussianBlur(SS * 1.6))
    floorShadow = np.asarray(fsImg, dtype=np.float64).reshape(-1) / 255.0

    frames = []
    for fi in range(FRAMES):
        ang = math.radians(-135 + 270 * fi / (FRAMES - 1))
        pv = np.array([math.sin(ang), -math.cos(ang)])   # sur le dessus : x, z (vers le fond = haut)
        along = p[:, 0] * pv[0] + p[:, 2] * pv[1]
        perp = np.abs(p[:, 0] * pv[1] - p[:, 2] * pv[0])
        if kind == "cap":
            m = isCap & (along > 0.04) & (along < 0.68) & (perp < 0.042)
            lc = np.array([0.93, 0.92, 0.88])
        else:
            m = top & (along > 0.18) & (along < 0.78) & (perp < 0.04)
            lc = np.array([0.03, 0.035, 0.04]) if kind == "metal" else np.array([0.09, 0.1, 0.11])
        c = col.copy()
        lit = (0.35 + 0.65 * ndl * sh)[:, None]
        c = np.where(m[:, None], lc * lit + (envr * 0.03)[:, None], c)

        rgb = np.clip(c, 0, None)
        rgb = rgb / (1 + rgb * 0.25)                    # tonemapping doux
        rgb = np.clip(rgb, 0, 1) ** (1 / 2.2)
        alpha = np.where(onKnob, 1.0, floorShadow)
        rgb = np.where(onKnob[:, None], rgb, 0.0)
        img = np.concatenate([rgb, alpha[:, None]], 1).reshape(fh, fw, 4)
        # premultiplie pour le sous-echantillonnage, puis on revient en droit
        pm = img.copy(); pm[..., :3] *= pm[..., 3:4]
        pm = pm.reshape(H_PX, SS, W, SS, 4).mean((1, 3))
        a = pm[..., 3:4]
        out = np.where(a > 1e-4, pm[..., :3] / np.maximum(a, 1e-4), 0)
        frames.append(np.concatenate([out, a], -1))
    strip = np.concatenate(frames, 0)
    Image.fromarray((strip * 255 + 0.5).astype(np.uint8), "RGBA").save(f"{OUT}/knob_{kind}.png", optimize=True)
    print("ok", kind, strip.shape)

if __name__ == "__main__":
    kinds = sys.argv[2:] or ["cap", "grey", "metal"]
    for kd in kinds:
        render(kd)
