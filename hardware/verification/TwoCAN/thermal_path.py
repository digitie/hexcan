"""TwoCAN local exposed-pad to L2 conduction estimate from KiCad Gerbers.

Run in the checkout with numpy, scipy, Pillow and the project's gerber_check.
Optional arguments are PCB ZIP paths. Model assumptions are in docs/TwoCAN/checks.md.
"""
from pathlib import Path
import math
import sys

import numpy as np
from scipy.ndimage import label
from scipy.sparse import coo_matrix, diags
from scipy.sparse.linalg import spsolve

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / ".agents/skills/pcb-layout-design/scripts"))
from gerber_check import Canvas, load

# Top EP centres in fabrication mm and square analysis window widths.
PADS = {"U201": (26.5, 15.5, 8.8), "U101": (11.4, 20.9, 6.9),
        "U102": (28.86, 27.95, 3.9), "U202": (35.4, 20.65, 4.8),
        "U215": (35.4, 14.05, 4.8)}
CU = 390.0
HEIGHT = 0.2104e-3
SHEET = CU * 35e-6


def island(mask, rc):
    components, _ = label(mask)
    assert components[rc] > 0
    return components == components[rc]


def estimate(layers, holes, cv, ref):
    x, y, width = PADS[ref]
    i, j = cv.rc(x, y)
    r = round(width * cv.px / 2)
    sl = np.s_[i-r:i+r, j-r:j+r]
    top, plane, mask = (a[sl] for a in layers)
    copper = island(top, (r, r))
    pad = island(copper & mask, (r, r))
    # 1 K applied to solderable EP. L2 is the 0 K reference.
    sink = np.zeros(top.shape)
    sink[copper & plane] = 0.30 * (1e-3 / cv.px)**2 / HEIGHT
    yy, xx = np.ogrid[:2*r, :2*r]
    count = 0
    for hx, hy, dia in holes:
        a, b = cv.rc(hx, hy)
        a, b = a-i+r, b-j+r
        if not (0 <= a < 2*r and 0 <= b < 2*r and copper[a, b] and plane[a, b]):
            continue
        dist = np.hypot(yy-a, xx-b) / cv.px
        bore = dist < dia/2
        copper[bore] = False
        ring = (dist <= dia/2 + 0.025) & ~bore & copper
        area = math.pi * ((dia/2 + 0.020)**2 - (dia/2)**2) * 1e-6
        sink[ring] += CU * area / HEIGHT / ring.sum()
        count += 1
    # Four-neighbour sheet conduction with insulated crop edges.
    nodes = np.zeros(top.shape, dtype=int)
    nodes[copper] = np.arange(copper.sum())
    rows, cols = [], []
    for axis in (0, 1):
        connected = copper & np.roll(copper, -1, axis=axis)
        connected.swapaxes(0, axis)[-1] = False
        rows.extend(nodes[connected])
        cols.extend(np.roll(nodes, -1, axis=axis)[connected])
    adj = coo_matrix((np.full(len(rows), SHEET), (rows, cols)),
                     shape=(copper.sum(),)*2).tocsr()
    adj = adj + adj.T
    mat = diags(np.asarray(adj.sum(axis=1)).ravel() + sink[copper]) - adj
    fixed = pad[copper]
    free = ~fixed
    temp = np.ones(copper.sum())
    temp[free] = spsolve(mat[free][:, free], -mat[free][:, fixed] @ temp[fixed])
    assert np.all(np.isfinite(temp)) and temp.min() >= 0 and temp.max() <= 1.000001
    return count, 1 / (temp @ sink[copper])


def run(path):
    _, _, gb, layers, drills = load(str(path))
    holes = [(x, y, d) for _, plated, hits in drills if plated for x, y, d, _ in hits]
    for px in (40, 80):
        cv = Canvas((0, 0, 48, 32.9), px)
        top, inner = [cv.render(g) for _, g in layers[:2]]
        ids, _ = label(inner)
        plane = ids == np.bincount(ids.ravel())[1:].argmax() + 1
        masks = (top, plane, cv.render(gb["mask_top"]))
        for ref in PADS:
            n, resistance = estimate(masks, holes, cv, ref)
            print(Path(path).name, px, ref, n, f"{resistance:.2f} K/W")


if __name__ == "__main__":
    for filename in sys.argv[1:] or [ROOT / "hardware/fabrication/TwoCAN/TwoCAN-PCB.zip"]:
        run(filename)
