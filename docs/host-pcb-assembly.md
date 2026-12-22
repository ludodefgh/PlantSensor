# Myco Mini — Host PCB : plan d'assemblage manuel (hotplate)

> Pour le montage à la main du **host PCB v1.0.0 et v1.1** (bare boards JLCPCB + composants LCSC reçus en vrac).
> **v1.1** (sérigraphie « MYCO HOST v1.1 ») : 6 composants de plus, zone SOIL HF (§4), sonde peigne/bandes, points de test TP1-TP3 nus au dos.
> Reflow hotplate de la face avant, puis fer à souder pour le traversant.
> Le mapping référence ↔ LCSC est aussi dans `hardware/myco-mini-host-pcb/bom_jlcpcb.csv`.

---

## 1. Les trois groupes de pose

| Groupe | Quoi | Comment | Quand |
|---|---|---|---|
| **A — SMD face avant** | 32 composants en v1.0.0, 38 en v1.1 (voir §4) | Pâte + placement + **reflow hotplate** | En premier |
| **B — traversant face avant** | J1, J2 (barrettes 1×17) | Fer à souder | Après reflow + contrôle |
| **C — traversant face arrière** | BT1 (support CR2032) | Fer à souder, **côté pile = dos du PCB** | En dernier |
| — rien à poser | PROBE1, TP1-TP3 (v1.1) | Motif cuivre sous masque (sonde) ; pastilles de test nues au dos | — |

`BT1` est le **seul composant en face arrière**. Son support est traversant : on le pose au fer, en
dernier, pour ne pas le repasser sur la plaque et ne pas gêner l'accès aux pads avant.

---

## 2. Le plan visuel (vue à imprimer)

Layers demandés : **Edge.Cuts + F.Courtyard + User.2**. La couche **User.2 contient maintenant la
référence LCSC de chaque composant**, posée sur son empreinte (ajoutées en tant que `gr_text`, cf. §6).

**Imprimer depuis KiCad** (recommandé, échelle contrôlable) :
`Fichier ▸ Tracer…` → format **PDF**, cocher uniquement `Edge.Cuts`, `F.Courtyard`, `User.2`
(+ `F.Silkscreen` si on veut aussi les désignateurs), `Tracer sur une seule page`, échelle **1:1**
pour pouvoir poser les vrais composants dessus.

**Pré-rendus** (régénérables, non versionnés — dans `hardware/myco-mini-host-pcb/tmp/`) :
- `myco-host-assembly-map.svg` / `.png` — les 3 layers seuls (ce qui a été demandé)
- `myco-host-assembly-map-ref.svg` / `.png` — idem + `F.Silkscreen` (désignateurs jaunes en plus, plus facile à suivre)

Régénération :
```bash
cd hardware/myco-mini-host-pcb
kicad-cli pcb export svg --layers "Edge.Cuts,F.CrtYd,F.SilkS,User.2" \
  --mode-single --page-size-mode 2 --exclude-drawing-sheet \
  --output tmp/map.svg myco-mini-host-pcb.kicad_pcb
```

---

## 3. Séquence conseillée

1. **Pâte à braser** sur tous les pads F.Cu (pochoir, ou au doigt/seringue).
2. **Placement — commencer par le cluster SENSORS** (coin haut-gauche) : `U2`, `U3` et les 6 passifs
   autour (`C7 C8 C9 C10 R1 R2 R14`) sont à moins d'1 mm les uns des autres — les poser tant que la
   zone est dégagée. Attention au pad thermique central de `U2` (DFN-4) et `U3` (WSOF-6) : peu de pâte,
   sinon pont sous le boîtier.
3. Poser le reste des SMD (voir tableau §4). Vérifier l'**orientation broche 1** pour tous les boîtiers
   marqués « pin 1 » ci-dessous et pour les SOT-23 (`Q1 Q3 Q4`).
   Aucun condensateur n'est polarisé (tous céramiques).
4. **Reflow hotplate.** Profil MYS/SAC classique ; laisser refroidir sans bouger la carte.
5. **Contrôle visuel** : ponts sous `U2`/`U3` (loupe), tombstoning des 0603, `D1` et les SOT-25/SOT-23.
6. **Groupe B au fer** : `J1`, `J2` (barrettes femelles 1×17, face avant).
7. **Groupe C au fer** : `BT1` (support CR2032, face arrière).
8. Test alimentation avant de brancher quoi que ce soit (voir §5).

---

## 4. Tableau complet — désignateur ▸ LCSC ▸ position

Position = centre de l'empreinte en mm (repère PCB KiCad), pour recouper avec le plan.
Zone = cadre sérigraphié correspondant.

### Groupe A — SMD face avant (reflow hotplate)

#### Zone SENSORS (haut-gauche, dense)
| Réf | LCSC | Valeur / Part | Boîtier | Fonction | Pos (x,y) | Orientation |
|---|---|---|---|---|---|---|
| U2 | C2909890 | SHT40-AD1B-R2 | DFN-4 1.5×1.5 EP | Temp + humidité air, I²C 0x44, sur SENSOR_3V3 | 56.4, 25.3 | **pin 1** + pad thermique |
| U3 | C78960 | BH1750FVI-TR | WSOF-6 EP | Luminosité (lux), I²C 0x23, sur VOUT_3V3 | 55.7, 32.9 | **pin 1** + pad thermique |
| C7 | C14663 | 100 nF X7R | 0603 | Découplage SENSOR_3V3 au plus près de U2/U3 | 56.2, 22.3 | — |
| C8 | C14663 | 100 nF X7R | 0603 | Découplage SENSOR_3V3 au plus près de U2/U3 | 54.8, 30.6 | — |
| C9 | C157684 | 1 µF X5R | 0603 | Découplage SENSOR_3V3 (étage médian du réseau) | 59.4, 41.7 | — |
| C10 | C14663 | 100 nF X7R | 0603 | Découplage DVI du BH1750 (P1.12 → BH_DVI) | 61.25, 31.9 | — |
| R1 | C23162 | 4.7 kΩ 1% | 0603 | Pull-up I²C SDA (P1.10) sur SENSOR_3V3 | 61.0, 35.4 | — |
| R2 | C23162 | 4.7 kΩ 1% | 0603 | Pull-up I²C SCL (P1.11) sur SENSOR_3V3 | 61.0, 37.6 | — |
| R14 | C25803 | 100 kΩ 1% | 0603 | Pull-down ADDR du BH1750 (→ 0x23) | 53.75, 37.0 | — |

#### Zone SENSOR 3V3 (milieu-gauche)
| Réf | LCSC | Valeur / Part | Boîtier | Fonction | Pos (x,y) | Orientation |
|---|---|---|---|---|---|---|
| Q3 | C15127 | AO3401A (P-FET) | SOT-23 | Switch alim capteurs VOUT_3V3 → SENSOR_3V3, piloté par P1.14 SENSOR_EN | 60.2, 45.7 | **pin 1** |
| R13 | C25803 | 100 kΩ 1% | 0603 | Pull-up de gate Q3/Q4 (vers VOUT_3V3) | 60.2, 49.0 | — |

#### Zone BAT SENSE (centre)
| Réf | LCSC | Valeur / Part | Boîtier | Fonction | Pos (x,y) | Orientation |
|---|---|---|---|---|---|---|
| Q4 | C15127 | AO3401A (P-FET) | SOT-23 | Switch du haut du diviseur mesure batterie (BAT_RAW → BAT_SENSE_TOP), piloté par P1.14 | 77.0, 43.25 | **pin 1** |
| R11 | C22935 | 1 MΩ 1% | 0603 | Diviseur mesure batterie 2:1 (haut) → P1.13 BAT_SENSE | 80.5, 42.45 | — |
| R12 | C22935 | 1 MΩ 1% | 0603 | Diviseur mesure batterie 2:1 (bas) | 77.1, 39.6 | — |
| C3 | C14663 | 100 nF X7R | 0603 | Bypass HF près du connecteur (J1 côté pin 9) | 68.05, 45.6 | — |

#### Zone POWER IN (centre)
| Réf | LCSC | Valeur / Part | Boîtier | Fonction | Pos (x,y) | Orientation |
|---|---|---|---|---|---|---|
| C1 | C1713 | 10 µF 16V X5R | 0805 | Bulk d'entrée sur BAT_RAW | 76.85, 49.5 | — |
| Q1 | C15127 | AO3401A (P-FET) | SOT-23 | **Protection inversion de polarité** BAT_RAW → VDD_PROT — Source côté charge (≠ montage load-switch), voir journal de décisions | 75.9, 53.65 | **pin 1 — vérifier sens** |
| U4 | C2653639 | MAX40203AUK+T | SOT-23-5 | Diode idéale : bloque le back-feed du breakout/Pico-probe vers BAT_RAW (VDD_PROT → BOOST_IN) | 75.65, 57.95 | **pin 1** |

#### Zone BOOST 3V3 (centre-bas)
| Réf | LCSC | Valeur / Part | Boîtier | Fonction | Pos (x,y) | Orientation |
|---|---|---|---|---|---|---|
| U1 | C19261414 | XC9145B33CMR-G | SOT-25-5 | Régulateur boost → VOUT_3V3 (3.3V), EN sur P1.13 BOOST_EN | 75.4, 66.6 | **pin 1** |
| L1 | C404806 | 4.7 µH (TFM252012ALMA4R7M) | 1008 blindé | Inductance du boost (Isat 1.9A, circuit magnétique fermé) | 75.4, 62.85 | — |
| C2 | C1713 | 10 µF 16V X5R | 0805 | Condensateur d'entrée du boost (BOOST_IN) | 72.0, 64.5 | — |
| C4 | C1713 | 10 µF 16V X5R | 0805 | Condensateur de sortie du boost (VOUT_3V3) | 79.05, 66.8 | — |
| C5 | C1713 | 10 µF 16V X5R | 0805 | Condensateur de sortie du boost (VOUT_3V3) | 81.6, 66.8 | — |

#### Zone RGB LED (droite)
| Réf | LCSC | Valeur / Part | Boîtier | Fonction | Pos (x,y) | Orientation |
|---|---|---|---|---|---|---|
| D1 | C2843868 | XL-5050RGBC (RGB, anode commune) | SMD 5050-6P | LED d'état | 96.9, 63.2 | **pin 1 = coin haut-droit** (empreinte tournée de 90°) |
| R7 | C22962 | 220 Ω 1% | 0603 | Série canal **rouge** | 96.9, 57.8 | — |
| R8 | C105881 | 330 Ω 1% | 0603 | Série canal **vert** | 94.9, 57.7 | — |
| R9 | C105881 | 330 Ω 1% | 0603 | Série canal **bleu** | 99.1, 57.8 | — |

#### Zone RESET (droite-haut)
| Réf | LCSC | Valeur / Part | Boîtier | Fonction | Pos (x,y) | Orientation |
|---|---|---|---|---|---|---|
| SW2 | C318884 | TS-1187A-B-A-B | SMD 4P tact | Bouton reset : NRESET (J2 pin 1) → R10 → SW2 → GND | 97.2, 32.15 | — |
| R10 | C22962 | 220 Ω 1% | 0603 | Série bouton reset | 95.2, 26.06 | — |

#### Zone mode / SOIL PROBE (bas)
| Réf | LCSC | Valeur / Part | Boîtier | Fonction | Pos (x,y) | Orientation |
|---|---|---|---|---|---|---|
| SW1 | C501537 | DM-04-V (Diptronics) | SMD 8P, DIP 4 pos. | Sélection de mode (remplace EM-04-Q, footprint tourné 90°) | 84.8, 76.8 | repère pos. 1 |
| R3 | C22961 | 220 kΩ 1% | 0603 | Réseau RC sonde sol (P1.07 / P1.08) | 69.45, 79.5 | — |
| R4 | C22961 | 220 kΩ 1% | 0603 | Réseau RC sonde sol (P1.04 / P1.08) | 66.95, 79.5 | — |


#### Zone SOIL HF (v1.1 seulement — sous le trou de fixation, à gauche de J1)
| Réf | LCSC | Valeur / Part | Boîtier | Fonction | Pos (x,y) | Orientation |
|---|---|---|---|---|---|---|
| R16 | C23228 | 680 Ω 1% | 0603 | Attaque HF segment 2 / bandes (P1.02 → nœud P1.04) | 55.0, 68.6 | — |
| R15 | C23228 | 680 Ω 1% | 0603 | Attaque HF segment 1 / peigne (P1.05 → nœud P1.07) | 58.6, 68.6 | — |
| D3 | C81598 | 1N4148W | SOD-123 | Détecteur de crête, segment 2 | 57.0, 71.0 | **cathode à DROITE** (180°) |
| D2 | C81598 | 1N4148W | SOD-123 | Détecteur de crête, segment 1 | 62.22, 71.0 | **cathode à GAUCHE** (0°) |
| C11 | C1588 | 1 nF X7R | 0603 | Maintien du détecteur (SOIL_DET) | 57.9, 73.4 | — |
| R17 | C22935 | 1 MΩ 1% | 0603 | Fuite du détecteur | 61.36, 73.4 | — |

### Groupe B — traversant face avant (fer)
| Réf | LCSC | Part | Fonction | Pos (x,y) |
|---|---|---|---|---|
| J1 | *(à sourcer à part)* | Barrette femelle 1×17 P2.54 verticale | Interface breakout — rang 1 | 65.05, 26.06 |
| J2 | *(à sourcer à part)* | Barrette femelle 1×17 P2.54 verticale | Interface breakout — rang 2 | 90.45, 26.06 |

### Groupe C — traversant face arrière (fer, en dernier)
| Réf | LCSC | Part | Fonction | Pos (x,y) |
|---|---|---|---|---|
| BT1 | C70377 | Support pile CR2032 BS-6-1 (THT) | Alim pile, **monté au dos** | 77.4, 43.85 |

---

## 5. Notes / pièges

- **`Q1` — sens du P-FET.** `Q1` est en protection inversion de polarité (Source vers la charge),
  **pas** en load-switch. Le montage est visuellement identique au montage opposé et `Q1` avait été
  posé à l'envers à un moment ; le §4 de `docs/host-pcb-design-brief.md` contient encore l'erreur.
  Se fier au journal de décisions (`docs/pcb-design-decisions.md`) et au schéma, pas au brief.
- **`Q2` et `R5` n'existent pas** sur cette carte (supprimés, issue #20 : P1.08 attaque R3/R4
  directement). Si un sachet de pièces les attend, c'est normal qu'il n'y ait pas d'emplacement.
- **Substitutions déjà intégrées au BOM** : SHT41→**SHT40** (`U2`), EM-04-Q→**DM-04-V** (`SW1`,
  tourné 90°), inductance MLP2520→**TFM252012** (`L1`, blindée), Samsung 1 µF→**FH 0603X105K** (`C9`).
- **Pads thermiques `U2` / `U3`** : très peu de pâte au centre, sinon la pièce flotte ou fait un pont
  invisible sous le boîtier.
- **`D1`** : LED RGB **anode commune** ; marge de Vf serrée sur les canaux vert/bleu à 3.3 V
  (cf. journal §2.10). Broche 1 = coin **haut-droit** sur la carte : le `descr` du footprint
  `LED_SMD5050-6P` dit « bottom-right », mais pour l'empreinte non tournée ; `D1` est posée à 90°.
- **`D2` / `D3` (v1.1)** : montées **tête-bêche**, les deux cathodes (barre) se font face au milieu du bloc SOIL HF. Vérifier la barre de chaque diode contre la sérigraphie avant le reflow.
- **Ordre B puis C** : poser `J1`/`J2` avant `BT1` — une fois le support pile au dos, la carte ne
  repose plus à plat.
- **Firmware** : aucune image ne tourne encore sur cette architecture d'alim (pas de gestion
  `SENSOR_EN` / rail commuté), cf. issue #19. Le test §3.8 est purement électrique (continuité,
  tension des rails à vide) avant d'avoir du soft.

---

## 6. Ce qui a été ajouté sur User.2

La couche User.2 était vide. Ajout de **33 `gr_text`** (un par composant commandé chez LCSC/JLCPCB),
texte = référence LCSC, taille 0.6 mm, posé au centre de l'empreinte, orienté comme la pièce
(0° ou 90°). Bloc contigu inséré dans `myco-mini-host-pcb.kicad_pcb` juste après les `gr_text` de
sérigraphie « SENSORS … RGB LED ».

- N'affecte ni le cuivre, ni la sérigraphie, ni le DRC (vérifié : `kicad-cli pcb drc` → 0 violation).
- `J1`/`J2` non étiquetés (sourcés à part). `PROBE1` non étiqueté (pas un composant).
- `BT1` (face arrière) : label déporté à (71.0, 43.85) pour ne pas se superposer à `Q4`/`R11`/`R12`.
- `C2909890` (`U2`) déporté à x = 59.6 pour dégager la fente du bord de carte.
- Réversible : sélectionner tout sur User.2 dans KiCad et supprimer, ou `git checkout` du `.kicad_pcb`.
- Les positions sont ajustables à la main dans KiCad (les quelques labels serrés du cluster SENSORS
  notamment) sans rien casser.
