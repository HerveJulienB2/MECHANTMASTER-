#!/usr/bin/env python3
"""Textures de matiere raccordables (tuiles) : peinture poudre grise, aluminium brosse, anodise noir."""
import sys
import numpy as np
from PIL import Image

OUT = sys.argv[1] if len(sys.argv) > 1 else "Assets"
rng = np.random.default_rng(65)

def blur_periodic(a, sx, sy):
    h, w = a.shape
    fy = np.fft.fftfreq(h)[:, None]; fx = np.fft.fftfreq(w)[None, :]
    g = np.exp(-2 * (np.pi ** 2) * ((fx * sx) ** 2 + (fy * sy) ** 2))
    return np.real(np.fft.ifft2(np.fft.fft2(a) * g))

def norm(a):
    a = a - a.mean()
    return a / (np.abs(a).max() + 1e-9)

def save(arr, name):
    Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGB").save(f"{OUT}/{name}", optimize=True)
    print("ok", name)

N = 512
# --- peinture poudre gris clair, legere patine (facon appareils de mesure des annees 60)
fine = norm(blur_periodic(rng.standard_normal((N, N)), 0.7, 0.7))
orange = norm(blur_periodic(rng.standard_normal((N, N)), 3.0, 3.0))       # peau d'orange
mottle = norm(blur_periodic(rng.standard_normal((N, N)), 40, 40))
v = 205 + fine * 6 + orange * 4 + mottle * 5
specks = rng.random((N, N)) > 0.9993
v = np.where(specks, v - 35, v)
# rayures tres fines et rares
img = np.zeros((N, N))
for _ in range(14):
    x0, y0 = rng.random() * N, rng.random() * N
    ang = rng.random() * np.pi
    L = rng.random() * 120 + 30
    for t in np.linspace(0, L, int(L * 2)):
        x = int(x0 + np.cos(ang) * t) % N; y = int(y0 + np.sin(ang) * t) % N
        img[y, x] = 1
img = blur_periodic(img, 0.5, 0.5)
v = v + norm(img) * 10
rgb = np.stack([v + 1, v + 3, v - 1], -1)
save(rgb, "tex_panel.png")

# --- aluminium brosse horizontal
streak = norm(blur_periodic(rng.standard_normal((N, N)), 90, 0.35))
streak2 = norm(blur_periodic(rng.standard_normal((N, N)), 20, 0.6))
v = 196 + streak * 22 + streak2 * 8 + mottle * 6
save(np.stack([v, v + 2, v + 3], -1), "tex_brushed.png")

# --- anodise noir (poignees, cadres d'ecran)
v = 34 + fine * 5 + orange * 3 + mottle * 4
save(np.stack([v, v + 1, v + 2], -1), "tex_dark.png")
