# Carte alimentation et ampli de la boîte

Petite carte (75 × 55 mm, 2 couches) qui regroupe les trois montages ajoutés autour des modules :

- **maintien d'alimentation** : le bouton Lecture allume le TPS63020 (broche EN), puis l'ESP le
  garde allumé par le GPIO48 ;
- **coupure de l'ampli** : le GPIO17 alimente ou coupe le PAM8403 (veille, prise casque). L'ampli est
  alimenté par le 3,3 V du TPS63020, pour garder la même puissance sur batterie et sur USB ;
- **mesure de la batterie** : pont 100k / 100k vers le GPIO1 (`rdiv1 = rdiv2 = 100` dans le firmware).

Les modules (TPS63020, PAM8403, PCM5102, TP5000, BMS, diodes OU 1N5822) restent câblés comme avant.

![Placement](placement.png)

Schéma : [schema.pdf](schema.pdf). Nomenclature : [nomenclature.csv](nomenclature.csv).

## Connecteurs

| Repère | Broches | Vers |
|---|---|---|
| J1 (bornier 3) | BAT+, VSYS, GND | BAT+ après le BMS ; VSYS = sortie des diodes OU (entrée du TPS63020) |
| J2 (bornier 3) | EN, 3V3, GND | module TPS63020 : EN (couper sa liaison EN↔VIN si elle existe), VOUT 3,3 V, masse. PS du module à la masse, PG non branché |
| J3 (bornier 2) | AMP+, GND | entrée + / − du PAM8403 |
| J4 (2 broches) | PLAY, GND | bouton jaune (l'autre côté du bouton n'est plus relié à l'ESP) |
| J5 (5 broches) | 48, 17, 14, 1, GND | GPIO48, GPIO17, GPIO14, GPIO1 et masse de l'ESP32-S3 |
| JP1 (2 broches) | FORCE | cavalier : boîte allumée en permanence (flash USB, débogage) |

## Composants

Tout est traversant sauf les quatre MOSFET en SOT-23 (AO3401, 2N7002), faciles à souder au fer :
étamer une pastille, poser le composant, puis souder les deux autres.

| Repères | Valeur | Remarque |
|---|---|---|
| Q1, Q3 | AO3401 | P-MOSFET |
| Q2, Q4 | 2N7002 | N-MOSFET |
| R1, R2, R4, R5, R7, R8, R9 | 100 kΩ | 1/4 W |
| R3, R6 | 1 kΩ | 1/4 W |
| D3, D4 | 1N5817 | bague (cathode) côté pastille carrée « K » |
| C1 | 22 µF 16 V | électrolytique, + sur la pastille carrée |
| C2 | 470 µF 10 V | électrolytique, Ø 8 mm, + sur la pastille carrée |
| C3 | 100 nF | céramique |
| J1, J2 | bornier 3 points, pas de 5,08 mm | |
| J3 | bornier 2 points, pas de 5,08 mm | |
| J4, JP1 | barrette 2 broches 2,54 mm | + un cavalier pour JP1 |
| J5 | barrette 5 broches 2,54 mm | |

## État et suite

Les composants sont placés et les liaisons définies, mais **les pistes ne sont pas routées**.
Dans KiCad (8 ou 9 ; le projet a été généré avec la version 7) :

1. ouvrir `boite-alim.kicad_pro`, puis le PCB : le chevelu montre les liaisons à tracer ;
2. router en 0,5 mm pour les signaux et **1 mm pour 3V3, AMP+ et GND** (courant de l'ampli) ;
3. ajouter un plan de masse sur la face arrière (zone GND), puis lancer le DRC ;
4. *Fichier → Fabrication → Gerbers* et perçage, à envoyer au fabricant (JLCPCB, PCBWay…).

`generer.py` régénère le schéma, le PCB et la nomenclature depuis la liste de composants (il
écrase les fichiers : à ne relancer qu'avant le routage). Il faut le Python de KiCad (`pcbnew`)
et `pip install kiutils`.
