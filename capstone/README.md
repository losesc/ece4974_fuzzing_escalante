# ECE 4974 Part 6 Capstone: OSS-Fuzz libpng

New harness `libpng_transforms2_fuzzer` reaches 10 png_do_read_transformations()
paths that were never executed by the four existing libpng fuzz targets.

| Folder | Contents |
|---|---|
| harness/ | libpng_transforms2_fuzzer.cc (goes in libpng/contrib/oss-fuzz/) |
| oss-fuzz-changes/ | build.sh diff (adds the target) and Dockerfile diff (uses the local build.sh) |
| coverage/ | llvm-cov HTML reports: baselines for transformations, colormap, readapi + transforms2_after (read-target numbers are in report section 3.4) (untar, open index.html) |
| campaign/ | libFuzzer logs for session 1 (not counted) and session 2 (79.9 CPU-hours) |
| triage/ | timing/perf scripts, times.tsv, slow and timeout inputs, minimized inputs (no_ztxt, notransforms, z0/z88) |

## Reproduce

~~~
git clone https://github.com/google/oss-fuzz && git clone https://github.com/pnggroup/libpng
cp harness/libpng_transforms2_fuzzer.cc libpng/contrib/oss-fuzz/
cd libpng && git apply ../oss-fuzz-changes/libpng_build.sh.diff && cd ..
cd oss-fuzz && git apply ../oss-fuzz-changes/oss-fuzz_Dockerfile.diff
python3 infra/helper.py build_image libpng
python3 infra/helper.py build_fuzzers --sanitizer address libpng ../libpng
python3 infra/helper.py check_build libpng

# Campaign (session 2 settings)
/usr/bin/time -v build/out/libpng/libpng_transforms2_fuzzer corpus/ \
  -fork=16 -ignore_crashes=1 -ignore_timeouts=1 -ignore_ooms=1 \
  -timeout=30 -max_total_time=18000 -artifact_prefix=crashes/

# Coverage
python3 infra/helper.py build_fuzzers --sanitizer coverage libpng ../libpng
python3 infra/helper.py coverage libpng --fuzz-target libpng_transforms2_fuzzer --corpus-dir corpus_min/ --no-serve
~~~
