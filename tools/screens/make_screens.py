#!/usr/bin/env python3
"""Turn screens_host's raw pictures + screens.tsv into PNGs (native 240x240, 4x, framed), a contact sheet, index.html, README.md."""
import csv, html, os, sys
from PIL import Image, ImageDraw, ImageFont
out = sys.argv[1]
rows = list(csv.DictReader(open(os.path.join(out, 'screens.tsv')), delimiter='\t'))
for d in ('native', 'x4', 'framed'):
    os.makedirs(os.path.join(out, d), exist_ok=True)
try: font = ImageFont.truetype('/System/Library/Fonts/Helvetica.ttc', 26)
except Exception: font = ImageFont.load_default()
try: sfont = ImageFont.truetype('/System/Library/Fonts/Helvetica.ttc', 14)
except Exception: sfont = ImageFont.load_default()
for r in rows:
    fn = f"{r['n']}_{r['name']}"
    im = Image.open(os.path.join(out, 'raw', fn + '.ppm')).convert('RGB')
    im.save(os.path.join(out, 'native', fn + '.png'))
    big = im.resize((960, 960), Image.NEAREST); big.save(os.path.join(out, 'x4', fn + '.png'))
    fr = Image.new('RGB', (1080, 1130), (28, 28, 30)); d = ImageDraw.Draw(fr)
    d.rounded_rectangle((20, 20, 1060, 1060), 30, fill=(12, 12, 12), outline=(70, 70, 74), width=4)
    fr.paste(big, (60, 60)); d.text((40, 1078), f"{r['n']}  {r['name']}", fill=(220, 220, 220), font=font)
    fr.save(os.path.join(out, 'framed', fn + '.png'))
cols = 8; cw, ch = 260, 286; n = len(rows); rws = (n + cols - 1) // cols
sheet = Image.new('RGB', (cols * cw + 10, rws * ch + 10), (24, 24, 26)); d = ImageDraw.Draw(sheet)
for i, r in enumerate(rows):
    x, y = 10 + (i % cols) * cw, 10 + (i // cols) * ch
    sheet.paste(Image.open(os.path.join(out, 'native', f"{r['n']}_{r['name']}.png")), (x, y))
    d.text((x, y + 244), f"{r['n']} {r['name']}"[:34], fill=(220, 220, 220), font=sfont)
sheet.save(os.path.join(out, 'contact-sheet.png'))
groups = []
for r in rows:
    if not groups or groups[-1][0] != r['group']: groups.append((r['group'], []))
    groups[-1][1].append(r)
h = ['<!doctype html><meta charset=utf-8><title>WT-2 firmware screens</title><style>body{background:#1b1b1d;color:#ddd;font:14px -apple-system,sans-serif;margin:24px}'
     '.s{display:inline-block;vertical-align:top;width:500px;margin:0 16px 24px 0}.s img{width:480px;image-rendering:pixelated;border:10px solid #0c0c0c;border-radius:12px}'
     'b{color:#fff}small{color:#999}h2{border-bottom:1px solid #444;padding-top:12px}</style>',
     f'<h1>WT-2 firmware screens ({n})</h1><p>Rendered by the firmware\'s own UI code (wt_ui.c + gfx.c) on the Mac, 240&times;240 like the FM-1 LCD. '
     'Click an image for the 4&times; PNG. <a href="contact-sheet.png">Contact sheet</a> &middot; <a href="README.md">README</a></p>']
md = [f'# WT-2 firmware screens ({n})', '',
      'Every screen the WT-2 firmware (branch `cursor/wt2j-screen-shots`, based on `cursor/wt2j-dist-clip-thresh` fa64278) draws on the FM-1\'s 240x240 LCD, '
      'rendered by the firmware\'s own drawing code (`firmware/src/app/wt_ui.c` and `firmware/src/gfx.c`) on the Mac, not mockups.', '',
      '- `native/`: 240x240 exact pixels  \n- `x4/`: 960x960, nearest-neighbour  \n- `framed/`: 4x in a screen bezel  \n- `contact-sheet.png`, `index.html`', '',
      'Regenerate: `tools/screens/build.sh <outdir>` in the repo.', '',
      'Buttons: FX, SEL (shift; a tap still opens OSC A), ENV, LFO (double tap: MOD), EDIT (OSC A; hold SEL and press EDIT for OSC B), GLO, HOME (FILTER), SAVE, ARP, SEQ, PLAY, REC, OCT-/OCT+. '
      'Knobs: SELECT (all pages in order; on an oscillator page, OSC A, OSC B, then the other oscillator pages), ALGORITHM (patch), PRESETS (wavetable), K1-K4 (the four dials on screen, left-right then top-bottom). '
      'Every page header: page title, patch name top-right, page number n/65 (on oscillator pages the title carries the ring position, for example OSC B  2/8), scale (amber, when on) and CPU %.', '',
      'System screens (power-on, safe mode, crash, calibration, update) are drawn by `main_wt.c`, `panel.c` and `wt1.c`, which need the chip; '
      'the renderer replays their exact `draw_text_box` / `lcd_fill` calls through the same `gfx.c`. Hex values on crash screens are examples.', '']
for g, rs in groups:
    h.append(f'<h2>{html.escape(g)}</h2>'); md += [f'## {g}', '', '| # | Screen | How to reach | What it shows / fields |', '|---|---|---|---|']
    for r in rs:
        fn = f"{r['n']}_{r['name']}"
        h.append(f'<div class=s><a href="x4/{fn}.png"><img src="native/{fn}.png"></a><br><b>{r["n"]} {html.escape(r["name"])}</b><br>'
                 f'<small>How:</small> {html.escape(r["how"])}<br><small>Shows:</small> {html.escape(r["what"])}</div>')
        md.append(f"| {r['n']} | [{r['name']}](x4/{fn}.png) | {r['how'].replace('|','/')} | {r['what'].replace('|','/')} |")
    md.append('')
open(os.path.join(out, 'index.html'), 'w').write('\n'.join(h))
open(os.path.join(out, 'README.md'), 'w').write('\n'.join(md))
print('wrote', n, 'screens to', out)
