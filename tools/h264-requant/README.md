# H.264 High → Main transcoding checks

Host-side tools for `docs/me-avc-full-hw-reconstruction.md`. They measure what an
on-device High-Profile-to-Main-Profile (CAVLC) transcoder would face. Nothing here runs
on the PSP.

| File | Use |
| --- | --- |
| `requant_check.py` | Synthetic test: can 8×8-transform residuals (and chroma) be re-expressed exactly as 4×4 blocks at QP 0–3? Needs `numpy`. |
| `ffmpeg-mbdump.patch` | Patch for FFmpeg 6.1.2. With `WILI_MBDUMP=FILE`, the H.264 decoder writes one record per MB. For inter MBs with the 8×8 transform, the record also holds the exact residual, computed with FFmpeg's own C IDCT. On exit it prints a self-check against FFmpeg's real IDCT. |
| `mbstats.py` | Reads the dumps and reports: the MB type mix, Intra 8×8 in P/B pictures and the intra repair cascade, and exact re-expression of every 8×8-transform MB with the CAVLC level limit. |

## Running it on a clip

Use the same FFmpeg 6.1.2 source as the client. `--disable-asm` is required: the hook
assumes the C IDCT coefficient layout.

```sh
tar xf ffmpeg-6.1.2.tar.xz && cd ffmpeg-6.1.2
patch -p1 < /path/to/WiliMini/tools/h264-requant/ffmpeg-mbdump.patch
./configure --disable-asm --disable-doc --disable-everything --disable-autodetect \
  --enable-decoder=h264 --enable-parser=h264 --enable-demuxer=mov --enable-protocol=file \
  --enable-muxer=null --enable-encoder=wrapped_avframe \
  --enable-filter=null,format,scale,buffer,buffersink,trim --disable-ffplay --disable-ffprobe
make -j"$(nproc)" ffmpeg
```

Decode with one thread, then analyse the dump:

```sh
WILI_MBDUMP=clip.mbd ./ffmpeg -nostdin -threads 1 -i clip.mp4 -f null -
python3 -I tools/h264-requant/mbstats.py clip.mbd
```

The self-check line must report `0 mismatches`.

The Bilibili corpus (`benchmarks/bilibili/`, `benchmark.py collect`) gives the real
360p streams. Run `collect` where Bilibili's API accepts anonymous requests. The media
and dumps must stay out of Git.

Limits:
- 4:2:0, 8-bit, progressive (frame) MBs only.
- The intra cascade assumes raster decoding order (no arbitrary slice order).
- The CAVLC writer's cost is not measured here.
