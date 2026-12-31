#!/usr/bin/python3
# Render top and bottom views of the board in realistic colours from KiCad's own
# layer plots (black-and-white SVG per layer, coloured and stacked here).
import os, subprocess, sys
import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
BRD = os.environ.get('BOARD', 'power_board'); sys.path.insert(0, HERE)
import importlib; B = importlib.import_module(BRD)
OUT = os.path.join(HERE, 'out_' + BRD); PCB = os.path.join(OUT, 'emobox.kicad_pcb')
TMP = '/tmp/emobox_render_' + BRD
os.makedirs(TMP, exist_ok=True)
W = 2000

def layer(name, mirror=False):
    svg = os.path.join(TMP, name.replace('.', '_') + ('_m' if mirror else '') + '.svg')
    png = svg[:-4] + '.png'
    a = ['kicad-cli', 'pcb', 'export', 'svg', '-l', name + ',Edge.Cuts', '--black-and-white', '--exclude-drawing-sheet',
         '--page-size-mode', '2', '-o', svg, PCB]
    if mirror: a.insert(4, '--mirror')
    subprocess.run(a, capture_output=True, check=True)
    subprocess.run(['rsvg-convert', '-w', str(W), '-b', 'white', svg, '-o', png], check=True)
    g = np.asarray(Image.open(png).convert('L')).astype(np.float32) / 255.0
    return 1.0 - g          # 1 = drawn

def board_mask(edge):
    # fill the outline: flood from the corner, everything not reached is board
    im = Image.fromarray(((edge > 0.3) * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(5))
    from PIL import ImageDraw
    im = im.convert('L'); ImageDraw.floodfill(im, (2, 2), 128)
    a = np.asarray(im)
    return (a != 128).astype(np.float32)

def render(side):
    m = side == 'bottom'
    pre = 'F' if side == 'top' else 'B'
    edge = layer('Edge.Cuts', m)
    cu = np.clip(layer(f'{pre}.Cu', m) - edge, 0, 1)
    mask = np.clip(layer(f'{pre}.Mask', m) - edge, 0, 1)        # openings in the solder mask
    silk = np.clip(layer(f'{pre}.Silkscreen', m) - edge, 0, 1)
    brd = board_mask(edge)
    H, Wd = brd.shape
    img = np.ones((H, Wd, 3), np.float32) * np.array([0.12, 0.12, 0.13])      # background
    green = np.array([0.05, 0.32, 0.17]); green_cu = np.array([0.10, 0.45, 0.24])
    gold = np.array([0.86, 0.70, 0.36]); white = np.array([0.95, 0.95, 0.92])
    b = brd[..., None]
    img = img * (1 - b) + b * green
    img = img * (1 - cu[..., None] * b) + (cu[..., None] * b) * green_cu       # copper under mask
    o = (mask * brd)[..., None]
    img = img * (1 - o) + o * gold                                            # exposed pads
    s = (silk * brd * (1 - mask))[..., None]
    img = img * (1 - s) + s * white
    out = Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8))
    bb = Image.fromarray((brd * 255).astype(np.uint8)).getbbox()
    pad = 40
    out = out.crop((max(0, bb[0] - pad), max(0, bb[1] - pad), min(Wd, bb[2] + pad), min(H, bb[3] + pad)))
    path = os.path.join(OUT, f'{B.NAME}_{side}.png')
    out.save(path)
    return path

if __name__ == '__main__':
    for sd in ('top', 'bottom'):
        print(render(sd))
