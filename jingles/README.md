# Jingles de la boîte à musique

Deux petits sons de boîte à musique, joués à l'allumage et à l'extinction.

| Fichier | Quand | Son |
| --- | --- | --- |
| `demarrage.mp3` | à chaque démarrage | do-mi-sol-do montant, 1,3 s |
| `extinction.mp3` | extinction demandée (appui long sur Lecture, interface web) | sol-mi-do-sol descendant, 1,7 s |

L'extinction par minuterie, inactivité ou batterie faible reste **silencieuse** : l'enfant dort peut-être.

## Installation

Rien à faire : les fichiers de ce dossier sont intégrés au firmware (`embedJingles.py`). Au
démarrage, la boîte copie dans `/jingles/` sur la carte SD ceux qui manquent (chemins réglés par les
`JINGLE_…` dans `src/settings-override.h`). Un fichier déjà présent sur la carte n'est jamais écrasé :
pour changer un son, remplace-le sur la carte par ton propre MP3 sous le même nom. Pour revenir au
son d'origine, supprime-le : il revient au démarrage suivant.

Le jingle de démarrage joue au volume de démarrage (plafonné par `BOOT_VOLUME_MAX`), celui
d'extinction jamais plus fort que le volume initial. Poser une carte pendant le jingle le coupe.

## Changer les sons

N'importe quel MP3 court convient (une voix enregistrée au téléphone, par exemple), sous le même nom.
Pour régénérer ou modifier les notes : `python3 jingles/generer_jingles.py` (numpy et ffmpeg).
