# Original icon for Knights of the Sky Enhanced: the American roundel of 1918
# (red, blue, white) with a biplane seen from above, drawn as vectors at 1024
# px and scaled down; in the style of core/tools/make_icons.py, whose shrink
# and size functions it uses. GPL-3.0-or-later.
#   python3 src/make_icon.py        writes src/kots.ico and src/icon.inc
import os, sys
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, '..', 'core', 'tools'))
from PIL import Image, ImageDraw
import make_icons as mi
S = mi.S

def roundel():
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    for r, c in ((502, (246, 240, 224)), (484, (186, 34, 40)), (350, (32, 58, 128)), (205, (246, 240, 224))):
        mi.ell(d, 512, 512, r, r, c + (255,))
    return im

def biplane(col, parts=False):
    """two wings of about the same span, the upper one a little forward; short
    round nose, rounded tail. parts = with wing gap, cockpit and struts"""
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    low = tuple(int(c * .62) for c in col[:3]) + col[3:] if parts else col
    rim = (20, 20, 18, 255) if parts else col
    d.rounded_rectangle((70, 430, 954, 590), 74, fill=rim)                          # lower wing, behind
    if parts: d.rounded_rectangle((82, 442, 942, 578), 64, fill=low)
    d.polygon([(446, 262), (578, 262), (566, 640), (536, 880), (488, 880), (458, 640)], fill=rim)   # fuselage
    if parts: d.polygon([(458, 268), (566, 268), (554, 640), (526, 870), (498, 870), (470, 640)], fill=col)
    d.rounded_rectangle((342, 786, 682, 884), 46, fill=rim)                         # tailplane
    if parts: d.rounded_rectangle((354, 798, 670, 872), 38, fill=col)
    mi.ell(d, 512, 262, 76, 46, rim)                                                # cowling
    if parts: mi.ell(d, 512, 262, 64, 34, (70, 72, 74, 255))
    d.rounded_rectangle((52, 336, 972, 496), 78, fill=rim)                          # upper wing
    if parts:
        d.rounded_rectangle((64, 348, 960, 484), 68, fill=col)
        d.pieslice((458, 440, 566, 540), 180, 360, fill=rim)                        # cut-out over the cockpit
        mi.ell(d, 512, 540, 34, 42, (24, 20, 16, 255))                              # cockpit
        d.rectangle((500, 660, 524, 884), fill=rim)                                 # fin
    d.rounded_rectangle((364, 196, 660, 218), 10, fill=rim if parts else col)       # propeller
    return im

def compose(angle):
    base = roundel()
    sh = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    s = mi.rot(mi.shrink(biplane((0, 0, 0, 120)), 0.84), angle); sh.paste(s, (24, 34), s)
    base = Image.alpha_composite(base, sh)
    return Image.alpha_composite(base, mi.rot(mi.shrink(biplane((150, 142, 84, 255), True), 0.84), angle))

big, badge = compose(-35), roundel()
ims = [big.resize((n, n), Image.LANCZOS) for n in (256, 48, 32)] + [badge.resize((16, 16), Image.LANCZOS)]
if __name__ == '__main__':
    ims[0].save(os.path.join(here, 'kots.ico'), sizes=[(256, 256), (48, 48), (32, 32), (16, 16)], append_images=ims[1:])
    with open(os.path.join(here, 'icon.inc'), 'w') as f:
        f.write('/* made by src/make_icon.py - do not edit */\n')
        names = []
        for im in ims[1:]:
            n = im.size[0]; names.append(n); px = [im.convert('RGBA').getpixel((x, y)) for y in range(n) for x in range(n)]
            f.write('static const uint32_t icon%d[%d] = {\n' % (n, n * n))
            for r in range(n):
                f.write('    ' + ', '.join('0x%02X%02X%02X%02Xu' % (a, rr, g, b) for rr, g, b, a in px[r * n:(r + 1) * n]) + ',\n')
            f.write('};\n')
        f.write('static const uint32_t *const icon_px[] = {%s};\n' % ', '.join('icon%d' % n for n in names))
        f.write('static const int icon_px_size[] = {%s, 0};\n' % ', '.join(str(n) for n in names))
