# WiliMini architecture — Mermaid source

The diagrams describe the native Custom Core playback path. Solid arrows
denote logical data flow or, in the memory diagram, interconnects;
dashed arrows denote control or timing.

## (a) Native H.264 playback pipeline

```mermaid
flowchart LR
    subgraph SC["SC · main Allegrex CPU"]
        direction TB
        NET["Download"] --> DEMUX["Demuxing"]
        DEMUX --> ENT["Entropy decoding<br/>CABAC / CAVLC"]
        DEMUX --> AAC["AAC decoding"]
        AAC --> PCM["Audio output"]
        PCM -. audio clock .-> PACER["A/V sync"]
    end
    subgraph ME["ME CPU · Media Engine"]
        RECON["Frame reconstruction<br/>Intra prediction<br/>Inverse transform<br/>Residual addition"]
    end
    subgraph AVC["AVC ASIC"]
        MC["Motion compensation"]
    end
    subgraph GE["GE · Graphics Engine"]
        direction TB
        CSC["Color space conversion"]
        CSC --> COMPOSE["Scale and composite"]
        COMPOSE --> FB["Display"]
    end
    ENT -->|Frame commands| RECON
    RECON -. MC commands .-> MC
    MC -->|Prediction| RECON
    RECON -->|YUV| CSC
    PACER -. Presentation control .-> COMPOSE
```

## (b) Memory and interconnect

```mermaid
flowchart TB
    subgraph SYS["System group"]
        direction TB
        SC["SC<br/>Main CPU"]
        GE["GE<br/>Graphics Engine"]
        VRAM["GE eDRAM (VRAM)<br/>Display buffers"]
        SYSBUS["System Bus"]
        SC <--> SYSBUS
        GE <--> SYSBUS
        GE <--> VRAM
    end
    subgraph MEDIA["Media Engine group"]
        direction TB
        ME["ME CPU<br/>Media Engine"]
        AVC["AVC ASIC<br/>H.264 accelerator"]
        MEDRAM["ME eDRAM<br/>Reference frames"]
        MEBUS["Media Engine Bus"]
        ME <--> MEBUS
        AVC <--> MEBUS
        MEDRAM <--> MEBUS
        ME -. Register commands .-> AVC
    end
    SYSBUS <--> DDR["DDR controller"]
    MEBUS <--> DDR
    DDR <--> RAM["Shared RAM (DDR)<br/>Network buffers · ME command ring · YUV frames"]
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
        ME->>ME: Reconstruction
        loop Hardware MC requests as needed
            ME->>AVC: MC parameters
            AVC-->>ME: Prediction
        end
        ME->>ME: Complete frame reconstruction
        ME-->>SC: YUV frame ready
    and GE handles an earlier ready frame
        GE->>GE: Rendering
    end
    Note over SC,GE: A/V synchronization
    SC->>GE: Submit selected ready YUV frame
    GE->>GE: Rendering
```
