"""Small deterministic local containers. No external sample files, codecs or downloads."""
import base64
from pathlib import Path
from struct import pack
from subprocess import run
from tempfile import TemporaryDirectory
import sys

def gif():
    blob = b"GIF89a"+pack("<HHBBB",1,1,128,0,0)+bytes.fromhex("ff0000 00ff00")
    for color in (0,1):
        blob += bytes.fromhex("21 f9 04 04 07 00 00 00 2c 0000 0000 0100 0100 00 02 02")
        blob += bytes([0x44+8*color,1,0])
    return blob+b";"

def tiff():
    out = b"II"+pack("<HI",42,8)
    for page in (0,1):
        pixel = len(out)+2+9*12+4
        out += pack("<H",9)
        for key,kind,value in [(256,4,1),(257,4,1),(258,3,8),(259,3,1),(262,3,1),
                               (273,4,pixel),(277,3,1),(278,4,1),(279,4,1)]:
            out += pack("<HHII",key,kind,1,value)
        out += pack("<IBB",0 if page else pixel+2,255*page,0)
    return out

def ico():
    dib=pack("<IiiHH6I",40,1,2,1,32,0,4,0,0,0,0)+bytes.fromhex("0000ffff 00000000")
    return pack("<HHHBBBBHHII",0,1,1,1,1,0,0,1,32,len(dib),22)+dib

with TemporaryDirectory(dir=Path.cwd()) as tmp:
    files=[]
    for suffix,data in {"gif":gif(),"tiff":tiff(),"ico":ico(),
                        "webp":base64.b64decode("UklGRiIAAABXRUJQVlA4IBYAAAAwAQCdASoBAAEADsD+JaQAA3AAAAAA")}.items():
        path=Path(tmp)/("test."+suffix)
        path.write_bytes(data)
        files.append(path)
    run([sys.argv[1],*files],check=True)
