"""Draws the app's icons (res/*.ico) from the same controller outline the main
window uses: the real Steam Controller silhouette, our own drawing.

  app.ico               blue badge with a white controller: readable on light and dark
  tray_<state>_<theme>  tray icons; 'dark' = white controller for a dark taskbar,
                        'light' = dark controller for a light taskbar; a colored dot
                        shows the state (green working, amber resting, red needs setup)

Run: python3 tools/make_icons.py   (needs Pillow)
"""
import math, os
from PIL import Image, ImageDraw, ImageFilter

CX = 395.0
START = (395, 60)
SEGS = [
    (330, 60, 272, 60, 236, 62), (206, 63, 190, 72, 180, 95), (165, 130, 140, 220, 130, 300),
    (122, 365, 128, 420, 150, 442), (170, 460, 212, 457, 223, 438), (238, 405, 245, 370, 285, 364),
    (320, 360, 370, 360, 395, 360),
]

def bez(p0, p1, p2, p3, n=24):
    for i in range(1, n + 1):
        t = i / n; u = 1 - t
        yield (u**3*p0[0] + 3*u*u*t*p1[0] + 3*u*t*t*p2[0] + t**3*p3[0],
               u**3*p0[1] + 3*u*u*t*p1[1] + 3*u*t*t*p2[1] + t**3*p3[1])

def outline():
    pts = [START]; p = START
    for s in SEGS:
        pts += list(bez(p, s[0:2], s[2:4], s[4:6])); p = s[4:6]
    left = pts[:]
    right = [(2*CX - x, y) for x, y in reversed(left)]
    return left + right

BODY = outline()
BX0, BX1 = min(x for x, _ in BODY), max(x for x, _ in BODY)
BY0, BY1 = min(y for _, y in BODY), max(y for _, y in BODY)

def rrect_pts(cx, cy, w, h, r, ang):
    pts = []
    for (qx, qy, a0) in ((w/2-r, -h/2+r, -90), (w/2-r, h/2-r, 0), (-w/2+r, h/2-r, 90), (-w/2+r, -h/2+r, 180)):
        for i in range(9):
            a = math.radians(a0 + i * 90 / 8)
            pts.append((qx + r*math.cos(a), qy + r*math.sin(a)))
    c, s = math.cos(math.radians(ang)), math.sin(math.radians(ang))
    return [(cx + x*c - y*s, cy + x*s + y*c) for x, y in pts]

def holes(detail):
    """Features punched out of the silhouette, in controller coordinates."""
    h = []   # ('poly', pts) or ('circle', cx, cy, r)
    grow = 1.0 if detail else 1.18
    h.append(('poly', rrect_pts(294, 272, 108*grow, 104*grow, 18, 6)))
    h.append(('poly', rrect_pts(2*CX-294, 272, 108*grow, 104*grow, 18, -6)))
    h.append(('circle', 316, 168, 30 if detail else 34))
    h.append(('circle', 2*CX-316, 168, 30 if detail else 34))
    if detail:
        h.append(('poly', rrect_pts(228, 130, 26, 78, 5, 0)))
        h.append(('poly', rrect_pts(228, 130, 78, 26, 5, 0)))
        for dx, dy in ((0, 31), (31, 0), (-31, 0), (0, -31)):
            h.append(("circle", 563+dx, 130+dy, 15))
        h.append(('circle', CX, 131, 15))
    return h

def controller_mask(px, box, detail):
    """Grayscale mask of the controller, fitted into box=(x0,y0,x1,y1) of a px-sized canvas."""
    m = Image.new('L', (px, px), 0)
    d = ImageDraw.Draw(m)
    x0, y0, x1, y1 = box
    s = min((x1-x0)/(BX1-BX0), (y1-y0)/(BY1-BY0))
    ox = x0 + ((x1-x0) - (BX1-BX0)*s)/2 - BX0*s
    oy = y0 + ((y1-y0) - (BY1-BY0)*s)/2 - BY0*s
    T = lambda pts: [(ox + x*s, oy + y*s) for x, y in pts]
    d.polygon(T(BODY), fill=255)
    for hole in holes(detail):
        if hole[0] == 'poly':
            d.polygon(T(hole[1]), fill=0)
        else:
            _, cx, cy, r = hole
            cx, cy = T([(cx, cy)])[0]; r *= s
            d.ellipse((cx-r, cy-r, cx+r, cy+r), fill=0)
    return m

SS = 8   # supersampling

def solid(px, rgba):
    return Image.new('RGBA', (px, px), rgba)

def app_icon(size):
    px = size * SS
    img = Image.new('RGBA', (px, px), (0, 0, 0, 0))
    # badge with a vertical gradient
    grad = Image.new('RGBA', (px, px))
    top, bot = (0x4F, 0xB8, 0xFF), (0x0A, 0x63, 0xC9)
    gd = ImageDraw.Draw(grad)
    for y in range(px):
        t = y / (px - 1)
        gd.line([(0, y), (px, y)], fill=tuple(int(top[i]*(1-t) + bot[i]*t) for i in range(3)) + (255,))
    badge = Image.new('L', (px, px), 0)
    inset = px * (0.02 if size <= 24 else 0.04)
    ImageDraw.Draw(badge).rounded_rectangle((inset, inset, px-inset, px-inset), radius=px*0.22, fill=255)
    img.paste(grad, (0, 0), badge)
    detail = size >= 40
    m = px * (0.13 if size <= 24 else 0.16)
    mask = controller_mask(px, (m, m*1.05, px-m, px-m*0.95), detail)
    shadow = mask.filter(ImageFilter.GaussianBlur(px*0.02))
    img.paste(solid(px, (0, 30, 80, 90)), (0, int(px*0.015)), shadow)
    img.paste(solid(px, (255, 255, 255, 255)), (0, 0), mask)
    return img.resize((size, size), Image.LANCZOS)

DOTS = {'active': (0x3D, 0xDC, 0x84), 'paused': (0xFF, 0xB3, 0x2E), 'error': (0xFF, 0x4D, 0x52), 'idle': None}

def tray_icon(size, state, theme):
    px = size * SS
    img = Image.new('RGBA', (px, px), (0, 0, 0, 0))
    color = (255, 255, 255) if theme == 'dark' else (0x1F, 0x23, 0x29)
    alpha = 255 if state != 'idle' else 150
    mask = controller_mask(px, (0, px*0.06, px, px*0.94), size >= 32)
    dot = DOTS[state]
    if dot:
        r = px * 0.19
        cx, cy = px - r - px*0.01, px - r - px*0.01
        gap = px * 0.07
        ImageDraw.Draw(mask).ellipse((cx-r-gap, cy-r-gap, cx+r+gap, cy+r+gap), fill=0)
    mask = mask.point(lambda v: v * alpha // 255)
    img.paste(solid(px, color + (255,)), (0, 0), mask)
    if dot:
        dm = Image.new('L', (px, px), 0)
        ImageDraw.Draw(dm).ellipse((cx-r, cy-r, cx+r, cy+r), fill=255)
        img.paste(solid(px, dot + (255,)), (0, 0), dm)
    return img.resize((size, size), Image.LANCZOS)

def save_ico(path, imgs):
    imgs[-1].save(path, format='ICO', sizes=[i.size for i in imgs], append_images=imgs[:-1])

if __name__ == '__main__':
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'res')
    save_ico(os.path.join(out, 'app.ico'), [app_icon(s) for s in (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)])
    for state in DOTS:
        for theme in ('dark', 'light'):
            save_ico(os.path.join(out, f'tray_{state}_{theme}.ico'), [tray_icon(s, state, theme) for s in (16, 20, 24, 32, 40, 48, 64)])
    # previews
    prev = os.path.join(out, '..', 'build-preview'); os.makedirs(prev, exist_ok=True)
    sheet = Image.new('RGBA', (760, 300), (0, 0, 0, 0))
    d = ImageDraw.Draw(sheet)
    d.rectangle((0, 0, 380, 300), fill=(0x20, 0x20, 0x20)); d.rectangle((380, 0, 760, 300), fill=(0xF3, 0xF3, 0xF3))
    for half, (bg, theme) in enumerate((((0x20,)*3, 'dark'), ((0xF3,)*3, 'light'))):
        x0 = half * 380
        sheet.alpha_composite(app_icon(128), (x0 + 20, 20))
        sheet.alpha_composite(app_icon(48), (x0 + 170, 60))
        sheet.alpha_composite(app_icon(24), (x0 + 240, 72))
        sheet.alpha_composite(app_icon(16), (x0 + 290, 76))
        for i, st in enumerate(DOTS):
            sheet.alpha_composite(tray_icon(32, st, theme), (x0 + 20 + i*90, 190))
            sheet.alpha_composite(tray_icon(16, st, theme), (x0 + 60 + i*90, 250))
    sheet.save(os.path.join(prev, 'icons.png'))
