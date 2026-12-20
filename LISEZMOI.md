# Spectrolite Delay

Délai spectral (délai, retour, niveau, diffusion et pan dessinés selon la fréquence), VST3/CLAP Windows
et Linux, LV2 Linux, GPL 3. Étude et décisions : `../ETUDE_DELAY_SPECTRAL.md` (S-D1 à S-D16, hors du dépôt ;
V2 au § 10).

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
- **Dépôt GitHub** `tterraz-vibe-audio/spectrolite_delay` (`origin`, `master` suivi ; créé privé le 2026-12-16, public
  depuis la release 1.0.0 ; description et topics comme les autres greffons).
- **Logo** (2026-12-16) : `doc/logo/` (SVG, PNG 512, 256, 64), fait par `../logos/faire_logos.py` (carte des échos
  de Rain down, liseré irisé) ; en tête du `README.md`.
- **Installateur Windows** (2026-12-16) : `installer/spectrolite.nsi` (NSIS, d'après Noise Padifier : VST3 obligatoire,
  CLAP et manuels FR/EN au choix, raccourcis du menu Démarrer, désinstalleur, clé `SpectroliteDelay`), fait par
  `build.sh` en dernier : `bin/Spectrolite-Delay-0.1.0-setup.exe` (**compiler les manuels avant**). Essayé sous Wine
  (préfixe neuf `build/wine_inst010`) : `/S` installe VST3, CLAP, manuels identiques à `bin/` et `doc/`, 2 raccourcis,
  `DisplayVersion` 0.1.0 dans `system.reg` ; `uninstall.exe /S` retire tout. Logo non employé (comme les autres).
- **V2 : diffusion et pan** (2026-12-16 ; S-D8 à S-D12 comme recommandé ; `DelayIR.hpp`, en tête) : courbes
  DIFFUSION (0-100 %, défaut 0) et PAN (L 100-R 100, défaut centre), clés `diffusion`, `pan` de l'état `curves`
  (absentes : défauts). Diffusion : l'écho n garde net (1 − d)ⁿ⁺¹ de son énergie (√(1 − d) sur g et sur le niveau),
  le reste déposé aux instants des échos sur des trames de 21 ms, étalé par deux réservoirs qui gardent l'énergie
  (σ = ½ d √(τ t)), rendu en trames de bruit à phase aléatoire (graines fixes : même son à chaque fois), différent à
  gauche et à droite ; longueur + 6σ. Pan : balance à puissance constante (√2 cos, sin), filtre à phase minimale
  calculé sur 32 768 points et interpolé. **Bouton PAN CURVE** (paramètre `pancurve`, coupé par défaut, demande de
  l'utilisateur) : coupé, la courbe est ignorée (centre ; ping-pong classique). **Ping-pong en miroir** (idée de
  l'utilisateur) : échos pairs en p, impairs en −p ; courbe à L 100 = ping-pong classique (identique au bit), au
  centre = pas de ping-pong : la courbe donne la largeur du ping-pong selon la fréquence (préréglage Ping-pong
  highs). Ma première règle (pairs à −1 + max(p, 0), impairs à 1 + min(p, 0)) remplacée.
  **Diffusion 0 et pan centre : identique au bit** à avant (8 réponses et 3 rendus comparés à l'outil d'avant).
  Énergie par octave à ±0,4 dB de d = 0 (Rain down, d = 0,3 et 1), corrélation G/D 0 à d = 1 ; construction
  +70 ms (diffusion), +130 ms (pan) à 30 s, 48 kHz. Interface : sélecteur à cinq onglets, échelles (%, L/C/R),
  lecture sous la souris, voile de la partie diffuse sur la carte des échos, RANDOM (diffusion ≤ 50 %, pan
  ≤ 50 %). Préréglages Spectral reverb, Dissolving echoes, Clean bass washed highs, Spread spectrum, Ping-pong
  haze, Ping-pong highs ; rendus `build/ecoute/v2/` (lead et pluck, `02a` sans diffusion pour comparer `02b`,
  `06a` ping-pong classique pour comparer `06b`). Tests 220, `clap_check` 16 cas (impulsion sur les deux entrées), validateur 47/47 Linux et Windows ; manuels FR/EN
  (11 pages), README, captures refaits ; installateur refait.
- **Release `v1.0.0` publiée** (2026-12-16, demande de l'utilisateur ; dépôt passé **public** le même jour) : numéro
  1.0.0 (`getVersion`, `VERSION` de l'installateur, `\author` des manuels, PDF recompilés avant `makensis`),
  README (lien vers la release, statut) ; validateur 47/47 Linux et Windows, installateur sous Wine (préfixe neuf
  `build/wine_inst100` : binaires identiques à `bin/`, manuels, désinstallé proprement). Fichiers dans
  `build/release/1.0.0/` (non suivi) : installateur, `Spectrolite-Delay-1.0.0-windows.zip` (VST3, CLAP),
  `Spectrolite-Delay-1.0.0-linux-x86_64.tar.gz` (VST3, CLAP, LV2), chacun avec `COPYING`,
  `THIRD_PARTY_LICENSES.txt` et les deux manuels ; manuels seuls ; notes `build/release/notes-1.0.0.md` ;
  `/usr/bin/gh release create`. Ligne sur la page de l'organisation ; aperçu social
  `../logos/apercu_social/spectrolite_delay.png` à téléverser à la main (Settings → Social preview).
  **Tout changement livré demande un nouveau numéro** ; seule la dernière release est gardée (règle des autres greffons).
- **Ducking** (2026-12-16, après la 1.0.0 ; demande de l'utilisateur, Clear de Tinplate écarté : second moteur de
  convolution, remise à zéro non temps réel, peu utile ici) : `SpectroliteDuck::Ducker` (`SpectroliteParams.hpp`,
  loi de Tinplate) ; paramètres `duck` (0-30 dB, 0 = off), `duck_threshold` (−60..0 dBFS, −30), `duck_attack`
  (1-200 ms, 10), `duck_release` (50-3000 ms, 300), sortie `meter_duck` ; **placés après Bypass** : aucune entrée
  de la 1.0.0 ne change d'indice (automation) ; jeux A/B de la 1.0.0 (19 valeurs) lus, ducking à ses défauts ;
  clés des préréglages de l'utilisateur `duck`… (absentes : défauts). Détecteur : crête du son sec tel qu'on
  l'entend (anneau lu à la latence), gain sur le délai après WIDTH, avant le mélange ; vu-mètre DEL après le
  ducking. Interface : section **4 DUCKING** (DUCK, THRESHOLD, ATTACK, RELEASE, vu-mètre CUT ; réglages pâles à
  DUCK off), MIX devient **5**, ECHOES rétrécie (carte 530 px) ; RANDOM ne touche pas au ducking (comme
  Tinplate). Préréglage d'usine **Ducked echoes** (375 ms, retour 60 %, DUCK 12 dB ; pas réglé à l'oreille).
  `render` : options `-d`, `-T`, `-A`, `-E`. Vérifié : tests 227 (stricts et `-ffast-math`, dont la loi : coupé
  exactement 1, attaque et relâchement à 1/e, retour exact à 0) ; `clap_check` 18 cas (dont ducking au seuil :
  identique, et 20 dB : modèle à 2e-8 ; sans le ducking dans le modèle : 5e-3, le cas le détecte) ; **DUCK à 0 :
  sortie identique au bit à la 1.0.0** sur les 16 cas d'avant (et à 20 dB sous le seuil) ; validateur 47/47 Linux
  et Windows (assertions de DPF déjà présentes en 1.0.0) ; captures `doc/captures/` refaites, manuels FR/EN
  (11 pages), README. Écoute : `build/ecoute/v3_ducking/` (lead et pluck, Ducked echoes avec DUCK 0 et 12 dB).
- **Release `v1.1.0` publiée** (2026-12-16, demande de l'utilisateur ; ducking) : numéro 1.1.0 (`getVersion`,
  `VERSION` de l'installateur, `\author` des manuels, README), `build.sh` complet (tests 227, `clap_check` 18 cas),
  validateur 47/47 Linux et Windows, installateur sous Wine (préfixe neuf `build/wine_inst110` : VST3, CLAP, manuels
  identiques à `bin/` et `doc/`, `DisplayVersion` 1.1.0, désinstallé proprement). Fichiers dans `build/release/1.1.0/`
  (même contenu que la 1.0.0), notes `build/release/notes-1.1.0.md` ; release `v1.0.0` retirée, étiquette gardée.
- **TEMPO verrouillé quand l'hôte donne son tempo** (2026-12-18, demande de l'utilisateur ; non commité, non
  publié) : sortie `host_tempo` (BPM, 0 = aucun ; dernière sortie, aucun indice d'entrée changé) ; le bouton TEMPO est
  alors pâle, montre le tempo de l'hôte (arc, valeur, bulle) et ne se règle plus (clic, molette, saisie). Drapeau
  de capture `SPECTROLITE_UI_DEMO_HOST=<BPM>` (hôte simulé). Captures `build/captures/tempo_host.png`,
  `tempo_nohost.png`.
- **Premier écho à 0, bouton AT 0 (FIRST ECHO)** (2026-12-18, demande de l'utilisateur, S-D14 de l'étude ; non
  commité, non publié) : paramètre `echo_zero` (coupé par défaut), **placé après `duck_release`** (aucune entrée de
  la 1.1.0 ne change d'indice), clé `echo_zero` des préréglages de l'utilisateur (absente : coupé), hors RANDOM
  (comme le ducking). L'écho n arrive à n τ au lieu de (n + 1) τ : toute la série un cran plus tôt, niveaux a gⁿ
  inchangés, écho 0 = le son à travers le filtre LEVEL (phase minimale) ; dans `DelayIR.hpp` : H sans le premier
  e^{−jφ}, fondu d'une réponse coupée pris au vrai instant de chaque écho (Tf + τ passé à `echoSums`), longueur et
  diffusion à n τ. Après le pré-retard, baissé par le ducking comme les autres, pair (à gauche) en ping-pong.
  Bouton sous l'échelle de la carte des échos ; carte et lecture sous la souris (« echoes for ») suivent. `render` :
  option `-Z`. Vérifié : tests 286 (série à n τ, réponse 100 ms plus tôt avec une courbe de niveau, ping-pong,
  réponse coupée, diffusion) ; `clap_check` 20 cas (deux avec écho 0 : ping-pong et pré-retard, Sync au tempo de
  l'hôte et ducking) ; **coupé : réponses identiques au bit à la 1.1.0** (7 configurations, `render -i` contre
  l'outil de `HEAD`) ; validateur 47/47 Linux et Windows ; rendus `build/ecoute/v4_echo0/` (lead et pluck, Tempo
  bands et Rain down au tempo, DELAY seul, avec et sans `_echo0` : le son commence 0,1-0,3 ms après la source au lieu
  de 100-200 ms). **Restent** : manuels FR/EN, README, captures de `doc/` ; carte des échos avec AT 0 non vue en
  capture (bouton coupé dans la démo).
- **Diffusion inversée, BLUR GROWS | CLEARS** (2026-12-18, demande de l'utilisateur, S-D15 de l'étude ; non commité,
  non publié) : paramètre `diffusion_clears` (coupé = GROWS, la diffusion d'avant), après `echo_zero`, clé des
  préréglages de l'utilisateur `diffusion_clears`, hors RANDOM. CLEARS : premiers échos flous, puis de plus en plus
  nets ; amplitude nette de l'écho n = 1 − β dⁿ (β = 1 − √(1 − d)) : écho 0 net à 1 − d de son énergie comme en GROWS,
  part floue ≈ dⁿ⁺¹ (un peu plus : 0,65 au lieu de 0,59 au 5e écho à d = 0,9) ; réponse exacte S(q) − β S(q d) (deux
  séries géométriques, fondu compris) ; énergie de chaque écho gardée ; étalement σ = ½ d τ pour tous les échos (celui
  des premiers en GROWS). Écho 0 (AT 0) flou aussi (choix de l'utilisateur). Sélecteur sous l'échelle de la carte des
  échos (échelle raccourcie, AT 0 dessous) ; carte (voile, part nette) suivie. `render` : option `-C`. Drapeaux de
  capture `SPECTROLITE_UI_DEMO_CLEARS`, `SPECTROLITE_UI_DEMO_AT0` (avec un préréglage). Vérifié : tests 309 (d = 0
  identique au bit au sans-diffusion, énergie par octave à 1 dB pour d = 0,3, 0,9, 1, rien avant le premier écho,
  part nette des échos 0-5, écho 0 et ping-pong, réponse coupée silencieuse à la fin et écho 9 exact) ;
  `clap_check` 21 cas ; **GROWS : identique au bit à la 1.1.0** (8 réponses, dont 2 diffusées) ; validateur 47/47
  Linux et Windows. Rendus `build/ecoute/v5_blur/` (lead, pluck : Dissolving echoes en GROWS d = 0,35 et 0,85, CLEARS
  d = 0,6 et 0,85, CLEARS 0,85 avec AT 0 en DELAY seul). Capture `build/captures/clears.png`. σ à régler à l'oreille.
- **Motifs des échos** (2026-12-18, non commité, non publié ; S-D16 de l'étude, § 14) : rangée sous la carte des
  échos (carte ramenée à 140 px) : **SWING** (50-75 %, paramètre `swing` : échos aux places impaires de la grille en
  retard de (2w − 1) τ ; AT 0 compris), **BOUNCE** (−100 à +100 %, `bounce` : chaque intervalle × 2^−b ; > 0 balle
  qui rebondit, < 0 ralenti), **SERIES FALL | RISE** (`rise` : série retournée, montée de −60 dB au plus fort puis
  rien, en autant d'échos que la décroissance de la bande la plus lente, au plus 30 s en retirant les premiers) ;
  texte du motif à droite ; **STEPS** sous PING-PONG (`steps` : 2, 4, 6, 8, 12, 16 ; position de l'écho n
  = p cos(2π n / STEPS), p = courbe PAN ou −1 ; 2 = ping-pong classique ; grisé sans PING-PONG). Réglages ajoutés
  après `diffusion_clears` (indices de la 1.1.0 inchangés), hors RANDOM. Calcul (`DelayIR.hpp`, `Pattern`) : formes
  exactes par classes d'échos (jusqu'à 16 classes : pan × parité du swing) pour SWING, RISE, STEPS ; BOUNCE : somme
  écho par écho (au plus 256 échos, intervalle ≥ 0,5 ms, −120 dB), par blocs de 1 024 cases vectorisés (phaseur par
  série de Taylor du demi-angle, ~1e-9) : construction 0,05 à 0,8 s sur les rendus, 1,7-3,7 s au pire mesuré
  (délais de 50-100 ms, retour 1, BOUNCE < 0, 30 s, option `-O3` du greffon) ; sans motif, temps de la 1.1.0 (mesuré,
  écart dans le bruit). `render` : `-w`, `-U`, `-k`, `-o`. Drapeaux de capture `SPECTROLITE_UI_DEMO_PATTERN`,
  `SPECTROLITE_UI_DEMO_RISE`. Vérifié : tests 375 (formes exactes = somme écho par écho pour swing, rise, steps
  4-16, courbe PAN, diffusion, réponse coupée) ; `clap_check` 24 cas ; **identique au bit à la 1.1.0 sans motif**
  (10 réponses) ; validateur 47/47 Linux et Windows ; captures `build/captures/pattern.png`, `rise.png`. Rendus
  `build/ecoute/v6_patterns/` (lead, pluck : 1 droit, 2 swing 66 %, 3 BOUNCE +40 %, 4 BOUNCE −40 %, 5 RISE, 6 RISE
  + AT 0 + swing, 7 ping-pong STEPS 8, 8 idem, courbe PAN aux aigus).
- **Fenêtre 1400 × 760** (2026-12-18, non commité ; choix de l'utilisateur sur captures 1200 et 1400) : rangée du
  bas **4 PATTERN** (FIRST ECHO AT 0, BLUR ; SWING, BOUNCE ; SERIES ; texte du motif) | ECHOES (carte seule,
  550 × 200 au lieu de 530 × 140) | **5 DUCKING** (190 px de large au lieu de 220) | **6 MIX** ; STEPS reste sous
  PING-PONG ; TIME, TONE & STEREO et l'en-tête décalés de 200 px (`kDX`), courbes 876 px de large ; flèches du
  signal 2 → 3 (vers le bas) et PATTERN → ECHOES → DUCKING → MIX. Positions du bas calculées depuis la droite
  (`kMixX`, `kDuckX`) et la gauche (`kPatX`). `tools/capture_ui.sh` : taille `SIZE` (défaut 1400x760). Compilé
  Linux et Windows sans avertissement, validateur VST3 Linux 47/47 ; essais `build/captures/essai_1400*.png`.
  Section 3 renommée **TONE & STEREO**, étiquette du groupe PAN CURVE, PING-PONG, STEPS : **PAN** (au lieu de STEREO) ;
  manuels et README aussi (PDF non recompilés).
- **Release `v1.2.0`** (2026-12-18, demande de l'utilisateur : « continue jusqu'à la release ») : tout ce qui
  précède depuis la 1.1.0 (TEMPO verrouillé, AT 0, BLUR, motifs, STEPS, fenêtre 1400 × 760, TONE & STEREO).
  Numéro 1.2.0 (`getVersion`, `VERSION` de l'installateur, `\author` des manuels, README) ; manuels FR/EN mis à jour
  (section 5.3 « 4 PATTERN », STEPS, TEMPO de l'hôte, compatibilité 1.0.0/1.1.0 ; 13 pages, recompilés avant
  `makensis`) ; captures `doc/captures/` refaites à 1400 × 760 (+ `schiller_pattern.png`) ; version de capture :
  souris ignorée avec `SPECTROLITE_UI_DEMO=-1` (pas de bulle). `build.sh` complet (tests 375, `clap_check` 24 cas,
  sans avertissement), validateur 47/47 Linux et Windows, installateur sous Wine (préfixe neuf
  `build/wine_inst120` : VST3, CLAP, manuels identiques, `DisplayVersion` 1.2.0, désinstallé proprement). Fichiers
  `build/release/1.2.0/`, notes `build/release/notes-1.2.0.md` ; release `v1.1.0` retirée, étiquette gardée.
- **Rendus de tous les préréglages par le greffon** (2026-12-18, après la 1.2.0) : `tools/clap_render.cpp`
  (hôte CLAP minimal : préréglage d'usine par numéro ou nom, paramètres et courbes donnés au greffon, 3 s de
  silence en temps réel pour la construction, puis le fichier et la queue jusqu'à −120 dBFS ; tout le greffon
  entendu, filtres, largeur, ducking compris, contrairement à `render`) ; `tools/ecoute_presets.sh SOURCE DIR` (les
  16 préréglages) ; lecture et écriture des WAV sorties de `render.cpp` dans `tools/WavFile.hpp` (`render`
  identique). Vérifié : Rain down par `clap_render` = `render` à 1,5e-8. Rendus `build/ecoute/v7_toc/` sur le click
  seul du préréglage Kick de Thumpsten (`render -p Kick -m 00200000`, crête −15 dBFS ; `build/ecoute/src_toc_thumpsten.wav`).
  Puis `v7_cloche/` (BELL 01 Noel de Hardstyle Forge, phrase de 15,6 s), `v7_tok/`, `v7_euphoric/` (préréglages Tok et
  Euphoric de Thumpsten, crête 0 dBFS : sorties jusqu'à +4,6 dBFS, WAV flottants non écrêtés).
- **Préréglage d'usine Underwater, release `v1.2.1`** (2026-12-20, demande de l'utilisateur) : écouter
  sous l'eau. Tout mouillé (MIX 100), AT 0 (le son lui-même passe par la réponse), RANGE 100 ms, échos de 45 ms
  (graves) à 25 ms (aigus), retour 0,5 → 0,4, BLUR 0,75 (queue courte, dense et floue), LEVEL 0 dB jusqu'à 500 Hz,
  −24 dB à 2 kHz, −48 dB à 5 kHz, silence au-delà de 8 kHz, HIGH CUT 1 800 Hz, WIDTH 60 %, OUTPUT −2 dB. Réglé
  sur des mesures de bandes, pas à l'oreille : crête de la boucle −8,6 dBFS (source 0), cloche −12,7 (source −7,9),
  kicks Tok et Kick de Thumpsten à 0 dBFS : +2,9 et +0,5 dBFS (graves accumulés). Rendus
  `build/ecoute/v8_underwater/` (`*_sec.wav` : sources). Tests 375 inchangés. Délai différent selon la
  fréquence gardé (proposé égal, refusé). Release : numéro 1.2.1 (`getVersion`, `VERSION`, `\author`, README),
  manuels FR/EN (liste des préréglages) recompilés, greffon et installateur refaits par `make` et `makensis` seuls
  (code du moteur inchangé : ni tests, ni validateur, ni essai sous Wine, décision) ; fichiers `build/release/1.2.1/`
  (même contenu que la 1.2.0), notes `build/release/notes-1.2.1.md` ; release `v1.2.0` retirée, étiquette gardée.
- Reste : écoute (V2 et ducking, `build/ecoute/v3_ducking/` ; écho 0, `build/ecoute/v4_echo0/` ; CLEARS,
  `build/ecoute/v5_blur/` ; motifs, `build/ecoute/v6_patterns/`), essai dans un hôte (TEMPO verrouillé, AT 0, BLUR,
  motifs, fenêtre 1400 × 760), préréglages à l'oreille (un préréglage de motif ?), installateur sur un vrai Windows.

## Fichiers

| Fichier | Rôle |
|---|---|
| `plugin/Curve.hpp` | courbes à points sur 20 Hz-20 kHz (échelle log), texte de l'état (`DelayCurves`) ; reprises de `UserEnvelope` de Thumpsten |
| `plugin/DelayIR.hpp` | réponse impulsionnelle calculée à partir des courbes (méthode A de l'étude) ; tout est décrit en tête du fichier |
| `plugin/Convolver.hpp` | convolution partitionnée de Noise Padifier, inchangée (espace de noms renommé) |
| `plugin/pffft/` | FFT (BSD), copie de celle de Noise Padifier |
| `tests/test_ir.cpp` | 220 contrôles (texte des courbes, retard pur, échos a·gⁿ, retard de groupe mesuré, Sync, phase minimale du niveau, coupe à 30 s sans repliement, ping-pong, anticipation, diffusion, pan, silence, convolueur) |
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
- Écoute de la V2 (`build/ecoute/v2/`), préréglages à l'oreille ; installateur sur un vrai Windows ; aperçu social à
  téléverser à la main. Prochaine release (nouveau numéro) : `getVersion`, `VERSION` de l'installateur, `\author` des
  manuels, PDF recompilés avant `makensis`, archives comme `build/release/1.0.0/`, retirer la release précédente
  (étiquette gardée).
- Écouter un son à travers tous les préréglages : `tools/ecoute_presets.sh SOURCE.wav build/ecoute/DOSSIER` (après
  `./build.sh` ; le vrai greffon CLAP, `build/clap_render`).
- Pistes vues, non proposées : carte des échos sans indication du pan ; ping-pong et diffusion à trames de 21 ms
  (flou sous 20 ms de retard).
- Captures : version autonome Windows `make -j1 -C plugin jack BUILD_DIR_SUFFIX=-demo
  DPF_TARGET_DIR=../build-demo/bin` + variables MinGW de `build.sh` +
  `CXXFLAGS="-DSPECTROLITE_UI_DEMO=-1 -DSPECTROLITE_UI_DEMO_THEME=<0|1> -DSPECTROLITE_UI_DEMO_PRESET=<n>
  -DSPECTROLITE_UI_DEMO_CURVE=<0-4> [-DSPECTROLITE_UI_DEMO_HOST=<BPM>] [-DSPECTROLITE_UI_DEMO_CLEARS]
  [-DSPECTROLITE_UI_DEMO_AT0] [-DSPECTROLITE_UI_DEMO_PATTERN] [-DSPECTROLITE_UI_DEMO_RISE]"`, puis `tools/capture_ui.sh build-demo/bin/spectrolite_delay.exe
  build/captures/<nom>.png` (la fenêtre s'ouvre sur l'écran ; avec `SPECTROLITE_UI_DEMO=-1`, la souris est ignorée : pas de bulle).
