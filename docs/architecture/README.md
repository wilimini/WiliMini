# WiliMini playback architecture

Draft diagrams for review, covering the native Custom Core playback path. The diagrams show only the main stages; implementation details are given in the accompanying prose. Each diagram has a distinct purpose: the logical pipeline, the relevant hardware and memory topology, and the conceptual execution timeline. They intentionally omit unused blocks.

**Text alternatives:** [Mermaid diagrams and source](MERMAID.md) · [Plain ASCII diagrams](architecture.txt).

## 1. Playback overview

![Heterogeneous playback pipeline](01-playback-pipeline.svg)

The SC runs the network client, demultiplexer, H.264 entropy decoder and AAC software decoder. The ME CPU reconstructs video frames and invokes the AVC ASIC for supported motion compensation and weighted prediction operations. The GE performs color space conversion, scaling and composition. The audio clock drives presentation; the SC submits work to the GE. More specifically, the entropy decoder handles CABAC/CAVLC, the ME uses 4×4/8×8 inverse transforms and software motion compensation when necessary, the AVC supports luma/chroma and weighted prediction, and the GE uses five-pass CLUT conversion from YUV420P to RGBA8888. The arrows show logical relationships, not direct physical wires between the processors.

## 2. Memory and interconnect

![Memory and interconnect](02-memory-interconnect.svg)

The system and Media Engine groups connect to the shared DDR controller through their respective buses. The figure shows only the hardware relevant to this playback path. ME eDRAM and GE eDRAM are distinct storage resources, not execution engines. GE eDRAM is the physical storage used as VRAM: these names refer to one memory region, not two. The figure shows the normal 2 MiB GE VRAM configuration; the SDK also exposes a 4 MiB enable mode on supported later models. See [PSPSDK pspge.h](https://github.com/pspdev/pspsdk/blob/master/src/ge/pspge.h). The shared RAM panel describes logical buffers rather than a physical address map; with Custom Core the frame command ring and YUV planes can use Partition 5 volatile RAM. ME eDRAM capacities shown reflect the modes used by WiliMini on PSP-1000 and later hardware, respectively.

The underlying hardware topology is simplified from Rodrigo Copetti's [PlayStation Portable Architecture](https://www.copetti.org/writings/consoles/playstation-portable/), especially the Bus Design, Multimedia CPU and Graphics Engine sections. The register command link and the buffer roles describe WiliMini's software usage, not a complete schematic or an independently verified silicon netlist.

## 3. Asynchronous frame pipeline

![Asynchronous frame pipeline](03-frame-pipeline.svg)

The SC has a single CPU core: network work and entropy decoding are interleaved, not simultaneous. The ME reconstructs earlier frames while the SC prepares later ones; ASIC calls operate on blocks within ME work. The ME lane includes time spent waiting for its hardware accelerator. GE operations follow completed YUV frames and audio-driven presentation timing. The highlighted path follows one frame, rather than assigning frame numbers to every interval. This is an illustrative schedule, not a measured trace, fixed per-frame policy, or guarantee of a particular frame rate.

## References

- [WiliMini overview](../../README.md)
- [Player documentation](../../decoder/README.md)
- [PSP AVC firmware analysis](../me-firmware-661-avc-analysis.md)
- [PR #68: AVC hardware motion compensation](https://github.com/wilimini/WiliMini/pull/68)
- [PR #76: ME eDRAM layout and reference residency](https://github.com/wilimini/WiliMini/pull/76)
- [PR #81: Network thread scheduling and receive buffers](https://github.com/wilimini/WiliMini/pull/81)
- [Rodrigo Copetti: PlayStation Portable Architecture](https://www.copetti.org/writings/consoles/playstation-portable/)
- [Berkeley Gemmini: architecture documentation](https://github.com/ucb-bar/gemmini#architecture) (visual inspiration).
- [CUDA Best Practices Guide: timeline comparison of copy and execution](https://docs.nvidia.com/cuda/archive/11.4.3/pdf/CUDA_C_Best_Practices_Guide.pdf#page=34) (timing-diagram inspiration).
