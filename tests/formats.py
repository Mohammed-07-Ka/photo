"""Small deterministic local containers. No external sample files, codecs or downloads."""
import base64
from hashlib import sha256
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

def tagged_jpeg():
    # A single constant gray DCT block. All offsets in APP1 are TIFF-relative.
    def segment(kind, data):
        return bytes([0xff, kind])+pack(">H",len(data)+2)+data
    def tag(number, kind, count, value):
        return pack("<HHII",number,kind,count,value)
    header=b"II"+pack("<HIH",42,8,3)
    header+=tag(272,2,12,122)+tag(34665,4,1,50)+tag(34853,4,1,68)+bytes(4)
    header+=pack("<H",1)+tag(34855,3,1,200)+bytes(4)
    # Four GPS entries plus IFD length and terminator = 54 bytes.
    header+=pack("<H",4)+tag(1,2,2,ord('N'))+tag(2,5,3,134)
    header+=tag(3,2,2,ord('E'))+tag(4,5,3,158)+bytes(4)
    header+=b"Test camera\0"+pack("<12I",12,1,30,1,0,1,34,1,15,1,0,1)
    jpeg=b"\xff\xd8"+segment(225,b"Exif\0\0"+header)
    jpeg+=segment(219,b"\0"+bytes([1])*64)
    jpeg+=segment(192,bytes.fromhex("08 0008 0008 01 01 11 00"))
    jpeg+=segment(196,b"\x00\x01"+bytes(16)+b"\x10\x01"+bytes(16))
    return jpeg+segment(218,bytes.fromhex("01 01 00 00 3f 00"))+bytes.fromhex("3f ff d9")

with TemporaryDirectory(dir=Path.cwd()) as tmp:
    files=[]
    for suffix,data in {"qoi":bytes.fromhex("716f6966 00000002 00000001 0300 feff0000 c0 0000000000000001"),
                        "tga":bytes.fromhex("00000a 0000000000 00000000 02000100 1820 81 00ff00"),
                        "jpg":tagged_jpeg(),"gif":gif(),"tiff":tiff(),"ico":ico(),
                        "webp":base64.b64decode("UklGRiIAAABXRUJQVlA4IBYAAAAwAQCdASoBAAEADsD+JaQAA3AAAAAA")}.items():
        path=Path(tmp)/("test."+suffix)
        path.write_bytes(data)
        files.append(path)
    before={p:sha256(p.read_bytes()).digest() for p in files}
    run([sys.argv[1],"--fixtures",*files],check=True)
    for p,digest in before.items():
        if sha256(p.read_bytes()).digest()!=digest:
            raise ValueError("Source changed: "+p.name)
    if list(Path(tmp).glob(".lp-*.tmp")):
        raise ValueError("Abandoned intermediate file")
    for p in Path(tmp).glob("copy-*"):
        if p.name!="copy-keep.jpg" and b"Exif\0\0" in p.read_bytes():
            raise ValueError("EXIF retained: "+p.name)
