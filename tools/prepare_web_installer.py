#!/usr/bin/env python3
"""Copies the built firmware into web-installer/ and writes its ESP Web Tools manifest.

    pio run -e boite-s3-n16r8
    python3 tools/prepare_web_installer.py

The page in web-installer/ can then be served by any HTTPS web server (GitHub Pages,
nginx...). Web Serial and Web Bluetooth only work over HTTPS (or http://localhost).
"""
import json
import shutil
import subprocess
import sys
from pathlib import Path

ENV = "boite-s3-n16r8"
ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / ".pio" / "build" / ENV
SITE = ROOT / "web-installer"
IMAGE = "firmware/espuino-boite-s3.bin"
OTA_IMAGE = "firmware/firmware-ota.bin"


def version() -> str:
    try:
        return subprocess.check_output(
            ["git", "describe", "--always", "--dirty"], cwd=ROOT, text=True
        ).strip()
    except (OSError, subprocess.CalledProcessError):
        return "dev"


def main() -> int:
    # firmware.factory.bin = bootloader + partition table + boot_app0 + app, flashed at 0x0.
    # It stops at the end of the app: NVS (settings, card assignments) and the SD card are kept,
    # unless "erase" is ticked in the install dialog.
    factory = BUILD / "firmware.factory.bin"
    if not factory.is_file():
        print(f"{factory} missing: run 'pio run -e {ENV}' first", file=sys.stderr)
        return 1
    target = SITE / IMAGE
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(factory, target)
    ota = SITE / OTA_IMAGE
    shutil.copyfile(BUILD / "firmware.bin", ota)

    manifest = {
        "name": "Boîte à musique ESPuino",
        "version": version(),
        "new_install_prompt_erase": True,
        "builds": [{"chipFamily": "ESP32-S3", "parts": [{"path": IMAGE, "offset": 0}]}],
        # Not part of ESP Web Tools: read by the box's own web interface ("Updates" tab)
        "ota": {"path": OTA_IMAGE, "size": ota.stat().st_size, "platform": ENV},
    }
    (SITE / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n")
    print(f"web-installer ready: {manifest['version']}, {target.stat().st_size // 1024} KiB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
