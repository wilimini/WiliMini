# PSP Media Engine (`me_t2img.img`) Decompilation

Full C/C++ rewrite of all **16 subsystems** (**1,529 functions**, 100% coverage of the 1,528 functions in `me_t2img.img` plus `avc_pic_alloc_frame_slots` @ `0x8836f2ec`), compiled with the open-source vintage Allegrex GCC toolchain (`binutils-2.16.1-PSP` + `gcc-4.1.0-PSP`).

> **Note:** No Sony firmware binaries (`me_t2img.img`) are included in this repository. Supply your own legally dumped `me_t2img.img` via `ME_IMG` when running verification scripts.

## Layout

- `include/`: shared types (`me_types.h`) and AVC hardware register helpers (`me_avc_hw.h`)
- `src/`: rewritten C/C++ sources grouped into all 16 subsystems (`01_kernel_boot` .. `16_cache_kl4e`)
- `names/`: Ghidra naming & typing overlay (`me_t2img.tsv`, `types.h`) with 0 placeholder names remaining
- `toolchain/`: Dockerfile and open-source PSPDEV patches for `psp-gcc-4.1.0:local`
- `tools/`: compilation and instruction-diff verification scripts (`progress.py`, `diff_fn.py`)

## Address map

See [ME address spaces and symbol recovery](memory-map.md) and the [address cross-reference](names/address-references.tsv) for the pinned static address inventory, upstream register names, and unresolved relocation questions.

## Build & Verify

1. Build the vintage Allegrex GCC 4.1.0 container:

```sh
docker build -t psp-gcc-4.1.0:local me_decomp/toolchain
```

2. Compile all 16 subsystems and verify against your local `me_t2img.img`:

```sh
ME_IMG=/path/to/me_t2img.img python3 me_decomp/tools/progress.py
```

Set `PSPDEV` (or `PSP_OBJDUMP`) if `psp-objdump` is not on `PATH`.
