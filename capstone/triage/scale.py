import glob, struct, subprocess, time, os
B = os.path.expanduser("~/capstone/asan_build/libpng_transforms2_fuzzer")
f = glob.glob("crashes/slow-unit-69e15ba3*")[0]; d = open(f, "rb").read()
chunks = []; i = 8
while i + 8 <= len(d):
    ln, t = struct.unpack(">I4s", d[i:i+8]); chunks.append((t, d[i:i+12+ln])); i += 12 + ln
for k in [0, 11, 22, 44, 88]:
    seen = 0; out = d[:8]
    for t, raw in chunks:
        if t == b"zTXt":
            seen += 1
            if seen > k: continue
        out += raw
    out += d[-2:]; p = f"triage/z{k}.png"; open(p, "wb").write(out)
    s = time.time(); subprocess.run([B, "-runs=20", p], capture_output=True); el = (time.time() - s) / 20
    print(f"{k:3d} zTXt kept: {el*1000:7.1f} ms per run, max RSS check below")
