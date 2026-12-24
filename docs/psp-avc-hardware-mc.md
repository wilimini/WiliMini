# PSP 6.61 `me_t2img.img` H.264/AVC 硬件解码逆向报告

> 分析对象：官方 PSP 6.61 固件 `flash0:/kd/me_wrapper.prx`、`flash0:/kd/resource/me_t2img.img`（加载于 `0x88300000`，582 KB）及其 KL4E 第二段 `me_t2img.img.2`（解压于 `0x00340000`，587 KB）。

## 1. 最核心的发现：AVC 根本没用 VME，而是用隐藏的自定义 CPU 指令驱动独立 ASIC

此前社区常把 PSP 的 H.264 硬解笼统归功于 VME（`0x440f8000`），但通过追踪 `me_wrapper.prx` → ME RPC 表（`0x003ce870`，97 个命令）→ 完整调用图，证实了真正的硬件分工：

| 固件模块 / 编码器 | ME RPC 命令号 | 代码区间 (`me_t2img.img`) | 实际使用的硬件单元 |
| :--- | :--- | :--- | :--- |
| **H.264 / AVC** | `0x000..0x00b` | `0x88365508 .. 0x88374700`（62 KB） | **独立 AVC 协处理器 ASIC**（`0xbc100050` bit 7 时钟 + 自定义指令 `0x1a`/`0x2c`），**完全不碰 VME** |
| **MPEG-4 SP** | `0x020..0x027` | `0x8834f0c8 .. 0x88358000` | VME (`0x440f8000`) + VME DMAC (`0x440ff000`) |
| **ATRAC3+ / MP3 / AAC** | `0x060` / `0x080` / `0x090` | `0x88306f00..0x8831d000`, `0x88334000..0x8834f000` | VME (`0x440f8000`) + 音频 VLD (`0x44100000`) |
| **MJPEG / JPEG / CSC** | `0x108..0x10a`, `0x124..0x125` | `0x883747a0 .. 0x88378e34` | VME (`0x440f8000`) + 15+ 预置 VME Context（`0x3c8168..0x3ca094`） |

### 隐藏的 ME 自定义指令（`psp-objdump` 无法识别，显示为 `.word`）

Sony 在 Media Engine 的 32 位 Allegrex 核心上，复用了 32 位 MIPS 未使用的 MIPS64 `LDL`（`op = 0x1a`）和 `SDL`（`op = 0x2c`）操作码（固定 `rs = 7`），直接把 240 个 32 位 AVC 硬件寄存器接进了 CPU 流水线：

```c
// op = 0x1a, rs = 7: 从 AVC 硬件寄存器 reg_id 读 32 位值到通用寄存器 rt
// 机器码: 0x68e00000 | (rt << 16) | (reg_id & 0xffff)
// 例: 0x68e50200 -> a1 = avc_hw_read(0x0200)

// op = 0x2c, rs = 7: 将通用寄存器 rt 写入 AVC 硬件寄存器 reg_id
// 机器码: 0xb0e00000 | (rt << 16) | (reg_id & 0xffff)
// 例: 0xb0f20200 -> avc_hw_write(0x0200, s2)
```

全 `me_t2img.img` 共扫描出 **240 个不同寄存器**（196 处读、399 处写），分为 6 个功能 Bank：

| Bank | 寄存器数量 | 典型地址与驱动位置 | 硬件功能 |
| :--- | :---: | :--- | :--- |
| **`0x00xx`** | 2 | `0x0000`, `0x0002` (`0x88300894`, `0x88369518`) | 全局复位 / 状态 |
| **`0x01xx`** | 2 | `0x0111`, `0x0112` (`0x88367094`) | ME eDRAM 基址 / 模式配置 |
| **`0x02xx`** | 4 | `0x0200..0x0203` (`0x883670a8`) | 码流 DMA 投喂（轮询 `0x0200 & 1`，写地址/长度/模式，写 `0x0203=0` 启动） |
| **`0x03xx`** | 71 | `0x0300..0x0371` (`0x88367480`, `0x8836c03c`) | 硬件比特流读取（`0x0350`/`0x0370`/`0x0371`）、Exp-Golomb、CABAC/CAVLC VLD、宏块头解析 |
| **`0x04xx`** | 80 | `0x0400..0x04ff` (`0x88367150`, `0x8836bfe8`) | 图像/DPB 缓冲配置、L0/L1 参考帧列表（`0x0440..0x047c`）、硬件重建触发（`0x0480..0x0482`, `0x04ff`） |
| **`0x05xx`** | 81 | `0x0500..0x058f` (`0x88369834`, `0x8836cedc`, `0x8836df00`) | 宏块级运动补偿 / 重建状态（`0x0503..0x054f`）+ **独立子引擎 `0x0580..0x058f`**（自带状态轮询 `0x0581 & 1`） |

---

## 2. 为什么 B 站 High Profile 在固件里直接报错

在 NAL 分发表 `0x003c6a0c`（0..8）中，SPS 处理器位于 `0x88366464` → `0x883674dc`：
- `0x88367534` 读取 8 位 `profile_idc` 后**完全没有判断 `profile_idc == 100`**；
- 读取 `seq_parameter_set_id` 后直接把下一字段当成 `log2_max_frame_num_minus4` 解析（2004 年流片/固件早于 H.264 FRExt High Profile 普及），导致 High Profile 的 `chroma_format_idc`、自定义量化矩阵和 8×8 变换直接错位失败；
- 硬件 Bank `0x03xx`（VLD）与 4×4 IDCT 逻辑同样只针对 Baseline/Main Profile 设计。

---

## 3. 对 WiliMini 真正有价值的复用方向

### 方向 1（全新发现，潜力最大）：探测并复用 AVC ASIC 的 Bank `0x04xx` / `0x05xx`（运动补偿 / 去块滤波）
- 既然我们已经知道自定义指令编码（`0x1a` / `0x2c`）和时钟使能位（`0xbc100050 |= 0x80` + `0xbc100054/5c`），**我们的自定义 ME 核心（`me_bridge` / `custom-core`）可以直接读写这 240 个硬件寄存器**，完全不需要修改或分发任何索尼 PRX！
- 关键观察：
  - 在 `0x8836cedc..0x8836cf64`，ME MIPS 代码会在每宏块/片级从 Bank `0x05xx` 读出参数并写入 Bank `0x04xx`；
  - 在 `0x8836df00..0x8836df54`，**Bank `0x0580..0x058f`** 拥有完全独立的输入寄存器（`0x0582..0x0585`）和完成轮询位（`0x0581 & 1`），非常像独立的**去块滤波或参考帧/宏块搬运子引擎**。
- **下一步验证（风险低、收益高）**：
  1. 继续静态分析 `0x8836df00`（Bank `0x0580..0x058f`）和 `0x883692c0..0x88369c00`（Bank `0x04xx`/`0x05xx` 全部寄存器含义），确认 **运动补偿（MC）** 或 **去块滤波（Deblocking）** 是否支持由 ME MIPS 直接投喂参数而不依赖 Bank `0x03xx` 的硬件 VLD FIFO。
  2. 如果能独立驱动 **去块滤波**（目前 WiliMini 为了保实时关闭了 `SKIP_LOOP_FILTER=48`），就能以极低开销白嫖硬解级画质；如果能独立驱动 **运动补偿（6-tap Luma + Chroma）**，就能把 FFmpeg 软解最耗时的 MC 阶段直接 offload 给专用硅片！

### 方向 2（备选）：复用 VME (`0x440f8000`) 整行/整帧批处理流水线
- 虽然 AVC 没用 VME，但 `me_t2img.img` 的 MPEG-4 和 JPEG/CSC 展示了 VME 高效批处理的正确姿势：用 `0x440ff008 = 5` 加载 `0x1a4` 字节 VME Context，再用 `0x440ff008 = 0x18` 触发，配合 `0x44000000` / `0x44020000` 双缓冲片上 SRAM 按**整行宏块**批处理，摊薄之前单块 8×8 实验里暴露的 DMA/启动开销。
- 如果方向 1 证明 AVC ASIC 的 MC/Deblocking 与 VLD 内部硬件 FIFO 强耦合无法拆开，再回退到方向 2 用 VME 做整行 MC 批处理。

---

## 4. 深入逆向结果：Bank `0x04xx` 可以在**不碰 VLD（Bank `0x03xx`）**的情况下独立触发硬件运动补偿与去块滤波！

对全固件 25 个接触 AVC ASIC 的函数逐一反汇编后，确认了完整的寄存器级数据流：

### 4.1 关键证据：`0x8836bf5c` 的无残差（`CBP == 0` / SKIP）直通路径
```mips
8836bfcc: beqz a0, 0x8836c03c   ; a0 == 0（有残差）：轮询 Bank 0x0331 等待硬件 VLD 吐出残差
                                ; a0 != 0（无残差 / SKIP）：完全跳过 Bank 0x03xx！
8836bfe8: avc_wr 0x0481, s2     ; 写入邻块 CBP/Intra 标志
8836bfec: li     s4, 1
8836bff0: avc_wr 0x04ff, s4     ; 直接启动 Bank 0x04xx 硬件重建（运动补偿 + 去块滤波 + 写回内存）！
```
这意味着 **Bank `0x04xx`（硬件运动补偿 + 去块滤波引擎）并不强制依赖 Bank `0x03xx`（硬件 VLD）**！只要以无残差模式（`CBP == 0`）直接向 Bank `0x04xx` 写入运动向量、参考帧地址、QP 和 `bS`，再写 `0x04ff = 1`，就能独立调用专用硅片做计算。

### 4.2 Bank `0x04xx` 已逆出的核心寄存器语义

| 寄存器 | 来源函数 | 语义与位域 |
| :--- | :--- | :--- |
| **`0x0400`** | `0x8836913c` / `0x88367150` | **读**：bit 0 = 空闲/就绪标志；**写**：`(pic_height_in_mbs << 8) \| pic_width_in_mbs` |
| **`0x0401`** | `0x88369140` | Slice/PPS 级参数（`chroma_qp_index_offset` 等） |
| **`0x0402`** | `0x88369170` | 去块滤波参数：`((beta_offset_div2 & 0xf) << 8) \| ((alpha_c0_offset_div2 & 0xf) << 3) \| (disable_deblocking_filter_idc & 0x3)` |
| **`0x0403..0x0406`** | `0x88367170` | 帧缓冲基址参数（由 `0x8836ed20` / `0x8836ed40` 返回） |
| **`0x0413..0x041a`** | `0x88367184` | 8 个输出/参考平面指针（每组 4 个） |
| **`0x0430`** | `0x8836e2a4` | 当前宏块坐标 `(mb_y << 8) \| mb_x` |
| **`0x0432`** | `0x8836e2a8` | 当前宏块类型 `mb_type` |
| **`0x0433`** | `0x8836e29c` | 5 个 6-bit QP 打包：`QP_curr[5:0]`, `QP_left[11:6]`, `QP_left_bot[17:12]`, `QP_top[23:18]`, `QP_top_right[29:24]` |
| **`0x0434`** | `0x8836e2ac` | Slice / 去块控制标志 |
| **`0x0436`, `0x0437`** | `0x8836df50` | 水平/垂直去块边界强度 `bS`（由 Bank `0x0580..0x058f` 硬件算完后交给 ME MIPS 写入） |
| **`0x0440`, `0x0441`, `0x0450`** | `0x8836cf4c` | 8×8 子宏块划分模式 / L0-L1 方向标志 |
| **`0x0442..0x0478`（偶）** | `0x8836cd5c` | 16 个 4×4 块的 **L0 运动向量**（由 ME MIPS 逐个写入！） |
| **`0x0443..0x0479`（奇）** | `0x8836ce70` | 16 个 4×4 块的 **L1 运动向量**（由 ME MIPS 逐个写入！） |
| **`0x044a..0x047c`** | `0x8836936c`, `0x8836d0b0` | 4 个 8×8 分区的参考帧索引 / 加权预测权重（默认 `0x0101`） |
| **`0x0480`, `0x0481`, `0x0482`** | `0x8836e2a0`, `0x8836bfe8`, `0x8836ceec` | 邻块可用性（A/B/C/D）与无残差/CBP 标志 |
| **`0x04ff`** | `0x8836bff0` | 写 `1` **启动当前宏块硬件重建（MC + 去块 + 写回）** |

### 4.3 对 High Profile 软解的两大直接用法
1. **硬件运动补偿（MC）加速（提升帧率）**：对任意 High Profile 帧间宏块（哪怕有 8×8 残差！），把 FFmpeg 解出的 MV 和参考帧地址写入 `0x0442..0x0479`、`0x0402 = 1`（关去块）、无残差触发 `0x04ff = 1`，让专用 ASIC 跑完 **6-tap Luma + Chroma 亚像素插值**，软解只需叠加 8×8 / 4×4 IDCT 残差！
2. **硬件去块滤波（Deblocking）加速（白嫖满画质）**：High Profile 整帧重建完后，把重建帧作为参考帧、`MV = (0,0)`、`0x0402 = 0`（开去块）、填入每宏块 QP (`0x0433`) 和 `bS` (`0x0436/0x0437`)，触发 `0x04ff = 1`，直接用硬件恢复目前被 `SKIP_LOOP_FILTER=48` 关掉的去块滤波！

### 4.4 建议的第一个真机实验（通过 PSPLink）
1. 在 ME 上打开 AVC 时钟（`0xbc100050 |= 0x80` + `0xbc100054/5c`），执行 `avc_rd(0x0002)` / `avc_rd(0x0400)` 验证自定义指令畅通；
2. 构造一块 64×64 测试参考图，**完全不碰 Bank `0x03xx`（VLD）**，向 Bank `0x04xx` 写入一个亚像素 MV 并触发 `0x04ff = 1`，读回输出像素并与软件 6-tap 插值逐字节比对；
3. 同理测试 `MV=(0,0)` + 强块效应阶梯图的硬件去块输出与耗时。


---

## 7. Sony `me_t2img.img` 官方 AVC 硬件全流程完整逆向（指令级实锤）

为了彻底消除真机试错，对 `me_t2img.img`（`0x88300000`）、`me_t2img.img.2`（`0x00340000`）与 `me_wrapper.prx` 进行了全量静态审计（覆盖全部 595 条 `avc_rd/avc_wr` 指令与全部 `0xbc00..0xbfff` 硬件 MMIO 访问）。

### 7.1 硬件 MMIO 全量审计（无任何隐藏寄存器）

- **Main CPU（`me_wrapper.prx` + `lowio.prx`）**：
  1. `sceSysconCtrlAvcPower(1)`（NID `0x9bc5e33b`）：开启 AVC 电源轨。
  2. `hw(0xbc100070) |= 0x04`（`me_wrapper.bin 0x13d4..0x13e4`）：开启 AVC 时钟门控。
  3. `hw(0xbc10004c) &= ~0x20`：释放 AVC 硬件复位。
- **Media Engine（`me_t2img.img` `cmd 0x002 @ 0x88300708`）**：
  1. `hw(0xbc100050) |= 0x80`（`0x8830196c`）：开启 ME AVC 总线时钟。
  2. `hw(0xbc100054) |= 0x02`（`0x88301a38`）：开启 ME AVC 单元使能。
  3. `hw(0xbc10005c)` bits `[1:0]`（`0x88301b14`）：AVC 时钟分频（`0` 为全速）。
  4. **重要确认**：整个 AVC 解码器（`0x88365500..0x88375000`）**零次访问** `0xbc..` / `0xbd..` / `0xbe..` / `0xbf..`（也**从不碰 `0xbcc000xx` VME 寄存器**）。

### 7.2 全部 6 个 ASIC 寄存器 Bank 清单（240 寄存器 / 595 条指令）

| Bank | 实际存在的寄存器 | 用途 |
|------|-----------------|------|
| `0x00xx` | `0x0000:WR`, `0x0002:RD` | 软复位（写 `1` 保持，写 `0` 释放）；已完工宏块坐标 `(mb_y << 8) | mb_x` |
| `0x01xx` | `0x0111:WR`, `0x0112:WR` | 主内存 4 MB 窗口基址 `(phys >> 22) << 16`；EDRAM 模式（`0`=2 MB，`5`=4 MB） |
| `0x02xx` | `0x0200:RD/WR`, `0x0201..0x0203:WR` | 码流 DMA 引擎（主内存经 `avc_addr()` 变换） |
| `0x03xx` | `0x0300..0x0371`（120 项） | 熵解码（CAVLC/CABAC）+ 残差反量化/IDCT（内部硬件 FIFO 直连 Bank `0x04xx`） |
| `0x04xx` | `0x0400..0x0406`, `0x0413..0x041a`, `0x0430..0x0482`, `0x04ff`（81 项） | 运动补偿（MC）+ 残差重建 + 去块滤波 + EDRAM 帧缓冲写回 |
| `0x05xx` | `0x0500..0x0551`, `0x0580..0x058f`（135 项） | MV 预测器 + 去块强度 `bS` 硬件计算器 |

### 7.3 Bank `0x04xx` 帧缓冲与行缓冲布局（ME EDRAM，16 字节为单位）

从 `me_t2img.img`（`0x88366070..0x883660b0`、`0x88366aec..0x88366b38`、`0x88367114`）及 `me_t2img.img.2 @ 0x003ce774` 静态池表实锤：

- **所有 Bank `0x04xx` 缓冲区地址均位于 ME EDRAM（ME KSEG1 未缓存视图 `0xa0000000..0xa01fffff`），单位为 16 字节（不是主内存 `0x0004xxxx` swizzle 地址）**：
  - `0x0413..0x0416` = `0x000, 0x100, 0x200, 0x300`：EDRAM 开头 16 KB 的 **4 条 4 KB 内部行缓冲**。
  - `0x0403` / `0x0404`：**Pool 2（Luma DPB）基址 + 每帧槽位步长（stride）**（Sony 默认 `0x0400` / `0x2b40`，1024 字节对齐）。
  - `0x0405` / `0x0406`：**Pool 3（Chroma DPB）基址 + 每帧槽位步长（stride）**（Sony 默认 `0x15e00` / `0x15c0`，1024 字节对齐）。
  - `0x0417` / `0x0418`：当前帧输出槽位（`base + out_slot * stride`）；`0x0419` / `0x041a`：底场（逐行写 `0`）。
- **`0x0112`（EDRAM 模式，`0x88366154` + `0x883009a4`）**：
  - `2 MB EDRAM`（`s0 = 0`）→ 写 **`0x0112 = 0`**；
  - `4 MB EDRAM`（`s0 = 3`，PSP-2000/3000）→ 写 **`0x0112 = 5`**。

### 7.4 单宏块精确硬件握手协议（`0x8836b2a4` / `0x8836b520` / `0x8836bf5c` / `0x8836c4e0`）

Sony 原版对每个宏块（包括 `P_SKIP`）严格执行三段握手：

1. **Bank `0x03xx` 宏块头 VLD（`0x032f`）**：
   - 轮询 `avc_rd(0x0300) & 1` → 写 `avc_wr(0x032f, 1)`（CAVLC）或 `0`（CABAC）→ 轮询 `avc_rd(0x0301) & 1` → 读 `avc_rd(0x0302)` → **必须执行 `avc_rd(0x032f)`（`0x8836c6dc`）出队释放 VLD 单元**（`P_SKIP` 路径同样执行）。
2. **Bank `0x03xx` 残差 / IDCT 单元（`0x033f`）**：
   - **即使对 `P_SKIP` 宏块**，Sony 在 `0x8836b520` 仍调用 `0x8836c470(1)`：轮询 `avc_rd(0x0330) & 1` → 写 `0x0332=0, 0x0333=0, 0x033f=0`，向内部 `0x03xx → 0x04xx` 残差 FIFO 推送一个“零残差包”。
   - 非 SKIP 宏块在踢 `0x04ff=1` 前由 `0x8836c03c..0x8836c07c` 轮询 `avc_rd(0x0331) & 1` 并读取 `0x0332, 0x0333, 0x0336..0x0339` 和 **`avc_rd(0x033f)`** 出队释放。
3. **Bank `0x04xx` 运动补偿与重建（`0x04ff`）**：
   - 轮询 `avc_rd(0x0400) & 1`（`0x8836e184`）→ 写 `0x0430..0x0482`（含 `0x0430 = (top<<23)|(left<<22)|(y<<8)|x`、`0x0431 = 1(P_SKIP) / 0(P_16x16)`、`0x0441 = 0x55`、`0x044a..0x047c = 0x0101`）→ 写 **`avc_wr(0x04ff, 1)`** 启动。
   - 整帧末尾轮询 `avc_rd(0x0002)`（`0x88369518`）直到 `(mb_y * pic_width_mbs + mb_x + 1) == total_mbs`。

### 7.5 真机探针 v12 与 Sony 原版逐项差异表

| # | 项目 | Sony `me_t2img.img` 原版 | 探针 v12 的缺陷 |
|---|------|--------------------------|----------------|
| 1 | `0x032f` 出队 | `0x8836c6dc` 必做 `avc_rd(0x032f)` | **遗漏** → 导致 Bank `0x03xx` 在 MB 0 后卡死（实测 `r0300=0`） |
| 2 | `0x033f` 出队 | `0x8836c07c` 读取 `0x0332..0x033f` | **遗漏** → 残差单元阻塞，饿死 Bank `0x04xx` |
| 3 | `0x0112` 模式 | `0`（2 MB）或 `5`（4 MB） | 误写为 `4` |
| 4 | VME MMIO | 从不访问 `0xbcc000xx` | 多余写入了 `0xbcc00070/30/40` |
| 5 | `0x0400` 轮询时机 | 写 `0x0430..0x04ff` 之前轮询 | 写 `0x04ff` 之后才轮询 |


### 7.6 v14 / v15 真机实测进展（CAVLC 残差引擎 `0x033e/0x034f` 已打通）

- **v14 实测暴露的问题**：`mb0: p300=0 p31=2 p330=0 p331=10000`——`0x0331 & 1` 超时。回查 `me_t2img.img 0x8836b2dc` → `0x8836b778..0x8836b8c4` 实锤：
  - `0x0330..0x033f` 是 **CABAC** 残差引擎；
  - `0x033e`（就绪）+ `0x0340..0x0342` + **`0x034f`**（启动）才是 **CAVLC** 残差引擎！
- **v15 真机实测（18→18 线程干净退出）**：
  - `mb0: p300=0 p31=0 p330=0 p331=0 r0302=00000001`——Bank `0x03xx` 全部 4 个阶段均已 **0 轮询瞬间通过**。
  - 剩余阻塞：`end: p400_total=120004 r0002=00000000 ch_y=0`（Bank `0x04xx` 仍未完成 MB 0）。


### 7.7 v16–v20 真机实测与进一步静态逆向结论

1. **`me_wrapper.bin`（`0x8c..0xbc`）与 `me-lib.h` 的冲突**：
   - `me_wrapper.bin` ME 启动桩明确启用 `0xbcc00010=1` 复位后写 `0xbcc00070=1, 0xbcc00030=8, 0xbcc00040=2`；
   - 而 `psp-media-engine-custom-core` 的 `meLibAVCSetTransferConfig()` 默认写 `0xbcc00070=0, 0xbcc00020=0xffffffff`，显式关闭了该通路，必须在 ME worker 中重新复位并打开。
2. **Bank `0x02xx` 码流 DMA + Bank `0x03xx` NAL/VLD/残差引擎已 100% 真机验证通过（v18–v20）**：
   - 构造 `00 00 01 41 FF FF ...` 码流，经 `0x0111` + `avc_addr()` 送入 `0x0200..0x0203`；
   - 启动 `0x0350 = 0`（NAL 起始码扫描，`0x88367474`）→ **1 次轮询**返回 `0x0371 = 0x41`（证实主内存 DMA 读取完全正常）；
   - 切入 `0x0350 = 3`（CAVLC）并执行 `0x032f = 1` + `0x034f = 0` → **0–2 次轮询**完成 MB 0 解码，返回 `r302 = 0`（非 skip）、`r303 = 0`（`P_16x16`）、`r336 = 0`、`r337 = 0`（零错误）。
3. **双 Bank EDRAM 交错映射（`0x88366fb0`）**：
   - `0x88366d7c..0x88366e68` 调用 `0x88366fb0(ctx, slot_addr, bank)`（`bank = 0/1`）生成偶数/奇数两路 Y/C 地址，偏移表 `0x003c6a30 = {19, 20, 20, 21}`（对应 2 MB EDRAM 下 `bank 1 = +512 KB`，4 MB EDRAM 下 `bank 1 = +2 MB`）。
4. **当前唯一剩余阻塞点**：
   - 即便对无需参考帧的独立 `I_16x16`（`0x0431 = 2`, `CBP = 0`），Bank `0x04xx` 仍在接收 3 个宏块入 FIFO 后阻塞在 MB 0（`p400 = 60004`, `r0002 = 0`, `ch_y = 0`）。
   - 下一步待排查的唯一方向：对比 `customCoreStart` 与官方 `sceMeBootStart`/`sceVideocodecGetEDRAM` 在 `0xbc10004c..0xbc100078`（特别是 AW/EDRAM 相关复位与时钟门控位）上的差异。

## 8. Live hardware results (2026-12-16 evening, PSP-3000, 6.61 ARK-5)

### 8.1 Official decode reference (works)
- `run_mpeg.prx` (sceMpeg flow copied from MIST `samples/h264-mist`): 30 AUs of a 480×272 Main
  sample → 28 pictures, all 130560 pixels written, clean exit (18→18 threads).
- `sceMpegAvcDecodeStop` hangs in this flow; the sample never calls it — removed.
- **Rule learned:** one ME experiment per boot. After any AVC session, an ME restart (MIST refresh or
  custom core) makes the next `sceMpegCreate`/`sceVideocodecInit` return `0x80628002`
  (SC-side me_wrapper "already initialised" bit). Custom core followed by MIST → DMA timeout + hang.

### 8.2 MIST + live ME dump (works)
- `run_mist.prx`: MIST inject (upstream refresh, DMACPLUS wait bounded) → official decode → ME task
  dumps SC/BCC/AVC regs + ME RAM. Post-decode Bank `0x04xx` config regs read back **0** (write-only or
  cleared) → static dumps cannot reveal the MC protocol. Live values: `0xbcc00000=0x01612223`,
  `0xbcc00020=0x1388`, AVC `0x0000=0x49200000`, `0x0503..0507=0x1ff30010`.

### 8.3 Sony AVC write tracer (works for IDR)
- `run_trace.prx`: patches 220 safe `avc_wr` sites (373/399 writes) in `me_t2img` code at
  `0x88300000` with `j` trampolines that log `(reg,value)` to an uncached main-RAM ring, then execute
  the original instructions. Ring is recovered with `peekw` + `savemem` even when the ME later hangs.
- Captured complete IDR frames (CABAC: 28,286 writes; CAVLC: 9,198 writes; 510 MBs each).
  The ME hangs right after the traced IDR frame (cause not yet isolated; P-frame not yet captured).

### 8.4 Sony per-frame setup (480×272, from trace)
```
0403=0400 0404=1000 0405=6400 0406=0800 0413..0416=0000/0100/0200/0300
0417=0400 0418=1400 0419=6400 041a=6c00 0430..0438=0
0400=111e (h_mbs<<8|w_mbs) 0401=001e0000 (w_mbs<<16) 0402=0
0550/0551 x8 = ffffffff/ffffffff x2, ffffffff/0 x2, 0/0 x4 ; 0501=2 0500=0
0350=2 0304=0 0305=0 0300=0 0301=2202(CABAC) 0303=0 043f=3 0440..047c (0x101 at x4a-x4c)
```

### 8.5 Sony per-MB protocol (poll = wait bit0, 4096 tries)
```
[03 for MB n+1] poll 0300 → 0304..0318 (CABAC) | 0304,0305,0341,0342,0340,034f (CAVLC) ; 16×0326 ; 032f=0
[04 for MB n]   poll 0400 → 0433 0480 0430=(flags<<16|y<<8|x) 0432 0434 [0580..0585] 0436 0437
                poll 0500 → 054f=1 ; 0431=mb_type
                poll 0331 → read 0332 0333 0336 0337 [0338 0339] 033f → 0481=f(0333) ; 04ff=1
                poll 0330 → 0330..0333 [0334..0337] 033f=0     (CABAC path)
flags: top=0x11 bottom=0x22 left=0x04 right=0x08
```
### 8.6 Bare-metal replica result
- With this protocol, Bank `0x04xx` accepts MB0 and then waits at the `0x0500` poll for MB1;
  `0x0331` never becomes ready without a real entropy-decoded MB. **Conclusion so far: the
  04/05 (MC/deblock) pipeline is driven per-MB by Bank 0x03xx entropy output** — standalone MVs alone
  do not advance it. Next: capture the P-frame trace to see how inter MBs/MVs are fed.

## 9. BREAKTHROUGH: Standalone Hardware Motion Compensation Unlocked & Benchmarked (PSP-3000, 6.61 ARK-5)

### 9.1 The Missing Hardware Switch
Comparing `run_mist.prx` (live Sony official decode) against bare-metal `avc_probe.prx` pinpointed the exact missing hardware configuration:
- **`0xbc10005c` bits 0..1 = `2`** (`0x00000002`, AVC clock select — was `0` in all earlier probes!)
- **`0xbc100050 |= 0x90`** (`0x0000009f` during decode)
- **`0xbc100054 |= 0x02`** (`0x00000002` during decode)
- **`0xbcc00020 = 0x1388`**, `0xbcc00030 = 8`, `0xbcc00040 = 2`, `0xbcc00070 = 1`
- **`0x044a..0x044c` / `0x045a..0x047c` = `0x0101`** (weighted-prediction unit weight; writing `0x0000` multiplies every predicted pixel by 0!)

### 9.2 Standalone Bank `0x04xx` Proof (NO Bank `0x03xx`, NO Bank `0x05xx`)
With those clocks enabled, **Bank `0x04xx` runs completely standalone for Inter Motion Compensation** (`0x0431 = 0`, `0x0481 = 0`, `0x043f = 3`, `0x0440 = 0`, `0x0441 = 0x55`, `0x0442..0x0479 = (mvy << 16) | (mvx & 0xffff)` in quarter-pel units):
- Zero Bank `0x03xx` entropy bitstream required.
- Zero Bank `0x05xx` MV predictor required.
- Hardware natively processes **640×360 (40×23 = 920 MBs)** with `r0002 = 0x1627` (zero errors, 50/50 frames), bypassing Sony's 480×272 software limit.

### 9.3 Sub-Pixel MC Verification (`avc_mc_verify.prx`, PSP-3000)
| Case | `0x0442` (`mvy<<16 \| mvx`) | Meaning | Observed Output (`r0` / `r1` tail) | Verification |
|---|---|---|---|---|
| `v0` | `0x00000000` | `(0, 0)` | `00 00` / `00 00` | Exact full-pel copy |
| `v1` | `0x00000004` | `(+1.0, 0)` | `2e 75` (46, 117) / `3a 50` (58, 80) | Exact +1 X shift |
| `v3` | `0x00000002` | `(+0.5, 0)` | `17 3b` (23, 59) / `1d 28` (29, 40) | Exact half-pel interpolation (`46/2=23`, `117/2≈59`, `58/2=29`, `80/2=40`) |
| `v2` | `0x00040000` | `(0, +1.0)` | `55 55` (85) / `55 55` (85) | Exact +1 Y shift |
| `v4` | `0x00030001` | `(+0.25, +0.75)` | `40 .. 43 55` (64 = `round(0.75 * 85)`) | Exact quarter-pel 2D interpolation |

### 9.4 Real PSP-3000 Hardware Benchmarks (`avc_mc_verify.prx`, 50-frame average, worst-case qpel)
| Workload | 50-frame Total | Per-Frame Time | Status |
|---|---|---|---|
| **480×272 (30×17 = 510 MBs) full qpel MC** | `139,846 us` | **2.80 ms/frame** (~357 FPS) | **50/50 OK** |
| **640×360 (40×23 = 920 MBs) full qpel MC** | `249,652 us` | **4.99 ms/frame** (~200 FPS) | **50/50 OK** |
| **384 KB ME EDRAM → Main RAM CPU copy** | `183,465 us` | **3.67 ms/frame** (~3.3 ms for 345 KB) | **50/50 OK** |

### 9.5 Verdict for WiliMini Hybrid High Profile Decoder
- **Milestone 1 & Milestone 2: GO (Confirmed viable on real PSP-3000 hardware).**
- Bank `0x04xx` is **not** locked to Bank `0x03xx` Main Profile entropy, runs standalone at **2.80 ms/frame (480×272)** and **4.99 ms/frame (640×360)** even under worst-case quarter-pel MVs, and natively handles 640×360.
- Next (Milestone 3): Map exact 16-byte dual-bank EDRAM pixel packing (`0x88366fb0` / `0x003c6a30`), add DMACPLUS transfer + chroma verification, and integrate as an opt-in experimental High Profile hybrid MC backend in WiliMini.
