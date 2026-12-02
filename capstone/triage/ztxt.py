import struct, sys, zlib
for path in sys.argv[1:]:
    d = open(path, "rb").read(); i = 8; n = 0; total = 0; biggest = 0
    while i + 8 <= len(d):
        ln, t = struct.unpack(">I4s", d[i:i+8]); body = d[i+8:i+8+ln]; i += 12 + ln
        if t == b"zTXt" and b"\0" in body:
            comp = body[body.index(b"\0") + 2:]
            try: out = len(zlib.decompressobj().decompress(comp, 50_000_000))
            except zlib.error: out = 0
            n += 1; total += out; biggest = max(biggest, out)
    print(f"{path.split('/')[-1][:24]}: {n} zTXt, {total:,} bytes after decompression "
          f"(largest {biggest:,}), from a {len(d):,}-byte file = {total/len(d):,.0f}x")
