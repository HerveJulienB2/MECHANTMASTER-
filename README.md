# Méchant Master

*by Méchant Humain* — finisseur de master et de pistes pour la musique électronique, au format VST3.

Sept modules en racks, réordonnables (patch ou poignées), chacun avec son bypass et son auto-gain :

1. **EQ** — égaliseur de console : passe-haut 24 dB/oct, grave, bas-médium, haut-médium, air. Cloches et shelves appariés au prototype analogique (pas de tassement de la courbe près de 20 kHz).
2. **COMPRESSOR** — compresseur de bus : détection stéréo liée, genou doux, relâchement auto, filtre de sidechain, mélange parallèle.
3. **SIDE CHAIN** — pompe synchronisée au tempo (LFO) et/ou entrée sidechain externe (compatible Ableton), option graves seuls.
4. **DRIVE** — huit couleurs de saturation (IRON, TAPE, CONSOLE, TRIODE, PENTODE, CRUSHER, FUZZ, FOLD), suréchantillonnées x8.
5. **SPICES** — stutter au tempo, modulation en anneau, bitcrush, brume.
6. **HALO** — nuage de grains et réverbération FDN qui s'efface sous le mix.
7. **SPACE** — basses mono (Linkwitz-Riley 24 dB/oct sur le canal S), largeur, air des côtés, profondeur, balance.

Section de sortie : étage analogique (CLASS A, VCA, TAPE), auto-gain global, gain, écrêteur doux sous plafond, true peak. Sonomètre EBU R128 (intégré, momentané, court terme, LRA, true peak) avec cibles.

## Qualité audio

- Saturation et section de sortie suréchantillonnées **x8**, filtres FIR à **phase linéaire** (bande passante plate jusqu'à 0,45 fs, réjection 90 dB).
- Latence constante de 145 échantillons, compensée par l'hôte.
- Tous les réglages sont lissés (aucun clic), traitement en double précision dans les filtres.
- Mesures automatiques à chaque build (`Tests/DspTest.cpp`) : transparence (résidu −73 à −85 dB), repliement de l'écrêteur (−75 dB à 44,1 kHz), sonie EBU (−23,0 LUFS exact), auto-gain, stabilité de tous les modes.

## Installation

Téléchargez le zip de votre système dans la release **latest**, décompressez-le, puis copiez `Mechant Master.vst3` dans votre dossier VST3 (macOS : `~/Library/Audio/Plug-Ins/VST3`).

## Compilation

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Options : `-DBUILD_TESTS=ON` (mesures du moteur audio), `-DBUILD_SNAPSHOT=ON` (capture PNG de l'interface), `-DJUCE_PATH=...` (copie locale de JUCE).
Outils : `tools/render_knobs.py` (rendu 3D des potards), `tools/make_textures.py` (matières).
