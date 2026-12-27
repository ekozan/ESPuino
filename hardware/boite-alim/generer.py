#!/usr/bin/env python3
"""Generates the KiCad project of the box's power board: power latch (TPS63020 EN),
amplifier switch and battery-voltage divider. Run with the Python that ships with KiCad
(it needs pcbnew) plus `pip install kiutils`:  python3 generer.py

Outputs boite-alim.kicad_pro / .kicad_sch / .kicad_pcb (components placed, not routed) and
nomenclature.csv. The schematic and the board stay linked: KiCad's "Update PCB from schematic"
works on them.
"""
import copy
import csv
import uuid
from pathlib import Path

from kiutils.symbol import SymbolLib

HERE = Path(__file__).resolve().parent
NAME = "boite-alim"
KSYM = Path("/usr/share/kicad/symbols")
KFP = Path("/usr/share/kicad/footprints")
NS = uuid.UUID("6d1b4b0e-7c1a-4f4e-9a52-1d0c6a3b7e10")  # stable UUIDs between runs


def uid(*parts):
    return str(uuid.uuid5(NS, "/".join(str(p) for p in parts)))


ROOT = uid("root")

# ---------------------------------------------------------------- components
FP_R = "Resistor_THT:R_Axial_DIN0207_L6.3mm_D2.5mm_P10.16mm_Horizontal"
FP_D = "Diode_THT:D_DO-41_SOD81_P10.16mm_Horizontal"
FP_SOT = "Package_TO_SOT_SMD:SOT-23"
# ref: (lib, symbol, value, footprint, schematic x, y, {pin: net}, description)
PARTS = {
    # Power latch
    "Q1": ("Transistor_FET", "AO3401A", "AO3401", FP_SOT, 101.6, 58.42, {"1": "Q1_G", "2": "VSYS", "3": "EN"}, "P-MOSFET, alimente l'EN du TPS63020"),
    "R1": ("Device", "R", "100k", FP_R, 88.9, 45.72, {"1": "VSYS", "2": "Q1_G"}, "rappel grille Q1"),
    "Q2": ("Transistor_FET", "2N7002", "2N7002", FP_SOT, 68.58, 76.2, {"1": "Q2_G", "2": "GND", "3": "Q1_G"}, "N-MOSFET, maintien par le GPIO48"),
    "R3": ("Device", "R", "1k", FP_R, 50.8, 81.28, {"1": "PWR_HOLD", "2": "Q2_G"}, "série grille Q2"),
    "R4": ("Device", "R", "100k", FP_R, 60.96, 88.9, {"1": "Q2_G", "2": "GND"}, "rappel grille Q2 (boîte éteinte = bloqué)"),
    "D3": ("Device", "D_Schottky", "1N5817", FP_D, 81.28, 104.14, {"1": "BTN", "2": "Q1_G"}, "bouton Lecture -> grille Q1"),
    "D4": ("Device", "D_Schottky", "1N5817", FP_D, 50.8, 104.14, {"1": "BTN", "2": "PLAY"}, "lecture du bouton par le GPIO18"),
    "R2": ("Device", "R", "100k", FP_R, 116.84, 76.2, {"1": "EN", "2": "GND"}, "décharge EN"),
    "C1": ("Device", "C_Polarized", "22uF", "Capacitor_THT:CP_Radial_D5.0mm_P2.00mm", 127.0, 76.2, {"1": "EN", "2": "GND"}, "maintien EN ~2 s, 16 V"),
    "JP1": ("Jumper", "Jumper_2_Open", "FORCE", "Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical", 116.84, 40.64, {"1": "VSYS", "2": "EN"}, "cavalier : allumage forcé (flash USB)"),
    # Amplifier switch
    "Q3": ("Transistor_FET", "AO3401A", "AO3401", FP_SOT, 223.52, 58.42, {"1": "Q3_G", "2": "3V3", "3": "AMP_VCC"}, "P-MOSFET, alimentation PAM8403 depuis le 3,3 V"),
    "R5": ("Device", "R", "100k", FP_R, 210.82, 45.72, {"1": "3V3", "2": "Q3_G"}, "rappel grille Q3"),
    "Q4": ("Transistor_FET", "2N7002", "2N7002", FP_SOT, 190.5, 76.2, {"1": "Q4_G", "2": "GND", "3": "Q3_G"}, "N-MOSFET, commande par le GPIO17"),
    "R6": ("Device", "R", "1k", FP_R, 172.72, 81.28, {"1": "PA_EN", "2": "Q4_G"}, "série grille Q4"),
    "R7": ("Device", "R", "100k", FP_R, 182.88, 88.9, {"1": "Q4_G", "2": "GND"}, "rappel grille Q4"),
    "C2": ("Device", "C_Polarized", "470uF", "Capacitor_THT:CP_Radial_D8.0mm_P3.50mm", 241.3, 76.2, {"1": "AMP_VCC", "2": "GND"}, "réservoir ampli, 10 V"),
    # Battery measurement
    "R8": ("Device", "R", "100k", FP_R, 190.5, 134.62, {"1": "BAT+", "2": "VBAT_ADC"}, "pont diviseur (rdiv1)"),
    "R9": ("Device", "R", "100k", FP_R, 200.66, 154.94, {"1": "VBAT_ADC", "2": "GND"}, "pont diviseur (rdiv2)"),
    "C3": ("Device", "C", "100nF", "Capacitor_THT:C_Disc_D5.0mm_W2.5mm_P5.00mm", 215.9, 154.94, {"1": "VBAT_ADC", "2": "GND"}, "filtrage ADC"),
    # Connectors
    "J1": ("Connector", "Screw_Terminal_01x03", "BAT+/VSYS/GND", "TerminalBlock:TerminalBlock_bornier-3_P5.08mm", 63.5, 134.62, {"1": "BAT+", "2": "VSYS", "3": "GND"}, "entrée : batterie (après BMS), VSYS (sortie diodes OU), masse"),
    "J2": ("Connector", "Screw_Terminal_01x03", "EN/3V3/GND", "TerminalBlock:TerminalBlock_bornier-3_P5.08mm", 63.5, 157.48, {"1": "EN", "2": "3V3", "3": "GND"}, "module TPS63020 : EN (sortie), VOUT 3,3 V (entrée, pour l'ampli), masse"),
    "J3": ("Connector", "Screw_Terminal_01x02", "AMP+/GND", "TerminalBlock:TerminalBlock_bornier-2_P5.08mm", 104.14, 134.62, {"1": "AMP_VCC", "2": "GND"}, "sortie : alimentation PAM8403"),
    "J4": ("Connector_Generic", "Conn_01x02", "BTN_PLAY", "Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical", 104.14, 157.48, {"1": "BTN", "2": "GND"}, "bouton Lecture (jaune)"),
    "J5": ("Connector_Generic", "Conn_01x05", "ESP32", "Connector_PinHeader_2.54mm:PinHeader_1x05_P2.54mm_Vertical", 139.7, 144.78, {"1": "PWR_HOLD", "2": "PA_EN", "3": "PLAY", "4": "VBAT_ADC", "5": "GND"}, "vers l'ESP : GPIO48, GPIO17, GPIO18, GPIO1, GND"),
}
HOLES = ["H1", "H2", "H3", "H4"]  # board only (no symbol)

TEXTS = [
    (40.64, 30.48, "MAINTIEN D'ALIMENTATION (TPS63020 EN)", 2.0),
    (40.64, 116.84, "Lecture -> D3 tire la grille de Q1 : EN monte. L'ESP maintient par GPIO48 (Q2).\n"
     "Relâché trop tôt : C1 + R2 gardent EN ~2 s. D4 laisse l'ESP lire le bouton (GPIO18, pull-up interne).\n"
     "FORCE (JP1) : à poser pour flasher par USB sans appuyer sur Lecture.", 1.27),
    (165.1, 30.48, "COUPURE AMPLI (PAM8403)", 2.0),
    (165.1, 104.14, "GPIO17 haut = ampli alimenté par le 3,3 V du TPS63020 (même puissance sur batterie et sur USB).\nCoupé en veille et prise casque branchée.", 1.27),
    (165.1, 116.84, "MESURE BATTERIE (GPIO1)", 2.0),
    (165.1, 172.72, "100k / 100k : 3,6 V -> 1,8 V à l'ADC (rdiv1 = rdiv2 = 100). ~18 µA permanents.", 1.27),
    (40.64, 124.46, "CONNECTEURS", 2.0),
]

# ---------------------------------------------------------------- symbols
_libs = {}


def lib_symbol(lib, name):
    if lib not in _libs:
        _libs[lib] = SymbolLib.from_file(str(KSYM / f"{lib}.kicad_sym"))
    syms = {s.entryName: s for s in _libs[lib].symbols}
    s = syms[name]
    if s.extends:  # flatten: copy the parent's drawing under this name
        parent = copy.deepcopy(syms[s.extends])
        for p in parent.properties:
            for q in s.properties:
                if q.key == p.key:
                    p.value = q.value
        parent.entryName = name
        for u in parent.units:
            u.entryName = name
        parent.extends = None
        s = parent
    else:
        s = copy.deepcopy(s)
    s.libraryNickname = lib
    return s


def pins_of(sym):
    out = {}
    for u in sym.units:
        for p in u.pins:
            out[p.number] = (p.position.X, p.position.Y, p.position.angle or 0)
    return out


def fmt(v):
    return f"{v:.2f}".rstrip("0").rstrip(".")


def build_schematic():
    items, libsyms, pwr = [], {}, 0

    def wire(a, b):
        items.append(f'  (wire (pts (xy {fmt(a[0])} {fmt(a[1])}) (xy {fmt(b[0])} {fmt(b[1])})) (stroke (width 0) (type default)) (uuid {uid("w", a, b)}))')

    def power(kind, x, y, n):
        libsyms[f"power:{kind}"] = lib_symbol("power", kind)
        ref = f"#PWR0{n:02d}" if kind != "PWR_FLAG" else f"#FLG0{n:02d}"
        u = uid("pwr", kind, n)
        items.append(f'''  (symbol (lib_id "power:{kind}") (at {fmt(x)} {fmt(y)} 0) (unit 1) (in_bom yes) (on_board yes) (dnp no) (uuid {u})
    (property "Reference" "{ref}" (at {fmt(x)} {fmt(y + 6.35)} 0) (effects (font (size 1.27 1.27)) hide))
    (property "Value" "{kind}" (at {fmt(x)} {fmt(y + 3.81)} 0) (effects (font (size 1.27 1.27))))
    (property "Footprint" "" (at {fmt(x)} {fmt(y)} 0) (effects (font (size 1.27 1.27)) hide))
    (property "Datasheet" "" (at {fmt(x)} {fmt(y)} 0) (effects (font (size 1.27 1.27)) hide))
    (pin "1" (uuid {uid(u, "pin")}))
    (instances (project "{NAME}" (path "/{ROOT}" (reference "{ref}") (unit 1)))))''')

    for ref, (lib, name, value, fp, x, y, nets, _) in PARTS.items():
        sym = lib_symbol(lib, name)
        libsyms[f"{lib}:{name}"] = sym
        u = uid("sym", ref)
        pins = pins_of(sym)
        pin_lines = "\n".join(f'    (pin "{n}" (uuid {uid(u, n)}))' for n in pins)
        horizontal = name.startswith("D_") or name.startswith("Jumper")
        rx, ry = (x, y - 3.81) if horizontal else (x + 3.81, y - 1.27)
        vx, vy = (x, y + 3.81) if horizontal else (x + 3.81, y + 1.27)
        just = "" if horizontal else " (justify left)"
        items.append(f'''  (symbol (lib_id "{lib}:{name}") (at {fmt(x)} {fmt(y)} 0) (unit 1) (in_bom yes) (on_board yes) (dnp no) (uuid {u})
    (property "Reference" "{ref}" (at {fmt(rx)} {fmt(ry)} 0) (effects (font (size 1.27 1.27)){just}))
    (property "Value" "{value}" (at {fmt(vx)} {fmt(vy)} 0) (effects (font (size 1.27 1.27)){just}))
    (property "Footprint" "{fp}" (at {fmt(x)} {fmt(y)} 0) (effects (font (size 1.27 1.27)) hide))
    (property "Datasheet" "~" (at {fmt(x)} {fmt(y)} 0) (effects (font (size 1.27 1.27)) hide))
{pin_lines}
    (instances (project "{NAME}" (path "/{ROOT}" (reference "{ref}") (unit 1)))))''')
        for num, net in nets.items():
            px, py, ang = pins[num]
            a = (x + px, y - py)  # library Y axis points up
            d = {0: (-1, 0), 90: (0, 1), 180: (1, 0), 270: (0, -1)}[int(ang)]  # outward, schematic axes
            b = (a[0] + d[0] * 2.54, a[1] + d[1] * 2.54)
            wire(a, b)
            if net == "GND":
                if d[1] == 0:  # horizontal pin: go down to the ground symbol
                    c = (b[0], b[1] + 2.54)
                    wire(b, c)
                    b = c
                pwr += 1
                power("GND", b[0], b[1], pwr)
            else:
                ang_l, j = {(-1, 0): (180, "right"), (1, 0): (0, "left"), (0, -1): (90, "left"), (0, 1): (270, "right")}[d]
                items.append(f'  (label "{net}" (at {fmt(b[0])} {fmt(b[1])} {ang_l}) (fields_autoplaced) (effects (font (size 1.27 1.27)) (justify {j} bottom)) (uuid {uid("lbl", ref, num)}))')

    # GND, VSYS and BAT+ only come from the connector: flag them as driven for the ERC
    for i, net in enumerate(["GND", "VSYS", "BAT+", "3V3"]):
        fx, fy = 40.64 + i * 12.7, 180.34
        libsyms["power:PWR_FLAG"] = lib_symbol("power", "PWR_FLAG")
        power("PWR_FLAG", fx, fy, i + 1)
        if net == "GND":
            wire((fx, fy), (fx, fy + 2.54))
            pwr += 1
            power("GND", fx, fy + 2.54, pwr)
        else:
            wire((fx, fy), (fx, fy + 2.54))
            items.append(f'  (label "{net}" (at {fmt(fx)} {fmt(fy + 2.54)} 270) (fields_autoplaced) (effects (font (size 1.27 1.27)) (justify right bottom)) (uuid {uid("flag", net)}))')

    for x, y, t, size in TEXTS:
        t = t.replace('"', "'").replace("\n", "\\n")
        items.append(f'  (text "{t}" (at {fmt(x)} {fmt(y)} 0) (effects (font (size {size} {size}) {"bold" if size > 1.5 else ""}) (justify left bottom)) (uuid {uid("txt", x, y)}))')

    lib_text = "\n".join(libsyms[k].to_sexpr(indent=4) for k in sorted(libsyms))
    sch = f'''(kicad_sch (version 20230121) (generator eeschema)
  (uuid {ROOT})
  (paper "A4")
  (title_block
    (title "Boîte ESPuino : alimentation et ampli")
    (rev "1")
    (comment 1 "ESP32-S3 : GPIO48 = PWR_HOLD, GPIO17 = PA_EN, GPIO18 = Lecture, GPIO1 = VBAT")
    (comment 2 "TPS63020, PAM8403, PCM5102 et diodes OU restent en modules, câblés comme avant")
  )
  (lib_symbols
{lib_text}
  )
{chr(10).join(items)}
  (sheet_instances (path "/" (page "1")))
)
'''
    (HERE / f"{NAME}.kicad_sch").write_text(sch)


# ---------------------------------------------------------------- board
# Footprint positions (mm, board origin at 100,100), rotation in degrees
BX, BY, BW, BH = 100.0, 100.0, 75.0, 55.0
PLACE = {
    # connectors on the edges (pin 1 = square pad, at the top)
    "J1": (104.5, 112.0, 270), "J2": (104.5, 133.0, 270), "J3": (171.0, 124.0, 270),
    "J5": (118.0, 104.0, 90), "J4": (136.0, 104.0, 90), "JP1": (145.0, 104.0, 90),
    # latch (left)
    "R1": (117.0, 110.0, 0), "Q1": (134.0, 111.0, 0),
    "D3": (117.0, 115.0, 0), "D4": (117.0, 119.5, 0), "Q2": (134.0, 121.0, 0),
    "R3": (117.0, 124.0, 0), "R4": (117.0, 128.0, 0),
    "R2": (140.0, 134.0, 90), "C1": (130.0, 133.0, 0),
    # battery divider (top right)
    "C3": (150.0, 117.0, 90), "R8": (154.0, 120.0, 90), "R9": (158.0, 120.0, 90),
    # amplifier switch (right)
    "R5": (147.0, 125.0, 0), "Q3": (162.0, 122.0, 0), "Q4": (162.0, 132.0, 0),
    "R6": (147.0, 133.0, 0), "R7": (147.0, 137.0, 0), "C2": (160.0, 146.0, 0),
}
REF_POS = {"J1": (104.5, 128.0), "J2": (108.6, 148.2), "J3": (171.0, 136.0)}
HOLE_POS = [(103.5, 103.5), (171.5, 103.5), (103.5, 151.5), (171.5, 151.5)]
# (x, y, text, justify) - connector pin names, hand-wiring aid
SILK = [
    (109.2, 112.0, "BAT+", "L"), (109.2, 117.08, "VSYS", "L"), (109.2, 122.16, "GND", "L"),
    (109.2, 133.0, "EN", "L"), (109.2, 138.08, "3V3", "L"), (109.2, 143.16, "GND", "L"),
    (171.0, 119.2, "AMP+", "C"), (171.0, 133.9, "GND", "C"),
    (118.0, 106.3, "48", "C"), (120.54, 106.3, "17", "C"), (123.08, 106.3, "18", "C"),
    (125.62, 106.3, "1", "C"), (128.16, 106.3, "G", "C"),
    (137.27, 106.3, "PLAY", "C"), (146.27, 106.3, "FORCE", "C"),
]


def build_board():
    import pcbnew

    board = pcbnew.BOARD()
    mm = pcbnew.FromMM
    nets = {}
    for ref, part in PARTS.items():
        for net in part[6].values():
            if net not in nets:
                n = pcbnew.NETINFO_ITEM(board, net)
                board.Add(n)
                nets[net] = n

    for ref, (lib, name, value, fp, *_rest) in PARTS.items():
        fplib, fpname = fp.split(":")
        f = pcbnew.FootprintLoad(str(KFP / f"{fplib}.pretty"), fpname)
        f.SetReference(ref)
        f.SetValue(value)
        f.SetPath(pcbnew.KIID_PATH(f"/{uid('sym', ref)}"))
        f.SetFPIDAsString(fp)
        x, y, rot = PLACE[ref]
        f.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y)))
        f.SetOrientationDegrees(rot)
        for pad in f.Pads():
            net = PARTS[ref][6].get(pad.GetNumber())
            if net:
                pad.SetNet(nets[net])
        # reference inside the body of axial parts, out of the neighbours' outlines
        if fp.startswith(("Resistor_THT", "Diode_THT")):
            p1, p2 = (pd.GetPosition() for pd in f.Pads())
            f.Reference().SetPosition(pcbnew.VECTOR2I((p1.x + p2.x) // 2, (p1.y + p2.y) // 2))
            f.Reference().SetTextAngleDegrees(rot)
            f.Reference().SetTextSize(pcbnew.VECTOR2I(mm(0.9), mm(0.9)))
            f.Reference().SetTextThickness(mm(0.14))
        if ref in REF_POS:
            f.Reference().SetPosition(pcbnew.VECTOR2I(mm(REF_POS[ref][0]), mm(REF_POS[ref][1])))
            f.Reference().SetTextAngleDegrees(0)
        board.Add(f)

    for i, (hx, hy) in enumerate(HOLE_POS):
        h = pcbnew.FootprintLoad(str(KFP / "MountingHole.pretty"), "MountingHole_3.2mm_M3")
        h.SetReference(HOLES[i])
        h.SetFPIDAsString("MountingHole:MountingHole_3.2mm_M3")
        h.Reference().SetVisible(False)
        h.SetPosition(pcbnew.VECTOR2I(mm(hx), mm(hy)))
        board.Add(h)

    pts = [(BX, BY), (BX + BW, BY), (BX + BW, BY + BH), (BX, BY + BH)]
    for a, b in zip(pts, pts[1:] + pts[:1]):
        s = pcbnew.PCB_SHAPE(board)
        s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(pcbnew.VECTOR2I(mm(a[0]), mm(a[1])))
        s.SetEnd(pcbnew.VECTOR2I(mm(b[0]), mm(b[1])))
        s.SetLayer(pcbnew.Edge_Cuts)
        s.SetWidth(mm(0.1))
        board.Add(s)

    def silk(x, y, t, size=1.0, just="L", layer=pcbnew.F_SilkS):
        tx = pcbnew.PCB_TEXT(board)
        tx.SetText(t)
        tx.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y)))
        tx.SetLayer(layer)
        tx.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size)))
        tx.SetTextThickness(mm(size * 0.15))
        tx.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_CENTER if just == "C" else pcbnew.GR_TEXT_H_ALIGN_LEFT)
        board.Add(tx)

    for x, y, t, j in SILK:
        silk(x, y, t, 0.9, j)
    silk(110.0, 150.0, "Boite ESPuino - alim/ampli v1", 1.2)

    ds = board.GetDesignSettings()
    ds.SetCopperLayerCount(2)
    board.Save(str(HERE / f"{NAME}.kicad_pcb"))


def build_project():
    (HERE / f"{NAME}.kicad_pro").write_text('{\n  "meta": {"filename": "%s.kicad_pro", "version": 1}\n}\n' % NAME)


def build_bom():
    groups = {}
    for ref, (lib, name, value, fp, *_r, desc) in PARTS.items():
        groups.setdefault((value, fp), []).append((ref, desc))
    with (HERE / "nomenclature.csv").open("w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Repères", "Qté", "Valeur", "Empreinte", "Rôle"])
        for (value, fp), refs in sorted(groups.items(), key=lambda g: g[1][0][0]):
            w.writerow([" ".join(r for r, _ in refs), len(refs), value, fp.split(":")[1], " ; ".join(dict.fromkeys(d for _, d in refs))])
        w.writerow(["H1-H4", 4, "M3", "MountingHole_3.2mm_M3", "trous de fixation"])


if __name__ == "__main__":
    build_project()
    build_schematic()
    build_board()
    build_bom()
    print("ok")
