# Jingles de la boîte à musique

Petits sons de boîte à musique, joués par la boîte elle-même.

| Fichier | Quand | Son |
| --- | --- | --- |
| `demarrage.mp3` | à chaque démarrage | do-mi-sol-do montant, 1,3 s |
| `carte.mp3` | carte acceptée, si rien ne joue (la musique de la carte démarre juste après) | blip de deux notes, 0,4 s |
| `extinction.mp3` | extinction demandée (appui long sur Lecture, interface web) | sol-mi-do-sol descendant, 1,7 s |
| `telechargement.mp3` | début d'un téléchargement MediaHub, et chaque carte posée tant qu'il n'est pas fini | ding-dong ×2 doux, 1,4 s |

L'extinction par minuterie, inactivité ou batterie faible reste **silencieuse** : l'enfant dort peut-être.

## Installation

Copier les deux fichiers sur la carte SD dans `/jingles/` (chemins réglés par `JINGLE_STARTUP` et
`JINGLE_SHUTDOWN` dans `src/settings-override.h`). Sans fichier, la boîte reste silencieuse.

Poser une carte pendant le son de démarrage le coupe.

## Événements

Chaque son est lié à un événement (`src/Sounds.h`). Le code signale seulement l'événement, et
`src/Sounds.cpp` décide quoi jouer. Les règles sont les mêmes pour tous :

- jamais par-dessus une histoire, même en pause ;
- rien quand la minuterie de sommeil est active, ni en Bluetooth ;
- jamais plus fort que le volume initial (au démarrage : le volume de démarrage, plafonné par `BOOT_VOLUME_MAX`).

L'événement « erreur » (carte inconnue, fichier absent, hub injoignable…) n'a pas de son par défaut :
définir `JINGLE_ERROR` pour lui en donner un.

## Changer les sons

N'importe quel MP3 court convient (une voix enregistrée au téléphone, par exemple), sous le même nom.
Pour régénérer ou modifier les notes : `python3 jingles/generer_jingles.py` (numpy et ffmpeg).
