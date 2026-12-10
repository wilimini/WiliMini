<p align="center">
    <img src="assets/ICON0.svg" alt="WiliMini logo" height="128" width="128"/>
</p>
<h1 align="center">
WiliMini
</h1>
<p align="center">
  一个运行在 Sony PlayStation Portable（PSP）上的第三方
  <a href="https://www.bilibili.com">B站</a> 客户端
</p>
<p align="center">
  <b><a href="#特点">特点</a></b>
  |
  <b><a href="#安装">安装</a></b>
  |
  <b><a href="#文档">文档</a></b>
  |
  <b><a href="#开发">开发</a></b>
</p>

- - -

> 如果喜欢本项目，可以点个免费的 Start 🌟

[![GitHub release](https://img.shields.io/github/v/release/wilimini/WiliMini)](https://github.com/wilimini/WiliMini/releases)
[![GitHub license](https://img.shields.io/github/license/wilimini/WiliMini)](LICENSE)
![PSP](https://img.shields.io/badge/PlayStation-Portable-003791?style=flat&logo=PlayStation)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?style=flat&logo=cplusplus)

WiliMini 是一个面向 PSP 的原生 Bilibili 客户端。网络请求、界面渲染、视频下载、
音视频解码和显示都在 PSP 本机完成，不依赖外部串流设备。

项目以接近 wiliwili 的浏览体验为目标，并针对 PSP 的内存、带宽和 Media Engine
进行适配。

目前主要在 PSP-3000 + ARK-5 上验证。根据评论区反馈，也支持PSP-1000，PSP-2000，PSP-Go。

||PSP 1000|PSP 2000/PSP 3000/PSP Go|
|---|---|---|
|支持情况|支持|支持|
|色彩空间转换|GE|GE|
|堆大小|12MB|24MB|
|帧缓冲|2|2/4/6/8|



# 新闻

- 2026 年
  - [12/10] v3.11.1–v3.11.3 发布，修复电视输出初始化问题，优化动态图片加载与评论操作
  - [12/05] v3.11 发布，支持 PSP-2000 及以上机型以 720×480 全屏电视输出界面和视频
  - [12/05] v3.10 发布，优化封面缓存、字体预热与画面同步，提升界面响应
  - [12/04] v3.9.1–v3.9.4 发布，新增 Wi-Fi 自动校时、摇杆滚动调节进度、播放音量显示与表情符号字体支持，并修复在线更新重试问题
  - [12/03] v3.9 发布，支持视频合集浏览与详情页标签栏，修复拖动进度时画面闪烁
  - [12/03] v3.8 发布，移除硬编码安装路径并改用相对路径；更新操作改用 PSP FAT 跨目录快速重命名，优化目录创建与清理路径，更新耗时由 35.5 s 降至 2.9 s
  - [12/03] v3.7.1 发布，修复 2 页滑动窗口后台预加载与前后翻页时页面滚动回跳、焦点错位及双列网格去重后左右换列的问题
  - [12/02] v3.7 发布，新增 Apple HIG 与 Aero 主题并将默认主题设为 Material，支持设置项左右双向切换；更新动态布局，评论布局、进度条，在动画期间阻塞封面解码
  - [12/02] v3.6 发布，扩展机型（PSP-2000/3000/Go）新增倍速播放（0.5x–2.0x）；PSP-1000 精简版保留 Material Design 2 新 UI，裁剪番剧多条件筛选与倍速以降低内存占用
  - [12/02] v3.5 发布，新增番剧/影视分区标签与多条件索引筛选，新增 Material Design 2 主题（含 M2 动效），PSP-1000 播放限制为 360p
  - [12/01] v3.4 发布，播放叠加层与弹幕独立提升至 60 Hz
  - [12/01] v3.3 发布，Custom Core 播放期启用 PSP Partition 5（4 MB 易失内存）存放 ME 帧命令槽与 YUV420P 解码帧平面，显著降低主堆占用，缓解 PSP-1000 播放中途内存不足问题
  - [11/30] v3.2 发布，SC 寄存器常驻 Allegrex CABAC 汇编优化、VFPU 音频转换与零拷贝 DMA、ME 重建及 GE 直绘优化，大幅提升视频播放流畅度
  - [11/25] v3.1 发布，修复长视频流式下载断线后从当前偏移续传，减少播放中途报错
  - [11/25] v3.0 发布，全面切换至 SC + ME + GE 三核异步视频流水线，支持整帧 ME H.264 重建与 GE 5-Pass CLUT 硬件转色缩放
  - [11/24] v2.14 发布，支持超大番剧 JSON 响应落盘与流式拉取解析，修复长番剧列表内存不足问题
  - [11/16] v2.13 发布，休眠前自动停止视频播放并妥善处理休眠导致的 Wi-Fi 与字体 I/O 错误
  - [11/13] 按键提示更新图标，过滤视频详情中的合集数据，减少内存占用
  - [11/11] v2.12 发布，首页按 START 打开云端内容，修复磁贴主题方向键导航
  - [11/10] v2.11 发布，更新字幕获取接口与播放控制
  - [11/10] v2.10 发布，音乐播放器支持动态歌词，降低播放和字体索引的内存占用
  - [11/10] v2.9 发布，新增听视频模式，支持播放队列、歌词显示与音乐播放控制
  - [11/08] v2.8 发布，视频播放时防止屏幕自动休眠变暗；支持通过 PSPLink 的 `btn` 命令注入按键调试
  - [11/08] v2.7 发布，支持应用内在线检查与自动更新，支持 Codeberg/GitHub 双源、断点续传与掉电保护
  - [11/07] v2.6 发布，全面采用 GE 硬件加速绘制整个 UI，封面图片移至工作线程异步解码为 RGB565 纹理
  - [11/05] v2.5 发布，修复音频解码线程等待弹幕线程导致活锁的问题
  - [11/02] 支持连续点击 L/R 按键快进快退，添加中文输入法支持
  - [11/02] 为 PSP-1000 进一步降低内存占用，提供 Metro 和 磁贴 主题
  - [11/01] v2.2 发布，支持 RGB565 像素格式，帧缓存内存占用减半
  - [11/01] v2.1 发布，缓存TLS连接和DNS结果优化网络加载速度并改善日志系统
  - [10/31] v2.0 发布，引入纯 ME Custom Core 依赖，支持 PSP-1000
  - [10/30] v1.2 发布，支持进度条、暂停等功能，支持字幕和弹幕，支持清晰度调节，优化视频播放速度
  - [10/30] v1.1 发布，支持 X/O 切换
  - [10/29] v1.0 发布，支持开启 ME 模拟的 PPSSPP 模拟器
  - [10/28] v0.4 发布，支持 PSP Go 内置储存路径，优化 LR 肩键页面切换逻辑
  - [10/27] v0.1 发布，支持 PSP-3000


# 特点

WiliMini 让 PSP 也可以直接浏览 B站内容：

- **原生运行**：使用 PSP 网络连接，在设备本地渲染和解码
- **内容浏览**：推荐、热门、搜索、动态、用户空间、番剧、影视和收藏
- **视频播放**：支持 360p H.264/AAC DASH（PSP-2000+ 支持 480p/720p）；
- **TV 输出**：PSP-2000+ 支持 `720×480` 电视全屏输出，跟随 PSP 系统 `16:9 / 4:3` 与 `逐行 / 隔行` 设置。
- **播放体验**：进度控制、画质、弹幕、字幕、观看历史与播放进度
- **硬件加速渲染**：由 PSP 图形硬件引擎（GE）批处理绘制，动效流畅不卡顿
- **在线自动更新**：支持在 PSP 检查更新并一键自动升级，支持 GitHub 与 Codeberg 来源、断点续传与失败回滚
- **内置拼音输入法**：内置轻量全拼输入法，可便捷进行搜索和发表评论
- **PSP 优化**：使用 VFPU、DMA 和 Media Engine 优化性能
- **模拟器支持**：可以在启用 Media Engine 的 PPSSPP 中运行和验证
- **主题切换**：支持深色与浅色主题，支持经典、磁贴、 Metro 与 Material 等多种主页风格
- **语言选项**：设置页和按键提示支持简体中文与英文
- **全型号支持**：支持 PSP-1000, PSP-2000, PSP-3000, PSP Go

## 性能优化架构

视频播放采用 **SC + ME + GE 三核异步流水线**，将熵解码、像素重建与色彩转换/界面合成拆分到三个硬件单元并行执行：

```mermaid
flowchart LR
    A["网络下载与缓存"] --> B
    A --> C

    subgraph SC["主 CPU（SC + VFPU）"]
        direction TB
        B["解复用 &amp; H.264 熵解码<br/>CABAC / CAVLC"]
        C["AAC 解码<br/>与音频播放时钟"]
        Q["YUV420P 呈像队列<br/>按音频时钟同步"]
        B --> Q
    end

    subgraph ME["Media Engine（ME）"]
        direction TB
        E["整帧 H.264 重建<br/>帧内预测 / 6-tap MC / 整数 IDCT"]
    end

    subgraph GE["图形引擎（GE）"]
        direction TB
        G1["5-Pass CLUT<br/>YUV420P → RGBA8888 与缩放"]
        G2["弹幕 / 字幕 / OSD 叠加"]
        G1 --> G2
    end

    B -- "宏块命令环形队列" --> E
    E -- "就绪序号同步" --> Q
    C -- "音频时钟" --> Q
    C --> H["音频输出"]
    Q --> G1
    G2 --> I["显存 &amp; PSP 屏幕"]
```

- **主 CPU（SC + VFPU）**：负责网络流读取、解复用、AAC 音频解码与播放时钟，以及 H.264 熵解码（CABAC/CAVLC），通过 FFmpeg 钩子捕获紧凑的整帧宏块命令并写入环形队列；呈像线程按音频时钟从有界队列取出已就绪的 YUV420P 帧。
- **Media Engine（ME）**：常驻工作核异步消费命令队列，完成帧内预测、精确 6-tap 运动补偿（Allegrex SWAR）与整数 IDCT，将重建后的 YUV420P 平面写回按 64 字节 cache line 隔离的帧缓冲。
- **图形引擎（GE）**：通过 5-Pass CLUT 硬件管线将 YUV420P 直接转色并缩放到显存（RGBA8888），再叠加弹幕、字幕与控制栏后等待 VBlank 翻页显示。三核并行流水，避免主 CPU 阻塞在像素重建与软件转色上。

注意，目前视频播放默认跳过非参考帧，帧率在 15fps 左右。

## 界面截图


<table>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/home-recommended-light.jpg" alt="首页推荐（经典浅色）" width="480"><br>首页推荐（经典浅色）</td>
    <td align="center" width="50%"><img src="docs/screenshots/home-popular-light.jpg" alt="热门视频（经典浅色）" width="480"><br>热门视频（经典浅色）</td>
  </tr>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/search-results-light.jpg" alt="搜索结果" width="480"><br>搜索结果</td>
    <td align="center" width="50%"><img src="docs/screenshots/pgc-light.jpg" alt="番剧列表" width="480"><br>番剧列表</td>
  </tr>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/pgc-episodes-light.jpg" alt="番剧分集" width="480"><br>番剧分集</td>
    <td align="center" width="50%"><img src="docs/screenshots/search-pinyin-light.jpg" alt="内置拼音输入法" width="480"><br>内置拼音输入法</td>
  </tr>
</table>


<table>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/settings-light.jpg" alt="设置（浅色主题）" width="480"><br>设置（浅色主题）</td>
    <td align="center" width="50%"><img src="docs/screenshots/settings-dark.jpg" alt="设置（深色主题）" width="480"><br>设置（深色主题）</td>
  </tr>
</table>

Material Design 2 界面

<table>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/home-material-light.png" alt="Material 首页（浅色）" width="480"><br>Material 首页（浅色）</td>
    <td align="center" width="50%"><img src="docs/screenshots/home-material-dark.png" alt="Material 首页（深色）" width="480"><br>Material 首页（深色）</td>
  </tr>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/settings-material-light.png" alt="Material 设置（浅色）" width="480"><br>Material 设置（浅色）</td>
    <td align="center" width="50%"><img src="docs/screenshots/settings-material-dark.png" alt="Material 设置（深色）" width="480"><br>Material 设置（深色）</td>
  </tr>
</table>

磁贴与 Metro 界面

<table>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/home-tiles-dark.jpg" alt="磁贴主页" width="480"><br>磁贴主页</td>
    <td align="center" width="50%"><img src="docs/screenshots/home-metro-dark.jpg" alt="Metro 推荐列表" width="480"><br>Metro 推荐列表</td>
  </tr>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/account-metro-dark.jpg" alt="Metro 我的页面" width="480"><br>Metro 我的页面</td>
    <td align="center" width="50%"><img src="docs/screenshots/comments-metro-dark.jpg" alt="Metro 评论列表" width="480"><br>Metro 评论列表</td>
  </tr>
</table>

视频播放与弹幕

<table>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/playback-danmaku-settings.jpg" alt="视频播放与弹幕设置" width="480"><br>弹幕设置</td>
    <td align="center" width="50%"><img src="docs/screenshots/playback-danmaku.jpg" alt="视频播放与弹幕显示" width="480"><br>视频播放与弹幕显示</td>
  </tr>
</table>

# 安装

### PSP

1. 从 [GitHub Releases](https://github.com/wilimini/WiliMini/releases/latest) 下载
   `WiliMini-<版本号>.zip`。
2. 解压后，将完整的 `WiliMini/` 目录复制到记忆棒或 PSP Go 内置存储的
   `PSP/GAME/` 目录。
3. 从 PSP 游戏菜单启动 WiliMini。

最终路径应为：

```text
ms0:/PSP/GAME/WiliMini/EBOOT.PBP
```

PSP Go 也可以使用：

```text
ef0:/PSP/GAME/WiliMini/EBOOT.PBP
```

客户端会在启动时自动识别当前 `EBOOT.PBP` 所在目录并切换到相对路径运行，因此也支持 Game Categories 等分类插件目录（如 `ms0:/PSP/GAME/CAT_*/WiliMini/EBOOT.PBP`）或自定义文件夹名。

### 在线自动更新（OTA）

完成首次安装后，后续版本升级无需再次拔插记忆棒或连接电脑拷贝：

1. 在客户端进入 **设置** → **检查更新**。
2. 客户端将自动获取最新版本信息。可根据网络状况在 **Codeberg**（推荐国内直连）与 **GitHub** 之间自由选择更新源。
3. 确认后自动进行断点续传下载并校验 SHA-256。
4. 下载完成后提示退出客户端，下次启动时加载器会自动替换安装。

### 从源码构建

构建完成后，将整个 `dist/PSP/GAME/WiliMini/` 目录复制到目标设备的
`PSP/GAME/` 目录。必须启动 `EBOOT.PBP`，不要直接加载客户端 PRX；
加载器会初始化网络模块和 Media Engine bridge。

### PPSSPP

PPSSPP 运行需要支持 Media Engine 执行，并启用 `EmulateMediaEngine`。
使用原生 ME 播放路径时，还需要准备对应机型的 PSP `flash0` 固件目录。
具体配置请参考 [PPSSPP 播放后端](docs/ppsspp-player.md)。

# 文档

- [播放器说明](decoder/README.md)：播放器 API、音视频格式和 Media Engine 生命周期
- [播放控制与弹幕](docs/playback-controls.md)：快捷键、画质菜单、跳转和叠加绘制
- [原生电视输出（TV-Out）](docs/tv-out.md)：PSP-2000/3000/Go 原生 720×480 输出、系统显示比例跟随与显存布局
- [客户端服务说明](docs/client-services.md)：网络服务和客户端模块
- [界面渲染](docs/ui-rendering.md)：全部由 GE 绘制的精灵批处理、字形图集和页面转场
- [内置拼音输入法](docs/pinyin-ime.md)：独立全拼输入引擎、词库与 UI 交互
- [自动更新与镜像机制](docs/auto-update.md)：OTA 流程、掉电安全原子替换与 Codeberg 同步
- [Custom Core 执行后端](docs/custom-core-backend.md)：适用于全机型（含 PSP-1000）的轻量 ME 执行路径
- [界面文案目录](docs/localization.md)：静态语言表和生成方式
- [PPSSPP 播放后端](docs/ppsspp-player.md)：模拟器构建、固件和播放测试
- [调试指南](docs/debug.md)：PSPLink、USBHostFS 和真机实验流程
- [PSP SELECT 网络问题分析](docs/PSP-SELECT-NETWORK-BUG.md)
- [PSP 解码优化记录](docs/psp-decode-optimization-journey.md)
- [开发与验证工具](tools/README.md)
- [Media Engine 实验](experiments/me/)

# 功能状态

| 模块 | 状态 |
| --- | --- |
| PSP 客户端构建与打包 | 可用 |
| 推荐、热门和搜索 | 已接入 |
| 视频详情、UP 主信息和评论 | 已接入 |
| 番剧、影视和分集列表 | 已接入 |
| 收藏夹、稍后观看和观看历史 | 已接入 |
| 登录和扫码会话 | 已接入 |
| DASH 播放 | 已接入 |
| 音频播放 | 已接入 |
| 直播播放 | 暂不支持 |
| 续播和退出恢复 | 部分完成 |
| Media Engine 加速 | 实验性 |
| GE 硬件加速 UI 渲染 | 已接入 |
| 内置拼音输入法 | 已接入 |
| 在线自动更新（OTA） | 已接入 |

当前主要针对 360p H.264/AAC 内容进行验证。复杂画面可能出现跳帧。

# 操作说明

| 按键 | 操作 |
| --- | --- |
| 方向键 | 移动焦点、滚动列表 |
| × / ○ | 确认与返回（默认 × 确认，可在设置中切换） |
| △ | 刷新当前列表 |
| □ | 打开搜索；在详情页切换稍后观看 |
| L / R | 切换主标签页；在详情页打开评论 |
| SELECT | 重新打开 PSP Wi-Fi 设置 |
| START | 首页打开云端内容（我的 / 云端内容）；其他页面同 × 确认 |

播放时 START 暂停/继续，L/R 跳转 10 秒，左右细调并预览进度，模拟摇杆推边顺/逆时针旋转搓盘快进/快退（支持按转速与视频总长缩放），△ 选择弹幕、字幕与画质入口，□ 切换弹幕；机身音量/静音键触发顶部音量条显示。
详见 [播放控制与弹幕](docs/playback-controls.md)。

设置 → 首页样式 有三种选择（保存为 `settings.json` 的 `home_style`）：

- **经典**：原有的侧边栏首页。
- **磁贴**：磁贴主页（推荐、热门、搜索、发现、动态、消息、我的、设置），子页面使用封面磁贴网格、磁贴式视频详情和强调色选中行。
- **Metro**：与网页设计一致的外观，带状态栏、大号标题、线条图标、枢轴行和带小封面的列表行，选中行为强调色底纹加下划线。

磁贴主页中方向键移动焦点环，确认键进入，返回键从各标签页回到磁贴。磁贴带有翻入、实时磁贴翻面、平滑滚动和启动翻出动画，换页时子页面翻入。

评论页和回复页：↑↓ 在评论间移动，首次按确认键原地展开所选评论（长评论在展开后继续 ↑↓ 滚动），再次按确认键进入回复列表，返回键先收起已展开评论、再按返回上一页，△ 打开操作菜单（回复、点赞、回复列表、更多），□ 发表评论，移到最后一条会自动加载下一页。

搜索页面和评论输入使用屏幕键盘输入文字。PSP 系统键盘只在系统语言为中文时提供中文输入，
因此客户端内置了拼音输入法（设置 → 输入法：内置拼音（默认）/ 系统键盘），
详见 [docs/pinyin-ime.md](docs/pinyin-ime.md)。视频详情页支持评论、收藏、
稍后观看和播放进度操作。

# 开发

## 环境准备

需要安装 PSPSDK 和对应的 PSP 工具链，并设置 `PSPDEV`：

```sh
export PSPDEV=/path/to/pspdev
export PATH="$PSPDEV/bin:$PATH"
```

首次克隆时初始化 Git submodule：

```sh
git clone --recurse-submodules https://github.com/wilimini/WiliMini.git
cd WiliMini
```

已有工作区可以运行：

```sh
git submodule update --init --recursive
```

## 构建依赖和客户端

从仓库根目录使用 Makefile。首次构建需要联网下载固定版本的 FFmpeg 和
libcurl 源码包，构建过程会校验 SHA-256 并自动应用 PSP 补丁。

```sh
make dependencies
make build
make package
```

常用目标：

```sh
make curl          # 只构建 PSP curl
make ffmpeg        # 只构建 PSP FFmpeg
make me            # 构建客户端和 Media Engine 组件
make assets        # 生成字体等资源
```

可以通过 `BUILD_DIR`、`BUILD_TYPE`、`PARALLEL` 和 `CMAKE_ARGS` 调整构建：

```sh
BUILD_TYPE=Release PARALLEL=4 make package
```

默认产物位于：

```text
dist/PSP/GAME/WiliMini/
```

支持两个 ME 执行后端
- Custom Core （默认，PSP-1000可用）
- MIST（PSP-2000以上可用）

详见[播放器说明](decoder/README.md#custom-core-执行后端实验性)。

也可以直接使用 CMake：

```sh
psp-cmake -S . -B build/client
cmake --build build/client --target package --parallel 4
```

如果依赖安装在其他目录，可传入 `PSP_FFMPEG_PREFIX` 和 `PSP_CURL_PREFIX`。

## PPSSPP 回放与主机检查

构建 Headless PPSSPP 并运行客户端：

```sh
sh tools/ppsspp/build-ppsspp-headless.sh
sh tools/ppsspp/run-client-headless.sh
```

内存配置和清理路径的主机检查：

```sh
sh tools/test-memory-profiles.sh
```

PPSSPP 回放可以验证 UI、下载和播放器路径，但不能替代真实 PSP Media Engine
播放验证，也不能据此推断 PSP-1000 或其他固件版本的兼容性。

## PSPLink 真机调试

详细实验要求见 [调试指南](docs/debug.md)。每次变更后先生成完整安装包：

```sh
make package
usbhostfs_pc -vv -b 11000 "$PWD"
```

另开终端连接 PSPLink：

```sh
pspsh -p 11000
```

在 `pspsh` 中使用加载器启动：

```text
cd host0:/
./build/client/loader/bootstrap.prx
```

测试前应复制完整的 `dist/PSP/GAME/WiliMini/` 目录到设备。正常退出客户端后，
再次检查线程是否全部结束；不要把 PSPLink 查询超时直接当作设备崩溃。

# 项目结构

```text
client/       Bilibili 客户端、UI、网络服务和播放控制
decoder/      FFmpeg 播放器、音频、VFPU 和 Media Engine 路径
cmake/        依赖、客户端和打包配置
platform/     PSP 平台集成
scripts/      资源生成和构建清单脚本
tools/        PPSSPP 回放、PSP 辅助工具和主机测试
third_party/  固定版本的第三方依赖
docs/         设计文档、故障分析和研究记录
experiments/  独立实验及其复现资料
results/      PPSSPP、真机和性能实验结果
```

# 反馈问题前

1. 确认 PSP 系统时间和网络设置正确。
2. 确认使用的是完整的 `WiliMini/` 安装目录，而不是源码。
3. 先搜索已有的 [Issues](https://github.com/wilimini/WiliMini/issues) 和讨论。
4. 尽量提供完整复现步骤、设备型号、固件/自制系统版本、日志和截图。
5. 如果是 PPSSPP 问题，请同时提供模拟器版本、机型配置和 Media Engine 设置。

# 贡献

欢迎提交 Issue、改进文档和 Pull Request。

提交代码前请：

- 先确认改动对应的功能或问题，并说明测试环境；
- 保持 PSP 特定代码、平台无关服务逻辑和实验性调优相互隔离；
- 不提交账号 Cookie、扫码登录会话、令牌或私人设备日志；
- 使用 `make package` 验证构建，并在可能时补充 PPSSPP 或真机验证结果。

如果要改进播放器、Media Engine、VFPU 或 DMA 路径，请先阅读
[播放器说明](decoder/README.md) 和相关实验文档，特别注意缓冲区所有权、
缓存一致性、线程退出和固件差异。

# 许可证

WiliMini 采用 GNU General Public License v3 协议开源。第三方依赖及其许可证
见安装包中的 `licenses/` 目录和 [致谢](#致谢)。

# 致谢

感谢以下项目及其贡献者：

| 项目 | 使用内容 | 许可证 |
| --- | --- | --- |
| [FFmpeg](https://ffmpeg.org/) | 音视频解码与容器解析 | LGPL-2.1-or-later |
| [curl](https://curl.se/) | PSP 网络请求 | curl license（MIT-like） |
| [PSP Media Engine MIST](https://github.com/mcidclan/psp-media-engine-mist) | Media Engine 集成 | MIT |
| [PSP Media Engine Custom Core](https://github.com/mcidclan/psp-media-engine-custom-core) | Media Engine core mapper 与辅助库 | MIT |
| [wiliwili](https://github.com/xfangfang/wiliwili) | Bilibili API/result 代码及界面资源 | GPL-3.0-only |
| [WenQuanYi Micro Hei](https://sourceforge.net/projects/wqy/) | 客户端正文与标题字体 | Apache-2.0 |
| [Source Han Sans](https://github.com/adobe-fonts/source-han-sans) | 音乐播放器歌词字体（Heavy 字重） | OFL-1.1 |
| [rime-ice](https://github.com/iDvel/rime-ice) | 拼音输入法词库 | GPL-3.0-only |
| [nlohmann/json](https://github.com/nlohmann/json) | JSON 解析 | MIT |
| [QR Code generator](https://github.com/nayuki/QR-Code-generator/tree/v1.8.0/c) | 登录二维码生成 | MIT |
| [PSPSDK](https://github.com/pspdev/pspsdk) | PSP SDK 兼容代码 | BSD-3-Clause |
