"""Check encoded PNG size and header before optional trusted decoding."""
import struct
from tools.pack import Pack
from tools.life_data import asset_path

def png_bytes(pack_path,owner,name):
    asset_path(name)
    with Pack(pack_path) as p:
        key="mods/"+owner+"/"+name
        if p.entries[key][1]>8*1024*1024:raise ValueError("image byte budget")
        raw=p.read(key)
    if len(raw)<33 or raw[:8]!=b"\x89PNG\r\n\x1a\n" or raw[8:16]!=b"\x00\x00\x00\rIHDR":
        raise ValueError("not PNG")
    w,h=struct.unpack(">II",raw[16:24])
    if not 1<=w<=2048 or not 1<=h<=2048:raise ValueError("image dimensions")
    return raw

