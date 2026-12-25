#!/usr/bin/env python3
"""Génère les jingles de la boîte à musique (son de boîte à musique synthétisé).

    python3 jingles/generer_jingles.py

Nécessite numpy et ffmpeg. Produit demarrage.mp3 (arpège montant) et
extinction.mp3 (arpège descendant), telechargement.mp3 (ding-dong), carte.mp3 (blip) à côté de ce script : mono, 44,1 kHz,
96 kbit/s, sans balises ID3.
"""
import pathlib
import subprocess
import tempfile
import wave

import numpy as np

RATE = 44100
OUT = pathlib.Path(__file__).resolve().parent


def note(freq, length):
    """Une lame de boîte à musique : attaque nette, partiels aigus qui s'éteignent vite."""
    t = np.arange(int(RATE * length)) / RATE
    tone = (
        1.00 * np.sin(2 * np.pi * freq * t) * np.exp(-t * 3.0)
        + 0.35 * np.sin(2 * np.pi * freq * 2.0 * t) * np.exp(-t * 6.0)
        + 0.12 * np.sin(2 * np.pi * freq * 3.0 * t) * np.exp(-t * 10.0)
        + 0.05 * np.sin(2 * np.pi * freq * 5.4 * t) * np.exp(-t * 18.0)
    )
    attack = np.minimum(t / 0.004, 1.0)  # 4 ms : évite le clic
    return tone * attack


def jingle(freqs, step, ring):
    lead = int(RATE * 0.05)  # 50 ms de silence : l'ampli a le temps de s'ouvrir
    total = lead + int(RATE * (step * (len(freqs) - 1) + ring))
    out = np.zeros(total)
    for i, f in enumerate(freqs):
        start = lead + int(RATE * step * i)
        n = note(f, ring if i == len(freqs) - 1 else ring * 0.8)
        n = n[: total - start]
        out[start : start + len(n)] += n * (1.0 if i == len(freqs) - 1 else 0.8)
    fade = int(RATE * 0.25)
    out[-fade:] *= np.linspace(1.0, 0.0, fade)
    return out / np.max(np.abs(out)) * 0.7  # environ -3 dBFS


def write_mp3(samples, name):
    pcm = (samples * 32767).astype("<i2").tobytes()
    with tempfile.TemporaryDirectory() as tmp:
        wav = pathlib.Path(tmp) / "j.wav"
        with wave.open(str(wav), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes(pcm)
        subprocess.run(
            ["ffmpeg", "-y", "-loglevel", "error", "-i", str(wav),
             "-codec:a", "libmp3lame", "-b:a", "96k", "-ac", "1",
             "-map_metadata", "-1", "-id3v2_version", "0", "-write_id3v1", "0",
             str(OUT / name)],
            check=True,
        )


# Do mi sol do (montant) puis sol mi do sol (descendant), dans l'aigu comme une boîte à musique
write_mp3(jingle([1046.5, 1318.5, 1568.0, 2093.0], step=0.11, ring=0.9), "demarrage.mp3")
write_mp3(jingle([1568.0, 1318.5, 1046.5, 784.0], step=0.16, ring=1.1), "extinction.mp3")
# Téléchargement en cours : deux petits « ding-dong » doux et répétés, plus discrets
write_mp3(jingle([1568.0, 1174.7, 1568.0, 1174.7], step=0.22, ring=0.7) * 0.7, "telechargement.mp3")
# Carte lue : un petit « blip » de deux notes, court et discret
write_mp3(jingle([2093.0, 2637.0], step=0.07, ring=0.3) * 0.6, "carte.mp3")
print("ok")
