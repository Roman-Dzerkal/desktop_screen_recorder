# libwebp 1.5.0

Unchanged files of [libwebp 1.5.0](https://github.com/webmproject/libwebp/releases/tag/v1.5.0)
(`https://github.com/webmproject/libwebp/archive/refs/tags/v1.5.0.zip`, SHA-256
`7def360f5294e416cf05f1e9bfc12da54ecd6498a9df85d1a61f820e881cfd42`),
licensed under the BSD license in `COPYING`: `sharpyuv/`, `src/dec`, `src/dsp`, `src/enc`,
`src/utils`, `src/webp`, and `encode.h`, `decode.h` and `types.h` of `src/webp` copied to
`include/webp` as the public headers of this target. ImageIO cannot write WebP, so
`common/src/webp_image_encoder.cpp` uses it. Windows and Linux download the same version
(`common/webp.cmake`).
