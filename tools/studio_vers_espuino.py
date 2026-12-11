#!/usr/bin/env python3
"""Convertit un pack d'histoires STUdio / Lunii (story.json + assets/) pour ESPuino.

Usage :
    python studio_vers_espuino.py SOURCE [SORTIE] [options]

SOURCE un pack (dossier contenant story.json et assets/, ou son .zip),
       ou un dossier quelconque : il est alors fouillé récursivement et chaque
       story.json trouvé est converti. Les .zip sont ouverts au passage (même
       s'ils contiennent plusieurs packs, ou d'autres zips) : ils sont décompressés
       dans un dossier temporaire, effacé ensuite ; le zip lui-même n'est pas modifié.
SORTIE dossier où créer le résultat. Par défaut : à côté du pack pour un pack
       seul, ou SOURCE/ESPuino pour une recherche récursive.

Résultat, un dossier par pack (copie : les packs d'origine ne sont jamais modifiés) :

    <Titre du pack>/
        couverture.png                  thumbnail.png du pack s'il existe, sinon
                                        l'image du premier écran
        01 - <Titre>/0 - titre.mp3      annonce du titre (audio du menu)
                     1 - histoire.mp3
                     carte.png          image du menu, à imprimer pour la carte RFID
        02 - <Titre>/...

ESPuino ignore les images dans ses playlists : elles ne gênent pas la lecture.

Avec ce découpage, on peut associer dans l'interface web d'ESPuino :
  - le dossier du pack, mode « tous les titres, récursif »  -> tout le pack à la suite ;
  - le dossier du pack, mode « sous-dossier aléatoire »     -> une histoire surprise ;
  - un sous-dossier, mode « livre audio »                   -> une histoire, avec reprise.

Les titres viennent, dans l'ordre : de --titres (un titre par ligne), du nom du nœud
dans story.json s'il n'est pas un identifiant, du tag ID3 « titre » du MP3, sinon
« Histoire 01 », « Histoire 02 »…

Un pack dont le dossier de sortie existe déjà est sauté (on peut relancer le
script après avoir ajouté des packs : seuls les nouveaux sont convertis).

Options :
    --titres FICHIER  fichier texte, un titre par ligne, dans l'ordre du menu
                      (seulement quand on convertit un seul pack)
    --sans-titre      ne pas copier l'annonce du titre, seulement l'histoire
    --sans-image      ne pas copier les images
    --plat            pas de sous-dossiers : « 01 - Titre.mp3 » directement dans le pack
    --simulation      affiche ce qui serait fait, sans rien copier

Python 3.8+ seulement, aucune dépendance.
"""
import argparse
import json
import re
import shutil
import sys
import tempfile
import zipfile
from pathlib import Path

UUID_RE = re.compile(r"^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$", re.I)


class PackError(Exception):
    """A pack that cannot be converted: reported, then the next pack is processed."""


def clean_name(text, max_len=60):
    """Name usable on a FAT32 SD card and by ESPuino."""
    text = re.sub(r'[<>:"/\\|?*\x00-\x1f]', " ", text)
    text = re.sub(r"\s+", " ", text).strip(" .")
    return text[:max_len].rstrip(" .") or "Sans titre"


def id3_title(path):
    """Title (TIT2) of an MP3's ID3v2 tag, or None. Minimal reader, no dependency."""
    try:
        with open(path, "rb") as f:
            head = f.read(10)
            if len(head) < 10 or head[:3] != b"ID3":
                return None
            version = head[3]
            size = (head[6] << 21) | (head[7] << 14) | (head[8] << 7) | head[9]
            data = f.read(size)
    except OSError:
        return None
    pos = 0
    while pos + 10 <= len(data):
        frame_id = data[pos:pos + 4]
        if frame_id[:1] == b"\x00":
            break
        raw = data[pos + 4:pos + 8]
        if version == 4:
            fsize = (raw[0] << 21) | (raw[1] << 14) | (raw[2] << 7) | raw[3]
        else:
            fsize = int.from_bytes(raw, "big")
        body = data[pos + 10:pos + 10 + fsize]
        if frame_id == b"TIT2" and body:
            encoding, text = body[0], body[1:]
            codec = {0: "latin-1", 1: "utf-16", 2: "utf-16-be", 3: "utf-8"}.get(encoding, "latin-1")
            title = text.decode(codec, errors="ignore").strip("\x00 ").strip()
            return title or None
        pos += 10 + fsize
    return None


class Pack:
    def __init__(self, folder, name=None):
        self.folder = folder
        self.assets = folder / "assets"
        with open(folder / "story.json", encoding="utf-8") as f:
            story = json.load(f)
        self.title = (story.get("title") or "").strip() or name or folder.name
        self.stages = {n["uuid"]: n for n in story["stageNodes"]}
        self.actions = {a["id"]: a for a in story["actionNodes"]}
        self.start = next((n for n in story["stageNodes"] if n.get("squareOne")), story["stageNodes"][0])
        self.thumbnail = next((p for p in folder.iterdir() if p.stem.lower() == "thumbnail" and p.is_file()), None)

    @staticmethod
    def is_story(node):
        """A story plays by itself and can be paused; a menu waits for OK / the wheel.
        Newer packs say it in "type", older ones (type "stage") only in controlSettings."""
        kind = node.get("type")
        if kind in ("story", "cover", "menu"):
            return kind == "story"
        cs = node.get("controlSettings", {})
        return bool(cs.get("autoplay") and (cs.get("pause") or not cs.get("ok"))) or "duration" in node

    def options(self, transition):
        """Stage nodes an okTransition leads to."""
        if not transition:
            return []
        action = self.actions.get(transition["actionNode"])
        return [self.stages[o] for o in action["options"] if o in self.stages] if action else []

    def stories(self):
        """List of (title node, story node) in menu order. Nested menus are followed,
        and a node met twice (stories lead back to the main menu) is ignored."""
        result, seen = [], {self.start["uuid"]}

        def walk(nodes, title_node):
            for node in nodes:
                if node["uuid"] in seen:
                    continue
                seen.add(node["uuid"])
                if self.is_story(node):
                    if node.get("audio"):
                        result.append((title_node or node, node))
                else:
                    # A menu with a single choice ("Une pomme pour deux" -> its story) announces
                    # the title of what follows. A menu with several choices ("Choisis ton
                    # histoire") does not: each choice then carries its own title.
                    children = self.options(node.get("okTransition"))
                    walk(children, node if len(children) == 1 else None)

        walk(self.options(self.start.get("okTransition")), None)
        return result


def title_for(index, title_node, story_node, pack, titles):
    if index < len(titles) and titles[index].strip():
        return titles[index].strip()
    for node in (title_node, story_node):
        name = (node.get("name") or "").strip()
        if name and not UUID_RE.match(name):
            return name
    for node in (story_node, title_node):
        if node.get("audio"):
            tag = id3_title(pack.assets / node["audio"])
            if tag:
                return tag
    return f"Histoire {index + 1:02d}"


def convert(pack, output, titles, with_title, flat, dry_run, with_images=True):
    items = pack.stories()
    if not items:
        raise PackError("aucune histoire trouvée dans story.json")
    width = max(2, len(str(len(items))))
    root = output / clean_name(pack.title)
    print(f"Pack « {pack.title} » : {len(items)} histoires -> {root}")

    def image_of(*nodes):
        return next((n["image"] for n in nodes if n.get("image")), None)

    copies = []
    if with_images and pack.thumbnail:
        copies.append((pack.thumbnail, root / ("couverture" + pack.thumbnail.suffix.lower())))
    elif with_images and image_of(pack.start):
        cover = image_of(pack.start)
        copies.append((cover, root / ("couverture" + Path(cover).suffix.lower())))
    for i, (title_node, story_node) in enumerate(items):
        name = f"{i + 1:0{width}d} - {clean_name(title_for(i, title_node, story_node, pack, titles))}"
        image = image_of(title_node, story_node) if with_images else None
        if flat:
            copies.append((story_node["audio"], root / f"{name}.mp3"))
            if image:
                copies.append((image, root / (name + Path(image).suffix.lower())))
            continue
        folder = root / name
        if image:
            copies.append((image, folder / ("carte" + Path(image).suffix.lower())))
        if with_title and title_node is not story_node and title_node.get("audio"):
            copies.append((title_node["audio"], folder / "0 - titre.mp3"))
        copies.append((story_node["audio"], folder / "1 - histoire.mp3"))

    copies = [(pack.assets / src if isinstance(src, str) else src, dst) for src, dst in copies]
    missing = [src.name for src, _ in copies if not src.is_file()]
    if missing:
        raise PackError(f"fichiers absents de assets/ : {', '.join(missing[:5])}" + (" …" if len(missing) > 5 else ""))
    if root.exists() and any(root.iterdir()):
        raise PackError(f"déjà converti, sauté ({root.name} existe et n'est pas vide)")

    for src, dst in copies:
        print(f"  {dst.relative_to(output)}")
        if not dry_run:
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, dst)


MAX_ZIP_DEPTH = 3  # zip inside a zip inside a zip


def zip_is_candidate(path):
    """A .zip worth extracting: it holds a story.json, or other zips that may."""
    try:
        with zipfile.ZipFile(path) as z:
            return any(Path(n).name.lower() == "story.json" or n.lower().endswith(".zip") for n in z.namelist())
    except (zipfile.BadZipFile, OSError):
        print(f"  !! {path.name} : zip illisible, ignoré")
        return False


def find_packs(source, output=None):
    """Packs directly reachable under source: folders holding story.json, and .zip
    files that hold a pack (or more zips). The output folder is never searched."""
    packs = []
    for path in sorted(source.rglob("*")):
        if output and (path == output or output in path.parents):
            continue
        if path.name.lower() == "story.json" and path.is_file():
            packs.append(path.parent)
        elif path.suffix.lower() == ".zip" and path.is_file() and zip_is_candidate(path):
            packs.append(path)
    return packs


class Converter:
    def __init__(self, output, titles, options):
        self.output, self.titles, self.options = output, titles, options
        self.done = self.failed = 0

    def run(self, path, label, depth=0):
        """Convert a pack folder, or every pack inside a .zip (extracted to a temporary
        folder, deleted afterwards; zips inside the zip are opened too)."""
        if path.is_dir():
            self.run_dir(path, label, path.name)
            return
        if depth >= MAX_ZIP_DEPTH:
            self.fail(label, "trop de zips imbriqués")
            return
        print(f"Décompression de {label}…")
        with tempfile.TemporaryDirectory() as tmp:
            try:
                with zipfile.ZipFile(path) as z:
                    z.extractall(tmp)
            except (zipfile.BadZipFile, OSError) as e:
                self.fail(label, f"zip illisible ({e})")
                return
            inner = find_packs(Path(tmp))
            if not inner:
                self.fail(label, "aucun story.json dans le zip")
                return
            for sub in inner:
                rel = sub.relative_to(tmp)
                sub_label = label if str(rel) == "." else f"{label}/{rel.as_posix()}"
                if sub.is_file():
                    self.run(sub, sub_label, depth + 1)
                else:
                    # A pack at the root of the zip is named after the zip (used only
                    # when story.json has no title).
                    self.run_dir(sub, sub_label, path.stem if str(rel) == "." else sub.name)

    def run_dir(self, folder, label, name):
        try:
            convert(Pack(folder, name), self.output, self.titles, *self.options)
            self.done += 1
        except PackError as e:
            self.fail(label, e)
        except (OSError, ValueError, KeyError) as e:
            self.fail(label, f"story.json illisible ({e})")
        print()

    def fail(self, label, reason):
        print(f"  !! {label} : {reason}")
        self.failed += 1


def main():
    parser = argparse.ArgumentParser(description="Convertit des packs STUdio/Lunii pour ESPuino.")
    parser.add_argument("source", type=Path, help="pack (dossier ou .zip) ou dossier à fouiller récursivement")
    parser.add_argument("sortie", type=Path, nargs="?", help="dossier de sortie")
    parser.add_argument("--titres", type=Path, help="fichier texte, un titre par ligne (un seul pack)")
    parser.add_argument("--sans-titre", action="store_true", help="ne pas copier l'annonce du titre")
    parser.add_argument("--sans-image", action="store_true", help="ne pas copier les images")
    parser.add_argument("--plat", action="store_true", help="tous les MP3 d'un pack dans un seul dossier")
    parser.add_argument("--simulation", action="store_true", help="ne rien copier")
    args = parser.parse_args()

    source = args.source.resolve()
    if not source.exists():
        sys.exit(f"Introuvable : {source}")
    if source.is_file() and not zip_is_candidate(source):
        sys.exit(f"Ce fichier n'est pas un zip contenant un story.json : {source}")
    single = source.is_file() or (source / "story.json").is_file()
    if single:
        packs = [source]
        output = (args.sortie or source.parent).resolve()
    else:
        output = (args.sortie or source / "ESPuino").resolve()
        packs = find_packs(source, output)
        if not packs:
            sys.exit(f"Aucun story.json trouvé dans {source}")
        print(f"{len(packs)} pack(s) ou zip(s) trouvé(s) dans {source}\n")

    titles = args.titres.read_text(encoding="utf-8").splitlines() if args.titres else []
    if titles and (len(packs) > 1 or packs[0].is_file()):
        print("--titres ignoré : il ne s'applique qu'à un seul pack.\n")
        titles = []

    conv = Converter(output, titles, (not args.sans_titre, args.plat, args.simulation, not args.sans_image))
    for path in packs:
        conv.run(path, path.name)
    done, failed = conv.done, conv.failed

    print(f"{done} pack(s) converti(s), {failed} sauté(s) ou en erreur -> {output}")
    if args.simulation:
        print("Simulation : rien n'a été copié.")
    elif done:
        print("Copie le contenu de ce dossier à la racine de la carte SD.")
    sys.exit(1 if failed and not done else 0)


if __name__ == "__main__":
    main()
