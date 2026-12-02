#!/usr/bin/env python3
"""Gói thư mục data/ thành 1 khối nhúng thẳng vào FbaOnline.exe (không còn file rời để người khác thay).
Định dạng: "FPK1" + u32 độ dài + u32 crc32(zip) + zip đã xáo trộn (xorshift)."""
import io, os, struct, sys, zipfile, zlib

src, out = sys.argv[1], sys.argv[2]
buf = io.BytesIO()
with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for root, _, files in os.walk(src):
        for f in sorted(files):
            if "LICENSE" in f.upper():
                continue
            p = os.path.join(root, f)
            rel = os.path.relpath(p, src).replace(os.sep, "/")
            zi = zipfile.ZipInfo(rel, (2020, 1, 1, 0, 0, 0))
            zi.compress_type = zipfile.ZIP_DEFLATED
            with open(p, "rb") as fh:
                z.writestr(zi, fh.read())
plain = buf.getvalue()
crc = zlib.crc32(plain) & 0xFFFFFFFF
x = 0x9E3779B97F4A7C15 ^ len(plain)
mask = (1 << 64) - 1
enc = bytearray(plain)
for i in range(0, len(enc), 8):
    x ^= (x << 13) & mask; x ^= x >> 7; x ^= (x << 17) & mask
    k = x.to_bytes(8, "little")
    for j in range(min(8, len(enc) - i)):
        enc[i + j] ^= k[j]
with open(out, "wb") as f:
    f.write(b"FPK1" + struct.pack("<II", len(plain), crc) + enc)
print("data.pak: %d file, %d byte" % (len(zipfile.ZipFile(io.BytesIO(plain)).namelist()), len(enc)))
