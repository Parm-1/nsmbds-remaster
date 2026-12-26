"""Extract grassland materials from local Wii field and background archives."""
import argparse
from pathlib import Path
import re
import struct
from PIL import Image
from wii_tiles import decode_rgb5a3


def wood(data):
    # GX CMPR orders four big-endian endpoint blocks in each 8x8 tile.
    image = Image.new("RGBA", (64,64))
    def rgb(v):
        return ((v >> 11)*255//31, ((v>>5)&63)*255//63, (v&31)*255//31, 255)
    for i,(a,b,bits) in enumerate(struct.iter_unpack(">HHI",data)):
        c,d=rgb(a),rgb(b)
        def mix(k,m):
            return tuple((x*k+y*m)//(k+m) for x,y in zip(c,d))
        palette=[c,d,mix(2,1),mix(1,2)] if a>b else [c,d,mix(1,1),(0,0,0,0)]
        x=(i//4%8)*8+(i%2)*4
        y=(i//32)*8+(i//2%2)*4
        for n in range(16):
            image.putpixel((x+n%4,y+n//4),palette[(bits>>(30-2*n))&3])
    return image


def export(path, names, out):
    if path.stat().st_size>8*1024*1024:
        raise ValueError("Unexpected archive size")
    data=path.read_bytes()
    for m in re.finditer(b"TEX0",data):
        i=m.start()
        if len(data)-i<36: continue
        offset,label,_,w,h,fmt=struct.unpack_from(">IIIHHI",data,i+16)
        key=data[i+label:i+label+64].split(b'\0')[0]
        if key not in names: continue
        filename,width,height=names.pop(key)
        if (w,h)!=(width,height): raise ValueError("Unexpected grassland texture size")
        start=i+offset
        if fmt==5:
            image=decode_rgb5a3(data[start:start+2*w*h],w,h)
            if key==b"B_nohara_Phata":
                # The Wii material reflects the upper pennant across its seam.
                lower=image.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
                image=Image.new("RGBA",(w,2*h))
                image.paste(lower.transpose(Image.Transpose.FLIP_TOP_BOTTOM))
                image.paste(lower,(0,h))
        elif key==b"WoodFence" and fmt==14 and start+2048<=len(data): image=wood(data[start:start+2048])
        else: raise ValueError("Unexpected grassland material format")
        image.save(out/("wii-"+filename+".png"))
    if names: raise ValueError(f"Missing materials in {path.name}: {list(names)}")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files",type=Path,help="Root of local DATA/files export")
    parser.add_argument("output",type=Path)
    args=parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    export(args.files/"MovieDemo/DEMO_field_op.arc",{b"WoodFence":("fence",64,64), b"B_nohara_Phata":("flag",64,32)},args.output)
    export(args.files/"Object/bgA_0102.arc",{b"B_nohara_kusa_ita":("bush",128,128)},args.output)
