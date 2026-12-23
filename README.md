# CutStudio

轻量、克制的 Windows 原生视频剪辑与批量处理桌面端，基于 **C++17 + Qt 6 (QML / Qt Quick) + libmpv + GPUPixel + FFmpeg** 构建，将日常高频视频剪辑、合并、轨道/字幕处理、实时美颜调色与批量脚本整合进统一简洁的暗黑工作区。

---

## 核心功能

### 1. 多段裁剪与导出
- **可缩放时间轴**：滚轮最高 `30x` 缩放、关键帧刻度标注、多段彩色选区拖拽调整与启用/禁用开关。
- **双模式导出**：
  - **极速无损（关键帧）**：直接流拷贝（`-c copy`），秒级出片、零画质损失。
  - **精准重编码**：精确到指定帧，支持合并导出单文件或分别导出多文件，可选同时烧录外挂字幕或渲染当前滤镜效果。
- **智能硬件加速**：启动时自动探测编码器，按 `h264_nvenc` (NVENC) → `h264_mf` (Windows MediaFoundation) → `libx264` (CPU) 顺序自动择优。

### 2. 画面增强与实时美颜（GPUPixel）
- `libmpv` OpenGL 渲染管线结合 `GPUPixel` 实时滤镜，支持**画面左右分屏拖动前后对比**。
- 内置 4 套一键预设（`原画`、`自然美颜`、`清透通透`、`暖阳人像`）与精简滑块（`磨皮美颜`、`清晰锐化`、`冷暖色调`），同时提供可折叠高级调色微调。
- 导出时勾选即可通过双管道将实时滤镜效果渲染进最终视频；未开启时零额外性能开销。

### 3. 多视频智能合并
- `ffprobe` 自动扫描队列参数并三档分流：
  1. 参数完全一致 → 无损直连（`concat demuxer`）；
  2. 同为 H.264/H.265 且分辨率与音频一致 → TS 中转无损（自动附加 `-fflags +genpts` 与 `-avoid_negative_ts make_zero`）；
  3. 规格不一致 → 统一规格重编码（等比缩放补黑边、统一帧率与 48kHz 立体声）。

### 4. 音轨与字幕工具
- **音视频分离 / 合并**：一键无损分离纯视频与纯音频（按编码自动匹配容器后缀）；支持替换/合并外挂音轨（`-shortest` / 转 AAC）。
- **字幕提取 / 软封装 / 硬烧录**：自动识别内封字幕轨一键提取；软封装支持 MKV 原样保留 ASS 特效与 MP4 自动转 `mov_text`；硬写入自动隔离中文与盘符路径，并支持在画面中实时预览外挂字幕。

### 5. 批量工具箱
独立分页弹窗，支持文件与文件夹导入：
- **视频压缩**：自定义目标码率（如 `5120k`）或 CQ 模式，支持保持原分辨率或统一缩放，支持硬件加速。
- **音频转换**：批量转为 `mp3` / `aac` / `flac` / `wav` 及自定义码率。
- **无损去音**：批量移除音频轨（`-c:v copy -an`）。
- **字幕批处理**：批量提取首条内封字幕、批量同名匹配外挂字幕无损封装为 MKV、递归清理 `*.wav.vtt` → `*.vtt` 后缀。

---

## 快捷键

| 快捷键 | 功能 |
| :--- | :--- |
| `Space` | 播放 / 暂停 |
| `←` / `→` | 后退 5 秒 / 前进 5 秒（保持播放状态不暂停） |
| `Shift + ←` / `Shift + →` | 后退 30 秒 / 前进 30 秒 |
| `,` / `.` | 上一帧 / 下一帧 |
| `Enter` / 双击画面 | 切换全屏预览 |
| `Esc` | 退出全屏预览 |
| `[` / `]` | 跳转到上一 / 下一关键帧 |
| `I` / `O` | 设为当前选中分段的起点 / 终点 |
| `N` | 在当前位置新增一个分段 |
| `Delete` | 删除当前选中的分段 |
| 时间轴滚轮 | 以鼠标位置为中心缩放时间轴 |
| 拖拽文件入窗口 | 拖入视频直接加载；拖入字幕实时预览；拖入多文件加入批量队列 |

---

## 编译与运行环境

### 依赖要求
- **Windows 10/11 (x64)** + **Visual Studio 2022 / Build Tools (MSVC)**
- **CMake 3.21+**、**Ninja**
- **Qt 6.5+**（需 `Core`、`Gui`、`Quick`、`QuickControls2`、`OpenGL`，推荐 Qt 6.8 MSVC x64）
- **GPUPixel**（Windows Release 编译产出的 `gpupixel.lib`、`gpupixel.dll` 及 `res/lookup_*.png`）
- **libmpv**（64 位 `libmpv-2.dll` 放置于可执行文件同级目录）
- **FFmpeg / FFprobe**（加入系统 `PATH`，或在软件顶部设置栏中指定路径）

### 构建步骤
```powershell
# 1. 初始化 MSVC x64 环境后配置并编译
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_PREFIX_PATH="D:/Tools/Qt/6.8.3/msvc2022_64" `
  -DGPUPIXEL_ROOT="E:/remake/gpupixel" `
  -DGPUPIXEL_BUILD_DIR="E:/remake/gpupixel/build-win"
cmake --build build --config Release

# 2. 部署 Qt 运行时、GPUPixel 贴图资源与动态库
windeployqt --release --qmldir qml build/CutStudio.exe
```

将 `gpupixel.dll`、`libmpv-2.dll` 以及 GPUPixel 的 `res/` 目录复制到 `build/` 与 `CutStudio.exe` 同级后即可直接运行。

---

## 第三方组件说明

本项目使用或调用的第三方开源组件及其许可信息详见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
