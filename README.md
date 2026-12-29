# DS Mycelium (proto v7)

On sème un son, il pousse comme un mycelium. Synthé lent façon Vangelis (CS-80, *Blade Runner*), traits fins lumineux sur fond noir.

- **Écran du bas** : le terreau. On y sème, on guide, on coupe.
- **Écran du haut** : le réseau vu en 3D (caméra qui tourne lentement), sous une pluie de néons. Chaque nappe qui chante est une colonne de lumière ; chaque note jouée fait monter une petite lueur.

![réseau](docs/capture-reseau.png) ![fusion](docs/capture-fusion.png) ![potars](docs/capture-potars.png) ![pulse et pluie](docs/capture-potars-pulse-pluie.png) ![champignon](docs/capture-champignon.png) ![chemin de sève](docs/capture-chemin.png)

Extraits sonores enregistrés dans melonDS : `docs/apercu-melonds.mp3` (v1, nappes et mélodie) et `docs/apercu-pulse.mp3` (v2, avec la pulsation MARCH).

## Nouveautés v7 : une basse naturelle (remplace le rythme)

Plus aucune frappe ni motif : la basse **habille** le réseau comme un phénomène naturel. **R** choisit son caractère :

- **BREATH** (par défaut) : une respiration lente. La basse gonfle et s'ouvre à l'inspiration, retombe à l'expiration, avec un souffle grave ; chaque respiration a sa propre durée.
- **TIDE** : la houle. Plusieurs vagues lentes superposées, des séries plus fortes de temps en temps ; la hauteur se laisse tirer par la vague et l'écume (souffle clair) part quand elle déferle.
- **RUMBLE** : un grondement de terre au loin, rugueux, avec des roulements qui passent et font descendre la note.
- **OFF** : le grave tenu de la v1.

Le sous-grave (une octave dessous, légèrement désaccordé) crée un battement lent. La note glisse en quelques secondes vers la tonique ou celle de la colonie dominante (FOLLOW), le tonnerre fait rouler la basse, et le sol de la vue 3D respire avec elle.

Page 2, rangées EARTH / GROUND :

| Potar | Effet |
|---|---|
| RATE | Lenteur du cycle (respiration de 13 s à 3 s, période de la houle, fréquence des roulements) |
| CHAOS | Irrégularité (souffles inégaux, houle plus capricieuse, grondement plus rugueux) |
| DEPTH | Amplitude du mouvement de la basse (et ouverture de son timbre) |
| SUB | Niveau du sous-grave |
| TONE | Brillance de la basse |
| BREATH | Souffle / écume / roulement de bruit grave qui accompagne la basse |
| BEAT | Battement entre la basse et le sous-grave (0 à 2,5 Hz) |
| FOLLOW | 0 = reste sur la tonique ; haut = suit la note de la colonie dominante |

Extrait (BREATH, puis TIDE, puis RUMBLE) : `docs/apercu-basse-naturelle.mp3`.

## Nouveautés v6

### Dessiner dans le réseau : les chemins de sève
- **Glisse le stylet** pour tracer un chemin (pointillés ambrés). Au lâcher, une hyphe « coureuse » le suit point par point, plus vite que les autres.
- **La hauteur du tracé devient une mélodie** : en haut de l'écran = aigu. À chaque fois que la coureuse monte ou descend d'un degré de la gamme, la note est jouée, au rythme de la pousse. On dessine donc une mélodie lente que le mycélium joue en poussant.
- Partir **du réseau** : c'est la colonie touchée qui envoie la coureuse. Partir **du vide** : une spore est semée au début du tracé.
- La coureuse se ramifie normalement en chemin ; ses notes réorientent aussi la nappe de sa colonie. 4 chemins au maximum.
- Les gestes : **tape** = semer, **glisser** = chemin de sève, **appui long immobile** sur le réseau = champignon. (Le geste « guider » de la v1 est remplacé par les chemins.)

### Aigus lointains (AIR)
- Une voix très haute et douce, qui gonfle lentement, glisse tous les 5 à 9 s vers une autre note de l'accord de la colonie dominante, dérive d'un côté à l'autre et part dans l'écho, comme au loin.
- Potar **AIR** dans la rangée MIX (à la place de MASTER : le volume général se règle avec le curseur de la console).
- Elle prend un canal à la 3e nappe, qui n'a plus qu'un oscillateur.

## Nouveautés v5

### Fructification (remplace les fils élastiques)
- **Maintiens le stylet immobile sur le réseau** (un filament ou une spore) : un petit cercle orange se referme, puis un champignon pousse à cet endroit.
- Tant que tu tiens, il grandit (environ 4 s) et **tient un accord** : la tierce et la quinte au-dessus de la note de sa colonie, sur les 2 voix de mélodie. Plus le chapeau grandit, plus le son s'ouvre (filtre et résonance des nappes).
- **Au lâcher, il projette ses spores** : chacune sonne en retombant (une note de la gamme autour de l'accord), et quelques-unes **germent** en nouvelles colonies s'il reste de la place.
- Le champignon fane ensuite doucement (15 s environ). 3 champignons au maximum.
- Si le stylet bouge, on trace un chemin de sève (v6).

### Rythme : motifs mutants (remplacés en v7 par la basse naturelle)
- **R** active ou coupe la pulsation.
- Deux rythmes euclidiens (k coups répartis au mieux sur n pas) : un pour le tambour, un pour la basse, de longueurs différentes (par exemple 3 coups sur 16 contre 2 sur 12), donc ils se décalent l'un par rapport à l'autre. Le motif courant s'affiche en haut à droite (`D3/16 B2/12`).
- À chaque mesure, le motif peut **muter** (MUTATE) : un coup de plus ou de moins, rotation, nouvelle longueur. Parfois un **break** : silence, roulement ou demi-temps (affiché BREAK / ROLL / HALF).
- **GHOST** : frappes fantômes très douces entre les coups.
- Plus le réseau est vigoureux, plus il peut y avoir de coups, et plus les accents sont forts.
- Page 2 : TEMPO, MUTATE, BASS, DRUM / TUNE, DECAY, GHOST, FOLLOW.

## Nouveautés v4 : l'orage agite vraiment le son

THUNDR règle maintenant l'intensité de la tempête (agitation de fond + fréquence des tonnerres). Pendant l'orage :
- les nappes se désaccordent et tremblent, le filtre papillonne, le vibrato s'élargit ;
- l'écho s'emballe (réinjection plus forte) ;
- la pluie redouble (souffle, gouttes plus nombreuses et plus fortes, rafales plus marquées) ;
- chaque coup de tonnerre frappe aussi le tambour et ouvre le filtre ;
- les filaments zigzaguent et poussent plus vite ; éclairs sur les deux écrans.

Extrait avec THUNDR à 50 : `docs/apercu-orage.mp3`.

## Nouveautés v2

- **Couper = L maintenu + stylet** (main gauche, pratique pour un droitier). L tapé brièvement ouvre toujours les potars.
- **Pulsation façon Vangelis** : ligne de basse + tambour grave (timbale lointaine) en fond. (motifs fixes en v2, remplacés par les motifs mutants en v5).
- **Pluie à part entière** : son (niveau, ton, gouttes, largeur stéréo), vent en rafales, orage avec tonnerre et éclairs sur l'écran du haut.
- Potars sur 2 pages (R ou SELECT dans le panneau pour changer de page). GLIDE remplace RAIN sur la page 1.

## Jouer

| Geste / touche | Effet |
|---|---|
| Toucher un endroit vide | Semer une spore. Plus on sème haut, plus la note est aiguë. |
| Stylet maintenu immobile sur le réseau | Un champignon pousse et tient un accord ; au lâcher, il projette des spores qui sonnent et germent |
| Glisser le stylet | Tracer un chemin de sève : une hyphe le suit et joue la mélodie dessinée (haut = aigu) |
| **L** maintenu + stylet | Couper (filaments et pointes) |
| **R** | Caractère de la basse : BREATH, TIDE, RUMBLE, OFF |
| **A** | Semer une spore au hasard |
| **B** | Faner la colonie la plus récente |
| **X** | Changer de gamme : AEOLIAN, DORIAN, PHRYGIAN, MINOR PENTA, HIRAJOSHI |
| **Y** | Arrêter / relancer la rotation de la caméra du haut |
| Haut / bas | Vitesse de pousse (GROWTH) |
| Gauche / droite | Tonalité (D par défaut) |
| **START** | Pause (le réseau se fige, le son continue de résonner) |
| **SELECT** | Tout effacer |
| **L** (tapé) | Panneau de potars (B ou L pour revenir, R ou SELECT pour changer de page) |

## Comment ça vit

- Une spore lance 3 filaments (hyphes). Ils errent, se ramifient, et s'épuisent.
- **Chaque colonie tient une nappe** (sa note). Les 3 colonies les plus vigoureuses chantent ; la colonne de lumière en haut montre leur niveau.
- **Chaque embranchement fait naître une note voisine dans la gamme.** Selon MELODY, elle est jouée par la voix de mélodie, ou bien la nappe de la colonie glisse lentement vers elle.
- **Deux réseaux qui se touchent fusionnent** : une tierce sonne, le filtre des nappes s'ouvre un moment (le sol 3D s'éclaire), une onde part du point de contact.
- Les vieux filaments s'assombrissent puis disparaissent (LIFE). Quand toutes les pointes sont mortes, un vieux filament peut repartir quelques fois avant que la colonie ne s'éteigne.
- Le grave tenu (tonique) suit la présence du réseau : il s'installe doucement et se retire quand tout est mort.

## Potars (L)

Page 1 : SYNTH

| Rangée | Potars |
|---|---|
| SOUND | ATTACK (attaque 0,1 à 2,5 s), TAIL (relâchement 0,6 à 7,6 s), FILTER (ouverture du filtre), VIBRA (profondeur du vibrato retardé) |
| SPACE | ECHO (durée de l'écho 0,25 à 1,5 s), FDBK (réinjection), DRIFT (désaccord des 2 oscillateurs), GLIDE (durée du glissando entre deux notes de mélodie) |
| MYCEL | GROWTH (vitesse), BRANCH (fréquence des ramifications), LIFE (durée de vie des filaments et énergie des pointes), MELODY (poids de la mélodie : 0 = nappes seules) |
| MIX | PAD, LEAD, BASS (grave tenu et ligne de basse), AIR (aigus lointains) |

Page 2 : EARTH & RAIN

| Rangée | Potars |
|---|---|
| EARTH | RATE, CHAOS, DEPTH, SUB (voir « basse naturelle ») |
| GROUND | TONE, BREATH, BEAT, FOLLOW |
| RAIN | LEVEL (souffle de pluie), TONE (sombre à brillant), DENSE (fréquence des gouttes + nombre de traits de pluie), DROPS (force des gouttes) |
| STORM | WIND (rafales : le niveau ondule, la pluie balaie la stéréo et s'incline), SPEED (vitesse de chute des traits), THUNDR (fréquence des orages : tonnerre + éclairs), WIDTH (largeur stéréo de la pluie) |

La basse suit la vie du réseau : elle s'installe quand il pousse et s'efface quand il meurt.

Stylet : toucher un potar puis glisser verticalement. Croix : haut/bas = choisir, gauche/droite = régler.

## Le son

Tout passe par les 16 canaux matériels de la DS :

| Canaux | Rôle |
|---|---|
| 0 | Basse naturelle |
| 2 | Sous-grave (octave dessous, battement) |
| 1, 3 | Retours d'écho : les 2 unités de capture enregistrent la sortie du mixeur, ces canaux la relisent |
| 4-7 | 2 voix de mélodie, 2 oscillateurs désaccordés chacune |
| 8-12 | 3 nappes (2 + 2 + 1 oscillateurs) |
| 13 | Aigus lointains (AIR) |
| 14, 15 | Pluie, gouttes, vent et tonnerre (bruit) |

Le côté CS-80 : dents de scie doublées et désaccordées, attaque lente, filtre qui s'ouvre pendant l'attaque (on recalcule la forme d'onde en RAM, nombre d'harmoniques et petite résonance), vibrato qui n'arrive qu'après ~0,6 s, glissando entre deux notes d'une même voix (le ruban), et écho long réinjecté.

## Compiler

Même chaîne que ds-drone : devkitARM + libnds 2 (calico). Dans `C:\devkitPro\msys2` :

```
cd /c/chemin/vers/ds-mycelium
make
```

Seules libs : `-lnds9 -lm` (pas de Wi-Fi ni de SD pour l'instant).

## Limites connues (proto)

- Petits clics audibles quand le filtre bouge vite (la forme d'onde est réécrite pendant qu'elle joue).
- Une seule vue en haut.
- Pas de sauvegarde.

## Licence

MIT, voir [LICENSE](LICENSE).
