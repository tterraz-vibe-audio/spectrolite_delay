# Spectrolite Delay

Délai spectral (délai, retour et niveau dessinés selon la fréquence), VST3/CLAP Windows et Linux,
LV2 Linux, GPL 3. Étude et décisions : `../ETUDE_DELAY_SPECTRAL.md` (S-D1 à S-D7, hors du dépôt).

## État

- **Étape 1 faite** (2026-12-15) : moteur, tests, rendu hors ligne ; rendus jugés « très bons » par
  l'utilisateur, choix validés. Rien de publié, pas de distant.
- **Étape 2a faite** (2026-12-15) : greffon DPF VST3/CLAP Windows et Linux, LV2 Linux ; contrôle de bout en
  bout `build/clap_check` (6 cas, sortie = réponse calculée à 1e-7 près).
- **Étape 2b faite en premier jet** (2026-12-15) : interface 1200 × 760 (redimensionnable) : éditeur des trois
  courbes DELAY | FEEDBACK | LEVEL sur la fréquence (log), courbe entendue en pointillé (SMOOTH, GRID), valeurs à
  la fréquence sous la souris, carte des échos (temps × fréquence, calculée à partir des profils, sans FFT),
  longueur de la réponse, réglages, vu-mètres, préréglages d'usine et de l'utilisateur (courbes comprises), A/B
  (courbes comprises, état `ab`), RANDOM (courbes tirées), thèmes SCHILLER (sombre) | FROST (clair), Bypass.
  Validateur VST3 47/47 Linux et Windows (les messages « bypass » de l'étape 2a ont disparu avec l'interface ;
  reste l'assertion `outparamsptr` de DPF, sans échec, comme Thumpsten). Captures `build/captures/` (non
  suivi). **Non essayée dans un vrai hôte** (souris, saisie au clavier, menus, redimensionnement).
- **Pré-retard et ping-pong** (commit `e61c1d6`, 2026-12-15) : PRE-DELAY (0-1 s, ou 0-4 temps arrondis à GRID
  avec Sync ; tampon circulaire devant la convolution, fondu de 20 ms) ; PING-PONG (entrée en mono, échos pairs
  à gauche, impairs à droite ; même coût). Sans eux, sortie identique au bit.
- **Anticipation de 5 ms** (commit `8a30af9`) : là où la courbe DELAY vaut 0 sur une bande, la partie acausale
  de la réponse était coupée (ondulation du niveau de −21 à +6 dB sur Dispersion zap) ; réponse calculée 5 ms
  plus tard, son sec retardé d'autant (latence 256 échantillons + 5 ms) : ondulation < 0,12 dB.
- **Section 4 MIX** (2026-12-16) : faders DRY, DELAY, OUTPUT et vu-mètres verticaux comme dans Tinplate ;
  paramètres `dry`, `wet` (−60 = off … +6 dB), `link` (défaut lié) ; liés, les deux faders montrent `mix`
  (puissance constante, automatisé par l'hôte) ; en liant, DRY fixe le mélange ; en déliant, les niveaux
  prennent ceux affichés. Section 3 devenue TONE & WIDTH (filtres, largeur, PING-PONG) ; RESPONSE sur une
  ligne au-dessus de la carte des échos. Préréglages d'usine inchangés (liés). Paramètres insérés avant `mix` :
  indices décalés (rien de publié). `clap_check` 12 cas (dont deux déliés), validateur 47/47 Linux et Windows.
- **Manuel français** `doc/manuel.tex` (brouillon, 9 pages ; captures `doc/captures/`, figures `doc/figures.py`) :
  à jour de tout ce qui précède ; **manuel anglais** `doc/manual.tex` (2026-12-16) ; PDF suivis, compilés dans
  `doc/` (`pdflatex` ×3, intermédiaires ignorés). `README.md` en anglais pour GitHub (« in development, no release »).
- **Dépôt GitHub privé** `tterraz-vibe-audio/spectrolite_delay` (`origin`, `master` suivi ; créé le 2026-12-16).
  Pas de topics ni de ligne sur la page de l'organisation tant qu'il est privé.
- **Logo** (2026-12-16) : `doc/logo/` (SVG, PNG 512, 256, 64), fait par `../logos/faire_logos.py` (carte des échos
  de Rain down, liseré irisé) ; en tête du `README.md`.
- **Installateur Windows** (2026-12-16) : `installer/spectrolite.nsi` (NSIS, d'après Noise Padifier : VST3 obligatoire,
  CLAP et manuels FR/EN au choix, raccourcis du menu Démarrer, désinstalleur, clé `SpectroliteDelay`), fait par
  `build.sh` en dernier : `bin/Spectrolite-Delay-0.1.0-setup.exe` (**compiler les manuels avant**). Essayé sous Wine
  (préfixe neuf `build/wine_inst010`) : `/S` installe VST3, CLAP, manuels identiques à `bin/` et `doc/`, 2 raccourcis,
  `DisplayVersion` 0.1.0 dans `system.reg` ; `uninstall.exe /S` retire tout. Logo non employé (comme les autres).
- Reste : écoute et essai dans un hôte, préréglages à l'oreille, installateur sur un vrai Windows, numéro 1.0.0, release
  (dépôt public : accord).

## Fichiers

| Fichier | Rôle |
|---|---|
| `plugin/Curve.hpp` | courbes à points sur 20 Hz-20 kHz (échelle log), texte de l'état (`DelayCurves`) ; reprises de `UserEnvelope` de Thumpsten |
| `plugin/DelayIR.hpp` | réponse impulsionnelle calculée à partir des courbes (méthode A de l'étude) ; tout est décrit en tête du fichier |
| `plugin/Convolver.hpp` | convolution partitionnée de Noise Padifier, inchangée (espace de noms renommé) |
| `plugin/pffft/` | FFT (BSD), copie de celle de Noise Padifier |
| `tests/test_ir.cpp` | 122 contrôles (texte des courbes, retard pur, échos a·gⁿ, retard de groupe mesuré, Sync, phase minimale du niveau, coupe à 30 s sans repliement, silence, convolueur) |
| `tools/render.cpp` | `build/render` : un WAV à travers le délai, ou la réponse seule (`-i`) ; options en tête du fichier |
| `tools/ecoute.sh`, `tools/boucle.py`, `tools/phrase_pluck.py` | rendus d'écoute dans `build/ecoute/` |
| `plugin/SpectroliteParams.hpp` | paramètres, états (`ab`, `curves`), préréglages d'usine (paramètres + courbes), `SpectroliteLaw::settings` |
| `plugin/SpectrolitePlugin.cpp` | DSP du greffon (fil de construction et fondu de Noise Padifier, tempo de l'hôte pour Sync) |
| `tools/clap_check.cpp` | hôte CLAP minimal : sortie du greffon contre la réponse calculée (12 cas : défauts, courbes d'un projet ou changées en marche, Sync au tempo de l'hôte ou à Tempo, pré-retard, ping-pong, faders déliés) |
| `plugin/SpectroliteUI.cpp` | interface (NanoVG) : structure de celle de Noise Padifier, éditeur de courbes de Thumpsten ; tout est décrit en tête du fichier |
| `plugin/SpectrolitePrefs.hpp`, `plugin/SpectroliteUserPresets.hpp` | thème (préférence de l'utilisateur), préréglages de l'utilisateur (`~/.config/spectrolite/presets/`, clé `curves`) |
| `tests/test_prefs.cpp`, `tests/test_user_presets.cpp` | 7 + 22 contrôles (courbes à 32 points relues exactement, locale à virgule) |
| `tools/capture_ui.sh` | capture de la version autonome sous Wine (drapeaux `SPECTROLITE_UI_DEMO*`, ci-dessous) |
| `tools/validate_vst3.sh` | validateur VST3 (SDK et validateurs déjà construits dans `../noise_padifier_vst3/build/vst3val`) |
| `build.sh` | tests (options strictes puis celles de DPF), outil, greffons, contrôle CLAP, installateur ; `BENCH=1`, `CPUS=0` (taskset) |
| `installer/spectrolite.nsi` | installateur Windows (NSIS) |

## Choix faits à l'implémentation (validés par l'utilisateur le 2026-12-15)

1. **Niveau hors de la boucle** : écho n au niveau a(f)·g(f)ⁿ (H = A e^{-jφ} / (1 − g e^{-jφ})) ;
   toujours stable (g ≤ 0,95).
2. **Niveau à phase minimale** (cepstre) : aucun pré-écho avant l'écho, même sur un bord raide ;
   un bord raide retarde un peu les fréquences voisines (comme un égaliseur analogique).
3. **Smooth** lisse les trois courbes (l'étude disait τ seul) : un bord raide de niveau ou de
   retour sonne aussi en temps.
4. **Range** : délai = y × Range (ms, 1000 par défaut ; avec Sync en temps, 4 par défaut,
   arrondi à des crans de 1/4 de temps, puis lissé : bandes au tempo raccordées par des chirps).
5. Niveau de −60 dB (y > 0) à +6 dB, y = 0 : silence ; retour 0-95 %.
6. Réponse plus longue que 30 s : les échos après L − F (F = min(L/4, 4 s)) décroissent en plus
   de 80 dB jusqu'à L (somme exacte, continue en fréquence) ; rien ne se replie (contrôlé).
7. Défauts par défaut des courbes : délai 0,3 (300 ms), retour 0,4 (38 %), niveau 0 dB.

## Mesures (CPU 0 seul, options de DPF)

- Construction d'une réponse : 15 ms (6 s, FFT 2^19) ; 150-200 ms (30 s, FFT 2^21), sur un fil.
- Retard de groupe mesuré contre la courbe (chirp 300 → 20 ms) : écart ≤ 0,04 ms.
- Dispersion d'un kick (rendu 1) : crête +4,2 dBFS contre −1 dBFS à l'entrée (les phases du kick
  réalignées) : Output nécessaire, comme pour Disperser.

## Écoute

`build/ecoute/` (non suivi) : sources `src_kick.wav` (préréglage Kick de Thumpsten),
`src_boucle.wav` (boucle synthétique à 140 BPM) ; rendus 1 kick zap (graves en retard,
0-40 ms), 2 kick aigus en retard, 3 pluie (aigus d'abord), 4 montée, 5 bandes au tempo,
6 réponse d'un chirp avec retour ; `lead/` : la phrase de lead de Hardstyle Forge (`lead.txt`, NEON LEAD,
PLUCK 0, 150 BPM) sèche (`00`) puis à travers Default, Rain down, Rise up, Tempo bands à 150 BPM, Rain down au
tempo (crans de 1/16), Long highs, Laser ; `pluck/` : les mêmes sur la phrase de pluck (`pluck.txt`, arpège
à la double croche, PLUCK 01 Saw à −18 LUFS, `tools/phrase_pluck.py`). Refaits par `CPUS=0 tools/ecoute.sh` (boucle :
`tools/boucle.py`) ; aide de l'outil en tête de `tools/render.cpp`.

## Pour reprendre

- Essai dans un vrai hôte : glisser des points, tension, double-clic, clic droit, saisie d'une valeur,
  menus (BEATS, GRID, préréglages, enregistrement), A/B, RANDOM, redimensionnement ; reconstruction de la
  réponse pendant qu'on glisse un point (jusqu'à 0,2 s à 30 s : à juger à l'oreille, sinon construction
  en plusieurs fils).
- Vrai hôte aussi : faders (glisser, lien, automation de `mix` liée), vu-mètres.
- Préréglages à l'oreille ; installateur sur un vrai Windows, version 1.0.0 (`getVersion`, `VERSION` de
  l'installateur, `\author` des manuels, PDF recompilés avant `makensis`), dépôt public et release (accord) ; aperçu social et ligne
  de la page de l'organisation au passage en public.
- Captures : version autonome Windows `make -j1 -C plugin jack BUILD_DIR_SUFFIX=-demo
  DPF_TARGET_DIR=../build-demo/bin` + variables MinGW de `build.sh` +
  `CXXFLAGS="-DSPECTROLITE_UI_DEMO=-1 -DSPECTROLITE_UI_DEMO_THEME=<0|1> -DSPECTROLITE_UI_DEMO_PRESET=<n>
  -DSPECTROLITE_UI_DEMO_CURVE=<0|1|2>"`, puis `tools/capture_ui.sh build-demo/bin/spectrolite_delay.exe
  build/captures/<nom>.png` (la fenêtre s'ouvre sur l'écran ; la bulle suit la vraie souris).
