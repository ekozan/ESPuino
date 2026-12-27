# Installateur web de la boîte à musique

Page statique qui :

- **installe ou met à jour le firmware par USB** depuis Chrome ou Edge sur ordinateur
  ([ESP Web Tools](https://esphome.github.io/esp-web-tools/), Web Serial) ;
- **règle le WiFi** juste après l'installation (Improv Serial), ou **par Bluetooth** depuis un
  téléphone (Improv BLE, Web Bluetooth : Chrome sur Android et ordinateur, appli Bluefy sur iPhone).

L'image flashée (`firmware.factory.bin`) s'arrête à la fin de l'application : la NVS (réglages,
cartes) et la carte SD sont conservées, sauf si « Effacer l'appareil » est coché.

## Côté boîte

| Comment | Quand |
| --- | --- |
| USB (Improv Serial) | toujours actif |
| Bluetooth (Improv BLE) | 5 minutes, automatiquement si aucun WiFi connu n'est trouvé (point d'accès de secours ouvert), ou après **Suivant + Lecture** appuyés ensemble |
| Autorisation | un appui sur **Lecture** (une minute pour envoyer le WiFi). Inutile après Suivant + Lecture |
| « Faire sonner » | la boîte joue le jingle de démarrage |

Le Bluetooth s'éteint et rend sa mémoire après la configuration ou les 5 minutes. Pour le relancer,
il faut redémarrer la boîte.

## Publier

### GitHub Pages (automatique)

1. Dans le dépôt GitHub : *Settings → Pages → Source : GitHub Actions*.
2. Le workflow `web-installer` compile et publie à chaque push sur `master` (ou à la main depuis
   l'onglet *Actions*, sur `master`).

### Mise à jour par WiFi

Le firmware connaît l'adresse du site (`FIRMWARE_UPDATE_URL` dans `src/settings-override.h`).
L'onglet *Mises à jour* de l'interface de la boîte compare sa version à celle de `manifest.json` et
installe `firmware-ota.bin` en un clic. C'est le navigateur qui télécharge : le téléphone ou
l'ordinateur doit avoir accès à Internet.

### Ailleurs (nginx, cluster…)

```bash
pio run -e boite-s3-n16r8
python3 tools/prepare_web_installer.py
```

puis servir le dossier `web-installer/` **en HTTPS** : le navigateur refuse l'USB et le Bluetooth
sur une page en HTTP (sauf `http://localhost`).
