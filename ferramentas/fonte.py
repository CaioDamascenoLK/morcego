"""Gera o atlas do HUD (fonte.h) a partir da B612 Mono, fonte livre feita pra painel de avião."""
import sys
from PIL import Image, ImageDraw, ImageFont
CARS = " ABCDEFGHIJKLMNOPQRSTUVWXYZÂÉÓÇ0123456789:+%"
A, COL = 48, 10
f = ImageFont.truetype(sys.argv[1], 38)
AV = round(f.getlength("M"))
L = AV + 8  # folga pra uma letra não vazar na vizinha
lin = -(-len(CARS) // COL)
W, H = L * COL, A * lin
im = Image.new("L", (W, H)); d = ImageDraw.Draw(im)
for i, c in enumerate(CARS):
    d.text(((i % COL) * L + L / 2, (i // COL) * A + 38), c, 255, f, anchor="ms")
p = [round(v / 17) for v in im.tobytes()]
b = [(p[i] << 4) | p[i + 1] for i in range(0, len(p), 2)]
o = open(sys.argv[2], "w")
o.write("#pragma once\n// Gerado por ferramentas/fonte.py. Fonte: B612 Mono (SIL OFL 1.1)\n")
o.write(f"constexpr int AVANCO = {AV}, GLIFO_L = {L}, GLIFO_A = {A}, COLUNAS = {COL}, FONTE_L = {W}, FONTE_A = {H}, FONTE_N = {len(CARS)};\n")
o.write("static const unsigned FONTE_CP[] = {" + ",".join(str(ord(c)) for c in CARS) + "};\n")
o.write("static const unsigned char FONTE_PX[] = {\n" + "\n".join(",".join(map(str, b[i:i + 40])) + "," for i in range(0, len(b), 40)) + "\n};\n")
