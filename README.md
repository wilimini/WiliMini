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
  <a href="https://github.com/wilimini/WiliMini/releases"><img src="https://img.shields.io/github/v/release/wilimini/WiliMini" alt="GitHub release"/></a>
  <a href="LICENSE"><img src="https://img.shields.io/github/license/wilimini/WiliMini" alt="GitHub license"/></a>
  <img src="https://img.shields.io/badge/PlayStation-Portable-003791?style=flat&amp;logo=PlayStation" alt="PSP"/>
  <img src="https://img.shields.io/badge/C%2B%2B-17-00599C?style=flat&amp;logo=cplusplus" alt="C++17"/>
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

> 如果喜欢本项目，可以点个免费的 Star 🌟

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
  - [12/10] v3.11.1–v3.11.3 发布，修复电视输出无法正常启动和动态图片无法加载的问题，并调整评论展开方式
  - [12/05] v3.11 发布，新增实验性电视输出，PSP-2000、PSP-3000 和 PSP Go 可将界面及视频画面输出到电视（720×480）；画面比例和扫描模式遵循 PSP 系统设置
  - [12/05] v3.10 发布，优化封面缓存和字体加载，并调整画面刷新方式，提升界面响应速度
  - [12/04] v3.9.1–v3.9.4 发布，新增 Wi-Fi 自动校时和摇杆调节播放进度功能；播放界面增加时间、电量和音量显示，并支持 Emoji；修复在线更新时文件校验失败后无法重试的问题
  - [12/03] v3.9 发布，新增合集视频列表和详情页标签导航，修复拖动进度时画面闪烁
  - [12/03] v3.8 发布，改用相对路径查找安装目录，优化在线更新的文件替换和目录清理；在线更新耗时从 35.5 秒缩短至 2.9 秒
  - [12/03] v3.7.1 发布，修复翻页后页面滚动位置回跳、焦点错位，以及双列列表方向键切换异常的问题
  - [12/02] v3.7 发布，新增苹果风格和 Aero 主题，默认主题改为 Material；支持用左右键切换设置项，并改进页面布局、评论区和进度条显示
  - [12/02] v3.6 发布，PSP-2000/3000/Go 支持 0.5 至 2 倍速播放；PSP-1000 版保留新版界面，并移除部分番剧筛选选项和倍速播放以节省内存
  - [12/02] v3.5 发布，番剧和影视页面新增分类标签与条件筛选，并加入 Material Design 2 主题及动画；PSP-1000 版最高支持 360p 播放
  - [12/01] v3.4 发布，播放控制栏和弹幕刷新率提升至每秒 60 帧
  - [12/01] v3.3 发布，利用 PSP 的临时内存存放视频解码数据，降低主内存占用，缓解 PSP-1000 播放时内存不足的问题
  - [11/30] v3.2 发布，优化 H.264 解码、音频处理和画面绘制，提升视频播放流畅度
  - [11/25] v3.1 发布，修复长视频下载中断后无法继续下载的问题，减少播放中途报错
  - [11/25] v3.0 发布，视频改由主处理器、媒体引擎和图形引擎分工处理；媒体引擎重建 H.264 画面，图形引擎负责色彩转换和缩放
  - [11/24] v2.14 发布，改进大型番剧列表的读取方式，减少内存占用并避免长列表加载失败
  - [11/16] v2.13 发布，进入休眠前自动停止视频播放，并处理唤醒后 Wi-Fi 连接和字体文件读取异常的问题
  - [11/13] 更新按键提示图标，移除视频详情中多余的合集信息以减少内存占用
  - [11/11] v2.12 发布，首页按 START 打开云端内容，修复磁贴主题下方向键导航问题
  - [11/10] v2.11 发布，更新字幕获取方式和播放控制
  - [11/10] v2.10 发布，音乐播放器支持动态歌词，并降低音乐播放和字体查询的内存占用
  - [11/10] v2.9 发布，新增听视频模式，支持播放队列、歌词和音乐播放控制
  - [11/08] v2.8 发布，播放视频时防止屏幕自动变暗；支持通过 PSPLink 的 `btn` 命令调试按键
  - [11/08] v2.7 发布，支持在应用内检查和安装更新，可从 GitHub 或 Codeberg 下载；下载支持断点续传，并增加断电保护
  - [11/07] v2.6 发布，使用 PSP 图形引擎加速界面绘制，并将封面图片改为后台解码，减少等待
  - [11/05] v2.5 发布，修复音频和弹幕处理互相等待、导致播放卡住的问题
  - [11/02] 支持连续点击 L/R 按键快进快退，添加中文输入法支持
  - [11/02] 进一步减少 PSP-1000 的内存占用，新增 Metro 和磁贴主题
  - [11/01] v2.2 发布，支持 RGB565 画面格式，将画面缓存所需内存减半
  - [11/01] v2.1 发布，缓存 TLS 连接和 DNS 查询结果以加快网络加载，并改进日志记录
  - [10/31] v2.0 发布，加入 ME Custom Core 支持，使 WiliMini 可在 PSP-1000 上运行
  - [10/30] v1.2 发布，新增进度条和暂停功能，支持字幕、弹幕和画质选择，并优化视频播放速度
  - [10/30] v1.1 发布，支持 X/O 切换
  - [10/29] v1.0 发布，支持在启用媒体引擎（ME）模拟的 PPSSPP 中运行
  - [10/28] v0.4 发布，支持 PSP Go 内置存储，并优化使用 L/R 键切换页面的操作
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

## 视频播放架构

视频播放由主处理器、媒体引擎（ME）和图形引擎（GE）分工处理：主处理器解封装音视频并解码，ME 重建视频图像，GE 完成色彩空间转换、缩放和画面合成。音频播放时钟用于同步视频帧的显示：

```mermaid
flowchart LR
    NET["网络下载与缓存"] --> DEMUX["解封装"]

    subgraph CPU["主处理器（CPU）"]
        direction TB
        DEMUX --> H264["H.264 熵解码<br/>CABAC / CAVLC"]
        DEMUX --> AAC["AAC 音频解码"]
        AAC --> AUDIO["音频输出"]
    end

    subgraph ME["媒体引擎（ME）"]
        direction TB
        RECON["H.264 图像重建<br/>帧内预测 / 运动补偿 / 反离散余弦变换"]
    end

    subgraph GE["图形引擎（GE）"]
        direction TB
        CONVERT["YUV 4:2:0（YUV420P）→ RGBA8888<br/>色彩空间转换与缩放"]
        OVERLAY["播放控制栏、字幕与弹幕叠加"]
        CONVERT --> OVERLAY
    end

    H264 -- "宏块预测信息与残差" --> RECON
    RECON -- "重建后的 YUV 4:2:0 图像" --> FRAMES["视频帧队列<br/>按音频时钟同步"]
    AUDIO -- "音频播放时钟" --> FRAMES
    FRAMES --> CONVERT
    OVERLAY --> SCREEN["显存 → PSP 屏幕"]
```

- **主处理器（CPU）**：负责解封装、AAC 音频解码和 H.264 熵解码（CABAC/CAVLC）；将每个宏块的预测信息与残差写入环形缓冲区，交给 ME 重建。视频帧按音频播放时钟同步显示。
- **媒体引擎（ME）**：根据主处理器提交的数据完成帧内预测、6 抽头运动补偿和整数反离散余弦变换（IDCT），生成 YUV 4:2:0（YUV420P）图像。
- **图形引擎（GE）**：通过五遍 CLUT（颜色查找表）绘制，将 YUV420P 图像转换为 RGBA8888 并缩放；再叠加播放控制栏、字幕和弹幕，在垂直同步（VBlank）时显示。

FFmpeg 默认构建的格式支持：

- **解封装：** `mov`（MOV / MP4 / M4A / fMP4）、`flv`。
- **解码：** `h264`、`aac`。

注意，目前视频播放默认跳过非参考帧，帧率在 15fps 左右。

## 界面截图

Material 界面（默认）

<table>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/material-home-recommended-light.png" alt="首页推荐（浅色）" width="480"><br>首页推荐（浅色）</td>
    <td align="center" width="50%"><img src="docs/screenshots/material-home-recommended-dark.png" alt="首页推荐（深色）" width="480"><br>首页推荐（深色）</td>
  </tr>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/material-home-popular-dark.png" alt="热门视频" width="480"><br>热门视频</td>
    <td align="center" width="50%"><img src="docs/screenshots/material-video-detail-dark.png" alt="视频详情" width="480"><br>视频详情</td>
  </tr>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/material-comments-dark.png" alt="评论区" width="480"><br>评论区</td>
    <td align="center" width="50%"><img src="docs/screenshots/material-search-results-dark.png" alt="搜索结果" width="480"><br>搜索结果</td>
  </tr>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/material-search-pinyin-dark.png" alt="内置拼音输入法" width="480"><br>内置拼音输入法</td>
    <td align="center" width="50%"><img src="docs/screenshots/material-pgc-dark.png" alt="番剧列表" width="480"><br>番剧列表</td>
  </tr>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/material-pgc-episodes-light.png" alt="番剧分集" width="480"><br>番剧分集</td>
    <td align="center" width="50%"><img src="docs/screenshots/material-pgc-filter-light.png" alt="番剧索引筛选" width="480"><br>番剧索引筛选</td>
  </tr>
  <tr>
    <td align="center" width="50%"><img src="docs/screenshots/material-settings-light.png" alt="设置（浅色主题）" width="480"><br>设置（浅色主题）</td>
    <td align="center" width="50%"><img src="docs/screenshots/material-settings-dark.png" alt="设置（深色主题）" width="480"><br>设置（深色主题）</td>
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
    <td align="center" width="50%"><img src="docs/screenshots/playback-osd.png" alt="视频播放、弹幕与控制栏" width="480"><br>视频播放、弹幕与控制栏</td>
    <td align="center" width="50%"><img src="docs/screenshots/playback-menu.png" alt="播放菜单（画质 / 倍速 / 字幕 / 弹幕）" width="480"><br>播放菜单（画质 / 倍速 / 字幕 / 弹幕）</td>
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

| 按键 | 示意 | 浏览、详情与评论 | 视频播放 |
| --- | :---: | --- | --- |
| 方向键 | <img src="docs/controller-dpad.svg" width="44" alt="方向键"/> | 移动焦点、滚动列表；评论中选择评论 | 左右每次调整 1 秒；菜单中移动选择 |
| × ○ △ □ | <img src="docs/controller-face-buttons.svg" width="52" alt="× ○ △ □ 按键"/> | × / ○ 确认与返回（可设置互换）；△ 刷新列表或打开 UP 主空间；□ 搜索或执行页面快捷操作（详情页稍后观看、评论页发表评论） | 确认键暂停或继续；△ 打开操作栏；□ 切换弹幕 |
| L / R | <img src="docs/controller-shoulders.svg" width="60" alt="L / R 肩键"/> | 切换标签；详情页 L 打开合集或操作页，R 打开评论 | 后退 / 前进 10 秒 |
| START / SELECT | <img src="docs/controller-start-select.svg" width="86" alt="START / SELECT 按键"/> | START 打开云端内容，其他页面相当于确认；SELECT 打开 Wi-Fi 设置，详情页进入音乐模式 | START 暂停或继续 |
| 推到边缘，顺时针绕圈 | <img src="docs/joystick-clockwise.svg" width="44" alt="顺时针转动摇杆"/> | — | 快进 |
| 推到边缘，逆时针绕圈 | <img src="docs/joystick-counterclockwise.svg" width="44" alt="逆时针转动摇杆"/> | — | 快退 |

慢转时摇杆每圈约跳转 30 秒；转得越快，跳转幅度越大。转动时可预览位置，
摇杆回到中心后执行跳转。音乐模式详见[音乐播放器说明](docs/music-player.md)；
中文输入请使用客户端内置拼音输入法，详见[输入法文档](docs/pinyin-ime.md)。
机身音量键可调节音量。完整播放操作见[播放控制说明](docs/playback-controls.md)。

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
| [二维码生成器（Project Nayuki）](https://github.com/nayuki/QR-Code-generator) | 登录二维码生成 | MIT |
| [PSP Media Engine MIST](https://github.com/mcidclan/psp-media-engine-mist) | Media Engine 集成 | MIT |
| [PSP Media Engine Custom Core](https://github.com/mcidclan/psp-media-engine-custom-core) | Media Engine core mapper 与辅助库 | MIT |
| [rime-ice](https://github.com/iDvel/rime-ice) | 拼音输入法词库 | GPL-3.0-or-later |
| [wiliwili](https://github.com/xfangfang/wiliwili) | Bilibili API、结果数据代码和界面资源 | GPL-3.0-only |
| [WenQuanYi Micro Hei](https://sourceforge.net/projects/wqy/) | 客户端正文与标题字体 | Apache-2.0 |
| [Source Han Sans](https://github.com/adobe-fonts/source-han-sans) | 中文标题和音乐歌词字体 | SIL OFL-1.1 |
| [Google Noto Fonts](https://fonts.google.com/noto) | Emoji、符号及其他字符的备用字形 | SIL OFL-1.1 |

PSP GE 的 YUV 转 RGB 技术参考：J. Dorie and M. Melanson, [“Using Advanced 3D Texturing Hardware to Convert Planar YUV to RGB”](https://multimedia.cx/yuv-3d-rgb.txt), ver. 1.0, Aug. 20, 2003.

# Star History

<p align="center">
  <a href="https://www.star-history.com/?repos=wilimini%2Fwilimini&type=date&releases=&legend=bottom-right">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="https://api.star-history.com/chart?repos=wilimini/wilimini&type=date&theme=dark&legend=bottom-right" />
      <source media="(prefers-color-scheme: light)" srcset="https://api.star-history.com/chart?repos=wilimini/wilimini&type=date&legend=bottom-right" />
      <img alt="Star History Chart" src="https://api.star-history.com/chart?repos=wilimini/wilimini&type=date&legend=bottom-right" />
    </picture>
  </a>
</p>
