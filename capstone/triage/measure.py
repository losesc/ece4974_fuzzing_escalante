import os, random, struct, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
B = os.path.expanduser("~/capstone/asan_build/libpng_transforms2_fuzzer")

def info(path):
    d = open(path, "rb").read()
    w = h = 0
    if len(d) >= 24 and d[12:16] == b"IHDR":
        w, h = struct.unpack(">II", d[16:24])
    sel = (d[-2] << 8 | d[-1]) if len(d) >= 2 else 0
    return len(d), w, h, sel

def run(path):
    t = time.time()
    subprocess.run([B, "-timeout=300", "-rss_limit_mb=2560", path],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return time.time() - t

def measure(path, kind):
    size, w, h, sel = info(path)
    return (run(path), kind, size, w, h, f"{sel:016b}", os.path.basename(path))

saved = [("crashes/" + f, "saved") for f in os.listdir("crashes")]
random.seed(1)
typical = [("corpus_min/" + f, "typical") for f in random.sample(os.listdir("corpus_min"), 50)]
with ThreadPoolExecutor(16) as ex:
    rows = list(ex.map(lambda a: measure(*a), saved + typical))
rows.sort(reverse=True)
with open("triage/times.tsv", "w") as out:
    out.write("seconds\tkind\tbytes\twidth\theight\tselector_bits(15..0)\tfile\n")
    for r in rows:
        out.write(f"{r[0]:.2f}\t" + "\t".join(map(str, r[1:])) + "\n")
typ = sorted(r[0] for r in rows if r[1] == "typical")
print(f"typical input: median {typ[len(typ)//2]:.3f} s, max {typ[-1]:.3f} s")
print("slowest saved inputs:")
for r in [r for r in rows if r[1] == "saved"][:10]:
    print(f"  {r[0]:7.2f} s  {r[2]:6d} B  {r[3]}x{r[4]}  bits {r[5]}  {r[6]}")
