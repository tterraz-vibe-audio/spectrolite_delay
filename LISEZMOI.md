# Spectrolite Delay

Délai spectral (délai, retour et niveau dessinés selon la fréquence), VST3/CLAP Windows et Linux,
LV2 Linux, GPL 3. Étude et décisions : `../ETUDE_DELAY_SPECTRAL.md` (S-D1 à S-D7, hors du dépôt).

## État

- **Étape 1 faite** (2026-12-15) : moteur, tests, rendu hors ligne ; rendus jugés « très bons » par
  l'utilisateur, choix validés. Rien de publié, pas de distant.
- **Étape 2a faite** (2026-12-15) : greffon DPF **sans interface** (`DISTRHO_PLUGIN_HAS_UI 0`), VST3/CLAP
  Windows et Linux, LV2 Linux ; validateur VST3 47/47 Linux et Windows (deux messages « bypass parameter
  not correctly set » : assertions de DPF sans échec, à revoir avec l'interface) ; contrôle de bout en bout
  `build/clap_check` (6 cas, sortie = réponse calculée à 1e-7 près).
- Étape 2b (éditeur de courbes, spectrogramme, préréglages à l'oreille) : à faire.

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
| `tools/clap_check.cpp` | hôte CLAP minimal : sortie du greffon contre la réponse calculée (défauts, courbes d'un projet ou changées en marche, Sync au tempo de l'hôte ou à Tempo) |
| `tools/validate_vst3.sh` | validateur VST3 (SDK déjà dans `../noise_padifier_vst3/build/vst3val`) |
| `build.sh` | tests (options strictes puis celles de DPF), outil ; `BENCH=1`, `CPUS=0` (taskset) |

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

- Étape 2b : interface (éditeur de courbes de Thumpsten sur un axe en fréquence log, trois courbes
  DELAY | FEEDBACK | LEVEL, spectrogramme de la réponse, réglages, vu-mètres, préréglages, A/B, RANDOM,
  thème), préréglages à l'oreille.
- Construction en plusieurs fils si 0,2 s gêne pendant qu'on dessine (à mesurer dans l'hôte).
