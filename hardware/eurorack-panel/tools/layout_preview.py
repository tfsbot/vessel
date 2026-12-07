# Draws the layout pictures (back view) with the same numbers as vessel-panel.scad and
# vessel-panel-7inch.scad.
# Usage: python layout_preview.py [output folder]   (needs Pillow)
import math, os, sys
from PIL import Image, ImageDraw
S = 5  # px per mm
def layout(orient, hp):
    W = hp*5.08-0.3; H = 128.5
    rot = 0 if orient == "portrait" else 90
    def R(p):
        a = math.radians(rot); return (p[0]*math.cos(a)-p[1]*math.sin(a), p[0]*math.sin(a)+p[1]*math.cos(a))
    G = (91.46, 143.4)
    brk = [R((sx*25.5, sy*51.85)) for sx in (-1,1) for sy in (-1,1)]
    py = (-71.7+33.91, -71.7+91.91)
    pih = [R((sx*24.5, y)) for sx in (-1,1) for y in py]
    board = [R(c) for c in [(-28, py[0]-3.5), (28, py[0]-3.5), (28, py[1]+23.5), (-28, py[1]+23.5)]]
    opens = [[R(c) for c in [(a[0],a[1]),(b[0],a[1]),(b[0],b[1]),(a[0],b[1])]] for a,b in [((-15,-45),(15,-28)),((-28.5,-31),(28.5,12))]]
    glass = [R(c) for c in [(-G[0]/2,-G[1]/2),(G[0]/2,-G[1]/2),(G[0]/2,G[1]/2),(-G[0]/2,G[1]/2)]]
    rx = [-W/2+7.5, -W/2+7.5+(hp-3)*5.08]
    rails = [(-x, sy*(H/2-3)) for x in rx for sy in (-1,1)]
    band = H/2-10.5
    return W, H, brk, pih, board, opens, glass, rails, band
def draw(orient, hp, fn):
    W, H, brk, pih, board, opens, glass, rails, band = layout(orient, hp)
    M = 25; w = int((W+2*M)*S); h = int((160+2*M)*S)
    im = Image.new("RGB", (w, h), "white"); d = ImageDraw.Draw(im)
    def P(p): return (w/2 + p[0]*S, h/2 - p[1]*S)
    d.rectangle([P((-W/2, H/2)), P((W/2, -H/2))], fill=(225,225,225), outline="black")
    for sy in (-1, 1):  # rail zones
        y0, y1 = sy*band, sy*H/2
        d.rectangle([P((-W/2-10, max(y0,y1))), P((W/2+10, min(y0,y1)))], outline=(200,120,0))
    for o in opens: d.polygon([P(c) for c in o], fill="white", outline="black")
    d.polygon([P(c) for c in glass], outline=(0,0,255))
    d.polygon([P(c) for c in board], outline=(0,150,0))
    for c in rails: d.ellipse([P((c[0]-1.6, c[1]+1.6)), P((c[0]+1.6, c[1]-1.6))], outline="red", width=2)
    for c in brk: d.ellipse([P((c[0]-2.8, c[1]+2.8)), P((c[0]+2.8, c[1]-2.8))], outline="blue", width=2)
    for c in pih: d.ellipse([P((c[0]-3.25, c[1]+3.25)), P((c[0]+3.25, c[1]-3.25))], outline=(0,150,0), width=2)
    d.text((10, 10), f"{orient} {hp}HP back view: grey=panel, blue=glass+display screws, green=Pi, orange=rail zones, red=rail screws", fill="black")
    im.save(fn)
def draw7(hp, fn, fpc_margin=11.0):
    # Original 7-inch display, ribbon cable at the bottom; numbers from vessel-panel-7inch.scad
    W = hp*5.08-0.3; H = 128.5; band = H/2-10.5
    GX, GY = 192.96, 110.76; cy = -H/2 + fpc_margin + GY/2
    def Dp(dx, dy): return (-GX/2 + dx, -GY/2 + dy + cy)
    M = 25; w = int((W+2*M)*S); h = int((160+2*M)*S)
    im = Image.new("RGB", (w, h), "white"); d = ImageDraw.Draw(im)
    def P(p): return (w/2 + p[0]*S, h/2 - p[1]*S)
    def rect(a, b, **kw): d.rectangle([P((min(a[0],b[0]), max(a[1],b[1]))), P((max(a[0],b[0]), min(a[1],b[1])))], **kw)
    rect((-W/2, H/2), (W/2, -H/2), fill=(225,225,225), outline="black")
    for sy in (-1, 1):
        rect((-W/2-10, sy*band), (W/2+10, sy*H/2), outline=(200,120,0))
    lo, hi = Dp(11.89-0.5, 3.53-0.5), Dp(178.09+0.5, 104.13+0.5)
    rect(lo, hi, fill="white", outline="black")
    rect(Dp(73, 0), Dp(119, 3.53), fill="white", outline="black")
    rect(Dp(0, 0), Dp(GX, GY), outline=(0,0,255))
    m3 = [Dp(x, y) for x in (32.54, 158.74) for y in (23.53, 89.18)]
    for sx, xs in ((-1, (lo[0]-1.5-9, m3[0][0]+6)), (1, (m3[2][0]-6, hi[0]+1.5+9))):
        rect((xs[0], m3[0][1]-6), (xs[1], m3[1][1]+6), outline=(70,110,180), width=2)
    for c in m3: d.ellipse([P((c[0]-1.7, c[1]+1.7)), P((c[0]+1.7, c[1]-1.7))], outline=(70,110,180), width=2)
    pih = [Dp(x, y) for x in (60.99, 118.99) for y in (34.33, 83.33)]
    rect((pih[0][0]-3.5, pih[0][1]-3.5), (pih[0][0]-3.5+85, pih[0][1]-3.5+56), outline=(0,150,0))
    for c in pih: d.ellipse([P((c[0]-1.5, c[1]+1.5)), P((c[0]+1.5, c[1]-1.5))], outline=(0,150,0), width=2)
    rx = [-W/2+7.5, -W/2+7.5+(hp-3)*5.08]
    for x in rx:
        for sy in (-1, 1):
            c = (-x, sy*(H/2-3)); d.ellipse([P((c[0]-2.8, c[1]+2.8)), P((c[0]+2.8, c[1]-2.8))], outline="red", width=2)
    d.text((10, 10), f"7-inch {hp}HP back view: grey=panel, blue=glass, steel blue=clamps+M3 holes, green=Pi 4, orange=rail zones, red=rail screw heads", fill="black")
    im.save(fn)
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
draw("portrait", 24, os.path.join(out, "preview-portrait.png"))
draw("landscape", 30, os.path.join(out, "preview-landscape.png"))
draw7(42, os.path.join(out, "preview-7inch.png"))
