// libpng_transforms2_fuzzer.cc
//
// Fuzz target for libpng read-side transforms that no existing OSS-Fuzz
// target reaches (measured with llvm-cov against the public corpora of
// libpng_read_fuzzer, libpng_transformations_fuzzer, libpng_colormap_fuzzer
// and libpng_readapi_fuzzer: each png_do_* below had zero executions).
//
//   png_set_strip_alpha       -> png_do_strip_channel
//   png_set_strip_16          -> png_do_chop
//   png_set_expand_16         -> png_do_expand_16
//   png_set_invert_mono       -> png_do_invert
//   png_set_shift             -> png_do_unshift
//   png_set_bgr               -> png_do_bgr
//   png_set_packswap          -> png_do_packswap
//   png_set_swap              -> png_do_swap
//   png_set_read_user_transform_fn -> user transform path
//   png_set_alpha_mode (non-linear output) -> png_do_encode_alpha
//   png_set_rgb_to_gray (warn / error actions)
//
// Input layout: the whole input is the PNG stream. The LAST TWO BYTES are
// also used as a selector that decides which transforms are enabled. Using
// the tail (not the head) keeps the PNG signature intact, so the existing
// libpng seed corpus and png.dict work unchanged. The tail bytes are part of
// the IEND CRC, which the harness tells libpng to ignore.

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "png.h"

namespace {

struct BufState {
  const uint8_t* data;
  size_t bytes_left;
};

void user_read_data(png_structp png_ptr, png_bytep out, size_t length) {
  BufState* buf = static_cast<BufState*>(png_get_io_ptr(png_ptr));
  if (length > buf->bytes_left) png_error(png_ptr, "read error");
  memcpy(out, buf->data, length);
  buf->bytes_left -= length;
  buf->data += length;
}

// Same allocation cap as libpng_read_fuzzer, so huge images fail cleanly
// instead of being reported as OOM.
void* limited_malloc(png_structp, png_alloc_size_t size) {
  if (size > 8000000) return nullptr;
  return malloc(size);
}

void default_free(png_structp, png_voidp ptr) { free(ptr); }

// Simple user transform: touches every byte of the row so ASan checks the
// row_info->rowbytes value libpng hands to user code.
void user_transform(png_structp, png_row_infop row_info, png_bytep row) {
  for (size_t i = 0; i < row_info->rowbytes; ++i) row[i] ^= 0x5a;
}

// Selector bits.
enum : uint16_t {
  kStripAlpha   = 1u << 0,
  kStrip16      = 1u << 1,
  kExpand16     = 1u << 2,
  kInvertMono   = 1u << 3,
  kShift        = 1u << 4,
  kBgr          = 1u << 5,
  kPackswap     = 1u << 6,
  kSwap         = 1u << 7,
  kUserXform    = 1u << 8,
  kAlphaMode    = 1u << 9,   // mode chosen by bits 12-13
  kRgbToGray    = 1u << 10,  // error action chosen by bits 12-13
  kPacking      = 1u << 11,  // png_set_packing, needed for packswap paths
  // bits 12-13: sub-mode for alpha_mode / rgb_to_gray
  kExpand       = 1u << 14,  // png_set_expand: lets palette/low-depth images reach more paths
  kGrayToRgb    = 1u << 15,
};

const int kPngHeaderSize = 8;

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < kPngHeaderSize + 2) return 0;
  if (png_sig_cmp(data, 0, kPngHeaderSize)) return 0;

  const uint16_t sel =
      static_cast<uint16_t>(data[size - 2]) << 8 | data[size - 1];
  const int sub_mode = (sel >> 12) & 3;

  png_structp png_ptr =
      png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
  if (!png_ptr) return 0;
  png_infop info_ptr = png_create_info_struct(png_ptr);
  if (!info_ptr) {
    png_destroy_read_struct(&png_ptr, nullptr, nullptr);
    return 0;
  }

  // Declared before setjmp and only touched through volatile-safe patterns,
  // so they are valid after a longjmp.
  png_bytep volatile row = nullptr;
  BufState buf = {data + kPngHeaderSize, size - kPngHeaderSize};

  if (setjmp(png_jmpbuf(png_ptr))) {
    if (row) png_free(png_ptr, row);
    png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
    return 0;
  }

  png_set_mem_fn(png_ptr, nullptr, limited_malloc, default_free);
  // Same checksum gates as the existing targets so mutated inputs get past
  // chunk CRCs and zlib ADLER32.
  png_set_crc_action(png_ptr, PNG_CRC_QUIET_USE, PNG_CRC_QUIET_USE);
#ifdef PNG_IGNORE_ADLER32
  png_set_option(png_ptr, PNG_IGNORE_ADLER32, PNG_OPTION_ON);
#endif
  png_set_read_fn(png_ptr, &buf, user_read_data);
  png_set_sig_bytes(png_ptr, kPngHeaderSize);

  png_read_info(png_ptr, info_ptr);

  png_uint_32 width = 0, height = 0;
  int bit_depth = 0, color_type = 0, interlace = 0, comp = 0, filt = 0;
  if (!png_get_IHDR(png_ptr, info_ptr, &width, &height, &bit_depth,
                    &color_type, &interlace, &comp, &filt)) {
    png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
    return 0;
  }
  // Keep each execution fast (same bound as libpng_read_fuzzer).
  if (width && height > 100000000 / width) {
    png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
    return 0;
  }

  // ---- transforms selected by the tail bytes ----
  if (sel & kStripAlpha) png_set_strip_alpha(png_ptr);
  if (sel & kStrip16) png_set_strip_16(png_ptr);
  if (sel & kExpand16) png_set_expand_16(png_ptr);
  if (sel & kInvertMono) png_set_invert_mono(png_ptr);
  if (sel & kShift) {
    png_color_8p sig_bit = nullptr;
    if (png_get_sBIT(png_ptr, info_ptr, &sig_bit) && sig_bit)
      png_set_shift(png_ptr, sig_bit);
  }
  if (sel & kBgr) png_set_bgr(png_ptr);
  if (sel & kPacking) png_set_packing(png_ptr);
  if (sel & kPackswap) png_set_packswap(png_ptr);
  if (sel & kSwap) png_set_swap(png_ptr);
  if (sel & kUserXform) {
    png_set_read_user_transform_fn(png_ptr, user_transform);
    png_set_user_transform_info(png_ptr, nullptr, 0, 0);
  }
  if (sel & kGrayToRgb) png_set_gray_to_rgb(png_ptr);
  if (sel & kRgbToGray) {
    // 1 = none, 2 = warn, 3 = error (error makes libpng longjmp on a
    // non-gray pixel, which is handled above).
    const int action = 1 + (sub_mode % 3);
    png_set_rgb_to_gray_fixed(png_ptr, action, -1, -1);
  }
  if (sel & kAlphaMode) {
    static const int kModes[4] = {PNG_ALPHA_PNG, PNG_ALPHA_STANDARD,
                                  PNG_ALPHA_OPTIMIZED, PNG_ALPHA_BROKEN};
    // Non-linear output gamma; the existing target only uses
    // PNG_GAMMA_LINEAR, which never needs alpha re-encoding.
    png_set_alpha_mode(png_ptr, kModes[sub_mode], PNG_DEFAULT_sRGB);
  }

  if (sel & kExpand) png_set_expand(png_ptr);

  // Always let libpng de-interlace, as libpng_read_fuzzer does; otherwise
  // interlaced inputs stop early and hide the transforms above.
  const int passes = png_set_interlace_handling(png_ptr);

  png_read_update_info(png_ptr, info_ptr);

  const size_t rowbytes = png_get_rowbytes(png_ptr, info_ptr);
  if (rowbytes == 0) {
    png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
    return 0;
  }
  row = static_cast<png_bytep>(png_malloc(png_ptr, rowbytes));

  for (int pass = 0; pass < passes; ++pass)
    for (png_uint_32 y = 0; y < height; ++y)
      png_read_row(png_ptr, row, nullptr);

  png_read_end(png_ptr, nullptr);

  png_free(png_ptr, row);
  row = nullptr;
  png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
  return 0;
}
