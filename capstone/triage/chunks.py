import struct, sys
for path in sys.argv[1:]:
    d = open(path, "rb").read(); i = 8; out = []
    while i + 8 <= len(d):
        n, t = struct.unpack(">I4s", d[i:i+8]); out.append((t.decode("latin1"), n)); i += 12 + n
    big = sorted(out, key=lambda x: -x[1])[:6]
    print(path.split("/")[-1][:24], f"{len(d)} B on disk,", len(out), "chunks; largest declared:", big)
