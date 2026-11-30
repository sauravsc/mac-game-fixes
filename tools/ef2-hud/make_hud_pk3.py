#!/usr/bin/env python3
"""Builds zzz_retina_hud.pk3 for Star Trek: Elite Force II: a HUD that scales with the
screen resolution instead of staying at its original pixel size.

At 2880x1864 (a Retina Mac) the stock HUD is tiny because the HUD menus (ui/*.urc) are
marked `noresize`. This copies those menus out of the game's own locpak1.pk3 and:
  * removes `noresize`, so the engine scales them like the main menus;
  * squeezes x positions/widths (KX), because the engine scales x and y separately
    (about 3.66 x 3.19 at 2880x1864), which made the radar an oval;
  * makes bottom-aligned menus taller (KB), because the engine places them using a
    smaller height than it draws, which cut off the bottom of the health/ammo panels;
  * gives the subtitle/message consoles the largest font the game ships, because
    console text is drawn at the font's pixel size even when its widget scales.

Usage: make_hud_pk3.py "<game>/base"   (writes <game>/base/zzz_retina_hud.pk3)
Remove that file to get the original HUD back.
"""
import os
import re
import sys
import zipfile

KX = 0.864   # ~ (1864/3.19) / (2880/3.66): undo the extra horizontal stretch
KB = 1.24    # extra height for bottom-aligned menus

def fix_menu(text):
    bottom = re.search(r'^align\s+.*bottom', text, re.M) is not None
    text = re.sub(r'^noresize\s*\n', '', text, flags=re.M)

    def menu(m):
        w = round(float(m.group(2)) * KX)
        h = float(m.group(3))
        h = round(h * KB) if bottom else round(h)
        return '%s %d %d' % (m.group(1), w, h)
    text = re.sub(r'^(menu\s+"[^"]*")\s+(\S+)\s+(\S+)', menu, text, count=1, flags=re.M)

    def rect(m):
        x, y, w, h = (float(v) for v in m.group(2, 3, 4, 5))
        return '%srect %g %g %g %g' % (m.group(1), round(x * KX, 1), y, round(w * KX, 1), h)
    return re.sub(r'^(\s*)rect\s+(\S+)\s+(\S+)\s+(\S+)\s+(\S+)', rect, text, flags=re.M)

def main(base):
    src = zipfile.ZipFile(os.path.join(base, 'locpak1.pk3'))
    out = {}
    for name in src.namelist():
        if not (name.startswith('ui/') and name.endswith('.urc')):
            continue
        text = src.read(name).decode('latin-1')
        if re.search(r'^noresize', text, re.M):
            out[name] = fix_menu(text)
    for name in ('ui/headtexthud.urc', 'ui/texthud.urc'):
        text = out.get(name) or src.read(name).decode('latin-1')
        out[name] = text.replace('font tahoma-10', 'font serpentinemedium-24')
    dst = os.path.join(base, 'zzz_retina_hud.pk3')
    with zipfile.ZipFile(dst, 'w', zipfile.ZIP_DEFLATED) as z:
        for name in sorted(out):
            z.writestr(name, out[name].encode('latin-1'))
    print('wrote %s (%d HUD menus)' % (dst, len(out)))

if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
