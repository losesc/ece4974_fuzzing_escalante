import struct, sys, zlib, collections
for path in sys.argv[1:]:
    d = open(path, "rb").read(); i = 8; types = collections.Counter(); sizes = []
    while i + 8 <= len(d):
        ln, t = struct.unpack(">I4s", d[i:i+8]); body = d[i+8:i+8+ln]; i += 12 + ln
        types[t.decode("latin1")] += 1
        if t == b"iCCP" and b"\0" in body:
            try:
                hdr = zlib.decompressobj().decompress(body[body.index(b"\0") + 2:], 4)
                if len(hdr) == 4: sizes.append(struct.unpack(">I", hdr)[0])
            except zlib.error: pass
    print(path.split("/")[-1][:24], dict(types.most_common(6)))
    if sizes: print(f"   iCCP declared profile sizes: min {min(sizes):,}  max {max(sizes):,}  bytes ({len(sizes)} readable)")
