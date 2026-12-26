"""Bake repeating grassland ridges from the player's Wii grassland textures."""
import re
import struct
import numpy as np
from PIL import Image, ImageFilter
from wii_goomba.wii_model import decode_texture


def _textures(path, distant=False):
    data = path.read_bytes()
    textures = {}
    for match in re.finditer(b'TEX0', data):
        i = match.start()
        off, name, _, w, h, fmt = struct.unpack_from('>IIIHHI', data, i+16)
        for key in (('G',) if distant else ('R', 'Y')):
            if not data.startswith(f'B_nohara_yama_{key}_boke\0'.encode(), i+name):
                continue
            if (w, h, fmt) != (128, 256, 5):
                raise ValueError('Unexpected hill texture layout')
            raw = data[i+off:i+off+w*h*2]
            tex = decode_texture(dict(width=w, height=h, format=fmt, data=raw))
            textures[key] = np.asarray(tex.convert('RGB').filter(ImageFilter.GaussianBlur(.85)), float)
    return textures


def exit_hills(path):
    # Back to front. Match A02 exit BG1 where it shows through the trees.
    # Each target pairs the DS mean with the rows where visibility starts
    # to fall and reaches zero. The hidden pink dome uses its full area.
    layout = [(24,104,20,'pink'), (200,120,20,'pink'), (108,88,20,'pink'),
              (64,80,24,'orange'), (240,96,24,'orange'), (160,73,32,'yellow')]
    targets = {24: ((250,210,217),104,124), 200: ((251,211,159),136,137),
               108: ((248,204,158),104,126), 64: ((246,200,121),94,120),
               240: ((248,206,121),103,119), 160: ((243,201,40),106,134)}
    return _paint(Image.new('RGBA', (1024,256)), _textures(path), layout, 72, targets=targets)


def hills(path, distant=False):
    textures = _textures(path, distant)
    result = Image.new('RGBA', (1024, 384))
    palette = None
    # Back to front, in native panorama coordinates. The Wii alpha contour
    # is a half circle centered near (64,64) with vertical tangent sides.
    layout = [(36,120,20,'pink'), (220,120,20,'pink'),
              (96,104,24,'orange'), (176,112,24,'orange'), (56,96,24,'yellow')]
    if distant:
        # Reconstruct the DS sky ramp behind the smaller silhouettes.
        levels = [96,100,104,108,112,116,120,124,128]
        ramp = np.array([[81,178,251],[97,178,251],[113,186,251],[130,195,251],
                         [146,203,251],[157,211,251],[170,219,251],[186,227,251],[203,227,251]])
        ys = 96+(np.arange(384)+.5)/4
        sky = np.stack([np.interp(ys,levels,c) for c in ramp.T],axis=1)
        result = Image.fromarray(sky.round().astype('uint8')[:,None,:]).resize(result.size).convert('RGBA')
        layout = [(96,128,16,'blue'), (128,120,16,'blue'),
                  (184,120,16,'lilac'), (256,120,16,'lilac'), (104,112,16,'lilac'),
                  (25,112,20,'aqua'), (60,96,20,'mint'), (156,112,20,'mint'),
                  (220,112,20,'mint')]
        palette = {'blue':(195,227,243),'aqua':(195,235,227),
                   'lilac':(227,219,235),'mint':(219,235,219)}
    return _paint(result, textures, layout, 96, palette)


def _paint(result, textures, layout, origin, palette=None, targets=None):
    distant = palette is not None
    bottom = origin + result.height//4
    for cx, top, radius, tint in layout:
        y, x = np.mgrid[:4*(bottom-top), :8*radius]
        u = (x+.5)/(4*radius)-1
        v = (y+.5)/(4*radius)-1
        coverage = np.clip(.5+4*radius*(1-np.hypot(u, np.minimum(v,0))), 0, 1)
        # Sample inside the soft Wii fringe. Coverage comes exclusively
        # from the curve, so the texture cannot introduce a second outline.
        tex = textures['G' if distant else 'R' if tint == 'pink' else 'Y']
        a, b = 63.5+51*u, 63.5+51*v
        b = np.minimum(b,254.99)
        i, j = a.astype(int), b.astype(int)
        dx, dy = (a-i)[...,None], (b-j)[...,None]
        color = ((1-dy)*((1-dx)*tex[j,i]+dx*tex[j,i+1]) +
                 dy*((1-dx)*tex[j+1,i]+dx*tex[j+1,i+1]))
        r,g,b = color.transpose(2,0,1)
        if distant:
            # Use the Wii green hill's shading for depth and its stripe
            # contrast for the lavender bands shared by the DS palettes.
            red,green,blue = palette[tint]
            shade = .32*(g-222)
            stripe = .64*(b-172)-.30*(g-222)
            rgb = (red+shade, green+shade+stripe, blue+shade*.68)
        elif tint == 'pink':
            rgb = (251+.65*(r-230), 203+.9*(g-189), 162+.68*(b-164))
        elif tint == 'orange':
            rgb = (251+.75*(r-230), 219+.65*(g-205)+.43*(b-145),
                   121+.43*(g-205)+.08*(b-145))
        else:
            rgb = (251+.8*(r-230), 235+.65*(g-205)+.55*(b-145),
                   48+.42*(b-145))
        if targets:
            # Preserve the Wii reflection and stripe contrast. Recalculate
            # the residual after clipping bright highlights to SDR white.
            target, start, end = targets[cx]
            height = top + (y+.5)/4
            weights = coverage * np.clip((end-height)/(end-start), 0, 1)
            adjusted = np.stack(rgb, axis=-1)
            for _ in range(4):
                mean = np.average(adjusted.reshape(-1,3), axis=0, weights=weights.ravel())
                adjusted = np.clip(adjusted + (target-mean), 0, 255)
            rgb = adjusted.transpose(2,0,1)
        rgba = np.stack((*rgb, 255*coverage), axis=-1)
        patch = Image.fromarray(np.clip(rgba.round(),0,255).astype('uint8'))
        # A dome can straddle BG1's 256-texel repeat. Finish both halves
        # before drawing nearer silhouettes so their overlap stays intact.
        for center in (cx-256,cx,cx+256):
            if center+radius>0 and center-radius<256:
                result.alpha_composite(patch, (4*(center-radius), 4*(top-origin)))
    return result
