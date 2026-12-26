"""Recompose the Wii grassland cloud material into three floating banks."""
import numpy as np
from PIL import Image, ImageFilter


def banks(cloud):
    material = np.asarray(cloud.convert('RGBA'),float)
    out = Image.new('RGBA',(384,336))
    # Ellipsoids ordered from the back towards the viewer, in sheet pixels.
    shapes = [
        [(182,80,171,26),(116,64,61,34),(201,53,68,50),(277,66,47,32),
         (331,82,43,17),(52,83,43,18),(153,78,55,26),(245,82,52,22)],
        [(193,81,174,24),(98,65,54,30),(158,51,63,47),(224,63,55,36),
         (289,69,53,27),(347,84,31,14),(50,81,44,17),(201,79,51,26),(110,84,37,18)],
        [(192,82,170,24),(109,68,69,31),(184,58,61,43),(254,53,55,47),
         (310,72,44,24),(347,85,32,13),(57,83,51,16),(223,81,52,24)]]
    y,x = np.mgrid[:112,:384]+.5
    for index,shape in enumerate(shapes):
        dst = np.zeros((112,384,4))
        for cx,cy,w,h in shape:
            u,v = (x-cx)/w,(y-cy)/h
            d = np.hypot(u,v)
            tex = material[np.clip((59+v*39).astype(int),0,127),
                           np.clip((128+u*109).astype(int),0,255)]
            # Curl the light over each puff, keeping a cyan reflected base.
            light = np.clip(.56-.68*v-.17*u-.18*d*d,0,1)[...,None]
            rgb = np.array([107,194,249])+light*[136,60,6]
            rgb = .78*rgb+.22*tex[:,:,:3]*[.91,.99,1]
            coverage = np.clip((1-d)*h+.5,0,1)
            opacity = coverage*(1-dst[:,:,3]*np.clip(.08+.40*v+.60*d**4,0,.96))
            dst[:,:,:3] += opacity[...,None]*(rgb-dst[:,:,:3])
            dst[:,:,3] += coverage*(1-dst[:,:,3])
        dst[:,:,3] *= 255
        patch = Image.fromarray(np.uint8(np.clip(dst,0,255))).convert('RGBa')
        out.paste(patch.filter(ImageFilter.GaussianBlur(1.25)).convert('RGBA'),(0,index*112))
    return out
