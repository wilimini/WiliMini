# WiliMini architecture — Mermaid source

The diagrams describe the native Custom Core playback path. Solid arrows
denote logical data flow or, in the memory diagram, interconnects;
dashed arrows denote control or timing.

## (a) Native H.264 playback pipeline

```mermaid
flowchart LR
    subgraph SC["SC · main Allegrex CPU"]
        direction TB
        NET["Network I/O<br/>HTTP range reads"] --> DEMUX["Demuxer<br/>MOV / FLV"]
        DEMUX --> ENT["H.264 entropy decode<br/>CABAC / CAVLC"]
        DEMUX --> AAC["AAC decode"]
        AAC --> PCM["PCM output"]
        PCM --> AUDIO["Audio out"]
        PCM -. audio clock .-> PACER["Frame pacer"]
    end
    subgraph ME["ME CPU · Media Engine"]
        RECON["Frame reconstruction<br/>Intra prediction<br/>4x4 / 8x8 inverse transform<br/>Residual add / software MC fallback"]
    end
    subgraph AVC["AVC ASIC"]
        MC["Hardware motion compensation<br/>Luma / chroma / weighted prediction"]
    end
    subgraph GE["GE · Graphics Engine"]
        direction TB
        CSC["Color space conversion<br/>YUV420P to RGBA8888<br/>Five-pass CLUT"]
        CSC --> COMPOSE["Scale and composite<br/>OSD / subtitles / danmaku"]
        COMPOSE --> FB["Display framebuffer"]
    end
    ENT -->|Macroblock commands| RECON
    RECON -. MC commands .-> MC
    MC -->|Predicted pixels| RECON
    RECON -->|YUV420P| CSC
    PACER -. Presentation timing and submission .-> COMPOSE
```

## (b) Memory and interconnect

```mermaid
flowchart TB
    subgraph SYS["System group"]
        direction TB
        SC["SC<br/>Read compressed data<br/>Write commands"]
        GE["GE<br/>Read YUV planes"]
        VRAM["GE eDRAM (VRAM)<br/>2 MiB default · display buffers"]
        SYSBUS["System Bus (AHB)"]
        SC <--> SYSBUS
        GE <--> SYSBUS
        GE <--> VRAM
    end
    subgraph MEDIA["Media Engine group"]
        direction TB
        ME["ME CPU<br/>Read commands<br/>Write YUV planes"]
        AVC["AVC ASIC<br/>Motion compensation"]
        MEDRAM["ME eDRAM<br/>2 / 4 MiB · reference frames"]
        MEBUS["Media Engine Bus (AHB)"]
        ME <--> MEBUS
        AVC <--> MEBUS
        MEDRAM <--> MEBUS
        ME -. Register commands .-> AVC
    end
    SYSBUS <--> DDR["DDR controller"]
    MEBUS <--> DDR
    DDR <--> RAM["Shared RAM / main DDR<br/>Network buffers · ME command ring · YUV420P planes"]
```

Only the hardware relevant to this playback path is shown. Buffer
regions are logical; the drawing is not a physical address map or
complete silicon schematic.

## (c) Asynchronous frame pipeline

The sequence follows a single frame while other work overlaps. The
parallel region illustrates concurrency; its boundary is not a synchronization
barrier, and the sequence does not specify real execution durations.

```mermaid
sequenceDiagram
    participant SC as SC (one CPU core)
    participant ME as ME CPU
    participant AVC as AVC ASIC
    participant GE as GE
    SC->>SC: Network, demux, entropy decode
    SC-->>ME: Publish macroblock commands
    par SC handles later work
        SC->>SC: Interleave network and entropy decoding
    and ME reconstructs the selected frame
        ME->>ME: Intra prediction / inverse transform
        loop Hardware MC requests as needed
            ME->>AVC: Motion compensation parameters
            AVC-->>ME: Predicted pixels
        end
        ME->>ME: Complete frame reconstruction
        ME-->>SC: YUV frame ready
    and GE handles an earlier ready frame
        GE->>GE: Color space conversion / composition
    end
    Note over SC,GE: Audio clock determines when to present
    SC->>GE: Submit selected ready YUV frame
    GE->>GE: Color space conversion / composition
```
