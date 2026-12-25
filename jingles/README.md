# Jingles de la boîte à musique

Quatre petits sons de boîte à musique, joués à l'allumage, à l'extinction , pendant un téléchargement MediaHub et quand une carte est lue.

| Fichier | Quand | Son |
| --- | --- | --- |
| `demarrage.mp3` | à chaque démarrage | do-mi-sol-do montant, 1,3 s |
| `extinction.mp3` | extinction demandée (appui long sur Lecture, interface web) | sol-mi-do-sol descendant, 1,7 s |
| `carte.mp3` | carte acceptée, si rien ne joue (la musique de la carte démarre juste après) | blip de deux notes, 0,4 s |
| `telechargement.mp3` | début d'un téléchargement MediaHub, et chaque carte posée tant qu'il n'est pas fini | ding-dong ×2 doux, 1,4 s |

L'extinction par minuterie, inactivité ou batterie faible reste **silencieuse** : l'enfant dort peut-être.

## Installation

Rien à faire : les fichiers de ce dossier sont intégrés au firmware (`embedJingles.py`). Au
démarrage, la boîte copie dans `/jingles/` sur la carte SD ceux qui manquent (chemins réglés par
`JINGLE_STARTUP`, `JINGLE_SHUTDOWN`, `JINGLE_CARD`, `JINGLE_DOWNLOAD` dans `src/settings-override.h`).
Un fichier déjà présent sur la carte n'est jamais écrasé : pour changer un son, remplace-le sur la
carte par ton propre MP3 sous le même nom. Pour revenir au son d'origine, supprime-le : il revient
au démarrage suivant.

## Changer les sons

N'importe quel MP3 court convient (une voix enregistrée au téléphone, par exemple), sous le même nom.
Pour régénérer ou modifier les notes : `python3 jingles/generer_jingles.py` (numpy et ffmpeg).
