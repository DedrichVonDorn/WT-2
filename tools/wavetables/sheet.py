# SPDX-License-Identifier: GPL-3.0-only
"""Contact sheet of gen_factory2's output: every table's 16 frames. Needs Pillow.
  python3 tools/wavetables/sheet.py OUTDIR      (reads OUTDIR/frames.bin and tables.txt, writes OUTDIR/WT2-new-tables.png)
"""
import sys, struct
from PIL import Image, ImageDraw, ImageFont
out = sys.argv[1]
names = [ln.split(None, 1)[1][:11].strip() for ln in open(out + "/tables.txt")]
nums = [int(ln.split()[0]) for ln in open(out + "/tables.txt")]
d = open(out + "/frames.bin", "rb").read()
NT, NF, N = len(names), 16, 512
assert len(d) == NT * NF * N * 2
CW, CH, LW, TOP = 62, 40, 150, 34
img = Image.new("RGB", (LW + NF * CW + 8, TOP + NT * (CH + 6) + 8), (0, 0, 0))
dr = ImageDraw.Draw(img)
try:
    font = ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial Bold.ttf", 15); small = ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial.ttf", 11)
except OSError:
    font = small = ImageFont.load_default()
dr.text((8, 8), "WT-2 new factory wavetables: 29 generated tables, 16 frames each (frame 1 at the left)", fill=(0, 255, 29), font=font)
for t in range(NT):
    y0 = TOP + t * (CH + 6)
    dr.text((8, y0 + 4), f"{nums[t]}", fill=(255, 122, 2), font=font)
    dr.text((34, y0 + 4), names[t], fill=(0, 255, 29), font=font)
    for f in range(NF):
        x0 = LW + f * CW
        v = struct.unpack_from("<%dh" % N, d, (t * NF + f) * N * 2)
        dr.rectangle([x0, y0, x0 + CW - 4, y0 + CH], outline=(40, 40, 46))
        pts = [(x0 + 1 + i * (CW - 6) / (N - 1), y0 + CH / 2 - v[i] / 32768 * (CH / 2 - 2)) for i in range(N)]
        dr.line(pts, fill=(0, 255, 29), width=1)
img.save(out + "/WT2-new-tables.png"); print(img.size)
